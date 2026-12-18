/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 可变 TTF 字形缓存：卡上字体或内置子集，按字重光栅化后画到 framebuffer。
 *
 * Variable TTF glyph cache: SD fonts or the built-in subset, rasterized
 * at the current weight onto the framebuffer.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "epdiy.h"
#include "esp_err.h"

#define TTF_SIZE_SMALL 0
#define TTF_SIZE_LARGE 1

#define TTF_FONT_NAME_MAX 64
#define TTF_FONT_PATH_MAX 160

typedef struct {
    char name[TTF_FONT_NAME_MAX];
    char path[TTF_FONT_PATH_MAX];
} ttf_font_item_t;

typedef struct {
    uint32_t glyphs;
    uint32_t hits;
    uint32_t misses;
    int64_t read_us;
    int64_t raster_us;
    int64_t total_us;
} ttf_bench_stats_t;

#define TTF_FONT_BUILTIN "builtin"

/// 正文可寻址的槽数。0 号为当前主字体，1..N 为书内字体，不含面板私有槽。
/// Public slots: main face 0 and embedded faces 1..N. Excludes the private reader UI stream.
#define TTF_FONT_SLOTS 5
#define TTF_FONT_SLOT_SYSTEM 0

/// 持有阅读绘制锁时盘点所有槽位、工作区和字形的唯一堆分配；回调不得修改或分配。
/// With the reader draw lock held, visit unique slot/work/glyph allocations; callbacks must not mutate or allocate.
void ttf_font_visit_allocations(void (*visit)(void *context, const void *allocation), void *context);

/// 初始化全部槽位；可重复调用。/ Initialise every slot; idempotent.
void ttf_font_slots_init(void);
/// 把一块 TTF 内存装进空闲槽，返回槽号；槽满或字体无效返回 -1。
/// 引擎接管 data，装载失败或关闭槽位时释放，调用方之后不得再碰它。
/// Load a TTF image into a free slot; returns the slot, or -1 when full or invalid.
/// The engine takes ownership of data and frees it on failure or on slot close.
int ttf_font_open_mem(uint8_t* data, size_t len, const char* label);
/// 顺序写入有限大小的普通 TTF；finish 无论成功与否均接管所有分块，校验失败时传空标签取消。
/// Feed a bounded plain TTF in order. Finish consumes all blocks even on failure; a null label cancels publication.
typedef struct ttf_font_chunks ttf_font_chunks_t;
ttf_font_chunks_t *ttf_font_chunks_begin(size_t bytes, size_t reserve);
bool ttf_font_chunks_push(ttf_font_chunks_t *chunks, const uint8_t *data, size_t bytes);
int ttf_font_chunks_finish(ttf_font_chunks_t *chunks, const char *label);
/// 选择公开槽或还原已保存的游标；返回值可能是面板私有游标，不用作数组下标。
/// Select a public slot or restore a saved cursor. The previous cursor may be private; never use it as an array index.
int ttf_font_select(int slot);
int ttf_font_selected(void);
bool ttf_font_slot_ready(int slot);
/// 该槽的 cmap 是否覆盖 text 的每个字符；槽未就绪时返回 false。
/// Whether the slot's cmap covers every character of text; false when the slot is empty.
bool ttf_font_slot_has_text(int slot, const char* text);
/// 关闭全部书内槽并释放其字节，游标回到主字体。
/// Close all embedded slots, free their bytes and return to the main face.
void ttf_font_close_embedded(void);

/// 字形失败原因。/ Why a glyph could not be rasterized.
typedef enum {
    TTF_FONT_FAIL_READ = 0, ///< 轮廓读取或打包失败 / outline read or pack failed
    TTF_FONT_FAIL_EMPTY,    ///< 缺少预期轮廓或度量 / Expected outline or metrics missing
    TTF_FONT_FAIL_ALLOC,    ///< 位图或缓存条目分配失败 / bitmap or cache-entry allocation failed
    TTF_FONT_FAIL_RETRY_OK, ///< 第一次读取异常，清缓存重试后成功 / first read was bad, retry recovered
} ttf_font_failure_t;

/// 注册字形失败回调（可选）。回调在绘制任务里同步执行，不得阻塞。
/// Optional glyph-failure hook. It runs synchronously on the drawing task and must not block.
void ttf_font_set_failure_hook(
    void (*fn)(uint32_t codepoint, int gid, int pixel_height, ttf_font_failure_t reason)
);
/// 返回累计绘制期缺字次数；调用方可按前后差值判断本片绘制是否完整。
/// Monotonic count of glyphs missing during draws; callers diff before/after to detect incomplete slices.
uint32_t ttf_font_draw_failures(void);

/// 灰阶字覆盖率伽马。小于 1 抬中间覆盖率，抗锯齿边缘更深；满墨仍是 0。
/// Coverage gamma for gray glyphs. Below 1 lifts mid coverage so AA edges are darker; full ink stays 0.
#ifndef TTF_COVER_GAMMA
#define TTF_COVER_GAMMA 0.5f
#endif

/// 字体打开诊断阶段：用于定位“无法更换阅读字体”的具体失败环节。
/// Font-open diagnostic stages for pinpointing why a reading/system font switch failed.
typedef enum {
    TTF_OPEN_STAGE_OK = 0,               ///< 打开成功 / Open succeeded
    TTF_OPEN_STAGE_INVALID_PATH,         ///< 路径无效或隐藏伴随文件 / Invalid path or AppleDouble sidecar
    TTF_OPEN_STAGE_WORK_OOM,             ///< ttf_work_t 分配失败 / ttf_work_t allocation failed
    TTF_OPEN_STAGE_OPEN_ERR,             ///< open() 失败 / POSIX open() failed
    TTF_OPEN_STAGE_HEADER_READ,          ///< 文件头读取失败或文件过短 / SFNT header read failed or file too short
    TTF_OPEN_STAGE_CFF_FILE_UNSUPPORTED, ///< SD 卡上的 OTTO(CFF) OpenType 字体不支持 / File-backed OTTO(CFF) unsupported
    TTF_OPEN_STAGE_TTC_UNSUPPORTED,      ///< ttcf 字体集合不支持 / TrueType Collection (ttcf) unsupported
    TTF_OPEN_STAGE_TOO_MANY_TABLES,      ///< SFNT 表数量超过 32 / More than 32 SFNT tables
    TTF_OPEN_STAGE_MISSING_TABLE,        ///< 缺少必需表（cmap/glyf/head/hhea/hmtx/loca/maxp）/ Missing required SFNT table
    TTF_OPEN_STAGE_WORK_ALLOC_OOM,       ///< 工作字体 PSRAM 分配失败 / Working-font PSRAM allocation failed
    TTF_OPEN_STAGE_COPY_TABLE_IO,        ///< 复制表内容 I/O 失败 / Table copy I/O failed
    TTF_OPEN_STAGE_LOCA_ALLOC_OOM,       ///< loca 副本 PSRAM 分配失败 / loca copy PSRAM allocation failed
    TTF_OPEN_STAGE_STB_INIT_FAIL,        ///< stbtt_InitFont 返回失败 / stbtt_InitFont rejected the working font
} ttf_font_open_stage_t;

typedef struct {
    ttf_font_open_stage_t stage; ///< 失败阶段 / Failure stage
    int err_no;                  ///< 捕获到的 errno / Captured errno
    bool io_error;               ///< 是否属瞬时卡 I/O 错 / Whether caused by transient card I/O
    uint32_t file_size;          ///< 文件字节数 / File size in bytes
    uint16_t num_tables;         ///< SFNT numTables / SFNT table count
    uint32_t magic;              ///< 前 4 字节魔数（大端）/ Leading 4-byte magic (big-endian)
    uint32_t need_bytes;         ///< 失败分配所需字节 / Requested allocation size
    uint32_t largest_psram;      ///< 当时最大连续 PSRAM 块 / Largest contiguous PSRAM block
    char missing_tag[5];         ///< 缺失或读错的表名 / Missing or failed SFNT table tag
    char path[TTF_FONT_PATH_MAX]; ///< 尝试打开的路径 / Attempted font path
} ttf_font_open_diag_t;

esp_err_t ttf_font_init(void);
esp_err_t ttf_font_open(const char* path);
/// 以流式模式（跳过 glyf/gvar 整表映射）打开 0 号槽字体；保留失败回退，用于系统界面快速切字。
/// Open slot 0 in stream-only mode (skipping whole-table glyf/gvar maps) with fallback for snappy UI font switches.
esp_err_t ttf_font_open_stream(const char* path);
/// 绘制前准备阅读设置字库，不改变游标。/ Prepare the reader UI face before drawing without moving the cursor.
void ttf_font_prepare_panel(const char *path);
/// 阅读设置临时选择流式字库；同路径复用 0 号槽。失败选择 0 号槽，不卸载正文或嵌字。调用方保存并还原游标。
/// Select a streamed reader UI face, reusing slot 0 on a path match. Failure selects 0 without evicting any face. Save/restore the cursor.
bool ttf_font_select_panel(const char *path);
/// 面板关闭时释放临时字库。/ Drop the temporary face when the reader panel closes.
void ttf_font_release_panel(void);
/// 以流式模式（跳过 glyf/gvar 整表映射）临时打开 0 号字体；PSRAM 余量充足时暂存原 0 号槽及字形缓存，
/// 避免锁屏卸载/重载阅读字体。失败时保持原 0 号槽完整。*stashed 指示是否已暂存旧槽。
/// Open a temporary slot-0 face in stream-only mode (no whole-table glyf/gvar map). When PSRAM headroom
/// permits, stash slot 0 and its caches so locking neither unloads nor reloads the reader face; failures keep slot 0 intact.
esp_err_t ttf_font_push_stream(const char* path, bool* stashed);
/// 释放临时锁屏字体并零耗时还原被暂存的 0 号槽及其字形/块缓存；无暂存槽时返回 false。
/// Unload the temporary lock face and restore the stashed slot 0 with its caches in place; false if none is stashed.
bool ttf_font_pop_stashed(void);
/// 上一次 `ttf_font_open` 失败是否来自卡上 I/O（而非文件本身无效）。
/// Whether the last `ttf_font_open` failed on card I/O rather than an invalid file.
bool ttf_font_open_io_error(void);
/// 最近一次目标字体打开尝试的结构化诊断（不受随后回退到旧字体/内建字体的覆盖）。
/// Structured diagnostics from the most recent target font open attempt (preserved across fallback restores).
const ttf_font_open_diag_t* ttf_font_last_open_diag(void);
const char* ttf_font_open_stage_name(ttf_font_open_stage_t stage);
esp_err_t ttf_font_open_builtin(void);
bool ttf_font_is_builtin(void);
bool ttf_font_path_is_builtin(const char* path);
void ttf_font_unload(void);
/// 按目录内容扩容，不限制字体数量；内存不足时保留已扫描项，可再次扫描重试。
/// Grow to fit the directories without a font-count cap; keep collected entries on OOM and allow rescanning.
int ttf_font_scan(void);
int ttf_font_count(void);
const ttf_font_item_t* ttf_font_item(int index);
const char* ttf_font_path(void);
const char* ttf_font_display_name(void);
/// 已知随附字体的中文名称；未知名称原样返回。/ Chinese names for bundled fonts; unknown names pass through.
const char* ttf_font_localized_name(const char* stem);
bool ttf_font_ready(void);
/// 0 号槽发生流式读错，正等待字体所有者重载。/ Slot 0 had a streaming read error and awaits an owner reload.
bool ttf_font_needs_reload(void);
/// 仅在预绘交还后调用；完整装载成功才替换旧槽并返回 true。
/// Call after prefetch hands back ownership; replaces the old slot and returns true only after a complete load.
bool ttf_font_retry_source(void);
/// 0 号槽稳定分页签名，相同字体的普通重开不改变它；不能用它判定流式内容完整性。
/// Stable slot-0 layout signature across ordinary reloads of the same face, not proof of stream integrity.
uint64_t ttf_font_layout_key(void);
/// 只检查当前字体的字符映射与常驻轮廓表存在性，不读卡、不生成字形或切换字体。
/// Check only the active cmap and resident outline table, without card reads, rasterization or font changes.
bool ttf_font_has_text(const char *text);
int ttf_ascender(int size);
int ttf_ascender_px(int pixel_height);
/// 当前字体在指定像素高下的 1em 实际字身高度（不含 hhea 额外上下留白）。
/// Active face's actual 1em body height in pixels at `pixel_height` (excluding extra hhea padding).
int ttf_em_px(int pixel_height);
/// 当前字体在指定像素高下、相对 1em 字身框顶部的基线偏移。
/// Baseline offset from the top of the 1em box for the active face at `pixel_height`.
int ttf_em_ascender_px(int pixel_height);
/// 将设计的 em 字号换算为活动字体的原生栅格高度，不缩放字形位图。
/// Convert a design em size to the active face's native raster height without bitmap scaling.
int ttf_em_height_px(int em_size);

/// 实际落笔的原文区间与字格；观察回调不得分配、读卡或重入字体。
/// Source bytes and actual pen cell; observers must not allocate, read files or reenter fonts.
typedef struct {
    size_t start, end; ///< 输入 UTF-8 字节区间 / Input UTF-8 byte span
    uint32_t codepoint; ///< 原始码点 / Original codepoint
    int x, y, width, height; ///< 推进字格 / Pen advance cell
} ttf_glyph_position_t;
typedef void (*ttf_glyph_observer_fn)(void *context, const ttf_glyph_position_t *position);
typedef struct { ttf_glyph_observer_fn record; void *context; } ttf_glyph_observer_t;

/// 可选逐字观察；空观察器保持原像素与推进。/ Optional observation with unchanged pixels and advances.
void ttf_draw_text_px_observed(uint8_t *fb, int x, int y, int px, const char *text,
    enum EpdFontFlags align, uint8_t fg, uint8_t bg, const ttf_glyph_observer_t *observer);
void ttf_draw_text_px_spaced_observed(uint8_t *fb, int x, int y, int px, const char *text,
    int tracking, uint8_t fg, uint8_t bg, const ttf_glyph_observer_t *observer);
void ttf_draw_text_px_fitted_observed(uint8_t *fb, int x, int y, int px, const char *text,
    int tracking, int width, uint8_t fg, uint8_t bg, const ttf_glyph_observer_t *observer);
int ttf_draw_text_px_vertical_observed(uint8_t *fb, int x, int y, int px, const char *text,
    int tracking, uint8_t fg, uint8_t bg, const ttf_glyph_observer_t *observer);

void ttf_draw_text(
    uint8_t* framebuffer, int x, int y, int size, const char* text,
    enum EpdFontFlags align, uint8_t fg, uint8_t bg
);

void ttf_draw_text_px(
    uint8_t* framebuffer, int x, int y, int pixel_height, const char* text,
    enum EpdFontFlags align, uint8_t fg, uint8_t bg
);
/// 以 12° 水平错切画同一字形缓存；基线、字距和字重保持不变，不另分配位图。
/// Draw the same cached glyphs with a 12-degree shear; keep baseline, spacing and stroke, without a second bitmap.
void ttf_draw_text_px_italic(uint8_t *fb, int x, int baseline, int px, const char *text, uint8_t fg, uint8_t bg);
/// 同一斜体指令可借用字格以支持选择。/ The same italic draw can expose glyph cells for selection.
void ttf_draw_text_px_italic_observed(uint8_t *fb, int x, int baseline, int px, const char *text,
    uint8_t fg, uint8_t bg, const ttf_glyph_observer_t *observer);
/// 将活动字体的原生字形写入有界覆盖率遮罩，复用现有字形缓存，不切换字库。
/// Rasterize the active native face into a bounded coverage mask, reusing its glyph cache.
bool ttf_text_mask_px(uint8_t *mask, unsigned width, unsigned height, int x,
                      int baseline, int pixel_height, const char *text);
/// 从左向右绘制，并在相邻字符之间加入固定像素间距。/ Draw left-aligned text with extra pixels between adjacent characters.
void ttf_draw_text_px_spaced(
    uint8_t* framebuffer, int x, int y, int pixel_height, const char* text,
    int tracking_px, uint8_t fg, uint8_t bg
);
/// 在汉字间均摊行尾余量；标点溢出时可小幅压缩字距。/ Distribute spare width across CJK gaps or slightly compress for hanging punctuation.
void ttf_draw_text_px_fitted(
    uint8_t* framebuffer, int x, int y, int pixel_height, const char* text,
    int tracking_px, int target_width, uint8_t fg, uint8_t bg
);
/// 覆盖率过半才落墨，像素只有 fg/bg。/ Ink only when coverage is over half; pixels are fg/bg only.
void ttf_draw_text_px_bw(
    uint8_t* framebuffer, int x, int y, int pixel_height, const char* text,
    enum EpdFontFlags align, uint8_t fg, uint8_t bg
);

/// 竖排：把每个字形在字身框内顺时针转 90° 后沿列向下排，返回推进的列高。
/// 字身框是 pixel_height 见方，(x, y) 是第一个字身框的左上角；拉丁字母、数字、括号和
/// 横向符号用它，汉字与假名保持正立由调用方直接绘制。
/// Vertical setting: turn each glyph 90° clockwise inside its em box and stack the boxes down a
/// column, returning the height consumed. The em box is pixel_height square and (x, y) is the
/// first box's top-left. Latin letters, digits, brackets and horizontal marks use it; ideographs
/// and kana stay upright and the caller draws them directly.
int ttf_draw_text_px_rotated(
    uint8_t* framebuffer, int x, int y, int pixel_height, const char* text,
    uint8_t fg, uint8_t bg
);

/// 竖排单列：从 (x, y) 的字身框起逐字向下，汉字与假名正立、全角句读抬到右上角、拉丁与括号
/// 转 90°；tracking_px 加在字与字之间，用来摊平列内余量。返回推进的列高。
/// One vertical column: glyphs run down from the em box at (x, y), with ideographs and kana
/// upright, fullwidth stops lifted to the top-right corner and Latin and brackets turned 90°.
/// tracking_px goes between glyphs and spreads a column's slack. Returns the height consumed.
int ttf_draw_text_px_vertical(
    uint8_t* framebuffer, int x, int y, int pixel_height, const char* text,
    int tracking_px, uint8_t fg, uint8_t bg
);

/// 竖排下一列能放多少像素：ttf_draw_text_px_vertical 的返回值口径，供界面排版预留位置。
/// How many pixels a vertical column of this text takes; same measure ttf_draw_text_px_vertical
/// returns, so UI layout can reserve room for it.
int ttf_vertical_text_height_px(int pixel_height, const char* text, int tracking_px);
/// 测量竖排中旋转墨迹的最大横向宽度，沿用绘制字体段，归还原字体槽。
/// Measure maximum cross-column ink width of rotated glyphs using the draw runs; restore the original face.
int ttf_vertical_rotated_ink_width_px(int pixel_height, const char *text);

/// 同步预读当前大字库中一批缺失字框；不适用或读错返回 false，调用方仍须按原顺序量字。
/// Warm missing bounds for one batch in the active large face. False disables hints; always measure in source order.
bool ttf_warm_bounds_px(int pixel_height, const uint32_t *codepoints, size_t count);
/// 同步预读至多 2 KiB 的 UTF-8 文本叶；不要求末尾 NUL，失败可回退到小批次。
/// Synchronously warm a UTF-8 leaf of at most 2 KiB without requiring a terminator. Fall back to small batches on failure.
bool ttf_warm_bounds_leaf_px(int pixel_height, const char *text, size_t bytes);
void ttf_measure_line(int size, const char* text, int* above, int* below);
/// 相对落笔点的墨迹半开区间，复用纵向度量的字框与描边。/ Pen-relative half-open ink bounds using the same box and stroke as vertical metrics.
bool ttf_horizontal_ink_px(int pixel_height, uint32_t cp, int edges[2]);
void ttf_measure_line_px(int pixel_height, const char* text, int* above, int* below);
int ttf_text_width_px(int pixel_height, const char* text);

/// 绘制期的字体切换点：从 offset 起改用 slot，直到下一个切换点。
/// A face switch while drawing: bytes from `offset` use `slot` until the next switch.
typedef struct {
    uint32_t offset; ///< text 内的字节偏移，首项必须为 0 / byte offset in text, first must be 0
    uint8_t slot; ///< 对应字体槽 / matching font slot
} ttf_run_t;

/// 指定下一次绘制按 run 换字体。runs 借用，须在整个绘制调用期间存活；
/// 传 NULL 或 0 恢复单字体。不改变行宽、字距与两端对齐的算法。
/// Set per-run faces for the next draw. runs are borrowed and must stay alive for the whole
/// call; NULL or 0 restores single-face drawing. Width, tracking and justification math is
/// unchanged.
void ttf_draw_set_runs(const ttf_run_t* runs, size_t count);
/// 首字符左侧留白，不生成位图；用于段首开标点的视觉对齐。
/// First-glyph left bearing without rasterizing; used for paragraph-opening punctuation alignment.
int ttf_text_left_bearing_px(int pixel_height, const char* text);
void ttf_set_weight(int wght);
/// Reader stroke adjustment -2..2, zero preserves native rasterization.
void ttf_set_stroke_adjust(int level);
int ttf_get_stroke_adjust(void);
/// 1/16像素笔画覆盖率微调，不改变字宽。/ Adjust stroke coverage in 1/16-pixel steps without changing advances.
void ttf_set_stroke_adjust_fine(int steps);
/// 同上，但有界绘制用：改值不丢弃字形缓存，画完由调用方恢复；缓存按笔画分别命中。
/// Same scale for a bounded paint: changes the value without dropping the glyph cache, and the
/// caller restores it; entries are keyed by stroke so both variants coexist.
void ttf_set_stroke_adjust_fine_scoped(int steps);
int ttf_get_stroke_adjust_fine(void);
/// 绘制时使用灰阶覆盖或二值边缘，复用同一份字形缓存，不改变字宽。/ Select gray coverage or binary edges while drawing, reusing glyphs without changing advances.
void ttf_set_antialias(bool enabled);
bool ttf_get_antialias(void);
/// 临时选择弱档覆盖率曲线，返回旧值。关闭抗锯齿优先；仅在串行绘制时使用并恢复。
/// Temporarily select the weak coverage curve and return the previous flag. Off takes precedence; restore after serialized drawing.
bool ttf_swap_weak_antialias(bool weak);
int ttf_get_weight(void);

void ttf_font_cache_clear(void);
/// 清空所有槽的字形位图、扩展字框和分块缓冲并把占用还回去，字体本身保持装载；返回回收的字节数。
/// 开书前调用：系统字体的缓存是 PSRAM 里最容易腾的一块，书内字体要的正是这块地方。
/// Drop every slot's glyph bitmaps, extended bounds and block buffers, keeping the
/// faces loaded; returns the bytes reclaimed. Call it before opening a book: the system face's
/// cache is the easiest PSRAM to reclaim and embedded faces need exactly that room.
size_t ttf_font_cache_clear_all(void);
/// 使用已抽出的精简子集 SFNT 光栅化 4bpp 紧凑预览位图（不改动任何字体槽）；调用方负责 heap_caps_free(*out_pixels)。
/// Rasterize a compact 4bpp preview bitmap from a minimal subset SFNT without touching font slots; caller frees *out_pixels.
bool ttf_font_raster_subset_preview(const uint8_t *sfnt, const uint16_t *gids, size_t count,
                                    int max_px, int max_width, int max_height,
                                    uint8_t **out_pixels, uint16_t *out_w, uint16_t *out_h);
void ttf_bench_begin(void);
void ttf_bench_end(ttf_bench_stats_t* out);
