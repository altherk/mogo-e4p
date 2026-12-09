#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# 中文：验证轻量 TTF 预览抽字/LRU 缓存、流式打开、包围盒缓存以及阅读字体页纯白卡片无灰底绘制。
# English: Verify lightweight TTF preview subsetting/LRU cache, stream open, bbox cache, and pure-white reading font picker cards.
import re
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
static size_t s_read_bytes;
static size_t s_largest_psram = 8u * 1024u * 1024u;

size_t heap_caps_get_largest_free_block(int caps) { (void)caps; return s_largest_psram; }
void *heap_caps_malloc(size_t n, int caps) {
    (void)caps;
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
    ssize_t got = read(fd, buf, n);
    if (got > 0) s_read_bytes += (size_t)got;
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
static unsigned s_picker_scale = 100;
static unsigned s_picker_card_fills, s_picker_frames, s_picker_dots, s_picker_fallbacks;
static bool s_picker_saw_gray_card;
static ttf_font_item_t s_mock_items[3];
static int s_mock_count;
static int app_settings_system_font_size(void) { return (int)s_picker_scale; }
static int ui_text_effective_px(int px) { return ((px + 2) * (int)s_picker_scale + 50) / 100; }
static void ui_text_set_system_scale(bool on) { (void)on; }
#ifndef ui_tr
static const char *ui_tr(const char *s) { return s; }
#endif
static void copy_text(char *dst, size_t cap, const char *src) { snprintf(dst, cap, "%s", src ? src : ""); }
static const char *font_friendly_name(const ttf_font_item_t *item) { return item ? ttf_font_localized_name(item->name) : ""; }
static void fit_text(char *text, int px, int width) { (void)text; (void)px; (void)width; }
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
    assert(argc == 6);
    const char *cjk_ttf = argv[1];
    const char *latin_ttf = argv[2];
    const char *otto_ttf = argv[3];
    const char *corrupt_ttf = argv[4];
    const char *missing_ttf = argv[5];

    // 1. 先打开活动阅读字体并预热字形缓存。/ Open active reading font and warm its glyph cache.
    assert(ttf_font_open(cjk_ttf) == ESP_OK);
    assert(!strcmp(ttf_font_path(), cjk_ttf));
    memset(s_fb, 0xFF, sizeof(s_fb));
    ttf_draw_text_px(s_fb, 40, 80, 28, "思源黑体", EPD_DRAW_ALIGN_LEFT, 0, 15);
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
    opens_before = s_opens;
    read_before = s_read_bytes;
    s_picker_card_fills = s_picker_frames = s_picker_dots = s_picker_fallbacks = 0;
    s_picker_saw_gray_card = false;
    s_dark_pixels = 0;
    draw_font_picker(s_fb);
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


def main():
    book_code = "\n".join(
        function(name, BOOK)
        for name in (
            "reader_font_picker_top",
            "reader_font_pick_rect",
            "font_picker_label_spec",
            "prepare_font_picker_previews",
            "draw_font_picker",
        )
    )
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
            "-I" + str(work), "-I" + str(ROOT / "main/font"), "-I" + str(ROOT / "main/diagnostics"),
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
            [str(exe), str(cjk_ttf), str(latin_ttf), str(otto_ttf), str(corrupt_ttf), str(work / "missing.ttf")],
            check=True,
        )


if __name__ == "__main__":
    main()
