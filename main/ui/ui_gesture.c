/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：单指手势状态机，页面负责解释事件与绘制。
 * English: Single-finger gesture state machine; pages interpret and draw events.
 * 冻结：翻页不画按下态；普通手势沿用 ui_kit.h 阈值，短拖取消以免误翻；配置独立纵拖容差的列表可提前跟手。显式捕获的连续控件正常抬手不取消。
 * Frozen: No press decoration for turns; ordinary gestures use ui_kit.h thresholds and cancel short drags to avoid mis-turns. Lists with an explicit vertical slop may start tracking earlier. An explicitly captured continuous control receives normal release.
 * 冻结修订（2026-12-16）：为容纳指腹轻微滑移，仅阅读正文可放宽短点按至 40 px；长按、滑动和其他界面保持原阈值。
 * Frozen revision (2026-12-16): allow 40 px of finger drift for short reader body taps only. Keep long-press, swipe and other UI thresholds unchanged.
 */
#include "ui_gesture.h"
#include "ui_kit.h"
#include <string.h>

void ui_gesture_reset(ui_gesture_t *g) {
    if (g) memset(g, 0, sizeof(*g));
}

static bool emit(const ui_gesture_t *g, ui_gesture_type_t type, int64_t now, ui_gesture_event_t *out) {
    *out = (ui_gesture_event_t){
        .type = type, .x0 = g->x0, .y0 = g->y0, .x = g->x, .y = g->y,
        .hold_ms = now >= g->t0_ms ? now - g->t0_ms : 0,
    };
    return true;
}

bool ui_gesture_feed_drag(ui_gesture_t *g, const app_ctx_t *ctx, ui_gesture_event_t *out,
                          bool long_drag, bool captured_drag, uint16_t vertical_slop_px) {
    if (!g || !ctx || !out) return false;
    const app_touch_t *touch = ctx->touch;
    bool invalid = ctx->consumed || !touch || ctx->now_ms < 0;
    if (touch && touch->count > 1) invalid = true;
    if (g->active && ctx->now_ms < g->last_ms) invalid = true;
    if (invalid) {
        if (!g->active) return false;
        bool result = emit(g, UI_GESTURE_CANCEL, ctx->now_ms, out);
        ui_gesture_reset(g);
        return result;
    }
    if (!g->active) {
        if (!ctx->pressed || ctx->released || !touch->touched) return false;
        *g = (ui_gesture_t){ .active = true, .x0 = touch->x, .y0 = touch->y,
            .x = touch->x, .y = touch->y, .t0_ms = ctx->now_ms, .last_ms = ctx->now_ms,
            .long_drag = long_drag, .captured_drag = captured_drag, .vertical_slop_px = vertical_slop_px };
        return emit(g, UI_GESTURE_PRESS, ctx->now_ms, out);
    }
    g->last_ms = ctx->now_ms;
    const bool x_changed = g->x != touch->x;
    g->x = touch->x; g->y = touch->y;
    if (g->captured_drag) {
        if (ctx->released || !touch->touched) {
            bool result = emit(g, ctx->released ? UI_GESTURE_RELEASE : UI_GESTURE_CANCEL, ctx->now_ms, out);
            ui_gesture_reset(g);
            return result;
        }
        return x_changed && emit(g, UI_GESTURE_MOVE, ctx->now_ms, out);
    }
    int32_t dx = (int32_t)g->x - g->x0, dy = (int32_t)g->y - g->y0;
    int32_t ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    // 列表纵拖一旦领取就保持到松手，末段横移不改为点按或横划。
    // Once an opted-in list claims a vertical drag, retain it through lift even if the finger veers sideways.
    if (g->vertical_slop_px && ay > g->vertical_slop_px && ay > ax) g->vertical_claim = true;
    // 容差使用二维距离，移回起点也不恢复轻点资格。/ Slop uses two-dimensional distance; returning to the origin never restores tap eligibility.
    const int64_t distance_sq = (int64_t)dx * dx + (int64_t)dy * dy;
    if ((g->vertical_slop_px && g->vertical_claim) ||
        distance_sq > (int64_t)UI_TOUCH_SLOP_PX * UI_TOUCH_SLOP_PX) g->moved = true;
    // 长按仍按原容差判定；越界或达到长按时限即永久撤销本次短点按扩展。
    // Keep the original long-press slop. Revoke the extension for this contact on overshoot or timeout.
    if (g->short_tap_slop_px && (ctx->now_ms - g->t0_ms >= UI_LONG_PRESS_MS ||
        distance_sq > (int64_t)g->short_tap_slop_px * g->short_tap_slop_px)) g->short_tap_slop_px = 0;
    if (ctx->released || !touch->touched) {
        ui_gesture_type_t type = UI_GESTURE_CANCEL;
        if (ctx->released && ((g->vertical_slop_px && g->vertical_claim) || (g->long_fired && g->long_drag)))
            type = UI_GESTURE_RELEASE;
        else if (ctx->released && !g->long_fired) {
            if (ax >= UI_SWIPE_MIN_PX && ax > ay) type = dx < 0 ? UI_GESTURE_SWIPE_L : UI_GESTURE_SWIPE_R;
            else if (ay >= UI_SWIPE_MIN_PX && ay > ax) type = dy < 0 ? UI_GESTURE_SWIPE_U : UI_GESTURE_SWIPE_D;
            else if (!g->moved || g->short_tap_slop_px) type = UI_GESTURE_TAP;
        }
        bool result = emit(g, type, ctx->now_ms, out);
        ui_gesture_reset(g);
        return result;
    }
    if (!g->moved && !g->long_fired && ctx->now_ms - g->t0_ms >= UI_LONG_PRESS_MS) {
        g->long_fired = true;
        return emit(g, UI_GESTURE_LONG_PRESS, ctx->now_ms, out);
    }
    if (g->moved && !g->short_tap_slop_px && (!g->long_fired || g->long_drag))
        return emit(g, UI_GESTURE_MOVE, ctx->now_ms, out);
    return false;
}

bool ui_gesture_feed_options(ui_gesture_t *g, const app_ctx_t *ctx, ui_gesture_event_t *out, bool long_drag) {
    return ui_gesture_feed_drag(g, ctx, out, long_drag, false, 0);
}

bool ui_gesture_feed(ui_gesture_t *g, const app_ctx_t *ctx, ui_gesture_event_t *out) {
    return ui_gesture_feed_options(g, ctx, out, false);
}
