#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 chopper1026
# SPDX-License-Identifier: GPL-3.0-only
"""中文：验证阅读自动翻页设置面板交互、五档间隔计时、暂停重计、手动翻页重置与末页停止。
English: Verify reader auto-turn sheet interaction, 5-stop cadence, pause re-arming, manual turn resets, and end-of-book stop.
"""
import os
from pathlib import Path
import shlex
import subprocess
import tempfile
from home_cover_cache_host_test import function

ROOT = Path(__file__).resolve().parents[1]
BOOK = ROOT / "main/apps/app_book.c"
SETTINGS_UI = ROOT / "main/ui/ui_reader_settings.c"

unit = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct { int x, y, width, height; } EpdRect;
typedef struct { bool touched; } app_touch_t;
typedef struct { int64_t now_ms; bool user_activity; const app_touch_t *touch; } app_ctx_t;
typedef enum { APP_REDRAW_NONE, APP_REDRAW_PAGE } app_redraw_t;
enum { READING, SHELF, TOC };
enum { READER_PANEL_NONE, READER_PANEL_TOOLS, READER_PANEL_REFRESH_SETTINGS, READER_PANEL_AUTO_TURN_SETTINGS };
#define APP_READER_AUTO_TURN_DEFAULT_SEC 10
#define UI_READER_AUTO_TURN_SHEET_TOP 640
#define UI_READER_AUTO_TURN_OPTION_COUNT 5

static int s_view = READING, s_reader_panel = READER_PANEL_NONE, s_reader_slider = -1;
static char *s_text = "text";
static bool s_clear_confirm, s_landscape_notice_open, s_scan_pending;
static struct { bool active; } s_dictionary_selection;
typedef struct { bool active; } reader_sweep_t;
static reader_sweep_t s_sweep;
static bool s_sweep_confirm;
static struct { bool open; } s_dictionary_view;
static struct { struct { size_t chapter, page; } position; } s_reader_session;
static struct { struct { int direction; } hidden; } s_reader_controller;
static int64_t s_stats_activity_ms, s_reader_notice_until;
static char s_reader_notice[128];
static unsigned invalidations, turn_calls;
static uint8_t configured_sec = APP_READER_AUTO_TURN_DEFAULT_SEC;
static bool save_fails, stay_at_end, fail_to_toc;
static bool mock_sliced;
static uint32_t mock_slice;

static bool ui_rect_hit(EpdRect r, int x, int y) {
    return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height;
}
static void copy_text(char *dst, size_t cap, const char *src) { snprintf(dst, cap, "%s", src); }
static void invalidate_prep(void) { ++invalidations; }
static uint8_t app_settings_reader_auto_turn_sec(void) { return configured_sec; }
static bool app_settings_set_reader_auto_turn_sec(uint8_t sec) {
    if (save_fails) return false;
    configured_sec = sec;
    return true;
}
static bool book_layout_slice_info(uint32_t *slice, uint32_t *count, uint32_t *text) {
    (void)count; (void)text;
    if (!mock_sliced) return false;
    if (slice) *slice = mock_slice;
    return true;
}
static bool app_book_reader_body_visible(void) {
    return s_view == READING && s_text && s_reader_panel == READER_PANEL_NONE &&
        !s_clear_confirm && !s_landscape_notice_open && !s_scan_pending;
}

typedef struct {
    bool active;
    int64_t next_ms;
    int64_t last_tick_ms;
} reader_auto_turn_t;
static reader_auto_turn_t s_auto_turn;
'''

for name in ("ui_reader_auto_turn_toggle_rect", "ui_reader_auto_turn_option_rect", "ui_reader_auto_turn_option_sec"):
    unit += function(name, SETTINGS_UI) + "\n"
for name in ("reader_sheet_back_rect", "reader_auto_turn_active", "reader_auto_turn_reset",
             "reader_auto_turn_stop", "reader_auto_turn_step", "reader_auto_turn_settings_action"):
    unit += function(name, BOOK) + "\n"

unit += r'''
static app_redraw_t turn_page(app_ctx_t *ctx, int dir) {
    assert(dir == 1);
    ++turn_calls;
    ctx->user_activity = true;
    reader_auto_turn_reset();
    if (fail_to_toc) { s_view = TOC; return APP_REDRAW_PAGE; }
    if (stay_at_end) return APP_REDRAW_NONE;
    ++s_reader_session.position.page;
    return APP_REDRAW_PAGE;
}
'''
unit += function("reader_auto_turn_tick", BOOK) + "\n"

unit += r'''
static void test_sheet_actions(void) {
    app_ctx_t ctx = {.now_ms = 5000};
    s_reader_panel = READER_PANEL_AUTO_TURN_SETTINGS;
    s_auto_turn = (reader_auto_turn_t){0};
    configured_sec = 10;

    // 开关行切换启停并重置计时。/ Toggle row switches active state and resets timers.
    EpdRect toggle = ui_reader_auto_turn_toggle_rect();
    assert(reader_auto_turn_settings_action(&ctx, toggle.x + 10, toggle.y + 10) == APP_REDRAW_PAGE);
    assert(reader_auto_turn_active() && !s_auto_turn.next_ms);

    // 五个间隔档位全部可点选并生效。/ All five interval pills select and persist cleanly.
    const uint8_t expected[UI_READER_AUTO_TURN_OPTION_COUNT] = {5, 10, 15, 20, 30};
    for (unsigned i = 0; i < UI_READER_AUTO_TURN_OPTION_COUNT; ++i) {
        EpdRect pill = ui_reader_auto_turn_option_rect(i);
        assert(pill.width > 0 && pill.height > 0 && pill.x >= 36 && pill.x + pill.width <= 648);
        s_auto_turn.next_ms = 99999;
        assert(reader_auto_turn_settings_action(&ctx, pill.x + pill.width / 2, pill.y + pill.height / 2) == APP_REDRAW_PAGE);
        assert(configured_sec == expected[i] && !s_auto_turn.next_ms);
    }

    // 保存失败提示并保留原档位。/ Save failures display a notice and retain the previous interval.
    save_fails = true;
    s_reader_notice[0] = 0;
    EpdRect p0 = ui_reader_auto_turn_option_rect(0);
    assert(reader_auto_turn_settings_action(&ctx, p0.x + 10, p0.y + 10) == APP_REDRAW_PAGE);
    assert(configured_sec == 30 && s_reader_notice[0] != 0 && s_reader_notice_until == 7000);
    save_fails = false;

    // 留白不响应，返回键回设置页，点上方关闭面板。/ Gaps stay inert; Back returns to Settings; above closes sheet.
    assert(reader_auto_turn_settings_action(&ctx, 342, 1140) == APP_REDRAW_NONE);
    EpdRect back = reader_sheet_back_rect(UI_READER_AUTO_TURN_SHEET_TOP);
    assert(reader_auto_turn_settings_action(&ctx, back.x + 5, back.y + 5) == APP_REDRAW_PAGE);
    assert(s_reader_panel == READER_PANEL_REFRESH_SETTINGS);
    s_reader_panel = READER_PANEL_AUTO_TURN_SETTINGS;
    assert(reader_auto_turn_settings_action(&ctx, 342, UI_READER_AUTO_TURN_SHEET_TOP - 1) == APP_REDRAW_PAGE);
    assert(s_reader_panel == READER_PANEL_NONE);
}

static void test_timer_lifecycle(void) {
    app_touch_t touch = {.touched = false};
    app_ctx_t ctx = {.now_ms = 1000, .touch = &touch};
    s_view = READING; s_reader_panel = READER_PANEL_NONE; s_text = "text";
    s_reader_session.position.chapter = 0; s_reader_session.position.page = 0;
    stay_at_end = fail_to_toc = false;
    s_reader_controller.hidden.direction = 0;
    turn_calls = 0;
    s_auto_turn = (reader_auto_turn_t){.active = true};

    // 五档秒数精确定时，且刷屏耗时不计入下一轮间隔。
    // All five intervals fire on schedule without counting presentation latency toward the next interval.
    const uint8_t stops[5] = {5, 10, 15, 20, 30};
    for (unsigned i = 0; i < 5; ++i) {
        configured_sec = stops[i];
        reader_auto_turn_reset();
        unsigned before_turns = turn_calls;
        int64_t t = 10000 + (int64_t)i * 100000;
        ctx.now_ms = t;
        assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_NONE && turn_calls == before_turns);
        // 连续心跳直至到期前 1 ms 都不翻页。/ Continuous ticks never fire 1 ms before expiry.
        for (int64_t step = 500; step < (int64_t)stops[i] * 1000; step += 500) {
            ctx.now_ms = t + step;
            assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_NONE && turn_calls == before_turns);
        }
        ctx.now_ms = t + (int64_t)stops[i] * 1000 - 1;
        assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_NONE && turn_calls == before_turns);
        ctx.now_ms = t + (int64_t)stops[i] * 1000;
        ctx.user_activity = false;
        assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_PAGE && turn_calls == before_turns + 1 && ctx.user_activity);
        // 翻页后已清零 next_ms，模拟 800ms 刷屏结束后再重新起算整段间隔。
        // After turning, next_ms is cleared so a full interval starts only after the 800 ms refresh finishes.
        assert(!s_auto_turn.next_ms && s_auto_turn.active);
    }

    // 手动翻页重置倒计时并继续运行。/ Manual page turn resets countdown while staying active.
    configured_sec = 10;
    reader_auto_turn_reset();
    unsigned before = turn_calls;
    ctx.now_ms = 700000;
    assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_NONE);
    for (int64_t k = 1; k <= 12; ++k) {
        ctx.now_ms = 700000 + k * 500;
        assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_NONE);
    }
    reader_auto_turn_reset();
    ctx.now_ms = 706500;
    assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_NONE);
    for (int64_t k = 1; k <= 19; ++k) {
        ctx.now_ms = 706500 + k * 500;
        assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_NONE && turn_calls == before);
    }
    ctx.now_ms = 716500;
    assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_PAGE && turn_calls == before + 1);

    // 打开面板、按下触摸或系统覆盖层暂停 >1s 后，均重新起算完整间隔。
    // Opening a panel, holding touch, or a >1 s overlay suspension re-arms a full interval.
    configured_sec = 5;
    reader_auto_turn_reset();
    ctx.now_ms = 800000;
    assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_NONE);
    s_reader_panel = READER_PANEL_TOOLS;
    ctx.now_ms = 805500;
    assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_NONE && s_auto_turn.active && !s_auto_turn.next_ms);
    s_reader_panel = READER_PANEL_NONE;
    ctx.now_ms = 806000;
    assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_NONE);
    touch.touched = true;
    ctx.now_ms = 806500;
    assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_NONE && !s_auto_turn.next_ms);
    touch.touched = false;
    ctx.now_ms = 807000;
    assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_NONE);
    // 模拟顶栏快捷菜单打开 8 秒后关闭，恢复后不能立刻突兀翻页。
    // Simulate quick layer blocking ticks for 8 s; resumption must re-arm rather than turning immediately.
    ctx.now_ms = 815000;
    before = turn_calls;
    assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_NONE && turn_calls == before);
    for (int64_t k = 1; k <= 9; ++k) {
        ctx.now_ms = 815000 + k * 500;
        assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_NONE && turn_calls == before);
    }
    ctx.now_ms = 820000;
    assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_PAGE && turn_calls == before + 1);

    // 隐图续扫未完成时留在原页不误停；真正到达末页则自动停止并提示。
    // A pending hidden-image continuation does not falsely stop; a genuine book end stops and notifies.
    stay_at_end = true;
    s_reader_controller.hidden.direction = 1;
    ctx.now_ms = 900000;
    assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_NONE);
    for (int64_t k = 1; k <= 9; ++k) { ctx.now_ms = 900000 + k * 500; assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_NONE); }
    ctx.now_ms = 905000;
    assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_NONE && s_auto_turn.active);

    s_reader_controller.hidden.direction = 0;
    s_reader_notice[0] = 0;
    ctx.now_ms = 910000;
    assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_NONE);
    for (int64_t k = 1; k <= 9; ++k) { ctx.now_ms = 910000 + k * 500; assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_NONE); }
    ctx.now_ms = 915000;
    assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_PAGE && !s_auto_turn.active);
    assert(strcmp(s_reader_notice, "已到末页，自动翻页已停止") == 0 && s_reader_notice_until == 917200);

    // 换章失败离开阅读正文时自动停止。/ Leaving reading body on chapter failure stops auto-turn.
    s_auto_turn = (reader_auto_turn_t){.active = true};
    stay_at_end = false;
    fail_to_toc = true;
    ctx.now_ms = 930000;
    assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_NONE);
    for (int64_t k = 1; k <= 9; ++k) { ctx.now_ms = 930000 + k * 500; assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_NONE); }
    ctx.now_ms = 935000;
    assert(reader_auto_turn_tick(&ctx) == APP_REDRAW_PAGE && !s_auto_turn.active && s_view == TOC);
}

int main(void) {
    test_sheet_actions();
    test_timer_lifecycle();
    puts("PASS: auto-turn settings sheet, 5/10/15/20/30s cadence, pause/overlay/manual resets, hidden-scan continuation and end-of-book stop");
    return 0;
}
'''

with tempfile.TemporaryDirectory(dir=ROOT / "build") as folder:
    c = Path(folder) / "test.c"
    exe = Path(folder) / "test"
    c.write_text(unit, encoding="utf-8")
    compiler = shlex.split(os.environ.get("CC", "cc"))
    subprocess.run(compiler + ["-std=gnu11", "-Wall", "-Wextra", "-Werror",
                               "-fsanitize=address,undefined", str(c), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
