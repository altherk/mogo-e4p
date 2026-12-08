/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 用户 2026-11-11 修订：锁屏样式改为六类缩略图及同页选择，图片加载独立于绘图和输入。
 * User revision: lock styles use six thumbnails and inline choices, with image I/O outside drawing/input.
 * 用户实屏反馈：锁屏样式保留小图，加载完成只整屏定稿一次，避免逐张局刷导致文字变灰。
 * Device feedback: retain thumbnails and settle completed batches once to avoid faded text from repeated partial updates.
 * 用户新增：阅读票根提供透明或封面背景，独立记忆选择并在保存失败时保留原值。
 * User addition: tickets offer transparent/cover backgrounds with independent persistence and failed-save retention.
 * 用户 2026-11-11 确认：蓝牙设置采用 WiFi 同款状态卡和分页列表，设备详情管理配对，按键学习留在动作行内。
 * Approved revision: Bluetooth uses WiFi-style cards/paging, peer details and inline learning.
 * 中文：分组设置页；网络短时对时后 PMU 持续走时，开机恢复系统时钟。
 * English: Grouped settings; temporary WiFi sync seeds the PMU, whose RTC restores time at boot.
 * 冻结：设置列表滚动只刷新列表内容，拖动中不周期插入黑白清屏。
 * Frozen: Settings scrolling updates list content only; never insert periodic black/white wipes during a drag.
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
 * 用户修订：设置题头与列表周围留白保持纯白，普通主页切入/周期整理复用书架同轮分区输出；题头柔和，内容白像素只向白擦除，灰阶保留。手动全刷和水波纹切页节奏保持。
 * User revision: keep setting chrome/list whitespace white. Ordinary root entry/periodic cleanup reuse simultaneous shelf regions with soft chrome, directional white content and preserved grays. Retain manual full refresh and ripple navigation pacing.
 * 冻结（用户修订）：仅主列表用短 DU 跟手预览；为避免连续滑动被慢刷打断，松手空闲满 0.8 秒才做一次局部 GL16，再触摸则重新计时。主列表纵拖容差仍为 12 px，按实距跟手且无惯性；子页仍离散翻页。
 * Frozen (user revision): only the root list uses short DU tracking. To avoid stalling consecutive swipes, settle once with local GL16 after 0.8 seconds without touch; a new touch restarts the idle window. Keep 12 px vertical slop, exact displacement, no inertia and discrete selector paging.
 * 冻结（用户修订）：清理实屏对照开关与采集后，设置主列表短 DU 正式使用 FOLLOW 前 6 相；其他 FOLLOW 用途仍为 8 相。
 * Frozen (user revision): with comparison flags and instrumentation removed, the Settings root uses the first six FOLLOW phases; all other FOLLOW users retain eight.
 * 冻结（用户修订）：空闲 GL16 只对旧墨留下的纯白位置做六次推白，不扩大区域、不推黑、不加中间画面或第二遍扫描。
 * Frozen (user revision): idle GL16 gives six white pushes only to final-white old ink, without a wider mask, dark pushes, an intermediate frame or a second scan.
 * 用户继续优化持续跟手：仅用同次触摸的可信预览复用重叠像素；交互、波形和灰阶定稿不变。
 * User requests better sustained tracking: reuse trusted overlap only within the same contact; retain input, waveforms and grayscale settle.
 * 用户使用自定义字体：以内建或外部字形的实际边界保护复用，不切换字体或改字号。
 * Support the user's custom face: protect overlap with actual ink bounds without changing the face or size.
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
#include "ui_avatar.h"
#include "ui_builtin_image.h"
#include "image_decode.h"
#include "book_search.h"
#include "book_store.h"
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
#include "display_list.h"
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

static void fit_value(char *value, int width);
static void settings_prepare_profile(void);
static void settings_card(uint8_t *fb, EpdRect rect, int radius, uint8_t fill, uint8_t edge);
static char s_notice[96];
static system_log_status_t s_syslog_ui;
static bool s_syslog_clear_confirm;
static int64_t s_syslog_next_ms;
static char s_power_log_mac[sizeof("00:00:00:00:00:00")];

static const EpdRect s_syslog_toggle_rect = {36, 268, 612, 126};
static const EpdRect s_syslog_clear_rect = {36, 564, 612, 74};
static const EpdRect s_battlog_toggle_rect = {36, 750, 612, 126};
// 主页刷新模式只列出普通与水波纹；快刷已撤下，旧设置加载时回落普通。
// Main-page refresh lists ordinary and water only; fast was retired and stored values fall back to ordinary.
static const app_main_refresh_mode_t s_main_refresh_choices[] = {
    APP_MAIN_REFRESH_NORMAL, APP_MAIN_REFRESH_WATER,
};
#define MAIN_REFRESH_CHOICE_COUNT ((int)(sizeof(s_main_refresh_choices) / sizeof(s_main_refresh_choices[0])))
typedef enum { SETTINGS_MAIN, SETTINGS_WIFI, SETTINGS_NETWORK, SETTINGS_TIME,
               SETTINGS_TIME_EDIT, SETTINGS_SHELF_STYLE, SETTINGS_SYSTEM_FONT,
               SETTINGS_SYSTEM_SIZE, SETTINGS_SYSTEM_CONTRAST, SETTINGS_MAIN_REFRESH, SETTINGS_LOCK_STYLE,
               SETTINGS_READING_BG,
               SETTINGS_CONFIG, SETTINGS_UPGRADE, SETTINGS_BOOT,
               SETTINGS_POWER_SLEEP, SETTINGS_AUTO_LOCK, SETTINGS_HAPTIC,
               SETTINGS_POWER_LOG, SETTINGS_BATT_CALIBRATION, SETTINGS_CHARGE_CURRENT,
               SETTINGS_PROFILE, SETTINGS_AVATAR,
               SETTINGS_BLUETOOTH,
               SETTINGS_MEMORY,
               SETTINGS_QUICK_BAR,
               SETTINGS_LOCK_PIN, SETTINGS_PIN_ENTRY, SETTINGS_TEXT_EDIT, SETTINGS_GESTURES } settings_page_t;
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
    NETWORK_TOGGLE_Y = 272,
    NETWORK_TOGGLE_H = 126,
    NETWORK_ROUTE_SECTION_Y = 434,
    NETWORK_ROUTE_ROW_Y = 472,
    NETWORK_ROW_H = 70,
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
static int s_main_scroll;
static bool s_scroll_present_pending;
enum { LIST_TOP = 160, LIST_HEIGHT = UI_NAV_REFRESH_END - LIST_TOP, LIST_RULE_X = 88,
       LIST_RULE_WIDTH = 544, LIST_VERTICAL_SLOP_PX = 12, LIST_REPAINT_EDGE = 48, LIST_SETTLE_IDLE_MS = 800 };
static const EpdRect s_list_area = {0, LIST_TOP, UI_LOCK_WIDTH, LIST_HEIGHT};
typedef struct {
    bool cellular, learning, calibrated;
    network_route_t route;
    unsigned charge_ma, scale, contrast;
    int language;
} list_live_t;
typedef struct { int title, profile_bottom, version_top; } list_repaint_bounds_t;
enum { LIST_CONNECTION, LIST_DISPLAY, LIST_PERSONAL, LIST_MAINTENANCE, LIST_POWER, LIST_GROUP_COUNT };
static const char *const s_list_title[LIST_GROUP_COUNT] = {"连接与时间", "显示", "个性化功能", "升级和恢复", "电源管理"};
static struct {
    bool contact, dragging, released, rendered, bounds_valid;
    int origin, target, limit;
    list_live_t shown;
    list_repaint_bounds_t bounds;
} s_drag;
// 新接触或手势取消可以丢弃待提交坐标，但已上屏的预览仍需恢复灰阶。
// A new contact or canceled gesture drops pending coordinates, but the committed preview still needs grayscale.
static bool s_list_preview;
static int64_t s_list_settle_at_ms;

static void list_drag_reset(void) {
    memset(&s_drag, 0, sizeof(s_drag));
}

static void list_drag_retouch(void) {
    list_drag_reset();
    s_list_settle_at_ms = 0;
}

static void list_drag_discard(void) {
    display_list_ghost_reset();
    list_drag_retouch();
    s_list_preview = false;
}
static int s_font_page, s_wallpaper_page;
static bool s_sync_pending, s_sync_waiting;
static bool s_font_sync_confirm;
static char s_font_sync_path[TTF_FONT_PATH_MAX];
static bool s_config_confirm;
typedef enum { RECOVERY_IDLE, RECOVERY_CONFIRM, RECOVERY_PENDING, RECOVERY_RESULT } recovery_view_t;
static recovery_view_t s_recovery;
static bool s_recovery_automatic, s_recovery_return, s_recovery_confirm_visible;
static bool s_config_restore_pending;
static int64_t s_config_ignore_through_ms;
static const EpdRect s_config_save_button = {36, 561, 612, 83};
static const EpdRect s_config_restore_button = {36, 681, 612, 83};
static const EpdRect s_config_restore_feedback = {36, 561, 612, 298};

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
static int settings_profile_height(void) { return 106; }
static int settings_main_row_height(void) {
    return 82;
}
#define SETTINGS_ROW_H settings_main_row_height()
#define SETTINGS_DISPLAY_ROWS 9
#define SETTINGS_PERSONAL_ROWS 9
// BOOT 刷机入口已按用户要求从设置列表撤下；页面代码保留，恢复入口只需加回一行。
// The BOOT flashing entry is hidden per the user's request; the page stays, re-adding one row restores it.
#define SETTINGS_MAINTENANCE_ROWS 2
#define SETTINGS_WIRELESS_Y (180 + settings_profile_height() + 77)
static int settings_wireless_rows(void) {
    network_status_t network = {0};
    network_service_get_status(&network);
    return network.cellular_capable ? 4 : 3;
}
#define SETTINGS_DISPLAY_Y (SETTINGS_WIRELESS_Y + settings_wireless_rows() * SETTINGS_ROW_H + 78)
#define SETTINGS_PERSONAL_Y (SETTINGS_DISPLAY_Y + SETTINGS_DISPLAY_ROWS * SETTINGS_ROW_H + 78)
#define SETTINGS_MAINTENANCE_Y (SETTINGS_PERSONAL_Y + SETTINGS_PERSONAL_ROWS * SETTINGS_ROW_H + 78)
// 电源管理集中充电档位、本机电量学习及日志。/ Power management groups charge profiles, local battery learning and logging.
#define SETTINGS_POWER_ROWS 3
#define SETTINGS_POWER_Y (SETTINGS_MAINTENANCE_Y + SETTINGS_MAINTENANCE_ROWS * SETTINGS_ROW_H + 78)
// 设置行图标：32 像素盒，在行高 68 里垂直居中；墨色统一，避免一行一个灰度。
// Setting row icons: a 32 px box centred in the 68 px row with one shared ink level.
#define SETTINGS_ICON_PX 32
#define SETTINGS_ICON_INK 0x58
// 版本行排在最后一组下方，是列表的最后一行内容；间距按行距留白，不跟设置组抢位置。
// The version footer follows the last group as the list's final content line, spaced like a group
// gap so it never crowds the settings.
#define SETTINGS_VERSION_GAP 40
static int settings_version_center_y(void) {
    return SETTINGS_POWER_Y + SETTINGS_POWER_ROWS * SETTINGS_ROW_H + SETTINGS_VERSION_GAP
           + ui_text_effective_px(20) / 2;
}
// 主页面滚动上限：把版本行完整推到导航栏之上，多留 12px 余量。
// Main-page scroll limit: bring the whole version line above the nav bar with 12 px to spare.
static int settings_scroll_max(void) {
    return settings_version_center_y() + (ui_text_effective_px(20) + 1) / 2
           - UI_NAV_REFRESH_END + 12;
}
#define SETTINGS_SCROLL_MAX settings_scroll_max()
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
static EpdRect system_font_sync_button(bool sync) { return (EpdRect){sync ? 351 : 72,683,261,74}; }
static void draw_system_font_sync(uint8_t *fb) {
    // 仅一个有界弹窗，不额外打开阅读字体。/ One bounded dialog; never load the reading face here.
    settings_card(fb,(EpdRect){48,389,588,401},28,UI_GRAY_WHITE,0x58);
    ui_text_fixed_vc(fb,342,448,32,"同步到阅读字体？",EPD_DRAW_ALIGN_CENTER,false);
    char name[80]; snprintf(name,sizeof(name),ui_tr("已选择「%s」"),ui_tr(system_font_label(s_font_sync_path)));
    while (ui_text_fixed_width_px(27,name) > 520 && strlen(name) > 6) {
        size_t n = strlen(name) - 1;
        while (n && ((unsigned char)name[n] & 0xc0) == 0x80) --n;
        name[n] = 0;
    }
    ui_text_fixed_vc(fb,342,516,27,name,EPD_DRAW_ALIGN_CENTER,false);
    ui_text_fixed_vc(fb,342,570,ui_text_fit_px(24,532,42,"是否让阅读正文也使用这个字体？"),"是否让阅读正文也使用这个字体？",EPD_DRAW_ALIGN_CENTER,false);
    const char *hint = s_notice[0] ? s_notice : "不同步时，保留原来的阅读字体。";
    ui_text_fixed_vc(fb,342,614,ui_text_fit_px(23,532,42,hint),hint,EPD_DRAW_ALIGN_CENTER,false);
    for (int i=0;i<2;++i) {
        EpdRect r=system_font_sync_button(i);
        settings_card(fb,r,20,i ? UI_GRAY_BLACK : UI_GRAY_WHITE,0x58);
        ui_text_fixed_vc(fb,r.x+r.width/2,r.y+r.height/2,25,i ? "同步阅读字体" : "仅系统字体",EPD_DRAW_ALIGN_CENTER,i);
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

// 公历日期转 UTC 天数；界面统一按北京时间 UTC+8 编辑。
// Convert a Gregorian date to UTC days; the editor uses Beijing time (UTC+8).
static int64_t civil_days(int year, int month, int day) {
    year -= month <= 2;
    int era = year / 400;
    int yoe = year - era * 400;
    int doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (int64_t)era * 146097 + doe - 719468;
}

static void time_open(void) {
    time_t now = time(NULL);
    if (now < 1704067200) {
        const pmu_snapshot_t *pmu = device_power_get();
        if (pmu && pmu->time_synced && pmu->unix_sec >= 1704067200) now = pmu->unix_sec;
    }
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
        time_t local = now + 8 * 3600;
        gmtime_r(&local, &date);
        s_year = date.tm_year + 1900; s_month = date.tm_mon + 1; s_day = date.tm_mday;
        s_hour = date.tm_hour; s_minute = date.tm_min;
    }
    s_notice[0] = 0;
    s_page = SETTINGS_TIME_EDIT;
}

static void time_adjust(int field, int step) {
    if (field == 0) s_year = s_year + step > 2099 ? 2024 : s_year + step < 2024 ? 2099 : s_year + step;
    if (field == 1) s_month = s_month + step > 12 ? 1 : s_month + step < 1 ? 12 : s_month + step;
    if (field == 2) s_day = s_day + step > days_in_month(s_year, s_month) ? 1 :
                            s_day + step < 1 ? days_in_month(s_year, s_month) : s_day + step;
    if (field == 3) s_hour = (s_hour + step + 24) % 24;
    if (field == 4) s_minute = (s_minute + step + 60) % 60;
    if (s_day > days_in_month(s_year, s_month)) s_day = days_in_month(s_year, s_month);
}

static bool time_save(void) {
    int64_t epoch = civil_days(s_year, s_month, s_day) * 86400 +
                    s_hour * 3600 + s_minute * 60 - 8 * 3600;
    if (epoch < 1704067200 || epoch > 4102444799LL) return false;
    struct timeval tv = {.tv_sec = (time_t)epoch, .tv_usec = 0};
    if (settimeofday(&tv, NULL)) return false;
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
    TIME_ROW_CURRENT_Y = 296,
    TIME_ROW_AUTO_Y = 380,
    TIME_ROW_WIFI_Y = 470,
    TIME_ROW_MANUAL_Y = 560,
    TIME_ROW_HIT_H = 70,
    TIME_LAST_LINE_Y = 660,
    TIME_HINT_LINE_Y = 700,
    TIME_ADVICE_LINE_Y = 740,
    TIME_NOTICE_LINE_Y = 830,
};

// 上次对时按"多久以前"显示比记日期好读；从未对时和时钟无效另说。
// The last sync reads better as an age than as a date; never-synced and an invalid clock differ.
static void time_last_sync_text(char *out, size_t cap) {
    uint32_t last = app_settings_time_sync_last();
    time_t now = time(NULL);
    if (!last) { snprintf(out, cap, ui_tr("上次对时：从未")); return; }
    if (now < 1704067200) {
        struct tm tm;
        time_t local = (time_t)last + 8 * 3600;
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

// 自动对时能否生效取决于开关与已保存的网络，缺哪一样就说哪一样。
// Auto-sync needs the switch and a saved network; name whichever one is missing.
static void time_auto_hint(char *out, size_t cap) {
    if (!app_settings_auto_time_sync()) {
        snprintf(out, cap, ui_tr("自动对时已关闭，只能按上面的按钮手动对时。"));
        return;
    }
    network_status_t network = {0};
    network_service_get_status(&network);
    char ssid[33];
    bool saved_wifi = false;
    (void)wifi_transfer_get_saved_wifi(ssid, &saved_wifi);
    const bool wifi_configured = saved_wifi || network.wifi_enabled || network.wifi_ready;
    const bool cellular_available = network.cellular_capable && network.cellular_enabled;
    if (!wifi_configured && !cellular_available) {
        snprintf(out, cap, ui_tr("自动对时需要先启用 Wi-Fi 或 4G 网络。"));
        return;
    }
    snprintf(out, cap, ui_tr("自动对时每 6 小时一次。"));
}

static void back_header(uint8_t *fb, const char *title) {
    ui_nav_back(fb, 36, 79);
    ui_text_box(fb, (EpdRect){108, 72, 468, 70}, 34, title, EPD_DRAW_ALIGN_CENTER, false);
    settings_divider(fb, 174, 36, 612);
}

static EpdRect standby_mode_rect(unsigned row, bool timed) {
    return (EpdRect){36, 300 + (int)row * 154, 612, row == 2 && timed ? 222 : 132};
}

static EpdRect standby_duration_rect(unsigned column) {
    return (EpdRect){64 + (int)column * 188, 738, 172, 66};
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

// 中部已复用时，绘制器只需要生成两端；仍用原来的视口可见性判定。
// When the middle is reused, the painter only needs the ends; keep the original visibility gates.
static bool list_repaint_hits(EpdRect keep, int top, int bottom) {
    return !keep.height || top < keep.y || bottom > keep.y + keep.height;
}

static void setting_group(uint8_t *fb, int title_y, const char *title,
                          int card_y, const int icons[], const char *const labels[],
                          const char *const values[], int count, EpdRect keep) {
    const int row_height = SETTINGS_ROW_H;
    title_y -= s_main_scroll;
    card_y -= s_main_scroll;
    // 屏外的行不测字、不生成字形；保留卡片边界与原滚动坐标。
    // Skip off-screen glyph work while preserving card boundaries and scroll coordinates.
    if (card_y + count * row_height <= 160 || title_y >= UI_NAV_TOP) return;
    const int title_px = ui_text_effective_px(20);
    // 无行框约束的组标题继续完整绘制；可能超出标称字号的部分由保护带覆盖。
    // Always draw unboxed titles; the repaint guards account for ink beyond their nominal height.
    if (title_y + title_px > LIST_TOP && title_y < UI_NAV_TOP)
        ui_text(fb, 42, title_y, 20, title, EPD_DRAW_ALIGN_LEFT, false);
    if (list_repaint_hits(keep, card_y, card_y + count * row_height))
        settings_card(fb, (EpdRect){36, card_y, 612, count * row_height}, 22,
                      UI_GRAY_WHITE, 0x70);
    for (int i = 0; i < count; ++i) {
        int y = card_y + i * row_height;
        if (y + row_height <= 160 || y >= UI_NAV_TOP || !list_repaint_hits(keep, y, y + row_height)) continue;
        if (i) settings_divider(fb, y, LIST_RULE_X, LIST_RULE_WIDTH);
        setting_icon(fb, icons[i], 67, y + row_height / 2);
        settings_pair(fb, (EpdRect){100, y+4, 494, row_height-8}, 25, labels[i], 20, values[i]);
        // 导航是图标，不依赖用户字体是否包含 › 字形，也不会被截短掉。
        // Navigation is an icon, independent of the font cmap and value truncation.
        ui_draw_icon(fb,625,y+row_height/2,26,UI_ICON_CHEVRON_RIGHT,UI_GRAY_BLACK);
    }
}

static void setting_toggle_track(uint8_t *fb, EpdRect track, bool active) {
    ui_fill_round_rect(fb, track, 19, active ? 0x58 : 0xc4);
    int cx = active ? track.x + 49 : track.x + 20;
    epd_fill_circle(cx, track.y + 19, 16, UI_GRAY_WHITE, fb);
    epd_draw_circle(cx, track.y + 19, 16, UI_GRAY_BLACK, fb);
}

static void setting_toggle(uint8_t *fb, int y, const char *title, const char *detail, bool active) {
    settings_card(fb, (EpdRect){36, y, 612, 126}, 22, UI_GRAY_WHITE, 0x70);
    ui_text_box(fb, (EpdRect){59, y+10, 478, 54}, 27, title, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){59, y+66, 478, 50}, 19, detail, EPD_DRAW_ALIGN_LEFT, false);
    setting_toggle_track(fb, (EpdRect){555, y + 43, 69, 39}, active);
}

enum { SHELF_STYLE_CARD_COUNT = 4 };
static EpdRect shelf_style_card(int index) {
    return index < 2 ? (EpdRect){36, 263 + index * 300, 612, 277} :
                       (EpdRect){36 + (index - 2) * 314, 863, 298, 230};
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
    static const uint8_t ids[] = {1, 2, 5, APP_SHELF_STYLE_NOTEPAD};
    return ids[index];
}
static const char *shelf_style_name(uint8_t style) {
    if (style == APP_SHELF_STYLE_NOTEPAD) return "便签本";
    return style == 5 ? "列表书架" : style == 1 ? "深色书轨" : "亚克力书架";
}
static void draw_compact_shelf_style(uint8_t *fb, EpdRect card, uint8_t style, bool active) {
    const EpdRect art = {card.x + 22, card.y + 13, card.width - 44, 145};
    if (style == APP_SHELF_STYLE_NOTEPAD) {
        ui_notepad_thumbnail(fb, art);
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
    int x = card.x + 22, cy = card.y + 179, rx = card.x + card.width - 35;
    ui_text_fixed_vc(fb, x, cy, title_px > 30 ? 30 : title_px, shelf_style_name(style), EPD_DRAW_ALIGN_LEFT, false);
    ui_text_fixed_vc(fb, x, card.y + 207, detail_px > 22 ? 22 : detail_px,
                     style == APP_SHELF_STYLE_NOTEPAD ? "无封面 · 每页 10 本" : "含封面 · 每页 4 本", EPD_DRAW_ALIGN_LEFT, false);
    epd_draw_circle(rx, cy, 13, UI_GRAY_BLACK, fb);
    if (active) epd_fill_circle(rx, cy, 6, UI_GRAY_BLACK, fb);
}

static void draw_style_thumbnail(uint8_t *fb, int style, int top, bool titles, bool progress) {
    if (top < 242 || top + 170 >= UI_NAV_TOP) return;
    const int left = 99;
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
    if (style == 1) {
        ui_fill_rect_fast((EpdRect){left, top + 143, 486, 16}, UI_GRAY_BLACK, fb);
        ui_hairline(fb, top + 143, left, 486, 0x80);
    } else if (style == 2) {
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

enum { QUICK_SETTINGS_TOP = 286, QUICK_SETTINGS_ROW_H = 70 };
static void quick_settings_render(uint8_t *fb) {
    static const char *const labels[APP_QUICK_ITEM_COUNT] = {
        "WiFi", "蓝牙", "全屏刷新", "前光", "移动网络", "旋转锁定", "触摸震动", "内存清理", "锁屏", "截屏"};
    const app_quick_layout_t *layout = app_settings_quick_layout();
    back_header(fb, "快捷栏管理");
    char summary[64];
    snprintf(summary, sizeof(summary), ui_tr("已选 %u / %u · 最多两排，每排四个"), layout->count, APP_QUICK_MAX_VISIBLE);
    ui_text_fixed(fb, 36, 206, 22, summary, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_fixed(fb, 36, 242, 20, s_quick_notice[0] ? s_quick_notice : "点按名称显示或隐藏，右侧箭头调整位置", EPD_DRAW_ALIGN_LEFT, false);
    for (unsigned i = 0; i < APP_QUICK_ITEM_COUNT; ++i) {
        const int cy = QUICK_SETTINGS_TOP + (int)i * QUICK_SETTINGS_ROW_H + QUICK_SETTINGS_ROW_H / 2;
        const bool visible = i < layout->count;
        settings_card(fb, (EpdRect){36, cy - 31, 612, 62}, 14, visible ? 0xe0 : UI_GRAY_WHITE, 0x90);
        ui_draw_round_rect(fb, (EpdRect){62, cy - 14, 28, 28}, 5, UI_GRAY_BLACK);
        if (visible) ui_draw_icon(fb, 76, cy, 24, UI_ICON_CHECK, UI_GRAY_BLACK);
        ui_text_fixed_vc(fb, 112, cy, 26, labels[layout->order[i]], EPD_DRAW_ALIGN_LEFT, false);
        char position[24];
        if (visible) snprintf(position, sizeof(position), "%u-%u", i / 4 + 1, i % 4 + 1);
        else snprintf(position, sizeof(position), ui_tr("隐藏"));
        ui_text_fixed_vc(fb, 426, cy, 20, position, EPD_DRAW_ALIGN_CENTER, false);
        ui_draw_icon(fb, 516, cy, 30, UI_ICON_CHEVRON_UP, visible && i > 0 ? UI_GRAY_BLACK : 0xc0);
        ui_draw_icon(fb, 596, cy, 30, UI_ICON_CHEVRON_DOWN, visible && i + 1 < layout->count ? UI_GRAY_BLACK : 0xc0);
    }
    settings_card(fb, (EpdRect){36, 1006, 612, 64}, 16, UI_GRAY_WHITE, 0x70);
    ui_text_fixed_vc(fb, 342, 1038, 24, "恢复默认", EPD_DRAW_ALIGN_CENTER, false);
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
    if (ui_rect_hit((EpdRect){36, 1006, 612, 64}, ev->x0, ev->y0)) {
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
    return (EpdRect){36, 394 + (int)index * 158, 612, 136};
}

static const char *charge_current_label(unsigned current) {
    for (unsigned i = 0; i < sizeof(s_charge_choices) / sizeof(s_charge_choices[0]); ++i) {
        if (current == s_charge_choices[i].current) return s_charge_choices[i].name;
    }
    return "暂不可用";
}

static void power_log_enter(int64_t now_ms) {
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
    back_header(fb, "日志调试");
    section(fb, 224, "系统日志");
    setting_toggle(fb, s_syslog_toggle_rect.y, "写入系统日志", "记录重启、刷新与字体异常",
                   app_settings_sys_log());
    settings_card(fb, (EpdRect){36, 412, 612, 134}, 20, UI_GRAY_WHITE, 0x70);
    if (!s_syslog_ui.sd_ready) {
        ui_text_box(fb, (EpdRect){58, 424, 568, 38}, 23, "TF 卡未挂载，插卡后自动写入", EPD_DRAW_ALIGN_LEFT, false);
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
        ui_text_box(fb, (EpdRect){58, 424, 568, 38}, 23, stats, EPD_DRAW_ALIGN_LEFT, false);
    }
    if (s_syslog_ui.dropped_lines > 0 || s_syslog_ui.io_errors > 0) {
        char warn[96];
        snprintf(warn, sizeof(warn), ui_tr("跳过 %lu · 写入失败 %lu"),
                 (unsigned long)(s_syslog_ui.dropped_lines + s_syslog_ui.dropped_critical),
                 (unsigned long)s_syslog_ui.io_errors);
        ui_text_box(fb, (EpdRect){58, 466, 568, 34}, 21, warn, EPD_DRAW_ALIGN_LEFT, false);
    } else {
        ui_text_box(fb, (EpdRect){58, 466, 568, 34}, 21, "保存至 /logs/sys.log，支持 WiFi 传书下载", EPD_DRAW_ALIGN_LEFT, false);
    }
    ui_text_box(fb, (EpdRect){58, 504, 568, 32}, 20, "默认关闭；开启立即生效，上限 8 MB 自动覆盖", EPD_DRAW_ALIGN_LEFT, false);
    ui_draw_button(fb, s_syslog_clear_rect,
                   s_syslog_clear_confirm ? "再次点击确认清空" : "清空系统日志",
                   s_syslog_clear_confirm);
    if (s_notice[0]) {
        ui_text_box(fb, (EpdRect){48, 650, 588, 36}, 22, s_notice, EPD_DRAW_ALIGN_LEFT, false);
    }
    section(fb, 706, "电量校准日志");
    setting_toggle(fb, s_battlog_toggle_rect.y, "写入 batt.log", "每分钟记录电压、电流与充电状态",
                   app_settings_batt_log());
    ui_text_box(fb, (EpdRect){48, 896, 588, 38}, 22, "写入 TF 卡根目录 batt.log，同时输出到串口", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){48, 938, 588, 38}, 22, "卡不在或正在 USB 读卡时自动跳过", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){48, 980, 588, 38}, 22, "关闭后不再创建文件；默认关闭，立即生效", EPD_DRAW_ALIGN_LEFT, false);
    char mac_line[96];
    snprintf(mac_line, sizeof(mac_line), ui_tr("本机 Wi-Fi MAC 地址：%s"),
             s_power_log_mac[0] ? s_power_log_mac : ui_tr("暂不可用"));
    ui_text_box(fb, (EpdRect){48, 1040, 588, 44}, 24, mac_line, EPD_DRAW_ALIGN_LEFT, false);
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

    // 状态区只标档位，不模拟电量或充电进度。/ The status block shows the profile, not charge progress.
    ui_fill_round_rect(fb, (EpdRect){36, 212, 612, 154}, 20, UI_GRAY_BLACK);
    ui_text_box(fb, (EpdRect){64, 231, 440, 38}, 23, "当前档位", EPD_DRAW_ALIGN_LEFT, true);
    ui_text_box(fb, (EpdRect){64, 268, 440, 83}, 48, charge_current_label(current), EPD_DRAW_ALIGN_LEFT, true);
    epd_draw_circle(574, 289, 38, UI_GRAY_WHITE, fb);
    ui_draw_icon(fb, 574, 289, 43, UI_ICON_ZAP, UI_GRAY_WHITE);

    for (unsigned i = 0; i < sizeof(s_charge_choices) / sizeof(s_charge_choices[0]); ++i) {
        const EpdRect box = charge_choice_rect(i);
        const bool active = current == s_charge_choices[i].current;
        settings_card(fb, box, 20, UI_GRAY_WHITE, UI_GRAY_BLACK);
        ui_text_box(fb, (EpdRect){64, box.y + 16, 475, 52}, 34, s_charge_choices[i].name,
                    EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){64, box.y + 76, 552, 42}, 22, s_charge_choices[i].rating,
                    EPD_DRAW_ALIGN_LEFT, false);
        if (active) {
            epd_fill_circle(600, box.y + 43, 19, UI_GRAY_BLACK, fb);
            ui_draw_icon(fb, 600, box.y + 43, 24, UI_ICON_CHECK, UI_GRAY_WHITE);
        } else {
            epd_draw_circle(600, box.y + 43, 18, current ? UI_GRAY_BLACK : UI_GRAY_LIGHT, fb);
        }
    }

    const int footer_y = charge_choice_rect(sizeof(s_charge_choices) / sizeof(s_charge_choices[0]) - 1).y + 185;
    settings_divider(fb, footer_y, 36, 612);
    const char *notice = !current ? "重启设备后再试" :
        s_notice[0] ? s_notice : "点按卡片切换，重启后保留";
    ui_text_box(fb, (EpdRect){36, footer_y + 22, 612, 53}, 27, notice, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){36, footer_y + 92, 612, 49}, 23, "实际速度受充电器、线材和电量影响。",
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
    setting_toggle(fb, 272, "自动电量校准(beta)", "按本机放电学习", status.enabled);
    section(fb, 438, "学习状态");
    ui_text_box(fb, (EpdRect){48, 482, 588, 42}, 28, status.applied ? "已应用部分校准" :
            !status.enabled ? "学习已停止" : status.sampled_bins ? "正在学习" : "等待有效样本", EPD_DRAW_ALIGN_LEFT, false);
    char coverage[96];
    snprintf(coverage, sizeof(coverage), ui_tr("已有样本 %u / %u 个区间，可信 %u 个"),
             (unsigned)status.sampled_bins, (unsigned)status.total_bins, (unsigned)status.trusted_bins);
    ui_text_box(fb, (EpdRect){48, 530, 588, 40}, 23, coverage, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){48, 578, 588, 40}, 23, "正常使用即可，学习需要多次有效放电", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){48, 620, 588, 40}, 23, "未覆盖区间继续使用系统估算", EPD_DRAW_ALIGN_LEFT, false);
    if (!status.enabled)
        ui_text_box(fb, (EpdRect){48, 662, 588, 40}, 23, "停止学习，已有校准继续生效", EPD_DRAW_ALIGN_LEFT, false);
    ui_draw_button(fb, (EpdRect){36, 706, 612, 78}, s_batt_calibration_confirm ?
                   "确认重置校准" : "重置校准", false);
    if (s_notice[0] || status.save_error)
        ui_text_box(fb, (EpdRect){48, 836, 588, 52}, 22, status.save_error ? "校准保存失败，请重试" : s_notice,
                EPD_DRAW_ALIGN_LEFT, false);
    ui_nav_draw(fb, 3);
    return;
}

static app_redraw_t batt_calibration_touch(int x, int y) {
    if (ui_rect_hit((EpdRect){36, 272, 612, 126}, x, y)) {
        device_power_batt_calibration_status_t status;
        device_power_get_batt_calibration(&status);
        const esp_err_t err = device_power_set_batt_calibration(!status.enabled);
        s_batt_calibration_confirm = false;
        snprintf(s_notice, sizeof(s_notice), "%s", err == ESP_OK ?
                 (status.enabled ? ui_tr("停止学习，已有校准继续生效") : ui_tr("已开启，等待有效放电样本")) : ui_tr("开关保存失败，请重试"));
        device_power_get_batt_calibration(&s_batt_calibration_status);
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit((EpdRect){36, 706, 612, 78}, x, y)) {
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

static EpdRect gesture_width_rect(int index) { return (EpdRect){36 + 208 * index, 470, 196, 88}; }
static void draw_gestures(uint8_t *fb) {
    bool enabled = app_settings_gestures();
    back_header(fb, "手势操作");
    setting_toggle(fb, 232, "手势操作", "从两侧边缘向内滑动返回", enabled);
    section(fb, 418, "边缘宽度");
    const char *const widths[] = {"窄", "标准", "宽"};
    for (int i = 0; i < 3; ++i) {
        EpdRect r = gesture_width_rect(i);
        if (enabled) ui_draw_button(fb, r, widths[i], app_settings_gesture_width() == (unsigned)i);
        else ui_text_box(fb, r, 26, widths[i], EPD_DRAW_ALIGN_CENTER, false);
    }
    // 按实际屏宽比例标出双侧起手区；只在设置改变时重画。/ Show both edge zones to scale, with no tracking refresh.
    const int edge = 612 * app_settings_gesture_edge_px() / 684;
    EpdRect strip = {36, 591, 612, 49};
    ui_draw_control_frame(fb, strip, 0, enabled ? 0x70 : 0xc0);
    if (enabled) {
        ui_fill_rect_fast((EpdRect){38, 593, edge - 2, 45}, 0xb0, fb);
        ui_fill_rect_fast((EpdRect){648 - edge, 593, edge - 2, 45}, 0xb0, fb);
        for (int side = 0; side < 2; ++side) {
            int sign = side ? -1 : 1, x = side ? 636 : 48, tip = x + sign * 69;
            epd_draw_line(x, 615, tip, 615, UI_GRAY_BLACK, fb);
            epd_draw_line(tip - sign * 10, 606, tip, 615, UI_GRAY_BLACK, fb);
            epd_draw_line(tip - sign * 10, 624, tip, 615, UI_GRAY_BLACK, fb);
        }
    }
    section(fb, 682, "手势说明");
    const char *const tips[] = {"边缘向内滑：返回上一级", "内部横滑：切换标签或主界面"};
    for (int i = 0; i < (int)(sizeof(tips) / sizeof(tips[0])); ++i)
        ui_text_box(fb, (EpdRect){48, 726 + 68 * i, 588, 56}, 25, tips[i], EPD_DRAW_ALIGN_LEFT, false);
    if (s_notice[0]) ui_text_box(fb, (EpdRect){48, 968, 588, 64}, 24, s_notice, EPD_DRAW_ALIGN_LEFT, false);
    ui_nav_draw(fb, 3);
}
static const EpdRect recovery_entry = {36, 1016, 612, 72};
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
    s_config_confirm = false;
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
        ui_text_box(fb, s_config_restore_button, 26, "正在恢复，请稍候…", EPD_DRAW_ALIGN_CENTER, false);
        return;
    }
    ui_draw_button(fb, s_config_save_button, "保存当前配置到 TF 卡", false);
    ui_draw_button(fb, s_config_restore_button,
                   s_config_confirm ? "再次点按，确认恢复配置" : "从 TF 卡恢复配置", false);
    if (s_notice[0]) ui_text_box(fb, (EpdRect){48, 819, 588, 40}, 21, s_notice, EPD_DRAW_ALIGN_LEFT, false);
    ui_draw_button(fb, recovery_entry, "重建机内阅读存储", false);
}

static void paint_main_list(uint8_t *fb);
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
    if (s_page == SETTINGS_MEMORY) {
        back_header(fb, "内存管理");
        memory_render_content(fb);
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_LOCK_PIN) {
        back_header(fb, "锁屏密码");
        row(fb, 266, "四位数字密码", !lock_pin_available() ? "暂不可用" : lock_pin_enabled() ? "已开启" : "已关闭", false);
        if (!lock_pin_available()) ui_text_vc(fb, 342, 408, 24, "锁屏设置暂不可用", EPD_DRAW_ALIGN_CENTER, false);
        else if (lock_pin_enabled()) {
            row(fb, 406, "修改密码", "验证原密码", true);
            row(fb, 512, "关闭密码", "验证原密码", true);
        } else row(fb, 406, "开启密码", "设置四位密码", true);
        if (s_notice[0]) ui_text_vc(fb, 342, 680, 23, s_notice, EPD_DRAW_ALIGN_CENTER, false);
        ui_text_vc(fb, 342, 752, 21, "修改和关闭密码需验证原密码", EPD_DRAW_ALIGN_CENTER, false);
        ui_nav_draw(fb, 3); return;
    }
    if (s_page == SETTINGS_PROFILE) {
        back_header(fb, "个人资料");
        ui_text(fb, 42, 214, 21, "自定义名称与头像", EPD_DRAW_ALIGN_LEFT, false);
        row(fb, 266, "设备名称", app_settings_device_name(), false);
        row(fb, 366, "更换头像", app_settings_avatar_path()[0] ? "已选择图片" : "默认图标", true);
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_AVATAR) {
        back_header(fb, "选择头像");
        section(fb, 232, "TF 卡 pictures 文件夹中的 JPG / PNG 图片");
        row(fb, 270, "使用默认图标", app_settings_avatar_path()[0] ? "选择" : "当前  ✓", app_settings_avatar_path()[0] != 0);
        if (!s_wallpaper_count) ui_text(fb, 52, 384, 23, "未找到图片，请放入 pictures 文件夹", EPD_DRAW_ALIGN_LEFT, false);
        for (int i = 0; i < 7; ++i) {
            int index = s_wallpaper_page * 7 + i;
            if (index >= s_wallpaper_count) break;
            EpdRect box = {36, 374 + i * 96, 612, 80};
            bool active = !strcmp(s_wallpapers[index].path, app_settings_avatar_path());
            settings_card(fb, box, 17, active ? 0xd0 : UI_GRAY_WHITE, 0x70);
            char name[96]; snprintf(name, sizeof(name), "%s", s_wallpapers[index].name);
            fit_value(name, 490);
            ui_text_vc(fb, 60, box.y + 40, 24, name, EPD_DRAW_ALIGN_LEFT, false);
            if (active) epd_fill_circle(611, box.y + 40, 7, UI_GRAY_BLACK, fb);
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
            ui_text_fixed_vc(fb, 310, y + 207, detail_px, "每页 9 本", EPD_DRAW_ALIGN_LEFT, false);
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
        ui_nav_back(fb, 36, 79);
        ui_text(fb, 36, 151, 47, "日期与时间", EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){36, 216, 612, 40}, 23, "北京时间 · UTC+8", EPD_DRAW_ALIGN_LEFT, false);
        ui_hairline(fb, 259, 36, 612, UI_GRAY_LIGHT);
        static const char *const labels[] = {"年", "月", "日期", "时", "分"};
        int values[] = {s_year, s_month, s_day, s_hour, s_minute};
        for (int i = 0; i < 5; ++i) {
            int x = 36 + i * 122;
            ui_text_box(fb, (EpdRect){x,288,106,58}, 24, labels[i], EPD_DRAW_ALIGN_CENTER, false);
            ui_draw_control_frame(fb, (EpdRect){x, 354, 106, 62}, 8, UI_GRAY_BLACK);
            ui_text_vc(fb, x + 53, 385, 30, "+", EPD_DRAW_ALIGN_CENTER, false);
            char value[8]; snprintf(value, sizeof(value), i == 0 ? "%04d" : "%02d", values[i]);
            ui_text_box(fb, (EpdRect){x,428,106,92}, 34, value, EPD_DRAW_ALIGN_CENTER, false);
            ui_draw_control_frame(fb, (EpdRect){x, 535, 106, 62}, 8, UI_GRAY_BLACK);
            ui_text_vc(fb, x + 53, 566, 30, "−", EPD_DRAW_ALIGN_CENTER, false);
        }
        ui_text_box(fb, (EpdRect){36, 649, 612, 40}, 23, "点上方 + 或下方 − 调整数字", EPD_DRAW_ALIGN_LEFT, false);
        ui_draw_button(fb, (EpdRect){36, 767, 612, 78}, "保存时间", false);
        ui_draw_button(fb, (EpdRect){36, 874, 612, 78}, "取消", false);
        if (s_notice[0]) ui_text_box(fb, (EpdRect){36, 996, 612, 40}, 22, s_notice, EPD_DRAW_ALIGN_LEFT, false);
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
        section(fb, 232, "移动数据");
        if (network.cellular_capable) {
            setting_toggle(fb, NETWORK_TOGGLE_Y, "4G 移动网络", settings_cellular_status(&network),
                           network.cellular_enabled);
            section(fb, NETWORK_ROUTE_SECTION_Y, "业务联网方式");
            row(fb, NETWORK_ROUTE_ROW_Y, "日期、天气、OTA", network_route_name(network.route), false);
            char detail[96];
            char signal[12];
            if (network.cellular_signal == 99) snprintf(signal, sizeof(signal), ui_tr("未知"));
            else snprintf(signal, sizeof(signal), "%d/31", network.cellular_signal);
            snprintf(detail, sizeof(detail), ui_tr("4G：%s · 信号 %s"), ui_tr(settings_cellular_status(&network)), signal);
            ui_text_box(fb, (EpdRect){48, 602, 588, 40}, 21, detail, EPD_DRAW_ALIGN_LEFT, false);
            ui_text_box(fb, (EpdRect){48, 648, 588, 40}, 21, s_network_notice ? s_network_notice :
                    "移动网络使用内置 SIM 卡；联网方式单独选择。", EPD_DRAW_ALIGN_LEFT, false);
        } else {
            ui_text_box(fb, (EpdRect){48, 340, 588, 40}, 21, network.cellular_capability_known
                    ? "当前硬件未检测到移动网络模块。"
                    : "正在检测移动网络硬件，请稍候。",
                    EPD_DRAW_ALIGN_LEFT, false);
        }
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_SYSTEM_FONT) {
        back_header(fb, "系统字体");
        system_font_layout_t l = system_font_layout();
        settings_card(fb,l.size,22,UI_GRAY_WHITE,0x70);
        char size[16]; snprintf(size,sizeof(size),"%u%%",app_settings_system_font_size());
        if (settings_stacked()) {
            ui_text_vc(fb,60,247,27,"系统字号",EPD_DRAW_ALIGN_LEFT,false);
            ui_text_vc(fb,589,247,27,size,EPD_DRAW_ALIGN_RIGHT,false);
            ui_text_vc(fb,60,328,18,"轻点切换，最大 200%",EPD_DRAW_ALIGN_LEFT,false);
        } else {
            ui_text_vc(fb,58,227,25,"系统字号",EPD_DRAW_ALIGN_LEFT,false);
            ui_text_vc(fb,58,269,18,"轻点切换，最大 200%",EPD_DRAW_ALIGN_LEFT,false);
            ui_text_vc(fb,589,247,26,size,EPD_DRAW_ALIGN_RIGHT,false);
        }
        ui_draw_icon(fb,619,247,28,UI_ICON_ROTATE_CW,0x38);
        section(fb,l.preview_title,"效果预览");
        settings_card(fb,l.preview,22,UI_GRAY_WHITE,0x70);
        draw_system_font_sample(fb,l.preview);
        section(fb,l.font_title,"选择字体");
        ui_text_fixed_vc(fb,648,l.font_title+12,22,"下载推荐字体",EPD_DRAW_ALIGN_RIGHT,false);
        const char *selected = app_settings_system_font_path();
        int count = ttf_font_count(), first = s_font_page*l.slots;
        for (int slot=0;slot<l.slots && first+slot<=count;++slot) {
            int index=first+slot;
            const ttf_font_item_t *item=index?ttf_font_item(index-1):NULL;
            bool active=item?!strcmp(selected,item->path):!selected[0];
            EpdRect box=system_font_item_rect(slot);
            settings_card(fb,box,20,active?0xe0:UI_GRAY_WHITE,0x70);
            char label[TTF_FONT_NAME_MAX];
            snprintf(label,sizeof(label),"%s",item?ui_tr(system_font_label(item->path)):ui_tr("思源黑体（内建）"));
            settings_fit_text(label,26,box.width-100);
            ui_text_vc(fb,60,box.y+box.height/2,26,label,EPD_DRAW_ALIGN_LEFT,false);
            if (active) epd_fill_circle(613,box.y+box.height/2,6,UI_GRAY_BLACK,fb);
        }
        char pages[24];snprintf(pages,sizeof(pages),"%d / %d",s_font_page+1,(count+l.slots)/l.slots);
        ui_text_fixed_vc(fb,648,1080,18,pages,EPD_DRAW_ALIGN_RIGHT,false);
        if (s_notice[0]) ui_text_fixed_vc(fb,42,1080,18,s_notice,EPD_DRAW_ALIGN_LEFT,false);
        ui_nav_draw(fb,3);
        if (s_font_sync_confirm) draw_system_font_sync(fb);
        return;
    }
    if (s_page == SETTINGS_SYSTEM_SIZE) {
        back_header(fb, "系统字号");
        section(fb, 248, "界面文字大小");
        for (int i = 0; i < 11; ++i) {
            int value = 100 + i * 10;
            EpdRect box = {36 + (i % 2) * 316, 298 + (i / 2) * 122, 296, 102};
            bool active = app_settings_system_font_size() == value;
            settings_card(fb, box, 20, active ? 0xd0 : UI_GRAY_WHITE, 0x70);
            char label[48]; snprintf(label, sizeof(label), "%d%%", value);
            ui_text_vc(fb, box.x + 24, box.y + 51, 29, label, EPD_DRAW_ALIGN_LEFT, false);
            if (active) epd_fill_circle(box.x + box.width - 25, box.y + 51, 8, UI_GRAY_BLACK, fb);
        }
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_MAIN_REFRESH) {
        back_header(fb, "主页刷新模式");
        section(fb, 248, "首页 · 书架 · 文件管理 · 设置");
        const char* names[] = {"普通", "水波纹"};
        const char* details[] = {"保留灰阶层次，兼顾画面清晰度", "以水波纹切换页面，保留灰阶"};
        for (int i = 0; i < MAIN_REFRESH_CHOICE_COUNT; ++i) {
            const EpdRect box = {36, 298 + i * 158, 612, 132};
            const bool active = app_settings_main_refresh_mode() == s_main_refresh_choices[i];
            settings_card(fb, box, 22, active ? 0xd0 : UI_GRAY_WHITE, 0x58);
            ui_text_vc(fb, 64, box.y + 38, 30, names[i], EPD_DRAW_ALIGN_LEFT, false);
            ui_text_box(fb, (EpdRect){64,box.y+62,556,54}, 22, details[i], EPD_DRAW_ALIGN_LEFT, false);
            if (active) epd_fill_circle(607, box.y + 38, 8, UI_GRAY_BLACK, fb);
        }
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_SYSTEM_CONTRAST) {
        back_header(fb, "系统对比度");
        section(fb, 248, "调整系统界面的灰阶层次与清晰度");
        static const char *const names[] = {"柔和", "标准", "清晰", "鲜明", "高对比"};
        for (int i = 0; i < 5; ++i) {
            int value = 100 + i * 10;
            EpdRect box = {36, 298 + i * 116, 612, 90};
            bool active = app_settings_system_contrast() == value;
            settings_card(fb, box, 20, active ? 0xd0 : UI_GRAY_WHITE, 0x70);
            ui_text_vc(fb, 64, box.y + 45, 28, names[i], EPD_DRAW_ALIGN_LEFT, false);
            char shown[16]; snprintf(shown, sizeof(shown), "%d%%", value);
            ui_text_vc(fb, 570, box.y + 45, 22, shown, EPD_DRAW_ALIGN_RIGHT, false);
            if (active) epd_fill_circle(605, box.y + 45, 8, UI_GRAY_BLACK, fb);
        }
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
    if (s_page == SETTINGS_TIME) {
        back_header(fb, "日期与时间");
        time_t now = time(NULL);
        char shown[64] = "未设置";
        if (now >= 1704067200) {
            struct tm tm; time_t local = now + 8 * 3600;
            if (gmtime_r(&local, &tm)) snprintf(shown, sizeof(shown), "%04d-%02d-%02d  %02d:%02d",
                tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min);
        }
        section(fb, 253, "当前时间 · 北京时间");
        row(fb, TIME_ROW_CURRENT_Y, shown, "", false);
        row(fb, TIME_ROW_AUTO_Y, "自动对时", app_settings_auto_time_sync() ? "开启" : "关闭", true);
        row(fb, TIME_ROW_WIFI_Y, "通过网络对时", "立即同步", true);
        row(fb, TIME_ROW_MANUAL_Y, "手动设置", "编辑", true);
        char line[96];
        time_last_sync_text(line, sizeof(line));
        ui_text_box(fb, (EpdRect){54, TIME_LAST_LINE_Y, 576, 40}, 21, line, EPD_DRAW_ALIGN_LEFT, false);
        time_auto_hint(line, sizeof(line));
        ui_text_box(fb, (EpdRect){54, TIME_HINT_LINE_Y, 576, 40}, 21, line, EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){54, TIME_ADVICE_LINE_Y, 576, 40}, 21, "长时间离线可能产生误差，建议定期重新对时。", EPD_DRAW_ALIGN_LEFT, false);
        if (s_sync_pending || s_sync_waiting || s_notice[0])
            ui_text_box(fb, (EpdRect){54, TIME_NOTICE_LINE_Y, 576, 40}, 22, s_sync_pending || s_sync_waiting ? "正在获取网络时间…" : s_notice,
                    EPD_DRAW_ALIGN_LEFT, false);
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_AUTO_LOCK) {
        back_header(fb, "自动休眠锁屏");
        section(fb, 228, "无操作后自动锁屏");
        const char *labels[] = {"1 分钟", "5 分钟", "10 分钟", "关闭"};
        const uint8_t values[] = {1, 5, 10, 0};
        for (int i = 0; i < 4; ++i) {
            EpdRect box = {36, 272 + i * 112, 612, 92};
            bool active = app_settings_auto_lock_minutes() == values[i];
            settings_card(fb, box, 20, active ? 0xd0 : UI_GRAY_WHITE, 0x70);
            ui_text_vc(fb, 64, box.y + box.height / 2, 30, labels[i], EPD_DRAW_ALIGN_LEFT, false);
            if (active) epd_fill_circle(609, box.y + box.height / 2, 8, UI_GRAY_BLACK, fb);
        }
        ui_text_box(fb, (EpdRect){48, 760, 588, 40}, 23, "操作后重新计时，传输和升级期间暂停", EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){48, 810, 588, 40}, 23, "待机方式可选仅浅睡、定时关机或立即关机", EPD_DRAW_ALIGN_LEFT, false);
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_GESTURES) { draw_gestures(fb); return; }
    if (s_page == SETTINGS_HAPTIC) {
        back_header(fb, "触摸震动");
        section(fb, 228, "单指按下时短震一次");
        setting_toggle(fb, 272, "触摸震动", "点击屏幕时震一下", app_settings_touch_haptics());
        section(fb, 438, "震动强度");
        const char *labels[] = {"弱", "中", "强"};
        const char *details[] = {"最轻，默认", "适中", "最明显"};
        for (int i = 0; i < 3; ++i) {
            EpdRect box = {36, 482 + i * 112, 612, 92};
            bool active = app_settings_haptic_intensity() == (uint8_t)i;
            settings_card(fb, box, 20, active ? 0xd0 : UI_GRAY_WHITE, 0x70);
            ui_text_box(fb, (EpdRect){64,box.y+8,208,76}, 30, labels[i], EPD_DRAW_ALIGN_LEFT, false);
            ui_text_box(fb, (EpdRect){288,box.y+8,295,76}, 21, details[i], EPD_DRAW_ALIGN_LEFT, false);
            if (active) epd_fill_circle(609, box.y + box.height / 2, 8, UI_GRAY_BLACK, fb);
        }
        ui_text_box(fb, (EpdRect){48, 830, 588, 40}, 23, "选中后立即震一下，可反复比较", EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){48, 880, 588, 40}, 23, "关闭后不再震，档位仍保留", EPD_DRAW_ALIGN_LEFT, false);
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_BATT_CALIBRATION) { batt_calibration_render(fb); return; }
    if (s_page == SETTINGS_CHARGE_CURRENT) { charge_current_render(fb); return; }
    if (s_page == SETTINGS_POWER_LOG) { power_log_render(fb); return; }
    if (s_page == SETTINGS_POWER_SLEEP) {
        back_header(fb, "待机方式");
        section(fb, 248, "选择锁屏后的待机方式");
        bool timed = app_settings_shutdown_minutes() != 0;
        const char *labels[] = {"彻底关机", "仅浅睡", "浅睡后关机"};
        const char *details[] = {"锁屏即彻底断电；画面保留，长按电源键约 1 秒开机",
                                 "锁屏画面保留；不断电，按键返回关机前页面",
                                 "锁屏后开始计时；提前唤醒取消本轮计时"};
        for (int i = 0; i < 3; ++i) {
            EpdRect box = standby_mode_rect((unsigned)i, timed);
            bool active = i == 2 ? timed :
                app_settings_shutdown_style() == (app_shutdown_style_t)(APP_SHUTDOWN_STAGED + i);
            settings_card(fb, box, 22, active ? 0xd0 : UI_GRAY_WHITE, 0x70);
            ui_text_box(fb, (EpdRect){64,box.y+12,526,50}, 29, labels[i], EPD_DRAW_ALIGN_LEFT, false);
            ui_text_box(fb, (EpdRect){64,box.y+74,556,46}, 20, details[i], EPD_DRAW_ALIGN_LEFT, false);
            if (active) epd_fill_circle(609, box.y + 66, 8, UI_GRAY_BLACK, fb);
        }
        if (timed) {
            const char *durations[] = {"10 分钟", "30 分钟", "60 分钟"};
            for (unsigned i = 0; i < 3; ++i) {
                bool active = app_settings_shutdown_style() == (app_shutdown_style_t)(APP_SHUTDOWN_LIGHT_10 + i);
                ui_draw_button(fb, standby_duration_rect(i), durations[i], active);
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
        settings_card(fb, (EpdRect){36, 202, 612, 120}, 22, UI_GRAY_WHITE, 0x70);
        ui_text_box(fb, (EpdRect){60, 224, 564, 40}, 22, "当前版本", EPD_DRAW_ALIGN_LEFT, false);
        ui_text(fb, 60, 264, 29, esp_app_get_description()->version, EPD_DRAW_ALIGN_LEFT, false);
        if (s_upgrade_confirm) {
            settings_card(fb, (EpdRect){36, 356, 612, s_upgrade_online ? 574 : 344}, 22, UI_GRAY_WHITE, 0x70);
            ui_text_fixed(fb, 60, 383, 31, s_upgrade_online ? "发现新版本" : "确认 TF 卡升级", EPD_DRAW_ALIGN_LEFT, false);
            ui_text_fixed(fb, 60, 447, 28, s_upgrade_online ? s_update.release.version : s_local_update.candidate_version,
                    EPD_DRAW_ALIGN_LEFT, false);
            if (s_upgrade_online) {
                ui_text_fixed(fb, 60, 494, 26, "本次更新", EPD_DRAW_ALIGN_LEFT, false);
                draw_upgrade_notes(fb);
            }
            ui_text_fixed(fb, 60, s_upgrade_online ? 770 : 513, 24, "升级期间请保持供电", EPD_DRAW_ALIGN_LEFT, false);
            ui_text_fixed(fb, 60, s_upgrade_online ? 806 : 560, 23, "设置、阅读记录与 TF 卡文件保留", EPD_DRAW_ALIGN_LEFT, false);
            ui_draw_button(fb, upgrade_confirm_button(s_upgrade_online, false), s_upgrade_online ? "稍后" : "取消", false);
            ui_draw_button(fb, upgrade_confirm_button(s_upgrade_online, true), s_upgrade_online ? "开始更新" : "确认升级", true);
        } else {
            settings_card(fb, (EpdRect){36, 356, 612, 278}, 22, UI_GRAY_WHITE, 0x70);
            ui_text(fb, 60, 383, 29, "联网 OTA", EPD_DRAW_ALIGN_LEFT, false);
            char detail[96];
            snprintf(detail, sizeof(detail), "%s", s_update.message[0] ? s_update.message : ui_tr("连接网络，检查官网发布的新版本"));
            fit_value(detail, 540);
            ui_text_box(fb, (EpdRect){60, 436, 564, 40}, 21, detail, EPD_DRAW_ALIGN_LEFT, false);
            if (s_update.state == PICO_UPDATE_AVAILABLE)
                ui_text(fb, 60, 477, 24, s_update.release.version, EPD_DRAW_ALIGN_LEFT, false);
            if (s_update.state == PICO_UPDATE_DOWNLOADING) draw_upgrade_progress(fb);
            ui_draw_button(fb, (EpdRect){60, 550, 564, 62}, s_update.busy ? "取消联网更新" :
                s_update.state == PICO_UPDATE_AVAILABLE ? "开始更新" : "检查更新", s_update.state == PICO_UPDATE_AVAILABLE);
            setting_toggle(fb, 662, "自动检查 OTA 更新", "每 12 小时检查一次", app_settings_auto_ota());
        }
        if (s_upgrade_notice[0]) ui_text_box(fb, (EpdRect){48, 957, 588, 40}, 21, s_upgrade_notice, EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){48, 1010, 588, 40}, 20, "首次安装或修复，请通过官网完整刷机", EPD_DRAW_ALIGN_LEFT, false);
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_CONFIG) {
        if (s_recovery >= RECOVERY_CONFIRM) { recovery_render(fb); return; }
        back_header(fb, "保存与恢复配置");
        section(fb, 248, "换机或刷机后，快速恢复个性化设置");
        settings_card(fb, (EpdRect){36, 299, 612, 197}, 22, UI_GRAY_WHITE, 0x70);
        ui_text(fb, 60, 326, 26, "TF 卡根目录", EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){60, 377, 564, 40}, 23, "配置备份文件", EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){60, 435, 564, 40}, 19, "文字排版、设备资料、阅读记录与书签", EPD_DRAW_ALIGN_LEFT, false);
        config_render_controls(fb);
        ui_text_box(fb, (EpdRect){48, 874, 588, 40}, 19, "包含阅读记录、用户偏好和全部已存 WiFi。", EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){48, 914, 588, 40}, 19, "书籍、字体和图片仍需留在 TF 卡。", EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){48, 954, 588, 40}, 19, "备份含明文 WiFi 密码，请妥善保管。", EPD_DRAW_ALIGN_LEFT, false);
        ui_nav_draw(fb, 3);
        return;
    }
    if (s_page == SETTINGS_BLUETOOTH) { settings_bluetooth_render(fb); return; }
    paint_main_list(fb);
    // 主列表也要有一行提示位：确认、修复结果都写在这里，不然点了没有任何回音。
    // The main list needs a notice line too: confirmation and the repair result land here, or a tap
    // would have no answer at all.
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

static list_live_t list_live_read(void) {
    network_status_t network;
    network_service_get_status(&network);
    device_power_batt_calibration_status_t calibration;
    device_power_get_batt_calibration(&calibration);
    return (list_live_t){.cellular = network.cellular_capable, .route = network.route,
        .learning = calibration.enabled, .calibrated = calibration.applied,
        .charge_ma = device_power_charge_current(), .scale = app_settings_system_font_size(),
        .contrast = app_settings_system_contrast(), .language = ui_language()};
}

static bool list_live_equal(const list_live_t *a, const list_live_t *b) {
    // 其余行值由主循环的设置操作修改，翻页或手势撤销时清除复用资格。
    // The UI loop owns other row values; page redraw or contact dismissal drops reuse eligibility.
    return a->cellular == b->cellular && a->route == b->route && a->learning == b->learning &&
        a->calibrated == b->calibrated && a->charge_ma == b->charge_ma && a->scale == b->scale &&
        a->contrast == b->contrast && a->language == b->language;
}

static int list_power_y(const list_live_t *live) {
    return SETTINGS_WIRELESS_Y + ((live->cellular ? 4 : 3) + SETTINGS_DISPLAY_ROWS +
        SETTINGS_PERSONAL_ROWS + SETTINGS_MAINTENANCE_ROWS) * SETTINGS_ROW_H + 4 * 78;
}

static void list_profile_name(char name[64]) {
    snprintf(name, 64, "%s", app_settings_device_name());
    const int width = 588 - ui_text_fixed_width_px(ui_text_effective_px(20), "编辑") - 188;
    while (name[0] && ui_text_fixed_width_px(ui_text_effective_px(32), name) > width) {
        size_t n = strlen(name) - 1;
        while (n && ((unsigned char)name[n] & 0xc0) == 0x80) --n;
        name[n] = 0;
    }
}

static list_repaint_bounds_t list_measure_repaint_bounds(void) {
    // 设置行走按真实字形适配的文本框；只有标题、资料卡和版本未限高。每次触摸测一次。
    // Row text is fitted to measured boxes; only titles, profile and version are unbounded. Measure once per contact.
    const int title_px = ui_text_effective_px(20);
    list_repaint_bounds_t b = {.title = LIST_REPAINT_EDGE, .profile_bottom = settings_profile_height()};
    for (int i = 0; i < LIST_GROUP_COUNT; ++i) {
        int top, end;
        ui_text_ink_y_px(title_px, s_list_title[i], false, &top, &end);
        // 标题越过视口可见门槛时，可能仍有超出标称行高的墨迹需要重画。
        // A title crossing the viewport visibility gate can still leave ink outside its nominal line.
        if (2 - top > b.title) b.title = 2 - top;
        if (end - title_px + 2 > b.title) b.title = end - title_px + 2;
    }
    char name[64];
    list_profile_name(name);
    int end;
    ui_text_ink_y_px(ui_text_effective_px(32), name, true, NULL, &end);
    if (53 + end + 2 > b.profile_bottom) b.profile_bottom = 53 + end + 2;
    ui_text_ink_y_px(title_px, "编辑", true, NULL, &end);
    if (53 + end + 2 > b.profile_bottom) b.profile_bottom = 53 + end + 2;
    const char *version = settings_version_text();
    ui_text_ink_y_px(settings_version_px(version), version, true, &b.version_top, NULL);
    b.version_top += title_px / 2 - 2;
    return b;
}

static void list_repaint_edges(const list_live_t *live, const list_repaint_bounds_t *bounds,
                               int previous, int next, int *top, int *bottom) {
    const int lower_scroll = previous < next ? previous : next;
    const int higher_scroll = previous > next ? previous : next;
    const int profile_edge = 180 + bounds->profile_bottom - LIST_TOP - lower_scroll;
    const int version_edge = UI_NAV_TOP - (list_power_y(live) + SETTINGS_POWER_ROWS * SETTINGS_ROW_H +
        SETTINGS_VERSION_GAP + bounds->version_top - higher_scroll);
    // 标题保护两端；头像只扩大顶部保护带，版本只扩大底部保护带。
    // Titles guard both ends; screen-anchored avatar dithering expands only the top, the version visibility gate only the bottom.
    *top = *bottom = bounds->title;
    if (lower_scroll < 180 + settings_profile_height() - LIST_TOP && profile_edge > *top) *top = profile_edge;
    if (version_edge > *bottom) *bottom = version_edge;
}

static void paint_main_list_slice(uint8_t *fb, EpdRect keep, const void *arg) {
    const list_live_t *live = arg;
    const int profile_y=180-s_main_scroll, profile_h=settings_profile_height();
    if (profile_y+profile_h>160) {
        settings_card(fb,(EpdRect){36,profile_y,612,profile_h},24,UI_GRAY_WHITE,0x70);
        int avatar_y=profile_y+(profile_h-82)/2;
        bool avatar_ok=s_avatar_ready;
        if (avatar_ok) ui_wallpaper_draw_avatar(fb,s_avatar_pixels,(EpdRect){57,avatar_y,82,82},20);
        if (app_settings_main_fast_refresh() && avatar_ok) ui_image_bw_rect(fb,(EpdRect){57,avatar_y,82,82});
        if (!avatar_ok) {
            ui_builtin_avatar_draw(fb,57,avatar_y,82);
        }
        char name[64];
        list_profile_name(name);
        ui_text_vc(fb,164,profile_y+53,32,name,EPD_DRAW_ALIGN_LEFT,false);
        ui_text_vc(fb,588,profile_y+53,20,"编辑",EPD_DRAW_ALIGN_RIGHT,false);
        ui_draw_icon(fb,625,profile_y+profile_h/2,26,UI_ICON_CHEVRON_RIGHT,UI_GRAY_BLACK);
    }
    char wifi[56];snprintf(wifi,sizeof(wifi),"%s",s_main_wifi_saved?s_main_wifi:ui_tr("未配置"));
    const char *connection_labels[4];
    const char *connection_values[4];
    int connection_icons[4];
    int connection_rows = 0;
    connection_labels[connection_rows] = "WiFi";
    connection_values[connection_rows] = wifi;
    connection_icons[connection_rows++] = 0;
    if (live->cellular) {
        connection_labels[connection_rows] = "移动网络";
        connection_values[connection_rows] = live->route == NETWORK_ROUTE_CELLULAR ? "4G" :
            live->route == NETWORK_ROUTE_AUTO ? "自动" : "Wi-Fi";
        connection_icons[connection_rows++] = 22;
    }
    connection_labels[connection_rows] = "蓝牙翻页器";
    connection_values[connection_rows] = app_settings_ble_turner() ? "已开启" : "已关闭";
    connection_icons[connection_rows++] = 1;
    connection_labels[connection_rows] = "日期与时间";
    connection_values[connection_rows] = "设置";
    connection_icons[connection_rows++] = 6;
    const int wireless_y = SETTINGS_WIRELESS_Y;
    const int display_y = wireless_y + connection_rows * SETTINGS_ROW_H + 78;
    const int personal_y = display_y + SETTINGS_DISPLAY_ROWS * SETTINGS_ROW_H + 78;
    const int maintenance_y = personal_y + SETTINGS_PERSONAL_ROWS * SETTINGS_ROW_H + 78;
    const int power_y = list_power_y(live);
    setting_group(fb,wireless_y-49,s_list_title[LIST_CONNECTION],wireless_y,
                  connection_icons,connection_labels,connection_values,connection_rows,keep);
    char font_name[96],contrast[24],idle[24],signature[96],standby[48];
    snprintf(font_name,sizeof(font_name),"%s · %u%%",ui_tr(system_font_label(app_settings_system_font_path())),app_settings_system_font_size());
    snprintf(contrast,sizeof(contrast),"%u%%",app_settings_system_contrast());
    unsigned minutes=app_settings_auto_lock_minutes();
    if(minutes)snprintf(idle,sizeof(idle),ui_tr("%u 分钟"),minutes);else strcpy(idle,ui_tr("关闭"));
    unsigned shutdown_minutes=app_settings_shutdown_minutes();
    if(shutdown_minutes)snprintf(standby,sizeof(standby),ui_tr("浅睡 %u 分钟后关机"),shutdown_minutes);
    else snprintf(standby,sizeof(standby),"%s",app_settings_shutdown_style()==APP_SHUTDOWN_LIGHT?ui_tr("仅浅睡"):ui_tr("彻底关机"));
    const char *display_labels[]={"系统字体","系统对比度","主页刷新模式","首页强刷","自动休眠锁屏","待机方式","电源键双击锁屏／唤醒","系统语言","开机引导"};
    const char *display_values[]={font_name,contrast,
        app_settings_main_refresh_mode()==APP_MAIN_REFRESH_WATER?"水波纹":"普通",
        app_settings_home_full_refresh()?"开启":"关闭",idle,
        standby,app_settings_power_double_lock()?"开启":"关闭",ui_language_name(ui_language()),""};
    const int display_icons[]={2,7,15,11,14,SETTINGS_MARK_STANDBY,SETTINGS_MARK_POWER_DOUBLE,2,SETTINGS_MARK_STARTUP_GUIDE};
    setting_group(fb,display_y-49,s_list_title[LIST_DISPLAY],display_y,
                  display_icons,display_labels,display_values,SETTINGS_DISPLAY_ROWS,keep);
    snprintf(signature,sizeof(signature),"%s",app_settings_status_signature()[0]?app_settings_status_signature():ui_tr("未设置"));
    const char *personal_labels[]={"书架样式","壁纸","锁屏密码","状态栏签名","触摸震动","手势操作","阅读背景","组件库","快捷栏管理"};
    char haptic_value[24];
    if(!haptics_available())snprintf(haptic_value,sizeof(haptic_value),ui_tr("不支持"));
    else if(!app_settings_touch_haptics())snprintf(haptic_value,sizeof(haptic_value),ui_tr("关闭"));
    else snprintf(haptic_value,sizeof(haptic_value),ui_tr("开启 · %s"),
        app_settings_haptic_intensity()==APP_HAPTIC_STRONG?ui_tr("强"):
        app_settings_haptic_intensity()==APP_HAPTIC_MEDIUM?ui_tr("中"):ui_tr("弱"));
    char background_value[96];
    ui_reader_bg_settings_summary(background_value, sizeof(background_value));
    const char *personal_values[]={shelf_style_name(app_settings_shelf_style()),
        app_settings_lock_style()==APP_LOCK_STYLE_BOOK_COVER?"书籍封面":
        app_settings_lock_style()==APP_LOCK_STYLE_CLOCK?"简约时钟":app_settings_lock_style()==4?"日历":app_settings_lock_style()==3?"透明书封":app_settings_lock_style()==2?"书架拼贴":app_settings_lock_style()==1?"壁纸":"阅读票根",
        lock_pin_enabled()?"已开启":"已关闭",signature,haptic_value,app_settings_gestures()?"已开启":"已关闭",background_value,"","显示与排序"};
    const int personal_icons[]={4,5,16,10,18,23,19,21,15};
    setting_group(fb,personal_y-49,s_list_title[LIST_PERSONAL],personal_y,
                  personal_icons,personal_labels,personal_values,SETTINGS_PERSONAL_ROWS,keep);
    const char *maintenance_labels[]={"保存与恢复","系统升级"};
    const char *maintenance_values[]={"配置","TF 卡 / 联网"};
    const int maintenance_icons[]={8,12};
    setting_group(fb,maintenance_y-49,s_list_title[LIST_MAINTENANCE],maintenance_y,
                  maintenance_icons,maintenance_labels,maintenance_values,SETTINGS_MAINTENANCE_ROWS,keep);
    const bool sys_log_on = app_settings_sys_log();
    const bool batt_log_on = app_settings_batt_log();
    const char *log_debug_value = (sys_log_on && batt_log_on) ? "系统 · 电量" :
                                  sys_log_on ? "系统" :
                                  batt_log_on ? "电量" : "关闭";
    const char *power_labels[]={"自动电量校准(beta)", "日志调试", "充电档位"};
    const char *power_values[]={live->learning ? "学习中" : live->calibrated ? "已保留校准" : "关闭", log_debug_value,
        charge_current_label(live->charge_ma)};
    const int power_icons[]={20,20,20};
    setting_group(fb,power_y-49,s_list_title[LIST_POWER],power_y,
                  power_icons,power_labels,power_values,SETTINGS_POWER_ROWS,keep);
    const int version_half = (ui_text_effective_px(20) + 1) / 2;
    const int version_center_y = power_y + SETTINGS_POWER_ROWS * SETTINGS_ROW_H + SETTINGS_VERSION_GAP
        + ui_text_effective_px(20) / 2 - s_main_scroll;
    if (version_center_y - version_half > 160 && version_center_y + version_half < UI_NAV_TOP)
        draw_settings_version(fb, version_center_y);
}

static void paint_main_list(uint8_t *fb) {
    const list_live_t live = list_live_read();
    paint_main_list_slice(fb, (EpdRect){0}, &live);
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
    s_main_scroll = s_font_page = s_wallpaper_page = 0;
    list_drag_discard();
    s_scroll_present_pending = false;

    s_sync_pending = false;
    s_font_sync_confirm = false; s_font_sync_path[0] = 0;
    s_recovery = RECOVERY_IDLE;
    s_recovery_automatic = s_recovery_return = s_recovery_confirm_visible = false;
    s_config_confirm = s_config_restore_pending = false;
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

static app_redraw_t list_drag_tick(app_ctx_t *ctx) {
    const bool touched = ctx->touch && ctx->touch->touched;
    if (touched) {
        if (s_drag.released) list_drag_retouch();
        s_list_settle_at_ms = 0;
        return s_drag.contact && s_drag.dragging && s_drag.target != s_main_scroll ? APP_REDRAW_AREA : APP_REDRAW_NONE;
    }
    if (s_drag.contact) list_drag_retouch();
    if (s_drag.released && s_drag.target != s_main_scroll) return APP_REDRAW_AREA;
    if (s_list_preview) {
        // 丢失或被其他控件接管的抬手，用首个已知空闲轮次保守起算。
        // For a lost or routed-away lift, start conservatively at the first known idle tick.
        if (!s_list_settle_at_ms) s_list_settle_at_ms = ctx->now_ms + LIST_SETTLE_IDLE_MS;
        if (ctx->now_ms >= s_list_settle_at_ms) return APP_REDRAW_AREA;
    } else if (s_drag.released) list_drag_retouch();
    return APP_REDRAW_NONE;
}

static app_redraw_t on_tick(app_ctx_t *ctx) {
    if (s_page == SETTINGS_CONFIG && s_config_restore_pending) return config_restore_tick(ctx);
    if (s_page == SETTINGS_CONFIG && s_recovery == RECOVERY_PENDING) return recovery_execute();
    if (s_page == SETTINGS_MAIN && (s_drag.dragging || s_list_preview)) {
        app_redraw_t motion = list_drag_tick(ctx);
        if (motion != APP_REDRAW_NONE || s_drag.contact || s_list_preview) return motion;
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
    if (s_page==SETTINGS_MAIN && s_avatar_pending && !(ctx->touch && ctx->touch->touched)) {
        ui_avatar_state_t state=ui_avatar_poll(s_avatar_path,82,s_avatar_pixels);
        s_avatar_pending=state==UI_AVATAR_PENDING;
        s_avatar_ready=state==UI_AVATAR_READY;
        if (s_avatar_ready && s_main_scroll < 180+settings_profile_height()-160) {
            render(ctx,ctx->fb);
            EpdRect area={57,180-s_main_scroll+(settings_profile_height()-82)/2,82,82};
            if (area.y<160) { area.height-=160-area.y; area.y=160; }
            if(area.height>0)guard_draw_result(ctx->hl,display_refresh_area(ctx->hl, DISPLAY_REFRESH_MAIN_DETAIL, area, DISPLAY_REFRESH_DEFAULT));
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

static uint16_t list_drag_slop(const app_ctx_t *ctx, int x, int y) {
    (void)ctx; (void)x;
    return s_page == SETTINGS_MAIN && y >= LIST_TOP && y < UI_NAV_TOUCH_TOP ? LIST_VERTICAL_SLOP_PX : 0;
}

// 移动和抬手只记录目的地；采样回放排空后再预览或定稿。
// Moves and lifts only record a destination; preview or settle after input replay drains.
static bool list_drag_event(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (ev->type == UI_GESTURE_PRESS) {
        list_drag_retouch();
        s_drag.contact = list_drag_slop(ctx, ev->x0, ev->y0) != 0;
        if (s_drag.contact) {
            s_drag.origin = s_drag.target = s_main_scroll;
            s_drag.limit = SETTINGS_SCROLL_MAX;
        }
        return true;
    }
    const bool lift = ctx->released && !ctx->consumed && ctx->touch && !ctx->touch->touched;
    if (lift && s_list_preview) s_list_settle_at_ms = ctx->now_ms + LIST_SETTLE_IDLE_MS;
    if (!s_drag.contact) return ev->type != UI_GESTURE_TAP;
    // 纵拖有明确的 RELEASE；抢占、多指等取消不提交位置。
    // A claimed vertical drag has an explicit RELEASE; ownership loss or multitouch never commits.
    if (ev->type == UI_GESTURE_CANCEL) { list_drag_reset(); return true; }
    if (ev->type == UI_GESTURE_TAP) { list_drag_reset(); return false; }
    if (ev->type != UI_GESTURE_MOVE && !lift) return true;
    int dy = (int)ev->y - ev->y0, dx = (int)ev->x - ev->x0;
    if (!s_drag.dragging && abs(dy) > LIST_VERTICAL_SLOP_PX && abs(dy) > abs(dx)) s_drag.dragging = true;
    if (s_drag.dragging) {
        int target = s_drag.origin - dy;
        target = target < 0 ? 0 : target > s_drag.limit ? s_drag.limit : target;
        s_drag.target = target;
    }
    if (lift) {
        s_drag.contact = false;
        s_drag.released = s_drag.dragging;
        if (s_drag.released) s_list_settle_at_ms = ctx->now_ms + LIST_SETTLE_IDLE_MS;
    }
    return true;
}

static app_redraw_t on_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (config_inputs_blocked(ctx->now_ms - ev->hold_ms)) return APP_REDRAW_NONE;
    if (s_page == SETTINGS_CONFIG && s_recovery >= RECOVERY_CONFIRM) return recovery_gesture(ctx, ev);
    if (s_page == SETTINGS_QUICK_BAR) return quick_settings_gesture(ctx, ev);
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
        for (int i=0;i<2;++i) {
            if (!ui_rect_hit(system_font_sync_button(i),ev->x0,ev->y0)) continue;
            if (i) {
                app_settings_set_font_path(s_font_sync_path);
                if (strcmp(app_settings_font_path(),s_font_sync_path)) {
                    snprintf(s_notice,sizeof(s_notice),ui_tr("保存失败，请重试"));return APP_REDRAW_PAGE;
                }
            }
            s_notice[0]=0;s_font_sync_confirm=false;return APP_REDRAW_PAGE;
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
        (ui_rect_hit((EpdRect){36,406,612,70},ev->x0,ev->y0) ||
         (lock_pin_enabled() && ui_rect_hit((EpdRect){36,512,612,70},ev->x0,ev->y0)))) {
        if (ctx->now_ms < s_pin_retry_at) { snprintf(s_notice, sizeof(s_notice), ui_tr("请等待后重试")); return APP_REDRAW_PAGE; }
        pin_setup_open(ctx, ev->y0 >= 512); return APP_REDRAW_PAGE;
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
    if (s_page == SETTINGS_MAIN) {
        if (list_drag_event(ctx, ev)) return APP_REDRAW_NONE;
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
        if (ev->y0 < 190) { s_page = SETTINGS_TIME; return APP_REDRAW_PAGE; }
        if (ev->y0 >= 354 && ev->y0 < 597) {
            int field = (ev->x0 - 36) / 122;
            if (ev->x0 >= 36 && field >= 0 && field < 5 && (ev->x0 - 36) % 122 < 106) {
                if (ev->y0 < 416) time_adjust(field, 1);
                else if (ev->y0 >= 535) time_adjust(field, -1);
                else return APP_REDRAW_NONE;
                return APP_REDRAW_PAGE;
            }
        }
        if (ev->y0 >= 767 && ev->y0 < 845) { (void)time_save(); return APP_REDRAW_PAGE; }
        if (ev->y0 >= 874 && ev->y0 < 952) { s_page = SETTINGS_TIME; return APP_REDRAW_PAGE; }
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
        if (y >= 266 && y < 350) { profile_editor_open(false); return APP_REDRAW_PAGE; }
        if (y >= 366 && y < 450) { wallpaper_scan(); s_page = SETTINGS_AVATAR; return APP_REDRAW_PAGE; }
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_AVATAR) {
        if (y < 190) { s_page = SETTINGS_PROFILE; return APP_REDRAW_PAGE; }
        if (y >= 270 && y < 354) { app_settings_set_avatar_path(""); s_page = SETTINGS_PROFILE; return APP_REDRAW_PAGE; }
        if (y >= 374 && y < 1046) {
            int i = (y - 374) / 96, index = s_wallpaper_page * 7 + i;
            if (index >= 0 && index < s_wallpaper_count && (y - 374) % 96 < 80) {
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

    if (s_page != SETTINGS_MAIN && y < 190) { s_page = SETTINGS_MAIN; (void)wifi_transfer_get_saved_wifi(s_main_wifi,&s_main_wifi_saved); settings_prepare_profile(); return APP_REDRAW_PAGE; }
    if (s_page == SETTINGS_LOCK_PIN) return APP_REDRAW_NONE;
    if (s_page == SETTINGS_GESTURES) {
        bool enabled = app_settings_gestures();
        unsigned width = app_settings_gesture_width();
        if (ui_rect_hit((EpdRect){36,232,612,126}, ev->x0, y)) enabled = !enabled;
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
        for (int i = 0; i < 4; ++i) if (ui_rect_hit((EpdRect){36, 272 + i * 112, 612, 92}, ev->x0, y)) {
            app_settings_set_auto_lock_minutes(values[i]);
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_HAPTIC) {
        if (!haptics_available()) return APP_REDRAW_NONE;
        if (ui_rect_hit((EpdRect){36, 272, 612, 126}, ev->x0, y)) {
            // 打开时震一下作预览；关闭不再震。
            // / Enabling previews one pulse; disabling stays silent.
            bool on = !app_settings_touch_haptics();
            app_settings_set_touch_haptics(on);
            if (on) haptics_pulse();
            return APP_REDRAW_PAGE;
        }
        for (int i = 0; i < 3; ++i) if (ui_rect_hit((EpdRect){36, 482 + i * 112, 612, 92}, ev->x0, y)) {
            app_settings_set_haptic_intensity((uint8_t)i);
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
        if(ev->x0>370 && y>=l.font_title-16 && y<l.font_title+44) {ctx->request_app=app_setup_start(APP_SETUP_FONT_ONLY);return APP_REDRAW_NONE;}
        if (ui_rect_hit(l.size,ev->x0,y)) {
            unsigned prior=app_settings_system_font_size();
            unsigned next=prior>=200?100:prior+10;
            app_settings_set_system_font_size(next);
            if (app_settings_system_font_size()!=next) {
                snprintf(s_notice,sizeof(s_notice),ui_tr("保存失败，请重试"));return APP_REDRAW_PAGE;
            }
            s_font_page=0;
            if (s_main_scroll>SETTINGS_SCROLL_MAX) s_main_scroll=SETTINGS_SCROLL_MAX;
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
            s_font_sync_confirm=strcmp(app_settings_font_path(),s_font_sync_path)!=0;
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_MAIN_REFRESH) {
        for (int i = 0; i < MAIN_REFRESH_CHOICE_COUNT; ++i) {
            if (!ui_rect_hit((EpdRect){36, 298 + i * 158, 612, 132}, ev->x0, y)) continue;
            app_settings_set_main_refresh_mode(s_main_refresh_choices[i]);
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_SYSTEM_SIZE) {
        for (int index = 0; index < 11; ++index) {
            EpdRect box = {36 + (index % 2) * 316, 298 + (index / 2) * 122, 296, 102};
            if (!ui_rect_hit(box, ev->x0, y)) continue;
            app_settings_set_system_font_size((uint8_t)(100 + index * 10));
            ui_text_set_system_scale(true);
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (s_page == SETTINGS_SYSTEM_CONTRAST) {
        if (y < 298 || y >= 878) return APP_REDRAW_NONE;
        int index = (y - 298) / 116;
        app_settings_set_system_contrast((uint8_t)(100 + index * 10));
        return APP_REDRAW_PAGE;
    }

    if (s_page == SETTINGS_TIME) {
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
            s_config_confirm = false;
            s_recovery = RECOVERY_CONFIRM;
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(s_config_save_button, ev->x0, y)) {
            s_config_confirm = false;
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
    if (y<160 || y>=UI_NAV_TOP || ev->x0<36 || ev->x0>=648) return APP_REDRAW_NONE;
    y+=s_main_scroll;
    if (y>=180 && y<180+settings_profile_height()) { s_page=SETTINGS_PROFILE;return APP_REDRAW_PAGE; }
    int row;
    const int wireless_rows = settings_wireless_rows();
    if (y>=SETTINGS_WIRELESS_Y && y<SETTINGS_WIRELESS_Y+wireless_rows*SETTINGS_ROW_H) {
        row=(y-SETTINGS_WIRELESS_Y)/SETTINGS_ROW_H;
        if(row==0) {
            extern const app_desc_t app_transfer;app_transfer_request_wifi_setup();ctx->request_app=&app_transfer;return APP_REDRAW_NONE;
        }
        network_status_t network;
        network_service_get_status(&network);
        if(network.cellular_capable && row==1) {
            s_page=SETTINGS_NETWORK;s_network_notice=NULL;return APP_REDRAW_PAGE;
        }
        const int bluetooth_row = network.cellular_capable ? 2 : 1;
        if(row==bluetooth_row) {
            s_page=SETTINGS_BLUETOOTH;settings_bluetooth_open();return APP_REDRAW_PAGE;
        }
        s_page=SETTINGS_TIME;return APP_REDRAW_PAGE;
    }
    if(y>=SETTINGS_DISPLAY_Y && y<SETTINGS_DISPLAY_Y+SETTINGS_DISPLAY_ROWS*SETTINGS_ROW_H) {
        row=(y-SETTINGS_DISPLAY_Y)/SETTINGS_ROW_H;
        if(row==0) { ttf_font_scan();s_font_page=0;s_notice[0]=0;s_page=SETTINGS_SYSTEM_FONT; }
        else if(row==1)s_page=SETTINGS_SYSTEM_CONTRAST;
        else if(row==2)s_page=SETTINGS_MAIN_REFRESH;
        else if(row==3)app_settings_set_home_full_refresh(!app_settings_home_full_refresh());
        else if(row==4)s_page=SETTINGS_AUTO_LOCK;
        else if(row==5)s_page=SETTINGS_POWER_SLEEP;
        else if(row==6)(void)app_settings_set_power_double_lock(!app_settings_power_double_lock());
        else if(row==7)ctx->request_app=app_setup_start(APP_SETUP_LANGUAGE_ONLY);
        else if(row==8)ctx->request_app=app_setup_start(APP_SETUP_REPLAY);
        return APP_REDRAW_PAGE;
    }
    if(y>=SETTINGS_PERSONAL_Y && y<SETTINGS_PERSONAL_Y+SETTINGS_PERSONAL_ROWS*SETTINGS_ROW_H) {
        row=(y-SETTINGS_PERSONAL_Y)/SETTINGS_ROW_H;
        if(row==0) {s_page=SETTINGS_SHELF_STYLE;s_notice[0]=0;}
        else if(row==1){ui_lock_style_open(ctx->fb);s_page=SETTINGS_LOCK_STYLE;}
        else if(row==2){s_page=SETTINGS_LOCK_PIN;s_notice[0]=0;}
        else if(row==3)profile_editor_open(true);
        else if(row==4){
            if(!haptics_available())return APP_REDRAW_NONE;
            s_page=SETTINGS_HAPTIC;
        }
        else if(row==5){s_page=SETTINGS_GESTURES;s_notice[0]=0;}
        else if(row==6){
            ui_reader_bg_settings_open();
            s_page=SETTINGS_READING_BG;
        }
        else if(row==7){app_components_open(ctx,false);return APP_REDRAW_NONE;}
        else if(row==8){s_page=SETTINGS_QUICK_BAR;s_quick_notice[0]=0;}
        return APP_REDRAW_PAGE;
    }
    if(y>=SETTINGS_MAINTENANCE_Y && y<SETTINGS_MAINTENANCE_Y+SETTINGS_MAINTENANCE_ROWS*SETTINGS_ROW_H) {
        row=(y-SETTINGS_MAINTENANCE_Y)/SETTINGS_ROW_H;
        if(row==0){s_page=SETTINGS_CONFIG;s_config_confirm=false;recovery_check();}
        else if(row==1) upgrade_open();
        return APP_REDRAW_PAGE;
    }
    if(y>=SETTINGS_POWER_Y && y<SETTINGS_POWER_Y+SETTINGS_POWER_ROWS*SETTINGS_ROW_H) {
        row=(y-SETTINGS_POWER_Y)/SETTINGS_ROW_H;
        if(row==0) {
            s_page=SETTINGS_BATT_CALIBRATION;
            s_batt_calibration_confirm=false;
            s_notice[0]=0;
            device_power_get_batt_calibration(&s_batt_calibration_status);
            s_batt_calibration_next_ms=ctx->now_ms+1000;
        }
        else if(row==1) {
            s_page=SETTINGS_POWER_LOG;
            power_log_enter(ctx->now_ms);
        }
        else if(row==2) { s_page=SETTINGS_CHARGE_CURRENT; s_notice[0]=0; }
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}

static app_redraw_t settings_navigate(app_ctx_t *ctx, bool home) {
    if (s_page == SETTINGS_CONFIG && s_recovery >= RECOVERY_CONFIRM) {
        const bool automatic = s_recovery_automatic;
        const app_redraw_t redraw = recovery_dismiss(ctx);
        if (automatic || !home) return redraw;
    }
    s_batt_calibration_confirm = false;
    s_syslog_clear_confirm = false;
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
    if (s_page == SETTINGS_TIME_EDIT) { s_page = SETTINGS_TIME; return APP_REDRAW_PAGE; }
    if (s_page != SETTINGS_MAIN) { s_page = SETTINGS_MAIN; (void)wifi_transfer_get_saved_wifi(s_main_wifi,&s_main_wifi_saved); settings_prepare_profile(); return APP_REDRAW_PAGE; }
    ui_nav_request(ctx, 0);
    return APP_REDRAW_NONE;
}
static app_redraw_t on_key(app_ctx_t *ctx, int key) {
    if (config_inputs_blocked(ctx->now_ms)) return APP_REDRAW_NONE;
    return settings_navigate(ctx, key == 1);
}
static void settings_exit(app_ctx_t *ctx) {
    list_drag_discard();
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
    recovery_interrupt();
    list_drag_discard();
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
    recovery_interrupt();
    list_drag_retouch();
    ui_lock_style_media_lost();
    if (s_page == SETTINGS_READING_BG) ui_reader_bg_settings_media_lost();
    (void)ctx; s_avatar_ready=s_avatar_pending=false; s_avatar_path[0]=0;
}
static void settings_media_ready(app_ctx_t *ctx) {
    (void)ctx;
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
    if (s_page == SETTINGS_CONFIG && s_config_confirm) {
        s_config_confirm = false; s_notice[0] = 0;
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
    if (s_page == SETTINGS_TEXT_EDIT) return ui_keyboard_contains(x, y, 560) ? APP_HORIZONTAL_LOCAL : APP_HORIZONTAL_BLOCK;
    if (s_page == SETTINGS_READING_BG) return ui_reader_bg_settings_zone(x, y);
    return s_page == SETTINGS_LOCK_STYLE ? ui_lock_style_zone(x, y) : APP_HORIZONTAL_DEFAULT;
}
static app_redraw_t settings_step_tab(app_ctx_t *ctx, int delta) {
    (void)ctx;
    return s_page == SETTINGS_LOCK_STYLE && ui_lock_style_step_tab(delta) ? APP_REDRAW_PAGE : APP_REDRAW_NONE;
}
static bool main_page_visible(app_ctx_t *ctx) { (void)ctx; return s_page == SETTINGS_MAIN; }
static bool list_drag_present(app_ctx_t *ctx, app_redraw_t redraw) {
    if (redraw == APP_REDRAW_FULL || redraw == APP_REDRAW_PAGE) list_drag_discard();
    if (redraw != APP_REDRAW_AREA || s_page != SETTINGS_MAIN || list_drag_tick(ctx) != APP_REDRAW_AREA) return false;
    // 松手只用 DU 提交尚未显示的最终位置；空闲定稿不再改坐标。
    // A lift only uses DU for an unpublished final position; the idle settle never moves it.
    const bool preview = s_drag.contact || (s_drag.released && s_drag.target != s_main_scroll);
    const bool had_preview = s_list_preview;
    const int previous = s_main_scroll;
    const bool held = display_present_begin();
    // 列表出口已裁到题头与底栏之间；先消费主循环为通用区刷挂起的入口，再判断基准是否可信。
    // The list exit already clips out header and nav; cancel the generic area permission before checking baseline trust.
    display_main_transition_cancel();
    if (s_drag.dragging) s_main_scroll = s_drag.target;
    const list_live_t live = list_live_read();
    const bool baseline = preview && display_local_feedback_ready();
    const bool stable = baseline && s_drag.rendered && list_live_equal(&live, &s_drag.shown);
    if (!stable) s_drag.bounds_valid = false;
    const int delta = stable ? s_main_scroll - previous : 0;
    int edge_top = LIST_REPAINT_EDGE, edge_bottom = LIST_REPAINT_EDGE;
    if (delta) {
        if (!s_drag.bounds_valid) {
            s_drag.bounds = list_measure_repaint_bounds();
            s_drag.bounds_valid = true;
        }
        list_repaint_edges(&live, &s_drag.bounds, previous, s_main_scroll, &edge_top, &edge_bottom);
    }
    if (!display_list_paint(ctx->hl, s_list_area, paint_main_list_slice, &live, preview, delta, edge_top, edge_bottom)) {
        s_main_scroll = previous;
        list_drag_discard();
        display_present_end(held);
        return true;
    }
    // 仅空闲定稿恢复灰阶；全窗口覆盖让白→白也能接受 GL16 白推。
    // Restore grays only at idle settle; full coverage lets GL16 drive white→white too.
    bool preview_scanned;
    enum EpdDrawError err = display_list_refresh(ctx->hl, s_list_area, preview, &preview_scanned);
    s_list_preview = preview && (err == EPD_DRAW_SUCCESS || had_preview);
    s_drag.rendered = baseline && err == EPD_DRAW_SUCCESS && display_local_feedback_ready();
    if (s_drag.rendered) s_drag.shown = live;
    if (err != EPD_DRAW_SUCCESS) {
        // 失败位置不提交；恢复命中坐标和绘图目标，再走显示层既有恢复。
        // Do not commit a failed position; restore hit coordinates and paint target before normal display recovery.
        s_main_scroll = previous;
        display_list_paint(ctx->hl, s_list_area, paint_main_list_slice, &live, s_list_preview, 0, 0, 0);
    }
    if (!preview || err != EPD_DRAW_SUCCESS) list_drag_retouch();
    guard_draw_result(ctx->hl, err);
    // 只沿用成功 DU 扫描留下的空闲期限，不给未扫描或恢复路径保电。
    // Use the existing idle deadline only for a successful DU scan, never for a skip or recovery.
    if (preview_scanned && display_local_feedback_ready())
        display_list_present_end_idle(held);
    else
        display_present_end(held);
    return true;
}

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
    if (list_drag_present(ctx, redraw) || recovery_present(ctx, redraw)) return true;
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
    .on_deferred_press = list_drag_retouch, .gesture_long_drag = main_page_visible, .gesture_vertical_slop = list_drag_slop,
    .edge_back = settings_edge_back, .horizontal_zone = settings_zone, .step_tab = settings_step_tab,
    .main_page_visible = main_page_visible,
    .on_enter = on_enter, .on_exit = settings_exit, .on_before_lock = on_before_lock, .render = render, .on_tick = on_tick, .on_gesture = on_gesture, .on_key = on_key,
    .present = settings_present,
    .on_media_lost=settings_media_lost, .on_media_ready=settings_media_ready,
};
