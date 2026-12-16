#!/usr/bin/env python3
"""中文：执行真实日志调试子页（系统日志 + 电量校准日志）渲染、几何与交互回归。
English: Exercise real Settings Power-Log subpage (system log + batt.log) pure rendering, layout bounds and touch interactions.
"""
from pathlib import Path
import subprocess
import tempfile

from home_cover_cache_host_test import function
from run_reader_baseline import toolchain

ROOT = Path(__file__).resolve().parents[1]

unit = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "system_log.h"
#include "log_upload.h"
#include "network_policy.h"
#include "ui_locale.h"
#include "ui_nav_layout.h"

#define EPD_DRAW_ALIGN_LEFT 0
#define EPD_DRAW_ALIGN_CENTER 2
#define SETTINGS_IOS_CARD_RADIUS 26
#define UI_GRAY_WHITE 0xff
#define UI_GRAY_BLACK 0
#define ESP_OK 0
#define ESP_MAC_WIFI_STA 1
#define APP_REDRAW_NONE 0
#define APP_REDRAW_PAGE 1
typedef int app_redraw_t;
typedef struct { int x, y, width, height; } EpdRect;

static char s_notice[96];
static system_log_status_t s_syslog_ui;
static bool s_syslog_clear_confirm;
static int64_t s_syslog_next_ms;
static char s_power_log_mac[sizeof("00:00:00:00:00:00")];
#define APP_REDRAW_AREA 2
typedef struct {int64_t now_ms; uint8_t *fb;} app_ctx_t;
static bool g_sys_log_on;
static bool g_batt_log_on;
static bool g_clear_ok = true;
static bool g_in_render;
static bool g_mac_ok = true;
static unsigned g_mac_reads;
static unsigned g_refresh_calls, g_clear_calls, g_sys_toggles, g_batt_toggles;
static system_log_status_t g_live_status;

static char g_painted[4096];
static EpdRect g_boxes[32];
static unsigned g_box_count;

static void append_text(const char *s) {
    assert(strlen(g_painted) + strlen(s) + 2 < sizeof(g_painted));
    strcat(g_painted, s);
    strcat(g_painted, "\n");
}

static void record_top_box(EpdRect r) {
    assert(r.x >= 36 && r.x + r.width <= 648);
    assert(r.y >= 174 && r.y + r.height <= UI_NAV_TOP);
    for (unsigned i = 0; i < g_box_count; ++i) {
        const EpdRect o = g_boxes[i];
        const bool overlap = r.x < o.x + o.width && r.x + r.width > o.x &&
                             r.y < o.y + o.height && r.y + r.height > o.y;
        assert(!overlap);
    }
    assert(g_box_count < sizeof(g_boxes) / sizeof(g_boxes[0]));
    g_boxes[g_box_count++] = r;
}

static int esp_read_mac(uint8_t *out, int type) {
    assert(!g_in_render && type == ESP_MAC_WIFI_STA);
    ++g_mac_reads;
    if (!g_mac_ok) return -1;
    const uint8_t mac[] = {0x02, 0x0a, 0x00, 0xb4, 0xce, 0xf9};
    memcpy(out, mac, sizeof(mac));
    return ESP_OK;
}

static bool app_settings_sys_log(void) { return g_sys_log_on; }
static void app_settings_set_sys_log(bool on) {
    assert(!g_in_render);
    ++g_sys_toggles;
    g_sys_log_on = on;
    g_live_status.enabled = on;
}
static bool app_settings_batt_log(void) { return g_batt_log_on; }
static void app_settings_set_batt_log(bool on) {
    assert(!g_in_render);
    ++g_batt_toggles;
    g_batt_log_on = on;
}
void system_log_refresh_sizes(void) {
    assert(!g_in_render);
    ++g_refresh_calls;
}
void system_log_get_status(system_log_status_t *out) { *out = g_live_status; }
bool system_log_clear(void) {
    assert(!g_in_render);
    ++g_clear_calls;
    if (g_clear_ok) {
        g_live_status.current_bytes = 0;
        g_live_status.backup_bytes = 0;
        g_live_status.written_lines = 0;
        g_live_status.dropped_lines = 0;
        g_live_status.dropped_critical = 0;
        g_live_status.io_errors = 0;
    }
    return g_clear_ok;
}

static void back_header(uint8_t *fb, const char *title) { (void)fb; append_text(title); }
static void ios_section_label(uint8_t *fb, int y, const char *title) {
    (void)fb;
    record_top_box((EpdRect){50, y, 584, 34});
    append_text(title);
}
static void ios_card(uint8_t *fb, EpdRect r, int radius) {
    (void)fb; (void)radius;
    record_top_box(r);
}
static void ios_divider(uint8_t *fb, int y, int x, int width) {
    (void)fb; (void)y; (void)x; (void)width;
}
static void ios_toggle_track(uint8_t *fb, EpdRect r, bool active) {
    (void)fb; (void)r; (void)active;
}
static void settings_pair(uint8_t *fb, EpdRect r, int lpx, const char *l, int vpx, const char *v) {
    (void)fb; (void)lpx; (void)vpx;
    assert(r.x >= 36 && r.x + r.width <= 648 && r.y >= 174 && r.y + r.height <= UI_NAV_TOP);
    append_text(l);
    append_text(v);
}
static void ui_text_box(uint8_t *fb, EpdRect r, int px, const char *s, int align, bool inverted) {
    (void)fb; (void)px; (void)inverted;
    assert(align == EPD_DRAW_ALIGN_LEFT || align == EPD_DRAW_ALIGN_CENTER);
    assert(r.x >= 36 && r.x + r.width <= 648);
    assert(r.y >= 174 && r.y + r.height <= UI_NAV_TOP);
    append_text(s);
}
static void ui_nav_draw(uint8_t *fb, int page) { (void)fb; assert(page == 3); }
static bool ui_rect_hit(EpdRect r, int x, int y) {
    return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height;
}
'''

source = ROOT / "main/apps/app_device_settings.c"
src = source.read_text()
unit += src[src.index("static const EpdRect s_syslog_toggle_rect"):src.index("// 主页刷新模式只列出")]
unit += r'''
static log_upload_view_t mock_upload;
static int starts, approvals;
bool log_upload_last(char code[10]){assert(!g_in_render);code[0]=0;return false;}
bool log_upload_quiesce(unsigned ms){assert(!g_in_render && !ms);return true;}
log_upload_state_t log_upload_start(void){assert(!g_in_render);starts++;mock_upload.state=LOG_UPLOAD_PREPARING;return mock_upload.state;}
log_upload_view_t log_upload_view(void){assert(!g_in_render);return mock_upload;}
void log_upload_allow_cellular(void){assert(!g_in_render);approvals++;}
static network_route_t network_service_route(void){assert(!g_in_render);return NETWORK_ROUTE_AUTO;}
static struct {const char *version;} desc={"1.3.4"};
#define esp_app_get_description() (&desc)
static void ios_pill_button(uint8_t *fb,EpdRect r,const char *s,bool primary){(void)fb;(void)primary;record_top_box(r);append_text(s);}
static void ui_fill_rect_fast(EpdRect r,int c,uint8_t *fb){(void)c;(void)fb;assert(r.width>0&&r.y>=450&&r.y+r.height<=570);}
'''
unit += src[src.index("static void upload_reset("):src.index("static void power_log_enter(")]
for name in ("power_log_enter", "power_log_render", "power_log_touch"):
    unit += function(name, source) + "\n"

unit += r'''
static void paint_check(void) {
    uint8_t fb = 0;
    g_painted[0] = '\0';
    g_box_count = 0;
    g_in_render = true;
    power_log_render(&fb);
    g_in_render = false;
}

int main(void) {
    assert(strstr(upload_label(LOG_UPLOAD_USB),"USB") && strstr(upload_label(LOG_UPLOAD_TRANSFER),"传书"));
    assert(strstr(upload_label(LOG_UPLOAD_BLUETOOTH),"蓝牙") && strstr(upload_label(LOG_UPLOAD_OTA),"更新"));
    assert(strstr(upload_label(LOG_UPLOAD_NO_MEMORY),"内存不足"));
    // 1. TF 未挂载态：纯绘制、点击清空给出提示且不触发确认或清空调用。
    // 1. Unmounted SD state: pure paint, tapping Clear shows notice without arming confirm.
    g_live_status = (system_log_status_t){.enabled = false, .sd_ready = false};
    power_log_enter(1000);
    assert(g_mac_reads == 1 && s_syslog_next_ms == 3000);
    paint_check();
    assert(g_refresh_calls == 1 && g_clear_calls == 0);
    assert(strstr(g_painted, "Wi-Fi MAC\n02:0A:00:B4:CE:F9\n"));
    assert(power_log_touch(100, 850) == APP_REDRAW_NONE);
    assert(strstr(g_painted, "日志调试") && strstr(g_painted, "系统日志") && strstr(g_painted, "电量日志"));
    assert(strstr(g_painted, "TF 卡未挂载"));
    assert(strstr(g_painted, "清空系统日志"));

    assert(power_log_touch(100, 560) == APP_REDRAW_PAGE);
    assert(!s_syslog_clear_confirm && g_clear_calls == 0 && strstr(s_notice, "TF 卡未挂载"));
    paint_check();
    assert(strstr(g_painted, "TF 卡未挂载"));

    // 关闭记录不妨碍上传历史文件；空日志和退出确认都不启动任务。
    // Historical logs remain eligible while disabled; empty logs and dismissal never start a job.
    s_syslog_ui=(system_log_status_t){.sd_ready=true};
    assert(power_log_touch(100,480)==APP_REDRAW_PAGE && !s_upload_open && !starts && strstr(s_notice,"暂无系统日志"));
    s_syslog_ui.backup_bytes=4096;
    assert(power_log_touch(100,480)==APP_REDRAW_PAGE && s_upload_open && !starts && !g_sys_log_on);
    assert(upload_touch(100,960)==APP_REDRAW_PAGE && !s_upload_open && !starts && !g_sys_log_on);

    // 2. 开启系统日志、KB 显示与丢行告警显示。
    // 2. Toggle system log on, verify KB stats and drop/IO warning display.
    g_live_status = (system_log_status_t){
        .enabled = false, .sd_ready = true,
        .current_bytes = 20480, .backup_bytes = 4096,
        .written_lines = 321, .dropped_lines = 2, .dropped_critical = 1, .io_errors = 4,
    };
    assert(power_log_touch(100, 290) == APP_REDRAW_PAGE);
    assert(g_sys_log_on && g_sys_toggles == 1 && g_refresh_calls == 2 && !s_notice[0]);
    paint_check();
    assert(strstr(g_painted, "日志占用 24 KB · 已写 321 行"));
    assert(strstr(g_painted, "跳过 3 · 写入失败 4"));

    // 3. MB 显示（>= 1 MiB）与无异常时的路径提示。
    // 3. MB formatting (>= 1 MiB) and normal path hint when no drops/errors.
    s_syslog_ui.current_bytes = 2 * 1024 * 1024;
    s_syslog_ui.backup_bytes = 512 * 1024;
    s_syslog_ui.dropped_lines = 0;
    s_syslog_ui.dropped_critical = 0;
    s_syslog_ui.io_errors = 0;
    paint_check();
    assert(strstr(g_painted, "日志占用 2.5 MB · 已写 321 行"));
    assert(strstr(g_painted, "/logs/sys.log · 上限 8 MB"));

    // 上传与移动流量分开确认，局刷进度。/ Separate upload and cellular consent, partial progress paint.
    assert(power_log_touch(100,480)==APP_REDRAW_PAGE && s_upload_open && !starts);
    paint_check();assert(strstr(g_painted,"确认上传"));
    assert(upload_touch(100,850)==APP_REDRAW_PAGE && starts==1 && !approvals);
    app_ctx_t ctx={.now_ms=1000};
    mock_upload=(log_upload_view_t){.state=LOG_UPLOAD_ASK_4G,.size=200};
    assert(upload_tick(&ctx)==APP_REDRAW_PAGE);paint_check();
    assert(upload_touch(100,850)==APP_REDRAW_NONE && !approvals);
    assert(upload_touch(100,690)==APP_REDRAW_NONE && approvals==1);
    mock_upload.state=LOG_UPLOAD_SENDING;assert(upload_tick(&ctx)==APP_REDRAW_PAGE);
    mock_upload.sent=120;assert(upload_tick(&ctx)==APP_REDRAW_NONE);
    ctx.now_ms+=2000;assert(upload_tick(&ctx)==APP_REDRAW_AREA);
    mock_upload.state=LOG_UPLOAD_DONE;strcpy(mock_upload.code,"K7M2-9X4P");
    assert(upload_tick(&ctx)==APP_REDRAW_PAGE);paint_check();assert(strstr(g_painted,"K7M2-9X4P"));
    assert(upload_touch(100,960)==APP_REDRAW_PAGE && !s_upload_open);
    // 4. 清空系统日志二次确认：点外取消，连续两次点击才执行清空。
    // 4. Two-tap clear confirmation: outside tap cancels; second tap clears.
    assert(power_log_touch(100, 560) == APP_REDRAW_PAGE && s_syslog_clear_confirm && g_clear_calls == 0);
    paint_check();
    assert(strstr(g_painted, "再次点击确认清空"));
    assert(power_log_touch(10, 560) == APP_REDRAW_PAGE && !s_syslog_clear_confirm && g_clear_calls == 0);

    assert(power_log_touch(100, 560) == APP_REDRAW_PAGE && s_syslog_clear_confirm);
    assert(power_log_touch(100, 560) == APP_REDRAW_PAGE && !s_syslog_clear_confirm && g_clear_calls == 1);
    assert(strstr(s_notice, "系统日志已清空") && s_syslog_ui.current_bytes == 0 && s_syslog_ui.written_lines == 0);

    // 5. 清空失败反馈。/ 5. Clear failure feedback.
    g_clear_ok = false;
    assert(power_log_touch(100, 560) == APP_REDRAW_PAGE && s_syslog_clear_confirm);
    assert(power_log_touch(100, 560) == APP_REDRAW_PAGE && !s_syslog_clear_confirm && g_clear_calls == 2);
    assert(strstr(s_notice, "清空失败，请检查 TF 卡"));

    // 6. 电量校准日志开关独立且会取消系统日志清空确认。
    // 6. Battery log toggle is independent and cancels system-log clear confirmation.
    assert(power_log_touch(100, 560) == APP_REDRAW_PAGE && s_syslog_clear_confirm);
    assert(power_log_touch(100, 760) == APP_REDRAW_PAGE && !s_syslog_clear_confirm);
    assert(g_batt_log_on && g_batt_toggles == 1 && g_sys_log_on);
    assert(power_log_touch(100, 950) == APP_REDRAW_NONE);

    // 7. 失败重进不复用旧地址；同页重复绘制不重新读 MAC。
    // 7. Failed re-entry discards a stale MAC; repeated rendering never reads it again.
    assert(g_mac_reads == 1);
    g_mac_ok = false;
    power_log_enter(3000);
    paint_check();
    assert(g_mac_reads == 2 && s_syslog_next_ms == 5000);
    assert(strstr(g_painted, "Wi-Fi MAC\n暂不可用\n"));
    assert(!strstr(g_painted, "02:0A:00:B4:CE:F9"));

    puts("PASS: power-log UI MAC entry/fallback, pure render, bounds, log stats, two-tap clear and independent toggles");
    return 0;
}
'''

with tempfile.TemporaryDirectory(prefix="system-log-ui-") as folder:
    work = Path(folder)
    env, compiler = toolchain(work)
    source_c, binary = work / "test.c", work / "test"
    source_c.write_text(unit)
    subprocess.run(
        compiler + [
            "-std=c11", "-Wall", "-Wextra", "-Werror",
            "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
            "-I" + str(ROOT / "main/diagnostics"),
            "-I" + str(ROOT / "main/services"),
            "-I" + str(ROOT / "main/ui"),
            str(source_c), "-o", str(binary),
        ],
        cwd=ROOT,
        env=env,
        check=True,
    )
    subprocess.run([str(binary)], cwd=ROOT, env=env, check=True)
