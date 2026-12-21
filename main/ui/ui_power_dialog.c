/* SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：长按电源的卡片式电源菜单、按钮按压/执行态局部绘制与最终画面；控件纯绘制，独立准备入口可分配并读取TF关机图。
 * English: Card-based power menu with local pressed/busy button painting and final art; controls paint only, while the separate prepare entry may allocate and read SD-cached shutdown art.
 * 用户修订（2026-11-29）：重设计为纵向卡片与底部取消胶囊，恢复按钮按下即时反色、滑出复原及关机/重启触发后的执行中反馈，避免点击无响应错觉。
 * User revision (2026-11-29): redesign as vertical action cards plus a bottom cancel pill, adding immediate black-inversion press feedback, snap-back on cancel/slip, and busy-state confirmation before shutdown/restart handoff so taps never feel unregistered.
 */
#include "ui_power_dialog.h"
#include "shutdown_wallpaper.h"
#include "settings.h"
#include "memory_manager.h"
#include "book_ticket.h"
#include "book_lock_collage.h"
#include "book_lock_cover.h"
#include "lock_calendar.h"
#include <stdlib.h>
#include "ui_kit.h"

enum {
    POWER_CARD_X = 56,
    POWER_CARD_W = UI_LOCK_WIDTH - 2 * POWER_CARD_X,
    POWER_CARD_RADIUS = 22,
    POWER_SHUTDOWN_Y = 432,
    POWER_SHUTDOWN_H = 140,
    POWER_CARD_GAP = 28,
    POWER_RESTART_Y = POWER_SHUTDOWN_Y + POWER_SHUTDOWN_H + POWER_CARD_GAP,
    POWER_RESTART_H = 132,
    POWER_DIVIDER_Y = 804,
    POWER_DIVIDER_X = 192,
    POWER_DIVIDER_W = UI_LOCK_WIDTH - 2 * POWER_DIVIDER_X,
    POWER_CANCEL_W = 460,
    POWER_CANCEL_X = (UI_LOCK_WIDTH - POWER_CANCEL_W) / 2,
    POWER_CANCEL_Y = 876,
    POWER_CANCEL_H = 104,
    POWER_ICON_OFFSET_X = 72,
    POWER_PRIMARY_DISC_R = 34,
    POWER_SECONDARY_DISC_R = 32,
    POWER_TEXT_OFFSET_X = 128,
    POWER_TEXT_RIGHT_PAD = 74,
    POWER_RIGHT_ICON_INSET = 44,
};

EpdRect ui_power_dialog_button_rect(ui_power_action_t action) {
    switch (action) {
        case UI_POWER_ACTION_SHUTDOWN:
            return (EpdRect){POWER_CARD_X, POWER_SHUTDOWN_Y, POWER_CARD_W, POWER_SHUTDOWN_H};
        case UI_POWER_ACTION_RESTART:
            return (EpdRect){POWER_CARD_X, POWER_RESTART_Y, POWER_CARD_W, POWER_RESTART_H};
        case UI_POWER_ACTION_CANCEL:
            return (EpdRect){POWER_CANCEL_X, POWER_CANCEL_Y, POWER_CANCEL_W, POWER_CANCEL_H};
        default:
            return (EpdRect){0};
    }
}

static bool hit_button(ui_power_action_t action, int x, int y) {
    const EpdRect rect = ui_power_dialog_button_rect(action);
    return x >= rect.x && x < rect.x + rect.width && y >= rect.y && y < rect.y + rect.height;
}

void ui_power_dialog_reset(ui_power_dialog_t *dialog, bool touching) {
    if (dialog) *dialog = (ui_power_dialog_t){.swallow = touching};
}

ui_power_action_t ui_power_dialog_pressed(const ui_power_dialog_t *dialog) {
    return dialog ? dialog->target : UI_POWER_ACTION_NONE;
}

ui_power_action_t ui_power_dialog_feed(ui_power_dialog_t *dialog, const app_ctx_t *ctx) {
    if (!dialog) return UI_POWER_ACTION_NONE;
    if (!ctx || ctx->consumed || !ctx->touch) {
        ui_power_dialog_reset(dialog, true);
        return UI_POWER_ACTION_NONE;
    }
    const app_touch_t *touch = ctx->touch;
    const int x = touch->x, y = touch->y;
    if (touch->touched && (touch->count != 1 || x >= UI_LOCK_WIDTH || y >= UI_LOCK_HEIGHT)) {
        ui_power_dialog_reset(dialog, true);
        return UI_POWER_ACTION_NONE;
    }
    if (dialog->swallow) {
        if (!touch->touched) dialog->swallow = false;
        return UI_POWER_ACTION_NONE;
    }
    if (dialog->target == UI_POWER_ACTION_NONE && ctx->pressed && touch->touched) {
        for (ui_power_action_t action = UI_POWER_ACTION_CANCEL; action <= UI_POWER_ACTION_RESTART; ++action) {
            if (hit_button(action, x, y)) {
                dialog->target = action;
                dialog->x0 = x;
                dialog->y0 = y;
                dialog->started_ms = ctx->now_ms;
                break;
            }
        }
    }
    if (dialog->target == UI_POWER_ACTION_NONE) return UI_POWER_ACTION_NONE;
    if (ctx->now_ms < dialog->started_ms || !hit_button(dialog->target, x, y) ||
        abs(x - dialog->x0) > UI_TOUCH_SLOP_PX || abs(y - dialog->y0) > UI_TOUCH_SLOP_PX) {
        ui_power_dialog_reset(dialog, touch->touched);
    } else if (!touch->touched) {
        const ui_power_action_t action = ctx->released ? dialog->target : UI_POWER_ACTION_NONE;
        ui_power_dialog_reset(dialog, false);
        return action;
    }
    return UI_POWER_ACTION_NONE;
}

EpdRect ui_power_dialog_rect(void) { return (EpdRect){0, 0, UI_LOCK_WIDTH, UI_LOCK_HEIGHT}; }

static void draw_button_text(uint8_t *fb, EpdRect box, int px, const char *label,
                             enum EpdFontFlags align, bool inverted, bool binary) {
    if (binary) ui_text_box_bw(fb, box, px, label, align, inverted);
    else ui_text_box(fb, box, px, label, align, inverted);
}

static void draw_cancel_mark(uint8_t *fb, int cx, int cy, uint8_t ink) {
    // 圆帽取消符号，线宽与 Lucide 图标一致，DU 局部反色保持清晰黑白边。
    // Round-capped cancel cross matching the Lucide stroke weight for crisp binary DU inversion.
    for (int i = -9; i <= 9; ++i) {
        epd_fill_circle(cx + i, cy + i, 1, ink, fb);
        epd_fill_circle(cx + i, cy - i, 1, ink, fb);
    }
}

static void paint_action_card(uint8_t *fb, ui_power_action_t action,
                              ui_power_button_state_t state, bool binary) {
    const EpdRect rect = ui_power_dialog_button_rect(action);
    const bool primary = action == UI_POWER_ACTION_SHUTDOWN;
    const bool active = state != UI_POWER_BUTTON_IDLE;
    const bool busy = state == UI_POWER_BUTTON_BUSY;

    ui_fill_rect_fast(rect, UI_GRAY_WHITE, fb);
    if (active) {
        ui_fill_round_rect(fb, rect, POWER_CARD_RADIUS, UI_GRAY_BLACK);
        if (busy) {
            ui_draw_round_rect_raw(fb, ui_inset_rect(rect, 6), POWER_CARD_RADIUS - 6, UI_GRAY_WHITE);
            ui_draw_round_rect_raw(fb, ui_inset_rect(rect, 7), POWER_CARD_RADIUS - 7, UI_GRAY_WHITE);
        }
    } else {
        ui_draw_control_frame(fb, rect, POWER_CARD_RADIUS, UI_GRAY_BLACK);
        if (primary) {
            ui_draw_round_rect(fb, ui_inset_rect(rect, 2), POWER_CARD_RADIUS - 2, UI_GRAY_BLACK);
        }
    }

    const int cy = rect.y + rect.height / 2;
    const int icon_cx = rect.x + POWER_ICON_OFFSET_X;
    const int disc_r = primary ? POWER_PRIMARY_DISC_R : POWER_SECONDARY_DISC_R;
    const int icon_size = primary ? 36 : 34;
    const ui_icon_t icon = primary ? UI_ICON_POWER : UI_ICON_ROTATE_CW;
    if (active) {
        epd_fill_circle(icon_cx, cy, disc_r, UI_GRAY_WHITE, fb);
        ui_draw_icon(fb, icon_cx, cy, icon_size, icon, UI_GRAY_BLACK);
    } else if (primary) {
        epd_fill_circle(icon_cx, cy, disc_r, UI_GRAY_BLACK, fb);
        ui_draw_icon(fb, icon_cx, cy, icon_size, icon, UI_GRAY_WHITE);
    } else {
        epd_draw_circle(icon_cx, cy, disc_r, UI_GRAY_BLACK, fb);
        epd_draw_circle(icon_cx, cy, disc_r - 1, UI_GRAY_BLACK, fb);
        ui_draw_icon(fb, icon_cx, cy, icon_size, icon, UI_GRAY_BLACK);
    }

    const int right_cx = rect.x + rect.width - POWER_RIGHT_ICON_INSET;
    if (busy) {
        ui_draw_icon(fb, right_cx, cy, 32, UI_ICON_CHECK, UI_GRAY_WHITE);
    } else {
        ui_draw_icon(fb, right_cx, cy, 30, UI_ICON_CHEVRON_RIGHT,
                     active ? UI_GRAY_WHITE : UI_GRAY_BLACK);
    }

    const int text_x = rect.x + POWER_TEXT_OFFSET_X;
    const int text_w = rect.width - POWER_TEXT_OFFSET_X - POWER_TEXT_RIGHT_PAD;
    if (busy) {
        const EpdRect busy_box = {text_x, rect.y + 30, text_w, rect.height - 60};
        draw_button_text(fb, busy_box, 36, primary ? "正在关机…" : "正在重启…",
                         EPD_DRAW_ALIGN_LEFT, true, binary);
    } else {
        const int title_h = primary ? 54 : 50;
        const int sub_h = primary ? 38 : 36;
        const int row_gap = 6;
        const int top_pad = (rect.height - title_h - sub_h - row_gap) / 2;
        draw_button_text(fb, (EpdRect){text_x, rect.y + top_pad, text_w, title_h},
                         primary ? 38 : 36, primary ? "关机" : "重启",
                         EPD_DRAW_ALIGN_LEFT, active, binary);
        draw_button_text(fb, (EpdRect){text_x, rect.y + top_pad + title_h + row_gap, text_w, sub_h},
                         22, primary ? "保存并立即关机" : "保存并重新启动",
                         EPD_DRAW_ALIGN_LEFT, active, binary);
    }
}

static void paint_cancel_pill(uint8_t *fb, ui_power_button_state_t state, bool binary) {
    const EpdRect rect = ui_power_dialog_button_rect(UI_POWER_ACTION_CANCEL);
    const int radius = rect.height / 2;
    const bool active = state != UI_POWER_BUTTON_IDLE;

    ui_fill_rect_fast(rect, UI_GRAY_WHITE, fb);
    if (active) ui_fill_round_rect(fb, rect, radius, UI_GRAY_BLACK);
    else ui_draw_control_frame(fb, rect, radius, UI_GRAY_BLACK);

    const char *label = "取消";
    const int mark_w = 22, mark_gap = 16, pad_x = 36;
    const int text_h = rect.height - 28;
    const int max_text_w = rect.width - 2 * pad_x - mark_w - mark_gap;
    const int fit_px = ui_text_fit_px(ui_text_effective_px(34), max_text_w - 12, text_h, label);
    const int text_w = fit_px > 0 ? ui_text_fixed_width_px(fit_px, label) : 0;
    const int group_w = mark_w + mark_gap + text_w;
    const int group_x = rect.x + (rect.width - group_w) / 2;
    const int cy = rect.y + rect.height / 2;
    draw_cancel_mark(fb, group_x + mark_w / 2, cy, active ? UI_GRAY_WHITE : UI_GRAY_BLACK);

    const int box_x = group_x + mark_w + mark_gap - 4;
    int box_w = text_w + 8;
    const int max_right = rect.x + rect.width - pad_x + 4;
    if (box_x + box_w > max_right) box_w = max_right - box_x;
    if (box_w > 0) {
        draw_button_text(fb, (EpdRect){box_x, rect.y + 14, box_w, text_h},
                         34, label, EPD_DRAW_ALIGN_CENTER, active, binary);
    }
}

static bool draw_button(uint8_t *fb, ui_power_action_t action,
                        ui_power_button_state_t state, bool binary, EpdRect *dirty) {
    if (!fb) return false;
    if (action == UI_POWER_ACTION_SHUTDOWN || action == UI_POWER_ACTION_RESTART) {
        paint_action_card(fb, action, state, binary);
    } else if (action == UI_POWER_ACTION_CANCEL) {
        paint_cancel_pill(fb, state, binary);
    } else {
        return false;
    }
    if (dirty) *dirty = ui_power_dialog_button_rect(action);
    return true;
}

bool ui_power_dialog_draw_button(uint8_t *fb, ui_power_action_t action,
                                 ui_power_button_state_t state, EpdRect *dirty) {
    // 单按钮反馈经由快速 DU 推屏，统一用黑白字形避免灰阶毛边。
    // Local button feedback goes through fast DU, so binary glyphs keep edges crisp.
    return draw_button(fb, action, state, true, dirty);
}

void ui_power_dialog_draw(uint8_t *fb) {
    if (!fb) return;
    ui_clear_page(fb);
    const int cx = UI_LOCK_WIDTH / 2;
    epd_draw_circle(cx, 212, 46, UI_GRAY_BLACK, fb);
    epd_draw_circle(cx, 212, 45, UI_GRAY_BLACK, fb);
    ui_draw_icon(fb, cx, 212, 48, UI_ICON_POWER, UI_GRAY_BLACK);
    ui_text_box(fb, (EpdRect){64, 278, UI_LOCK_WIDTH - 128, 76}, 42,
                "电源选项", EPD_DRAW_ALIGN_CENTER, false);
    ui_fill_rect_fast((EpdRect){cx - 24, 372, 48, 2}, UI_GRAY_LIGHT, fb);

    (void)draw_button(fb, UI_POWER_ACTION_SHUTDOWN, UI_POWER_BUTTON_IDLE, false, NULL);
    (void)draw_button(fb, UI_POWER_ACTION_RESTART, UI_POWER_BUTTON_IDLE, false, NULL);
    ui_fill_rect_fast((EpdRect){POWER_DIVIDER_X, POWER_DIVIDER_Y, POWER_DIVIDER_W, 2},
                      UI_GRAY_LIGHT, fb);
    (void)draw_button(fb, UI_POWER_ACTION_CANCEL, UI_POWER_BUTTON_IDLE, false, NULL);
}

void ui_power_final_draw(uint8_t *fb, bool restarting) {
    if (!fb) return;
    ui_clear_page(fb);
    const int cx = UI_LOCK_WIDTH / 2;
    epd_draw_circle(cx, 480, 56, UI_GRAY_BLACK, fb);
    epd_draw_circle(cx, 480, 55, UI_GRAY_BLACK, fb);
    ui_draw_icon(fb, cx, 480, 58, restarting ? UI_ICON_ROTATE_CW : UI_ICON_POWER, UI_GRAY_BLACK);
    ui_text_box(fb, (EpdRect){64, 564, UI_LOCK_WIDTH - 128, 72}, 46,
                restarting ? "正在重启" : "貉在已关机", EPD_DRAW_ALIGN_CENTER, false);
    if (!restarting) {
        ui_fill_rect_fast((EpdRect){cx - 24, 654, 48, 2}, UI_GRAY_LIGHT, fb);
        ui_text_box(fb, (EpdRect){64, 676, UI_LOCK_WIDTH - 128, 48}, 26,
                    "长按电源键开机", EPD_DRAW_ALIGN_CENTER, false);
    }
}

static void draw_shutdown_hint(uint8_t *fb) {
    // 底部居中的小字签低于书籍数量的白描边。
    // The compact bottom-center label sits below the book count outline.
    const char *hint = "已关机 · 长按电源键开机";
    const int px = 36, max_width = UI_LOCK_WIDTH - 32;
    int width = ui_text_fixed_width_px(px, hint);
    if (width > max_width) {
        hint = "已关机";
        width = ui_text_fixed_width_px(px, hint);
    }
    const int tag_width = width + 16;
    EpdRect tag = {(UI_LOCK_WIDTH - tag_width) / 2, UI_LOCK_HEIGHT - 36, tag_width, 36};
    epd_fill_rect(tag, 0xff, fb);
    ui_text_fixed_vc(fb, tag.x+8, tag.y+tag.height/2, px, hint, EPD_DRAW_ALIGN_LEFT, false);
}

void ui_power_shutdown_prepare(uint8_t *fb) {
    const app_shutdown_wallpaper_t *value = app_settings_shutdown_wallpaper();
    if (value->style == APP_OFF_SYSTEM) { ui_power_final_draw(fb, false); return; }
    ui_clear_page(fb);
    bool ok = false;
    if (value->style == APP_OFF_TICKET) ok = book_ticket_preview(fb, value->ticket_background == 1);
    else if (value->style == APP_OFF_COLLAGE) ok = book_lock_collage_prepare(fb);
    else if (value->style == APP_OFF_BOOK_COVER) ok = book_lock_cover_draw(fb, value->cover_crop);
    else if (value->style == APP_OFF_CALENDAR) ok = lock_calendar_draw_variant(fb, value->calendar_style == 1);
    else if (value->style == APP_OFF_CUSTOM) {
        uint8_t *pixels = mm_alloc(MM_OWNER_FILE_JOB, MM_POOL_PSRAM, SHUTDOWN_ART_BYTES, 0, 0);
        ok = pixels && shutdown_wallpaper_read(value, pixels);
        if (ok) for (unsigned y = 0; y < SHUTDOWN_ART_HEIGHT; ++y) for (unsigned x = 0; x < SHUTDOWN_ART_WIDTH; ++x) {
            unsigned at = y * SHUTDOWN_ART_WIDTH + x;
            epd_draw_pixel((int)x, (int)y, ((pixels[at / 2] >> ((at & 1u) * 4u)) & 15u) * 17u, fb);
        }
        mm_free(pixels);
    }
    if (!ok) { ui_power_final_draw(fb, false); return; }
    if (value->show_hint) draw_shutdown_hint(fb);
}
