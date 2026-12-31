/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 用户 2026-12-17 修订：壁纸主页面和相册共用设置入口，图片加载独立于绘图和输入。
 * User revision: the wallpaper overview and album share one entry; image I/O stays outside drawing/input.
 * 用户实屏反馈：锁屏样式保留小图，加载完成只整屏定稿一次，避免逐张局刷导致文字变灰。
 * Device feedback: retain thumbnails and settle completed batches once to avoid faded text from repeated partial updates.
 * 用户新增：阅读票根提供透明或封面背景，独立记忆选择并在保存失败时保留原值。
 * User addition: tickets offer transparent/cover backgrounds with independent persistence and failed-save retention.
 * 用户 2026-11-11 确认：蓝牙设置采用 WiFi 同款状态卡和分页列表，设备详情管理配对，按键学习留在动作行内。
 * Approved revision: Bluetooth uses WiFi-style cards/paging, peer details and inline learning.
 * 中文：分组设置页；网络短时对时后 PMU 持续走时，开机恢复系统时钟。
 * English: Grouped settings; temporary WiFi sync seeds the PMU, whose RTC restores time at boot.
 * 冻结（2026-12-14 用户确认重设计）：设置主页面改用纯白极简高对比 iOS 风格，取消旧版纵向长列表与跟手短 DU 滑动；
 * 顶部保留 160 px 题头，其下设 4 格分段胶囊栏（连接 / 显示 / 个性 / 系统，选中项采用白卡描边加粗胶囊以避开大块纯黑切页残影）与底部极简分页圆点，4 页一屏装完、零纵向滚动，
 * 内容区左右滑动首尾循环切页（仅局刷 y: 160..UI_NAV_REFRESH_END，题头与底栏保持稳定），切其他主界面统一走底栏或实体键；
 * 「系统语言」「开机引导」并入第 4 页「系统」，直接开关项（首页强刷、电源键双击锁屏／唤醒）在行尾使用 iOS 胶囊开关，
 * 列表左侧使用浅灰圆角方底徽章与黑色线性图标；代表性子页（系统对比度、手势操作、充电档位）同步采用同套纯白分组卡片语言。
 * Frozen (2026-12-14 user-approved redesign): Settings root adopts a pure-white minimalist high-contrast iOS style,
 * retiring the legacy vertical-scroll list and short-DU drag tracking. Below the 160 px header sit a 4-segment pill bar
 * (Connections / Display / Personal / System) and bottom page dots; all 4 tabs fit within one screen with zero vertical
 * scrolling and cycle cyclically on horizontal swipe (local refresh of y: 160..UI_NAV_REFRESH_END keeping header/nav
 * stable), while root page switches use the bottom bar or physical keys. System Language and Startup Guide move to
 * System, direct toggles (Home full refresh, Double-click power) use inline iOS switches, rows use light-gray squircle
 * icon badges, and representative sub-pages (Contrast, Gestures, Charge Current) adopt the same grouped white-card language.
 * 用户授权新输入法：资料卡和签名共用九宫格/全键盘及离线词语候选，保存仍由设置页负责。
 * Authorized keyboard revision: profile and signature share T9/QWERTY and offline phrases; this page still owns saving.
 * 用户修订：资料卡与签名输入只画变化区域，不因输入次数触发整屏黑白清屏。
 * User revision: profile/signature input paints changed regions without whole-screen wipes based on typing counts.
 * 用户修订：主页刷新模式只列普通与水波纹，快刷按用户 2026-10-21 要求撤下；两种模式均固定底栏。
 * User revision: the main-page refresh page lists only ordinary and water; fast was withdrawn per the user
 * on 2026-10-21, and both remaining modes retain navigation.
 * 用户修订：联网升级先画反馈再启动任务；进度只追加黑色段，不擦除已完成段，不累计整页清屏。升级前释放不在显示的封面缓存。
 * User revision: present feedback before starting online work; append black progress without erasing completed segments or counting page cleanup. Release off-screen cover caches before updating.
 * 用户确认：字号并入系统字体并预览；选择字体后询问同步阅读字体，设置按连接/显示/个性化/升级分组。
 * Approved revision: size and preview live with the UI face; ask before syncing the reading face, and group connection/display/personalization/maintenance.
 * 用户修订：设置题头与内容周围留白保持纯白，普通主页切入/周期整理复用书架同轮分区输出；题头柔和，内容白像素只向白擦除，灰阶保留。手动全刷和水波纹切页节奏保持。
 * User revision: keep setting chrome/content whitespace white. Ordinary root entry/periodic cleanup reuse simultaneous shelf regions with soft chrome, directional white content and preserved grays. Retain manual full refresh and ripple navigation pacing.
 * 用户 2026-10-27 修订：设置「升级和恢复」恢复系统升级入口，BOOT 刷机入口仍撤下。
 * User revision of 2026-10-27: restore system upgrade in maintenance; keep the BOOT flashing entry withdrawn.
 * 用户 2026-11-02 修订：隐藏 TF 卡升级入口；自动 OTA 默认开启，每十二小时只检查清单并提示确认。
 * User revision of 2026-11-02: hide the TF upgrade entry; automatic OTA defaults on, checking only the manifest every twelve hours before offering confirmation.
 * 用户新增：个性化功能新增「触摸震动」入口，页内包含开关与强度档位，打开或改档即时震一记作预览。
 * User addition: personal settings gain a Touch vibration entry whose page holds the switch and intensity steps; enabling or changing the step previews one pulse.
 * 用户 2026-10-25 新增、2026-11-23 及 2026-12-02 重设计：个性化功能「阅读背景」抽离至
 * ui_reader_bg_settings，顶部实时预览样例正文，中部内置纯白/方格/点阵（无卡可用），底部
 * 3 列 9:16 自定义画廊支持点选即用与长按/按钮全屏预览。
 * User addition (2026-10-25) and redesigns (2026-11-23, 2026-12-02): Reading background moves to
 * ui_reader_bg_settings with a live reading hero, built-in white/grid/dots presets and a 3-column
 * 9:16 custom gallery with tap-to-apply and full-screen preview.
 * 用户 2026-11-25 新增：触摸震动与阅读背景之间提供全局手势开关及边缘宽度，方便调节误触范围。
 * User revision 2026-11-25: place gesture enablement and edge width between vibration and reading background to tune accidental activation.
 * 用户 2026-10-26 新增：设置列表最底部一行居中的版本号与固件构建日期，随列表滚动露出。
 * User addition of 2026-10-26: the settings list ends with a centred version and firmware build
 * date line, revealed by scrolling to the bottom.
 * 用户 2026-11-03 新增：阅读背景下面保留组件库入口，天气隐藏后仍可重新添加。
 * User addition of 2026-11-03: keep Components below Reading background so hidden weather can be enabled again.
 */
#include "../ui/ui_locale.h"
#include "../ui/ui_font_sample.h"
#include <stdio.h>
#include <stdlib.h>
#include "esp_heap_caps.h"
#include <dirent.h>
#include <errno.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>

#include "app.h"
#include "app_content_open.h"
#include "app_device_settings_mode.h"
#include "settings_bluetooth.h"
#include "app_components_mode.h"
#include "app_registry.h"
#include "app_transfer_mode.h"
#include "settings.h"
#include "../time/device_zone.h"
#include "nvs.h"
#include "haptics.h"
#include "lock_pin_flow.h"
#include "ui_pinpad.h"
#include "boot_state.h"
#include "ble_page_turner.h"
#include "device_power.h"
#include "frontlight.h"
#include "pmu_protocol.h"
#include "wifi_transfer.h"
#include "esp_log.h"
#include "ttf_font.h"
#include "ttf_font_preview.h"
#include "app_font_context.h"
#include "ui_gesture.h"
#include "app_setup.h"
#include "ui_kit.h"
#include "ui_shelf_notepad.h"
#include "ui_text_input.h"
#include "ui_keyboard.h"
#include "ui_nav.h"
#include "ui_header_bg.h"
#include "ui_wallpaper.h"
#include "ui_lock_style.h"
#include "ui_reader_bg_settings.h"
#include "ui_reader_settings.h"
#include "ui_avatar.h"
#include "ui_builtin_image.h"
#include "image_decode.h"
#include "book_search.h"
#include "book_store.h"
#include "book/book_dictionary_catalog.h"
#include "storage_jobs.h"
#include "usb_storage.h"
#include "book_cover.h"
#include "ota_update.h"
#include "ota_online.h"
#include "ota_auto.h"
#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_mac.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "display.h"
#include "display_refresh.h"
#include "pmu_selftest.h"
#include "cloudzao_service.h"
#if defined(CONFIG_IDF_TARGET_ESP32S3)
#include "soc/rtc_cntl_reg.h"
#endif
#include "time_service.h"
#include "network_service.h"
#include "cellular_service.h"
#include "memory_manager.h"
#include "memory_peak.h"
#include "memory_inventory.h"
#include "board_crashlog.h"
#include "system_log.h"
#include "log_upload.h"

static void fit_value(char *value, int width);
static void settings_prepare_profile(void);
static void settings_card(uint8_t *fb, EpdRect rect, int radius, uint8_t fill, uint8_t edge);
static char s_notice[96];
static system_log_status_t s_syslog_ui;
static bool s_syslog_clear_confirm;
static int64_t s_syslog_next_ms;
static char s_power_log_mac[sizeof("00:00:00:00:00:00")];

static const EpdRect s_syslog_toggle_rect = {36, 244, 612, 114};
static const EpdRect s_syslog_upload_rect = {36, 452, 612, 78};
static const EpdRect s_syslog_clear_rect = {36, 530, 612, 78};
static const EpdRect s_battlog_toggle_rect = {36, 710, 612, 114};
static const EpdRect s_upload_yes = {36, 822, 612, 78};
static const EpdRect s_upload_4g = {36, 666, 612, 78};
static const EpdRect s_upload_no = {36, 938, 612, 78};
static const EpdRect s_upload_area = {50, 450, 584, 120};
static bool s_upload_open;
static char s_last_code[10];
static const char *s_upload_route;
static log_upload_view_t s_upload;
static int64_t s_upload_painted_ms;
// 主页刷新模式只列出普通与水波纹；快刷已撤下，旧设置加载时回落普通。
// Main-page refresh lists ordinary and water only; fast was retired and stored values fall back to ordinary.
static const app_main_refresh_mode_t s_main_refresh_choices[] = {
    APP_MAIN_REFRESH_NORMAL, APP_MAIN_REFRESH_WATER,
};
#define MAIN_REFRESH_CHOICE_COUNT ((int)(sizeof(s_main_refresh_choices) / sizeof(s_main_refresh_choices[0])))
typedef enum { SETTINGS_MAIN, SETTINGS_WIFI, SETTINGS_NETWORK, SETTINGS_TIME,
               SETTINGS_TIME_EDIT, SETTINGS_ZONE, SETTINGS_ZONE_CUSTOM, SETTINGS_SHELF_STYLE, SETTINGS_SYSTEM_FONT,
               SETTINGS_SYSTEM_SIZE, SETTINGS_SYSTEM_CONTRAST, SETTINGS_MAIN_REFRESH, SETTINGS_LOCK_STYLE,
               SETTINGS_READING_BG,
               SETTINGS_CONFIG, SETTINGS_UPGRADE, SETTINGS_BOOT,
               SETTINGS_POWER_SLEEP, SETTINGS_AUTO_LOCK, SETTINGS_HAPTIC,
               SETTINGS_POWER_LOG, SETTINGS_BATT_CALIBRATION, SETTINGS_CHARGE_CURRENT,
               SETTINGS_PROFILE, SETTINGS_AVATAR,
               SETTINGS_BLUETOOTH,
               SETTINGS_MEMORY,
               SETTINGS_QUICK_BAR,
               SETTINGS_LOCK_PIN, SETTINGS_PIN_ENTRY, SETTINGS_TEXT_EDIT, SETTINGS_GESTURES,
               SETTINGS_DICTIONARY } settings_page_t;
static settings_page_t s_page;
static char s_quick_notice[96];
// 快捷栏长按蓝牙或震动圆键的待定子页；on_enter 消费一次后回到主列表。
// Pending sub-page from a quick-bar Bluetooth or haptics hold; on_enter consumes it once and returns to the main list.
static settings_page_t s_enter_page;
// 本次直达是否从其他页面进入（返回键回到来源页）；以及蓝牙子页当前是否仍按这次直达返回。
// Whether this direct visit came from another page (back returns to the origin), and
// whether the Bluetooth sub-page still uses that back target.
static bool s_enter_ble_from_quick;
static bool s_ble_shortcut_back;
// 触摸震动直达有独立返回标记，设置页内重进时仍返回主列表。
// Haptics keeps its own direct-visit back flag; re-entry within Settings still returns to the main list.
static bool s_enter_haptics_from_quick;
static bool s_haptics_shortcut_back;
static bool s_enter_network_from_quick;
static bool s_network_shortcut_back;
static bool s_enter_memory_from_quick;
static bool s_memory_shortcut_back;
static network_status_t s_network_snapshot;
static const char *s_network_notice;
static mm_snapshot_t s_memory_snapshot;
static mm_clean_report_t s_memory_report;
static int64_t s_memory_next_sample_ms;
static int64_t s_memory_last_present_ms;
static bool s_memory_present_pending;
static bool s_memory_dirty;
enum {
    NETWORK_TOGGLE_Y = 244,
    NETWORK_TOGGLE_H = 122,
    NETWORK_ROUTE_SECTION_Y = 396,
    NETWORK_ROUTE_ROW_Y = 434,
    NETWORK_ROW_H = 80,
};

static const char *settings_cellular_status(const network_status_t *network) {
    if (!network->cellular_enabled) return "已关闭";
    if (network->cellular_ready) return "已连接";
    switch (network->cellular_state) {
        case CELLULAR_SERVICE_NO_SIM: return "未检测到 SIM 卡";
        case CELLULAR_SERVICE_SIM_NOT_READY:
            return network->cellular_detail[0] ? network->cellular_detail : "SIM 卡未就绪";
        case CELLULAR_SERVICE_NO_REGISTRATION: return "网络注册被拒";
        case CELLULAR_SERVICE_ERROR: return "连接失败";
        case CELLULAR_SERVICE_PROBING: return "正在检测模块";
        case CELLULAR_SERVICE_STARTING: return "正在连接";
        default: return "未连接";
    }
}

static bool settings_network_poll(void) {
    network_status_t next;
    network_service_get_status(&next);
    const bool changed = s_page == SETTINGS_NETWORK
        ? memcmp(&next, &s_network_snapshot, sizeof(next)) != 0
        : s_page == SETTINGS_MAIN && next.cellular_capable != s_network_snapshot.cellular_capable;
    if (changed) s_network_snapshot = next;
    return changed;
}

static ui_pinpad_t s_pinpad;
static lock_pin_flow_t s_pinflow;
static bool s_pin_pending;
static unsigned s_pin_failures;
static int64_t s_pin_retry_at;
static void pin_setup_close(void) {
    ui_pinpad_end(&s_pinpad); lock_pin_flow_end(&s_pinflow); s_pin_pending = false;
}
static void pin_setup_open(app_ctx_t *ctx, bool disable) {
    pin_setup_close(); lock_pin_flow_begin(&s_pinflow, disable);
    ui_pinpad_begin(&s_pinpad, ctx->fb, lock_pin_flow_title(&s_pinflow));
    s_page = SETTINGS_PIN_ENTRY;
}
static app_redraw_t pin_paint(app_ctx_t *ctx, EpdRect area) {
    ui_pinpad_paint(ctx->fb, &s_pinpad, area);
    guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, DISPLAY_REFRESH_DETAIL, area, DISPLAY_REFRESH_DEFAULT));
    return APP_REDRAW_DONE;
}
static app_redraw_t pin_setup_tick(app_ctx_t *ctx) {
    if (s_pinpad.blocked && ctx->now_ms >= s_pin_retry_at) {
        ui_pinpad_reset(&s_pinpad, NULL, "请重新输入");
        return pin_paint(ctx, ui_pinpad_entry_area());
    }
    if (!s_pin_pending) return APP_REDRAW_NONE;
    s_pin_pending = false;
    lock_pin_step_t prior = s_pinflow.step;
    esp_err_t error = lock_pin_flow_input(&s_pinflow, s_pinpad.digits);
    if (error == ESP_OK && s_pinflow.step == PIN_FLOW_DONE) {
        pin_setup_close(); s_page = SETTINGS_LOCK_PIN;
        snprintf(s_notice, sizeof(s_notice), "%s", lock_pin_enabled() ? ui_tr("锁屏密码已保存") : ui_tr("锁屏密码已关闭"));
        return APP_REDRAW_PAGE;
    }
    const char *notice = error == ESP_OK ? "" : error == ESP_ERR_INVALID_RESPONSE ? "两次输入不同，请重设" :
        error == ESP_ERR_INVALID_ARG ? "原密码不正确，请重试" : "保存失败，请重试";
    ui_pinpad_reset(&s_pinpad, lock_pin_flow_title(&s_pinflow), notice);
    if (error == ESP_ERR_INVALID_ARG && prior == PIN_FLOW_OLD && ++s_pin_failures >= 3) {
        s_pin_failures = 0; s_pin_retry_at = ctx->now_ms + 10000;
        snprintf(s_pinpad.notice, sizeof(s_pinpad.notice), ui_tr("请等待 10 秒后重试")); s_pinpad.blocked = true;
    }
    return pin_paint(ctx, (EpdRect){122, 218, 440, 247});
}
typedef enum {
    SETTINGS_TAB_CONNECT,  ///< 连接 / Connections
    SETTINGS_TAB_DISPLAY,  ///< 显示 / Display
    SETTINGS_TAB_PERSONAL, ///< 个性 / Personal
    SETTINGS_TAB_SYSTEM,   ///< 系统 / System
    SETTINGS_TAB_COUNT,
} settings_main_tab_t;
static int s_main_tab;
static bool s_tab_present_pending;
static bool s_tab_switch_water;
static e0470_turn_dir_t s_tab_turn_dir = E0470_TURN_RTL;
static bool s_scroll_present_pending;
enum {
    SETTINGS_CONTENT_TOP = 160,
    SETTINGS_SEG_X = 36,
    // 题头「设置」与书架页题头同高（中心96）；4 格分段栏紧随题头白底之下，避免被题头覆盖。
    // The "Settings" title aligns with the shelf heading (center 96); the 4-tab bar sits below the 160px header clear.
    SETTINGS_SEG_Y = 164,
    SETTINGS_SEG_W = 612,
    SETTINGS_SEG_H = 64,
    SETTINGS_PROFILE_Y = 252,
    SETTINGS_PROFILE_H = 132,
    SETTINGS_PROFILE_AVATAR_X = 60,
    SETTINGS_CONN_CARD_Y = 452,
    SETTINGS_CONN_ROW_H = 86,
    SETTINGS_DISP_CARD1_Y = 286,
    SETTINGS_DISP_CARD2_Y = 680,
    SETTINGS_DISP_ROW_H = 82,
    SETTINGS_PERS_CARD1_Y = 282,
    SETTINGS_PERS_CARD2_Y = 640,
    SETTINGS_PERS_ROW_H = 74,
    SETTINGS_SYS_CARD1_Y = 286,
    SETTINGS_SYS_CARD2_Y = 666,
    SETTINGS_SYS_ROW_H = 78,
    SETTINGS_SYS_VERSION_CY = 974,
    SETTINGS_DOT_Y = 1076,
    SETTINGS_DOT_HIT_TOP = 1052,
    SETTINGS_DOT_HIT_X = 240,
    SETTINGS_DOT_HIT_W = 204,
};
static const char *const s_tab_title[SETTINGS_TAB_COUNT] = {"连接", "显示", "个性", "系统"};
static int s_font_page, s_wallpaper_page;
static bool s_sync_pending, s_sync_waiting;
static time_t s_time_minute;
static bool s_font_sync_confirm;
static char s_font_sync_path[TTF_FONT_PATH_MAX];
static bool s_config_confirm;
static bool s_config_save_confirm; ///< 保存到 TF 卡需二次点击，避免误触覆盖备份。/ Two taps confirm a TF backup.
typedef enum { RECOVERY_IDLE, RECOVERY_CONFIRM, RECOVERY_PENDING, RECOVERY_RESULT } recovery_view_t;
static recovery_view_t s_recovery;
static bool s_recovery_automatic, s_recovery_return, s_recovery_confirm_visible;
static bool s_config_restore_pending;
static int64_t s_config_ignore_through_ms;
static const EpdRect s_config_save_button = {36, 244, 612, 92};
static const EpdRect s_config_restore_button = {36, 336, 612, 92};
static const EpdRect s_config_restore_feedback = {36, 244, 612, 260};

static bool config_inputs_blocked(int64_t started_ms) {
    return s_page == SETTINGS_CONFIG && (s_config_restore_pending || s_recovery == RECOVERY_PENDING ||
        (s_config_ignore_through_ms && started_ms <= s_config_ignore_through_ms));
}

static bool settings_modal_input_owned(app_ctx_t *ctx) {
    (void)ctx;
    return s_page == SETTINGS_CONFIG && (s_config_restore_pending || s_recovery >= RECOVERY_CONFIRM);
}
static bool s_batt_calibration_confirm;
static device_power_batt_calibration_status_t s_batt_calibration_status;
static int64_t s_batt_calibration_next_ms;
static bool s_boot_pending;
static bool s_upgrade_confirm, s_upgrade_online, s_local_pending, s_upgrade_restart;
static bool s_upgrade_shortcut_back;
static pico_ota_info_t s_local_update;
static EXT_RAM_BSS_ATTR pico_update_status_t s_update;
static char s_upgrade_notice[96];
static uint32_t s_update_drawn_percent, s_update_drawn_at;
static pico_update_state_t s_update_drawn_state;
static bool s_update_drawn_busy, s_upgrade_offer_pending;
typedef enum { UPGRADE_JOB_NONE, UPGRADE_JOB_CHECK, UPGRADE_JOB_DOWNLOAD } upgrade_job_t;
static upgrade_job_t s_upgrade_job;
static int s_upgrade_bar_width;
static uint32_t upgrade_percent(void) {
    uint32_t percent = s_update.release.size ? (uint64_t)s_update.received * 100 / s_update.release.size : 0;
    return percent > 100 ? 100 : percent;
}
static void upgrade_remember(uint32_t now) {
    s_update_drawn_state = s_update.state;
    s_update_drawn_busy = s_update.busy;
    s_update_drawn_percent = upgrade_percent();
    s_update_drawn_at = now;
}
// 结果等任务收尾后一次显示；进度只在五秒且增长五个百分点后补画新增像素。
// Show results once after worker cleanup; append progress after five seconds and five percentage points.
static app_redraw_t upgrade_status_redraw(uint32_t now) {
    bool downloading = s_update.state == PICO_UPDATE_DOWNLOADING;
    if (s_update.busy && s_update.state != PICO_UPDATE_CHECKING && !downloading)
        return APP_REDRAW_NONE;
    bool offer = s_upgrade_offer_pending && !s_update.busy && s_update.state == PICO_UPDATE_AVAILABLE;
    if (offer) {
        s_upgrade_offer_pending = false;
        s_upgrade_confirm = s_upgrade_online = true;
    } else if (!s_update.busy) s_upgrade_offer_pending = false;
    if (offer || s_update.state != s_update_drawn_state || s_update.busy != s_update_drawn_busy) {
        upgrade_remember(now);
        return APP_REDRAW_PAGE;
    }
    uint32_t percent = upgrade_percent();
    if (downloading && percent >= s_update_drawn_percent + 5 && now - s_update_drawn_at >= 5000) {
        upgrade_remember(now);
        return APP_REDRAW_AREA;
    }
    return APP_REDRAW_NONE;
}
static EpdRect upgrade_progress_area(void) { return (EpdRect){52, 468, 580, 64}; }
static void draw_upgrade_percent(uint8_t *fb) {
    uint32_t percent = upgrade_percent();
    EpdRect number = {496, 472, 132, 42};
    ui_fill_rect_fast(number, UI_GRAY_WHITE, fb);
    char progress[32]; snprintf(progress, sizeof(progress), "%lu%%", (unsigned long)percent);
    ui_text_fixed(fb, 624, 477, 26, progress, EPD_DRAW_ALIGN_RIGHT, false);
    ui_image_bw_rect(fb, number);
}
static void draw_upgrade_progress(uint8_t *fb) {
    ui_fill_rect_fast(upgrade_progress_area(), UI_GRAY_WHITE, fb);
    draw_upgrade_percent(fb);
    ui_fill_rect_fast((EpdRect){60, 518, 564, 10}, UI_GRAY_BLACK, fb);
    ui_fill_rect_fast((EpdRect){61, 519, 562, 8}, UI_GRAY_WHITE, fb);
    s_upgrade_bar_width = (int)(562 * upgrade_percent() / 100);
    if (s_upgrade_bar_width)
        ui_fill_rect_fast((EpdRect){61, 519, s_upgrade_bar_width, 8}, UI_GRAY_BLACK, fb);
}
static void draw_upgrade_progress_delta(uint8_t *fb) {
    int width = (int)(562 * upgrade_percent() / 100);
    if (width <= s_upgrade_bar_width) return;
    draw_upgrade_percent(fb);
    ui_fill_rect_fast((EpdRect){61 + s_upgrade_bar_width, 519, width - s_upgrade_bar_width, 8}, UI_GRAY_BLACK, fb);
    s_upgrade_bar_width = width;
}
// 排队时只改 UI 快照；本次画面推送结束后的 tick 才启动 TLS/擦写。
// Scheduling changes only the UI snapshot; start TLS/flash on the tick after its presentation.
static void upgrade_schedule(bool downloading, uint32_t now) {
    s_upgrade_job = downloading ? UPGRADE_JOB_DOWNLOAD : UPGRADE_JOB_CHECK;
    s_update.state = downloading ? PICO_UPDATE_DOWNLOADING : PICO_UPDATE_CHECKING;
    s_update.busy = true;
    s_update.received = 0;
    snprintf(s_update.message, sizeof(s_update.message), "%s", downloading
        ? ui_tr("正在下载，短暂断网会自动重连") : ui_tr("正在连接并检查更新"));
    s_upgrade_offer_pending = !downloading;
    upgrade_remember(now);
}
static app_redraw_t upgrade_start_pending(void) {
    bool downloading = s_upgrade_job == UPGRADE_JOB_DOWNLOAD;
    s_upgrade_job = UPGRADE_JOB_NONE;
    app_home_cover_mode_changed();
    app_book_cover_mode_changed();
    esp_err_t error = downloading ? pico_online_download() : pico_online_check();
    pico_online_get_status(&s_update);
    if (error == ESP_OK) return APP_REDRAW_NONE;
    s_upgrade_offer_pending = false;
    s_update.busy = false;
    if (s_update.state != PICO_UPDATE_FAILED) s_update.message[0] = 0;
    s_update.state = PICO_UPDATE_FAILED;
    if (!s_update.message[0]) snprintf(s_update.message, sizeof(s_update.message), "%s",
        error == ESP_ERR_NO_MEM ? ui_tr("内存不足，无法启动更新任务") :
        downloading ? ui_tr("无法开始下载，请稍后重试") : ui_tr("无法检查更新，请稍后重试"));
    snprintf(s_upgrade_notice, sizeof(s_upgrade_notice), "%s", s_update.message);
    return APP_REDRAW_PAGE;
}
// 日志按 UTF-8 字符和实际字宽换行，限制六行，不影响下载时的局部刷新。
// Wrap notes on UTF-8 boundaries using measured widths; cap at six lines without changing download refreshes.
static bool upgrade_note_line(const char **cursor, char *line, size_t capacity) {
    if (!cursor || !*cursor || !line || capacity < 5) return false;
    const char *p = *cursor;
    while (*p && (strchr("\r\n\t ;", *p) || !strncmp(p, "；", 3)))
        p += !strncmp(p, "；", 3) ? 3 : 1;
    size_t used = 0;
    line[0] = 0;
    while (*p && !strchr("\r\n;", *p) && strncmp(p, "；", 3)) {
        unsigned char lead = (unsigned char)*p;
        size_t bytes = lead < 0x80 ? 1 : lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
        if (bytes > strlen(p) || used + bytes >= capacity) break;
        memcpy(line + used, p, bytes);
        line[used + bytes] = 0;
        if (used && ui_text_fixed_width_px(26, line) > 540) { line[used] = 0; break; }
        used += bytes;
        p += bytes;
    }
    *cursor = p;
    return used != 0;
}
static void draw_upgrade_notes(uint8_t *fb) {
    const char *cursor = s_update.release.notes;
    char line[sizeof(s_update.release.notes)];
    if (!*cursor) {
        ui_text_fixed(fb, 60, 530, 26, "本次更新暂无说明", EPD_DRAW_ALIGN_LEFT, false);
        return;
    }
    for (int row = 0; row < 6 && upgrade_note_line(&cursor, line, sizeof(line)); ++row) {
        if (row == 5 && *cursor) {
            size_t used = strlen(line);
            while (used && (used + 4 > sizeof(line) || ui_text_fixed_width_px(26, line) > 514)) {
                do { --used; } while (used && ((unsigned char)line[used] & 0xc0) == 0x80);
                line[used] = 0;
            }
            memcpy(line + used, "…", 4);
        }
        ui_text_fixed(fb, 60, 530 + row * 38, 26, line, EPD_DRAW_ALIGN_LEFT, false);
    }
}
static EpdRect upgrade_confirm_button(bool online, bool accept) {
    return (EpdRect){accept ? 364 : 60, online ? 842 : 613, 260, 64};
}
static void upgrade_open(void) {
    pico_online_get_status(&s_update);
    s_upgrade_confirm = s_local_pending = s_upgrade_restart = false;
    s_upgrade_offer_pending = false;
    s_upgrade_job = UPGRADE_JOB_NONE;
    s_upgrade_bar_width = 0;
    upgrade_remember(esp_timer_get_time() / 1000);
    s_upgrade_notice[0] = 0;
    s_page = SETTINGS_UPGRADE;
}
bool app_device_settings_navigation_busy(void) {
    return s_boot_pending || s_local_pending || s_upgrade_restart;
}
bool app_device_settings_bluetooth_active(void) {
    return s_page == SETTINGS_BLUETOOTH;
}

bool app_device_settings_offer_update(bool already_in_settings) {
    if (already_in_settings) {
        if ((s_page != SETTINGS_MAIN && s_page != SETTINGS_UPGRADE) || s_upgrade_confirm) return false;
        pico_online_get_status(&s_update);
        if (s_update.busy || s_update.state != PICO_UPDATE_AVAILABLE) return false;
        upgrade_open();
        s_upgrade_confirm = s_upgrade_online = true;
        s_upgrade_shortcut_back = false;
    } else s_enter_page = SETTINGS_UPGRADE;
    return true;
}
static const char *const TAG = "device_settings";
// 主设置始终单行；大字号只改变字形，字体预览单独保留足够空间。
// Main rows never stack; larger glyphs share one centerline, with extra space only in font previews.

static bool settings_stacked(void) { return app_settings_system_font_size() >= 150; }
// BOOT 刷机入口已按用户要求从设置列表撤下；页面代码保留，恢复入口只需加回一行。
// The BOOT flashing entry is hidden per the user's request; the page stays, re-adding one row restores it.
static int settings_wireless_rows(void) {
    network_status_t network = {0};
    network_service_get_status(&network);
    return network.cellular_capable ? 4 : 3;
}
#define SETTINGS_DISP_GROUP1_ROWS 4
#define SETTINGS_DISP_GROUP2_ROWS 3
#define SETTINGS_PERS_GROUP1_ROWS 3
#define SETTINGS_PERS_GROUP2_ROWS 4
#define SETTINGS_SYS_GROUP1_ROWS 4
#define SETTINGS_SYS_GROUP2_ROWS 3
// iOS 列表行图标：26 px 线性图标居中落在 46x46 浅灰圆角方底徽章内。
// iOS row icons: 26 px line icon centered inside a 46x46 light-gray squircle badge.
#define SETTINGS_ICON_PX 26
#define SETTINGS_ICON_INK 0x10
#define SETTINGS_IOS_CARD_RADIUS 26
#define SETTINGS_IOS_CARD_EDGE 0x80
#define SETTINGS_IOS_DIVIDER_GRAY 0x90
#define SETTINGS_IOS_BADGE_FILL 0xCC
#define SETTINGS_IOS_TRACK_FILL 0xCC
#define SETTINGS_IOS_TRACK_EDGE 0x90
static char s_editor[96], s_editor_notice[80];
static ui_text_edit_t s_editor_input;
static bool s_editor_signature;
static const char *system_font_label(const char *path) {
    if (!path || !path[0]) return "思源黑体";
    const char *name = strrchr(path, '/');
    name = name ? name + 1 : path;
    static char stem[TTF_FONT_NAME_MAX];
    snprintf(stem, sizeof(stem), "%s", name);
    size_t len = strlen(stem);
    if (len >= 4 && !strcasecmp(stem + len - 4, ".ttf")) stem[len - 4] = 0;
    if (!strcasecmp(stem, "Hei")) return "思源黑体（TF 卡）";
    return ttf_font_localized_name(stem);
}
typedef struct {
    EpdRect size, preview;
    int preview_title, font_title, first, row_height, slots;
} system_font_layout_t;
static system_font_layout_t system_font_layout(void) {
    system_font_layout_t l = settings_stacked()
        ? (system_font_layout_t){{36,197,612,183},{36,471,612,216},413,722,785,142,2}
        : (system_font_layout_t){{36,197,612,100},{36,379,612,192},322,590,649,91,4};
    return l;
}
static void draw_system_font_sample(uint8_t *fb, EpdRect card) {
    const char *text = ui_tr(UI_FONT_SAMPLE_TEXT);
    int pitch = (card.height - 16) / UI_FONT_SAMPLE_LINES;
    EpdRect box = {card.x + 20, card.y + 8, card.width - 40, pitch};
    for (int i = 0; i < UI_FONT_SAMPLE_LINES; ++i, box.y += pitch) {
        const char *end = strchr(text, '\n');
        size_t n = end ? (size_t)(end - text) : strlen(text);
        char line[96];
        if (n >= sizeof(line)) return;
        memcpy(line, text, n);
        line[n] = '\0';
        ui_setup_text_box(fb, box, 48, line, EPD_DRAW_ALIGN_LEFT, false);
        if (!end) break;
        text = end + 1;
    }
}
static EpdRect system_font_item_rect(int slot) {
    system_font_layout_t l = system_font_layout();
    return (EpdRect){36,l.first + slot * l.row_height,612,l.row_height - 16};
}
// 三个操作按钮：仅系统 / 同步阅读 / 设为词典。/ Three actions: system only / sync reader / use as dictionary.
static EpdRect system_font_sync_button(int index) {
    const int widths[] = {168, 168, 200};
    const int xs[] = {60, 236, 412};
    return (EpdRect){xs[index], 683, widths[index], 74};
}
static void ios_card(uint8_t *fb, EpdRect rect, int radius);
static void ios_divider(uint8_t *fb, int y, int x, int width);
static void ios_pill_button(uint8_t *fb, EpdRect rect, const char *label, bool primary);
static void draw_system_font_sync(uint8_t *fb) {
    // 仅一个有界弹窗，不额外打开阅读字体。/ One bounded dialog; never load the reading face here.
    ios_card(fb, (EpdRect){48, 389, 588, 401}, 28);
    ui_text_fixed_vc(fb, 342, 448, 32, "同步到阅读字体？", EPD_DRAW_ALIGN_CENTER, false);
    char name[80]; snprintf(name, sizeof(name), ui_tr("已选择「%s」"), ui_tr(system_font_label(s_font_sync_path)));
    while (ui_text_fixed_width_px(27, name) > 520 && strlen(name) > 6) {
        size_t n = strlen(name) - 1;
        while (n && ((unsigned char)name[n] & 0xc0) == 0x80) --n;
        name[n] = 0;
    }
    ui_text_fixed_vc(fb, 342, 516, 27, name, EPD_DRAW_ALIGN_CENTER, false);
    ui_text_fixed_vc(fb, 342, 570, ui_text_fit_px(24, 532, 42, "选择这个字体的用途："), "选择这个字体的用途：", EPD_DRAW_ALIGN_CENTER, false);
    const char *hint = s_notice[0] ? s_notice : "词典字体仅在查词卡片生效。";
    ui_text_fixed_vc(fb, 342, 614, ui_text_fit_px(23, 532, 42, hint), hint, EPD_DRAW_ALIGN_CENTER, false);
    const char *labels[3] = {"仅系统", "同步阅读", "词典字体"};
    for (int i = 0; i < 3; ++i) {
        EpdRect r = system_font_sync_button(i);
        ios_pill_button(fb, r, labels[i], i == 2);
    }
}
static int s_year, s_month, s_day, s_hour, s_minute;
typedef struct { char path[288]; char name[96]; } wallpaper_item_t;
// 壁纸列表放 PSRAM，按需扩容，不以固定数量截断 TF 卡目录。
// The wallpaper list lives in PSRAM and grows on demand instead of truncating the SD directory.
static wallpaper_item_t *s_wallpapers;
static size_t s_wallpaper_capacity;

static bool wallpapers_reserve(size_t needed) {
    if (needed <= s_wallpaper_capacity) return true;
    size_t capacity = s_wallpaper_capacity ? s_wallpaper_capacity : 64;
    while (capacity < needed) {
        if (capacity > SIZE_MAX / 2u) { capacity = needed; break; }
        capacity *= 2u;
    }
    if (capacity > SIZE_MAX / sizeof(wallpaper_item_t)) return false;
    wallpaper_item_t *next = heap_caps_realloc(s_wallpapers, capacity * sizeof(*next),
                                                MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!next) return false;
    s_wallpapers = next;
    s_wallpaper_capacity = capacity;
    return true;
}
static bool wallpapers_alloc(void) { return wallpapers_reserve(1); }
static int s_wallpaper_count;

static bool wallpaper_scan_dir(const char *root) {
    if (!wallpapers_alloc()) return false;
    bool complete = true;
    DIR *dir = opendir(root);
    if (!dir) return errno == ENOENT;
    struct dirent *entry;
    for (;;) {
        errno = 0;
        entry = readdir(dir);
        if (!entry) { complete = errno == 0; break; }
        if (entry->d_name[0] == '.' || !strncmp(entry->d_name, "._", 2)) continue;
        const char *ext = strrchr(entry->d_name, '.');
        if (!ext || (strcasecmp(ext, ".jpg") && strcasecmp(ext, ".jpeg") && strcasecmp(ext, ".png"))) continue;
        if (!wallpapers_reserve((size_t)s_wallpaper_count + 1u)) { complete = false; break; }
        wallpaper_item_t *item = &s_wallpapers[s_wallpaper_count];
        int written = snprintf(item->path, sizeof(item->path), "%s/%s", root, entry->d_name);
        if (written < 0 || (size_t)written >= sizeof(item->path)) continue;
        struct stat st;
        if (stat(item->path, &st) || !S_ISREG(st.st_mode) || st.st_size <= 0 || (uint64_t)st.st_size > BOOK_IMAGE_FILE_MAX) continue;
        size_t name_len = strnlen(entry->d_name, sizeof(item->name) - 1);
        memcpy(item->name, entry->d_name, name_len);
        item->name[name_len] = 0;
        ++s_wallpaper_count;
    }
    return closedir(dir) == 0 && complete;
}
static void wallpaper_scan(void) {
    s_wallpaper_count = s_wallpaper_page = 0;
    wallpaper_scan_dir("/sdcard/pictures");
    wallpaper_scan_dir("/sdcard/pictures/wallpapers");
    wallpaper_scan_dir("/sdcard/pictures/covers");
    wallpaper_scan_dir("/sdcard/pictures/backgrounds");
    wallpaper_scan_dir("/sdcard/images");
    wallpaper_scan_dir("/sdcard");
}

static void profile_editor_open(bool signature) {
    s_editor_signature = signature;
    snprintf(s_editor, sizeof(s_editor), "%s", signature ? app_settings_status_signature() : app_settings_device_name());
    ui_text_edit_init(&s_editor_input, s_editor, sizeof(s_editor));
    s_editor_notice[0] = 0;
    ui_keyboard_begin(&s_editor_input, false);
    s_page = SETTINGS_TEXT_EDIT;
}

static int days_in_month(int year, int month) {
    static const int days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (month == 2 && (year % 4 == 0 && (year % 100 != 0 || year % 400 == 0))) return 29;
    return days[month - 1];
}

// 先计算本地民用日序，保存时再按时区反算 UTC。
// Compute a local civil day first; resolve UTC at save time.
static int64_t civil_days(int year, int month, int day) {
    year -= month <= 2;
    int era = year / 400;
    int yoe = year - era * 400;
    int doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (int64_t)era * 146097 + doe - 719468;
}

static time_t settings_now(void) {
    time_t now = time(NULL);
    if (now < 1704067200) {
        const pmu_snapshot_t *pmu = device_power_get();
        if (pmu && pmu->time_synced && pmu->unix_sec >= 1704067200) now = pmu->unix_sec;
    }
    return now;
}

static void time_open(void) {
    time_t now = settings_now();
    if (now < 1704067200) {
        char month[4] = "Jan"; int day = 1, year = 2024;
        if (sscanf(__DATE__, "%3s %d %d", month, &day, &year) != 3) {
            strcpy(month, "Jan"); day = 1; year = 2024;
        }
        static const char *const months[] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
        int m = 1; while (m < 12 && strcmp(month, months[m - 1])) ++m;
        s_year = year; s_month = m; s_day = day; s_hour = s_minute = 0;
    } else {
        struct tm date;
        time_t local = device_local_seconds(now);
        gmtime_r(&local, &date);
        s_year = date.tm_year + 1900; s_month = date.tm_mon + 1; s_day = date.tm_mday;
        s_hour = date.tm_hour; s_minute = date.tm_min;
    }
    s_notice[0] = 0;
    s_page = SETTINGS_TIME_EDIT;
}

static void time_adjust(int field, int step) {
    s_notice[0] = 0;
    if (field == 0) s_year = s_year + step > 2099 ? 2024 : s_year + step < 2024 ? 2099 : s_year + step;
    if (field == 1) s_month = s_month + step > 12 ? 1 : s_month + step < 1 ? 12 : s_month + step;
    if (field == 2) s_day = s_day + step > days_in_month(s_year, s_month) ? 1 :
                            s_day + step < 1 ? days_in_month(s_year, s_month) : s_day + step;
    if (field == 3) s_hour = (s_hour + step + 24) % 24;
    if (field == 4) s_minute = (s_minute + step + 60) % 60;
    if (s_day > days_in_month(s_year, s_month)) s_day = days_in_month(s_year, s_month);
}

static int64_t editor_civil(void) {
    return civil_days(s_year, s_month, s_day) * 86400 + s_hour * 3600 + s_minute * 60;
}

static bool time_save(void) {
    int64_t civil = editor_civil();
    int64_t epoch;
    if (!device_zone_to_utc(device_zone_current(), civil, &epoch) || epoch < 1704067200 || epoch > 4102444799LL) {
        snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("此时间无效，请调整日期或时间"));
        return false;
    }
    struct timeval tv = {.tv_sec = (time_t)epoch, .tv_usec = 0};
    if (settimeofday(&tv, NULL)) {
        snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("保存失败，请重试"));
        return false;
    }
    uint8_t payload[4] = {(uint8_t)epoch, (uint8_t)(epoch >> 8),
                          (uint8_t)(epoch >> 16), (uint8_t)(epoch >> 24)};
    esp_err_t err = device_power_cmd(PMU_CMD_TIME_SYNC, payload, sizeof(payload));
    if (err == ESP_OK) err = device_power_cmd(PMU_CMD_TIME_GET, NULL, 0);
    const pmu_snapshot_t *pmu = device_power_get();
    if (err != ESP_OK || !pmu || !pmu->time_synced) {
        snprintf(s_notice, sizeof(s_notice), ui_tr("系统时间已设置，PMU 同步失败"));
        return false;
    }
    snprintf(s_notice, sizeof(s_notice), ui_tr("时间已保存，并同步到电源管理芯片"));
    s_page = SETTINGS_TIME;
    return true;
}

static void settings_card(uint8_t *fb, EpdRect rect, int radius, uint8_t fill, uint8_t edge) {
    ui_fill_round_rect(fb, rect, radius, fill);
    ui_draw_control_frame(fb, rect, radius, edge);
}
static void settings_divider(uint8_t *fb, int y, int x, int width) {
    ui_draw_separator(fb, y, x, width, 0x60);
}
static void settings_pair(uint8_t *fb, EpdRect box, int label_px, const char *label,
                          int value_px, const char *value) {
    // 短值只占实际宽度，长值最多占两栏的四成；给标题与数值留出独立区域。
    // Short values use only their measured width; cap long ones at 40% and leave a gutter.
    int w = ui_text_fixed_width_px(ui_text_effective_px(value_px), value);
    if (w > box.width * 2 / 5) w = box.width * 2 / 5;
    ui_text_box(fb, (EpdRect){box.x, box.y, box.width - (w ? w + 16 : 0), box.height},
                label_px, label, EPD_DRAW_ALIGN_LEFT, false);
    if (w) ui_text_value_box(fb, (EpdRect){box.x + box.width - w, box.y, w, box.height},
                       value_px, value, EPD_DRAW_ALIGN_RIGHT, false);
}
static void row(uint8_t *fb, int y, const char *label, const char *value, bool arrow) {
    settings_pair(fb, (EpdRect){54, y+5, arrow ? 545 : 573, 58}, 27, label, 21, value);
    if (arrow) ui_draw_icon(fb, 623, y+34, 26, UI_ICON_CHEVRON_RIGHT, UI_GRAY_BLACK);
    settings_divider(fb, y + 68, 54, 575);
}
static void section(uint8_t *fb, int y, const char *title) {
    ui_text_box(fb, (EpdRect){40, y-2, 604, 40}, 22, title, EPD_DRAW_ALIGN_LEFT, false);
}

/* ---- 日期与时间页 / Date and time page ---- */

// 渲染与命中测试共用同一组坐标，避免"画在一处、点在别处"。
// Painting and hit testing share these coordinates, so a control is never drawn where it cannot be tapped.
enum {
    TIME_ROW_HIT_H = 84,
    TIME_ROW_ZONE_Y = 396,
    TIME_ROW_AUTO_Y = TIME_ROW_ZONE_Y + TIME_ROW_HIT_H,
    TIME_ROW_WIFI_Y = TIME_ROW_AUTO_Y + TIME_ROW_HIT_H,
    TIME_ROW_MANUAL_Y = TIME_ROW_WIFI_Y + TIME_ROW_HIT_H,
    TIME_LAST_LINE_Y = TIME_ROW_MANUAL_Y + TIME_ROW_HIT_H + 26,
    TIME_NOTICE_LINE_Y = TIME_LAST_LINE_Y + 46,
};

// 上次对时按"多久以前"显示比记日期好读；从未对时和时钟无效另说。
// The last sync reads better as an age than as a date; never-synced and an invalid clock differ.
static void time_last_sync_text(char *out, size_t cap) {
    uint32_t last = app_settings_time_sync_last();
    time_t now = settings_now();
    if (!last) { snprintf(out, cap, ui_tr("上次对时：从未")); return; }
    if (now < 1704067200) {
        struct tm tm;
        time_t local = device_local_seconds(last);
        if (gmtime_r(&local, &tm))
            snprintf(out, cap, ui_tr("上次对时：%04d-%02d-%02d %02d:%02d"),
                     tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min);
        else
            snprintf(out, cap, ui_tr("上次对时：--"));
        return;
    }
    int64_t age = (int64_t)now - (int64_t)last;
    if (age < 0) age = 0;
    if (age < 60) snprintf(out, cap, ui_tr("上次对时：刚刚"));
    else if (age < 3600) snprintf(out, cap, ui_tr("上次对时：%lld 分钟前"), (long long)(age / 60));
    else if (age < 86400) snprintf(out, cap, ui_tr("上次对时：%lld 小时前"), (long long)(age / 3600));
    else snprintf(out, cap, ui_tr("上次对时：%lld 天前"), (long long)(age / 86400));
}

static void back_header(uint8_t *fb, const char *title) {
    ui_nav_back(fb, 36, 79);
    ui_text_box(fb, (EpdRect){108, 72, 468, 70}, 34, title, EPD_DRAW_ALIGN_CENTER, false);
    ios_divider(fb, 174, 36, 612);
}

static EpdRect standby_mode_rect(unsigned row, bool timed) {
    return (EpdRect){36, 250 + (int)row * 112, 612, row == 2 && timed ? 196 : 112};
}

static EpdRect standby_duration_rect(unsigned column) {
    return (EpdRect){64 + (int)column * 186, 586, 184, 52};
}

enum {
    SETTINGS_MARK_STANDBY = 9,       ///< 待机方式 / Standby mode
    SETTINGS_MARK_POWER_DOUBLE = 24, ///< 电源键双击锁屏／唤醒 / Double-click power to lock/wake
    SETTINGS_MARK_STARTUP_GUIDE,     ///< 开机引导 / Startup guide
};

static void setting_icon(uint8_t *fb, int index, int cx, int cy) {
    // 每个设置项对应一个生成图标；索引顺序由各分组传入的 icons[] 数组决定。
    // One generated icon per setting row; the index order comes from each group's icons[] array.
    static const ui_icon_t icons[] = {
        UI_ICON_WIFI,              // 0 无线连接
        UI_ICON_BLUETOOTH,         // 1 蓝牙
        UI_ICON_TYPE,              // 2 系统字体、阅读操作
        UI_ICON_A_LARGE_SMALL,     // 3 系统字号
        UI_ICON_LIBRARY_BIG,       // 4 书架样式
        UI_ICON_TICKET,            // 5 锁屏样式
        UI_ICON_CLOCK,             // 6 日期与时间
        UI_ICON_CONTRAST,          // 7 系统对比度
        UI_ICON_COPY,              // 8 保存与恢复
        [SETTINGS_MARK_STANDBY] = UI_ICON_MOON,
        UI_ICON_TEXT_ALIGN_START,  // 10 状态栏签名
        UI_ICON_REFRESH_CW,        // 11 首页强刷
        UI_ICON_DOWNLOAD,          // 12 系统升级
        UI_ICON_CPU,               // 13 BOOT 刷机
        UI_ICON_EYE_CLOSED,        // 14 自动休眠
        UI_ICON_SLIDERS_HORIZONTAL, // 15 主页刷新模式 / Main refresh mode
        UI_ICON_LOCK,              // 16 锁屏密码 / lock screen password
        [18] = UI_ICON_VIBRATE,    // 18 触摸震动 / touch vibration
        UI_ICON_BOOK_OPEN,         // 19 阅读背景 / reading background
        UI_ICON_ZAP,               // 20 电源管理 / power management
        UI_ICON_LIBRARY_BIG,       // 21 组件库 / components
        UI_ICON_MOGO_CELLULAR_SIGNAL, // 22 移动网络
        UI_ICON_MAXIMIZE_2,         // 23 手势操作 / Gesture controls
        [SETTINGS_MARK_POWER_DOUBLE] = UI_ICON_LOCK_KEYHOLE,
        [SETTINGS_MARK_STARTUP_GUIDE] = UI_ICON_SIGNPOST,
    };
    if (index < 0 || index >= (int)(sizeof(icons) / sizeof(icons[0]))) return;
    ui_draw_icon(fb, cx, cy, SETTINGS_ICON_PX, icons[index], SETTINGS_ICON_INK);
}

static void settings_fit_text(char *value, int px, int width) {
    while (value[0] && ui_text_fixed_width_px(ui_text_effective_px(px),value)>width) {
        size_t n=strlen(value)-1;while(n&&((unsigned char)value[n]&0xc0)==0x80)--n;value[n]=0;
    }
}
static void fit_value(char *value, int width) { settings_fit_text(value,20,width); }

/* ---- 纯白极简 iOS 控件原语 / Minimalist white iOS primitives ---- */

static void ios_card(uint8_t *fb, EpdRect rect, int radius) {
    ui_fill_round_rect_raw(fb, rect, radius, UI_GRAY_WHITE);
    ui_draw_round_rect_raw(fb, rect, radius, SETTINGS_IOS_CARD_EDGE);
    if (rect.width > 2 && rect.height > 2)
        ui_draw_round_rect_raw(fb, ui_inset_rect(rect, 1), radius > 0 ? radius - 1 : 0, 0xB0);
}

static void ios_divider(uint8_t *fb, int y, int x, int width) {
    if (width <= 0) return;
    ui_fill_rect_fast((EpdRect){x, y, width, 1}, SETTINGS_IOS_DIVIDER_GRAY, fb);
}

static void ios_squircle_icon(uint8_t *fb, int icon_index, int cx, int cy) {
    ui_fill_round_rect_raw(fb, (EpdRect){cx - 23, cy - 23, 46, 46}, 13, SETTINGS_IOS_BADGE_FILL);
    setting_icon(fb, icon_index, cx, cy);
}

static void ios_toggle_track(uint8_t *fb, EpdRect track, bool active) {
    const int radius = track.height / 2;
    const int knob_r = radius - 5;
    if (active) {
        ui_fill_round_rect_raw(fb, track, radius, UI_GRAY_BLACK);
        epd_fill_circle(track.x + track.width - radius, track.y + radius, knob_r, UI_GRAY_WHITE, fb);
    } else {
        ui_fill_round_rect_raw(fb, track, radius, SETTINGS_IOS_TRACK_FILL);
        ui_draw_round_rect_raw(fb, track, radius, SETTINGS_IOS_CARD_EDGE);
        const int cx = track.x + radius;
        epd_fill_circle(cx, track.y + radius, knob_r, UI_GRAY_WHITE, fb);
        epd_draw_circle(cx, track.y + radius, knob_r, 0x40, fb);
    }
}

static void ios_section_label(uint8_t *fb, int y, const char *title) {
    ui_text_box(fb, (EpdRect){50, y, 584, 34}, 20, title, EPD_DRAW_ALIGN_LEFT, false);
}

static void ios_pill_button(uint8_t *fb, EpdRect rect, const char *label, bool primary) {
    const int radius = rect.height >= 44 ? 22 : rect.height / 2;
    ui_fill_round_rect_raw(fb, rect, radius, UI_GRAY_WHITE);
    if (primary) {
        ui_draw_round_rect_raw(fb, rect, radius, 0x10);
        if (rect.width > 2 && rect.height > 2)
            ui_draw_round_rect_raw(fb, ui_inset_rect(rect, 1), radius > 0 ? radius - 1 : 0, 0x30);
        int px = ui_text_fit_px(ui_text_effective_px(25), rect.width - 28, rect.height - 14, label);
        if (px > 0)
            ui_text_title_bold_vc(fb, rect.x + rect.width / 2, rect.y + rect.height / 2, px, label,
                                  NULL, EPD_DRAW_ALIGN_CENTER);
    } else {
        ui_draw_round_rect_raw(fb, rect, radius, SETTINGS_IOS_CARD_EDGE);
        if (rect.width > 2 && rect.height > 2)
            ui_draw_round_rect_raw(fb, ui_inset_rect(rect, 1), radius > 0 ? radius - 1 : 0, 0xB0);
        ui_text_box(fb, (EpdRect){rect.x + 14, rect.y + 6, rect.width - 28, rect.height - 12},
                    25, label, EPD_DRAW_ALIGN_CENTER, false);
    }
}

/* ---- 时区与本地时间 / Zones and civil time ---- */

// 城市顺序与 zone_data.inc 的持久化编号一致。/ Match the persisted order in zone_data.inc.
static const struct { const char *city, *country; } zone_places[] = {
    {"北京","中国"}, {"香港","中国"}, {"台北",""}, {"东京","日本"},
    {"首尔","韩国"}, {"新加坡",""}, {"曼谷","泰国"}, {"新德里","印度"},
    {"伦敦","英国"}, {"巴黎","法国"}, {"柏林","德国"}, {"罗马","意大利"},
    {"马德里","西班牙"}, {"苏黎世","瑞士"}, {"雅典","希腊"}, {"莫斯科","俄罗斯"},
    {"纽约","美国"}, {"芝加哥","美国"}, {"丹佛","美国"}, {"洛杉矶","美国"},
    {"多伦多","加拿大"}, {"温哥华","加拿大"}, {"墨西哥城","墨西哥"}, {"圣保罗","巴西"},
    {"悉尼","澳大利亚"}, {"阿德莱德","澳大利亚"}, {"珀斯","澳大利亚"}, {"奥克兰","新西兰"},
    {"开罗","埃及"}, {"约翰内斯堡","南非"}, {"内罗毕","肯尼亚"}, {"协调世界时",""},
};
_Static_assert(sizeof(zone_places) / sizeof(zone_places[0]) == ZONE_CITIES, "zone labels");
static const EpdRect zone_tabs = {36,204,612,70}, zone_custom = {36,970,612,94};
static const EpdRect zone_sign = {221,418,401,64}, zone_minutes = {221,634,401,64};
static const EpdRect zone_minus = {221,526,88,64}, zone_plus = {534,526,88,64};
static const EpdRect zone_cancel = {36,841,294,78}, zone_save = {354,841,294,78};
enum { ZONE_ROWS = 8, ZONE_LIST_Y = 300, ZONE_ROW_H = 80 };
static unsigned s_region;
static bool s_west;
static int s_zone_magnitude;

static void offset_text(char *out, size_t cap, int minutes) {
    snprintf(out, cap, "UTC%c%02d:%02d", minutes < 0 ? '-' : '+', abs(minutes) / 60, abs(minutes) % 60);
}

static const char *zone_name(uint8_t id) {
    return id < ZONE_CITIES ? zone_places[id].city : "自定义时区";
}

static void manual_zone_label(uint8_t *fb) {
    uint8_t zone = device_zone_current();
    int64_t civil = editor_civil();
    int64_t utc;
    char value[20] = "--:--";
    if (device_zone_to_utc(zone, civil, &utc)) offset_text(value, sizeof(value), (int)((civil - utc) / 60));
    settings_pair(fb, (EpdRect){50,206,584,34}, 20, zone_name(zone), 20, value);
}

static void time_card(uint8_t *fb, time_t now, int offset, const char *label) {
    char stamp[40], value[20];
    offset_text(value, sizeof(value), offset);
    time_t civil = now + offset * 60;
    struct tm tm;
    bool valid = now >= 1704067200 && gmtime_r(&civil, &tm) &&
                 strftime(stamp, sizeof(stamp), "%Y-%m-%d  %H:%M", &tm);
    ios_card(fb, (EpdRect){36,206,612,124}, SETTINGS_IOS_CARD_RADIUS);
    settings_pair(fb, (EpdRect){62,222,560,34}, 20, label, 21, value);
    ui_text_box(fb, (EpdRect){62,260,560,56}, 36, valid ? stamp : "未设置", EPD_DRAW_ALIGN_LEFT, false);
}

static void zone_segments(uint8_t *fb, EpdRect r, const char *const labels[], int count, int selected) {
    ui_fill_round_rect_raw(fb, r, 19, SETTINGS_IOS_TRACK_FILL);
    ui_draw_round_rect_raw(fb, r, 19, SETTINGS_IOS_TRACK_EDGE);
    int w = r.width / count, px = ui_text_effective_px(24);
    for (int i = 0; i < count; ++i) {
        int fit = ui_text_fit_px(px, w - 20, r.height - 20, labels[i]);
        if (fit > 0 && fit < px) px = fit;
    }
    for (int i = 0; i < count; ++i) {
        int cx = r.x + i*w + w/2, cy = r.y + r.height/2;
        if (selected == i) {
            EpdRect part = {r.x + i*w + 5, r.y + 5, w - 10, r.height - 10};
            ui_fill_round_rect_raw(fb, part, 15, UI_GRAY_WHITE);
            ui_draw_round_rect_raw(fb, part, 15, 0x20);
            ui_draw_round_rect_raw(fb, ui_inset_rect(part, 1), 14, 0x40);
            ui_text_title_bold_vc(fb, cx, cy, px, labels[i], NULL, EPD_DRAW_ALIGN_CENTER);
        } else {
            ui_text_title_ink_vc(fb, cx, cy, px, labels[i], NULL, EPD_DRAW_ALIGN_CENTER, 0, SETTINGS_IOS_TRACK_FILL >> 4);
        }
    }
}

static void zone_render(uint8_t *fb) {
    static const char *const regions[] = {"亚洲", "欧洲", "美洲", "其他"};
    uint8_t current = device_zone_current();
    time_t now = settings_now();
    back_header(fb, "时区");
    zone_segments(fb, zone_tabs, regions, 4, s_region);
    ios_card(fb, (EpdRect){36,ZONE_LIST_Y,612,ZONE_ROWS*ZONE_ROW_H}, SETTINGS_IOS_CARD_RADIUS);
    for (int i = 0; i < ZONE_ROWS; ++i) {
        int y = ZONE_LIST_Y + i * ZONE_ROW_H;
        unsigned id = s_region * ZONE_ROWS + i;
        if (i) ios_divider(fb, y, 62, 560);
        char value[20];
        if (now >= 1704067200) offset_text(value, sizeof(value), device_zone_minutes(id, now));
        else strcpy(value, "--:--");
        ui_text_box(fb, (EpdRect){62,y+8,178,64}, 26, zone_name(id), EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){250,y+8,154,64}, 20, zone_places[id].country, EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){410,y+8,158,64}, 22, value, EPD_DRAW_ALIGN_RIGHT, false);
        if (current == id) ui_draw_icon(fb, 606, y+40, 28, UI_ICON_CHECK, UI_GRAY_BLACK);
    }
    ios_card(fb, zone_custom, SETTINGS_IOS_CARD_RADIUS);
    char fixed[20];
    bool custom = current >= ZONE_FIXED;
    if (custom) offset_text(fixed, sizeof(fixed), device_zone_minutes(current, now));
    settings_pair(fb, (EpdRect){62,980,custom ? 506 : 532,74}, 25, "自定义时区", 20, custom ? fixed : "固定 UTC 偏移");
    if (custom) ui_draw_icon(fb, 590, 1017, 26, UI_ICON_CHECK, UI_GRAY_BLACK);
    ui_draw_icon(fb, 618, 1017, 24, UI_ICON_CHEVRON_RIGHT, 0x70);
    if (s_notice[0]) ui_text_box(fb, (EpdRect){50,1066,584,34}, 20, s_notice, EPD_DRAW_ALIGN_LEFT, false);
}

static int custom_offset(void) { return s_west ? -s_zone_magnitude : s_zone_magnitude; }

static void custom_zone_render(uint8_t *fb) {
    static const char *const signs[] = {"东区 (+)", "西区 (-)"};
    static const char *const minutes[] = {"00", "15", "30", "45"};
    back_header(fb, "自定义时区");
    time_card(fb, settings_now(), custom_offset(), "调整后时间");
    ios_section_label(fb, 358, "与 UTC 的时差");
    ios_card(fb, (EpdRect){36,396,612,324}, SETTINGS_IOS_CARD_RADIUS);
    ui_text_box(fb, (EpdRect){62,418,145,64}, 25, "方向", EPD_DRAW_ALIGN_LEFT, false);
    zone_segments(fb, zone_sign, signs, 2, s_west);
    ios_divider(fb, 504, 62, 560);
    ui_text_box(fb, (EpdRect){62,526,145,64}, 25, "小时", EPD_DRAW_ALIGN_LEFT, false);
    ios_card(fb, zone_minus, 17);
    ios_card(fb, zone_plus, 17);
    ui_text_box(fb, zone_minus, 30, "−", EPD_DRAW_ALIGN_CENTER, false);
    ui_text_box(fb, zone_plus, 30, "+", EPD_DRAW_ALIGN_CENTER, false);
    char hours[12];
    snprintf(hours, sizeof(hours), "%02d", s_zone_magnitude / 60);
    ui_text_box(fb, (EpdRect){310,526,224,64}, 33, hours, EPD_DRAW_ALIGN_CENTER, false);
    ios_divider(fb, 612, 62, 560);
    ui_text_box(fb, (EpdRect){62,634,145,64}, 25, "分钟", EPD_DRAW_ALIGN_LEFT, false);
    zone_segments(fb, zone_minutes, minutes, 4, s_zone_magnitude % 60 / 15);
    ui_text_box(fb, (EpdRect){50,740,584,52}, 21, "固定时差，不随夏令时变化。", EPD_DRAW_ALIGN_LEFT, false);
    ios_pill_button(fb, zone_cancel, "取消", false);
    ios_pill_button(fb, zone_save, "保存", true);
    if (s_notice[0]) ui_text_box(fb, (EpdRect){50,950,584,54}, 22, s_notice, EPD_DRAW_ALIGN_LEFT, false);
}

static app_redraw_t time_page_back(void) {
    s_notice[0] = 0;
    s_page = s_page == SETTINGS_ZONE_CUSTOM ? SETTINGS_ZONE : SETTINGS_TIME;
    return APP_REDRAW_PAGE;
}

static app_redraw_t zone_commit(uint8_t id) {
    if (app_settings_set_zone(id)) {
        s_notice[0] = 0;
        s_page = SETTINGS_TIME;
    } else snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("保存失败，请重试"));
    return APP_REDRAW_PAGE;
}

static app_redraw_t zone_tap(int x, int y) {
    if (y < 190) return time_page_back();
    if (s_page == SETTINGS_ZONE) {
        if (ui_rect_hit(zone_tabs, x, y)) {
            s_region = (x - zone_tabs.x) * 4 / zone_tabs.width;
        } else if (ui_rect_hit(zone_custom, x, y)) {
            int offset = device_zone_minutes(device_zone_current(), settings_now());
            s_west = offset < 0;
            s_zone_magnitude = abs(offset);
            s_page = SETTINGS_ZONE_CUSTOM;
        } else if (ui_rect_hit((EpdRect){36,ZONE_LIST_Y,612,ZONE_ROWS*ZONE_ROW_H}, x, y)) {
            return zone_commit(s_region * ZONE_ROWS + (y - ZONE_LIST_Y) / ZONE_ROW_H);
        } else return APP_REDRAW_NONE;
    } else {
        if (ui_rect_hit(zone_cancel, x, y)) return time_page_back();
        if (ui_rect_hit(zone_save, x, y)) return zone_commit(ZONE_FIXED + (custom_offset() - ZONE_MIN) / 15);
        if (ui_rect_hit(zone_sign, x, y)) s_west = x >= zone_sign.x + zone_sign.width / 2;
        else if (ui_rect_hit(zone_minus, x, y)) {
            if (s_zone_magnitude >= 60) s_zone_magnitude -= 60;
        } else if (ui_rect_hit(zone_plus, x, y)) s_zone_magnitude += 60;
        else if (ui_rect_hit(zone_minutes, x, y)) {
            int slot = (x - zone_minutes.x) * 4 / zone_minutes.width;
            s_zone_magnitude = s_zone_magnitude / 60 * 60 + slot * 15;
        } else return APP_REDRAW_NONE;
        int limit = s_west ? -ZONE_MIN : ZONE_MAX;
        if (s_zone_magnitude > limit) s_zone_magnitude = limit;
    }
    s_notice[0] = 0;
    return APP_REDRAW_PAGE;
}

static void settings_draw_segmented_bar(uint8_t *fb, int active_tab) {
    const EpdRect track = {SETTINGS_SEG_X, SETTINGS_SEG_Y, SETTINGS_SEG_W, SETTINGS_SEG_H};
    ui_fill_round_rect_raw(fb, track, 20, SETTINGS_IOS_TRACK_FILL);
    ui_draw_round_rect_raw(fb, track, 20, SETTINGS_IOS_TRACK_EDGE);
    int px = ui_text_effective_px(24);
    for (int i = 0; i < SETTINGS_TAB_COUNT; ++i) {
        int fit = ui_text_fit_px(px, 136, 44, s_tab_title[i]);
        if (fit > 0 && fit < px) px = fit;
    }
    for (int i = 0; i < SETTINGS_TAB_COUNT; ++i) {
        const EpdRect seg = {SETTINGS_SEG_X + 5 + i * 151, SETTINGS_SEG_Y + 5, 149, SETTINGS_SEG_H - 10};
        const bool active = i == active_tab;
        if (active) {
            // 白底描边加粗胶囊：避开从其他页面切入设置页时大块纯黑残影。
            // White outlined bold pill: avoids solid-black ghosting when entering Settings from other pages.
            ui_fill_round_rect_raw(fb, seg, 15, UI_GRAY_WHITE);
            ui_draw_round_rect_raw(fb, seg, 15, 0x20);
            ui_draw_round_rect_raw(fb, ui_inset_rect(seg, 1), 14, 0x40);
            ui_text_title_bold_vc(fb, seg.x + seg.width / 2, seg.y + seg.height / 2, px, s_tab_title[i],
                                  NULL, EPD_DRAW_ALIGN_CENTER);
        } else {
            ui_text_title_ink_vc(fb, seg.x + seg.width / 2, seg.y + seg.height / 2, px, s_tab_title[i],
                                 NULL, EPD_DRAW_ALIGN_CENTER, 0, SETTINGS_IOS_TRACK_FILL >> 4);
        }
    }
}

static void settings_draw_page_dots(uint8_t *fb, int active_tab) {
    // 激活页拉长成 34x10 黑色胶囊，其余为 10x10 浅灰圆点；整体水平居中。
    // Elongate the active tab into a 34x10 black pill with 10x10 gray dots, horizontally centered.
    const int active_w = 34, dot_w = 10, gap = 12, h = 10;
    const int total_w = active_w + (SETTINGS_TAB_COUNT - 1) * dot_w + (SETTINGS_TAB_COUNT - 1) * gap;
    int x = (UI_LOCK_WIDTH - total_w) / 2;
    for (int i = 0; i < SETTINGS_TAB_COUNT; ++i) {
        const int w = i == active_tab ? active_w : dot_w;
        ui_fill_round_rect_raw(fb, (EpdRect){x, SETTINGS_DOT_Y, w, h}, h / 2,
                               i == active_tab ? UI_GRAY_BLACK : 0xB0);
        x += w + gap;
    }
}

static void settings_ios_group(uint8_t *fb, int title_y, const char *title,
                               int card_y, int row_height,
                               const int icons[], const char *const labels[],
                               const char *const values[], const int8_t toggles[], int count) {
    ios_section_label(fb, title_y, title);
    ios_card(fb, (EpdRect){36, card_y, 612, count * row_height}, SETTINGS_IOS_CARD_RADIUS);
    for (int i = 0; i < count; ++i) {
        const int y = card_y + i * row_height;
        const int cy = y + row_height / 2;
        if (i) ios_divider(fb, y, 120, 508);
        ios_squircle_icon(fb, icons[i], 81, cy);
        if (toggles && toggles[i] >= 0) {
            ui_text_box(fb, (EpdRect){120, y + 6, 416, row_height - 12}, 25, labels[i], EPD_DRAW_ALIGN_LEFT, false);
            ios_toggle_track(fb, (EpdRect){550, cy - 22, 76, 44}, toggles[i] > 0);
        } else {
            settings_pair(fb, (EpdRect){120, y + 6, 474, row_height - 12}, 25, labels[i], 20, values[i]);
            // 导航是图标，不依赖用户字体是否包含 › 字形，也不会被截短掉。
            // Navigation is an icon, independent of the font cmap and value truncation.
            ui_draw_icon(fb, 618, cy, 24, UI_ICON_CHEVRON_RIGHT, 0x70);
        }
    }
}

static void setting_toggle_track(uint8_t *fb, EpdRect track, bool active) {
    ui_fill_round_rect(fb, track, 19, active ? 0x58 : 0xc4);
    int cx = active ? track.x + 49 : track.x + 20;
    epd_fill_circle(cx, track.y + 19, 16, UI_GRAY_WHITE, fb);
    epd_draw_circle(cx, track.y + 19, 16, UI_GRAY_BLACK, fb);
}

static void setting_toggle(uint8_t *fb, int y, const char *title, const char *detail, bool active) {
    ios_card(fb, (EpdRect){36, y, 612, 122}, SETTINGS_IOS_CARD_RADIUS);
    ui_text_box(fb, (EpdRect){62, y + 12, 468, 48}, 27, title, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){62, y + 64, 468, 44}, 19, detail, EPD_DRAW_ALIGN_LEFT, false);
    ios_toggle_track(fb, (EpdRect){546, y + 39, 76, 44}, active);
}

enum { SHELF_STYLE_CARD_COUNT = 4 };
static EpdRect shelf_style_card(int index) {
    return index < 2 ? (EpdRect){36, 263 + index * 300, 612, 277} :
                       (EpdRect){36 + (index - 2) * 314, 856, 298, 232};
}
static EpdRect shelf_style_toggle_rect(EpdRect card, bool progress) {
    const int half = card.width / 2;
    return (EpdRect){card.x + (progress ? half : 0), card.y + 228,
                     progress ? card.width - half : half, card.height - 228};
}
static void draw_shelf_style_toggle(uint8_t *fb, EpdRect rect, const char *label, bool enabled) {
    const int label_x = rect.x + 24;
    const EpdRect track = {rect.x + rect.width - 93, rect.y + (rect.height - 39) / 2, 69, 39};
    int px = ui_text_effective_px(22);
    if (px > 32) px = 32;
    while (px > 16 && ui_text_fixed_width_px(px, label) > track.x - label_x - 8) --px;
    ui_text_fixed_vc(fb, label_x, rect.y + rect.height / 2, px, label, EPD_DRAW_ALIGN_LEFT, false);
    setting_toggle_track(fb, track, enabled);
}
static uint8_t shelf_style_id(int index) {
    static const uint8_t ids[] = {APP_SHELF_STYLE_CLEAN, 2, 5, APP_SHELF_STYLE_NOTEPAD};
    return ids[index];
}
static const char *shelf_style_name(uint8_t style) {
    if (style == APP_SHELF_STYLE_NOTEPAD) return "便签本";
    if (style == APP_SHELF_STYLE_CLEAN) return "无架九宫格";
    return style == 5 ? "列表书架" : "亚克力书架";
}
static void draw_compact_shelf_style(uint8_t *fb, EpdRect card, uint8_t style, bool active) {
    const EpdRect art = {card.x + 14, card.y + 12, card.width - 28, 140};
    if (style == APP_SHELF_STYLE_NOTEPAD) {
        ui_notepad_thumbnail(fb, art);
    } else if (style == APP_SHELF_STYLE_CLEAN) {
        // 无架九宫格：三列三行封面直接排布，不画书架横条。
        // Clean 3×3 grid: covers only, no shelf rails.
        const int cw = 44, ch = 34, gap = 8;
        const int x0 = art.x + (art.width - (3 * cw + 2 * gap)) / 2;
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 3; ++col) {
                const int x = x0 + col * (cw + gap), y = art.y + 8 + row * (ch + gap);
                ui_fill_rect_fast((EpdRect){x, y, cw, ch}, (row + col) % 2 ? UI_GRAY_LIGHT : UI_GRAY_BLACK, fb);
                ui_draw_round_rect(fb, (EpdRect){x, y, cw, ch}, 1, 0x30);
            }
    } else {
        ui_fill_round_rect(fb, art, 9, UI_GRAY_WHITE);
        for (int i = 0; i < 3; ++i) {
            const int y = art.y + 10 + 43 * i;
            ui_fill_rect_fast((EpdRect){art.x + 10, y, 25, 34}, i == 1 ? UI_GRAY_LIGHT : UI_GRAY_BLACK, fb);
            ui_hairline(fb, y + 5, art.x + 47, 110, UI_GRAY_BLACK);
            ui_hairline(fb, y + 15, art.x + 47, 57, 0x50);
            ui_fill_rect_fast((EpdRect){art.x + 47, y + 25, art.width - 60, 3}, 0xc0, fb);
            ui_fill_rect_fast((EpdRect){art.x + 47, y + 25, 40 + 25 * i, 3}, 0x40, fb);
        }
    }
    const int title_px = ui_text_effective_px(23), detail_px = ui_text_effective_px(17);
    int x = card.x + 16, cy = card.y + 179, rx = card.x + card.width - 24;
    const char *title = shelf_style_name(style);
    int fit_px = title_px > 30 ? 30 : title_px;
    while (fit_px > 14 && ui_text_fixed_width_px(fit_px, title) > rx - 18 - x) --fit_px;
    ui_text_fixed_vc(fb, x, cy, fit_px, title, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_fixed_vc(fb, x, card.y + 207, detail_px > 22 ? 22 : detail_px,
                     style == APP_SHELF_STYLE_NOTEPAD ? "无封面 · 每页 10 本" :
                     style == APP_SHELF_STYLE_CLEAN ? "无架子 · 每页 9 本" : "含封面 · 每页 4 本", EPD_DRAW_ALIGN_LEFT, false);
    epd_draw_circle(rx, cy, 13, UI_GRAY_BLACK, fb);
    if (active) epd_fill_circle(rx, cy, 6, UI_GRAY_BLACK, fb);
}

static void draw_style_thumbnail(uint8_t *fb, int style, int top, bool titles, bool progress) {
    if (top < 242 || top + 170 >= UI_NAV_TOP) return;
    const int left = 99;
    if (style == APP_SHELF_STYLE_CLEAN) {
        // 无架九宫格：三列三行封面直接排布，不画书轨；同步示意书名与封面进度开关。
        // Clean 3x3 grid without rails; mirror the title and progress switches.
        const int cw = 72, ch = 38, gap = 8;
        const int x0 = left + (486 - (3 * cw + 2 * gap)) / 2;
        for (int row = 0; row < 3; ++row) {
            for (int col = 0; col < 3; ++col) {
                const int x = x0 + col * (cw + gap), y = top + row * (ch + gap);
                ui_fill_rect_fast((EpdRect){x, y, cw, ch}, (row + col) % 2 ? UI_GRAY_LIGHT : UI_GRAY_BLACK, fb);
                ui_draw_round_rect(fb, (EpdRect){x, y, cw, ch}, 1, 0x30);
                if (progress && row == 0 && col < 2)
                    ui_fill_rect_fast((EpdRect){x + cw - 19, y, 18, 9}, col == 0 ? UI_GRAY_BLACK : UI_GRAY_WHITE, fb);
                if (titles) ui_fill_rect_fast((EpdRect){x + 8, y + ch - 9, cw - 16, 3}, UI_GRAY_WHITE, fb);
            }
        }
        return;
    }
    for (int i = 0; i < 3; ++i) {
        int x = left + 20 + i * 155;
        EpdRect cover = {x, top, 116, 145};
        ui_fill_rect_fast(cover, i == 1 ? UI_GRAY_BLACK : i == 2 ? UI_GRAY_LIGHT : UI_GRAY_BLACK, fb);
        ui_draw_round_rect(fb, cover, 1, 0x30);
        ui_draw_round_rect(fb, (EpdRect){x + 7, top + 7, 102, 130}, 1, i == 1 ? 0xc0 : 0xe0);
        ui_hairline(fb, top + 47, x + 28, 60, i == 1 ? 0xc0 : 0xe0);
        ui_hairline(fb, top + 54, x + 39, 38, i == 1 ? 0xc0 : 0xe0);
        ui_hairline(fb, top + 111, x + 44, 28, i == 1 ? 0xc0 : 0xe0);
        // 示意封面右上角贴角圆弧签：首本阅读中、中本未读留白、末本已读。
        // Schematic flush top-right corner tabs: reading on cover 0, unread on cover 1, finished on cover 2.
        if (progress && (i == 0 || i == 2)) {
            const bool done = i == 2;
            const int x1 = x + 115, x0 = x1 - 33, y0 = top, y1 = top + 16, r = 6;
            const int cx = x0 + r, cy = y1 - r;
            const int sx = done ? x0 - 1 : x0, ey = done ? y1 + 1 : y1;
            for (int py = y0 + 1; py <= ey; ++py) {
                for (int px = sx; px < x1; ++px) {
                    const int dx = cx - px, dy = py - cy;
                    const bool in_tab = px >= x0 && py <= y1 && (px >= cx || py <= cy || dx * dx + dy * dy <= r * r + r / 2);
                    if (done) {
                        const bool in_halo = px >= x0 - 1 && py <= y1 + 1 && (px >= cx || py <= cy || dx * dx + dy * dy <= (r + 1) * (r + 1) + (r + 1) / 2);
                        if (in_tab) epd_draw_pixel(px, py, UI_GRAY_BLACK, fb);
                        else if (in_halo) epd_draw_pixel(px, py, UI_GRAY_WHITE, fb);
                    } else if (in_tab) {
                        const bool inner = px >= x0 + 1 && py <= y1 - 1 && (px >= cx || py <= cy || dx * dx + dy * dy <= (r - 1) * (r - 1) + (r - 1) / 2);
                        epd_draw_pixel(px, py, inner ? UI_GRAY_WHITE : UI_GRAY_BLACK, fb);
                    }
                }
            }
            ui_fill_rect_fast((EpdRect){x0 + 9, y0 + 8, 16, 2}, done ? UI_GRAY_WHITE : UI_GRAY_BLACK, fb);
        }
    }
    if (style == 2) {
        ui_draw_acrylic_guard(fb, (EpdRect){left, top + 129, 486, 35});

    }
    if (titles) for (int i = 0; i < 3; ++i)
        ui_fill_rect_fast((EpdRect){left + 43 + i * 155, top + 172, 70, 3}, UI_GRAY_BLACK, fb);
}

// 仅 82x82 灰阶头像，不缓存整屏或第二份字库；文件变更/拔卡会使缓存失效。
// One 82x82 gray avatar, never a full frame or second font; file changes/removal invalidate it.
static EXT_RAM_BSS_ATTR uint8_t s_avatar_pixels[82*82];
static char s_avatar_path[288];
static bool s_avatar_ready, s_avatar_pending;
static char s_main_wifi[33];
static bool s_main_wifi_saved;
// 版本行取应用描述里的版本号与 UTC 构建日期，把 __DATE__ 的 "Oct 26 2026" 排成 2026-10-26。
// The footer takes the app description's version and UTC build date, rendering __DATE__'s
// "Oct 26 2026" as 2026-10-26.
static const char *settings_version_text(void) {
    static char text[128];
    const esp_app_desc_t *desc = esp_app_get_description();
    static const char *const months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                         "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    int month = 0;
    for (int i = 0; i < 12; ++i)
        if (!strncmp(desc->date, months[i], 3)) { month = i + 1; break; }
    int day = atoi(desc->date + 4), year = atoi(desc->date + 7);
    if (month && day > 0 && year > 0)
        snprintf(text, sizeof(text), ui_tr("版本 %s · 构建 %04d-%02d-%02d"), desc->version, year, month, day);
    else
        snprintf(text, sizeof(text), ui_tr("版本 %s · 构建 %s"), desc->version, desc->date);
    return text;
}
// 系统字号最大 200% 时版本行会顶到两侧白边，按可用宽度收一级字号再画。
// At the 200% system size the footer would reach the white margins, so step the face down to fit.
static int settings_version_px(const char *text) {
    int px = ui_text_effective_px(20);
    while (px > 14 && ui_text_fixed_width_px(px, text) > 600) --px;
    return px;
}

static void draw_settings_version(uint8_t *fb, int center_y) {
    const char *text = settings_version_text();
    const int px = settings_version_px(text);
    ui_text_fixed_vc(fb, 342, center_y, px, text, EPD_DRAW_ALIGN_CENTER, false);
    // 保留必要的版权说明：本系统改编自 MOGO 1.3.6。/ Keep the required attribution: adapted from MOGO 1.3.6.
    const int credit_px = ui_text_effective_px(16);
    ui_text_fixed_vc(fb, 342, center_y + 34, credit_px, ui_tr("改编自 MOGO 1.3.6"),
                     EPD_DRAW_ALIGN_CENTER, false);
}

static void memory_size_text(char *out, size_t cap, size_t bytes) {
    if (bytes >= 1024u * 1024u)
        snprintf(out, cap, "%u.%u MB", (unsigned)(bytes / (1024u * 1024u)),
                 (unsigned)((bytes % (1024u * 1024u)) * 10u / (1024u * 1024u)));
    else
        snprintf(out, cap, "%u KB", (unsigned)((bytes + 512u) / 1024u));
}

static const char *memory_clean_state_text(mm_clean_state_t state) {
    switch (state) {
        case MM_CLEAN_REQUESTED: return "等待主循环执行";
        case MM_CLEAN_RUNNING: return "正在回收可重建缓存";
        case MM_CLEAN_DONE: return "上次清理已完成";
        case MM_CLEAN_PARTIAL: return "部分资源仍在使用";
        default: return "尚未清理";
    }
}

static bool memory_snapshot_changed(const mm_snapshot_t *left, const mm_snapshot_t *right) {
    mm_snapshot_t a = *left;
    mm_snapshot_t b = *right;
    // updated_ms 是采样时间戳，不应单独触发屏幕刷新。
    // updated_ms is a sampling timestamp, not a visible state change.
    a.updated_ms = 0;
    b.updated_ms = 0;
    return memcmp(&a, &b, sizeof(a)) != 0;
}

static void memory_pool_card(uint8_t *fb, int y, const char *title, const mm_pool_snapshot_t *pool) {
    char free_text[24], largest_text[24], minimum_text[24], used_text[24], total_text[24], summary[64];
    memory_size_text(free_text, sizeof(free_text), pool->free_bytes);
    memory_size_text(largest_text, sizeof(largest_text), pool->largest_free);
    memory_size_text(minimum_text, sizeof(minimum_text), pool->minimum_free);
    memory_size_text(used_text, sizeof(used_text), pool->used_bytes);
    memory_size_text(total_text, sizeof(total_text), pool->total);
    snprintf(summary, sizeof(summary), ui_tr("%s · 已用 %u%%"), total_text,
             pool->total ? (unsigned)((uint64_t)pool->used_bytes * 100u / pool->total) : 0);
    settings_card(fb, (EpdRect){36, y, 612, 136}, 22, UI_GRAY_WHITE, 0x70);
    ui_text_fixed_vc(fb, 60, y + 26, 25, title, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_fixed_vc(fb, 616, y + 26, 17, summary, EPD_DRAW_ALIGN_RIGHT, false);
    ui_text_fixed_vc(fb, 60, y + 76, 19, "可用", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_fixed_vc(fb, 224, y + 76, 19, free_text, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_fixed_vc(fb, 350, y + 76, 19, "最大连续", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_fixed_vc(fb, 610, y + 76, 19, largest_text, EPD_DRAW_ALIGN_RIGHT, false);
    ui_text_fixed_vc(fb, 60, y + 112, 17, "历史最低", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_fixed_vc(fb, 224, y + 112, 17, minimum_text, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_fixed_vc(fb, 350, y + 112, 17, "已用", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_fixed_vc(fb, 610, y + 112, 17, used_text, EPD_DRAW_ALIGN_RIGHT, false);
}

static display_rect_t memory_area_hint(app_ctx_t *ctx) {
    (void)ctx;
    return display_rect_from_epd((EpdRect){0, 218, UI_LOCK_WIDTH, UI_NAV_REFRESH_END - 218});
}

static void memory_render_content(uint8_t *fb) {
    ui_fill_rect_fast((EpdRect){0, 218, UI_LOCK_WIDTH, UI_NAV_REFRESH_END - 218}, UI_GRAY_WHITE, fb);
    ui_text_fixed_vc(fb, 36, 232, 19, "实时采样 500ms · 屏幕按变化更新", EPD_DRAW_ALIGN_LEFT, false);
    memory_pool_card(fb, 260, "内部 RAM", &s_memory_snapshot.pool[MM_POOL_INTERNAL]);
    memory_pool_card(fb, 404, "PSRAM", &s_memory_snapshot.pool[MM_POOL_PSRAM]);
    ui_text_fixed_vc(fb, 36, 578, 19, s_memory_snapshot.inventory_partial
        ? "可归属资源 · 繁忙项稍后重试" : "可归属资源 · 含常驻内存与缓存", EPD_DRAW_ALIGN_LEFT, false);
    settings_card(fb, (EpdRect){36, 600, 612, 252}, 22, UI_GRAY_WHITE, 0x70);
    for (int i = 0; i < MM_OWNER_COUNT; ++i) {
        const int y = 630 + i * 40;
        char value[24];
        const size_t bytes = s_memory_snapshot.owner[i].internal_bytes + s_memory_snapshot.owner[i].psram_bytes;
        memory_size_text(value, sizeof(value), bytes);
        ui_text_fixed_vc(fb, 64, y, 20, mm_owner_name((mm_owner_t)i), EPD_DRAW_ALIGN_LEFT, false);
        ui_text_fixed_vc(fb, 594, y, 20, value, EPD_DRAW_ALIGN_RIGHT, false);
        if (i + 1 < MM_OWNER_COUNT) settings_divider(fb, y + 20, 64, 530);
    }
    ui_draw_button(fb, (EpdRect){36, 882, 612, 76}, "一键清理可重建内存",
        s_memory_snapshot.clean_state == MM_CLEAN_RUNNING || s_memory_snapshot.clean_state == MM_CLEAN_REQUESTED);
    char status[96];
    snprintf(status, sizeof(status), ui_tr("%s · 第 %u 次"), memory_clean_state_text(s_memory_snapshot.clean_state),
             (unsigned)s_memory_snapshot.clean_request_id);
    ui_text_fixed_vc(fb, 342, 990, 20, status, EPD_DRAW_ALIGN_CENTER, false);
    char released[24], released_status[96];
    memory_size_text(released, sizeof(released), s_memory_report.released_internal + s_memory_report.released_psram);
    snprintf(released_status, sizeof(released_status), ui_tr("可用净增 %s（内部 %u KB · PSRAM %u KB）"),
             released, (unsigned)(s_memory_report.released_internal / 1024u),
             (unsigned)(s_memory_report.released_psram / 1024u));
    ui_text_fixed_vc(fb, 342, 1027, 17, released_status, EPD_DRAW_ALIGN_CENTER, false);
    snprintf(status, sizeof(status), ui_tr("%s · 分配未通过 %u 次"),
             s_memory_snapshot.pressure ? ui_tr("内存紧张，自动清理已启用") : ui_tr("内存正常，自动监测中"),
             (unsigned)s_memory_snapshot.allocation_failures);
    ui_text_fixed_vc(fb, 342, 1070, 17, status, EPD_DRAW_ALIGN_CENTER, false);
}

enum { QUICK_SETTINGS_TOP = 244, QUICK_SETTINGS_ROW_H = 70 };
static void quick_settings_render(uint8_t *fb) {
    static const char *const labels[APP_QUICK_ITEM_COUNT] = {
        "WiFi", "蓝牙", "全屏刷新", "前光", "移动网络", "旋转锁定", "触摸震动", "内存清理", "锁屏", "截屏"};
    const app_quick_layout_t *layout = app_settings_quick_layout();
    back_header(fb, "快捷栏管理");
    char summary[32];
    snprintf(summary, sizeof(summary), ui_tr("已选 %u / %u"), layout->count, APP_QUICK_MAX_VISIBLE);
    ui_text_box(fb, (EpdRect){50, 198, 220, 36}, 21, summary, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){276, 198, 358, 36}, 20,
                s_quick_notice[0] ? s_quick_notice : "点按开关 · 箭头排序", EPD_DRAW_ALIGN_RIGHT, false);
    ios_card(fb, (EpdRect){36, QUICK_SETTINGS_TOP, 612, APP_QUICK_ITEM_COUNT * QUICK_SETTINGS_ROW_H},
             SETTINGS_IOS_CARD_RADIUS);
    for (unsigned i = 0; i < APP_QUICK_ITEM_COUNT; ++i) {
        const int y = QUICK_SETTINGS_TOP + (int)i * QUICK_SETTINGS_ROW_H;
        const int cy = y + QUICK_SETTINGS_ROW_H / 2;
        const bool visible = i < layout->count;
        if (i) ios_divider(fb, y, 112, 516);
        if (visible) {
            epd_fill_circle(76, cy, 15, UI_GRAY_BLACK, fb);
            ui_draw_icon(fb, 76, cy, 20, UI_ICON_CHECK, UI_GRAY_WHITE);
        } else {
            epd_draw_circle(76, cy, 15, 0x90, fb);
        }
        ui_text_fixed_vc(fb, 112, cy, 25, labels[layout->order[i]], EPD_DRAW_ALIGN_LEFT, false);
        char position[24];
        if (visible) snprintf(position, sizeof(position), "%u-%u", i / 4 + 1, i % 4 + 1);
        else snprintf(position, sizeof(position), "%s", ui_tr("隐藏"));
        ui_text_fixed_vc(fb, 426, cy, 20, position, EPD_DRAW_ALIGN_CENTER, false);
        ui_draw_icon(fb, 516, cy, 28, UI_ICON_CHEVRON_UP, visible && i > 0 ? UI_GRAY_BLACK : 0xC0);
        ui_draw_icon(fb, 596, cy, 28, UI_ICON_CHEVRON_DOWN, visible && i + 1 < layout->count ? UI_GRAY_BLACK : 0xC0);
    }
    ios_pill_button(fb, (EpdRect){36, 976, 612, 68}, "恢复默认", false);
}

static app_redraw_t quick_settings_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
    int tab = ui_nav_hit(ev->x0, ev->y0);
    if (tab >= 0) { ui_nav_request(ctx, tab); return APP_REDRAW_NONE; }
    if (ev->y0 < 190) {
        s_page = SETTINGS_MAIN;
        settings_prepare_profile();
        return APP_REDRAW_PAGE;
    }
    app_quick_layout_t layout = *app_settings_quick_layout();
    s_quick_notice[0] = 0;
    if (ui_rect_hit((EpdRect){36, 976, 612, 68}, ev->x0, ev->y0)) {
        layout = (app_quick_layout_t)APP_QUICK_LAYOUT_DEFAULT;
    } else {
        if (ev->x0 < 36 || ev->x0 >= 648 || ev->y0 < QUICK_SETTINGS_TOP ||
            ev->y0 >= QUICK_SETTINGS_TOP + APP_QUICK_ITEM_COUNT * QUICK_SETTINGS_ROW_H)
            return APP_REDRAW_NONE;
        unsigned index = (ev->y0 - QUICK_SETTINGS_TOP) / QUICK_SETTINGS_ROW_H;
        uint8_t item = layout.order[index];
        if (ev->x0 >= 476) {
            int next = (int)index + (ev->x0 < 556 ? -1 : 1);
            if (index >= layout.count || next < 0 || next >= layout.count) return APP_REDRAW_NONE;
            layout.order[index] = layout.order[next];
            layout.order[next] = item;
        } else if (index < layout.count) {
            memmove(&layout.order[index], &layout.order[index + 1], layout.count - index - 1);
            layout.order[--layout.count] = item;
        } else {
            if (layout.count == APP_QUICK_MAX_VISIBLE) {
                snprintf(s_quick_notice, sizeof(s_quick_notice), ui_tr("最多显示八个按钮，请先隐藏一个"));
                return APP_REDRAW_PAGE;
            }
            memmove(&layout.order[layout.count + 1], &layout.order[layout.count], index - layout.count);
            layout.order[layout.count++] = item;
        }
    }
    if (!app_settings_set_quick_layout(&layout))
        snprintf(s_quick_notice, sizeof(s_quick_notice), ui_tr("保存失败，请重试"));
    return APP_REDRAW_PAGE;
}

static const struct {
    device_power_charge_current_t current;
    const char *name;
    const char *rating;
} s_charge_choices[] = {
    {DEVICE_POWER_CHARGE_0_5A, "慢速充电", "0.5 A"},
    {DEVICE_POWER_CHARGE_1A, "日常充电", "1 A · 默认"},
    {DEVICE_POWER_CHARGE_1_5A, "快速充电", "1.5 A"},
};

static EpdRect charge_choice_rect(unsigned index) {
    return (EpdRect){36, 396 + (int)index * 116, 612, 116};
}

static const char *charge_current_label(unsigned current) {
    for (unsigned i = 0; i < sizeof(s_charge_choices) / sizeof(s_charge_choices[0]); ++i) {
        if (current == s_charge_choices[i].current) return s_charge_choices[i].name;
    }
    return "暂不可用";
}

/* ---- 系统日志直传 / Diagnostic upload ---- */
static void upload_reset(void) {
    s_upload_open = false;
    s_upload = (log_upload_view_t){0};
    (void)log_upload_last(s_last_code);
}

static const char *upload_label(log_upload_state_t phase) {
    switch (phase) {
        case LOG_UPLOAD_IDLE: return "上传至官网";
        case LOG_UPLOAD_PREPARING: return "正在准备日志";
        case LOG_UPLOAD_CONNECTING: return "正在连接网络";
        case LOG_UPLOAD_ASK_4G: return "使用 4G 上传？";
        case LOG_UPLOAD_SENDING: return "正在上传";
        case LOG_UPLOAD_DONE: return "上传成功";
        case LOG_UPLOAD_CANCELLED: return "已取消上传";
        case LOG_UPLOAD_NO_CARD: return "请检查 TF 卡和日志文件";
        case LOG_UPLOAD_NO_SPACE: return "空间不足，无法准备上传";
        case LOG_UPLOAD_BUSY: return "设备正忙，请稍后重试";
        case LOG_UPLOAD_USB: return "请先结束 USB 读卡";
        case LOG_UPLOAD_TRANSFER: return "请先结束 Wi-Fi 传书";
        case LOG_UPLOAD_OTA: return "请等待系统更新任务结束";
        case LOG_UPLOAD_BLUETOOTH: return "翻页器正在使用，请先关闭蓝牙";
        case LOG_UPLOAD_NO_MEMORY: return "内存不足，请稍后重试";
        case LOG_UPLOAD_WIFI: return "请先连接 Wi-Fi";
        case LOG_UPLOAD_SERVER: return "上传服务暂不可用，请稍后重试";
        case LOG_UPLOAD_LIMIT: return "上传过于频繁，请稍后重试";
        case LOG_UPLOAD_INVALID: return "日志校验失败，请重新上传";
        default: return "上传失败，请检查网络后重试";
    }
}

static void upload_text(uint8_t *fb, int y, int px, const char *text) {
    ui_text_box(fb, (EpdRect){50, y, 584, 58}, px, text, EPD_DRAW_ALIGN_CENTER, false);
}

static void upload_progress(uint8_t *fb) {
    char text[80];
    unsigned percent = s_upload.size ? (unsigned)((uint64_t)s_upload.sent * 100 / s_upload.size) : 0;
    ui_fill_rect_fast(s_upload_area, UI_GRAY_WHITE, fb);
    ui_fill_rect_fast((EpdRect){62, 466, 560, 14}, UI_GRAY_BLACK, fb);
    ui_fill_rect_fast((EpdRect){64, 468, 556, 10}, UI_GRAY_WHITE, fb);
    if (percent) ui_fill_rect_fast((EpdRect){64, 468, (int)(556 * percent / 100), 10}, UI_GRAY_BLACK, fb);
    snprintf(text, sizeof(text), "%u%%    %.2f / %.2f MB", percent,
             s_upload.sent / 1048576.0, s_upload.size / 1048576.0);
    upload_text(fb, 500, 26, text);
}

static void upload_render(uint8_t *fb) {
    back_header(fb, "上传系统日志");
    const log_upload_state_t state = s_upload.state;
    upload_text(fb, 228, 32, upload_label(state));
    char size[40];
    if (s_upload.size >= 1048576) snprintf(size, sizeof(size), "%.2f MB", s_upload.size / 1048576.0);
    else snprintf(size, sizeof(size), "%lu KB", (unsigned long)((s_upload.size + 1023) / 1024));
    if (state == LOG_UPLOAD_IDLE) {
        ios_card(fb, (EpdRect){36, 310, 612, 280}, SETTINGS_IOS_CARD_RADIUS);
        settings_pair(fb, (EpdRect){62, 316, 560, 64}, 23, "日志大小", 23, size);
        settings_pair(fb, (EpdRect){62, 384, 560, 64}, 23, "固件版本", 23, esp_app_get_description()->version);
        settings_pair(fb, (EpdRect){62, 452, 560, 64}, 23, "联网方式", 23, s_upload_route);
        settings_pair(fb, (EpdRect){62, 520, 560, 64}, 23, "保存期限", 23, "30 天");
        upload_text(fb, 604, 21, "用于排障，可能包含运行信息、书名和路径");
        upload_text(fb, 662, 21, "上传前遮盖已知密码、令牌及网络标识");
        upload_text(fb, 720, 21, "仅超级管理员可查看，到期自动删除");
        ios_pill_button(fb, s_upload_yes, "确认上传", true);
    } else if (state == LOG_UPLOAD_ASK_4G) {
        upload_text(fb, 392, 38, size);
        upload_text(fb, 510, 24, "将消耗移动流量，是否继续？");
        ios_pill_button(fb, s_upload_4g, "允许本次使用 4G", true);
    } else if (state == LOG_UPLOAD_DONE) {
        upload_text(fb, 356, 24, "请将编号发送给协助排查的人员");
        ios_card(fb, (EpdRect){36, 460, 612, 150}, SETTINGS_IOS_CARD_RADIUS);
        upload_text(fb, 506, 46, s_upload.code);
        upload_text(fb, 660, 22, "官网保留 30 天，本地日志仍保留");
    } else if (state == LOG_UPLOAD_SENDING) {
        upload_progress(fb);
        upload_text(fb, 610, 23, "请保持网络连接");
    }
    ios_pill_button(fb, s_upload_no, state >= LOG_UPLOAD_DONE ? "完成" : "取消", false);
    ui_nav_draw(fb, 3);
}

static app_redraw_t upload_close(void) {
    if (!log_upload_quiesce(0)) return APP_REDRAW_NONE;
    upload_reset();
    return APP_REDRAW_PAGE;
}

static app_redraw_t upload_touch(int x, int y) {
    if (y < 190 || ui_rect_hit(s_upload_no, x, y)) return upload_close();
    if (s_upload.state == LOG_UPLOAD_IDLE && ui_rect_hit(s_upload_yes, x, y)) {
        s_upload.state = log_upload_start();
        return APP_REDRAW_PAGE;
    }
    if (s_upload.state == LOG_UPLOAD_ASK_4G && ui_rect_hit(s_upload_4g, x, y)) {
        log_upload_allow_cellular();
        return APP_REDRAW_NONE;
    }
    return APP_REDRAW_NONE;
}

static app_redraw_t upload_tick(app_ctx_t *ctx) {
    if (s_upload.state == LOG_UPLOAD_IDLE || s_upload.state >= LOG_UPLOAD_DONE) return APP_REDRAW_NONE;
    log_upload_view_t next = log_upload_view();
    if (next.state != s_upload.state) {
        s_upload = next;
        s_upload_painted_ms = ctx->now_ms;
        return APP_REDRAW_PAGE;
    }
    if (next.state == LOG_UPLOAD_SENDING && ctx->now_ms - s_upload_painted_ms >= 1200 &&
        next.sent > s_upload.sent && (next.sent == next.size || next.sent - s_upload.sent >= next.size / 20)) {
        s_upload = next;
        s_upload_painted_ms = ctx->now_ms;
        upload_progress(ctx->fb);
        return APP_REDRAW_AREA;
    }
    return APP_REDRAW_NONE;
}

static void power_log_enter(int64_t now_ms) {
    upload_reset();
    s_syslog_clear_confirm = false;
    s_notice[0] = 0;
    system_log_refresh_sizes();
    system_log_get_status(&s_syslog_ui);
    s_syslog_next_ms = now_ms + 2000;

    // 进入时读取 CloudZao 绑定使用的 Wi-Fi STA MAC；绘制只用缓存。
    // Read the Wi-Fi STA MAC used by CloudZao pairing on entry; rendering only uses the cache.
    uint8_t mac[6];
    s_power_log_mac[0] = 0;
    if (esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK) {
        snprintf(s_power_log_mac, sizeof(s_power_log_mac), "%02X:%02X:%02X:%02X:%02X:%02X",
                 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    }
}

static void power_log_render(uint8_t *fb) {
    if (s_upload_open) { upload_render(fb); return; }
    back_header(fb, "日志调试");
    ios_section_label(fb, 206, "系统日志");
    const int sys_card_h = s_syslog_toggle_rect.height + 94 + s_syslog_upload_rect.height + s_syslog_clear_rect.height;
    ios_card(fb, (EpdRect){36, s_syslog_toggle_rect.y, 612, sys_card_h}, SETTINGS_IOS_CARD_RADIUS);
    ui_text_box(fb, (EpdRect){62, s_syslog_toggle_rect.y + 12, 468, 46}, 26, "写入系统日志", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){62, s_syslog_toggle_rect.y + 60, 468, 40}, 19, "记录重启、刷新与字体异常", EPD_DRAW_ALIGN_LEFT, false);
    ios_toggle_track(fb, (EpdRect){546, s_syslog_toggle_rect.y + 35, 76, 44}, app_settings_sys_log());

    const int info_y = s_syslog_toggle_rect.y + s_syslog_toggle_rect.height;
    ios_divider(fb, info_y, 62, 560);
    if (!s_syslog_ui.sd_ready) {
        ui_text_box(fb, (EpdRect){62, info_y + 12, 560, 34}, 22, "TF 卡未挂载", EPD_DRAW_ALIGN_LEFT, false);
    } else {
        char stats[96];
        const uint64_t total_bytes = (uint64_t)s_syslog_ui.current_bytes + (uint64_t)s_syslog_ui.backup_bytes;
        if (total_bytes >= 1024ULL * 1024ULL) {
            snprintf(stats, sizeof(stats), ui_tr("日志占用 %.1f MB · 已写 %lu 行"),
                     (double)total_bytes / (1024.0 * 1024.0), (unsigned long)s_syslog_ui.written_lines);
        } else {
            snprintf(stats, sizeof(stats), ui_tr("日志占用 %lu KB · 已写 %lu 行"),
                     (unsigned long)((total_bytes + 1023ULL) / 1024ULL),
                     (unsigned long)s_syslog_ui.written_lines);
        }
        ui_text_box(fb, (EpdRect){62, info_y + 12, 560, 34}, 22, stats, EPD_DRAW_ALIGN_LEFT, false);
    }
    if (s_syslog_ui.dropped_lines > 0 || s_syslog_ui.io_errors > 0) {
        char warn[96];
        snprintf(warn, sizeof(warn), ui_tr("跳过 %lu · 写入失败 %lu"),
                 (unsigned long)(s_syslog_ui.dropped_lines + s_syslog_ui.dropped_critical),
                 (unsigned long)s_syslog_ui.io_errors);
        ui_text_box(fb, (EpdRect){62, info_y + 50, 560, 32}, 20, warn, EPD_DRAW_ALIGN_LEFT, false);
    } else {
        ui_text_box(fb, (EpdRect){62, info_y + 50, 560, 32}, 20, "/logs/sys.log · 上限 8 MB", EPD_DRAW_ALIGN_LEFT, false);
    }
    ios_divider(fb, s_syslog_upload_rect.y, 62, 560);
    ui_text_box(fb, (EpdRect){62, s_syslog_upload_rect.y + 10, 560, 58}, 25, "上传系统日志", EPD_DRAW_ALIGN_CENTER, false);
    ios_divider(fb, s_syslog_clear_rect.y, 62, 560);
    ui_text_box(fb, (EpdRect){62, s_syslog_clear_rect.y + 10, 560, s_syslog_clear_rect.height - 20},
                24, s_syslog_clear_confirm ? "再次点击确认清空" : "清空系统日志", EPD_DRAW_ALIGN_CENTER, false);

    if (s_notice[0])
        ui_text_box(fb, (EpdRect){50, 622, 584, 36}, 21, s_notice, EPD_DRAW_ALIGN_LEFT, false);

    ios_section_label(fb, 672, "电量日志");
    ios_card(fb, s_battlog_toggle_rect, SETTINGS_IOS_CARD_RADIUS);
    ui_text_box(fb, (EpdRect){62, s_battlog_toggle_rect.y + 12, 468, 46}, 26, "写入 batt.log", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){62, s_battlog_toggle_rect.y + 60, 468, 40}, 19, "每分钟记录电压与充电状态", EPD_DRAW_ALIGN_LEFT, false);
    ios_toggle_track(fb, (EpdRect){546, s_battlog_toggle_rect.y + 35, 76, 44}, app_settings_batt_log());

    ios_section_label(fb, 852, "设备标识");
    ios_card(fb, (EpdRect){36, 890, 612, 80}, SETTINGS_IOS_CARD_RADIUS);
    settings_pair(fb, (EpdRect){62, 896, 560, 68}, 24, "Wi-Fi MAC", 21,
                  s_power_log_mac[0] ? s_power_log_mac : ui_tr("暂不可用"));
    if (s_last_code[0]) settings_pair(fb, (EpdRect){62, 980, 560, 68}, 22, "最近上传编号", 24, s_last_code);
    ui_nav_draw(fb, 3);
}

static app_redraw_t power_log_touch(int x, int y) {
    if (ui_rect_hit(s_syslog_toggle_rect, x, y)) {
        s_syslog_clear_confirm = false;
        s_notice[0] = 0;
        app_settings_set_sys_log(!app_settings_sys_log());
        system_log_refresh_sizes();
        system_log_get_status(&s_syslog_ui);
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit(s_syslog_upload_rect, x, y)) {
        s_syslog_clear_confirm = false;
        s_notice[0] = 0;
        const uint32_t bytes = s_syslog_ui.current_bytes + s_syslog_ui.backup_bytes;
        if (!s_syslog_ui.sd_ready || !bytes) {
            snprintf(s_notice, sizeof(s_notice), "%s", ui_tr(!s_syslog_ui.sd_ready ? "TF 卡未挂载" : "暂无系统日志，请先开启记录"));
        } else {
            s_upload = (log_upload_view_t){.size = bytes};
            s_upload_open = true;
            network_route_t route = network_service_route();
            s_upload_route = route == NETWORK_ROUTE_CELLULAR ? "4G" : route == NETWORK_ROUTE_WIFI ? "Wi-Fi" : "Wi-Fi 优先";
        }
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit(s_syslog_clear_rect, x, y)) {
        if (!s_syslog_ui.sd_ready) {
            s_syslog_clear_confirm = false;
            snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("TF 卡未挂载"));
            return APP_REDRAW_PAGE;
        }
        if (!s_syslog_clear_confirm) {
            s_syslog_clear_confirm = true;
            s_notice[0] = 0;
            return APP_REDRAW_PAGE;
        }
        s_syslog_clear_confirm = false;
        const bool ok = system_log_clear();
        system_log_refresh_sizes();
        system_log_get_status(&s_syslog_ui);
        snprintf(s_notice, sizeof(s_notice), "%s", ui_tr(ok ? "系统日志已清空" : "清空失败，请检查 TF 卡"));
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit(s_battlog_toggle_rect, x, y)) {
        s_syslog_clear_confirm = false;
        s_notice[0] = 0;
        app_settings_set_batt_log(!app_settings_batt_log());
        return APP_REDRAW_PAGE;
    }
    if (s_syslog_clear_confirm) {
        s_syslog_clear_confirm = false;
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}

static void charge_current_render(uint8_t *fb) {
    back_header(fb, "充电档位");
    const unsigned current = device_power_charge_current();

    // 顶部白底摘要卡只标档位，不模拟电量或充电进度。/ The top white summary card shows only the profile, not charge progress.
    ios_card(fb, (EpdRect){36, 208, 612, 124}, SETTINGS_IOS_CARD_RADIUS);
    ui_text_box(fb, (EpdRect){62, 224, 440, 34}, 21, "当前档位", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){62, 260, 440, 58}, 40, charge_current_label(current), EPD_DRAW_ALIGN_LEFT, false);
    ui_fill_round_rect_raw(fb, (EpdRect){556, 240, 60, 60}, 16, SETTINGS_IOS_BADGE_FILL);
    ui_draw_icon(fb, 586, 270, 32, UI_ICON_ZAP, SETTINGS_ICON_INK);

    ios_section_label(fb, 358, "充电档位");
    const unsigned count = (unsigned)(sizeof(s_charge_choices) / sizeof(s_charge_choices[0]));
    ios_card(fb, (EpdRect){36, 396, 612, (int)count * 116}, SETTINGS_IOS_CARD_RADIUS);
    for (unsigned i = 0; i < count; ++i) {
        const EpdRect box = charge_choice_rect(i);
        const bool active = current && current == s_charge_choices[i].current;
        if (i) ios_divider(fb, box.y, 62, 560);
        ui_text_box(fb, (EpdRect){62, box.y + 18, 490, 44}, 30, s_charge_choices[i].name,
                    EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){62, box.y + 66, 490, 36}, 21, s_charge_choices[i].rating,
                    EPD_DRAW_ALIGN_LEFT, false);
        if (active) ui_draw_icon(fb, 606, box.y + box.height / 2, 28, UI_ICON_CHECK, UI_GRAY_BLACK);
    }

    const int footer_y = charge_choice_rect(count - 1).y + 116 + 24;
    const char *notice = !current ? "重启设备后再试" :
        s_notice[0] ? s_notice : "点按卡片切换，重启后保留";
    ui_text_box(fb, (EpdRect){50, footer_y, 584, 44}, 23, notice, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){50, footer_y + 52, 584, 42}, 21, "实际速度受充电器、线材和电量影响。",
                EPD_DRAW_ALIGN_LEFT, false);
    ui_nav_draw(fb, 3);
}

static app_redraw_t charge_current_touch(int x, int y) {
    const unsigned current = device_power_charge_current();
    if (!current) return APP_REDRAW_NONE;
    for (unsigned i = 0; i < sizeof(s_charge_choices) / sizeof(s_charge_choices[0]); ++i) {
        if (!ui_rect_hit(charge_choice_rect(i), x, y)) continue;
        if (current == s_charge_choices[i].current) return APP_REDRAW_NONE;
        const esp_err_t err = device_power_set_charge_current(s_charge_choices[i].current);
        snprintf(s_notice, sizeof(s_notice), "%s", err == ESP_OK ? "" : ui_tr("未能切换，请重试"));
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}

static void batt_calibration_render(uint8_t *fb) {
    device_power_batt_calibration_status_t status;
    device_power_get_batt_calibration(&status);
    back_header(fb, "自动电量校准(beta)");
    setting_toggle(fb, 212, "自动电量校准(beta)", "按本机放电学习", status.enabled);
    ios_section_label(fb, 362, "学习状态");
    ios_card(fb, (EpdRect){36, 400, 612, 164}, SETTINGS_IOS_CARD_RADIUS);
    const char *state_label = status.applied ? "已应用部分校准" :
        !status.enabled ? "已停止" : status.sampled_bins ? "学习中" : "等待样本";
    settings_pair(fb, (EpdRect){62, 406, 560, 70}, 25, "当前状态", 21, state_label);
    ios_divider(fb, 482, 62, 560);
    char coverage[64];
    snprintf(coverage, sizeof(coverage), ui_tr("%u / %u（可信 %u）"),
             (unsigned)status.sampled_bins, (unsigned)status.total_bins, (unsigned)status.trusted_bins);
    settings_pair(fb, (EpdRect){62, 488, 560, 70}, 25, "样本覆盖", 21, coverage);
    ui_text_box(fb, (EpdRect){50, 586, 584, 38}, 21,
                !status.enabled ? "停止学习后已有校准继续生效" : "正常充放电即可自动学习",
                EPD_DRAW_ALIGN_LEFT, false);
    ios_pill_button(fb, (EpdRect){36, 654, 612, 78},
                    s_batt_calibration_confirm ? "确认重置校准" : "重置校准", s_batt_calibration_confirm);
    if (s_notice[0] || status.save_error)
        ui_text_box(fb, (EpdRect){50, 756, 584, 48}, 22,
                    status.save_error ? "校准保存失败，请重试" : s_notice, EPD_DRAW_ALIGN_LEFT, false);
    ui_nav_draw(fb, 3);
}

static app_redraw_t batt_calibration_touch(int x, int y) {
    if (ui_rect_hit((EpdRect){36, 212, 612, 122}, x, y)) {
        device_power_batt_calibration_status_t status;
        device_power_get_batt_calibration(&status);
        const esp_err_t err = device_power_set_batt_calibration(!status.enabled);
        s_batt_calibration_confirm = false;
        snprintf(s_notice, sizeof(s_notice), "%s", err == ESP_OK ?
                 (status.enabled ? ui_tr("已停止，已有校准继续生效") : ui_tr("已开启，等待放电样本")) : ui_tr("开关保存失败，请重试"));
        device_power_get_batt_calibration(&s_batt_calibration_status);
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit((EpdRect){36, 654, 612, 78}, x, y)) {
        if (!s_batt_calibration_confirm) {
            s_batt_calibration_confirm = true;
            s_notice[0] = 0;
        } else {
            const esp_err_t err = device_power_reset_batt_calibration();
            s_batt_calibration_confirm = false;
            snprintf(s_notice, sizeof(s_notice), "%s", err == ESP_OK ?
                     ui_tr("已恢复系统曲线，学习开关保持不变") : ui_tr("重置未完整保存，请重试"));
            device_power_get_batt_calibration(&s_batt_calibration_status);
        }
        return APP_REDRAW_PAGE;
    }
    if (s_batt_calibration_confirm) {
        s_batt_calibration_confirm = false;
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}

static EpdRect gesture_width_rect(int index) { return (EpdRect){64 + 186 * index, 428, 184, 52}; }
static void draw_gestures(uint8_t *fb) {
    bool enabled = app_settings_gestures();
    back_header(fb, "手势操作");
    ios_card(fb, (EpdRect){36, 212, 612, 122}, SETTINGS_IOS_CARD_RADIUS);
    ui_text_box(fb, (EpdRect){62, 224, 468, 48}, 27, "手势操作", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){62, 274, 468, 44}, 20, "从两侧边缘向内滑动返回", EPD_DRAW_ALIGN_LEFT, false);
    ios_toggle_track(fb, (EpdRect){546, 251, 76, 44}, enabled);

    ios_section_label(fb, 362, "边缘宽度");
    ios_card(fb, (EpdRect){36, 400, 612, 192}, SETTINGS_IOS_CARD_RADIUS);
    const EpdRect seg_track = {60, 424, 564, 60};
    ui_fill_round_rect_raw(fb, seg_track, 18, SETTINGS_IOS_TRACK_FILL);
    ui_draw_round_rect_raw(fb, seg_track, 18, SETTINGS_IOS_TRACK_EDGE);
    const char *const widths[] = {"窄", "标准", "宽"};
    int seg_px = ui_text_effective_px(24);
    for (int i = 0; i < 3; ++i) {
        int fit = ui_text_fit_px(seg_px, 168, 42, widths[i]);
        if (fit > 0 && fit < seg_px) seg_px = fit;
    }
    for (int i = 0; i < 3; ++i) {
        const EpdRect r = gesture_width_rect(i);
        const bool active = enabled && app_settings_gesture_width() == (unsigned)i;
        if (active) ui_fill_round_rect_raw(fb, r, 14, UI_GRAY_BLACK);
        ui_text_title_ink_vc(fb, r.x + r.width / 2, r.y + r.height / 2, seg_px, widths[i],
                             NULL, EPD_DRAW_ALIGN_CENTER,
                             active ? UI_INK_WHITE : (enabled ? 4 : 8),
                             active ? UI_INK_BLACK : (SETTINGS_IOS_TRACK_FILL >> 4));
    }
    // 按实际屏宽比例标出双侧起手区；只在设置改变时重画。/ Show both edge zones to scale, with no tracking refresh.
    const int edge = 564 * app_settings_gesture_edge_px() / 684;
    const EpdRect strip = {60, 506, 564, 60};
    ui_fill_round_rect_raw(fb, strip, 14, UI_GRAY_WHITE);
    if (enabled) {
        ui_fill_rect_fast((EpdRect){strip.x + 2, strip.y + 2, edge - 2, strip.height - 4}, 0xc0, fb);
        ui_fill_rect_fast((EpdRect){strip.x + strip.width - edge, strip.y + 2, edge - 2, strip.height - 4}, 0xc0, fb);
        ui_draw_icon(fb, strip.x + edge / 2, strip.y + strip.height / 2, 24, UI_ICON_CHEVRON_RIGHT, UI_GRAY_BLACK);
        ui_draw_icon(fb, strip.x + strip.width - edge / 2, strip.y + strip.height / 2, 24, UI_ICON_CHEVRON_LEFT, UI_GRAY_BLACK);
    }
    ui_draw_round_rect_raw(fb, strip, 14, enabled ? 0x80 : 0xc0);
    ui_text_box(fb, (EpdRect){strip.x + edge + 8, strip.y + 10, strip.width - 2 * edge - 16, 40},
                20, "当前两侧热区示意", EPD_DRAW_ALIGN_CENTER, false);

    ios_section_label(fb, 620, "手势说明");
    ios_card(fb, (EpdRect){36, 658, 612, 148}, SETTINGS_IOS_CARD_RADIUS);
    ui_text_box(fb, (EpdRect){62, 670, 560, 50}, 24, "边缘向内滑：返回上一级", EPD_DRAW_ALIGN_LEFT, false);
    ios_divider(fb, 732, 62, 560);
    ui_text_box(fb, (EpdRect){62, 744, 560, 50}, 24, "设置页内部横滑：循环切换分页", EPD_DRAW_ALIGN_LEFT, false);
    if (s_notice[0]) ui_text_box(fb, (EpdRect){50, 836, 584, 56}, 23, s_notice, EPD_DRAW_ALIGN_LEFT, false);
    ui_nav_draw(fb, 3);
}
static const EpdRect recovery_entry = {36, 564, 612, 86};
static const EpdRect recovery_cancel = {36, 710, 612, 76};
static const EpdRect recovery_accept = {36, 830, 612, 76};

static void recovery_check(void) {
    book_recovery_result_t r = book_store_recover(BOOK_RECOVERY_CHECK);
    const char *message = r == BOOK_RECOVERY_READY || r == BOOK_RECOVERY_BLANK ? "" :
        r == BOOK_RECOVERY_UNMOUNTABLE ? "机内阅读存储无法挂载" :
        r == BOOK_RECOVERY_LAYOUT ? "分区布局不匹配，已停止" : "机内存储检查失败，请稍后重试";
    snprintf(s_notice, sizeof(s_notice), "%s", ui_tr(message));
}

static void recovery_begin_automatic(bool return_to_origin) {
    s_page = SETTINGS_CONFIG;
    s_recovery_automatic = true;
    s_recovery_return = return_to_origin;
    s_recovery_confirm_visible = false;
    s_config_confirm = s_config_save_confirm = false;
    s_recovery = RECOVERY_CONFIRM;
    s_notice[0] = 0;
}

void app_device_settings_offer_storage_rebuild(bool already_in_settings) {
    if (already_in_settings) recovery_begin_automatic(false);
    else s_enter_page = SETTINGS_CONFIG;
}

static app_redraw_t recovery_dismiss(app_ctx_t *ctx) {
    s_recovery = RECOVERY_IDLE;
    if (!s_recovery_automatic) return APP_REDRAW_PAGE;
    s_recovery_automatic = false;
    s_page = SETTINGS_MAIN;
    s_notice[0] = 0;
    if (s_recovery_return) {
        s_recovery_return = false;
        ctx->request_return = true;
        return APP_REDRAW_NONE;
    }
    return APP_REDRAW_PAGE;
}

static void recovery_interrupt(void) {
    if (s_recovery != RECOVERY_CONFIRM && s_recovery != RECOVERY_PENDING) return;
    s_recovery = s_recovery_automatic ? RECOVERY_RESULT : RECOVERY_IDLE;
    if (s_recovery_automatic) snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("已取消"));
}

static void recovery_render(uint8_t *fb) {
    back_header(fb, "重建机内阅读存储");
    if (s_recovery_automatic)
        settings_card(fb, (EpdRect){24, 270, 636, 666}, 22, UI_GRAY_WHITE, 0x58);
    if (s_recovery == RECOVERY_RESULT) {
        ui_text_box(fb, (EpdRect){42, 426, 600, 146}, 24, s_notice, EPD_DRAW_ALIGN_CENTER, false);
        ui_draw_button(fb, recovery_cancel, "返回", true);
        return;
    }
    if (s_recovery == RECOVERY_PENDING) {
        ui_text_box(fb, (EpdRect){36,455,612,72}, 26, "正在检查并重建，请勿断电", EPD_DRAW_ALIGN_CENTER, false);
        return;
    }
    if (s_recovery_automatic)
        ui_text_box(fb, (EpdRect){42, 294, 600, 60}, 26, "机内阅读存储无法挂载", EPD_DRAW_ALIGN_CENTER, false);
    const char *lines[] = {"仅重建无法挂载的机内存储。", "将永久删除机内书籍、手账和分类。", "TF 卡里的书不会删除，但阅读进度会丢失。",
                           "保留设备设置、WiFi 和屏幕标定。", "要保留旧数据，请取消，不要重建。"};
    for (unsigned i = 0; i < sizeof(lines) / sizeof(lines[0]); ++i) {
        const int y = s_recovery_automatic ? 368 + (int)i * 61 : 238 + (int)i * 80;
        ui_text_box(fb, (EpdRect){42, y, 600, 58}, 22, lines[i], EPD_DRAW_ALIGN_LEFT, false);
    }
    ui_draw_button(fb, recovery_cancel, "取消", true);
    ui_draw_button(fb, recovery_accept, "确认重建", false);
}

static app_redraw_t recovery_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
    if (s_recovery == RECOVERY_CONFIRM && ui_rect_hit(recovery_accept, ev->x0, ev->y0) &&
        ui_rect_hit(recovery_accept, ev->x, ev->y)) {
        if (s_recovery_automatic && !s_recovery_confirm_visible) return APP_REDRAW_NONE;
        s_recovery = RECOVERY_PENDING;
        return APP_REDRAW_PAGE;
    }
    if (s_recovery_automatic && ev->y0 >= 190 && !ui_rect_hit(recovery_cancel, ev->x0, ev->y0))
        return APP_REDRAW_NONE;
    return recovery_dismiss(ctx);
}

static app_redraw_t recovery_execute(void) {
    if (s_recovery != RECOVERY_PENDING) return APP_REDRAW_NONE;
    // 先撤销一次性确认，避免下一 tick 或失败后重复执行。
    // Consume consent before I/O: no failure path can repeat this job on the next tick.
    s_recovery = s_recovery_automatic ? RECOVERY_RESULT : RECOVERY_IDLE;
    wifi_transfer_status_t wifi;
    wifi_transfer_get_status(&wifi);
    const char *message;
    if (usb_storage_active() || (wifi.state != WIFI_TRANSFER_STOPPED && !wifi.network_only) || pico_online_busy() ||
        !storage_jobs_quiesce(2000)) {
        message = "请先结束传输或更新，再重试";
    } else if (device_power_refresh() != ESP_OK || pmu_battery_percent(device_power_get()) < 20) {
        message = "请充电至 20% 后重试";
    } else {
        book_recovery_result_t r = book_store_recover(BOOK_RECOVERY_REBUILD);
        message = r == BOOK_RECOVERY_VERIFIED ? "已重建并验证，可重新保存" :
                  r == BOOK_RECOVERY_READY ? "机内存储可用，无需重建" :
                  r == BOOK_RECOVERY_LAYOUT ? "分区布局不匹配，已停止" :
                  r == BOOK_RECOVERY_BUSY ? "机内存储正忙，请稍后重试" :
                  r == BOOK_RECOVERY_VERIFY ? "重建后校验失败，请保留日志" : "检查或重建失败，请保留日志";
    }
    snprintf(s_notice, sizeof(s_notice), "%s", ui_tr(message));
    s_config_ignore_through_ms = esp_timer_get_time() / 1000;
    return APP_REDRAW_PAGE;
}

static void config_render_controls(uint8_t *fb) {
    if (s_config_restore_pending) {
        ios_card(fb, (EpdRect){36, s_config_save_button.y, 612, 184}, SETTINGS_IOS_CARD_RADIUS);
        ui_text_box(fb, s_config_restore_button, 26, "正在恢复，请稍候…", EPD_DRAW_ALIGN_CENTER, false);
        return;
    }
    ios_card(fb, (EpdRect){36, s_config_save_button.y, 612, 184}, SETTINGS_IOS_CARD_RADIUS);
    ui_text_box(fb, (EpdRect){62, s_config_save_button.y + 12, 510, 40}, 26,
                s_config_save_confirm ? ui_tr("再次点击确认保存") : "保存到 TF 卡", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){62, s_config_save_button.y + 52, 510, 32}, 19, "导出设置与阅读记录", EPD_DRAW_ALIGN_LEFT, false);
    ui_draw_icon(fb, 618, s_config_save_button.y + 46, 24, UI_ICON_CHEVRON_RIGHT, 0x70);
    ios_divider(fb, s_config_restore_button.y, 62, 560);
    ui_text_box(fb, (EpdRect){62, s_config_restore_button.y + 12, 510, 40}, 26,
                s_config_confirm ? "再次点击确认恢复" : "从 TF 卡恢复", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){62, s_config_restore_button.y + 52, 510, 32}, 19, "覆盖设置并合并 WiFi", EPD_DRAW_ALIGN_LEFT, false);
    ui_draw_icon(fb, 618, s_config_restore_button.y + 46, 24, UI_ICON_CHEVRON_RIGHT, 0x70);
    if (s_notice[0]) ui_text_box(fb, (EpdRect){50, 444, 584, 42}, 21, s_notice, EPD_DRAW_ALIGN_LEFT, false);
    ios_section_label(fb, 526, "存储维护");
    ios_card(fb, recovery_entry, SETTINGS_IOS_CARD_RADIUS);
    settings_pair(fb, (EpdRect){62, recovery_entry.y + 8, 532, recovery_entry.height - 16},
                  25, "重建机内阅读存储", 20, "异常时修复");
    ui_draw_icon(fb, 618, recovery_entry.y + recovery_entry.height / 2, 24, UI_ICON_CHEVRON_RIGHT, 0x70);
}

/* ---- 词典启用与查询顺序 / Dictionary enable flags and lookup order ---- */
#define DICT_UI_ROWS 5
#define DICT_UI_ROW_H 128
#define DICT_UI_TOP 240
static unsigned s_dict_page;

static EpdRect dict_switch_rect(int row) {
    return (EpdRect){452, DICT_UI_TOP + row * DICT_UI_ROW_H + 42, 72, 42};
}
static EpdRect dict_move_rect(int row, int dir) {
    return (EpdRect){dir < 0 ? 536 : 592, DICT_UI_TOP + row * DICT_UI_ROW_H + 36, 48, 54};
}
/* 系统页只画缓存的词库统计：渲染路径不再同步扫卡，避免主任务栈/看门狗风险。 */
/* The System tab paints cached dictionary counts; rendering no longer scans the card, avoiding stack/WDT risk. */
static size_t s_dict_enabled_count, s_dict_total_count;
static bool s_dict_counts_dirty = true;
static void dictionary_counts_refresh(void) {
    book_dictionary_catalog_counts(&s_dict_enabled_count, &s_dict_total_count);
    s_dict_counts_dirty = false;
}
static void dictionary_counts_update_from_items(const book_dictionary_item_t *items, size_t count) {
    size_t enabled = 0;
    if (items) for (size_t i = 0; i < count; ++i) if (items[i].enabled) ++enabled;
    s_dict_enabled_count = items ? enabled : 0;
    s_dict_total_count = items ? count : 0;
    s_dict_counts_dirty = false;
}
/* 词库清单放在 PSRAM 堆上，避免主任务 16 KiB 栈溢出。/ Load the catalog on the heap, not the 16 KiB main stack. */
static book_dictionary_item_t *dictionary_items_load(size_t *count) {
    *count = 0;
    book_dictionary_item_t *items = heap_caps_malloc(sizeof(*items) * BOOK_DICT_CATALOG_MAX,
                                                     MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!items) items = malloc(sizeof(*items) * BOOK_DICT_CATALOG_MAX);
    if (!items) return NULL;
    *count = book_dictionary_catalog_list(items, BOOK_DICT_CATALOG_MAX);
    return items;
}
static void dictionary_settings_render(uint8_t *fb) {
    back_header(fb, "词典");
    ios_section_label(fb, 196, "启用与查询顺序");
    size_t count = 0;
    book_dictionary_item_t *items = dictionary_items_load(&count);
    dictionary_counts_update_from_items(items, count);
    size_t pages = count ? (count + DICT_UI_ROWS - 1) / DICT_UI_ROWS : 1;
    if (s_dict_page >= pages) s_dict_page = (unsigned)(pages - 1);
    if (!items || !count) {
        free(items);
        ui_text_box(fb, (EpdRect){36, 320, 612, 80}, 26, "dictionaries 内未找到词典", EPD_DRAW_ALIGN_CENTER, false);
        ui_nav_draw(fb, 3);
        return;
    }
    const size_t first = s_dict_page * DICT_UI_ROWS;
    for (int r = 0; r < DICT_UI_ROWS && first + (size_t)r < count; ++r) {
        const book_dictionary_item_t *item = &items[first + (size_t)r];
        const int y = DICT_UI_TOP + r * DICT_UI_ROW_H;
        const EpdRect card = {36, y, 612, DICT_UI_ROW_H - 10};
        ui_fill_round_rect(fb, card, 16, 0xf4);
        ui_draw_control_frame(fb, card, 16, 0x90);
        ui_text_box(fb, (EpdRect){54, y + 10, 386, 44}, 24, item->name, EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){54, y + 56, 386, 34}, 18, item->rel, EPD_DRAW_ALIGN_LEFT, false);
        ui_reader_settings_switch(fb, dict_switch_rect(r), item->enabled);
        for (int dir = 0; dir < 2; ++dir) {
            const EpdRect key = dict_move_rect(r, dir ? 1 : -1);
            const bool active = (dir == 0 && first + (size_t)r > 0) ||
                                (dir == 1 && first + (size_t)r + 1 < count);
            ui_fill_round_rect(fb, key, 12, active ? 0xe0 : 0xf8);
            ui_draw_control_frame(fb, key, 12, active ? 0x40 : 0xc0);
            ui_text_box(fb, key, 28, dir ? "↓" : "↑", EPD_DRAW_ALIGN_CENTER, false);
        }
    }
    char page[32];
    snprintf(page, sizeof(page), "%u / %u", s_dict_page + 1, (unsigned)pages);
    ui_text_box(fb, (EpdRect){36, 930, 612, 40}, 20, page, EPD_DRAW_ALIGN_CENTER, false);
    ui_text_box(fb, (EpdRect){36, 976, 612, 40}, 19, "开关启用；↑↓调整查询顺序；左右滑动翻页", EPD_DRAW_ALIGN_CENTER, false);
    ui_nav_draw(fb, 3);
    free(items);
}
static app_redraw_t dictionary_settings_touch(int x, int y) {
    size_t count = 0;
    book_dictionary_item_t *items = dictionary_items_load(&count);
    if (!items) return APP_REDRAW_NONE;
    size_t pages = count ? (count + DICT_UI_ROWS - 1) / DICT_UI_ROWS : 1;
    if (s_dict_page >= pages) s_dict_page = (unsigned)(pages - 1);
    const size_t first = s_dict_page * DICT_UI_ROWS;
    app_redraw_t result = APP_REDRAW_NONE;
    for (int r = 0; r < DICT_UI_ROWS && first + (size_t)r < count; ++r) {
        size_t i = first + (size_t)r;
        if (ui_rect_hit(dict_switch_rect(r), x, y)) {
            items[i].enabled = !items[i].enabled;
            result = book_dictionary_catalog_save(items, count) ? APP_REDRAW_PAGE : APP_REDRAW_NONE;
            break;
        }
        bool handled = false;
        for (int dir = 0; dir < 2; ++dir) {
            if (!ui_rect_hit(dict_move_rect(r, dir ? 1 : -1), x, y)) continue;
            size_t other = dir ? i + 1 : i - 1;
            handled = true;
            if (dir && i + 1 >= count) break;
            if (!dir && i == 0) break;
            book_dictionary_item_t tmp = items[i];
            items[i] = items[other];
            items[other] = tmp;
            result = book_dictionary_catalog_save(items, count) ? APP_REDRAW_PAGE : APP_REDRAW_NONE;
            break;
        }
        if (handled) break;
    }
    dictionary_counts_update_from_items(items, count);
    free(items);
    return result;
}

static void paint_main_tab(uint8_t *fb);
static void render(app_ctx_t *ctx, uint8_t *fb) {
    (void)ctx;
    if (s_page == SETTINGS_PIN_ENTRY) { ui_pinpad_paint(fb, &s_pinpad, ui_pinpad_full()); return; }
    ui_clear_page(fb);

    // 保留 ui_clear_page 的白底，灰阶只由头像、卡片与字形生成。
    // Keep ui_clear_page's white background; avatars, cards and glyphs alone generate grays.
    ui_nav_status(fb);
    if (s_page == SETTINGS_QUICK_BAR) {
        quick_settings_render(fb);
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_DICTIONARY) {
        dictionary_settings_render(fb);
        return;
    }
    if (s_page == SETTINGS_MEMORY) {
        back_header(fb, "内存管理");
        memory_render_content(fb);
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_LOCK_PIN) {
        back_header(fb, "锁屏密码");
        ios_card(fb, (EpdRect){36, 212, 612, 86}, SETTINGS_IOS_CARD_RADIUS);
        settings_pair(fb, (EpdRect){62, 220, 560, 70}, 25, "四位数字密码", 21,
                      !lock_pin_available() ? "暂不可用" : lock_pin_enabled() ? "已开启" : "已关闭");
        if (lock_pin_available()) {
            const bool enabled = lock_pin_enabled();
            ios_card(fb, (EpdRect){36, 326, 612, enabled ? 172 : 86}, SETTINGS_IOS_CARD_RADIUS);
            if (enabled) {
                ui_text_box(fb, (EpdRect){62, 334, 510, 70}, 26, "修改密码", EPD_DRAW_ALIGN_LEFT, false);
                ui_draw_icon(fb, 618, 369, 24, UI_ICON_CHEVRON_RIGHT, 0x70);
                ios_divider(fb, 412, 62, 560);
                ui_text_box(fb, (EpdRect){62, 420, 510, 70}, 26, "关闭密码", EPD_DRAW_ALIGN_LEFT, false);
                ui_draw_icon(fb, 618, 455, 24, UI_ICON_CHEVRON_RIGHT, 0x70);
            } else {
                ui_text_box(fb, (EpdRect){62, 334, 510, 70}, 26, "开启密码", EPD_DRAW_ALIGN_LEFT, false);
                ui_draw_icon(fb, 618, 369, 24, UI_ICON_CHEVRON_RIGHT, 0x70);
            }
            const int note_y = enabled ? 524 : 438;
            ui_text_box(fb, (EpdRect){50, note_y, 584, 40}, 21,
                        s_notice[0] ? s_notice : "修改或关闭需验证原密码", EPD_DRAW_ALIGN_LEFT, false);
        }
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_PROFILE) {
        back_header(fb, "个人资料");
        ios_card(fb, (EpdRect){36, 206, 612, 156}, 28);
        const int ax = (UI_LOCK_WIDTH - 82) / 2, ay = 222;
        if (s_avatar_ready) {
            ui_wallpaper_draw_avatar(fb, s_avatar_pixels, (EpdRect){ax, ay, 82, 82}, 41);
            if (app_settings_main_fast_refresh())
                ui_image_bw_rect(fb, (EpdRect){ax, ay, 82, 82});
            epd_draw_circle(ax + 41, ay + 41, 41, 0x90, fb);
        } else {
            ui_builtin_avatar_draw(fb, ax, ay, 82);
        }
        ui_text_box(fb, (EpdRect){62, 310, 560, 40}, 28, app_settings_device_name(), EPD_DRAW_ALIGN_CENTER, false);
        ios_card(fb, (EpdRect){36, 392, 612, 172}, SETTINGS_IOS_CARD_RADIUS);
        settings_pair(fb, (EpdRect){62, 398, 532, 74}, 25, "设备名称", 20, app_settings_device_name());
        ui_draw_icon(fb, 618, 435, 24, UI_ICON_CHEVRON_RIGHT, 0x70);
        ios_divider(fb, 478, 62, 560);
        settings_pair(fb, (EpdRect){62, 484, 532, 74}, 25, "更换头像", 20,
                      app_settings_avatar_path()[0] ? "自定义图片" : "默认图标");
        ui_draw_icon(fb, 618, 521, 24, UI_ICON_CHEVRON_RIGHT, 0x70);
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_AVATAR) {
        back_header(fb, "选择头像");
        const bool is_default = !app_settings_avatar_path()[0];
        ios_card(fb, (EpdRect){36, 206, 612, 84}, SETTINGS_IOS_CARD_RADIUS);
        ui_text_box(fb, (EpdRect){62, 214, 490, 68}, 26, "使用默认图标", EPD_DRAW_ALIGN_LEFT, false);
        if (is_default) ui_draw_icon(fb, 606, 248, 28, UI_ICON_CHECK, UI_GRAY_BLACK);
        ios_section_label(fb, 316, "TF 卡 pictures 目录");
        if (!s_wallpaper_count) {
            ios_card(fb, (EpdRect){36, 354, 612, 96}, SETTINGS_IOS_CARD_RADIUS);
            ui_text_box(fb, (EpdRect){62, 374, 560, 56}, 23, "未找到图片，请放入 pictures 目录", EPD_DRAW_ALIGN_CENTER, false);
        } else {
            int visible = s_wallpaper_count - s_wallpaper_page * 7;
            if (visible > 7) visible = 7;
            if (visible > 0) {
                ios_card(fb, (EpdRect){36, 354, 612, visible * 90}, SETTINGS_IOS_CARD_RADIUS);
                for (int i = 0; i < visible; ++i) {
                    const int index = s_wallpaper_page * 7 + i;
                    const int y = 354 + i * 90;
                    const bool active = !strcmp(s_wallpapers[index].path, app_settings_avatar_path());
                    if (i) ios_divider(fb, y, 62, 560);
                    char name[96]; snprintf(name, sizeof(name), "%s", s_wallpapers[index].name);
                    fit_value(name, 490);
                    ui_text_box(fb, (EpdRect){62, y + 10, 504, 70}, 24, name, EPD_DRAW_ALIGN_LEFT, false);
                    if (active) ui_draw_icon(fb, 606, y + 45, 28, UI_ICON_CHECK, UI_GRAY_BLACK);
                }
            }
        }
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_TEXT_EDIT) {
        back_header(fb, s_editor_signature ? "状态栏签名" : "设备名称");
        ui_text(fb, 642, 95, 24, "完成", EPD_DRAW_ALIGN_RIGHT, false);
        ui_text_box(fb, (EpdRect){36, 201, 612, 40}, 21, s_editor_signature ? "状态栏中间显示，留空则隐藏" : "显示在设置页的资料卡", EPD_DRAW_ALIGN_LEFT, false);
        ui_text_input_draw(fb, &s_editor_input, (EpdRect){36, 243, 612, 82}, 28, false, NULL);
        if (s_editor_notice[0]) ui_text_fixed_vc(fb, 36, 510, 22, s_editor_notice, EPD_DRAW_ALIGN_LEFT, false);
        ui_keyboard_draw(fb, 560);
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_SHELF_STYLE) {
        ui_nav_back(fb, 36, 79);
        ui_text_vc(fb, 342, 107, 34, "书架样式", EPD_DRAW_ALIGN_CENTER, false);
        ui_text_box(fb, (EpdRect){36, 207, 612, 40}, 23, "选择书架外观与排列方式", EPD_DRAW_ALIGN_LEFT, false);
        if (s_notice[0]) ui_text_vc(fb, 36, 169, 21, s_notice, EPD_DRAW_ALIGN_LEFT, false);
        for (int i = 0; i < SHELF_STYLE_CARD_COUNT; ++i) {
            EpdRect card = shelf_style_card(i);
            const uint8_t style = shelf_style_id(i);
            const bool active = app_settings_shelf_style() == style;
            const int y = card.y;
            settings_card(fb, card, 24, active ? 0xd0 : UI_GRAY_WHITE, active ? 0x58 : 0x70);
            if (i >= 2) { draw_compact_shelf_style(fb, card, style, active); continue; }
            const bool titles = app_settings_shelf_show_titles(style);
            const bool progress = app_settings_shelf_show_cover_progress(style);
            draw_style_thumbnail(fb, style, y + 11, titles, progress);
            int title_px = ui_text_effective_px(23), detail_px = ui_text_effective_px(17);
            if (title_px > 30) title_px = 30;
            if (detail_px > 22) detail_px = 22;
            ui_text_fixed_vc(fb, 68, y + 207, title_px, shelf_style_name(style), EPD_DRAW_ALIGN_LEFT, false);
            ui_text_fixed_vc(fb, 310, y + 207, detail_px,
                             style == APP_SHELF_STYLE_CLEAN ? "无架子 · 每页 9 本" : "含封面 · 每页 9 本",
                             EPD_DRAW_ALIGN_LEFT, false);
            epd_draw_circle(609, y + 207, 13, UI_GRAY_BLACK, fb);
            if (active) epd_fill_circle(609, y + 207, 6, UI_GRAY_BLACK, fb);
            const EpdRect titles_toggle = shelf_style_toggle_rect(card, false);
            const EpdRect progress_toggle = shelf_style_toggle_rect(card, true);
            settings_divider(fb, titles_toggle.y, 68, 548);
            draw_shelf_style_toggle(fb, titles_toggle, "显示书名", titles);
            draw_shelf_style_toggle(fb, progress_toggle, "显示封面进度", progress);
        }
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_TIME_EDIT) {
        back_header(fb, "手动设置时间");
        manual_zone_label(fb);
        ios_card(fb, (EpdRect){36, 246, 612, 390}, SETTINGS_IOS_CARD_RADIUS);
        static const char *const labels[] = {"年", "月", "日", "时", "分"};
        int values[] = {s_year, s_month, s_day, s_hour, s_minute};
        for (int i = 0; i < 5; ++i) {
            int x = 52 + i * 118;
            ui_text_box(fb, (EpdRect){x, 268, 108, 44}, 22, labels[i], EPD_DRAW_ALIGN_CENTER, false);
            ios_card(fb, (EpdRect){x, 326, 108, 64}, 16);
            ui_text_vc(fb, x + 54, 358, 30, "+", EPD_DRAW_ALIGN_CENTER, false);
            char value[8]; snprintf(value, sizeof(value), i == 0 ? "%04d" : "%02d", values[i]);
            ui_text_box(fb, (EpdRect){x, 408, 108, 86}, 34, value, EPD_DRAW_ALIGN_CENTER, false);
            ios_card(fb, (EpdRect){x, 512, 108, 64}, 16);
            ui_text_vc(fb, x + 54, 544, 30, "−", EPD_DRAW_ALIGN_CENTER, false);
        }
        ios_pill_button(fb, (EpdRect){36, 680, 612, 78}, "保存时间", true);
        ios_pill_button(fb, (EpdRect){36, 782, 612, 78}, "取消", false);
        if (s_notice[0]) ui_text_box(fb, (EpdRect){50, 892, 584, 44}, 22, s_notice, EPD_DRAW_ALIGN_LEFT, false);
        return;
    }
    if (s_page == SETTINGS_WIFI) {
        back_header(fb, "WiFi");
        section(fb, 253, "已保存网络");
        row(fb, 296, s_main_wifi_saved ? s_main_wifi : "尚未配置", s_main_wifi_saved ? "已保存" : "", false);
        row(fb, 408, "连接或更改网络", "前往传输", true);
        ui_text_box(fb, (EpdRect){54, 529, 576, 40}, 21, "配网后可在日期与时间中进行网络对时。", EPD_DRAW_ALIGN_LEFT, false);
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_NETWORK) {
        network_status_t network;
        network_service_get_status(&network);
        back_header(fb, "移动网络");
        ios_section_label(fb, 206, "移动数据");
        if (network.cellular_capable) {
            setting_toggle(fb, NETWORK_TOGGLE_Y, "4G 移动网络", settings_cellular_status(&network),
                           network.cellular_enabled);
            ios_section_label(fb, NETWORK_ROUTE_SECTION_Y, "联网方式");
            ios_card(fb, (EpdRect){36, NETWORK_ROUTE_ROW_Y, 612, 2 * NETWORK_ROW_H}, SETTINGS_IOS_CARD_RADIUS);
            settings_pair(fb, (EpdRect){62, NETWORK_ROUTE_ROW_Y + 6, 532, NETWORK_ROW_H - 12},
                          25, "网络通道", 20, network_route_name(network.route));
            ui_draw_icon(fb, 618, NETWORK_ROUTE_ROW_Y + NETWORK_ROW_H / 2, 24, UI_ICON_CHEVRON_RIGHT, 0x70);
            ios_divider(fb, NETWORK_ROUTE_ROW_Y + NETWORK_ROW_H, 62, 560);
            char signal[16];
            if (network.cellular_signal == 99) snprintf(signal, sizeof(signal), "%s", ui_tr("未知"));
            else snprintf(signal, sizeof(signal), "%d/31", network.cellular_signal);
            settings_pair(fb, (EpdRect){62, NETWORK_ROUTE_ROW_Y + NETWORK_ROW_H + 6, 560, NETWORK_ROW_H - 12},
                          25, "信号强度", 20, signal);
            if (s_network_notice)
                ui_text_box(fb, (EpdRect){50, NETWORK_ROUTE_ROW_Y + 2 * NETWORK_ROW_H + 24, 584, 44},
                            21, s_network_notice, EPD_DRAW_ALIGN_LEFT, false);
        } else {
            ios_card(fb, (EpdRect){36, NETWORK_TOGGLE_Y, 612, 112}, SETTINGS_IOS_CARD_RADIUS);
            ui_text_box(fb, (EpdRect){62, NETWORK_TOGGLE_Y + 28, 560, 56}, 23,
                        network.cellular_capability_known ? "未检测到 4G 模块" : "正在检测 4G 模块…",
                        EPD_DRAW_ALIGN_CENTER, false);
        }
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_SYSTEM_FONT) {
        back_header(fb, "系统字体");
        system_font_layout_t l = system_font_layout();
        ios_card(fb, l.size, SETTINGS_IOS_CARD_RADIUS);
        char size[16]; snprintf(size, sizeof(size), "%u%%", app_settings_system_font_size());
        if (settings_stacked()) {
            ui_text_vc(fb, 62, 247, 27, "系统字号", EPD_DRAW_ALIGN_LEFT, false);
            ui_text_vc(fb, 586, 247, 27, size, EPD_DRAW_ALIGN_RIGHT, false);
            ui_text_vc(fb, 62, 328, 19, "点按切换（上限 200%）", EPD_DRAW_ALIGN_LEFT, false);
        } else {
            ui_text_vc(fb, 62, 227, 25, "系统字号", EPD_DRAW_ALIGN_LEFT, false);
            ui_text_vc(fb, 62, 269, 19, "点按切换（上限 200%）", EPD_DRAW_ALIGN_LEFT, false);
            ui_text_vc(fb, 586, 247, 26, size, EPD_DRAW_ALIGN_RIGHT, false);
        }
        ui_draw_icon(fb, 618, 247, 26, UI_ICON_ROTATE_CW, 0x40);
        ios_section_label(fb, l.preview_title, "效果预览");
        ios_card(fb, l.preview, SETTINGS_IOS_CARD_RADIUS);
        draw_system_font_sample(fb, l.preview);
        ios_section_label(fb, l.font_title, "选择字体");
        const char *selected = app_settings_system_font_path();
        int count = ttf_font_count(), first = s_font_page * l.slots;
        for (int slot = 0; slot < l.slots && first + slot <= count; ++slot) {
            int index = first + slot;
            const ttf_font_item_t *item = index ? ttf_font_item(index - 1) : NULL;
            bool active = item ? !strcmp(selected, item->path) : !selected[0];
            EpdRect box = system_font_item_rect(slot);
            ios_card(fb, box, 22);
            char label[TTF_FONT_NAME_MAX];
            snprintf(label, sizeof(label), "%s", item ? ui_tr(system_font_label(item->path)) : ui_tr("思源黑体（内建）"));
            settings_fit_text(label, 26, box.width - 104);
            ui_text_vc(fb, 62, box.y + box.height / 2, 26, label, EPD_DRAW_ALIGN_LEFT, false);
            if (active) ui_draw_icon(fb, 608, box.y + box.height / 2, 28, UI_ICON_CHECK, UI_GRAY_BLACK);
        }
        char pages[24]; snprintf(pages, sizeof(pages), "%d / %d", s_font_page + 1, (count + l.slots) / l.slots);
        ui_text_fixed_vc(fb, 636, 1080, 18, pages, EPD_DRAW_ALIGN_RIGHT, false);
        if (s_notice[0]) ui_text_fixed_vc(fb, 50, 1080, 18, s_notice, EPD_DRAW_ALIGN_LEFT, false);
        ui_nav_draw(fb, 3);
        if (s_font_sync_confirm) draw_system_font_sync(fb);
        return;
    }
    if (s_page == SETTINGS_SYSTEM_SIZE) {
        back_header(fb, "系统字号");
        ios_section_label(fb, 212, "界面文字大小");
        for (int i = 0; i < 11; ++i) {
            int value = 100 + i * 10;
            EpdRect box = {36 + (i % 2) * 316, 260 + (i / 2) * 116, 296, 98};
            bool active = app_settings_system_font_size() == value;
            ios_card(fb, box, 22);
            char label[16]; snprintf(label, sizeof(label), "%d%%", value);
            ui_text_vc(fb, box.x + 26, box.y + 49, 28, label, EPD_DRAW_ALIGN_LEFT, false);
            if (active) ui_draw_icon(fb, box.x + box.width - 34, box.y + 49, 26, UI_ICON_CHECK, UI_GRAY_BLACK);
        }
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_MAIN_REFRESH) {
        back_header(fb, "主页刷新模式");
        ios_section_label(fb, 212, "切换动效");
        const char *names[] = {"普通", "水波纹"};
        const char *details[] = {"灰阶直刷，画面干净", "波动切页，顺滑过渡"};
        ios_card(fb, (EpdRect){36, 250, 612, MAIN_REFRESH_CHOICE_COUNT * 112}, SETTINGS_IOS_CARD_RADIUS);
        for (int i = 0; i < MAIN_REFRESH_CHOICE_COUNT; ++i) {
            const int y = 250 + i * 112;
            const bool active = app_settings_main_refresh_mode() == s_main_refresh_choices[i];
            if (i) ios_divider(fb, y, 62, 560);
            ui_text_box(fb, (EpdRect){62, y + 16, 490, 44}, 29, names[i], EPD_DRAW_ALIGN_LEFT, false);
            ui_text_box(fb, (EpdRect){62, y + 62, 490, 38}, 21, details[i], EPD_DRAW_ALIGN_LEFT, false);
            if (active) ui_draw_icon(fb, 606, y + 56, 28, UI_ICON_CHECK, UI_GRAY_BLACK);
        }
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_SYSTEM_CONTRAST) {
        back_header(fb, "系统对比度");
        static const char *const names[] = {"柔和", "标准", "清晰", "鲜明", "高对比"};
        const int current = app_settings_system_contrast();
        int active_idx = (current - 100) / 10;
        if (active_idx < 0) active_idx = 0;
        if (active_idx > 4) active_idx = 4;

        // 顶部实时灰阶与样文观感预览卡。/ Top live grayscale ramp & typography preview card.
        ios_card(fb, (EpdRect){36, 204, 612, 196}, SETTINGS_IOS_CARD_RADIUS);
        ui_text_box(fb, (EpdRect){62, 220, 310, 40}, 20, "实时观感预览", EPD_DRAW_ALIGN_LEFT, false);
        char active_label[48];
        snprintf(active_label, sizeof(active_label), "%s · %d%%", ui_tr(names[active_idx]), current);
        ui_text_box(fb, (EpdRect){380, 220, 242, 40}, 21, active_label, EPD_DRAW_ALIGN_RIGHT, false);
        ui_text_box(fb, (EpdRect){62, 268, 560, 50}, 27, "纸墨之间，字句清晰如初。", EPD_DRAW_ALIGN_LEFT, false);
        for (int s = 0; s < 8; ++s) {
            const uint8_t raw = (uint8_t)(s * 36);
            ui_fill_rect_fast((EpdRect){62 + s * 70, 336, 70, 30}, ui_contrast_gray(raw), fb);
        }
        ui_draw_round_rect_raw(fb, (EpdRect){62, 336, 560, 30}, 8, 0xA0);

        ios_section_label(fb, 424, "对比度档位");
        ios_card(fb, (EpdRect){36, 462, 612, 5 * 84}, SETTINGS_IOS_CARD_RADIUS);
        for (int i = 0; i < 5; ++i) {
            const int value = 100 + i * 10;
            const int y = 462 + i * 84;
            const bool active = current == value;
            if (i) ios_divider(fb, y, 62, 560);
            ui_text_box(fb, (EpdRect){62, y + 10, 320, 64}, 27, names[i], EPD_DRAW_ALIGN_LEFT, false);
            char shown[16]; snprintf(shown, sizeof(shown), "%d%%", value);
            ui_text_box(fb, (EpdRect){400, y + 10, 174, 64}, 22, shown, EPD_DRAW_ALIGN_RIGHT, false);
            if (active) ui_draw_icon(fb, 606, y + 42, 28, UI_ICON_CHECK, UI_GRAY_BLACK);
        }
        ui_text_box(fb, (EpdRect){50, 902, 584, 44}, 21, "调整系统界面的灰阶层次与清晰度", EPD_DRAW_ALIGN_LEFT, false);
        ui_nav_draw(fb, 3);
        return;
    }

    if (s_page == SETTINGS_LOCK_STYLE) {
        ui_lock_style_render(fb);
        return;
    }

    if (s_page == SETTINGS_READING_BG) {
        ui_reader_bg_settings_render(fb);
        return;
    }
    if (s_page == SETTINGS_ZONE || s_page == SETTINGS_ZONE_CUSTOM) {
        if (s_page == SETTINGS_ZONE) zone_render(fb);
        else custom_zone_render(fb);
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_TIME) {
        back_header(fb, "日期与时间");
        time_t now = settings_now();
        uint8_t zone = device_zone_current();
        time_card(fb, now, device_zone_minutes(zone, now), "当前时间");
        ios_section_label(fb, 358, "校准与设置");
        ios_card(fb, (EpdRect){36, TIME_ROW_ZONE_Y, 612, 4 * TIME_ROW_HIT_H}, SETTINGS_IOS_CARD_RADIUS);
        settings_pair(fb, (EpdRect){62, TIME_ROW_ZONE_Y + 6, 532, TIME_ROW_HIT_H - 12},
                      25, "时区", 22, zone_name(zone));
        ui_draw_icon(fb, 618, TIME_ROW_ZONE_Y + TIME_ROW_HIT_H / 2, 24, UI_ICON_CHEVRON_RIGHT, 0x70);
        ios_divider(fb, TIME_ROW_AUTO_Y, 62, 560);
        ui_text_box(fb, (EpdRect){62, TIME_ROW_AUTO_Y + 8, 468, TIME_ROW_HIT_H - 16},
                    25, "自动对时", EPD_DRAW_ALIGN_LEFT, false);
        ios_toggle_track(fb, (EpdRect){546, TIME_ROW_AUTO_Y + (TIME_ROW_HIT_H - 44) / 2, 76, 44},
                         app_settings_auto_time_sync());
        ios_divider(fb, TIME_ROW_WIFI_Y, 62, 560);
        settings_pair(fb, (EpdRect){62, TIME_ROW_WIFI_Y + 6, 532, TIME_ROW_HIT_H - 12},
                      25, "立即网络对时", 20, s_sync_pending || s_sync_waiting ? "同步中…" : "同步");
        ui_draw_icon(fb, 618, TIME_ROW_WIFI_Y + TIME_ROW_HIT_H / 2, 24, UI_ICON_CHEVRON_RIGHT, 0x70);
        ios_divider(fb, TIME_ROW_MANUAL_Y, 62, 560);
        settings_pair(fb, (EpdRect){62, TIME_ROW_MANUAL_Y + 6, 532, TIME_ROW_HIT_H - 12},
                      25, "手动设置", 20, "编辑");
        ui_draw_icon(fb, 618, TIME_ROW_MANUAL_Y + TIME_ROW_HIT_H / 2, 24, UI_ICON_CHEVRON_RIGHT, 0x70);

        char line[96];
        time_last_sync_text(line, sizeof(line));
        ui_text_box(fb, (EpdRect){50, TIME_LAST_LINE_Y, 584, 38}, 21, line, EPD_DRAW_ALIGN_LEFT, false);
        if (s_notice[0])
            ui_text_box(fb, (EpdRect){50, TIME_NOTICE_LINE_Y, 584, 40}, 22, s_notice, EPD_DRAW_ALIGN_LEFT, false);
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_AUTO_LOCK) {
        back_header(fb, "自动休眠锁屏");
        ios_section_label(fb, 212, "无操作自动锁屏");
        const char *labels[] = {"1 分钟", "5 分钟", "10 分钟", "关闭"};
        const uint8_t values[] = {1, 5, 10, 0};
        ios_card(fb, (EpdRect){36, 250, 612, 4 * 86}, SETTINGS_IOS_CARD_RADIUS);
        for (int i = 0; i < 4; ++i) {
            const int y = 250 + i * 86;
            const bool active = app_settings_auto_lock_minutes() == values[i];
            if (i) ios_divider(fb, y, 62, 560);
            ui_text_box(fb, (EpdRect){62, y + 10, 490, 66}, 27, labels[i], EPD_DRAW_ALIGN_LEFT, false);
            if (active) ui_draw_icon(fb, 606, y + 43, 28, UI_ICON_CHECK, UI_GRAY_BLACK);
        }
        ui_text_box(fb, (EpdRect){50, 618, 584, 40}, 21, "传输与升级期间暂停计时", EPD_DRAW_ALIGN_LEFT, false);
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_GESTURES) { draw_gestures(fb); return; }
    if (s_page == SETTINGS_HAPTIC) {
        back_header(fb, "触摸震动");
        setting_toggle(fb, 212, "触摸震动", "点按时短震反馈", app_settings_touch_haptics());
        ios_section_label(fb, 362, "震动强度");
        const char *labels[] = {"弱", "中", "强"};
        const char *details[] = {"轻柔", "适中", "明显"};
        ios_card(fb, (EpdRect){36, 400, 612, 3 * 86}, SETTINGS_IOS_CARD_RADIUS);
        for (int i = 0; i < 3; ++i) {
            const int y = 400 + i * 86;
            const bool active = app_settings_haptic_intensity() == (uint8_t)i;
            if (i) ios_divider(fb, y, 62, 560);
            ui_text_box(fb, (EpdRect){62, y + 10, 200, 66}, 27, labels[i], EPD_DRAW_ALIGN_LEFT, false);
            ui_text_box(fb, (EpdRect){280, y + 10, 290, 66}, 21, details[i], EPD_DRAW_ALIGN_RIGHT, false);
            if (active) ui_draw_icon(fb, 606, y + 43, 28, UI_ICON_CHECK, UI_GRAY_BLACK);
        }
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_BATT_CALIBRATION) { batt_calibration_render(fb); return; }
    if (s_page == SETTINGS_CHARGE_CURRENT) { charge_current_render(fb); return; }
    if (s_page == SETTINGS_POWER_LOG) { power_log_render(fb); return; }
    if (s_page == SETTINGS_POWER_SLEEP) {
        back_header(fb, "待机方式");
        ios_section_label(fb, 212, "锁屏后电源策略");
        const bool timed = app_settings_shutdown_minutes() != 0;
        const char *labels[] = {"彻底关机", "仅浅睡", "浅睡后关机"};
        const char *details[] = {"锁屏即断电，长按电源键开机",
                                 "低功耗待机，短按快速唤醒",
                                 "超时自动断电，提前唤醒重置"};
        const int card_h = 2 * 112 + (timed ? 196 : 112);
        ios_card(fb, (EpdRect){36, 250, 612, card_h}, SETTINGS_IOS_CARD_RADIUS);
        for (int i = 0; i < 3; ++i) {
            const EpdRect box = standby_mode_rect((unsigned)i, timed);
            const bool active = i == 2 ? timed :
                app_settings_shutdown_style() == (app_shutdown_style_t)(APP_SHUTDOWN_STAGED + i);
            if (i) ios_divider(fb, box.y, 62, 560);
            ui_text_box(fb, (EpdRect){62, box.y + 16, 490, 44}, 29, labels[i], EPD_DRAW_ALIGN_LEFT, false);
            ui_text_box(fb, (EpdRect){62, box.y + 62, 490, 38}, 20, details[i], EPD_DRAW_ALIGN_LEFT, false);
            if (active) ui_draw_icon(fb, 606, box.y + 56, 28, UI_ICON_CHECK, UI_GRAY_BLACK);
        }
        if (timed) {
            const EpdRect seg_track = {60, 582, 564, 60};
            ui_fill_round_rect_raw(fb, seg_track, 18, SETTINGS_IOS_TRACK_FILL);
            ui_draw_round_rect_raw(fb, seg_track, 18, SETTINGS_IOS_TRACK_EDGE);
            const char *durations[] = {"10 分钟", "30 分钟", "60 分钟"};
            int seg_px = ui_text_effective_px(23);
            for (unsigned i = 0; i < 3; ++i) {
                int fit = ui_text_fit_px(seg_px, 168, 42, durations[i]);
                if (fit > 0 && fit < seg_px) seg_px = fit;
            }
            for (unsigned i = 0; i < 3; ++i) {
                const EpdRect r = standby_duration_rect(i);
                const bool active = app_settings_shutdown_style() == (app_shutdown_style_t)(APP_SHUTDOWN_LIGHT_10 + i);
                if (active) {
                    ui_fill_round_rect_raw(fb, r, 14, UI_GRAY_WHITE);
                    ui_draw_round_rect_raw(fb, r, 14, 0x20);
                    ui_draw_round_rect_raw(fb, ui_inset_rect(r, 1), 13, 0x40);
                    ui_text_title_bold_vc(fb, r.x + r.width / 2, r.y + r.height / 2, seg_px, durations[i],
                                          NULL, EPD_DRAW_ALIGN_CENTER);
                } else {
                    ui_text_title_ink_vc(fb, r.x + r.width / 2, r.y + r.height / 2, seg_px, durations[i],
                                         NULL, EPD_DRAW_ALIGN_CENTER, 0, SETTINGS_IOS_TRACK_FILL >> 4);
                }
            }
        }
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_BOOT) {
        back_header(fb, "电脑刷机");
        settings_card(fb, (EpdRect){36, 254, 612, 298}, 22, UI_GRAY_WHITE, 0x70);
        ui_text(fb, 60, 288, 29, "进入 BOOT 模式", EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){60, 350, 564, 40}, 22, "用于官网完整刷机或故障恢复", EPD_DRAW_ALIGN_LEFT, false);
        ui_draw_button(fb, (EpdRect){60, 438, 564, 78}, s_boot_pending ? "正在进入" : "进入 BOOT 模式", false);
        ui_text_box(fb, (EpdRect){48, 620, 588, 40}, 22, "请用 USB 连接电脑，再打开官网刷机页", EPD_DRAW_ALIGN_LEFT, false);
        ui_nav_draw(fb, 3); return;
    }
    if (s_page == SETTINGS_UPGRADE) {
        back_header(fb, "系统升级");
        ios_card(fb, (EpdRect){36, 204, 612, 114}, SETTINGS_IOS_CARD_RADIUS);
        settings_pair(fb, (EpdRect){62, 224, 560, 74}, 25, "当前版本", 26, esp_app_get_description()->version);
        if (s_upgrade_confirm) {
            ios_card(fb, (EpdRect){36, 356, 612, s_upgrade_online ? 574 : 344}, SETTINGS_IOS_CARD_RADIUS);
            ui_text_fixed(fb, 60, 383, 30, s_upgrade_online ? "发现新版本" : "确认 TF 卡升级", EPD_DRAW_ALIGN_LEFT, false);
            ui_text_fixed(fb, 60, 447, 27, s_upgrade_online ? s_update.release.version : s_local_update.candidate_version,
                    EPD_DRAW_ALIGN_LEFT, false);
            if (s_upgrade_online) {
                ui_text_fixed(fb, 60, 494, 24, "更新内容", EPD_DRAW_ALIGN_LEFT, false);
                draw_upgrade_notes(fb);
            }
            ui_text_fixed(fb, 60, s_upgrade_online ? 778 : 532, 22, "升级期间保持供电，数据保留", EPD_DRAW_ALIGN_LEFT, false);
            ios_pill_button(fb, upgrade_confirm_button(s_upgrade_online, false), s_upgrade_online ? "稍后" : "取消", false);
            ios_pill_button(fb, upgrade_confirm_button(s_upgrade_online, true), s_upgrade_online ? "开始更新" : "确认升级", true);
        } else {
            ios_card(fb, (EpdRect){36, 352, 612, 282}, SETTINGS_IOS_CARD_RADIUS);
            ui_text_box(fb, (EpdRect){62, 376, 560, 44}, 28, "联网升级", EPD_DRAW_ALIGN_LEFT, false);
            char detail[96];
            snprintf(detail, sizeof(detail), "%s", s_update.message[0] ? s_update.message : ui_tr("检查官网新版本"));
            fit_value(detail, 540);
            ui_text_box(fb, (EpdRect){62, 428, 560, 38}, 21, detail, EPD_DRAW_ALIGN_LEFT, false);
            if (s_update.state == PICO_UPDATE_AVAILABLE)
                ui_text(fb, 62, 474, 24, s_update.release.version, EPD_DRAW_ALIGN_LEFT, false);
            if (s_update.state == PICO_UPDATE_DOWNLOADING) draw_upgrade_progress(fb);
            ios_pill_button(fb, (EpdRect){60, 550, 564, 62}, s_update.busy ? "取消更新" :
                s_update.state == PICO_UPDATE_AVAILABLE ? "开始更新" : "检查更新",
                s_update.state == PICO_UPDATE_AVAILABLE);
            setting_toggle(fb, 662, "自动检查 OTA 更新", "每 12 小时静默检查", app_settings_auto_ota());
        }
        if (s_upgrade_notice[0])
            ui_text_box(fb, (EpdRect){50, 954, 584, 42}, 21, s_upgrade_notice, EPD_DRAW_ALIGN_LEFT, false);
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_CONFIG) {
        if (s_recovery >= RECOVERY_CONFIRM) { recovery_render(fb); return; }
        back_header(fb, "保存与恢复");
        ios_section_label(fb, 206, "TF 卡备份");
        config_render_controls(fb);
        if (!s_notice[0])
            ui_text_box(fb, (EpdRect){50, 444, 584, 42}, 19, "含偏好、阅读记录与明文 WiFi，不含书籍与字体",
                        EPD_DRAW_ALIGN_LEFT, false);
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_BLUETOOTH) { settings_bluetooth_render(fb); return; }
    paint_main_tab(fb);
    // 主页题头与底栏保持固定；切分页只刷新 y: 160..UI_NAV_REFRESH_END。
    // Keep the root header and bottom bar fixed; tab switches refresh only y: 160..UI_NAV_REFRESH_END.
    ui_fill_rect_fast((EpdRect){0,0,UI_LOCK_WIDTH,160},UI_GRAY_WHITE,fb);
    ui_nav_status(fb);
    ui_text(fb, 36, 91, 52, "设置", EPD_DRAW_ALIGN_LEFT, false);
    if (s_notice[0]) ui_text_fixed_vc(fb, 36, 138, 20, s_notice, EPD_DRAW_ALIGN_LEFT, false);
    if (ui_header_bg_active())
        ui_header_bg_apply_fade(fb, (EpdRect){0, 0, UI_LOCK_WIDTH, 160}, NULL, 160, UI_HEADER_BG_FADE_OTHER_PX);
    ui_nav_draw(fb, 3);
    if(app_settings_main_refresh_mode()==APP_MAIN_REFRESH_NORMAL){
        // 与书架共用逐相输出：状态栏/题头柔和，内容白像素不反向压黑；不影响其他模式。
        // Reuse shelf scan phases: soft status/title and no reverse-blackening on content whites, without changing other modes.
        const EpdRect content={0,160,UI_LOCK_WIDTH,UI_NAV_REFRESH_END-160};
        display_main_transition_gray_bands(&content,1);
    }
}

static void settings_profile_name(char name[64]) {
    snprintf(name, 64, "%s", app_settings_device_name());
    const int width = 544 - ui_text_fixed_width_px(ui_text_effective_px(20), "编辑") - 166;
    while (name[0] && ui_text_fixed_width_px(ui_text_effective_px(32), name) > width) {
        size_t n = strlen(name) - 1;
        while (n && ((unsigned char)name[n] & 0xc0) == 0x80) --n;
        name[n] = 0;
    }
}

static void paint_main_tab(uint8_t *fb) {
    settings_draw_segmented_bar(fb, s_main_tab);
    if (s_main_tab == SETTINGS_TAB_CONNECT) {
        // 第 1 页：Apple ID 风格资料卡 + 连接与时间。/ Page 1: Apple-ID-style profile card + connections & time.
        ios_card(fb, (EpdRect){36, SETTINGS_PROFILE_Y, 612, SETTINGS_PROFILE_H}, 28);
        const int avatar_y = SETTINGS_PROFILE_Y + (SETTINGS_PROFILE_H - 82) / 2;
        if (s_avatar_ready) {
            ui_wallpaper_draw_avatar(fb, s_avatar_pixels, (EpdRect){SETTINGS_PROFILE_AVATAR_X, avatar_y, 82, 82}, 41);
            if (app_settings_main_fast_refresh())
                ui_image_bw_rect(fb, (EpdRect){SETTINGS_PROFILE_AVATAR_X, avatar_y, 82, 82});
            epd_draw_circle(SETTINGS_PROFILE_AVATAR_X + 41, avatar_y + 41, 41, 0x90, fb);
        } else {
            ui_builtin_avatar_draw(fb, SETTINGS_PROFILE_AVATAR_X, avatar_y, 82);
        }
        char name[64];
        settings_profile_name(name);
        ui_text_box(fb, (EpdRect){166, SETTINGS_PROFILE_Y + 20, 360, 48}, 30, name, EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){166, SETTINGS_PROFILE_Y + 74, 360, 38}, 19, "设备名称、头像与签名", EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){524, SETTINGS_PROFILE_Y + 42, 72, 48}, 20, "编辑", EPD_DRAW_ALIGN_RIGHT, false);
        ui_draw_icon(fb, 618, SETTINGS_PROFILE_Y + SETTINGS_PROFILE_H / 2, 24, UI_ICON_CHEVRON_RIGHT, 0x70);

        network_status_t network = {0};
        network_service_get_status(&network);
        char wifi[56];
        snprintf(wifi, sizeof(wifi), "%s", s_main_wifi_saved ? s_main_wifi : ui_tr("未配置"));
        const char *labels[4];
        const char *values[4];
        int icons[4];
        int rows = 0;
        labels[rows] = "WiFi"; values[rows] = wifi; icons[rows++] = 0;
        if (network.cellular_capable) {
            labels[rows] = "移动网络";
            values[rows] = network.route == NETWORK_ROUTE_CELLULAR ? "4G" :
                           network.route == NETWORK_ROUTE_AUTO ? "自动" : "Wi-Fi";
            icons[rows++] = 22;
        }
        labels[rows] = "蓝牙翻页器";
        values[rows] = app_settings_ble_turner() ? "已开启" : "已关闭";
        icons[rows++] = 1;
        labels[rows] = "日期与时间";
        values[rows] = "设置";
        icons[rows++] = 6;
        settings_ios_group(fb, 414, "连接与时间", SETTINGS_CONN_CARD_Y, SETTINGS_CONN_ROW_H,
                           icons, labels, values, NULL, rows);
    } else if (s_main_tab == SETTINGS_TAB_DISPLAY) {
        // 第 2 页：显示（画面与刷新 4 项 + 休眠与按键 3 项，直接开关项用 iOS 拨动开关）。
        // Page 2: Display (4 screen/refresh rows + 3 sleep/key rows, inline iOS switches on direct toggles).
        char font_name[96], contrast[24], idle[24], standby[48];
        snprintf(font_name, sizeof(font_name), "%s · %u%%",
                 ui_tr(system_font_label(app_settings_system_font_path())), app_settings_system_font_size());
        snprintf(contrast, sizeof(contrast), "%u%%", app_settings_system_contrast());
        unsigned minutes = app_settings_auto_lock_minutes();
        if (minutes) snprintf(idle, sizeof(idle), ui_tr("%u 分钟"), minutes);
        else strcpy(idle, ui_tr("关闭"));
        unsigned shutdown_minutes = app_settings_shutdown_minutes();
        if (shutdown_minutes) snprintf(standby, sizeof(standby), ui_tr("浅睡 %u 分钟后关机"), shutdown_minutes);
        else snprintf(standby, sizeof(standby), "%s",
                      app_settings_shutdown_style() == APP_SHUTDOWN_LIGHT ? ui_tr("仅浅睡") : ui_tr("彻底关机"));

        const char *g1_labels[] = {"系统字体", "系统对比度", "主页刷新模式", "首页强刷"};
        const char *g1_values[] = {font_name, contrast,
                                   app_settings_main_refresh_mode() == APP_MAIN_REFRESH_WATER ? "水波纹" : "普通", ""};
        const int g1_icons[] = {2, 7, 15, 11};
        const int8_t g1_toggles[] = {-1, -1, -1, app_settings_home_full_refresh() ? 1 : 0};
        settings_ios_group(fb, 248, "画面与刷新", SETTINGS_DISP_CARD1_Y, SETTINGS_DISP_ROW_H,
                           g1_icons, g1_labels, g1_values, g1_toggles, SETTINGS_DISP_GROUP1_ROWS);

        const char *g2_labels[] = {"自动休眠锁屏", "待机方式", "电源键双击锁屏／唤醒"};
        const char *g2_values[] = {idle, standby, ""};
        const int g2_icons[] = {14, SETTINGS_MARK_STANDBY, SETTINGS_MARK_POWER_DOUBLE};
        const int8_t g2_toggles[] = {-1, -1, app_settings_power_double_lock() ? 1 : 0};
        settings_ios_group(fb, 642, "休眠与按键", SETTINGS_DISP_CARD2_Y, SETTINGS_DISP_ROW_H,
                           g2_icons, g2_labels, g2_values, g2_toggles, SETTINGS_DISP_GROUP2_ROWS);
    } else if (s_main_tab == SETTINGS_TAB_PERSONAL) {
        // 第 3 页：个性化（外观与锁屏 4 项 + 交互与布局 5 项，74 px 行高一屏装完）。
        // Page 3: Personalization (4 appearance/lock rows + 5 interaction/layout rows, 74 px rows fit one screen).
        char haptic_value[24], background_value[96];
        if (!haptics_available()) snprintf(haptic_value, sizeof(haptic_value), ui_tr("不支持"));
        else if (!app_settings_touch_haptics()) snprintf(haptic_value, sizeof(haptic_value), ui_tr("关闭"));
        else snprintf(haptic_value, sizeof(haptic_value), ui_tr("开启 · %s"),
                      app_settings_haptic_intensity() == APP_HAPTIC_STRONG ? ui_tr("强") :
                      app_settings_haptic_intensity() == APP_HAPTIC_MEDIUM ? ui_tr("中") : ui_tr("弱"));
        ui_reader_bg_settings_summary(background_value, sizeof(background_value));
        const char *lock_name =
            app_settings_lock_style() == APP_LOCK_STYLE_BOOK_COVER ? "书籍封面" :
            app_settings_lock_style() == APP_LOCK_STYLE_CLOCK ? "简约时钟" :
            app_settings_lock_style() == 4 ? "日历" :
            app_settings_lock_style() == 3 ? "透明书封" :
            app_settings_lock_style() == 2 ? "书架拼贴" :
            app_settings_lock_style() == 1 ? "壁纸" : "阅读票根";

        // 外观与锁屏保留书架样式、壁纸、首页视图；锁屏密码与状态栏签名入口已按用户要求去除（页面源码保留）。
        // Appearance & lock keeps shelf style, wallpaper and home view; lock PIN / status signature entries removed.
        const char *g1_labels[] = {"书架样式", "壁纸", "首页视图"};
        const char *g1_values[] = {shelf_style_name(app_settings_shelf_style()), lock_name, ""};
        const int g1_icons[] = {4, 5, 21};
        settings_ios_group(fb, 244, "外观与锁屏", SETTINGS_PERS_CARD1_Y, SETTINGS_PERS_ROW_H,
                           g1_icons, g1_labels, g1_values, NULL, SETTINGS_PERS_GROUP1_ROWS);

        const char *g2_labels[] = {"触摸震动", "手势操作", "阅读背景", "快捷栏管理"};
        const char *g2_values[] = {haptic_value, app_settings_gestures() ? "已开启" : "已关闭",
                                   background_value, "显示与排序"};
        const int g2_icons[] = {18, 23, 19, 15};
        settings_ios_group(fb, 604, "交互与布局", SETTINGS_PERS_CARD2_Y, SETTINGS_PERS_ROW_H,
                           g2_icons, g2_labels, g2_values, NULL, SETTINGS_PERS_GROUP2_ROWS);
    } else {
        // 第 4 页：系统与电源（通用与维护 4 项 + 电源管理 3 项 + 版本尾注）。
        // Page 4: System & Power (4 general/maintenance rows + 3 power rows + version footer).
        // 系统升级入口按用户要求去除（不再检测新版本）；页面源码保留。
        // System update entry removed per user request (no more update checks); page source retained.
        // 系统页只显示缓存的词库统计；扫卡在切页/词典页/媒体就绪时完成，绘制期间不再访问 TF 卡。
        // The System tab only shows cached dictionary counts; scanning happens on tab switch,
        // dictionary page or media-ready, never during paint.
        const size_t dict_enabled = s_dict_enabled_count, dict_total = s_dict_total_count;
        char dict_value[24];
        snprintf(dict_value, sizeof(dict_value), dict_total ? "%u / %u 本" : "未安装",
                 (unsigned)dict_enabled, (unsigned)dict_total);
        const char *g1_labels[] = {"系统语言", "开机引导", "保存与恢复", "词典"};
        const char *g1_values[] = {ui_language_name(ui_language()), "", "配置", dict_value};
        const int g1_icons[] = {2, SETTINGS_MARK_STARTUP_GUIDE, 8, 3};
        settings_ios_group(fb, 248, "通用与维护", SETTINGS_SYS_CARD1_Y, SETTINGS_SYS_ROW_H,
                           g1_icons, g1_labels, g1_values, NULL, SETTINGS_SYS_GROUP1_ROWS);

        device_power_batt_calibration_status_t calibration;
        device_power_get_batt_calibration(&calibration);
        const bool sys_log_on = app_settings_sys_log();
        const bool batt_log_on = app_settings_batt_log();
        const char *log_debug_value = (sys_log_on && batt_log_on) ? "系统 · 电量" :
                                      sys_log_on ? "系统" :
                                      batt_log_on ? "电量" : "关闭";
        const char *g2_labels[] = {"自动电量校准(beta)", "日志调试", "充电档位"};
        const char *g2_values[] = {calibration.enabled ? "学习中" : calibration.applied ? "已保留校准" : "关闭",
                                   log_debug_value, charge_current_label(device_power_charge_current())};
        const int g2_icons[] = {20, 20, 20};
        settings_ios_group(fb, 628, "电源管理", SETTINGS_SYS_CARD2_Y, SETTINGS_SYS_ROW_H,
                           g2_icons, g2_labels, g2_values, NULL, SETTINGS_SYS_GROUP2_ROWS);

        draw_settings_version(fb, SETTINGS_SYS_VERSION_CY);
    }
    settings_draw_page_dots(fb, s_main_tab);
}

static void settings_prepare_profile(void) {
    const char *path=app_settings_avatar_path();
    if(pico_boot_recovery()||!path[0]){ui_avatar_request("",60);s_avatar_ready=s_avatar_pending=false;s_avatar_path[0]=0;return;}
    if(strcmp(path,s_avatar_path))s_avatar_ready=false;
    snprintf(s_avatar_path,sizeof(s_avatar_path),"%s",path);
    ui_avatar_request(path,82);
    ui_avatar_state_t state=ui_avatar_poll(path,82,s_avatar_pixels);
    s_avatar_ready=state==UI_AVATAR_READY;s_avatar_pending=state==UI_AVATAR_PENDING;
}
void app_device_settings_request_bluetooth(bool return_to_origin) {
    s_enter_page = SETTINGS_BLUETOOTH;
    s_enter_ble_from_quick = return_to_origin;
    s_enter_haptics_from_quick = false;
}
void app_device_settings_request_haptics(bool return_to_origin) {
    s_enter_page = SETTINGS_HAPTIC;
    s_enter_haptics_from_quick = return_to_origin;
    s_enter_ble_from_quick = false;
}
void app_device_settings_request_network(bool return_to_origin) {
    s_enter_page = SETTINGS_NETWORK;
    s_enter_network_from_quick = return_to_origin;
    s_enter_ble_from_quick = false;
    s_enter_haptics_from_quick = false;
}
void app_device_settings_request_memory(bool return_to_origin) {
    s_enter_page = SETTINGS_MEMORY;
    s_enter_memory_from_quick = return_to_origin;
    s_enter_ble_from_quick = false;
    s_enter_haptics_from_quick = false;
    s_enter_network_from_quick = false;
}
static void on_enter(app_ctx_t *ctx) {
    ui_lock_style_close();
    ui_reader_bg_settings_close();
    ui_header_bg_sync();
    (void)ctx;
    pin_setup_close();
    s_notice[0] = 0;
    s_page = SETTINGS_MAIN;
    s_main_tab = SETTINGS_TAB_CONNECT;
    s_tab_present_pending = false;
    s_tab_switch_water = false;
    s_tab_turn_dir = E0470_TURN_RTL;
    s_font_page = s_wallpaper_page = 0;
    s_scroll_present_pending = false;

    s_sync_pending = false;
    s_font_sync_confirm = false; s_font_sync_path[0] = 0;
    s_recovery = RECOVERY_IDLE;
    s_recovery_automatic = s_recovery_return = s_recovery_confirm_visible = false;
    s_config_confirm = s_config_save_confirm = s_config_restore_pending = false;
    s_config_ignore_through_ms = 0;
    s_batt_calibration_confirm = false;
    s_batt_calibration_next_ms = 0;
    s_boot_pending = s_local_pending = s_upgrade_restart = false;
    s_upgrade_offer_pending = s_upgrade_confirm = false;
    s_upgrade_shortcut_back = false;
    (void)wifi_transfer_get_saved_wifi(s_main_wifi,&s_main_wifi_saved);
    settings_prepare_profile();
    // 每次进页先清掉上一次直达的返回目标，避免离开时未经过主列表而留下旧值。
    // Clear the previous direct-visit back target on every entry so a visit that
    // left without passing the main list cannot leave a stale target behind.
    s_ble_shortcut_back = false;
    s_haptics_shortcut_back = false;
    s_network_shortcut_back = false;
    s_memory_shortcut_back = false;
    s_memory_present_pending = false;
    s_memory_dirty = false;
    s_memory_last_present_ms = 0;
    s_memory_next_sample_ms = 0;
    s_dict_counts_dirty = true;
    network_service_get_status(&s_network_snapshot);
    // 快捷栏长按直达蓝牙子页：初始状态与主列表「蓝牙」行一致，消费后回到主列表。
    // Quick-bar shortcut straight to the Bluetooth sub-page: same initial state as
    // the main list's Bluetooth row, falling back to the main list after one use.
    if (s_enter_page == SETTINGS_BLUETOOTH) {
        s_page = SETTINGS_BLUETOOTH;
        settings_bluetooth_open();
        // 从其他页面直达时，左上角返回回到来源页；设置页内部重进仍回主列表。
        // A direct visit from another page sends the top-left back to that origin;
        // re-entering from inside Settings keeps the main-list back.
        s_ble_shortcut_back = s_enter_ble_from_quick;
    }
    if (s_enter_page == SETTINGS_HAPTIC) {
        s_page = SETTINGS_HAPTIC;
        s_haptics_shortcut_back = s_enter_haptics_from_quick;
    }
    if (s_enter_page == SETTINGS_NETWORK) {
        s_page = SETTINGS_NETWORK;
        s_network_notice = NULL;
        s_network_shortcut_back = s_enter_network_from_quick;
    }
    if (s_enter_page == SETTINGS_MEMORY) {
        s_page = SETTINGS_MEMORY;
        s_memory_shortcut_back = s_enter_memory_from_quick;
        memory_inventory_snapshot(ctx ? ctx->hl : NULL, &s_memory_snapshot);
        mm_get_clean_report(&s_memory_report);
        s_memory_next_sample_ms = ctx ? ctx->now_ms : 0;
        s_memory_last_present_ms = ctx ? ctx->now_ms : 0;
    }
    if (s_enter_page == SETTINGS_CONFIG) recovery_begin_automatic(true);
    if (s_enter_page == SETTINGS_UPGRADE) {
        upgrade_open();
        s_upgrade_confirm = s_upgrade_online = s_update.state == PICO_UPDATE_AVAILABLE && !s_update.busy;
        s_upgrade_shortcut_back = true;
    }
    s_enter_page = SETTINGS_MAIN;
    s_enter_ble_from_quick = false;
    s_enter_haptics_from_quick = false;
    s_enter_network_from_quick = false;
    s_enter_memory_from_quick = false;
}

static app_redraw_t profile_editor_paint(app_ctx_t *ctx, bool field);
static app_redraw_t config_restore_tick(app_ctx_t *ctx) {
    esp_err_t err = app_settings_backup_restore();
    if (err == ESP_OK) {
        ttf_font_scan();
        (void)ttf_font_preview_cache_clear();
        app_font_activate_system();
        ui_text_set_system_scale(true);
        if (frontlight_ready())
            (void)frontlight_apply(app_settings_frontlight_on(), app_settings_frontlight_brightness(),
                                   app_settings_frontlight_cct());
        // 阅读记录恢复后令首页和书架重新取进度、时长与排序。
        // Rebuild home and shelf caches after restoring reading records.
        book_store_notify_changed();
    }
    char saved_ssid[33] = {0};
    bool wifi_saved = false;
    if (err == ESP_OK)
        (void)wifi_transfer_get_saved_wifi(saved_ssid, &wifi_saved);
    snprintf(s_notice, sizeof(s_notice), "%s",
             err == ESP_OK ? (wifi_saved ? ui_tr("配置与阅读记录已恢复；WiFi 请重新连接") :
                                           ui_tr("配置与阅读记录已恢复")) :
             err == APP_RESTORE_NO_CARD ? ui_tr("未识别到 TF 卡，请插卡后重试") :
             err == APP_RESTORE_INTERNAL_VOLUME ? ui_tr("机内文件存储不可用，无法恢复") :
             err == ESP_ERR_NVS_NOT_ENOUGH_SPACE ? ui_tr("机内配置空间不足，无法恢复") :
             err == ESP_ERR_NOT_FOUND ? ui_tr("未找到配置备份文件") :
             err == ESP_ERR_INVALID_RESPONSE ? ui_tr("配置文件损坏或版本不兼容") :
             err == ESP_ERR_INVALID_SIZE ? ui_tr("WiFi 合并超过 8 组，请先遗忘部分网络") :
             ui_tr("恢复未完成，请重试"));
    s_config_restore_pending = false;
    extern const app_desc_t app_device_settings;
    app_present(ctx, &app_device_settings, APP_REDRAW_PAGE);
    // 屏幕显示结果之前按下的触点可能还在回放队列；按起手时间过滤，而不是额外禁用新触点。
    // Contacts pressed before the result appeared can still be queued; filter by press time without delaying new input.
    s_config_ignore_through_ms = esp_timer_get_time() / 1000;
    return APP_REDRAW_DONE;
}

static app_redraw_t on_tick(app_ctx_t *ctx) {
    if (s_page == SETTINGS_CONFIG && s_config_restore_pending) return config_restore_tick(ctx);
    if (s_page == SETTINGS_CONFIG && s_recovery == RECOVERY_PENDING) return recovery_execute();
    if (s_dict_counts_dirty && s_page == SETTINGS_MAIN && s_main_tab == SETTINGS_TAB_SYSTEM) {
        // 词库统计在后台 tick 里刷新，再触发一次内容区重绘；绘制回调本身不扫卡。
        // Refresh dictionary counts on a background tick, then repaint the content band; paint itself never scans.
        dictionary_counts_refresh();
        s_tab_present_pending = true;
        s_tab_switch_water = false;
        return APP_REDRAW_AREA;
    }
    if (s_page == SETTINGS_BATT_CALIBRATION && ctx->now_ms >= s_batt_calibration_next_ms) {
        device_power_batt_calibration_status_t next;
        device_power_get_batt_calibration(&next);
        s_batt_calibration_next_ms = ctx->now_ms + 1000;
        const bool changed = next.enabled != s_batt_calibration_status.enabled ||
            next.applied != s_batt_calibration_status.applied || next.save_error != s_batt_calibration_status.save_error ||
            next.sampled_bins != s_batt_calibration_status.sampled_bins ||
            next.trusted_bins != s_batt_calibration_status.trusted_bins;
        s_batt_calibration_status = next;
        if (changed) return APP_REDRAW_PAGE;
    }
    if (s_page == SETTINGS_MEMORY) {
        if (ctx->now_ms >= s_memory_next_sample_ms) {
            mm_snapshot_t next;
            mm_clean_report_t report;
            memory_inventory_snapshot(ctx->hl, &next);
            mm_get_clean_report(&report);
            const bool state_changed = next.clean_state != s_memory_snapshot.clean_state ||
                next.clean_request_id != s_memory_snapshot.clean_request_id ||
                report.state != s_memory_report.state || report.request_id != s_memory_report.request_id;
            const bool changed = memory_snapshot_changed(&next, &s_memory_snapshot) ||
                memcmp(&report, &s_memory_report, sizeof(report)) != 0;
            s_memory_snapshot = next;
            s_memory_report = report;
            s_memory_next_sample_ms = ctx->now_ms + 500;
            if (changed) s_memory_dirty = true;
            const bool present_due = s_memory_last_present_ms == 0 ||
                ctx->now_ms - s_memory_last_present_ms >= 1000;
            if (s_memory_dirty && (state_changed || present_due)) {
                s_memory_present_pending = true;
                s_memory_dirty = false;
                s_memory_last_present_ms = ctx->now_ms;
                return APP_REDRAW_AREA;
            }
        }
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_MAIN && s_avatar_pending && !(ctx->touch && ctx->touch->touched)) {
        ui_avatar_state_t state = ui_avatar_poll(s_avatar_path, 82, s_avatar_pixels);
        s_avatar_pending = state == UI_AVATAR_PENDING;
        s_avatar_ready = state == UI_AVATAR_READY;
        if (s_avatar_ready && s_main_tab == SETTINGS_TAB_CONNECT) {
            render(ctx, ctx->fb);
            EpdRect area = {SETTINGS_PROFILE_AVATAR_X, SETTINGS_PROFILE_Y + (SETTINGS_PROFILE_H - 82) / 2, 82, 82};
            guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, DISPLAY_REFRESH_MAIN_DETAIL, area, DISPLAY_REFRESH_DEFAULT));
            return APP_REDRAW_DONE;
        }
    }
    if (s_page == SETTINGS_PIN_ENTRY) return pin_setup_tick(ctx);
    if (s_page == SETTINGS_LOCK_STYLE && !(ctx->touch && ctx->touch->touched) && ui_lock_style_tick(ctx->now_ms)) {
        return APP_REDRAW_FULL;
    }

    if (s_page == SETTINGS_READING_BG) {
        app_redraw_t redraw = ui_reader_bg_settings_tick(ctx->touch && ctx->touch->touched);
        if (redraw != APP_REDRAW_NONE) return redraw;
    }

    if (s_page == SETTINGS_TEXT_EDIT) {
        if (ctx->consumed) return APP_REDRAW_NONE;
        bool held = !ctx->released && ctx->touch && ctx->touch->touched && ctx->touch->count == 1;
        if (ui_keyboard_hold_tick(held, ctx->touch ? ctx->touch->x : 0,
            ctx->touch ? ctx->touch->y : 0, ctx->now_ms) == UI_KEYBOARD_CHANGED) return profile_editor_paint(ctx, false);
        return ui_keyboard_idle_tick(ctx->touch && ctx->touch->touched, ctx->now_ms) == UI_KEYBOARD_CHANGED
            ? profile_editor_paint(ctx, false) : APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_BLUETOOTH && !(ctx->touch && ctx->touch->touched) &&
        settings_bluetooth_tick(ctx->now_ms)) return APP_REDRAW_PAGE;
    if (s_page == SETTINGS_POWER_LOG && s_upload_open) return upload_tick(ctx);
    if (s_page == SETTINGS_POWER_LOG && !(ctx->touch && ctx->touch->touched) &&
        ctx->now_ms >= s_syslog_next_ms) {
        s_syslog_next_ms = ctx->now_ms + 2000;
        system_log_refresh_sizes();
        system_log_status_t next;
        system_log_get_status(&next);
        if (memcmp(&next, &s_syslog_ui, sizeof(next)) != 0) {
            s_syslog_ui = next;
            return APP_REDRAW_PAGE;
        }
    }
    if ((s_page == SETTINGS_NETWORK || s_page == SETTINGS_MAIN) &&
        !(ctx->touch && ctx->touch->touched) && settings_network_poll()) return APP_REDRAW_PAGE;

    (void)ctx;
#ifdef CONFIG_MOGO_CLOUDZAO_TRANSFER
    // 等待已离页的接收任务完成 TF 交还；不阻塞设置页轮询。
    // Defer restart until an exiting receiver returns TF handles without blocking settings ticks.
    if ((s_boot_pending || s_upgrade_restart) && !cloudzao_quiesce(0)) return APP_REDRAW_NONE;
#endif
    if (s_boot_pending) {
        s_boot_pending = false;
        rp_restart_note_record(RP_RESTART_HOST_NORMAL, 0, 0, 0, 0, "settings_boot_mode");
        (void)system_log_flush(300);
        pmu_selftest_prepare_powerdown();
        uint8_t req[2] = {0, 0};
        esp_err_t error = device_power_cmd(PMU_CMD_HOST_REQUEST_RESET, req, sizeof(req));
        if (error != ESP_OK) ESP_LOGW(TAG, "BOOT PMU notice: %s", esp_err_to_name(error));
#if defined(CONFIG_IDF_TARGET_ESP32S3)
        // FORCE_DOWNLOAD_BOOT 是 S3 RTC 寄存器；S31 只能靠按住 BOOT 或 esptool 进入下载。
        // FORCE_DOWNLOAD_BOOT is an S3 RTC register; S31 enters download via BOOT/esptool.
        REG_WRITE(RTC_CNTL_OPTION1_REG, RTC_CNTL_FORCE_DOWNLOAD_BOOT);
#endif
        esp_restart(); return APP_REDRAW_NONE;
    }
    if (s_upgrade_restart) {
        s_upgrade_restart = false;
        rp_restart_note_record(RP_RESTART_OTA, 0, 0, 0, 0, "settings_local_ota");
        (void)system_log_flush(300);
        esp_restart();
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_UPGRADE) {
        if (s_upgrade_job != UPGRADE_JOB_NONE) return upgrade_start_pending();
        if (s_local_pending) {
            s_local_pending = false;
            esp_err_t error = pico_ota_install(PICO_OTA_UPDATE_PATH, s_upgrade_notice, sizeof(s_upgrade_notice));
            s_upgrade_restart = error == ESP_OK;
            return APP_REDRAW_PAGE;
        }
        pico_online_get_status(&s_update);
        if (s_update.state == PICO_UPDATE_READY && !s_update.busy) {
#ifdef CONFIG_MOGO_CLOUDZAO_TRANSFER
            if (!cloudzao_quiesce(0)) return APP_REDRAW_NONE;
#endif
            if (pico_online_commit() == ESP_OK) {
                rp_restart_note_record(RP_RESTART_OTA, 0, 0, 0, 0, "settings_online_ota");
                (void)system_log_flush(300);
                esp_restart();
                return APP_REDRAW_NONE;
            }
            pico_online_get_status(&s_update);
        }
        uint32_t now = esp_timer_get_time() / 1000;
        app_redraw_t redraw = upgrade_status_redraw(now);
        if (redraw == APP_REDRAW_AREA) draw_upgrade_progress_delta(ctx->fb);
        return redraw;
    }
    // 查看时间或时区时跟随分钟刷新，编辑字段不自动跳动。
    // Follow minute changes on clock and zone pages, never in editable fields.
    if (s_page == SETTINGS_ZONE_CUSTOM || s_page == SETTINGS_ZONE ||
        (s_page == SETTINGS_TIME && !s_sync_pending && !s_sync_waiting)) {
        time_t minute = settings_now() / 60;
        if (s_time_minute != minute) {
            s_time_minute = minute;
            return APP_REDRAW_PAGE;
        }
    }
    if (s_page != SETTINGS_TIME) {
        s_sync_pending = false;
        return APP_REDRAW_NONE;
    }
    app_time_sync_result_t result = {0};
    if (s_sync_pending) {
        s_sync_pending = false;
        result.error = pico_online_busy() ? MEMORY_PEAK_BUSY : app_time_service_start_manual();
        if (result.error == ESP_OK) {
            s_sync_waiting = true;
            return APP_REDRAW_NONE;
        }
    } else if (!s_sync_waiting || !app_time_service_take_manual_result(&result)) {
        return APP_REDRAW_NONE;
    }
    s_sync_waiting = false;
    esp_err_t err = result.error;
    bool network_time_received = result.network_time_received;
    const char *hint = memory_peak_hint(err);
    const char *notice = err == ESP_OK ? "网络对时完成，内部时钟已接管" :
        network_time_received ? "已获取网络时间，内部时钟写入失败" :
        hint ? hint :
        err == ESP_ERR_NO_MEM ? "内存不足，请稍后重试" :
        err == ESP_ERR_NOT_FOUND ? "所选网络不可用，请检查网络设置" :
        err == ESP_ERR_INVALID_STATE ? "网络尚未连接，请稍后再试" :
        err == ESP_ERR_TIMEOUT ? "网络对时超时，请检查网络后重试" :
        "网络对时失败，请检查网络后重试";
    snprintf(s_notice, sizeof(s_notice), "%s", ui_tr(notice));
    return APP_REDRAW_PAGE;
}

static EpdRect s_input_area;
static bool s_input_layout, s_input_settle;
static app_redraw_t profile_editor_paint(app_ctx_t *ctx, bool field) {
    ui_keyboard_update_t update = ui_keyboard_update(ctx->fb, 560, (EpdRect){36, 243, 612, 82}, 28, false, NULL, field);
    s_input_area = update.area; s_input_layout = update.layout; s_input_settle = update.settle;
    return update.area.width ? APP_REDRAW_AREA : APP_REDRAW_NONE;
}
static app_redraw_t profile_editor_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (ev->type == UI_GESTURE_PRESS)
        return ui_keyboard_press(ev->x0, ev->y0, 560, ctx->now_ms) ? profile_editor_paint(ctx, false) : APP_REDRAW_NONE;
    bool feedback = ev->type != UI_GESTURE_LONG_PRESS && ui_keyboard_release();
    if (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R) {
        bool page = ui_keyboard_page(ev->type == UI_GESTURE_SWIPE_L ? 1 : -1);
        return (page || feedback) ? profile_editor_paint(ctx, false) : APP_REDRAW_NONE;
    }
    if (ev->type != UI_GESTURE_TAP) return feedback ? profile_editor_paint(ctx, false) : APP_REDRAW_NONE;
    int x = ev->x0, y = ev->y0;
    if (y < 160) {
        if (x < 160) { ui_keyboard_end(); s_page = s_editor_signature ? SETTINGS_MAIN : SETTINGS_PROFILE; return APP_REDRAW_PAGE; }
        if (x > 510) goto save_text;
    }
    if (ui_text_input_tap(&s_editor_input, (EpdRect){36, 243, 612, 82}, 28,
                          false, NULL, x, y)) return profile_editor_paint(ctx, true);
    ui_keyboard_result_t result = ui_keyboard_tap(x, y, 560, esp_timer_get_time() / 1000);
    if (result == UI_KEYBOARD_DONE) goto save_text;
    return result == UI_KEYBOARD_CHANGED ? profile_editor_paint(ctx, false) : APP_REDRAW_NONE;
save_text:
    if (ui_keyboard_pending()) {
        snprintf(s_editor_notice, sizeof(s_editor_notice), ui_tr("请先选择候选字"));
        return APP_REDRAW_PAGE;
    }
    if (s_editor_signature) app_settings_set_status_signature(s_editor);
    else if (s_editor[0]) app_settings_set_device_name(s_editor);
    else { snprintf(s_editor_notice, sizeof(s_editor_notice), ui_tr("设备名称不能为空")); return APP_REDRAW_PAGE; }
    const char *saved = s_editor_signature ? app_settings_status_signature() : app_settings_device_name();
    if (strcmp(saved, s_editor)) {
        snprintf(s_editor_notice, sizeof(s_editor_notice), ui_tr("保存失败，请检查设置存储空间"));
        return APP_REDRAW_PAGE;
    }
    ui_keyboard_end();
    s_page = s_editor_signature ? SETTINGS_MAIN : SETTINGS_PROFILE;
    return APP_REDRAW_PAGE;
}

static app_redraw_t settings_main_switch_tab(int next, int dir_hint) {
    next = ((next % SETTINGS_TAB_COUNT) + SETTINGS_TAB_COUNT) % SETTINGS_TAB_COUNT;
    if (next == s_main_tab) return APP_REDRAW_NONE;
    const int delta = dir_hint ? dir_hint : (next > s_main_tab ? 1 : -1);
    s_main_tab = next;
    if (next == SETTINGS_TAB_SYSTEM) dictionary_counts_refresh();
    s_notice[0] = 0;
    s_tab_present_pending = true;
    s_tab_switch_water = true;
    s_tab_turn_dir = delta > 0 ? E0470_TURN_RTL : E0470_TURN_LTR;
    return APP_REDRAW_AREA;
}

static app_redraw_t on_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (config_inputs_blocked(ctx->now_ms - ev->hold_ms)) return APP_REDRAW_NONE;
    if (s_page == SETTINGS_CONFIG && s_recovery >= RECOVERY_CONFIRM) return recovery_gesture(ctx, ev);
    if (s_page == SETTINGS_QUICK_BAR) return quick_settings_gesture(ctx, ev);
    if (s_page == SETTINGS_DICTIONARY) {
        if (ev->type == UI_GESTURE_TAP) {
            int tab = ui_nav_hit(ev->x0, ev->y0);
            if (tab >= 0) { s_page = SETTINGS_MAIN; ui_nav_request(ctx, tab); return APP_REDRAW_PAGE; }
            if (ev->y0 < 156 && ev->x0 < 240) {
                s_page = SETTINGS_MAIN;
                settings_prepare_profile();
                return APP_REDRAW_PAGE;
            }
            return dictionary_settings_touch(ev->x0, ev->y0);
        }
        if (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R) {
            size_t count = 0;
            book_dictionary_catalog_counts(NULL, &count);
            size_t pages = count ? (count + DICT_UI_ROWS - 1) / DICT_UI_ROWS : 1;
            if (pages <= 1) return APP_REDRAW_NONE;
            int next = (int)s_dict_page + (ev->type == UI_GESTURE_SWIPE_L ? 1 : -1);
            if (next < 0) next = (int)pages - 1;
            if ((size_t)next >= pages) next = 0;
            if ((unsigned)next == s_dict_page) return APP_REDRAW_NONE;
            s_dict_page = (unsigned)next;
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_POWER_LOG && s_upload_open) {
        if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
        int tab = ui_nav_hit(ev->x0, ev->y0);
        if (tab >= 0) {
            if (upload_close() == APP_REDRAW_NONE) return APP_REDRAW_NONE;
            ui_nav_request(ctx, tab);
            return APP_REDRAW_PAGE;
        }
        return upload_touch(ev->x0, ev->y0);
    }
    if (s_page == SETTINGS_LOCK_STYLE) {
        if (ev->type==UI_GESTURE_TAP) {
            int tab=ui_nav_hit(ev->x0,ev->y0);
            if(tab>=0){ui_lock_style_close();s_page=SETTINGS_MAIN;ui_nav_request(ctx,tab);return APP_REDRAW_PAGE;}
        }
        if (ev->type==UI_GESTURE_TAP && ev->y0<140 && ev->x0<170) {
            if (ui_lock_style_back()) return APP_REDRAW_PAGE;
            ui_lock_style_close();s_page=SETTINGS_MAIN;settings_prepare_profile();return APP_REDRAW_PAGE;
        }
        return ui_lock_style_gesture(ev)?APP_REDRAW_PAGE:APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_READING_BG) {
        if (ev->type == UI_GESTURE_TAP) {
            int tab = ui_nav_hit(ev->x0, ev->y0);
            if (tab >= 0) { ui_reader_bg_settings_close(); s_page = SETTINGS_MAIN; ui_nav_request(ctx, tab); return APP_REDRAW_PAGE; }
            if (ev->y0 < 156 && ev->x0 < 240) {
                if (ui_reader_bg_settings_back()) return APP_REDRAW_PAGE;
                ui_reader_bg_settings_close();
                s_page = SETTINGS_MAIN;
                (void)wifi_transfer_get_saved_wifi(s_main_wifi, &s_main_wifi_saved);
                settings_prepare_profile();
                return APP_REDRAW_PAGE;
            }
        }
        return ui_reader_bg_settings_gesture(ev);
    }
    // 快捷栏直达的返回只属于这次访问：回到设置主列表后恢复普通返回。
    // Quick-bar back targets belong to this visit only: once the main list
    // is shown again the ordinary back returns.
    if (s_ble_shortcut_back && s_page == SETTINGS_MAIN) s_ble_shortcut_back = false;
    if (s_haptics_shortcut_back && s_page == SETTINGS_MAIN) s_haptics_shortcut_back = false;
    if (s_page==SETTINGS_SYSTEM_FONT && s_font_sync_confirm) {
        if (ev->type!=UI_GESTURE_TAP) return APP_REDRAW_NONE;
        for (int i=0;i<3;++i) {
            if (!ui_rect_hit(system_font_sync_button(i),ev->x0,ev->y0)) continue;
            if (i == 1) {
                app_settings_set_font_path(s_font_sync_path);
                if (strcmp(app_settings_font_path(),s_font_sync_path)) {
                    snprintf(s_notice,sizeof(s_notice),ui_tr("保存失败，请重试"));return APP_REDRAW_PAGE;
                }
                s_notice[0]=0;
            } else if (i == 2) {
                app_settings_set_dictionary_font_path(s_font_sync_path);
                if (strcmp(app_settings_dictionary_font_path(),s_font_sync_path)) {
                    snprintf(s_notice,sizeof(s_notice),ui_tr("保存失败，请重试"));return APP_REDRAW_PAGE;
                }
                snprintf(s_notice,sizeof(s_notice),ui_tr("词典字体已设为「%s」"),
                         ui_tr(system_font_label(s_font_sync_path)));
            } else {
                s_notice[0]=0;
            }
            s_font_sync_confirm=false;return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_PIN_ENTRY) {
        EpdRect dirty; ui_pin_result_t result = ui_pinpad_handle(&s_pinpad, ev, &dirty);
        if (result == UI_PIN_CANCEL) { pin_setup_close(); s_page = SETTINGS_LOCK_PIN; return APP_REDRAW_PAGE; }
        if (result == UI_PIN_COMPLETE) s_pin_pending = true;
        if (result == UI_PIN_NONE) return APP_REDRAW_NONE;
        ui_pinpad_paint_input(ctx->fb, &s_pinpad);
        guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, DISPLAY_REFRESH_FEEDBACK, dirty, DISPLAY_REFRESH_DEFAULT));
        return APP_REDRAW_DONE;
    }
    if (s_page == SETTINGS_LOCK_PIN && ev->type == UI_GESTURE_TAP && lock_pin_available() &&
        (ui_rect_hit((EpdRect){36, 326, 612, 86}, ev->x0, ev->y0) ||
         (lock_pin_enabled() && ui_rect_hit((EpdRect){36, 412, 612, 86}, ev->x0, ev->y0)))) {
        if (ctx->now_ms < s_pin_retry_at) { snprintf(s_notice, sizeof(s_notice), ui_tr("请等待后重试")); return APP_REDRAW_PAGE; }
        pin_setup_open(ctx, ev->y0 >= 412); return APP_REDRAW_PAGE;
    }

    if (s_page == SETTINGS_BOOT) {
        if (ev->type != UI_GESTURE_TAP || s_boot_pending) return APP_REDRAW_NONE;
        if (ev->y0 < 190 && ev->x0 < 170) { s_page = SETTINGS_MAIN; (void)wifi_transfer_get_saved_wifi(s_main_wifi,&s_main_wifi_saved); settings_prepare_profile(); return APP_REDRAW_PAGE; }
        if (ui_rect_hit((EpdRect){60, 438, 564, 78}, ev->x0, ev->y0)) { s_boot_pending = true; return APP_REDRAW_PAGE; }
        int tab = ui_nav_hit(ev->x0, ev->y0);
        if (tab >= 0) ui_nav_request(ctx, tab);
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_UPGRADE) {
        if (ev->type != UI_GESTURE_TAP || s_local_pending || s_upgrade_restart) return APP_REDRAW_NONE;
        int y = ev->y0;
        if (y < 190 && ev->x0 < 170) {
            s_upgrade_job = UPGRADE_JOB_NONE;
            s_upgrade_offer_pending = false;
            if (s_upgrade_shortcut_back) { ctx->request_return = true; return APP_REDRAW_NONE; }
            if (s_upgrade_confirm) s_upgrade_confirm = false;
            else { pico_online_cancel_join(); s_page = SETTINGS_MAIN; }
            return APP_REDRAW_PAGE;
        }
        int tab = ui_nav_hit(ev->x0, y);
        if (tab >= 0) { s_upgrade_job = UPGRADE_JOB_NONE; pico_online_cancel_join(); ui_nav_request(ctx, tab); return APP_REDRAW_NONE; }
        if (s_upgrade_confirm) {
            bool accept = ui_rect_hit(upgrade_confirm_button(s_upgrade_online, true), ev->x0, y);
            if (accept || ui_rect_hit(upgrade_confirm_button(s_upgrade_online, false), ev->x0, y)) {
                s_upgrade_confirm = false;
                s_upgrade_offer_pending = false;
                if (accept) {
                    if (s_upgrade_online) {
                        upgrade_schedule(true, esp_timer_get_time() / 1000);
                    } else s_local_pending = true;
                } else if (s_upgrade_shortcut_back) { ctx->request_return = true; return APP_REDRAW_NONE; }
                return APP_REDRAW_PAGE;
            }
            return APP_REDRAW_NONE;
        }
        if (ev->x0 < 60 || ev->x0 >= 624) return APP_REDRAW_NONE;
        if (y >= 550 && y < 612) {
            s_upgrade_notice[0] = 0;
            if (s_update.busy) { s_upgrade_job = UPGRADE_JOB_NONE; s_upgrade_offer_pending = false; pico_online_cancel_join(); }
            else if (s_update.state == PICO_UPDATE_AVAILABLE) { s_upgrade_confirm = true; s_upgrade_online = true; }
            else {
                upgrade_schedule(false, esp_timer_get_time() / 1000);
                return APP_REDRAW_PAGE;
            }
            pico_online_get_status(&s_update);
            upgrade_remember(esp_timer_get_time() / 1000);
            return APP_REDRAW_PAGE;
        }
        if (y >= 662 && y < 788) {
            app_settings_set_auto_ota(!app_settings_auto_ota());
            pico_ota_auto_poll(false);
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_TEXT_EDIT) return profile_editor_gesture(ctx, ev);
    if (s_page == SETTINGS_BLUETOOTH) {
        if (ev->type == UI_GESTURE_TAP) {
            int tab = ui_nav_hit(ev->x0, ev->y0);
            if (tab >= 0) {
                settings_bluetooth_close(); s_page = SETTINGS_MAIN; s_ble_shortcut_back = false;
                ui_nav_request(ctx, tab); return APP_REDRAW_PAGE;
            }
            if (ev->x0 < 170 && ev->y0 < 140) {
                if (settings_bluetooth_back()) return APP_REDRAW_PAGE;
                settings_bluetooth_close();
                if (s_ble_shortcut_back) { s_ble_shortcut_back = false; ctx->request_return = true; return APP_REDRAW_NONE; }
                s_page = SETTINGS_MAIN; settings_prepare_profile(); return APP_REDRAW_PAGE;
            }
        }
        return settings_bluetooth_gesture(ev) ? APP_REDRAW_PAGE : APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_MAIN &&
        (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R)) {
        // 关闭全局手势时仍保留设置页内左右滑动首尾循环切页。
        // Retain cyclic horizontal tab swiping inside Settings even when global gestures are off.
        if (ev->y0 < UI_NAV_TOUCH_TOP) {
            const int step = ev->type == UI_GESTURE_SWIPE_L ? 1 : -1;
            return settings_main_switch_tab(s_main_tab + step, step);
        }
        return APP_REDRAW_NONE;
    }

    if (s_page == SETTINGS_AVATAR && (ev->type == UI_GESTURE_SWIPE_U || ev->type == UI_GESTURE_SWIPE_D)) {
        int pages = (s_wallpaper_count + 6) / 7;
        int old = s_wallpaper_page;
        if (ev->type == UI_GESTURE_SWIPE_U && s_wallpaper_page + 1 < pages) ++s_wallpaper_page;
        if (ev->type == UI_GESTURE_SWIPE_D && s_wallpaper_page > 0) --s_wallpaper_page;
        if (s_wallpaper_page == old) return APP_REDRAW_NONE;
        s_scroll_present_pending = true;
        return APP_REDRAW_AREA;
    }

    if (s_page == SETTINGS_SYSTEM_FONT &&
        (ev->type == UI_GESTURE_SWIPE_U || ev->type == UI_GESTURE_SWIPE_D)) {
        int count = ttf_font_count() + 1;
        int slots = system_font_layout().slots;
        int pages = count > 0 ? (count + slots - 1) / slots : 1;
        int old = s_font_page;
        if (ev->type == UI_GESTURE_SWIPE_U && s_font_page + 1 < pages) ++s_font_page;
        if (ev->type == UI_GESTURE_SWIPE_D && s_font_page > 0) --s_font_page;
        if (s_font_page == old) return APP_REDRAW_NONE;
        s_scroll_present_pending = true;
        return APP_REDRAW_AREA;
    }
    if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;

    if (s_page == SETTINGS_TIME_EDIT) {
        if (ev->y0 < 190) return time_page_back();
        if (ev->y0 >= 326 && ev->y0 < 576) {
            int field = (ev->x0 - 52) / 118;
            if (ev->x0 >= 52 && field >= 0 && field < 5 && (ev->x0 - 52) % 118 < 108) {
                if (ev->y0 < 390) time_adjust(field, 1);
                else if (ev->y0 >= 512) time_adjust(field, -1);
                else return APP_REDRAW_NONE;
                return APP_REDRAW_PAGE;
            }
        }
        if (ev->y0 >= 680 && ev->y0 < 758) { (void)time_save(); return APP_REDRAW_PAGE; }
        if (ev->y0 >= 782 && ev->y0 < 860) return time_page_back();
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_MEMORY) {
        const int tab = ui_nav_hit(ev->x0, ev->y0);
        if (tab >= 0) { ui_nav_request(ctx, tab); return APP_REDRAW_NONE; }
        const int y = ev->y0;
        if (y < 190) {
            if (s_memory_shortcut_back) {
                s_memory_shortcut_back = false;
                ctx->request_return = true;
                return APP_REDRAW_NONE;
            }
            s_page = SETTINGS_MAIN;
            (void)wifi_transfer_get_saved_wifi(s_main_wifi, &s_main_wifi_saved);
            settings_prepare_profile();
            return APP_REDRAW_PAGE;
        }
        if (y >= 882 && y < 958 && ev->x0 >= 36 && ev->x0 < 648) {
            if (mm_request_clean(MM_CLEAN_MEMORY_PAGE, NULL) == ESP_OK) {
                memory_inventory_snapshot(ctx->hl, &s_memory_snapshot);
                s_memory_present_pending = false;
                s_memory_dirty = false;
                s_memory_last_present_ms = ctx->now_ms;
            }
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    int tab = ui_nav_hit(ev->x0, ev->y0);
    if (tab >= 0) { ui_nav_request(ctx, tab); return APP_REDRAW_NONE; }
    int y = ev->y0;
    if (s_page == SETTINGS_PROFILE) {
        if (y < 190) { s_page = SETTINGS_MAIN; (void)wifi_transfer_get_saved_wifi(s_main_wifi,&s_main_wifi_saved); settings_prepare_profile(); return APP_REDRAW_PAGE; }
        if (y >= 392 && y < 478) { profile_editor_open(false); return APP_REDRAW_PAGE; }
        if (y >= 478 && y < 564) { wallpaper_scan(); s_page = SETTINGS_AVATAR; return APP_REDRAW_PAGE; }
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_AVATAR) {
        if (y < 190) { s_page = SETTINGS_PROFILE; return APP_REDRAW_PAGE; }
        if (y >= 206 && y < 290) { app_settings_set_avatar_path(""); s_page = SETTINGS_PROFILE; return APP_REDRAW_PAGE; }
        if (y >= 354 && y < 354 + 7 * 90) {
            int i = (y - 354) / 90, index = s_wallpaper_page * 7 + i;
            if (index >= 0 && index < s_wallpaper_count) {
                app_settings_set_avatar_path(s_wallpapers[index].path);
                s_page = SETTINGS_PROFILE;
                return APP_REDRAW_PAGE;
            }
        }
        return APP_REDRAW_NONE;
    }

    if (s_page == SETTINGS_SHELF_STYLE) {
        if (y < 190) { s_page = SETTINGS_MAIN; s_notice[0] = 0; (void)wifi_transfer_get_saved_wifi(s_main_wifi,&s_main_wifi_saved); settings_prepare_profile(); return APP_REDRAW_PAGE; }
        for (int i = 0; i < SHELF_STYLE_CARD_COUNT; ++i) {
            EpdRect card = shelf_style_card(i);
            if (!ui_rect_hit(card, ev->x0, y)) continue;
            const uint8_t style = shelf_style_id(i);
            const bool titles = i < 2 && ui_rect_hit(shelf_style_toggle_rect(card, false), ev->x0, y);
            const bool progress = i < 2 && ui_rect_hit(shelf_style_toggle_rect(card, true), ev->x0, y);
            if (titles || progress) {
                const bool saved = progress
                    ? app_settings_set_shelf_show_cover_progress(style, !app_settings_shelf_show_cover_progress(style))
                    : app_settings_set_shelf_show_titles(style, !app_settings_shelf_show_titles(style));
                snprintf(s_notice, sizeof(s_notice), "%s", saved ? "" : ui_tr("保存失败，请重试"));
                return APP_REDRAW_PAGE;
            }
            app_settings_set_shelf_style(style);
            s_notice[0] = 0;
            s_page = SETTINGS_MAIN;
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_HAPTIC && s_haptics_shortcut_back && y < 190) {
        // 快捷栏直达子页：左上角返回直接回到来源页；阅读正文由主循环按离开时
        // 的书与全屏状态重开。
        // A direct quick-bar sub-page visit sends the top-left back
        // to the origin page; the loop reopens the reading body with the book and
        // full-screen state captured on the way out.
        s_haptics_shortcut_back = false;
        ctx->request_return = true;
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_NETWORK && s_network_shortcut_back && y < 190) {
        s_network_shortcut_back = false;
        ctx->request_return = true;
        return APP_REDRAW_NONE;
    }

    if (s_page == SETTINGS_ZONE || s_page == SETTINGS_ZONE_CUSTOM) return zone_tap(ev->x0, y);
    if (s_page != SETTINGS_MAIN && y < 190) { s_page = SETTINGS_MAIN; (void)wifi_transfer_get_saved_wifi(s_main_wifi,&s_main_wifi_saved); settings_prepare_profile(); return APP_REDRAW_PAGE; }
    if (s_page == SETTINGS_LOCK_PIN) return APP_REDRAW_NONE;
    if (s_page == SETTINGS_GESTURES) {
        bool enabled = app_settings_gestures();
        unsigned width = app_settings_gesture_width();
        if (ui_rect_hit((EpdRect){36, 212, 612, 122}, ev->x0, y)) enabled = !enabled;
        else {
            if (!enabled) return APP_REDRAW_NONE;
            unsigned i = 0;
            while (i < 3 && !ui_rect_hit(gesture_width_rect(i), ev->x0, y)) ++i;
            if (i == 3 || i == width) return APP_REDRAW_NONE;
            width = i;
        }
        snprintf(s_notice, sizeof(s_notice), "%s", app_settings_set_gestures(enabled, width) ? "" : ui_tr("保存失败，请重试"));
        return APP_REDRAW_PAGE;
    }
    if (s_page == SETTINGS_AUTO_LOCK) {
        const uint8_t values[] = {1, 5, 10, 0};
        if (y >= 250 && y < 250 + 4 * 86) {
            app_settings_set_auto_lock_minutes(values[(y - 250) / 86]);
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_HAPTIC) {
        if (!haptics_available()) return APP_REDRAW_NONE;
        if (ui_rect_hit((EpdRect){36, 212, 612, 122}, ev->x0, y)) {
            // 打开时震一下作预览；关闭不再震。
            // / Enabling previews one pulse; disabling stays silent.
            bool on = !app_settings_touch_haptics();
            app_settings_set_touch_haptics(on);
            if (on) haptics_pulse();
            return APP_REDRAW_PAGE;
        }
        if (y >= 400 && y < 400 + 3 * 86) {
            app_settings_set_haptic_intensity((uint8_t)((y - 400) / 86));
            haptics_pulse();
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_NETWORK) {
        network_status_t network;
        network_service_get_status(&network);
        if (network.cellular_capable && y >= NETWORK_TOGGLE_Y &&
            y < NETWORK_TOGGLE_Y + NETWORK_TOGGLE_H) {
            const esp_err_t err = network_service_set_enabled(NETWORK_BEARER_CELLULAR, !network.cellular_enabled);
            s_network_notice = memory_peak_hint(err);
            if (err != ESP_OK && !s_network_notice) {
                s_network_notice = network.cellular_enabled ? "4G 未能关闭，请稍后重试" :
                    err == ESP_ERR_NO_MEM ? "内存不足，无法启动 4G" : "4G 未能启动，请稍后重试";
            }
            return APP_REDRAW_PAGE;
        }
        if (network.cellular_capable && y >= NETWORK_ROUTE_ROW_Y &&
            y < NETWORK_ROUTE_ROW_Y + NETWORK_ROW_H) {
            network_route_t next = network.route == NETWORK_ROUTE_WIFI ? NETWORK_ROUTE_CELLULAR :
                network.route == NETWORK_ROUTE_CELLULAR ? NETWORK_ROUTE_AUTO : NETWORK_ROUTE_WIFI;
            if (next != NETWORK_ROUTE_CELLULAR || network.cellular_capable)
                (void)network_service_set_route(next, network.auto_priority);
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_BATT_CALIBRATION) return batt_calibration_touch(ev->x0, y);
    if (s_page == SETTINGS_CHARGE_CURRENT) return charge_current_touch(ev->x0, y);
    if (s_page == SETTINGS_POWER_LOG) return power_log_touch(ev->x0, y);

    if (s_page == SETTINGS_WIFI) {
        if (y >= 408 && y < 478) {
            extern const app_desc_t app_transfer;
            app_transfer_request_wifi_setup();
            ctx->request_app = &app_transfer;
        }
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_SYSTEM_FONT) {
        system_font_layout_t l=system_font_layout();
        if (ui_rect_hit(l.size,ev->x0,y)) {
            unsigned prior=app_settings_system_font_size();
            unsigned next=prior>=200?100:prior+10;
            app_settings_set_system_font_size(next);
            if (app_settings_system_font_size()!=next) {
                snprintf(s_notice,sizeof(s_notice),ui_tr("保存失败，请重试"));return APP_REDRAW_PAGE;
            }
            s_font_page=0;
            ui_text_set_system_scale(true);s_notice[0]=0;return APP_REDRAW_PAGE;
        }
        for (int slot=0;slot<l.slots;++slot) {
            if (!ui_rect_hit(system_font_item_rect(slot),ev->x0,y)) continue;
            int index=s_font_page*l.slots+slot;
            if (index>ttf_font_count()) return APP_REDRAW_NONE;
            const ttf_font_item_t *item=index?ttf_font_item(index-1):NULL;
            if (index && !item) return APP_REDRAW_NONE;
            snprintf(s_font_sync_path,sizeof(s_font_sync_path),"%s",item?item->path:"");
            app_settings_set_system_font_path(s_font_sync_path);
            if (strcmp(app_settings_system_font_path(),s_font_sync_path)) {
                snprintf(s_notice,sizeof(s_notice),ui_tr("保存失败，请重试"));return APP_REDRAW_PAGE;
            }
            app_font_activate_system();s_notice[0]=0;
            // 选字体后总是询问用途，让"设为词典字体"始终可达。
            // Always ask for the intended use so "use as dictionary font" stays reachable.
            s_font_sync_confirm=true;
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_MAIN_REFRESH) {
        if (y >= 250 && y < 250 + MAIN_REFRESH_CHOICE_COUNT * 112) {
            app_settings_set_main_refresh_mode(s_main_refresh_choices[(y - 250) / 112]);
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_SYSTEM_SIZE) {
        for (int index = 0; index < 11; ++index) {
            EpdRect box = {36 + (index % 2) * 316, 260 + (index / 2) * 116, 296, 98};
            if (!ui_rect_hit(box, ev->x0, y)) continue;
            app_settings_set_system_font_size((uint8_t)(100 + index * 10));
            ui_text_set_system_scale(true);
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_SYSTEM_CONTRAST) {
        if (y < 462 || y >= 462 + 5 * 84) return APP_REDRAW_NONE;
        int index = (y - 462) / 84;
        app_settings_set_system_contrast((uint8_t)(100 + index * 10));
        return APP_REDRAW_PAGE;
    }

    if (s_page == SETTINGS_TIME) {
        if (y >= TIME_ROW_ZONE_Y && y < TIME_ROW_AUTO_Y) {
            if (s_sync_pending || s_sync_waiting) return APP_REDRAW_NONE;
            uint8_t zone = device_zone_current();
            s_region = zone < ZONE_CITIES ? zone / ZONE_ROWS : 0;
            s_notice[0] = 0;
            s_page = SETTINGS_ZONE;
            return APP_REDRAW_PAGE;
        }
        if (y >= TIME_ROW_AUTO_Y && y < TIME_ROW_AUTO_Y + TIME_ROW_HIT_H) {
            app_settings_set_auto_time_sync(!app_settings_auto_time_sync());
            s_notice[0] = 0;
            return APP_REDRAW_PAGE;
        }
        if (y >= TIME_ROW_WIFI_Y && y < TIME_ROW_WIFI_Y + TIME_ROW_HIT_H) {
            if (s_sync_pending || s_sync_waiting) return APP_REDRAW_NONE;
            s_notice[0] = 0; s_sync_pending = true;
            return APP_REDRAW_PAGE;
        }
        if (y >= TIME_ROW_MANUAL_Y && y < TIME_ROW_MANUAL_Y + TIME_ROW_HIT_H) {
            if (s_sync_pending || s_sync_waiting) return APP_REDRAW_NONE;
            time_open(); return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_POWER_SLEEP) {
        bool timed = app_settings_shutdown_minutes() != 0;
        if (timed) {
            for (unsigned i = 0; i < 3; ++i) {
                if (!ui_rect_hit(standby_duration_rect(i), ev->x0, y)) continue;
                app_settings_set_shutdown_style((app_shutdown_style_t)(APP_SHUTDOWN_LIGHT_10 + i));
                return APP_REDRAW_PAGE;
            }
        }
        for (int i = 0; i < 3; ++i) {
            EpdRect box = standby_mode_rect((unsigned)i, timed);
            if (!ui_rect_hit(box, ev->x0, y)) continue;
            if (i < 2)
                app_settings_set_shutdown_style((app_shutdown_style_t)(APP_SHUTDOWN_STAGED + i));
            else if (!timed)
                app_settings_set_shutdown_style(APP_SHUTDOWN_LIGHT_10);
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_CONFIG) {
        if (ui_rect_hit(recovery_entry, ev->x0, y)) {
            s_config_confirm = s_config_save_confirm = false;
            s_recovery = RECOVERY_CONFIRM;
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(s_config_save_button, ev->x0, y)) {
            s_config_confirm = false;
            if (!s_config_save_confirm) {
                s_config_save_confirm = true;
                snprintf(s_notice, sizeof(s_notice), ui_tr("将导出设置与阅读记录，请再次确认"));
                return APP_REDRAW_PAGE;
            }
            s_config_save_confirm = false;
            esp_err_t err = app_settings_backup_save();
            const char *bad = app_settings_backup_bad_bookmark();
            if (err != ESP_OK && *bad) {
                snprintf(s_notice, sizeof(s_notice), ui_tr("书签损坏：%s"), bad);
                return APP_REDRAW_PAGE;
            }
            snprintf(s_notice, sizeof(s_notice), "%s",
                     err == ESP_OK ? ui_tr("已保存到 TF 卡根目录") :
                     err == ESP_ERR_INVALID_STATE ? ui_tr("未识别到 TF 卡，请插卡后重试") :
                     err == APP_BACKUP_INTERNAL_VOLUME ? ui_tr("机内阅读数据不可用，无法备份") :
                     err == APP_BACKUP_TF_WRITE ? ui_tr("保存失败，请检查 TF 卡剩余空间") :
                     ui_tr("设置保存失败，请稍后重试"));
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(s_config_restore_button, ev->x0, y)) {
            s_config_save_confirm = false;
            if (!s_config_confirm) {
                s_config_confirm = true;
                snprintf(s_notice, sizeof(s_notice), ui_tr("恢复将覆盖设置、合并 WiFi，请再次确认"));
                return APP_REDRAW_PAGE;
            }
            s_config_confirm = false;
            s_config_restore_pending = true;
            s_notice[0] = 0;
            ui_fill_rect_fast(s_config_restore_feedback, UI_GRAY_WHITE, ctx->fb);
            config_render_controls(ctx->fb);
            enum EpdDrawError result = display_refresh_area(ctx->hl, DISPLAY_REFRESH_FEEDBACK,
                s_config_restore_feedback, DISPLAY_REFRESH_DEFAULT);
            guard_draw_result(ctx->hl, result);
            return result == EPD_DRAW_SUCCESS ? APP_REDRAW_DONE : APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (y < SETTINGS_CONTENT_TOP || y >= UI_NAV_TOP) return APP_REDRAW_NONE;
    // 顶部分段胶囊栏：点击直达 4 个主题页。/ Top segmented pill bar: tap to jump directly to any of the 4 tabs.
    if (ev->x0 >= SETTINGS_SEG_X && ev->x0 < SETTINGS_SEG_X + SETTINGS_SEG_W &&
        y >= SETTINGS_SEG_Y && y < SETTINGS_SEG_Y + SETTINGS_SEG_H) {
        int next = (ev->x0 - SETTINGS_SEG_X) * SETTINGS_TAB_COUNT / SETTINGS_SEG_W;
        return settings_main_switch_tab(next, 0);
    }
    // 底部极简分页圆点热区。/ Bottom minimalist page-dot tap strip.
    if (y >= SETTINGS_DOT_HIT_TOP && y < UI_NAV_TOP &&
        ev->x0 >= SETTINGS_DOT_HIT_X && ev->x0 < SETTINGS_DOT_HIT_X + SETTINGS_DOT_HIT_W) {
        int next = (ev->x0 - SETTINGS_DOT_HIT_X) * SETTINGS_TAB_COUNT / SETTINGS_DOT_HIT_W;
        return settings_main_switch_tab(next, 0);
    }
    if (ev->x0 < 36 || ev->x0 >= 648) return APP_REDRAW_NONE;

    if (s_main_tab == SETTINGS_TAB_CONNECT) {
        if (y >= SETTINGS_PROFILE_Y && y < SETTINGS_PROFILE_Y + SETTINGS_PROFILE_H) {
            s_page = SETTINGS_PROFILE;
            return APP_REDRAW_PAGE;
        }
        const int wireless_rows = settings_wireless_rows();
        if (y >= SETTINGS_CONN_CARD_Y && y < SETTINGS_CONN_CARD_Y + wireless_rows * SETTINGS_CONN_ROW_H) {
            int row = (y - SETTINGS_CONN_CARD_Y) / SETTINGS_CONN_ROW_H;
            if (row == 0) {
                extern const app_desc_t app_transfer;
                app_transfer_request_wifi_setup();
                ctx->request_app = &app_transfer;
                return APP_REDRAW_NONE;
            }
            network_status_t network;
            network_service_get_status(&network);
            if (network.cellular_capable && row == 1) {
                s_page = SETTINGS_NETWORK; s_network_notice = NULL;
                return APP_REDRAW_PAGE;
            }
            const int bluetooth_row = network.cellular_capable ? 2 : 1;
            if (row == bluetooth_row) {
                s_page = SETTINGS_BLUETOOTH; settings_bluetooth_open();
                return APP_REDRAW_PAGE;
            }
            s_time_minute = settings_now() / 60;
            s_page = SETTINGS_TIME;
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }

    if (s_main_tab == SETTINGS_TAB_DISPLAY) {
        if (y >= SETTINGS_DISP_CARD1_Y && y < SETTINGS_DISP_CARD1_Y + SETTINGS_DISP_GROUP1_ROWS * SETTINGS_DISP_ROW_H) {
            int row = (y - SETTINGS_DISP_CARD1_Y) / SETTINGS_DISP_ROW_H;
            if (row == 0) { ttf_font_scan(); s_font_page = 0; s_notice[0] = 0; s_page = SETTINGS_SYSTEM_FONT; return APP_REDRAW_PAGE; }
            if (row == 1) { s_page = SETTINGS_SYSTEM_CONTRAST; return APP_REDRAW_PAGE; }
            if (row == 2) { s_page = SETTINGS_MAIN_REFRESH; return APP_REDRAW_PAGE; }
            app_settings_set_home_full_refresh(!app_settings_home_full_refresh());
            s_tab_present_pending = true;
            s_tab_switch_water = false;
            return APP_REDRAW_AREA;
        }
        if (y >= SETTINGS_DISP_CARD2_Y && y < SETTINGS_DISP_CARD2_Y + SETTINGS_DISP_GROUP2_ROWS * SETTINGS_DISP_ROW_H) {
            int row = (y - SETTINGS_DISP_CARD2_Y) / SETTINGS_DISP_ROW_H;
            if (row == 0) { s_page = SETTINGS_AUTO_LOCK; return APP_REDRAW_PAGE; }
            if (row == 1) { s_page = SETTINGS_POWER_SLEEP; return APP_REDRAW_PAGE; }
            (void)app_settings_set_power_double_lock(!app_settings_power_double_lock());
            s_tab_present_pending = true;
            s_tab_switch_water = false;
            return APP_REDRAW_AREA;
        }
        return APP_REDRAW_NONE;
    }

    if (s_main_tab == SETTINGS_TAB_PERSONAL) {
        if (y >= SETTINGS_PERS_CARD1_Y && y < SETTINGS_PERS_CARD1_Y + SETTINGS_PERS_GROUP1_ROWS * SETTINGS_PERS_ROW_H) {
            int row = (y - SETTINGS_PERS_CARD1_Y) / SETTINGS_PERS_ROW_H;
            if (row == 0) { s_page = SETTINGS_SHELF_STYLE; s_notice[0] = 0; }
            else if (row == 1) { ui_lock_style_open(ctx->fb); s_page = SETTINGS_LOCK_STYLE; }
            else if (row == 2) { app_components_open(ctx, false); return APP_REDRAW_NONE; }
            return APP_REDRAW_PAGE;
        }
        if (y >= SETTINGS_PERS_CARD2_Y && y < SETTINGS_PERS_CARD2_Y + SETTINGS_PERS_GROUP2_ROWS * SETTINGS_PERS_ROW_H) {
            int row = (y - SETTINGS_PERS_CARD2_Y) / SETTINGS_PERS_ROW_H;
            if (row == 0) {
                if (!haptics_available()) return APP_REDRAW_NONE;
                s_page = SETTINGS_HAPTIC;
            } else if (row == 1) { s_page = SETTINGS_GESTURES; s_notice[0] = 0; }
            else if (row == 2) { ui_reader_bg_settings_open(); s_page = SETTINGS_READING_BG; }
            else { s_page = SETTINGS_QUICK_BAR; s_quick_notice[0] = 0; }
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }

    if (y >= SETTINGS_SYS_CARD1_Y && y < SETTINGS_SYS_CARD1_Y + SETTINGS_SYS_GROUP1_ROWS * SETTINGS_SYS_ROW_H) {
        int row = (y - SETTINGS_SYS_CARD1_Y) / SETTINGS_SYS_ROW_H;
        if (row == 0) { ctx->request_app = app_setup_start(APP_SETUP_LANGUAGE_ONLY); return APP_REDRAW_PAGE; }
        if (row == 1) { ctx->request_app = app_setup_start(APP_SETUP_REPLAY); return APP_REDRAW_PAGE; }
        if (row == 2) { s_page = SETTINGS_CONFIG; s_config_confirm = s_config_save_confirm = false; recovery_check(); return APP_REDRAW_PAGE; }
        if (row == 3) { s_page = SETTINGS_DICTIONARY; s_dict_page = 0; return APP_REDRAW_PAGE; }
        return APP_REDRAW_NONE;
    }
    if (y >= SETTINGS_SYS_CARD2_Y && y < SETTINGS_SYS_CARD2_Y + SETTINGS_SYS_GROUP2_ROWS * SETTINGS_SYS_ROW_H) {
        int row = (y - SETTINGS_SYS_CARD2_Y) / SETTINGS_SYS_ROW_H;
        if (row == 0) {
            s_page = SETTINGS_BATT_CALIBRATION;
            s_batt_calibration_confirm = false;
            s_notice[0] = 0;
            device_power_get_batt_calibration(&s_batt_calibration_status);
            s_batt_calibration_next_ms = ctx->now_ms + 1000;
        } else if (row == 1) {
            s_page = SETTINGS_POWER_LOG;
            power_log_enter(ctx->now_ms);
        } else {
            s_page = SETTINGS_CHARGE_CURRENT;
            s_notice[0] = 0;
        }
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}

static app_redraw_t settings_navigate(app_ctx_t *ctx, bool home) {
    if (s_page == SETTINGS_POWER_LOG && s_upload_open) {
        const app_redraw_t closed = upload_close();
        if (!home || closed == APP_REDRAW_NONE) return closed;
    }
    if (s_page == SETTINGS_CONFIG && s_recovery >= RECOVERY_CONFIRM) {
        const bool automatic = s_recovery_automatic;
        const app_redraw_t redraw = recovery_dismiss(ctx);
        if (automatic || !home) return redraw;
    }
    s_batt_calibration_confirm = false;
    s_syslog_clear_confirm = false;
    s_config_save_confirm = false;
    if (s_ble_shortcut_back && s_page == SETTINGS_MAIN) s_ble_shortcut_back = false;
    if (s_haptics_shortcut_back && s_page == SETTINGS_MAIN) s_haptics_shortcut_back = false;
    if(s_font_sync_confirm) {
        s_font_sync_confirm=false;s_notice[0]=0;
        if(!home)return APP_REDRAW_PAGE;
    }
    if (s_page == SETTINGS_PIN_ENTRY) { pin_setup_close(); s_page = SETTINGS_LOCK_PIN; return APP_REDRAW_PAGE; }
    if (s_page == SETTINGS_UPGRADE) {
        s_upgrade_job = UPGRADE_JOB_NONE;
        if (s_local_pending || s_upgrade_restart) return APP_REDRAW_NONE;
        pico_online_cancel_join(); s_upgrade_confirm = false;
        if (s_upgrade_shortcut_back && !home) { ctx->request_return = true; return APP_REDRAW_NONE; }
    }
    if (s_page == SETTINGS_BLUETOOTH) {
        if (!home && settings_bluetooth_back()) return APP_REDRAW_PAGE;
        settings_bluetooth_close();
        if (!home && s_ble_shortcut_back) { s_ble_shortcut_back = false; ctx->request_return = true; return APP_REDRAW_NONE; }
    }
    if (s_page==SETTINGS_LOCK_STYLE) {
        if(!home && ui_lock_style_back())return APP_REDRAW_PAGE;
        ui_lock_style_close();s_page=SETTINGS_MAIN;
        if(home){ui_nav_request(ctx,0);return APP_REDRAW_NONE;}
        settings_prepare_profile();return APP_REDRAW_PAGE;
    }
    if (s_page == SETTINGS_READING_BG) {
        if (!home && ui_reader_bg_settings_back()) return APP_REDRAW_PAGE;
        ui_reader_bg_settings_close();
        s_page = SETTINGS_MAIN;
        if (home) { ui_nav_request(ctx, 0); return APP_REDRAW_NONE; }
        (void)wifi_transfer_get_saved_wifi(s_main_wifi, &s_main_wifi_saved);
        settings_prepare_profile();
        return APP_REDRAW_PAGE;
    }
    if (home) { ui_nav_request(ctx, 0); return APP_REDRAW_NONE; }
    if (s_page == SETTINGS_HAPTIC && s_haptics_shortcut_back) {
        s_haptics_shortcut_back = false;
        ctx->request_return = true;
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_MEMORY && s_memory_shortcut_back) {
        s_memory_shortcut_back = false;
        ctx->request_return = true;
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_MEMORY) {
        s_page = SETTINGS_MAIN;
        (void)wifi_transfer_get_saved_wifi(s_main_wifi, &s_main_wifi_saved);
        settings_prepare_profile();
        return APP_REDRAW_PAGE;
    }

    if (s_page == SETTINGS_AVATAR) { s_page = SETTINGS_PROFILE; return APP_REDRAW_PAGE; }
    if (s_page == SETTINGS_TEXT_EDIT) { ui_keyboard_end(); s_page = s_editor_signature ? SETTINGS_MAIN : SETTINGS_PROFILE; return APP_REDRAW_PAGE; }
    if (s_page == SETTINGS_PROFILE) { s_page = SETTINGS_MAIN; (void)wifi_transfer_get_saved_wifi(s_main_wifi,&s_main_wifi_saved); settings_prepare_profile(); return APP_REDRAW_PAGE; }
    if (s_page == SETTINGS_TIME_EDIT || s_page == SETTINGS_ZONE || s_page == SETTINGS_ZONE_CUSTOM) return time_page_back();
    if (s_page != SETTINGS_MAIN) { s_page = SETTINGS_MAIN; (void)wifi_transfer_get_saved_wifi(s_main_wifi,&s_main_wifi_saved); settings_prepare_profile(); return APP_REDRAW_PAGE; }
    ui_nav_request(ctx, 0);
    return APP_REDRAW_NONE;
}
static app_redraw_t on_key(app_ctx_t *ctx, int key) {
    if (config_inputs_blocked(ctx->now_ms)) return APP_REDRAW_NONE;
    return settings_navigate(ctx, key == 1);
}
static void settings_exit(app_ctx_t *ctx) {
    (void)log_upload_quiesce(0);
    s_upload_open = false;
    s_tab_present_pending = false;
    s_tab_switch_water = false;
    s_recovery = RECOVERY_IDLE;
    s_recovery_automatic = s_recovery_return = s_recovery_confirm_visible = false;
    s_config_restore_pending = false;
    s_batt_calibration_confirm = false;
    ui_lock_style_close();
    ui_reader_bg_settings_close();
    free(s_wallpapers); s_wallpapers = NULL; s_wallpaper_capacity = 0;
    s_font_sync_confirm=false;s_font_sync_path[0]=0;
    pin_setup_close();
    s_upgrade_job = UPGRADE_JOB_NONE;
    (void)ctx; ui_keyboard_end(); pico_online_cancel_join(); settings_bluetooth_close();
}
static void on_before_lock(app_ctx_t *ctx) {
    (void)log_upload_quiesce(0);
    s_upload_open = false;
    recovery_interrupt();
    s_tab_present_pending = false;
    s_tab_switch_water = false;
    // 锁屏先于 tick 时取消尚未开始的恢复，不在解锁后补做。
    // If locking wins before the tick, cancel the unstarted restore rather than run it on unlock.
    s_config_restore_pending = false;
    s_batt_calibration_confirm = false;
    if(s_page==SETTINGS_LOCK_STYLE){ui_lock_style_close();s_page=SETTINGS_MAIN;}
    if(s_page==SETTINGS_READING_BG){ui_reader_bg_settings_close();s_page=SETTINGS_MAIN;}
    s_font_sync_confirm=false;s_font_sync_path[0]=0;
    if (s_page == SETTINGS_PIN_ENTRY) { pin_setup_close(); s_page = SETTINGS_LOCK_PIN; }
    s_upgrade_job = UPGRADE_JOB_NONE;
    (void)ctx; pico_online_cancel_join(); settings_bluetooth_close();
    (void)ble_pt_stop(2000);
}
static bool no_menu_handle(app_ctx_t *ctx) { (void)ctx; return false; }
static void settings_media_lost(app_ctx_t *ctx) {
    (void)log_upload_quiesce(0);
    s_upload_open = false;
    recovery_interrupt();
    s_tab_present_pending = false;
    s_tab_switch_water = false;
    ui_lock_style_media_lost();
    if (s_page == SETTINGS_READING_BG) ui_reader_bg_settings_media_lost();
    (void)ctx; s_avatar_ready=s_avatar_pending=false; s_avatar_path[0]=0;
}
static void settings_media_ready(app_ctx_t *ctx) {
    (void)ctx;
    s_dict_counts_dirty = true;
    ui_lock_style_media_ready();
    if (s_page == SETTINGS_READING_BG) ui_reader_bg_settings_media_ready();
    settings_prepare_profile();
}
static app_back_result_t settings_edge_back(app_ctx_t *ctx) {
    if (s_page == SETTINGS_MAIN || config_inputs_blocked(ctx->now_ms) ||
        s_boot_pending || s_local_pending || s_upgrade_restart ||
        (s_page == SETTINGS_UPGRADE && (s_upgrade_job != UPGRADE_JOB_NONE || s_update.busy || pico_online_busy())))
        return (app_back_result_t){APP_REDRAW_NONE, false};
    if (s_page == SETTINGS_CONFIG && s_recovery >= RECOVERY_CONFIRM)
        return (app_back_result_t){recovery_dismiss(ctx), true};
    if (s_page == SETTINGS_CONFIG && (s_config_confirm || s_config_save_confirm)) {
        s_config_confirm = s_config_save_confirm = false; s_notice[0] = 0;
        return (app_back_result_t){APP_REDRAW_PAGE, true};
    }
    if (s_page == SETTINGS_UPGRADE && s_upgrade_confirm) {
        s_upgrade_confirm = false;
        return (app_back_result_t){APP_REDRAW_PAGE, true};
    }
    if (s_page == SETTINGS_BATT_CALIBRATION && s_batt_calibration_confirm) {
        s_batt_calibration_confirm = false;
        return (app_back_result_t){APP_REDRAW_PAGE, true};
    }
    if (s_page == SETTINGS_NETWORK && s_network_shortcut_back) {
        s_network_shortcut_back = false; ctx->request_return = true; return (app_back_result_t){APP_REDRAW_NONE, true};
    }
    return (app_back_result_t){settings_navigate(ctx, false), true};
}
static app_horizontal_zone_t settings_zone(app_ctx_t *ctx, int x, int y) {
    (void)ctx;
    if (s_page == SETTINGS_MAIN) return y < UI_NAV_TOUCH_TOP ? APP_HORIZONTAL_TABS : APP_HORIZONTAL_DEFAULT;
    if (s_page == SETTINGS_TEXT_EDIT) return ui_keyboard_contains(x, y, 560) ? APP_HORIZONTAL_LOCAL : APP_HORIZONTAL_BLOCK;
    if (s_page == SETTINGS_READING_BG) return ui_reader_bg_settings_zone(x, y);
    return s_page == SETTINGS_LOCK_STYLE ? ui_lock_style_zone(x, y) : APP_HORIZONTAL_DEFAULT;
}
static app_redraw_t settings_step_tab(app_ctx_t *ctx, int delta) {
    (void)ctx;
    if (s_page == SETTINGS_MAIN && delta) {
        const int step = delta > 0 ? 1 : -1;
        return settings_main_switch_tab(s_main_tab + step, step);
    }
    return s_page == SETTINGS_LOCK_STYLE && ui_lock_style_step_tab(delta) ? APP_REDRAW_PAGE : APP_REDRAW_NONE;
}
static bool main_page_visible(app_ctx_t *ctx) { (void)ctx; return s_page == SETTINGS_MAIN; }

static bool recovery_present(app_ctx_t *ctx, app_redraw_t redraw) {
    if (s_page == SETTINGS_CONFIG && s_recovery_automatic && s_recovery == RECOVERY_CONFIRM &&
        (redraw == APP_REDRAW_PAGE || redraw == APP_REDRAW_FULL)) {
        render(ctx, ctx->fb);
        const enum EpdDrawError err = redraw == APP_REDRAW_FULL ? update_display_full(ctx->hl) : update_display_fast_page(ctx->hl);
        guard_draw_result(ctx->hl, err);
        // 不让弹出前或刷屏期间积压的触点授权格式化，推屏失败时也不接受确认。
        // Queued contacts from before/during the push cannot authorize formatting; failed pushes also block consent.
        s_recovery_confirm_visible = err == EPD_DRAW_SUCCESS;
        s_config_ignore_through_ms = esp_timer_get_time() / 1000;
        return true;
    }
    return false;
}

static bool settings_present(app_ctx_t *ctx, app_redraw_t redraw) {
    if (redraw == APP_REDRAW_AREA && s_page == SETTINGS_POWER_LOG && s_upload_open) {
        guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, DISPLAY_REFRESH_FEEDBACK, s_upload_area, DISPLAY_REFRESH_DEFAULT));
        return true;
    }
    if (redraw == APP_REDRAW_PAGE || redraw == APP_REDRAW_FULL) {
        s_tab_present_pending = false;
        s_tab_switch_water = false;
    }
    if (redraw == APP_REDRAW_AREA && s_page == SETTINGS_MAIN && s_tab_present_pending) {
        const bool water = s_tab_switch_water && app_settings_main_refresh_mode() == APP_MAIN_REFRESH_WATER;
        const e0470_turn_dir_t dir = s_tab_turn_dir;
        s_tab_present_pending = false;
        s_tab_switch_water = false;
        display_main_transition_cancel();
        render(ctx, ctx->fb);
        const EpdRect area = {0, SETTINGS_CONTENT_TOP, UI_LOCK_WIDTH, UI_NAV_REFRESH_END - SETTINGS_CONTENT_TOP};
        enum EpdDrawError err = water
            ? update_display_main_water_area(ctx->hl, area, dir)
            : display_refresh_area(ctx->hl, DISPLAY_REFRESH_MAIN_SCROLL, area, DISPLAY_REFRESH_DEFAULT);
        guard_draw_result(ctx->hl, err);
        return true;
    }
    if (recovery_present(ctx, redraw)) return true;
    if (redraw == APP_REDRAW_PAGE || redraw == APP_REDRAW_FULL) {
        const bool wallpaper_preview = s_page == SETTINGS_LOCK_STYLE && ui_lock_style_preview_open();
        const bool ready = wallpaper_preview ? ui_lock_style_preview_ready() :
            s_page == SETTINGS_READING_BG && ui_reader_bg_settings_file_preview_ready();
        if (wallpaper_preview || ready) {
            render(ctx, ctx->fb);
            if (ready) (void)update_display_full_clean_once(ctx->hl);
            else (void)update_display_full_clean_once_if_needed(ctx->hl);
            return true;
        }
    }
    if (s_page == SETTINGS_PIN_ENTRY && (redraw == APP_REDRAW_PAGE || redraw == APP_REDRAW_FULL)) {
        display_main_transition_cancel(); render(ctx, ctx->fb);
        guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, DISPLAY_REFRESH_DETAIL, ui_pinpad_full(), DISPLAY_REFRESH_DEFAULT));
        return true;
    }
    if (redraw == APP_REDRAW_AREA && s_page == SETTINGS_TEXT_EDIT) {
        if (s_input_settle) {
            guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, DISPLAY_REFRESH_SETTLE, s_input_area, DISPLAY_REFRESH_DEFAULT));
            s_input_settle = false;
            return true;
        }
        guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, s_input_layout ? DISPLAY_REFRESH_DETAIL : DISPLAY_REFRESH_FEEDBACK, s_input_area, DISPLAY_REFRESH_DEFAULT));
        return true;
    }
    if (redraw == APP_REDRAW_AREA && s_page == SETTINGS_MEMORY && s_memory_present_pending) {
        s_memory_present_pending = false;
        memory_render_content(ctx->fb);
        guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, DISPLAY_REFRESH_DETAIL,
            display_rect_to_epd(memory_area_hint(ctx)), DISPLAY_REFRESH_DEFAULT));
        return true;
    }
    if (redraw == APP_REDRAW_AREA && s_page == SETTINGS_READING_BG &&
        ui_reader_bg_settings_take_scroll_pending()) {
        render(ctx, ctx->fb);
        EpdRect area = {0, 600, UI_LOCK_WIDTH, UI_NAV_REFRESH_END - 600};
        guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, DISPLAY_REFRESH_MAIN_SCROLL, area, DISPLAY_REFRESH_DEFAULT));
        return true;
    }
    if (redraw == APP_REDRAW_AREA && s_scroll_present_pending &&
        (s_page == SETTINGS_SHELF_STYLE || s_page == SETTINGS_SYSTEM_FONT ||
         s_page == SETTINGS_AVATAR)) {
        s_scroll_present_pending = false;
        render(ctx, ctx->fb);
        int top = s_page == SETTINGS_SHELF_STYLE ? 242 : 190;
        EpdRect area = {0, top, UI_LOCK_WIDTH, UI_NAV_REFRESH_END - top};
        // 只驱动变化像素，滚动次数不触发黑白清屏；题头与底栏保持稳定。
        // 脏区向外扩 1 行/1 字节，让差分跳过的白底邻像素重新走 GL16 白推，擦掉旧分隔线残影。
        // Drive changed pixels only; scroll counts never trigger a wipe, and header/nav stay stable.
        // Dilate the dirty masks by one row/byte so skipped white neighbours run the GL16
        // white tick again and old divider residue is erased.
        guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, DISPLAY_REFRESH_MAIN_SCROLL, area, DISPLAY_REFRESH_DEFAULT));
        return true;
    }
    if (s_page != SETTINGS_UPGRADE) return false;
    if (redraw == APP_REDRAW_PAGE) {
        display_main_transition_cancel();
        render(ctx, ctx->fb);
        guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, DISPLAY_REFRESH_DETAIL, (EpdRect){0, 0, UI_LOCK_WIDTH, UI_NAV_REFRESH_END}, DISPLAY_REFRESH_DEFAULT));
        return true;
    }
    if (redraw == APP_REDRAW_AREA) {
        guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, DISPLAY_REFRESH_FEEDBACK, upgrade_progress_area(), DISPLAY_REFRESH_DEFAULT));
        return true;
    }
    return false;
}

const app_desc_t app_device_settings = {
    .title = "设置 Settings", .detail = "显示、连接与设备", .enter_full = false,
    .owns_keys = true, .menu_handle_enabled = no_menu_handle, .modal_input_owned = settings_modal_input_owned,
    .edge_back = settings_edge_back, .horizontal_zone = settings_zone, .step_tab = settings_step_tab,
    .main_page_visible = main_page_visible,
    .on_enter = on_enter, .on_exit = settings_exit, .on_before_lock = on_before_lock, .render = render, .on_tick = on_tick, .on_gesture = on_gesture, .on_key = on_key,
    .present = settings_present,
    .on_media_lost=settings_media_lost, .on_media_ready=settings_media_ready,
};
