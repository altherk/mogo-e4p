/*
 * SPDX-FileCopyrightText: 2026 mogo
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * 中文：每书独立排版快照存储（book_layout_profile.c）的宿主回归。覆盖首次写入建目录、
 *      全字段往返、多书隔离与覆盖、参数校验、哈希与完整路径双重匹配、CRC 与头部损坏、
 *      截断、空仓库、容量上限、删除幂等、.tmp 不残留，
 *      以及 FatFs 兼容的主文件→.bak→新主文件发布与中断恢复。
 *      磁盘格式在本文件里独立重算（魔数/版本/FNV-1a/CRC），因此同时是对落盘布局的交叉校验。
 * English: Host regression for the per-book layout snapshot store. Covers first-write parent creation,
 *          full-field round trip, per-book isolation and overwrite, argument validation, hash plus
 *          full-path matching, CRC and header corruption, truncation, empty store, capacity limit,
 *          idempotent removal, no leftover .tmp, and FatFs-safe primary→.bak→new-primary publishing with
 *          interrupted-publish recovery. The wire format is recomputed independently here
 *          (magic/version/FNV-1a/CRC), so this doubles as a cross-check of the on-disk layout.
 */
#include "book/book_layout_profile.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* reader_preset_sanitize 的真实实现依赖 settings.h 与 NVS，无法在宿主直接链接。
   这里用等价替身：未启用的槽位清零，启用时只做字符串 NUL 收尾，字段原样保留。
   字段归一化（字号/边距/行高钳制等）由 tools/reader_presets_host_test.py 覆盖。
   The real sanitize needs settings.h and NVS; this shim matches its storage-relevant behaviour.
   Field clamping is covered by tools/reader_presets_host_test.py. */
void reader_preset_sanitize(reader_preset_t *preset) {
    if (!preset) return;
    if (!preset->used) {
        memset(preset, 0, sizeof(*preset));
        return;
    }
    preset->name[sizeof(preset->name) - 1] = 0;
    preset->font_path[sizeof(preset->font_path) - 1] = 0;
    preset->background_path[sizeof(preset->background_path) - 1] = 0;
}

/* ---- 独立重算的磁盘格式 / Independently recomputed wire format ---- */
#define T_MAGIC UINT32_C(0x424c5031) /* "BLP1" */
#define T_VERSION 1u
#define T_HEADER_BYTES 16u           /* magic + version + count + payload_crc */
#define T_HASH_BYTES 8u
#define T_PATH_FIELD_MAX 288u

static uint64_t t_fnv1a(const char *s) {
    uint64_t h = UINT64_C(1469598103934665603);
    for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
        h ^= *p;
        h *= UINT64_C(1099511628211);
    }
    return h;
}

static uint32_t t_crc32(uint32_t crc, const void *data, size_t len) {
    const unsigned char *p = (const unsigned char *)data;
    crc = ~crc;
    for (size_t i = 0; i < len; ++i) {
        crc ^= p[i];
        for (int b = 0; b < 8; ++b) crc = (crc >> 1) ^ (0xEDB88320u & -(crc & 1u));
    }
    return ~crc;
}

static void put_u32(unsigned char *p, uint32_t v) { memcpy(p, &v, sizeof(v)); }
static uint32_t get_u32(const unsigned char *p) { uint32_t v; memcpy(&v, p, sizeof(v)); return v; }

/* ---- 小工具 / Small helpers ---- */
static const char *g_store;
static const char *g_parent;

static void join(char *out, size_t cap, const char *dir, const char *name) {
    int n = snprintf(out, cap, "%s/%s", dir, name);
    assert(n > 0 && (size_t)n < cap);
}

static bool file_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static unsigned char *slurp(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    assert(f);
    assert(fseek(f, 0, SEEK_END) == 0);
    const long size = ftell(f);
    assert(size > 0);
    assert(fseek(f, 0, SEEK_SET) == 0);
    unsigned char *buf = malloc((size_t)size);
    assert(buf);
    assert(fread(buf, 1, (size_t)size, f) == (size_t)size);
    assert(fclose(f) == 0);
    *len = (size_t)size;
    return buf;
}

static void spit(const char *path, const unsigned char *buf, size_t len) {
    FILE *f = fopen(path, "wb");
    assert(f);
    if (len) assert(fwrite(buf, 1, len, f) == len);
    assert(fclose(f) == 0);
}

/* 当前仓库的记录数与单条记录长度；调用方负责 free。 */
static unsigned char *read_store(size_t *len, uint32_t *count, size_t *record_bytes) {
    unsigned char *buf = slurp(g_store, len);
    assert(get_u32(buf) == T_MAGIC && get_u32(buf + 4) == T_VERSION);
    *count = get_u32(buf + 8);
    assert(*count <= BOOK_LAYOUT_PROFILE_MAX);
    if (*count == 0) {
        assert(*len == T_HEADER_BYTES);
        *record_bytes = 0;
        return buf;
    }
    assert((*len - T_HEADER_BYTES) % *count == 0);
    *record_bytes = (*len - T_HEADER_BYTES) / *count;
    assert(*record_bytes > T_HASH_BYTES + T_PATH_FIELD_MAX);
    return buf;
}

static uint32_t store_count(void) {
    size_t len = 0, record_bytes = 0;
    uint32_t count = 0;
    unsigned char *buf = read_store(&len, &count, &record_bytes);
    free(buf);
    return count;
}

/* 按当前记录数重算载荷 CRC 并写回头部，让被改动的字节只影响被测的那一项。
   Recompute the payload CRC so an edit only exercises the behaviour under test. */
static void reseal(unsigned char *buf, uint32_t count, size_t record_bytes) {
    put_u32(buf + 12, t_crc32(0, buf + T_HEADER_BYTES, (size_t)count * record_bytes));
}

/* 造一份字段各不相同的排版快照，全部取合法范围内的值。 */
static reader_preset_t make_preset(unsigned seed) {
    reader_preset_t p;
    memset(&p, 0, sizeof(p));
    p.used = true;
    p.book_px = (uint8_t)(20 + seed % 60);              /* 18..90 */
    p.weight_fine = (int8_t)((int)(seed % 9) - 4);       /* -32..32 */
    p.antialias = (uint8_t)(seed % 3);                   /* 0..2 */
    p.book_fonts = (uint8_t)(seed & 1u);
    p.margin_left = (uint8_t)(seed % 90);
    p.margin_right = (uint8_t)((seed * 3) % 90);
    p.margin_top = (uint8_t)(seed % 130);
    p.margin_bottom = (uint8_t)((seed * 5) % 130);
    p.line_spacing = (uint8_t)(100 + seed % 90);         /* 100..200 */
    p.paragraph_spacing = (uint8_t)((seed % 11) * 10);   /* 0..100 */
    p.tracking = (uint8_t)(seed % 30);
    p.indent = (uint8_t)(seed % 4);
    p.indent_adjust = (int8_t)((int)(seed % 21) - 10);
    p.vertical_text = (uint8_t)((seed >> 1) & 1u);
    p.text_ink = (uint8_t)((seed >> 2) & 1u);
    p.book_styles = (uint8_t)((seed >> 3) & 1u);
    p.title_style = (uint8_t)(seed % 4);
    p.title_size = (uint8_t)(24 + seed % 40);
    p.reading_line = (uint8_t)(seed % 4);
    p.reading_line_follow = (uint8_t)((seed >> 4) & 1u);
    p.reading_line_offset = (int8_t)(((int)(seed % 9) - 4) * 2);
    p.hide_images = (uint8_t)((seed >> 5) & 1u);
    p.statusbar = (uint8_t)((seed >> 6) & 1u);
    p.progress_bar = (uint8_t)((seed >> 7) & 1u);
    for (unsigned bar = 0; bar < 2; ++bar) {
        p.chrome_visible[bar] = (uint8_t)((seed + bar) & 1u);
        p.chrome_height[bar] = (uint8_t)(40 + (seed + bar * 7) % 40);
        for (unsigned slot = 0; slot < 3; ++slot)
            p.chrome_items[bar][slot] = (uint8_t)((seed + bar * 3 + slot) % 11);
    }
    for (unsigned i = 0; i < BOOK_GUIDE_FIELDS; ++i) p.guide.level[i] = (uint8_t)((seed + i) % 5);
    snprintf(p.name, sizeof(p.name), "样式 %u", seed);
    snprintf(p.font_path, sizeof(p.font_path), "/sdcard/fonts/face-%u.ttf", seed);
    snprintf(p.background_path, sizeof(p.background_path), "/sdcard/pictures/paper-%u.png", seed);
    return p;
}

static void expect_same(const reader_preset_t *a, const reader_preset_t *b) {
    assert(a->used == b->used);
    assert(!strcmp(a->name, b->name));
    assert(!strcmp(a->font_path, b->font_path));
    assert(!strcmp(a->background_path, b->background_path));
    assert(a->book_px == b->book_px && a->weight_fine == b->weight_fine);
    assert(a->antialias == b->antialias && a->book_fonts == b->book_fonts);
    assert(a->margin_left == b->margin_left && a->margin_right == b->margin_right);
    assert(a->margin_top == b->margin_top && a->margin_bottom == b->margin_bottom);
    assert(a->line_spacing == b->line_spacing && a->paragraph_spacing == b->paragraph_spacing);
    assert(a->tracking == b->tracking && a->indent == b->indent);
    assert(a->indent_adjust == b->indent_adjust);
    assert(a->vertical_text == b->vertical_text && a->text_ink == b->text_ink);
    assert(a->book_styles == b->book_styles);
    assert(a->title_style == b->title_style && a->title_size == b->title_size);
    assert(a->reading_line == b->reading_line && a->reading_line_follow == b->reading_line_follow);
    assert(a->reading_line_offset == b->reading_line_offset);
    assert(a->hide_images == b->hide_images && a->statusbar == b->statusbar);
    assert(a->progress_bar == b->progress_bar);
    for (unsigned bar = 0; bar < 2; ++bar) {
        assert(a->chrome_visible[bar] == b->chrome_visible[bar]);
        assert(a->chrome_height[bar] == b->chrome_height[bar]);
        for (unsigned slot = 0; slot < 3; ++slot)
            assert(a->chrome_items[bar][slot] == b->chrome_items[bar][slot]);
    }
    for (unsigned i = 0; i < BOOK_GUIDE_FIELDS; ++i)
        assert(a->guide.level[i] == b->guide.level[i]);
}

static void expect_loads(const char *book, const reader_preset_t *want) {
    reader_preset_t got;
    memset(&got, 0x5A, sizeof(got));
    assert(book_layout_profile_load(book, &got) == ESP_OK);
    expect_same(&got, want);
    assert(book_layout_profile_has(book));
}

static void expect_absent(const char *book) {
    reader_preset_t out;
    memset(&out, 0x5A, sizeof(out));
    const esp_err_t got = book_layout_profile_load(book, &out);
    if (got != ESP_ERR_NOT_FOUND) {
        fprintf(stderr, "expect_absent(%s): got 0x%x, want ESP_ERR_NOT_FOUND\n", book, (unsigned)got);
        assert(got == ESP_ERR_NOT_FOUND);
    }
    assert(!book_layout_profile_has(book));
}

/* ---- 用例 / Cases ---- */

static void case_missing(void) {
    /* 全新卡上没有任何快照：读必须报"没有"，不能报损坏。 */
    assert(!file_exists(g_store));
    expect_absent("/sdcard/books/a.epub");
}

static void case_first_write_creates_parent(void) {
    /* 首次写入时 .readpico 尚不存在，必须自动补建并且不留下 .tmp。 */
    struct stat st;
    assert(stat(g_parent, &st) != 0);
    const reader_preset_t want = make_preset(1);
    assert(book_layout_profile_save("/sdcard/books/a.epub", &want) == ESP_OK);
    assert(stat(g_parent, &st) == 0 && S_ISDIR(st.st_mode));
    assert(file_exists(g_store));
    char tmp[512];
    join(tmp, sizeof(tmp), g_parent, "book-layouts.bin.tmp");
    assert(!file_exists(tmp));
    expect_loads("/sdcard/books/a.epub", &want);
    assert(store_count() == 1);
}

static void case_roundtrip(void) {
    /* 全部字段都要原样落盘再读回，包括负数微调与阅读线五档。 */
    for (unsigned seed = 2; seed <= 6; ++seed) {
        char book[128];
        snprintf(book, sizeof(book), "/sdcard/books/round-%u.epub", seed);
        const reader_preset_t want = make_preset(seed);
        assert(book_layout_profile_save(book, &want) == ESP_OK);
        expect_loads(book, &want);
    }
    /* 未启用的快照保存后必须变成"已启用"，否则打开书时会当成没有快照。 */
    reader_preset_t blank = make_preset(7);
    blank.used = false;
    assert(book_layout_profile_save("/sdcard/books/blank.epub", &blank) == ESP_OK);
    reader_preset_t got;
    assert(book_layout_profile_load("/sdcard/books/blank.epub", &got) == ESP_OK);
    assert(got.used);
    assert(store_count() == 7);
}

static void case_isolation_and_update(void) {
    const char *a = "/sdcard/books/iso-a.epub";
    const char *b = "/sdcard/books/iso-b.epub";
    const char *c = "/sdcard/books/iso-c.epub";
    const reader_preset_t pa = make_preset(11), pb = make_preset(12), pc = make_preset(13);
    assert(book_layout_profile_save(a, &pa) == ESP_OK);
    assert(book_layout_profile_save(b, &pb) == ESP_OK);
    assert(book_layout_profile_save(c, &pc) == ESP_OK);
    /* 全局默认键与真实书路径互不干扰。 */
    const reader_preset_t fallback = make_preset(14);
    assert(book_layout_profile_save(BOOK_LAYOUT_DEFAULT_KEY, &fallback) == ESP_OK);
    expect_loads(a, &pa);
    expect_loads(b, &pb);
    expect_loads(c, &pc);
    expect_loads(BOOK_LAYOUT_DEFAULT_KEY, &fallback);

    /* 覆盖其中一本，其余两本与默认键必须纹丝不动，且记录数不增长。 */
    const uint32_t before = store_count();
    const reader_preset_t pa2 = make_preset(21);
    assert(book_layout_profile_save(a, &pa2) == ESP_OK);
    assert(store_count() == before);
    expect_loads(a, &pa2);
    expect_loads(b, &pb);
    expect_loads(c, &pc);
    expect_loads(BOOK_LAYOUT_DEFAULT_KEY, &fallback);
}

static void case_args(void) {
    const reader_preset_t p = make_preset(31);
    reader_preset_t out;
    char overlong[512];
    memset(overlong, 'x', sizeof(overlong) - 1);
    overlong[sizeof(overlong) - 1] = 0;

    assert(book_layout_profile_save(NULL, &p) == ESP_ERR_INVALID_ARG);
    assert(book_layout_profile_save("", &p) == ESP_ERR_INVALID_ARG);
    assert(book_layout_profile_save(overlong, &p) == ESP_ERR_INVALID_ARG);
    assert(book_layout_profile_save("/sdcard/books/args.epub", NULL) == ESP_ERR_INVALID_ARG);
    assert(book_layout_profile_load(NULL, &out) == ESP_ERR_INVALID_ARG);
    assert(book_layout_profile_load("", &out) == ESP_ERR_INVALID_ARG);
    assert(book_layout_profile_load(overlong, &out) == ESP_ERR_INVALID_ARG);
    assert(book_layout_profile_load("/sdcard/books/args.epub", NULL) == ESP_ERR_INVALID_ARG);
    assert(book_layout_profile_remove(NULL) == ESP_ERR_INVALID_ARG);
    assert(book_layout_profile_remove("") == ESP_ERR_INVALID_ARG);
    assert(book_layout_profile_remove(overlong) == ESP_ERR_INVALID_ARG);
    /* 参数错误不得留下任何记录。超长路径在读路径上同样被拒，不会退化成"没有"。 */
    expect_absent("/sdcard/books/args.epub");
    assert(book_layout_profile_load(overlong, &out) == ESP_ERR_INVALID_ARG);
    assert(!book_layout_profile_has(overlong));
}

/* 发布路径必须兼容 FatFs「rename 不能覆盖已存在目标」：旧主文件先改名为 .bak，再发布 .tmp，
   成功后删除 .bak；发布中断只剩 .bak 时读侧要能恢复。 */
/* Publishing must work on FatFs, where rename cannot replace an existing target: move the old
   primary to .bak, publish .tmp, then drop .bak; an interrupted publish leaving only .bak must
   still be readable. */
static void case_publish_backup(void) {
    const char *book = "/sdcard/books/backup.epub";
    const reader_preset_t first = make_preset(71), second = make_preset(72), third = make_preset(73);
    char bak[512];
    join(bak, sizeof(bak), g_parent, "book-layouts.bin.bak");

    assert(book_layout_profile_save(book, &first) == ESP_OK);
    assert(!file_exists(bak));
    /* 覆盖已有仓库（目标已存在）同样必须成功。 */
    assert(book_layout_profile_save(book, &second) == ESP_OK);
    expect_loads(book, &second);
    assert(!file_exists(bak));

    /* 模拟发布中断：旧主文件已改名为 .bak、新主文件尚未就位。 */
    assert(rename(g_store, bak) == 0);
    expect_loads(book, &second);
    /* 下一次保存以 .bak 为底稿继续，成功后清掉 .bak。 */
    assert(book_layout_profile_save(book, &third) == ESP_OK);
    expect_loads(book, &third);
    assert(file_exists(g_store));
    assert(!file_exists(bak));

    /* 连续覆盖多次与删除都不得残留 .bak。 */
    for (unsigned seed = 74; seed < 78; ++seed) {
        const reader_preset_t again = make_preset(seed);
        assert(book_layout_profile_save(book, &again) == ESP_OK);
        expect_loads(book, &again);
        assert(!file_exists(bak));
    }
    assert(book_layout_profile_remove(book) == ESP_OK);
    expect_absent(book);
    assert(!file_exists(bak));
}

/* 把仓库收敛到只剩一条记录，后续的磁盘格式用例才能精确定位被改的字节。 */
static void reduce_to_single(const char *keep) {
    const char *others[] = {
        "/sdcard/books/a.epub", "/sdcard/books/blank.epub",
        "/sdcard/books/iso-a.epub", "/sdcard/books/iso-b.epub", "/sdcard/books/iso-c.epub",
        BOOK_LAYOUT_DEFAULT_KEY,
    };
    for (size_t i = 0; i < sizeof(others) / sizeof(others[0]); ++i)
        if (strcmp(others[i], keep)) assert(book_layout_profile_remove(others[i]) == ESP_OK);
    for (unsigned seed = 2; seed <= 6; ++seed) {
        char book[128];
        snprintf(book, sizeof(book), "/sdcard/books/round-%u.epub", seed);
        if (strcmp(book, keep)) assert(book_layout_profile_remove(book) == ESP_OK);
    }
    assert(store_count() == 1);
}

static void case_hash_and_path_match(void) {
    /* 只留一条记录，逐项破坏匹配条件，确认不会张冠李戴。 */
    const char *book = "/sdcard/books/match.epub";
    const reader_preset_t want = make_preset(41);
    assert(book_layout_profile_save(book, &want) == ESP_OK);
    reduce_to_single(book);

    size_t len = 0, record_bytes = 0;
    uint32_t count = 0;
    unsigned char *buf = read_store(&len, &count, &record_bytes);
    assert(count == 1);
    const uint64_t hash = t_fnv1a(book);
    assert(!memcmp(buf + T_HEADER_BYTES, &hash, T_HASH_BYTES));
    assert(!strcmp((const char *)(buf + T_HEADER_BYTES + T_HASH_BYTES), book));

    unsigned char *edited = malloc(len);
    assert(edited);

    /* 哈希对、路径不对：完整路径校验必须拦住。 */
    memcpy(edited, buf, len);
    memset(edited + T_HEADER_BYTES + T_HASH_BYTES, 'z', 16);
    reseal(edited, count, record_bytes);
    spit(g_store, edited, len);
    expect_absent(book);

    /* 路径对、哈希不对：哈希校验必须拦住。 */
    memcpy(edited, buf, len);
    memset(edited + T_HEADER_BYTES, 0, T_HASH_BYTES);
    reseal(edited, count, record_bytes);
    spit(g_store, edited, len);
    expect_absent(book);

    /* 两项都恢复后必须重新可读。 */
    spit(g_store, buf, len);
    expect_loads(book, &want);
    free(edited);
    free(buf);
}

static void case_corruption(void) {
    const char *book = "/sdcard/books/match.epub";
    const reader_preset_t want = make_preset(41);
    size_t len = 0, record_bytes = 0;
    uint32_t count = 0;
    unsigned char *buf = read_store(&len, &count, &record_bytes);
    assert(count == 1);
    unsigned char *edited = malloc(len);
    assert(edited);
    reader_preset_t out;

    /* 载荷被改动且 CRC 未同步：即使命中记录也不得采信。 */
    memcpy(edited, buf, len);
    edited[T_HEADER_BYTES + T_HASH_BYTES + 4] ^= 0x40;
    spit(g_store, edited, len);
    assert(book_layout_profile_load(book, &out) == ESP_ERR_INVALID_STATE);
    assert(!book_layout_profile_has(book));

    /* 魔数、版本、记录数越界。 */
    memcpy(edited, buf, len);
    put_u32(edited, T_MAGIC ^ 1u);
    spit(g_store, edited, len);
    assert(book_layout_profile_load(book, &out) == ESP_ERR_INVALID_STATE);

    memcpy(edited, buf, len);
    put_u32(edited + 4, T_VERSION + 1u);
    spit(g_store, edited, len);
    assert(book_layout_profile_load(book, &out) == ESP_ERR_INVALID_STATE);

    memcpy(edited, buf, len);
    put_u32(edited + 8, BOOK_LAYOUT_PROFILE_MAX + 1u);
    spit(g_store, edited, len);
    assert(book_layout_profile_load(book, &out) == ESP_ERR_INVALID_STATE);

    /* 头部不足、记录被截断、空文件。 */
    spit(g_store, buf, T_HEADER_BYTES - 1);
    assert(book_layout_profile_load(book, &out) == ESP_ERR_INVALID_STATE);
    spit(g_store, buf, len - 1);
    assert(book_layout_profile_load(book, &out) == ESP_ERR_INVALID_STATE);
    spit(g_store, buf, 0);
    assert(book_layout_profile_load(book, &out) == ESP_ERR_INVALID_STATE);

    /* 读不出来的仓库同样必须拒绝写入，否则下一次保存会把别人的快照静默丢掉。
       A store that cannot be read must also refuse writes, or the next save silently drops snapshots. */
    const reader_preset_t probe = make_preset(42);
    /* 载荷被改（CRC 未同步）。 */
    memcpy(edited, buf, len);
    edited[T_HEADER_BYTES + T_HASH_BYTES + 4] ^= 0x40;
    spit(g_store, edited, len);
    assert(book_layout_profile_save("/sdcard/books/other.epub", &probe) == ESP_ERR_INVALID_STATE);
    assert(book_layout_profile_remove(book) == ESP_ERR_INVALID_STATE);
    {
        size_t now_len = 0;
        unsigned char *now = slurp(g_store, &now_len);
        assert(now_len == len && !memcmp(now, edited, len)); /* 原文件一个字节都不能动 */
        free(now);
    }
    /* 版本不符。 */
    memcpy(edited, buf, len);
    put_u32(edited + 4, T_VERSION + 1u);
    spit(g_store, edited, len);
    assert(book_layout_profile_save("/sdcard/books/other.epub", &probe) == ESP_ERR_INVALID_STATE);
    /* 记录截断。 */
    spit(g_store, buf, len - 1);
    assert(book_layout_profile_save("/sdcard/books/other.epub", &probe) == ESP_ERR_INVALID_STATE);
    assert(book_layout_profile_remove(book) == ESP_ERR_INVALID_STATE);

    /* 恢复后仍可读可写，说明上面的失败都只影响被改动的那一项。 */
    spit(g_store, buf, len);
    expect_loads(book, &want);
    assert(book_layout_profile_save("/sdcard/books/other.epub", &probe) == ESP_OK);
    expect_loads("/sdcard/books/other.epub", &probe);
    assert(book_layout_profile_remove("/sdcard/books/other.epub") == ESP_OK);
    expect_absent("/sdcard/books/other.epub");
    free(edited);
    free(buf);
}

/* case_empty_store 里重新起步的那条记录，后续用例要确认它没被波及。 */
static reader_preset_t s_fresh;

static void case_empty_store(void) {
    /* 删掉最后一条记录后，仓库是"空"而不是"损坏"，读任何书都应报没有。 */
    assert(book_layout_profile_remove("/sdcard/books/match.epub") == ESP_OK);
    expect_absent("/sdcard/books/match.epub");
    expect_absent(BOOK_LAYOUT_DEFAULT_KEY);
    expect_absent("/sdcard/books/anything.epub");

    /* 空仓库下保存必须能重新起步。 */
    s_fresh = make_preset(61);
    assert(book_layout_profile_save("/sdcard/books/fresh.epub", &s_fresh) == ESP_OK);
    expect_loads("/sdcard/books/fresh.epub", &s_fresh);
    assert(store_count() == 1);
}

static void case_remove(void) {
    const char *keep = "/sdcard/books/keep.epub";
    const char *drop = "/sdcard/books/drop.epub";
    const reader_preset_t pk = make_preset(51), pd = make_preset(52);
    assert(book_layout_profile_save(keep, &pk) == ESP_OK);
    assert(book_layout_profile_save(drop, &pd) == ESP_OK);
    expect_loads(drop, &pd);

    assert(book_layout_profile_remove(drop) == ESP_OK);
    expect_absent(drop);
    /* 删除不得波及别的书。 */
    expect_loads(keep, &pk);
    expect_loads("/sdcard/books/fresh.epub", &s_fresh);
    /* 重复删除是幂等的。 */
    assert(book_layout_profile_remove(drop) == ESP_OK);
    expect_absent(drop);
    expect_loads(keep, &pk);
    expect_loads("/sdcard/books/fresh.epub", &s_fresh);
}

static void case_capacity(void) {
    /* 先清空前面用例留下的记录，容量上限才有确定的起点。 */
    assert(book_layout_profile_remove("/sdcard/books/fresh.epub") == ESP_OK);
    assert(book_layout_profile_remove("/sdcard/books/keep.epub") == ESP_OK);
    assert(store_count() == 0);

    /* 填满容量上限，再多一条必须拒绝且不破坏已有数据。 */
    for (unsigned i = 0; i < BOOK_LAYOUT_PROFILE_MAX; ++i) {
        char book[128];
        snprintf(book, sizeof(book), "/sdcard/books/cap-%03u.epub", i);
        const reader_preset_t p = make_preset(100 + i);
        assert(book_layout_profile_save(book, &p) == ESP_OK);
    }
    assert(store_count() == BOOK_LAYOUT_PROFILE_MAX);
    const reader_preset_t first = make_preset(100);
    const reader_preset_t last = make_preset(100 + BOOK_LAYOUT_PROFILE_MAX - 1);
    expect_loads("/sdcard/books/cap-000.epub", &first);
    expect_loads("/sdcard/books/cap-255.epub", &last);

    const reader_preset_t overflow = make_preset(7);
    assert(book_layout_profile_save("/sdcard/books/cap-overflow.epub", &overflow) == ESP_ERR_NO_MEM);
    expect_absent("/sdcard/books/cap-overflow.epub");
    expect_loads("/sdcard/books/cap-000.epub", &first);
    expect_loads("/sdcard/books/cap-255.epub", &last);
    assert(store_count() == BOOK_LAYOUT_PROFILE_MAX);

    /* 已满时覆盖已有记录仍然允许。 */
    const reader_preset_t updated = make_preset(9);
    assert(book_layout_profile_save("/sdcard/books/cap-000.epub", &updated) == ESP_OK);
    expect_loads("/sdcard/books/cap-000.epub", &updated);
    expect_loads("/sdcard/books/cap-255.epub", &last);
    assert(store_count() == BOOK_LAYOUT_PROFILE_MAX);

    /* 满仓时删除一条后又能新增。 */
    assert(book_layout_profile_remove("/sdcard/books/cap-255.epub") == ESP_OK);
    assert(book_layout_profile_save("/sdcard/books/cap-overflow.epub", &overflow) == ESP_OK);
    expect_loads("/sdcard/books/cap-overflow.epub", &overflow);

    char tmp[512];
    join(tmp, sizeof(tmp), g_parent, "book-layouts.bin.tmp");
    assert(!file_exists(tmp));
}

/* 定位失败用例用；加 -DLAYOUT_TRACE 打开。/ Case trace, enabled with -DLAYOUT_TRACE. */
#ifdef LAYOUT_TRACE
#define TRACE(name) fprintf(stderr, "[case] %s\n", name)
#else
#define TRACE(name) ((void)0)
#endif

int main(int argc, char **argv) {
    assert(argc == 2);
    const char *dir = argv[1];
    static char store[512], parent[512];
    join(parent, sizeof(parent), dir, ".readpico");
    join(store, sizeof(store), parent, "book-layouts.bin");
    g_store = store;
    g_parent = parent;

    TRACE("missing"); case_missing();
    TRACE("first_write_creates_parent"); case_first_write_creates_parent();
    TRACE("roundtrip"); case_roundtrip();
    TRACE("isolation_and_update"); case_isolation_and_update();
    TRACE("publish_backup"); case_publish_backup();
    TRACE("args"); case_args();
    TRACE("hash_and_path_match"); case_hash_and_path_match();
    TRACE("corruption"); case_corruption();
    TRACE("empty_store"); case_empty_store();
    TRACE("remove"); case_remove();
    TRACE("capacity"); case_capacity();    puts("PASS: per-book layout snapshot store round trip, isolation, hash plus full-path match, "
         "CRC and header corruption, truncation, empty store, capacity limit, idempotent removal");
    return 0;
}
