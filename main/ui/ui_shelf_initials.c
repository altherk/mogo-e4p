/*
 * 中文：书架首字母快捷检索抽屉纯绘制与布局计算；保持纯白底与清晰墨线以减少墨水屏残影。
 * English: Pure painting and layout for the shelf quick-initials drawer; crisp white ground and ink lines minimize ghosting.
 */
#include "ui_shelf_initials.h"
#include "assets/ui_icons.h"
#include "ui_locale.h"
#include <stdio.h>
#include <string.h>

enum {
    SHEET_RADIUS = 28,
    HEADER_Y = UI_SHELF_INITIALS_TOP + 24,
    HEADER_H = 60,
    BTN_Y = UI_SHELF_INITIALS_TOP + 26,
    BTN_H = 56,
    DIVIDER_Y = UI_SHELF_INITIALS_TOP + 94,
    GRID_X = 24,
    GRID_Y = UI_SHELF_INITIALS_TOP + 106,
    CELL_W = 84,
    CELL_H = 74,
    CELL_STEP_X = 92,
    CELL_STEP_Y = 84,
    KEY_RADIUS = 12,
};

// 读回值是 4 位灰阶，仅将深色字迹柔化为浅灰，不改动纯白底色。
// Readback is 4-bit gray; tint only dark ink to light gray while preserving the white ground.
static void tint_disabled_ink(uint8_t *fb, EpdRect r, uint8_t gray) {
    int x0 = r.x < 0 ? 0 : r.x;
    int y0 = r.y < 0 ? 0 : r.y;
    int x1 = r.x + r.width > UI_LOCK_WIDTH ? UI_LOCK_WIDTH : r.x + r.width;
    int y1 = r.y + r.height > UI_LOCK_HEIGHT ? UI_LOCK_HEIGHT : r.y + r.height;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            if (ui_read_pixel(fb, x, y) < 10) epd_draw_pixel(x, y, gray, fb);
        }
    }
}

static void fit_utf8_text(char *text, int px, int max_w) {
    while (*text && ui_text_fixed_width_px(px, text) > max_w) {
        size_t n = strlen(text) - 1;
        while (n && ((unsigned char)text[n] & 0xc0u) == 0x80u) --n;
        text[n] = 0;
    }
}

EpdRect ui_shelf_initials_sheet_rect(void) {
    return (EpdRect){0, UI_SHELF_INITIALS_TOP, UI_LOCK_WIDTH, UI_SHELF_INITIALS_HEIGHT};
}

EpdRect ui_shelf_initials_control_rect(int control) {
    if (control >= 0 && control <= UI_SHELF_INITIALS_CLEAR) {
        int col = control % 7;
        int row = control / 7;
        return (EpdRect){GRID_X + col * CELL_STEP_X, GRID_Y + row * CELL_STEP_Y, CELL_W, CELL_H};
    }
    if (control == UI_SHELF_INITIALS_BACKSPACE) return (EpdRect){364, BTN_Y, 82, BTN_H};
    if (control == UI_SHELF_INITIALS_KEYBOARD) return (EpdRect){456, BTN_Y, 120, BTN_H};
    if (control == UI_SHELF_INITIALS_CLOSE) return (EpdRect){586, BTN_Y, 70, BTN_H};
    return (EpdRect){0, 0, 0, 0};
}

int ui_shelf_initials_hit(int x, int y) {
    if (y < UI_SHELF_INITIALS_TOP || y >= UI_LOCK_HEIGHT || x < 0 || x >= UI_LOCK_WIDTH)
        return UI_SHELF_INITIALS_NONE;
    for (int i = 0; i < UI_SHELF_INITIALS_CONTROL_COUNT; ++i) {
        if (ui_rect_hit(ui_shelf_initials_control_rect(i), x, y)) return i;
    }
    return UI_SHELF_INITIALS_NONE;
}

bool ui_shelf_initials_control_enabled(const ui_shelf_initials_view_t *view, int control) {
    if (!view || control < 0 || control >= UI_SHELF_INITIALS_CONTROL_COUNT) return false;
    if (control <= UI_SHELF_INITIALS_OTHER) {
        return (view->avail_mask & (UINT32_C(1) << (unsigned)control)) != 0;
    }
    const bool has_filter = (view->prefix && view->prefix[0]) || (view->query && view->query[0]);
    if (control == UI_SHELF_INITIALS_CLEAR || control == UI_SHELF_INITIALS_BACKSPACE) return has_filter;
    return true;
}

void ui_shelf_initials_draw_control(uint8_t *fb, const ui_shelf_initials_view_t *view, int control) {
    if (!fb || !view || control < 0 || control >= UI_SHELF_INITIALS_CONTROL_COUNT) return;
    const EpdRect r = ui_shelf_initials_control_rect(control);
    const bool enabled = ui_shelf_initials_control_enabled(view, control);
    const bool pressed = enabled && view->pressed == control;

    ui_fill_rect_fast(r, UI_GRAY_WHITE, fb);
    if (pressed) {
        ui_fill_round_rect(fb, r, KEY_RADIUS, UI_GRAY_BLACK);
    } else {
        ui_fill_round_rect(fb, r, KEY_RADIUS, UI_GRAY_WHITE);
        if (enabled) {
            ui_draw_control_frame(fb, r, KEY_RADIUS, UI_GRAY_BLACK);
        } else {
            // 不可用字母使用 1px 浅灰细框，与可用黑框形成清晰对比。
            // Unavailable keys use a thin 1px light-gray outline for clear contrast against active black keys.
            ui_draw_round_rect(fb, r, KEY_RADIUS, UI_GRAY_LIGHT);
        }
    }

    const int cx = r.x + r.width / 2;
    const int cy = r.y + r.height / 2;
    if (control == UI_SHELF_INITIALS_CLOSE) {
        ui_draw_icon(fb, cx, cy, 30, UI_ICON_CHEVRON_DOWN, pressed ? UI_GRAY_WHITE : UI_GRAY_BLACK);
        return;
    }

    char letter_buf[2] = {0, 0};
    const char *label = NULL;
    int base_px = 22;
    if (control <= UI_SHELF_INITIALS_OTHER) {
        letter_buf[0] = control < 26 ? (char)('A' + control) : '#';
        label = letter_buf;
        base_px = 28;
    } else if (control == UI_SHELF_INITIALS_CLEAR) {
        label = ui_tr("清空");
        base_px = 21;
    } else if (control == UI_SHELF_INITIALS_BACKSPACE) {
        label = ui_tr("退格");
        base_px = 21;
    } else if (control == UI_SHELF_INITIALS_KEYBOARD) {
        label = ui_tr("全键盘");
        base_px = 21;
    }
    if (!label || !label[0]) return;

    int px = ui_text_fit_px(ui_text_effective_px(base_px), r.width - 10, r.height - 12, label);
    if (px <= 0) return;
    if (pressed) {
        ui_text_fixed_vc(fb, cx, cy, px, label, EPD_DRAW_ALIGN_CENTER, true);
    } else {
        ui_text_fixed_vc(fb, cx, cy, px, label, EPD_DRAW_ALIGN_CENTER, false);
        if (!enabled) tint_disabled_ink(fb, ui_inset_rect(r, 2), 0xb0);
    }
}

void ui_shelf_initials_draw(uint8_t *fb, const ui_shelf_initials_view_t *view) {
    if (!fb || !view) return;
    // 与阅读底部面板统一圆角白底轮廓，底边延展超出屏底以隐藏下圆角。
    // Match reader bottom sheets with a white top-rounded frame extended past the bottom edge.
    const EpdRect sheet = {0, UI_SHELF_INITIALS_TOP, UI_LOCK_WIDTH, UI_SHELF_INITIALS_HEIGHT + SHEET_RADIUS};
    ui_fill_round_rect(fb, sheet, SHEET_RADIUS, UI_GRAY_WHITE);
    ui_fill_rect_fast((EpdRect){0, UI_SHELF_INITIALS_TOP + SHEET_RADIUS, UI_LOCK_WIDTH,
                                UI_SHELF_INITIALS_HEIGHT - SHEET_RADIUS}, UI_GRAY_WHITE, fb);
    ui_draw_control_frame(fb, sheet, SHEET_RADIUS, 0x48);
    ui_fill_round_rect(fb, (EpdRect){292, UI_SHELF_INITIALS_TOP + 10, 100, 5}, 2, 0x80);

    // 顶栏状态：无输入时提示首字母检索，有输入时显示前缀与命中本数。
    // Header status: show title when idle, or active prefix + count / full query when filtering.
    char status[96];
    if (view->prefix && view->prefix[0]) {
        snprintf(status, sizeof(status), ui_tr("首字母：%s · %d本"), view->prefix, view->match_count);
    } else if (view->query && view->query[0]) {
        snprintf(status, sizeof(status), ui_tr("搜索：“%s”"), view->query);
    } else {
        snprintf(status, sizeof(status), "%s", ui_tr("首字母检索"));
    }
    const int title_w = 328;
    int title_px = ui_text_fit_px(ui_text_effective_px(24), title_w, HEADER_H - 8, status);
    if (title_px < 16) title_px = 16;
    fit_utf8_text(status, title_px, title_w);
    ui_text_fixed_vc(fb, 28, HEADER_Y + HEADER_H / 2, title_px, status, EPD_DRAW_ALIGN_LEFT, false);

    ui_shelf_initials_draw_control(fb, view, UI_SHELF_INITIALS_BACKSPACE);
    ui_shelf_initials_draw_control(fb, view, UI_SHELF_INITIALS_KEYBOARD);
    ui_shelf_initials_draw_control(fb, view, UI_SHELF_INITIALS_CLOSE);

    ui_hairline(fb, DIVIDER_Y, GRID_X, UI_LOCK_WIDTH - 2 * GRID_X, 0xb0);

    for (int i = 0; i <= UI_SHELF_INITIALS_CLEAR; ++i) {
        ui_shelf_initials_draw_control(fb, view, i);
    }
}
