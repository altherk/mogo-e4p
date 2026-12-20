#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 mindreset
# SPDX-License-Identifier: Apache-2.0
"""中文：验证目录页全书进度百分比跳转（同章快跳、跨章换算、边界、失败回滚、纯内存预览、滑杆接管与词典排序）。
English: Exercise TOC whole-book percentage jump (same-chapter fast path, cross-chapter mapping, boundaries, rollback, pure-RAM preview, slider drag capture and sorted locale catalog).
"""
import json
from pathlib import Path
import subprocess
import tempfile

from home_cover_cache_host_test import function

ROOT = Path(__file__).resolve().parents[1]
BOOK = ROOT / "main/apps/app_book.c"

# 1) 校验 locale_catalog.inc 严格按 UTF-8 字节序排列（ui_locale.c 二分查找前提），且含新增进度跳转词条。
# 1) Verify locale_catalog.inc is strictly UTF-8 byte-sorted (binary-search invariant) and has all new TOC keys.
catalog_lines = [
    line for line in (ROOT / "main/ui/locale_catalog.inc").read_text(encoding="utf-8").splitlines()
    if line.startswith("{")
]
catalog_keys = [json.loads("[" + line[1:-2] + "]")[0] for line in catalog_lines]
for i in range(1, len(catalog_keys)):
    prev_b = catalog_keys[i - 1].encode("utf-8")
    curr_b = catalog_keys[i].encode("utf-8")
    assert prev_b < curr_b, f"locale_catalog.inc out of UTF-8 order at {i}: {catalog_keys[i - 1]!r} >= {catalog_keys[i]!r}"

for required in (
    "进度跳转",
    "跳到阅读进度",
    "目标位置 · 全书开头",
    "目标位置 · 全书末尾",
    "目标位置 · 第 %u / %u 节",
):
    assert required in catalog_keys, f"Missing locale_catalog.inc entry: {required}"
assert "此书受 DRM 保护，无法打开" in catalog_keys

# 2) 提取 app_book.c 的真实目录进度跳转与手势捕获函数做 ASan/UBSan 宿主回归。
# 2) Extract real TOC progress jump and capture helpers from app_book.c under ASan/UBSan.
unit = r'''
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "book_policy.h"
#include "reader_turn.h"

typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_NOT_FOUND -2

typedef struct { int leaf; } app_ctx_t;
typedef enum { APP_REDRAW_NONE, APP_REDRAW_PAGE } app_redraw_t;
typedef enum { SHELF, READING, TOC } book_view_t;
typedef enum { READER_PANEL_NONE, READER_PANEL_TOOLS } reader_panel_t;
typedef enum { BOOK_KIND_TXT, BOOK_KIND_EPUB, BOOK_KIND_MOBI, BOOK_KIND_AZW3 } book_kind_t;
typedef enum { BOOK_TOC_JUMP_MODE_PROGRESS = 0, BOOK_TOC_JUMP_MODE_TOC = 1 } book_toc_jump_mode_t;
#define BOOK_TOC_JUMP_TRACK (-10)

static book_view_t s_view = TOC;
static reader_panel_t s_reader_panel = READER_PANEL_NONE;
static book_kind_t mock_kind = BOOK_KIND_EPUB;
static bool s_toc_jump_open;
static int s_toc_jump_percent;
static char s_open_error[16];
static bool s_clear_confirm, s_chapter_scrubber_open;
typedef struct { int x, y, width, height; } EpdRect;
enum { READER_SCRUBBER_HIT_NONE = 0, READER_SCRUBBER_HIT_TRACK = 5 };
static EpdRect reader_chapter_scrubber_rect(void) { return (EpdRect){36, 926, 612, 152}; }
static int reader_controls_chapter_scrubber_hit(EpdRect bar, int x, int y) {
    (void)bar; (void)x; (void)y;
    return READER_SCRUBBER_HIT_NONE;
}
static void reader_chapter_scrubber_reset(void) { s_chapter_scrubber_open = false; }
static book_toc_jump_mode_t s_toc_jump_mode = BOOK_TOC_JUMP_MODE_PROGRESS;
static char s_toc_jump_label[64], s_toc_jump_title[160], s_message[128];
static size_t s_selected_toc = SIZE_MAX, s_jump_offset = SIZE_MAX, s_jump_page;
static const char *s_text;
static size_t s_text_len;
static bool s_reader_chrome_fp_valid, s_reader_footer_pending, s_reader_image_refresh_pending;
static bool s_reader_footer_strong, s_water_turn_pending, s_reader_turn_pending;
static bool s_reader_text_frame, s_reader_stable_frame, s_reader_tools_toggle;
static struct { bool active, dragging; } s_dictionary_selection;
typedef struct{bool active;}reader_sweep_t;
static reader_sweep_t s_sweep;
static bool s_sweep_confirm,s_landscape_notice_open;
static bool s_highlight_rehighlight_mode;
typedef struct { int unused; } book_layout_glyph_t;
static const book_layout_glyph_t *book_layout_glyphs(size_t page, size_t *count) {
    (void)page; (void)count;
    assert(false); // 目录手势不应查询正文选区。/ TOC gestures must not query body selection.
    return NULL;
}
static bool dictionary_handle(const book_layout_glyph_t *g, size_t count, int x, int y, bool *first) {
    (void)g; (void)count; (void)x; (void)y; (void)first;
    assert(false); // 目录手势不应命中正文选区手柄。/ TOC gestures must not hit body selection handles.
    return false;
}

static struct {
    reader_position_t position;
    struct { char chapter_title[128]; } book;
} s_reader_session;

typedef struct { size_t chapter; size_t source_offset; const char *title; bool cached; } mock_nav_t;
static uint32_t mock_offsets[256];
static const char *mock_ch_titles[16];
static bool mock_ch_cached[16];
static size_t mock_ch_count;
static uint32_t mock_total;
static mock_nav_t mock_navs[16];
static size_t mock_nav_count;
static size_t mock_pages[16];
static size_t mock_page_count;

static bool draw_locked, fail_prepare, fail_cross_load, drop_text_on_load, drop_text_on_skip, close_on_reading_view;
static bool mock_slider_captured;
static int mock_toc_hit = -1;
static unsigned disk_title_calls, save_calls, view_calls, lock_calls, prep_inv_calls, img_prep_calls;
static unsigned excerpt_calls, skip_calls, cross_load_calls;
static int last_skip_dir;
static size_t last_lookup_offset;
static size_t last_loaded_ch, cur_toc_override = SIZE_MAX;
static uint32_t last_loaded_start, last_loaded_end, last_loaded_target;
static bool last_loaded_end_flag, reading_view_before_load;

static book_kind_t book_kind(void) { return mock_kind; }
static size_t book_chapter_count(void) { return mock_ch_count; }
static uint32_t book_total_bytes(void) { return mock_total; }
static uint32_t book_chapter_byte_offset(size_t i) { return i < mock_ch_count ? mock_offsets[i] : 0; }
static size_t book_navigation_count(void) { return mock_nav_count; }
static size_t book_navigation_chapter(size_t i) { return i < mock_nav_count ? mock_navs[i].chapter : SIZE_MAX; }
static size_t book_navigation_source_offset(size_t i) { return i < mock_nav_count ? mock_navs[i].source_offset : SIZE_MAX; }
static const char *book_navigation_anchor(size_t i) { return i < mock_nav_count ? "id" : NULL; }
static bool book_navigation_txt_position(size_t chapter, size_t text_off, size_t *out) {
    if (mock_kind != BOOK_KIND_TXT || !mock_nav_count) return false;
    size_t best = SIZE_MAX;
    for (size_t i = 0; i < mock_nav_count; ++i) {
        if (mock_navs[i].chapter < chapter ||
            (mock_navs[i].chapter == chapter && mock_navs[i].source_offset <= text_off))
            best = i;
    }
    *out = best;
    return true;
}
static esp_err_t book_navigation_title_cached(size_t i, char *buf, size_t cap) {
    if (i >= mock_nav_count || !mock_navs[i].cached || !mock_navs[i].title) return ESP_ERR_NOT_FOUND;
    snprintf(buf, cap, "%s", mock_navs[i].title);
    return ESP_OK;
}
static esp_err_t book_chapter_title_cached(size_t i, char *buf, size_t cap) {
    if (i >= mock_ch_count || !mock_ch_cached[i] || !mock_ch_titles[i]) return ESP_ERR_NOT_FOUND;
    snprintf(buf, cap, "%s", mock_ch_titles[i]);
    return ESP_OK;
}
static esp_err_t book_navigation_title(size_t i, char *buf, size_t cap) {
    ++disk_title_calls;
    if (i >= mock_nav_count || !mock_navs[i].title) return ESP_ERR_NOT_FOUND;
    snprintf(buf, cap, "%s", mock_navs[i].title);
    return ESP_OK;
}
static void copy_text(char *dst, size_t cap, const char *src) { snprintf(dst, cap, "%s", src ? src : ""); }
static size_t book_layout_page_count(void) { return mock_page_count; }
static size_t book_layout_page_for_offset(size_t off) {
    last_lookup_offset = off;
    size_t lo = 0, hi = mock_page_count;
    while (lo + 1 < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (mock_pages[mid] <= off) lo = mid;
        else hi = mid;
    }
    return lo;
}
static bool book_layout_prepare_page(size_t page) {
    assert(draw_locked && page < mock_page_count);
    return !fail_prepare;
}
static void lock_draw(void) { assert(!draw_locked); draw_locked = true; ++lock_calls; }
static void unlock_draw(void) { assert(draw_locked); draw_locked = false; }
static void invalidate_prep(void) { ++prep_inv_calls; }
static size_t saved_chapter;
static void save_progress(void) { ++save_calls; saved_chapter = s_reader_session.position.chapter; }
static void prepare_inline_image(void) { ++img_prep_calls; }
static void reader_excerpt_reposition(void) { ++excerpt_calls; }
static size_t current_toc_position(void) { return cur_toc_override; }
static void set_reader_view(book_view_t view) {
    ++view_calls;
    if (view == READING && close_on_reading_view) { s_text = NULL; s_view = SHELF; return; }
    s_view = view;
}
static size_t hide_from = SIZE_MAX, hide_until = SIZE_MAX, hide_leading_pages;
static bool book_layout_page_is_hidden_image(size_t page) {
    size_t ch = s_reader_session.position.chapter;
    return (ch >= hide_from && ch < hide_until) || (ch == 1 && page < hide_leading_pages);
}
static size_t reader_page_offset(size_t page) { return mock_pages[page]; }
static void free_book(void) { s_text = NULL; }
static bool load_chapter(app_ctx_t *ctx, size_t chapter, size_t off, bool last) {
    (void)ctx;
    s_reader_session.position = (reader_position_t){chapter, last ? mock_page_count - 1 : book_layout_page_for_offset(off)};
    return true;
}
static bool load_chapter_at(app_ctx_t *ctx, size_t chap, size_t off, bool last,
                            const char *anchor, size_t source) {
    assert(anchor && source==0);
    return load_chapter(ctx,chap,off,last);
}
static void count_skip(int dir) {
    ++skip_calls; last_skip_dir = dir;
    if (drop_text_on_skip) s_text = NULL;
}
static bool load_chapter_byte_target(app_ctx_t *ctx, size_t chapter, uint32_t ch_start,
                                     uint32_t ch_end, uint32_t target_byte, bool last_page) {
    (void)ctx;
    ++cross_load_calls;
    reading_view_before_load = (s_view == READING);
    last_loaded_ch = chapter;
    last_loaded_start = ch_start;
    last_loaded_end = ch_end;
    last_loaded_target = target_byte;
    last_loaded_end_flag = last_page;
    if (fail_cross_load) {
        if (drop_text_on_load) s_text = NULL;
        return false;
    }
    s_reader_session.position.chapter = chapter;
    s_reader_session.position.page = last_page ? (mock_page_count - 1) : 2;
    return true;
}
static bool reader_slider_capture(const app_ctx_t *ctx, int x, int y) {
    (void)ctx; (void)x; (void)y;
    return mock_slider_captured;
}
static int book_toc_jump_hit(uint16_t x, uint16_t y) {
    (void)x; (void)y;
    return mock_toc_hit;
}
'''
unit += function("book_toc_jump_percent", ROOT / "main/apps/book_toc.c") + "\n"
unit += "#define BOOK_TOC_JUMP_DEC (-11)\n#define BOOK_TOC_JUMP_INC (-12)\n#define BOOK_TOC_JUMP_CANCEL (-13)\n#define BOOK_TOC_JUMP_CONFIRM (-14)\n"
unit += function("book_toc_jump_hit", ROOT / "main/apps/book_toc.c").replace("int book_toc_jump_hit(", "static int real_book_toc_jump_hit(") + "\n"

from reader_reflow_test_code import jump_origin_code
unit += jump_origin_code(exact_ui=True)
unit += function("reader_turn_load", BOOK) + "\n"
unit += function("reader_scan_hidden_to", BOOK) + "\n"
unit += function("skip_hidden_image_pages", BOOK).replace(
    "return reader_scan_hidden_to", "count_skip(direction); return reader_scan_hidden_to") + "\n"
for name in (
    "toc_progress_select_local",
    "toc_progress_load",
    "toc_progress_scan",
    "toc_jump_update_preview",
    "toc_jump_to_progress",
    "reader_toc_select",
    "book_gesture_capture_drag",
):
    unit += function(name, BOOK) + "\n"

unit += r'''
static void reset_counters(void) {
    disk_title_calls = save_calls = view_calls = lock_calls = prep_inv_calls = 0;
    img_prep_calls = excerpt_calls = skip_calls = cross_load_calls = 0;
    last_skip_dir = 0; reading_view_before_load = false; last_lookup_offset = SIZE_MAX;
    fail_prepare = fail_cross_load = drop_text_on_load = drop_text_on_skip = close_on_reading_view = false;
    s_reader_chrome_fp_valid = true;
    s_reader_footer_pending = s_reader_image_refresh_pending = true;
    s_reader_footer_strong = s_water_turn_pending = s_reader_turn_pending = true;
    s_reader_text_frame = s_reader_stable_frame = s_reader_tools_toggle = true;
}

int main(void) {
    app_ctx_t ctx = {0};

    // 1. 只有明确进度端点落空章，普通坐标跨过同源偏移的章。/ Only explicit book edges land on empty edge chapters.
    reader_progress_target_t plan={.chapter=17};
    assert(!reader_turn_progress_target(0,10000,0,book_chapter_byte_offset,&plan) && plan.chapter==17);
    mock_ch_count = 4; mock_total = 10000;
    mock_offsets[0] = 0; mock_offsets[1] = 0; mock_offsets[2] = 4000; mock_offsets[3] = 10000;
    assert(reader_turn_progress_target(4,10000,-9,book_chapter_byte_offset,&plan) && plan.chapter==0 && plan.first);
    assert(reader_turn_progress_target(4,10000,1,book_chapter_byte_offset,&plan) && plan.chapter==1 && plan.byte==100);
    assert(reader_turn_progress_target(4,10000,40,book_chapter_byte_offset,&plan) && plan.chapter==2 && plan.begin==4000);
    assert(reader_turn_progress_target(4,10000,99,book_chapter_byte_offset,&plan) && plan.chapter==2 && !plan.last);
    assert(reader_turn_progress_target(4,10000,120,book_chapter_byte_offset,&plan) && plan.chapter==3 && plan.last);
    mock_nav_count=2; mock_navs[0]=(mock_nav_t){1,400,"future",true}; mock_navs[1]=(mock_nav_t){1,80,"past",true};
    assert(reader_turn_progress_target(4,10000,1,book_chapter_byte_offset,&plan));
    assert(reader_turn_progress_navigation(&plan,2,book_navigation_chapter,book_navigation_source_offset)==1);
    assert(reader_turn_progress_navigation(&plan,1,book_navigation_chapter,book_navigation_source_offset)==0);
    assert(reader_turn_progress_navigation(&plan,0,book_navigation_chapter,book_navigation_source_offset)==SIZE_MAX);

    // 2. 纯内存预览：0%、中间、100% 与未缓存回退，绝不触发非 cached 标题读卡。
    mock_kind = BOOK_KIND_EPUB;
    mock_ch_count = 3; mock_total = 10000;
    mock_offsets[0] = 0; mock_offsets[1] = 3000; mock_offsets[2] = 7000;
    mock_ch_titles[0] = "序言"; mock_ch_cached[0] = true;
    mock_ch_titles[1] = "未缓存章"; mock_ch_cached[1] = false;
    mock_ch_titles[2] = "尾声"; mock_ch_cached[2] = true;
    mock_nav_count = 3;
    mock_navs[0] = (mock_nav_t){0, 0, "序言", true};
    mock_navs[1] = (mock_nav_t){1, 0, "第一章", false};
    mock_navs[2] = (mock_nav_t){2, 0, "尾声", true};
    s_toc_jump_mode = BOOK_TOC_JUMP_MODE_PROGRESS;
    reset_counters();
    s_toc_jump_percent = 0; toc_jump_update_preview();
    assert(!strcmp(s_toc_jump_label, "目标位置 · 全书开头") && !strcmp(s_toc_jump_title, "序言"));
    s_toc_jump_percent = 50; toc_jump_update_preview();
    assert(!strcmp(s_toc_jump_label, "目标位置 · 第 2 / 3 节") && !strcmp(s_toc_jump_title, "第 2 节"));
    s_toc_jump_percent = 100; toc_jump_update_preview();
    assert(!strcmp(s_toc_jump_label, "目标位置 · 全书末尾") && !strcmp(s_toc_jump_title, "尾声"));
    assert(disk_title_calls == 0); // 预览阶段零磁盘读取 / zero disk title reads during preview

    // 3. 同章快速跳转（零重载、精准按 UTF-8 边界反算页码）。
    static const char utf8_body[] = "一二三四五六七八九十"; // 30 bytes (10 CJK chars * 3)
    s_text = utf8_body; s_text_len = sizeof(utf8_body) - 1;
    mock_page_count = 5;
    mock_pages[0] = 0; mock_pages[1] = 6; mock_pages[2] = 12; mock_pages[3] = 18; mock_pages[4] = 24;
    s_reader_session.position.chapter = 0;
    s_reader_session.position.page = 0;
    s_view = TOC; cur_toc_override = 0;
    reset_counters();
    // 16% -> 16 in a 30-byte chapter: skip the continuation and snap to byte 15 (六).
    assert(toc_jump_to_progress(&ctx, 16));
    assert(last_lookup_offset == 15);
    assert(s_view == READING && cross_load_calls == 0 && s_reader_session.position.chapter == 0);
    assert(s_reader_session.position.page == 2 && s_jump_offset == SIZE_MAX);
    assert(save_calls == 2 && img_prep_calls == 1 && excerpt_calls == 1 && skip_calls == 1 && last_skip_dir == 1);
    assert(!s_reader_chrome_fp_valid && !s_reader_tools_toggle && s_reader_panel == READER_PANEL_NONE);
    assert(!draw_locked);

    // 同章候选物化失败，不能发布目标页或把目录关掉。/ An unavailable local page cannot replace the origin or close the TOC.
    s_view=TOC; reset_counters(); fail_prepare=true;
    s_reader_session.position.page=1; s_selected_toc=0; s_jump_offset=7; s_jump_page=1;
    assert(!toc_jump_to_progress(&ctx,15) && s_view==TOC && s_reader_session.position.page==1);
    assert(s_selected_toc==0 && s_jump_offset==7 && s_jump_page==1 && save_calls==1 && !skip_calls && !excerpt_calls);
    assert(!draw_locked);

    // 4. 跨章跳转：先 set_reader_view(READING) 恢复阅读字体和方向，再调用 load_chapter_byte_target。
    s_view = TOC; cur_toc_override = 1;
    reset_counters();
    assert(toc_jump_to_progress(&ctx, 50));
    assert(cross_load_calls == 1 && reading_view_before_load);
    assert(last_loaded_ch == 1 && last_loaded_start == 3000 && last_loaded_end == 7000 && last_loaded_target == 5000 && !last_loaded_end_flag);
    assert(s_view == READING && s_selected_toc == 1 && !strcmp(s_reader_session.book.chapter_title, "第一章"));
    assert(skip_calls == 1 && last_skip_dir == 1 && save_calls == 2 && excerpt_calls == 1);

    // 5. 100% 跳转：落到末章末页并反向跳过隐藏图。
    s_view = TOC; cur_toc_override = 2;
    reset_counters();
    assert(toc_jump_to_progress(&ctx, 100));
    assert(cross_load_calls == 1 && last_loaded_ch == 2 && last_loaded_end_flag);
    assert(skip_calls == 1 && last_skip_dir == -1 && s_view == READING);

    // 6. 跨章加载失败回滚：保留正文时回目录，丢失正文时回书架。
    s_view = TOC; s_reader_session.position.chapter = 0; s_text = utf8_body;
    reset_counters(); fail_cross_load = true;
    assert(!toc_jump_to_progress(&ctx, 60) && s_view == TOC);
    reset_counters(); fail_cross_load = true; drop_text_on_load = true;
    assert(!toc_jump_to_progress(&ctx, 60) && s_view == SHELF);

    // 7. set_reader_view(READING) 期间因方向重排失书则安全中止。
    s_view = TOC; s_text = utf8_body;
    reset_counters(); close_on_reading_view = true;
    assert(!toc_jump_to_progress(&ctx, 50) && s_view == SHELF && cross_load_calls == 0);

    // 8. 滑杆手势捕获：TOC 弹窗轨道优先于边缘返回，关闭弹窗或不中轨道时不捕获。
    mock_slider_captured = false;
    s_view = TOC; s_toc_jump_open = true; mock_toc_hit = BOOK_TOC_JUMP_TRACK;
    assert(book_gesture_capture_drag(&ctx, 100, 640));
    mock_toc_hit = -1;
    assert(!book_gesture_capture_drag(&ctx, 100, 200));
    s_toc_jump_open = false; mock_toc_hit = BOOK_TOC_JUMP_TRACK;
    assert(!book_gesture_capture_drag(&ctx, 100, 640));
    mock_slider_captured = true;
    assert(book_gesture_capture_drag(&ctx, 100, 520));

    // 99% 落入纯隐藏书末时回到正文；不能把临时落点存为续读进度。
    // A 99% target on a hidden-only tail falls back to text without persisting the transient landing.
    s_text = utf8_body; s_text_len = sizeof(utf8_body)-1; s_view = TOC;
    mock_ch_count = 2; mock_total = 10000; mock_offsets[0] = 0; mock_offsets[1] = 9500;
    hide_from = 1; hide_until = 2;
    s_reader_session.position = (reader_position_t){0, 0};
    reset_counters();
    assert(toc_jump_to_progress(&ctx, 99) && s_view == READING);
    assert(s_reader_session.position.chapter == 0 && saved_chapter == 0 && save_calls == 2);
    assert(s_reader_session.position.page == mock_page_count - 1 && skip_calls == 2 && last_skip_dir == -1);

    // 一批还未找到正文时回目录，重载原章并保留原始页与目录元数据。
    // Keep the TOC and restore the original page/metadata when one batch has no visible destination yet.
    reset_counters(); s_view = TOC;
    s_reader_session.position = (reader_position_t){0, 1};
    s_selected_toc = 0; s_jump_page = 1; s_jump_offset = 8;
    copy_text(s_reader_session.book.chapter_title, sizeof(s_reader_session.book.chapter_title), "original");
    mock_ch_count = 131; mock_total = 13100;
    for (size_t i = 0; i < mock_ch_count; ++i) mock_offsets[i] = i * 100;
    hide_from = 1; hide_until = 130;
    assert(!toc_jump_to_progress(&ctx, 1) && s_view == TOC && save_calls == 1 && saved_chapter == 0);
    assert(s_reader_session.position.chapter == 0 && s_reader_session.position.page == 1);
    assert(s_selected_toc == 0 && s_jump_page == 1 && s_jump_offset == 8 && !strcmp(s_reader_session.book.chapter_title, "original"));
    // 目录明选纯隐藏章保留原页；若同章稍后有正文，前进到第一处可见页。
    // Explicitly selecting an all-hidden chapter retains the origin; a mixed chapter lands at its first visible page.
    mock_ch_count=mock_nav_count=3;
    mock_navs[1]=(mock_nav_t){1,0,"选中的章",true};
    mock_page_count=4;mock_pages[0]=0;mock_pages[1]=80;mock_pages[2]=160;mock_pages[3]=240;
    s_view=TOC;s_text="visible";s_reader_session.position=(reader_position_t){0,1};s_selected_toc=0;
    strcpy(s_reader_session.book.chapter_title,"原章节");
    reset_counters();hide_from=1;hide_until=2;
    assert(reader_toc_select(&ctx,1)==APP_REDRAW_PAGE && s_view==TOC);
    assert(s_reader_session.position.chapter==0 && s_reader_session.position.page==1);
    assert(save_calls==1 && saved_chapter==0 && s_selected_toc==0 && !excerpt_calls);
    assert(!strcmp(s_reader_session.book.chapter_title,"原章节"));
    reset_counters();hide_from=hide_until=SIZE_MAX;hide_leading_pages=2;
    assert(reader_toc_select(&ctx,1)==APP_REDRAW_PAGE && s_view==READING);
    assert(s_reader_session.position.chapter==1 && s_reader_session.position.page==2);
    assert(save_calls==2 && saved_chapter==1 && s_selected_toc==1 && excerpt_calls==1);
    assert(!strcmp(s_reader_session.book.chapter_title,"选中的章"));
    // 验证目录进度弹窗轨道扩展命中区与四舍五入百分比映射。/ Verify expanded TOC track hit zone and rounded percent mapping.
    assert(real_book_toc_jump_hit(56, 560) == BOOK_TOC_JUMP_TRACK);
    assert(real_book_toc_jump_hit(627, 685) == BOOK_TOC_JUMP_TRACK);
    assert(real_book_toc_jump_hit(342, 662) == BOOK_TOC_JUMP_TRACK);
    assert(book_toc_jump_percent(92) == 0 && book_toc_jump_percent(342) == 50 && book_toc_jump_percent(592) == 100);
    assert(book_toc_jump_percent(95) == 1 && book_toc_jump_percent(590) == 100);
    puts("PASS: TOC progress jump (fast same-chapter, cross-chapter byte target, 0%/100% boundaries, rollback, pure-RAM preview, slider capture, locale sort)");
    return 0;
}
'''

with tempfile.TemporaryDirectory(dir=ROOT / "build") as folder:
    path = Path(folder)
    (path / "test.c").write_text(unit, encoding="utf-8")
    subprocess.run(
        [
            "cc", "-std=gnu11", "-Wall", "-Wextra", "-Werror",
            "-fsanitize=address,undefined",
            "-I", str(ROOT / "main/book"),
            str(path / "test.c"), str(ROOT / "main/book/reader_turn.c"),
            "-o", str(path / "test"),
        ],
        check=True,
    )
    subprocess.run([str(path / "test")], check=True)
