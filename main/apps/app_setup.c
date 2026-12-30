/* 三步引导；配网可跳过，默认字体已内置为 MiSans。/ Three-step setup with optional Wi-Fi; MiSans is the built-in default face. */
#include "app_setup.h"
#include <stdio.h>
#include <string.h>
#include "app_registry.h"
#include "app_transfer_mode.h"
#include "display_geometry.h"
#include "home_components.h"
#include "settings.h"
#include "ui_gesture.h"
#include "ui_kit.h"
#include "ui_locale.h"
#include "weather_service.h"
#include "wifi_transfer.h"

static app_setup_mode_t mode;
static ui_language_t preview;
static setup_step_t step;
static app_home_widget_t slots[2];
static const char* notice;
static bool returning_from_wifi;
static bool wifi_ready;
static char wifi_ssid[33];
static int64_t wifi_polled_ms;
static const setup_step_t pages[] = { SETUP_LANGUAGE, SETUP_WIFI, SETUP_HOME };
enum { PAGE_COUNT = sizeof(pages) / sizeof(pages[0]) };
static bool load_slots;
static const bool full_modes[] = { true, true, false, false };
static const char* const widgets[] = { "最近阅读", "天气", "留白", "阅读统计", "迷你书库" };
static const app_home_widget_t choices[] = { APP_HOME_WIDGET_READING, APP_HOME_WIDGET_MINI_LIBRARY,
                                             APP_HOME_WIDGET_WEATHER, APP_HOME_WIDGET_JOURNAL,
                                             APP_HOME_WIDGET_EMPTY };
const app_desc_t* app_setup_start(app_setup_mode_t requested) {
    mode = requested;
    preview = ui_language();
    notice = NULL;
    returning_from_wifi = false;
    load_slots = true;
    setup_step_t saved = app_setup_step();
    // 旧版 NVS 的 SETUP_FONT 已移除，直接落到首页组件。
    // Legacy SETUP_FONT in NVS is retired; resume at home widgets instead.
    step = mode == APP_SETUP_RESUME      ? (saved == SETUP_FONT ? SETUP_HOME : saved)
           : mode == APP_SETUP_FONT_ONLY ? SETUP_HOME
                                         : SETUP_LANGUAGE;
    return app_setup_page();
}
static bool advance(setup_step_t next);
static bool read_wifi(void) {
    wifi_transfer_status_t status;
    wifi_transfer_get_status(&status);
    bool ready = status.mode == WIFI_TRANSFER_MODE_STA && status.network_ready;
    const char* ssid = ready ? status.wifi_ssid : "";
    bool changed = wifi_ready != ready || strcmp(wifi_ssid, ssid) != 0;
    wifi_ready = ready;
    snprintf(wifi_ssid, sizeof(wifi_ssid), "%s", ssid);
    return changed;
}
static void enter(app_ctx_t* ctx) {
    if (load_slots) {
        load_slots = false;
        app_weather_init();
        app_home_components_init(app_weather_view()->enabled);
        for (unsigned i = 0; i < 2; i++) slots[i] = app_home_component_at(i);
    }
    if (mode == APP_SETUP_RESUME && app_setup_step() == SETUP_FONT)
        (void)app_setup_save(preview, SETUP_HOME);
    if (step == SETUP_WIFI || returning_from_wifi) {
        read_wifi();
        wifi_polled_ms = ctx->now_ms;
        if (returning_from_wifi && app_transfer_take_setup_wifi_success() && wifi_ready &&
            step == SETUP_WIFI)
            advance(SETUP_HOME);
        returning_from_wifi = false;
    }
}
static bool modal(app_ctx_t* ctx) {
    (void)ctx;
    return true;
}
static bool no_menu(app_ctx_t* ctx) {
    (void)ctx;
    return false;
}
static void stop(app_ctx_t* ctx) {
    (void)ctx;
}
/* ---- 纸页与控件 / Page and controls ---- */
enum { LEFT = 40, WIDTH = 604, FOOT_Y = 1036, ROW_Y = 448, ROW_H = 94 };
static const EpdRect back_rect = { LEFT, 40, 160, 70 };
static EpdRect dirty;

static bool has_back(void) {
    return step != SETUP_LANGUAGE || mode != APP_SETUP_RESUME;
}
static EpdRect language_row(int i) {
    return (EpdRect){ LEFT, 356 + i * 143, WIDTH, 143 };
}
static EpdRect widget_cell(int i, int slot) {
    return (EpdRect){ 356 + slot * 144, ROW_Y + i * ROW_H, 144, ROW_H };
}
static EpdRect action_rect(bool primary) {
    bool split = step == SETUP_WIFI && !wifi_ready;
    return (EpdRect){ split && primary ? 312 : LEFT, FOOT_Y, split ? (primary ? 332 : 252) : WIDTH,
                      92 };
}
static void text_box(
    uint8_t* fb, EpdRect r, int px, const char* s, enum EpdFontFlags align, bool inv) {
    // 预览不修改系统语言；栈上副本不会被普通绘制路径二次翻译。/ Preview independently; stack text bypasses a second translation in the shared renderer.
    char shown[160];
    snprintf(shown, sizeof(shown), "%s", ui_tr_for(preview, s));
    ui_setup_text_box(fb, r, px, shown, align, inv);
}
static void left(uint8_t* fb, EpdRect r, int px, const char* s) {
    text_box(fb, r, px, s, EPD_DRAW_ALIGN_LEFT, false);
}
static void rule(uint8_t* fb, int y) {
    ui_fill_rect_fast((EpdRect){ LEFT, y, WIDTH, 2 }, 0x90, fb);
}
static void radio_mark(uint8_t* fb, int x, int y, bool on) {
    epd_fill_circle(x, y, 13, 0, fb);
    epd_fill_circle(x, y, 11, 255, fb);
    if (on) epd_fill_circle(x, y, 7, 0, fb);
}
static int page_index(void) {
    for (int i = 0; i < PAGE_COUNT; ++i) if (pages[i] == step) return i;
    return 0;
}
static void draw_header(uint8_t* fb) {
    if (has_back()) {
        ui_draw_icon(fb, 54, 75, 26, UI_ICON_CHEVRON_LEFT, 0);
        left(fb, (EpdRect){ 78, 40, 120, 70 }, 26, "返回");
    } else {
        left(fb, back_rect, 34, "貉在");
    }
    if (full_modes[mode]) {
        int index = page_index();
        char count[16];
        snprintf(count, sizeof(count), "%02d / %02d", index + 1, PAGE_COUNT);
        text_box(fb, (EpdRect){ 456, 40, 188, 70 }, 26, count, EPD_DRAW_ALIGN_RIGHT, false);
        enum { GAP = 8, SEGMENT = (WIDTH - (PAGE_COUNT - 1) * GAP) / PAGE_COUNT };
        for (int i = 0; i < PAGE_COUNT; ++i)
            ui_fill_rect_fast(
                (EpdRect){ LEFT + (SEGMENT + GAP) * i, 132, SEGMENT, i <= index ? 6 : 2 },
                i <= index ? 0 : 0x90, fb);
    } else
        rule(fb, 132);
    left(
        fb, (EpdRect){ LEFT, 182, WIDTH, 84 }, 60,
        step == SETUP_LANGUAGE ? "系统语言"
        : step == SETUP_WIFI   ? "Wi-Fi"
                               : "首页组件");
    left(
        fb, (EpdRect){ LEFT, 275, WIDTH, 52 }, 27,
        step == SETUP_LANGUAGE ? "选择你想使用的语言。"
        : step == SETUP_WIFI   ? "连接网络，或稍后在设置中连接。"
                               : "为首页的上下两区各选一项。");
}
static void draw_languages(uint8_t* fb) {
    for (int i = 0; i < UI_LANG_COUNT; ++i) {
        EpdRect r = language_row(i);
        rule(fb, r.y);
        left(
            fb, (EpdRect){ r.x + 4, r.y + 10, WIDTH - 84, r.height - 20 }, 43, ui_language_name(i));
        radio_mark(fb, 616, r.y + r.height / 2, i == (int)preview);
    }
    rule(fb, language_row(UI_LANG_COUNT).y);
}
static void draw_wifi(uint8_t* fb) {
    rule(fb, 370);
    ui_draw_icon(fb, LEFT + 23, 445, 44, UI_ICON_WIFI, 0);
    left(fb, (EpdRect){ LEFT + 68, 413, WIDTH - 68, 64 }, 28, "2.4 GHz Wi-Fi");
    left(fb, (EpdRect){ LEFT, 505, WIDTH, 90 }, 52, wifi_ready ? "已连接" : "尚未连接");
    EpdRect detail = { LEFT, 606, WIDTH, 64 };
    if (wifi_ready && wifi_ssid[0])
        ui_setup_text_box(fb, detail, 30, wifi_ssid, EPD_DRAW_ALIGN_LEFT, false);
    else
        left(fb, detail, 28, wifi_ready ? "可以继续设置首页组件。" : "无需网络也能完成引导。");
    rule(fb, 708);
}
static EpdRect mark_rect(int row, int slot) {
    EpdRect r = widget_cell(row, slot);
    return (EpdRect){ r.x + r.width / 2 - 14, r.y + r.height / 2 - 14, 28, 28 };
}
static void draw_choice(uint8_t* fb, int row, int slot) {
    EpdRect r = mark_rect(row, slot);
    radio_mark(fb, r.x + 14, r.y + 14, slots[slot] == choices[row]);
}
static void draw_layout(uint8_t* fb) {
    for (int slot = 0; slot < 2; ++slot) {
        EpdRect r = widget_cell(0, slot);
        text_box(
            fb, (EpdRect){ r.x + 4, ROW_Y - 84, r.width - 8, 80 }, 25,
            slot ? "下方区域" : "上方区域", EPD_DRAW_ALIGN_CENTER, false);
    }
    for (int i = 0; i < 5; ++i) {
        EpdRect r = widget_cell(i, 0);
        rule(fb, r.y);
        left(fb, (EpdRect){ LEFT + 4, r.y + 4, 300, r.height - 8 }, 33, widgets[choices[i]]);
        for (int slot = 0; slot < 2; ++slot) draw_choice(fb, i, slot);
    }
    rule(fb, widget_cell(5, 0).y);
}
static void action(uint8_t* fb, bool primary, const char* s) {
    EpdRect r = action_rect(primary);
    if (primary)
        ui_fill_round_rect(fb, r, 8, 0);
    else
        ui_draw_control_frame(fb, r, 8, 0);
    text_box(
        fb, (EpdRect){ r.x + 14, r.y + 6, r.width - 28, r.height - 12 }, 30, s,
        EPD_DRAW_ALIGN_CENTER, primary);
}
static void draw_footer(uint8_t* fb) {
    if (notice) left(fb, (EpdRect){ LEFT, 936, WIDTH, 76 }, 27, notice);
    if (step == SETUP_WIFI && !wifi_ready) {
        action(fb, false, "暂时跳过");
        action(fb, true, "选择网络");
    } else
        action(
            fb, true,
            step == SETUP_HOME ? "完成"
            : mode == APP_SETUP_LANGUAGE_ONLY ? "保存"
                                              : "下一步");
}
static void render(app_ctx_t* ctx, uint8_t* fb) {
    (void)ctx;
    ui_clear_page(fb);
    draw_header(fb);
    if (step == SETUP_LANGUAGE)
        draw_languages(fb);
    else if (step == SETUP_WIFI)
        draw_wifi(fb);
    else
        draw_layout(fb);
    draw_footer(fb);
}
static display_rect_t area_hint(app_ctx_t* ctx) {
    (void)ctx;
    return display_rect_from_epd(dirty);
}
static bool advance(setup_step_t next) {
    if (!app_setup_save(preview, full_modes[mode] ? next : app_setup_step())) {
        notice = "保存失败，请重试";
        return false;
    }
    step = next;
    if (step == SETUP_WIFI) read_wifi();
    notice = NULL;
    return true;
}
static app_back_result_t setup_back(app_ctx_t *ctx) {
    if (!has_back()) return (app_back_result_t){APP_REDRAW_NONE, false};
    stop(ctx);
    if (!full_modes[mode] || step == SETUP_LANGUAGE) {
        if (mode == APP_SETUP_REPLAY && app_setup_step() != SETUP_DONE &&
            !app_setup_save(ui_language(), SETUP_DONE)) {
            notice = "保存失败，请重试";
            return (app_back_result_t){APP_REDRAW_PAGE, false};
        }
        ctx->request_app = app_at(3);
        return (app_back_result_t){APP_REDRAW_NONE, true};
    }
    int index = page_index();
    bool accepted = index > 0 && advance(pages[index - 1]);
    return (app_back_result_t){APP_REDRAW_PAGE, accepted};
}
static app_redraw_t tap(app_ctx_t* ctx, const ui_gesture_event_t* ev) {
    if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
    int x = ev->x0, y = ev->y0;
    if (ui_rect_hit(back_rect, x, y)) return setup_back(ctx).redraw;
    if (step == SETUP_LANGUAGE) {
        for (int i = 0; i < UI_LANG_COUNT; ++i) {
            if (!ui_rect_hit(language_row(i), x, y) || (int)preview == i) continue;
            preview = i;
            notice = NULL;
            return APP_REDRAW_PAGE;
        }
    }
    if (step == SETUP_WIFI) {
        if (!wifi_ready && ui_rect_hit(action_rect(true), x, y)) {
            notice = NULL;
            returning_from_wifi = true;
            app_transfer_open_setup_wifi(ctx);
            return APP_REDRAW_NONE;
        }
        if (!ui_rect_hit(action_rect(wifi_ready), x, y)) return APP_REDRAW_NONE;
        advance(SETUP_HOME);
        return APP_REDRAW_PAGE;
    }
    if (step == SETUP_HOME) {
        for (int s = 0; s < 2; ++s) {
            for (int i = 0; i < 5; ++i) {
                if (!ui_rect_hit(widget_cell(i, s), x, y) || choices[i] == slots[s]) continue;
                app_home_widget_t before[] = { slots[0], slots[1] };
                if (choices[i] != APP_HOME_WIDGET_EMPTY && choices[i] == slots[1 - s])
                    slots[1 - s] = slots[s];
                slots[s] = choices[i];
                dirty = mark_rect(i, s);
                for (int col = 0; col < 2; ++col) {
                    for (int row = 0; row < 5; ++row) {
                        if ((before[col] == choices[row]) == (slots[col] == choices[row])) continue;
                        draw_choice(ctx->fb, row, col);
                        dirty = ui_rect_union(dirty, mark_rect(row, col));
                    }
                }
                return APP_REDRAW_AREA;
            }
        }
    }
    if (!ui_rect_hit(action_rect(true), x, y)) return APP_REDRAW_NONE;
    if (step == SETUP_LANGUAGE) {
        bool language_only = mode == APP_SETUP_LANGUAGE_ONLY;
        if (advance(language_only ? SETUP_LANGUAGE : SETUP_WIFI) && language_only)
            ctx->request_app = app_at(3);
    } else if (!app_home_components_save_pair(slots[0], slots[1]))
        notice = "保存失败，请重试";
    else if (advance(SETUP_DONE))
        ctx->request_app = app_home_page();
    return ctx->request_app ? APP_REDRAW_NONE : APP_REDRAW_PAGE;
}
static app_redraw_t tick(app_ctx_t* ctx) {
    if (step == SETUP_WIFI && ctx->now_ms - wifi_polled_ms >= 1000) {
        wifi_polled_ms = ctx->now_ms;
        return read_wifi() ? APP_REDRAW_PAGE : APP_REDRAW_NONE;
    }
    return APP_REDRAW_NONE;
}
static void media_lost(app_ctx_t* ctx) {
    (void)ctx;
}
const app_desc_t app_setup = { .title = "开机引导",
                               .owns_keys = true,
                               .enter_full = true,
                               .menu_handle_enabled = no_menu,
                               .modal_input_owned = modal,
                               .on_enter = enter,
                               .on_exit = stop,
                               .on_before_lock = stop,
                               .on_media_lost = media_lost,
                               .area_hint = area_hint,
                               .render = render,
                               .edge_back = setup_back, .on_gesture = tap,
                               .on_tick = tick };
