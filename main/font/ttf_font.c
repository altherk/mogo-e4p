/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 可变 TTF：卡上按需读扇区，glyf/gvar 能装下就整表进 PSRAM；字形按
 * codepoint/字号/字重缓存。内置字体是 Noto Sans SC Medium 子集。
 *
 * Variable TTF: sector I/O from the card; glyf/gvar map into PSRAM when
 * they fit. Glyphs are cached by codepoint, size and weight. The built-in
 * font is a Noto Sans SC Medium subset.
 * User revision: five reader stroke levels apply to static/variable/embedded faces,
 * preserving advances and proportions; normal is unchanged, with one bounded glyph scratch buffer.
 * 用户修订：标题复用当前字体的轮廓与缓存；覆盖检查只读现有 cmap，不切字体或另加载字库。
 * User revision: titles reuse the active outlines/cache; coverage checks read the existing cmap without switching or loading another face.
 */

#include "../diagnostics/reader_memory.h"
#include "ttf_font.h"
#include "ttf_stroke_filter.h"
#include "ttf_block_cache.h"
#include "ttf_glyph_cache.h"
#include "ttf_font_source.h"
#if MOGO_PACKED_BUILTIN_TTF
#include "builtin_font_pack.h"
#endif

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "settings.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"

static void* ttf_raster_alloc(size_t size) {
    return heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}

#define STB_GLYPH_ALLOC ttf_raster_alloc
#define STB_GLYPH_FREE heap_caps_free
#define STBTT_assert(x) do { if (!(x)) ESP_LOGE("ttf", "assert %s", #x); } while (0)
#include "stb_glyph_raster.h"

/* ---- 调参 / Tunables ---- */
// 两档字号的像素高，对齐 ui_kit 正文/标题。/ Small/large px, matches ui_kit body/title.
#define TTF_PIXEL_SMALL 43
#define TTF_PIXEL_LARGE 67
// 打开字体时顺读进 PSRAM 的 glyf 切片上限。/ Max glyf slice mapped into PSRAM at open.
#define TTF_GLYF_ARENA 131072
// 复合字形展开深度。/ Composite glyph walk limit.
#define TTF_TREE_MAX 48
// 简单轮廓点数；变体表多 4 个幻点。/ Simple-glyph points; gvar adds 4 phantom points.
#define TTF_MAX_PTS 512
#define TTF_MAX_VAR_PTS (TTF_MAX_PTS + 4)
// 单字形 gvar 切片缓冲。/ Per-glyph gvar slice buffer.
#define TTF_GVAR_SLICE_MAX 2048
// 可变字重轴的通用边界；静态内建字体忽略此轴。/ Generic variable-weight bounds; the static built-in font ignores this axis.
#define TTF_WGHT_MIN 300
#define TTF_WGHT_MAX 800
#define TTF_WGHT_DEF 300
#define TTF_GATHER_MAX 96
// 失败候选在安全边界限流，不在逐字绘制中重开。/ Throttle failed candidates at the owner boundary, not inside glyph draws.
#define TTF_RECOVERY_RETRY_US (750 * 1000)
#define TTF_RECOVERY_INVALID_RETRY_US (30 * 1000 * 1000)
// SFNT 头与最多 32 条表目录。/ SFNT header and at most 32 table records.
#define TTF_SFNT_HEADER_BYTES (12u + 32u * 16u)
static const char* TAG = "ttf_font";

static const char* const k_font_dirs[] = {
    "/sdcard/assets/fonts",
    NULL,
};

typedef struct {
    float scale;
    int ascent;
} ttf_size_metrics_t;

typedef struct {
    char tag[4];
    uint32_t offset;
    uint32_t length;
} sfnt_table_t;

/* ---- SD 分块 IO / SD block I/O ---- */
// 装得下时，打开字体即顺读 glyf/gvar 到 PSRAM。其余默认用 32 个 4 KiB 槽，
// 行内按偏移合并预读；大字库可精读静态轮廓或分批测量变体字框。
// Load glyf/gvar into PSRAM when they fit. Otherwise merge line reads into 32 × 4 KiB slots,
// except for large streams with exact static reads or batched variable bounds.
#if !MOGO_PACKED_BUILTIN_TTF
extern const uint8_t builtin_ttf_start[] asm("_binary_builtin_ttf_start");
extern const uint8_t builtin_ttf_end[] asm("_binary_builtin_ttf_end");
#endif
typedef struct {
    uint8_t slice[TTF_GVAR_SLICE_MAX];
    int16_t x[TTF_MAX_PTS];
    int16_t y[TTF_MAX_PTS];
    int16_t endpts[64];
    uint8_t on[TTF_MAX_PTS];
    uint8_t flags[TTF_MAX_PTS];
    float dx[TTF_MAX_PTS];
    float dy[TTF_MAX_PTS];
    float tdx[TTF_MAX_PTS];
    float tdy[TTF_MAX_PTS];
    uint8_t setx[TTF_MAX_PTS];
    uint8_t sety[TTF_MAX_PTS];
    int16_t xdel[TTF_MAX_VAR_PTS];
    int16_t ydel[TTF_MAX_VAR_PTS];
    uint16_t pts[TTF_MAX_VAR_PTS];
    uint16_t shared_pts[TTF_MAX_VAR_PTS];
} ttf_work_t;

// 每套字体一份的状态。字段一律加 f_ 前缀，是刻意的：下面那组同名宏把旧的全局名映射到
// “当前槽”，字段若与宏同名，`s->name` 与 struct 内的字段声明都会被展开成语法错误。
// Per-face state. The f_ prefix is deliberate: the same-name macros below map the old
// globals onto the current slot, so a same-named field would be macro-expanded both in
// `s->name` accesses and inside this struct body.
// 每槽轻量包围盒缓存：消除二分适配字号和界面重绘时的重复字形打包与读卡。
// Per-slot glyph bbox cache: eliminates repeated outline packing and SD reads during size fitting and UI repaints.
#define TTF_BBOX_CACHE_SIZE 128u
#define TTF_BBOX_CACHE_MASK (TTF_BBOX_CACHE_SIZE - 1u)
typedef struct {
    int32_t gid;      ///< 空槽为 -1 / -1 when unused
    int16_t weight;   ///< 缓存时的字重 / weight when cached
    int16_t x0;       ///< 字形单位左界 / glyph-unit xMin
    int16_t y0;       ///< 字形单位底界 / glyph-unit yMin
    int16_t x1;       ///< 字形单位右界 / glyph-unit xMax
    int16_t y1;       ///< 字形单位顶界 / glyph-unit yMax
    uint16_t advance; ///< 字形单位步进 / glyph-unit advanceWidth
    uint8_t has_box;  ///< 是否存在可见轮廓 / whether outline bbox exists
} ttf_bbox_entry_t;

// 流式排版复用原始字框，不持有像素或书籍；每组四路，冲突只影响命中率。
// Stream layout reuses raw bounds, never pixels or book state. Four ways per set keep collisions local.
#define TTF_BOX_SETS 1024u
#define TTF_BOX_WAYS 4u
typedef ttf_bbox_entry_t ttf_stream_boxes_t[TTF_BOX_SETS][TTF_BOX_WAYS];

typedef struct {
    ttf_font_source_t f_source; ///< 字体字节与整表映射 / Font bytes and complete table maps
    char f_path[TTF_FONT_PATH_MAX];
    int f_packed_root;
    int f_packed_weight;
    uint32_t f_file_glyf_off;
    uint32_t f_file_glyf_len;
    uint8_t* f_file_loca;
    uint32_t f_file_loca_len;
    bool f_loca_long;
    int f_num_glyphs;
    ttf_block_cache_t f_blocks;
    uint8_t* f_font_data;
    uint32_t f_work_loca_off;
    uint32_t f_work_glyf_off;
    stbtt_fontinfo f_font_info;
    bool f_ready;
    // CFF/OpenType（OTTO）没有 glyf/loca：字形由 stb 直接从 CFF 表取，"工作字体"那套
    // 拼装和分块预读都用不上，字体字节也直接借用不复制。
    // A CFF/OpenType (OTTO) face has no glyf/loca: stb reads outlines straight from the CFF
    // table, so the working-font assembly and block prefetch do not apply, and the face bytes
    // are borrowed rather than copied.
    bool f_cff;
    bool f_data_borrowed;
    ttf_size_metrics_t f_size_metrics[2];
    int f_raw_ascent_units;
    int f_typo_ascent;  ///< 已校验的 OS/2 sTypoAscender，无效时为 0 / Validated OS/2 sTypoAscender, 0 when unused
    int f_typo_descent; ///< 已校验的 OS/2 sTypoDescender / Validated OS/2 sTypoDescender
    int f_weight;
    int f_wght_min;
    int f_wght_def;
    int f_wght_max;
    uint32_t f_file_gvar_off;
    uint32_t f_file_gvar_len;
    uint32_t f_gvar_data_array_off;
    uint32_t* f_gvar_glyph_off;
    int16_t f_shared_tuple[8];
    int f_shared_tuple_count;
    int f_gvar_axis_count;
    bool f_gvar_ready;
    ttf_glyph_cache_t f_glyphs;
    ttf_bbox_entry_t f_bbox[TTF_BBOX_CACHE_SIZE];
    ttf_stream_boxes_t *f_stream_boxes;
    uint64_t f_layout_key; ///< 常驻表与目录的分页签名，不用于验证流式字节 / Layout signature of resident tables and directory, not stream identity
    int64_t f_retry_after_us; ///< 字体所有者的下次恢复尝试 / Owner's next recovery attempt
    uint32_t f_file_size; ///< 已打开句柄的字节长度 / Size of the open file
    uint32_t f_failed_offset; ///< 首次未完成的精确字节请求 / First incomplete exact byte request
    uint32_t f_failed_length; ///< 零表示没有待恢复的请求 / Zero means no pending recovery
    int f_load_io_errno; ///< 装载期间遇到的瞬时 I/O 错误 / Transient I/O error during loading
    bool f_used;           ///< 槽位已被占用 / the slot is in use
    bool f_extra_glyphs; ///< 本槽准入额外位图预算 / Extra bitmap budget admitted for this slot
    bool f_boxes_tried;  ///< 本轮已尝试扩容字框 / Attempted box expansion since the last trim
} ttf_slot_t;

static size_t stream_boxes_release(ttf_slot_t *s) {
    s->f_extra_glyphs = false;
    s->f_boxes_tried = false;
    if (!s->f_stream_boxes) return 0;
    heap_caps_free(s->f_stream_boxes);
    s->f_stream_boxes = NULL;
    return sizeof(ttf_stream_boxes_t);
}

static void bbox_cache_reset(ttf_slot_t* s) {
    (void)stream_boxes_release(s);
    for (unsigned i = 0; i < TTF_BBOX_CACHE_SIZE; ++i) {
        s->f_bbox[i].gid = -1;
    }
}

// 阅读控件借用私有流式槽，不挤占书内字体名额；与其他槽共用字形预算。
// A private stream for reader controls shares the glyph budget without taking an embedded face slot.
enum { TTF_PANEL_SLOT = TTF_FONT_SLOTS, TTF_SLOT_COUNT = TTF_FONT_SLOTS + 1 };
static ttf_slot_t s_slots[TTF_SLOT_COUNT];
static ttf_slot_t* s_cur = &s_slots[TTF_FONT_SLOT_SYSTEM];
static int s_cur_index = TTF_FONT_SLOT_SYSTEM;
// 锁屏临时借用系统字体时暂存 0 号阅读槽，避免卸载和重载 5 MiB 表与字形缓存。
// Stashed slot 0 while lock presentation temporarily borrows a stream-only system face.
#define TTF_STASH_RESERVE (1024u * 1024u)
static ttf_slot_t s_stashed_slot;
static bool s_stashed_valid;

// 下面这组宏让 2000 多行现有函数体一行不改地作用在“当前槽”上。新增代码请直接写
// `s_cur->f_xxx`，不要用宏名，免得以后再加字段时又撞上。
// These macros keep the existing function bodies acting on the current slot with no
// source change. New code should use `s_cur->f_xxx` directly, not the macro names.
#define font_fd (s_cur->f_source.f_fd)
#define font_mem (s_cur->f_source.f_mem)
#define font_mem_len (s_cur->f_source.f_mem_len)
#define font_mem_owned (s_cur->f_source.f_mem_owned)
#define font_file_pos (s_cur->f_source.f_file_pos)
#define font_path (s_cur->f_path)
#define packed_root (s_cur->f_packed_root)
#define packed_weight (s_cur->f_packed_weight)
#define file_glyf_off (s_cur->f_file_glyf_off)
#define file_glyf_len (s_cur->f_file_glyf_len)
#define file_loca (s_cur->f_file_loca)
#define file_loca_len (s_cur->f_file_loca_len)
#define loca_long (s_cur->f_loca_long)
#define num_glyphs (s_cur->f_num_glyphs)
#define glyf_ram (s_cur->f_source.f_glyf_ram)
#define glyf_ram_off (s_cur->f_source.f_glyf_ram_off)
#define glyf_ram_len (s_cur->f_source.f_glyf_ram_len)
#define gvar_ram (s_cur->f_source.f_gvar_ram)
#define gvar_ram_off (s_cur->f_source.f_gvar_ram_off)
#define gvar_ram_len (s_cur->f_source.f_gvar_ram_len)
#define touch_n (s_cur->f_blocks.f_touch_n)
#define font_data (s_cur->f_font_data)
#define work_loca_off (s_cur->f_work_loca_off)
#define work_glyf_off (s_cur->f_work_glyf_off)
#define font_info (s_cur->f_font_info)
#define font_ready (s_cur->f_ready)
#define cff_outline (s_cur->f_cff)
#define font_data_borrowed (s_cur->f_data_borrowed)
#define size_metrics (s_cur->f_size_metrics)
#define raw_ascent_units (s_cur->f_raw_ascent_units)
#define current_weight (s_cur->f_weight)
#define wght_min (s_cur->f_wght_min)
#define wght_def (s_cur->f_wght_def)
#define wght_max (s_cur->f_wght_max)
#define file_gvar_off (s_cur->f_file_gvar_off)
#define file_gvar_len (s_cur->f_file_gvar_len)
#define gvar_data_array_off (s_cur->f_gvar_data_array_off)
#define gvar_glyph_off (s_cur->f_gvar_glyph_off)
#define shared_tuple_f2dot14 (s_cur->f_shared_tuple)
#define shared_tuple_count (s_cur->f_shared_tuple_count)
#define gvar_axis_count (s_cur->f_gvar_axis_count)
#define gvar_ready (s_cur->f_gvar_ready)

// gvar 的暂存缓冲不进槽：一次只光栅化一个字，共享安全，也省下每槽十几 KB。
// The gvar scratch does not move into a slot: one glyph is rasterized at a time, so it
// is safe to share and saves a dozen KB per slot.
static ttf_work_t* work;
static bool bench_on;
static ttf_bench_stats_t bench;
static int64_t bench_start_us;

/* ---- 字节序与文件读 / Endian and file I/O ---- */
static uint16_t be16(const uint8_t* p) {
    return (uint16_t)((p[0] << 8) | p[1]);
}

static uint32_t be32(const uint8_t* p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16)
        | ((uint32_t)p[2] << 8) | p[3];
}

static void put_be16(uint8_t* p, uint16_t v) {
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

static void put_be32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static bool font_io_error(int error) {
    return error == EIO || error == EINTR || error == EBUSY || error == ENODEV || error == ETIMEDOUT;
}

static bool io_read_raw(uint32_t offset, void *dst, size_t n) {
    const bool loading_file = !font_ready && font_fd >= 0;
    if (loading_file) errno = 0;
    const bool ok = ttf_font_source_read(&s_cur->f_source, offset, dst, n, bench_on ? &bench.read_us : NULL);
    if (!ok && loading_file && font_io_error(errno)) s_cur->f_load_io_errno = errno;
    return ok;
}

static void io_reset(void) {
    ttf_block_cache_reset(&s_cur->f_blocks);
}

static void io_unmap(void) {
    ttf_font_source_unmap(&s_cur->f_source);
}

static bool io_from_map(uint32_t off, size_t n, void *dst) {
    return ttf_font_source_read_map(&s_cur->f_source, off, n, dst);
}

static bool io_mapped_covers(uint32_t off, uint32_t len) {
    return ttf_font_source_covers(&s_cur->f_source, off, len);
}


static ttf_block_source_t block_source(void) {
    return (ttf_block_source_t){
        .fd = font_fd, .file_pos = &font_file_pos,
        .read_us = bench_on ? &bench.read_us : NULL, .read_raw = io_read_raw,
    };
}

static uint64_t layout_hash_add(uint64_t hash, const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        hash ^= data[i];
        hash *= 1099511628211ULL;
    }
    return hash;
}

// 大字库仅在静态轮廓时全程精读；非默认字重只在字框批处理中精读。
// Only static outlines always use exact reads on large faces. Non-default weights opt in during bounds batching.
static bool exact_outline(void) {
    return s_cur->f_stream_boxes && file_glyf_len > TTF_MAP_MAX && (!gvar_ready || current_weight == wght_def);
}

static bool read_font_range(uint32_t offset, void *dst, size_t n, bool exact) {
    if (n == 0 || io_from_map(offset, n, dst)) return true;
    // 装载时直接读；分块预读只服务已就绪的流式字形。/ Load directly; block prefetch serves only ready stream faces.
    if (font_mem != NULL || s_cur->f_source.f_chunks || s_cur->f_source.f_packed_builtin || !font_ready) return io_read_raw(offset, dst, n);
    if (font_fd < 0 || s_cur->f_failed_length || (uint64_t)offset + n > s_cur->f_file_size) return false;
    const ttf_block_source_t source = block_source();
    if (exact ? io_read_raw(offset, dst, n) :
        ttf_block_cache_read(&s_cur->f_blocks, &source, offset, dst, n)) return true;
    // 元数据无法证明重开后未常驻的轮廓仍同源。保留旧度量和字形，交给所有者完整装载后再换槽。
    // Metadata cannot prove reopened stream data belongs to this face. Keep old metrics and glyphs until the owner commits a full load.
    s_cur->f_failed_offset = offset;
    s_cur->f_failed_length = (uint32_t)n;
    return false;
}

static bool file_read_at(uint32_t offset, void *dst, size_t n) {
    return read_font_range(offset, dst, n, exact_outline());
}

static void io_touch(uint32_t off, uint32_t len) {
    if (len == 0 || font_fd < 0 || s_cur->f_failed_length || io_mapped_covers(off, len)) return;
    ttf_block_cache_touch(&s_cur->f_blocks, off, len);
}

static void io_flush_touches(void) {
    if (font_fd < 0 || s_cur->f_failed_length) return;
    const ttf_block_source_t source = block_source();
    ttf_block_cache_flush(&s_cur->f_blocks, &source);
}

static bool try_map_table(
    uint32_t off, uint32_t len, uint8_t **ram, uint32_t *ram_off,
    uint32_t *ram_len, const char *name
) {
    return ttf_font_source_map_table(&s_cur->f_source, off, len, ram, ram_off,
                                     ram_len, name, bench_on ? &bench.read_us : NULL);
}

static const char* font_basename(const char* path) {
    const char* slash = strrchr(path, '/');
    return slash != NULL ? slash + 1 : path;
}

// Finder 拷到 FAT 会留下 ._xxx.ttf（AppleDouble）和 .DS_Store，不是真字体。
static bool is_junk_name(const char* name) {
    return name[0] == '.' || strncmp(name, "._", 2) == 0;
}

static bool is_ttf_name(const char* name) {
    if (is_junk_name(name)) return false;
    size_t len = strlen(name);
    return len >= 4 && strcasecmp(name + len - 4, ".ttf") == 0;
}

static void font_stem(const char* path, char* out, size_t n) {
    const char* slash = strrchr(path, '/');
    const char* name = slash != NULL ? slash + 1 : path;
    strlcpy(out, name, n);
    size_t len = strlen(out);
    if (len >= 4 && strcasecmp(out + len - 4, ".ttf") == 0) {
        out[len - 4] = '\0';
    }
}

static int font_item_cmp(const void* a, const void* b) {
    return strcasecmp(
        ((const ttf_font_item_t*)a)->name, ((const ttf_font_item_t*)b)->name
    );
}

static bool catalog_has_name(
    const ttf_font_item_t* items, int n, const char* name
) {
    for (int i = 0; i < n; i++) {
        if (strcasecmp(items[i].name, name) == 0) return true;
    }
    return false;
}

// 字体目录放 PSRAM，理由同文件列表。
// The font catalogue lives in PSRAM for the same reason as the file list.
static ttf_font_item_t *s_catalog;
static size_t s_catalog_cap;

static bool catalog_alloc(size_t count) {
    if (count <= s_catalog_cap) return true;
    size_t limit = SIZE_MAX / sizeof(*s_catalog);
    if (limit > INT_MAX) limit = INT_MAX;
    if (count > limit) return false;
    size_t capacity = s_catalog_cap ? s_catalog_cap : 32;
    while (capacity < count) capacity = capacity > limit / 2 ? limit : capacity * 2;
    ttf_font_item_t *items = heap_caps_realloc(
        s_catalog, capacity * sizeof(*items), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
    );
    if (!items) return false;
    s_catalog = items;
    s_catalog_cap = capacity;
    return true;
}
static int s_catalog_n;

int ttf_font_scan(void) {
    s_catalog_n = 0;
    unsigned skipped_non_ttf = 0, skipped_dup = 0, skipped_junk = 0, dir_missing = 0;
    bool scan_oom = false;
    char sample_skipped[48] = {0};
    for (size_t d = 0; d < sizeof(k_font_dirs) / sizeof(k_font_dirs[0]); d++) {
        const char* font_dir = k_font_dirs[d] ? k_font_dirs[d] : app_settings_fonts_dir();
        DIR* dir = opendir(font_dir);
        if (dir == NULL) {
            ++dir_missing;
            continue;
        }
        struct dirent* ent;
        while ((ent = readdir(dir)) != NULL) {
            if (ent->d_name[0] == '.') { // Ignore macOS ._ font sidecars.
                if (strcmp(ent->d_name, ".") != 0 && strcmp(ent->d_name, "..") != 0) ++skipped_junk;
                continue;
            }
            if (!is_ttf_name(ent->d_name)) {
                ++skipped_non_ttf;
                if (!sample_skipped[0]) strlcpy(sample_skipped, ent->d_name, sizeof(sample_skipped));
                continue;
            }
            char name[TTF_FONT_NAME_MAX];
            font_stem(ent->d_name, name, sizeof(name));
            if (name[0] == '\0' || catalog_has_name(s_catalog, s_catalog_n, name)) {
                ++skipped_dup;
                continue;
            }
            if (!catalog_alloc((size_t)s_catalog_n + 1)) {
                scan_oom = true;
                closedir(dir);
                goto scan_done;
            }
            snprintf(
                s_catalog[s_catalog_n].path, sizeof(s_catalog[s_catalog_n].path),
                "%s/%s", font_dir, ent->d_name
            );
            strlcpy(s_catalog[s_catalog_n].name, name, sizeof(s_catalog[0].name));
            s_catalog_n++;
        }
        closedir(dir);
    }
scan_done:
    if (s_catalog_n > 1) {
        qsort(s_catalog, (size_t)s_catalog_n, sizeof(s_catalog[0]), font_item_cmp);
    }
#ifdef ESP_LOGW
    if (scan_oom || skipped_non_ttf > 0 || s_catalog_n == 0) {
        ESP_LOGW(TAG, "[DIAG/FONT_SCAN] accepted=%d non_ttf=%u dup=%u junk=%u oom=%d dir_miss=%u sample=%s",
                 s_catalog_n, skipped_non_ttf, skipped_dup, skipped_junk, (int)scan_oom,
                 dir_missing, sample_skipped[0] ? sample_skipped : "none");
    } else {
        ESP_LOGI(TAG, "FONT_SCAN accepted=%d dup=%u junk=%u dir_miss=%u",
                 s_catalog_n, skipped_dup, skipped_junk, dir_missing);
    }
#else
    (void)skipped_non_ttf; (void)skipped_dup; (void)skipped_junk;
    (void)dir_missing; (void)scan_oom; (void)sample_skipped;
#endif
    return s_catalog_n;
}

int ttf_font_count(void) {
    return s_catalog_n;
}

const ttf_font_item_t* ttf_font_item(int index) {
    if (index < 0 || index >= s_catalog_n) return NULL;
    return &s_catalog[index];
}

// 上一次打开失败是否来自卡上 I/O：这类失败不能当成「文件本身无效」。
// Whether the last open failed on card I/O, which must not be read as an invalid file.
static bool s_open_io_error;
static ttf_font_open_diag_t s_open_diag;
static bool s_record_open_diag;

static void open_diag_begin(const char *path) {
    memset(&s_open_diag, 0, sizeof(s_open_diag));
    s_open_diag.stage = TTF_OPEN_STAGE_OK;
    if (path) strlcpy(s_open_diag.path, path, sizeof(s_open_diag.path));
    s_record_open_diag = true;
}

static void open_diag_fail(ttf_font_open_stage_t stage, int err_no, const char *tag4, uint32_t need_bytes) {
    if (!s_record_open_diag) return;
    if (font_io_error(err_no)) s_open_io_error = true;
    s_open_diag.stage = stage;
    s_open_diag.err_no = err_no;
    s_open_diag.io_error = s_open_io_error;
    s_open_diag.need_bytes = need_bytes;
    if (need_bytes > 0) {
        s_open_diag.largest_psram = (uint32_t)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (tag4) {
        memcpy(s_open_diag.missing_tag, tag4, 4);
        s_open_diag.missing_tag[4] = '\0';
    }
}

const ttf_font_open_diag_t* ttf_font_last_open_diag(void) {
    return &s_open_diag;
}

const char* ttf_font_open_stage_name(ttf_font_open_stage_t stage) {
    switch (stage) {
        case TTF_OPEN_STAGE_OK: return "ok";
        case TTF_OPEN_STAGE_INVALID_PATH: return "invalid_path";
        case TTF_OPEN_STAGE_WORK_OOM: return "work_oom";
        case TTF_OPEN_STAGE_OPEN_ERR: return "open_err";
        case TTF_OPEN_STAGE_HEADER_READ: return "header_read";
        case TTF_OPEN_STAGE_CFF_FILE_UNSUPPORTED: return "cff_file_unsupported";
        case TTF_OPEN_STAGE_TTC_UNSUPPORTED: return "ttc_unsupported";
        case TTF_OPEN_STAGE_TOO_MANY_TABLES: return "too_many_tables";
        case TTF_OPEN_STAGE_MISSING_TABLE: return "missing_table";
        case TTF_OPEN_STAGE_WORK_ALLOC_OOM: return "work_alloc_oom";
        case TTF_OPEN_STAGE_COPY_TABLE_IO: return "copy_table_io";
        case TTF_OPEN_STAGE_LOCA_ALLOC_OOM: return "loca_alloc_oom";
        case TTF_OPEN_STAGE_STB_INIT_FAIL: return "stb_init_fail";
        default: return "unknown";
    }
}

static int try_open_path(const char* path) {
    int fd = open(path, O_RDONLY);
    if (fd >= 0) {
        strlcpy(font_path, path, sizeof(font_path));
        ESP_LOGI(TAG, "using %s", path);
    }
    return fd;
}

static int open_font_file(const char* preferred) {
    if (preferred == NULL || ttf_font_path_is_builtin(preferred)
        || is_junk_name(font_basename(preferred))) {
        open_diag_fail(TTF_OPEN_STAGE_INVALID_PATH, EINVAL, NULL, 0);
        return -1;
    }
    errno = 0;
    int fd = try_open_path(preferred);
    // 只记录目标文件自己的失败；随后回退旧字体成功不能把原因抹掉。
    // Record only the target file's failure; a later successful fallback must not erase it.
    if (fd < 0) {
        const int saved_errno = errno;
        open_diag_fail(TTF_OPEN_STAGE_OPEN_ERR, saved_errno, NULL, 0);
    } else if (s_record_open_diag) {
        struct stat st = {0};
        if (fstat(fd, &st) == 0 && st.st_size >= 0 && (uint64_t)st.st_size <= UINT32_MAX) {
            s_open_diag.file_size = (uint32_t)st.st_size;
        }
    }
    return fd;
}

const char* ttf_font_path(void) {
    // 系统字体的路径永远取自 0 号槽：内嵌字体可能占着游标，设置页问的仍是系统字体。
    // The system path always comes from slot 0: an embedded face may own the cursor,
    // but the settings page is still asking about the system face.
    return s_slots[TTF_FONT_SLOT_SYSTEM].f_path;
}

bool ttf_font_path_is_builtin(const char* path) {
    return path == NULL || path[0] == '\0' || strcmp(path, TTF_FONT_BUILTIN) == 0;
}

bool ttf_font_is_builtin(void) {
    const ttf_slot_t* sys = &s_slots[TTF_FONT_SLOT_SYSTEM];
    return sys->f_ready && (sys->f_source.f_mem != NULL || sys->f_source.f_packed_builtin);
}

const char* ttf_font_display_name(void) {
    static char name[TTF_FONT_NAME_MAX];
    const char* path = s_slots[TTF_FONT_SLOT_SYSTEM].f_path;
    if (ttf_font_is_builtin() || ttf_font_path_is_builtin(path)) return "思源黑体（内建）";
    if (path[0] == '\0') return "";
    font_stem(path, name, sizeof(name));
    return ttf_font_localized_name(name);
}

const char* ttf_font_localized_name(const char* stem) {
    if (!stem) return "";
    if (!strcasecmp(stem, "Song")) return "思源宋体";
    if (!strcasecmp(stem, "Hei")) return "思源黑体";
    if (!strcasecmp(stem, "Kai")) return "思源楷体";
    if (!strcasecmp(stem, "FangSong")) return "思源仿宋";
    if (!strcasecmp(stem, "WenKai")) return "文楷";
    if (!strcasecmp(stem, "LXGWNeoXiHeiScreen")) return "霞鹜新晰黑";
    if (!strcasecmp(stem, "MiSans-Medium")) return "MiSans";
    if (!strcasecmp(stem, "KingHwa")) return "京华老宋";
    if (!strcasecmp(stem, "ChillKai")) return "寒蝉正楷";
    if (!strcasecmp(stem, "CangErYunHei05")) return "仓耳云黑05";
    return stem;
}

static bool find_sfnt_table(
    const uint8_t* header, size_t header_len, const char* tag,
    uint32_t* offset, uint32_t* length
) {
    if (header_len < 12) return false;
    uint16_t count = be16(header + 4);
    for (uint16_t i = 0; i < count; i++) {
        size_t rec = 12 + (size_t)i * 16;
        if (rec + 16 > header_len) return false;
        if (memcmp(header + rec, tag, 4) == 0) {
            *offset = be32(header + rec + 8);
            *length = be32(header + rec + 12);
            return true;
        }
    }
    return false;
}

static uint32_t file_glyph_off(int gid) {
    if (gid < 0 || gid > num_glyphs) return 0;
    if (loca_long) return be32(file_loca + (size_t)gid * 4);
    return (uint32_t)be16(file_loca + (size_t)gid * 2) * 2u;
}

static uint32_t file_glyph_len(int gid) {
    if (gid < 0 || gid >= num_glyphs) return 0;
    uint32_t a = file_glyph_off(gid);
    uint32_t b = file_glyph_off(gid + 1);
    return b > a ? b - a : 0;
}

static void set_work_loca(int gid, uint32_t off) {
    uint8_t* loca = font_data + work_loca_off;
    if (loca_long) {
        put_be32(loca + (size_t)gid * 4, off);
    } else {
        put_be16(loca + (size_t)gid * 2, (uint16_t)(off / 2));
    }
}

static bool enqueue_composite_children(
    const uint8_t* blob, uint32_t blob_len, int* tree, int* tree_n
) {
    if (blob_len < 10) return true;
    if ((int16_t)be16(blob) >= 0) return true;

    size_t p = 10;
    while (p + 4 <= blob_len) {
        uint16_t flags = be16(blob + p);
        int gidx = (int)be16(blob + p + 2);
        p += 4;
        if (flags & 1) {
            if (p + 4 > blob_len) break;
            p += 4;
        } else {
            if (p + 2 > blob_len) break;
            p += 2;
        }
        if (flags & (1 << 3)) p += 2;
        else if (flags & (1 << 6)) p += 4;
        else if (flags & (1 << 7)) p += 8;
        if (gidx >= 0 && gidx < num_glyphs) {
            bool seen = false;
            for (int i = 0; i < *tree_n; i++) {
                if (tree[i] == gidx) {
                    seen = true;
                    break;
                }
            }
            if (!seen) {
                if (*tree_n >= TTF_TREE_MAX) return false;
                tree[(*tree_n)++] = gidx;
            }
        }
        if ((flags & (1 << 5)) == 0) break;
    }
    return true;
}

/* ---- gvar 变体 / gvar variation ---- */
static int s_stroke_adjust;

static int clamp_weight(int wght) {
    if (wght < wght_min) return wght_min;
    if (wght > wght_max) return wght_max;
    return wght;
}

static float f2dot14(int16_t v) {
    return (float)v / 16384.0f;
}

static float norm_wght(void) {
    int w = current_weight;
    if (w == wght_def) return 0.0f;
    if (w < wght_def) {
        if (wght_def == wght_min) return 0.0f;
        return (float)(w - wght_def) / (float)(wght_def - wght_min);
    }
    if (wght_max == wght_def) return 0.0f;
    return (float)(w - wght_def) / (float)(wght_max - wght_def);
}

static float tuple_scalar(float peak, float start, float end, bool intermediate) {
    float n = norm_wght();
    if (intermediate) {
        if (n < start || n > end) return 0.0f;
        if (n == peak) return 1.0f;
        if (n < peak) {
            if (peak == start) return 1.0f;
            return (n - start) / (peak - start);
        }
        if (peak == end) return 1.0f;
        return (end - n) / (end - peak);
    }
    if (peak == 0.0f) return 1.0f;
    if (n == peak) return 1.0f;
    if (peak > 0.0f && (n < 0.0f || n > peak)) return 0.0f;
    if (peak < 0.0f && (n > 0.0f || n < peak)) return 0.0f;
    return n / peak;
}

static bool read_packed_points(
    const uint8_t** pp, const uint8_t* end, uint16_t* pts, int* n_out
) {
    if (*pp >= end) return false;
    uint8_t b = *(*pp)++;
    if (b == 0) {
        *n_out = -1;
        return true;
    }
    int count = b;
    if (b & 0x80) {
        if (*pp >= end) return false;
        count = ((b & 0x7F) << 8) | *(*pp)++;
    }
    if (count > TTF_MAX_VAR_PTS) return false;
    int n = 0;
    uint16_t last = 0;
    while (n < count) {
        if (*pp >= end) return false;
        uint8_t ctrl = *(*pp)++;
        int words = ctrl & 0x80;
        int run = (ctrl & 0x7F) + 1;
        for (int i = 0; i < run && n < count; i++) {
            uint16_t delta;
            if (words) {
                if (*pp + 2 > end) return false;
                delta = (uint16_t)(((*pp)[0] << 8) | (*pp)[1]);
                *pp += 2;
            } else {
                if (*pp >= end) return false;
                delta = *(*pp)++;
            }
            last = (uint16_t)(last + delta);
            pts[n++] = last;
        }
    }
    *n_out = n;
    return true;
}

static bool read_packed_deltas(
    const uint8_t** pp, const uint8_t* end, int count, int16_t* out
) {
    int n = 0;
    while (n < count) {
        if (*pp >= end) return false;
        uint8_t ctrl = *(*pp)++;
        int run = (ctrl & 0x3F) + 1;
        if (ctrl & 0x80) {
            for (int i = 0; i < run && n < count; i++) out[n++] = 0;
        } else if (ctrl & 0x40) {
            for (int i = 0; i < run && n < count; i++) {
                if (*pp + 2 > end) return false;
                out[n++] = (int16_t)(((*pp)[0] << 8) | (*pp)[1]);
                *pp += 2;
            }
        } else {
            for (int i = 0; i < run && n < count; i++) {
                if (*pp >= end) return false;
                out[n++] = (int8_t)(*(*pp)++);
            }
        }
    }
    return true;
}

// TrueType IUP：按原坐标在两个已赋值点之间插值未赋值点。
static void iup_contour(float* delta, const int16_t* org, int begin, int end) {
    int n = end - begin + 1;
    if (n <= 0) return;
    int first = -1;
    for (int i = 0; i < n; i++) {
        if (!isnan(delta[begin + i])) {
            first = i;
            break;
        }
    }
    if (first < 0) {
        for (int i = 0; i < n; i++) delta[begin + i] = 0.0f;
        return;
    }
    int touched = 0;
    for (int i = 0; i < n; i++) {
        if (!isnan(delta[begin + i])) touched++;
    }
    if (touched == 1) {
        float v = delta[begin + first];
        for (int i = 0; i < n; i++) delta[begin + i] = v;
        return;
    }

    int prev = first;
    for (int step = 1; step <= n; step++) {
        int i = (first + step) % n;
        if (isnan(delta[begin + i]) && step < n) continue;
        int next = i;
        if (step == n) next = first;
        int ia = begin + prev;
        int ib = begin + next;
        int16_t ca = org[ia];
        int16_t cb = org[ib];
        float da = delta[ia];
        float db = delta[ib];
        int j = (prev + 1) % n;
        while (j != next) {
            int ij = begin + j;
            int16_t c = org[ij];
            if (ca == cb) {
                delta[ij] = da;
            } else if ((c <= ca && c <= cb) || (c >= ca && c >= cb)) {
                int16_t da_abs = c >= ca ? (int16_t)(c - ca) : (int16_t)(ca - c);
                int16_t db_abs = c >= cb ? (int16_t)(c - cb) : (int16_t)(cb - c);
                delta[ij] = da_abs <= db_abs ? da : db;
            } else {
                delta[ij] = da + (db - da) * (float)(c - ca) / (float)(cb - ca);
            }
            j = (j + 1) % n;
        }
        prev = next;
        if (step == n) break;
    }
}

static void iup_axis(
    float* delta, const int16_t* org, int n_pts, const int16_t* endpts, int n_contours
) {
    int start = 0;
    for (int c = 0; c < n_contours; c++) {
        int last = endpts[c];
        if (last >= n_pts) last = n_pts - 1;
        if (last >= start) iup_contour(delta, org, start, last);
        start = last + 1;
    }
    for (int i = 0; i < n_pts; i++) {
        if (isnan(delta[i])) delta[i] = 0.0f;
    }
}

static bool decode_simple_xy(
    const uint8_t* blob, uint32_t len,
    int16_t* x, int16_t* y, uint8_t* on, int16_t* endpts,
    int* n_pts, int* n_contours, const uint8_t** ins, uint16_t* ins_len
) {
    if (len < 10) return false;
    int16_t contours = (int16_t)be16(blob);
    if (contours <= 0 || contours > 64) return false;
    if ((uint32_t)(10 + contours * 2 + 2) > len) return false;
    for (int i = 0; i < contours; i++) endpts[i] = (int16_t)be16(blob + 10 + i * 2);
    int n = endpts[contours - 1] + 1;
    if (n <= 0 || n > TTF_MAX_PTS) return false;
    uint16_t ilen = be16(blob + 10 + contours * 2);
    size_t p = (size_t)(12 + contours * 2 + ilen);
    if (p > len) return false;
    *ins = blob + 12 + contours * 2;
    *ins_len = ilen;

    uint8_t* flags = work->flags;
    int i = 0;
    while (i < n) {
        if (p >= len) return false;
        uint8_t f = blob[p++];
        flags[i] = f;
        i++;
        if (f & 0x08) {
            if (p >= len) return false;
            int rep = blob[p++];
            while (rep-- > 0 && i < n) flags[i++] = f;
        }
    }
    int16_t acc = 0;
    for (i = 0; i < n; i++) {
        uint8_t f = flags[i];
        if (f & 0x02) {
            if (p >= len) return false;
            int16_t d = blob[p++];
            acc = (int16_t)(acc + ((f & 0x10) ? d : -d));
        } else if (!(f & 0x10)) {
            if (p + 2 > len) return false;
            acc = (int16_t)(acc + (int16_t)be16(blob + p));
            p += 2;
        }
        x[i] = acc;
        on[i] = (uint8_t)(f & 0x01);
    }
    acc = 0;
    for (i = 0; i < n; i++) {
        uint8_t f = flags[i];
        if (f & 0x04) {
            if (p >= len) return false;
            int16_t d = blob[p++];
            acc = (int16_t)(acc + ((f & 0x20) ? d : -d));
        } else if (!(f & 0x20)) {
            if (p + 2 > len) return false;
            acc = (int16_t)(acc + (int16_t)be16(blob + p));
            p += 2;
        }
        y[i] = acc;
    }
    *n_pts = n;
    *n_contours = contours;
    return true;
}

static uint32_t encode_simple_xy(
    uint8_t* out, uint32_t cap,
    const int16_t* x, const int16_t* y, const uint8_t* on,
    const int16_t* endpts, int n_pts, int n_contours,
    const uint8_t* ins, uint16_t ins_len
) {
    uint32_t need = (uint32_t)(10 + n_contours * 2 + 2 + ins_len + n_pts * 5);
    if (need > cap) return 0;
    put_be16(out, (uint16_t)n_contours);
    int16_t xmin = x[0], xmax = x[0], ymin = y[0], ymax = y[0];
    for (int i = 1; i < n_pts; i++) {
        if (x[i] < xmin) xmin = x[i];
        if (x[i] > xmax) xmax = x[i];
        if (y[i] < ymin) ymin = y[i];
        if (y[i] > ymax) ymax = y[i];
    }
    put_be16(out + 2, (uint16_t)xmin);
    put_be16(out + 4, (uint16_t)ymin);
    put_be16(out + 6, (uint16_t)xmax);
    put_be16(out + 8, (uint16_t)ymax);
    for (int i = 0; i < n_contours; i++) {
        put_be16(out + 10 + i * 2, (uint16_t)endpts[i]);
    }
    put_be16(out + 10 + n_contours * 2, ins_len);
    size_t p = (size_t)(12 + n_contours * 2);
    if (ins_len > 0) memcpy(out + p, ins, ins_len);
    p += ins_len;
    for (int i = 0; i < n_pts; i++) out[p++] = (uint8_t)(on[i] ? 0x01 : 0x00);
    int16_t prev = 0;
    for (int i = 0; i < n_pts; i++) {
        int16_t d = (int16_t)(x[i] - prev);
        if (d == 0) {
            out[12 + n_contours * 2 + ins_len + i] |= 0x10;
        } else {
            put_be16(out + p, (uint16_t)d);
            p += 2;
        }
        prev = x[i];
    }
    prev = 0;
    for (int i = 0; i < n_pts; i++) {
        int16_t d = (int16_t)(y[i] - prev);
        if (d == 0) {
            out[12 + n_contours * 2 + ins_len + i] |= 0x20;
        } else {
            put_be16(out + p, (uint16_t)d);
            p += 2;
        }
        prev = y[i];
    }
    return (uint32_t)p;
}

static bool apply_gvar_deltas(
    float* dx, float* dy, const int16_t* ox, const int16_t* oy,
    int n_outline, int n_var, const int16_t* endpts, int n_contours,
    const uint8_t* data, uint32_t data_len
) {
    if (data_len < 4) return false;
    uint16_t tvc = be16(data);
    int tuple_n = tvc & 0x0FFF;
    bool share_pts = (tvc & 0x8000) != 0;
    uint16_t data_off = be16(data + 2);
    if (data_off > data_len) return false;

    const uint8_t* hp = data + 4;
    const uint8_t* end = data + data_len;
    const uint8_t* sp = data + data_off;
    uint16_t* shared_pts = work->shared_pts;
    int shared_n = -2;
    if (share_pts) {
        if (!read_packed_points(&sp, end, shared_pts, &shared_n)) return false;
    }

    int16_t* xdel = work->xdel;
    int16_t* ydel = work->ydel;
    uint16_t* pts = work->pts;

    for (int t = 0; t < tuple_n; t++) {
        if (hp + 4 > end) return false;
        uint16_t ti = be16(hp + 2);
        hp += 4;
        float peak = 0.0f, start = 0.0f, endc = 0.0f;
        bool intermediate = (ti & 0x4000) != 0;
        if (ti & 0x8000) {
            if (hp + 2 > end) return false;
            peak = f2dot14((int16_t)be16(hp));
            hp += 2;
        } else {
            int idx = ti & 0x0FFF;
            if (idx >= shared_tuple_count) return false;
            peak = f2dot14(shared_tuple_f2dot14[idx]);
        }
        if (intermediate) {
            if (hp + 4 > end) return false;
            start = f2dot14((int16_t)be16(hp));
            endc = f2dot14((int16_t)be16(hp + 2));
            hp += 4;
        }
        float scalar = tuple_scalar(peak, start, endc, intermediate);
        int pn = -1;
        if (ti & 0x2000) {
            if (!read_packed_points(&sp, end, pts, &pn)) return false;
        } else if (share_pts) {
            pn = shared_n;
            if (pn > 0) memcpy(pts, shared_pts, (size_t)pn * sizeof(pts[0]));
        }
        int delta_n = (pn < 0) ? n_var : pn;
        if (delta_n > TTF_MAX_VAR_PTS) return false;
        if (!read_packed_deltas(&sp, end, delta_n, xdel)) return false;
        if (!read_packed_deltas(&sp, end, delta_n, ydel)) return false;
        if (scalar == 0.0f) continue;

        float* tdx = work->tdx;
        float* tdy = work->tdy;
        uint8_t* setx = work->setx;
        uint8_t* sety = work->sety;
        memset(setx, 0, (size_t)n_outline);
        memset(sety, 0, (size_t)n_outline);
        memset(tdx, 0, sizeof(work->tdx));
        memset(tdy, 0, sizeof(work->tdy));
        if (pn < 0) {
            for (int i = 0; i < n_outline && i < delta_n; i++) {
                tdx[i] = (float)xdel[i] * scalar;
                tdy[i] = (float)ydel[i] * scalar;
                setx[i] = 1;
                sety[i] = 1;
            }
        } else {
            for (int i = 0; i < pn; i++) {
                int pi = pts[i];
                if (pi < n_outline) {
                    tdx[pi] = (float)xdel[i] * scalar;
                    tdy[pi] = (float)ydel[i] * scalar;
                    setx[pi] = 1;
                    sety[pi] = 1;
                }
            }
            for (int i = 0; i < n_outline; i++) {
                if (!setx[i]) tdx[i] = NAN;
                if (!sety[i]) tdy[i] = NAN;
            }
            iup_axis(tdx, ox, n_outline, endpts, n_contours);
            iup_axis(tdy, oy, n_outline, endpts, n_contours);
        }
        for (int i = 0; i < n_outline; i++) {
            dx[i] += tdx[i];
            dy[i] += tdy[i];
        }
        (void)n_var;
    }
    return true;
}

static bool apply_gvar_simple(uint8_t* blob, uint32_t* len, uint32_t cap, const uint8_t *slice, uint32_t data_len) {
    int16_t* x = work->x;
    int16_t* y = work->y;
    int16_t* endpts = work->endpts;
    uint8_t* on = work->on;
    int n_pts = 0, n_contours = 0;
    const uint8_t* ins = NULL;
    uint16_t ins_len = 0;
    if (!decode_simple_xy(blob, *len, x, y, on, endpts, &n_pts, &n_contours, &ins, &ins_len)) {
        return true;
    }
    int n_var = n_pts + 4;
    float* dx = work->dx;
    float* dy = work->dy;
    memset(dx, 0, sizeof(work->dx));
    memset(dy, 0, sizeof(work->dy));
    if (!apply_gvar_deltas(
            dx, dy, x, y, n_pts, n_var, endpts, n_contours, slice, data_len
        )) {
        return true;
    }
    for (int i = 0; i < n_pts; i++) {
        x[i] = (int16_t)lroundf((float)x[i] + dx[i]);
        y[i] = (int16_t)lroundf((float)y[i] + dy[i]);
    }
    uint32_t encoded = encode_simple_xy(
        blob, cap, x, y, on, endpts, n_pts, n_contours, ins, ins_len
    );
    if (encoded == 0) return false;
    *len = encoded;
    return true;
}

static bool apply_gvar_composite(uint8_t* blob, uint32_t len, const uint8_t *data, uint32_t data_len) {
    typedef struct {
        size_t arg_off;
        bool words;
        int16_t x;
        int16_t y;
    } comp_t;
    comp_t comps[16];
    int ncomp = 0;
    size_t p = 10;
    while (p + 4 <= len && ncomp < 16) {
        uint16_t flags = be16(blob + p);
        p += 4;
        comps[ncomp].arg_off = p;
        comps[ncomp].words = (flags & 1) != 0;
        if (flags & 1) {
            if (p + 4 > len) break;
            comps[ncomp].x = (int16_t)be16(blob + p);
            comps[ncomp].y = (int16_t)be16(blob + p + 2);
            p += 4;
        } else {
            if (p + 2 > len) break;
            comps[ncomp].x = (int8_t)blob[p];
            comps[ncomp].y = (int8_t)blob[p + 1];
            p += 2;
        }
        if (flags & (1 << 3)) p += 2;
        else if (flags & (1 << 6)) p += 4;
        else if (flags & (1 << 7)) p += 8;
        ncomp++;
        if ((flags & (1 << 5)) == 0) break;
    }
    if (ncomp == 0) return true;

    // 复合 gvar 点序：4 个幻影点 + 每分量 4 点，前两个是原点 x/y。
    int n_var = 4 + 4 * ncomp;
    if (data_len < 4) return true;
    uint16_t tvc = be16(data);
    int tuple_n = tvc & 0x0FFF;
    bool share_pts = (tvc & 0x8000) != 0;
    uint16_t data_off = be16(data + 2);
    if (data_off > data_len) return true;
    const uint8_t* hp = data + 4;
    const uint8_t* end = data + data_len;
    const uint8_t* sp = data + data_off;
    uint16_t* shared_pts = work->shared_pts;
    int shared_n = -2;
    if (share_pts && !read_packed_points(&sp, end, shared_pts, &shared_n)) return true;

    int16_t* xdel = work->xdel;
    int16_t* ydel = work->ydel;
    uint16_t* pts = work->pts;
    float cdx[16] = {0};
    float cdy[16] = {0};

    for (int t = 0; t < tuple_n; t++) {
        if (hp + 4 > end) break;
        uint16_t ti = be16(hp + 2);
        hp += 4;
        float peak = 0.0f, start = 0.0f, endc = 0.0f;
        bool intermediate = (ti & 0x4000) != 0;
        if (ti & 0x8000) {
            if (hp + 2 > end) break;
            peak = f2dot14((int16_t)be16(hp));
            hp += 2;
        } else {
            int idx = ti & 0x0FFF;
            if (idx >= shared_tuple_count) break;
            peak = f2dot14(shared_tuple_f2dot14[idx]);
        }
        if (intermediate) {
            if (hp + 4 > end) break;
            start = f2dot14((int16_t)be16(hp));
            endc = f2dot14((int16_t)be16(hp + 2));
            hp += 4;
        }
        float scalar = tuple_scalar(peak, start, endc, intermediate);
        int pn = -1;
        if (ti & 0x2000) {
            if (!read_packed_points(&sp, end, pts, &pn)) break;
        } else if (share_pts) {
            pn = shared_n;
            if (pn > 0) memcpy(pts, shared_pts, (size_t)pn * sizeof(pts[0]));
        }
        int delta_n = (pn < 0) ? n_var : pn;
        if (delta_n > TTF_MAX_VAR_PTS) break;
        if (!read_packed_deltas(&sp, end, delta_n, xdel)) break;
        if (!read_packed_deltas(&sp, end, delta_n, ydel)) break;
        if (scalar == 0.0f) continue;

        if (pn < 0) {
            for (int i = 0; i < ncomp; i++) {
                int pi = 4 + 4 * i;
                if (pi < delta_n) cdx[i] += (float)xdel[pi] * scalar;
                if (pi + 1 < delta_n) cdy[i] += (float)ydel[pi] * scalar;
            }
        } else {
            for (int i = 0; i < pn; i++) {
                int pi = pts[i];
                if (pi < 4) continue;
                int ci = (pi - 4) / 4;
                int which = (pi - 4) % 4;
                if (ci < 0 || ci >= ncomp) continue;
                if (which == 0) cdx[ci] += (float)xdel[i] * scalar;
                if (which == 1) cdy[ci] += (float)ydel[i] * scalar;
            }
        }
    }

    for (int i = 0; i < ncomp; i++) {
        int16_t nx = (int16_t)lroundf((float)comps[i].x + cdx[i]);
        int16_t ny = (int16_t)lroundf((float)comps[i].y + cdy[i]);
        uint8_t* arg = blob + comps[i].arg_off;
        if (comps[i].words) {
            put_be16(arg, (uint16_t)nx);
            put_be16(arg + 2, (uint16_t)ny);
        } else {
            if (nx < -128) nx = -128;
            if (nx > 127) nx = 127;
            if (ny < -128) ny = -128;
            if (ny > 127) ny = 127;
            arg[0] = (uint8_t)nx;
            arg[1] = (uint8_t)ny;
        }
    }
    return true;
}

static bool ensure_work(void) {
    if (work != NULL) return true;
    work = heap_caps_calloc(1, sizeof(ttf_work_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return work != NULL;
}

static uint32_t variation_size(int gid) {
    const uint32_t a = gvar_glyph_off[gid], b = gvar_glyph_off[gid + 1];
    return b > a && b - a <= TTF_GVAR_SLICE_MAX ? b - a : 0;
}

static bool read_variation(int gid, uint8_t *dst, uint32_t len, bool exact) {
    const uint64_t off = (uint64_t)gvar_data_array_off + gvar_glyph_off[gid];
    if (off + len > file_gvar_len || off + file_gvar_off + len > UINT32_MAX) return false;
    return read_font_range(file_gvar_off + (uint32_t)off, dst, len, exact);
}

static bool apply_gvar_to_blob(uint8_t* blob, uint32_t* len, uint32_t cap, int gid, const uint8_t *slice) {
    if (!gvar_ready || current_weight == wght_def || gid < 0 || gid >= num_glyphs) {
        return true;
    }
    if (!ensure_work()) return false;
    if (*len < 2) return true;
    int16_t contours = (int16_t)be16(blob);
    const uint32_t bytes = variation_size(gid);
    if (!contours || !bytes) return true;
    if (!slice) {
        if (!read_variation(gid, work->slice, bytes, false)) return false;
        slice = work->slice;
    }
    return contours > 0 ? apply_gvar_simple(blob, len, cap, slice, bytes)
                        : apply_gvar_composite(blob, *len, slice, bytes);
}

static void reset_variation(void) {
    gvar_ready = false;
    heap_caps_free(gvar_glyph_off);
    gvar_glyph_off = NULL;
    file_gvar_off = 0;
    file_gvar_len = 0;
    gvar_data_array_off = 0;
    shared_tuple_count = 0;
    gvar_axis_count = 0;
    wght_min = TTF_WGHT_MIN;
    wght_def = TTF_WGHT_DEF;
    wght_max = TTF_WGHT_MAX;
    current_weight = TTF_WGHT_DEF;
}

static bool load_variation(const uint8_t* header, size_t header_len) {
    reset_variation();
    uint32_t fvar_off = 0, fvar_len = 0;
    uint32_t gvar_off = 0, gvar_len = 0;
    if (!find_sfnt_table(header, header_len, "fvar", &fvar_off, &fvar_len)
        || !find_sfnt_table(header, header_len, "gvar", &gvar_off, &gvar_len)) {
        ESP_LOGW(TAG, "no fvar/gvar, weight locked to default");
        return false;
    }
    file_gvar_len = gvar_len;
    uint8_t fvar[32];
    if (!file_read_at(fvar_off, fvar, sizeof(fvar))) return false;
    uint16_t axis_off = be16(fvar + 4);
    uint16_t axis_n = be16(fvar + 8);
    uint16_t axis_sz = be16(fvar + 10);
    if (axis_n < 1 || axis_sz < 20) return false;
    uint8_t axis[20];
    if (!file_read_at(fvar_off + axis_off, axis, 20)) return false;
    if (memcmp(axis, "wght", 4) != 0) {
        ESP_LOGW(TAG, "first axis is not wght");
    }
    wght_min = (int)lroundf((float)((int32_t)be32(axis + 4)) / 65536.0f);
    wght_def = (int)lroundf((float)((int32_t)be32(axis + 8)) / 65536.0f);
    wght_max = (int)lroundf((float)((int32_t)be32(axis + 12)) / 65536.0f);

    uint8_t gh[20];
    if (!file_read_at(gvar_off, gh, sizeof(gh))) return false;
    gvar_axis_count = be16(gh + 4);
    shared_tuple_count = be16(gh + 6);
    uint32_t shared_off = be32(gh + 8);
    uint16_t gc = be16(gh + 12);
    uint16_t flags = be16(gh + 14);
    gvar_data_array_off = be32(gh + 16);
    const bool gvar_long = (flags & 1u) != 0;
    if (gc != (uint16_t)num_glyphs || gvar_axis_count < 1) {
        ESP_LOGW(TAG, "gvar header mismatch gc=%u flags=%u", gc, flags);
        return false;
    }
    if (shared_tuple_count > 8) shared_tuple_count = 8;
    if (shared_tuple_count > 0) {
        uint8_t st[16];
        if (!file_read_at(gvar_off + shared_off, st, (size_t)shared_tuple_count * 2)) {
            return false;
        }
        for (int i = 0; i < shared_tuple_count; i++) {
            shared_tuple_f2dot14[i] = (int16_t)be16(st + i * 2);
        }
    }
    gvar_glyph_off = heap_caps_malloc(
        (size_t)(num_glyphs + 1) * 4, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
    );
    if (gvar_glyph_off == NULL) return false;
    // 短偏移是 16 位字偏移（×2）；子集 TTF 常走短格式，源 VF 是长格式。
    // 直接顺序大块读入，避免 4 KiB 块缓存逐块 seek 和驱逐后续字形块。
    // Stream sequentially via raw reads instead of 4 KiB block-cache micro-seeks.
    const size_t off_bytes = (size_t)(num_glyphs + 1) * (gvar_long ? 4u : 2u);
    if (!io_read_raw(gvar_off + 20, gvar_glyph_off, off_bytes)) {
        heap_caps_free(gvar_glyph_off);
        gvar_glyph_off = NULL;
        return false;
    }
    uint8_t* raw = (uint8_t*)gvar_glyph_off;
    if (gvar_long) {
        for (int i = 0; i <= num_glyphs; i++) {
            gvar_glyph_off[i] = be32(raw + (size_t)i * 4);
        }
    } else {
        for (int i = num_glyphs; i >= 0; i--) {
            gvar_glyph_off[i] = (uint32_t)be16(raw + (size_t)i * 2) * 2u;
        }
    }
    file_gvar_off = gvar_off;
    gvar_ready = true;
    current_weight = 400;
    ESP_LOGI(
        TAG, "gvar wght %d..%d def %d, %d shared tuples",
        wght_min, wght_max, wght_def, shared_tuple_count
    );
    return true;
}

// 把当前字形及其复合引用从 SD 填进工作字体的 glyf 窗口，并改写 loca。
// Pack a glyph and its composite references into the working glyf window and patch loca.
static bool pack_glyph_tree(int root_gid, const uint8_t *root_delta) {
    // CFF 字形由 stb 直接从 CFF 表取，没有 glyf 可打包。
    // CFF outlines come straight out of the CFF table, so there is no glyf run to pack.
    if (cff_outline) return true;
    if (root_gid == packed_root && current_weight == packed_weight) {
        return true;
    }
    if (root_gid < 0 || root_gid >= num_glyphs) return true;
    // 打包失败后不能命中已被部分覆盖的工作区。/ Failed packing must not leave a hit on the partially overwritten arena.
    packed_root = -1;
    packed_weight = -1;

    int tree[TTF_TREE_MAX];
    int tree_n = 0;
    tree[tree_n++] = root_gid;

    uint8_t* arena = font_data + work_glyf_off;
    uint32_t packed = 0;
    for (int i = 0; i < tree_n; i++) {
        int gid = tree[i];
        uint32_t len = file_glyph_len(gid);
        if (len > TTF_GLYF_ARENA - packed) {
            ESP_LOGE(TAG, "glyf arena overflow gid=%d len=%u", gid, (unsigned)len);
            return false;
        }
        uint8_t* blob = arena + packed;
        // 仅根字形借用本批变体；复合引用仍按自己的 gid 读取。/ Only the root borrows a staged delta. Children read their own.
        const uint8_t *delta = i == 0 ? root_delta : NULL;
        if (len > 0 && !read_font_range(file_glyf_off + file_glyph_off(gid), blob, len,
                                       delta != NULL || exact_outline())) {
            return false;
        }
        uint32_t used = len;
        if (len > 0) {
            uint32_t varied = len;
            if (apply_gvar_to_blob(
                    blob, &varied, TTF_GLYF_ARENA - packed, gid, delta
                )) {
                used = varied;
            } else if (s_cur->f_failed_length && gvar_ready && current_weight != wght_def) {
                // TF 变体读错不是成功的默认字重字形。/ A TF variation read error is not a successful default-weight glyph.
                return false;
            }
        }
        set_work_loca(gid, packed);
        packed += used;
        packed = (packed + 3u) & ~3u;
        if (packed > TTF_GLYF_ARENA) return false;
        set_work_loca(gid + 1, packed);
        if (used >= 2 && !enqueue_composite_children(blob, used, tree, &tree_n)) {
            return false;
        }
    }
    packed_root = root_gid;
    packed_weight = current_weight;
    return true;
}

static uint32_t align4(uint32_t v) {
    return (v + 3u) & ~3u;
}

static bool copy_table(
    uint8_t* dst, uint32_t dst_off, uint32_t file_off, uint32_t length
) {
    // 装载期只抄一次常驻表：直接走顺序大块读，避免拆成上百次 4 KiB 块读并污染块缓存。
    // Tables copied once at open time use raw sequential reads to avoid 4 KiB seek storms and cache thrashing.
    return io_read_raw(file_off, dst + dst_off, length);
}

static uint8_t* build_working_font(const uint8_t* header, size_t header_len) {
    // OTTO 是 CFF/OpenType：没有 glyf/loca，拼"工作字体"无从谈起。stb 自己会读 CFF 表，
    // 所以整份原始字体就是字体数据；字节已在 PSRAM，借用不复制。文件型字体（SD 上的
    // 系统字体）不支持这条路径，得先把整份读进内存才有意义。
    // OTTO means CFF/OpenType: there is no glyf/loca, so there is nothing to assemble. stb
    // reads the CFF table itself, so the original bytes are the font data; they are already in
    // PSRAM and are borrowed rather than copied. A file-backed face (a system font on the card)
    // is not supported here, since it would have to be read in full first.
    if (header_len >= 12 && s_record_open_diag) {
        s_open_diag.magic = be32(header);
        s_open_diag.num_tables = be16(header + 4);
    }
    if (header_len >= 4 && memcmp(header, "ttcf", 4) == 0) {
        ESP_LOGW(TAG, "TrueType Collection (ttcf) unsupported");
        open_diag_fail(TTF_OPEN_STAGE_TTC_UNSUPPORTED, 0, NULL, 0);
        return NULL;
    }
    if (header_len >= 4 && memcmp(header, "OTTO", 4) == 0) {
        if (font_mem == NULL) {
            ESP_LOGW(TAG, "CFF face is file-backed; only in-memory CFF is supported");
            open_diag_fail(TTF_OPEN_STAGE_CFF_FILE_UNSUPPORTED, 0, NULL, 0);
            return NULL;
        }
        uint32_t maxp_off = 0, maxp_len = 0;
        if (!find_sfnt_table(header, header_len, "maxp", &maxp_off, &maxp_len) ||
            maxp_len < 6 || (size_t)maxp_off + 6 > font_mem_len) {
            ESP_LOGW(TAG, "CFF face has no usable maxp table");
            open_diag_fail(TTF_OPEN_STAGE_MISSING_TABLE, 0, "maxp", 0);
            return NULL;
        }
        s_cur->f_cff = true;
        s_cur->f_data_borrowed = true;
        num_glyphs = be16(font_mem + maxp_off + 4);
        file_glyf_off = 0;
        file_glyf_len = 0;
        file_loca = NULL;
        file_loca_len = 0;
        work_loca_off = 0;
        work_glyf_off = 0;
        return (uint8_t*)font_mem;
    }
    if (header_len >= 12 && be16(header + 4) > 32) {
        ESP_LOGW(TAG, "SFNT table count %u exceeds 32-table header window", (unsigned)be16(header + 4));
        open_diag_fail(TTF_OPEN_STAGE_TOO_MANY_TABLES, 0, NULL, 0);
        return NULL;
    }

    const char* tags[] = { "cmap", "glyf", "head", "hhea", "hmtx", "loca", "maxp" };
    sfnt_table_t src[7];
    for (int i = 0; i < 7; i++) {
        memcpy(src[i].tag, tags[i], 4);
        if (memcmp(tags[i], "glyf", 4) == 0) {
            uint32_t glyf_len = 0;
            if (!find_sfnt_table(header, header_len, "glyf", &file_glyf_off, &glyf_len)) {
                // OTTO（CFF/OpenType）没有 glyf/loca，这套引擎只做 TrueType 轮廓；这里以前
                // 静默返回，装载失败时看不出是字体格式不对还是文件坏了。
                // An OTTO (CFF/OpenType) face has no glyf/loca and this engine only handles
                // TrueType outlines. This used to return silently, leaving a failed load
                // indistinguishable from a corrupt file.
                ESP_LOGW(TAG, "no glyf table: CFF/OpenType face unsupported");
                open_diag_fail(TTF_OPEN_STAGE_MISSING_TABLE, 0, "glyf", 0);
                return NULL;
            }
            file_glyf_len = glyf_len;
            src[i].offset = 0;
            src[i].length = TTF_GLYF_ARENA;
            continue;
        }
        if (!find_sfnt_table(
                header, header_len, tags[i], &src[i].offset, &src[i].length
            )) {
            ESP_LOGE(TAG, "missing table %.4s", tags[i]);
            open_diag_fail(TTF_OPEN_STAGE_MISSING_TABLE, 0, tags[i], 0);
            return NULL;
        }
    }

    uint32_t cursor = 12 + 7 * 16;
    uint32_t dst_off[7];
    uint32_t total = cursor;
    for (int i = 0; i < 7; i++) {
        dst_off[i] = total;
        total = align4(total + src[i].length);
    }

    uint8_t* data = heap_caps_calloc(1, total, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (data == NULL) {
        open_diag_fail(TTF_OPEN_STAGE_WORK_ALLOC_OOM, ENOMEM, NULL, total);
        return NULL;
    }

    put_be32(data, 0x00010000);
    put_be16(data + 4, 7);
    put_be16(data + 6, 64);
    put_be16(data + 8, 2);
    put_be16(data + 10, 32);

    int copy_order[7];
    int copy_count = 0;
    for (int i = 0; i < 7; i++) {
        uint8_t* rec = data + 12 + i * 16;
        memcpy(rec, src[i].tag, 4);
        put_be32(rec + 8, dst_off[i]);
        put_be32(rec + 12, src[i].length);
        if (memcmp(src[i].tag, "glyf", 4) == 0) continue;
        copy_order[copy_count++] = i;
    }
    // 按文件偏移升序抄表，确保 FAT/SD 全程前向顺序读，消除来回回退 seek。
    // Copy tables in ascending file-offset order so SD/FAT stays strictly forward sequential.
    for (int a = 1; a < copy_count; a++) {
        int key = copy_order[a];
        int b = a - 1;
        while (b >= 0 && src[copy_order[b]].offset > src[key].offset) {
            copy_order[b + 1] = copy_order[b];
            --b;
        }
        copy_order[b + 1] = key;
    }
    for (int k = 0; k < copy_count; k++) {
        int i = copy_order[k];
        if (!copy_table(data, dst_off[i], src[i].offset, src[i].length)) {
            open_diag_fail(TTF_OPEN_STAGE_COPY_TABLE_IO, errno, src[i].tag, src[i].length);
            heap_caps_free(data);
            return NULL;
        }
    }

    for (int i = 0; i < copy_count; i++) {
        const int k = copy_order[i];
        s_cur->f_layout_key = layout_hash_add(s_cur->f_layout_key, data + dst_off[k], src[k].length);
    }

    work_loca_off = dst_off[5];
    work_glyf_off = dst_off[1];
    file_loca_len = src[5].length;
    file_loca = heap_caps_malloc(file_loca_len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (file_loca == NULL) {
        open_diag_fail(TTF_OPEN_STAGE_LOCA_ALLOC_OOM, ENOMEM, "loca", file_loca_len);
        heap_caps_free(data);
        return NULL;
    }
    memcpy(file_loca, data + work_loca_off, file_loca_len);

    uint8_t* head = data + dst_off[2];
    loca_long = be16(head + 50) != 0;
    uint8_t* maxp = data + dst_off[6];
    num_glyphs = be16(maxp + 4);
    return data;
}

static uint32_t decode_utf8(const char** cursor) {
    const uint8_t* p = (const uint8_t*)*cursor;
    if (p[0] == 0) return 0;
    if (p[0] < 0x80) {
        *cursor += 1;
        return p[0];
    }
    if ((p[0] & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) {
        *cursor += 2;
        return ((uint32_t)(p[0] & 0x1F) << 6) | (p[1] & 0x3F);
    }
    if ((p[0] & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) {
        *cursor += 3;
        return ((uint32_t)(p[0] & 0x0F) << 12)
            | ((uint32_t)(p[1] & 0x3F) << 6)
            | (p[2] & 0x3F);
    }
    if ((p[0] & 0xF8) == 0xF0 && (p[1] & 0xC0) == 0x80
        && (p[2] & 0xC0) == 0x80 && (p[3] & 0xC0) == 0x80) {
        *cursor += 4;
        return ((uint32_t)(p[0] & 0x07) << 18)
            | ((uint32_t)(p[1] & 0x3F) << 12)
            | ((uint32_t)(p[2] & 0x3F) << 6)
            | (p[3] & 0x3F);
    }
    *cursor += 1;
    return 0xFFFD;
}

static int clamp_size(int size) {
    return size == TTF_SIZE_LARGE ? TTF_SIZE_LARGE : TTF_SIZE_SMALL;
}

static int size_to_px(int size) {
    return clamp_size(size) == TTF_SIZE_LARGE ? TTF_PIXEL_LARGE : TTF_PIXEL_SMALL;
}

static int clamp_px(int pixel_height) {
    if (pixel_height < 12) return 12;
    // 锁屏91em需要更高的原生栅格高度；仍小于8位缓存键上限。
    // The 91em lock count needs a taller native raster; stay below the byte-sized cache key limit.
    if (pixel_height > 160) return 160;
    return pixel_height;
}

/* ---- 字形缓存 / Glyph cache ---- */
// 各槽共享基础预算；大字库在连续空间充裕时允许跨页复用更多位图，单字上限不变。
// Slots share a base budget. Large streams may retain more bitmaps across pages without raising the per-glyph cap.
static ttf_glyph_budget_t s_glyph_budget;

static void cache_reset(void) {
    size_t n = ttf_glyph_cache_reset(&s_cur->f_glyphs, &s_glyph_budget);
    if (n > 0) {
        ESP_LOGI(TAG, "glyph cache dropped %u entries", (unsigned)n);
    }
}

// 本槽已经淘汰干净还是超预算，说明份额被别的槽占着；整体清一次。
// 让缓存反复回填，好过让整页插图解码失败。
// This slot is empty and we are still over budget, so another slot is holding it: drop them
// all. Refilling caches beats a page of illustrations that cannot be decoded.
static void cache_clear_all(void) {
    int keep = s_cur_index;
    for (int i = 0; i < TTF_SLOT_COUNT; i++) {
        if (!s_slots[i].f_ready || i == keep) continue;
        s_cur_index = i;
        s_cur = &s_slots[i];
        cache_reset();
    }
    s_cur_index = keep;
    s_cur = &s_slots[keep];
}

static void cache_reserve(size_t extra) {
    const size_t limit = s_slots[TTF_FONT_SLOT_SYSTEM].f_extra_glyphs ? TTF_STREAM_CACHE_LIMIT : TTF_CACHE_LIMIT;
    if (!ttf_glyph_cache_reserve(&s_cur->f_glyphs, &s_glyph_budget, extra, limit)) cache_clear_all();
}

static glyph_entry_t* cache_lookup(uint32_t codepoint, int size) {
    return ttf_glyph_cache_lookup(&s_cur->f_glyphs, codepoint, size, current_weight, s_stroke_adjust);
}

// 板级诊断钩子：固件把它接到 RTC 日志，宿主测试留空指针，字体层本身不依赖板级头文件。
// Board diagnostics hook: the firmware wires it to the RTC log while host tests keep it null, so
// the font layer does not depend on board headers.
static void (*s_glyph_failure_hook)(uint32_t, int, int, ttf_font_failure_t);
static uint32_t s_draw_glyph_failures;

void ttf_font_set_failure_hook(void (*fn)(uint32_t, int, int, ttf_font_failure_t)) {
    s_glyph_failure_hook = fn;
}

uint32_t ttf_font_draw_failures(void) {
    return s_draw_glyph_failures;
}

static bool slot_glyph_has_outline(const ttf_slot_t *slot, int gid);

// 少数字库给装饰符号分配了空轮廓。仅在缺字时补绘，保持一个源字符和一个字格。
// Some faces map ornaments to empty outlines. Supply missing forms only, preserving a single source cell.
static bool symbol_supported(uint32_t cp) {
    return cp==0x25c6 || cp==0x25c7 || cp==0x2500 || cp==0x2501 || cp==0x2550 ||
           cp==0x2726 || cp==0x2727 || (cp>=0x2160 && cp<=0x216b);
}

static bool symbol_needed(uint32_t cp, int gid) {
    return symbol_supported(cp) && (!gid || !slot_glyph_has_outline(s_cur, gid));
}

static void symbol_bitmap(uint8_t *dst, int em, uint32_t cp) {
    static const char *const roman[] = {"I","II","III","IV","V","VI","VII","VIII","IX","X","XI","XII"};
    const char *letters = cp >= 0x2160 && cp <= 0x216b ? roman[cp-0x2160] : NULL;
    const int count = letters ? (int)strlen(letters) : 0;
    const int stroke = em/16 + 1;
    for (int y=0; y<em; ++y) for (int x=0; x<em; ++x) {
        const int dx = abs(2*x+1-em), dy = abs(2*y+1-em);
        bool ink;
        if (letters) {
            const int i=x*count/em, mid=(2*i+1)*em/count;
            const int span=em*3/(4*count), h=em*3/4;
            const int u=2*x+1-mid, v=2*y+1-em;
            const int slope=h ? v*span/h : 0;
            if (letters[i]=='I') ink=abs(u)<=stroke || (dy>=h-2*stroke && abs(u)<=span && abs(u)<=em/3);
            else if (letters[i]=='V') ink=abs(abs(u)-(span-slope)/2)<=stroke;
            else ink=abs(abs(u)-abs(slope))<=stroke;
            ink=ink && dy<=h;
        } else if (cp==0x2500 || cp==0x2501) {
            const int weight=cp==0x2500 ? stroke : 2*stroke;
            ink=y>=(em-weight)/2 && y<(em-weight)/2+weight;
        } else if (cp==0x2550) ink=dy>=stroke && dy<3*stroke;
        else if (cp==0x2726 || cp==0x2727) {
            const int edge=em*4/5-dx-dy-2*(dx<dy?dx:dy);
            ink=edge>=0 && (cp==0x2726 || edge<3*stroke);
        } else {
            const int edge=em*4/5-dx-dy;
            ink=edge>=0 && (cp==0x25c6 || edge<3*stroke);
        }
        dst[y*em+x]=ink ? 255 : 0;
    }
}

// 全角空格保留字体指定的正步进；缺字或零宽时按当前字身留白，不借用缺字框的宽度。
// Keep a positive U+3000 advance, falling back to one em rather than the .notdef width.
static int metric_advance_px(uint32_t codepoint, int gid, int pixel_height, float scale) {
    if (symbol_needed(codepoint, gid)) return ttf_em_px(pixel_height);
    int advance = 0, lsb = 0;
    stbtt_GetGlyphHMetrics(&font_info, gid, &advance, &lsb);
    int px = (int)lroundf(advance * scale);
    if (codepoint == 0x3000 && (!gid || px <= 0)) return ttf_em_px(pixel_height);
    return px;
}

// 轮廓读取或光栅化失败时，仍从常驻 hmtx 读取步进宽度占位，避免整行后续已缓存字符向左塌缩。
// When outline reading or rasterization fails, still advance by the resident hmtx width so later cached glyphs do not collapse left.
static int fallback_advance_px(uint32_t codepoint, int pixel_height) {
    if (!font_ready) return 0;
    int gid = stbtt_FindGlyphIndex(&font_info, (int)codepoint);
    float scale = stbtt_ScaleForPixelHeight(&font_info, (float)pixel_height);
    int px = metric_advance_px(codepoint, gid, pixel_height, scale);
    return px > 0 ? px : 0;
}

static void note_glyph_failure(uint32_t codepoint, int gid, int pixel_height,
                               ttf_font_failure_t reason) {
    if (s_glyph_failure_hook != NULL) s_glyph_failure_hook(codepoint, gid, pixel_height, reason);
}

// 这些字符允许既没有轮廓也没有字宽；正文里的其它字符若两者皆无，说明这次取轮廓或打包
// 出了问题，不能当作正常字形缓存下来。
// These characters may legitimately have neither an outline nor an advance. Any other character
// with both missing means this outline read or pack went wrong and must not be cached as a glyph.
static bool blank_glyph_cp(uint32_t cp) {
    if (cp == 0x09 || cp == 0x0a || cp == 0x0d || cp == 0x20 || cp == 0xa0 ||
        cp == 0x1680 || cp == 0x202f || cp == 0x205f || cp == 0x3000 || cp == 0xfeff) {
        return true;
    }
    if (cp >= 0x2000 && cp <= 0x200f) return true;   // 空格与零宽连接符 / spaces and ZWJ/ZWNJ
    if (cp >= 0x2060 && cp <= 0x2064) return true;   // 词连接符与不可见运算符 / joiners and invisible operators
    if (cp >= 0xfe00 && cp <= 0xfe0f) return true;   // 变体选择符 / variation selectors
    if (cp >= 0xe0100 && cp <= 0xe01ef) return true; // 补充变体选择符 / variation selectors supplement
    return false;
}

static glyph_entry_t* rasterize_glyph(uint32_t codepoint, int pixel_height) {
    int gid = stbtt_FindGlyphIndex(&font_info, (int)codepoint);
    float scale = stbtt_ScaleForPixelHeight(&font_info, (float)pixel_height);
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    int width = 0, height = 0;
    // 全角空格只缓存步进，不绘制字体的缺字框或可见空格标记。
    // Cache only the U+3000 advance, never a missing-glyph box or visible space marker.
    int advance_px = metric_advance_px(codepoint, gid, pixel_height, scale);
    // 空包围盒且零字宽只对空白/格式字符成立。正文出现这种结果时先丢掉“已打包”记忆和
    // 4KB 块缓存重取一次轮廓；仍然如此就不进缓存，免得把一次坏读取永久钉在页面上。
    // An empty box with no advance only makes sense for blanks and format characters. On real
    // text, drop the packed memo and the 4 KB block cache and read the outline once more; if it
    // is still empty, leave it out of the cache so one bad read cannot pin the page.
    const bool symbol = symbol_needed(codepoint, gid);
    if (symbol) {
        width = height = advance_px;
        y0 = -ttf_em_ascender_px(pixel_height);
    }
    for (int attempt = 0; !symbol && codepoint != 0x3000 && attempt < 2; ++attempt) {
        if (!pack_glyph_tree(gid, NULL)) {
            note_glyph_failure(codepoint, gid, pixel_height, TTF_FONT_FAIL_READ);
            return NULL;
        }
        x0 = y0 = x1 = y1 = 0;
        stbtt_GetGlyphBitmapBox(&font_info, gid, scale, scale, &x0, &y0, &x1, &y1);
        width = x1 - x0;
        height = y1 - y0;
        if (width < 0) width = 0;
        if (height < 0) height = 0;
        if (width || height || advance_px || blank_glyph_cp(codepoint)) {
            if (attempt) note_glyph_failure(codepoint, gid, pixel_height, TTF_FONT_FAIL_RETRY_OK);
            break;
        }
        if (attempt) break;
        packed_root = -1;
        packed_weight = -1;
        io_reset();
    }
    if (!width && !height && !advance_px && !blank_glyph_cp(codepoint)) {
        note_glyph_failure(codepoint, gid, pixel_height, TTF_FONT_FAIL_EMPTY);
        static unsigned logged;
        if (logged < 32) {
            ++logged;
            ESP_LOGW(TAG, "glyph U+%04X gid=%d has no outline or advance; not cached",
                     (unsigned)codepoint, gid);
        }
        return NULL;
    }

    if (width > 1024 || height > 1024 || (size_t)width * height > TTF_CACHE_LIMIT / 2) return NULL;
    size_t bitmap_bytes = (size_t)width * (size_t)height;
    cache_reserve(bitmap_bytes + sizeof(glyph_entry_t));

    glyph_entry_t* entry = heap_caps_calloc(
        1, sizeof(*entry), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
    );
    if (entry == NULL) {
        note_glyph_failure(codepoint, gid, pixel_height, TTF_FONT_FAIL_ALLOC);
        return NULL;
    }

    if (bitmap_bytes > 0) {
        entry->bitmap = heap_caps_malloc(
            bitmap_bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
        );
        if (entry->bitmap == NULL) {
            heap_caps_free(entry);
            note_glyph_failure(codepoint, gid, pixel_height, TTF_FONT_FAIL_ALLOC);
            return NULL;
        }
        stb_glyph_result_t raster = STB_GLYPH_OK;
        if (symbol) symbol_bitmap(entry->bitmap, width, codepoint);
        else raster = stb_glyph_make_bitmap(&font_info, gid, scale, x0, y0, width, height, entry->bitmap);
        if (raster != STB_GLYPH_OK) {
            heap_caps_free(entry->bitmap);
            heap_caps_free(entry);
            note_glyph_failure(codepoint, gid, pixel_height,
                               raster == STB_GLYPH_NO_MEMORY ? TTF_FONT_FAIL_ALLOC : TTF_FONT_FAIL_EMPTY);
            return NULL;
        }
    }

    if (bitmap_bytes && s_stroke_adjust) {
        int pad=((s_stroke_adjust<0?-s_stroke_adjust:s_stroke_adjust)+15)/16;
        size_t adjusted_bytes = (size_t)(width + 2*pad) * (height + 2*pad);
        uint8_t *adjusted = heap_caps_malloc(adjusted_bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!adjusted) {
            heap_caps_free(entry->bitmap);
            heap_caps_free(entry);
            note_glyph_failure(codepoint, gid, pixel_height, TTF_FONT_FAIL_ALLOC);
            return NULL;
        }
        ttf_stroke_filter_fine(adjusted, entry->bitmap, width, height, pixel_height, s_stroke_adjust);
        heap_caps_free(entry->bitmap);
        entry->bitmap = adjusted;
        width += 2*pad; height += 2*pad; x0 -= pad; y0 -= pad;
        bitmap_bytes = adjusted_bytes;
        cache_reserve(bitmap_bytes + sizeof(*entry));
    }
    entry->codepoint = codepoint;
    entry->size = (uint8_t)pixel_height;
    entry->weight = (uint16_t)current_weight;
    entry->stroke = (int8_t)s_stroke_adjust;
    entry->width = (int16_t)width;
    entry->height = (int16_t)height;
    entry->left = (int16_t)x0;
    entry->top = (int16_t)(-y0);
    entry->advance_x = (int16_t)advance_px;
    entry->bitmap_bytes = bitmap_bytes;

    ttf_glyph_cache_insert(&s_cur->f_glyphs, &s_glyph_budget, entry);
    return entry;
}

static const glyph_entry_t* get_glyph(uint32_t codepoint, int pixel_height) {
    if (!font_ready) return NULL;
    pixel_height = clamp_px(pixel_height);
    if (bench_on) bench.glyphs++;
    glyph_entry_t* entry = cache_lookup(codepoint, pixel_height);
    if (entry != NULL) {
        if (bench_on) bench.hits++;
        return entry;
    }
    if (bench_on) bench.misses++;
    int64_t t0 = bench_on ? esp_timer_get_time() : 0;
    entry = rasterize_glyph(codepoint, pixel_height);
    if (bench_on) bench.raster_us += esp_timer_get_time() - t0;
    return entry;
}

/* ---- 绘制期的字体切换 / Faces during a draw ---- */

// 一行里可能混着几种字体：正文用书内字体，行内数字/引文用另一种。调用方在绘制前
// 交出这一行的切换点，绘制循环走到哪个字节就换哪套字体；行宽、字距、两端对齐的
// 算法一个字都不动，只有取字形的槽跟着变。
// A line may mix faces: body text in a book face, inline digits or quotes in another. The
// caller hands over this line's switch points before drawing; the glyph loop follows them.
// Line width, tracking and justification math are untouched -- only the slot changes.
static const ttf_run_t* s_draw_runs;
static size_t s_draw_run_count;

void ttf_draw_set_runs(const ttf_run_t* runs, size_t count) {
    s_draw_runs = (runs != NULL && count > 0) ? runs : NULL;
    s_draw_run_count = s_draw_runs != NULL ? count : 0;
    // 先站到首段的字体上：各绘制函数开头的 font_ready 判断看的就是当前槽。首段没装载
    // 就留在原地，绘制循环自己会按段跳过它。
    // Stand on the first run's face: the font_ready test at the top of each draw entry
    // checks the current slot. An unloaded first run is left alone and skipped by the loop.
    if (s_draw_runs != NULL && ttf_font_slot_ready(s_draw_runs[0].slot)) {
        ttf_font_select(s_draw_runs[0].slot);
    }
}

// 一行里的 run 很少（通常只有一个），线性看过去比二分更快也更好读。
// A line has few runs, usually one, so a linear walk beats a binary search.
static uint8_t run_slot_at(size_t offset) {
    uint8_t slot = s_draw_runs[0].slot;
    for (size_t i = 1; i < s_draw_run_count; ++i) {
        if (s_draw_runs[i].offset > offset) break;
        slot = s_draw_runs[i].slot;
    }
    return slot;
}

// 绘制循环每个字都调用，所以只在真的换槽时才动游标。没有 run 表时什么都不做，
// 保持单字体调用方的行为完全不变。
// Called once per glyph, so the cursor only moves on a real change. With no run table it
// does nothing, leaving single-face callers exactly as they were.
static inline void run_apply(size_t offset) {
    if (s_draw_runs == NULL) return;
    uint8_t slot = run_slot_at(offset);
    // 没装载成功的槽一律不选：否则循环会拿一张空字体去取字形。
    // Never select an unloaded slot, or the loop would look glyphs up in an empty face.
    if (slot != (uint8_t)s_cur_index && ttf_font_slot_ready(slot)) ttf_font_select(slot);
}

static ttf_bbox_entry_t *bbox_slot(unsigned gid);
static void warm_text_io(int pixel_height, const char* text, const char* end, bool measuring);

// 按 run 分段预热分块 IO：不同字体的块缓存是分开的，混在一起 flush 会串槽。
// Warm block IO per run: each face keeps its own block cache, and flushing them together
// would mix slots.
static void warm_runs(int pixel_height, const char* text, bool measuring) {
    const char* end = text + strlen(text);
    if (s_draw_runs == NULL) {
        warm_text_io(pixel_height, text, end, measuring);
        return;
    }
    for (size_t i = 0; i < s_draw_run_count; ++i) {
        const char* from = text + s_draw_runs[i].offset;
        const char* to = i + 1 < s_draw_run_count ? text + s_draw_runs[i + 1].offset : end;
        if (from >= end || to <= from) continue;
        if (to > end) to = end;
        ttf_font_select(s_draw_runs[i].slot);
        warm_text_io(pixel_height, from, to, measuring);
    }
}

static void warm_text_io(int pixel_height, const char* text, const char* end, bool measuring) {
    // CFF 没有 glyf 分块可预读：`file_loca` 是空的，照旧走下去会取到空表。
    // There are no glyf blocks to prefetch for CFF: `file_loca` is empty and the walk below
    // would index a null table.
    if (text == NULL || glyf_ram != NULL || cff_outline || exact_outline()) return;
    touch_n = 0;
    const char* cursor = text;
    uint32_t cps[TTF_GATHER_MAX];
    int seen = 0;
    pixel_height = clamp_px(pixel_height);
    while (cursor < end && *cursor != '\0' && seen < TTF_GATHER_MAX) {
        uint32_t cp = decode_utf8(&cursor);
        if (cp == 0) break;
        if (cp == 0x3000) continue;
        bool dup = false;
        for (int i = 0; i < seen; i++) {
            if (cps[i] == cp) {
                dup = true;
                break;
            }
        }
        if (dup) continue;
        cps[seen++] = cp;
        if (cache_lookup(cp, pixel_height) != NULL) continue;
        int gid = stbtt_FindGlyphIndex(&font_info, (int)cp);
        if (gid < 0 || gid >= num_glyphs) continue;
        // 度量只收集缺失的字框，绘制仍须轮廓；不要为一处缺失重读整行。
        // Measure only missing boxes; drawing still needs outlines. One miss must not warm the entire line.
        if (measuring) {
            const ttf_bbox_entry_t *box = bbox_slot((unsigned)gid);
            if (box->gid == gid && box->weight == (gvar_ready ? current_weight : wght_def)) continue;
        }
        io_touch(file_glyf_off + file_glyph_off(gid), file_glyph_len(gid));
        if (gvar_ready && current_weight != wght_def && gvar_glyph_off != NULL) {
            uint32_t a = gvar_glyph_off[gid];
            uint32_t b = gvar_glyph_off[gid + 1];
            if (b > a) {
                io_touch(file_gvar_off + gvar_data_array_off + a, b - a);
            }
        }
    }
    io_flush_touches();
}

static int measure_width(int pixel_height, const char* text) {
    int width = 0;
    float scale = stbtt_ScaleForPixelHeight(&font_info, (float)pixel_height);
    const char* cursor = text;
    while (*cursor != '\0') {
        run_apply((size_t)(cursor - text));
        uint32_t cp = decode_utf8(&cursor);
        const glyph_entry_t* glyph = cache_lookup(cp, pixel_height);
        if (glyph != NULL) {
            width += glyph->advance_x;
        } else {
            // 排版只需字宽；实际绘制时才读取轮廓并生成位图。/ Layout needs advances only; drawing loads outlines and rasterizes.
            int gid = stbtt_FindGlyphIndex(&font_info, (int)cp);
            width += metric_advance_px(cp, gid, pixel_height, scale);
        }
    }
    return width;
}

// 这两个查询问的是“系统字体”：主循环、设置页和书架都靠它们判断当前字体能否排这本书。
// 内嵌字体把游标借走时，这里必须仍然看 0 号槽。
// These two answer for the system face: the loop, settings and shelf ask whether the
// active face can set this book. While an embedded face owns the cursor, slot 0 is
// still the answer.
bool ttf_font_ready(void) {
    return s_slots[TTF_FONT_SLOT_SYSTEM].f_ready;
}

bool ttf_font_needs_reload(void) {
    const ttf_slot_t *sys = &s_slots[TTF_FONT_SLOT_SYSTEM];
    return sys->f_ready && sys->f_failed_length != 0;
}

uint64_t ttf_font_layout_key(void) {
    return s_slots[TTF_FONT_SLOT_SYSTEM].f_layout_key;
}

// 仅查常驻 loca 表判定非空白字形是否存在轮廓，不读卡；避免“有 cmap 映射但空轮廓”的符号消失。
// Check only the resident loca table for non-blank outlines without card I/O, catching blank mapped glyphs.
static bool slot_glyph_has_outline(const ttf_slot_t *slot, int gid) {
    if (slot->f_cff || slot->f_file_loca == NULL) return true;
    if (gid < 0 || gid >= slot->f_num_glyphs) return false;
    const size_t stride = slot->f_loca_long ? 4u : 2u;
    if ((size_t)(gid + 2) * stride > slot->f_file_loca_len) return false;
    const uint32_t a = slot->f_loca_long
        ? be32(slot->f_file_loca + (size_t)gid * 4u)
        : (uint32_t)be16(slot->f_file_loca + (size_t)gid * 2u) * 2u;
    const uint32_t b = slot->f_loca_long
        ? be32(slot->f_file_loca + (size_t)(gid + 1) * 4u)
        : (uint32_t)be16(slot->f_file_loca + (size_t)(gid + 1) * 2u) * 2u;
    return b > a;
}

bool ttf_font_has_text(const char *text) {
    const ttf_slot_t* sys = s_cur_index == TTF_PANEL_SLOT ? s_cur : &s_slots[TTF_FONT_SLOT_SYSTEM];
    if (!sys->f_ready || !text) return false;
    while (*text) {
        uint32_t cp = decode_utf8(&text);
        int gid = stbtt_FindGlyphIndex(&sys->f_font_info, (int)cp);
        if (!gid) return false;
        if (!blank_glyph_cp(cp) && !slot_glyph_has_outline(sys, gid)) return false;
    }
    return true;
}

// 字重是用户级设置，对每一套驻留字体都成立；写在当前槽上会让内嵌字体漏掉。
// Weight is a user-level setting that holds for every resident face; writing it on the
// current slot alone would miss the embedded ones.
void ttf_set_weight(int wght) {
    int w = clamp_weight(wght);
    for (int i = 0; i < TTF_SLOT_COUNT; i++) {
        s_slots[i].f_weight = w;
    }
    if (s_stashed_valid) {
        s_stashed_slot.f_weight = w;
    }
}

// Coverage adjustment also works for static TTF/CFF faces and embedded font slots.
// No extra face or full-page buffer is loaded; the shared glyph cache remains bounded.
void ttf_set_stroke_adjust_fine(int steps) {
    if(steps < -32)steps=-32;
    if(steps > 32)steps=32;
    if(s_stroke_adjust==steps)return;
    s_stroke_adjust=steps;cache_clear_all();
}
int ttf_get_stroke_adjust_fine(void) {return s_stroke_adjust;}
// 有界绘制用的临时值：只改当前笔画，不丢缓存。缓存条目本来就按笔画分别命中，
// 所以正文与加粗标题的字形可以同时驻留；调用方画完必须恢复原值。
// Temporary value for a bounded paint: it only changes the current stroke and keeps the cache.
// Entries are already keyed by stroke, so body and bold-title glyphs coexist; the caller must
// restore the previous value after painting.
void ttf_set_stroke_adjust_fine_scoped(int steps) {
    if(steps < -32)steps=-32;
    if(steps > 32)steps=32;
    s_stroke_adjust=steps;
}
void ttf_set_stroke_adjust(int level) {
    if(level < -2)level=-2;
    if(level > 2)level=2;
    ttf_set_stroke_adjust_fine(level*16);
}
int ttf_get_stroke_adjust(void) {return s_stroke_adjust/16;}

int ttf_get_weight(void) {
    return s_slots[TTF_FONT_SLOT_SYSTEM].f_weight;
}

int ttf_ascender(int size) {
    return ttf_ascender_px(size_to_px(size));
}

int ttf_ascender_px(int pixel_height) {
    if (!font_ready) return 0;
    pixel_height = clamp_px(pixel_height);
    return (int)lroundf(
        raw_ascent_units * stbtt_ScaleForPixelHeight(&font_info, (float)pixel_height)
    );
}

int ttf_em_px(int pixel_height) {
    if (!font_ready) return clamp_px(pixel_height);
    pixel_height = clamp_px(pixel_height);
    float scale = stbtt_ScaleForPixelHeight(&font_info, (float)pixel_height);
    float em_unit = stbtt_ScaleForMappingEmToPixels(&font_info, 1.f);
    if (!(scale > 0.f) || !(em_unit > 0.f)) return pixel_height;
    float em = scale / em_unit;
    if (!isfinite(em)) return pixel_height;
    int result = (int)lroundf(em);
    if (result < 1) return 1;
    return result > pixel_height ? pixel_height : result;
}

int ttf_em_ascender_px(int pixel_height) {
    if (!font_ready) return 0;
    pixel_height = clamp_px(pixel_height);
    int em = ttf_em_px(pixel_height);
    int hhea_asc = ttf_ascender_px(pixel_height);
    if (em >= pixel_height) return hhea_asc;
    int asc;
    if (s_cur->f_typo_ascent > 0) {
        float scale = stbtt_ScaleForPixelHeight(&font_info, (float)pixel_height);
        int typo_h = (int)lroundf((s_cur->f_typo_ascent - s_cur->f_typo_descent) * scale);
        asc = (int)lroundf(s_cur->f_typo_ascent * scale) + (em - typo_h) / 2;
    } else {
        int half_trim = hhea_asc - (pixel_height - em) / 2;
        int prop = (int)((int64_t)hhea_asc * em / pixel_height);
        asc = (half_trim + prop) / 2;
    }
    if (asc < 0) return 0;
    return asc > em ? em : asc;
}

int ttf_em_height_px(int em_size) {
    if (!font_ready) return clamp_px(em_size);
    if (em_size < 1) em_size = 1;
    if (em_size > 120) em_size = 120;
    float scale = stbtt_ScaleForPixelHeight(&font_info, 1.f);
    float em = stbtt_ScaleForMappingEmToPixels(&font_info, (float)em_size);
    return scale > 0 && isfinite(em / scale) ? clamp_px((int)lroundf(em / scale)) : clamp_px(em_size);
}

void ttf_font_cache_clear(void) {
    cache_reset();
    bbox_cache_reset(s_cur);
    packed_root = -1;
    packed_weight = -1;
    io_reset();
}

void ttf_bench_begin(void) {
    memset(&bench, 0, sizeof(bench));
    bench_on = true;
    bench_start_us = esp_timer_get_time();
}

void ttf_bench_end(ttf_bench_stats_t* out) {
    bench_on = false;
    bench.total_us = esp_timer_get_time() - bench_start_us;
    if (out != NULL) *out = bench;
}

static void abandon_font_source(void) {
    ttf_font_source_abandon(&s_cur->f_source);
}

// 只清“当前槽”。对外入口 ttf_font_unload() 永远作用于 0 号槽，见文件后半的字体槽一节。
// Clears the current slot only. The public ttf_font_unload() always acts on slot 0; see
// the font-slot section further down.
static void unload_here(void) {
    font_ready = false;
    cache_reset();
    bbox_cache_reset(s_cur);
    io_unmap();
    (void)ttf_block_cache_release(&s_cur->f_blocks);
    abandon_font_source();
    font_file_pos = UINT32_MAX;
    heap_caps_free(file_loca);
    file_loca = NULL;
    // 借来的字体字节属于槽的内存镜像，由 abandon_font_source 归还。
    // Borrowed face bytes belong to the slot's memory image and go back through
    // abandon_font_source.
    if (!font_data_borrowed) heap_caps_free(font_data);
    font_data = NULL;
    font_data_borrowed = false;
    cff_outline = false;
    reset_variation();
    packed_root = -1;
    packed_weight = -1;
    s_cur->f_retry_after_us = 0;
    s_cur->f_failed_offset = 0;
    s_cur->f_failed_length = 0;
    s_cur->f_file_size = 0;
    s_cur->f_layout_key = 0;
    s_cur->f_load_io_errno = 0;
    num_glyphs = 0;
    file_glyf_off = 0;
    file_glyf_len = 0;
    file_gvar_off = 0;
    file_gvar_len = 0;
    file_loca_len = 0;
    loca_long = false;
    raw_ascent_units = 0;
    memset(&font_info, 0, sizeof(font_info));
    memset(size_metrics, 0, sizeof(size_metrics));
}

static esp_err_t load_opened_font_opts(bool allow_table_map, bool prepare_blocks) {
    font_file_pos = UINT32_MAX;
    if (prepare_blocks) (void)ttf_block_cache_ensure(&s_cur->f_blocks);
    io_reset();
    io_unmap();

    uint8_t header[TTF_SFNT_HEADER_BYTES];
    errno = 0;
    if (!file_read_at(0, header, sizeof(header))) {
        open_diag_fail(TTF_OPEN_STAGE_HEADER_READ, errno, NULL, sizeof(header));
        abandon_font_source();
        return ESP_FAIL;
    }

    if (font_mem == NULL && font_fd >= 0) {
        // 在已打开的句柄上取长度，避免 FatFs 定位文件尾。/ Get the open file size without a FatFs seek to EOF.
        struct stat st = {0};
        errno = 0;
        if (fstat(font_fd, &st) != 0 || st.st_size < (off_t)sizeof(header) ||
            (uint64_t)st.st_size > UINT32_MAX) {
            open_diag_fail(TTF_OPEN_STAGE_HEADER_READ, errno ? errno : EINVAL, NULL, sizeof(header));
            abandon_font_source();
            return ESP_FAIL;
        }
        s_cur->f_file_size = (uint32_t)st.st_size;
    }

    s_cur->f_layout_key = layout_hash_add(14695981039346656037ULL, header, sizeof(header));
    font_data = build_working_font(header, sizeof(header));
    if (font_data == NULL) {
        abandon_font_source();
        ESP_LOGE(TAG, "build working font failed");
        return ESP_ERR_NO_MEM;
    }

    // CFF 没有 glyf 表，长度为零，不必去映射；临时锁屏流式打开跳过整表映射。
    // A CFF face has no glyf table; temporary stream-only opens skip whole-table maps.
    if (allow_table_map && file_glyf_len) {
        try_map_table(
            file_glyf_off, file_glyf_len, &glyf_ram, &glyf_ram_off, &glyf_ram_len, "glyf"
        );
    }

    load_variation(header, sizeof(header));
    if (allow_table_map && gvar_ready && file_gvar_len > 0) {
        try_map_table(
            file_gvar_off, file_gvar_len,
            &gvar_ram, &gvar_ram_off, &gvar_ram_len, "gvar"
        );
    }

    if (!stbtt_InitFont(&font_info, font_data, 0)) {
        open_diag_fail(TTF_OPEN_STAGE_STB_INIT_FAIL, 0, NULL, 0);
        io_unmap();
        heap_caps_free(file_loca);
        if (!font_data_borrowed) heap_caps_free(font_data);
        file_loca = NULL;
        font_data = NULL;
        abandon_font_source();
        ESP_LOGE(TAG, "stbtt_InitFont failed");
        return ESP_ERR_INVALID_RESPONSE;
    }

    int raw_ascent = 0, raw_descent = 0, raw_gap = 0;
    stbtt_GetFontVMetrics(&font_info, &raw_ascent, &raw_descent, &raw_gap);
    raw_ascent_units = raw_ascent;
    s_cur->f_typo_ascent = 0;
    s_cur->f_typo_descent = 0;
    // 读取 OS/2 排版上下界用于 1em 框内基线定位；缺失或与 hhea 一样虚高时自动退回几何估算。
    // Read OS/2 typographic bounds for baseline placement inside the 1em box; fall back when absent or bloated.
    uint32_t os2_off = 0, os2_len = 0;
    if (find_sfnt_table(header, sizeof(header), "OS/2", &os2_off, &os2_len) &&
        os2_len >= 72u && os2_off <= UINT32_MAX - 72u) {
        const uint32_t limit = font_mem != NULL ? (uint32_t)font_mem_len : s_cur->f_file_size;
        uint8_t os2_buf[4];
        if (os2_off + 72u <= limit && io_read_raw(os2_off + 68u, os2_buf, sizeof(os2_buf))) {
            int typo_asc = (int)(int16_t)be16(os2_buf);
            int typo_desc = (int)(int16_t)be16(os2_buf + 2);
            float em_unit = stbtt_ScaleForMappingEmToPixels(&font_info, 1.f);
            int upm = em_unit > 0.f ? (int)lroundf(1.f / em_unit) : 0;
            int typo_sum = typo_asc - typo_desc;
            if (upm > 0 && typo_asc > 0 && typo_desc <= 0 &&
                typo_sum >= upm * 8 / 10 && typo_sum <= upm * 11 / 10) {
                s_cur->f_typo_ascent = typo_asc;
                s_cur->f_typo_descent = typo_desc;
            }
        }
    }
    const int pixel_heights[2] = { TTF_PIXEL_SMALL, TTF_PIXEL_LARGE };
    for (int i = 0; i < 2; i++) {
        size_metrics[i].scale = stbtt_ScaleForPixelHeight(&font_info, (float)pixel_heights[i]);
        size_metrics[i].ascent = (int)lroundf(raw_ascent * size_metrics[i].scale);
    }

    font_ready = true;
    ESP_LOGI(
        TAG, "%s %s, %d glyphs, glyf %u KB%s, gvar %u KB%s, working %u KB",
        glyf_ram != NULL ? "mapped" : "stream",
        font_path, num_glyphs,
        (unsigned)(file_glyf_len / 1024), glyf_ram != NULL ? " ram" : "",
        (unsigned)(file_gvar_len / 1024), gvar_ram != NULL ? " ram" : "",
        (unsigned)((file_loca_len + TTF_GLYF_ARENA) / 1024)
    );
    return ESP_OK;
}

static esp_err_t load_memory_font(void) {
    // 内存镜像已可随机读取，不再复制 glyf/gvar 或分配读卡缓存；仍保留可写的字形工作区。
    // Resident bytes already support random access. Skip glyf/gvar copies and card buffers, keeping writable glyph scratch.
    return load_opened_font_opts(false, false);
}

/* ---- 字体槽 / Font slots ---- */

// 槽 0 是系统字体，只由 ttf_font_open* 重载；1..N 装书籍内嵌字体，按需打开。
// Slot 0 is the system face, reloaded only through ttf_font_open*; slots 1..N hold
// embedded book faces opened on demand.

// 这里清的是槽结构本身，包括只在装载时赋初值的文件游标、packed 记忆和字重。
// This clears the slot struct itself, including the file cursor, the packed-glyph memo
// and the weight that only get their initial values at load time.
static void slot_init(ttf_slot_t* s) {
    memset(s, 0, sizeof(*s));
    s->f_source.f_fd = -1;
    s->f_source.f_file_pos = UINT32_MAX;
    s->f_packed_root = -1;
    s->f_packed_weight = -1;
    s->f_weight = TTF_WGHT_DEF;
    s->f_wght_min = TTF_WGHT_MIN;
    s->f_wght_def = TTF_WGHT_DEF;
    s->f_wght_max = TTF_WGHT_MAX;
    bbox_cache_reset(s);
}

static bool s_slots_ready;

static void slot_restore(int index) {
    s_cur_index = index;
    s_cur = &s_slots[index];
}

void ttf_font_slots_init(void) {
    if (s_slots_ready) return;
    for (int i = 0; i < TTF_SLOT_COUNT; i++) {
        slot_init(&s_slots[i]);
    }
    slot_init(&s_stashed_slot);
    s_stashed_valid = false;
    s_slots_ready = true;
    slot_restore(TTF_FONT_SLOT_SYSTEM);
}

// 借游标去指定槽干活；返回原槽号，调用方负责还原。
// Lend the cursor to one slot; returns the previous index for the caller to restore.
static int slot_lend(int slot) {
    int keep = s_cur_index;
    s_cur_index = slot;
    s_cur = &s_slots[slot];
    return keep;
}

int ttf_font_select(int slot) {
    ttf_font_slots_init();
    int keep = s_cur_index;
    if ((slot >= 0 && slot < TTF_FONT_SLOTS) || (slot == TTF_PANEL_SLOT && s_slots[slot].f_ready)) {
        s_cur_index = slot;
        s_cur = &s_slots[slot];
    }
    return keep;
}

int ttf_font_selected(void) {
    return s_cur_index;
}

bool ttf_font_slot_ready(int slot) {
    return slot >= 0 && slot < TTF_FONT_SLOTS && s_slots[slot].f_ready;
}

bool ttf_font_slot_has_text(int slot, const char* text) {
    if (slot < 0 || slot >= TTF_FONT_SLOTS || text == NULL) return false;
    const ttf_slot_t* s = &s_slots[slot];
    if (!s->f_ready) return false;
    while (*text) {
        if (!stbtt_FindGlyphIndex(&s->f_font_info, (int)decode_utf8(&text))) return false;
    }
    return true;
}

static void unload_stashed(void) {
    if (!s_stashed_valid) return;
    ttf_slot_t *keep_cur = s_cur;
    int keep_idx = s_cur_index;
    // 暂存期间其字形占用已从共享预算扣除，卸载前加回以保持预算守恒。
    // Re-add the stashed glyph bytes before unload_here() debits them back out.
    s_glyph_budget.bytes += s_stashed_slot.f_glyphs.bytes;
    s_cur = &s_stashed_slot;
    s_cur_index = -1;
    unload_here();
    slot_init(&s_stashed_slot);
    s_stashed_valid = false;
    s_cur = keep_cur;
    s_cur_index = keep_idx;
}

void ttf_font_release_panel(void) {
    if (!s_slots_ready || !s_slots[TTF_PANEL_SLOT].f_ready) return;
    int keep = slot_lend(TTF_PANEL_SLOT);
    unload_here();
    slot_restore(keep == TTF_PANEL_SLOT ? TTF_FONT_SLOT_SYSTEM : keep);
}

// 对外入口永远拆系统字体：主循环和存储卡页说的都是“把当前字体放掉”，
// 不能让游标停在内嵌槽上时误伤书籍字体。
// The public entry always drops the system face: the loop and the card page mean the
// active face, and must not hit a book face just because the cursor sits there.
void ttf_font_unload(void) {
    ttf_font_slots_init();
    ttf_font_release_panel();
    int keep = slot_lend(TTF_FONT_SLOT_SYSTEM);
    unload_here();
    unload_stashed();
    s_cur_index = keep;
    s_cur = &s_slots[keep];
}

// 把**所有**槽的字形位图、扩展字框和分块缓冲还给堆，字体本身保持装载。阅读页开书前调用：
// 系统字体的缓存是 PSRAM 里最容易腾的一块，而书内字体要的正是这块地方；字体不动，
// 用到时按需重新缓存。
// Hand every slot's glyph bitmaps, extra boxes and block buffers back to the heap while keeping the faces
// loaded. The reader calls this before opening a book: the system face's cache is the easiest
// PSRAM to reclaim, and embedded faces need exactly that room. Faces stay put and re-cache on
// demand.
size_t ttf_font_cache_clear_all(void) {
    ttf_font_slots_init();
    int keep = s_cur_index;
    size_t freed = 0;
    for (int i = 0; i < TTF_SLOT_COUNT; i++) {
        s_cur_index = i;
        s_cur = &s_slots[i];
        freed += s_cur->f_glyphs.bytes;
        cache_reset();
        packed_root = -1;
        packed_weight = -1;
        freed += ttf_block_cache_release(&s_cur->f_blocks);
        freed += stream_boxes_release(s_cur);
    }
    if (s_stashed_valid) {
        ttf_glyph_budget_t stashed_budget = { .bytes = s_stashed_slot.f_glyphs.bytes };
        freed += s_stashed_slot.f_glyphs.bytes;
        (void)ttf_glyph_cache_reset(&s_stashed_slot.f_glyphs, &stashed_budget);
        s_stashed_slot.f_packed_root = -1;
        s_stashed_slot.f_packed_weight = -1;
        freed += ttf_block_cache_release(&s_stashed_slot.f_blocks);
        freed += stream_boxes_release(&s_stashed_slot);
    }
    s_cur_index = keep;
    s_cur = &s_slots[keep];
    return freed;
}

void ttf_font_close_embedded(void) {
    ttf_font_slots_init();
    int keep = s_cur_index;
    for (int i = TTF_FONT_SLOT_SYSTEM + 1; i < TTF_FONT_SLOTS; i++) {
        if (!s_slots[i].f_used) continue;
        s_cur_index = i;
        s_cur = &s_slots[i];
        unload_here();
        s_slots[i].f_used = false;
    }
    if (keep <= TTF_FONT_SLOT_SYSTEM || !s_slots[keep].f_used) {
        keep = TTF_FONT_SLOT_SYSTEM;
    }
    s_cur_index = keep;
    s_cur = &s_slots[keep];
}

static int open_embedded(uint8_t *data, size_t len, ttf_chunk_image_t *image, const char *label) {
    ttf_font_slots_init();
    if ((!data && !image) || len < 64 || len > UINT32_MAX) {
        ttf_chunk_image_free(image);
        if (data != NULL) heap_caps_free(data);
        return -1;
    }

    int slot = -1;
    for (int i = TTF_FONT_SLOT_SYSTEM + 1; i < TTF_FONT_SLOTS; i++) {
        if (!s_slots[i].f_used) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        ttf_chunk_image_free(image);
        heap_caps_free(data);
        return -1;
    }

    int keep = slot_lend(slot);
    unload_here();   // 槽里可能还留着上一本书的字形 / the slot may hold a previous book
    s_slots[slot].f_used = true;
    font_fd = -1;
    font_mem = data;
    font_mem_len = (uint32_t)len;
    font_mem_owned = data != NULL;
    s_cur->f_source.f_chunks = image;
    s_cur->f_file_size = (uint32_t)len;
    if (label != NULL) {
        strlcpy(font_path, label, sizeof(font_path));
    }

    esp_err_t err = ensure_work() ? load_memory_font() : ESP_ERR_NO_MEM;
    if (err != ESP_OK) {
        // 顺带把 data 还掉，失败后调用方不必再管这块内存。
        // This also hands back data, so the caller owns nothing after a failure.
        unload_here();
        s_slots[slot].f_used = false;
        slot = -1;
    }
    s_cur_index = keep;
    s_cur = &s_slots[keep];
    return slot;
}

int ttf_font_open_mem(uint8_t *data, size_t len, const char *label) {
    return open_embedded(data, len, NULL, label);
}

int ttf_font_open_chunks(ttf_chunk_image_t *image, const char *label) {
    return open_embedded(NULL, image ? image->bytes : 0, image, label);
}

// 系统字体永远住在 0 号槽。这两个入口把游标借过去再还回来，免得设置页换系统字体
// 时踩掉正在用的内嵌槽。
// The system face always lives in slot 0. These entries lend the cursor and restore it,
// so reloading the system face never clobbers a live embedded slot.
static esp_err_t open_builtin_here(void) {
    unload_here();
    if (!ensure_work()) return ESP_ERR_NO_MEM;

    font_fd = -1;
    strlcpy(font_path, TTF_FONT_BUILTIN, sizeof(font_path));
#if MOGO_PACKED_BUILTIN_TTF
    s_cur->f_file_size = builtin_font_size();
    if (!s_cur->f_file_size) return ESP_FAIL;
    s_cur->f_source.f_packed_builtin = true;
    ESP_LOGI(TAG, "using builtin (%u KB)", (unsigned)(s_cur->f_file_size / 1024));
    return load_opened_font_opts(false, false);
#else
    font_mem = builtin_ttf_start;
    font_mem_len = (uint32_t)(builtin_ttf_end - builtin_ttf_start);
    font_mem_owned = false;
    ESP_LOGI(TAG, "using builtin (%u KB)", (unsigned)(font_mem_len / 1024));
    return load_memory_font();
#endif
}

static void log_open_diag_failure(void) {
    ESP_LOGW(TAG, "[DIAG/FONT_OPEN] stage=%s errno=%d io=%d size=%lu tables=%u magic=%08lx "
             "tag=%s need=%lu psram_max=%lu path=%.96s",
             ttf_font_open_stage_name(s_open_diag.stage), s_open_diag.err_no,
             (int)s_open_diag.io_error, (unsigned long)s_open_diag.file_size,
             (unsigned)s_open_diag.num_tables, (unsigned long)s_open_diag.magic,
             s_open_diag.missing_tag[0] ? s_open_diag.missing_tag : "none",
             (unsigned long)s_open_diag.need_bytes, (unsigned long)s_open_diag.largest_psram,
             s_open_diag.path);
}

static esp_err_t open_path_here_opts(const char* path, bool allow_table_map, bool allow_fallback, bool prepare_blocks) {
    if (ttf_font_path_is_builtin(path)) {
        return open_builtin_here();
    }

    s_open_io_error = false;
    open_diag_begin(path);
    char prev[TTF_FONT_PATH_MAX];
    strlcpy(prev, font_path, sizeof(prev));
    bool had = font_ready;
    bool prev_file = had && !ttf_font_path_is_builtin(prev);

    unload_here();
    if (!ensure_work()) {
        open_diag_fail(TTF_OPEN_STAGE_WORK_OOM, ENOMEM, NULL, sizeof(ttf_work_t));
        s_record_open_diag = false;
        log_open_diag_failure();
        return ESP_ERR_NO_MEM;
    }

    font_fd = open_font_file(path);
    if (font_fd < 0) {
        s_record_open_diag = false;
        log_open_diag_failure();
        ESP_LOGW(TAG, "TTF missing: %s", path);
        if (!allow_fallback) return ESP_ERR_NOT_FOUND;
        if (prev_file) {
            font_fd = try_open_path(prev);
            if (font_fd >= 0) return load_opened_font_opts(allow_table_map, prepare_blocks);
        }
        return open_builtin_here() == ESP_OK ? ESP_ERR_NOT_FOUND : ESP_FAIL;
    }

    esp_err_t err = load_opened_font_opts(allow_table_map, prepare_blocks);
    s_record_open_diag = false;
    if (err != ESP_OK) {
        log_open_diag_failure();
        if (!allow_fallback) {
            unload_here();
            return err;
        }
        if (prev_file && strcmp(prev, path) != 0) {
            unload_here();
            font_fd = try_open_path(prev);
            if (font_fd >= 0 && load_opened_font_opts(allow_table_map, prepare_blocks) == ESP_OK) return err;
        }
        return open_builtin_here() == ESP_OK ? err : ESP_FAIL;
    }
    return ESP_OK;
}

static esp_err_t open_path_here(const char* path) {
    return open_path_here_opts(path, true, true, true);
}

esp_err_t ttf_font_open_builtin(void) {
    ttf_font_slots_init();
    ttf_font_release_panel();
    int keep = slot_lend(TTF_FONT_SLOT_SYSTEM);
    esp_err_t err = open_builtin_here();
    s_cur_index = keep;
    s_cur = &s_slots[keep];
    return err;
}

esp_err_t ttf_font_open(const char* path) {
    ttf_font_slots_init();
    ttf_font_release_panel();
    int keep = slot_lend(TTF_FONT_SLOT_SYSTEM);
    esp_err_t err = open_path_here(path);
    s_cur_index = keep;
    s_cur = &s_slots[keep];
    return err;
}

esp_err_t ttf_font_open_stream(const char* path) {
    ttf_font_slots_init();
    ttf_font_release_panel();
    int keep = slot_lend(TTF_FONT_SLOT_SYSTEM);
    esp_err_t err = open_path_here_opts(path, false, true, true);
    s_cur_index = keep;
    s_cur = &s_slots[keep];
    return err;
}

bool ttf_font_retry_source(void) {
    ttf_slot_t *live = &s_slots[TTF_FONT_SLOT_SYSTEM];
    if (!ttf_font_needs_reload() || esp_timer_get_time() < live->f_retry_after_us) return false;
    // 旧句柄不再参与绘制，先释放它的 TF 文件名额，仍保留旧槽和位图。
    // Retire the failed handle before borrowing a TF file slot; the old face and bitmaps remain live.
    ttf_font_source_abandon(&live->f_source);
    ttf_slot_t *candidate = heap_caps_calloc(1, sizeof(*candidate), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!candidate) {
        live->f_retry_after_us = esp_timer_get_time() + TTF_RECOVERY_RETRY_US;
        return false;
    }
    const int keep = s_cur_index;
    slot_init(candidate);
    s_cur = candidate;
    s_cur_index = TTF_FONT_SLOT_SYSTEM;
    esp_err_t err = open_path_here_opts(live->f_path, false, false, false);
    const bool same_layout = candidate->f_layout_key == live->f_layout_key;
    bool transient = s_open_io_error || candidate->f_load_io_errno || s_open_diag.err_no == ENOMEM ||
        (same_layout && live->f_gvar_ready && !candidate->f_gvar_ready);
    if (err == ESP_OK && same_layout &&
        (uint64_t)live->f_failed_offset + live->f_failed_length > candidate->f_file_size) err = ESP_FAIL;
    if (err == ESP_OK && !transient && same_layout) {
        // 同一布局先确认原失败区段可读；避免坏扇区让主循环不断换槽整刷。
        // Probe the failed range for the same layout, so an unreadable sector cannot cause repeated commits and redraws.
        uint8_t probe[256];
        for (uint32_t done = 0; done < live->f_failed_length;) {
            uint32_t len = live->f_failed_length - done;
            if (len > sizeof(probe)) len = sizeof(probe);
            if (!io_read_raw(live->f_failed_offset + done, probe, len)) {
                transient = true;
                break;
            }
            done += len;
        }
    }
    const bool committed = err == ESP_OK && !transient;
    if (committed) {
        if (candidate->f_gvar_ready) {
            int weight = live->f_weight;
            if (weight < candidate->f_wght_min) weight = candidate->f_wght_min;
            if (weight > candidate->f_wght_max) weight = candidate->f_wght_max;
            candidate->f_weight = weight;
        }
        // 只交接缓冲区，不带旧文件块或预读请求。/ Transfer storage only, never old blocks or pending reads.
        candidate->f_blocks = live->f_blocks;
        ttf_block_cache_reset(&candidate->f_blocks);
        memset(&live->f_blocks, 0, sizeof(live->f_blocks));
        s_cur = live;
        unload_here();
        *live = *candidate;
    } else {
        unload_here();
        live->f_retry_after_us = esp_timer_get_time() +
            (transient ? TTF_RECOVERY_RETRY_US : TTF_RECOVERY_INVALID_RETRY_US);
    }
    slot_restore(keep);
    heap_caps_free(candidate);
    return committed;
}

static bool panel_matches(const char *path) {
    const ttf_slot_t *panel = &s_slots[TTF_PANEL_SLOT];
    return panel->f_ready && !panel->f_failed_length && !strcmp(panel->f_path, path);
}

void ttf_font_prepare_panel(const char *path) {
    ttf_font_slots_init();
    if (ttf_font_path_is_builtin(path) || (ttf_font_ready() && !strcmp(ttf_font_path(), path))) {
        ttf_font_release_panel();
        return;
    }
    if (panel_matches(path)) return;
    ttf_font_release_panel();
    // 余量不足就保持原字体；按需流式读轮廓，不映射大表，也不改正文的打开诊断。
    // Under pressure keep the live face. Stream outlines without mapping large tables or replacing reader diagnostics.
    if (heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) < TTF_STASH_RESERVE) return;
    const int keep = slot_lend(TTF_PANEL_SLOT);
    const ttf_font_open_diag_t diag = s_open_diag;
    const bool io_error = s_open_io_error;
    (void)open_path_here_opts(path, false, false, false);
    s_open_diag = diag;
    s_open_io_error = io_error;
    slot_restore(keep);
}

bool ttf_font_select_panel(const char *path) {
    ttf_font_select(TTF_FONT_SLOT_SYSTEM);
    if (ttf_font_path_is_builtin(path)) return false;
    if (ttf_font_ready() && !strcmp(ttf_font_path(), path)) return true;
    if (!panel_matches(path)) return false;
    slot_lend(TTF_PANEL_SLOT);
    return true;
}

esp_err_t ttf_font_push_stream(const char* path, bool* stashed) {
    ttf_font_release_panel();
    if (stashed != NULL) *stashed = false;
    ttf_font_slots_init();
    int keep = slot_lend(TTF_FONT_SLOT_SYSTEM);
    const bool can_stash = !s_stashed_valid && s_slots[TTF_FONT_SLOT_SYSTEM].f_ready &&
        heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) >= TTF_STASH_RESERVE;
    esp_err_t err;
    if (can_stash) {
        s_stashed_slot = s_slots[TTF_FONT_SLOT_SYSTEM];
        s_stashed_valid = true;
        if (s_glyph_budget.bytes >= s_stashed_slot.f_glyphs.bytes) {
            s_glyph_budget.bytes -= s_stashed_slot.f_glyphs.bytes;
        } else {
            s_glyph_budget.bytes = 0;
        }
        slot_init(&s_slots[TTF_FONT_SLOT_SYSTEM]);
        err = open_path_here_opts(path, false, false, true);
        if (err == ESP_OK) {
            if (stashed != NULL) *stashed = true;
        } else {
            // 临时字体打开失败时清理半成品并完整恢复原 0 号槽。
            // Clean up any partial load and restore slot 0 intact on failure.
            (void)ttf_font_pop_stashed();
        }
    } else {
        err = open_path_here_opts(path, false, true, true);
    }
    slot_restore(keep);
    return err;
}

bool ttf_font_pop_stashed(void) {
    ttf_font_slots_init();
    if (!s_stashed_valid) return false;
    int keep = slot_lend(TTF_FONT_SLOT_SYSTEM);
    unload_here();
    s_slots[TTF_FONT_SLOT_SYSTEM] = s_stashed_slot;
    s_glyph_budget.bytes += s_slots[TTF_FONT_SLOT_SYSTEM].f_glyphs.bytes;
    slot_init(&s_stashed_slot);
    s_stashed_valid = false;
    slot_restore(keep);
    return true;
}

bool ttf_font_open_io_error(void) {
    return s_open_io_error;
}

esp_err_t ttf_font_init(void) {
    ttf_font_slots_init();
    if (ttf_font_ready()) return ESP_OK;
    const char* path = app_settings_font_path();
    if (ttf_font_path_is_builtin(path)) {
        return ttf_font_open_builtin();
    }
    esp_err_t err = ttf_font_open(path);
    if (err != ESP_OK && ttf_font_ready()) return ESP_OK;
    return err;
}

void ttf_measure_line(int size, const char* text, int* above, int* below) {
    ttf_measure_line_px(size_to_px(size), text, above, below);
}

// 只为逐字测量的流式文件尝试一次。清理前不反复申请，不挤占最后的连续工作区。
// Try once per trim cycle for streamed scalar measurements, leaving contiguous working space.
static void stream_boxes_prepare(void) {
    if (s_cur->f_boxes_tried || s_cur->f_failed_length) return;
    s_cur->f_boxes_tried = true;
    const unsigned caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    const size_t largest = heap_caps_get_largest_free_block(caps);
    if (largest >= sizeof(ttf_stream_boxes_t) + TTF_MAP_RESERVE) {
        s_cur->f_stream_boxes = heap_caps_malloc(sizeof(ttf_stream_boxes_t), caps);
        if (!s_cur->f_stream_boxes) return;
    } else {
        // 大型静态正文改用精读后不再使用 128 KiB 文件块。缩小并移交原缓冲；
        // 已清理时，只有原块预算仍放得下才改为直接申请 80 KiB。失败保留原块和索引。
        // Exact reads on large static system faces replace the 128 KiB block store. Shrink and transfer
        // it, or after a trim admit 80 KiB only if the normal store would fit. Failure keeps blocks intact.
        const size_t block_bytes = TTF_IO_BLOCK * TTF_IO_SLOTS;
        _Static_assert(sizeof(ttf_stream_boxes_t) <= TTF_IO_BLOCK * TTF_IO_SLOTS, "bounds must fit block budget");
        if (s_cur_index != TTF_FONT_SLOT_SYSTEM || font_fd < 0 || file_glyf_len <= TTF_MAP_MAX ||
            gvar_ready || touch_n || largest < block_bytes) return;
        ttf_block_cache_t *blocks = &s_cur->f_blocks;
        ttf_stream_boxes_t *boxes = heap_caps_realloc(blocks->f_io_data, sizeof(*boxes), caps);
        if (!boxes) return;
        blocks->f_io_data = NULL;
        ttf_block_cache_reset(blocks);
        s_cur->f_stream_boxes = boxes;
    }
    memset(s_cur->f_stream_boxes, 0xff, sizeof(ttf_stream_boxes_t));
    s_cur->f_extra_glyphs = file_glyf_len > TTF_MAP_MAX && largest >= TTF_MAP_MAX;
}

static ttf_bbox_entry_t *bbox_slot(unsigned gid) {
    if (!s_cur->f_stream_boxes) return &s_cur->f_bbox[gid & TTF_BBOX_CACHE_MASK];
    ttf_bbox_entry_t *set = (*s_cur->f_stream_boxes)[gid % TTF_BOX_SETS];
    for (unsigned i = 0; i < TTF_BOX_WAYS; ++i)
        if (set[i].gid < 0 || (unsigned)set[i].gid == gid) return &set[i];
    // 主组满后才会在备用组留项；清理时两组一起失效。非默认字重查两张表，尽量避免冲突重读。
    // Only a full primary spills to the alternate set; both reset together. Avoid re-reading two tables on collisions.
    if (gvar_ready && current_weight != wght_def && file_glyf_len > TTF_MAP_MAX) {
        const unsigned other = (gid + 1u + 2u * (gid / TTF_BOX_SETS)) % TTF_BOX_SETS;
        ttf_bbox_entry_t *alt = (*s_cur->f_stream_boxes)[other];
        for (unsigned i = 0; i < TTF_BOX_WAYS; ++i)
            if (alt[i].gid < 0 || (unsigned)alt[i].gid == gid) return &alt[i];
    }
    return &set[(gid / TTF_BOX_SETS) % TTF_BOX_WAYS];
}

// 行高与标点共用的字框度量：与 rasterize_glyph 共用同一份打包/重试/笔画扩展口径，
// 并按槽缓存字形原始包围盒，避免二分适配字号和页面重绘时反复打包与读卡。
// Shared line and punctuation bounds matching rasterize_glyph's pack, retry and stroke-pad math,
// with a per-slot raw-bbox cache to avoid repeated outline packing and card reads during size fitting.
static bool measure_glyph_box(uint32_t codepoint, int pixel_height, int* top_out, int* under_out, int *edges,
                              const uint8_t *root_delta) {
    if (!font_ready) return false;
    if (codepoint == 0x3000) {
        if (edges) edges[0] = edges[1] = 0;
        *top_out = *under_out = 0;
        return true;
    }
    const glyph_entry_t *cached = cache_lookup(codepoint, pixel_height);
    if (!cached && (cff_outline || (symbol_supported(codepoint) &&
        symbol_needed(codepoint, stbtt_FindGlyphIndex(&font_info, (int)codepoint)))))
        cached = get_glyph(codepoint, pixel_height);
    if (cached) {
        if (edges) { edges[0] = cached->left; edges[1] = cached->left + cached->width; }
        *top_out = cached->top;
        *under_out = (int)cached->height - cached->top;
        return true;
    }
    if (cff_outline) return false;
    int gid = stbtt_FindGlyphIndex(&font_info, (int)codepoint);
    float scale = stbtt_ScaleForPixelHeight(&font_info, (float)pixel_height);
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    int width = 0, height = 0;
    int advance = 0, lsb = 0;
    int advance_px = 0;
    const int16_t weight_key = (int16_t)(gvar_ready ? current_weight : wght_def);
    ttf_bbox_entry_t *slot = gid >= 0 ? bbox_slot((unsigned)gid) : NULL;
    const bool hit = slot && slot->gid == gid && slot->weight == weight_key;
    const bool static_header = !gvar_ready || current_weight == wght_def;
    for (int attempt = 0; ; ++attempt) {
        int ix0 = 0, iy0 = 0, ix1 = 0, iy1 = 0;
        bool has_box = false;
        x0 = y0 = x1 = y1 = 0;
        if (hit) {
            ix0 = slot->x0; iy0 = slot->y0; ix1 = slot->x1; iy1 = slot->y1;
            has_box = slot->has_box;
            advance = slot->advance;
        } else {
            if (static_header && gid >= 0 && gid < num_glyphs) {
                uint32_t glen = file_glyph_len(gid);
                if (glen >= 10) {
                    uint8_t hdr[10];
                    const uint8_t *box = NULL;
#if MOGO_PACKED_BUILTIN_TTF
                    if (s_cur->f_source.f_packed_builtin) box = builtin_font_box(gid);
#endif
                    if (!box) {
                        if (!file_read_at(file_glyf_off + file_glyph_off(gid), hdr, sizeof(hdr))) return false;
                        box = hdr + 2;
                    }
                    ix0 = (int16_t)be16(box);
                    iy0 = (int16_t)be16(box + 2);
                    ix1 = (int16_t)be16(box + 4);
                    iy1 = (int16_t)be16(box + 6);
                    has_box = true;
                } else if (glen > 0) {
                    if (!pack_glyph_tree(gid, NULL)) return false;
                    has_box = stbtt_GetGlyphBox(&font_info, gid, &ix0, &iy0, &ix1, &iy1) != 0;
                }
            } else {
                if (!pack_glyph_tree(gid, attempt ? NULL : root_delta)) return false;
                has_box = stbtt_GetGlyphBox(&font_info, gid, &ix0, &iy0, &ix1, &iy1) != 0;
            }
            stbtt_GetGlyphHMetrics(&font_info, gid, &advance, &lsb);
        }
        // 冷读与缓存命中共用相同的像素取整；仅冷读异常空字形时重试一次。
        // Round cold and cached bounds identically; retry unexpected empty glyphs only on a cold read.
        if (has_box) {
            x0 = (int)floorf((float)ix0 * scale);
            y0 = (int)floorf((float)(-iy1) * scale);
            x1 = (int)ceilf((float)ix1 * scale);
            y1 = (int)ceilf((float)(-iy0) * scale);
        }
        width = x1 > x0 ? x1 - x0 : 0;
        height = y1 > y0 ? y1 - y0 : 0;
        advance_px = (int)lroundf(advance * scale);
        if (!width && !height && !advance_px && !blank_glyph_cp(codepoint)) {
            if (hit || attempt) return false;
            packed_root = packed_weight = -1;
            io_reset();
            continue;
        }
        if (!hit && slot && advance >= 0 && advance <= UINT16_MAX) {
            slot->gid = gid;
            slot->weight = weight_key;
            slot->x0 = (int16_t)ix0;
            slot->y0 = (int16_t)iy0;
            slot->x1 = (int16_t)ix1;
            slot->y1 = (int16_t)iy1;
            slot->advance = (uint16_t)advance;
            slot->has_box = has_box ? 1u : 0u;
        }
        break;
    }
    if (width > 1024 || height > 1024 || (size_t)width * (size_t)height > TTF_CACHE_LIMIT / 2) return false;
    if ((size_t)width * (size_t)height > 0 && s_stroke_adjust != 0) {
        int pad = ((s_stroke_adjust < 0 ? -s_stroke_adjust : s_stroke_adjust) + 15) / 16;
        height += 2 * pad;
        y0 -= pad;
        x0 -= pad;
        x1 += pad;
    }
    if (edges) { edges[0] = x0; edges[1] = x1; }
    int top = -y0;
    *top_out = top;
    *under_out = height - top;
    return true;
}

static bool measure_glyph_vertical(uint32_t cp, int px, int *top, int *under) {
    return measure_glyph_box(cp, px, top, under, NULL, NULL);
}

bool ttf_horizontal_ink_px(int pixel_height, uint32_t cp, int edges[2]) {
    int top, under;
    return edges && measure_glyph_box(cp, clamp_px(pixel_height), &top, &under, edges, NULL) && edges[1] > edges[0];
}

static bool can_warm_bounds(void) {
    if (!font_ready || font_fd < 0 || s_draw_runs ||
        file_glyf_len <= TTF_MAP_MAX || s_cur->f_failed_length || touch_n) return false;
    stream_boxes_prepare();
    return s_cur->f_stream_boxes != NULL;
}

static bool warm_sorted_bounds(int pixel_height, const uint32_t *codepoints, const uint32_t *pending, unsigned n) {
    pixel_height = clamp_px(pixel_height);
    for (unsigned i = 0; i < n; ++i) {
        // 不为预读淘汰现有字框；沿用逐字测量的校验、取整和读错恢复。
        // Never evict a box for speculation. Keep scalar validation, rounding and read recovery.
        if (bbox_slot(pending[i] >> 16)->gid >= 0) continue;
        int top, under;
        measure_glyph_vertical(codepoints[pending[i] & 0xffffu], pixel_height, &top, &under);
        if (s_cur->f_failed_length) return false;
    }
    return true;
}

// 非默认字重需要真实变体字框。先顺序暂存一批 gvar，再同序读 glyf，避免逐字在两张大表之间往返。
// Non-default weights need varied bounds. Stage gvar in glyph order, then read glyf in the same order to avoid per-glyph table seeks.
static bool warm_variable_bounds(int px, const uint32_t *cps, const uint32_t *pending, unsigned n) {
    _Static_assert(TTF_GVAR_SLICE_MAX <= TTF_IO_RUN_MAX * TTF_IO_BLOCK, "one variation must fit");
    uint8_t *scratch = s_cur->f_blocks.f_io_run_buf;

    for (unsigned first = 0; first < n;) {
        unsigned end = first;
        size_t used = 0;
        while (end < n) {
            const int gid = pending[end] >> 16;
            const uint32_t bytes = variation_size(gid);
            if (bytes > TTF_IO_RUN_MAX * TTF_IO_BLOCK - used) break;
            if (bytes && !read_variation(gid, scratch + used, bytes, true)) return false;
            used += bytes;
            ++end;
        }
        // 度量不触发连续块预取；无论字框冲突、命中或复合字形，都按原切片长度推进。
        // Measurement never flushes block runs. Advance by the staged length even on conflicts, hits or composites.
        used = 0;
        for (; first < end; ++first) {
            const int gid = pending[first] >> 16;
            if (bbox_slot((unsigned)gid)->gid < 0) {
                int top, under;
                measure_glyph_box(cps[pending[first] & 0xffffu], px, &top, &under, NULL, scratch + used);
                if (s_cur->f_failed_length) return false;
            }
            used += variation_size(gid);
        }
    }
    return true;
}

bool ttf_warm_bounds_px(int pixel_height, const uint32_t *codepoints, size_t count) {
    if (!codepoints || count > TTF_PREFETCH_MAX || !can_warm_bounds()) return false;
    // 精读不使用分块预取队列。借其空闲数组按 loca 顺序插入，每个字形只保留一个码点索引。
    // Exact reads bypass block prefetch. Borrow its idle array, sorting one codepoint index per glyph in loca order.
    uint32_t *pending = s_cur->f_blocks.f_touch_blocks;
    const bool variable = gvar_ready && current_weight != wght_def;
    if (variable && !s_cur->f_blocks.f_io_run_buf) return false;
    pixel_height = clamp_px(pixel_height);
    unsigned n = 0;
    for (unsigned i = 0; i < count; ++i) {
        if (codepoints[i] == 0x3000) continue;
        int gid = stbtt_FindGlyphIndex(&font_info, (int)codepoints[i]);
        if (gid <= 0 || gid >= num_glyphs || bbox_slot((unsigned)gid)->gid >= 0) continue;
        if (variable && cache_lookup(codepoints[i], pixel_height)) continue;
        unsigned j = n;
        while (j && (pending[j - 1] >> 16) > (unsigned)gid) --j;
        if (j && (pending[j - 1] >> 16) == (unsigned)gid) continue;
        memmove(pending + j + 1, pending + j, (n - j) * sizeof(*pending));
        pending[j] = ((unsigned)gid << 16) | i;
        ++n;
    }
    if (variable) return warm_variable_bounds(pixel_height, codepoints, pending, n);
    return warm_sorted_bounds(pixel_height, codepoints, pending, n);
}

// 一次处理一个不超过 2 KiB 的 UTF-8 叶。静态轮廓精读绕过块缓存，借用其闲置的连续读缓冲；
// 不跨字体保存字框，不保留正文指针。每个非 ASCII 标量至少两字节，非法单字节另做上限检查。
// Warm one UTF-8 leaf up to 2 KiB. Exact static reads bypass block I/O, so borrow its idle run scratch.
// Never retain a text pointer or carry bounds across faces. Cap malformed single-byte replacements separately.
enum { BOUNDS_LEAF_BYTES = 2048, BOUNDS_SCALARS = BOUNDS_LEAF_BYTES / 2 };
typedef struct {
    uint32_t cps[BOUNDS_SCALARS], order[BOUNDS_SCALARS], temp[BOUNDS_SCALARS];
    uint16_t counts[256];
    char text[BOUNDS_LEAF_BYTES + 1];
} bounds_leaf_t;
_Static_assert(sizeof(bounds_leaf_t) <= TTF_IO_RUN_MAX * TTF_IO_BLOCK, "bounds scratch exceeds block run");

bool ttf_warm_bounds_leaf_px(int pixel_height, const char *text, size_t bytes) {
    if (!text || !bytes || bytes > BOUNDS_LEAF_BYTES || !can_warm_bounds() || !exact_outline()) return false;
    bounds_leaf_t *work = (void *)s_cur->f_blocks.f_io_run_buf;
    if (!work) return false;
    memcpy(work->text, text, bytes);
    work->text[bytes] = 0;
    unsigned n = 0;
    const char *p = work->text;
    while (*p) {
        const uint32_t cp = decode_utf8(&p);
        if (cp <= 0x7f || cp == 0x3000) continue;
        int gid = stbtt_FindGlyphIndex(&font_info, (int)cp);
        if (gid <= 0 || gid >= num_glyphs || bbox_slot((unsigned)gid)->gid >= 0) continue;
        if (n == BOUNDS_SCALARS) return false;
        work->cps[n] = cp;
        work->order[n] = ((unsigned)gid << 16) | n;
        ++n;
    }
    if (!n) return true;
    // 两次稳定计数排序按字形号递增读卡；重复项在读前再查字框，命中即跳过。
    // Two stable counting passes visit glyphs in loca order. Recheck bounds before I/O to skip duplicates.
    for (unsigned pass = 0; pass < 2; ++pass) {
        const unsigned shift = 16 + 8 * pass;
        const uint32_t *src = pass ? work->temp : work->order;
        uint32_t *dst = pass ? work->order : work->temp;
        memset(work->counts, 0, sizeof(work->counts));
        for (unsigned i = 0; i < n; ++i) ++work->counts[(src[i] >> shift) & 255u];
        for (unsigned i = 1; i < 256; ++i) work->counts[i] += work->counts[i - 1];
        for (unsigned i = n; i; --i) {
            const uint32_t item = src[i - 1];
            dst[--work->counts[(item >> shift) & 255u]] = item;
        }
    }
    return warm_sorted_bounds(pixel_height, work->cps, work->order, n);
}

void ttf_measure_line_px(
    int pixel_height, const char* text, int* above, int* below
) {
    int max_above = 0;
    int max_below = 0;
    if (font_ready && text != NULL) {
        pixel_height = clamp_px(pixel_height);
        if (font_fd >= 0 && !s_draw_runs && *text && !glyf_ram && !cff_outline) {
            const char *next = text;
            (void)decode_utf8(&next);
            if (!*next) stream_boxes_prepare();
        }
        if (!glyf_ram && !cff_outline && (s_draw_runs || !exact_outline())) warm_runs(pixel_height, text, true);
        const char* cursor = text;
        while (*cursor != '\0') {
            run_apply((size_t)(cursor - text));
            uint32_t cp = decode_utf8(&cursor);
            int top = 0, under = 0;
            if (!measure_glyph_vertical(cp, pixel_height, &top, &under)) continue;
            if (top > max_above) max_above = top;
            if (under > max_below) max_below = under;
        }
    }
    if (above != NULL) *above = max_above;
    if (below != NULL) *below = max_below;
}

int ttf_text_width_px(int pixel_height, const char* text) {
    if (!font_ready || text == NULL) return 0;
    return measure_width(clamp_px(pixel_height), text);
}

int ttf_text_left_bearing_px(int pixel_height, const char* text) {
    if (!font_ready || !text || !*text) return 0;
    pixel_height = clamp_px(pixel_height);
    const char *cursor = text;
    uint32_t cp = decode_utf8(&cursor);
    if (cp == 0x3000) return 0;
    const glyph_entry_t *glyph = cache_lookup(cp, pixel_height);
    if (glyph) return glyph->left;
    int advance, lsb;
    int gid = stbtt_FindGlyphIndex(&font_info, (int)cp);
    stbtt_GetGlyphHMetrics(&font_info, gid, &advance, &lsb);
    return (int)floorf(lsb * stbtt_ScaleForPixelHeight(&font_info, (float)pixel_height));
}

// 标准曲线按 TTF_COVER_GAMMA 抬覆盖率，半透明边缘更深。
// The standard curve uses TTF_COVER_GAMMA to darken partially covered edges.
static uint8_t s_cover[256], s_weak_cover[256];
static bool s_antialias = true;
static const uint8_t *s_active_cover = s_cover;
void ttf_set_antialias(bool enabled) { s_antialias = enabled; }
bool ttf_get_antialias(void) { return s_antialias; }
bool ttf_swap_weak_antialias(bool weak) {
    bool prior = s_active_cover == s_weak_cover;
    s_active_cover = weak ? s_weak_cover : s_cover;
    return prior;
}

/* ---- 绘制 / Draw ---- */
static void ttf_cover_lut_init(void) {
    static bool ready;
    if (ready) return;
    for (int i = 0; i < 256; i++) {
        float t = (float)i / 255.f;
        int v = (int)(255.f * powf(t, TTF_COVER_GAMMA) + 0.5f);
        if (v < 0) v = 0;
        if (v > 255) v = 255;
        s_cover[i] = (uint8_t)v;
        // 弱档保留淡边截止点；覆盖率达到一半即为实墨，以下仍保留灰阶过渡。
        // Weak keeps the fringe cutoff, reaches solid ink at half coverage and retains grays below it.
        s_weak_cover[i] = i <= 24 ? 0 : i < 96 ? ((i - 24) * 176 + 36) / 72 :
                          i < 128 ? 176 + ((i - 96) * 79 + 16) / 32 : 255;
    }
    ready = true;
}

static uint8_t mix_ink(uint8_t alpha, uint8_t fg, uint8_t bg) {
    if (!s_antialias) return alpha >= 128 ? fg : bg;
    return (uint8_t)(bg + s_active_cover[alpha] * ((int)fg - (int)bg) / 255);
}

static void observe_glyph(const ttf_glyph_observer_t *observer, size_t start, size_t end,
                          uint32_t cp, int x, int y, int width, int height) {
    if (!observer || !observer->record) return;
    ttf_glyph_position_t position = {start, end, cp, x, y, width > 0 ? width : 1, height};
    observer->record(observer->context, &position);
}

void ttf_draw_text(
    uint8_t* framebuffer, int x, int y, int size, const char* text,
    enum EpdFontFlags align, uint8_t fg, uint8_t bg
) {
    ttf_draw_text_px(framebuffer, x, y, size_to_px(size), text, align, fg, bg);
}

static void draw_text_px_observed(
    uint8_t* framebuffer, int x, int y, int pixel_height, const char* text,
    enum EpdFontFlags align, uint8_t fg, uint8_t bg, const ttf_glyph_observer_t *observer, bool italic
) {
    if (!font_ready || framebuffer == NULL || text == NULL) return;
    ttf_cover_lut_init();
    pixel_height = clamp_px(pixel_height);
    warm_runs(pixel_height, text, false);

    int cursor_x = x;
    if (align & EPD_DRAW_ALIGN_CENTER) {
        cursor_x = x - measure_width(pixel_height, text) / 2;
    } else if (align & EPD_DRAW_ALIGN_RIGHT) {
        cursor_x = x - measure_width(pixel_height, text);
    }

    const char* cursor = text;
    while (*cursor != '\0') {
        size_t source_start = (size_t)(cursor - text);
        run_apply(source_start);
        uint32_t cp = decode_utf8(&cursor);
        const glyph_entry_t* glyph = get_glyph(cp, pixel_height);
        if (glyph == NULL) {
            ++s_draw_glyph_failures;
            int adv = fallback_advance_px(cp, pixel_height);
            if (observer) observe_glyph(observer, source_start, (size_t)(cursor - text), cp, cursor_x,
                                       y - ttf_ascender_px(pixel_height), adv, pixel_height);
            cursor_x += adv;
            continue;
        }

        if (glyph->bitmap != NULL) {
            for (int gy = 0; gy < glyph->height; gy++) {
                int yy = y - glyph->top + gy;
                // tan(12°) ≈ 0.2126；保留原有基线与推进，将笔画往右倾斜。
                // tan(12°) ≈ 0.2126; shift rows while preserving the baseline and glyph advance.
                int shear = italic ? ((y - yy) * 217) / 1024 : 0;
                for (int gx = 0; gx < glyph->width; gx++) {
                    uint8_t alpha = glyph->bitmap[gy * glyph->width + gx];
                    if (alpha == 0) continue;
                    epd_draw_pixel(
                        cursor_x + glyph->left + gx + shear, yy, mix_ink(alpha, fg, bg) << 4, framebuffer
                    );
                }
            }
        }
        if (observer) observe_glyph(observer, source_start, (size_t)(cursor - text), cp, cursor_x,
                                   y - ttf_ascender_px(pixel_height), glyph->advance_x, pixel_height);
        cursor_x += glyph->advance_x;
    }
}

void ttf_draw_text_px_observed(uint8_t *fb, int x, int y, int px, const char *text,
    enum EpdFontFlags align, uint8_t fg, uint8_t bg, const ttf_glyph_observer_t *observer) {
    draw_text_px_observed(fb, x, y, px, text, align, fg, bg, observer, false);
}
void ttf_draw_text_px_italic(uint8_t *fb, int x, int baseline, int px, const char *text, uint8_t fg, uint8_t bg) {
    ttf_draw_text_px_italic_observed(fb, x, baseline, px, text, fg, bg, NULL);
}
void ttf_draw_text_px_italic_observed(uint8_t *fb, int x, int baseline, int px, const char *text,
    uint8_t fg, uint8_t bg, const ttf_glyph_observer_t *observer) {
    draw_text_px_observed(fb, x, baseline, px, text, EPD_DRAW_ALIGN_LEFT, fg, bg, observer, true);
}

bool ttf_text_mask_px(uint8_t *mask, unsigned width, unsigned height, int x,
                      int baseline, int pixel_height, const char *text) {
    if (!font_ready || !mask || !text || !width || !height ||
        width > 684u || height > 180u) return false;
    pixel_height = clamp_px(pixel_height);
    ttf_cover_lut_init();
    warm_runs(pixel_height, text, false);
    const char *cursor = text;
    while (*cursor) {
        const glyph_entry_t *glyph = get_glyph(decode_utf8(&cursor), pixel_height);
        if (!glyph) return false;
        for (int gy = 0; glyph->bitmap && gy < glyph->height; ++gy) {
            int yy = baseline - glyph->top + gy;
            if (yy < 0 || (unsigned)yy >= height) continue;
            for (int gx = 0; gx < glyph->width; ++gx) {
                int xx = x + glyph->left + gx;
                if (xx < 0 || (unsigned)xx >= width) continue;
                uint8_t alpha = s_cover[glyph->bitmap[gy * glyph->width + gx]];
                uint8_t *pixel = &mask[(size_t)yy * width + (unsigned)xx];
                if (alpha > *pixel) *pixel = alpha;
            }
        }
        x += glyph->advance_x;
    }
    return true;
}

void ttf_draw_text_px_spaced_observed(
    uint8_t* framebuffer, int x, int y, int pixel_height, const char* text,
    int tracking_px, uint8_t fg, uint8_t bg, const ttf_glyph_observer_t *observer
) {
    if (!tracking_px) {
        ttf_draw_text_px_observed(framebuffer, x, y, pixel_height, text, EPD_DRAW_ALIGN_LEFT, fg, bg, observer);
        return;
    }
    if (!font_ready || framebuffer == NULL || text == NULL) return;
    ttf_cover_lut_init();
    pixel_height = clamp_px(pixel_height);
    warm_runs(pixel_height, text, false);
    int cursor_x = x;
    const char* cursor = text;
    while (*cursor != '\0') {
        size_t source_start = (size_t)(cursor - text);
        run_apply(source_start);
        uint32_t cp = decode_utf8(&cursor);
        const glyph_entry_t* glyph = get_glyph(cp, pixel_height);
        if (glyph == NULL) {
            ++s_draw_glyph_failures;
            int adv = fallback_advance_px(cp, pixel_height);
            if (observer) observe_glyph(observer, source_start, (size_t)(cursor - text), cp, cursor_x,
                                       y - ttf_ascender_px(pixel_height), adv + (*cursor ? tracking_px : 0), pixel_height);
            cursor_x += adv;
            if (*cursor) cursor_x += tracking_px;
            continue;
        }
        if (glyph->bitmap != NULL) {
            for (int gy = 0; gy < glyph->height; gy++) {
                int yy = y - glyph->top + gy;
                for (int gx = 0; gx < glyph->width; gx++) {
                    uint8_t alpha = glyph->bitmap[gy * glyph->width + gx];
                    if (alpha == 0) continue;
                    epd_draw_pixel(cursor_x + glyph->left + gx, yy,
                                   mix_ink(alpha, fg, bg) << 4, framebuffer);
                }
            }
        }
        if (observer) observe_glyph(observer, source_start, (size_t)(cursor - text), cp, cursor_x,
                                   y - ttf_ascender_px(pixel_height), glyph->advance_x + (*cursor ? tracking_px : 0), pixel_height);
        cursor_x += glyph->advance_x;
        if (*cursor) cursor_x += tracking_px;
    }
}

// 竖排里要转 90° 的字符：拉丁字母数字、括号、横向的破折号与波浪号、弯引号与省略号。
// 汉字、假名与全角标点保持正立，位置由 vertical_corner_cp 另行安排。
// Characters that turn 90° in vertical setting: Latin letters and digits, brackets, horizontal
// dashes and tildes, curly quotes and the ellipsis. Ideographs, kana and fullwidth punctuation
// stay upright, with the latter repositioned by vertical_corner_cp.
static bool vertical_rotated_cp(uint32_t cp) {
    // 半角标点跟着拉丁文一起转，免得 "3.14" 里的点单独跳到字格角上。
    // Halfwidth punctuation turns with the Latin run so a dot inside "3.14" does not jump to the
    // cell corner on its own.
    if (cp < 0x80) return cp > 0x20 && cp != 0x7f;
    if ((cp >= 0x00c0 && cp <= 0x024f) || (cp >= 0x0370 && cp <= 0x04ff) ||
        (cp >= 0x1e00 && cp <= 0x1eff) || (cp >= 0x2000 && cp <= 0x206f)) return true;
    switch (cp) {
        case 0x3008: case 0x3009: case 0x300a: case 0x300b:
        case 0x300c: case 0x300d: case 0x300e: case 0x300f:
        case 0x3010: case 0x3011: case 0x3014: case 0x3015:
        case 0x3016: case 0x3017: case 0x3018: case 0x3019:
        case 0x301a: case 0x301b: case 0x301d: case 0x301e: case 0x301f:
        case 0xff08: case 0xff09: case 0xff3b: case 0xff3d: case 0xff5b: case 0xff5d:
        case 0xff5f: case 0xff60: case 0xff62: case 0xff63: case 0xff0d: case 0xff5e:
            return true;
        // 形如短横的符号：负号、长音符与半角长音符、小号破折号与连字符、两三个全身宽的破折号。
        // 它们在竖排里要立起来；留在横排方向的话，读者看到的是一道跟正文走向垂直的短线。
        // Dash-like marks: the minus sign, the prolonged sound marks, the small dash and hyphen forms
        // and the two/three-em dashes. They have to stand up in vertical setting; left horizontal they
        // read as a short stroke across the column.
        case 0x2212: case 0x2e3a: case 0x2e3b:
        case 0x30fc: case 0xff70:
        case 0xfe58: case 0xfe63:
            return true;
        default: return false;
    }
}

// 竖排下移到字格右上角的标点：句号、逗号、顿号、冒号、分号。
// Punctuation that moves to the top-right of its cell in vertical setting: the CJK period,
// comma, enumeration comma, colon and semicolon.
static bool vertical_corner_cp(uint32_t cp) {
    switch (cp) {
        case 0x3001: case 0x3002: case 0xff0c: case 0xff0e:
            return true;
        default: return false;
    }
}

// 字形画在字身框左半、竖排里要按墨迹居中的正立字符：数字与全角！？：；。
// 它们在横排里靠左，直接搬进竖排会贴着左边；这几个符号本身仍按竖排惯例保持正立。
// Upright characters whose ink sits in the left half of the em box and must be centered for
// vertical setting: digits and the fullwidth !?:;. They hug the left edge horizontally, so a
// straight copy looks off; the marks themselves still stand upright, as vertical setting wants.
static bool vertical_centered_cp(uint32_t cp) {
    if (cp >= '0' && cp <= '9') return true;
    return cp == 0xff01 || cp == 0xff1f || cp == 0xff1a || cp == 0xff1b;
}

// 数字串的竖排判定：1~3 位正立（各自按半角宽度上下排），4 位以上整串转 90°，
// 年号、长编号这样才读得顺。判定按串首算，串中间沿用同一个结果。
// How a digit run sets vertically: one to three stand upright, each taking its halfwidth advance,
// and four or more turn 90° as a run, which reads better for years and long numbers. The run is
// judged at its first digit and every following digit keeps that verdict.
static bool vertical_digit_run_rotates(const char* after_current) {
    int digits = 1;
    for (const char* p = after_current; *p >= '0' && *p <= '9'; ++p) ++digits;
    return digits >= 4;
}

// 弯引号没有竖排呈现形，直排书按惯例换成直角引号再取竖排形。
// Curly quotes have no vertical presentation form, so vertical books swap them for corner
// brackets and take that form instead.
static uint32_t vertical_substitute_cp(uint32_t cp) {
    switch (cp) {
        case 0x201c: return 0x300c; // “ -> 「
        case 0x201d: return 0x300d; // ” -> 」
        case 0x2018: return 0x300e; // ‘ -> 『
        case 0x2019: return 0x300f; // ’ -> 』
        default: return cp;
    }
}

// 字体自带的竖排呈现形（U+FE3x/FE4x）：直接用比把横排字形转 90° 更贴原版。
// Vertical presentation forms fonts ship (U+FE3x/FE4x); using them beats turning the horizontal
// glyph 90°.
static uint32_t vertical_form_cp(uint32_t cp) {
    switch (cp) {
        case 0x3008: return 0xfe3f; case 0x3009: return 0xfe40;
        case 0x300a: return 0xfe3d; case 0x300b: return 0xfe3e;
        case 0x300c: return 0xfe41; case 0x300d: return 0xfe42;
        case 0x300e: return 0xfe43; case 0x300f: return 0xfe44;
        case 0x3010: return 0xfe3b; case 0x3011: return 0xfe3c;
        case 0x3014: return 0xfe37; case 0x3015: return 0xfe38;
        case 0x3016: return 0xfe39; case 0x3017: return 0xfe3a;
        case 0xff08: return 0xfe35; case 0xff09: return 0xfe36;
        case 0xff3b: return 0xfe47; case 0xff3d: return 0xfe48;
        case 0xff5b: return 0xfe5b; case 0xff5d: return 0xfe5c;
        case 0xff5f: return 0xfe17; case 0xff60: return 0xfe18;
        default: return cp;
    }
}

// 竖排优先使用字体的呈现形；缺横排字形时保留可读的半角标点，而不是绘出缺字框。
// Prefer the font's vertical form; fall back to readable ASCII punctuation rather than a missing-glyph box.
static const glyph_entry_t* vertical_glyph_for(uint32_t cp, int pixel_height, uint32_t* out_cp,
                                               bool* out_rotate) {
    uint32_t base = vertical_substitute_cp(cp);
    uint32_t form = vertical_form_cp(base);
    if (form != base && stbtt_FindGlyphIndex(&font_info, (int)form)) {
        const glyph_entry_t* glyph = get_glyph(form, pixel_height);
        if (glyph != NULL) { *out_cp = form; *out_rotate = false; return glyph; }
    }
    const glyph_entry_t* glyph = base != cp && stbtt_FindGlyphIndex(&font_info, (int)base) ?
        get_glyph(base, pixel_height) : NULL;
    if (glyph != NULL) { *out_cp = base; *out_rotate = vertical_rotated_cp(base); return glyph; }
    if (form != base && !stbtt_FindGlyphIndex(&font_info, (int)cp)) {
        switch (base) {
            case 0x3008: case 0x300a: *out_cp = '<'; break;
            case 0x3009: case 0x300b: *out_cp = '>'; break;
            case 0xff08: *out_cp = '('; break;
            case 0xff09: *out_cp = ')'; break;
            case 0x300c: case 0x300e: case 0x3010: case 0x3014: case 0x3016:
            case 0xff3b: case 0xff5b: case 0xff5f: *out_cp = '['; break;
            default: *out_cp = ']'; break;
        }
        glyph = get_glyph(*out_cp, pixel_height);
        if (glyph != NULL) { *out_rotate = true; return glyph; }
    }
    glyph = get_glyph(cp, pixel_height);
    if (glyph != NULL) { *out_cp = cp; *out_rotate = vertical_rotated_cp(cp); }
    return glyph;
}

// 正立落字形：pen_x 是字身框左边缘，baseline 是框内基线。
// Blit an upright glyph: pen_x is the em box's left edge and baseline its baseline inside it.
static void blit_upright(uint8_t* framebuffer, int pen_x, int baseline,
                         const glyph_entry_t* glyph, uint8_t fg, uint8_t bg) {
    if (glyph->bitmap == NULL) return;
    for (int gy = 0; gy < glyph->height; gy++) {
        int yy = baseline - glyph->top + gy;
        for (int gx = 0; gx < glyph->width; gx++) {
            uint8_t alpha = glyph->bitmap[gy * glyph->width + gx];
            if (alpha == 0) continue;
            epd_draw_pixel(pen_x + glyph->left + gx, yy, mix_ink(alpha, fg, bg) << 4, framebuffer);
        }
    }
}

// 旋转落字形：先在字身框里按横排基线落位，再把整个方框顺时针转 90°：(u, v) -> (px-1-v, u)。
// 字的顶端因此朝右，和 OpenType 竖排对拉丁文的默认旋转一致。
// Blit a rotated glyph: lay it on the horizontal baseline inside the em box, then turn the box
// 90° clockwise: (u, v) -> (px-1-v, u). Glyph tops face right, matching OpenType's default
// rotation for Latin in vertical layout.
static void blit_rotated(uint8_t* framebuffer, int x, int y, int cell, int pixel_height,
                         int baseline, const glyph_entry_t* glyph, uint8_t fg, uint8_t bg) {
    if (glyph->bitmap == NULL) return;
    for (int gy = 0; gy < glyph->height; gy++) {
        int v = baseline - glyph->top + gy;
        if (v < 0 || v >= pixel_height) continue;
        int rx = pixel_height - 1 - v;
        for (int gx = 0; gx < glyph->width; gx++) {
            uint8_t alpha = glyph->bitmap[gy * glyph->width + gx];
            if (alpha == 0) continue;
            int u = glyph->left + gx;
            if (u < 0 || u >= pixel_height) continue;
            epd_draw_pixel(x + rx, y + cell + u, mix_ink(alpha, fg, bg) << 4, framebuffer);
        }
    }
}

int ttf_draw_text_px_rotated(
    uint8_t* framebuffer, int x, int y, int pixel_height, const char* text,
    uint8_t fg, uint8_t bg
) {
    if (!font_ready || framebuffer == NULL || text == NULL) return 0;
    ttf_cover_lut_init();
    pixel_height = clamp_px(pixel_height);
    warm_runs(pixel_height, text, false);
    const int baseline = ttf_ascender_px(pixel_height);
    int cell = 0;
    const char* cursor = text;
    while (*cursor != '\0') {
        run_apply((size_t)(cursor - text));
        uint32_t cp = decode_utf8(&cursor);
        const glyph_entry_t* glyph = get_glyph(cp, pixel_height);
        if (glyph == NULL) {
            ++s_draw_glyph_failures;
            cell += fallback_advance_px(cp, pixel_height);
            continue;
        }
        blit_rotated(framebuffer, x, y, cell, pixel_height, baseline, glyph, fg, bg);
        cell += glyph->advance_x;
    }
    return cell;
}

int ttf_vertical_rotated_ink_width_px(int pixel_height, const char *text) {
    if (!font_ready || !text) return 0;
    pixel_height = clamp_px(pixel_height);
    const int saved = ttf_font_selected();
    int width = 0;
    bool in_digits = false, rotate_digits = false;
    const char *cursor = text;
    while (*cursor) {
        size_t start = (size_t)(cursor - text);
        uint32_t cp = decode_utf8(&cursor);
        const bool digit = cp >= '0' && cp <= '9';
        if (digit && !in_digits) rotate_digits = vertical_digit_run_rotates(cursor);
        in_digits = digit;
        if (digit ? !rotate_digits : !vertical_rotated_cp(vertical_substitute_cp(cp))) continue;
        run_apply(start);
        uint32_t draw_cp;
        bool rotate;
        const glyph_entry_t *glyph = vertical_glyph_for(cp, pixel_height, &draw_cp, &rotate);
        if (glyph && (digit || rotate) && glyph->bitmap && glyph->height > width) width = glyph->height;
    }
    ttf_font_select(saved);
    return width;
}

int ttf_draw_text_px_vertical_observed(
    uint8_t* framebuffer, int x, int y, int pixel_height, const char* text,
    int tracking_px, uint8_t fg, uint8_t bg, const ttf_glyph_observer_t *observer
) {
    if (!font_ready || framebuffer == NULL || text == NULL) return 0;
    ttf_cover_lut_init();
    pixel_height = clamp_px(pixel_height);
    warm_runs(pixel_height, text, false);
    const int baseline = ttf_ascender_px(pixel_height);
    const int screen_width = epd_rotated_display_width();
    const int rotation_em = ttf_em_px(pixel_height);
    const int rotation_ascender = rotation_em < pixel_height ? ttf_em_ascender_px(pixel_height) : baseline;
    // 字身框取字体自己的全角步进，而不是请求的字号：这个字体在给定 px 下全角只走约 0.69 em，
    // 拿 px 当框会把半角数字往右推四分之一个字，题头编号就和汉字不在一条竖轴上。
    // The cell is the font's own fullwidth advance, not the requested pixel size: this face advances
    // about 0.69 em at a given px, so centring on px pushed halfwidth digits a quarter of a cell to
    // the right and a chapter number came off the ideographs' axis.
    const glyph_entry_t* fullwidth = get_glyph(0x4e00, pixel_height);
    int fullwidth_adv = fullwidth != NULL ? fullwidth->advance_x : fallback_advance_px(0x4e00, pixel_height);
    const int cell_px = fullwidth_adv > 0 ? fullwidth_adv : pixel_height;
    int cell = 0;
    const char* cursor = text;
    uint32_t previous_cp = 0;
    bool digit_run_rotates = false;
    // 半角数字的整串居中量。每个数字各自按整个字身框居中、却只前进半格，两位就会整体右移
    // 四分之一个字，三位更多——题头的编号因此和汉字列错开。这里改成整串一起量、一起居中。
    // Centering offset for a run of halfwidth digits. Centering each digit across the whole em box
    // while advancing only half a cell walks a two-digit number a quarter of a cell to the right and a
    // three-digit one further, which leaves a chapter number out of line with its neighbours. The run
    // is measured and centered as a whole instead.
    int run_dx = 0;
    bool in_centered_run = false;
    while (*cursor != '\0') {
        size_t source_start = (size_t)(cursor - text);
        run_apply(source_start);
        uint32_t cp = decode_utf8(&cursor);
        uint32_t draw_cp = cp;
        bool rotate = false;
        const glyph_entry_t* glyph = vertical_glyph_for(cp, pixel_height, &draw_cp, &rotate);
        if (glyph == NULL) {
            ++s_draw_glyph_failures;
            int adv = fallback_advance_px(cp, pixel_height);
            observe_glyph(observer, source_start, (size_t)(cursor - text), cp, x, y + cell,
                          cell_px, adv + (*cursor ? tracking_px : 0));
            cell += adv;
            if (*cursor != '\0') cell += tracking_px;
            continue;
        }
        if (cp >= '0' && cp <= '9') {
            if (!(previous_cp >= '0' && previous_cp <= '9'))
                digit_run_rotates = vertical_digit_run_rotates(cursor);
            rotate = digit_run_rotates;
        }
        previous_cp = cp;
        const bool centered = !rotate && vertical_centered_cp(draw_cp) && glyph->width > 0;
        if (centered && !in_centered_run) {
            // 量这一串的墨迹范围：竖排里每个字都落在同一个 x 上，前进只在 y 方向，所以横向范围
            // 就是各字身框的并集——把前进量算进去会把框量歪，整串随之偏移。
            // Measure this run's ink box: in a vertical column every glyph shares one x and the advance
            // only moves down the column, so the horizontal extent is the union of the glyph boxes.
            // Counting the advance in would mis-measure the box and shift the whole run.
            in_centered_run = true;
            int ink_left = glyph->left;
            int ink_right = glyph->left + glyph->width;
            const char* scan = cursor;
            while (*scan != '\0') {
                uint32_t next_cp = decode_utf8(&scan);
                const glyph_entry_t* next = get_glyph(next_cp, pixel_height);
                if (next == NULL || next->width <= 0 || !vertical_centered_cp(next_cp)) break;
                if (next->left < ink_left) ink_left = next->left;
                if (next->left + next->width > ink_right) ink_right = next->left + next->width;
            }
            run_dx = (cell_px - (ink_right - ink_left)) / 2 - ink_left;
        } else if (!centered) in_centered_run = false;
        if (cp != ' ' && cp != '\t') {
            if (rotate) {
                const int left = pixel_height - baseline + glyph->top - glyph->height;
                int fit = left;
                if (rotation_em < pixel_height) {
                    // 横向落在实际字身内，纵向推进与字形尺寸不变；超宽墨迹不裁切，居中分摊。
                    // Fit cross-column ink in the real em, without changing advance or scale. Center oversized ink.
                    fit = rotation_em - rotation_ascender + glyph->top - glyph->height;
                    int room = rotation_em - glyph->height;
                    if (room < 0) fit = room / 2;
                    else if (fit < 0) fit = 0;
                    else if (fit > room) fit = room;
                }
                // 零边距的边列向屏内借位，保留超宽字形及原有纵向推进。
                // Shift edge columns' ink onto the screen without shrinking wide glyphs or changing vertical advance.
                if (x >= 0 && x < screen_width && glyph->height <= screen_width) {
                    if (fit < -x) fit = -x;
                    if (fit > screen_width - x - glyph->height) fit = screen_width - x - glyph->height;
                }
                blit_rotated(framebuffer, x + (fit - left), y, cell, pixel_height, baseline, glyph, fg, bg);
            } else {
                // 全角句读抬到字格右上角；半角字形（数字、西文标点）按整串在字身框里水平居中，
                // 否则整串会贴着左边，看起来和汉字错开半格。
                // Fullwidth stops lift into the cell's top-right corner; halfwidth glyphs (digits,
                // Western punctuation) center across the em box as a whole run, otherwise a run hugs
                // the left edge and looks half a cell off against the ideographs.
                int dx = 0, dy = 0;
                if (vertical_corner_cp(cp)) { dx = cell_px / 2; dy = -cell_px / 2; }
                else if (centered) dx = run_dx;
                blit_upright(framebuffer, x + dx, y + cell + baseline + dy, glyph, fg, bg);
            }
        }
        observe_glyph(observer, source_start, (size_t)(cursor - text), cp, x, y + cell,
                      cell_px, glyph->advance_x + (*cursor ? tracking_px : 0));
        cell += glyph->advance_x;
        if (*cursor != '\0') cell += tracking_px;
    }
    return cell;
}

static bool cjk_spacing_point(uint32_t cp) {
    return (cp >= 0x2e80 && cp <= 0xffef) || (cp >= 0x2018 && cp <= 0x201d);
}

// 竖排列高：与 ttf_draw_text_px_vertical 的推进一致，不落墨，供排版预留位置。
// Vertical column height: the same advance ttf_draw_text_px_vertical produces, without inking,
// so a caller can reserve room for it.
int ttf_vertical_text_height_px(int pixel_height, const char* text, int tracking_px) {
    if (!font_ready || text == NULL) return 0;
    pixel_height = clamp_px(pixel_height);
    int total = 0, saved = ttf_font_selected();
    const char* cursor = text;
    while (*cursor != '\0') {
        run_apply((size_t)(cursor - text));
        uint32_t cp = decode_utf8(&cursor), draw_cp = cp;
        bool rotate = false;
        const glyph_entry_t* glyph = vertical_glyph_for(cp, pixel_height, &draw_cp, &rotate);
        total += glyph != NULL ? glyph->advance_x : fallback_advance_px(cp, pixel_height);
        if (*cursor != '\0') total += tracking_px;
    }
    ttf_font_select(saved);
    return total;
}

void ttf_draw_text_px_fitted_observed(
    uint8_t* framebuffer, int x, int y, int pixel_height, const char* text,
    int tracking_px, int target_width, uint8_t fg, uint8_t bg, const ttf_glyph_observer_t *observer
) {
    if (!font_ready || !framebuffer || !text || !*text) return;
    ttf_cover_lut_init();
    pixel_height = clamp_px(pixel_height);
    warm_runs(pixel_height, text, false);
    int glyph_count = 0, cjk_gaps = 0;
    const char* cursor = text;
    uint32_t previous = 0;
    while (*cursor) {
        uint32_t cp = decode_utf8(&cursor);
        if (glyph_count && (cjk_spacing_point(previous) || cjk_spacing_point(cp))) ++cjk_gaps;
        previous = cp;
        ++glyph_count;
    }
    int gaps = glyph_count - 1;
    int natural = measure_width(pixel_height, text) + tracking_px * gaps;
    int delta = target_width - natural;
    bool compress = delta < 0;
    int adjustable = compress ? gaps : cjk_gaps;
    if (adjustable < 2 || (compress && -delta > adjustable * 3) ||
        (!compress && delta > adjustable * 12)) {
        ttf_draw_text_px_spaced_observed(framebuffer, x, y, pixel_height, text, tracking_px, fg, bg, observer);
        return;
    }
    int quotient = delta / adjustable;
    int remainder = delta % adjustable;
    int adjusted = 0, cursor_x = x;
    cursor = text;
    while (*cursor) {
        size_t source_start = (size_t)(cursor - text);
        run_apply(source_start);
        uint32_t cp = decode_utf8(&cursor);
        const glyph_entry_t* glyph = get_glyph(cp, pixel_height);
        if (glyph == NULL) ++s_draw_glyph_failures;
        if (glyph && glyph->bitmap) {
            for (int gy = 0; gy < glyph->height; ++gy) {
                int yy = y - glyph->top + gy;
                for (int gx = 0; gx < glyph->width; ++gx) {
                    uint8_t alpha = glyph->bitmap[gy * glyph->width + gx];
                    if (alpha) epd_draw_pixel(cursor_x + glyph->left + gx, yy,
                                              mix_ink(alpha, fg, bg) << 4, framebuffer);
                }
            }
        }
        int glyph_x = cursor_x;
        cursor_x += glyph ? glyph->advance_x : fallback_advance_px(cp, pixel_height);
        if (*cursor) {
            const char* peek = cursor;
            uint32_t next = decode_utf8(&peek);
            cursor_x += tracking_px;
            if (compress || cjk_spacing_point(cp) || cjk_spacing_point(next)) {
                int step = quotient;
                if (remainder > 0 && adjusted < remainder) ++step;
                if (remainder < 0 && adjusted < -remainder) --step;
                cursor_x += step;
                ++adjusted;
            }
        }
        if (observer) observe_glyph(observer, source_start, (size_t)(cursor - text), cp, glyph_x,
                                   y - ttf_ascender_px(pixel_height), cursor_x - glyph_x, pixel_height);
    }
}

void ttf_draw_text_px_bw(
    uint8_t* framebuffer, int x, int y, int pixel_height, const char* text,
    enum EpdFontFlags align, uint8_t fg, uint8_t bg
) {
    if (!font_ready || framebuffer == NULL || text == NULL) return;
    pixel_height = clamp_px(pixel_height);
    warm_runs(pixel_height, text, false);

    int cursor_x = x;
    if (align & EPD_DRAW_ALIGN_CENTER) {
        cursor_x = x - measure_width(pixel_height, text) / 2;
    } else if (align & EPD_DRAW_ALIGN_RIGHT) {
        cursor_x = x - measure_width(pixel_height, text);
    }

    const char* cursor = text;
    while (*cursor != '\0') {
        run_apply((size_t)(cursor - text));
        uint32_t cp = decode_utf8(&cursor);
        const glyph_entry_t* glyph = get_glyph(cp, pixel_height);
        if (glyph == NULL) {
            ++s_draw_glyph_failures;
            cursor_x += fallback_advance_px(cp, pixel_height);
            continue;
        }

        if (glyph->bitmap != NULL) {
            for (int gy = 0; gy < glyph->height; gy++) {
                int yy = y - glyph->top + gy;
                for (int gx = 0; gx < glyph->width; gx++) {
                    uint8_t alpha = glyph->bitmap[gy * glyph->width + gx];
                    uint8_t ink = alpha >= 128 ? fg : bg;
                    if (ink == bg) continue;
                    epd_draw_pixel(cursor_x + glyph->left + gx, yy, ink << 4, framebuffer);
                }
            }
        }
        cursor_x += glyph->advance_x;
    }
}


static void visit_slot_allocations(const ttf_slot_t *slot,
                                   void (*visit)(void *context, const void *allocation),
                                   void *context) {
    const ttf_font_source_t *source = &slot->f_source;
    if (source->f_mem_owned) visit(context, source->f_mem);
    if (source->f_chunks) {
        visit(context, source->f_chunks);
        for (size_t i=0; i<source->f_chunks->count; ++i) visit(context, source->f_chunks->blocks[i]);
    }
    visit(context, source->f_glyf_ram);
    visit(context, source->f_gvar_ram);
    visit(context, slot->f_file_loca);
    visit(context, slot->f_gvar_glyph_off);
    if (!slot->f_data_borrowed) visit(context, slot->f_font_data);
    visit(context, slot->f_stream_boxes);
    visit(context, slot->f_blocks.f_io_data);
    visit(context, slot->f_blocks.f_io_run_buf);
    for (const glyph_entry_t *entry = slot->f_glyphs.head; entry; entry = entry->lru_next) {
        visit(context, entry);
        visit(context, entry->bitmap);
    }
}

void ttf_font_visit_allocations(void (*visit)(void *context, const void *allocation), void *context) {
    if (!visit) return;
    for (unsigned i = 0; i < TTF_SLOT_COUNT; ++i) {
        visit_slot_allocations(&s_slots[i], visit, context);
    }
    if (s_stashed_valid) {
        visit_slot_allocations(&s_stashed_slot, visit, context);
    }
    visit(context, work);
    visit(context, s_catalog);
}

#if CONFIG_READER_PERF && CONFIG_READER_MEMORY
static void slot_memory_stats(const ttf_slot_t *slot, reader_memory_stats_t *stats) {
    const ttf_font_source_t *source = &slot->f_source;
    stats->font_slots += slot->f_ready;
    if (source->f_mem_owned) stats->font_source += reader_memory_owned(source->f_mem);
    if (source->f_chunks) {
        stats->font_source += reader_memory_owned(source->f_chunks);
        for (size_t i=0; i<source->f_chunks->count; ++i)
            stats->font_source += reader_memory_owned(source->f_chunks->blocks[i]);
    }
    stats->font_tables += reader_memory_owned(source->f_glyf_ram) +
        reader_memory_owned(source->f_gvar_ram) + reader_memory_owned(slot->f_file_loca) +
        reader_memory_owned(slot->f_gvar_glyph_off);
    if (!slot->f_data_borrowed) stats->font_tables += reader_memory_owned(slot->f_font_data);
    stats->font_blocks += reader_memory_owned(slot->f_stream_boxes) +
        reader_memory_owned(slot->f_blocks.f_io_data) +
        reader_memory_owned(slot->f_blocks.f_io_run_buf);
    for (const glyph_entry_t *entry = slot->f_glyphs.head; entry; entry = entry->lru_next)
        stats->font_glyphs += reader_memory_owned(entry) + reader_memory_owned(entry->bitmap);
}

void ttf_font_memory_stats(reader_memory_stats_t *stats) {
    stats->font_source = stats->font_tables = stats->font_blocks = stats->font_glyphs = 0;
    stats->font_slots = 0;
    for (unsigned i = 0; i < TTF_SLOT_COUNT; ++i) {
        slot_memory_stats(&s_slots[i], stats);
    }
    if (s_stashed_valid) {
        slot_memory_stats(&s_stashed_slot, stats);
    }
    stats->font_work = reader_memory_owned(work);
    stats->font_catalog = reader_memory_owned(s_catalog);
}
#endif

void ttf_draw_text_px(uint8_t *fb, int x, int y, int px, const char *text,
                      enum EpdFontFlags align, uint8_t fg, uint8_t bg) {
    ttf_draw_text_px_observed(fb, x, y, px, text, align, fg, bg, NULL);
}
void ttf_draw_text_px_spaced(uint8_t *fb, int x, int y, int px, const char *text,
                             int tracking, uint8_t fg, uint8_t bg) {
    ttf_draw_text_px_spaced_observed(fb, x, y, px, text, tracking, fg, bg, NULL);
}
void ttf_draw_text_px_fitted(uint8_t *fb, int x, int y, int px, const char *text,
                             int tracking, int width, uint8_t fg, uint8_t bg) {
    ttf_draw_text_px_fitted_observed(fb, x, y, px, text, tracking, width, fg, bg, NULL);
}
int ttf_draw_text_px_vertical(uint8_t *fb, int x, int y, int px, const char *text,
                             int tracking, uint8_t fg, uint8_t bg) {
    return ttf_draw_text_px_vertical_observed(fb, x, y, px, text, tracking, fg, bg, NULL);
}

bool ttf_font_raster_subset_preview(const uint8_t *sfnt, const uint16_t *gids, size_t count,
                                    int max_px, int max_width, int max_height,
                                    uint8_t **out_pixels, uint16_t *out_w, uint16_t *out_h) {
    if (out_pixels) *out_pixels = NULL;
    if (out_w) *out_w = 0;
    if (out_h) *out_h = 0;
    if (!sfnt || !gids || count == 0 || count > 64 ||
        max_px <= 0 || max_width <= 0 || max_height <= 0 ||
        !out_pixels || !out_w || !out_h) {
        return false;
    }

    stbtt_fontinfo info = {0};
    if (!stbtt_InitFont(&info, (unsigned char *)sfnt, 0)) return false;

    int px = clamp_px(max_px);
    float scale = 0.0f;
    while (px > 12) {
        scale = stbtt_ScaleForPixelHeight(&info, (float)px);
        int width = 0, max_above = 0, max_below = 0;
        for (size_t i = 0; i < count; ++i) {
            int adv = 0, lsb = 0, x0 = 0, y0 = 0, x1 = 0, y1 = 0;
            stbtt_GetGlyphHMetrics(&info, gids[i], &adv, &lsb);
            width += (int)lroundf(adv * scale);
            stbtt_GetGlyphBitmapBox(&info, gids[i], scale, scale, &x0, &y0, &x1, &y1);
            if (x1 > x0 && y1 > y0) {
                int above = -y0;
                int below = y1;
                if (above > max_above) max_above = above;
                if (below > max_below) max_below = below;
            }
        }
        if (width <= max_width && max_above + max_below + 2 <= max_height) break;
        --px;
    }
    scale = stbtt_ScaleForPixelHeight(&info, (float)px);

    int pen_x = 0;
    int min_x = INT_MAX, min_y = INT_MAX, max_x = INT_MIN, max_y = INT_MIN;
    for (size_t i = 0; i < count; ++i) {
        int adv = 0, lsb = 0, x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        stbtt_GetGlyphHMetrics(&info, gids[i], &adv, &lsb);
        stbtt_GetGlyphBitmapBox(&info, gids[i], scale, scale, &x0, &y0, &x1, &y1);
        if (x1 > x0 && y1 > y0) {
            if (pen_x + x0 < min_x) min_x = pen_x + x0;
            if (pen_x + x1 > max_x) max_x = pen_x + x1;
            if (y0 < min_y) min_y = y0;
            if (y1 > max_y) max_y = y1;
        }
        pen_x += (int)lroundf(adv * scale);
    }
    if (max_x <= min_x || max_y <= min_y) return false;
    int bmp_w = max_x - min_x;
    int bmp_h = max_y - min_y;
    if (bmp_w <= 0 || bmp_h <= 0 || bmp_w > 640 || bmp_h > 180) return false;

    const size_t stride = ((size_t)bmp_w + 1u) / 2u;
    uint8_t *pixels = heap_caps_calloc(1, stride * (size_t)bmp_h, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!pixels) return false;

    ttf_cover_lut_init();
    uint8_t *scratch = NULL;
    size_t scratch_cap = 0;
    pen_x = 0;
    for (size_t i = 0; i < count; ++i) {
        int adv = 0, lsb = 0, x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        stbtt_GetGlyphHMetrics(&info, gids[i], &adv, &lsb);
        stbtt_GetGlyphBitmapBox(&info, gids[i], scale, scale, &x0, &y0, &x1, &y1);
        int gw = x1 - x0;
        int gh = y1 - y0;
        if (gw > 0 && gh > 0 && gw <= 640 && gh <= 180) {
            size_t need = (size_t)gw * (size_t)gh;
            if (need > scratch_cap) {
                uint8_t *grown = heap_caps_malloc(need, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
                if (!grown) {
                    heap_caps_free(scratch);
                    heap_caps_free(pixels);
                    return false;
                }
                heap_caps_free(scratch);
                scratch = grown;
                scratch_cap = need;
            }
            memset(scratch, 0, need);
            stb_glyph_result_t res = stb_glyph_make_bitmap(&info, gids[i], scale, x0, y0, gw, gh, scratch);
            if (res == STB_GLYPH_NO_MEMORY) {
                heap_caps_free(scratch);
                heap_caps_free(pixels);
                return false;
            }
            if (res == STB_GLYPH_OK) {
                for (int gy = 0; gy < gh; ++gy) {
                    int dy = y0 + gy - min_y;
                    if (dy < 0 || dy >= bmp_h) continue;
                    uint8_t *row = pixels + (size_t)dy * stride;
                    const uint8_t *src_row = scratch + (size_t)gy * (size_t)gw;
                    for (int gx = 0; gx < gw; ++gx) {
                        uint8_t alpha = src_row[gx];
                        if (alpha == 0) continue;
                        uint8_t dark = (uint8_t)((s_cover[alpha] * 15u) / 255u);
                        if (dark == 0) continue;
                        int dx = pen_x + x0 + gx - min_x;
                        if (dx < 0 || dx >= bmp_w) continue;
                        uint8_t *cell = &row[dx >> 1];
                        if (dx & 1) {
                            if (dark > (*cell & 0x0Fu)) *cell = (uint8_t)((*cell & 0xF0u) | dark);
                        } else {
                            if (dark > (*cell >> 4)) *cell = (uint8_t)((dark << 4) | (*cell & 0x0Fu));
                        }
                    }
                }
            }
        }
        pen_x += (int)lroundf(adv * scale);
    }
    heap_caps_free(scratch);
    *out_pixels = pixels;
    *out_w = (uint16_t)bmp_w;
    *out_h = (uint16_t)bmp_h;
    return true;
}
