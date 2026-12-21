/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：本地双机阅读进度同步全流程子页；绘制只消费 UI 快照，热点扫描与网络状态在 tick 推进。
 * English: Full-flow subview for local reader-to-reader progress sync; painting reads UI snapshots only, while hotspot scans and session polling advance on ticks.
 *
 * 冻结：同步中页面必须先完成一次整页推屏再通知工作任务开始交换；同步期间禁止逐本整页刷新，
 *       仅允许按节流间隔局部 DU 刷新进度子区，且每次局刷前必须通过协作暂停门闩让工作线程停在安全检查点。
 *       （2026-11-30 由「同步期零重绘」调整为「协作暂停 + 限频局部 DU」，以支持大书库进度显示同时防 EPD 欠载。）
 * Frozen: present the full syncing screen once before releasing the worker; never run per-book full-page
 *         redraws during sync. Incremental progress updates are restricted to throttled partial DU refreshes
 *         of the progress sub-area while the worker is parked at a cooperative pause checkpoint.
 */
#include "reading_sync_ui.h"
#include <stdio.h>
#include <string.h>
#include "app_content_open.h"
#include "display.h"
#include "display_refresh.h"
#include "network_local_wifi.h"
#include "read_sync.h"
#include "settings.h"
#include "storage_jobs.h"
#include "ttf_font.h"
#include "ui_kit.h"
#include "ui_locale.h"
#include "ui_nav.h"
#include "usb_storage.h"

/* ---- 页面状态与快照 / View state and snapshots ---- */
enum sync_page { PAGE_MENU, PAGE_HOTSPOTS, PAGE_SESSION, PAGE_IP_INPUT };
enum {
    HOTSPOT_ROWS = 6,
    DISCOVER_ROWS = 5,
    SYNC_PROGRESS_PAINT_MS = 1200,
    SYNC_STAGE_PAINT_MS = 300,
    SYNC_PAUSE_TIMEOUT_MS = 250,
};

typedef struct {
    char ssid[33];
    int8_t rssi;
} sync_hotspot_t;

static enum sync_page s_page;
static rs_status_t s_status;
static rs_progress_t s_drawn_progress;
static bool s_active, s_creating, s_session_ap, s_hotspot_mode;
static bool s_scan_present_pending, s_sync_progress_pending, s_ip_area_pending;
static bool s_hotspot_scan_pending, s_hotspot_scan_error;
static int64_t s_last_tick_ms, s_last_progress_paint_ms;
static char s_input[16], s_target_ssid[33], s_local_name[RS_DEVICE_NAME_CAP];
static sync_hotspot_t s_hotspots[WIFI_TRANSFER_SCAN_MAX];
static size_t s_hotspot_count, s_hotspot_page;
static unsigned s_discover_page;
static const char* s_notice;

static void refresh_local_name(void) {
    const char* name = app_settings_device_name();
    snprintf(s_local_name, sizeof(s_local_name), "%s", name && name[0] ? name : "貉在");
}

static void reset_session_state(bool keep_mode) {
    bool mode = keep_mode ? s_hotspot_mode : false;
    s_page = PAGE_MENU;
    s_active = false;
    s_creating = false;
    s_session_ap = false;
    s_hotspot_mode = mode;
    s_scan_present_pending = false;
    s_sync_progress_pending = false;
    s_ip_area_pending = false;
    s_hotspot_scan_pending = false;
    s_hotspot_scan_error = false;
    s_last_tick_ms = 0;
    s_last_progress_paint_ms = 0;
    s_notice = NULL;
    s_hotspot_count = 0;
    s_hotspot_page = 0;
    s_discover_page = 0;
    s_status = (rs_status_t){ 0 };
    s_drawn_progress = (rs_progress_t){ 0 };
    memset(s_input, 0, sizeof(s_input));
    memset(s_target_ssid, 0, sizeof(s_target_ssid));
    refresh_local_name();
}

void reading_sync_ui_enter(void) {
    reset_session_state(false);
}

void reading_sync_ui_stop(void) {
    if (s_active) read_sync_stop();
    reset_session_state(true);
}

/* ---- 共用几何定义 / Shared layout geometry ---- */
static EpdRect back_hit_rect(void) { return (EpdRect){ 16, 64, 96, 88 }; }
static EpdRect mode_tab_rect(int idx) { return (EpdRect){ 41 + idx * 301, 299, 301, 68 }; }
static EpdRect role_card_rect(int idx) { return (EpdRect){ 36, 434 + idx * 184, 612, 166 }; }
static EpdRect hotspot_row_rect(int row) { return (EpdRect){ 36, 404 + row * 90, 612, 90 }; }
static EpdRect hotspot_prev_rect(void) { return (EpdRect){ 36, 972, 76, 72 }; }
static EpdRect hotspot_rescan_rect(void) { return (EpdRect){ 126, 972, 432, 72 }; }
static EpdRect hotspot_next_rect(void) { return (EpdRect){ 572, 972, 76, 72 }; }
static EpdRect discover_row_rect(int row) { return (EpdRect){ 36, 334 + row * 104, 612, 104 }; }
static EpdRect discover_pager_rect(bool next) { return (EpdRect){ next ? 478 : 36, 876, 170, 60 }; }
static EpdRect discover_manual_rect(void) { return (EpdRect){ 36, 964, 612, 76 }; }
static EpdRect discover_cancel_rect(void) { return (EpdRect){ 36, 1058, 612, 72 }; }
static EpdRect ip_display_rect(void) { return (EpdRect){ 36, 224, 612, 96 }; }
static EpdRect ip_quick_rect(void) { return (EpdRect){ 430, 336, 218, 48 }; }
static EpdRect ip_refresh_area(void) { return (EpdRect){ 36, 220, 612, 174 }; }
static EpdRect sync_progress_area(void) { return (EpdRect){ 52, 506, 580, 232 }; }
static EpdRect ip_key_rect(int i) {
    return (EpdRect){ 36 + (i % 3) * 210, 414 + (i / 3) * 132, 192, 114 };
}
static EpdRect ip_submit_rect(void) { return (EpdRect){ 36, 982, 612, 82 }; }
static EpdRect ip_back_list_rect(void) { return (EpdRect){ 36, 1082, 612, 58 }; }
static EpdRect primary_footer_rect(void) { return (EpdRect){ 36, 944, 612, 82 }; }
static EpdRect secondary_footer_rect(void) { return (EpdRect){ 36, 1044, 612, 76 }; }

static bool hit(const ui_gesture_event_t* ev, EpdRect r) {
    return ui_rect_hit(r, ev->x0, ev->y0) && ui_rect_hit(r, ev->x, ev->y);
}

static bool local_subnet_prefix(char out[16]) {
    const char* last_dot = strrchr(s_status.ip, '.');
    if (!last_dot || last_dot == s_status.ip) {
        out[0] = 0;
        return false;
    }
    size_t len = (size_t)(last_dot - s_status.ip) + 1;
    if (len >= 16) {
        out[0] = 0;
        return false;
    }
    memcpy(out, s_status.ip, len);
    out[len] = 0;
    return true;
}

static const char* signal_label(int8_t rssi) {
    return rssi > -60 ? "信号强" : rssi > -75 ? "信号良好" : "信号一般";
}

/* ---- 共享墨水屏绘制原语 / Shared e-ink drawing primitives ---- */
static void sync_card_border(uint8_t* fb, EpdRect r, int radius) {
    ui_draw_control_frame(fb, r, radius, UI_GRAY_BLACK);
}

static void sync_subcard(uint8_t* fb, EpdRect r, int radius) {
    ui_fill_round_rect(fb, r, radius, UI_GRAY_WHITE);
    ui_draw_round_rect(fb, r, radius, UI_GRAY_LIGHT);
}

static void sync_card(uint8_t* fb, EpdRect r, int radius) {
    ui_fill_round_rect(fb, r, radius, UI_GRAY_WHITE);
    sync_card_border(fb, r, radius);
}

static void sync_rule(uint8_t* fb, int x, int y, int w) {
    ui_fill_rect_fast((EpdRect){ x, y, w, 2 }, 0xc0, fb);
}

static void sync_soften_ink(uint8_t* fb, EpdRect r) {
    for (int y = r.y; y < r.y + r.height; ++y) {
        for (int x = r.x; x < r.x + r.width; ++x) {
            if (ui_read_pixel(fb, x, y) < 9) epd_draw_pixel(x, y, 0x90, fb);
        }
    }
}

static void sync_button(uint8_t* fb, EpdRect r, const char* label, bool primary, bool enabled) {
    bool dark = primary && enabled;
    ui_fill_round_rect(fb, r, 18, dark ? UI_GRAY_BLACK : UI_GRAY_WHITE);
    if (!dark) {
        if (enabled) sync_card_border(fb, r, 18);
        else ui_draw_round_rect(fb, r, 18, UI_GRAY_LIGHT);
    }
    ui_text_box(fb, (EpdRect){ r.x + 14, r.y + 6, r.width - 28, r.height - 12 }, 25,
                label, EPD_DRAW_ALIGN_CENTER, dark);
    if (!enabled) sync_soften_ink(fb, r);
}

static void sync_icon_button(uint8_t* fb, EpdRect r, ui_icon_t icon, bool enabled) {
    ui_fill_round_rect(fb, r, 16, UI_GRAY_WHITE);
    if (enabled) sync_card_border(fb, r, 16);
    else ui_draw_round_rect(fb, r, 16, UI_GRAY_LIGHT);
    ui_draw_icon(fb, r.x + r.width / 2, r.y + r.height / 2, 30, icon,
                 enabled ? UI_GRAY_BLACK : UI_GRAY_LIGHT);
}

static void sync_pill(uint8_t* fb, EpdRect r, const char* label, bool dark) {
    int radius = r.height / 2;
    ui_fill_round_rect(fb, r, radius, dark ? UI_GRAY_BLACK : UI_GRAY_WHITE);
    if (!dark) ui_draw_round_rect(fb, r, radius, UI_GRAY_LIGHT);
    ui_text_box(fb, (EpdRect){ r.x + 12, r.y + 3, r.width - 24, r.height - 6 }, 18,
                label, EPD_DRAW_ALIGN_CENTER, dark);
}

static void sync_circle_badge(uint8_t* fb, int cx, int cy, int radius, bool solid) {
    if (solid) {
        epd_fill_circle(cx, cy, radius, UI_GRAY_BLACK, fb);
        return;
    }
    epd_fill_circle(cx, cy, radius, UI_GRAY_WHITE, fb);
    epd_draw_circle(cx, cy, radius, UI_GRAY_BLACK, fb);
    epd_draw_circle(cx, cy, radius - 1, UI_GRAY_BLACK, fb);
}

static void sync_header(uint8_t* fb, const char* title) {
    ui_clear_page(fb);
    ui_nav_status(fb);
    ui_nav_back(fb, 36, 79);
    ui_text_box(fb, (EpdRect){ 116, 79, 452, 56 }, 34, title, EPD_DRAW_ALIGN_CENTER, false);
    sync_rule(fb, 36, 146, 612);
}

// 顶部三步进度条：step 0=连接网络、1=配对确认、2=同步进度；all_done 标示全部完成。
// Top three-step progress strip: 0=network, 1=pair/confirm, 2=sync; all_done marks full completion.
static void sync_steps(uint8_t* fb, int active_step, bool all_done) {
    static const char* const labels[3] = { "1 连接网络", "2 配对确认", "3 同步进度" };
    for (int i = 0; i < 3; ++i) {
        int x = 36 + i * 208;
        bool done = all_done || i < active_step;
        bool current = !all_done && i == active_step;
        ui_text_box(fb, (EpdRect){ x, 158, 196, 30 }, 17, labels[i], EPD_DRAW_ALIGN_CENTER, false);
        if (!done && !current) sync_soften_ink(fb, (EpdRect){ x, 158, 196, 30 });
        int bar_h = current ? 6 : done ? 4 : 2;
        int bar_y = 196 + (6 - bar_h) / 2;
        ui_fill_rect_fast((EpdRect){ x, bar_y, 196, bar_h },
                          (done || current) ? UI_GRAY_BLACK : 0xc0, fb);
    }
}

static void draw_step_number(uint8_t* fb, int cx, int cy, const char* num) {
    epd_fill_circle(cx, cy, 15, UI_GRAY_BLACK, fb);
    ui_text_box(fb, (EpdRect){ cx - 12, cy - 12, 24, 24 }, 17, num, EPD_DRAW_ALIGN_CENTER, true);
}

static void draw_tab_item(uint8_t* fb, EpdRect r, ui_icon_t icon, const char* label, bool selected) {
    if (selected) ui_fill_round_rect(fb, r, 15, UI_GRAY_BLACK);
    int px = ui_text_fit_px(ui_text_effective_px(22), r.width - 56, r.height - 14, label);
    int tw = ui_text_fixed_width_px(px, label);
    int total = 26 + 10 + tw;
    int left = r.x + (r.width - total) / 2;
    int cy = r.y + r.height / 2;
    ui_draw_icon(fb, left + 13, cy, 26, icon, selected ? UI_GRAY_WHITE : UI_GRAY_BLACK);
    ui_text_fixed_vc(fb, left + 36, cy, px, label, EPD_DRAW_ALIGN_LEFT, selected);
}

/* ---- 1. 同步首页 / Sync menu ---- */
static void draw_menu(uint8_t* fb) {
    sync_header(fb, "阅读同步");

    // 范围说明与本机名称条。/ Scope summary and local device-name banner.
    EpdRect scope = { 36, 166, 612, 104 };
    sync_subcard(fb, scope, 20);
    ui_draw_icon(fb, 80, scope.y + scope.height / 2, 40, UI_ICON_FOLDER_SYNC, UI_GRAY_BLACK);
    ui_text_box(fb, (EpdRect){ 122, 180, 506, 36 }, 22, "仅同步共有书籍的较远进度", EPD_DRAW_ALIGN_LEFT, false);
    char device_line[128];
    snprintf(device_line, sizeof(device_line), ui_tr("本机：%s · 不传书、不改书签"), s_local_name);
    ui_text_value_box(fb, (EpdRect){ 122, 222, 506, 32 }, 17, device_line, EPD_DRAW_ALIGN_LEFT, false);

    // 连接方式分段切换。/ Transport segmented control.
    EpdRect track = { 36, 294, 612, 78 };
    sync_card(fb, track, 20);
    draw_tab_item(fb, mode_tab_rect(0), UI_ICON_WIFI, "已有 WiFi", !s_hotspot_mode);
    draw_tab_item(fb, mode_tab_rect(1), UI_ICON_RADIO_TOWER, "设备热点", s_hotspot_mode);
    ui_text_box(fb, (EpdRect){ 36, 384, 612, 34 }, 18,
                s_hotspot_mode ? "无 WiFi 时，由一台创建专用同步热点直连"
                               : "两台阅读器连接同一 WiFi 时使用，自动发现设备",
                EPD_DRAW_ALIGN_CENTER, false);

    // 创建方与加入方大卡片。/ Host and joiner hero role cards.
    for (int i = 0; i < 2; ++i) {
        EpdRect card = role_card_rect(i);
        sync_card(fb, card, 22);
        EpdRect badge = { card.x + 24, card.y + 49, 68, 68 };
        bool is_host = (i == 0);
        if (is_host) {
            ui_fill_round_rect(fb, badge, 18, UI_GRAY_BLACK);
            ui_draw_icon(fb, badge.x + 34, badge.y + 34, 34,
                         s_hotspot_mode ? UI_ICON_RADIO_TOWER : UI_ICON_WIFI, UI_GRAY_WHITE);
        } else {
            sync_card(fb, badge, 18);
            ui_draw_icon(fb, badge.x + 34, badge.y + 34, 34, UI_ICON_SEARCH, UI_GRAY_BLACK);
        }
        ui_text_box(fb, (EpdRect){ card.x + 112, card.y + 26, 444, 42 }, 28,
                    is_host ? "创建同步" : "加入同步", EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){ card.x + 112, card.y + 76, 444, 32 }, 19,
                    is_host ? (s_hotspot_mode ? "开启专用同步热点，供对方设备直连"
                                              : "本机作为创建方，等待对方设备加入")
                            : (s_hotspot_mode ? "搜索并连接创建方开启的同步热点"
                                              : "自动搜索同一 WiFi 下的创建方设备"),
                    EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){ card.x + 112, card.y + 114, 444, 28 }, 16,
                    is_host ? (s_hotspot_mode ? "无需热点密码，同步完成后自动关闭"
                                              : "收到请求后核对设备名并确认即可开始")
                            : (s_hotspot_mode ? "点选对方热点即可直连，无需输密码"
                                              : "支持从列表点选，或手动输入对方 IP"),
                    EPD_DRAW_ALIGN_LEFT, false);
        ui_draw_icon(fb, card.x + card.width - 30, card.y + card.height / 2, 26,
                     UI_ICON_CHEVRON_RIGHT, 0x50);
    }

    if (s_notice) {
        EpdRect bar = { 36, 804, 612, 62 };
        sync_card(fb, bar, 14);
        ui_text_box(fb, (EpdRect){ 54, 814, 576, 42 }, 20, s_notice, EPD_DRAW_ALIGN_CENTER, false);
    }

    // 底部三步使用说明。/ Bottom three-step guidance card.
    EpdRect guide = { 36, 898, 612, 248 };
    sync_subcard(fb, guide, 20);
    ui_text_box(fb, (EpdRect){ 62, 916, 560, 34 }, 19, "三步完成双机同步", EPD_DRAW_ALIGN_LEFT, false);
    static const char* const nums[3] = { "1", "2", "3" };
    static const char* const tips[3] = {
        "确保两台设备都已放入同一本书（书名可不同）",
        "一台选「创建同步」，第二台选「加入同步」",
        "创建方核对设备名称并确认，双向采用较远进度",
    };
    for (int i = 0; i < 3; ++i) {
        int y = 964 + i * 58;
        draw_step_number(fb, 78, y + 20, nums[i]);
        ui_text_box(fb, (EpdRect){ 110, y + 2, 514, 36 }, 18, tips[i], EPD_DRAW_ALIGN_LEFT, false);
    }
}

/* ---- 2. 选择同步热点 / Sync hotspot picker ---- */
static void draw_hotspots(uint8_t* fb) {
    sync_header(fb, "选择同步热点");
    sync_steps(fb, 0, false);

    EpdRect info = { 36, 224, 612, 110 };
    sync_subcard(fb, info, 20);
    ui_draw_icon(fb, 76, 262, 32, UI_ICON_RADIO_TOWER, UI_GRAY_BLACK);
    ui_text_box(fb, (EpdRect){ 108, 240, 516, 40 }, 23, "寻找对方设备开启的同步热点", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){ 64, 286, 560, 34 }, 18, "选择下方同步热点，点选即自动直连", EPD_DRAW_ALIGN_LEFT, false);

    ui_text_box(fb, (EpdRect){ 42, 356, 320, 36 }, 22, "可用同步热点", EPD_DRAW_ALIGN_LEFT, false);
    char count_label[48];
    if (s_hotspot_scan_pending) snprintf(count_label, sizeof(count_label), "%s", ui_tr("正在搜索…"));
    else snprintf(count_label, sizeof(count_label), ui_tr("共 %u 个"), (unsigned)s_hotspot_count);
    ui_text_box(fb, (EpdRect){ 380, 356, 262, 36 }, 19, count_label, EPD_DRAW_ALIGN_RIGHT, false);

    EpdRect list = { 36, 404, 612, HOTSPOT_ROWS * 90 };
    sync_card(fb, list, 22);
    if (s_hotspot_scan_pending) {
        ui_draw_icon(fb, 342, 594, 54, UI_ICON_SEARCH, UI_GRAY_BLACK);
        ui_text_box(fb, (EpdRect){ 64, 658, 556, 44 }, 27, "正在搜索同步热点…", EPD_DRAW_ALIGN_CENTER, false);
        ui_text_box(fb, (EpdRect){ 64, 712, 556, 36 }, 20, "请确认对方设备已开启设备热点", EPD_DRAW_ALIGN_CENTER, false);
    } else if (s_hotspot_scan_error) {
        sync_circle_badge(fb, 342, 588, 34, false);
        ui_text_box(fb, (EpdRect){ 318, 564, 48, 48 }, 34, "!", EPD_DRAW_ALIGN_CENTER, false);
        ui_text_box(fb, (EpdRect){ 64, 652, 556, 44 }, 27, "无法搜索同步热点", EPD_DRAW_ALIGN_CENTER, false);
        ui_text_box(fb, (EpdRect){ 64, 706, 556, 36 }, 20, "请检查无线连接状态后点击重新搜索", EPD_DRAW_ALIGN_CENTER, false);
    } else if (!s_hotspot_count) {
        ui_draw_icon(fb, 342, 594, 54, UI_ICON_RADIO_TOWER, UI_GRAY_BLACK);
        ui_text_box(fb, (EpdRect){ 64, 658, 556, 44 }, 27, "暂未发现同步热点", EPD_DRAW_ALIGN_CENTER, false);
        ui_text_box(fb, (EpdRect){ 64, 712, 556, 36 }, 20, "请确认创建方已进入「等待加入」界面", EPD_DRAW_ALIGN_CENTER, false);
    } else {
        for (int row = 0; row < HOTSPOT_ROWS; ++row) {
            size_t idx = s_hotspot_page * HOTSPOT_ROWS + (size_t)row;
            if (idx >= s_hotspot_count) break;
            EpdRect r = hotspot_row_rect(row);
            if (row) sync_rule(fb, 64, r.y, 556);
            ui_draw_icon(fb, 76, r.y + 45, 30, UI_ICON_RADIO_TOWER, UI_GRAY_BLACK);
            ui_text_value_box(fb, (EpdRect){ 110, r.y + 10, 482, 40 }, 25,
                              s_hotspots[idx].ssid, EPD_DRAW_ALIGN_LEFT, false);
            char detail[64];
            snprintf(detail, sizeof(detail), ui_tr("%s · 点击直接连接"),
                     ui_tr(signal_label(s_hotspots[idx].rssi)));
            ui_text_box(fb, (EpdRect){ 110, r.y + 52, 482, 30 }, 18, detail, EPD_DRAW_ALIGN_LEFT, false);
            ui_draw_icon(fb, 616, r.y + 45, 24, UI_ICON_CHEVRON_RIGHT, 0x50);
        }
    }

    size_t pages = s_hotspot_count ? (s_hotspot_count + HOTSPOT_ROWS - 1) / HOTSPOT_ROWS : 1;
    sync_icon_button(fb, hotspot_prev_rect(), UI_ICON_CHEVRON_LEFT, !s_hotspot_scan_pending && s_hotspot_page > 0);
    sync_icon_button(fb, hotspot_next_rect(), UI_ICON_CHEVRON_RIGHT, !s_hotspot_scan_pending && s_hotspot_page + 1 < pages);
    char center_label[48];
    if (pages > 1)
        snprintf(center_label, sizeof(center_label), "%s · %u/%u", ui_tr("重新搜索"),
                 (unsigned)s_hotspot_page + 1, (unsigned)pages);
    else
        snprintf(center_label, sizeof(center_label), "%s",
                 s_hotspot_scan_pending ? ui_tr("正在搜索…") : ui_tr("重新搜索"));
    sync_button(fb, hotspot_rescan_rect(), center_label, !s_hotspot_count && !s_hotspot_scan_pending,
                !s_hotspot_scan_pending);
    ui_text_box(fb, (EpdRect){ 36, 1068, 612, 34 }, 18,
                "找不到热点时，可返回切换「已有 WiFi」模式", EPD_DRAW_ALIGN_CENTER, false);
}

/* ---- 3. 手动输入 IP（支持局部刷新） / Manual IP entry with partial refresh ---- */
static void draw_ip_display(uint8_t* fb) {
    EpdRect area = ip_refresh_area();
    ui_clear_rect_fast(fb, area);

    EpdRect field = ip_display_rect();
    sync_card(fb, field, 18);
    if (s_input[0]) {
        int px = ui_text_fit_px(ui_text_effective_px(38), field.width - 64, 56, s_input);
        int width = ui_text_fixed_width_px(px, s_input);
        int cy = field.y + field.height / 2;
        ui_text_fixed_vc(fb, field.x + field.width / 2, cy, px, s_input, EPD_DRAW_ALIGN_CENTER, false);
        int caret_x = field.x + (field.width + width) / 2 + 8;
        if (caret_x < field.x + field.width - 18)
            ui_fill_rect_fast((EpdRect){ caret_x, cy - 22, 3, 44 }, UI_GRAY_BLACK, fb);
    } else {
        EpdRect hint_box = { field.x + 24, field.y + 18, field.width - 48, 60 };
        ui_text_box(fb, hint_box, 22, "请输入创建方屏幕显示的 IP", EPD_DRAW_ALIGN_CENTER, false);
        sync_soften_ink(fb, hint_box);
    }

    if (s_notice) {
        ui_text_box(fb, (EpdRect){ 36, 336, 612, 48 }, 20, s_notice, EPD_DRAW_ALIGN_CENTER, false);
        return;
    }

    char prefix[16];
    bool has_prefix = local_subnet_prefix(prefix);
    char net_info[64];
    if (s_status.ip[0]) snprintf(net_info, sizeof(net_info), ui_tr("本机 IP：%s"), s_status.ip);
    else snprintf(net_info, sizeof(net_info), "%s", ui_tr("仅支持同一 WiFi 网段设备"));
    ui_text_box(fb, (EpdRect){ 40, 336, 380, 48 }, 18, net_info, EPD_DRAW_ALIGN_LEFT, false);

    if (s_input[0] || has_prefix) {
        EpdRect chip = ip_quick_rect();
        char chip_label[32];
        if (s_input[0]) snprintf(chip_label, sizeof(chip_label), "%s", ui_tr("清空输入"));
        else snprintf(chip_label, sizeof(chip_label), ui_tr("填入 %s"), prefix);
        sync_pill(fb, chip, chip_label, false);
    }
}

static const char* const s_digits[12] = { "1", "2", "3", "4", "5", "6", "7", "8", "9", ".", "0", "退格" };

static void draw_ip_input(uint8_t* fb) {
    sync_header(fb, "手动输入 IP");
    sync_steps(fb, 1, false);
    draw_ip_display(fb);

    for (int i = 0; i < 12; ++i) {
        EpdRect k = ip_key_rect(i);
        sync_card(fb, k, 18);
        if (i == 11) {
            ui_text_box(fb, (EpdRect){ k.x + 10, k.y + 16, k.width - 20, k.height - 32 },
                        25, "退格", EPD_DRAW_ALIGN_CENTER, false);
        } else {
            ui_text_box(fb, (EpdRect){ k.x + 10, k.y + 12, k.width - 20, k.height - 24 },
                        36, s_digits[i], EPD_DRAW_ALIGN_CENTER, false);
        }
    }
    sync_button(fb, ip_submit_rect(), "连接此设备", true, s_input[0] != 0);
    ui_text_box(fb, ip_back_list_rect(), 21, "返回设备列表", EPD_DRAW_ALIGN_CENTER, false);
}

/* ---- 4. 会话各阶段画面 / Active session phases ---- */
static void draw_wifi_wait(uint8_t* fb) {
    sync_steps(fb, 0, false);
    EpdRect card = { 36, 252, 612, 356 };
    sync_card(fb, card, 22);
    sync_circle_badge(fb, 342, 352, 46, false);
    ui_draw_icon(fb, 342, 352, 44, s_session_ap ? UI_ICON_RADIO_TOWER : UI_ICON_WIFI, UI_GRAY_BLACK);
    const char* title = s_session_ap ? (s_creating ? "正在开启同步热点…" : "正在连接同步热点…")
                                     : "正在连接 WiFi…";
    ui_text_box(fb, (EpdRect){ 64, 422, 556, 48 }, 30, title, EPD_DRAW_ALIGN_CENTER, false);
    const char* detail = (!s_creating && s_session_ap && s_target_ssid[0])
                             ? s_target_ssid
                             : s_session_ap ? "正在创建专用同步热点，请稍候"
                                            : "正在连接已保存的 WiFi 网络";
    ui_text_value_box(fb, (EpdRect){ 64, 480, 556, 40 }, 21, detail, EPD_DRAW_ALIGN_CENTER, false);
    ui_text_box(fb, (EpdRect){ 64, 534, 556, 36 }, 18, "通常只需数秒，请保持停留在此页", EPD_DRAW_ALIGN_CENTER, false);
    sync_button(fb, secondary_footer_rect(), "取消同步", false, true);
}

static void draw_host_wait(uint8_t* fb) {
    sync_steps(fb, 1, false);
    EpdRect card = { 36, 228, 612, 412 };
    sync_card(fb, card, 22);
    sync_pill(fb, (EpdRect){ 202, 254, 280, 38 },
              s_session_ap ? "创建方 · 设备热点" : "创建方 · 已有 WiFi", true);
    ui_draw_icon(fb, 342, 336, 48, UI_ICON_FOLDER_SYNC, UI_GRAY_BLACK);
    ui_text_box(fb, (EpdRect){ 64, 376, 556, 46 }, 28, "等待对方阅读器加入", EPD_DRAW_ALIGN_CENTER, false);
    sync_rule(fb, 64, 436, 556);

    ui_text_box(fb, (EpdRect){ 64, 452, 160, 48 }, 20, "本机名称", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_value_box(fb, (EpdRect){ 236, 452, 384, 48 }, 25,
                      s_status.name[0] ? s_status.name : s_local_name, EPD_DRAW_ALIGN_RIGHT, false);
    sync_rule(fb, 64, 510, 556);

    bool show_ssid = s_status.ssid[0] != 0;
    ui_text_box(fb, (EpdRect){ 64, 524, 160, 52 }, 20, show_ssid ? "同步热点" : "本机 IP", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_value_box(fb, (EpdRect){ 236, 524, 384, 52 }, 26,
                      show_ssid ? s_status.ssid : s_status.ip, EPD_DRAW_ALIGN_RIGHT, false);
    if (show_ssid && s_status.ip[0]) {
        char sub[64];
        snprintf(sub, sizeof(sub), ui_tr("热点已就绪 · 无需密码直连（%s）"), s_status.ip);
        ui_text_box(fb, (EpdRect){ 64, 588, 556, 34 }, 17, sub, EPD_DRAW_ALIGN_CENTER, false);
    } else {
        ui_text_box(fb, (EpdRect){ 64, 588, 556, 34 }, 17, "对方设备可自动发现本机，或输入上方 IP", EPD_DRAW_ALIGN_CENTER, false);
    }

    EpdRect guide = { 36, 666, 612, 220 };
    sync_subcard(fb, guide, 20);
    ui_text_box(fb, (EpdRect){ 64, 686, 556, 34 }, 19, "请在对方设备上操作", EPD_DRAW_ALIGN_LEFT, false);
    draw_step_number(fb, 80, 756, "1");
    ui_text_box(fb, (EpdRect){ 112, 734, 512, 44 }, 18,
                s_session_ap ? "打开「阅读同步」，切至「设备热点」并点「加入同步」"
                             : "连同一 WiFi，打开「阅读同步 → 加入同步」",
                EPD_DRAW_ALIGN_LEFT, false);
    draw_step_number(fb, 80, 828, "2");
    ui_text_box(fb, (EpdRect){ 112, 806, 512, 44 }, 18,
                s_session_ap ? "在列表中点选上方同步热点，自动发起连接"
                             : "点选列表中的本机名称，或手动输入上方 IP",
                EPD_DRAW_ALIGN_LEFT, false);

    sync_button(fb, secondary_footer_rect(), "取消等待", false, true);
}

static void draw_discover(uint8_t* fb) {
    sync_steps(fb, 1, false);
    EpdRect net = { 36, 224, 612, 88 };
    sync_subcard(fb, net, 18);
    ui_draw_icon(fb, 74, 268, 30, UI_ICON_WIFI, UI_GRAY_BLACK);
    ui_text_box(fb, (EpdRect){ 108, 236, 514, 34 }, 21, "正在搜索同一 WiFi 下的创建方", EPD_DRAW_ALIGN_LEFT, false);
    char meta[80];
    snprintf(meta, sizeof(meta), ui_tr("本机 IP：%s · 已发现 %u 台"), s_status.ip, s_status.peers_n);
    ui_text_box(fb, (EpdRect){ 108, 272, 514, 30 }, 17, meta, EPD_DRAW_ALIGN_LEFT, false);

    EpdRect list = { 36, 334, 612, DISCOVER_ROWS * 104 };
    sync_card(fb, list, 22);
    if (!s_status.peers_n) {
        ui_draw_icon(fb, 342, 496, 54, UI_ICON_SEARCH, UI_GRAY_BLACK);
        ui_text_box(fb, (EpdRect){ 64, 560, 556, 44 }, 26, "正在查找同一 WiFi 上的设备", EPD_DRAW_ALIGN_CENTER, false);
        ui_text_box(fb, (EpdRect){ 64, 616, 556, 36 }, 19, "请确认对方设备已处于「等待加入」界面", EPD_DRAW_ALIGN_CENTER, false);
        ui_text_box(fb, (EpdRect){ 64, 660, 556, 34 }, 17, "若局域网无法自动发现，可点击下方手动输入 IP", EPD_DRAW_ALIGN_CENTER, false);
    } else {
        unsigned pages = (s_status.peers_n + DISCOVER_ROWS - 1) / DISCOVER_ROWS;
        if (s_discover_page >= pages) s_discover_page = pages - 1;
        for (unsigned row = 0; row < DISCOVER_ROWS; ++row) {
            unsigned idx = s_discover_page * DISCOVER_ROWS + row;
            if (idx >= s_status.peers_n) break;
            EpdRect r = discover_row_rect((int)row);
            if (row) sync_rule(fb, 64, r.y, 556);
            ui_draw_icon(fb, 78, r.y + 52, 36, UI_ICON_FOLDER_SYNC, UI_GRAY_BLACK);
            ui_text_value_box(fb, (EpdRect){ 116, r.y + 14, 472, 42 }, 25,
                              s_status.peers[idx].name, EPD_DRAW_ALIGN_LEFT, false);
            ui_text_box(fb, (EpdRect){ 116, r.y + 58, 472, 32 }, 19,
                        s_status.peers[idx].ip, EPD_DRAW_ALIGN_LEFT, false);
            ui_draw_icon(fb, 616, r.y + 52, 24, UI_ICON_CHEVRON_RIGHT, 0x50);
        }
        if (pages > 1) {
            char pg[24];
            snprintf(pg, sizeof(pg), "%u / %u", s_discover_page + 1, pages);
            ui_text_box(fb, (EpdRect){ 228, 876, 228, 60 }, 20, pg, EPD_DRAW_ALIGN_CENTER, false);
            if (s_discover_page > 0) sync_button(fb, discover_pager_rect(false), "上一页", false, true);
            if (s_discover_page + 1 < pages) sync_button(fb, discover_pager_rect(true), "下一页", false, true);
        }
    }

    sync_button(fb, discover_manual_rect(), "手动输入创建方 IP", false, true);
    ui_text_box(fb, discover_cancel_rect(), 21, "取消同步", EPD_DRAW_ALIGN_CENTER, false);
}

static void draw_pair(uint8_t* fb) {
    sync_steps(fb, 1, false);
    EpdRect card = { 36, 246, 612, 412 };
    sync_card(fb, card, 22);

    // 双机互连小卡。/ Dual-device connection diagram.
    EpdRect left_box = { 62, 286, 224, 96 };
    EpdRect right_box = { 398, 286, 224, 96 };
    sync_subcard(fb, left_box, 16);
    sync_subcard(fb, right_box, 16);
    ui_text_box(fb, (EpdRect){ left_box.x + 12, left_box.y + 12, left_box.width - 24, 28 }, 16,
                "本机", EPD_DRAW_ALIGN_CENTER, false);
    ui_text_value_box(fb, (EpdRect){ left_box.x + 12, left_box.y + 44, left_box.width - 24, 38 }, 22,
                      s_status.name[0] ? s_status.name : s_local_name, EPD_DRAW_ALIGN_CENTER, false);
    ui_text_box(fb, (EpdRect){ right_box.x + 12, right_box.y + 12, right_box.width - 24, 28 }, 16,
                s_creating ? "加入方" : "创建方", EPD_DRAW_ALIGN_CENTER, false);
    ui_text_value_box(fb, (EpdRect){ right_box.x + 12, right_box.y + 44, right_box.width - 24, 38 }, 22,
                      s_status.remote.name[0] ? s_status.remote.name : "连接中…",
                      EPD_DRAW_ALIGN_CENTER, false);
    ui_draw_icon(fb, 342, 334, 42, UI_ICON_FOLDER_SYNC, UI_GRAY_BLACK);

    sync_rule(fb, 64, 412, 556);
    bool waiting_consent = !s_creating && s_status.remote.name[0] != 0;
    ui_text_box(fb, (EpdRect){ 64, 438, 556, 48 }, 29,
                s_creating ? "正在建立安全连接…"
                           : waiting_consent ? "请在创建方确认同步" : "正在连接创建方…",
                EPD_DRAW_ALIGN_CENTER, false);
    if (waiting_consent) {
        char msg[120];
        snprintf(msg, sizeof(msg), ui_tr("已连上「%s」，等待对方点击确认"), s_status.remote.name);
        ui_text_value_box(fb, (EpdRect){ 64, 500, 556, 40 }, 20, msg, EPD_DRAW_ALIGN_CENTER, false);
    } else {
        ui_text_box(fb, (EpdRect){ 64, 500, 556, 40 }, 20,
                    "正在建立本地加密通道并核对版本", EPD_DRAW_ALIGN_CENTER, false);
    }

    int lock_px = ui_text_fit_px(ui_text_effective_px(18), 500, 34, "本地端到端加密 · 不经过云端");
    int lock_w = ui_text_fixed_width_px(lock_px, "本地端到端加密 · 不经过云端");
    int lock_left = (UI_LOCK_WIDTH - (22 + 8 + lock_w)) / 2;
    ui_draw_icon(fb, lock_left + 11, 594, 22, UI_ICON_LOCK, 0x50);
    ui_text_fixed_vc(fb, lock_left + 30, 594, lock_px, "本地端到端加密 · 不经过云端",
                     EPD_DRAW_ALIGN_LEFT, false);

    sync_button(fb, secondary_footer_rect(), "取消同步", false, true);
}

static void draw_confirm(uint8_t* fb) {
    sync_steps(fb, 1, false);
    EpdRect card = { 36, 228, 612, 482 };
    sync_card(fb, card, 22);
    sync_pill(fb, (EpdRect){ 222, 256, 240, 38 }, "收到同步请求", true);
    ui_draw_icon(fb, 342, 342, 52, UI_ICON_FOLDER_SYNC, UI_GRAY_BLACK);
    ui_text_value_box(fb, (EpdRect){ 64, 386, 556, 52 }, 32,
                      s_status.remote.name, EPD_DRAW_ALIGN_CENTER, false);
    ui_text_box(fb, (EpdRect){ 64, 444, 556, 36 }, 21,
                s_status.remote.ip, EPD_DRAW_ALIGN_CENTER, false);
    sync_rule(fb, 64, 500, 556);
    ui_text_box(fb, (EpdRect){ 68, 522, 548, 38 }, 19,
                "•  仅双向同步两台设备共有书籍的较远进度", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){ 68, 568, 548, 38 }, 19,
                "•  不传送书籍文件，不改动书签与设置", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){ 64, 634, 556, 36 }, 18,
                "只确认你认识的设备", EPD_DRAW_ALIGN_CENTER, false);

    sync_button(fb, primary_footer_rect(), "确认并双向同步", true, true);
    sync_button(fb, secondary_footer_rect(), "不同意并取消", false, true);
}

static bool progress_equal(const rs_progress_t* a, const rs_progress_t* b) {
    return a->stage == b->stage && a->scanned == b->scanned &&
           a->hash_done == b->hash_done && a->hash_total == b->hash_total &&
           a->sync_done == b->sync_done && a->sync_total == b->sync_total &&
           a->updated == b->updated && strcmp(a->current_book, b->current_book) == 0;
}

static void draw_sync_progress(uint8_t* fb) {
    EpdRect area = sync_progress_area();
    ui_clear_rect_fast(fb, area);

    const rs_progress_t* p = &s_status.progress;
    const char* stage_label = "正在准备同步…";
    bool has_pct = false;
    unsigned done = 0, total = 0, pct = 0;
    char count_left[96] = "";
    char count_right[48] = "";
    char book_line[160] = "";

    switch (p->stage) {
        case RS_STAGE_SCAN:
            stage_label = "步骤 1/3 · 扫描本机书库";
            snprintf(count_left, sizeof(count_left), ui_tr("已扫描 %u 本书籍"), p->scanned);
            if (p->current_book[0])
                snprintf(book_line, sizeof(book_line), ui_tr("当前：%s"), p->current_book);
            else
                snprintf(book_line, sizeof(book_line), "%s", ui_tr("正在扫描书库目录…"));
            break;
        case RS_STAGE_HASH:
            stage_label = "步骤 2/3 · 校验共有书籍";
            total = p->hash_total;
            done = p->hash_done > total ? total : p->hash_done;
            has_pct = total > 0;
            pct = total ? (unsigned)((uint64_t)done * 100u / total) : 0u;
            snprintf(count_left, sizeof(count_left), ui_tr("已校验 %u / %u 本"), done, total);
            if (p->current_book[0])
                snprintf(book_line, sizeof(book_line), ui_tr("正在校验：%s"), p->current_book);
            else
                snprintf(book_line, sizeof(book_line), "%s", ui_tr("正在读取候选书籍…"));
            break;
        case RS_STAGE_MATCH:
            stage_label = "步骤 2/3 · 等待对方校验";
            total = p->hash_total;
            done = total;
            has_pct = total > 0;
            pct = has_pct ? 100u : 0u;
            if (total)
                snprintf(count_left, sizeof(count_left), ui_tr("本机已校验 %u 本"), total);
            else
                snprintf(count_left, sizeof(count_left), "%s", ui_tr("正在比对共有书籍…"));
            snprintf(book_line, sizeof(book_line), "%s", ui_tr("等待对方完成书籍校验…"));
            break;
        case RS_STAGE_SYNC:
            stage_label = "步骤 3/3 · 同步阅读进度";
            total = p->sync_total;
            done = p->sync_done > total ? total : p->sync_done;
            has_pct = total > 0;
            pct = total ? (unsigned)((uint64_t)done * 100u / total) : 0u;
            snprintf(count_left, sizeof(count_left), ui_tr("已同步 %u / %u 本"), done, total);
            snprintf(count_right, sizeof(count_right), ui_tr("更新 %u 本"), p->updated);
            if (p->current_book[0])
                snprintf(book_line, sizeof(book_line), ui_tr("正在同步：%s"), p->current_book);
            else
                snprintf(book_line, sizeof(book_line), "%s", ui_tr("正在交换阅读位置…"));
            break;
        case RS_STAGE_FINISH:
            stage_label = "正在完成同步";
            has_pct = true;
            done = 1;
            total = 1;
            pct = 100u;
            if (p->sync_total) {
                unsigned fin = p->sync_done > p->sync_total ? p->sync_total : p->sync_done;
                snprintf(count_left, sizeof(count_left), ui_tr("已同步 %u / %u 本"), fin, p->sync_total);
                snprintf(count_right, sizeof(count_right), ui_tr("更新 %u 本"), p->updated);
            } else {
                snprintf(count_left, sizeof(count_left), "%s", ui_tr("暂未发现含进度的共有书籍"));
            }
            snprintf(book_line, sizeof(book_line), "%s", ui_tr("正在确认双端保存完成…"));
            break;
        default:
            snprintf(count_left, sizeof(count_left), "%s", ui_tr("正在等待双方就绪…"));
            snprintf(book_line, sizeof(book_line), "%s", ui_tr("正在启动同步任务…"));
            break;
    }

    // 阶段名称与右侧百分比。/ Stage label and right-aligned percentage.
    ui_text_box(fb, (EpdRect){ 64, 516, has_pct ? 428 : 556, 44 }, 21,
                stage_label, EPD_DRAW_ALIGN_LEFT, false);
    if (has_pct) {
        char pct_label[16];
        snprintf(pct_label, sizeof(pct_label), "%u%%", pct);
        ui_text_box(fb, (EpdRect){ 498, 514, 122, 46 }, 27,
                    pct_label, EPD_DRAW_ALIGN_RIGHT, false);
    }

    // 黑白高对比进度条，避免 DU 局刷产生中灰漂移。
    // High-contrast binary progress bar to avoid mid-gray drift under partial DU refresh.
    ui_fill_rect_fast((EpdRect){ 64, 574, 556, 16 }, UI_GRAY_BLACK, fb);
    ui_fill_rect_fast((EpdRect){ 66, 576, 552, 12 }, UI_GRAY_WHITE, fb);
    if (has_pct && total) {
        int fill_w = (int)((uint64_t)done * 552u / total);
        if (fill_w > 552) fill_w = 552;
        if (fill_w > 0) ui_fill_rect_fast((EpdRect){ 66, 576, fill_w, 12 }, UI_GRAY_BLACK, fb);
    }

    // 书籍总数与当前更新数。/ Book count summary and local update count.
    if (count_right[0]) {
        ui_text_box(fb, (EpdRect){ 64, 604, 370, 40 }, 19, count_left, EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){ 440, 604, 180, 40 }, 19, count_right, EPD_DRAW_ALIGN_RIGHT, false);
    } else {
        ui_text_box(fb, (EpdRect){ 64, 604, 556, 40 }, 19, count_left, EPD_DRAW_ALIGN_LEFT, false);
    }

    // 当前处理书名框（自动按 UTF-8 边界省略过长书名）。
    // Current book box (ellipsizes long titles cleanly at UTF-8 boundaries).
    sync_subcard(fb, (EpdRect){ 64, 658, 556, 66 }, 14);
    ui_text_value_box(fb, (EpdRect){ 80, 670, 524, 42 }, 20, book_line, EPD_DRAW_ALIGN_LEFT, false);
}

static void draw_syncing(uint8_t* fb) {
    sync_steps(fb, 2, false);
    EpdRect card = { 36, 228, 612, 574 };
    sync_card(fb, card, 22);
    sync_circle_badge(fb, 342, 316, 46, false);
    ui_draw_icon(fb, 342, 316, 48, UI_ICON_FOLDER_SYNC, UI_GRAY_BLACK);
    ui_text_box(fb, (EpdRect){ 64, 382, 556, 48 }, 30, "正在比对并同步", EPD_DRAW_ALIGN_CENTER, false);
    char pair_line[160];
    snprintf(pair_line, sizeof(pair_line), "%s  ·  %s",
             s_status.name[0] ? s_status.name : s_local_name,
             s_status.remote.name[0] ? s_status.remote.name : s_status.remote.ip);
    ui_text_value_box(fb, (EpdRect){ 64, 438, 556, 38 }, 20, pair_line, EPD_DRAW_ALIGN_CENTER, false);
    sync_rule(fb, 64, 492, 556);

    draw_sync_progress(fb);

    sync_rule(fb, 64, 744, 556);
    ui_text_box(fb, (EpdRect){ 64, 756, 556, 36 }, 17,
                "同步期间请勿离开或锁屏", EPD_DRAW_ALIGN_CENTER, false);

    sync_button(fb, secondary_footer_rect(), "取消同步", false, true);
}

static int failed_step_index(void) {
    if (s_status.failed_at == RS_WIFI) return 0;
    if (s_status.failed_at == RS_SCAN) return 2;
    return 1;
}

static void draw_result(uint8_t* fb) {
    bool ok = s_status.phase == RS_DONE;
    sync_steps(fb, ok ? 2 : failed_step_index(), ok);

    // 顶部结果徽章、主标题与病因/结论说明。/ Result hero badge, headline and detail.
    sync_circle_badge(fb, 342, 294, 44, ok);
    if (ok) {
        ui_draw_icon(fb, 342, 294, 46, UI_ICON_CHECK, UI_GRAY_WHITE);
    } else {
        ui_text_box(fb, (EpdRect){ 310, 260, 64, 68 }, 44, "!", EPD_DRAW_ALIGN_CENTER, false);
    }
    const char* title = ok ? "同步完成"
        : s_status.counts.incompatible     ? "两端同步版本不兼容"
        : s_status.failed_at == RS_WIFI    ? "WiFi 未就绪或无线被占用"
        : s_status.failed_at == RS_PAIR    ? "未建立同步连接"
        : s_status.failed_at == RS_CONFIRM ? "未收到同步确认"
        : (s_status.failed_at == RS_WAIT || s_status.failed_at == RS_DISCOVER) ? "未连接到对方设备"
                                                                               : "同步已中断";
    const char* detail = ok
        ? (!s_status.counts.total   ? "两台设备暂未发现含进度的共有书籍"
           : !s_status.counts.updated ? "共有书籍的阅读进度均已是最新"
                                      : "共有书籍已采用较远的阅读位置")
        : s_status.counts.incompatible     ? "请将两台设备升级到兼容版本后重试"
        : s_status.failed_at == RS_WIFI    ? "请检查 WiFi 设置或结束其他无线占用"
        : s_status.failed_at == RS_PAIR    ? "请检查网络连接及两端固件版本后重试"
        : s_status.failed_at == RS_CONFIRM ? "对方未确认或已取消，可重新发起"
        : (s_status.failed_at == RS_WAIT || s_status.failed_at == RS_DISCOVER)
            ? "请确认两台设备在同一网络并重试"
            : "已更新的本地进度会保留，可重新同步";

    ui_text_box(fb, (EpdRect){ 44, 356, 596, 48 }, 31, title, EPD_DRAW_ALIGN_CENTER, false);
    ui_text_box(fb, (EpdRect){ 44, 412, 596, 40 }, 19, detail, EPD_DRAW_ALIGN_CENTER, false);

    // 完成或进入交换阶段后显示三列统计卡；连接前失败改为显示针对性排查建议。
    // Show the three-column summary card once sync starts; pre-sync failures show actionable checks.
    bool show_stats = ok || s_status.failed_at == RS_SCAN ||
                      s_status.counts.total || s_status.counts.updated || s_status.counts.skipped;
    EpdRect card = { 36, 480, 612, 266 };
    sync_card(fb, card, 22);
    ui_text_box(fb, (EpdRect){ 64, 496, 220, 36 }, 19,
                show_stats ? "同步统计" : "排查建议", EPD_DRAW_ALIGN_LEFT, false);
    if (s_status.remote.name[0]) {
        ui_text_value_box(fb, (EpdRect){ 296, 496, 324, 36 }, 19,
                          s_status.remote.name, EPD_DRAW_ALIGN_RIGHT, false);
    }
    sync_rule(fb, 60, 540, 564);

    if (show_stats) {
        char values[3][24];
        snprintf(values[0], sizeof(values[0]), "%u/%u", s_status.counts.completed, s_status.counts.total);
        snprintf(values[1], sizeof(values[1]), "%u", s_status.counts.updated);
        snprintf(values[2], sizeof(values[2]), "%u", s_status.counts.skipped);
        static const char* const labels[3] = { "共同书籍", "本机更新", "未匹配跳过" };
        for (int i = 0; i < 3; ++i) {
            int col_x = 56 + i * 190;
            if (i) ui_fill_rect_fast((EpdRect){ col_x, 566, 1, 96 }, 0xc0, fb);
            ui_text_box(fb, (EpdRect){ col_x + 6, 562, 178, 56 }, 36, values[i], EPD_DRAW_ALIGN_CENTER, false);
            ui_text_box(fb, (EpdRect){ col_x + 6, 624, 178, 36 }, 18, labels[i], EPD_DRAW_ALIGN_CENTER, false);
        }
        sync_rule(fb, 60, 682, 564);
        ui_text_box(fb, (EpdRect){ 56, 696, 572, 34 }, 17,
                    "书签、书架排序与设备设置保持不变", EPD_DRAW_ALIGN_CENTER, false);
    } else {
        const char* tip1 = s_status.counts.incompatible     ? "在系统设置中查看两台设备的固件版本"
                         : s_status.failed_at == RS_WIFI    ? "确认 WiFi 已配置，且未同时开启传输或更新"
                         : s_status.failed_at == RS_CONFIRM ? "确认对方设备屏幕处于「收到同步请求」页面"
                                                            : "确认两台设备连同一 WiFi，或改用「设备热点」";
        const char* tip2 = s_status.counts.incompatible     ? "将两台设备升级到兼容版本后重新同步"
                         : s_status.failed_at == RS_WIFI    ? "也可返回切换「设备热点」模式直连同步"
                         : s_status.failed_at == RS_CONFIRM ? "需由创建方点击「确认并双向同步」后才会开始"
                                                            : "若自动搜索失败，可在加入方手动输入创建方 IP";
        draw_step_number(fb, 80, 582, "1");
        ui_text_box(fb, (EpdRect){ 112, 560, 512, 44 }, 18, tip1, EPD_DRAW_ALIGN_LEFT, false);
        draw_step_number(fb, 80, 642, "2");
        ui_text_box(fb, (EpdRect){ 112, 620, 512, 44 }, 18, tip2, EPD_DRAW_ALIGN_LEFT, false);
        sync_rule(fb, 60, 682, 564);
        ui_text_box(fb, (EpdRect){ 56, 696, 572, 34 }, 17,
                    "当前本机书籍与阅读进度未受影响", EPD_DRAW_ALIGN_CENTER, false);
    }

    if (ok) {
        sync_button(fb, primary_footer_rect(), "完成并返回", true, true);
        sync_button(fb, secondary_footer_rect(), "继续同步", false, true);
    } else {
        sync_button(fb, primary_footer_rect(), "返回同步首页", true, true);
        sync_button(fb, secondary_footer_rect(), "返回文件管理", false, true);
    }
}

void reading_sync_ui_draw(uint8_t* fb) {
    if (s_page == PAGE_MENU) { draw_menu(fb); return; }
    if (s_page == PAGE_HOTSPOTS) { draw_hotspots(fb); return; }
    if (s_page == PAGE_IP_INPUT) { draw_ip_input(fb); return; }
    sync_header(fb, "阅读同步");
    switch (s_status.phase) {
        case RS_WIFI: draw_wifi_wait(fb); break;
        case RS_WAIT: draw_host_wait(fb); break;
        case RS_DISCOVER: draw_discover(fb); break;
        case RS_PAIR: draw_pair(fb); break;
        case RS_CONFIRM: draw_confirm(fb); break;
        case RS_SCAN: draw_syncing(fb); break;
        case RS_DONE:
        case RS_FAILED: draw_result(fb); break;
        default: break;
    }
}

/* ---- 轮询、推屏与会话启动 / Polling, presentation and start ---- */
app_redraw_t reading_sync_ui_tick(int64_t now_ms) {
    s_last_tick_ms = now_ms;
    // 热点扫描放在提示页呈现后的 tick 执行，避免点击后屏幕卡顿无反馈。
    // Run the synchronous hotspot scan on the tick after showing the scanning screen.
    if (s_page == PAGE_HOTSPOTS && s_hotspot_scan_pending) {
        s_hotspot_scan_pending = false;
        s_hotspot_scan_error = false;
        s_hotspot_count = 0;
        s_hotspot_page = 0;
        ttf_font_cache_clear();
        wifi_transfer_network_t net[WIFI_TRANSFER_SCAN_MAX];
        size_t n = 0;
        if (network_service_scan_sync_hotspots(net, &n) != ESP_OK) {
            s_hotspot_scan_error = true;
        } else {
            for (size_t j = 0; j < n && s_hotspot_count < WIFI_TRANSFER_SCAN_MAX; ++j) {
                if (!wifi_transfer_is_sync_ssid(net[j].ssid)) continue;
                snprintf(s_hotspots[s_hotspot_count].ssid, sizeof(s_hotspots[0].ssid), "%.32s", net[j].ssid);
                s_hotspots[s_hotspot_count].rssi = net[j].rssi;
                ++s_hotspot_count;
            }
        }
        return APP_REDRAW_PAGE;
    }
    if (!s_active) return APP_REDRAW_NONE;
    rs_status_t next;
    read_sync_status(&next);
    // 同步中阶段按节流间隔局部刷新进度子区，不触发逐本整页重绘。
    // During active sync, throttle progress changes to partial-area DU updates instead of full-page redraws.
    if (s_status.phase == RS_SCAN && next.phase == RS_SCAN) {
        if (s_scan_present_pending || progress_equal(&next.progress, &s_drawn_progress))
            return APP_REDRAW_NONE;
        const bool stage_changed = next.progress.stage != s_drawn_progress.stage;
        const int64_t min_gap = stage_changed ? SYNC_STAGE_PAINT_MS : SYNC_PROGRESS_PAINT_MS;
        if (now_ms - s_last_progress_paint_ms < min_gap)
            return APP_REDRAW_NONE;
        s_status = next;
        s_sync_progress_pending = true;
        return APP_REDRAW_AREA;
    }
    bool discover_changed = next.phase == RS_DISCOVER &&
        (s_status.peers_n != next.peers_n ||
         memcmp(s_status.peers, next.peers, next.peers_n * sizeof(next.peers[0])) != 0);
    bool pair_changed = next.phase == RS_PAIR &&
        (strcmp(s_status.remote.ip, next.remote.ip) != 0 ||
         strcmp(s_status.remote.name, next.remote.name) != 0);
    if (s_status.phase == next.phase && !discover_changed && !pair_changed)
        return APP_REDRAW_NONE;
    s_status = next;
    s_scan_present_pending = (s_status.phase == RS_SCAN);
    s_sync_progress_pending = false;
    if (s_status.phase == RS_SCAN) {
        s_drawn_progress = s_status.progress;
        s_last_progress_paint_ms = now_ms;
    }
    if (s_status.phase == RS_FAILED || s_status.phase == RS_DONE || s_status.phase == RS_PAIR) {
        s_page = PAGE_SESSION;
        s_ip_area_pending = false;
    }
    return APP_REDRAW_PAGE;
}

bool reading_sync_ui_present(app_ctx_t* ctx, app_redraw_t redraw) {
    if (redraw == APP_REDRAW_PAGE && s_scan_present_pending) {
        reading_sync_ui_draw(ctx->fb);
        guard_draw_result(ctx->hl, update_display_fast_page(ctx->hl));
        s_scan_present_pending = false;
        s_drawn_progress = s_status.progress;
        s_last_progress_paint_ms = s_last_tick_ms;
        read_sync_scan_presented();
        return true;
    }
    if (redraw == APP_REDRAW_AREA && s_sync_progress_pending &&
        s_page == PAGE_SESSION && s_status.phase == RS_SCAN) {
        s_sync_progress_pending = false;
        // 局部 DU 推屏前先让工作线程停在安全检查点，避免并发 I/O 触发欠载。
        // Park the worker at a safe checkpoint before partial DU refresh to avoid concurrent-I/O underruns.
        if (read_sync_pause_for_refresh(SYNC_PAUSE_TIMEOUT_MS)) {
            rs_status_t fresh;
            read_sync_status(&fresh);
            if (fresh.phase == RS_SCAN) s_status = fresh;
            draw_sync_progress(ctx->fb);
            guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, DISPLAY_REFRESH_FEEDBACK,
                                                            sync_progress_area(), DISPLAY_REFRESH_DEFAULT));
            read_sync_resume_after_refresh();
            s_drawn_progress = s_status.progress;
        }
        s_last_progress_paint_ms = s_last_tick_ms;
        return true;
    }
    if (redraw == APP_REDRAW_AREA && s_ip_area_pending && s_page == PAGE_IP_INPUT) {
        draw_ip_display(ctx->fb);
        guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, DISPLAY_REFRESH_FEEDBACK,
                                                        ip_refresh_area(), DISPLAY_REFRESH_DEFAULT));
        s_ip_area_pending = false;
        return true;
    }
    return false;
}

static void start_session(bool host, bool ap, const char* peer_ssid) {
    s_notice = NULL;
    if (usb_storage_active() || !storage_jobs_quiesce(1000) || !app_book_flush_for_sync()) {
        s_notice = "存储忙或进度未保存，请重试";
        s_page = PAGE_MENU;
        return;
    }
    s_active = read_sync_start(host, ap, peer_ssid);
    if (!s_active) {
        s_notice = "无法启动同步";
        s_page = PAGE_MENU;
        return;
    }
    s_creating = host;
    s_session_ap = ap;
    s_discover_page = 0;
    s_scan_present_pending = false;
    s_sync_progress_pending = false;
    s_ip_area_pending = false;
    s_drawn_progress = (rs_progress_t){ 0 };
    s_last_progress_paint_ms = 0;
    snprintf(s_target_ssid, sizeof(s_target_ssid), "%.32s", peer_ssid ? peer_ssid : "");
    s_page = PAGE_SESSION;
    read_sync_status(&s_status);
}

static void begin_hotspot_scan(void) {
    s_page = PAGE_HOTSPOTS;
    s_hotspot_scan_pending = true;
    s_hotspot_scan_error = false;
    s_hotspot_count = 0;
    s_hotspot_page = 0;
    s_notice = NULL;
}

/* ---- 触控、手势与返回路由 / Touch, gesture and back routing ---- */
app_back_result_t reading_sync_ui_back(app_ctx_t* ctx, bool from_edge) {
    if (s_page == PAGE_MENU) {
        ctx->request_return = true;
        return (app_back_result_t){ APP_REDRAW_NONE, true };
    }
    if (s_page == PAGE_IP_INPUT) {
        s_page = PAGE_SESSION;
        s_input[0] = 0;
        s_notice = NULL;
        s_ip_area_pending = false;
        return (app_back_result_t){ APP_REDRAW_PAGE, true };
    }
    if (s_page == PAGE_HOTSPOTS) {
        if (from_edge && s_hotspot_scan_pending)
            return (app_back_result_t){ APP_REDRAW_NONE, false };
        s_hotspot_scan_pending = false;
        s_hotspot_scan_error = false;
        s_page = PAGE_MENU;
        s_notice = NULL;
        return (app_back_result_t){ APP_REDRAW_PAGE, true };
    }
    if (from_edge && s_status.phase == RS_SCAN)
        return (app_back_result_t){ APP_REDRAW_NONE, false };
    reading_sync_ui_stop();
    return (app_back_result_t){ APP_REDRAW_PAGE, true };
}

app_horizontal_zone_t reading_sync_ui_zone(int x, int y) {
    (void)x;
    if (y < 146) return APP_HORIZONTAL_BLOCK;
    if (s_page == PAGE_MENU) return APP_HORIZONTAL_TABS;
    return APP_HORIZONTAL_BLOCK;
}

app_redraw_t reading_sync_ui_step_tab(int delta) {
    if (s_page != PAGE_MENU) return APP_REDRAW_NONE;
    bool next = delta > 0;
    if (next == s_hotspot_mode) return APP_REDRAW_NONE;
    s_hotspot_mode = next;
    s_notice = NULL;
    return APP_REDRAW_PAGE;
}

static app_redraw_t ip_input_updated(bool had_input) {
    bool has_input = s_input[0] != 0;
    if (had_input != has_input) {
        s_ip_area_pending = false;
        return APP_REDRAW_PAGE;
    }
    s_ip_area_pending = true;
    return APP_REDRAW_AREA;
}

app_redraw_t reading_sync_ui_tap(app_ctx_t* ctx, const ui_gesture_event_t* ev) {
    if (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R) {
        if (s_page == PAGE_MENU)
            return reading_sync_ui_step_tab(ev->type == UI_GESTURE_SWIPE_L ? 1 : -1);
        if (s_page == PAGE_HOTSPOTS && !s_hotspot_scan_pending && s_hotspot_count > HOTSPOT_ROWS) {
            size_t pages = (s_hotspot_count + HOTSPOT_ROWS - 1) / HOTSPOT_ROWS;
            if (ev->type == UI_GESTURE_SWIPE_L && s_hotspot_page + 1 < pages) {
                ++s_hotspot_page;
                return APP_REDRAW_PAGE;
            }
            if (ev->type == UI_GESTURE_SWIPE_R && s_hotspot_page > 0) {
                --s_hotspot_page;
                return APP_REDRAW_PAGE;
            }
        }
        if (s_page == PAGE_SESSION && s_status.phase == RS_DISCOVER && s_status.peers_n > DISCOVER_ROWS) {
            unsigned pages = (s_status.peers_n + DISCOVER_ROWS - 1) / DISCOVER_ROWS;
            if (ev->type == UI_GESTURE_SWIPE_L && s_discover_page + 1 < pages) {
                ++s_discover_page;
                return APP_REDRAW_PAGE;
            }
            if (ev->type == UI_GESTURE_SWIPE_R && s_discover_page > 0) {
                --s_discover_page;
                return APP_REDRAW_PAGE;
            }
        }
        return APP_REDRAW_NONE;
    }
    if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
    if (hit(ev, back_hit_rect())) return reading_sync_ui_back(ctx, false).redraw;

    if (s_page == PAGE_MENU) {
        if (hit(ev, mode_tab_rect(0))) return reading_sync_ui_step_tab(-1);
        if (hit(ev, mode_tab_rect(1))) return reading_sync_ui_step_tab(1);
        if (hit(ev, role_card_rect(0))) {
            start_session(true, s_hotspot_mode, NULL);
            return APP_REDRAW_PAGE;
        }
        if (hit(ev, role_card_rect(1))) {
            if (s_hotspot_mode) begin_hotspot_scan();
            else start_session(false, false, NULL);
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }

    if (s_page == PAGE_HOTSPOTS) {
        if (s_hotspot_scan_pending) return APP_REDRAW_NONE;
        size_t pages = s_hotspot_count ? (s_hotspot_count + HOTSPOT_ROWS - 1) / HOTSPOT_ROWS : 1;
        if (s_hotspot_page > 0 && hit(ev, hotspot_prev_rect())) {
            --s_hotspot_page;
            return APP_REDRAW_PAGE;
        }
        if (s_hotspot_page + 1 < pages && hit(ev, hotspot_next_rect())) {
            ++s_hotspot_page;
            return APP_REDRAW_PAGE;
        }
        if (hit(ev, hotspot_rescan_rect())) {
            begin_hotspot_scan();
            return APP_REDRAW_PAGE;
        }
        for (int row = 0; row < HOTSPOT_ROWS; ++row) {
            size_t idx = s_hotspot_page * HOTSPOT_ROWS + (size_t)row;
            if (idx >= s_hotspot_count) break;
            if (hit(ev, hotspot_row_rect(row))) {
                start_session(false, true, s_hotspots[idx].ssid);
                return APP_REDRAW_PAGE;
            }
        }
        return APP_REDRAW_NONE;
    }

    if (s_page == PAGE_IP_INPUT) {
        if (hit(ev, ip_back_list_rect())) return reading_sync_ui_back(ctx, false).redraw;
        if (!s_notice && hit(ev, ip_quick_rect())) {
            bool had_input = s_input[0] != 0;
            if (had_input) {
                s_input[0] = 0;
                return ip_input_updated(had_input);
            }
            char prefix[16];
            if (local_subnet_prefix(prefix)) {
                snprintf(s_input, sizeof(s_input), "%s", prefix);
                return ip_input_updated(had_input);
            }
            return APP_REDRAW_NONE;
        }
        size_t len = strlen(s_input);
        for (int i = 0; i < 12; ++i) {
            if (!hit(ev, ip_key_rect(i))) continue;
            bool had_input = len > 0;
            bool changed = false;
            if (i == 11) {
                if (len) { s_input[len - 1] = 0; changed = true; }
            } else if (len < sizeof(s_input) - 1) {
                s_input[len] = s_digits[i][0];
                s_input[len + 1] = 0;
                changed = true;
            }
            if (s_notice) { s_notice = NULL; changed = true; }
            return changed ? ip_input_updated(had_input) : APP_REDRAW_NONE;
        }
        if (s_input[0] && hit(ev, ip_submit_rect())) {
            if (read_sync_choose(s_input)) {
                s_input[0] = 0;
                s_notice = NULL;
                s_ip_area_pending = false;
                s_page = PAGE_SESSION;
                return APP_REDRAW_NONE;
            }
            s_notice = "请输入同一 WiFi 下的有效 IP";
            s_ip_area_pending = true;
            return APP_REDRAW_AREA;
        }
        return APP_REDRAW_NONE;
    }

    // 会话阶段交互。/ Session-phase interactions.
    if (s_status.phase == RS_DISCOVER) {
        unsigned pages = s_status.peers_n ? (s_status.peers_n + DISCOVER_ROWS - 1) / DISCOVER_ROWS : 1;
        if (s_discover_page > 0 && hit(ev, discover_pager_rect(false))) {
            --s_discover_page;
            return APP_REDRAW_PAGE;
        }
        if (s_discover_page + 1 < pages && hit(ev, discover_pager_rect(true))) {
            ++s_discover_page;
            return APP_REDRAW_PAGE;
        }
        for (unsigned row = 0; row < DISCOVER_ROWS; ++row) {
            unsigned idx = s_discover_page * DISCOVER_ROWS + row;
            if (idx >= s_status.peers_n) break;
            if (hit(ev, discover_row_rect((int)row))) {
                read_sync_choose(s_status.peers[idx].ip);
                return APP_REDRAW_NONE;
            }
        }
        if (hit(ev, discover_manual_rect())) {
            s_page = PAGE_IP_INPUT;
            s_input[0] = 0;
            s_notice = NULL;
            s_ip_area_pending = false;
            return APP_REDRAW_PAGE;
        }
        if (hit(ev, discover_cancel_rect())) {
            reading_sync_ui_stop();
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }

    if (s_status.phase == RS_CONFIRM) {
        if (hit(ev, primary_footer_rect())) {
            read_sync_confirm();
            return APP_REDRAW_DONE;
        }
        if (hit(ev, secondary_footer_rect())) {
            reading_sync_ui_stop();
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }

    if (s_status.phase == RS_DONE) {
        if (hit(ev, primary_footer_rect())) {
            reading_sync_ui_stop();
            ctx->request_return = true;
            return APP_REDRAW_NONE;
        }
        if (hit(ev, secondary_footer_rect())) {
            reading_sync_ui_stop();
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }

    if (s_status.phase == RS_FAILED) {
        if (hit(ev, primary_footer_rect())) {
            reading_sync_ui_stop();
            return APP_REDRAW_PAGE;
        }
        if (hit(ev, secondary_footer_rect())) {
            reading_sync_ui_stop();
            ctx->request_return = true;
            return APP_REDRAW_NONE;
        }
        return APP_REDRAW_NONE;
    }

    if ((s_status.phase == RS_WIFI || s_status.phase == RS_WAIT ||
         s_status.phase == RS_PAIR || s_status.phase == RS_SCAN) &&
        hit(ev, secondary_footer_rect())) {
        reading_sync_ui_stop();
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}
