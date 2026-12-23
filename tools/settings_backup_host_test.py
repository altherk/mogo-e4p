#!/usr/bin/env python3
"""中文：以地址和未定义行为检查运行真实设置备份回归。
English: Run actual settings-backup regressions with address and undefined-behavior checks.
"""
from pathlib import Path
import subprocess
import tempfile
from home_cover_cache_host_test import function
from run_reader_baseline import toolchain

ROOT = Path(__file__).resolve().parents[1]
(ROOT / "build/book-tests").mkdir(parents=True, exist_ok=True)
# 复用真实设置页的确认、忙态绘制和 tick 分发，不在夹具里重写流程。
# Reuse the real page's confirmation, busy paint and tick dispatch instead of reimplementing them.
PAGE = ROOT / "main/apps/app_device_settings.c"
source = PAGE.read_text()
controls = source[source.index("static bool s_config_confirm;"):
                  source.index("static bool s_batt_calibration_confirm;")]
touch = function("on_gesture", PAGE)
input_gate = touch.splitlines()[1]
assert "config_inputs_blocked(ctx->now_ms - ev->hold_ms)" in input_gate
recovery_dispatch = touch[touch.index("    if (s_page == SETTINGS_CONFIG && s_recovery >= RECOVERY_CONFIRM)"):
                          touch.index("    if (s_page == SETTINGS_QUICK_BAR)")]
config_tap = touch[touch.index("    if (s_page == SETTINGS_CONFIG) {"):
                   touch.index("    if (y < SETTINGS_CONTENT_TOP || y >= UI_NAV_TOP)")]
tick_gate = "\n".join(function("on_tick", PAGE).splitlines()[1:3])
assert "return config_restore_tick(ctx)" in tick_gate and "return recovery_execute()" in tick_gate

unit = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef struct {int x,y,width,height;} EpdRect;
typedef struct {void *hl; uint8_t *fb; int64_t now_ms; bool request_return;} app_ctx_t;
typedef struct {int x0,y0,x,y,type; int64_t hold_ms;} ui_gesture_event_t;
enum {UI_GESTURE_TAP, UI_GESTURE_LONG_PRESS, UI_GESTURE_PRESS};
typedef struct {int unused;} app_desc_t;
typedef enum {APP_REDRAW_NONE, APP_REDRAW_PAGE, APP_REDRAW_DONE, APP_REDRAW_FULL} app_redraw_t;
typedef int esp_err_t;
enum {SETTINGS_MAIN, SETTINGS_CONFIG};
enum {ESP_OK, ESP_ERR_INVALID_STATE, APP_RESTORE_NO_CARD, APP_RESTORE_INTERNAL_VOLUME,
      APP_BACKUP_INTERNAL_VOLUME, APP_BACKUP_TF_WRITE, ESP_ERR_NVS_NOT_ENOUGH_SPACE, ESP_ERR_NOT_FOUND, ESP_ERR_INVALID_RESPONSE, ESP_ERR_INVALID_SIZE};
enum {DISPLAY_REFRESH_FEEDBACK, DISPLAY_REFRESH_DEFAULT, UI_GRAY_WHITE};
enum {EPD_DRAW_ALIGN_CENTER, EPD_DRAW_ALIGN_LEFT};
enum EpdDrawError {EPD_DRAW_SUCCESS, EPD_DRAW_FAILED};
const app_desc_t app_device_settings = {0};
static int s_page = SETTINGS_CONFIG, s_enter_page = SETTINGS_MAIN;
static char s_notice[96];
static int64_t clock_ms;
static int restores, saves, results, partials, busy_paints, buttons, activated, lights, books_changed;
static bool wifi;
static int recovery_entries, recovery_confirms;
static esp_err_t outcome, save_outcome;
static enum EpdDrawError push_error, recovery_push_error;
static int64_t esp_timer_get_time(void) {return clock_ms * 1000;}
static bool ui_rect_hit(EpdRect r, int x, int y) {
    return x >= r.x && x < r.x+r.width && y >= r.y && y < r.y+r.height;
}
static void ui_fill_rect_fast(EpdRect r, int gray, uint8_t *fb) {
    assert(fb && gray == UI_GRAY_WHITE && r.y == 244 && r.y+r.height == 504);
}
#define SETTINGS_IOS_CARD_RADIUS 26
#define UI_ICON_CHEVRON_RIGHT 7
static void ios_card(uint8_t *fb, EpdRect r, int radius) {
    assert(fb && r.width == 612 && radius == SETTINGS_IOS_CARD_RADIUS);
}
static void ios_divider(uint8_t *fb, int y, int x, int w) { (void)fb; (void)y; (void)x; (void)w; }
static void ios_section_label(uint8_t *fb, int y, const char *s) { (void)fb; (void)y; assert(s && *s); }
static void ui_draw_icon(uint8_t *fb, int x, int y, int sz, int icon, int gray) {
    (void)fb; (void)x; (void)y; (void)sz; (void)gray; assert(icon == UI_ICON_CHEVRON_RIGHT);
}
static void settings_pair(uint8_t *fb, EpdRect r, int lpx, const char *l, int vpx, const char *v) {
    (void)fb; (void)lpx; (void)vpx; assert(l && *l && v);
    if (!strcmp(l, "重建机内阅读存储")) {
        assert(r.y + r.height <= 1096);
        ++buttons;
        ++recovery_entries;
    }
}
static void ui_draw_button(uint8_t *fb, EpdRect r, const char *text, bool on) {
    assert(fb && r.width == 612 && text && on == (!strcmp(text, "取消") || !strcmp(text, "返回"))); ++buttons;
    if (!strcmp(text, "确认重建")) ++recovery_confirms;
}
static void ui_text_box(uint8_t *fb, EpdRect r, int px, const char *text, int align, bool inverted) {
    assert(fb && px > 0 && !inverted);
    if (r.y == 336 && align == EPD_DRAW_ALIGN_CENTER) {
        assert(!strcmp(text, "正在恢复，请稍候…"));
        ++busy_paints;
    } else if (!strcmp(text, "保存到 TF 卡") || !strcmp(text, "再次点击确认保存") ||
               !strcmp(text, "从 TF 卡恢复") || !strcmp(text, "再次点击确认恢复")) {
        ++buttons;
    } else if (r.y == 455) {
        assert(align == EPD_DRAW_ALIGN_CENTER && !strcmp(text, "正在检查并重建，请勿断电"));
    } else if (r.y == 294 || r.y == 426) {
        assert(align == EPD_DRAW_ALIGN_CENTER && *text);
    } else assert((r.y == 444 || (r.y >= 238 && r.y <= 612)) && align == EPD_DRAW_ALIGN_LEFT && *text);
}
static void settings_card(uint8_t *fb, EpdRect r, int radius, int fill, int edge) {
    assert(fb && r.y == 270 && r.width == 636 && radius == 22 && fill == UI_GRAY_WHITE && edge == 0x58);
}
static void back_header(uint8_t *fb, const char *title) {
    assert(fb && !strcmp(title, "重建机内阅读存储"));
}
static enum EpdDrawError display_refresh_area(void *hl, int mode, EpdRect r, int flags) {
    assert(hl && mode == DISPLAY_REFRESH_FEEDBACK && flags == DISPLAY_REFRESH_DEFAULT);
    assert(r.y == 244 && r.y+r.height == 504 && busy_paints > partials);
    assert(restores == results); ++partials; return push_error;
}
static void guard_draw_result(void *hl, enum EpdDrawError err) {assert(hl && (err == push_error || err == recovery_push_error));}
static esp_err_t app_settings_backup_save(void) {++saves; return save_outcome;}
static const char *app_settings_backup_bad_bookmark(void) {return "";}
static esp_err_t app_settings_backup_restore(void) {
    assert(partials > restores && restores == results); ++restores; clock_ms += 2350; return outcome;
}
static void ttf_font_scan(void) {}
static size_t ttf_font_preview_cache_clear(void) {return 0;}
static void app_font_activate_system(void) {++activated;}
static void ui_text_set_system_scale(bool sys) {assert(sys);}
static bool frontlight_ready(void) {return true;}
static bool app_settings_frontlight_on(void) {return true;}
static int app_settings_frontlight_brightness(void) {return 12;}
static int app_settings_frontlight_cct(void) {return 42;}
static int frontlight_apply(bool on, int brightness, int cct) {
    assert(on && brightness == 12 && cct == 42); ++lights; return 0;
}
static void book_store_notify_changed(void) {++books_changed;}
static int wifi_transfer_get_saved_wifi(char *ssid, bool *saved) {*ssid = 0; *saved = wifi; return 0;}
typedef enum {BOOK_RECOVERY_READY,BOOK_RECOVERY_UNMOUNTABLE,BOOK_RECOVERY_VERIFIED,BOOK_RECOVERY_BUSY,BOOK_RECOVERY_LAYOUT,BOOK_RECOVERY_IO,BOOK_RECOVERY_VERIFY,BOOK_RECOVERY_BLANK} book_recovery_result_t;
static book_recovery_result_t probe_result, rebuild_result;
static int probes,rebuilds,percentage=50; static bool jobs=true,usb,ota;
enum {BOOK_RECOVERY_CHECK, BOOK_RECOVERY_RECHECK, BOOK_RECOVERY_REBUILD};
static book_recovery_result_t book_store_recover(int action){if(action==BOOK_RECOVERY_REBUILD){++rebuilds;return rebuild_result;} assert(action==BOOK_RECOVERY_CHECK);++probes;return probe_result;}
enum { WIFI_TRANSFER_STOPPED };
typedef struct {int state;bool network_only;} wifi_transfer_status_t;
static wifi_transfer_status_t transfer;
static void wifi_transfer_get_status(wifi_transfer_status_t *w){*w=transfer;}
static bool pico_online_busy(void){return ota;} static bool usb_storage_active(void){return usb;}
static bool storage_jobs_quiesce(int t){assert(t==2000);return jobs;}
static int device_power_refresh(void){return ESP_OK;} static void *device_power_get(void){return NULL;}
static int pmu_battery_percent(void *p){(void)p;return percentage;}
''' + controls + source[source.index('static const EpdRect recovery_entry'):source.index('static void recovery_render')] + function('recovery_render', PAGE) + function('recovery_gesture', PAGE) + function('recovery_execute', PAGE) + function("config_render_controls", PAGE) + r'''
static void render(app_ctx_t *ctx, uint8_t *fb) {
    assert(ctx->fb == fb);
    recovery_render(fb);
}
static enum EpdDrawError update_display_fast_page(void *hl) {
    assert(hl); clock_ms += 200; return recovery_push_error;
}
static enum EpdDrawError update_display_full(void *hl) {return update_display_fast_page(hl);}
''' + function('recovery_present', PAGE) + r'''
static void app_present(app_ctx_t *ctx, const app_desc_t *app, app_redraw_t redraw) {
    assert(app == &app_device_settings && redraw == APP_REDRAW_PAGE && !settings_modal_input_owned(ctx));
    assert(!s_config_confirm && *s_notice && restores == results+1);
    int before = buttons;
    config_render_controls(ctx->fb);
    assert(buttons == before+3);
    ++results; clock_ms += 190;
}
''' + function("config_restore_tick", PAGE) + "\nstatic app_redraw_t tick(app_ctx_t *ctx) {\n" + tick_gate + r'''
    return APP_REDRAW_NONE;
}
static app_redraw_t tap(app_ctx_t *ctx, int x, int y, int64_t started_ms, int64_t ended_ms) {
    const ui_gesture_event_t event = {.type=UI_GESTURE_TAP,.x0=x,.y0=y,.x=x,.y=y,.hold_ms=ended_ms-started_ms}, *ev=&event;
    ctx->now_ms = ended_ms;
''' + input_gate + '\n' + recovery_dispatch + config_tap + r'''
    return APP_REDRAW_NONE;
}
int main(void) {
    uint8_t fb = 0;
    app_ctx_t ctx = {.fb=&fb,.hl=&fb};
    assert(tap(&ctx, 2, 370, 25, 50) == APP_REDRAW_NONE && !s_config_confirm);
    assert(tap(&ctx, 300, 370, 70, 90) == APP_REDRAW_PAGE && s_config_confirm && !partials);
    assert(tick(&ctx) == APP_REDRAW_NONE && !restores);
    assert(tap(&ctx, 300, 370, 130, 150) == APP_REDRAW_DONE && !s_config_confirm);
    assert(partials == 1 && !restores && !buttons && settings_modal_input_owned(&ctx));
    assert(tap(&ctx, 300, 370, 170, 180) == APP_REDRAW_NONE);
    assert(tap(&ctx, 300, 280, 200, 250) == APP_REDRAW_NONE && !saves && !s_config_save_confirm);
    wifi = true; clock_ms = 280;
    assert(tick(&ctx) == APP_REDRAW_DONE && restores == 1 && results == 1);
    assert(strstr(s_notice, "WiFi 请重新连接") && activated == 1 && lights == 1 && books_changed == 1);
    assert(!settings_modal_input_owned(&ctx) && s_config_ignore_through_ms == clock_ms);
    assert(tap(&ctx, 300, 370, clock_ms-205, clock_ms-180) == APP_REDRAW_NONE);
    assert(tap(&ctx, 300, 370, clock_ms-10, clock_ms+10) == APP_REDRAW_NONE);
    assert(tap(&ctx, 300, 280, clock_ms-3, clock_ms+12) == APP_REDRAW_NONE);
    assert(!s_config_confirm && !s_config_save_confirm && !saves && tick(&ctx) == APP_REDRAW_NONE && restores == 1);
    assert(tap(&ctx, 300, 370, clock_ms+1, clock_ms+25) == APP_REDRAW_PAGE && s_config_confirm);
    push_error = EPD_DRAW_FAILED;
    assert(tap(&ctx, 300, 370, clock_ms+50, clock_ms+60) == APP_REDRAW_PAGE && partials == 2);
    assert(settings_modal_input_owned(&ctx) && restores == 1);
    int before = busy_paints;
    config_render_controls(ctx.fb);
    assert(busy_paints == before+1);
    outcome = APP_RESTORE_NO_CARD; clock_ms += 180;
    assert(tick(&ctx) == APP_REDRAW_DONE && restores == 2 && results == 2);
    assert(strstr(s_notice, "未识别到 TF 卡") && activated == 1 && lights == 1 && books_changed == 1);
    // 保存到 TF 卡与恢复一样需要两次点击；第一次只给出提示，不执行 I/O。
    // Saving to TF also takes two taps: the first only shows a notice without I/O.
    assert(tap(&ctx, 300, 280, clock_ms+30, clock_ms+44) == APP_REDRAW_PAGE && s_config_save_confirm && !saves);
    assert(strstr(s_notice, "请再次确认"));
    assert(tap(&ctx, 300, 280, clock_ms+46, clock_ms+58) == APP_REDRAW_PAGE && !s_config_save_confirm && saves == 1);
    save_outcome = APP_BACKUP_INTERNAL_VOLUME;
    assert(tap(&ctx, 300, 280, clock_ms+60, clock_ms+70) == APP_REDRAW_PAGE && s_config_save_confirm);
    assert(tap(&ctx, 300, 280, clock_ms+72, clock_ms+82) == APP_REDRAW_PAGE && strstr(s_notice, "机内阅读数据"));
    save_outcome = APP_BACKUP_TF_WRITE;
    assert(tap(&ctx, 300, 280, clock_ms+84, clock_ms+94) == APP_REDRAW_PAGE && s_config_save_confirm);
    assert(tap(&ctx, 300, 280, clock_ms+96, clock_ms+106) == APP_REDRAW_PAGE && strstr(s_notice, "TF 卡剩余空间"));
    const int entry_y = recovery_entry.y + recovery_entry.height / 2;
    const int accept_y = recovery_accept.y + recovery_accept.height / 2;
    const int cancel_y = recovery_cancel.y + recovery_cancel.height / 2;
    int entries = recovery_entries;
    const book_recovery_result_t states[] = {BOOK_RECOVERY_READY, BOOK_RECOVERY_LAYOUT, BOOK_RECOVERY_UNMOUNTABLE};
    for (int i = 0; i < 3; ++i) {
        probe_result = states[i];
        recovery_check();
        config_render_controls(ctx.fb);
        assert(s_recovery == RECOVERY_IDLE && recovery_entries == ++entries && probes == i+1);
        assert(tap(&ctx,300,entry_y,clock_ms+100,clock_ms+120)==APP_REDRAW_PAGE);
        assert(s_recovery==RECOVERY_CONFIRM && settings_modal_input_owned(&ctx));
        recovery_render(ctx.fb);
        assert(recovery_confirms==i+1 && probes==i+1 && tick(&ctx)==APP_REDRAW_NONE && !rebuilds);
        assert(tap(&ctx,300,cancel_y,clock_ms+150,clock_ms+175)==APP_REDRAW_PAGE && s_recovery==RECOVERY_IDLE);
        assert(tick(&ctx)==APP_REDRAW_NONE && !rebuilds);
    }
    assert(tap(&ctx,300,entry_y,clock_ms+180,clock_ms+200)==APP_REDRAW_PAGE);
    assert(tap(&ctx,300,entry_y,clock_ms+201,clock_ms+220)==APP_REDRAW_PAGE && s_recovery==RECOVERY_IDLE);
    assert(tick(&ctx)==APP_REDRAW_NONE && !rebuilds);
    assert(tap(&ctx,300,entry_y,clock_ms+221,clock_ms+240)==APP_REDRAW_PAGE);
    ui_gesture_event_t g={.type=UI_GESTURE_LONG_PRESS,.x0=300,.y0=accept_y,.x=300,.y=accept_y};
    assert(recovery_gesture(&ctx, &g)==APP_REDRAW_NONE && s_recovery==RECOVERY_CONFIRM);
    g.type=UI_GESTURE_TAP; g.x=0;
    assert(recovery_gesture(&ctx, &g)==APP_REDRAW_PAGE && s_recovery==RECOVERY_IDLE);
    assert(tick(&ctx)==APP_REDRAW_NONE && !rebuilds);
    for (int i = 0; i < 7; ++i) {
        assert(tap(&ctx,300,entry_y,clock_ms+10,clock_ms+20)==APP_REDRAW_PAGE);
        assert(tap(&ctx,300,accept_y,clock_ms+30,clock_ms+40)==APP_REDRAW_PAGE);
        assert(s_recovery==RECOVERY_PENDING && !s_config_confirm);
        recovery_render(ctx.fb);
        assert(tap(&ctx,300,accept_y,clock_ms+50,clock_ms+60)==APP_REDRAW_NONE);
        assert(rebuilds==(i==6));
        usb=i==0;ota=i==1;transfer.state=i==2;jobs=i!=3;percentage=i==4?19:50;
        rebuild_result=i==5?BOOK_RECOVERY_READY:BOOK_RECOVERY_VERIFIED;
        clock_ms+=70;
        assert(tick(&ctx)==APP_REDRAW_PAGE && rebuilds==(i<5?0:i-4));
        assert(s_recovery==RECOVERY_IDLE && tick(&ctx)==APP_REDRAW_NONE);
        if (i==5) assert(strstr(s_notice,"无需重建"));
        if (i==6) assert(strstr(s_notice,"已重建并验证"));
        config_render_controls(ctx.fb);
        assert(recovery_entries==++entries && probes==3);
        assert(tap(&ctx,300,entry_y,clock_ms-3,clock_ms+4)==APP_REDRAW_NONE);
    }
    app_device_settings_offer_storage_rebuild(false);
    assert(s_enter_page==SETTINGS_CONFIG && s_recovery==RECOVERY_IDLE);
    recovery_begin_automatic(true);
    assert(s_recovery==RECOVERY_CONFIRM && settings_modal_input_owned(&ctx));
    assert(tap(&ctx,300,accept_y,clock_ms+5,clock_ms+10)==APP_REDRAW_NONE);
    assert(tick(&ctx)==APP_REDRAW_NONE && rebuilds==2);
    recovery_push_error = EPD_DRAW_FAILED;
    assert(recovery_present(&ctx, APP_REDRAW_PAGE) && !s_recovery_confirm_visible);
    assert(tap(&ctx,300,accept_y,clock_ms+5,clock_ms+10)==APP_REDRAW_NONE);
    recovery_push_error = EPD_DRAW_SUCCESS;
    assert(recovery_present(&ctx, APP_REDRAW_FULL) && s_recovery_confirm_visible);
    assert(tap(&ctx,300,accept_y,clock_ms-10,clock_ms+10)==APP_REDRAW_NONE);
    assert(tap(&ctx,300,cancel_y,clock_ms+20,clock_ms+30)==APP_REDRAW_NONE && ctx.request_return);
    assert(s_page==SETTINGS_MAIN && !settings_modal_input_owned(&ctx) && tick(&ctx)==APP_REDRAW_NONE && rebuilds==2);
    ctx.request_return = false;
    app_device_settings_offer_storage_rebuild(true);
    assert(recovery_present(&ctx, APP_REDRAW_PAGE));
    assert(tap(&ctx,300,accept_y,clock_ms+5,clock_ms+10)==APP_REDRAW_PAGE && s_recovery==RECOVERY_PENDING);
    recovery_interrupt();
    assert(s_recovery==RECOVERY_RESULT && strstr(s_notice,"已取消") && tick(&ctx)==APP_REDRAW_NONE && rebuilds==2);
    assert(tap(&ctx,300,cancel_y,clock_ms+20,clock_ms+30)==APP_REDRAW_PAGE && !ctx.request_return);
    app_device_settings_offer_storage_rebuild(true);
    assert(recovery_present(&ctx, APP_REDRAW_PAGE));
    assert(tap(&ctx,300,accept_y,clock_ms+5,clock_ms+10)==APP_REDRAW_PAGE && s_recovery==RECOVERY_PENDING);
    assert(rebuilds==2 && tick(&ctx)==APP_REDRAW_PAGE && rebuilds==3 && s_recovery==RECOVERY_RESULT);
    recovery_render(ctx.fb);
    assert(tick(&ctx)==APP_REDRAW_NONE);
    assert(tap(&ctx,300,cancel_y,clock_ms+20,clock_ms+30)==APP_REDRAW_PAGE && !ctx.request_return);
    assert(s_page==SETTINGS_MAIN && !settings_modal_input_owned(&ctx));
    puts("PASS: automatic dialog rejects pre-render/stale taps and failed frames; cancel, interrupted consent, and return after result");
    puts("PASS: visible rebuild entry, separate tap confirmation, cancellation, busy/power gates and one-shot execution");
    puts("PASS: restore feedback precedes I/O; replayed taps cannot rearm restore; success and failure unlock controls");
}
'''

with tempfile.TemporaryDirectory(prefix="settings-backup-") as directory:
    folder = Path(directory)
    env, _ = toolchain(folder)
    binary = folder / "test"
    subprocess.run(["cc", "-std=gnu11", "-Wall", "-Wextra", "-Werror",
                    "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                    "-Itools/settings_backup_stubs", "-Icomponents/restore_nvs/include", "-Icomponents/wifi_transfer/include",
                    "-Imain", "-Imain/services", str(ROOT / "main/time/device_zone.c"), "tools/settings_backup_host_test.c", "-o", str(binary)],
                   cwd=ROOT, env=env, check=True)
    subprocess.run([str(binary)], cwd=ROOT, env=env, check=True)
    fixture = folder / "restore.c"
    fixture.write_text(unit, encoding="utf-8")
    binary = folder / "restore"
    subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                    "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                    str(fixture), "-o", str(binary)], cwd=ROOT, env=env, check=True)
    subprocess.run([str(binary)], cwd=ROOT, env=env, check=True)
