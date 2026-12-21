/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：内置首页组件库、天气选城与主题背景页，复用共用键盘；不直接访问外部供应商。貉在 Where 起主题背景页改为从 /sdcard/pictures/ 选择本地图片，原在线主题系列与同步目录入口已移除（源码保留）。
 * English: Built-in Home component library, weather city picker and header theme page using the shared keyboard, never external providers directly. Since Where, the theme page picks local images from /sdcard/pictures/; online theme catalog and sync entries are removed (source retained).
 *
 * 冻结：render() 必须纯绘制，绝不在绘制中访问 TF 卡、网络或动态分配；主题目录/包视图快照仅在 enter/gesture/tick/back 中刷新。
 * 用户2026-12-14修订：首页组件主页、主题背景总览与主题系列详情均采用左右滑动翻页（取消上下滚动）：主页分为「区域布局」「外观与样式」双标签页并循环切换，主题列表与画廊/24节气固定顶部预览或控制卡、下半区左右翻页；正文字号跟随系统字号并上限钳位至 130%；主题联网期间启用 bulk I/O 扫描余量，离页或完成后恢复。
 * Frozen: render() must stay pure painting with zero TF, network or heap allocation; theme catalog/pack snapshots refresh only in enter/gesture/tick/back.
 * User revision 2026-12-14: Home Components, Theme Overview and Theme Pack Detail all use horizontal pagination instead of vertical scrolling: Home splits into cyclic Layout/Appearance tabs, while Theme Overview and Pack Detail keep fixed preview/control headers with horizontally paged grids/lists; typography follows system font scale clamped to 130%; theme network jobs enable bulk-IO scan margin and restore it on exit or completion.
 */
#include "../ui/ui_locale.h"
#include "app.h"
#include "app_components_mode.h"
#include "ui_weather.h"
#include "ui_header_bg.h"
#include "ui_keyboard.h"
#include "ui_nav.h"
#include "ui_menu.h"
#include "ui_gesture.h"
#include "ui_kit.h"
#include "display.h"
#include "display_refresh.h"
#include "settings.h"
#include "weather_service.h"
#include "weather_bg_service.h"
#include "theme_bg_service.h"
#include "home_components.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef ESP_PLATFORM
#include "esp_attr.h"
#else
#ifndef EXT_RAM_BSS_ATTR
#define EXT_RAM_BSS_ATTR
#endif
#endif

extern const app_desc_t app_components;

typedef enum {
    COMP_PAGE_HOME = 0,       ///< 首页组件版式与外观 / Home components layout & appearance
    COMP_PAGE_WEATHER,        ///< 天气设置 / Weather settings
    COMP_PAGE_CITY,           ///< 所在城市选择 / City search & picker
    COMP_PAGE_THEME_LIST,     ///< 主题背景总览（实时预览与多主题系列） / Theme overview (live preview & pack list)
    COMP_PAGE_THEME_PACK,     ///< 主题系列详情（节气 4×6 或通用画廊） / Theme pack detail (4x6 solar or gallery)
} comp_page_t;

typedef enum {
    COMP_HOME_TAB_LAYOUT = 0,     ///< 区域布局 / Region layout
    COMP_HOME_TAB_APPEARANCE = 1, ///< 外观与样式 / Appearance & styles
    COMP_HOME_TAB_COUNT = 2,
} comp_home_tab_t;

enum {
    COMP_VIEW_TOP = 152,
    COMP_VIEW_BOTTOM = UI_NAV_TOP,
    COMP_SEG_X = 36,
    COMP_SEG_Y = 152,
    COMP_SEG_W = 612,
    COMP_SEG_H = 60,
    COMP_DOT_Y = 1084,
    COMP_THEME_LIST_PER_PAGE = 3,
    COMP_THEME_SOLAR_PER_PAGE = 12,
    COMP_THEME_GALLERY_PER_PAGE = 6,
    COMP_CUSTOM_PER_PAGE = 6,
    COMP_FONT_SCALE_MIN = 100,
    COMP_FONT_SCALE_MAX = 130,
};

static comp_page_t s_page;
static comp_home_tab_t s_home_tab;
static unsigned s_theme_list_page;
static unsigned s_theme_pack_page;
static bool s_requested_city;
static unsigned s_requested_slot;
static unsigned s_editing_slot;
static bool s_theme_clear_confirm;
static theme_bg_mode_t s_theme_last_on_mode;
static char s_theme_pack_code[THEME_BG_CODE_MAX];
static bool s_bulk_io_active;
typedef enum {
    THEME_PENDING_NONE = 0,
    THEME_PENDING_CATALOG,
    THEME_PENDING_PACK,
    THEME_PENDING_ITEM,
} theme_pending_job_t;
static theme_pending_job_t s_pending_job;
static char s_pending_pack[THEME_BG_CODE_MAX];
static char s_pending_item[THEME_BG_CODE_MAX];
static uint32_t s_theme_bg_rev;
static uint32_t s_weather_bg_rev;
static bool s_weather_bg_pending_sync;
static bool s_weather_bg_clear_confirm;
static weather_bg_status_t s_weather_bg_status;
static bool s_tomorrow, s_detail, s_settle, s_keyboard_visible, s_keyboard_bound;
static char s_query[129], s_notice[97];
static ui_text_edit_t s_edit;
static EpdRect s_area;

// 主题快照常驻静态缓冲（真机置入 PSRAM），避免占任务栈并确保 render() 纯只读。
// Resident static theme snapshots (in PSRAM on device) to keep task stacks lean and render() purely read-only.
static EXT_RAM_BSS_ATTR theme_bg_catalog_view_t s_cat_view;
static EXT_RAM_BSS_ATTR theme_bg_pack_view_t s_pack_view;
static EXT_RAM_BSS_ATTR theme_bg_active_detail_t s_active_detail;
static theme_bg_status_t s_theme_status;

// 用户自定义本地图片列表快照（貉在 Where）。/ User-provided local image list snapshot (Where).
static theme_bg_custom_item_t s_custom_items[THEME_BG_CUSTOM_MAX_ITEMS];
static uint8_t s_custom_count;
static unsigned s_custom_page;

static const app_home_widget_t s_choices[] = {
    APP_HOME_WIDGET_READING,
    APP_HOME_WIDGET_MINI_LIBRARY,
    APP_HOME_WIDGET_WEATHER,
    APP_HOME_WIDGET_JOURNAL,
    APP_HOME_WIDGET_EMPTY,
};

/* ---- 跟随系统字号（上限 130%）与动态尺寸 / System-Scaled Typography (Capped at 130%) ---- */

static int comp_scale_pct(void) {
    int pct = (int)app_settings_system_font_size();
    if (pct < COMP_FONT_SCALE_MIN) pct = COMP_FONT_SCALE_MIN;
    if (pct > COMP_FONT_SCALE_MAX) pct = COMP_FONT_SCALE_MAX;
    return pct;
}

static int comp_scaled(int base) {
    return (base * comp_scale_pct() + 50) / 100;
}

static int comp_px(int base_px) {
    return ((base_px + 2) * comp_scale_pct() + 50) / 100;
}

static int comp_px_cap(int base_px, int max_px) {
    int px = comp_px(base_px);
    return px > max_px ? max_px : px;
}

static void sync_bulk_io(bool active) {
    if (s_bulk_io_active == active) return;
    s_bulk_io_active = active;
    display_set_bulk_io(active);
}

static bool theme_job_active(void) {
    return s_theme_status.busy || s_pending_job != THEME_PENDING_NONE;
}

/* ---- 通用绘制与几何原语 / Shared Painting & Geometry Helpers ---- */

static void text(uint8_t *fb, int x, int y, int px, const char *value, enum EpdFontFlags align) {
    ui_text_fixed_vc(fb, x, y, px, value, align, false);
}

static void fitted_align(uint8_t *fb, int x, int y, int px, const char *value, int width,
                         enum EpdFontFlags align, bool inverted) {
    char shown[193];
    snprintf(shown, sizeof(shown), "%s", ui_tr(value ? value : ""));
    while (*shown && ui_text_fixed_width_px(px, shown) > width) {
        size_t n = strlen(shown) - 1;
        while (n && ((unsigned char)shown[n] & 192u) == 128u) --n;
        shown[n] = 0;
    }
    ui_text_fixed_vc(fb, x, y, px, shown, align, inverted);
}

static void fitted(uint8_t *fb, int x, int y, int px, const char *value, int width) {
    fitted_align(fb, x, y, px, value, width, EPD_DRAW_ALIGN_LEFT, false);
}

static void draw_stroke_rect(uint8_t *fb, EpdRect rect, int radius, int thickness, uint8_t color) {
    for (int i = 0; i < thickness; ++i) {
        EpdRect r = ui_inset_rect(rect, i);
        if (r.width <= 2 || r.height <= 2) break;
        int rad = radius - i;
        if (rad < 1) rad = 1;
        ui_draw_round_rect_raw(fb, r, rad, color);
    }
}

static void fill_iso_triangle(uint8_t *fb, int cx, int top_y, int base_y, int half_base, uint8_t color) {
    if (base_y <= top_y || half_base <= 0) return;
    int h = base_y - top_y;
    for (int row = 0; row <= h; ++row) {
        int half = (half_base * row) / h;
        int w = half * 2 + 1;
        ui_fill_rect_fast((EpdRect){cx - half, top_y + row, w, 1}, color, fb);
    }
}

static void draw_toggle_pill(uint8_t *fb, EpdRect track, bool on) {
    int radius = track.height / 2;
    ui_fill_round_rect_raw(fb, track, radius, on ? UI_GRAY_BLACK : 0xb0);
    int knob_r = radius - 5;
    if (knob_r < 4) knob_r = 4;
    int kx = on ? (track.x + track.width - radius) : (track.x + radius);
    epd_fill_circle(kx, track.y + radius, knob_r, UI_GRAY_WHITE, fb);
}

static int measure_pill_w(int px, const char *label, int min_w) {
    const char *tr = ui_tr(label ? label : "");
    int w = ui_text_fixed_width_px(px, tr) + 22;
    return w < min_w ? min_w : w;
}

static void draw_pill_tag(uint8_t *fb, int x, int cy, int h, int px, const char *label, bool dark, int *out_w) {
    const char *tr = ui_tr(label ? label : "");
    int w = measure_pill_w(px, tr, 48);
    EpdRect r = {x, cy - h / 2, w, h};
    ui_fill_round_rect_raw(fb, r, h / 2, dark ? UI_GRAY_BLACK : 0xe0);
    ui_text_fixed_vc(fb, r.x + r.width / 2, cy, px, tr, EPD_DRAW_ALIGN_CENTER, dark);
    if (out_w) *out_w = w;
}

static EpdRect pager_prev_rect(void) { return (EpdRect){36, 1044, 112, 56}; }
static EpdRect pager_next_rect(void) { return (EpdRect){536, 1044, 112, 56}; }

static void draw_home_segmented_bar(uint8_t *fb, comp_home_tab_t active_tab) {
    static const char *const k_tabs[COMP_HOME_TAB_COUNT] = {"区域布局", "外观与样式"};
    const EpdRect track = {COMP_SEG_X, COMP_SEG_Y, COMP_SEG_W, COMP_SEG_H};
    ui_fill_round_rect_raw(fb, track, 20, 0xCC);
    ui_draw_round_rect_raw(fb, track, 20, 0x90);
    int px = comp_px_cap(23, 29);
    for (int i = 0; i < COMP_HOME_TAB_COUNT; ++i) {
        int fit = ui_text_fit_px(px, 276, 42, k_tabs[i]);
        if (fit > 0 && fit < px) px = fit;
    }
    for (int i = 0; i < COMP_HOME_TAB_COUNT; ++i) {
        const EpdRect seg = {COMP_SEG_X + 5 + i * 302, COMP_SEG_Y + 5, 300, COMP_SEG_H - 10};
        const bool active = (int)active_tab == i;
        if (active) {
            ui_fill_round_rect_raw(fb, seg, 15, UI_GRAY_WHITE);
            ui_draw_round_rect_raw(fb, seg, 15, 0x20);
            ui_draw_round_rect_raw(fb, ui_inset_rect(seg, 1), 14, 0x40);
            ui_text_title_bold_vc(fb, seg.x + seg.width / 2, seg.y + seg.height / 2, px, k_tabs[i],
                                  NULL, EPD_DRAW_ALIGN_CENTER);
        } else {
            ui_text_title_ink_vc(fb, seg.x + seg.width / 2, seg.y + seg.height / 2, px, k_tabs[i],
                                 NULL, EPD_DRAW_ALIGN_CENTER, 0, 0x0C);
        }
    }
}

static void draw_home_page_dots(uint8_t *fb, comp_home_tab_t active_tab) {
    const int active_w = 34, dot_w = 10, gap = 12, h = 10;
    const int total_w = active_w + (COMP_HOME_TAB_COUNT - 1) * dot_w + (COMP_HOME_TAB_COUNT - 1) * gap;
    int x = (684 - total_w) / 2;
    for (int i = 0; i < COMP_HOME_TAB_COUNT; ++i) {
        const int w = (int)active_tab == i ? active_w : dot_w;
        ui_fill_round_rect_raw(fb, (EpdRect){x, COMP_DOT_Y, w, h}, h / 2,
                               (int)active_tab == i ? UI_GRAY_BLACK : 0xB0);
        x += w + gap;
    }
}

static void draw_pager_bar(uint8_t *fb, unsigned page, unsigned total_pages, const char *prefix) {
    if (total_pages <= 1u) return;
    EpdRect prev = pager_prev_rect();
    EpdRect next = pager_next_rect();
    bool has_prev = page > 0u;
    bool has_next = page + 1u < total_pages;
    int cy = prev.y + prev.height / 2;
    draw_stroke_rect(fb, prev, 14, has_prev ? 2 : 1, has_prev ? 0x40 : 0xc0);
    ui_draw_icon(fb, prev.x + prev.width / 2, cy, 24, UI_ICON_CHEVRON_LEFT, has_prev ? UI_GRAY_BLACK : 0xb0);
    draw_stroke_rect(fb, next, 14, has_next ? 2 : 1, has_next ? 0x40 : 0xc0);
    ui_draw_icon(fb, next.x + next.width / 2, cy, 24, UI_ICON_CHEVRON_RIGHT, has_next ? UI_GRAY_BLACK : 0xb0);
    char label[64];
    if (prefix && prefix[0]) {
        snprintf(label, sizeof(label), "%s · %u / %u", ui_tr(prefix), page + 1u, total_pages);
    } else {
        snprintf(label, sizeof(label), "%u / %u", page + 1u, total_pages);
    }
    fitted_align(fb, 342, cy, comp_px_cap(21, 27), label, 360, EPD_DRAW_ALIGN_CENTER, false);
}

static void draw_landscape_icon(uint8_t *fb, int cx, int cy) {
    EpdRect frame = {cx - 15, cy - 12, 30, 24};
    draw_stroke_rect(fb, frame, 5, 2, UI_GRAY_BLACK);
    epd_fill_circle(cx + 5, cy - 4, 2, UI_GRAY_BLACK, fb);
    fill_iso_triangle(fb, cx - 3, cy - 1, cy + 8, 8, UI_GRAY_BLACK);
    fill_iso_triangle(fb, cx + 6, cy + 2, cy + 8, 5, 0x60);
}

static void __attribute__((unused)) draw_pack_emblem(uint8_t *fb, EpdRect box, const theme_bg_pack_summary_t *pack, unsigned index) {
    ui_fill_round_rect_raw(fb, box, 12, 0xe0);
    draw_stroke_rect(fb, box, 12, 1, 0xb0);
    int base_y = box.y + box.height - 20;
    int cx = box.x + box.width / 2;
    if (pack->rotation == THEME_BG_ROTATION_SOLAR_TERM) {
        epd_fill_circle(box.x + box.width - 30, box.y + 30, 11, 0x80, fb);
        fill_iso_triangle(fb, cx - 16, box.y + 44, base_y, 34, 0x50);
        fill_iso_triangle(fb, cx + 18, box.y + 54, base_y, 28, 0x80);
        ui_fill_rect_fast((EpdRect){box.x + 14, base_y + 4, box.width - 28, 2}, 0x90, fb);
        return;
    }
    bool is_city = strstr(pack->code, "city") || strstr(pack->code, "arch") ||
                   strstr(pack->code, "urban") || (index % 2u == 1u);
    if (is_city) {
        static const int tw[] = {16, 22, 18, 16};
        static const int th[] = {46, 70, 54, 36};
        int cur_x = box.x + 20;
        for (unsigned i = 0; i < 4u; ++i) {
            int top = base_y - th[i];
            ui_fill_rect_fast((EpdRect){cur_x, top, tw[i], th[i]}, (i == 1u) ? 0x30 : 0x60, fb);
            for (int wy = top + 6; wy + 4 < base_y; wy += 9) {
                ui_fill_rect_fast((EpdRect){cur_x + 4, wy, tw[i] - 8, 3}, 0xe0, fb);
            }
            cur_x += tw[i] + 4;
        }
        ui_fill_rect_fast((EpdRect){box.x + 14, base_y, box.width - 28, 2}, 0x40, fb);
    } else {
        // 亭台楼阁剪影 / Stylized tiered pavilion & pagoda emblem for landmark/heritage packs.
        fill_iso_triangle(fb, cx, box.y + 24, box.y + 44, 24, 0x30);
        ui_fill_rect_fast((EpdRect){cx - 14, box.y + 44, 28, 14}, 0x60, fb);
        fill_iso_triangle(fb, cx, box.y + 50, box.y + 70, 32, 0x30);
        ui_fill_rect_fast((EpdRect){cx - 18, box.y + 70, 36, base_y - (box.y + 70)}, 0x50, fb);
        ui_fill_rect_fast((EpdRect){cx - 8, base_y - 16, 16, 16}, 0xd0, fb);
        ui_fill_rect_fast((EpdRect){box.x + 16, base_y, box.width - 32, 3}, 0x30, fb);
    }
}

static void draw_gallery_strip(uint8_t *fb, EpdRect strip, unsigned index, bool installed) {
    ui_fill_round_rect_raw(fb, strip, 10, 0xe0);
    if (!installed) {
        ui_draw_icon(fb, strip.x + strip.width / 2, strip.y + strip.height / 2, 24, UI_ICON_DOWNLOAD, 0x60);
        return;
    }
    int base = strip.y + strip.height - 6;
    int x = strip.x + 16;
    for (unsigned i = 0; i < 11u && x + 16 < strip.x + strip.width - 10; ++i) {
        unsigned seed = (index * 7u + i * 5u + 3u) % 7u;
        int h = 12 + (int)seed * 4;
        uint8_t tone = (seed & 1u) ? 0x60 : 0x90;
        ui_fill_rect_fast((EpdRect){x, base - h, 14, h}, tone, fb);
        x += 22;
    }
    ui_fill_rect_fast((EpdRect){strip.x + 12, base, strip.width - 24, 1}, 0x80, fb);
}

/* ---- 方案一双胶囊底栏 / Option-1 Dual-Capsule Bottom Navigation ---- */

static EpdRect nav_back_button(void) { return (EpdRect){36, 1130, 294, 62}; }
static EpdRect nav_home_button(void) { return (EpdRect){354, 1130, 294, 62}; }

static void system_nav(uint8_t *fb) {
    ui_fill_rect_fast((EpdRect){0, UI_NAV_TOP, 684, 1216 - UI_NAV_TOP}, UI_GRAY_WHITE, fb);
    ui_fill_rect_fast((EpdRect){36, UI_NAV_TOP, 612, 1}, 0xd0, fb);

    int nav_px = comp_px_cap(23, 30);
    int icon_px = nav_px >= 28 ? 24 : 22;

    EpdRect left = nav_back_button();
    draw_stroke_rect(fb, left, 31, 2, 0x70);
    const char *back_label = ui_tr("返回上一页");
    int bw = ui_text_fixed_width_px(nav_px, back_label);
    int b_total = icon_px + 8 + bw;
    int b_start = left.x + (left.width - b_total) / 2;
    int cy = left.y + left.height / 2;
    ui_draw_icon(fb, b_start + icon_px / 2, cy, icon_px, UI_ICON_CHEVRON_LEFT, UI_GRAY_BLACK);
    ui_text_fixed_vc(fb, b_start + icon_px + 8, cy, nav_px, back_label, EPD_DRAW_ALIGN_LEFT, false);

    EpdRect right = nav_home_button();
    ui_fill_round_rect_raw(fb, right, 31, 0xe0);
    draw_stroke_rect(fb, right, 31, 2, 0x30);
    const char *home_label = ui_tr("回到首页");
    int hw = ui_text_fixed_width_px(nav_px, home_label);
    int h_total = icon_px + 10 + hw;
    int h_start = right.x + (right.width - h_total) / 2;
    ui_draw_icon(fb, h_start + icon_px / 2, cy, icon_px, UI_ICON_HOUSE, UI_GRAY_BLACK);
    ui_text_fixed_vc(fb, h_start + icon_px + 10, cy, nav_px, home_label, EPD_DRAW_ALIGN_LEFT, false);
}

/* ---- 固定分页坐标（绘制与命中共用，适配 100%-130% 字号） / Paginated Layout Coordinates ---- */

static EpdRect home_seg_tab_rect(unsigned index) {
    return (EpdRect){COMP_SEG_X + 5 + (int)index * 302, COMP_SEG_Y + 5, 300, COMP_SEG_H - 10};
}

static EpdRect home_hero_rect(void) { return (EpdRect){36, 226, 612, 292}; }

static EpdRect mini_slot_rect(unsigned slot) {
    EpdRect hero = home_hero_rect();
    int phone_y = hero.y + 16;
    int phone_h = hero.height - 32;
    int top_y = phone_y + 34;
    int avail = phone_h - 34 - 24;
    int slot_h = (avail - 8) / 2;
    return slot == APP_HOME_SLOT_TOP
        ? (EpdRect){66, top_y, 168, slot_h}
        : (EpdRect){66, top_y + slot_h + 8, 168, slot_h};
}

static EpdRect slot_card_rect(unsigned slot) {
    EpdRect hero = home_hero_rect();
    return slot == APP_HOME_SLOT_TOP
        ? (EpdRect){262, hero.y + 16, 366, 94}
        : (EpdRect){262, hero.y + 16 + 94 + 12, 366, 94};
}

static EpdRect swap_slots_button(void) {
    EpdRect bot = slot_card_rect(APP_HOME_SLOT_BOTTOM);
    return (EpdRect){262, bot.y + bot.height + 12, 366, 48};
}

static int home_sec2_title_y(void) { return 548; }
static int home_widget_grid_top(void) { return 574; }

static EpdRect widget_card_rect(unsigned choice_index) {
    int top = home_widget_grid_top();
    const int h = 104;
    if (choice_index >= 4u) return (EpdRect){36, top + (h + 14) * 2, 612, 72};
    return (EpdRect){36 + (int)(choice_index % 2u) * 314, top + (int)(choice_index / 2u) * (h + 14), 298, h};
}

static int home_sec3_title_y(void) { return 244; }
static int home_group_top(void) { return 272; }
static int home_group_row_h(void) { return 108; }
static EpdRect theme_bg_row(void) { return (EpdRect){36, home_group_top(), 612, home_group_row_h()}; }
static EpdRect weather_settings_row(void) { return (EpdRect){36, home_group_top() + home_group_row_h(), 612, home_group_row_h()}; }
static EpdRect streak_toggle_row(void) { return (EpdRect){36, home_group_top() + home_group_row_h() * 2, 612, home_group_row_h()}; }
static EpdRect stats_style_row(void) { return (EpdRect){36, home_group_top() + home_group_row_h() * 3, 612, home_group_row_h()}; }
static EpdRect reading_style_row(void) { return (EpdRect){36, home_group_top() + home_group_row_h() * 4, 612, home_group_row_h()}; }

// 主题背景总览分页坐标 / Theme Overview paginated coordinates.
static EpdRect theme_master_toggle_rect(void) { return (EpdRect){440, 82, 208, 60}; }
static EpdRect theme_hero_rect(void) { return (EpdRect){36, 162, 612, 266}; }

static EpdRect theme_hero_manage_button(void) {
    EpdRect hero = theme_hero_rect();
    int bw = comp_scaled(126);
    if (bw > 152) bw = 152;
    int bh = 48;
    int meta_top = hero.y + 14 + 164;
    int meta_h = hero.height - (14 + 164);
    return (EpdRect){hero.x + hero.width - 18 - bw, meta_top + (meta_h - bh) / 2, bw, bh};
}

static int theme_list_sec_cy(void) { return 456; }

static __attribute__((unused)) EpdRect theme_sync_catalog_button(void) {
    int cy = theme_list_sec_cy();
    return (EpdRect){448, cy - 24, 200, 48};
}

// 本地图片列表（貉在 Where）：标题行 + 每行一张 + 刷新/清除按钮。
static EpdRect theme_custom_refresh_button(void) {
    int cy = theme_list_sec_cy();
    return (EpdRect){416, cy - 24, 108, 48};
}
static EpdRect theme_custom_clear_button(void) {
    int cy = theme_list_sec_cy();
    return (EpdRect){540, cy - 24, 108, 48};
}
static EpdRect theme_custom_row(unsigned slot_on_page) {
    return (EpdRect){36, 500 + (int)slot_on_page * 84, 612, 76};
}
static unsigned theme_custom_page_count(void) {
    return s_custom_count ? (s_custom_count + COMP_CUSTOM_PER_PAGE - 1u) / COMP_CUSTOM_PER_PAGE : 1u;
}
static void theme_custom_clamp_page(void) {
    unsigned pages = theme_custom_page_count();
    if (s_custom_page >= pages) s_custom_page = pages - 1u;
}

static __attribute__((unused)) const char *theme_list_notice_text(void) {
    if (s_notice[0]) return s_notice;
    if (s_theme_status.notice[0]) return s_theme_status.notice;
    return "";
}

static __attribute__((unused)) EpdRect theme_pack_card_rect(unsigned slot_on_page) {
    return (EpdRect){36, 514 + (int)slot_on_page * 172, 612, 158};
}

static unsigned theme_list_page_count(void) {
    return s_cat_view.count ? (s_cat_view.count + COMP_THEME_LIST_PER_PAGE - 1u) / COMP_THEME_LIST_PER_PAGE : 1u;
}

// 主题系列详情分页坐标 / Theme Pack Detail paginated coordinates.
static bool theme_pack_is_solar_grid(void) {
    return strcmp(s_pack_view.code, THEME_BG_DEFAULT_PACK) == 0 &&
           s_pack_view.item_count == THEME_BG_TERM_COUNT;
}

static unsigned theme_pack_page_count(void) {
    if (theme_pack_is_solar_grid()) return 2u;
    return s_pack_view.item_count
        ? (s_pack_view.item_count + COMP_THEME_GALLERY_PER_PAGE - 1u) / COMP_THEME_GALLERY_PER_PAGE
        : 1u;
}

static EpdRect theme_pack_back_rect(void) { return (EpdRect){20, 78, 430, 68}; }
static EpdRect theme_pack_ctrl_rect(void) { return (EpdRect){36, 160, 612, 198}; }

static EpdRect theme_pack_mode_tab(unsigned index) {
    EpdRect ctrl = theme_pack_ctrl_rect();
    return (EpdRect){58 + (int)index * 284, ctrl.y + 18, 284, 44};
}

static EpdRect theme_pack_sync_button(void) {
    EpdRect ctrl = theme_pack_ctrl_rect();
    return (EpdRect){54, ctrl.y + 80, 400, 54};
}

static EpdRect theme_pack_clear_button(void) {
    EpdRect sync = theme_pack_sync_button();
    return (EpdRect){468, sync.y, 162, sync.height};
}

static int theme_pack_grid_top(void) { return 374; }

static EpdRect theme_bg_term_cell(unsigned local_index) {
    int top = theme_pack_grid_top();
    return (EpdRect){36 + (int)(local_index % 4u) * 156, top + (int)(local_index / 4u) * 180, 144, 166};
}

static EpdRect theme_pack_gallery_cell(unsigned local_index) {
    int top = theme_pack_grid_top();
    return (EpdRect){36 + (int)(local_index % 2u) * 314, top + (int)(local_index / 2u) * 192, 298, 178};
}

static void clamp_pages(void) {
    unsigned list_pages = theme_list_page_count();
    if (s_theme_list_page >= list_pages) s_theme_list_page = list_pages - 1u;
    unsigned pack_pages = theme_pack_page_count();
    if (s_theme_pack_page >= pack_pages) s_theme_pack_page = pack_pages - 1u;
}

static EpdRect city_result_row(unsigned index) { return (EpdRect){36, 350 + (int)index * 84, 612, 84}; }
static EpdRect city_page_button(bool next) { return (EpdRect){next ? 576 : 36, 1036, 72, 64}; }

/* ---- 状态刷新与业务辅助 / State Sync & Model Helpers ---- */

static const char *widget_name(app_home_widget_t widget) {
    switch (widget) {
        case APP_HOME_WIDGET_READING: return "最近阅读";
        case APP_HOME_WIDGET_MINI_LIBRARY: return "迷你书库";
        case APP_HOME_WIDGET_WEATHER: return "天气";
        case APP_HOME_WIDGET_JOURNAL: return "阅读统计";
        default: return "留白";
    }
}

static const char *widget_desc(app_home_widget_t widget) {
    switch (widget) {
        case APP_HOME_WIDGET_READING: return "封面、进度与摘录";
        case APP_HOME_WIDGET_MINI_LIBRARY: return "快捷直达近期书籍";
        case APP_HOME_WIDGET_WEATHER: return "今日与明日天气预报";
        case APP_HOME_WIDGET_JOURNAL: return "多样式图表与单书统计";
        default: return "该区域保持纯白，不显示组件";
    }
}

static ui_icon_t widget_icon(app_home_widget_t widget) {
    switch (widget) {
        case APP_HOME_WIDGET_READING: return UI_ICON_BOOK_OPEN;
        case APP_HOME_WIDGET_MINI_LIBRARY: return UI_ICON_LIBRARY_BIG;
        case APP_HOME_WIDGET_WEATHER: return UI_ICON_SUN;
        case APP_HOME_WIDGET_JOURNAL: return UI_ICON_CHART_COLUMN;
        default: return UI_ICON_EYE_CLOSED;
    }
}

static void refresh_theme_views(void) {
    theme_bg_get_status(&s_theme_status);
    s_theme_bg_rev = s_theme_status.revision;
    sync_bulk_io(s_theme_status.busy);
    theme_bg_get_catalog(&s_cat_view);
    s_custom_count = theme_bg_custom_list(s_custom_items, THEME_BG_CUSTOM_MAX_ITEMS);
    theme_custom_clamp_page();
    (void)theme_bg_resolve_active_detail(&s_active_detail);
    theme_bg_mode_t mode = theme_bg_mode();
    if (mode != THEME_BG_MODE_OFF) s_theme_last_on_mode = mode;

    if (s_page == COMP_PAGE_THEME_PACK) {
        if (!s_theme_pack_code[0] || !theme_bg_get_pack_view(s_theme_pack_code, &s_pack_view)) {
            snprintf(s_theme_pack_code, sizeof(s_theme_pack_code), "%s", theme_bg_active_pack_code());
            (void)theme_bg_get_pack_view(s_theme_pack_code, &s_pack_view);
        }
    }
    clamp_pages();
}

static __attribute__((unused)) void open_theme_pack(const char *pack_code) {
    snprintf(s_theme_pack_code, sizeof(s_theme_pack_code), "%s",
             (pack_code && pack_code[0]) ? pack_code : theme_bg_active_pack_code());
    s_theme_pack_page = 0;
    s_theme_clear_confirm = false;
    s_notice[0] = 0;
    s_page = COMP_PAGE_THEME_PACK;
    refresh_theme_views();
    if (s_pack_view.active_index >= 0) {
        if (theme_pack_is_solar_grid()) {
            s_theme_pack_page = (unsigned)s_pack_view.active_index / COMP_THEME_SOLAR_PER_PAGE;
        } else {
            s_theme_pack_page = (unsigned)s_pack_view.active_index / COMP_THEME_GALLERY_PER_PAGE;
        }
        clamp_pages();
    }
}

static const char *theme_pack_pick_fixed_key(void) {
    const char *cur = theme_bg_active_fixed_key();
    if (s_pack_view.active_pack && cur && cur[0]) {
        for (unsigned i = 0; i < s_pack_view.item_count; ++i) {
            if (strcmp(s_pack_view.items[i].key, cur) == 0 && s_pack_view.items[i].installed) {
                return s_pack_view.items[i].key;
            }
        }
    }
    if (s_pack_view.active_index >= 0 && (unsigned)s_pack_view.active_index < s_pack_view.item_count &&
        s_pack_view.items[s_pack_view.active_index].installed) {
        return s_pack_view.items[s_pack_view.active_index].key;
    }
    for (unsigned i = 0; i < s_pack_view.item_count; ++i) {
        if (s_pack_view.items[i].installed) return s_pack_view.items[i].key;
    }
    return s_pack_view.item_count ? s_pack_view.items[0].key : "";
}

static const theme_bg_pack_summary_t *find_active_catalog_pack(void) {
    const char *active_code = theme_bg_active_pack_code();
    for (unsigned i = 0; i < s_cat_view.count; ++i) {
        if (strcmp(s_cat_view.packs[i].code, active_code) == 0) return &s_cat_view.packs[i];
    }
    return s_cat_view.count ? &s_cat_view.packs[0] : NULL;
}

static void theme_bg_summary_text(char *out, size_t cap) {
    theme_bg_mode_t mode = theme_bg_mode();
    if (mode == THEME_BG_MODE_OFF) {
        snprintf(out, cap, "%s", ui_tr("已关闭"));
        return;
    }
    if (s_active_detail.active && s_active_detail.pack_name[0] && s_active_detail.item_name[0]) {
        snprintf(out, cap, "%s · %s", ui_tr(s_active_detail.pack_name), ui_tr(s_active_detail.item_name));
        return;
    }
    const theme_bg_pack_summary_t *p = find_active_catalog_pack();
    if (p && p->installed_count == 0) {
        snprintf(out, cap, "%s", ui_tr("未下载"));
    } else if (p && p->name[0]) {
        snprintf(out, cap, "%s", ui_tr(p->name));
    } else {
        snprintf(out, cap, "%s", ui_tr("未下载"));
    }
}

static void city_begin(void) {
    s_page = COMP_PAGE_CITY;
    s_notice[0] = 0;
    s_query[0] = 0;
    app_weather_clear_search();
    ui_keyboard_end();
    s_keyboard_visible = s_keyboard_bound = false;
    ui_text_edit_init(&s_edit, s_query, sizeof(s_query));
}

void app_components_open(app_ctx_t *ctx, bool city_picker) {
    s_requested_city = city_picker;
    s_requested_slot = APP_HOME_SLOT_TOP;
    ctx->request_app = &app_components;
}

void app_components_open_home(app_ctx_t *ctx, unsigned slot) {
    if (slot < APP_HOME_SLOT_COUNT) {
        s_requested_city = false;
        s_requested_slot = slot;
        ctx->request_app = &app_components;
    }
}

static void refresh_weather_bg_status(void) {
    weather_bg_get_status(&s_weather_bg_status);
    s_weather_bg_rev = s_weather_bg_status.revision;
}

static void enter(app_ctx_t *ctx) {
    (void)ctx;
    app_weather_init();
    (void)ui_weather_prepare();
    weather_bg_refresh_local();
    ui_weather_sync(app_weather_view(), app_weather_now());
    refresh_weather_bg_status();
    s_weather_bg_pending_sync = false;
    s_weather_bg_clear_confirm = false;
    s_tomorrow = false;
    s_notice[0] = 0;
    app_home_components_init(app_weather_view()->enabled);
    s_editing_slot = s_requested_slot < APP_HOME_SLOT_COUNT ? s_requested_slot : APP_HOME_SLOT_TOP;
    s_requested_slot = APP_HOME_SLOT_TOP;
    s_theme_last_on_mode = theme_bg_mode() == THEME_BG_MODE_FIXED ? THEME_BG_MODE_FIXED : THEME_BG_MODE_AUTO;
    s_theme_clear_confirm = false;
    s_pending_job = THEME_PENDING_NONE;
    s_home_tab = COMP_HOME_TAB_LAYOUT;
    s_theme_list_page = 0;
    s_custom_page = 0;
    s_theme_pack_page = 0;
    s_theme_pack_code[0] = 0;
    s_page = COMP_PAGE_HOME;
    theme_bg_refresh_local();
    ui_header_bg_sync();
    refresh_theme_views();
    if (s_requested_city) city_begin();
    s_requested_city = false;
}

static void before_lock(app_ctx_t *ctx) {
    (void)ctx;
    app_weather_cancel();
    s_pending_job = THEME_PENDING_NONE;
    s_weather_bg_pending_sync = false;
    s_weather_bg_clear_confirm = false;
    theme_bg_cancel();
    weather_bg_cancel();
    sync_bulk_io(false);
    ui_keyboard_hold_cancel();
    ui_keyboard_release();
}

static void leave(app_ctx_t *ctx) {
    before_lock(ctx);
    ui_keyboard_end();
    app_weather_clear_search();
    ui_weather_release();
    if (!app_home_has_widget(APP_HOME_WIDGET_WEATHER)) ui_weather_release_backgrounds();
    ui_header_bg_sync();
}

/* ---- 视图 1：首页组件（双标签页左右切换） / View 1: Home Components (2 Horizontal Tabs) ---- */

static void render_home_header(uint8_t *fb) {
    ui_nav_status(fb);
    ui_text(fb, 36, 86, 48, "首页组件", EPD_DRAW_ALIGN_LEFT, false);
    fitted_align(fb, 648, 114, comp_px_cap(19, 26), "首页版式与外观", 240, EPD_DRAW_ALIGN_RIGHT, false);
    draw_home_segmented_bar(fb, s_home_tab);
}

static void render_home_layout_tab(uint8_t *fb) {
    // 卡片 1：可点击首页缩微预览 + 上下槽位切换器 / Card 1: interactive mini Home wireframe & slot switcher.
    EpdRect hero = home_hero_rect();
    draw_stroke_rect(fb, hero, 22, 2, 0x80);

    EpdRect phone = {58, hero.y + 16, 184, hero.height - 32};
    draw_stroke_rect(fb, phone, 16, 2, 0x70);
    for (int i = 0; i < 4; ++i) {
        int bh = 8 + (i % 3) * 4;
        ui_fill_rect_fast((EpdRect){70 + i * 7, phone.y + 26 - bh, 5, bh}, (i == 3) ? UI_GRAY_BLACK : 0x70, fb);
    }
    epd_draw_circle(224, phone.y + 17, 7, 0x70, fb);

    int mini_tag_px = comp_px_cap(14, 18);
    int mini_name_px = comp_px_cap(19, 24);
    for (unsigned slot = 0; slot < APP_HOME_SLOT_COUNT; ++slot) {
        EpdRect m = mini_slot_rect(slot);
        bool editing = s_editing_slot == slot;
        if (editing) draw_stroke_rect(fb, m, 12, 3, UI_GRAY_BLACK);
        else draw_stroke_rect(fb, m, 12, 1, 0x90);
        int bh = mini_tag_px + 6;
        EpdRect badge = {m.x + 8, m.y + 7, bh + 8, bh};
        ui_fill_round_rect_raw(fb, badge, 6, editing ? UI_GRAY_BLACK : 0xe0);
        ui_text_fixed_vc(fb, badge.x + badge.width / 2, badge.y + badge.height / 2, mini_tag_px,
                         slot == APP_HOME_SLOT_TOP ? "上" : "下", EPD_DRAW_ALIGN_CENTER, editing);
        fitted_align(fb, m.x + m.width / 2, m.y + m.height / 2 + 8, mini_name_px,
                     widget_name(app_home_component_at(slot)), m.width - 14, EPD_DRAW_ALIGN_CENTER, false);
        if (editing) {
            ui_fill_rect_fast((EpdRect){m.x + 12, m.y + m.height - 12, 18, 4}, 0x50, fb);
            ui_fill_rect_fast((EpdRect){m.x + 36, m.y + m.height - 10, m.width - 48, 2}, 0x70, fb);
        }
    }
    ui_fill_rect_fast((EpdRect){66, phone.y + phone.height - 20, 168, 1}, 0xb0, fb);
    for (int i = 0; i < 4; ++i) {
        epd_fill_circle(84 + i * 44, phone.y + phone.height - 10, 4, (i == 0) ? UI_GRAY_BLACK : 0x90, fb);
    }

    int slot_lbl_px = comp_px_cap(19, 24);
    int slot_val_px = comp_px_cap(25, 31);
    int pill_px = comp_px_cap(15, 20);
    int switch_px = comp_px_cap(17, 22);
    for (unsigned slot = 0; slot < APP_HOME_SLOT_COUNT; ++slot) {
        EpdRect card = slot_card_rect(slot);
        bool editing = s_editing_slot == slot;
        app_home_widget_t cur = app_home_component_at(slot);
        if (editing) draw_stroke_rect(fb, card, 16, 3, UI_GRAY_BLACK);
        else draw_stroke_rect(fb, card, 16, 2, 0x90);
        int top_cy = card.y + (card.height * 29) / 100;
        int bot_cy = card.y + (card.height * 70) / 100;
        text(fb, card.x + 18, top_cy, slot_lbl_px, slot == APP_HOME_SLOT_TOP ? "上方区域" : "下方区域",
             EPD_DRAW_ALIGN_LEFT);
        if (editing) {
            int ph = pill_px + 10;
            int pw = measure_pill_w(pill_px, "编辑中", 64);
            draw_pill_tag(fb, card.x + card.width - 14 - pw, top_cy, ph, pill_px, "编辑中", true, NULL);
        } else {
            text(fb, card.x + card.width - 16, top_cy, switch_px, "点击切换", EPD_DRAW_ALIGN_RIGHT);
        }
        ui_draw_icon(fb, card.x + 32, bot_cy, 26, widget_icon(cur), UI_GRAY_BLACK);
        fitted(fb, card.x + 56, bot_cy, slot_val_px, widget_name(cur), card.width - 72);
    }

    EpdRect swap_btn = swap_slots_button();
    ui_fill_round_rect_raw(fb, swap_btn, 14, 0xe0);
    draw_stroke_rect(fb, swap_btn, 14, 1, 0x90);
    int swap_px = comp_px_cap(20, 25);
    const char *swap_label = ui_tr("上下区域互换");
    int sw = ui_text_fixed_width_px(swap_px, swap_label);
    int s_start = swap_btn.x + (swap_btn.width - (20 + 8 + sw)) / 2;
    int s_cy = swap_btn.y + swap_btn.height / 2;
    ui_draw_icon(fb, s_start + 10, s_cy, 20, UI_ICON_ROTATE_CW, UI_GRAY_BLACK);
    ui_text_fixed_vc(fb, s_start + 28, s_cy, swap_px, swap_label, EPD_DRAW_ALIGN_LEFT, false);

    // 区块 2：2×2 组件卡片选择器 + 留白横条 / Section 2: 2x2 widget cards + full-width empty option.
    int sec2_y = home_sec2_title_y();
    int sec_px = comp_px_cap(23, 28);
    fitted(fb, 36, sec2_y, sec_px,
           s_editing_slot == APP_HOME_SLOT_TOP ? "为「上方区域」选择组件" : "为「下方区域」选择组件", 412);
    fitted_align(fb, 648, sec2_y, comp_px_cap(18, 23), "单选 · 即时生效", 192, EPD_DRAW_ALIGN_RIGHT, false);

    unsigned other_slot = s_editing_slot == APP_HOME_SLOT_TOP ? APP_HOME_SLOT_BOTTOM : APP_HOME_SLOT_TOP;
    app_home_widget_t active_w = app_home_component_at(s_editing_slot);
    app_home_widget_t other_w = app_home_component_at(other_slot);
    int w_title_px = comp_px_cap(22, 27);
    int w_sub_px = comp_px_cap(16, 20);
    int w_pill_px = comp_px_cap(14, 18);

    for (unsigned i = 0; i < 4u; ++i) {
        app_home_widget_t w = s_choices[i];
        EpdRect card = widget_card_rect(i);
        bool selected = (active_w == w);
        bool used_other = (!selected && other_w == w);
        if (selected) draw_stroke_rect(fb, card, 18, 3, UI_GRAY_BLACK);
        else draw_stroke_rect(fb, card, 18, 2, 0x80);

        EpdRect well = {card.x + 14, card.y + (card.height - 50) / 2, 50, 50};
        ui_fill_round_rect_raw(fb, well, 12, 0xCC);
        ui_draw_icon(fb, well.x + well.width / 2, well.y + well.height / 2, 28, widget_icon(w), UI_GRAY_BLACK);

        int title_cy = card.y + (card.height * 34) / 100;
        int sub_cy = card.y + (card.height * 70) / 100;
        int title_w = selected ? 168 : used_other ? 122 : 208;
        int actual_tpx = used_other && w_title_px > 26 ? 26 : w_title_px;
        fitted(fb, card.x + 76, title_cy, actual_tpx, widget_name(w), title_w);
        fitted(fb, card.x + 76, sub_cy, w_sub_px, widget_desc(w), 210);

        if (selected) {
            epd_fill_circle(card.x + card.width - 26, title_cy, 14, UI_GRAY_BLACK, fb);
            ui_draw_icon(fb, card.x + card.width - 26, title_cy, 18, UI_ICON_CHECK, UI_GRAY_WHITE);
        } else if (used_other) {
            const char *tag = other_slot == APP_HOME_SLOT_TOP ? "上方已用" : "下方已用";
            int tw = measure_pill_w(w_pill_px, tag, 68);
            int ph = w_pill_px + 10;
            EpdRect pill = {card.x + card.width - 10 - tw, title_cy - ph / 2, tw, ph};
            ui_fill_round_rect_raw(fb, pill, ph / 2, 0xe0);
            ui_text_fixed_vc(fb, pill.x + pill.width / 2, pill.y + pill.height / 2, w_pill_px, tag,
                             EPD_DRAW_ALIGN_CENTER, false);
        }
    }

    EpdRect empty_card = widget_card_rect(4u);
    bool empty_sel = (active_w == APP_HOME_WIDGET_EMPTY);
    if (empty_sel) draw_stroke_rect(fb, empty_card, 16, 3, UI_GRAY_BLACK);
    else draw_stroke_rect(fb, empty_card, 16, 2, 0x80);
    int ecy = empty_card.y + empty_card.height / 2;
    int e_title_px = comp_px_cap(23, 28);
    int e_sub_px = comp_px_cap(18, 23);
    ui_draw_icon(fb, empty_card.x + 30, ecy, 26, UI_ICON_EYE_CLOSED, UI_GRAY_BLACK);
    const char *empty_lbl = ui_tr("留白");
    text(fb, empty_card.x + 58, ecy, e_title_px, empty_lbl, EPD_DRAW_ALIGN_LEFT);
    int desc_x = empty_card.x + 58 + ui_text_fixed_width_px(e_title_px, empty_lbl) + 18;
    int desc_max = (empty_sel ? empty_card.x + empty_card.width - 54 : empty_card.x + empty_card.width - 18) - desc_x;
    if (desc_max > 40) fitted(fb, desc_x, ecy, e_sub_px, widget_desc(APP_HOME_WIDGET_EMPTY), desc_max);
    if (empty_sel) {
        epd_fill_circle(empty_card.x + empty_card.width - 28, ecy, 14, UI_GRAY_BLACK, fb);
        ui_draw_icon(fb, empty_card.x + empty_card.width - 28, ecy, 18, UI_ICON_CHECK, UI_GRAY_WHITE);
    }

    if (s_notice[0]) {
        fitted_align(fb, 342, 916, comp_px_cap(19, 24), s_notice, 612, EPD_DRAW_ALIGN_CENTER, false);
    }
}

static void render_home_appearance_tab(uint8_t *fb, const app_weather_view_t *v) {
    int sec_px = comp_px_cap(23, 28);
    text(fb, 36, home_sec3_title_y(), sec_px, "外观与偏好", EPD_DRAW_ALIGN_LEFT);

    int row_h = home_group_row_h();
    EpdRect group = {36, home_group_top(), 612, row_h * 5};
    draw_stroke_rect(fb, group, 22, 2, 0x70);
    int row_lbl_px = comp_px_cap(25, 31);
    int row_val_px = comp_px_cap(20, 26);

    EpdRect r0 = theme_bg_row();
    int cy = r0.y + r0.height / 2;
    draw_landscape_icon(fb, 70, cy);
    text(fb, 106, cy, row_lbl_px, "主题背景", EPD_DRAW_ALIGN_LEFT);
    char bg_summary[96];
    theme_bg_summary_text(bg_summary, sizeof(bg_summary));
    fitted_align(fb, 600, cy, row_val_px, bg_summary, 286, EPD_DRAW_ALIGN_RIGHT, false);
    ui_draw_icon(fb, 624, cy, 26, UI_ICON_CHEVRON_RIGHT, UI_GRAY_BLACK);
    ui_fill_rect_fast((EpdRect){96, r0.y + r0.height, 530, 1}, 0xd0, fb);

    EpdRect r1 = weather_settings_row();
    cy = r1.y + r1.height / 2;
    ui_draw_icon(fb, 70, cy, 28, UI_ICON_SUN, UI_GRAY_BLACK);
    text(fb, 106, cy, row_lbl_px, "天气设置", EPD_DRAW_ALIGN_LEFT);
    char weather_summary[160];
    if (v->has_city && v->city.name[0]) {
        if (v->auto_refresh) snprintf(weather_summary, sizeof(weather_summary), "%s · %s", v->city.name, ui_tr("每6小时"));
        else snprintf(weather_summary, sizeof(weather_summary), "%s", v->city.name);
    } else {
        snprintf(weather_summary, sizeof(weather_summary), "%s", ui_tr("未设置"));
    }
    fitted_align(fb, 600, cy, row_val_px, weather_summary, 286, EPD_DRAW_ALIGN_RIGHT, false);
    ui_draw_icon(fb, 624, cy, 26, UI_ICON_CHEVRON_RIGHT, UI_GRAY_BLACK);
    ui_fill_rect_fast((EpdRect){96, r1.y + r1.height, 530, 1}, 0xd0, fb);

    EpdRect r2 = streak_toggle_row();
    cy = r2.y + r2.height / 2;
    ui_draw_icon(fb, 70, cy, 28, UI_ICON_CHART_COLUMN, UI_GRAY_BLACK);
    text(fb, 106, cy, row_lbl_px, "显示连续阅读", EPD_DRAW_ALIGN_LEFT);
    draw_toggle_pill(fb, (EpdRect){554, cy - 21, 78, 42}, app_home_streak_visible());
    ui_fill_rect_fast((EpdRect){96, r2.y + r2.height, 530, 1}, 0xd0, fb);

    EpdRect r3 = stats_style_row();
    cy = r3.y + r3.height / 2;
    ui_draw_icon(fb, 70, cy, 28, UI_ICON_CHART_COLUMN, UI_GRAY_BLACK);
    text(fb, 106, cy, row_lbl_px, "阅读统计样式", EPD_DRAW_ALIGN_LEFT);
    EpdRect stats_box = {372, cy - 23, 258, 46};
    ui_fill_round_rect_raw(fb, stats_box, 23, 0xCC);
    ui_draw_round_rect_raw(fb, stats_box, 23, 0x90);
    static const char *const k_styles[3] = {"热力", "柱状", "趋势"};
    uint8_t cur_style = app_home_stats_style();
    int seg_px = comp_px_cap(19, 24);
    for (unsigned s = 0; s < 3u; ++s) {
        EpdRect pill = {stats_box.x + 3 + (int)s * 84, stats_box.y + 3, 84, 40};
        if (cur_style == s) {
            ui_fill_round_rect_raw(fb, pill, 20, UI_GRAY_BLACK);
            ui_text_title_ink_vc(fb, pill.x + pill.width / 2, cy, seg_px, k_styles[s],
                                 NULL, EPD_DRAW_ALIGN_CENTER, 15, 0);
        } else {
            ui_text_title_ink_vc(fb, pill.x + pill.width / 2, cy, seg_px, k_styles[s],
                                 NULL, EPD_DRAW_ALIGN_CENTER, 0, 0x0C);
        }
    }
    ui_fill_rect_fast((EpdRect){96, r3.y + r3.height, 530, 1}, 0xd0, fb);

    EpdRect r4 = reading_style_row();
    cy = r4.y + r4.height / 2;
    ui_draw_icon(fb, 70, cy, 28, UI_ICON_BOOK_OPEN, UI_GRAY_BLACK);
    text(fb, 106, cy, row_lbl_px, "最近阅读样式", EPD_DRAW_ALIGN_LEFT);
    EpdRect read_box = {372, cy - 23, 258, 46};
    ui_fill_round_rect_raw(fb, read_box, 23, 0xCC);
    ui_draw_round_rect_raw(fb, read_box, 23, 0x90);
    static const char *const k_reading_styles[APP_HOME_READING_STYLE_COUNT] = {"书刊", "画廊", "叠层"};
    uint8_t cur_rstyle = app_home_reading_style();
    for (unsigned s = 0; s < APP_HOME_READING_STYLE_COUNT; ++s) {
        EpdRect pill = {read_box.x + 3 + (int)s * 84, read_box.y + 3, 84, 40};
        if (cur_rstyle == s) {
            ui_fill_round_rect_raw(fb, pill, 20, UI_GRAY_BLACK);
            ui_text_title_ink_vc(fb, pill.x + pill.width / 2, cy, seg_px, k_reading_styles[s],
                                 NULL, EPD_DRAW_ALIGN_CENTER, 15, 0);
        } else {
            ui_text_title_ink_vc(fb, pill.x + pill.width / 2, cy, seg_px, k_reading_styles[s],
                                 NULL, EPD_DRAW_ALIGN_CENTER, 0, 0x0C);
        }
    }

    if (s_notice[0]) {
        fitted_align(fb, 342, 858, comp_px_cap(19, 24), s_notice, 612, EPD_DRAW_ALIGN_CENTER, false);
    }
}

static void render_home_components(uint8_t *fb, const app_weather_view_t *v) {
    render_home_header(fb);
    if (s_home_tab == COMP_HOME_TAB_LAYOUT) render_home_layout_tab(fb);
    else render_home_appearance_tab(fb, v);
    draw_home_page_dots(fb, s_home_tab);
}

/* ---- 视图 2A：主题背景总览（顶部固定预览 + 下半区左右翻页） / View 2A: Theme Overview (Paginated) ---- */

static void render_theme_list_header(uint8_t *fb) {
    bool enabled = (theme_bg_mode() != THEME_BG_MODE_OFF);
    ui_nav_status(fb);
    ui_text(fb, 36, 86, 48, "主题背景", EPD_DRAW_ALIGN_LEFT, false);
    text(fb, 550, 114, comp_px_cap(21, 28), enabled ? "已开启" : "已关闭", EPD_DRAW_ALIGN_RIGHT);
    draw_toggle_pill(fb, (EpdRect){564, 93, 80, 42}, enabled);
}

static void render_theme_list(uint8_t *fb) {
    theme_custom_clamp_page();
    render_theme_list_header(fb);
    theme_bg_mode_t mode = theme_bg_mode();
    bool enabled = (mode != THEME_BG_MODE_OFF);

    // 实时预览主卡 / Hero live preview card.
    EpdRect hero = theme_hero_rect();
    draw_stroke_rect(fb, hero, 22, 2, 0x70);
    EpdRect preview = {hero.x + 14, hero.y + 14, 584, 164};
    bool has_live = enabled && s_active_detail.active &&
                    ui_header_bg_draw_preview(fb, preview, 14, 68);
    if (has_live) {
        draw_stroke_rect(fb, preview, 14, 1, 0x90);
        int brand_px = comp_px_cap(16, 20);
        int brand_h = brand_px + 10;
        EpdRect brand_pill = {294, preview.y + 10, 96, brand_h};
        ui_fill_round_rect_raw(fb, brand_pill, brand_h / 2, UI_GRAY_WHITE);
        ui_text_fixed_vc(fb, brand_pill.x + brand_pill.width / 2, brand_pill.y + brand_pill.height / 2,
                         brand_px, "貉在", EPD_DRAW_ALIGN_CENTER, false);
        int act_px = comp_px_cap(16, 21);
        draw_pill_tag(fb, preview.x + 12, preview.y + preview.height - 22, act_px + 10, act_px, "当前生效", true, NULL);
    } else {
        ui_fill_round_rect_raw(fb, preview, 14, 0xe0);
        draw_stroke_rect(fb, preview, 14, 1, 0xa0);
        ui_text_fixed_vc(fb, 342, preview.y + 62, comp_px_cap(24, 31),
                         enabled ? "尚未选择背景图片" : "主题背景已关闭", EPD_DRAW_ALIGN_CENTER, false);
        fitted_align(fb, 342, preview.y + 108, comp_px_cap(18, 24),
                     enabled ? "从下方「本地图片」选择一张生效" : "打开右上角开关即可恢复顶部背景",
                     548, EPD_DRAW_ALIGN_CENTER, false);
    }

    char hero_title[128];
    char hero_sub[128];
    if (!enabled) {
        snprintf(hero_title, sizeof(hero_title), "%s", ui_tr("当前未启用顶部背景"));
        snprintf(hero_sub, sizeof(hero_sub), "%s", ui_tr("首页与书架顶部将保持纯白"));
    } else if (s_active_detail.active && s_active_detail.item_name[0]) {
        snprintf(hero_title, sizeof(hero_title), "%s", ui_tr(s_active_detail.item_name));
        snprintf(hero_sub, sizeof(hero_sub), "%s", ui_tr("当前生效 · 本地图片"));
    } else {
        snprintf(hero_title, sizeof(hero_title), "%s", ui_tr("未选择背景图片"));
        snprintf(hero_sub, sizeof(hero_sub), "%s", ui_tr("从下方本地图片中选择一张"));
    }

    EpdRect manage_btn = theme_hero_manage_button();
    int meta_top = hero.y + 14 + 164;
    int meta_h = hero.height - (14 + 164);
    int text_w = manage_btn.x - (hero.x + 18) - 14;
    fitted(fb, hero.x + 18, meta_top + (meta_h * 33) / 100, comp_px_cap(24, 30), hero_title, text_w);
    fitted(fb, hero.x + 18, meta_top + (meta_h * 73) / 100, comp_px_cap(18, 23), hero_sub, text_w);

    // 管理按钮改为「选择」提示，指向下方本地图片区（在线主题系列已移除）。
    draw_stroke_rect(fb, manage_btn, 14, 2, 0x30);
    int mcy = manage_btn.y + manage_btn.height / 2;
    ui_text_fixed_vc(fb, manage_btn.x + manage_btn.width / 2 - 10, mcy, comp_px_cap(21, 26),
                     "选择", EPD_DRAW_ALIGN_CENTER, false);
    ui_draw_icon(fb, manage_btn.x + manage_btn.width - 22, mcy, 20, UI_ICON_CHEVRON_RIGHT, UI_GRAY_BLACK);

    // 本地图片标题行 + 刷新/清除按钮（不再有主题系列与同步目录）。
    int sec_cy = theme_list_sec_cy();
    char sec_title[64];
    snprintf(sec_title, sizeof(sec_title), "%s %u", ui_tr("本地图片"), (unsigned)s_custom_count);
    text(fb, 36, sec_cy, comp_px_cap(23, 29), sec_title, EPD_DRAW_ALIGN_LEFT);

    EpdRect refresh_btn = theme_custom_refresh_button();
    draw_stroke_rect(fb, refresh_btn, 12, 2, 0x40);
    int rb_px = comp_px_cap(18, 23);
    int rcx = refresh_btn.x + refresh_btn.width / 2;
    int rcy = refresh_btn.y + refresh_btn.height / 2;
    ui_draw_icon(fb, rcx - 30, rcy, 18, UI_ICON_REFRESH_CW, UI_GRAY_BLACK);
    ui_text_fixed_vc(fb, rcx + 14, rcy, rb_px, "刷新", EPD_DRAW_ALIGN_CENTER, false);

    EpdRect clear_btn = theme_custom_clear_button();
    draw_stroke_rect(fb, clear_btn, 12, 2, 0x40);
    ui_text_fixed_vc(fb, clear_btn.x + clear_btn.width / 2, clear_btn.y + clear_btn.height / 2,
                     rb_px, "恢复默认", EPD_DRAW_ALIGN_CENTER, false);

    // 本地图片列表（每页最多 6 张）。/ Local image list (up to 6 per page).
    const char *selected = s_active_detail.active && strcmp(s_active_detail.pack_code, "custom") == 0
                               ? s_active_detail.item_key : "";
    unsigned start = s_custom_page * COMP_CUSTOM_PER_PAGE;
    unsigned end = start + COMP_CUSTOM_PER_PAGE;
    if (end > s_custom_count) end = s_custom_count;
    int row_px = comp_px_cap(20, 26);
    for (unsigned idx = start; idx < end; ++idx) {
        const theme_bg_custom_item_t *item = &s_custom_items[idx];
        EpdRect row = theme_custom_row(idx - start);
        bool is_active = enabled && selected[0] && strcmp(selected, item->name) == 0;
        ui_fill_round_rect_raw(fb, row, 14, is_active ? 0xe8 : 0xf4);
        draw_stroke_rect(fb, row, 14, is_active ? 3 : 1, is_active ? UI_GRAY_BLACK : 0xb0);
        int cy = row.y + row.height / 2;
        // 序号圆点。/ Index dot.
        epd_fill_circle(row.x + 30, cy, is_active ? 11 : 9, is_active ? UI_GRAY_BLACK : 0x70, fb);
        if (is_active) {
            ui_text_fixed_vc(fb, row.x + 30, cy, comp_px_cap(14, 18), "✓", EPD_DRAW_ALIGN_CENTER, true);
        }
        char shown[THEME_BG_CUSTOM_NAME_MAX];
        snprintf(shown, sizeof(shown), "%s", item->name);
        while (*shown && ui_text_fixed_width_px(row_px, shown) > 430) {
            size_t n = strlen(shown) - 1;
            while (n && ((unsigned char)shown[n] & 192u) == 128u) --n;
            shown[n] = 0;
        }
        if (strcmp(shown, item->name) != 0) snprintf(shown + strlen(shown), sizeof(shown) - strlen(shown), "…");
        fitted(fb, row.x + 54, cy, row_px, shown, 430);
        if (is_active) {
            int pill_px = comp_px_cap(14, 18);
            int pw = measure_pill_w(pill_px, "使用中", 48);
            draw_pill_tag(fb, row.x + row.width - 10 - pw, cy, 34, pill_px, "使用中", true, NULL);
        }
    }
    if (s_custom_count == 0) {
        fitted_align(fb, 342, 540, comp_px_cap(19, 24),
                     "/sdcard/pictures/ 中没有可用的 PNG 图片", 612, EPD_DRAW_ALIGN_CENTER, false);
    }

    // 格式说明与分页。/ Format hint and pagination.
    if (theme_custom_page_count() > 1u) {
        draw_pager_bar(fb, s_custom_page, theme_custom_page_count(), NULL);
    } else {
        fitted_align(fb, 342, 1064, comp_px_cap(15, 19),
                     "图片规格：684×200 灰度 PNG · 通过网页传文件放入 /sdcard/pictures/",
                     612, EPD_DRAW_ALIGN_CENTER, false);
    }
    if (s_notice[0]) {
        fitted_align(fb, 342, 1088, comp_px_cap(16, 20), s_notice, 612, EPD_DRAW_ALIGN_CENTER, false);
    }
}

/* ---- 视图 2B：主题系列详情页（顶部固定控制 + 下半区左右翻页） / View 2B: Theme Pack Detail (Paginated) ---- */

static void render_theme_pack_header(uint8_t *fb) {
    ui_nav_status(fb);
    ui_draw_icon(fb, 48, 114, 32, UI_ICON_CHEVRON_LEFT, UI_GRAY_BLACK);
    const char *title = s_pack_view.name[0] ? s_pack_view.name : s_theme_pack_code;

    char count_lbl[36];
    snprintf(count_lbl, sizeof(count_lbl), ui_tr("已装 %u / %u"),
             (unsigned)s_pack_view.installed_count, (unsigned)s_pack_view.total_count);
    int cnt_px = comp_px_cap(19, 25);
    int pill_w = measure_pill_w(cnt_px, count_lbl, 136);
    if (pill_w > 200) pill_w = 200;
    int pill_h = cnt_px + 14;
    EpdRect count_pill = {648 - pill_w, 114 - pill_h / 2, pill_w, pill_h};
    draw_stroke_rect(fb, count_pill, pill_h / 2, 1, 0x90);
    ui_text_fixed_vc(fb, count_pill.x + count_pill.width / 2, 114, cnt_px, count_lbl, EPD_DRAW_ALIGN_CENTER, false);

    fitted(fb, 74, 114, 42, title, count_pill.x - 86);
}

static void render_theme_pack(uint8_t *fb) {
    clamp_pages();
    render_theme_pack_header(fb);
    theme_bg_mode_t mode = theme_bg_mode();
    bool is_solar = theme_pack_is_solar_grid();

    // 统一控制卡 / Unified fixed control card.
    EpdRect ctrl = theme_pack_ctrl_rect();
    draw_stroke_rect(fb, ctrl, 22, 2, 0x70);

    EpdRect seg_bg = {54, ctrl.y + 14, 576, 52};
    ui_fill_round_rect_raw(fb, seg_bg, 15, 0xe0);
    const char *auto_lbl = s_pack_view.rotation == THEME_BG_ROTATION_SOLAR_TERM ? "节气自动轮转" : "每日自动轮换";
    const char *tab_labels[2] = {auto_lbl, "固定单张显示"};
    int tab_px = comp_px_cap(21, 26);
    for (unsigned i = 0; i < 2u; ++i) {
        EpdRect tab = theme_pack_mode_tab(i);
        bool active = s_pack_view.active_pack &&
                      ((i == 0u && mode == THEME_BG_MODE_AUTO) || (i == 1u && mode == THEME_BG_MODE_FIXED));
        if (active) ui_fill_round_rect_raw(fb, tab, 12, UI_GRAY_BLACK);
        fitted_align(fb, tab.x + tab.width / 2, tab.y + tab.height / 2, tab_px,
                     tab_labels[i], tab.width - 16, EPD_DRAW_ALIGN_CENTER, active);
    }

    EpdRect sync_btn = theme_pack_sync_button();
    bool busy = theme_job_active();
    unsigned missing = s_pack_view.total_count > s_pack_view.installed_count
        ? (unsigned)(s_pack_view.total_count - s_pack_view.installed_count) : 0u;
    bool need_download = !busy && (s_pack_view.installed_count == 0 || missing > 0u);
    if (need_download) ui_fill_round_rect_raw(fb, sync_btn, 14, UI_GRAY_BLACK);
    else draw_stroke_rect(fb, sync_btn, 14, 2, UI_GRAY_BLACK);

    char sync_lbl[64];
    if (busy) snprintf(sync_lbl, sizeof(sync_lbl), "%s", ui_tr("取消下载"));
    else if (s_pack_view.installed_count == 0) snprintf(sync_lbl, sizeof(sync_lbl), "%s", ui_tr("在线下载全部背景"));
    else if (missing > 0u) snprintf(sync_lbl, sizeof(sync_lbl), ui_tr("下载剩余 %u 张背景"), missing);
    else snprintf(sync_lbl, sizeof(sync_lbl), "%s", ui_tr("检查并更新全部背景"));

    int sync_px = comp_px_cap(20, 26);
    int sy_cy = sync_btn.y + sync_btn.height / 2;
    if (!busy) {
        int sw = ui_text_fixed_width_px(sync_px, sync_lbl);
        int max_sw = sync_btn.width - 48;
        if (sw > max_sw) sw = max_sw;
        int start_x = sync_btn.x + (sync_btn.width - (22 + 8 + sw)) / 2;
        ui_draw_icon(fb, start_x + 11, sy_cy, 22, need_download ? UI_ICON_DOWNLOAD : UI_ICON_REFRESH_CW,
                     need_download ? UI_GRAY_WHITE : UI_GRAY_BLACK);
        fitted_align(fb, start_x + 30, sy_cy, sync_px, sync_lbl, max_sw, EPD_DRAW_ALIGN_LEFT, need_download);
    } else {
        ui_text_fixed_vc(fb, sync_btn.x + sync_btn.width / 2, sy_cy, sync_px, sync_lbl,
                         EPD_DRAW_ALIGN_CENTER, false);
    }

    EpdRect clr_btn = theme_pack_clear_button();
    bool clr_enabled = !busy && s_pack_view.installed_count > 0;
    draw_stroke_rect(fb, clr_btn, 14, clr_enabled ? 2 : 1, clr_enabled ? 0x50 : 0xb0);
    ui_text_fixed_ink_vc(fb, clr_btn.x + clr_btn.width / 2, clr_btn.y + clr_btn.height / 2,
                         comp_px_cap(19, 25), s_theme_clear_confirm ? "再点确认" : "清空缓存",
                         EPD_DRAW_ALIGN_CENTER, clr_enabled ? UI_GRAY_BLACK : 0x90);

    char status_line[128] = "";
    if (s_notice[0]) snprintf(status_line, sizeof(status_line), "%s", s_notice);
    else if (s_theme_status.notice[0]) snprintf(status_line, sizeof(status_line), "%s", s_theme_status.notice);
    else if (!s_pack_view.active_pack || mode == THEME_BG_MODE_OFF)
        snprintf(status_line, sizeof(status_line), "%s", ui_tr("未启用此系列 · 点上方模式或任意已下载画面立即启用"));
    else if (!s_pack_view.installed_count)
        snprintf(status_line, sizeof(status_line), "%s", ui_tr("尚未下载背景图 · 点上方按钮在线下载"));
    else if (mode == THEME_BG_MODE_FIXED && s_pack_view.active_index >= 0 &&
             (unsigned)s_pack_view.active_index < s_pack_view.item_count) {
        snprintf(status_line, sizeof(status_line), ui_tr("当前固定显示：%s（不参与自动轮换）"),
                 ui_tr(s_pack_view.items[s_pack_view.active_index].name));
    } else if (s_pack_view.active_index >= 0 && (unsigned)s_pack_view.active_index < s_pack_view.item_count) {
        snprintf(status_line, sizeof(status_line), ui_tr("当前自动轮换：%s · 点击任意画面即可固定"),
                 ui_tr(s_pack_view.items[s_pack_view.active_index].name));
    } else {
        snprintf(status_line, sizeof(status_line), "%s", ui_tr("请先校准时间或点选下方画面固定显示"));
    }
    int st_cy = ctrl.y + 168;
    epd_fill_circle(64, st_cy, 4, (s_pack_view.active_pack || busy) ? UI_GRAY_BLACK : 0x90, fb);
    fitted(fb, 78, st_cy, comp_px_cap(18, 23), status_line, 552);

    // 自适应分页画廊区：节气 4×3（春夏 12 / 秋冬 12）vs 通用 2×3（每页 6 张）
    // Adaptive paginated grid: 4x3 solar (Spring-Summer 12 / Autumn-Winter 12) vs 2x3 custom gallery (6/page).
    if (is_solar) {
        static const char *const seasons[4] = {"春", "夏", "秋", "冬"};
        int s_px = comp_px_cap(16, 21);
        int p_px = comp_px_cap(14, 18);
        int name_px = comp_px_cap(27, 34);
        int sub_px = comp_px_cap(16, 21);
        unsigned start = s_theme_pack_page * COMP_THEME_SOLAR_PER_PAGE;
        unsigned end = start + COMP_THEME_SOLAR_PER_PAGE;
        if (end > THEME_BG_TERM_COUNT) end = THEME_BG_TERM_COUNT;

        for (unsigned i = start; i < end; ++i) {
            const theme_bg_item_view_t *item = &s_pack_view.items[i];
            EpdRect cell = theme_bg_term_cell(i - start);
            bool installed = item->installed;
            bool downloading = s_theme_status.busy &&
                (s_theme_status.current_term == (int8_t)i ||
                 (s_theme_status.current_key[0] && strcmp(s_theme_status.current_key, item->key) == 0));
            bool is_pinned = s_pack_view.active_pack && mode == THEME_BG_MODE_FIXED && s_pack_view.active_index == (int8_t)i;
            bool is_auto = s_pack_view.active_pack && mode == THEME_BG_MODE_AUTO && s_pack_view.active_index == (int8_t)i;

            if (is_pinned || is_auto) draw_stroke_rect(fb, cell, 16, 3, UI_GRAY_BLACK);
            else if (installed || downloading) draw_stroke_rect(fb, cell, 16, 2, 0x80);
            else draw_stroke_rect(fb, cell, 16, 1, 0xb0);

            int top_cy = cell.y + (cell.height * 19) / 100;
            text(fb, cell.x + 14, top_cy, s_px, seasons[i / 6u], EPD_DRAW_ALIGN_LEFT);
            if (is_pinned || is_auto) {
                const char *tag = is_pinned ? "固定" : "当前";
                int pw = measure_pill_w(p_px, tag, 46);
                int ph = p_px + 8;
                EpdRect pill = {cell.x + cell.width - 8 - pw, top_cy - ph / 2, pw, ph};
                ui_fill_round_rect_raw(fb, pill, ph / 2, UI_GRAY_BLACK);
                ui_text_fixed_vc(fb, pill.x + pill.width / 2, top_cy, p_px, tag, EPD_DRAW_ALIGN_CENTER, true);
            } else if (installed) {
                epd_fill_circle(cell.x + cell.width - 18, top_cy, 4, UI_GRAY_BLACK, fb);
            } else {
                epd_draw_circle(cell.x + cell.width - 18, top_cy, 4, 0xa0, fb);
            }

            ui_text_fixed_vc(fb, cell.x + cell.width / 2, cell.y + (cell.height * 52) / 100,
                             name_px, item->name, EPD_DRAW_ALIGN_CENTER, false);
            const char *sub = downloading ? "下载中…" : is_pinned ? "已固定"
                : is_auto ? "节气轮转" : installed ? "已下载" : "未下载";
            fitted_align(fb, cell.x + cell.width / 2, cell.y + (cell.height * 82) / 100,
                         sub_px, sub, cell.width - 12, EPD_DRAW_ALIGN_CENTER, false);
        }
        fitted_align(fb, 342, 956, comp_px_cap(18, 23),
                     "已下载节气点按即固定展示，未下载节气点按可单独下载",
                     612, EPD_DRAW_ALIGN_CENTER, false);
        draw_pager_bar(fb, s_theme_pack_page, 2u, s_theme_pack_page == 0u ? "春夏节气" : "秋冬节气");
    } else if (s_pack_view.item_count == 0) {
        EpdRect empty = {36, theme_pack_grid_top() + 40, 612, 232};
        ui_fill_round_rect_raw(fb, empty, 20, 0xe0);
        draw_stroke_rect(fb, empty, 20, 1, 0xa0);
        ui_draw_icon(fb, 342, empty.y + 72, 36, UI_ICON_DOWNLOAD, UI_GRAY_BLACK);
        ui_text_fixed_vc(fb, 342, empty.y + 132, comp_px_cap(25, 32), "尚未同步此系列清单",
                         EPD_DRAW_ALIGN_CENTER, false);
        fitted_align(fb, 342, empty.y + 176, comp_px_cap(19, 25),
                     "点击上方「在线下载全部背景」即可获取并安装画面",
                     564, EPD_DRAW_ALIGN_CENTER, false);
    } else {
        int g_title_px = comp_px_cap(22, 28);
        int g_sub_px = comp_px_cap(16, 21);
        int g_pill_px = comp_px_cap(14, 19);
        unsigned start = s_theme_pack_page * COMP_THEME_GALLERY_PER_PAGE;
        unsigned end = start + COMP_THEME_GALLERY_PER_PAGE;
        if (end > s_pack_view.item_count) end = s_pack_view.item_count;
        for (unsigned idx = start; idx < end; ++idx) {
            const theme_bg_item_view_t *item = &s_pack_view.items[idx];
            EpdRect cell = theme_pack_gallery_cell(idx - start);
            bool installed = item->installed;
            bool downloading = s_theme_status.busy && s_theme_status.current_key[0] &&
                               strcmp(s_theme_status.current_key, item->key) == 0 &&
                               (!s_theme_status.busy_pack[0] || strcmp(s_theme_status.busy_pack, s_pack_view.code) == 0);
            bool is_pinned = s_pack_view.active_pack && mode == THEME_BG_MODE_FIXED && s_pack_view.active_index == (int8_t)idx;
            bool is_auto = s_pack_view.active_pack && mode == THEME_BG_MODE_AUTO && s_pack_view.active_index == (int8_t)idx;

            if (is_pinned || is_auto) draw_stroke_rect(fb, cell, 18, 3, UI_GRAY_BLACK);
            else if (installed || downloading) draw_stroke_rect(fb, cell, 18, 2, 0x70);
            else draw_stroke_rect(fb, cell, 18, 1, 0xb0);

            draw_gallery_strip(fb, (EpdRect){cell.x + 14, cell.y + 12, cell.width - 28, 46}, idx, installed);
            fitted(fb, cell.x + 16, cell.y + 58 + (cell.height - 58) * 32 / 100,
                   g_title_px, item->name[0] ? item->name : item->key, cell.width - 32);

            int bot_cy = cell.y + 58 + (cell.height - 58) * 74 / 100;
            const char *sub_txt = item->subtitle[0] ? item->subtitle : item->key;
            if (is_pinned || is_auto) {
                const char *tag = is_pinned ? "已固定" : "当前";
                int pw = measure_pill_w(g_pill_px, tag, 62);
                int ph = g_pill_px + 8;
                fitted(fb, cell.x + 16, bot_cy, g_sub_px, sub_txt, cell.width - 36 - pw);
                EpdRect pill = {cell.x + cell.width - 12 - pw, bot_cy - ph / 2, pw, ph};
                ui_fill_round_rect_raw(fb, pill, ph / 2, UI_GRAY_BLACK);
                ui_text_fixed_vc(fb, pill.x + pill.width / 2, bot_cy, g_pill_px, tag, EPD_DRAW_ALIGN_CENTER, true);
            } else {
                const char *st_lbl = downloading ? "下载中…" : installed ? "已下载" : "点此下载";
                int sw = ui_text_fixed_width_px(g_sub_px, ui_tr(st_lbl));
                fitted(fb, cell.x + 16, bot_cy, g_sub_px, sub_txt, cell.width - 40 - sw);
                text(fb, cell.x + cell.width - 14, bot_cy, g_sub_px, st_lbl, EPD_DRAW_ALIGN_RIGHT);
            }
        }
        draw_pager_bar(fb, s_theme_pack_page, theme_pack_page_count(), NULL);
    }
}

static EpdRect weather_preview_rect(void) { return (EpdRect){0, 168, 684, 472}; }
static EpdRect weather_card_rect(void) { return (EpdRect){36, 704, 612, 336}; }
static EpdRect weather_city_row(void) { return (EpdRect){36, 704, 612, 96}; }
static EpdRect weather_auto_row(void) { return (EpdRect){36, 800, 612, 96}; }
static EpdRect weather_bg_row(void) { return (EpdRect){36, 896, 612, 144}; }
static EpdRect weather_bg_clear_button(void) { return (EpdRect){106, 974, 252, 48}; }
static EpdRect weather_bg_sync_button(bool show_clear) {
    return show_clear ? (EpdRect){374, 974, 258, 48} : (EpdRect){106, 974, 526, 48};
}

static void render_weather_settings(uint8_t *fb, const app_weather_view_t *v) {
    ui_nav_status(fb);
    ui_text(fb, 36, 86, 48, "天气设置", EPD_DRAW_ALIGN_LEFT, false);
    fitted_align(fb, 648, 114, comp_px_cap(19, 26), "首页预报与背景", 260, EPD_DRAW_ALIGN_RIGHT, false);

    EpdRect preview = weather_preview_rect();
    ui_fill_rect_fast((EpdRect){0, preview.y - 1, 684, 1}, 0xd0, fb);
    ui_weather_draw(fb, preview, s_tomorrow, v, app_weather_now());
    ui_fill_rect_fast((EpdRect){0, preview.y + preview.height, 684, 1}, 0xd0, fb);

    text(fb, 36, 674, comp_px_cap(22, 28), "偏好与素材", EPD_DRAW_ALIGN_LEFT);

    draw_stroke_rect(fb, weather_card_rect(), 22, 2, 0x70);
    int row_lbl_px = comp_px_cap(26, 34);
    int row_val_px = comp_px_cap(21, 28);
    int row_sub_px = comp_px_cap(17, 22);
    int btn_px = comp_px_cap(21, 27);

    // 第 1 行：所在城市 / Row 1: City selection.
    EpdRect r_city = weather_city_row();
    int city_cy = r_city.y + r_city.height / 2;
    ui_draw_icon(fb, 70, city_cy, 28, UI_ICON_RADIO_TOWER, UI_GRAY_BLACK);
    text(fb, 106, city_cy, row_lbl_px, "所在城市", EPD_DRAW_ALIGN_LEFT);
    fitted_align(fb, 600, city_cy, row_val_px, v->has_city ? v->city.name : "去设置", 286,
                 EPD_DRAW_ALIGN_RIGHT, false);
    ui_draw_icon(fb, 624, city_cy, 26, UI_ICON_CHEVRON_RIGHT, UI_GRAY_BLACK);
    ui_fill_rect_fast((EpdRect){96, r_city.y + r_city.height, 530, 1}, 0xd0, fb);

    // 第 2 行：自动刷新 / Row 2: Auto refresh toggle.
    EpdRect r_auto = weather_auto_row();
    int auto_cy = r_auto.y + r_auto.height / 2;
    ui_draw_icon(fb, 70, auto_cy, 28, UI_ICON_REFRESH_CW, UI_GRAY_BLACK);
    text(fb, 106, auto_cy - 14, row_lbl_px, "自动刷新", EPD_DRAW_ALIGN_LEFT);
    fitted(fb, 106, auto_cy + 19, row_sub_px, "每 6 小时自动更新预报", 430);
    draw_toggle_pill(fb, (EpdRect){554, auto_cy - 21, 78, 42}, v->auto_refresh);
    ui_fill_rect_fast((EpdRect){96, r_auto.y + r_auto.height, 530, 1}, 0xd0, fb);

    // 第 3 行：天气背景（上层标题+状态，下层对齐操作按钮）/ Row 3: Weather backgrounds (two-tier).
    bool bg_busy = s_weather_bg_status.busy || s_weather_bg_pending_sync;
    bool show_clear = !bg_busy && s_weather_bg_status.installed_count > 0;
    draw_landscape_icon(fb, 70, 934);
    text(fb, 106, 934, row_lbl_px, "天气背景", EPD_DRAW_ALIGN_LEFT);
    char bg_meta[48];
    if (bg_busy) {
        snprintf(bg_meta, sizeof(bg_meta), "%s", ui_tr("正在同步…"));
    } else if (s_weather_bg_status.installed_count > 0) {
        snprintf(bg_meta, sizeof(bg_meta), "%s %u/%u", ui_tr("已下载"),
                 (unsigned)s_weather_bg_status.installed_count, (unsigned)WEATHER_BG_SCENE_COUNT);
    } else {
        snprintf(bg_meta, sizeof(bg_meta), "%s", ui_tr("内置底图"));
    }
    fitted_align(fb, 632, 934, row_val_px, bg_meta, 280, EPD_DRAW_ALIGN_RIGHT, false);

    if (show_clear) {
        EpdRect clear_btn = weather_bg_clear_button();
        if (s_weather_bg_clear_confirm) {
            ui_fill_round_rect_raw(fb, clear_btn, 14, UI_GRAY_BLACK);
            ui_text_fixed_vc(fb, clear_btn.x + clear_btn.width / 2, clear_btn.y + clear_btn.height / 2,
                             btn_px, "确认清空", EPD_DRAW_ALIGN_CENTER, true);
        } else {
            draw_stroke_rect(fb, clear_btn, 14, 2, 0x80);
            text(fb, clear_btn.x + clear_btn.width / 2, clear_btn.y + clear_btn.height / 2,
                 btn_px, "清空背景", EPD_DRAW_ALIGN_CENTER);
        }
    }
    EpdRect sync_btn = weather_bg_sync_button(show_clear);
    int sync_cy = sync_btn.y + sync_btn.height / 2;
    if (bg_busy) {
        draw_stroke_rect(fb, sync_btn, 14, 2, 0x70);
        text(fb, sync_btn.x + sync_btn.width / 2, sync_cy, btn_px, "取消下载", EPD_DRAW_ALIGN_CENTER);
    } else if (show_clear) {
        ui_fill_round_rect_raw(fb, sync_btn, 14, 0xe0);
        draw_stroke_rect(fb, sync_btn, 14, 2, 0x30);
        const char *sync_lbl = s_weather_bg_status.installed_count >= WEATHER_BG_SCENE_COUNT ? "更新背景" : "下载背景";
        text(fb, sync_btn.x + sync_btn.width / 2, sync_cy, btn_px, sync_lbl, EPD_DRAW_ALIGN_CENTER);
    } else {
        ui_fill_round_rect_raw(fb, sync_btn, 14, 0xe0);
        draw_stroke_rect(fb, sync_btn, 14, 2, 0x30);
        const char *dl_lbl = ui_tr("下载天气背景");
        int dw = ui_text_fixed_width_px(btn_px, dl_lbl);
        int start_x = sync_btn.x + (sync_btn.width - (22 + 8 + dw)) / 2;
        ui_draw_icon(fb, start_x + 11, sync_cy, 22, UI_ICON_DOWNLOAD, UI_GRAY_BLACK);
        ui_text_fixed_vc(fb, start_x + 30, sync_cy, btn_px, dl_lbl, EPD_DRAW_ALIGN_LEFT, false);
    }

    const char *weather_hint = s_notice[0] ? s_notice : s_weather_bg_status.notice;
    if (weather_hint[0]) {
        fitted_align(fb, 342, 1074, comp_px_cap(19, 24), weather_hint, 612, EPD_DRAW_ALIGN_CENTER, false);
    }
}

/* ---- 总绘制入口 / Master Render Entry ---- */

static void render(app_ctx_t *ctx, uint8_t *fb) {
    (void)ctx;
    ui_clear_page(fb);
    const app_weather_view_t *v = app_weather_view();
    if (s_page == COMP_PAGE_HOME) {
        render_home_components(fb, v);
    } else if (s_page == COMP_PAGE_THEME_LIST) {
        render_theme_list(fb);
    } else if (s_page == COMP_PAGE_THEME_PACK) {
        render_theme_pack(fb);
    } else if (s_page == COMP_PAGE_WEATHER) {
        render_weather_settings(fb, v);
    } else {
        ui_nav_status(fb);
        ui_text(fb, 36, 91, 52, "所在城市", EPD_DRAW_ALIGN_LEFT, false);
        fitted(fb, 36, 193, 24, v->has_city ? v->city.name : "尚未选择城市", 380);
        ui_draw_control_frame(fb, (EpdRect){440, 165, 208, 56}, 8, 0);
        ui_draw_icon(fb, 468, 193, 24, UI_ICON_RADIO_TOWER, 0);
        text(fb, 560, 193, 24, "自动定位", EPD_DRAW_ALIGN_CENTER);
        fitted(fb, 36, 235, 20,
               s_notice[0] ? s_notice : v->state == APP_WEATHER_LOADING ? "正在查询…"
               : v->notice[0] ? v->notice : "输入中文或拼音，点搜索后选择匹配城市",
               612);
        ui_text_input_draw(fb, &s_edit, (EpdRect){36, 270, 480, 68}, 28, false, NULL);
        ui_draw_control_frame(fb, (EpdRect){540, 270, 108, 68}, 16, 0);
        text(fb, 594, 304, 26, "搜索", EPD_DRAW_ALIGN_CENTER);
        if (!s_keyboard_visible) {
            for (unsigned i = 0; i < v->result_count; i++) {
                const weather_location_t *city = &v->results[i];
                EpdRect row = city_result_row(i);
                char value[256];
                fitted(fb, 48, row.y + 26, 36, city->name, 550);
                snprintf(value, sizeof(value), "%s · %s", city->admin2, city->admin1);
                fitted(fb, 48, row.y + 62, 24, value, 550);
                ui_draw_icon(fb, 634, row.y + 42, 28, UI_ICON_CHEVRON_RIGHT, 0);
                ui_draw_separator(fb, row.y + row.height - 1, row.x, row.width, 0x90);
            }
            if (v->result_total) {
                EpdRect prev = city_page_button(false), next = city_page_button(true);
                char page[64];
                snprintf(page, sizeof(page), ui_tr("%u / %u   共%u个地点"), v->result_page + 1,
                         (v->result_total + WEATHER_CITY_LIMIT - 1) / WEATHER_CITY_LIMIT, v->result_total);
                text(fb, 342, 1068, 24, page, EPD_DRAW_ALIGN_CENTER);
                if (v->result_page) ui_draw_icon(fb, prev.x + prev.width / 2, 1068, 32, UI_ICON_CHEVRON_LEFT, 0);
                if ((v->result_page + 1) * WEATHER_CITY_LIMIT < v->result_total)
                    ui_draw_icon(fb, next.x + next.width / 2, 1068, 32, UI_ICON_CHEVRON_RIGHT, 0);
            }
        }
        if (s_keyboard_visible) ui_keyboard_draw(fb, 560);
    }
    system_nav(fb);
}

/* ---- 键盘、分页与返回流转 / Keyboard, Horizontal Paging & Back Navigation ---- */

static app_redraw_t comp_step_page(int delta) {
    if (!delta) return APP_REDRAW_NONE;
    int step = delta > 0 ? 1 : -1;
    if (s_page == COMP_PAGE_HOME) {
        s_home_tab = (comp_home_tab_t)(((int)s_home_tab + step + COMP_HOME_TAB_COUNT) % COMP_HOME_TAB_COUNT);
        s_notice[0] = 0;
        return APP_REDRAW_PAGE;
    }
    if (s_page == COMP_PAGE_THEME_LIST) {
        unsigned pages = theme_custom_page_count();
        int next = (int)s_custom_page + step;
        if (next < 0 || next >= (int)pages) return APP_REDRAW_NONE;
        s_custom_page = (unsigned)next;
        return APP_REDRAW_PAGE;
    }
    if (s_page == COMP_PAGE_THEME_PACK) {
        unsigned pages = theme_pack_page_count();
        int next = (int)s_theme_pack_page + step;
        if (next < 0 || next >= (int)pages) return APP_REDRAW_NONE;
        s_theme_clear_confirm = false;
        s_theme_pack_page = (unsigned)next;
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}

static app_redraw_t keyboard_paint(app_ctx_t *ctx, bool force) {
    ui_keyboard_update_t dirty = ui_keyboard_update(ctx->fb, 560, (EpdRect){36, 270, 480, 68}, 28, false, NULL, force);
    s_area = dirty.area;
    s_detail = dirty.layout;
    s_settle = dirty.settle;
    return s_area.width ? APP_REDRAW_AREA : APP_REDRAW_NONE;
}

static bool keyboard_hide(void) {
    if (!s_keyboard_visible) return false;
    s_keyboard_visible = false;
    ui_keyboard_release();
    ui_keyboard_hold_cancel();
    return true;
}

static app_redraw_t submit(void) {
    if (ui_keyboard_pending()) snprintf(s_notice, sizeof(s_notice), ui_tr("请先选择候选字"));
    else if (!weather_query_valid(s_query)) snprintf(s_notice, sizeof(s_notice), ui_tr("请输入2至64个汉字或字母"));
    else {
        keyboard_hide();
        s_notice[0] = 0;
        if (!app_weather_request(APP_WEATHER_SEARCH, s_query))
            snprintf(s_notice, sizeof(s_notice), ui_tr("暂不能搜索，请稍后重试并检查网络与时间"));
    }
    return APP_REDRAW_PAGE;
}

static app_redraw_t edited(app_ctx_t *ctx) {
    const app_weather_view_t *v = app_weather_view();
    bool old_results = v->result_count || v->notice[0] || s_notice[0];
    s_notice[0] = 0;
    app_weather_clear_search();
    return old_results ? APP_REDRAW_PAGE : keyboard_paint(ctx, true);
}

static void back(app_ctx_t *ctx) {
    if (s_page == COMP_PAGE_CITY) {
        app_weather_cancel();
        ui_keyboard_end();
        app_weather_clear_search();
        s_keyboard_visible = s_keyboard_bound = false;
        s_page = COMP_PAGE_WEATHER;
        s_notice[0] = 0;
    } else if (s_page == COMP_PAGE_WEATHER) {
        s_page = COMP_PAGE_HOME;
        s_notice[0] = 0;
    } else if (s_page == COMP_PAGE_THEME_PACK) {
        s_pending_job = THEME_PENDING_NONE;
        theme_bg_cancel();
        sync_bulk_io(false);
        s_theme_clear_confirm = false;
        s_notice[0] = 0;
        s_page = COMP_PAGE_THEME_LIST;
        ui_header_bg_sync();
        refresh_theme_views();
    } else if (s_page == COMP_PAGE_THEME_LIST) {
        s_pending_job = THEME_PENDING_NONE;
        theme_bg_cancel();
        sync_bulk_io(false);
        s_theme_clear_confirm = false;
        s_notice[0] = 0;
        s_page = COMP_PAGE_HOME;
        ui_header_bg_sync();
        refresh_theme_views();
    } else {
        ctx->request_return = true;
    }
}

static app_redraw_t nav_bar_gesture(app_ctx_t *ctx, int x, int y) {
    if (y < UI_NAV_TOP) return APP_REDRAW_NONE;
    if (x >= 36 && x < 330) {
        back(ctx);
        return ctx->request_return ? APP_REDRAW_NONE : APP_REDRAW_PAGE;
    }
    if (x >= 354 && x < 648) {
        ui_nav_request(ctx, 0);
        return APP_REDRAW_NONE;
    }
    return APP_REDRAW_NONE;
}

/* ---- 手势分发：主题总览与系列详情 / Gestures: Theme Overview & Pack Detail ---- */

static app_redraw_t gesture_theme_list(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if ((ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R) &&
        ev->y0 >= COMP_VIEW_TOP && ev->y0 < UI_NAV_TOP) {
        return comp_step_page(ev->type == UI_GESTURE_SWIPE_L ? 1 : -1);
    }
    if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
    int x = ev->x0, y = ev->y0;
    if (y >= UI_NAV_TOP) return nav_bar_gesture(ctx, x, y);

    if (y < COMP_VIEW_TOP) {
        if (ui_rect_hit(theme_master_toggle_rect(), x, y)) {
            theme_bg_mode_t cur = theme_bg_mode();
            theme_bg_mode_t target = THEME_BG_MODE_OFF;
            if (cur != THEME_BG_MODE_OFF) {
                s_theme_last_on_mode = cur;
                target = THEME_BG_MODE_OFF;
            } else {
                target = s_theme_last_on_mode == THEME_BG_MODE_FIXED ? THEME_BG_MODE_FIXED : THEME_BG_MODE_AUTO;
            }
            if (!theme_bg_select(theme_bg_active_pack_code(), target, theme_bg_active_fixed_key())) {
                snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("设置保存失败，请稍后重试"));
            } else {
                s_notice[0] = 0;
                ui_header_bg_sync();
                refresh_theme_views();
            }
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }

    if (theme_custom_page_count() > 1u) {
        if (ui_rect_hit(pager_prev_rect(), x, y)) return comp_step_page(-1);
        if (ui_rect_hit(pager_next_rect(), x, y)) return comp_step_page(1);
    }

    // 「选择」提示按钮：跳到下方本地图片区首行（在线主题系列已移除）。
    if (ui_rect_hit(theme_hero_manage_button(), x, y)) {
        s_custom_page = 0;
        return APP_REDRAW_PAGE;
    }

    // 刷新本地图片列表。/ Refresh the local image list.
    if (ui_rect_hit(theme_custom_refresh_button(), x, y)) {
        theme_bg_custom_scan();
        s_custom_count = theme_bg_custom_list(s_custom_items, THEME_BG_CUSTOM_MAX_ITEMS);
        theme_custom_clamp_page();
        snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("已刷新本地图片"));
        refresh_theme_views();
        return APP_REDRAW_PAGE;
    }

    // 恢复默认：清除自定义选择，回到原内置背景。/ Restore default: clear custom selection.
    if (ui_rect_hit(theme_custom_clear_button(), x, y)) {
        if (theme_bg_custom_selected()[0]) {
            if (theme_bg_custom_select("")) {
                snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("已恢复默认背景"));
            } else {
                snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("设置保存失败，请稍后重试"));
            }
        } else {
            snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("尚未设置自定义背景"));
        }
        ui_header_bg_sync();
        refresh_theme_views();
        return APP_REDRAW_PAGE;
    }

    unsigned start = s_custom_page * COMP_CUSTOM_PER_PAGE;
    unsigned end = start + COMP_CUSTOM_PER_PAGE;
    if (end > s_custom_count) end = s_custom_count;
    for (unsigned idx = start; idx < end; ++idx) {
        if (ui_rect_hit(theme_custom_row(idx - start), x, y)) {
            if (theme_bg_custom_select(s_custom_items[idx].name)) {
                theme_bg_mode_t cur = theme_bg_mode();
                if (cur == THEME_BG_MODE_OFF) {
                    theme_bg_select(theme_bg_active_pack_code(),
                                    s_theme_last_on_mode == THEME_BG_MODE_FIXED
                                        ? THEME_BG_MODE_FIXED : THEME_BG_MODE_AUTO,
                                    theme_bg_active_fixed_key());
                }
                snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("背景已切换"));
            } else {
                snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("设置保存失败，请稍后重试"));
            }
            ui_header_bg_sync();
            refresh_theme_views();
            return APP_REDRAW_PAGE;
        }
    }
    return APP_REDRAW_NONE;
}

static app_redraw_t gesture_theme_pack(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if ((ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R) &&
        ev->y0 >= COMP_VIEW_TOP && ev->y0 < UI_NAV_TOP) {
        return comp_step_page(ev->type == UI_GESTURE_SWIPE_L ? 1 : -1);
    }
    if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
    int x = ev->x0, y = ev->y0;
    if (y >= UI_NAV_TOP) return nav_bar_gesture(ctx, x, y);

    if (y < COMP_VIEW_TOP) {
        if (ui_rect_hit(theme_pack_back_rect(), x, y)) {
            back(ctx);
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }

    if (theme_pack_page_count() > 1u) {
        if (ui_rect_hit(pager_prev_rect(), x, y)) return comp_step_page(-1);
        if (ui_rect_hit(pager_next_rect(), x, y)) return comp_step_page(1);
    }

    for (unsigned i = 0; i < 2u; ++i) {
        if (!ui_rect_hit(theme_pack_mode_tab(i), x, y)) continue;
        s_theme_clear_confirm = false;
        theme_bg_mode_t target = (i == 0u) ? THEME_BG_MODE_AUTO : THEME_BG_MODE_FIXED;
        const char *key = (target == THEME_BG_MODE_FIXED) ? theme_pack_pick_fixed_key() : theme_bg_active_fixed_key();
        if (!theme_bg_select(s_pack_view.code, target, key)) {
            snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("设置保存失败，请稍后重试"));
        } else {
            s_notice[0] = 0;
            ui_header_bg_sync();
            refresh_theme_views();
        }
        return APP_REDRAW_PAGE;
    }

    if (ui_rect_hit(theme_pack_sync_button(), x, y)) {
        s_theme_clear_confirm = false;
        if (theme_job_active()) {
            s_pending_job = THEME_PENDING_NONE;
            s_notice[0] = 0;
            theme_bg_cancel();
            refresh_theme_views();
        } else {
            s_pending_job = THEME_PENDING_PACK;
            snprintf(s_pending_pack, sizeof(s_pending_pack), "%s", s_pack_view.code);
            snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("正在同步主题背景…"));
        }
        return APP_REDRAW_PAGE;
    }

    if (ui_rect_hit(theme_pack_clear_button(), x, y)) {
        if (theme_job_active() || !s_pack_view.installed_count) return APP_REDRAW_NONE;
        if (!s_theme_clear_confirm) {
            s_theme_clear_confirm = true;
            s_notice[0] = 0;
            return APP_REDRAW_PAGE;
        }
        s_theme_clear_confirm = false;
        s_notice[0] = 0;
        (void)theme_bg_clear_pack_cache(s_pack_view.code);
        ui_header_bg_sync();
        refresh_theme_views();
        return APP_REDRAW_PAGE;
    }

    if (theme_pack_is_solar_grid()) {
        unsigned start = s_theme_pack_page * COMP_THEME_SOLAR_PER_PAGE;
        unsigned end = start + COMP_THEME_SOLAR_PER_PAGE;
        if (end > THEME_BG_TERM_COUNT) end = THEME_BG_TERM_COUNT;
        for (unsigned i = start; i < end; ++i) {
            if (!ui_rect_hit(theme_bg_term_cell(i - start), x, y)) continue;
            s_theme_clear_confirm = false;
            if (theme_job_active()) {
                snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("下载中，请稍候或先取消"));
                return APP_REDRAW_PAGE;
            }
            const theme_bg_item_view_t *item = &s_pack_view.items[i];
            if (item->installed) {
                if (!theme_bg_select(s_pack_view.code, THEME_BG_MODE_FIXED, item->key)) {
                    snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("设置保存失败，请稍后重试"));
                } else {
                    snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("已设为固定显示，不参与自动轮换"));
                    ui_header_bg_sync();
                    refresh_theme_views();
                }
            } else {
                s_pending_job = THEME_PENDING_ITEM;
                snprintf(s_pending_pack, sizeof(s_pending_pack), "%s", s_pack_view.code);
                snprintf(s_pending_item, sizeof(s_pending_item), "%s", item->key);
                snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("正在下载所选背景图…"));
            }
            return APP_REDRAW_PAGE;
        }
    } else if (s_pack_view.item_count > 0) {
        unsigned start = s_theme_pack_page * COMP_THEME_GALLERY_PER_PAGE;
        unsigned end = start + COMP_THEME_GALLERY_PER_PAGE;
        if (end > s_pack_view.item_count) end = s_pack_view.item_count;
        for (unsigned idx = start; idx < end; ++idx) {
            if (!ui_rect_hit(theme_pack_gallery_cell(idx - start), x, y)) continue;
            s_theme_clear_confirm = false;
            if (theme_job_active()) {
                snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("下载中，请稍候或先取消"));
                return APP_REDRAW_PAGE;
            }
            const theme_bg_item_view_t *item = &s_pack_view.items[idx];
            if (item->installed) {
                if (!theme_bg_select(s_pack_view.code, THEME_BG_MODE_FIXED, item->key)) {
                    snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("设置保存失败，请稍后重试"));
                } else {
                    snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("已设为固定显示，不参与自动轮换"));
                    ui_header_bg_sync();
                    refresh_theme_views();
                }
            } else {
                s_pending_job = THEME_PENDING_ITEM;
                snprintf(s_pending_pack, sizeof(s_pending_pack), "%s", s_pack_view.code);
                snprintf(s_pending_item, sizeof(s_pending_item), "%s", item->key);
                snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("正在下载所选背景图…"));
            }
            return APP_REDRAW_PAGE;
        }
    }

    if (s_theme_clear_confirm) {
        s_theme_clear_confirm = false;
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}

/* ---- 总手势入口 / Master Gesture Router ---- */

static app_redraw_t gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (s_page == COMP_PAGE_CITY) {
        if (ev->type == UI_GESTURE_PRESS) {
            if (!s_keyboard_visible) return APP_REDRAW_NONE;
            ui_keyboard_hold_start(ev->x0, ev->y0, 560, ctx->now_ms);
            return ui_keyboard_press(ev->x0, ev->y0, 560, ctx->now_ms) ? keyboard_paint(ctx, false) : APP_REDRAW_NONE;
        }
        bool feedback = ui_keyboard_release();
        ui_keyboard_hold_cancel();
        if (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R) {
            bool changed = s_keyboard_visible && ev->x0 >= 24 && ev->x0 < 660 && ev->y0 >= 560 && ev->y0 < 1070 &&
                ui_keyboard_page(ev->type == UI_GESTURE_SWIPE_L ? 1 : -1);
            return changed || feedback ? keyboard_paint(ctx, false) : APP_REDRAW_NONE;
        }
        if (ev->type != UI_GESTURE_TAP) return feedback ? keyboard_paint(ctx, false) : APP_REDRAW_NONE;
        int x = ev->x0, y = ev->y0;
        if (s_keyboard_visible && x >= 24 && x < 660 && y >= 560 && y < 1070) {
            ui_keyboard_result_t result = ui_keyboard_tap(x, y, 560, ctx->now_ms);
            if (result == UI_KEYBOARD_DONE) return submit();
            if (result == UI_KEYBOARD_CHANGED) return edited(ctx);
            return feedback ? keyboard_paint(ctx, false) : APP_REDRAW_NONE;
        }
        if (x >= 36 && x < 516 && y >= 270 && y < 338) {
            bool opened = !s_keyboard_visible;
            if (!s_keyboard_bound) {
                ui_keyboard_begin(&s_edit, false);
                s_keyboard_bound = true;
            }
            s_keyboard_visible = true;
            ui_text_input_tap(&s_edit, (EpdRect){36, 270, 480, 68}, 28, false, NULL, x, y);
            return opened ? APP_REDRAW_PAGE : keyboard_paint(ctx, true);
        }
        if (x >= 540 && x < 648 && y >= 270 && y < 338) return submit();
        const app_weather_view_t *page = app_weather_view();
        if (!s_keyboard_visible && page->result_total &&
            (ui_rect_hit(city_page_button(false), x, y) || ui_rect_hit(city_page_button(true), x, y))) {
            unsigned next = page->result_page;
            if (x < 108 && next) --next;
            else if (x >= 576 && (next + 1) * WEATHER_CITY_LIMIT < page->result_total) ++next;
            if (next != page->result_page && !app_weather_search(s_query, next))
                snprintf(s_notice, sizeof(s_notice), ui_tr("暂不能搜索，请稍后重试并检查网络与时间"));
            return APP_REDRAW_PAGE;
        }
        bool results_visible = !s_keyboard_visible;
        bool hidden = keyboard_hide();
        if (y >= 165 && y < 221 && x >= 440 && x < 648) {
            s_notice[0] = 0;
            if (!app_weather_request(APP_WEATHER_LOCATE, NULL))
                snprintf(s_notice, sizeof(s_notice), ui_tr("暂不能定位，请稍后重试并检查网络与时间"));
            return APP_REDRAW_PAGE;
        }
        if (results_visible) {
            const app_weather_view_t *v = app_weather_view();
            for (unsigned i = 0; i < v->result_count; i++) {
                if (ui_rect_hit(city_result_row(i), x, y)) {
                    weather_location_t city = v->results[i];
                    if (app_weather_select(&city)) {
                        ui_keyboard_end();
                        s_keyboard_visible = s_keyboard_bound = false;
                        s_page = COMP_PAGE_WEATHER;
                        s_notice[0] = 0;
                        (void)app_weather_request(APP_WEATHER_FETCH, NULL);
                    } else {
                        snprintf(s_notice, sizeof(s_notice), ui_tr("保存失败，请检查设置存储"));
                    }
                    return APP_REDRAW_PAGE;
                }
            }
        }
        if (y >= UI_NAV_TOP) {
            if (x >= 354 && x < 648) {
                ui_nav_request(ctx, 0);
                return hidden ? APP_REDRAW_PAGE : APP_REDRAW_NONE;
            }
            if (x >= 36 && x < 330) {
                if (hidden) return APP_REDRAW_PAGE;
                back(ctx);
                return APP_REDRAW_PAGE;
            }
        }
        return hidden ? APP_REDRAW_PAGE : feedback ? keyboard_paint(ctx, false) : APP_REDRAW_NONE;
    }

    if (s_page == COMP_PAGE_THEME_LIST) return gesture_theme_list(ctx, ev);
    if (s_page == COMP_PAGE_THEME_PACK) return gesture_theme_pack(ctx, ev);

    if (s_page == COMP_PAGE_HOME && (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R)) {
        if (ev->y0 < UI_NAV_TOP) return comp_step_page(ev->type == UI_GESTURE_SWIPE_L ? 1 : -1);
        return APP_REDRAW_NONE;
    }
    if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
    int x = ev->x0, y = ev->y0;
    if (y >= UI_NAV_TOP) return nav_bar_gesture(ctx, x, y);

    if (s_page == COMP_PAGE_HOME) {
        for (unsigned t = 0; t < COMP_HOME_TAB_COUNT; ++t) {
            if (ui_rect_hit(home_seg_tab_rect(t), x, y)) {
                if (s_home_tab != (comp_home_tab_t)t) {
                    s_home_tab = (comp_home_tab_t)t;
                    s_notice[0] = 0;
                    return APP_REDRAW_PAGE;
                }
                return APP_REDRAW_NONE;
            }
        }
        if (s_home_tab == COMP_HOME_TAB_LAYOUT) {
            for (unsigned slot = 0; slot < APP_HOME_SLOT_COUNT; ++slot) {
                if (ui_rect_hit(mini_slot_rect(slot), x, y) || ui_rect_hit(slot_card_rect(slot), x, y)) {
                    if (s_editing_slot != slot) {
                        s_editing_slot = slot;
                        s_notice[0] = 0;
                        return APP_REDRAW_PAGE;
                    }
                    return APP_REDRAW_NONE;
                }
            }
            if (ui_rect_hit(swap_slots_button(), x, y)) {
                app_home_widget_t top = app_home_component_at(APP_HOME_SLOT_TOP);
                app_home_widget_t bottom = app_home_component_at(APP_HOME_SLOT_BOTTOM);
                if (top == bottom) return APP_REDRAW_NONE;
                if (!app_home_components_save_pair(bottom, top))
                    snprintf(s_notice, sizeof(s_notice), ui_tr("设置保存失败，请稍后重试"));
                else s_notice[0] = 0;
                return APP_REDRAW_PAGE;
            }
            for (unsigned i = 0; i < sizeof(s_choices) / sizeof(s_choices[0]); ++i) {
                if (ui_rect_hit(widget_card_rect(i), x, y)) {
                    if (!app_home_component_set(s_editing_slot, s_choices[i]))
                        snprintf(s_notice, sizeof(s_notice), ui_tr("设置保存失败，请稍后重试"));
                    else {
                        s_notice[0] = 0;
                        if (!app_home_has_widget(APP_HOME_WIDGET_WEATHER)) app_weather_cancel();
                    }
                    return APP_REDRAW_PAGE;
                }
            }
            return APP_REDRAW_NONE;
        }
        if (ui_rect_hit(theme_bg_row(), x, y)) {
            theme_bg_refresh_local();
            ui_header_bg_sync();
            s_theme_clear_confirm = false;
            s_notice[0] = 0;
            s_custom_page = 0;
            s_page = COMP_PAGE_THEME_LIST;
            refresh_theme_views();
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(weather_settings_row(), x, y)) {
            s_page = COMP_PAGE_WEATHER;
            s_notice[0] = 0;
            s_weather_bg_clear_confirm = false;
            weather_bg_refresh_local();
            ui_weather_sync(app_weather_view(), app_weather_now());
            refresh_weather_bg_status();
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(streak_toggle_row(), x, y)) {
            if (!app_home_set_streak_visible(!app_home_streak_visible()))
                snprintf(s_notice, sizeof(s_notice), ui_tr("设置保存失败，请稍后重试"));
            else s_notice[0] = 0;
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(stats_style_row(), x, y)) {
            uint8_t target = (uint8_t)((app_home_stats_style() + 1u) % 3u);
            if (x >= 372 && x < 630) {
                int idx = (x - 372) / 86;
                if (idx >= 0 && idx < 3) target = (uint8_t)idx;
            }
            if (!app_home_set_stats_style(target))
                snprintf(s_notice, sizeof(s_notice), ui_tr("设置保存失败，请稍后重试"));
            else s_notice[0] = 0;
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(reading_style_row(), x, y)) {
            uint8_t target = (uint8_t)((app_home_reading_style() + 1u) % APP_HOME_READING_STYLE_COUNT);
            if (x >= 372 && x < 630) {
                int idx = (x - 372) / 86;
                if (idx >= 0 && idx < (int)APP_HOME_READING_STYLE_COUNT) target = (uint8_t)idx;
            }
            if (!app_home_set_reading_style(target))
                snprintf(s_notice, sizeof(s_notice), ui_tr("设置保存失败，请稍后重试"));
            else s_notice[0] = 0;
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }

    // 天气设置页 / Weather settings page.
    if (ui_rect_hit(weather_city_row(), x, y)) {
        s_weather_bg_clear_confirm = false;
        city_begin();
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit(weather_auto_row(), x, y)) {
        s_weather_bg_clear_confirm = false;
        if (!app_weather_set_auto_refresh(!app_weather_view()->auto_refresh))
            snprintf(s_notice, sizeof(s_notice), ui_tr("设置保存失败，请稍后重试"));
        else s_notice[0] = 0;
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit(weather_bg_row(), x, y)) {
        bool bg_busy = s_weather_bg_status.busy || s_weather_bg_pending_sync;
        bool show_clear = !bg_busy && s_weather_bg_status.installed_count > 0;
        if (show_clear && ui_rect_hit(weather_bg_clear_button(), x, y)) {
            if (!s_weather_bg_clear_confirm) {
                s_weather_bg_clear_confirm = true;
                snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("再次点击确认清空天气背景"));
                return APP_REDRAW_PAGE;
            }
            s_weather_bg_clear_confirm = false;
            s_notice[0] = 0;
            (void)weather_bg_clear_cache();
            ui_weather_sync(app_weather_view(), app_weather_now());
            refresh_weather_bg_status();
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(weather_bg_sync_button(show_clear), x, y)) {
            s_weather_bg_clear_confirm = false;
            s_notice[0] = 0;
            if (bg_busy) {
                s_weather_bg_pending_sync = false;
                weather_bg_cancel();
                snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("正在取消下载…"));
            } else {
                s_weather_bg_pending_sync = true;
                snprintf(s_weather_bg_status.notice, sizeof(s_weather_bg_status.notice), "%s", ui_tr("正在同步天气背景…"));
            }
            return APP_REDRAW_PAGE;
        }
        if (s_weather_bg_clear_confirm) {
            s_weather_bg_clear_confirm = false;
            s_notice[0] = 0;
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    s_weather_bg_clear_confirm = false;
    ui_weather_action_t action = ui_weather_hit(weather_preview_rect(), x, y);
    if (action == UI_WEATHER_SETTINGS) {
        s_page = COMP_PAGE_HOME;
        s_notice[0] = 0;
        return APP_REDRAW_PAGE;
    }
    if (action == UI_WEATHER_CITY) {
        city_begin();
        return APP_REDRAW_PAGE;
    }
    if (action == UI_WEATHER_TODAY || action == UI_WEATHER_TOMORROW) {
        s_tomorrow = (action == UI_WEATHER_TOMORROW);
        ui_weather_ensure_day(app_weather_view(), app_weather_now(), s_tomorrow);
        return APP_REDRAW_PAGE;
    }
    if (action == UI_WEATHER_REFRESH) {
        (void)app_weather_request(APP_WEATHER_FETCH, NULL);
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}

/* ---- 周期轮询、按键与页面描述 / Tick, Hardware Keys & App Descriptor ---- */

static app_redraw_t tick(app_ctx_t *ctx) {
    if (ctx->consumed) return APP_REDRAW_NONE;
    if (s_page == COMP_PAGE_THEME_LIST || s_page == COMP_PAGE_THEME_PACK) {
        if (s_pending_job != THEME_PENDING_NONE) {
            theme_pending_job_t job = s_pending_job;
            s_pending_job = THEME_PENDING_NONE;
            s_notice[0] = 0;
            sync_bulk_io(true);
            bool started = false;
            if (job == THEME_PENDING_CATALOG) started = theme_bg_start_sync_catalog();
            else if (job == THEME_PENDING_PACK) started = theme_bg_start_sync_pack(s_pending_pack);
            else if (job == THEME_PENDING_ITEM) started = theme_bg_start_download_pack_item(s_pending_pack, s_pending_item);
            if (!started) sync_bulk_io(false);
            refresh_theme_views();
            // 首帧已展示同步状态且 s_theme_bg_rev 已吸收初始递增，启动成功时不重复刷新；失败时重绘展示提示。
            // Refresh #1 already painted the syncing state and absorbed the initial revision; redraw only if launch failed.
            return started ? APP_REDRAW_NONE : APP_REDRAW_PAGE;
        }
        theme_bg_status_t st = {0};
        theme_bg_get_status(&st);
        if (st.revision != s_theme_bg_rev) {
            s_theme_bg_rev = st.revision;
            if (!st.busy) {
                sync_bulk_io(false);
                ui_header_bg_sync();
            }
            refresh_theme_views();
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (s_page == COMP_PAGE_WEATHER) {
        if (s_weather_bg_pending_sync) {
            s_weather_bg_pending_sync = false;
            s_notice[0] = 0;
            sync_bulk_io(true);
            bool started = weather_bg_start_sync_all();
            if (!started) sync_bulk_io(false);
            refresh_weather_bg_status();
            return started ? APP_REDRAW_NONE : APP_REDRAW_PAGE;
        }
        weather_bg_status_t wst = {0};
        weather_bg_get_status(&wst);
        if (wst.revision != s_weather_bg_rev) {
            s_weather_bg_rev = wst.revision;
            s_weather_bg_status = wst;
            if (!wst.busy) {
                sync_bulk_io(false);
                ui_weather_sync(app_weather_view(), app_weather_now());
            }
            return APP_REDRAW_PAGE;
        }
    }
    if (app_weather_poll(s_page != COMP_PAGE_CITY && app_home_has_widget(APP_HOME_WIDGET_WEATHER))) {
        ui_weather_sync(app_weather_view(), app_weather_now());
        return APP_REDRAW_PAGE;
    }
    if (s_page == COMP_PAGE_WEATHER && ui_weather_poll(app_weather_view(), app_weather_now()))
        return APP_REDRAW_PAGE;
    if (s_page == COMP_PAGE_CITY && s_keyboard_visible) {
        bool held = !ctx->released && ctx->touch && ctx->touch->touched && ctx->touch->count == 1;
        if (ui_keyboard_hold_tick(held, held ? ctx->touch->x : 0, held ? ctx->touch->y : 0, ctx->now_ms) ==
            UI_KEYBOARD_CHANGED) {
            return edited(ctx);
        }
        if (ui_keyboard_idle_tick(ctx->touch && ctx->touch->touched, ctx->now_ms) == UI_KEYBOARD_CHANGED)
            return keyboard_paint(ctx, false);
    }
    return APP_REDRAW_NONE;
}

static app_redraw_t key(app_ctx_t *ctx, int key_value) {
    if (key_value == UI_KEY_2) ui_nav_request(ctx, 0);
    else back(ctx);
    return APP_REDRAW_PAGE;
}

static bool present(app_ctx_t *ctx, app_redraw_t redraw) {
    if (redraw != APP_REDRAW_AREA) return false;
    display_refresh_intent_t intent = s_settle ? DISPLAY_REFRESH_SETTLE
        : s_detail ? DISPLAY_REFRESH_DETAIL : DISPLAY_REFRESH_FEEDBACK;
    guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, intent, s_area, DISPLAY_REFRESH_DEFAULT));
    s_settle = false;
    return true;
}

static display_rect_t area(app_ctx_t *ctx) {
    (void)ctx;
    return display_rect_from_epd(s_area);
}

static bool no_menu(app_ctx_t *ctx) {
    (void)ctx;
    return false;
}

static app_horizontal_zone_t comp_horizontal_zone(app_ctx_t *ctx, int x, int y) {
    (void)ctx;
    if (s_page == COMP_PAGE_HOME) {
        return y < UI_NAV_TOP ? APP_HORIZONTAL_TABS : APP_HORIZONTAL_DEFAULT;
    }
    if (s_page == COMP_PAGE_THEME_LIST || s_page == COMP_PAGE_THEME_PACK) {
        return (y >= COMP_VIEW_TOP && y < UI_NAV_TOP) ? APP_HORIZONTAL_TABS : APP_HORIZONTAL_DEFAULT;
    }
    if (s_page == COMP_PAGE_CITY && s_keyboard_visible && x >= 24 && x < 660 && y >= 560 && y < 1070) {
        return APP_HORIZONTAL_LOCAL;
    }
    return APP_HORIZONTAL_DEFAULT;
}

static app_redraw_t comp_step_tab(app_ctx_t *ctx, int delta) {
    (void)ctx;
    return comp_step_page(delta);
}

static app_back_result_t edge_back(app_ctx_t *ctx) {
    if (s_page == COMP_PAGE_CITY && keyboard_hide())
        return (app_back_result_t){APP_REDRAW_PAGE, true};
    back(ctx);
    return (app_back_result_t){ctx->request_return ? APP_REDRAW_NONE : APP_REDRAW_PAGE, true};
}

const app_desc_t app_components = {
    .edge_back = edge_back,
    .horizontal_zone = comp_horizontal_zone,
    .step_tab = comp_step_tab,
    .title = "首页组件",
    .detail = "上下区域、天气与多主题背景",
    .owns_keys = true,
    .enter_full = false,
    .menu_handle_enabled = no_menu,
    .on_enter = enter,
    .on_exit = leave,
    .on_before_lock=before_lock,
    .render = render,
    .present = present,
    .on_tick = tick,
    .on_gesture = gesture,
    .on_key = key,
    .area_hint = area,
};
