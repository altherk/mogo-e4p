#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""中文：验证悬浮跳章栏章内进度条的几何、命中、拖拽预览、普通章/切片章落点、隐藏图吸附与原页恢复。
English: Verify floating chapter scrubber geometry, hit-testing, drag previews, normal/sliced landing, hidden-image snapping, and origin restore."""
import json
from pathlib import Path
import subprocess
import tempfile

from home_cover_cache_host_test import function

ROOT = Path(__file__).resolve().parents[1]
BOOK = ROOT / "main/apps/app_book.c"
CONTROLS = ROOT / "main/apps/reader_controls_ui.c"
CONTROLS_H = ROOT / "main/apps/reader_controls_ui.h"
CONTROLLER = ROOT / "main/apps/reader_controller.c"

# 1) 校验 locale_catalog.inc 严格按 UTF-8 字节序排列并包含章内进度条词条。
# 1) Verify locale_catalog.inc stays strictly UTF-8 sorted and contains all scrubber entries.
catalog_lines = [
    line for line in (ROOT / "main/ui/locale_catalog.inc").read_text(encoding="utf-8").splitlines()
    if line.startswith("{")
]
catalog_keys = [json.loads("[" + line[1:-2] + "]")[0] for line in catalog_lines]
for i in range(1, len(catalog_keys)):
    assert catalog_keys[i - 1].encode("utf-8") < catalog_keys[i].encode("utf-8"), (
        f"locale_catalog.inc out of UTF-8 order at {i}: {catalog_keys[i - 1]!r} >= {catalog_keys[i]!r}"
    )
for required in (
    "返回",
    "回原位",
    "回第%u页",
    "章内 %u%%",
    "章内 %u%% · 松手跳转",
    "第 %u / %u 页",
    "第 %u / %u 页 · %u%%",
    "第 %u / %u 页 · 松手跳转",
):
    assert required in catalog_keys, f"Missing locale_catalog.inc entry: {required}"

# 2) 提取真实的控件几何/绘制与 app_book.c 章内进度条逻辑，在 ASan/UBSan 下运行完整回归。
# 2) Compile real control geometry/painting and app_book.c scrubber logic under ASan/UBSan.
header_text = CONTROLS_H.read_text(encoding="utf-8")
types_start = header_text.index("typedef struct {\n    bool active;")
types_end = header_text.index("} reader_controls_scrubber_hit_t;") + len("} reader_controls_scrubber_hit_t;")

unit = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ESP_PLATFORM 1
#define EXT_RAM_BSS_ATTR
#define ESP_OK 0
#define ESP_FAIL -1
typedef int esp_err_t;
typedef struct { int x, y, width, height; } EpdRect;
typedef enum { EPD_DRAW_ALIGN_LEFT = 0, EPD_DRAW_ALIGN_CENTER = 1, EPD_DRAW_ALIGN_RIGHT = 2 } EpdFontFlags;
#define EpdFontFlags EpdFontFlags
enum EpdFontFlags { EPD_ALIGN_DUMMY = 99 };
enum EpdDrawMode { MODE_DU = 0, MODE_GL16 = 1 };
enum { UI_GRAY_BLACK = 0x00, UI_GRAY_WHITE = 0xF0, UI_INK_BLACK = 0x00, UI_INK_WHITE = 0xFF };
enum { UI_ICON_CHEVRON_LEFT = 1, UI_ICON_CHEVRON_RIGHT = 2 };
enum { READER_SLIDER_SLOP_PX = 4, READER_SLIDER_PREVIEW_MS = 60 };

typedef enum { APP_REDRAW_NONE, APP_REDRAW_AREA, APP_REDRAW_PAGE, APP_REDRAW_FULL } app_redraw_t;
typedef enum { UI_GESTURE_PRESS, UI_GESTURE_MOVE, UI_GESTURE_RELEASE, UI_GESTURE_CANCEL, UI_GESTURE_TAP } ui_gesture_type_t;
typedef struct { ui_gesture_type_t type; uint16_t x0, y0, x, y; } ui_gesture_event_t;
typedef struct { bool touched; uint8_t count; uint16_t x, y; } app_touch_t;
typedef struct { uint8_t *fb; int64_t now_ms; bool user_activity; app_touch_t *touch; } app_ctx_t;
enum { SHELF, READING, TOC };
enum { READER_PANEL_NONE, READER_PANEL_TOOLS };
typedef enum { READER_HIDDEN_VISIBLE, READER_HIDDEN_EDGE } reader_hidden_status_t;
'''
unit += header_text[types_start:types_end] + "\n"
unit += r'''
static int screen_w = 684, screen_h = 1216;
#define READER_WIDTH screen_w
#define READER_HEIGHT screen_h
#define READER_BAR_TOP (screen_h - 120)
#define READER_CHAPTER_BAR_HEIGHT 84
#define READER_CHAPTER_SCRUBBER_HEIGHT 152
#define READER_CHAPTER_BAR_GAP 18
#define READER_CHAPTER_BAR_TOP (READER_BAR_TOP - READER_CHAPTER_BAR_GAP - READER_CHAPTER_BAR_HEIGHT)
#define READER_CHAPTER_SCRUBBER_TOP (READER_BAR_TOP - READER_CHAPTER_BAR_GAP - READER_CHAPTER_SCRUBBER_HEIGHT)

#ifndef ui_tr
static const char *ui_tr(const char *s) { return s ? s : ""; }
#endif
static bool ui_rect_hit(EpdRect r, int x, int y) { return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height; }
static EpdRect ui_inset_rect(EpdRect r, int d) { return (EpdRect){r.x + d, r.y + d, r.width - 2 * d, r.height - 2 * d}; }
static int ui_text_effective_px(int px) { return px; }
static int ui_text_fit_px(int px, int w, int h, const char *text) {
    (void)text;
    assert(w > 0 && h > 0);
    return px > h - 2 ? h - 2 : px;
}
static unsigned paint_calls, text_calls, icon_calls, circle_calls, fade_pixels;
static char last_text[128];
static void check_rect_in_fb(EpdRect r) {
    assert(r.width >= 0 && r.height >= 0);
    assert(r.x >= 0 && r.y >= 0 && r.x + r.width <= screen_w && r.y + r.height <= screen_h);
}
static void ui_fill_round_rect(uint8_t *fb, EpdRect r, int rad, uint8_t c) { (void)fb; (void)rad; (void)c; check_rect_in_fb(r); ++paint_calls; }
static void ui_fill_round_rect_raw(uint8_t *fb, EpdRect r, int rad, uint8_t c) { (void)fb; (void)rad; (void)c; check_rect_in_fb(r); ++paint_calls; }
static void ui_draw_round_rect_raw(uint8_t *fb, EpdRect r, int rad, uint8_t c) { (void)fb; (void)rad; (void)c; check_rect_in_fb(r); ++paint_calls; }
static void ui_draw_control_frame(uint8_t *fb, EpdRect r, int rad, uint8_t c) { (void)fb; (void)rad; (void)c; check_rect_in_fb(r); ++paint_calls; }
static void ui_fill_rect_fast(EpdRect r, uint8_t c, uint8_t *fb) { (void)fb; (void)c; check_rect_in_fb(r); ++paint_calls; }
static void ui_draw_icon(uint8_t *fb, int cx, int cy, int sz, int icon, uint8_t c) {
    (void)fb; (void)icon; (void)c;
    assert(cx >= 0 && cx < screen_w && cy >= 0 && cy < screen_h && sz > 0);
    ++icon_calls;
}
static void ui_text_fixed_vc(uint8_t *fb, int x, int cy, int px, const char *text, int align, bool inv) {
    (void)fb; (void)align; (void)inv;
    assert(x >= 0 && x <= screen_w && cy >= 0 && cy <= screen_h && px > 0 && text);
    snprintf(last_text, sizeof(last_text), "%s", text);
    ++text_calls;
}
static void ui_text_fixed_ink_vc(uint8_t *fb, int x, int cy, int px, const char *text, int align, uint8_t gray) {
    (void)gray;
    ui_text_fixed_vc(fb, x, cy, px, text, align, false);
}
static uint8_t ui_read_pixel(uint8_t *fb, int x, int y) {
    assert(fb && x >= 0 && x < screen_w && y >= 0 && y < screen_h);
    return 0;
}
static void epd_draw_pixel(int x, int y, uint8_t c, uint8_t *fb) {
    (void)c;
    assert(fb && x >= 0 && x < screen_w && y >= 0 && y < screen_h);
    ++fade_pixels;
}
static void epd_fill_circle(int cx, int cy, int r, uint8_t c, uint8_t *fb) {
    (void)c; (void)fb;
    assert(cx - r >= 0 && cx + r < screen_w && cy - r >= 0 && cy + r < screen_h);
    ++circle_calls;
}
static void epd_draw_circle(int cx, int cy, int r, uint8_t c, uint8_t *fb) {
    (void)c; (void)fb;
    assert(cx - r >= 0 && cx + r < screen_w && cy - r >= 0 && cy + r < screen_h);
    ++circle_calls;
}
static void reader_controls_chapter_bar_title(uint8_t *fb, EpdRect box, int max_px, const char *title) {
    (void)fb; (void)max_px;
    check_rect_in_fb(box);
    assert(title && *title);
    ++text_calls;
}
'''

for name in (
    "reader_controls_chapter_bar_paint",
    "reader_controls_chapter_bar_progress_paint",
    "reader_controls_chapter_scrubber_track_rect",
    "reader_controls_chapter_scrubber_control_rect",
    "reader_controls_chapter_scrubber_hit",
    "reader_controls_chapter_scrubber_value_at",
    "fade_disabled_rect",
    "draw_scrubber_stepper",
    "reader_controls_chapter_scrubber_paint",
):
    unit += function(name, CONTROLS) + "\n"

unit += function("reader_controller_slice_percent", CONTROLLER) + "\n"

unit += r'''
static int s_view = READING, s_reader_panel = READER_PANEL_TOOLS;
static const char *s_text = "body";
static char s_open_error[32];
static bool s_clear_confirm;
static struct { bool active; } s_dictionary_selection;
static struct {
    struct { size_t chapter, page; } position;
    struct { char chapter_title[64]; } book;
    bool sliced, identity;
    uint32_t slice;
} s_reader_session;
typedef struct {
    struct { size_t chapter, page; uint32_t slice; } layout;
} reader_jump_origin_t;

static bool s_chapter_scrubber_open, s_chapter_scrubber_presented;
static bool s_chapter_scrubber_dragging, s_chapter_scrubber_preview_painted, s_chapter_scrubber_feedback_pending;
static bool s_chapter_scrubber_feedback_settle;
static bool s_chapter_scrubber_sliced;
static unsigned s_chapter_scrubber_preview, s_chapter_scrubber_shown, s_chapter_scrubber_origin;
static size_t s_chapter_scrubber_origin_chapter, s_chapter_scrubber_origin_page;
static int64_t s_chapter_scrubber_next_preview_ms, s_stats_activity_ms;
static bool s_reader_chrome_fp_valid, s_reader_footer_pending, s_reader_image_refresh_pending;
static bool s_reader_footer_strong, s_water_turn_pending, s_reader_turn_pending;
static bool s_reader_text_frame, s_reader_stable_frame, s_reader_tools_toggle;
static size_t s_selected_toc = SIZE_MAX, s_jump_offset = SIZE_MAX;
static EpdRect s_area;
static enum EpdDrawMode s_mode;

static size_t mock_pages = 48;
static size_t mock_hidden_page = SIZE_MAX;
static uint32_t mock_ch_start = 1000, mock_ch_end = 11000;
static uint32_t mock_slice_idx = 1, mock_slice_cnt = 4, mock_slice_begin = 2500, mock_slice_end = 5000;
static bool mock_slice_load_fail, mock_hide_after_slice_load;
static unsigned mock_prepare_images, mock_excerpt_repositions, mock_queue_landings, mock_invalidates;
static unsigned mock_local_selects, mock_slice_loads, mock_origin_restores;
static uint32_t mock_last_target_byte;
static bool mock_last_target_last;

static size_t book_layout_page_count(void) { return mock_pages; }
static bool book_layout_page_is_hidden_image(size_t page) { return page == mock_hidden_page; }
static uint32_t book_chapter_byte_offset(size_t ch) { (void)ch; return mock_ch_start; }
static uint32_t chapter_end(void) { return mock_ch_end; }
static bool book_layout_slice_info(uint32_t *idx, uint32_t *cnt, uint32_t *txt) {
    if (!s_reader_session.sliced) return false;
    if (idx) *idx = mock_slice_idx;
    if (cnt) *cnt = mock_slice_cnt;
    if (txt) *txt = 0;
    return true;
}
static bool book_layout_slice_bytes(uint32_t *begin, uint32_t *end) {
    if (!s_reader_session.sliced) return false;
    if (begin) *begin = mock_slice_begin;
    if (end) *end = mock_slice_end;
    return true;
}
static uint32_t reader_excerpt_slice(void) { return s_reader_session.sliced ? s_reader_session.slice : UINT32_MAX; }
static reader_jump_origin_t reader_jump_origin(void) {
    return (reader_jump_origin_t){.layout = {s_reader_session.position.chapter, s_reader_session.position.page, reader_excerpt_slice()}};
}
static bool reader_restore_jump_origin(app_ctx_t *ctx, const reader_jump_origin_t *origin) {
    (void)ctx;
    ++mock_origin_restores;
    s_reader_session.position.chapter = origin->layout.chapter;
    s_reader_session.position.page = origin->layout.page;
    s_reader_session.slice = origin->layout.slice;
    mock_slice_idx = origin->layout.slice;
    mock_slice_begin = mock_slice_idx * 2500u;
    mock_slice_end = mock_slice_begin + 2500u;
    return true;
}
static bool toc_progress_select_local(size_t page) {
    ++mock_local_selects;
    s_reader_session.position.page = page;
    return true;
}
static bool load_chapter_byte_target(app_ctx_t *ctx, size_t ch, uint32_t start, uint32_t end, uint32_t target, bool last) {
    (void)ctx;
    ++mock_slice_loads;
    assert(ch == s_reader_session.position.chapter && start == mock_ch_start && end == mock_ch_end);
    mock_last_target_byte = target;
    mock_last_target_last = last;
    if (mock_slice_load_fail) return false;
    uint32_t rel = target > start ? target - start : 0;
    uint32_t slice = rel / 2500u;
    if (slice >= mock_slice_cnt) slice = mock_slice_cnt - 1;
    s_reader_session.slice = mock_slice_idx = slice;
    mock_slice_begin = slice * 2500u;
    mock_slice_end = mock_slice_begin + 2500u;
    s_reader_session.position.page = last ? mock_pages - 1 : (rel - mock_slice_begin) * mock_pages / 2500u;
    if (s_reader_session.position.page >= mock_pages) s_reader_session.position.page = mock_pages - 1;
    if (mock_hide_after_slice_load) mock_hidden_page = s_reader_session.position.page;
    return true;
}
static reader_hidden_status_t skip_hidden_image_pages(app_ctx_t *ctx, int dir) {
    (void)ctx;
    if (dir > 0 && s_reader_session.position.page + 1 < mock_pages) {
        ++s_reader_session.position.page;
        return READER_HIDDEN_VISIBLE;
    }
    if (dir < 0 && s_reader_session.position.page > 0) {
        --s_reader_session.position.page;
        return READER_HIDDEN_VISIBLE;
    }
    return READER_HIDDEN_EDGE;
}
static void prepare_inline_image(void) { ++mock_prepare_images; }
static void reader_excerpt_reposition(void) { ++mock_excerpt_repositions; }
static size_t current_toc_position(void) { return SIZE_MAX; }
static esp_err_t book_navigation_title(size_t i, char *dst, size_t cap) { (void)i; (void)dst; (void)cap; return ESP_FAIL; }
static void copy_text(char *dst, size_t cap, const char *src) { snprintf(dst, cap, "%s", src ? src : ""); }
static void reader_queue_jump_landing(void) { ++mock_queue_landings; }
static void invalidate_prep(void) { ++mock_invalidates; }
static void lock_draw(void) {}
static void unlock_draw(void) {}
static void ui_text_set_system_scale(bool on) { (void)on; }
typedef int app_panel_font_t;
static app_panel_font_t app_font_begin_reader_panel(void){ui_text_set_system_scale(true);return 1;}
static void app_font_end_reader_panel(app_panel_font_t saved){assert(saved==1);ui_text_set_system_scale(false);}

static void reader_chapter_scrubber_snapshot(reader_controls_chapter_scrubber_t *out);
'''

for name in (
    "reader_tools_area",
    "reader_chapter_bar_rect",
    "reader_chapter_jump_rect",
    "reader_chapter_scrubber_rect",
    "reader_chapter_float_rect",
    "reader_chapter_scrubber_reset",
    "draw_reader_chapter_scrubber",
    "reader_chapter_sliced_percent",
    "reader_chapter_progress_snapshot",
    "reader_chapter_scrubber_available",
    "reader_chapter_scrubber_total",
    "reader_chapter_scrubber_current_value",
    "reader_chapter_scrubber_can_undo",
    "reader_chapter_scrubber_snapshot",
    "reader_chapter_scrubber_open_now",
    "reader_chapter_scrubber_close_to_bar",
    "reader_chapter_scrubber_find_visible_page",
    "reader_chapter_scrubber_commit_finish",
    "reader_chapter_scrubber_commit_value",
    "reader_chapter_scrubber_undo",
    "reader_chapter_scrubber_step",
    "reader_chapter_scrubber_refresh_rect",
    "reader_chapter_scrubber_feedback",
    "reader_chapter_scrubber_tick",
    "reader_chapter_scrubber_gesture",
):
    if name == "reader_chapter_sliced_percent":
        unit += "static EXT_RAM_BSS_ATTR reader_jump_origin_t s_chapter_scrubber_origin_jump;\n"
        unit += "static EXT_RAM_BSS_ATTR reader_jump_origin_t s_chapter_scrubber_rollback;\n"
    unit += function(name, BOOK) + "\n"

unit += r'''
static void test_geometry_and_paint(uint8_t *fb) {
    for (int landscape = 0; landscape < 2; ++landscape) {
        screen_w = landscape ? 1216 : 684;
        screen_h = landscape ? 684 : 1216;
        EpdRect bar = reader_chapter_bar_rect();
        EpdRect prev = reader_chapter_jump_rect(0);
        EpdRect next = reader_chapter_jump_rect(1);
        EpdRect scrub = reader_chapter_scrubber_rect();
        assert(scrub.width == (landscape ? 720 : 612) && scrub.height == 152);
        assert(scrub.y + scrub.height + READER_CHAPTER_BAR_GAP == READER_BAR_TOP);

        // 控件矩形互不重叠且全在卡片内。/ Control rects stay disjoint and inside the card.
        const reader_controls_scrubber_hit_t kinds[] = {
            READER_SCRUBBER_HIT_BACK, READER_SCRUBBER_HIT_UNDO,
            READER_SCRUBBER_HIT_MINUS, READER_SCRUBBER_HIT_PLUS, READER_SCRUBBER_HIT_TRACK,
        };
        for (size_t i = 0; i < 5; ++i) {
            EpdRect a = reader_controls_chapter_scrubber_control_rect(scrub, kinds[i]);
            assert(a.x >= scrub.x && a.y >= scrub.y && a.x + a.width <= scrub.x + scrub.width && a.y + a.height <= scrub.y + scrub.height);
            assert(reader_controls_chapter_scrubber_hit(scrub, a.x + a.width / 2, a.y + a.height / 2) == kinds[i]);
            for (size_t j = i + 1; j < 5; ++j) {
                EpdRect b = reader_controls_chapter_scrubber_control_rect(scrub, kinds[j]);
                bool overlap = a.x < b.x + b.width && a.x + a.width > b.x && a.y < b.y + b.height && a.y + a.height > b.y;
                assert(!overlap);
            }
        }
        assert(reader_controls_chapter_scrubber_hit(scrub, scrub.x - 1, scrub.y) == READER_SCRUBBER_HIT_NONE);
        assert(reader_controls_chapter_scrubber_hit(scrub, scrub.x + scrub.width / 2, scrub.y + 20) == READER_SCRUBBER_HIT_BODY);

        // 轨道坐标映射边界与中点。/ Track coordinate mapping at ends and midpoint.
        EpdRect tr = reader_controls_chapter_scrubber_track_rect(scrub);
        assert(reader_controls_chapter_scrubber_value_at(scrub, tr.x - 50, false, 48) == 1);
        assert(reader_controls_chapter_scrubber_value_at(scrub, tr.x, false, 48) == 1);
        assert(reader_controls_chapter_scrubber_value_at(scrub, tr.x + tr.width, false, 48) == 48);
        assert(reader_controls_chapter_scrubber_value_at(scrub, tr.x + tr.width + 50, false, 48) == 48);
        assert(reader_controls_chapter_scrubber_value_at(scrub, tr.x + tr.width / 2, false, 49) == 25);
        assert(reader_controls_chapter_scrubber_value_at(scrub, tr.x, true, 100) == 0);
        assert(reader_controls_chapter_scrubber_value_at(scrub, tr.x + tr.width / 2, true, 100) == 50);
        assert(reader_controls_chapter_scrubber_value_at(scrub, tr.x + tr.width, true, 100) == 100);

        // 绘制回归（含禁用态淡化与拖动状态）。/ Paint smoke coverage including disabled fades and drag visuals.
        fade_pixels = 0;
        reader_controls_chapter_progress_t p_off = {0};
        reader_controls_chapter_bar_progress_paint(fb, bar, prev, next, "单页章", true, true, &p_off);
        reader_controls_chapter_progress_t p_norm = {.active = true, .sliced = false, .current = 12, .total = 48};
        reader_controls_chapter_bar_progress_paint(fb, bar, prev, next, "第十二章 远方来信", true, true, &p_norm);
        reader_controls_chapter_progress_t p_slice = {.active = true, .sliced = true, .current = 35, .total = 100};
        reader_controls_chapter_bar_progress_paint(fb, bar, prev, next, "超长切片章", true, false, &p_slice);
        reader_controls_chapter_scrubber_t sc0 = {.sliced = false, .dragging = false, .can_undo = false, .value = 1, .total = 48, .origin = 1};
        reader_controls_chapter_scrubber_paint(fb, scrub, &sc0);
        assert(fade_pixels > 0);
        reader_controls_chapter_scrubber_t sc1 = {.sliced = false, .dragging = true, .can_undo = true, .value = 28, .total = 48, .origin = 12};
        reader_controls_chapter_scrubber_paint(fb, scrub, &sc1);
        reader_controls_chapter_scrubber_t sc2 = {.sliced = true, .dragging = false, .can_undo = true, .value = 100, .total = 100, .origin = 25};
        reader_controls_chapter_scrubber_paint(fb, scrub, &sc2);
    }
    screen_w = 684; screen_h = 1216;
}

static void test_normal_chapter_flow(uint8_t *fb) {
    app_touch_t touch = {.touched = true, .count = 1};
    app_ctx_t ctx = {.fb = fb, .now_ms = 1000, .touch = &touch};
    s_view = READING; s_reader_panel = READER_PANEL_TOOLS; s_text = "body";
    s_reader_session.sliced = false; s_reader_session.position.chapter = 3; s_reader_session.position.page = 0;
    s_chapter_scrubber_presented = false; reader_chapter_scrubber_reset();

    // 单页章不启用章内进度条。/ Single-page chapters keep intra-chapter scrubber unavailable.
    mock_pages = 1;
    assert(!reader_chapter_scrubber_available());
    assert(reader_chapter_scrubber_open_now() == APP_REDRAW_NONE && !s_chapter_scrubber_open);
    assert(reader_chapter_float_rect().height == READER_CHAPTER_BAR_HEIGHT);
    assert(reader_tools_area().y == READER_CHAPTER_BAR_TOP - 2);

    // 48 页长章，从第 12 页（0-based = 11）展开。/ 48-page chapter opening from page 12.
    mock_pages = 48; s_reader_session.position.page = 11; mock_hidden_page = 24;
    assert(reader_chapter_scrubber_available());
    assert(reader_chapter_scrubber_open_now() == APP_REDRAW_PAGE && s_chapter_scrubber_open && s_reader_tools_toggle);
    assert(reader_chapter_float_rect().height == READER_CHAPTER_SCRUBBER_HEIGHT);
    assert(!reader_chapter_scrubber_can_undo() && s_chapter_scrubber_origin == 12);
    assert(reader_tools_area().y == READER_CHAPTER_SCRUBBER_TOP - 2);
    s_chapter_scrubber_presented = true;

    // 步进 ±1 与隐藏插图页吸附。/ +/-1 stepping and hidden-image page snapping.
    assert(reader_chapter_scrubber_step(&ctx, 1) == APP_REDRAW_PAGE && s_reader_session.position.page == 12);
    assert(reader_chapter_scrubber_can_undo() && mock_excerpt_repositions == 1 && mock_queue_landings == 1);
    assert(reader_chapter_scrubber_commit_value(&ctx, 25) == APP_REDRAW_PAGE); // 0-based 24 is hidden -> snaps to 25!
    assert(s_reader_session.position.page == 25);

    // 连续拖动：拖动中仅局刷进度条、松手才提交正文翻页。/ Dragging updates local preview only; release commits body turn.
    EpdRect scrub = reader_chapter_scrubber_rect();
    EpdRect tr = reader_controls_chapter_scrubber_track_rect(scrub);
    bool handled = false;
    ui_gesture_event_t ev = {.type = UI_GESTURE_PRESS, .x0 = (uint16_t)(tr.x + tr.width * 3 / 4), .y0 = (uint16_t)(tr.y + 4)};
    assert(reader_chapter_scrubber_gesture(&ctx, &ev, &handled) == APP_REDRAW_NONE && handled && s_chapter_scrubber_dragging);
    size_t page_before_drag = s_reader_session.position.page;
    ev = (ui_gesture_event_t){.type = UI_GESTURE_MOVE, .x = (uint16_t)(tr.x + tr.width * 3 / 4), .y = (uint16_t)(tr.y + 4)};
    assert(reader_chapter_scrubber_gesture(&ctx, &ev, &handled) == APP_REDRAW_NONE && handled);
    assert(s_reader_session.position.page == page_before_drag);
    assert(reader_chapter_scrubber_tick(&ctx) == APP_REDRAW_AREA && s_chapter_scrubber_feedback_pending && s_chapter_scrubber_preview_painted);
    assert(s_reader_session.position.page == page_before_drag);
    // 节流窗口内不重复刷屏。/ Coalesce within preview interval.
    s_chapter_scrubber_feedback_pending = false;
    ev.x = (uint16_t)(tr.x + tr.width - 10);
    assert(reader_chapter_scrubber_gesture(&ctx, &ev, &handled) == APP_REDRAW_NONE);
    ctx.now_ms += READER_SLIDER_PREVIEW_MS - 1;
    assert(reader_chapter_scrubber_tick(&ctx) == APP_REDRAW_NONE);
    ctx.now_ms += 1;
    assert(reader_chapter_scrubber_tick(&ctx) == APP_REDRAW_AREA && s_chapter_scrubber_feedback_pending);
    // 松手提交目标页。/ Release commits body turn.
    s_chapter_scrubber_feedback_pending = false;
    ev = (ui_gesture_event_t){.type = UI_GESTURE_RELEASE, .x = (uint16_t)(tr.x + tr.width), .y = (uint16_t)(tr.y + 4)};
    assert(reader_chapter_scrubber_gesture(&ctx, &ev, &handled) == APP_REDRAW_PAGE && handled && !s_chapter_scrubber_dragging);
    assert(s_reader_session.position.page == 47 && s_chapter_scrubber_open);
    // 末页再 +1 无动作。/ +1 at last page is a no-op.
    assert(reader_chapter_scrubber_step(&ctx, 1) == APP_REDRAW_NONE);

    // 拖出去又拖回当前页后松手：清理拖动视觉，不触发跳页。/ Drag away and back to same page clears preview without jumping.
    unsigned selects_before = mock_local_selects;
    ev = (ui_gesture_event_t){.type = UI_GESTURE_PRESS, .x0 = (uint16_t)(tr.x + tr.width), .y0 = (uint16_t)(tr.y + 4)};
    assert(reader_chapter_scrubber_gesture(&ctx, &ev, &handled) == APP_REDRAW_NONE && handled);
    ev = (ui_gesture_event_t){.type = UI_GESTURE_MOVE, .x = (uint16_t)(tr.x + tr.width / 2), .y = (uint16_t)(tr.y + 4)};
    (void)reader_chapter_scrubber_gesture(&ctx, &ev, &handled);
    ctx.now_ms += READER_SLIDER_PREVIEW_MS;
    assert(reader_chapter_scrubber_tick(&ctx) == APP_REDRAW_AREA);
    ev = (ui_gesture_event_t){.type = UI_GESTURE_MOVE, .x = (uint16_t)(tr.x + tr.width), .y = (uint16_t)(tr.y + 4)};
    (void)reader_chapter_scrubber_gesture(&ctx, &ev, &handled);
    ctx.now_ms += READER_SLIDER_PREVIEW_MS;
    assert(reader_chapter_scrubber_tick(&ctx) == APP_REDRAW_AREA);
    ev = (ui_gesture_event_t){.type = UI_GESTURE_RELEASE, .x = (uint16_t)(tr.x + tr.width), .y = (uint16_t)(tr.y + 4)};
    assert(reader_chapter_scrubber_gesture(&ctx, &ev, &handled) == APP_REDRAW_AREA && s_chapter_scrubber_feedback_settle && mock_local_selects == selects_before);

    // 拖动中途取消：只恢复预览并走全覆盖 SETTLE 清残影，不跳页。/ Cancel restores preview with full-coverage SETTLE without jumping.
    ev = (ui_gesture_event_t){.type = UI_GESTURE_PRESS, .x0 = (uint16_t)tr.x, .y0 = (uint16_t)(tr.y + 4)};
    (void)reader_chapter_scrubber_gesture(&ctx, &ev, &handled);
    ctx.now_ms += READER_SLIDER_PREVIEW_MS;
    assert(reader_chapter_scrubber_tick(&ctx) == APP_REDRAW_AREA && !s_chapter_scrubber_feedback_settle);
    ev = (ui_gesture_event_t){.type = UI_GESTURE_CANCEL};
    assert(reader_chapter_scrubber_gesture(&ctx, &ev, &handled) == APP_REDRAW_AREA && s_chapter_scrubber_feedback_settle && s_reader_session.position.page == 47 && !s_chapter_scrubber_dragging);

    // 点「回第12页」跳回原页并留在进度条。/ Undo jumps back to page 12 and stays open.
    assert(reader_chapter_scrubber_undo(&ctx) == APP_REDRAW_PAGE && s_reader_session.position.page == 11 && s_chapter_scrubber_open);
    assert(!reader_chapter_scrubber_can_undo());

    // 再跳到第 30 页后点「返回」：折回跳章栏但保留第 30 页，且 tools_area 仍覆盖展开高度以擦净顶边。
    // Jump to page 30 then Back: collapses to chapter bar while keeping page 30 and expanded erase band.
    assert(reader_chapter_scrubber_commit_value(&ctx, 30) == APP_REDRAW_PAGE && s_reader_session.position.page == 29);
    assert(reader_chapter_scrubber_close_to_bar() == APP_REDRAW_PAGE && !s_chapter_scrubber_open && s_reader_tools_toggle);
    assert(s_reader_session.position.page == 29 && reader_tools_area().y == READER_CHAPTER_SCRUBBER_TOP - 2);
}

static void test_sliced_chapter_flow(uint8_t *fb) {
    app_touch_t touch = {.touched = true, .count = 1};
    app_ctx_t ctx = {.fb = fb, .now_ms = 2000, .touch = &touch};
    s_view = READING; s_reader_panel = READER_PANEL_TOOLS; s_text = "body";
    s_reader_session.sliced = true; s_reader_session.identity = true;
    s_reader_session.position.chapter = 0; s_reader_session.position.page = 0;
    s_reader_session.slice = mock_slice_idx = 1; mock_slice_cnt = 4;
    mock_slice_begin = 2500; mock_slice_end = 5000; mock_pages = 10; mock_hidden_page = SIZE_MAX;
    mock_slice_load_fail = false; mock_hide_after_slice_load = false;
    s_chapter_scrubber_presented = false; reader_chapter_scrubber_reset();

    reader_controls_chapter_progress_t prog = {0};
    assert(reader_chapter_progress_snapshot(&prog) && prog.active && prog.sliced && prog.current == 25 && prog.total == 100);
    assert(reader_chapter_scrubber_open_now() == APP_REDRAW_PAGE && s_chapter_scrubber_sliced && s_chapter_scrubber_origin == 25);

    // 跳至章内 60%（1000 + 6000 = 7000）。/ Seek to 60% inside sliced chapter.
    assert(reader_chapter_scrubber_commit_value(&ctx, 60) == APP_REDRAW_PAGE);
    assert(mock_last_target_byte == 7000 && !mock_last_target_last && reader_chapter_scrubber_can_undo());

    // 跳至章内 100% 走末页落点。/ Seek to 100% lands on last page.
    assert(reader_chapter_scrubber_commit_value(&ctx, 100) == APP_REDRAW_PAGE);
    assert(mock_last_target_byte == 11000 && mock_last_target_last && s_reader_session.position.page == 9);

    // 加载失败时回滚到跳转前位置。/ Failed slice seek rolls back to prior position.
    unsigned restores_before = mock_origin_restores;
    mock_slice_load_fail = true;
    assert(reader_chapter_scrubber_commit_value(&ctx, 10) == APP_REDRAW_PAGE);
    assert(mock_origin_restores == restores_before + 1 && s_reader_session.position.page == 9);
    mock_slice_load_fail = false;

    // 点「回原位」恢复进入时的切片与页号。/ Undo restores entry slice and page.
    assert(reader_chapter_scrubber_undo(&ctx) == APP_REDRAW_PAGE);
    assert(s_reader_session.slice == 1 && s_reader_session.position.page == 0 && !reader_chapter_scrubber_can_undo());
}

int main(void) {
    uint8_t *fb = calloc(1, 1216 * 684 / 2);
    assert(fb);
    test_geometry_and_paint(fb);
    test_normal_chapter_flow(fb);
    test_sliced_chapter_flow(fb);
    free(fb);
    puts("PASS: chapter scrubber geometry, hit-testing, paint, drag preview coalescing, hidden-page snap, sliced seek/rollback and origin restore");
    return 0;
}
'''

with tempfile.TemporaryDirectory(dir=ROOT / "build") as folder:
    path = Path(folder)
    (path / "test.c").write_text(unit, encoding="utf-8")
    subprocess.run(
        [
            "cc",
            "-std=gnu11",
            "-Wall",
            "-Wextra",
            "-Werror",
            "-fsanitize=address,undefined",
            str(path / "test.c"),
            "-o",
            str(path / "test"),
        ],
        check=True,
    )
    subprocess.run([str(path / "test")], check=True)
