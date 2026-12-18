#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# 中文：验证轻量 TTF 预览抽字/LRU 缓存、流式打开、包围盒缓存以及阅读字体页纯白卡片无灰底绘制。
# English: Verify lightweight TTF preview subsetting/LRU cache, stream open, bbox cache, and pure-white reading font picker cards.
import re
import struct
import subprocess
import tempfile
from pathlib import Path
from home_cover_cache_host_test import function

ROOT = Path(__file__).resolve().parents[1]
BUILTIN = (ROOT / "main/assets/builtin.ttf").read_bytes()
CLOCK_TTF = (ROOT / "main/assets/clock-font/ChakraPetch-Bold.ttf").read_bytes()
BOOK = ROOT / "main/apps/app_book.c"


def build_unit(book_draw_code: str) -> str:
    return r'''
#include "ttf_font.h"
#include "ttf_font_preview.h"
#include "ttf_block_cache.h"
#include "apps/reader_font_picker.h"
#include <assert.h>
#include <fcntl.h>
#include <stdalign.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef union { max_align_t align; size_t bytes; } alloc_hdr_t;
static size_t s_live, s_peak;
static unsigned s_opens, s_closes;
static size_t s_read_bytes, s_read_calls;
static bool trace_headers, trace_variable, reject_run;
static size_t fail_call;
static size_t backwards;
static off_t last_header;
static bool reject_boxes, fail_header, fail_outline;
static unsigned box_attempts;
static size_t s_largest_psram = 8u * 1024u * 1024u;

size_t heap_caps_get_largest_free_block(int caps) { (void)caps; return s_largest_psram; }
void *heap_caps_malloc(size_t n, int caps) {
    (void)caps;
    if (reject_run && n == TTF_IO_RUN_MAX * TTF_IO_BLOCK) return NULL;
    if (reject_boxes) { ++box_attempts; return NULL; }
    alloc_hdr_t *p = malloc(sizeof(*p) + n);
    assert(p);
    p->bytes = n;
    s_live += n;
    if (s_live > s_peak) s_peak = s_live;
    return p + 1;
}
void *heap_caps_calloc(size_t n, size_t s, int caps) {
    void *p = heap_caps_malloc(n * s, caps);
    memset(p, 0, n * s);
    return p;
}
void *heap_caps_realloc(void *p, size_t n, int caps) {
    if (!p) return heap_caps_malloc(n, caps);
    if (reject_boxes) { ++box_attempts; return NULL; }
    alloc_hdr_t *a = (alloc_hdr_t *)p - 1;
    size_t old = a->bytes;
    alloc_hdr_t *next = realloc(a, sizeof(*next) + n);
    assert(next);
    next->bytes = n;
    s_live = s_live - old + n;
    if (s_live > s_peak) s_peak = s_live;
    return next + 1;
}
void heap_caps_free(void *p) {
    if (!p) return;
    alloc_hdr_t *a = (alloc_hdr_t *)p - 1;
    assert(s_live >= a->bytes);
    s_live -= a->bytes;
    free(a);
}
size_t heap_caps_get_allocated_size(void *p) {
    assert(p);
    return ((alloc_hdr_t *)p - 1)->bytes;
}

int preview_test_open(const char *path, int flags, ...) {
    int fd = open(path, flags, 0600);
    if (fd >= 0) ++s_opens;
    return fd;
}
int preview_test_close(int fd) {
    ++s_closes;
    return close(fd);
}
ssize_t preview_test_read(int fd, void *buf, size_t n) {
    if ((fail_header && n == 10) || (fail_outline && n > 10)) return -1;
    if (fail_call && fail_call == s_read_calls + 1) return -1;
    if (trace_headers || trace_variable) {
        if (trace_headers) assert(n == 10);
        off_t pos = lseek(fd, 0, SEEK_CUR);
        assert(pos >= 0);
        if (pos < last_header) ++backwards;
        last_header = pos;
    }
    ssize_t got = read(fd, buf, n);
    if (got > 0) { s_read_bytes += (size_t)got; ++s_read_calls; }
    return got;
}

const char *app_settings_fonts_dir(void) { return "/absent"; }
const char *app_settings_font_path(void) { return "builtin"; }

static uint8_t s_fb[684 * 1216];
static unsigned s_dark_pixels;
int epd_rotated_display_width(void){return 684;}
void epd_draw_pixel(int x, int y, uint8_t c, uint8_t *fb) {
    if (!fb || x < 0 || x >= 684 || y < 0 || y >= 1216) return;
    fb[y * 684 + x] = c;
    if (c < 0xF0) ++s_dark_pixels;
}

static const void *s_seen[2048];
static unsigned s_seen_n;
static void visit_count(void *ctx, const void *p) {
    if (!p) return;
    for (unsigned i = 0; i < s_seen_n; ++i) assert(s_seen[i] != p);
    assert(s_seen_n < 2048);
    s_seen[s_seen_n++] = p;
    *(size_t *)ctx += heap_caps_get_allocated_size((void *)p);
}

static void check_all_memory_accounted(void) {
    size_t total = 0;
    s_seen_n = 0;
    ttf_font_visit_allocations(visit_count, &total);
    ttf_font_preview_visit_allocations(visit_count, &total);
    assert(total == s_live);
}

/* ---- 验证阅读字体选择面板纯白卡片、无灰底、不调用 ttf_font_open ---- */
#define UI_GRAY_WHITE 255
#define UI_GRAY_BLACK 0
#define BOOK_FONT_PAGE 9
static int s_font_page;
static bool s_picker_system_scale;
static unsigned s_picker_scale = 100;
static unsigned s_picker_card_fills, s_picker_frames, s_picker_dots, s_picker_fallbacks;
static bool s_picker_saw_gray_card;
static ttf_font_item_t s_mock_items[3];
static int s_mock_count;
static int app_settings_system_font_size(void) { return (int)s_picker_scale; }
static int ui_text_effective_px(int px) {
    assert(s_picker_system_scale);
    return ((px + 2) * (int)s_picker_scale + 50) / 100;
}
static void ui_text_set_system_scale(bool on) { s_picker_system_scale = on; }
typedef int app_panel_font_t;
static app_panel_font_t app_font_begin_reader_panel(void){ui_text_set_system_scale(true);return 1;}
static void app_font_end_reader_panel(app_panel_font_t saved){assert(saved==1);ui_text_set_system_scale(false);}

#ifndef ui_tr
static const char *ui_tr(const char *s) { return s; }
#endif
static void copy_text(char *dst, size_t cap, const char *src) { snprintf(dst, cap, "%s", src ? src : ""); }
static void fit_fixed_text(char *text, int px, int width) { (void)text; (void)px; (void)width; }
static EpdRect ui_inset_rect(EpdRect r, int pad) { return (EpdRect){r.x + pad, r.y + pad, r.width - pad * 2, r.height - pad * 2}; }
static void draw_sheet(uint8_t *fb, int top, const char *title) { (void)fb; (void)top; (void)title; }
static void draw_sheet_back(uint8_t *fb, int top) { (void)fb; (void)top; }
static void ui_text_box(uint8_t *fb, EpdRect box, int px, const char *text, enum EpdFontFlags align, bool inv) {
    (void)fb; (void)box; (void)px; (void)align; (void)inv;
    if (box.height >= 80 && text && *text) ++s_picker_fallbacks;
}
static void reader_panel_text_vc(uint8_t *fb, int x, int cy, int px, const char *text, enum EpdFontFlags align, bool inv) {
    (void)fb; (void)x; (void)cy; (void)px; (void)text; (void)align; (void)inv;
}
static void ui_fill_round_rect(uint8_t *fb, EpdRect r, int radius, uint8_t color) {
    (void)fb; (void)r; (void)radius;
    ++s_picker_card_fills;
    if (color != UI_GRAY_WHITE) s_picker_saw_gray_card = true;
}
static void ui_draw_control_frame(uint8_t *fb, EpdRect r, int radius, uint8_t color) {
    (void)fb; (void)r; (void)radius; (void)color;
    ++s_picker_frames;
}
static void epd_fill_circle(int x, int y, int r, uint8_t color, uint8_t *fb) {
    (void)x; (void)y; (void)r; (void)color; (void)fb;
    ++s_picker_dots;
}
static int mock_font_count(void) { return s_mock_count; }
static const ttf_font_item_t *mock_font_item(int i) { return (i >= 0 && i < s_mock_count) ? &s_mock_items[i] : NULL; }

#define ttf_font_count mock_font_count
#define ttf_font_item mock_font_item
''' + book_draw_code + r'''
#undef ttf_font_count
#undef ttf_font_item

int main(int argc, char **argv) {
    assert(argc == 8);
    const char *cjk_ttf = argv[1];
    const char *latin_ttf = argv[2];
    const char *otto_ttf = argv[3];
    const char *corrupt_ttf = argv[4];
    const char *missing_ttf = argv[5];
    const char *large_ttf = argv[6], *variable = argv[7];

    // 1. 先打开活动阅读字体并预热字形缓存。/ Open active reading font and warm its glyph cache.
    assert(ttf_font_open(cjk_ttf) == ESP_OK);
    assert(!strcmp(ttf_font_path(), cjk_ttf));
    memset(s_fb, 0xFF, sizeof(s_fb));
    ttf_draw_text_px(s_fb, 40, 80, 28, "思源黑体", EPD_DRAW_ALIGN_LEFT, 0, 15);
    check_all_memory_accounted();

    // 面板不占书内字体槽；相同路径零重开，读卡失败和内存不足不换掉正文。
    // Preserve reader slots, reuse matching paths, and keep the live face through I/O or memory failures.
    unsigned panel_opens = s_opens;
    ttf_font_prepare_panel(cjk_ttf);
    assert(ttf_font_select_panel(cjk_ttf) && ttf_font_selected()==0 && s_opens==panel_opens);
    ttf_font_prepare_panel(latin_ttf);
    assert(ttf_font_selected()==0 && ttf_font_select_panel(latin_ttf));
    assert(ttf_font_selected()>=TTF_FONT_SLOTS && !strcmp(ttf_font_path(),cjk_ttf));
    assert(ttf_font_has_text("123") && !ttf_font_has_text("中文"));
    ttf_draw_text_px(s_fb, 40, 80, 28, "123", EPD_DRAW_ALIGN_LEFT, 0, 15);
    check_all_memory_accounted();
    ttf_font_select(0);
    ttf_font_prepare_panel(latin_ttf);
    assert(s_opens==panel_opens+1 && ttf_font_has_text("思源黑体"));
    ttf_font_prepare_panel(missing_ttf);
    assert(!ttf_font_select_panel(missing_ttf) && !ttf_font_selected() && !strcmp(ttf_font_path(),cjk_ttf));
    s_largest_psram=1024;
    ttf_font_prepare_panel(latin_ttf);
    assert(!ttf_font_select_panel(latin_ttf) && ttf_font_has_text("思源黑体"));
    s_largest_psram=8u*1024u*1024u;
    ttf_font_release_panel();
    check_all_memory_accounted();

    // 2. 轻量预览不得替换或卸载 0 号活动槽，且读字节远小于整份字体。
    // Lightweight preview must leave slot 0 untouched and read far fewer bytes than the full file.
    unsigned opens_before = s_opens;
    size_t read_before = s_read_bytes;
    assert(ttf_font_preview_prepare(cjk_ttf, "思源黑体", 27, 148, 102));
    size_t cjk_preview_read = s_read_bytes - read_before;
    assert(s_opens == opens_before + 1);
    assert(cjk_preview_read > 0 && cjk_preview_read < 64u * 1024u);
    assert(!strcmp(ttf_font_path(), cjk_ttf));

    read_before = s_read_bytes;
    assert(ttf_font_preview_prepare(latin_ttf, "Clock 123", 27, 148, 102));
    assert(s_read_bytes - read_before < 48u * 1024u);
    assert(!strcmp(ttf_font_path(), cjk_ttf));

    // 3. 缓存命中零文件打开、零读卡，纯绘制产出非空像素。
    // Cache hit performs zero opens/reads and pure drawing paints non-empty pixels.
    opens_before = s_opens;
    read_before = s_read_bytes;
    assert(ttf_font_preview_prepare(cjk_ttf, "思源黑体", 27, 148, 102));
    assert(s_opens == opens_before && s_read_bytes == read_before);
    memset(s_fb, 0xFF, sizeof(s_fb));
    s_dark_pixels = 0;
    assert(ttf_font_preview_draw_cached(s_fb, 126, 700, cjk_ttf, "思源黑体", 27, 148, 102));
    assert(s_dark_pixels > 40);
    assert(s_opens == opens_before && s_read_bytes == read_before);

    // 4. 负缓存与不支持格式（OTTO/损坏/缺失/缺字）安全失败且重试不重复读卡。
    // Negative caching: OTTO, corrupt, missing, and unmapped labels fail safely without re-opening.
    assert(!ttf_font_preview_prepare(otto_ttf, "OTTO", 27, 148, 102));
    assert(!ttf_font_preview_prepare(corrupt_ttf, "Bad", 27, 148, 102));
    assert(!ttf_font_preview_prepare(missing_ttf, "None", 27, 148, 102));
    assert(!ttf_font_preview_prepare(latin_ttf, "中文字体", 27, 148, 102));
    opens_before = s_opens;
    read_before = s_read_bytes;
    assert(!ttf_font_preview_prepare(otto_ttf, "OTTO", 27, 148, 102));
    assert(!ttf_font_preview_prepare(corrupt_ttf, "Bad", 27, 148, 102));
    assert(!ttf_font_preview_prepare(missing_ttf, "None", 27, 148, 102));
    assert(!ttf_font_preview_prepare(latin_ttf, "中文字体", 27, 148, 102));
    assert(s_opens == opens_before && s_read_bytes == read_before);
    check_all_memory_accounted();

    // 5. 验证真实 draw_font_picker：卡片全部纯白无灰底，零 ttf_font_open，损坏项安全回退文本。
    // Verify real draw_font_picker: pure-white cards with no gray fills, zero ttf_font_open, safe text fallback.
    snprintf(s_mock_items[0].name, sizeof(s_mock_items[0].name), "Hei");
    snprintf(s_mock_items[0].path, sizeof(s_mock_items[0].path), "%s", cjk_ttf);
    snprintf(s_mock_items[1].name, sizeof(s_mock_items[1].name), "Clock 123");
    snprintf(s_mock_items[1].path, sizeof(s_mock_items[1].path), "%s", latin_ttf);
    snprintf(s_mock_items[2].name, sizeof(s_mock_items[2].name), "Broken");
    snprintf(s_mock_items[2].path, sizeof(s_mock_items[2].path), "%s", corrupt_ttf);
    s_mock_count = 3;
    s_font_page = 0;
    s_picker_scale = 100;
    prepare_font_picker_previews();
    assert(!s_picker_system_scale);
    opens_before = s_opens;
    read_before = s_read_bytes;
    s_picker_card_fills = s_picker_frames = s_picker_dots = s_picker_fallbacks = 0;
    s_picker_saw_gray_card = false;
    s_dark_pixels = 0;
    ui_text_set_system_scale(true);
    draw_font_picker(s_fb);
    ui_text_set_system_scale(false);
    assert(s_opens == opens_before && s_read_bytes == read_before);
    assert(s_picker_card_fills == 3 && !s_picker_saw_gray_card);
    assert(s_picker_frames == 4); // 3 outer borders + 1 inner bold border on selected card
    assert(s_picker_dots == 1);
    assert(s_picker_fallbacks == 1); // only Broken falls back to ui_text_box
    assert(s_dark_pixels > 40);
    assert(!strcmp(ttf_font_path(), cjk_ttf));

    // 6. 验证流式打开与包围盒缓存：重复测量多档字号零额外读卡。
    // Verify stream open and bbox cache: measuring multiple sizes incurs zero extra card reads after first probe.
    assert(ttf_font_open_stream(cjk_ttf) == ESP_OK);
    int above1 = 0, below1 = 0, above2 = 0, below2 = 0;
    ttf_measure_line_px(48, "人类，这一诞生于", &above1, &below1);
    assert(above1 > 0);
    read_before = s_read_bytes;
    for (int px = 16; px <= 48; px += 4) {
        ttf_measure_line_px(px, "人类，这一诞生于", &above2, &below2);
        assert(above2 > 0);
    }
    assert(s_read_bytes == read_before);
    assert(above2 == above1 && below2 == below1);

    // 模拟逐字排版，分散选择真实字形，超过小字框表和文件块窗口。/ Replay scattered scalar layout beyond both small caches.
    enum { N = 512 };
    char chars[N][4];
    uint32_t codepoints[N];
    int top[N], bottom[N], advance[N];
    unsigned count = 0;
    for (unsigned i = 0; i < 0x5200 && count < N; ++i) {
        unsigned cp = 0x4e00 + (i * 7919u) % 0x5200;
        char *one = chars[count];
        one[0] = (char)(0xe0 | (cp >> 12)); one[1] = (char)(0x80 | ((cp >> 6) & 63));
        one[2] = (char)(0x80 | (cp & 63)); one[3] = 0;
        if (ttf_font_has_text(one)) codepoints[count++] = cp;
    }
    assert(count == N);
    // 同一批真实字形先按正文顺序、再按文件顺序读；统计向低偏移移动的次数，不用宿主时间估算卡速。
    // Count descending file offsets for the same scalar and batched spans, not host latency as a proxy for card speed.
    enum { BATCH = 64 };
    size_t scalar_backwards = 0;
    for (int batch = 0; batch < 2; ++batch) {
        assert(ttf_font_open_stream(large_ttf) == ESP_OK);
        size_t calls = s_read_calls, bytes = s_read_bytes;
        last_header = 0; backwards = 0; trace_headers = true;
        for (int i = 0; i < N; ++i) {
            if (batch && !(i % BATCH)) assert(ttf_warm_bounds_px(78, codepoints + i, BATCH));
            int a, b;
            ttf_measure_line_px(78, chars[i], &a, &b);
            if (!batch) { top[i] = a; bottom[i] = b; }
            else assert(a == top[i] && b == bottom[i]);
        }
        trace_headers = false;
        printf("stream bounds batch=%d backward=%zu reads=%zu bytes=%zu\n",batch,backwards,s_read_calls-calls,s_read_bytes-bytes);
        assert(s_read_calls - calls == N && s_read_bytes - bytes == N * 10);
        if (!batch) scalar_backwards = backwards;
        else assert(backwards < N / BATCH && scalar_backwards > N / 4);
        for (int i = 0; i < N; i += BATCH) assert(ttf_warm_bounds_px(78, codepoints + i, BATCH));
        assert(s_read_calls - calls == N);
        check_all_memory_accounted();
    }
    assert(ttf_font_open_stream(large_ttf) == ESP_OK);
    // 无终止符的整叶按字形号单向读卡，逐字复查必须命中且每个真实字框一致。
    // A non-terminated leaf reads in glyph order. Scalar replay must hit and preserve every measured bound.
    char leaf[3*N];
    for(int i=0;i<N;++i)memcpy(leaf+3*i,chars[i],3);
    size_t leaf_calls=s_read_calls, leaf_bytes=s_read_bytes;
    last_header=0;backwards=0;trace_headers=true;
    assert(!ttf_warm_bounds_leaf_px(78,leaf,2049));
    assert(ttf_warm_bounds_leaf_px(78,leaf,sizeof(leaf)));
    assert(ttf_warm_bounds_leaf_px(78,leaf,sizeof(leaf)));
    for(int i=0;i<N;++i){
        int a,b;ttf_measure_line_px(78,chars[i],&a,&b);
        assert(a==top[i] && b==bottom[i]);
    }
    trace_headers=false;
    printf("stream bounds leaf backward=%zu reads=%zu bytes=%zu\n",backwards,s_read_calls-leaf_calls,s_read_bytes-leaf_bytes);
    assert(!backwards && s_read_calls==leaf_calls+N && s_read_bytes==leaf_bytes+10*N);
    assert(ttf_font_open_stream(large_ttf)==ESP_OK);
    fail_header=true;
    assert(!ttf_warm_bounds_leaf_px(78,leaf,sizeof(leaf)) && ttf_font_needs_reload());
    fail_header=false;
    assert(ttf_font_retry_source() && !ttf_font_needs_reload());
    assert(ttf_font_open_stream(large_ttf)==ESP_OK);
    uint32_t repeated[] = {codepoints[2], codepoints[1], codepoints[2], codepoints[1]};
    size_t calls_before = s_read_calls;
    assert(ttf_warm_bounds_px(78, repeated, 4) && s_read_calls == calls_before + 2);
    fail_header = true;
    assert(!ttf_warm_bounds_px(78, codepoints + BATCH, BATCH) && ttf_font_needs_reload());
    fail_header = false;
    assert(ttf_font_retry_source() && !ttf_font_needs_reload());
    assert(ttf_warm_bounds_px(78, codepoints + BATCH, BATCH));
    assert(!ttf_warm_bounds_px(78, codepoints, N));
    enum { SMALL_FALLBACK, SMALL_COLD, SMALL_REPLAY, LARGE_FALLBACK, LARGE_COLD, LARGE_REPLAY, DENIED, PASS_COUNT };
    for (int pass = 0; pass < PASS_COUNT; ++pass) {
        bool replay = pass == SMALL_REPLAY || pass == LARGE_REPLAY;
        bool low_memory = pass == SMALL_FALLBACK || pass == LARGE_FALLBACK;
        if (!replay) {
            s_largest_psram = low_memory ? 0 : 8u * 1024u * 1024u;
            assert(ttf_font_open_stream(pass < LARGE_FALLBACK ? cjk_ttf : large_ttf) == ESP_OK);
        }
        reject_boxes = pass == DENIED;
        if (low_memory || reject_boxes || pass < LARGE_FALLBACK) {
            size_t before = s_read_calls;
            assert(!ttf_warm_bounds_leaf_px(78, leaf, sizeof(leaf)) && s_read_calls == before);
            assert(!ttf_warm_bounds_px(78, codepoints, BATCH) && s_read_calls == before);
        }
        size_t calls = s_read_calls, bytes = s_read_bytes;
        for (int j = 0; j < N; ++j) {
            int a, b, i = replay ? N - 1 - j : j;
            int width = ttf_text_width_px(78, chars[i]);
            ttf_measure_line_px(78, chars[i], &a, &b);
            if (pass == SMALL_FALLBACK) { top[i] = a; bottom[i] = b; advance[i] = width; }
            else assert(a == top[i] && b == bottom[i] && width == advance[i]);
        }
        printf("stream layout pass=%d glyphs=%d reads=%zu bytes=%zu\n", pass, N, s_read_calls-calls, s_read_bytes-bytes);
        if (replay) assert(s_read_calls == calls && s_read_bytes == bytes);
        if (pass == LARGE_COLD) assert(s_read_bytes - bytes == N * 10);
        if (low_memory || reject_boxes) assert(s_read_bytes - bytes > N * 10);
        check_all_memory_accounted();
    }
    reject_boxes = false;
    assert(box_attempts == 1);
    size_t old_live = s_live, freed = ttf_font_cache_clear_all();
    assert(freed && old_live - freed == s_live);
    ttf_measure_line_px(78, chars[0], &above1, &below1);
    assert(above1 == top[0] && below1 == bottom[0]);
    assert(s_live > old_live - freed && s_live <= old_live - freed + 80u * 1024u);
    check_all_memory_accounted();
    // 暂存、清理与重载不能串用字框；精读失败仍由原来的所有者恢复。
    // Check stash/trim/reload isolation and owner-side recovery for exact reads.
    bool stashed = false;
    assert(ttf_font_push_stream(latin_ttf, &stashed) == ESP_OK && stashed);
    check_all_memory_accounted();
    assert(ttf_font_pop_stashed());
    read_before = s_read_bytes;
    ttf_measure_line_px(78, chars[0], &above2, &below2);
    assert(s_read_bytes == read_before && above2 == above1 && below2 == below1);
    old_live = s_live;
    freed = ttf_font_cache_clear_all();
    assert(freed && old_live - freed == s_live && !ttf_font_cache_clear_all());
    fail_header = true;
    ttf_measure_line_px(78, chars[0], &above2, &below2);
    assert(!above2 && !below2 && ttf_font_needs_reload());
    fail_header = false;
    assert(ttf_font_retry_source() && !ttf_font_needs_reload());
    ttf_measure_line_px(78, chars[0], &above2, &below2);
    assert(above2 == above1 && below2 == below1);
    check_all_memory_accounted();

    // 模拟嵌字挤占后的正文槽。已有块改作字框，已清理的槽只重建字框，不再另建文件块。
    // Under embedded-face pressure, trade the live block store for bounds or rebuild just bounds after a trim.
    const size_t block_bytes = TTF_IO_SLOTS * TTF_IO_BLOCK, box_bytes = 80u * 1024u;
    s_largest_psram = 896u * 1024u;
    for (int trimmed = 0; trimmed < 2; ++trimmed) {
        assert(ttf_font_open_stream(large_ttf) == ESP_OK);
        if (trimmed) ttf_font_cache_clear_all();
        const size_t live = s_live, calls = s_read_calls, bytes = s_read_bytes;
        for (int pass = 0; pass < 2; ++pass) {
            for (int i = 0; i < N; ++i) {
                if (i % BATCH == 0) assert(ttf_warm_bounds_px(78, codepoints+i, BATCH));
                ttf_measure_line_px(78, chars[i], &above2, &below2);
                assert(above2 == top[i] && below2 == bottom[i] && ttf_text_width_px(78, chars[i]) == advance[i]);
            }
            assert(s_read_calls == calls + N && s_read_bytes == bytes + N * 10);
            assert(s_live == live + box_bytes - (trimmed ? 0 : block_bytes));
            check_all_memory_accounted();
        }
        assert(ttf_font_cache_clear_all() == box_bytes + (trimmed ? 0 : TTF_IO_RUN_MAX * TTF_IO_BLOCK));
        assert(!ttf_font_cache_clear_all());
    }
    // 缩容失败保留原块，清理后可重试。可变字体即使当前为默认字重也不能交出文件块。
    // A failed shrink keeps the block store and retries only after trim. Variable faces retain blocks at any weight.
    assert(ttf_font_open_stream(large_ttf) == ESP_OK);
    const size_t intact = s_live;
    reject_boxes = true;
    assert(!ttf_warm_bounds_px(78, codepoints, BATCH));
    reject_boxes = false;
    assert(!ttf_warm_bounds_px(78, codepoints, BATCH) && box_attempts == 2);
    ttf_measure_line_px(78, chars[0], &above2, &below2);
    assert(above2 == top[0] && below2 == bottom[0] && s_live == intact);
    check_all_memory_accounted();
    ttf_font_cache_clear_all();
    fail_header = true;
    assert(!ttf_warm_bounds_px(78, codepoints+BATCH, BATCH) && ttf_font_needs_reload());
    fail_header = false;
    assert(ttf_font_retry_source() && ttf_warm_bounds_px(78, codepoints+BATCH, BATCH));
    check_all_memory_accounted();
    assert(ttf_font_open_stream(variable) == ESP_OK);
    assert(!ttf_warm_bounds_px(78, codepoints, BATCH));

    // 两页分散字形再回翻：对照内存紧张与正常路径的实际读量和逐像素结果。
    // Turn over two scattered glyph sets and back; compare file I/O and pixels under both budgets.
    enum { PAGE = 128 };
    static uint8_t expected[PAGE * 2][96 * 96];
    const size_t budgets[] = {block_bytes - 1, block_bytes, 8u * 1024u * 1024u};
    for (size_t mode = 0; mode < sizeof(budgets) / sizeof(budgets[0]); ++mode) {
        s_largest_psram = budgets[mode];
        assert(ttf_font_open_stream(large_ttf) == ESP_OK);
        ttf_measure_line_px(78, chars[0], &above1, &below1);
        for (int turn = 0; turn < 3; ++turn) {
            size_t bytes = s_read_bytes, calls = s_read_calls;
            ttf_bench_begin();
            for (int j = 0; j < PAGE; ++j) {
                int i = (turn & 1) * PAGE + j;
                memset(s_fb, 255, 96 * 684);
                ttf_draw_text_px(s_fb, 5, 79, 78, chars[i], EPD_DRAW_ALIGN_LEFT, 0, 15);
                for (int y = 0; y < 96; ++y) {
                    if (!mode && turn < 2) memcpy(expected[i] + y * 96, s_fb + y * 684, 96);
                    else assert(!memcmp(expected[i] + y * 96, s_fb + y * 684, 96));
                }
            }
            ttf_bench_stats_t stats;
            ttf_bench_end(&stats);
            printf("stream draw budget=%zu page=%d reads=%zu bytes=%zu hits=%u misses=%u\n",
                   budgets[mode], turn, s_read_calls - calls, s_read_bytes - bytes, stats.hits, stats.misses);
            if (mode && turn < 2) assert(s_read_bytes - bytes < PAGE * 1024);
            if (mode == 2 && turn == 2) assert(stats.hits == PAGE && stats.misses == 0 && s_read_calls == calls);
            if (mode != 2 && turn == 2) assert(stats.misses > 0 && s_read_calls > calls);
            check_all_memory_accounted();
        }
    }

    // 未命中的轮廓读取失败时仍由所有者重载，不能把缺字缓存为有效位图。
    // A failed outline read on a miss still requires owner recovery, not a cached blank.
    fail_outline = true;
    ttf_draw_text_px(s_fb, 5, 79, 78, chars[PAGE * 2], EPD_DRAW_ALIGN_LEFT, 0, 15);
    assert(ttf_font_needs_reload());
    fail_outline = false;
    assert(ttf_font_retry_source() && !ttf_font_needs_reload());
    read_before = s_read_bytes;
    ttf_draw_text_px(s_fb, 5, 79, 78, chars[PAGE * 2], EPD_DRAW_ALIGN_LEFT, 0, 15);
    assert(s_read_bytes > read_before && !ttf_font_needs_reload());
    check_all_memory_accounted();

    // 非默认字重的字框必须与逐字插值相同，跨暂存区边界、空切片和回读也不能串字。
    // Match scalar interpolation across scratch splits, empty deltas and repeated reads at non-default weight.
    size_t original_bytes = 0, original_backwards = 0;
    int changed = 0, varied_index = -1;
    for (int batch = 0; batch <= 1; ++batch) {
        assert(ttf_font_open_stream(variable) == ESP_OK && ttf_get_weight() == 400);
        size_t start = s_read_bytes;
        last_header = 0; backwards = 0; trace_variable = true;
        assert(!ttf_warm_bounds_leaf_px(78, leaf, sizeof(leaf)));
        for (int i = 0; i < N; ++i) {
            if (batch && !(i % BATCH)) assert(ttf_warm_bounds_px(78, codepoints+i, BATCH));
            int a, b;
            ttf_measure_line_px(78, chars[i], &a, &b);
            if (!batch) {
                if (a != top[i] || b != bottom[i]) { ++changed; varied_index = i; }
                top[i] = a; bottom[i] = b;
            } else assert(a == top[i] && b == bottom[i]);
        }
        trace_variable = false;
        printf("variable batch=%d backward=%zu bytes=%zu\n",batch,backwards,s_read_bytes-start);
        if (!batch) {
            assert(changed > N / 2);
            original_bytes = s_read_bytes-start; original_backwards = backwards;
        } else {
            assert(s_read_bytes-start < original_bytes / 2 && backwards < original_backwards / 4);
            size_t calls = s_read_calls;
            for (int i = 0; i < N; i += BATCH) assert(ttf_warm_bounds_px(78, codepoints+i, BATCH));
            assert(s_read_calls == calls);
        }
        // 核对后续绘制不借用过期暂存。/ Check rasterization after releasing the staging buffer.
        for (int i = 0; i < PAGE; ++i) {
            memset(s_fb, 255, 96 * 684);
            ttf_draw_text_px(s_fb, 5, 79, 78, chars[i], EPD_DRAW_ALIGN_LEFT, 0, 15);
            for (int y = 0; y < 96; ++y) {
                if (!batch) memcpy(expected[i] + y * 96, s_fb + y * 684, 96);
                else assert(!memcmp(expected[i] + y * 96, s_fb + y * 684, 96));
            }
        }
        check_all_memory_accounted();
    }
    ttf_set_weight(250);
    assert(ttf_warm_bounds_leaf_px(78, leaf, sizeof(leaf)));
    for (int i = 0; i < N; ++i) {
        int a,b; ttf_measure_line_px(78,chars[i],&a,&b);
        changed -= a != top[i] || b != bottom[i];
    }
    assert(!changed);
    ttf_set_weight(400);
    for (int i = 0; i < N; ++i) {
        int a,b; ttf_measure_line_px(78,chars[i],&a,&b);
        assert(a==top[i] && b==bottom[i]);
    }
    // 暂存不可用时回退；分别注入变体和轮廓读错，不能提交错误字框。
    // Fall back without scratch. Inject failures in both passes and never publish bad bounds.
    ttf_font_cache_clear_all(); reject_run = true;
    assert(ttf_font_open_stream(variable) == ESP_OK);
    assert(!ttf_warm_bounds_px(78,codepoints,BATCH));
    ttf_measure_line_px(78,chars[0],&above1,&below1);
    assert(above1==top[0] && below1==bottom[0]);
    reject_run = false;
    for (size_t which = 1; which <= 2; ++which) {
        assert(ttf_font_open_stream(variable) == ESP_OK);
        fail_call = s_read_calls + which;
        assert(!ttf_warm_bounds_px(78, codepoints + varied_index, 1) && ttf_font_needs_reload());
        fail_call = 0;
        assert(ttf_font_retry_source() && !ttf_font_needs_reload());
        assert(ttf_warm_bounds_px(78, codepoints + varied_index, 1));
        ttf_measure_line_px(78, chars[varied_index], &above1, &below1);
        assert(above1 == top[varied_index] && below1 == bottom[varied_index]);
        check_all_memory_accounted();
    }

    // 7. LRU 淘汰与内存回收：大量条目不超过上限，清空后完全归零。
    // LRU eviction and cleanup stay bounded and release all bytes on clear.
    for (int i = 0; i < 120; ++i) {
        char label[32];
        snprintf(label, sizeof(label), "Font %03d", i);
        assert(ttf_font_preview_prepare(latin_ttf, label, 24 + (i % 6), 148, 102));
    }
    size_t preview_bytes = 0;
    s_seen_n = 0;
    ttf_font_preview_visit_allocations(visit_count, &preview_bytes);
    assert(preview_bytes > 0 && preview_bytes <= 192u * 1024u);
    check_all_memory_accounted();
    size_t reclaimed = ttf_font_preview_cache_clear();
    assert(reclaimed > 0);
    preview_bytes = 0;
    s_seen_n = 0;
    ttf_font_preview_visit_allocations(visit_count, &preview_bytes);
    assert(preview_bytes == 0);
    check_all_memory_accounted();

    ttf_font_unload();
    assert(s_opens == s_closes);
    puts("PASS: lightweight preview subsetting, LRU cap, negative cache, pure white picker cards, stream open and bbox cache");
    return 0;
}
'''


def variable_fixture(large: Path, out: Path):
    # 用现有轮廓合成单轴字重，按 gid 平移纵坐标；混合空切片与不同长度以强制分批。
    # Add one synthetic weight axis translating each outline by glyph ID, mixing empty and padded slices to force splits.
    data = bytearray(large.read_bytes())
    count = struct.unpack_from(">H", data, 4)[0]
    end = 12 + count * 16
    data[end:end] = bytes(32)
    struct.pack_into(">H", data, 4, count + 2)
    offsets = {}
    for at in range(12, end, 16):
        pos = struct.unpack_from(">I", data, at + 8)[0] + 32
        struct.pack_into(">I", data, at + 8, pos)
        offsets[bytes(data[at:at+4])] = pos
    glyphs = struct.unpack_from(">H", data, offsets[b"maxp"] + 4)[0]
    long_loca = struct.unpack_from(">H", data, offsets[b"head"] + 50)[0]
    loca = struct.unpack_from(f">{glyphs+1}{'I' if long_loca else 'H'}", data, offsets[b"loca"])
    slices = bytearray()
    positions = [0]
    for gid in range(glyphs):
        pos = offsets[b"glyf"] + loca[gid] * (1 if long_loca else 2)
        contours = struct.unpack_from(">h", data, pos)[0] if loca[gid+1] > loca[gid] else 0
        if contours > 0 and gid % 13:
            points = struct.unpack_from(">H", data, pos + 8 + 2 * contours)[0] + 5
            runs = [min(64, points-i) for i in range(0, points, 64)]
            deltas = bytes(0x80 | (n-1) for n in runs)
            deltas += b"".join(bytes([n-1]) + bytes([70 + gid % 55]) * n for n in runs)
            record = struct.pack(">5H", 1, 10, len(deltas), 0x8000, 0x4000) + deltas
            slices += record.ljust(768 + 4 * (gid % 64), b"\0")
        positions.append(len(slices))
    axis = struct.pack(">I6H4s3I2H", 0x10000, 16, 2, 1, 20, 0, 8, b"wght", 250<<16, 250<<16, 900<<16, 0, 256)
    var = struct.pack(">IHHIHHI", 0x10000, 1, 0, 0, glyphs, 1, 20+4*len(positions))
    var += struct.pack(f">{len(positions)}I", *positions) + slices
    for tag, table in ((b"fvar", axis), (b"gvar", var)):
        struct.pack_into(">4sIII", data, end, tag, 0, len(data), len(table))
        data.extend(table)
        end += 16
    out.write_bytes(data)


def main():
    typography = BOOK.with_name("reader_typography_ui.c")
    picker = BOOK.with_name("reader_font_picker.c")
    book_code = "\n".join([
        function("reader_font_picker_top", typography),
        function("reader_font_pick_rect", typography),
        *(function(name, picker) for name in (
            "font_picker_page_count", "font_picker_label_spec", "reader_font_picker_prepare", "reader_font_picker_paint",
        )),
        "static const reader_font_picker_text_t k_font_picker_text = {copy_text, fit_fixed_text};",
        function("prepare_font_picker_previews", BOOK),
        function("draw_font_picker", BOOK),
    ])
    with tempfile.TemporaryDirectory(prefix="font-preview-") as folder:
        work = Path(folder)
        (work / "sdkconfig.h").write_text("#define CONFIG_READER_PERF 0\n#define CONFIG_READER_MEMORY 0\n")
        (work / "esp_err.h").write_text(
            "#pragma once\ntypedef int esp_err_t;\n"
            "#define ESP_OK 0\n#define ESP_FAIL -1\n"
            "#define ESP_ERR_NO_MEM 0x101\n#define ESP_ERR_NOT_FOUND 0x105\n"
            "#define ESP_ERR_INVALID_RESPONSE 0x108\n"
        )
        (work / "esp_log.h").write_text(
            "#pragma once\nstatic inline void preview_log_noop(const char *t, const char *f, ...) {(void)t;(void)f;}\n"
            "#define ESP_LOGI(...) preview_log_noop(__VA_ARGS__)\n"
            "#define ESP_LOGW(...) preview_log_noop(__VA_ARGS__)\n"
            "#define ESP_LOGE(...) preview_log_noop(__VA_ARGS__)\n"
        )
        (work / "esp_timer.h").write_text("#pragma once\n#include <stdint.h>\nstatic inline int64_t esp_timer_get_time(void){return 0;}\n")
        (work / "esp_heap_caps.h").write_text(
            "#pragma once\n#include <stdlib.h>\n"
            "#define MALLOC_CAP_SPIRAM 1\n#define MALLOC_CAP_8BIT 2\n"
            "void *heap_caps_malloc(size_t n, int caps);\n"
            "void *heap_caps_calloc(size_t n, size_t s, int caps);\n"
            "void *heap_caps_realloc(void *p, size_t n, int caps);\n"
            "void heap_caps_free(void *p);\n"
            "size_t heap_caps_get_allocated_size(void *p);\n"
            "size_t heap_caps_get_largest_free_block(int caps);\n"
        )
        (work / "epdiy.h").write_text(
            "#pragma once\n#include <stdint.h>\n"
            "typedef struct { int x, y, width, height; } EpdRect;\n"
            "enum EpdFontFlags { EPD_DRAW_ALIGN_LEFT = 1, EPD_DRAW_ALIGN_RIGHT = 2, EPD_DRAW_ALIGN_CENTER = 4 };\n"
            "int epd_rotated_display_width(void);\n"
            "void epd_draw_pixel(int x, int y, uint8_t color, uint8_t *fb);\n"
        )
        (work / "settings.h").write_text(
            "#pragma once\nconst char *app_settings_fonts_dir(void);\nconst char *app_settings_font_path(void);\n"
        )
        assets = '#include <stdint.h>\nconst uint8_t data[] asm("_binary_builtin_ttf_start")={'
        assets += ",".join(map(str, BUILTIN)) + "};\n"
        assets += f'asm(".globl _binary_builtin_ttf_end\\n.set _binary_builtin_ttf_end, _binary_builtin_ttf_start + {len(BUILTIN)}");\n'
        (work / "assets.c").write_text(assets)

        cjk_ttf = work / "cjk.ttf"
        latin_ttf = work / "latin.ttf"
        otto_ttf = work / "otto.ttf"
        corrupt_ttf = work / "corrupt.ttf"
        cjk_ttf.write_bytes(BUILTIN)
        # 仅移表并补零以触发大字库路径，不改变字形或字宽。/ Pad relocated glyf past the cap without changing glyphs or advances.
        large_ttf = work / "large.ttf"
        data = bytearray(BUILTIN)
        record = next(at for at in range(12, 12 + 16 * struct.unpack_from(">H", data, 4)[0], 16)
                      if data[at:at + 4] == b"glyf")
        off, length = struct.unpack_from(">II", data, record + 8)
        padded = 6 * 1024 * 1024
        struct.pack_into(">II", data, record + 8, len(data), padded)
        with large_ttf.open("wb") as stream:
            stream.write(data)
            stream.write(data[off:off + length])
            stream.truncate(len(data) + padded)
        variable = work / "variable.ttf"
        variable_fixture(large_ttf, variable)
        latin_ttf.write_bytes(CLOCK_TTF)
        otto_ttf.write_bytes(b"OTTO" + b"\x00" * 128)
        corrupt_ttf.write_bytes(b"\x00\x01\x00\x00\x00\x05" + b"\xff" * 96)

        unit = work / "test.c"
        unit.write_text(build_unit(book_code))

        # 拦截字体层 open/close/read 统计真实 I/O。/ Intercept font open/close/read to assert real I/O counts.
        io_defs = [
            "-Dopen=preview_test_open",
            "-Dclose=preview_test_close",
            "-Dread=preview_test_read",
        ]
        # 只对字体模块替换 I/O 符号，测试桩本身调用真实 POSIX。
        # Redirect I/O symbols only in font translation units while test stubs call real POSIX.
        common_flags = [
            "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
            "-fsanitize=address,undefined", "-g",
            "-I" + str(work), "-I" + str(ROOT / "main"), "-I" + str(ROOT / "main/font"), "-I" + str(ROOT / "main/diagnostics"),
        ]
        objs = []
        for src in (
            ROOT / "main/font/ttf_font.c",
            ROOT / "main/font/ttf_font_source.c",
            ROOT / "main/font/ttf_block_cache.c",
            ROOT / "main/font/ttf_glyph_cache.c",
            ROOT / "main/font/ttf_font_preview.c",
        ):
            obj = work / (src.stem + ".o")
            subprocess.run(
                ["cc", *common_flags, *io_defs, "-c", str(src), "-o", str(obj)],
                check=True,
            )
            objs.append(str(obj))
        for src in (work / "assets.c", unit):
            obj = work / (src.stem + ".o")
            subprocess.run(["cc", *common_flags, "-c", str(src), "-o", str(obj)], check=True)
            objs.append(str(obj))
        exe = work / "test"
        subprocess.run(["cc", "-fsanitize=address,undefined", *objs, "-lm", "-o", str(exe)], check=True)
        subprocess.run(
            [str(exe), str(cjk_ttf), str(latin_ttf), str(otto_ttf), str(corrupt_ttf), str(work / "missing.ttf"), str(large_ttf), str(variable)],
            check=True,
        )


if __name__ == "__main__":
    main()
