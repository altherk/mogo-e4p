#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 mogo
# SPDX-License-Identifier: GPL-3.0-only
"""中文：阅读排版预设的 TF 故障恢复、设置提交与试排回滚、夜间锁定、锚点及界面宿主回归。
English: Host regression for TF fault recovery, settings and layout rollback, Night locks, anchors and preset UI.
"""
import os
import re
from pathlib import Path
from reader_font_reflow_test_code import FONT_REFLOW, layout_declaration
import subprocess
import tempfile

from reader_title_style_preview import function

ROOT = Path(__file__).resolve().parents[1]

CC = os.environ.get("CC", "cc")

STUBS = r'''
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_INVALID_ARG 0x102
#define ESP_ERR_INVALID_STATE 0x103
#define ESP_ERR_NOT_FOUND 0x105
#define ESP_ERR_NOT_SUPPORTED 0x106
#define ESP_ERR_NVS_NOT_FOUND 0x1102
'''

SETTINGS_STUB_C = r'''
#include "settings.h"
#include "book/book_font_size.h"
#include <stdio.h>
#include <string.h>

static char s_font[160] = "";
static char s_book_background[288] = "";
static uint8_t s_book_px = 48;
static int8_t s_book_weight_fine = 0;
static app_book_antialias_t s_book_antialias = APP_BOOK_AA_STANDARD;
static bool s_book_fonts = true;
static uint8_t s_book_margin_l = 24, s_book_margin_r = 24, s_book_margin_t = 0, s_book_margin_b = 0;
static uint8_t s_book_line = 130;
static uint8_t s_book_para = 50;
static uint8_t s_book_tracking = 15;
static uint8_t s_book_indent = 2;
static uint8_t s_book_indent_adjust = 20;
static bool s_book_vertical = false;
static bool s_book_styles = true, s_book_text_ink = true;
static uint8_t s_book_title_style = APP_BOOK_TITLE_STYLE_DEFAULT;
static uint8_t s_book_title_size = APP_BOOK_TITLE_SIZE_DEFAULT;
static book_guide_t s_guide = BOOK_GUIDE_DEFAULT;
book_guide_t app_settings_guide_levels(void) { return s_guide; }
bool app_settings_set_guide_level(book_guide_field_t field, unsigned level) { s_guide.level[field]=level;return true; }
static uint8_t s_book_reading_line = 0;
static bool s_book_reading_line_follow_text = false;
static uint8_t s_book_rule_offset = 4;
static bool s_reader_hide_images = false;
static bool s_reader_statusbar = true;
static bool s_reader_chrome_visible[2] = {false, false};
static uint8_t s_reader_chrome_heights[2] = {APP_READER_HEADER_HEIGHT_DEFAULT, APP_READER_FOOTER_HEIGHT_DEFAULT};
static uint8_t s_reader_chrome[6] = {
    APP_READER_SLOT_TITLE, APP_READER_SLOT_CLOCK, APP_READER_SLOT_ICON_BATTERY,
    APP_READER_SLOT_CHAPTER, APP_READER_SLOT_BLANK, APP_READER_SLOT_PAGE_PROGRESS,
};
static bool s_reader_progress_bar = true;

static const uint8_t k_para_vals[APP_BOOK_PARAGRAPH_COUNT] = {0, 5, 10, 15, 20, 25, 30, 40, 50, 75, 100};

uint8_t app_settings_book_paragraph_value(uint8_t level) {
    return level < APP_BOOK_PARAGRAPH_COUNT ? k_para_vals[level] : 25;
}
uint8_t app_settings_book_paragraph_level(uint8_t percent) {
    uint8_t best = 5;
    int best_d = 999;
    for (uint8_t i = 0; i < APP_BOOK_PARAGRAPH_COUNT; ++i) {
        int d = (int)k_para_vals[i] - (int)percent;
        if (d < 0) d = -d;
        if (d < best_d) { best_d = d; best = i; }
    }
    return best;
}

const char *app_settings_font_path(void) { return s_font; }
void app_settings_set_font_path(const char *p) { snprintf(s_font, sizeof(s_font), "%s", p ? p : ""); }
const char *app_settings_book_background_path(void) { return s_book_background; }
bool app_settings_set_book_background_path(const char *p) { snprintf(s_book_background, sizeof(s_book_background), "%s", p ? p : ""); return true; }
bool app_settings_book_background_is_builtin(const char *p) {
    return p && (!strcmp(p, APP_BOOK_BACKGROUND_BUILTIN_GRID) || !strcmp(p, APP_BOOK_BACKGROUND_BUILTIN_DOTS));
}
uint8_t app_settings_book_px(void) { return s_book_px; }
void app_settings_set_book_px(uint8_t px) { s_book_px = px; }
int8_t app_settings_book_weight_fine(void) { return s_book_weight_fine; }
bool app_settings_set_book_weight_fine(int8_t w) { s_book_weight_fine = w; return true; }
app_book_antialias_t app_settings_book_antialias(void) { return s_book_antialias; }
bool app_settings_set_book_antialias(app_book_antialias_t m) { s_book_antialias = m; return true; }
bool app_settings_book_fonts(void) { return s_book_fonts; }
void app_settings_set_book_fonts(bool on) { s_book_fonts = on; }
uint8_t app_settings_book_margin_left(void) { return s_book_margin_l; }
void app_settings_set_book_margin_left(uint8_t v) { s_book_margin_l = v; }
uint8_t app_settings_book_margin_right(void) { return s_book_margin_r; }
void app_settings_set_book_margin_right(uint8_t v) { s_book_margin_r = v; }
uint8_t app_settings_book_margin_top(void) { return s_book_margin_t; }
void app_settings_set_book_margin_top(uint8_t v) { s_book_margin_t = v; }
uint8_t app_settings_book_margin_bottom(void) { return s_book_margin_b; }
void app_settings_set_book_margin_bottom(uint8_t v) { s_book_margin_b = v; }
uint8_t app_settings_book_line_spacing(void) { return s_book_line; }
void app_settings_set_book_line_spacing(uint8_t v) { s_book_line = v; }
uint8_t app_settings_book_paragraph_spacing(void) { return s_book_para; }
void app_settings_set_book_paragraph_spacing(uint8_t v) { s_book_para = v; }
uint8_t app_settings_book_tracking(void) { return s_book_tracking; }
void app_settings_set_book_tracking(uint8_t v) { s_book_tracking = v; }
uint8_t app_settings_book_indent(void) { return s_book_indent; }
void app_settings_set_book_indent(uint8_t v) { s_book_indent = v; }
int8_t app_settings_book_indent_adjust(void) { return s_book_indent_adjust <= 120 ? (int)s_book_indent_adjust - 20 : 100 - (int)s_book_indent_adjust; }
void app_settings_set_book_indent_adjust(int8_t v) { s_book_indent_adjust = v >= -20 ? v + 20 : 100 - v; }
bool app_settings_book_vertical(void) { return s_book_vertical; }
void app_settings_set_book_vertical(bool on) { s_book_vertical = on; }
bool app_settings_book_text_ink(void) { return s_book_text_ink; }
bool app_settings_set_book_text_ink(bool on) { s_book_text_ink = on; return true; }
bool app_settings_book_styles(void) { return s_book_styles; }
bool app_settings_set_book_styles(bool on) { s_book_styles = on; return true; }
uint8_t app_settings_book_title_style(void) { return s_book_title_style; }
void app_settings_set_book_title_style(uint8_t v) { s_book_title_style = v; }
uint8_t app_settings_book_title_size(void) { return s_book_title_size; }
void app_settings_set_book_title_size(uint8_t v) { s_book_title_size = v; }
uint8_t app_settings_book_reading_line(void) { return s_book_reading_line; }
void app_settings_set_book_reading_line(uint8_t v) { s_book_reading_line = v; }
bool app_settings_book_reading_line_follow_text(void) { return s_book_reading_line_follow_text; }
void app_settings_set_book_reading_line_follow_text(bool on) { s_book_reading_line_follow_text = on; }
int8_t app_settings_book_reading_line_offset(void) { return ((int)s_book_rule_offset - 4) * 2; }
void app_settings_set_book_reading_line_offset(int8_t v) { s_book_rule_offset = v / 2 + 4; }
bool app_settings_reader_hide_images(void) { return s_reader_hide_images; }
void app_settings_set_reader_hide_images(bool on) { s_reader_hide_images = on; }
bool app_settings_reader_statusbar(void) { return s_reader_statusbar; }
void app_settings_set_reader_statusbar(bool on) { s_reader_statusbar = on; }
bool app_settings_reader_chrome_visible(unsigned bar) { return bar < 2 ? s_reader_chrome_visible[bar] : true; }
bool app_settings_set_reader_chrome_visibility(bool h, bool f) { s_reader_chrome_visible[0] = h; s_reader_chrome_visible[1] = f; return true; }
uint8_t app_settings_reader_chrome_height(unsigned bar) { return bar < 2 ? s_reader_chrome_heights[bar] : 80; }
bool app_settings_set_reader_chrome_heights(uint8_t h, uint8_t f) { s_reader_chrome_heights[0] = h; s_reader_chrome_heights[1] = f; return true; }
app_reader_slot_item_t app_settings_reader_chrome_item(unsigned bar, unsigned slot) {
    return (bar < 2 && slot < 3) ? s_reader_chrome[bar * 3 + slot] : APP_READER_SLOT_BLANK;
}
bool app_settings_set_reader_chrome_item(unsigned bar, unsigned slot, app_reader_slot_item_t item) {
    if (bar < 2 && slot < 3) s_reader_chrome[bar * 3 + slot] = item;
    return true;
}
bool app_settings_reader_progress_bar(void) { return s_reader_progress_bar; }
bool app_settings_set_reader_progress_bar(bool on) { s_reader_progress_bar = on; return true; }
'''

# 模拟写接口即使返回错误也可能已动到键。/ A write may touch its key even if it reports an error.
NVS_STUB_C = r'''
#include "reader_presets.h"
#include <assert.h>

typedef unsigned nvs_handle_t;
typedef struct {
    const char *key;
    bool present, text;
    uint8_t value;
    char str[288];
} fake_entry_t;
static fake_entry_t nvs_entries[48];
static unsigned writes, fail_write_at, fail_commits;
static uint8_t s_book_weight;

static size_t copy_string(char *out, const char *in, size_t cap) {
    const size_t len = strlen(in);
    if (cap) {
        const size_t n = len < cap ? len : cap - 1;
        memcpy(out, in, n);
        out[n] = 0;
    }
    return len;
}
#define strlcpy copy_string

static fake_entry_t *entry(const char *key) {
    for (size_t i = 0; i < sizeof(nvs_entries) / sizeof(nvs_entries[0]); ++i) {
        if (!nvs_entries[i].key) nvs_entries[i].key = key;
        if (!strcmp(nvs_entries[i].key, key)) return &nvs_entries[i];
    }
    assert(false);
    return NULL;
}
static esp_err_t settings_write_open(nvs_handle_t *h) { *h = 1; return ESP_OK; }
static void settings_write_close(nvs_handle_t h) { assert(h == 1); }
static esp_err_t nvs_get_u8(nvs_handle_t h, const char *key, uint8_t *out) {
    assert(h == 1);
    fake_entry_t *e = entry(key);
    if (!e->present) return ESP_ERR_NVS_NOT_FOUND;
    assert(!e->text);
    *out = e->value;
    return ESP_OK;
}
static esp_err_t nvs_get_str(nvs_handle_t h, const char *key, char *out, size_t *size) {
    assert(h == 1);
    fake_entry_t *e = entry(key);
    if (!e->present) return ESP_ERR_NVS_NOT_FOUND;
    assert(e->text && strlen(e->str) < *size);
    *size = 1 + copy_string(out, e->str, *size);
    return ESP_OK;
}
static esp_err_t nvs_set_u8(nvs_handle_t h, const char *key, uint8_t value) {
    assert(h == 1);
    fake_entry_t *e = entry(key);
    e->present = true;
    e->text = false;
    e->value = value;
    return ++writes == fail_write_at ? ESP_FAIL : ESP_OK;
}
static esp_err_t nvs_set_str(nvs_handle_t h, const char *key, const char *value) {
    assert(h == 1);
    fake_entry_t *e = entry(key);
    e->present = e->text = true;
    assert(copy_string(e->str, value, sizeof(e->str)) < sizeof(e->str));
    return ++writes == fail_write_at ? ESP_FAIL : ESP_OK;
}
static esp_err_t nvs_erase_key(nvs_handle_t h, const char *key) {
    assert(h == 1);
    fake_entry_t *e = entry(key);
    const bool existed = e->present;
    e->present = false;
    if (++writes == fail_write_at) return ESP_FAIL;
    return existed ? ESP_OK : ESP_ERR_NVS_NOT_FOUND;
}
static esp_err_t nvs_commit(nvs_handle_t h) {
    assert(h == 1);
    if (!fail_commits) return ESP_OK;
    --fail_commits;
    return ESP_FAIL;
}
static esp_err_t write_text(nvs_handle_t h, void *image, const char *key, const char *value) {
    assert(!image);
    if (*value) return nvs_set_str(h, key, value);
    esp_err_t err = nvs_erase_key(h, key);
    return err == ESP_ERR_NVS_NOT_FOUND ? ESP_OK : err;
}
'''

NVS_TEST_C = r'''
static void assert_old_keys(void) {
    assert(entry(NVS_KEY_BOOK_PX)->present && entry(NVS_KEY_BOOK_PX)->value == 42);
    assert(!entry(NVS_KEY_BOOK_AA)->present);
    assert(entry(NVS_KEY_FONT)->present && !strcmp(entry(NVS_KEY_FONT)->str, "/persisted.ttf"));
    assert(!entry(NVS_KEY_BOOK_BACKGROUND)->present);
}

void test_default_nvs(void) {
    reader_preset_t defaults;
    reader_preset_capture_current(&defaults, NULL);
    assert(reader_preset_commit_settings(&defaults, false) == READER_PRESET_COMMIT_OK && writes == 0);
    reader_preset_t target = defaults;
    target.book_px = 52;
    // 模拟只够写一个键：不能把其他缺省字段补写进去。/ Only one write fits; leave other defaults absent.
    fail_write_at = 2;
    assert(reader_preset_commit_settings(&target, false) == READER_PRESET_COMMIT_OK && writes == 1);
    assert(entry(NVS_KEY_BOOK_PX)->value == 52 && !entry(NVS_KEY_BOOK_AA)->present);
    fail_write_at = 0;

    // 默认左右边距由旧键协同确定；不可因为左右均缺键而保留过时回退值。
    // Both absent modern margins use the legacy key; a stale fallback must not survive.
    assert(nvs_set_u8(1, NVS_KEY_BOOK_MARGIN, 36) == ESP_OK);
    target.margin_left = target.margin_right = 36;
    assert(reader_preset_commit_settings(&target, false) == READER_PRESET_COMMIT_OK);
    // 单侧调节后，重启直接读取另一侧新键，不会回到 24。/ A later one-side edit still leaves the other side explicit at boot.
    assert(nvs_set_u8(1, NVS_KEY_BOOK_MARGIN_R, 40) == ESP_OK);
    uint8_t left_after_restart = 0;
    assert(nvs_get_u8(1, NVS_KEY_BOOK_MARGIN_L, &left_after_restart) == ESP_OK && left_after_restart == 36);
    assert(nvs_erase_key(1, NVS_KEY_BOOK_MARGIN_L) == ESP_OK);
    assert(nvs_erase_key(1, NVS_KEY_BOOK_MARGIN_R) == ESP_OK);
    target.margin_left = target.margin_right = 24;
    assert(nvs_set_u8(1, NVS_KEY_OPEN_FULL, 0) == ESP_OK);
    assert(nvs_set_u8(1, NVS_KEY_CHROME_FOOTER_VISIBLE, 0) == ESP_OK);
    target.chrome_visible[0] = 1;
    const unsigned before = writes;
    assert(reader_preset_commit_settings(&target, false) == READER_PRESET_COMMIT_OK && writes == before + 1);
    assert(entry(NVS_KEY_BOOK_MARGIN)->value == 24 && !entry(NVS_KEY_CHROME_VISIBLE)->present);
    assert(!entry(NVS_KEY_BOOK_MARGIN_L)->present && !entry(NVS_KEY_BOOK_MARGIN_R)->present);
    memset(nvs_entries, 0, sizeof(nvs_entries));
    writes = 0;
}

void test_nvs(void) {
    reader_preset_t previous;
    reader_preset_capture_current(&previous, NULL);
    reader_preset_t target = previous;
    target.book_px = 50;
    target.guide = (book_guide_t){{2,4,1,3,0}};
    target.antialias = previous.antialias == APP_BOOK_AA_OFF ? APP_BOOK_AA_WEAK : APP_BOOK_AA_OFF;
    strcpy(target.font_path, "/candidate.ttf");
    strcpy(target.background_path, APP_BOOK_BACKGROUND_BUILTIN_DOTS);
    assert(nvs_set_u8(1, NVS_KEY_BOOK_PX, 42) == ESP_OK);
    assert(nvs_set_str(1, NVS_KEY_FONT, "/persisted.ttf") == ESP_OK);
    const unsigned before_preview = writes;
    reader_preset_preview_settings(&target);
    assert(reader_preset_matches_current(&target) && writes == before_preview);

    // 失败的第二个写入也要补偿，缺键仍为缺键。/ Compensate the failed write; absent keys remain absent.
    fail_write_at = writes + 2;
    assert(reader_preset_commit_settings(&target, false) == READER_PRESET_COMMIT_FAILED);
    assert_old_keys();
    fail_commits = 1;
    assert(reader_preset_commit_settings(&target, false) == READER_PRESET_COMMIT_FAILED);
    assert_old_keys();
    fail_commits = 2;
    assert(reader_preset_commit_settings(&target, false) == READER_PRESET_COMMIT_UNCERTAIN);
    assert(reader_preset_commit_settings(&target, false) == READER_PRESET_COMMIT_OK);
    assert(entry(NVS_KEY_BOOK_PX)->value == target.book_px && entry(NVS_KEY_BOOK_AA)->value == target.antialias);
    for (int i=0;i<BOOK_GUIDE_FIELDS;++i) assert(entry(s_guide_keys[i])->value == target.guide.level[i]);
    assert(!strcmp(entry(NVS_KEY_FONT)->str, target.font_path));
    assert(!strcmp(entry(NVS_KEY_BOOK_BACKGROUND)->str, target.background_path));
    const unsigned saved_writes = writes;
    assert(reader_preset_commit_settings(&target, false) == READER_PRESET_COMMIT_OK && writes == saved_writes);

    // RAM 与预设完全一致，仍修复存储中落后的解锁项，不触碰夜间锁定项。
    // Repair stale on-disk unlocked settings even when RAM matches; preserve locked Night keys.
    assert(nvs_set_u8(1, NVS_KEY_BOOK_PX, 41) == ESP_OK);
    assert(nvs_set_u8(1, NVS_KEY_GUIDE_INK, 4) == ESP_OK);
    assert(nvs_set_u8(1, NVS_KEY_BOOK_AA, previous.antialias) == ESP_OK);
    assert(nvs_set_u8(1, NVS_KEY_HIDE_IMAGES, !target.hide_images) == ESP_OK);
    assert(nvs_set_str(1, NVS_KEY_BOOK_BACKGROUND, previous.background_path) == ESP_OK);
    assert(reader_preset_matches_current(&target));
    assert(reader_preset_commit_settings(&target, true) == READER_PRESET_COMMIT_OK);
    assert(entry(NVS_KEY_BOOK_PX)->value == target.book_px);
    assert(entry(NVS_KEY_BOOK_AA)->value == previous.antialias);
    assert(entry(NVS_KEY_GUIDE_INK)->value == 4);
    assert(entry(NVS_KEY_HIDE_IMAGES)->value == !target.hide_images);
    assert(!strcmp(entry(NVS_KEY_BOOK_BACKGROUND)->str, previous.background_path));
    reader_preset_preview_settings(&previous);
}
'''


def settings_fixture():
    settings = (ROOT / "main/settings/settings.c").read_text()
    block = settings.split("/* ---- 排版预设试排与提交 / Reader preset preview and commit ---- */", 1)[1]
    block = block.split("/* ---- 书架偏好 / Shelf preferences ---- */", 1)[0]
    names = re.search(r"static const char \*s_reader_chrome_names\[\] = \{[^}]+\};", settings)[0]
    defaults = re.search(r"static const uint8_t s_reader_chrome_defaults\[6\] = \{[^}]+\};", settings)[0]
    keys = "\n".join(line for line in settings.splitlines() if re.match(r'#define NVS_KEY_\w+ "', line))
    guides = settings[settings.index("static const book_guide_t s_guide_defaults"):]
    guides = guides[:guides.index("};") + 2]
    return "\n".join((SETTINGS_STUB_C, NVS_STUB_C, keys, names, defaults, guides, block, NVS_TEST_C))


UI_STUB_C = r'''
#include "ui_kit.h"
#include "ui_nav.h"
#include "ui_text_input.h"
#include "ui_keyboard.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static unsigned s_draw_calls;
static char s_text_box_value[64];
unsigned test_ui_draw_calls(void) { return s_draw_calls; }
const char *test_ui_text_box_value(void) { return s_text_box_value; }
void test_ui_reset_draws(void) { s_draw_calls = 0; s_text_box_value[0] = '\0'; }

bool ui_rect_hit(EpdRect r, uint16_t x, uint16_t y) {
    return r.width > 0 && r.height > 0 &&
           (int)x >= r.x && (int)x < r.x + r.width &&
           (int)y >= r.y && (int)y < r.y + r.height;
}
EpdRect ui_inset_rect(EpdRect r, int d) {
    return (EpdRect){r.x + d, r.y + d, r.width - 2 * d, r.height - 2 * d};
}
void ui_fill_rect_fast(EpdRect r, uint8_t g, uint8_t *fb) { (void)g; (void)fb; assert(r.width >= 0 && r.height >= 0); ++s_draw_calls; }
void ui_fill_round_rect_raw(uint8_t *fb, EpdRect r, int rad, uint8_t g) { (void)fb; (void)r; (void)rad; (void)g; ++s_draw_calls; }
void ui_draw_round_rect_raw(uint8_t *fb, EpdRect r, int rad, uint8_t g) { (void)fb; (void)r; (void)rad; (void)g; ++s_draw_calls; }
void ui_draw_control_frame(uint8_t *fb, EpdRect r, int rad, uint8_t g) { (void)fb; (void)r; (void)rad; (void)g; ++s_draw_calls; }
void ui_hairline(uint8_t *fb, int y, int x, int w, uint8_t g) { (void)fb; (void)y; (void)x; (void)w; (void)g; ++s_draw_calls; }
void ui_draw_icon(uint8_t *fb, int cx, int cy, int sz, ui_icon_t icon, uint8_t g) { (void)fb; (void)cx; (void)cy; (void)sz; (void)icon; (void)g; ++s_draw_calls; }
void ui_text_box(uint8_t *fb, EpdRect b, int px, const char *t, enum EpdFontFlags a, bool inv) {
    (void)fb; (void)b; (void)px; (void)a; (void)inv;
    snprintf(s_text_box_value, sizeof(s_text_box_value), "%s", t);
    ++s_draw_calls;
}
void ui_text_value_box(uint8_t *fb, EpdRect b, int px, const char *t, enum EpdFontFlags a, bool inv) { (void)fb; (void)b; (void)px; (void)t; (void)a; (void)inv; ++s_draw_calls; }
void ui_text_fixed_vc(uint8_t *fb, int x, int cy, int px, const char *t, enum EpdFontFlags a, bool inv) { (void)fb; (void)x; (void)cy; (void)px; (void)t; (void)a; (void)inv; ++s_draw_calls; }
void ui_text_fixed_ink_vc(uint8_t *fb, int x, int cy, int px, const char *t, enum EpdFontFlags a, uint8_t g) { (void)fb; (void)x; (void)cy; (void)px; (void)t; (void)a; (void)g; ++s_draw_calls; }
void ui_text(uint8_t *fb, int x, int y, int px, const char *t, enum EpdFontFlags a, bool inv) { (void)fb; (void)x; (void)y; (void)px; (void)t; (void)a; (void)inv; ++s_draw_calls; }
void ui_text_vc(uint8_t *fb, int x, int cy, int px, const char *t, enum EpdFontFlags a, bool inv) { (void)fb; (void)x; (void)cy; (void)px; (void)t; (void)a; (void)inv; ++s_draw_calls; }
void ui_draw_button(uint8_t *fb, EpdRect r, const char *l, bool on) { (void)fb; (void)r; (void)l; (void)on; ++s_draw_calls; }
void ui_draw_acrylic_guard(uint8_t *fb, EpdRect r) { (void)fb; (void)r; ++s_draw_calls; }
uint8_t ui_read_pixel(const uint8_t *fb, int x, int y) { (void)fb; return (uint8_t)((x + y) & 0x0f); }
uint8_t ui_contrast_gray(uint8_t gray) { return gray; }
void ui_clear_page(uint8_t *fb) { (void)fb; ++s_draw_calls; }
void ui_nav_status(uint8_t *fb) { (void)fb; ++s_draw_calls; }
void ui_nav_back(uint8_t *fb, int x, int y) { (void)fb; (void)x; (void)y; ++s_draw_calls; }
void ui_text_input_draw(uint8_t *fb, const ui_text_edit_t *e, EpdRect f, int px, bool m, const char *s) { (void)fb; (void)e; (void)f; (void)px; (void)m; (void)s; ++s_draw_calls; }
void ui_keyboard_draw(uint8_t *fb, int top) { (void)fb; (void)top; ++s_draw_calls; }
void epd_fill_circle(int x, int y, int r, uint8_t c, uint8_t *fb) { (void)x; (void)y; (void)r; (void)c; (void)fb; ++s_draw_calls; }
void epd_draw_pixel(int x, int y, uint8_t c, uint8_t *fb) { (void)x; (void)y; (void)c; (void)fb; ++s_draw_calls; }
'''

TEST_MAIN = r'''
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "reader_presets.h"
#include "settings.h"
#include "ui_reader_presets.h"

extern unsigned test_ui_draw_calls(void);
extern void test_legacy_guide_slot(void);
extern const char *test_ui_text_box_value(void);
extern void test_ui_reset_draws(void);
extern void test_default_nvs(void);
extern void test_nvs(void);
extern void test_apply_presets(void);
extern void test_card_retry(bool expect_loaded);
extern void test_presets_panel(void);

static bool fail_read, fail_publish;
void test_presets_fail_publish(bool fail) { fail_publish = fail; }
FILE *preset_test_fopen(const char *path, const char *mode) {
    if (fail_read && !strcmp(path, READER_PRESETS_PATH) && !strcmp(mode, "rb")) {
        errno = EIO;
        return NULL;
    }
    return fopen(path, mode);
}
int preset_test_rename(const char *from, const char *to) {
    if (fail_publish && !strcmp(from, READER_PRESETS_PATH ".tmp")) {
        errno = EIO;
        return -1;
    }
    return rename(from, to);
}

static const char *const translations[][3] = {
#include "locale_catalog.inc"
};

const char *test_translate(const char *literal, unsigned language) {
    for (size_t i = 0; i < sizeof(translations) / sizeof(translations[0]); ++i)
        if (!strcmp(translations[i][0], literal)) return translations[i][language];
    return literal;
}

int main(void) {
    for (size_t i = 1; i < sizeof(translations) / sizeof(translations[0]); ++i)
        assert(strcmp(translations[i - 1][0], translations[i][0]) < 0);
    test_default_nvs();
    reader_preset_store_t store;
    reader_preset_store_init(&store);

    // 1) 首次文件不存在时加载返回空仓库和 ESP_OK。
    assert(reader_preset_store_load(&store) == ESP_OK);
    assert(reader_preset_used_count(&store) == 0);
    assert(reader_preset_find_matching_current(&store) == -1);
    test_legacy_guide_slot();

    // 2) 配置一套丰富排版参数并捕获到槽位 0（无自定义名 -> 默认命名）。
    app_settings_set_font_path("/sdcard/fonts/Songti.ttf");
    app_settings_set_book_px(44);
    app_settings_set_book_weight_fine(6);
    app_settings_set_book_antialias(APP_BOOK_AA_WEAK);
    app_settings_set_book_fonts(false);
    app_settings_set_book_margin_left(36);
    app_settings_set_book_margin_right(30);
    app_settings_set_book_margin_top(12);
    app_settings_set_book_margin_bottom(18);
    app_settings_set_book_line_spacing(138);
    app_settings_set_book_paragraph_spacing(50);
    app_settings_set_book_tracking(18);
    app_settings_set_book_indent(2);
    app_settings_set_book_indent_adjust(-6);
    app_settings_set_book_vertical(false);
    app_settings_set_book_styles(false);
    app_settings_set_book_title_style(APP_BOOK_TITLE_STYLE_EMBLEM);
    app_settings_set_book_title_size(APP_BOOK_TITLE_SIZE_MAX);
    app_settings_set_book_reading_line(1);
    app_settings_set_book_reading_line_follow_text(true);
    app_settings_set_book_reading_line_offset(-4);
    assert(app_settings_set_guide_level(BOOK_GUIDE_DOT_SIZE, 4));
    assert(app_settings_set_guide_level(BOOK_GUIDE_DASH_DENSITY, 0));
    app_settings_set_book_background_path(APP_BOOK_BACKGROUND_BUILTIN_GRID);
    app_settings_set_reader_hide_images(true);
    app_settings_set_reader_statusbar(false);
    app_settings_set_reader_chrome_visibility(true, false);
    app_settings_set_reader_chrome_heights(96, 65);
    app_settings_set_reader_chrome_item(0, 0, APP_READER_SLOT_CHAPTER);
    app_settings_set_reader_chrome_item(0, 1, APP_READER_SLOT_DATE);
    app_settings_set_reader_chrome_item(0, 2, APP_READER_SLOT_BATTERY_ICON);
    app_settings_set_reader_chrome_item(1, 0, APP_READER_SLOT_TITLE);
    app_settings_set_reader_chrome_item(1, 1, APP_READER_SLOT_PERCENT);
    app_settings_set_reader_chrome_item(1, 2, APP_READER_SLOT_PAGE);
    app_settings_set_reader_progress_bar(false);

    reader_preset_capture_current(&store.slots[0], NULL);
    assert(store.slots[0].used && store.slots[0].name[0] == '\0');
    assert(reader_preset_matches_current(&store.slots[0]));
    assert(reader_preset_find_matching_current(&store) == 0);

    assert(app_settings_set_guide_level(BOOK_GUIDE_DOT_SIZE, 2));
    assert(!reader_preset_matches_current(&store.slots[0]));
    assert(app_settings_set_guide_level(BOOK_GUIDE_DOT_SIZE, 4));
    assert(store.slots[0].text_ink && app_settings_set_book_text_ink(false));
    assert(!reader_preset_matches_current(&store.slots[0]));
    // 3) 另一套竖排自定义图片背景样式存入槽位 3 并自定义中文名。
    app_settings_set_font_path("/sdcard/fonts/Kaiti.ttf");
    app_settings_set_book_px(54);
    app_settings_set_book_margin_top(138);
    app_settings_set_book_margin_bottom(132);
    app_settings_set_book_vertical(true);
    app_settings_set_book_background_path("/sdcard/pictures/paper.png");
    app_settings_set_book_reading_line(2);
    app_settings_set_reader_chrome_visibility(false, true);
    app_settings_set_book_line_spacing(100);
    app_settings_set_book_title_style(APP_BOOK_TITLE_STYLE_DIAMOND);
    reader_preset_capture_current(&store.slots[3], "  古籍竖排  ");
    assert(!strcmp(store.slots[3].name, "古籍竖排"));
    assert(reader_preset_used_count(&store) == 2);
    assert(reader_preset_find_matching_current(&store) == 3);

    // 4) 原子写卡再加载，核对全部字段。/ Check all fields after an atomic card save and reload.
    assert(reader_preset_store_save(&store) == ESP_OK);
    reader_preset_store_t reloaded;
    reader_preset_store_init(&reloaded);
    assert(reader_preset_store_load(&reloaded) == ESP_OK);
    assert(reader_preset_used_count(&reloaded) == 2);
    assert(reloaded.slots[0].text_ink && !reloaded.slots[3].text_ink);
    assert(!strcmp(reloaded.slots[0].font_path, "/sdcard/fonts/Songti.ttf"));
    assert(reloaded.slots[0].book_px == 44 && reloaded.slots[0].weight_fine == 6);
    assert(reloaded.slots[0].antialias == APP_BOOK_AA_WEAK && reloaded.slots[0].book_fonts == 0);
    assert(reloaded.slots[0].margin_left == 36 && reloaded.slots[0].margin_right == 30);
    assert(reloaded.slots[0].margin_top == 12 && reloaded.slots[0].margin_bottom == 18);
    assert(reloaded.slots[0].line_spacing == 138 && reloaded.slots[0].paragraph_spacing == 50);
    assert(reloaded.slots[0].tracking == 18 && reloaded.slots[0].indent == 2 && reloaded.slots[0].indent_adjust == -6);
    assert(reloaded.slots[0].book_styles == 0 && reloaded.slots[0].title_style == APP_BOOK_TITLE_STYLE_EMBLEM);
    assert(reloaded.slots[0].title_size == APP_BOOK_TITLE_SIZE_MAX && reloaded.slots[0].reading_line == 1);
    assert(reloaded.slots[0].guide.level[BOOK_GUIDE_DOT_SIZE] == 4);
    assert(reloaded.slots[0].guide.level[BOOK_GUIDE_DASH_DENSITY] == 0);
    assert(reloaded.slots[0].reading_line_follow == 1 && reloaded.slots[0].reading_line_offset == -4);
    assert(!strcmp(reloaded.slots[0].background_path, APP_BOOK_BACKGROUND_BUILTIN_GRID));
    assert(reloaded.slots[0].hide_images == 1 && reloaded.slots[0].statusbar == 0);
    assert(reloaded.slots[0].chrome_visible[0] == 1 && reloaded.slots[0].chrome_visible[1] == 0);
    assert(reloaded.slots[0].chrome_height[0] == 96 && reloaded.slots[0].chrome_height[1] == 65);
    assert(reloaded.slots[0].chrome_items[0][1] == APP_READER_SLOT_DATE);
    assert(reloaded.slots[0].progress_bar == 0);
    assert(!strcmp(reloaded.slots[3].name, "古籍竖排") && reloaded.slots[3].vertical_text == 1);
    assert(reloaded.slots[3].title_style == APP_BOOK_TITLE_STYLE_DIAMOND);
    assert(reloaded.slots[3].line_spacing == 100);
    assert(reloaded.slots[3].margin_top == 138 && reloaded.slots[3].margin_bottom == 132);

    reader_preset_store_t wide = reloaded;
    wide.slots[0].line_spacing = 200;
    wide.slots[0].chrome_height[0] = 40;
    wide.slots[0].chrome_height[1] = 41;
    assert(reader_preset_store_save(&wide) == ESP_OK);
    reader_preset_store_init(&wide);
    assert(reader_preset_store_load(&wide) == ESP_OK && wide.slots[0].line_spacing == 200);
    assert(wide.slots[0].chrome_height[0] == 40 && wide.slots[0].chrome_height[1] == 41);
    assert(reader_preset_store_save(&reloaded) == ESP_OK);

    // 回退只改应用副本，不改原槽位。/ A fallback touches the trial copy, not the saved slot.
    reader_preset_t fallback = reloaded.slots[0];
    fallback.font_path[0] = 0;
    reader_preset_preview_settings(&fallback);
    assert(!strcmp(app_settings_font_path(), ""));
    assert(!strcmp(reloaded.slots[0].font_path, "/sdcard/fonts/Songti.ttf"));
    assert(app_settings_book_px() == 44 && !app_settings_book_vertical());
    assert(!reader_preset_matches_current(&reloaded.slots[0]));
    reader_preset_preview_settings(&reloaded.slots[0]);
    assert(reader_preset_matches_current(&reloaded.slots[0]));
    test_nvs();

    fail_read = true;
    test_card_retry(false);
    assert(reader_preset_store_save(&store) != ESP_OK);
    fail_read = false;
    test_card_retry(true);
    test_presets_panel();

    // 微调字号后自动失配（不可变快照语义）。
    app_settings_set_book_px(46);
    assert(!reader_preset_matches_current(&reloaded.slots[0]));
    assert(reloaded.slots[0].book_px == 44);

    // 6) 主文件损坏时自动回退 .bak 恢复。
    FILE *src = fopen(READER_PRESETS_PATH, "rb");
    FILE *bak = fopen(READER_PRESETS_PATH ".bak", "wb");
    assert(src && bak);
    unsigned char buf[4096];
    size_t n = fread(buf, 1, sizeof(buf), src);
    assert(n > 0 && fwrite(buf, 1, n, bak) == n);
    fclose(src);
    fclose(bak);

    // 破坏主文件一个字节 -> 触发 CRC 校验失败并回退 .bak。
    buf[n - 1] ^= 0x5Au;
    FILE *corrupt = fopen(READER_PRESETS_PATH, "wb");
    assert(corrupt && fwrite(buf, 1, n, corrupt) == n);
    fclose(corrupt);

    reader_preset_store_t recovered;
    reader_preset_store_init(&recovered);
    assert(reader_preset_store_load(&recovered) == ESP_OK);
    assert(reader_preset_used_count(&recovered) == 2);
    assert(!strcmp(recovered.slots[3].name, "古籍竖排"));

    // 发布失败必须保留唯一有效备份。/ A failed publication must preserve the only verified backup.
    reader_preset_store_t edit_store = recovered;
    assert(reader_preset_clear_slot(&edit_store, 0));
    fail_publish = true;
    assert(reader_preset_store_save(&edit_store) != ESP_OK);
    assert(reader_preset_store_load(&recovered) == ESP_OK && reader_preset_used_count(&recovered) == 2);
    fail_publish = false;
    assert(reader_preset_store_save(&recovered) == ESP_OK);

    // 有效主文件轮换后发布失败同样可恢复。/ Also recover after rotating a verified primary.
    fail_publish = true;
    assert(reader_preset_store_save(&edit_store) != ESP_OK);
    assert(reader_preset_store_load(&recovered) == ESP_OK && reader_preset_used_count(&recovered) == 2);
    fail_publish = false;
    assert(reader_preset_store_save(&recovered) == ESP_OK);

    // 新版本主文件不得被旧版备份覆盖。/ An older backup must not overwrite a newer primary version.
    buf[n - 1] ^= 0x5Au;
    bak = fopen(READER_PRESETS_PATH ".bak", "wb");
    assert(bak && fwrite(buf, 1, n, bak) == n && fclose(bak) == 0);
    FILE *future = fopen(READER_PRESETS_PATH, "r+b");
    assert(future && fseek(future, 4, SEEK_SET) == 0 && fputc(0xff, future) != EOF);
    assert(fclose(future) == 0);
    assert(reader_preset_store_load(&recovered) == ESP_ERR_NOT_SUPPORTED);
    assert(reader_preset_store_save(&recovered) == ESP_ERR_NOT_SUPPORTED);

    // 7) 重命名与清空槽位 + UTF-8 截断安全。
    char long_utf8[100];
    for (int i = 0; i < 30; ++i) memcpy(long_utf8 + i * 3, "墨", 3);
    long_utf8[90] = 0;
    assert(reader_preset_set_name(&recovered, 3, long_utf8));
    assert(strlen(recovered.slots[3].name) < READER_PRESET_NAME_MAX);
    assert(strlen(recovered.slots[3].name) % 3 == 0);
    assert(reader_preset_set_name(&recovered, 3, "   "));
    assert(recovered.slots[3].name[0] == '\0');
    assert(reader_preset_clear_slot(&recovered, 0));
    assert(!recovered.slots[0].used && reader_preset_used_count(&recovered) == 1);

    // 8) UI 纯绘制与命中测试（空槽、已存槽、右侧···、长按、操作菜单、确认弹层、无卡态、重命名页）。
    uint8_t fb[16] = {0};
    test_ui_reset_draws();
    ui_reader_presets_draw_entry(fb, 388, false);
    assert(test_ui_draw_calls() > 0 && !strcmp(test_ui_text_box_value(), "预设"));
    test_ui_reset_draws();
    ui_reader_presets_draw_entry(fb, 388, true);
    assert(test_ui_draw_calls() > 0 && !strcmp(test_ui_text_box_value(), "预设"));

    ui_reader_presets_view_t view = {
        .store = &reloaded,
        .card_mounted = true,
        .active_slot = 0,
        .pressed_more_slot = -1,
        .modal = UI_PRESET_MODAL_NONE,
        .modal_slot = -1,
        .notice = "",
    };
    char def_name[32];
    ui_reader_presets_display_name(&reloaded.slots[0], 0, def_name, sizeof(def_name));
    assert(!strcmp(def_name, "预设 1"));
    test_ui_reset_draws();
    ui_reader_presets_draw_more_button(fb, 0, true, true);
    assert(test_ui_draw_calls() >= 3);
    test_ui_reset_draws();
    ui_reader_presets_draw(fb, &view);
    assert(test_ui_draw_calls() > 20);

    // 点击抽屉上方正文区 -> OUTSIDE。
    ui_preset_hit_t h = ui_reader_presets_hit_test(&view, 200, 100);
    assert(h.kind == UI_PRESET_HIT_OUTSIDE);

    // 点击返回按钮 -> BACK。
    h = ui_reader_presets_hit_test(&view, 50, UI_READER_PRESETS_SHEET_TOP + 50);
    assert(h.kind == UI_PRESET_HIT_BACK);

    // 点击已保存卡片 0 主体 -> CARD(0)；点击右侧 ··· -> CARD_MORE(0)。
    EpdRect c0 = ui_reader_presets_card_rect(0);
    EpdRect m0 = ui_reader_presets_more_rect(0);
    h = ui_reader_presets_hit_test(&view, (uint16_t)(c0.x + 150), (uint16_t)(c0.y + 60));
    assert(h.kind == UI_PRESET_HIT_CARD && h.slot == 0);
    h = ui_reader_presets_hit_test(&view, (uint16_t)(m0.x + 10), (uint16_t)(m0.y + 20));
    assert(h.kind == UI_PRESET_HIT_CARD_MORE && h.slot == 0);

    // 点击空槽位 1 任意位置（含右侧）均触发 CARD(1) 一键保存。
    EpdRect c1 = ui_reader_presets_card_rect(1);
    h = ui_reader_presets_hit_test(&view, (uint16_t)(c1.x + c1.width - 30), (uint16_t)(c1.y + 60));
    assert(h.kind == UI_PRESET_HIT_CARD && h.slot == 1);

    // 长按仅对已保存槽位生效。
    assert(ui_reader_presets_long_press_slot(&view, (uint16_t)(c0.x + 100), (uint16_t)(c0.y + 60)) == 0);
    assert(ui_reader_presets_long_press_slot(&view, (uint16_t)(c1.x + 100), (uint16_t)(c1.y + 60)) == -1);

    // 操作菜单与确认弹层绘制和命中。
    view.modal = UI_PRESET_MODAL_ACTIONS;
    view.modal_slot = 3;
    ui_reader_presets_draw(fb, &view);
    h = ui_reader_presets_hit_test(&view, 342, 660);
    assert(h.kind == UI_PRESET_HIT_MODAL_REPLACE && h.slot == 3);
    h = ui_reader_presets_hit_test(&view, 342, 746);
    assert(h.kind == UI_PRESET_HIT_MODAL_RENAME && h.slot == 3);
    h = ui_reader_presets_hit_test(&view, 342, 832);
    assert(h.kind == UI_PRESET_HIT_MODAL_DELETE && h.slot == 3);
    h = ui_reader_presets_hit_test(&view, 10, 420); // 点击遮罩取消
    assert(h.kind == UI_PRESET_HIT_MODAL_CANCEL);

    view.modal = UI_PRESET_MODAL_CONFIRM_DELETE;
    ui_reader_presets_draw(fb, &view);
    h = ui_reader_presets_hit_test(&view, 480, 845);
    assert(h.kind == UI_PRESET_HIT_MODAL_CONFIRM && h.slot == 3);
    h = ui_reader_presets_hit_test(&view, 180, 845);
    assert(h.kind == UI_PRESET_HIT_MODAL_CANCEL && h.slot == 3);

    // 无卡状态纯绘制且不响应卡片点击。
    view.card_mounted = false;
    view.modal = UI_PRESET_MODAL_NONE;
    ui_reader_presets_draw(fb, &view);
    h = ui_reader_presets_hit_test(&view, (uint16_t)(c0.x + 150), (uint16_t)(c0.y + 60));
    assert(h.kind == UI_PRESET_HIT_NONE);

    // 重命名页纯绘制。
    char draft[READER_PRESET_NAME_MAX] = "古籍竖排";
    ui_text_edit_t edit = {.text = draft, .capacity = sizeof(draft), .cursor = strlen(draft)};
    ui_reader_presets_rename_draw(fb, &reloaded.slots[3], 3, &edit, "");

    test_apply_presets();
    puts("reader_presets_host_test: PASS");
    return 0;
}
'''


PRESETS_IO_C = r'''
#include <stdio.h>
FILE *preset_test_fopen(const char *, const char *);
int preset_test_rename(const char *, const char *);
#define fopen preset_test_fopen
#define rename preset_test_rename
#include "main/settings/reader_presets.c"
#include <assert.h>
void test_legacy_guide_slot(void) {
    // v1 的名称紧接定长头，读取时不得当成新参数。/ V1 names follow the fixed header, not the new levels.
    enum { old_bytes = 41 };
    _Static_assert(offsetof(preset_disk_slot_t, guide) == old_bytes, "v1 wire size");
    uint8_t payload[old_bytes * READER_PRESET_SLOTS + 3] = {0};
    preset_disk_slot_t slot = {.used=1, .reading_line=2, .name_len=3};
    memcpy(payload, &slot, old_bytes);
    memcpy(payload + old_bytes, "old", 3);
    preset_file_header_t header = {READER_PRESETS_MAGIC,1,READER_PRESET_SLOTS,sizeof(payload),crc32_update(0,payload,sizeof(payload))};
    assert(ensure_parent_dir()==ESP_OK);
    FILE *f=fopen(READER_PRESETS_PATH,"wb");
    assert(f && fwrite(&header,sizeof(header),1,f)==1 && fwrite(payload,sizeof(payload),1,f)==1 && !fclose(f));
    reader_preset_store_t legacy;
    reader_preset_store_init(&legacy);
    const book_guide_t defaults=BOOK_GUIDE_DEFAULT;
    assert(reader_preset_store_load(&legacy)==ESP_OK && !strcmp(legacy.slots[0].name,"old"));
    assert(!memcmp(legacy.slots[0].guide.level,defaults.level,BOOK_GUIDE_FIELDS));
    assert(!remove(READER_PRESETS_PATH));
}
'''

APP_STUB_C = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "settings.h"
#include "reader_presets.h"
#include "main/apps/reader_presets_panel.h"
#include "board_sd.h"
#include "ui_keyboard.h"
#include "ui_locale.h"
#include "ttf_font.h"

// 只替换硬件、字体、排版引擎边界。/ Replace only hardware, font and layout-engine boundaries.
enum { SHELF, READING, READER_PANEL_NONE, READER_PANEL_TYPOGRAPHY_PRESETS, BOOK_KIND_EPUB };
static struct {
    struct { size_t chapter, page; } position;
    struct { char chapter_title[48]; } book;
    bool sliced;
} s_reader_session;
static size_t s_selected_toc, s_jump_page, s_jump_offset;
FONT_LAYOUT_DECLARATIONS
static reader_font_layout_t s_font_layout;
static const char *s_text = "body";
static char s_message[96];
static char actual_font[TTF_FONT_PATH_MAX] = TTF_FONT_BUILTIN;
static int s_view = READING, s_reader_panel = READER_PANEL_TYPOGRAPHY_PRESETS;
static bool s_book_fonts_applied, s_fonts_reload_pending, source_fonts;
static bool s_reader_chrome_fp_valid, s_reader_footer_pending, s_reader_image_refresh_pending;
static bool s_reader_footer_strong, s_water_turn_pending, s_reader_turn_pending;
static bool s_reader_text_frame, s_reader_stable_frame;
static bool is_night, is_epub, fail_commit, uncertain_commit, refuse_bg;
static unsigned failures, reflows, reloads, commits, saves, backgrounds_prepared, test_language;
static uint8_t saved_px;
const char *test_translate(const char *literal, unsigned language);
#undef ui_tr
#define ui_tr(literal) test_translate((literal), test_language)

static void copy_text(char *out, size_t cap, const char *in) { snprintf(out, cap, "%s", in); }
static bool card_mounted = true, keyboard_composing;
static ui_text_edit_t *keyboard_edit;
esp_err_t board_sd_get_info(board_sd_info_t *sd) {
    *sd = (board_sd_info_t){.present=card_mounted, .mounted=card_mounted};
    return ESP_OK;
}
bool usb_storage_active(void) { return false; }
void ui_keyboard_begin(ui_text_edit_t *edit, bool ascii) { assert(!ascii); keyboard_edit = edit; }
void ui_keyboard_end(void) { keyboard_edit = NULL; keyboard_composing = false; }
bool ui_keyboard_pending(void) { return keyboard_composing; }
ui_keyboard_result_t ui_keyboard_tap(int x, int y, int top, int64_t now_ms) {
    (void)x; (void)y; (void)top; (void)now_ms; return UI_KEYBOARD_NONE;
}
bool ui_text_input_tap(ui_text_edit_t *e, EpdRect r, int px, bool masked, const char *suffix, int x, int y) {
    (void)e; (void)r; (void)px; (void)masked; (void)suffix; (void)x; (void)y; return false;
}
bool ttf_font_path_is_builtin(const char *p) { return !p || !*p || !strcmp(p, TTF_FONT_BUILTIN); }
bool ttf_font_ready(void) { return true; }
const char *ttf_font_path(void) { return actual_font; }
esp_err_t ttf_font_open(const char *p) { copy_text(actual_font, sizeof(actual_font), p); return ESP_OK; }
uint64_t ttf_font_layout_key(void) { return 10; }
static bool reader_night_active(void) { return is_night; }
static int book_kind(void) { return is_epub ? BOOK_KIND_EPUB : 0; }
bool app_settings_book_background_path_valid(const char *path) { return *path != 0; }
bool ui_reader_background_prepare(const char *path) { assert(*path); ++backgrounds_prepared; return !refuse_bg; }
void ui_reader_background_release(void) {}
static void book_set_embedded_fonts(bool enabled) { source_fonts=enabled; }
static void dictionary_cancel(void) {}
static void reader_reflow_begin(void) {}
static void lock_draw(void) {}
static void unlock_draw(void) {}
static void invalidate_prep(void) {}
static void prepare_inline_image(void) {}
static void release_page_images(void) {}
static void reader_excerpt_reposition(void) {}
static void free_book(void) { s_text = NULL; }
static size_t book_layout_page_start_offset(size_t page) { return page == 2 ? 100 : 125; }
static size_t book_layout_page_for_offset(size_t anchor) { assert(anchor == 145); return 4; }
static bool try_build(void) { if (!failures) return true; --failures; return false; }
static bool reader_reflow_build(size_t offset,size_t *page) {
    ++reflows;
    if (!try_build()) return false;
    if (page) *page=book_layout_page_for_offset(offset);
    return true;
}
static bool load_chapter_at_impl(app_ctx_t *ctx, size_t chapter, size_t offset, bool last,
                                 const char *anchor, size_t source_offset, bool keep_session) {
    (void)ctx;
    assert(chapter == 3 && offset == 145 && !last && !anchor && source_offset == SIZE_MAX && keep_session);
    ++reloads;
    if (!try_build()) return false;
    s_selected_toc = SIZE_MAX;
    s_reader_session.position.page = 4;
    strcpy(s_reader_session.book.chapter_title, "generic heading");
    s_jump_offset = SIZE_MAX;
    return true;
}
static bool load_chapter(app_ctx_t *ctx, size_t chapter, size_t offset, bool last) {
    return load_chapter_at_impl(ctx,chapter,offset,last,NULL,SIZE_MAX,true);
}
static void reader_preset_preview_layout(const reader_preset_t *p) {
    reader_preset_preview_settings(p);
    s_book_fonts_applied = source_fonts = p->book_fonts != 0;
}
static size_t reader_page_offset(size_t page);
static void save_progress(void) {
    assert(reader_page_offset(s_reader_session.position.page) == 145);
    saved_px = app_settings_book_px();
    ++saves;
}
static reader_preset_commit_result_t observe_commit(const reader_preset_t *target, bool night) {
    assert(s_jump_page == 4 && s_jump_offset == 145 && night == is_night);
    ++commits;
    if (uncertain_commit) { failures=1; return READER_PRESET_COMMIT_UNCERTAIN; }
    return fail_commit ? READER_PRESET_COMMIT_FAILED : reader_preset_commit_settings(target, night);
}
#define reader_preset_commit_settings observe_commit
'''

APP_TEST_C = r'''
void test_card_retry(bool expect_loaded) {
    reader_presets_refresh_from_card();
    const ui_reader_presets_view_t view = reader_presets_build_view();
    assert(view.card_mounted && (view.store != NULL) == expect_loaded);
    if (view.store) {
        assert(reader_preset_used_count(view.store) == 2);
        return;
    }
    assert(ui_reader_presets_hit_test(&view, 340, 860).kind == UI_PRESET_HIT_RETRY);
    assert(ui_reader_presets_hit_test(&view, 150, 500).kind == UI_PRESET_HIT_NONE);
}

extern void test_presets_fail_publish(bool fail);

void test_presets_panel(void) {
    const reader_preset_store_t original = s_presets_store;
    const EpdRect card = ui_reader_presets_card_rect(0), more = ui_reader_presets_more_rect(0);
    ui_gesture_event_t ev = {.type=UI_GESTURE_PRESS, .x0=more.x + 7, .y0=more.y + 10};
    reader_presets_input_t input = reader_presets_gesture(&ev);
    assert(input.event == READER_PRESET_PANEL_FEEDBACK && input.slot == 0 && input.pressed);
    uint8_t fb[16] = {0};
    assert(reader_presets_paint_feedback(fb, input.slot, true).width == more.width);
    assert(reader_presets_take_refresh() == READER_PRESET_PANEL_FEEDBACK);
    ev.type = UI_GESTURE_MOVE;
    assert(reader_presets_gesture(&ev).event == READER_PRESET_PANEL_IDLE);
    ev.type = UI_GESTURE_CANCEL;
    input = reader_presets_gesture(&ev);
    assert(input.event == READER_PRESET_PANEL_FEEDBACK && input.slot == 0 && !input.pressed);
    assert(reader_presets_build_view().pressed_more_slot == -1);
    ev = (ui_gesture_event_t){.type=UI_GESTURE_LONG_PRESS, .x0=card.x + 100, .y0=card.y + 60};
    assert(reader_presets_gesture(&ev).event == READER_PRESET_PANEL_PARTIAL);
    assert(reader_presets_tap(342, 832) == READER_PRESET_PANEL_PARTIAL);
    assert(reader_presets_build_view().modal == UI_PRESET_MODAL_CONFIRM_DELETE);
    assert(reader_presets_back() && reader_presets_build_view().modal == UI_PRESET_MODAL_ACTIONS);
    assert(reader_presets_back() && reader_presets_build_view().modal == UI_PRESET_MODAL_NONE);
    assert(!reader_presets_back());
    assert(reader_presets_tap(card.x + 150, card.y + 60) == READER_PRESET_PANEL_IDLE);
    assert(reader_presets_take_apply() == 0 && reader_presets_take_apply() == -1);
    assert(reader_presets_tap(more.x + 7, more.y + 10) == READER_PRESET_PANEL_PARTIAL);
    assert(reader_presets_tap(342, 746) == READER_PRESET_PANEL_ENTER_EDITOR);
    reader_presets_rename_begin_keyboard();
    assert(keyboard_edit);
    strcpy(keyboard_edit->text, "新样式");
    keyboard_composing = true;
    assert(reader_presets_rename_tap(560, 60, 0) == READER_PRESET_PANEL_RENAME_REDRAW && keyboard_edit);
    keyboard_composing = false;
    test_presets_fail_publish(true);
    assert(reader_presets_rename_tap(560, 60, 0) == READER_PRESET_PANEL_RENAME_REDRAW && keyboard_edit);
    reader_preset_t candidate;
    assert(reader_presets_get(0, &candidate) && !strcmp(candidate.name, original.slots[0].name));
    test_presets_fail_publish(false);
    assert(reader_presets_rename_tap(560, 60, 0) == READER_PRESET_PANEL_RENAME_SAVED && !keyboard_edit);
    assert(reader_presets_get(0, &candidate) && !strcmp(candidate.name, "新样式"));
    assert(reader_preset_store_save(&original) == ESP_OK);
    card_mounted = false;
    reader_presets_refresh_from_card();
    assert(!reader_presets_build_view().store && !reader_presets_get(0, &candidate));
    card_mounted = true;
    reader_presets_refresh_from_card();
    assert(reader_presets_get(0, &candidate) && !strcmp(candidate.name, original.slots[0].name));
}

static void reset_app(const reader_preset_t *previous, bool epub) {
    reader_preset_preview_layout(previous);
    s_reader_session.sliced = s_fonts_reload_pending = false;
    s_reader_session.position.chapter = 3;
    s_reader_session.position.page = s_jump_page = 2;
    s_jump_offset = 145;
    s_selected_toc = 11;
    strcpy(s_reader_session.book.chapter_title, "nested heading");
    is_epub = epub;
    s_text = "body";
    s_view = READING;
    s_reader_panel = READER_PANEL_TYPOGRAPHY_PRESETS;
    is_night = fail_commit = uncertain_commit = refuse_bg = false;
    failures = reflows = reloads = commits = saves = backgrounds_prepared = 0;
}

void test_apply_presets(void) {
    assert(s_presets_loaded);
    app_ctx_t ctx = { .leaf = 1 };
    reader_preset_t previous;
    reader_preset_capture_current(&previous, NULL);
    previous.font_path[0] = 0;
    previous.margin_left = 29;
    previous.book_fonts = true;
    previous.antialias = APP_BOOK_AA_STANDARD;
    previous.hide_images = false;
    strcpy(previous.background_path, APP_BOOK_BACKGROUND_BUILTIN_GRID);
    reader_preset_t target = previous;
    target.book_px = 60;
    target.book_fonts = false;
    target.antialias = APP_BOOK_AA_WEAK;
    target.hide_images = true;
    target.background_path[0] = 0;
    s_presets_store.slots[0] = target;

    // TXT 试排失败只保留旧书位和设置。/ TXT failure checkpoints only the old position and keeps settings.
    reset_app(&previous, false);
    failures = 1;
    test_language = 2;
    assert(apply_reader_preset_now(&ctx, 0) == APP_REDRAW_PAGE);
    assert(!strcmp(s_preset_notice, "Layout failed, please try again"));
    assert(reflows == 2 && commits == 0 && saves == 1 && saved_px == previous.book_px);
    assert(s_jump_offset == 145 && reader_preset_matches_current(&previous));

    // EPUB 首次重读失败，恢复旧章与目录选择。/ Restore the old chapter and TOC after failed EPUB reload.
    reset_app(&previous, true);
    failures = 1;
    assert(apply_reader_preset_now(&ctx, 0) == APP_REDRAW_PAGE);
    assert(reloads == 1 && reflows == 1 && commits == 0 && saves == 1 && saved_px == previous.book_px);
    assert(s_selected_toc == 11 && reader_preset_matches_current(&previous));

    // NVS 失败后重建旧版，提交成功才保存精确字节位置。/ Rebuild on NVS failure; only success saves the exact offset.
    reset_app(&previous, true);
    fail_commit = true;
    test_language = 1;
    assert(apply_reader_preset_now(&ctx, 0) == APP_REDRAW_PAGE);
    assert(!strcmp(s_preset_notice, "儲存失敗，請重試"));
    assert(reloads == 2 && commits == 1 && saves == 1 && saved_px == previous.book_px && s_jump_offset == 145);
    assert(reader_preset_matches_current(&previous));
    reset_app(&previous, true);
    assert(apply_reader_preset_now(&ctx, 0) == APP_REDRAW_PAGE);
    assert(reloads == 1 && commits == 1 && saves == 2 && s_jump_offset == 145);
    assert(s_selected_toc == 11 && !strcmp(s_reader_session.book.chapter_title, "nested heading"));
    assert(reader_preset_matches_current(&target) && backgrounds_prepared == 0);

    // 后续切片的字体预设与回滚均用片内定位。/ A later slice uses its local anchor for both font-preset trial and rollback.
    reset_app(&previous, true);
    s_reader_session.sliced = true;
    fail_commit = true;
    assert(apply_reader_preset_now(&ctx, 0) == APP_REDRAW_PAGE);
    assert(reloads == 0 && reflows == 2 && commits == 1 && saves == 1 && s_jump_offset == 145 && source_fonts);
    reset_app(&previous, true);
    s_reader_session.sliced = true;
    assert(apply_reader_preset_now(&ctx, 0) == APP_REDRAW_PAGE);
    assert(reloads == 0 && reflows == 1 && commits == 1 && saves == 2 && s_jump_offset == 145 && !source_fonts);

    // 延迟开关失败不带走书位，也不谎报已应用。/ Refusing a deferred toggle preserves the reading location and the applied face state.
    reset_app(&previous, true);
    s_reader_session.sliced = true;
    failures = 1;
    s_fonts_reload_pending = true;
    app_settings_set_book_fonts(false);
    reader_apply_book_fonts(&ctx);
    assert(!s_fonts_reload_pending && source_fonts && s_book_fonts_applied && app_settings_book_fonts());
    assert(reloads == 0 && reflows == 1 && s_reader_session.position.page == 2 && s_jump_offset == 145);
    s_fonts_reload_pending = true;
    reader_apply_book_fonts(&ctx);
    assert(!s_fonts_reload_pending && reflows == 1);
    s_fonts_reload_pending = true;
    app_settings_set_book_fonts(false);
    reader_apply_book_fonts(&ctx);
    assert(!s_fonts_reload_pending && !source_fonts && !s_book_fonts_applied && !app_settings_book_fonts());
    assert(reloads == 0 && reflows == 2 && s_reader_session.position.page == 4 && s_jump_offset == 145);

    // 缺失的外部字体只回退应用值。/ A missing external font changes only the applied value.
    strcpy(s_presets_store.slots[0].font_path, "/not-present/preset-face.ttf");
    reset_app(&previous, false);
    assert(apply_reader_preset_now(&ctx, 0) == APP_REDRAW_PAGE && commits == 1 && saves == 2);
    assert(!app_settings_font_path()[0] && !strcmp(actual_font, TTF_FONT_BUILTIN));
    assert(!strcmp(s_presets_store.slots[0].font_path, "/not-present/preset-face.ttf"));
    s_presets_store.slots[0] = target;

    // 背景预备失败仅回退应用值，不改卡上槽位。/ Background preparation failure only drops the applied value.
    strcpy(s_presets_store.slots[0].background_path, APP_BOOK_BACKGROUND_BUILTIN_GRID);
    reset_app(&previous, false);
    refuse_bg = true;
    assert(apply_reader_preset_now(&ctx, 0) == APP_REDRAW_PAGE && commits == 1 && saves == 2);
    assert(backgrounds_prepared == 1 && !app_settings_book_background_path()[0]);
    assert(!strcmp(s_presets_store.slots[0].background_path, APP_BOOK_BACKGROUND_BUILTIN_GRID));
    s_presets_store.slots[0] = target;

    // 夜间只应用不受锁定的字段。/ Night mode applies only unlocked fields.
    reset_app(&previous, false);
    is_night = true;
    s_presets_store.slots[0].guide.level[BOOK_GUIDE_INK]=(previous.guide.level[BOOK_GUIDE_INK]+1)%5;
    assert(apply_reader_preset_now(&ctx, 0) == APP_REDRAW_PAGE);
    assert(app_settings_book_px() == 60 && commits == 1 && saves == 2);
    assert(app_settings_book_antialias() == previous.antialias && !app_settings_reader_hide_images());
    assert(app_settings_guide_levels().level[BOOK_GUIDE_INK]==previous.guide.level[BOOK_GUIDE_INK]);
    assert(!strcmp(app_settings_book_background_path(), previous.background_path) && backgrounds_prepared == 0);
    assert(s_presets_store.slots[0].hide_images && !s_presets_store.slots[0].background_path[0]);

    // 保存状态不确定且旧章不能恢复时退出，不提交候选页的进度。
    // If saving is uncertain and chapter restoration fails, close without checkpointing the candidate.
    reset_app(&previous, true);
    uncertain_commit = true;
    assert(apply_reader_preset_now(&ctx, 0) == APP_REDRAW_PAGE);
    assert(s_view == SHELF && !s_text && ctx.leaf == 0 && commits == 1 && reloads == 2 && saves == 1);
    assert(reader_preset_matches_current(&previous));

    // 新旧两次排版皆失败时回书架，不留损坏页表。/ If both layouts fail, leave the reader rather than a broken table.
    reset_app(&previous, false);
    failures = 2;
    assert(apply_reader_preset_now(&ctx, 0) == APP_REDRAW_PAGE);
    assert(s_view == SHELF && !s_text && ctx.leaf == 0 && commits == 0 && saves == 1 && saved_px == previous.book_px);
    assert(reader_preset_matches_current(&previous));
}
'''


def app_fixture():
    book = ROOT / "main/apps/app_book.c"
    names = ("reader_page_offset", "reader_preset_rebuild", "reader_preset_finish_layout",
             "reader_preset_has_body", "apply_reader_preset_now", "reader_apply_book_fonts")
    return "\n".join((APP_STUB_C.replace("FONT_LAYOUT_DECLARATIONS", layout_declaration(existing_path_cap=True)),
                      function("reader_font_layout_capture", FONT_REFLOW), '#include "main/apps/reader_presets_panel.c"',
                      '#include "main/apps/reader_preset_apply.c"',
                      '#define ESP_PLATFORM 1', *(function(name, book) for name in names), '#undef ESP_PLATFORM', APP_TEST_C))


def main():
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        (work / "esp_err.h").write_text(STUBS)
        (work / "settings_stub.c").write_text(settings_fixture())
        (work / "app_fixture.c").write_text(app_fixture())
        (work / "presets_io.c").write_text(PRESETS_IO_C)
        (work / "ui_stub.c").write_text(UI_STUB_C)
        (work / "test.c").write_text(TEST_MAIN)

        sd_parent = work / ".readpico"
        sd_file = sd_parent / "reader-presets.bin"

        cmd = [
            CC,
            "-std=gnu11",
            "-Wall",
            "-Wextra",
            "-Werror",
            "-fsanitize=address,undefined",
            f'-DREADER_PRESETS_PARENT="{sd_parent.as_posix()}"',
            f'-DREADER_PRESETS_PATH="{sd_file.as_posix()}"',
            "-I", str(work),
            "-I", str(ROOT / "main/settings"),
            "-I", str(ROOT / "main"),
            "-I", str(ROOT / "main/services"),
            "-I", str(ROOT / "components/board_support/include"),
            "-I", str(ROOT),
            "-I", str(ROOT / "main/ui"),
            "-I", str(ROOT / "main/app"),
            "-I", str(ROOT / "main/font"),
            "-I", str(ROOT / "main/assets"),
            "-I", str(ROOT / "tools/ui_gesture_stubs"),
            str(work / "test.c"),
            str(work / "settings_stub.c"),
            str(work / "ui_stub.c"),
            str(work / "presets_io.c"),
            str(work / "app_fixture.c"),
            str(ROOT / "main/ui/ui_reader_presets.c"),
            str(ROOT / "main/ui/ui_text_edit.c"),
            "-o", str(work / "test"),
        ]
        subprocess.run(cmd, check=True)
        subprocess.run([str(work / "test")], check=True)


if __name__ == "__main__":
    main()
