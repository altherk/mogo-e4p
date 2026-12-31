/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * NVS 读写。打开失败就用深睡默认值，不擦除整个分区。
 *
 * 用户修订：底部上滑是固定工具栏入口，短按和长按可自由设置；启动与恢复不再强制改成工具栏，提交失败仍保留原映射。
 * User revision: bottom-edge swipes provide a permanent toolbar entry, freeing all short/hold mappings. Boot/restore no longer force a toolbar key; failed commits retain previous mappings.
 * 用户修订：三键短按映射单独持久化；备份v11追加长按映射，旧备份缺少长按映射时恢复返回首页。
 * User revision: persist short key mappings; backup v11 adds a checked hold action; older backups without a hold mapping default to home. Five reading stroke levels are sealed in backup v13.
 * 用户修订：首行缩进微调-20..20px单独持久化，备份v12追加校验块；旧备份恢复0，不更改密码凭据。
 * User revision: persist a -20..20px indent adjustment; v12 adds a checked block, legacy backups default to zero and leave PIN credentials intact.
 * 用户修订：备份v27追加书内字体、竖排正文与完整关机三态；旧备份回落开启/横排/扩展位。
 * User revision: backup v27 appends book fonts, vertical text and the full shutdown states; older backups fall back to on/horizontal/the extension bit.
 * 用户修订：备份v28追加触摸震动开关与强度；旧备份回落开启、弱档。
 * User revision: backup v28 appends the touch-vibration switch and intensity; older backups fall back to on and weak.
 * 用户修订：备份v33追加首页上下组件；旧备份不改变当前组件布局。
 * User revision: backup v33 appends Home regions; legacy backups preserve the current layout.
 * 用户新增：阅读票根背景独立持久化，备份v37追加校验尾块，旧设置与备份保持透明背景。
 * User addition: independently persist ticket backgrounds with a checked v37 backup tail, defaulting legacy settings/backups to transparent.
 * 用户2026-11-14修订：独立显隐替代全屏，单键持久化并迁移旧偏好；v44保留旧块布局、改用独立显隐语义，退役动作3改为工具栏。
 * User revision 2026-11-14: independent bar visibility replaces full screen in a single migrated key; v44 preserves old blocks with new visibility semantics and maps retired action 3 to tools.
 * NVS load/store. A failed open keeps the deep-sleep default; the
 * partition is not erased.
 */

#include "settings.h"
#include "../time/device_zone.h"
#include "wallpaper_rotation.h"
#include "reader_presets.h"
#include "home_components.h"
#include "weather_service.h"
#include "../display/display_refresh_config.h"
#include "book/book_font_size.h"

#include <stdio.h>
#include <stddef.h>
#include <errno.h>
#include <unistd.h>
#include <sys/stat.h>
#include <string.h>
#include <strings.h>

#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "weather_restore.h"
#include "epdiy.h"
#include "haptics.h"
#include "device_power.h"
#include "system_log.h"
#include "board_sd.h"
#include "wifi_transfer.h"
#include "book/book_history_backup.h"
#include "book/book_collection.h"
#include "book/book_store.h"
#include "reading_journal.h"

#include "ui_language.h"

#define TAG "settings"
#define NVS_NS "read_pico"
#define NVS_KEY_OFF_ART "off_art"
#define OFF_CONFIG_BYTES 301
static app_shutdown_wallpaper_t s_off_art = {.show_hint = 1};
static const char s_off_options[] = "0123456789abcdefghijklmnopqrstuv";

bool app_settings_shutdown_wallpaper_valid(const app_shutdown_wallpaper_t *value) {
    if (!value || value->style > APP_OFF_BOOK_COVER || value->style == 2 || value->fit > 1 || value->show_hint > 1 ||
        value->ticket_background > 1 || value->calendar_style > 1 || value->cover_crop > 1 ||
        value->slot > 1 || strnlen(value->path, sizeof(value->path)) >= sizeof(value->path)) return false;
    if (!value->path[0]) return value->style != APP_OFF_CUSTOM && !value->image_id;
    const char *ext = strrchr(value->path, '.');
    return value->image_id && !strncmp(value->path, "/sdcard/", 8) && ext &&
        (!strcasecmp(ext, ".png") || !strcasecmp(ext, ".jpg") || !strcasecmp(ext, ".jpeg"));
}
static void off_art_encode(const app_shutdown_wallpaper_t *value, char encoded[OFF_CONFIG_BYTES]) {
    encoded[0] = (char)('0' + value->style);
    encoded[1] = s_off_options[value->fit + 2u * value->ticket_background +
                               4u * value->calendar_style + 16u * value->cover_crop];
    encoded[2] = (char)('0' + value->show_hint); encoded[3] = (char)('0' + value->slot);
    snprintf(encoded + 4, 9, "%08x", (unsigned)value->image_id);
    encoded[12] = '|';
    strlcpy(encoded + 13, value->path, 288);
}
static bool off_art_decode(const char *encoded, app_shutdown_wallpaper_t *value) {
    size_t length = strnlen(encoded, OFF_CONFIG_BYTES);
    if (length < 13 || length >= OFF_CONFIG_BYTES || encoded[12] != '|') return false;
    // 兼容含废弃高位的本地试验配置，只读取仍支持的显示选项。
    // Accept local prototype records with the retired high bit, but only read supported options.
    const char *option = encoded[1] ? strchr(s_off_options, encoded[1]) : NULL;
    if (!option) return false;
    const unsigned options = (unsigned)(option - s_off_options);
    app_shutdown_wallpaper_t candidate = {.style = (uint8_t)(encoded[0] - '0'),
        .fit = options & 1u, .ticket_background = (options >> 1u) & 1u,
        .calendar_style = (options >> 2u) & 1u, .cover_crop = (options >> 4u) & 1u, .show_hint = (uint8_t)(encoded[2] - '0'),
        .slot = (uint8_t)(encoded[3] - '0')};
    // 已移除的留白迁移为系统默认，保留此前保存的图片身份。
    // Migrate retired white to the built-in face while retaining the saved image identity.
    if (candidate.style == 2) candidate.style = APP_OFF_SYSTEM;
    uint32_t id = 0;
    for (unsigned i = 4; i < 12; ++i) {
        unsigned char c = (unsigned char)encoded[i];
        unsigned digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : 16;
        if (digit > 15) return false;
        id = (id << 4) | digit;
    }
    candidate.image_id = id;
    strlcpy(candidate.path, encoded + 13, sizeof(candidate.path));
    if (!app_settings_shutdown_wallpaper_valid(&candidate)) return false;
    *value = candidate;
    return true;
}
#define NVS_KEY_SCREEN_OFFSET "screen_offset"
#define NVS_KEY_QUICK_LAYOUT "quick_layout"
#define APP_QUICK_V45_ITEMS 9u
static app_quick_layout_t s_quick_layout = APP_QUICK_LAYOUT_DEFAULT;

static void quick_layout_encode(const app_quick_layout_t *layout, char encoded[APP_QUICK_ITEM_COUNT + 2]) {
    encoded[0] = (char)('0' + layout->count);
    for (unsigned i = 0; i < APP_QUICK_ITEM_COUNT; ++i) encoded[i + 1] = (char)('0' + layout->order[i]);
    encoded[APP_QUICK_ITEM_COUNT + 1] = 0;
}
static bool quick_layout_decode(const char *encoded, app_quick_layout_t *layout) {
    const size_t len = strlen(encoded);
    if (len != APP_QUICK_ITEM_COUNT + 1 && len != APP_QUICK_V45_ITEMS + 1) return false;
    const unsigned items = (unsigned)(len - 1);
    app_quick_layout_t candidate = {.count = (uint8_t)(encoded[0] - '0')};
    for (unsigned i = 0; i < items; ++i) candidate.order[i] = (uint8_t)(encoded[i + 1] - '0');
    // 旧版 9 项布局平滑迁移：在隐藏位末尾补入新增的截屏项。
    // Migrate legacy 9-item layouts by appending Screenshot as a hidden item.
    if (items == APP_QUICK_V45_ITEMS) candidate.order[APP_QUICK_V45_ITEMS] = APP_QUICK_SCREENSHOT;
    if (!app_quick_layout_valid(&candidate)) return false;
    *layout = candidate;
    return true;
}
// NVS open也可能创建命名空间；保护覆盖整个写事务，失败不进入NVS。
// NVS open may create a namespace, so protect the whole write transaction and skip NVS after failed shutdown.
static esp_err_t settings_write_open(nvs_handle_t *handle) {
    if (!epd_flash_begin()) return ESP_ERR_INVALID_STATE;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, handle);
    if (err != ESP_OK) epd_flash_end();
    return err;
}
static void settings_write_close(nvs_handle_t handle) {
    nvs_close(handle);
    epd_flash_end();
}

const app_shutdown_wallpaper_t *app_settings_shutdown_wallpaper(void) { return &s_off_art; }
bool app_settings_set_shutdown_wallpaper(const app_shutdown_wallpaper_t *value) {
    if (!app_settings_shutdown_wallpaper_valid(value)) return false;
    char encoded[OFF_CONFIG_BYTES];
    off_art_encode(value, encoded);
    nvs_handle_t handle;
    if (settings_write_open(&handle) != ESP_OK) return false;
    esp_err_t err = nvs_set_str(handle, NVS_KEY_OFF_ART, encoded);
    if (err == ESP_OK) err = nvs_commit(handle);
    settings_write_close(handle);
    if (err == ESP_OK) s_off_art = *value;
    return err == ESP_OK;
}

const app_quick_layout_t *app_settings_quick_layout(void) { return &s_quick_layout; }
bool app_settings_set_quick_layout(const app_quick_layout_t *layout) {
    if (!app_quick_layout_valid(layout)) return false;
    if (!memcmp(layout, &s_quick_layout, sizeof(*layout))) return true;
    char encoded[APP_QUICK_ITEM_COUNT + 2];
    quick_layout_encode(layout, encoded);
    nvs_handle_t h;
    if (settings_write_open(&h) != ESP_OK) return false;
    esp_err_t err = nvs_set_str(h, NVS_KEY_QUICK_LAYOUT, encoded);
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    if (err == ESP_OK) s_quick_layout = *layout;
    return err == ESP_OK;
}

#define NVS_KEY_SLEEP "sleep"
#define NVS_KEY_SHUTDOWN_MODE "shutdown"
#define NVS_KEY_HOME_FULL "home_full"
#define NVS_KEY_HOME_COMPONENT "home_widget"
#define NVS_KEY_HOME_GOAL "home_goal"
#define NVS_KEY_MAIN_REFRESH "main_mode"
#define NVS_KEY_AUTO_LOCK "idle_lock"
#define NVS_KEY_POWER_DBL_LOCK "pwr_dbl_lock"
#define NVS_KEY_ZONE "time_zone"
#define NVS_KEY_AUTO_TIME "auto_time"
#define NVS_KEY_AUTO_OTA "auto_ota"
#define NVS_KEY_CELLULAR "cell_en"
#define NVS_KEY_CELLULAR_CAPABILITY "cell_cap"
#define NVS_KEY_NETWORK_ROUTE "net_route"
#define NVS_KEY_NETWORK_PRIORITY "net_prio"
#define NVS_KEY_TSYNC_AT "tsync_at"
#define NVS_KEY_TSYNC_TRY "tsync_try"
#define NVS_KEY_DEVICE_NAME "dev_name"
#define DEFAULT_DEVICE_NAME "mogo"
#define NVS_KEY_AVATAR "dev_avatar"
#define NVS_KEY_STATUS_SIGNATURE "status_sig"
#define NVS_KEY_TOUCH_HAPTIC "touch_haptic"
#define NVS_KEY_BATT_LOG "batt_log"
#define NVS_KEY_SYS_LOG "sys_log"
#define NVS_KEY_HAPTIC_LEVEL "haptic_lvl"
#define NVS_KEY_FONT "font"
#define NVS_KEY_DICT_FONT "dict_font"
#define NVS_KEY_SYS_FONT "sys_font"
#define APP_DEFAULT_FONT_PATH "/sdcard/fonts/MiSans-Medium.ttf"
#define NVS_KEY_SYS_SIZE "sys_size"
#define NVS_KEY_SYS_CONTRAST "sys_contrast"
#define NVS_KEY_LOCK_STYLE "lock_ui"
#define NVS_KEY_TICKET_BACKGROUND "ticket_bg"
#define NVS_KEY_LOCK_FACE "lock_face"
#define NVS_KEY_WALLPAPER "wallpaper"
#define NVS_KEY_ROTATION "wall_cycle"
#define NVS_KEY_WALLPAPER_MODE "wall_mode"
#define NVS_KEY_LOCK_ART_FAST "lock_art_fast"
#define NVS_KEY_OFF_ART_FAST "off_art_fast"
// 位号对应各自样式编号，只允许为可选样式保存偏好。/ Bits follow each surface's style IDs and exclude fixed-fast styles.
#define LOCK_ART_FAST_MASK 0x73u
#define OFF_ART_FAST_MASK 0x6Bu
#define NVS_KEY_BOOKMARK "lock_png"
#define NVS_KEY_BOOKMARK_MODE "lock_png_mode"
#define NVS_KEY_WAKE "lwake"
#define NVS_KEY_BOOT "lboot"
#define NVS_KEY_PICKUP "pickup"
#define NVS_KEY_BOOK_PX "bk_px"
#define NVS_KEY_BOOK_WEIGHT "bk_weight"
#define NVS_KEY_BOOK_WEIGHT_FINE "bk_wfine"
#define NVS_KEY_BOOK_AA "bk_aa"
#define NVS_KEY_BOOK_BACKGROUND "bk_bg"
#define NVS_KEY_READER_FULL "rd_gc16"
#define NVS_KEY_READER_TURN "rd_turn"
#define NVS_KEY_POWER_TURN "rd_power"
#define NVS_KEY_VOLUME_TURN "rd_volume"
#define NVS_KEY_VOLUME_REVERSE "rd_vol_rev"
#define NVS_KEY_LANDSCAPE_NOTICE "rd_land_tip"
#define NVS_KEY_SHAKE_TURN "rd_shake"
#define NVS_KEY_TOUCH_DISABLED "rd_no_touch"
// 状态栏显隐新键；rd_immersive 是旧「全屏沉浸」位，仅作老固件升级迁移与降级回写。/ New
// status-bar key; rd_immersive is the retired immersive bit kept for upgrades and downgrade writes.
#define NVS_KEY_STATUS "rd_status"
#define NVS_KEY_IMMERSIVE "rd_immersive"
#define NVS_KEY_OPEN_FULL "rd_open_full" // 仅用于旧配置迁移。/ Legacy migration only.
#define NVS_KEY_CHROME_VISIBLE "rd_chrome_vis"
#define NVS_KEY_HIDE_IMAGES "rd_no_image"
#define NVS_KEY_HOLD_REFRESH "rd_hold_full"
#define NVS_KEY_HOLD_ACTION "rd_key_hold"
#define NVS_KEY_DOUBLE_ACTION "rd_key_dbl"
#define NVS_KEY_UP_ACTION "rd_key_up"
#define NVS_KEY_READER_KEYS_V2 "rd_keys_v2"
// 旧「AI键划线模式」开关：只用于升级时迁移成上键单击绑定「划线模式」。
// Legacy AI-key highlight toggle: only read at load to migrate into an Up single-press Highlight binding.
#define NVS_KEY_AI_HIGHLIGHT "rd_ai_hl"
// 全系统标注显示样式：0 高亮底色，1 文字下方划线。/ System-wide annotation style: 0 highlight band, 1 underline.
#define NVS_KEY_ANNOTATION_STYLE "rd_hl_style"
// 页眉页脚三段槽位：页眉左/中/右、页脚左/中/右各存一个内容枚举。
// Header/footer three-slot chrome: one content enum per slot across both bars.
#define NVS_KEY_CHROME_HEADER_L "rd_hdr_l"
#define NVS_KEY_CHROME_HEADER_M "rd_hdr_m"
#define NVS_KEY_CHROME_HEADER_R "rd_hdr_r"
#define NVS_KEY_CHROME_FOOTER_L "rd_ftr_l"
#define NVS_KEY_CHROME_FOOTER_M "rd_ftr_m"
#define NVS_KEY_CHROME_FOOTER_R "rd_ftr_r"
#define NVS_KEY_CHROME_HEADER_H "rd_hdr_h"
#define NVS_KEY_CHROME_FOOTER_H "rd_ftr_h"
#define NVS_KEY_CHROME_HEADER_VISIBLE "rd_hdr_on"
#define NVS_KEY_CHROME_FOOTER_VISIBLE "rd_ftr_on"
#define NVS_KEY_READER_PROGRESS "rd_progress"
#define NVS_KEY_VERTICAL_TURN "rd_vertical"
#define NVS_KEY_TAP_CONFIG "rd_tap_grid"
#define NVS_KEY_AUTO_TURN "rd_auto_sec"
#define NVS_KEY_BLE_TURNER "ble_turn"
#define NVS_KEY_SHELF_RECENT "shelf_recent"
#define NVS_KEY_BOOK_LINE "bk_line"
#define NVS_KEY_BOOK_PARA "bk_para"
#define NVS_KEY_BOOK_STYLES "bk_styles"
#define NVS_KEY_BOOK_TEXT_INK "bk_text_ink"
// 旧单一边距键只作左右边距的升级回退与降级回写；新配置按四向各存一键。
// The old single-margin key only backs the left/right upgrade fallback and downgrade writes;
// the new configuration stores one key per side.
#define NVS_KEY_BOOK_MARGIN "bk_margin"
#define NVS_KEY_BOOK_MARGIN_L "bk_marg_l"
#define NVS_KEY_BOOK_MARGIN_R "bk_marg_r"
#define NVS_KEY_BOOK_MARGIN_T "bk_marg_t"
#define NVS_KEY_BOOK_MARGIN_B "bk_marg_b"
#define NVS_KEY_BOOK_TRACK "bk_track"
#define NVS_KEY_BOOK_INDENT "bk_indent"
#define NVS_KEY_BOOK_INDENT_ADJUST "bk_indent_adj"
#define NVS_KEY_BOOK_RULE "bk_rule"
#define NVS_KEY_BOOK_RULE_TEXT "bk_rule_text"
#define NVS_KEY_BOOK_RULE_OFFSET "bk_rule_y"
#define NVS_KEY_GUIDE_INK "bk_rule_ink"
#define NVS_KEY_DASH_LENGTH "bk_dash_len"
#define NVS_KEY_DASH_DENSITY "bk_dash_den"
#define NVS_KEY_DOT_SIZE "bk_dot_size"
#define NVS_KEY_DOT_DENSITY "bk_dot_den"
#define NVS_KEY_SHELF_STYLE "shelf_ui"
#define NVS_KEY_SHELF_TITLES "shelf_titles"
#define NVS_KEY_SHELF_PROGRESS "shelf_progress"
enum { SHELF_PROGRESS_DEFAULT = 3 };
#define NVS_KEY_SHELF_V22 "shelf_v22"
#define NVS_KEY_BOOKS_DIR "books_dir"
#define NVS_KEY_FONTS_DIR "fonts_dir"
#define NVS_KEY_BOOK_FONTS "bk_fonts"
#define NVS_KEY_BOOK_VERTICAL "bk_vert"
#define NVS_KEY_BOOK_TITLE_STYLE "bk_title"
#define NVS_KEY_BOOK_TITLE_SIZE "bk_tsize"
#define NVS_KEY_FRONTLIGHT_ON "fl_on"
#define NVS_KEY_FRONTLIGHT_BRI "fl_bri"
#define NVS_KEY_FRONTLIGHT_CCT "fl_cct"
#define FONT_PATH_MAX 160
#define MEDIA_DIR_MAX 96

static app_sleep_mode_t s_sleep = APP_SLEEP_DEEP;
// 关机默认仅浅睡：锁屏画面保留、不断电，按键/拿起返回关机前页面。
// Shutdown defaults to light-only: the lock face stays on and power is kept, so a key or
// pickup returns to the page shown before shutdown.
static app_shutdown_style_t s_shutdown_style = APP_SHUTDOWN_LIGHT;
static bool s_home_full_refresh;
static app_home_component_t s_home_component = APP_HOME_FOLDER;
static uint8_t s_home_goal_minutes = 30;
static app_main_refresh_mode_t s_main_refresh = APP_MAIN_REFRESH_WATER;
static char s_device_name[64] = DEFAULT_DEVICE_NAME;
static char s_avatar[288];
static char s_status_signature[96];
// 触摸震动默认开启、弱档；与原厂默认一致。/ Touch vibration defaults to on and weak, matching the vendor.
// 低位为开关，高位为宽度档位；整体提交防止配置分裂。/ Commit enable bit and width index together.
#define NVS_KEY_GESTURES "fs_gestures"
#define GESTURES_DEFAULT 3u
#define NVS_KEY_THEME_BG "theme_bg"
#define NVS_KEY_THEME_BG_PACK "theme_bg_pk"
#define NVS_KEY_THEME_BG_ITEM "theme_bg_it"
static uint8_t s_gestures = GESTURES_DEFAULT;
static uint8_t s_theme_bg = 0;
static char s_theme_bg_pack[33] = "solar_terms";
static char s_theme_bg_item[33];
static bool s_touch_haptics = true;
static uint8_t s_haptic_intensity = APP_HAPTIC_WEAK;
// 电量校准日志是调试开关，默认关闭：不建 batt.log、不写卡。
// The battery calibration log is a debug switch, off by default: no batt.log and no card writes.
static bool s_batt_log;
// 系统日志同样默认关闭、设备本地保存；开启后经 PSRAM 缓冲异步落盘到 TF 卡。
// System diagnostic log also defaults off and stays device-local; when on, it flushes asynchronously to TF.
static bool s_sys_log;
static char s_font[FONT_PATH_MAX];
static char s_dict_font[FONT_PATH_MAX];
static char s_system_font[FONT_PATH_MAX];
static uint8_t s_system_size = 120;
static uint8_t s_system_contrast = 100;
static uint8_t s_lock_style;
enum { LOCK_FACE_PROTOTYPE_BIT = 16, LOCK_FACE_COVER_CROP_BIT = 32,
       LOCK_FACE_LANDSCAPE_BIT = 64, BACKUP_LOCK_LANDSCAPE_BIT = 32,
       BACKUP_LOCK_COVER_CROP_BIT = 64, BACKUP_LOCK_PROTOTYPE_BIT = 128 };
static uint8_t lock_face_encode(unsigned style, unsigned calendar, bool cover_crop, bool landscape) {
    return (uint8_t)((style * 2u + calendar) | (cover_crop ? LOCK_FACE_COVER_CROP_BIT : 0) |
                     (landscape ? LOCK_FACE_LANDSCAPE_BIT : 0));
}
static bool s_lock_cover_crop, s_clock_landscape;
static app_calendar_style_t s_calendar_style = APP_CALENDAR_ALMANAC;
static app_ticket_background_t s_ticket_background = APP_TICKET_BACKGROUND_TRANSPARENT;
static char s_wallpaper[288];
static wallpaper_rotation_t s_rotation = WALL_ROTATION_DEFAULT;
static app_wallpaper_mode_t s_wallpaper_mode = APP_WALLPAPER_MODE_CROP;
static uint8_t s_lock_art_fast, s_off_art_fast;
static char s_bookmark[288];
static app_bookmark_mode_t s_bookmark_mode = APP_BOOKMARK_MODE_FIT;
static uint8_t s_last_wake;
static uint8_t s_last_boot;
static bool s_pickup_wake;
static uint8_t s_book_px = 48;
static uint8_t s_book_weight = 2;
static int8_t s_book_weight_fine;
static app_book_antialias_t s_book_antialias = APP_BOOK_AA_STANDARD;
static char s_book_background[288];
static uint8_t s_reader_full_pages = DISPLAY_REFRESH_READER_CLEANUP_DEFAULT;
static uint8_t s_reader_turn_effect;
static uint8_t s_book_line = BOOK_READER_LINE_DEFAULT, s_book_para = 50;
// 四向边距默认左右 24、上下 0，与旧单一边距的横排观感一致。
// Four margins default to 24 px left/right and 0 top/bottom, matching the old horizontal look.
static uint8_t s_book_margin_l = 24, s_book_margin_r = 24;
static uint8_t s_book_margin_t, s_book_margin_b;
static bool s_reader_power_turn;
static bool s_reader_volume_turn;
static bool s_reader_volume_reverse;
static bool s_reader_landscape_notice_muted;
static bool s_reader_shake_turn;
static uint8_t s_reader_auto_turn_sec = APP_READER_AUTO_TURN_DEFAULT_SEC;
static bool s_reader_touch_disabled;
static app_annotation_style_t s_annotation_style = APP_ANNOTATION_STYLE_UNDERLINE;
static bool s_reader_statusbar = true;
static bool s_reader_hide_images;
static bool s_reader_hold_refresh;
static const char *s_reader_key_names[] = {"rd_key_l", "rd_key_m", "rd_key_r"};
// 保留原六项 NVS 名称；仅新手势使用新键。/ Preserve the six original NVS slots; only new gestures use new keys.
static const char *const s_extra_names[] = {"rd_l_double", "rd_l_hold", "rd_r_double", "rd_r_hold", "rd_u_double", "rd_u_hold"};
#define EXTRA_KEYS 6
#define EXTRA_DEFAULTS {APP_READER_KEY_NONE, APP_READER_KEY_NONE, APP_READER_KEY_NONE, APP_READER_KEY_NONE, APP_READER_KEY_NONE, APP_READER_KEY_NONE}
static uint8_t s_extra_keys[EXTRA_KEYS] = EXTRA_DEFAULTS;
static uint8_t s_reader_hold_action = APP_READER_KEY_HOME;
static uint8_t s_reader_double_action = APP_READER_KEY_NONE;
static uint8_t s_reader_up_action = APP_READER_KEY_NONE;
static uint8_t s_reader_keys[3] = {APP_READER_KEY_PREV, APP_READER_KEY_TOOLS, APP_READER_KEY_NEXT};
// 页眉页脚默认布局沿用历史画面：页眉 书名/时间/电量图标，页脚 章节名/空/页码·进度。
// Default chrome keeps the historical picture: header title/clock/battery icon,
// footer chapter/blank/page·progress.
static const char *s_reader_chrome_names[] = {
    NVS_KEY_CHROME_HEADER_L, NVS_KEY_CHROME_HEADER_M, NVS_KEY_CHROME_HEADER_R,
    NVS_KEY_CHROME_FOOTER_L, NVS_KEY_CHROME_FOOTER_M, NVS_KEY_CHROME_FOOTER_R,
};
static const uint8_t s_reader_chrome_defaults[6] = {
    APP_READER_SLOT_TITLE, APP_READER_SLOT_CLOCK, APP_READER_SLOT_ICON_BATTERY,
    APP_READER_SLOT_CHAPTER, APP_READER_SLOT_BLANK, APP_READER_SLOT_PAGE_PROGRESS,
};
static uint8_t s_reader_chrome[6] = {
    APP_READER_SLOT_TITLE, APP_READER_SLOT_CLOCK, APP_READER_SLOT_ICON_BATTERY,
    APP_READER_SLOT_CHAPTER, APP_READER_SLOT_BLANK, APP_READER_SLOT_PAGE_PROGRESS,
};
static bool s_reader_vertical_turn;
static app_reader_tap_mode_t s_reader_tap_mode;
#define READER_TAP_DEFAULT_ACTIONS \
    APP_READER_KEY_PREV, APP_READER_KEY_NEXT, APP_READER_KEY_NEXT, \
    APP_READER_KEY_PREV, APP_READER_KEY_TOOLS, APP_READER_KEY_NEXT, \
    APP_READER_KEY_PREV, APP_READER_KEY_NEXT, APP_READER_KEY_NEXT
static const uint8_t s_reader_tap_defaults[APP_READER_TAP_CELLS] = {READER_TAP_DEFAULT_ACTIONS};
static uint8_t s_reader_tap_actions[APP_READER_TAP_CELLS] = {READER_TAP_DEFAULT_ACTIONS};
static uint8_t reader_action_migrate(uint8_t action) {
    return action == APP_READER_KEY_LEGACY_FULLSCREEN ? APP_READER_KEY_TOOLS : action;
}
static bool reader_key_stored_valid(uint8_t action) {
    return action < APP_READER_KEY_BINDING_COUNT ||
           action == APP_READER_KEY_SCREENSHOT || action == APP_READER_KEY_NIGHT ||
           action == APP_READER_KEY_HIGHLIGHT || action == APP_READER_KEY_SHAKE;
}
static bool up_key_stored_valid(uint8_t action) {
    return reader_key_stored_valid(action) || action == APP_READER_KEY_LOCK;
}
// 存储槽 5、10、11 对应上键单击、双击和长按，锁屏仅在这些槽合法。
// Slots 5, 10 and 11 hold Up single, double and hold; Lock is legal only in those slots.
static bool reader_key_binding_valid(unsigned slot, app_reader_key_action_t action) {
    if (action == APP_READER_KEY_LOCK) return slot == 5 || slot == 10 || slot == 11;
    return (unsigned)action <= UINT8_MAX && reader_key_stored_valid((uint8_t)action) &&
        action != APP_READER_KEY_LEGACY_FULLSCREEN && action != APP_READER_KEY_LEGACY_BACK;
}
bool app_settings_reader_tap_action_valid(app_reader_key_action_t action) {
    return ((action >= APP_READER_KEY_PREV && action <= APP_READER_KEY_NONE) ||
            action == APP_READER_KEY_FRONTLIGHT || action == APP_READER_KEY_OPEN_TOC ||
            action == APP_READER_KEY_TOGGLE_BOOKMARK || action == APP_READER_KEY_SCREENSHOT) &&
        action != APP_READER_KEY_LEGACY_FULLSCREEN;
}
static bool reader_auto_turn_valid(uint8_t seconds) {
    return seconds == 5 || seconds == 10 || seconds == 15 || seconds == 20 || seconds == 30;
}
static bool reader_tap_valid(unsigned mode, const uint8_t *actions) {
    if (mode > APP_READER_TAP_SWIPE || !actions) return false;
    for (unsigned i = 0; i < APP_READER_TAP_CELLS; ++i)
        if (!app_settings_reader_tap_action_valid((app_reader_key_action_t)actions[i])) return false;
    return true;
}
// 先按原字节校验旧存储，再迁移动作；公开设置入口不接纳退役编号。
// Validate original stored bytes before migration; public setters reject retired IDs.
static bool reader_tap_stored_valid(unsigned mode, const uint8_t *actions) {
    if (mode > APP_READER_TAP_SWIPE || !actions) return false;
    for (unsigned i = 0; i < APP_READER_TAP_CELLS; ++i)
        if (actions[i] != APP_READER_KEY_LEGACY_FULLSCREEN &&
            !app_settings_reader_tap_action_valid((app_reader_key_action_t)actions[i])) return false;
    return true;
}
// 旧编号保持原数字编码；新编号仍各占一个字符。/ Keep legacy digits unchanged and each new ID one character wide.
static const char s_reader_tap_codes[] = "0123456789ABCDEF";
static uint8_t reader_tap_decode(char code) {
    const char *found = strchr(s_reader_tap_codes, code);
    return found && *found ? (uint8_t)(found - s_reader_tap_codes) : UINT8_MAX;
}
static void reader_tap_encode(char out[11], unsigned mode, const uint8_t *actions) {
    out[0] = (char)('0' + mode);
    for (unsigned i = 0; i < APP_READER_TAP_CELLS; ++i) out[i + 1] = s_reader_tap_codes[actions[i]];
    out[10] = 0;
}

static bool s_reader_progress_bar = true;
static uint8_t s_reader_chrome_heights[2] = {APP_READER_HEADER_HEIGHT_DEFAULT, APP_READER_FOOTER_HEIGHT_DEFAULT};
// 沿用旧默认全屏的实际显隐，之后只保存两栏开关。/ Preserve historical default visibility, then store only bar switches.
static bool s_reader_chrome_visible[2] = {false, false};
static bool reader_chrome_heights_valid(uint8_t header, uint8_t footer) {
    return header >= APP_READER_HEADER_HEIGHT_MIN && header <= APP_READER_HEADER_HEIGHT_MAX &&
        (header - APP_READER_HEADER_HEIGHT_MIN) % APP_READER_CHROME_HEIGHT_STEP == 0 &&
        footer >= APP_READER_FOOTER_HEIGHT_MIN && footer <= APP_READER_FOOTER_HEIGHT_MAX &&
        (footer - APP_READER_FOOTER_HEIGHT_MIN) % APP_READER_CHROME_HEIGHT_STEP == 0;
}
static bool s_ble_turner;
// 前光默认关、亮度 40%、中性色温；升级后行为和没有该功能时一致。
// Frontlight defaults to off, 40% brightness and neutral CCT, so upgrading behaves as before.
static bool s_frontlight_on;
static uint8_t s_frontlight_brightness = 40;
static uint8_t s_frontlight_cct = 50;
static uint8_t s_shelf_sort_mode;
// 书内自带字体默认开启：多数带字体的书排版就是靠它才对得上版。
// Embedded book faces are on by default: most books that ship a face only typeset correctly
// with it.
static bool s_book_fonts = true;
// 竖排默认关：只有台湾、日本等竖排读者会主动打开，横排排版不受影响。
// Vertical setting defaults off: only readers who want it turn it on, and horizontal type is
// untouched.
static bool s_book_vertical;
static bool s_book_styles = true;
static bool s_book_text_ink = true;
// 题头样式默认「静页余白」：与历史渲染一致，升级后画面不变。
// The heading style defaults to plain, the historical rendering, so upgrading changes nothing.
static uint8_t s_book_title_style = APP_BOOK_TITLE_STYLE_DEFAULT;
// 题头字号默认基准档：48px 就是历史尺寸，升级后题头只跟着带高居中。
// The heading size defaults to the reference level: 48 px is the historical size, so upgrading only
// centres the heading in the taller band.
static uint8_t s_book_title_size = APP_BOOK_TITLE_SIZE_DEFAULT;

// 题头字号只认合法档位：低于下界的夹到最近一档（0 视为未设置，回到基准档），高于上界的夹到上界，
// 中间值取最近的档。NVS、备份与设置写入都过这里。
// The heading size only takes legal levels: anything below the range snaps to the nearest level (zero
// counts as unset and returns to the reference), anything above clamps to the top, and values in
// between snap to the nearest step. NVS, restore and the setter all come through here.
static uint8_t book_title_size_snap(unsigned px) {
    if (px == 0) return APP_BOOK_TITLE_SIZE_DEFAULT;
    if (px <= APP_BOOK_TITLE_SIZE_MIN) return APP_BOOK_TITLE_SIZE_MIN;
    if (px >= APP_BOOK_TITLE_SIZE_MAX) return APP_BOOK_TITLE_SIZE_MAX;
    unsigned step = (px - APP_BOOK_TITLE_SIZE_MIN + APP_BOOK_TITLE_SIZE_STEP / 2) /
                    APP_BOOK_TITLE_SIZE_STEP;
    return (uint8_t)(APP_BOOK_TITLE_SIZE_MIN + step * APP_BOOK_TITLE_SIZE_STEP);
}
static uint8_t s_book_tracking = -APP_BOOK_TRACK_MIN, s_book_reading_line, s_book_rule_offset = 4;
static bool s_book_reading_line_follow_text;
static book_guide_t s_guide = BOOK_GUIDE_DEFAULT;
static const book_guide_t s_guide_defaults = BOOK_GUIDE_DEFAULT;
static const char *const s_guide_keys[BOOK_GUIDE_FIELDS] = {
    NVS_KEY_GUIDE_INK, NVS_KEY_DASH_LENGTH, NVS_KEY_DASH_DENSITY, NVS_KEY_DOT_SIZE, NVS_KEY_DOT_DENSITY
};
static uint8_t s_book_indent = 2;
static uint8_t s_book_indent_adjust = 20;
// 默认无操作 5 分钟自动锁屏。
// Default idle lock is five minutes.
static uint8_t s_auto_lock_minutes = 5;
static bool s_power_double_lock;
// 自动对时默认开：与设置页开关、time_sync 服务共用同一份运行状态。
// Auto sync defaults on and shares one runtime copy with the settings page and time_sync.
static bool s_auto_time_sync = true;
static bool s_auto_ota = true;
static bool s_cellular_enabled;
static bool s_cellular_capability_known;
static bool s_cellular_capable;
static network_route_t s_network_route = NETWORK_ROUTE_AUTO;
static network_auto_priority_t s_network_priority = NETWORK_AUTO_WIFI_FIRST;
static uint32_t s_time_sync_last;
static uint32_t s_time_sync_try;
static uint8_t s_shelf_style = 2;
static uint8_t s_shelf_titles = 1;
static uint8_t s_shelf_progress = SHELF_PROGRESS_DEFAULT;
static const char s_books_dir[MEDIA_DIR_MAX] = "/sdcard/books";
static const char s_fonts_dir[MEDIA_DIR_MAX] = "/sdcard/fonts";
static void nvs_put_u8(const char* key, uint8_t value);
static void nvs_put_u32(const char* key, uint32_t value);

static bool valid_media_dir(const char* path) {
    if (!path || strncmp(path, "/sdcard/", 8) || !path[8] ||
        strlen(path) >= MEDIA_DIR_MAX || path[strlen(path) - 1] == '/') return false;
    const char *segment = path + 8;
    for (const unsigned char *p = (const unsigned char *)segment; *p; ++p) {
        if (*p < 32 || *p == 127 || *p == '\\' || *p == ':') return false;
        if (*p == '/' && (p == (const unsigned char *)segment || p[-1] == '/')) return false;
    }
    for (const char *p = segment; *p;) {
        const char *end = strchr(p, '/');
        size_t n = end ? (size_t)(end - p) : strlen(p);
        if ((n == 1 && p[0] == '.') || (n == 2 && p[0] == '.' && p[1] == '.')) return false;
        if (!end) break;
        p = end + 1;
    }
    return true;
}

static uint8_t valid_book_px(uint8_t px) {
    return px >= BOOK_READER_PX_MIN && px <= BOOK_READER_PX_MAX ? px : 48;
}

// 仅迁移历史默认名；启动和备份恢复共用规则，不覆盖自定义名称。
// Migrate historical defaults on boot and restore without overwriting custom names.
static void migrate_device_name(char *name, size_t capacity) {
    if (!strcmp(name, "Pico") || !strcmp(name, "kiikoread"))
        strlcpy(name, DEFAULT_DEVICE_NAME, capacity);
}

static _Atomic ui_language_t s_language;
static uint8_t setup_state(ui_language_t language, setup_step_t step) {
    return (uint8_t)(0x80u | ((unsigned)step << 2) | language);
}
static setup_step_t s_setup = SETUP_DONE;
ui_language_t ui_language(void) { return s_language; }
const char *ui_locale_tag(void) {
    static const char *const tags[] = {"zh-CN", "zh-TW", "en"};
    return tags[s_language];
}
const char *ui_language_name(ui_language_t language) {
    static const char *const names[] = {"简体中文", "繁體中文", "English"};
    return (unsigned)language < UI_LANG_COUNT ? names[language] : names[0];
}
setup_step_t app_setup_step(void) { return s_setup; }
bool app_setup_save(ui_language_t language, setup_step_t step) {
    if ((unsigned)language >= UI_LANG_COUNT || (unsigned)step >= SETUP_STEP_COUNT) return false;
    nvs_handle_t h;
    if (settings_write_open(&h) != ESP_OK) return false;
    esp_err_t err = nvs_set_u8(h, "setup_state", setup_state(language, step));
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    if (err != ESP_OK) return false;
    s_language = language; s_setup = step;
    return true;
}
// 在启动保护创建本轮记录前鉴别旧机；读取异常不能推断为新设备。
// Detect legacy installs before startup creates its record; read failures never mean fresh.
static void load_setup(void) {
    nvs_handle_t h;
    s_language = UI_LANG_CN; s_setup = SETUP_DONE;
    esp_err_t e = nvs_open(NVS_NS, NVS_READONLY, &h);
    if (e == ESP_OK) {
        uint8_t v = 0;
        e = nvs_get_u8(h, "setup_state", &v);
        unsigned code = (v & 0x7fu) >> 2;
        if (e == ESP_OK && (v & 0x80u) && code < SETUP_STEP_COUNT && (v & 3u) < UI_LANG_COUNT) {
            s_language = (ui_language_t)(v & 3u);
            s_setup = (setup_step_t)code;
        }
        size_t entries = 0;
        bool empty = e == ESP_ERR_NVS_NOT_FOUND &&
            nvs_get_used_entry_count(h, &entries) == ESP_OK && entries == 0;
        nvs_close(h);
        if (!empty) return;
    } else if (e != ESP_ERR_NVS_NOT_FOUND) return;
    e = nvs_open("pico_startup", NVS_READONLY, &h);
    if (e == ESP_OK) {
        size_t bytes = 0;
        e = nvs_get_blob(h, "state", NULL, &bytes);
        nvs_close(h);
    }
    if (e == ESP_ERR_NVS_NOT_FOUND) (void)app_setup_save(UI_LANG_CN, SETUP_LANGUAGE);
}

// 固定宽度记录与当前路径一起保存，缺失或损坏时不自动换图。
// Store a fixed-width record alongside the current path. Missing or malformed records stay off.
static bool rotation_valid(wallpaper_rotation_t v) {
    return v.mode <= WALL_ROTATE_TIME && v.count_idx < 5 && v.time_idx < 5 && v.shuffle <= 1 &&
        v.used <= wallpaper_locks(v.count_idx) && (!v.mode || v.seed);
}
static const char rotation_hex[] = "0123456789abcdef";
static void rotation_encode(char out[24], wallpaper_rotation_t v) {
    snprintf(out, 24, "1%c%c%c%c%c%08x%08x", rotation_hex[v.mode], rotation_hex[v.count_idx],
             rotation_hex[v.time_idx], rotation_hex[v.shuffle], rotation_hex[v.used],
             (unsigned)v.seed, (unsigned)v.position);
}
static void rotation_load(nvs_handle_t h) {
    char raw[24];
    size_t size = sizeof(raw);
    if (nvs_get_str(h, NVS_KEY_ROTATION, raw, &size) != ESP_OK || size != 23 || raw[0] != '1') return;
    uint8_t digits[21];
    for (unsigned i = 0; i < sizeof(digits); ++i) {
        const char *digit = strchr(rotation_hex, raw[i + 1]);
        if (!digit || !*digit) return;
        digits[i] = digit - rotation_hex;
    }
    wallpaper_rotation_t v = {.mode = digits[0], .count_idx = digits[1], .time_idx = digits[2],
                              .shuffle = digits[3], .used = digits[4]};
    for (unsigned i = 0; i < 8; ++i) {
        v.seed = (v.seed << 4) | digits[5 + i];
        v.position = (v.position << 4) | digits[13 + i];
    }
    if (rotation_valid(v)) s_rotation = v;
}
wallpaper_rotation_t app_settings_rotation(void) { return s_rotation; }

void app_settings_init(void) {
    device_zone_apply(ZONE_BEIJING);
    s_rotation = WALL_ROTATION_DEFAULT;
    s_lock_art_fast = s_off_art_fast = 0;
    s_power_double_lock = false;
    s_gestures = GESTURES_DEFAULT;
    s_theme_bg = 0;
    strlcpy(s_theme_bg_pack, "solar_terms", sizeof(s_theme_bg_pack));
    s_theme_bg_item[0] = '\0';
    s_reader_volume_reverse = false;
    s_reader_landscape_notice_muted = false;
    s_shelf_titles = 1;
    s_shelf_progress = SHELF_PROGRESS_DEFAULT;
    s_quick_layout = (app_quick_layout_t)APP_QUICK_LAYOUT_DEFAULT;
    s_network_route = NETWORK_ROUTE_AUTO;
    s_network_priority = NETWORK_AUTO_WIFI_FIRST;
    esp_err_t err = nvs_flash_init();
    // 设置分区异常时保留原数据供恢复，绝不因空间不足自动擦除用户资料。
    // Preserve settings on NVS errors; a full partition must never silently erase profile data.
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "nvs init %s, use deep sleep", esp_err_to_name(err));
        return;
    }

    load_setup();
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) return;
    // 旧校正从不生效；仅有旧键时才申请写事务清理。/ Never apply legacy calibration; request a write only if the retired key exists.
    uint32_t legacy_offset;
    const bool retire_offset = nvs_get_u32(h, NVS_KEY_SCREEN_OFFSET, &legacy_offset) == ESP_OK;
    char quick_encoded[APP_QUICK_ITEM_COUNT + 2] = {0};
    size_t quick_size = sizeof(quick_encoded);
    if (nvs_get_str(h, NVS_KEY_QUICK_LAYOUT, quick_encoded, &quick_size) == ESP_OK &&
        (quick_size == APP_QUICK_ITEM_COUNT + 2 || quick_size == APP_QUICK_V45_ITEMS + 2) &&
        quick_encoded[quick_size - 1] == 0)
        (void)quick_layout_decode(quick_encoded, &s_quick_layout);
    uint8_t raw = APP_SLEEP_DEEP;
    if (nvs_get_u8(h, NVS_KEY_SLEEP, &raw) == ESP_OK && raw <= APP_SLEEP_OFF) {
        s_sleep = (app_sleep_mode_t)raw;
    }
    raw = 0;
    if (nvs_get_u8(h, NVS_KEY_SHUTDOWN_MODE, &raw) == ESP_OK)
        // 保留仅浅睡和定时档，旧值与未知值仍并入彻底关机。/ Keep light-only and timed styles; legacy/unknown values still merge into immediate off.
        s_shutdown_style = raw >= APP_SHUTDOWN_LIGHT && raw <= APP_SHUTDOWN_LIGHT_60
            ? (app_shutdown_style_t)raw : APP_SHUTDOWN_STAGED;
    raw = 0;
    if (nvs_get_u8(h, NVS_KEY_HOME_FULL, &raw) == ESP_OK) s_home_full_refresh = raw == 1;
    raw = 0;
    s_home_component = nvs_get_u8(h, NVS_KEY_HOME_COMPONENT, &raw) == ESP_OK && raw < APP_HOME_COMPONENT_COUNT
        ? (raw == 3 ? APP_HOME_CLOCK : (app_home_component_t)raw) : APP_HOME_FOLDER;
    raw = 30;
    s_home_goal_minutes = nvs_get_u8(h, NVS_KEY_HOME_GOAL, &raw) == ESP_OK && raw >= 5 && raw <= 180 && raw % 5 == 0 ? raw : 30;
    raw = 0;
    // 主页刷新默认水波纹；快刷已撤下，旧存档里的 1 也回落到默认，避免没有入口却仍停在快刷。
    // Main pages default to water; fast refresh is retired, so a stored 1 also falls back to
    // the default instead of running with no entry.
    s_main_refresh = nvs_get_u8(h, NVS_KEY_MAIN_REFRESH, &raw) == ESP_OK &&
            (raw == APP_MAIN_REFRESH_NORMAL || raw == APP_MAIN_REFRESH_WATER)
        ? (app_main_refresh_mode_t)raw : APP_MAIN_REFRESH_WATER;
    raw = 0;

    raw = 0;
    // 0 是用户明确选的“关闭”，必须和“没存过”区分开，否则会被默认 5 分钟覆盖。
    // A stored 0 is the user's explicit "off" and must be honored, or the five-minute default
    // would override it.
    if (nvs_get_u8(h, NVS_KEY_AUTO_LOCK, &raw) == ESP_OK && (raw == 0 || raw == 1 || raw == 5 || raw == 10))
        s_auto_lock_minutes = raw;
    s_power_double_lock = nvs_get_u8(h, NVS_KEY_POWER_DBL_LOCK, &raw) == ESP_OK && raw == 1;
    if (nvs_get_u8(h, NVS_KEY_ZONE, &raw) == ESP_OK) device_zone_apply(raw);
    if (nvs_get_u8(h, NVS_KEY_AUTO_TIME, &raw) == ESP_OK) s_auto_time_sync = raw != 0;
    else s_auto_time_sync = true;
    s_auto_ota = nvs_get_u8(h, NVS_KEY_AUTO_OTA, &raw) != ESP_OK || raw != 0;
    raw = 0;
    if (nvs_get_u8(h, NVS_KEY_CELLULAR, &raw) == ESP_OK) s_cellular_enabled = raw != 0;
    raw = 0;
    if (nvs_get_u8(h, NVS_KEY_CELLULAR_CAPABILITY, &raw) == ESP_OK && (raw == 1 || raw == 2)) {
        s_cellular_capability_known = true;
        s_cellular_capable = raw == 2;
    } else {
        s_cellular_capability_known = false;
        s_cellular_capable = false;
    }
    raw = NETWORK_ROUTE_AUTO;
    if (nvs_get_u8(h, NVS_KEY_NETWORK_ROUTE, &raw) == ESP_OK && network_route_valid((network_route_t)raw))
        s_network_route = (network_route_t)raw;
    raw = NETWORK_AUTO_WIFI_FIRST;
    if (nvs_get_u8(h, NVS_KEY_NETWORK_PRIORITY, &raw) == ESP_OK && network_auto_priority_valid((network_auto_priority_t)raw))
        s_network_priority = (network_auto_priority_t)raw;
    if (nvs_get_u32(h, NVS_KEY_TSYNC_AT, &s_time_sync_last) != ESP_OK) s_time_sync_last = 0;
    if (nvs_get_u32(h, NVS_KEY_TSYNC_TRY, &s_time_sync_try) != ESP_OK) s_time_sync_try = 0;
    size_t value_len = sizeof(s_device_name);
    if (nvs_get_str(h, NVS_KEY_DEVICE_NAME, s_device_name, &value_len) != ESP_OK || !s_device_name[0])
        strlcpy(s_device_name, DEFAULT_DEVICE_NAME, sizeof(s_device_name));
    migrate_device_name(s_device_name, sizeof(s_device_name));
    value_len = sizeof(s_avatar);
    if (nvs_get_str(h, NVS_KEY_AVATAR, s_avatar, &value_len) != ESP_OK ||
        (s_avatar[0] && strncmp(s_avatar, "/sdcard/", 8))) s_avatar[0] = 0;
    value_len = sizeof(s_status_signature);
    if (nvs_get_str(h, NVS_KEY_STATUS_SIGNATURE, s_status_signature, &value_len) != ESP_OK)
        s_status_signature[0] = 0;
    if (nvs_get_u8(h, NVS_KEY_GESTURES, &raw) == ESP_OK && raw < 6) s_gestures = raw;
    if (nvs_get_u8(h, NVS_KEY_THEME_BG, &raw) == ESP_OK && (raw >> 5) <= 2u && (raw & 0x1Fu) < 24u)
        s_theme_bg = raw;
    value_len = sizeof(s_theme_bg_pack);
    if (nvs_get_str(h, NVS_KEY_THEME_BG_PACK, s_theme_bg_pack, &value_len) != ESP_OK || !s_theme_bg_pack[0])
        strlcpy(s_theme_bg_pack, "solar_terms", sizeof(s_theme_bg_pack));
    value_len = sizeof(s_theme_bg_item);
    if (nvs_get_str(h, NVS_KEY_THEME_BG_ITEM, s_theme_bg_item, &value_len) != ESP_OK)
        s_theme_bg_item[0] = '\0';
    raw = 1;
    if (nvs_get_u8(h, NVS_KEY_TOUCH_HAPTIC, &raw) == ESP_OK) s_touch_haptics = raw != 0;
    raw = APP_HAPTIC_WEAK;
    if (nvs_get_u8(h, NVS_KEY_HAPTIC_LEVEL, &raw) == ESP_OK && raw <= APP_HAPTIC_STRONG)
        s_haptic_intensity = raw;
    haptics_set_enabled(s_touch_haptics);
    haptics_set_intensity(s_haptic_intensity);
    // 日志开关只在这里读入；PMU 随后初始化，由 app_main 统一下发，避免早于总线就绪。
    // The log switch is only read here; the PMU initialises later and app_main applies it once,
    // so no call runs before the bus is ready.
    raw = 0;
    if (nvs_get_u8(h, NVS_KEY_BATT_LOG, &raw) == ESP_OK) s_batt_log = raw != 0;
    raw = 0;
    if (nvs_get_u8(h, NVS_KEY_SYS_LOG, &raw) == ESP_OK) s_sys_log = raw != 0;
    // 首次使用（NVS 无字体键）时，系统界面与阅读正文统一默认使用 TF 卡上的 MiSans；
    // 已保存的显式选择（含空串代表内建字体）保持不变。
    // On first boot (missing NVS keys) both UI and reader default to MiSans on the SD card;
    // saved explicit choices, including an empty string for the built-in face, are untouched.
    size_t font_len = sizeof(s_font);
    esp_err_t font_err = nvs_get_str(h, NVS_KEY_FONT, s_font, &font_len);
    if (font_err == ESP_ERR_NVS_NOT_FOUND)
        strlcpy(s_font, APP_DEFAULT_FONT_PATH, sizeof(s_font));
    else if (font_err != ESP_OK)
        s_font[0] = '\0';
    font_len = sizeof(s_dict_font);
    if (nvs_get_str(h, NVS_KEY_DICT_FONT, s_dict_font, &font_len) != ESP_OK)
        s_dict_font[0] = 0;
    font_len = sizeof(s_system_font);
    esp_err_t sys_font_err = nvs_get_str(h, NVS_KEY_SYS_FONT, s_system_font, &font_len);
    if (sys_font_err == ESP_ERR_NVS_NOT_FOUND)
        strlcpy(s_system_font, APP_DEFAULT_FONT_PATH, sizeof(s_system_font));
    else if (sys_font_err != ESP_OK)
        s_system_font[0] = 0;
    uint8_t system_size = 120;
    if (nvs_get_u8(h, NVS_KEY_SYS_SIZE, &system_size) == ESP_OK &&
        system_size >= 100 && system_size <= 200 && system_size % 10 == 0)
        s_system_size = system_size;
    uint8_t system_contrast = 100;
    if (nvs_get_u8(h, NVS_KEY_SYS_CONTRAST, &system_contrast) == ESP_OK &&
        system_contrast >= 100 && system_contrast <= 140 && system_contrast % 10 == 0)
        s_system_contrast = system_contrast;
    uint8_t lock_style = 0;
    s_lock_style = 0;
    if (nvs_get_u8(h, NVS_KEY_LOCK_STYLE, &lock_style) == ESP_OK && lock_style <= 3)
        s_lock_style = lock_style;
    // 主样式与日历共用一个NVS值；忽略本地试验用高位，缺省兼容旧 lock_ui。
    // One NVS value holds style and calendar; ignore the retired prototype bit and retain legacy lock_ui fallback.
    uint8_t lock_face = 0;
    s_calendar_style = APP_CALENDAR_ALMANAC;
    s_lock_cover_crop = s_clock_landscape = false;
    if (nvs_get_u8(h, NVS_KEY_LOCK_FACE, &lock_face) == ESP_OK) {
        unsigned face = lock_face & ~(LOCK_FACE_PROTOTYPE_BIT | LOCK_FACE_COVER_CROP_BIT | LOCK_FACE_LANDSCAPE_BIT);
        if (face <= APP_LOCK_STYLE_BOOK_COVER * 2 + 1) {
            s_lock_style = face / 2;
            s_calendar_style = (app_calendar_style_t)(face % 2);
            s_clock_landscape = (lock_face & LOCK_FACE_LANDSCAPE_BIT) != 0;
            s_lock_cover_crop = (lock_face & LOCK_FACE_COVER_CROP_BIT) != 0;
        }
    }
    uint8_t ticket_background = APP_TICKET_BACKGROUND_TRANSPARENT;
    s_ticket_background = nvs_get_u8(h, NVS_KEY_TICKET_BACKGROUND, &ticket_background) == ESP_OK &&
                          ticket_background <= APP_TICKET_BACKGROUND_COVER
        ? (app_ticket_background_t)ticket_background : APP_TICKET_BACKGROUND_TRANSPARENT;
    s_off_art = (app_shutdown_wallpaper_t){.show_hint = 1};
    char off_encoded[OFF_CONFIG_BYTES] = {0};
    size_t off_size = sizeof(off_encoded);
    if (nvs_get_str(h, NVS_KEY_OFF_ART, off_encoded, &off_size) == ESP_OK)
        (void)off_art_decode(off_encoded, &s_off_art);
    if (nvs_get_u8(h, NVS_KEY_LOCK_ART_FAST, &s_lock_art_fast) == ESP_OK) s_lock_art_fast &= LOCK_ART_FAST_MASK;
    else s_lock_art_fast = 0;
    if (nvs_get_u8(h, NVS_KEY_OFF_ART_FAST, &s_off_art_fast) == ESP_OK) s_off_art_fast &= OFF_ART_FAST_MASK;
    else s_off_art_fast = 0;
    rotation_load(h);
    size_t wallpaper_len = sizeof(s_wallpaper);
    if (nvs_get_str(h, NVS_KEY_WALLPAPER, s_wallpaper, &wallpaper_len) != ESP_OK ||
        strncmp(s_wallpaper, "/sdcard/", 8)) s_wallpaper[0] = 0;
    uint8_t wallpaper_mode = APP_WALLPAPER_MODE_CROP;
    s_wallpaper_mode = nvs_get_u8(h, NVS_KEY_WALLPAPER_MODE, &wallpaper_mode) == ESP_OK &&
                       wallpaper_mode <= APP_WALLPAPER_MODE_FIT
        ? (app_wallpaper_mode_t)wallpaper_mode : APP_WALLPAPER_MODE_CROP;
    size_t bookmark_len = sizeof(s_bookmark);
    if (nvs_get_str(h,NVS_KEY_BOOKMARK,s_bookmark,&bookmark_len)!=ESP_OK || strncmp(s_bookmark,"/sdcard/",8)) s_bookmark[0]=0;
    uint8_t bookmark_mode = APP_BOOKMARK_MODE_FIT;
    s_bookmark_mode = nvs_get_u8(h, NVS_KEY_BOOKMARK_MODE, &bookmark_mode) == ESP_OK &&
                      bookmark_mode <= APP_BOOKMARK_MODE_FIT
        ? (app_bookmark_mode_t)bookmark_mode : APP_BOOKMARK_MODE_FIT;
    uint8_t wake = 0;
    if (nvs_get_u8(h, NVS_KEY_WAKE, &wake) == ESP_OK) s_last_wake = wake;
    uint8_t boot = 0;
    if (nvs_get_u8(h, NVS_KEY_BOOT, &boot) == ESP_OK) s_last_boot = boot;
    uint8_t pickup = 0;
    if (nvs_get_u8(h, NVS_KEY_PICKUP, &pickup) == ESP_OK) s_pickup_wake = pickup != 0;
    uint8_t weight = 2;
    s_book_weight = nvs_get_u8(h, NVS_KEY_BOOK_WEIGHT, &weight) == ESP_OK && weight <= 4 ? weight : 2;
    s_book_weight_fine = ((int)s_book_weight-2)*APP_BOOK_WEIGHT_SUBSTEPS;
    uint8_t fine = 32;
    if(nvs_get_u8(h,NVS_KEY_BOOK_WEIGHT_FINE,&fine)==ESP_OK && fine<=64)
        s_book_weight_fine=(int)fine-APP_BOOK_WEIGHT_FINE_MAX;
    uint8_t antialias;
    s_book_antialias = nvs_get_u8(h, NVS_KEY_BOOK_AA, &antialias) == ESP_OK && antialias <= APP_BOOK_AA_WEAK
        ? (app_book_antialias_t)antialias : APP_BOOK_AA_STANDARD;
    uint8_t book_px = 48;
    if (nvs_get_u8(h, NVS_KEY_BOOK_PX, &book_px) == ESP_OK) s_book_px = valid_book_px(book_px);
    size_t background_len = sizeof(s_book_background);
    if (nvs_get_str(h, NVS_KEY_BOOK_BACKGROUND, s_book_background, &background_len) != ESP_OK ||
        (s_book_background[0] && !app_settings_book_background_is_builtin(s_book_background) &&
         (strncmp(s_book_background, "/sdcard/pictures/", 17) || strstr(s_book_background, "/../"))))
        s_book_background[0] = 0;
    uint8_t reader_full_pages = DISPLAY_REFRESH_READER_CLEANUP_DEFAULT;
    if (nvs_get_u8(h, NVS_KEY_READER_FULL, &reader_full_pages) == ESP_OK &&
        (reader_full_pages == 0 || reader_full_pages == 5 || reader_full_pages == 10 ||
         reader_full_pages == 15 || reader_full_pages == 30))
        s_reader_full_pages = reader_full_pages;
    uint8_t reader_turn_effect = 0;
    if (nvs_get_u8(h, NVS_KEY_READER_TURN, &reader_turn_effect) == ESP_OK && reader_turn_effect <= 1)
        s_reader_turn_effect = reader_turn_effect;
    uint8_t power_turn = 0;
    if (nvs_get_u8(h, NVS_KEY_POWER_TURN, &power_turn) == ESP_OK) s_reader_power_turn = power_turn == 1;
    uint8_t volume_turn = 0;
    if (nvs_get_u8(h, NVS_KEY_VOLUME_TURN, &volume_turn) == ESP_OK) s_reader_volume_turn = volume_turn == 1;
    uint8_t volume_reverse = 0;
    if (nvs_get_u8(h, NVS_KEY_VOLUME_REVERSE, &volume_reverse) == ESP_OK) s_reader_volume_reverse = volume_reverse == 1;
    uint8_t landscape_notice = 0;
    if (nvs_get_u8(h, NVS_KEY_LANDSCAPE_NOTICE, &landscape_notice) == ESP_OK) s_reader_landscape_notice_muted = landscape_notice == 1;
    uint8_t shake_turn = 0;
    if (nvs_get_u8(h, NVS_KEY_SHAKE_TURN, &shake_turn) == ESP_OK) s_reader_shake_turn = shake_turn == 1;
    uint8_t auto_turn_sec = APP_READER_AUTO_TURN_DEFAULT_SEC;
    s_reader_auto_turn_sec = (nvs_get_u8(h, NVS_KEY_AUTO_TURN, &auto_turn_sec) == ESP_OK &&
                              reader_auto_turn_valid(auto_turn_sec))
        ? auto_turn_sec : APP_READER_AUTO_TURN_DEFAULT_SEC;
    // 状态栏显隐：新键优先；老固件只有沉浸位，沉浸=1 迁移为隐藏，两键皆无则默认显示。
    // Status visibility prefers the new key; firmwares before it only had the immersive bit,
    // where 1 meant hidden. With neither key present the bar defaults to shown.
    uint8_t statusbar = 1;
    if (nvs_get_u8(h, NVS_KEY_STATUS, &statusbar) != ESP_OK || statusbar > 1) {
        uint8_t legacy = 0;
        statusbar = nvs_get_u8(h, NVS_KEY_IMMERSIVE, &legacy) == ESP_OK && legacy == 1 ? 0 : 1;
    }
    s_reader_statusbar = statusbar == 1;
    uint8_t open_full = 1;
    if (nvs_get_u8(h, NVS_KEY_OPEN_FULL, &open_full) == ESP_OK && open_full > 1) open_full = 1;
    uint8_t hold_refresh = 0;
    if (nvs_get_u8(h, NVS_KEY_HOLD_REFRESH, &hold_refresh) == ESP_OK) s_reader_hold_refresh = hold_refresh == 1;
    for (unsigned i = 0; i < 3; ++i) {
        uint8_t value;
        if (nvs_get_u8(h, s_reader_key_names[i], &value) == ESP_OK &&
            reader_key_stored_valid(value) && value != APP_READER_KEY_LEGACY_BACK)
            s_reader_keys[i] = reader_action_migrate(value);
    }
    uint8_t hold_action = APP_READER_KEY_HOME;
    s_reader_hold_action = nvs_get_u8(h, NVS_KEY_HOLD_ACTION, &hold_action) == ESP_OK &&
            reader_key_stored_valid(hold_action) && hold_action != APP_READER_KEY_LEGACY_BACK
        ? reader_action_migrate(hold_action) : APP_READER_KEY_HOME;
    uint8_t double_action = APP_READER_KEY_NONE;
    s_reader_double_action = nvs_get_u8(h, NVS_KEY_DOUBLE_ACTION, &double_action) == ESP_OK &&
            reader_key_stored_valid(double_action) && double_action != APP_READER_KEY_LEGACY_BACK
        ? reader_action_migrate(double_action) : APP_READER_KEY_NONE;
    uint8_t up_action = APP_READER_KEY_NONE;
    s_reader_up_action = nvs_get_u8(h, NVS_KEY_UP_ACTION, &up_action) == ESP_OK &&
            up_key_stored_valid(up_action) && up_action != APP_READER_KEY_LEGACY_BACK
        ? reader_action_migrate(up_action) : APP_READER_KEY_NONE;
    for (unsigned i = 0; i < EXTRA_KEYS; ++i) {
        uint8_t value;
        s_extra_keys[i] = nvs_get_u8(h, s_extra_names[i], &value) == ESP_OK &&
            reader_key_binding_valid(i + 6, value) ? value : APP_READER_KEY_NONE;
    }
    uint8_t touch_disabled = 0;
    s_reader_touch_disabled = nvs_get_u8(h, NVS_KEY_TOUCH_DISABLED, &touch_disabled) == ESP_OK &&
        touch_disabled == 1 && app_settings_reader_touch_toggle_bound();
    // 旧开关若曾打开，上键单击当时实际被用于开关划线模式；迁移为显式绑定「划线模式」并清掉旧键。
    // If the legacy toggle was on, Up single effectively toggled sweep mode; migrate it into an explicit binding.
    bool migrate_ai_highlight = false;
    uint8_t ai_highlight = 0;
    if (nvs_get_u8(h, NVS_KEY_AI_HIGHLIGHT, &ai_highlight) == ESP_OK && ai_highlight == 1) {
        s_reader_up_action = APP_READER_KEY_HIGHLIGHT;
        migrate_ai_highlight = true;
    }
    uint8_t annotation_style = (uint8_t)APP_ANNOTATION_STYLE_UNDERLINE;
    s_annotation_style = nvs_get_u8(h, NVS_KEY_ANNOTATION_STYLE, &annotation_style) == ESP_OK &&
            annotation_style <= (uint8_t)APP_ANNOTATION_STYLE_UNDERLINE
        ? (app_annotation_style_t)annotation_style : APP_ANNOTATION_STYLE_UNDERLINE;
    // 槽位内容逐格校验；缺键或越界都保留默认布局，无需迁移标记。
    // Validate slots one by one; missing or out-of-range keys keep the default layout, no migration marker.
    for (unsigned i = 0; i < 6; ++i) {
        uint8_t value;
        if (nvs_get_u8(h, s_reader_chrome_names[i], &value) == ESP_OK && value < APP_READER_SLOT_COUNT)
            s_reader_chrome[i] = value;
    }
    uint8_t keys_v2 = 0;
    uint8_t header = APP_READER_HEADER_HEIGHT_DEFAULT, footer = APP_READER_FOOTER_HEIGHT_DEFAULT;
    nvs_get_u8(h, NVS_KEY_CHROME_HEADER_H, &header);
    nvs_get_u8(h, NVS_KEY_CHROME_FOOTER_H, &footer);
    s_reader_chrome_heights[0] = reader_chrome_heights_valid(header, APP_READER_FOOTER_HEIGHT_DEFAULT)
        ? header : APP_READER_HEADER_HEIGHT_DEFAULT;
    s_reader_chrome_heights[1] = reader_chrome_heights_valid(APP_READER_HEADER_HEIGHT_DEFAULT, footer)
        ? footer : APP_READER_FOOTER_HEIGHT_DEFAULT;
    uint8_t header_visible = 1, footer_visible = 1;
    if (nvs_get_u8(h, NVS_KEY_CHROME_HEADER_VISIBLE, &header_visible) != ESP_OK || header_visible > 1)
        header_visible = 1;
    if (nvs_get_u8(h, NVS_KEY_CHROME_FOOTER_VISIBLE, &footer_visible) != ESP_OK || footer_visible > 1)
        footer_visible = 1;
    // 单键同时保存两栏与新语义，提交中断不会生成半套显隐状态。
    // One key stores both bars and marks the new semantics, avoiding half-migrated visibility.
    uint8_t visibility = 0;
    const bool migrate_chrome = nvs_get_u8(h, NVS_KEY_CHROME_VISIBLE, &visibility) != ESP_OK || visibility > 3;
    if (migrate_chrome) visibility = open_full ? 0 : header_visible | (footer_visible << 1);
    s_reader_chrome_visible[0] = (visibility & 1) != 0;
    s_reader_chrome_visible[1] = (visibility & 2) != 0;
    uint8_t progress_bar = 1;
    nvs_get_u8(h, NVS_KEY_READER_PROGRESS, &progress_bar);
    s_reader_progress_bar = progress_bar != 0;
    bool migrate_reader_defaults = nvs_get_u8(h, NVS_KEY_READER_KEYS_V2, &keys_v2) != ESP_OK || keys_v2 != 1;
    bool old_default_hold = migrate_reader_defaults && s_reader_hold_action == APP_READER_KEY_REFRESH &&
        s_reader_keys[0] == APP_READER_KEY_PREV && s_reader_keys[1] == APP_READER_KEY_TOOLS &&
        s_reader_keys[2] == APP_READER_KEY_NEXT;
    uint8_t vertical_turn = 0;
    if (nvs_get_u8(h, NVS_KEY_VERTICAL_TURN, &vertical_turn) != ESP_OK) vertical_turn = 0;
    s_reader_tap_mode = vertical_turn == 1 ? APP_READER_TAP_VERTICAL : APP_READER_TAP_HORIZONTAL;
    memcpy(s_reader_tap_actions, s_reader_tap_defaults, sizeof(s_reader_tap_actions));
    char tap_config[11] = {0};
    size_t tap_size = sizeof(tap_config);
    if (nvs_get_str(h, NVS_KEY_TAP_CONFIG, tap_config, &tap_size) == ESP_OK &&
        tap_size == sizeof(tap_config) && tap_config[10] == 0 && strlen(tap_config) == 10) {
        uint8_t actions[APP_READER_TAP_CELLS];
        for (unsigned i = 0; i < APP_READER_TAP_CELLS; ++i) actions[i] = reader_tap_decode(tap_config[i + 1]);
        unsigned mode = (unsigned)(tap_config[0] - '0');
        if (reader_tap_stored_valid(mode, actions)) {
            s_reader_tap_mode = (app_reader_tap_mode_t)mode;
            for (unsigned i = 0; i < APP_READER_TAP_CELLS; ++i)
                s_reader_tap_actions[i] = reader_action_migrate(actions[i]);
        }
    }
    s_reader_vertical_turn = s_reader_tap_mode == APP_READER_TAP_VERTICAL;
    uint8_t hide_images = 0, recent_sort = 0, ble_turner = 0, book_fonts = 1, book_vertical = 0;
    if (nvs_get_u8(h, NVS_KEY_HIDE_IMAGES, &hide_images) == ESP_OK) s_reader_hide_images = hide_images == 1;
    if (nvs_get_u8(h, NVS_KEY_BLE_TURNER, &ble_turner) == ESP_OK) s_ble_turner = ble_turner == 1;
    if (nvs_get_u8(h, NVS_KEY_SHELF_RECENT, &recent_sort) == ESP_OK)
        s_shelf_sort_mode = recent_sort < APP_SHELF_SORT_COUNT ? recent_sort : APP_SHELF_SORT_NAME;
    if (nvs_get_u8(h, NVS_KEY_BOOK_FONTS, &book_fonts) == ESP_OK) s_book_fonts = book_fonts == 1;
    if (nvs_get_u8(h, NVS_KEY_BOOK_VERTICAL, &book_vertical) == ESP_OK) s_book_vertical = book_vertical == 1;
    uint8_t book_styles = 1;
    nvs_get_u8(h, NVS_KEY_BOOK_STYLES, &book_styles);
    s_book_styles = book_styles != 0;
    uint8_t text_ink = 1;
    s_book_text_ink = nvs_get_u8(h, NVS_KEY_BOOK_TEXT_INK, &text_ink) != ESP_OK || text_ink != 0;
    uint8_t title_style = APP_BOOK_TITLE_STYLE_DEFAULT;
    if (nvs_get_u8(h, NVS_KEY_BOOK_TITLE_STYLE, &title_style) == ESP_OK &&
        title_style < APP_BOOK_TITLE_STYLE_COUNT) s_book_title_style = title_style;
    uint8_t title_size = 0;
    if (nvs_get_u8(h, NVS_KEY_BOOK_TITLE_SIZE, &title_size) == ESP_OK)
        s_book_title_size = book_title_size_snap(title_size);
    uint8_t fl_on = 0, fl_bri = 40, fl_cct = 50;
    if (nvs_get_u8(h, NVS_KEY_FRONTLIGHT_ON, &fl_on) == ESP_OK) s_frontlight_on = fl_on == 1;
    if (nvs_get_u8(h, NVS_KEY_FRONTLIGHT_BRI, &fl_bri) == ESP_OK) {
        if (fl_bri < 1) fl_bri = 1;
        else if (fl_bri > 100) fl_bri = 100;
        s_frontlight_brightness = fl_bri;
    }
    if (nvs_get_u8(h, NVS_KEY_FRONTLIGHT_CCT, &fl_cct) == ESP_OK) {
        s_frontlight_cct = fl_cct > 100 ? 100 : fl_cct;
    }
    s_book_tracking = -APP_BOOK_TRACK_MIN;
    s_guide = s_guide_defaults;
    for (int i = 0; i < BOOK_GUIDE_FIELDS; ++i) {
        uint8_t level;
        if (nvs_get_u8(h, s_guide_keys[i], &level) == ESP_OK && level < BOOK_GUIDE_LEVELS)
            s_guide.level[i] = level;
    }
    uint8_t tracking = 2, reading_line = 0, rule_offset = 4, indent = 2, indent_adjust = 20;
    if (nvs_get_u8(h, NVS_KEY_BOOK_TRACK, &tracking) == ESP_OK) {
        if(tracking<=4)s_book_tracking=(uint8_t)((int)tracking*2-4-APP_BOOK_TRACK_MIN);
        else if(tracking>=128 && tracking<=148) {
            int px=(int)tracking-128-4;
            if(px>APP_BOOK_TRACK_MAX)px=APP_BOOK_TRACK_MAX;
            s_book_tracking=(uint8_t)(px-APP_BOOK_TRACK_MIN);
        } else if(tracking>=192 && tracking<192+APP_BOOK_TRACK_COUNT)s_book_tracking=tracking-192;
    }
    if (nvs_get_u8(h, NVS_KEY_BOOK_RULE, &reading_line) == ESP_OK && reading_line <= 3)
        s_book_reading_line = reading_line;
    uint8_t rule_follow = 0;
    s_book_reading_line_follow_text = nvs_get_u8(h, NVS_KEY_BOOK_RULE_TEXT, &rule_follow) == ESP_OK && rule_follow == 1;
    if (nvs_get_u8(h, NVS_KEY_BOOK_RULE_OFFSET, &rule_offset) == ESP_OK && rule_offset <= 8)
        s_book_rule_offset = rule_offset;
    if (nvs_get_u8(h, NVS_KEY_BOOK_INDENT, &indent) == ESP_OK && indent <= 3)
        s_book_indent = indent;
    s_book_indent_adjust = nvs_get_u8(h, NVS_KEY_BOOK_INDENT_ADJUST, &indent_adjust) == ESP_OK && indent_adjust <= 200
        ? indent_adjust : 20;
    uint8_t line = BOOK_READER_LINE_DEFAULT, para = 50;
    if (nvs_get_u8(h, NVS_KEY_BOOK_LINE, &line) == ESP_OK &&
        line >= BOOK_READER_LINE_MIN && line <= BOOK_READER_LINE_MAX) s_book_line = line;
    if (nvs_get_u8(h, NVS_KEY_BOOK_PARA, &para) == ESP_OK && app_settings_book_paragraph_value(app_settings_book_paragraph_level(para)) == para) s_book_para = para;
    // 旧单一边距只在左右两个新键都缺失时整体接管；只写过一边时，另一边回到默认值，
    // 不能被左边距同步写回的旧键带跑。上下缺省为 0。
    // 旧本地 49..60 px 的边距直接收敛到 48，不回到默认 24。
    // The legacy single margin takes over both sides only when neither new key exists; once one
    // side has been written, the other falls back to its default instead of following the legacy
    // mirror. Top/bottom default to zero. Old local 49..60 px margins converge to 48.
    uint8_t legacy_margin = 24, margin_l = 0, margin_r = 0, margin_t = 0, margin_b = 0;
    const bool has_legacy = nvs_get_u8(h, NVS_KEY_BOOK_MARGIN, &legacy_margin) == ESP_OK;
    if (has_legacy && legacy_margin > 48) legacy_margin = 48;
    const bool has_margin_l = nvs_get_u8(h, NVS_KEY_BOOK_MARGIN_L, &margin_l) == ESP_OK && margin_l <= 96;
    const bool has_margin_r = nvs_get_u8(h, NVS_KEY_BOOK_MARGIN_R, &margin_r) == ESP_OK && margin_r <= 96;
    s_book_margin_l = s_book_margin_r = 24;
    s_book_margin_t = s_book_margin_b = 0;
    if (has_margin_l) s_book_margin_l = margin_l;
    else if (!has_margin_r && has_legacy) s_book_margin_l = legacy_margin;
    if (has_margin_r) s_book_margin_r = margin_r;
    else if (!has_margin_l && has_legacy) s_book_margin_r = legacy_margin;
    if (nvs_get_u8(h, NVS_KEY_BOOK_MARGIN_T, &margin_t) == ESP_OK && margin_t <= 138)
        s_book_margin_t = margin_t;
    if (nvs_get_u8(h, NVS_KEY_BOOK_MARGIN_B, &margin_b) == ESP_OK && margin_b <= 138)
        s_book_margin_b = margin_b;
    uint8_t shelf_style = 2;
    if (nvs_get_u8(h, NVS_KEY_SHELF_STYLE, &shelf_style) == ESP_OK && shelf_style >= 1 && shelf_style <= APP_SHELF_STYLE_CLEAN)
        s_shelf_style = shelf_style == 3 || shelf_style == 4 ? 2 : shelf_style == 1 ? APP_SHELF_STYLE_CLEAN : shelf_style;
    uint8_t shelf_titles = 0;
    if (nvs_get_u8(h, NVS_KEY_SHELF_TITLES, &shelf_titles) == ESP_OK && shelf_titles <= 3)
        s_shelf_titles = shelf_titles;
    uint8_t shelf_progress;
    if (nvs_get_u8(h, NVS_KEY_SHELF_PROGRESS, &shelf_progress) == ESP_OK && shelf_progress <= SHELF_PROGRESS_DEFAULT)
        s_shelf_progress = shelf_progress;
    uint8_t shelf_v22 = 0;
    bool migrate_shelf = nvs_get_u8(h, NVS_KEY_SHELF_V22, &shelf_v22) != ESP_OK || shelf_v22 != 1;
    bool retired_shelf = shelf_style == 3 || shelf_style == 4 || shelf_style == 1;
    if (migrate_shelf) s_shelf_style = 2;
    // 固定媒体根目录；忽略旧版自定义目录键。/ Fixed media roots ignore retired custom-directory keys.
    nvs_close(h);
    if (retire_offset && settings_write_open(&h) == ESP_OK) {
        if (nvs_erase_key(h, NVS_KEY_SCREEN_OFFSET) == ESP_OK) (void)nvs_commit(h);
        settings_write_close(h);
    }
    if (migrate_ai_highlight && settings_write_open(&h) == ESP_OK) {
        // 一次性迁移旧「AI键划线模式」开关；清掉旧键后用户以后改绑上键不会被再次覆盖。
        // One-time legacy highlight migration; clearing the old key keeps later rebinds intact.
        esp_err_t saved = nvs_set_u8(h, NVS_KEY_UP_ACTION, APP_READER_KEY_HIGHLIGHT);
        if (saved == ESP_OK) saved = nvs_set_u8(h, NVS_KEY_AI_HIGHLIGHT, 0);
        if (saved == ESP_OK) saved = nvs_commit(h);
        settings_write_close(h);
        if (saved != ESP_OK) ESP_LOGW(TAG, "legacy highlight migration %s", esp_err_to_name(saved));
    }
    if ((migrate_shelf || retired_shelf) && settings_write_open(&h) == ESP_OK) {
        // 首次刷入此版或迁移已退役样式时写回目标书架外观；随后尊重用户手动选择。
        // Persist the migrated shelf style once on upgrade, then preserve manual choices.
        esp_err_t saved = nvs_set_u8(h, NVS_KEY_SHELF_STYLE, s_shelf_style);
        if (saved == ESP_OK) saved = nvs_set_u8(h, NVS_KEY_SHELF_V22, 1);
        if (saved == ESP_OK) (void)nvs_commit(h);
        settings_write_close(h);
    }
    if (migrate_chrome && settings_write_open(&h) == ESP_OK) {
        esp_err_t saved = nvs_set_u8(h, NVS_KEY_CHROME_VISIBLE, visibility);
        if (saved == ESP_OK) saved = nvs_commit(h);
        settings_write_close(h);
        if (saved != ESP_OK) ESP_LOGW(TAG, "reader visibility migration %s", esp_err_to_name(saved));
    }
    // Migrate only the former default preset once; keep all other user mappings.
    // Committed marker makes a later explicit full-refresh choice remain untouched.
    if (migrate_reader_defaults && settings_write_open(&h) == ESP_OK) {
        esp_err_t saved = old_default_hold ? nvs_set_u8(h, NVS_KEY_HOLD_ACTION, APP_READER_KEY_HOME) : ESP_OK;
        if (saved == ESP_OK) saved = nvs_set_u8(h, NVS_KEY_READER_KEYS_V2, 1);
        if (saved == ESP_OK) saved = nvs_commit(h);
        settings_write_close(h);
        if (saved == ESP_OK && old_default_hold) s_reader_hold_action = APP_READER_KEY_HOME;
    }
    ESP_LOGI(
        TAG, "sleep mode %s, font %s, reader weight %d, middle hold %u",
        app_sleep_mode_name(s_sleep),
        s_font[0] != '\0' ? s_font : "(builtin)",
        app_settings_book_weight(), (unsigned)s_reader_hold_action
    );
}

app_sleep_mode_t app_settings_sleep_mode(void) {
    return s_sleep;
}

const char* app_sleep_mode_name(app_sleep_mode_t mode) {
    switch (mode) {
        case APP_SLEEP_LIGHT: return "light";
        case APP_SLEEP_DEEP: return "deep";
        case APP_SLEEP_OFF: return "off";
        default: return "?";
    }
}

void app_settings_set_sleep_mode(app_sleep_mode_t mode) {
    if (mode > APP_SLEEP_OFF) mode = APP_SLEEP_DEEP;
    s_sleep = mode;
    nvs_handle_t h;
    if (settings_write_open(&h) != ESP_OK) return;
    nvs_set_u8(h, NVS_KEY_SLEEP, (uint8_t)mode);
    nvs_commit(h);
    settings_write_close(h);
}

app_shutdown_style_t app_settings_shutdown_style(void) { return s_shutdown_style; }
uint8_t app_settings_shutdown_minutes(void) {
    switch (s_shutdown_style) {
        case APP_SHUTDOWN_LIGHT_10: return 10;
        case APP_SHUTDOWN_LIGHT_30: return 30;
        case APP_SHUTDOWN_LIGHT_60: return 60;
        default: return 0;
    }
}
void app_settings_set_shutdown_style(app_shutdown_style_t style) {
    if (style < APP_SHUTDOWN_STAGED || style > APP_SHUTDOWN_LIGHT_60) style = APP_SHUTDOWN_STAGED;
    if (style == s_shutdown_style) return;
    s_shutdown_style = style;
    // 旧固件将仅浅睡/定时档回落为彻底关机。/ Older firmware falls back from light-only/timed styles to immediate off.
    nvs_put_u8(NVS_KEY_SHUTDOWN_MODE, (uint8_t)style);
}

app_home_component_t app_settings_home_component(void) { return s_home_component; }
uint8_t app_settings_home_goal_minutes(void) { return s_home_goal_minutes; }
static esp_err_t preference_save_u8(const char *key, uint8_t value) {
    nvs_handle_t h;
    esp_err_t err = settings_write_open(&h);
    if (err != ESP_OK) return err;
    err = nvs_set_u8(h, key, value);
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    return err;
}
bool app_settings_gestures(void) { return (s_gestures & 1) != 0; }
unsigned app_settings_gesture_width(void) { return s_gestures >> 1; }
int app_settings_gesture_edge_px(void) {
    static const uint8_t widths[] = {24, 36, 52};
    return widths[app_settings_gesture_width()];
}
bool app_settings_set_gestures(bool enabled, unsigned width) {
    if (width > 2) return false;
    uint8_t value = (uint8_t)(width * 2 + enabled);
    if (value != s_gestures && preference_save_u8(NVS_KEY_GESTURES, value) != ESP_OK) return false;
    s_gestures = value;
    return true;
}
static bool theme_bg_id_valid(const char *s, bool allow_empty) {
    if (!s) return false;
    size_t len = strnlen(s, 33);
    if (len == 0) return allow_empty;
    if (len > 32) return false;
    for (size_t i = 0; i < len; ++i) {
        char c = s[i];
        bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
        if (!ok) return false;
    }
    return true;
}
static bool nvs_put_str(const char *key, const char *value);
uint8_t app_settings_theme_bg_raw(void) { return s_theme_bg; }
bool app_settings_set_theme_bg_raw(uint8_t raw) {
    if ((raw >> 5) > 2u || (raw & 0x1Fu) >= 24u) return false;
    if (raw != s_theme_bg && preference_save_u8(NVS_KEY_THEME_BG, raw) != ESP_OK) return false;
    s_theme_bg = raw;
    return true;
}
const char *app_settings_theme_bg_pack(void) {
    return s_theme_bg_pack[0] ? s_theme_bg_pack : "solar_terms";
}
bool app_settings_set_theme_bg_pack(const char *pack_code) {
    if (!theme_bg_id_valid(pack_code, false)) return false;
    if (strcmp(s_theme_bg_pack, pack_code) != 0 && !nvs_put_str(NVS_KEY_THEME_BG_PACK, pack_code)) return false;
    strlcpy(s_theme_bg_pack, pack_code, sizeof(s_theme_bg_pack));
    return true;
}
const char *app_settings_theme_bg_item(void) { return s_theme_bg_item; }
bool app_settings_set_theme_bg_item(const char *item_key) {
    if (!theme_bg_id_valid(item_key, true)) return false;
    if (strcmp(s_theme_bg_item, item_key) != 0 && !nvs_put_str(NVS_KEY_THEME_BG_ITEM, item_key)) return false;
    strlcpy(s_theme_bg_item, item_key, sizeof(s_theme_bg_item));
    return true;
}
esp_err_t app_settings_set_home_component(app_home_component_t component) {
    if ((unsigned)component >= APP_HOME_COMPONENT_COUNT || component == 3) return ESP_ERR_INVALID_ARG;
    esp_err_t err = preference_save_u8(NVS_KEY_HOME_COMPONENT, component);
    if (err == ESP_OK) s_home_component = component;
    return err;
}
esp_err_t app_settings_set_home_goal_minutes(uint8_t minutes) {
    if (minutes < 5 || minutes > 180 || minutes % 5) return ESP_ERR_INVALID_ARG;
    esp_err_t err = preference_save_u8(NVS_KEY_HOME_GOAL, minutes);
    if (err == ESP_OK) s_home_goal_minutes = minutes;
    return err;
}

bool app_settings_home_full_refresh(void) { return s_home_full_refresh; }
app_main_refresh_mode_t app_settings_main_refresh_mode(void) { return s_main_refresh; }
bool app_settings_main_fast_refresh(void) { return s_main_refresh == APP_MAIN_REFRESH_FAST; }
void app_settings_set_main_refresh_mode(app_main_refresh_mode_t mode) {
    // 只接受普通与水波纹；快刷不再有入口，内部调用也被忽略。
    // Accept ordinary and water only; the retired fast mode is ignored even from internal callers.
    if ((mode != APP_MAIN_REFRESH_NORMAL && mode != APP_MAIN_REFRESH_WATER) || mode == s_main_refresh) return;
    s_main_refresh = mode;
    nvs_put_u8(NVS_KEY_MAIN_REFRESH, (uint8_t)mode);
}
uint8_t app_settings_auto_lock_minutes(void) { return s_auto_lock_minutes; }
void app_settings_set_auto_lock_minutes(uint8_t minutes) {
    if (minutes != 0 && minutes != 1 && minutes != 5 && minutes != 10) return;
    if (s_auto_lock_minutes == minutes) return;
    s_auto_lock_minutes = minutes;
    nvs_put_u8(NVS_KEY_AUTO_LOCK, minutes);
}

bool app_settings_power_double_lock(void) { return s_power_double_lock; }
bool app_settings_set_power_double_lock(bool enabled) {
    if (enabled != s_power_double_lock && preference_save_u8(NVS_KEY_POWER_DBL_LOCK, enabled) != ESP_OK) return false;
    s_power_double_lock = enabled;
    return true;
}

bool app_settings_auto_time_sync(void) { return s_auto_time_sync; }
bool app_settings_auto_ota(void) { return s_auto_ota; }
void app_settings_set_auto_ota(bool on) {
    if (s_auto_ota == on) return;
    s_auto_ota = on;
    nvs_put_u8(NVS_KEY_AUTO_OTA, on ? 1 : 0);
}

bool app_settings_cellular_enabled(void) { return s_cellular_enabled; }
void app_settings_set_cellular_enabled(bool enabled) {
    s_cellular_enabled = enabled;
    nvs_put_u8(NVS_KEY_CELLULAR, enabled ? 1 : 0);
}
bool app_settings_cellular_capability_known(void) { return s_cellular_capability_known; }
bool app_settings_cellular_capable(void) { return s_cellular_capability_known && s_cellular_capable; }
void app_settings_set_cellular_capability(bool capable) {
    if (s_cellular_capability_known && s_cellular_capable == capable) return;
    s_cellular_capability_known = true;
    s_cellular_capable = capable;
    nvs_put_u8(NVS_KEY_CELLULAR_CAPABILITY, capable ? 2 : 1);
}
network_route_t app_settings_network_route(void) { return s_network_route; }
void app_settings_set_network_route(network_route_t route) {
    if (!network_route_valid(route) || route == s_network_route) return;
    s_network_route = route;
    nvs_put_u8(NVS_KEY_NETWORK_ROUTE, (uint8_t)route);
}
network_auto_priority_t app_settings_network_auto_priority(void) { return s_network_priority; }
void app_settings_set_network_auto_priority(network_auto_priority_t priority) {
    if (!network_auto_priority_valid(priority) || priority == s_network_priority) return;
    s_network_priority = priority;
    nvs_put_u8(NVS_KEY_NETWORK_PRIORITY, (uint8_t)priority);
}
bool app_settings_set_zone(uint8_t id) {
    if (!device_zone_valid(id)) return false;
    if (id == device_zone_current()) return true;
    nvs_handle_t h;
    if (settings_write_open(&h) != ESP_OK) return false;
    esp_err_t err = nvs_set_u8(h, NVS_KEY_ZONE, id);
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    if (err == ESP_OK) device_zone_apply(id);
    return err == ESP_OK;
}

void app_settings_set_auto_time_sync(bool on) {
    if (s_auto_time_sync == on) return;
    s_auto_time_sync = on;
    nvs_put_u8(NVS_KEY_AUTO_TIME, on ? 1 : 0);
}

uint32_t app_settings_time_sync_last(void) { return s_time_sync_last; }
void app_settings_set_time_sync_last(uint32_t utc) {
    if (s_time_sync_last == utc) return;
    s_time_sync_last = utc;
    nvs_put_u32(NVS_KEY_TSYNC_AT, utc);
}

uint32_t app_settings_time_sync_attempt(void) { return s_time_sync_try; }
void app_settings_set_time_sync_attempt(uint32_t utc) {
    if (s_time_sync_try == utc) return;
    s_time_sync_try = utc;
    nvs_put_u32(NVS_KEY_TSYNC_TRY, utc);
}

void app_settings_set_home_full_refresh(bool enabled) {
    if (enabled == s_home_full_refresh) return;
    s_home_full_refresh = enabled;
    nvs_put_u8(NVS_KEY_HOME_FULL, enabled ? 1 : 0);
}

bool app_settings_touch_haptics(void) { return s_touch_haptics; }
void app_settings_set_touch_haptics(bool on) {
    if (on == s_touch_haptics) return;
    s_touch_haptics = on;
    nvs_put_u8(NVS_KEY_TOUCH_HAPTIC, on ? 1 : 0);
    haptics_set_enabled(on);
}

bool app_settings_batt_log(void) { return s_batt_log; }
void app_settings_set_batt_log(bool on) {
    if (on == s_batt_log) return;
    s_batt_log = on;
    nvs_put_u8(NVS_KEY_BATT_LOG, on ? 1 : 0);
    // 立即生效：关闭后下一次唤醒不再建文件；打开后最多一分钟写入第一行。
    // Take effect at once: off stops any further file creation, on writes the first line within a minute.
    device_power_set_batt_log(on);
}

bool app_settings_sys_log(void) { return s_sys_log; }
void app_settings_set_sys_log(bool on) {
    if (on == s_sys_log) return;
    s_sys_log = on;
    nvs_put_u8(NVS_KEY_SYS_LOG, on ? 1 : 0);
    system_log_set_enabled(on);
}

uint8_t app_settings_haptic_intensity(void) { return s_haptic_intensity; }
void app_settings_set_haptic_intensity(uint8_t intensity) {
    if (intensity > APP_HAPTIC_STRONG) intensity = APP_HAPTIC_STRONG;
    if (intensity == s_haptic_intensity) return;
    s_haptic_intensity = intensity;
    nvs_put_u8(NVS_KEY_HAPTIC_LEVEL, intensity);
    haptics_set_intensity(intensity);
}

// 这些可选资源和签名在新旧固件中都将缺键解释为空；不对有旧键回退的设置使用此规则。
// Both old and new firmware interpret absence as empty for these values; never apply this to keys with legacy fallbacks.
static bool omit_empty_text(const char *key, const char *value) {
    if (!value || *value) return false;
    static const char *const optional[] = {NVS_KEY_AVATAR, NVS_KEY_STATUS_SIGNATURE, NVS_KEY_BOOK_BACKGROUND,
        NVS_KEY_FONT, NVS_KEY_DICT_FONT, NVS_KEY_SYS_FONT, NVS_KEY_BOOKMARK, NVS_KEY_WALLPAPER, NVS_KEY_ROTATION};
    for (size_t i = 0; i < sizeof(optional) / sizeof(optional[0]); ++i)
        if (!strcmp(key, optional[i])) return true;
    return false;
}
static esp_err_t write_text(nvs_handle_t h, restore_nvs_t *image, const char *key, const char *value) {
    if (omit_empty_text(key, value)) {
        if (image) return restore_nvs_erase(image, NVS_NS, key);
        esp_err_t err = nvs_erase_key(h, key);
        return err == ESP_ERR_NVS_NOT_FOUND ? ESP_OK : err;
    }
    return image ? restore_nvs_write(image, NVS_NS, key, NVS_TYPE_STR, value, strlen(value) + 1)
                 : nvs_set_str(h, key, value);
}

static bool nvs_put_str(const char *key, const char *value) {
    nvs_handle_t h;
    esp_err_t err = settings_write_open(&h);
    if (err != ESP_OK) { ESP_LOGE(TAG, "save %s open: %s", key, esp_err_to_name(err)); return false; }
    err = write_text(h, NULL, key, value);
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    if (err != ESP_OK) ESP_LOGE(TAG, "save %s: %s", key, esp_err_to_name(err));
    return err == ESP_OK;
}

const char *app_settings_device_name(void) { return s_device_name; }
void app_settings_set_device_name(const char *name) {
    if (!name || !name[0] || strnlen(name, sizeof(s_device_name)) >= sizeof(s_device_name)) return;
    if (nvs_put_str(NVS_KEY_DEVICE_NAME, name)) strlcpy(s_device_name, name, sizeof(s_device_name));
}
const char *app_settings_avatar_path(void) { return s_avatar; }
void app_settings_set_avatar_path(const char *path) {
    if (!path || (path[0] && strncmp(path, "/sdcard/", 8)) ||
        strnlen(path, sizeof(s_avatar)) >= sizeof(s_avatar)) return;
    if (nvs_put_str(NVS_KEY_AVATAR, path)) strlcpy(s_avatar, path, sizeof(s_avatar));
}
const char *app_settings_status_signature(void) { return s_status_signature; }
void app_settings_set_status_signature(const char *signature) {
    if (!signature || strnlen(signature, sizeof(s_status_signature)) >= sizeof(s_status_signature)) return;
    if (nvs_put_str(NVS_KEY_STATUS_SIGNATURE, signature))
        strlcpy(s_status_signature, signature, sizeof(s_status_signature));
}

const char* app_settings_font_path(void) {
    return s_font;
}

static void log_font_save_failure(const char *key, const char *reason, const char *path, size_t len, size_t cap) {
    nvs_stats_t st = {0};
    const bool has_stats = nvs_get_stats(NULL, &st) == ESP_OK;
    ESP_LOGW(TAG, "FONT_SAVE_FAIL key=%s reason=%s len=%u cap=%u nvs=%u/%u path=%.96s",
             key, reason, (unsigned)len, (unsigned)cap,
             has_stats ? (unsigned)st.used_entries : 0u,
             has_stats ? (unsigned)st.free_entries : 0u,
             path ? path : "");
    system_log_critical("FONT_SAVE_FAIL", "key=%s reason=%s len=%u cap=%u nvs=%u/%u path=%.96s",
                        key, reason, (unsigned)len, (unsigned)cap,
                        has_stats ? (unsigned)st.used_entries : 0u,
                        has_stats ? (unsigned)st.free_entries : 0u,
                        path ? path : "");
}

const char* app_settings_system_font_path(void) { return s_system_font; }
void app_settings_set_system_font_path(const char* path) {
    if(!path)path="";
    const size_t len = strnlen(path, sizeof(s_system_font));
    if(len>=sizeof(s_system_font)) {
        log_font_save_failure(NVS_KEY_SYS_FONT, "path_too_long", path, len, sizeof(s_system_font));
        return;
    }
    if(nvs_put_str(NVS_KEY_SYS_FONT,path)) strlcpy(s_system_font,path,sizeof(s_system_font));
    else log_font_save_failure(NVS_KEY_SYS_FONT, "nvs_write_fail", path, len, sizeof(s_system_font));
}

uint8_t app_settings_system_font_size(void) { return s_system_size; }
void app_settings_set_system_font_size(uint8_t percent) {
    if (percent < 100 || percent > 200 || percent % 10 || percent == s_system_size) return;
    nvs_handle_t h;
    if(settings_write_open(&h)!=ESP_OK)return;
    esp_err_t err=nvs_set_u8(h,NVS_KEY_SYS_SIZE,percent);
    if(err==ESP_OK)err=nvs_commit(h);
    settings_write_close(h);
    if(err==ESP_OK)s_system_size=percent;
}
uint8_t app_settings_system_contrast(void) { return s_system_contrast; }
void app_settings_set_system_contrast(uint8_t percent) {
    if (percent < 100 || percent > 140 || percent % 10 || percent == s_system_contrast) return;
    s_system_contrast = percent;
    nvs_put_u8(NVS_KEY_SYS_CONTRAST, percent);
}
uint8_t app_settings_lock_style(void) { return s_lock_style; }
bool app_settings_clock_landscape(void) { return s_clock_landscape; }
bool app_settings_lock_cover_crop(void) { return s_lock_cover_crop; }
void app_settings_set_lock_style(uint8_t style) {
    if (style > APP_LOCK_STYLE_BOOK_COVER || style == s_lock_style) return;
    nvs_handle_t h;
    if (settings_write_open(&h) != ESP_OK) return;
    esp_err_t err = nvs_set_u8(h, NVS_KEY_LOCK_FACE, lock_face_encode(style, s_calendar_style, s_lock_cover_crop, s_clock_landscape));
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    if (err == ESP_OK) s_lock_style = style;
}
app_ticket_background_t app_settings_ticket_background(void) { return s_ticket_background; }
bool app_settings_set_ticket_background(app_ticket_background_t background) {
    if (background != APP_TICKET_BACKGROUND_TRANSPARENT && background != APP_TICKET_BACKGROUND_COVER)
        return false;
    if (background == s_ticket_background) return true;
    nvs_handle_t h;
    if (settings_write_open(&h) != ESP_OK) return false;
    esp_err_t err = nvs_set_u8(h, NVS_KEY_TICKET_BACKGROUND, (uint8_t)background);
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    if (err != ESP_OK) return false;
    s_ticket_background = background;
    return true;
}
app_calendar_style_t app_settings_calendar_style(void) { return s_calendar_style; }
bool app_settings_set_calendar_style(app_calendar_style_t style) {
    if (style != APP_CALENDAR_ALMANAC && style != APP_CALENDAR_MONTH) return false;
    if (style == s_calendar_style && s_lock_style == 4) return true;
    nvs_handle_t h;
    if (settings_write_open(&h) != ESP_OK) return false;
    esp_err_t err = nvs_set_u8(h, NVS_KEY_LOCK_FACE, lock_face_encode(4, style, s_lock_cover_crop, s_clock_landscape));
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    if (err != ESP_OK) return false;
    s_calendar_style = style;
    s_lock_style = 4;
    return true;
}
const char* app_settings_bookmark_path(void) { return s_bookmark; }
void app_settings_set_bookmark_path(const char *path) {
    const char *ext=path?strrchr(path,'.'):NULL;
    if(!path || (path[0] && (strncmp(path,"/sdcard/",8)||!ext||
        (strcasecmp(ext,".png")&&strcasecmp(ext,".jpg")&&strcasecmp(ext,".jpeg")))) ||
        strnlen(path,sizeof(s_bookmark))>=sizeof(s_bookmark)) return;
    if (nvs_put_str(NVS_KEY_BOOKMARK, path)) strlcpy(s_bookmark, path, sizeof(s_bookmark));
}
const char* app_settings_wallpaper_path(void) { return s_wallpaper; }
static wallpaper_rotation_t restart_rotation(const char *path) {
    wallpaper_rotation_t v = s_rotation;
    v.used = v.position = 0;
    if (path && *path && strncasecmp(path, WALLPAPER_DIR "/", sizeof(WALLPAPER_DIR))) v.mode = WALL_ROTATE_OFF;
    return v;
}
void app_settings_set_wallpaper_path(const char* path) {
    if (!path || (path[0] && strncmp(path,"/sdcard/",8)) || strnlen(path,sizeof(s_wallpaper))>=sizeof(s_wallpaper)) return;
    if (s_rotation.mode && app_settings_lock_style() == 1 && path[0]) {
        (void)app_settings_select_lock(1, path, s_wallpaper_mode);
        return;
    }
    if (nvs_put_str(NVS_KEY_WALLPAPER, path)) strlcpy(s_wallpaper, path, sizeof(s_wallpaper));
}
app_bookmark_mode_t app_settings_bookmark_mode(void) { return s_bookmark_mode; }
bool app_settings_set_bookmark_mode(app_bookmark_mode_t mode) {
    if (mode != APP_BOOKMARK_MODE_CROP && mode != APP_BOOKMARK_MODE_FIT) return false;
    if (mode == s_bookmark_mode) return true;
    nvs_handle_t h;
    if (settings_write_open(&h) != ESP_OK) return false;
    esp_err_t err = nvs_set_u8(h, NVS_KEY_BOOKMARK_MODE, (uint8_t)mode);
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    if (err != ESP_OK) return false;
    s_bookmark_mode = mode;
    return true;
}
app_wallpaper_mode_t app_settings_wallpaper_mode(void) { return s_wallpaper_mode; }
bool app_settings_set_wallpaper_mode(app_wallpaper_mode_t mode) {
    if (mode != APP_WALLPAPER_MODE_CROP && mode != APP_WALLPAPER_MODE_FIT) return false;
    if (mode == s_wallpaper_mode) return true;
    nvs_handle_t h;
    if (settings_write_open(&h) != ESP_OK) return false;
    esp_err_t err = nvs_set_u8(h, NVS_KEY_WALLPAPER_MODE, (uint8_t)mode);
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    if (err != ESP_OK) return false;
    s_wallpaper_mode = mode;
    return true;
}
bool app_settings_wallpaper_refresh_selectable(bool shutdown, uint8_t style) {
    const unsigned mask = shutdown ? OFF_ART_FAST_MASK : LOCK_ART_FAST_MASK;
    if (style >= 8 || !(mask & (1u << style))) return false;
    if (shutdown && style == APP_OFF_TICKET) return s_off_art.ticket_background != APP_TICKET_BACKGROUND_TRANSPARENT;
    if (!shutdown && style == 0) return s_ticket_background != APP_TICKET_BACKGROUND_TRANSPARENT;
    return true;
}
bool app_settings_wallpaper_fast(bool shutdown, uint8_t style) {
    return !app_settings_wallpaper_refresh_selectable(shutdown, style) ||
        (((shutdown ? s_off_art_fast : s_lock_art_fast) & (1u << style)) != 0);
}
bool app_settings_set_wallpaper_fast(bool shutdown, uint8_t style, bool fast) {
    if (!app_settings_wallpaper_refresh_selectable(shutdown, style)) return false;
    uint8_t *saved = shutdown ? &s_off_art_fast : &s_lock_art_fast;
    const unsigned bit = 1u << style;
    const uint8_t value = fast ? *saved | bit : *saved & ~bit;
    if (value == *saved) return true;
    nvs_handle_t h;
    if (settings_write_open(&h) != ESP_OK) return false;
    esp_err_t err = nvs_set_u8(h, shutdown ? NVS_KEY_OFF_ART_FAST : NVS_KEY_LOCK_ART_FAST, value);
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    if (err != ESP_OK) return false;
    *saved = value;
    return true;
}
static bool select_lock(uint8_t style,const char *image,unsigned option,wallpaper_rotation_t rotation) {
    char next[24], previous[24];
    if (!rotation_valid(rotation)) return false;
    rotation_encode(next, rotation);
    rotation_encode(previous, s_rotation);
    bool changed = strcmp(next, previous) != 0;
    if(style>APP_LOCK_STYLE_BOOK_COVER ||
       (style == 1 ? option > APP_WALLPAPER_MODE_FIT :
        style == 3 ? option > APP_BOOKMARK_MODE_FIT : option > 1u)) return false;
    if(style==1||style==3){
        const char *ext=image?strrchr(image,'.'):NULL;
        if(!image||strncmp(image,"/sdcard/",8)||strnlen(image,sizeof(s_wallpaper))>=sizeof(s_wallpaper)||!ext||
           (strcasecmp(ext,".png")&&strcasecmp(ext,".jpg")&&strcasecmp(ext,".jpeg")))return false;
    }
    unsigned calendar=style==4?option:(unsigned)s_calendar_style;
    unsigned wallpaper_mode=style==1?option:(unsigned)s_wallpaper_mode;
    unsigned bookmark_mode=style==3?option:(unsigned)s_bookmark_mode;
    bool cover_crop=style==APP_LOCK_STYLE_BOOK_COVER?option!=0:s_lock_cover_crop;
    bool landscape=style==APP_LOCK_STYLE_CLOCK?option!=0:s_clock_landscape;
    bool same=style==s_lock_style && landscape==s_clock_landscape && cover_crop==s_lock_cover_crop && (style!=0||option==(unsigned)s_ticket_background) &&
        (style!=4||option==(unsigned)s_calendar_style) && (style!=1||!strcmp(image,s_wallpaper)) &&
        (style!=1||wallpaper_mode==(unsigned)s_wallpaper_mode) &&
        (style!=3||bookmark_mode==(unsigned)s_bookmark_mode) &&
        (style!=3||!strcmp(image,s_bookmark));
    if(same && !changed)return true;
    nvs_handle_t h;
    if(settings_write_open(&h)!=ESP_OK)return false;
    esp_err_t err=ESP_OK;
    if(changed)err=nvs_set_str(h,NVS_KEY_ROTATION,next);
    if(err==ESP_OK&&!same&&(style==1||style==3))err=nvs_set_str(h,style==1?NVS_KEY_WALLPAPER:NVS_KEY_BOOKMARK,image);
    if(err==ESP_OK&&!same&&style==1)err=nvs_set_u8(h,NVS_KEY_WALLPAPER_MODE,(uint8_t)wallpaper_mode);
    if(err==ESP_OK&&style==3)err=nvs_set_u8(h,NVS_KEY_BOOKMARK_MODE,(uint8_t)bookmark_mode);
    if(style==0)err=nvs_set_u8(h,NVS_KEY_TICKET_BACKGROUND,option);
    if(err==ESP_OK&&!same)err=nvs_set_u8(h,NVS_KEY_LOCK_FACE,lock_face_encode(style,calendar,cover_crop,landscape));
    if(err==ESP_OK)err=nvs_commit(h);
    if(err!=ESP_OK){
        // NVS逐项立即写入；后续字段失败时尽力恢复已写副项，运行态始终保持旧值。
        // NVS writes items immediately; restore secondary fields on a later failure and retain live state.
        if(changed)(void)nvs_set_str(h,NVS_KEY_ROTATION,previous);
        if(style==1||style==3)(void)write_text(h,NULL,style==1?NVS_KEY_WALLPAPER:NVS_KEY_BOOKMARK,style==1?s_wallpaper:s_bookmark);
        if(style==1)(void)nvs_set_u8(h,NVS_KEY_WALLPAPER_MODE,(uint8_t)s_wallpaper_mode);
        if(style==3)(void)nvs_set_u8(h,NVS_KEY_BOOKMARK_MODE,(uint8_t)s_bookmark_mode);
        if(style==0)(void)nvs_set_u8(h,NVS_KEY_TICKET_BACKGROUND,s_ticket_background);
        (void)nvs_set_u8(h,NVS_KEY_LOCK_FACE,lock_face_encode(s_lock_style,s_calendar_style,s_lock_cover_crop,s_clock_landscape));
        (void)nvs_commit(h);
    }
    settings_write_close(h);
    if(err!=ESP_OK)return false;
    s_rotation=rotation;
    if(same)return true;
    s_lock_style=style;s_calendar_style=(app_calendar_style_t)calendar;s_lock_cover_crop=cover_crop;
    s_clock_landscape=landscape;
    if(style==0)s_ticket_background=(app_ticket_background_t)option;
    if (style == 1) {
        if (image != s_wallpaper) strlcpy(s_wallpaper, image, sizeof(s_wallpaper));
        s_wallpaper_mode = (app_wallpaper_mode_t)wallpaper_mode;
    }
    if(style==3){strlcpy(s_bookmark,image,sizeof(s_bookmark));s_bookmark_mode=(app_bookmark_mode_t)bookmark_mode;}
    return true;
}

bool app_settings_select_lock(uint8_t style,const char *image,unsigned option) {
    return select_lock(style, image, option, style == 1 ? restart_rotation(image) : s_rotation);
}
bool app_settings_save_rotation(wallpaper_rotation_t value, const char *path) {
    if (!rotation_valid(value)) return false;
    if (value.mode) {
        if (!path || strncasecmp(path, WALLPAPER_DIR "/", sizeof(WALLPAPER_DIR))) return false;
        return select_lock(1, path, s_wallpaper_mode, value);
    }
    char raw[24];
    rotation_encode(raw, value);
    if (!nvs_put_str(NVS_KEY_ROTATION, raw)) return false;
    s_rotation = value;
    return true;
}

static void nvs_put_u8(const char* key, uint8_t value) {
    nvs_handle_t h;
    if (settings_write_open(&h) != ESP_OK) return;
    nvs_set_u8(h, key, value);
    nvs_commit(h);
    settings_write_close(h);
}

static void nvs_put_u32(const char* key, uint32_t value) {
    nvs_handle_t h;
    if (settings_write_open(&h) != ESP_OK) return;
    nvs_set_u32(h, key, value);
    nvs_commit(h);
    settings_write_close(h);
}

uint8_t app_settings_last_wake(void) {
    return s_last_wake;
}

void app_settings_set_last_wake(uint8_t src) {
    if (src == s_last_wake) return;
    s_last_wake = src;
    nvs_put_u8(NVS_KEY_WAKE, src);
}

uint8_t app_settings_last_boot(void) {
    return s_last_boot;
}

void app_settings_set_last_boot(uint8_t reason) {
    if (reason == 0 || reason == s_last_boot) return;
    s_last_boot = reason;
    nvs_put_u8(NVS_KEY_BOOT, reason);
}

bool app_settings_pickup_wake(void) {
    return s_pickup_wake;
}

void app_settings_set_pickup_wake(bool on) {
    if (s_pickup_wake == on) return;
    s_pickup_wake = on;
    nvs_put_u8(NVS_KEY_PICKUP, on ? 1 : 0);
}

void app_settings_set_font_path(const char* path) {
    if(!path)path="";
    const size_t len = strnlen(path, sizeof(s_font));
    if(len>=sizeof(s_font)) {
        log_font_save_failure(NVS_KEY_FONT, "path_too_long", path, len, sizeof(s_font));
        return;
    }
    if(nvs_put_str(NVS_KEY_FONT,path)) strlcpy(s_font,path,sizeof(s_font));
    else log_font_save_failure(NVS_KEY_FONT, "nvs_write_fail", path, len, sizeof(s_font));
}

const char* app_settings_dictionary_font_path(void) { return s_dict_font; }
void app_settings_set_dictionary_font_path(const char* path) {
    if(!path)path="";
    const size_t len = strnlen(path, sizeof(s_dict_font));
    if(len>=sizeof(s_dict_font)) {
        log_font_save_failure(NVS_KEY_DICT_FONT, "path_too_long", path, len, sizeof(s_dict_font));
        return;
    }
    if(nvs_put_str(NVS_KEY_DICT_FONT,path)) strlcpy(s_dict_font,path,sizeof(s_dict_font));
    else log_font_save_failure(NVS_KEY_DICT_FONT, "nvs_write_fail", path, len, sizeof(s_dict_font));
}

int8_t app_settings_book_weight(void) { return (int8_t)s_book_weight - 2; }
app_book_antialias_t app_settings_book_antialias(void) { return s_book_antialias; }
bool app_settings_set_book_antialias(app_book_antialias_t mode) {
    if (mode != APP_BOOK_AA_OFF && mode != APP_BOOK_AA_STANDARD && mode != APP_BOOK_AA_WEAK) return false;
    if (mode == s_book_antialias) return true;
    nvs_handle_t h;
    if (settings_write_open(&h) != ESP_OK) return false;
    esp_err_t err = nvs_set_u8(h, NVS_KEY_BOOK_AA, (uint8_t)mode);
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    if (err == ESP_OK) s_book_antialias = mode;
    return err == ESP_OK;
}
int8_t app_settings_book_weight_fine(void) {return s_book_weight_fine;}
bool app_settings_set_book_weight_fine(int8_t steps) {
    if(steps < -APP_BOOK_WEIGHT_FINE_MAX || steps > APP_BOOK_WEIGHT_FINE_MAX)return false;
    if(steps==s_book_weight_fine)return true;
    uint8_t legacy=(uint8_t)(steps/APP_BOOK_WEIGHT_SUBSTEPS+2);
    nvs_handle_t h;
    if(settings_write_open(&h)!=ESP_OK)return false;
    esp_err_t err=nvs_set_u8(h,NVS_KEY_BOOK_WEIGHT_FINE,steps+APP_BOOK_WEIGHT_FINE_MAX);
    if(err==ESP_OK)err=nvs_set_u8(h,NVS_KEY_BOOK_WEIGHT,legacy);
    if(err==ESP_OK)err=nvs_commit(h);
    settings_write_close(h);
    if(err==ESP_OK){s_book_weight=legacy;s_book_weight_fine=steps;}
    return err==ESP_OK;
}
bool app_settings_set_book_weight(int8_t level) {
    return level>=-2&&level<=2&&app_settings_set_book_weight_fine(level*APP_BOOK_WEIGHT_SUBSTEPS);
}

uint8_t app_settings_book_px(void) {
    return s_book_px;
}

void app_settings_set_book_px(uint8_t px) {
    px = valid_book_px(px);
    if (s_book_px == px) return;
    s_book_px = px;
    nvs_put_u8(NVS_KEY_BOOK_PX, px);
}

bool app_settings_book_background_is_builtin(const char *path) {
    return path && (!strcmp(path, APP_BOOK_BACKGROUND_BUILTIN_GRID) ||
                    !strcmp(path, APP_BOOK_BACKGROUND_BUILTIN_DOTS));
}
const char *app_settings_book_background_path(void) { return s_book_background; }
bool app_settings_book_background_path_valid(const char *path) {
    return path && strnlen(path, sizeof(s_book_background)) < sizeof(s_book_background) &&
           (!path[0] || app_settings_book_background_is_builtin(path) ||
            (!strncmp(path, "/sdcard/pictures/", 17) && !strstr(path, "/../")));
}
bool app_settings_set_book_background_path(const char *path) {
    if (!app_settings_book_background_path_valid(path)) return false;
    if (!nvs_put_str(NVS_KEY_BOOK_BACKGROUND, path)) return false;
    strlcpy(s_book_background, path, sizeof(s_book_background));
    return true;
}

bool app_settings_relocate_book_background(const char *path) {
    static const char root[] = "/sdcard/pictures/";
    char normalized[sizeof(s_book_background)];
    if (!path || strnlen(path, sizeof(normalized)) >= sizeof(normalized)) return false;
    if (strncasecmp(path, root, sizeof(root) - 1)) return app_settings_set_book_background_path("");
    // 规范化固定前缀，兼容旧固件和备份的路径检查；合法路径保存失败不清空原设置。
    // Normalize the fixed prefix for older firmware and backups; never clear on a valid path's save failure.
    strlcpy(normalized, path, sizeof(normalized));
    memcpy(normalized, root, sizeof(root) - 1);
    return app_settings_set_book_background_path(normalized);
}

uint8_t app_settings_reader_full_pages(void) { return s_reader_full_pages; }
void app_settings_set_reader_full_pages(uint8_t pages) {
    if ((pages != 0 && pages != 5 && pages != 10 && pages != 15 && pages != 30) ||
        pages == s_reader_full_pages) return;
    s_reader_full_pages = pages;
    nvs_put_u8(NVS_KEY_READER_FULL, pages);
}
uint8_t app_settings_reader_turn_effect(void) { return s_reader_turn_effect; }
void app_settings_set_reader_turn_effect(uint8_t effect) {
    if (effect > 1 || effect == s_reader_turn_effect) return;
    s_reader_turn_effect = effect;
    nvs_put_u8(NVS_KEY_READER_TURN, effect);
}
bool app_settings_reader_power_turn(void) { return s_reader_power_turn; }
void app_settings_set_reader_power_turn(bool on) {
    if (s_reader_power_turn == on) return;
    s_reader_power_turn = on;
    nvs_put_u8(NVS_KEY_POWER_TURN, on ? 1 : 0);
}
bool app_settings_reader_volume_turn(void) { return s_reader_volume_turn; }
void app_settings_set_reader_volume_turn(bool on) {
    if (s_reader_volume_turn == on) return;
    s_reader_volume_turn = on;
    nvs_put_u8(NVS_KEY_VOLUME_TURN, on ? 1 : 0);
}
bool app_settings_reader_volume_reverse(void) { return s_reader_volume_reverse; }
bool app_settings_set_reader_volume_reverse(bool reversed) {
    if (reversed != s_reader_volume_reverse &&
        preference_save_u8(NVS_KEY_VOLUME_REVERSE, reversed ? 1 : 0) != ESP_OK)
        return false;
    s_reader_volume_reverse = reversed;
    return true;
}
bool app_settings_reader_landscape_notice_muted(void) { return s_reader_landscape_notice_muted; }
bool app_settings_set_reader_landscape_notice_muted(bool muted) {
    if (muted != s_reader_landscape_notice_muted &&
        preference_save_u8(NVS_KEY_LANDSCAPE_NOTICE, muted ? 1 : 0) != ESP_OK)
        return false;
    s_reader_landscape_notice_muted = muted;
    return true;
}
bool app_settings_reader_shake_turn(void) { return s_reader_shake_turn; }
void app_settings_set_reader_shake_turn(bool on) {
    if (s_reader_shake_turn == on) return;
    s_reader_shake_turn = on;
    nvs_put_u8(NVS_KEY_SHAKE_TURN, on ? 1 : 0);
}
uint8_t app_settings_reader_auto_turn_sec(void) { return s_reader_auto_turn_sec; }
bool app_settings_set_reader_auto_turn_sec(uint8_t seconds) {
    if (!reader_auto_turn_valid(seconds)) return false;
    if (seconds != s_reader_auto_turn_sec &&
        preference_save_u8(NVS_KEY_AUTO_TURN, seconds) != ESP_OK)
        return false;
    s_reader_auto_turn_sec = seconds;
    return true;
}
bool app_settings_reader_statusbar(void) { return s_reader_statusbar; }
bool app_settings_reader_touch_disabled(void) { return s_reader_touch_disabled; }
static bool reader_touch_binding(const uint8_t keys[3], uint8_t hold, uint8_t double_action, uint8_t up, const uint8_t extra[EXTRA_KEYS]) {
    return memchr(extra, APP_READER_KEY_TOUCH, EXTRA_KEYS) != NULL || keys[0] == APP_READER_KEY_TOUCH || keys[1] == APP_READER_KEY_TOUCH ||
        keys[2] == APP_READER_KEY_TOUCH || hold == APP_READER_KEY_TOUCH ||
        double_action == APP_READER_KEY_TOUCH || up == APP_READER_KEY_TOUCH;
}
bool app_settings_reader_touch_toggle_bound(void) {
    return reader_touch_binding(s_reader_keys, s_reader_hold_action, s_reader_double_action, s_reader_up_action, s_extra_keys);
}
bool app_settings_set_reader_touch_disabled(bool on) {
    if (on && !app_settings_reader_touch_toggle_bound()) return false;
    if (s_reader_touch_disabled == on) return true;
    nvs_handle_t h;
    if (settings_write_open(&h) != ESP_OK) return false;
    esp_err_t err = nvs_set_u8(h, NVS_KEY_TOUCH_DISABLED, on ? 1 : 0);
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    if (err == ESP_OK) s_reader_touch_disabled = on;
    return err == ESP_OK;
}

app_annotation_style_t app_settings_annotation_style(void) { return s_annotation_style; }
bool app_settings_set_annotation_style(app_annotation_style_t style) {
    if (style != APP_ANNOTATION_STYLE_HIGHLIGHT && style != APP_ANNOTATION_STYLE_UNDERLINE) return false;
    if (s_annotation_style == style) return true;
    nvs_handle_t h;
    if (settings_write_open(&h) != ESP_OK) return false;
    esp_err_t err = nvs_set_u8(h, NVS_KEY_ANNOTATION_STYLE, (uint8_t)style);
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    if (err == ESP_OK) s_annotation_style = style;
    return err == ESP_OK;
}
void app_settings_set_reader_statusbar(bool on) {
    if (s_reader_statusbar == on) return;
    s_reader_statusbar = on;
    nvs_put_u8(NVS_KEY_STATUS, on ? 1 : 0);
    // 同步旧沉浸位（1=隐藏），旧固件降级后全屏行为保持一致。/ Mirror the retired immersive
    // bit (1=hidden) so a downgrade keeps the same full-screen behavior.
    nvs_put_u8(NVS_KEY_IMMERSIVE, on ? 0 : 1);
}

bool app_settings_reader_hide_images(void) { return s_reader_hide_images; }
void app_settings_set_reader_hide_images(bool on) {
    if (s_reader_hide_images == on) return;
    s_reader_hide_images = on;
    nvs_put_u8(NVS_KEY_HIDE_IMAGES, on ? 1 : 0);
}
bool app_settings_book_fonts(void) { return s_book_fonts; }
void app_settings_set_book_fonts(bool on) {
    if (s_book_fonts == on) return;
    s_book_fonts = on;
    nvs_put_u8(NVS_KEY_BOOK_FONTS, on ? 1 : 0);
}
bool app_settings_book_vertical(void) { return s_book_vertical; }
void app_settings_set_book_vertical(bool on) {
    if (s_book_vertical == on) return;
    s_book_vertical = on;
    nvs_put_u8(NVS_KEY_BOOK_VERTICAL, on ? 1 : 0);
}
uint8_t app_settings_book_title_style(void) { return s_book_title_style; }
void app_settings_set_book_title_style(uint8_t style) {
    if (style >= APP_BOOK_TITLE_STYLE_COUNT) style = APP_BOOK_TITLE_STYLE_DEFAULT;
    if (s_book_title_style == style) return;
    s_book_title_style = style;
    nvs_put_u8(NVS_KEY_BOOK_TITLE_STYLE, style);
}
uint8_t app_settings_book_title_size(void) { return s_book_title_size; }
void app_settings_set_book_title_size(uint8_t px) {
    px = book_title_size_snap(px);
    if (s_book_title_size == px) return;
    s_book_title_size = px;
    nvs_put_u8(NVS_KEY_BOOK_TITLE_SIZE, px);
}
bool app_settings_ble_turner(void) { return s_ble_turner; }
app_reader_key_action_t app_settings_reader_key_action(unsigned key) {
    return key < 3 ? (app_reader_key_action_t)s_reader_keys[key] : APP_READER_KEY_NONE;
}
// 存储槽 0–5 保持旧 ABI；UI 与路由均使用键号和手势。/ Slots 0–5 retain the legacy ABI; UI and routing use key + gesture.
static unsigned binding_slot(unsigned key, app_key_gesture_t gesture) {
    static const uint8_t slots[4][APP_KEY_GESTURES] = {{0,6,7}, {1,4,3}, {2,8,9}, {5,10,11}};
    return key < 4 && (unsigned)gesture < APP_KEY_GESTURES ? slots[key][gesture] : 12;
}
static uint8_t *binding_value(unsigned slot) {
    if (slot < 3) return &s_reader_keys[slot];
    if (slot == 3) return &s_reader_hold_action;
    if (slot == 4) return &s_reader_double_action;
    if (slot == 5) return &s_reader_up_action;
    return &s_extra_keys[slot - 6];
}
app_reader_key_action_t app_settings_key_binding(unsigned key, app_key_gesture_t gesture) {
    unsigned slot = binding_slot(key, gesture);
    return slot < 12 ? *binding_value(slot) : APP_READER_KEY_NONE;
}
static bool binding_allowed(unsigned slot, app_reader_key_action_t action) {
    if (slot >= 12 || !reader_key_binding_valid(slot, action)) return false;
    if (!s_reader_touch_disabled || action == APP_READER_KEY_TOUCH) return true;
    for (unsigned i = 0; i < 12; ++i) if (i != slot && *binding_value(i) == APP_READER_KEY_TOUCH) return true;
    return false;
}
bool app_settings_reader_key_action_allowed(unsigned slot, app_reader_key_action_t action) {
    return slot < 6 && binding_allowed(slot, action);
}
bool app_settings_key_binding_allowed(unsigned key, app_key_gesture_t gesture, app_reader_key_action_t action) {
    return binding_allowed(binding_slot(key, gesture), action);
}
bool app_settings_set_key_binding(unsigned key, app_key_gesture_t gesture, app_reader_key_action_t action) {
    unsigned slot = binding_slot(key, gesture);
    if (!binding_allowed(slot, action)) return false;
    uint8_t *value = binding_value(slot);
    if (*value == action) return true;
    const char *name = slot < 3 ? s_reader_key_names[slot] : slot == 3 ? NVS_KEY_HOLD_ACTION :
        slot == 4 ? NVS_KEY_DOUBLE_ACTION : slot == 5 ? NVS_KEY_UP_ACTION : s_extra_names[slot-6];
    nvs_handle_t h;
    if (settings_write_open(&h) != ESP_OK) return false;
    esp_err_t err = nvs_set_u8(h, name, action);
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    if (err == ESP_OK) *value = action;
    return err == ESP_OK;
}
bool app_settings_set_reader_key_action(unsigned key, app_reader_key_action_t action) {
    return key < 3 && app_settings_set_key_binding(key, APP_KEY_SINGLE, action);
}
app_reader_key_action_t app_settings_reader_hold_action(void) { return s_reader_hold_action; }
bool app_settings_set_reader_hold_action(app_reader_key_action_t action) {
    return app_settings_set_key_binding(1, APP_KEY_HOLD, action);
}
app_reader_key_action_t app_settings_reader_double_action(void) { return s_reader_double_action; }
bool app_settings_set_reader_double_action(app_reader_key_action_t action) {
    return app_settings_set_key_binding(1, APP_KEY_DOUBLE, action);
}
app_reader_key_action_t app_settings_reader_up_action(void) { return s_reader_up_action; }
bool app_settings_set_reader_up_action(app_reader_key_action_t action) {
    return app_settings_set_key_binding(APP_KEY_UP, APP_KEY_SINGLE, action);
}
void app_settings_set_reader_key_preset(unsigned preset) {
    static const uint8_t values[2][3] = {
        {APP_READER_KEY_PREV, APP_READER_KEY_TOOLS, APP_READER_KEY_NEXT},
        {APP_READER_KEY_HOME, APP_READER_KEY_TOOLS, APP_READER_KEY_TOOLS}
    };
    if (preset < 1 || preset > 2) return;
    if (s_reader_touch_disabled && !reader_touch_binding(values[preset - 1],
        preset == 1 ? APP_READER_KEY_HOME : APP_READER_KEY_REFRESH,
        s_reader_double_action, s_reader_up_action, s_extra_keys)) return;
    nvs_handle_t h;
    esp_err_t err = settings_write_open(&h);
    if (err != ESP_OK) return;
    for (unsigned i = 0; i < 3 && err == ESP_OK; ++i) err = nvs_set_u8(h, s_reader_key_names[i], values[preset - 1][i]);
    if (err == ESP_OK) err = nvs_set_u8(h, NVS_KEY_HOLD_ACTION, preset == 1 ? APP_READER_KEY_HOME : APP_READER_KEY_REFRESH);
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    if (err == ESP_OK) {
        memcpy(s_reader_keys, values[preset - 1], sizeof(s_reader_keys));
        s_reader_hold_action = preset == 1 ? APP_READER_KEY_HOME : APP_READER_KEY_REFRESH;
    }
}

app_reader_slot_item_t app_settings_reader_chrome_item(unsigned bar, unsigned slot) {
    return bar < 2 && slot < 3
        ? (app_reader_slot_item_t)s_reader_chrome[bar * 3 + slot] : APP_READER_SLOT_BLANK;
}
bool app_settings_set_reader_chrome_item(unsigned bar, unsigned slot, app_reader_slot_item_t item) {
    if (bar >= 2 || slot >= 3 || item >= APP_READER_SLOT_COUNT) return false;
    if (s_reader_chrome[bar * 3 + slot] == item) return true;
    nvs_handle_t h;
    if (settings_write_open(&h) != ESP_OK) return false;
    esp_err_t err = nvs_set_u8(h, s_reader_chrome_names[bar * 3 + slot], item);
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    if (err == ESP_OK) s_reader_chrome[bar * 3 + slot] = item;
    return err == ESP_OK;
}
uint8_t app_settings_reader_chrome_height(unsigned bar) {
    return bar < 2 ? s_reader_chrome_heights[bar] : 0;
}
bool app_settings_set_reader_chrome_heights(uint8_t header, uint8_t footer) {
    if (!reader_chrome_heights_valid(header, footer)) return false;
    if (s_reader_chrome_heights[0] == header && s_reader_chrome_heights[1] == footer) return true;
    nvs_handle_t h;
    if (settings_write_open(&h) != ESP_OK) return false;
    esp_err_t err = nvs_set_u8(h, NVS_KEY_CHROME_HEADER_H, header);
    if (err == ESP_OK) err = nvs_set_u8(h, NVS_KEY_CHROME_FOOTER_H, footer);
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    if (err == ESP_OK) {
        s_reader_chrome_heights[0] = header;
        s_reader_chrome_heights[1] = footer;
    }
    return err == ESP_OK;
}
bool app_settings_reader_chrome_visible(unsigned bar) {
    return bar < 2 ? s_reader_chrome_visible[bar] : true;
}
bool app_settings_set_reader_chrome_visibility(bool header, bool footer) {
    if (s_reader_chrome_visible[0] == header && s_reader_chrome_visible[1] == footer) return true;
    nvs_handle_t h;
    if (settings_write_open(&h) != ESP_OK) return false;
    esp_err_t err = nvs_set_u8(h, NVS_KEY_CHROME_VISIBLE, (header ? 1 : 0) | (footer ? 2 : 0));
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    if (err == ESP_OK) {
        s_reader_chrome_visible[0] = header;
        s_reader_chrome_visible[1] = footer;
    }
    return err == ESP_OK;
}
bool app_settings_reader_progress_bar(void) { return s_reader_progress_bar; }
bool app_settings_set_reader_progress_bar(bool on) {
    if (s_reader_progress_bar == on) return true;
    nvs_handle_t h;
    if (settings_write_open(&h) != ESP_OK) return false;
    esp_err_t err = nvs_set_u8(h, NVS_KEY_READER_PROGRESS, on ? 1 : 0);
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    if (err == ESP_OK) s_reader_progress_bar = on;
    return err == ESP_OK;
}
bool app_settings_set_reader_chrome_default(void) {
    if (!memcmp(s_reader_chrome, s_reader_chrome_defaults, sizeof(s_reader_chrome)) &&
        s_reader_chrome_heights[0] == APP_READER_HEADER_HEIGHT_DEFAULT &&
        s_reader_chrome_heights[1] == APP_READER_FOOTER_HEIGHT_DEFAULT &&
        s_reader_chrome_visible[0] && s_reader_chrome_visible[1] && s_reader_progress_bar) return true;
    nvs_handle_t h;
    esp_err_t err = settings_write_open(&h);
    if (err != ESP_OK) return false;
    for (unsigned i = 0; i < 6 && err == ESP_OK; ++i)
        err = nvs_set_u8(h, s_reader_chrome_names[i], s_reader_chrome_defaults[i]);
    if (err == ESP_OK) err = nvs_set_u8(h, NVS_KEY_CHROME_HEADER_H, APP_READER_HEADER_HEIGHT_DEFAULT);
    if (err == ESP_OK) err = nvs_set_u8(h, NVS_KEY_CHROME_FOOTER_H, APP_READER_FOOTER_HEIGHT_DEFAULT);
    if (err == ESP_OK) err = nvs_set_u8(h, NVS_KEY_CHROME_VISIBLE, 3);
    if (err == ESP_OK) err = nvs_set_u8(h, NVS_KEY_READER_PROGRESS, 1);
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    if (err == ESP_OK) {
        memcpy(s_reader_chrome, s_reader_chrome_defaults, sizeof(s_reader_chrome));
        s_reader_chrome_heights[0] = APP_READER_HEADER_HEIGHT_DEFAULT;
        s_reader_chrome_heights[1] = APP_READER_FOOTER_HEIGHT_DEFAULT;
        s_reader_chrome_visible[0] = s_reader_chrome_visible[1] = true;
        s_reader_progress_bar = true;
    }
    return err == ESP_OK;
}

bool app_settings_reader_hold_refresh(void) { return s_reader_hold_refresh; }
bool app_settings_reader_vertical_turn(void) { return s_reader_vertical_turn; }
app_reader_tap_mode_t app_settings_reader_tap_mode(void) { return s_reader_tap_mode; }
app_reader_key_action_t app_settings_reader_tap_action(unsigned cell) {
    if (cell >= APP_READER_TAP_CELLS) return APP_READER_KEY_NONE;
    return (app_reader_key_action_t)s_reader_tap_actions[cell];
}
bool app_settings_set_reader_tap_config(app_reader_tap_mode_t mode, const uint8_t actions[APP_READER_TAP_CELLS]) {
    if (!reader_tap_valid((unsigned)mode, actions)) return false;
    char encoded[11];
    reader_tap_encode(encoded, mode, actions);
    nvs_handle_t h;
    esp_err_t err = settings_write_open(&h);
    if (err != ESP_OK) return false;
    err = nvs_set_str(h, NVS_KEY_TAP_CONFIG, encoded);
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    if (err != ESP_OK) return false;
    s_reader_tap_mode = mode;
    s_reader_vertical_turn = mode == APP_READER_TAP_VERTICAL;
    memmove(s_reader_tap_actions, actions, sizeof(s_reader_tap_actions));
    return true;
}
void app_settings_set_reader_vertical_turn(bool on) {
    (void)app_settings_set_reader_tap_config(on ? APP_READER_TAP_VERTICAL : APP_READER_TAP_HORIZONTAL, s_reader_tap_actions);
}
void app_settings_set_reader_hold_refresh(bool on) {
    if (s_reader_hold_refresh == on) return;
    s_reader_hold_refresh = on;
    nvs_put_u8(NVS_KEY_HOLD_REFRESH, on ? 1 : 0);
}
void app_settings_set_ble_turner(bool on) {
    if (s_ble_turner == on) return;
    s_ble_turner = on;
    nvs_put_u8(NVS_KEY_BLE_TURNER, on ? 1 : 0);
}
bool app_settings_frontlight_on(void) { return s_frontlight_on; }
void app_settings_set_frontlight_on(bool on) {
    if (s_frontlight_on == on) return;
    s_frontlight_on = on;
    nvs_put_u8(NVS_KEY_FRONTLIGHT_ON, on ? 1 : 0);
}
uint8_t app_settings_frontlight_brightness(void) { return s_frontlight_brightness; }
void app_settings_set_frontlight_brightness(uint8_t percent) {
    if (percent < 1) percent = 1;
    else if (percent > 100) percent = 100;
    if (s_frontlight_brightness == percent) return;
    s_frontlight_brightness = percent;
    nvs_put_u8(NVS_KEY_FRONTLIGHT_BRI, percent);
}
uint8_t app_settings_frontlight_cct(void) { return s_frontlight_cct; }
void app_settings_set_frontlight_cct(uint8_t percent) {
    if (percent > 100) percent = 100;
    if (s_frontlight_cct == percent) return;
    s_frontlight_cct = percent;
    nvs_put_u8(NVS_KEY_FRONTLIGHT_CCT, percent);
}
uint8_t app_settings_shelf_sort_mode(void) { return s_shelf_sort_mode; }
void app_settings_set_shelf_sort_mode(uint8_t mode) {
    if (mode >= APP_SHELF_SORT_COUNT) mode = APP_SHELF_SORT_NAME;
    if (s_shelf_sort_mode == mode) return;
    s_shelf_sort_mode = mode;
    nvs_put_u8(NVS_KEY_SHELF_RECENT, mode);
}
bool app_settings_shelf_recent_sort(void) { return s_shelf_sort_mode == APP_SHELF_SORT_RECENT; }
void app_settings_set_shelf_recent_sort(bool on) {
    app_settings_set_shelf_sort_mode(on ? APP_SHELF_SORT_RECENT : APP_SHELF_SORT_NAME);
}
static bool shelf_category_key(const char *library, char key[12]) {
    if (!library || !library[0] || strnlen(library, 40) >= 40) return false;
    uint32_t hash = UINT32_C(2166136261);
    for (const unsigned char *p = (const unsigned char *)library; *p; ++p)
        hash = (hash ^ *p) * UINT32_C(16777619);
    snprintf(key, 12, "fd_%08lx", (unsigned long)hash);
    return true;
}
static bool shelf_category_read(const char *library, const char *key, uint32_t *category) {
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) return false;
    uint8_t record[44]; size_t size = sizeof(record);
    esp_err_t err = nvs_get_blob(h, key, record, &size);
    nvs_close(h);
    // 校验完整身份，哈希碰撞不能恢复另一张卡的分类。/ Verify the full identity so hash collisions cannot select another card's category.
    if (err != ESP_OK || size != sizeof(record) || !memchr(record + 4, 0, 40) ||
        strcmp((const char *)record + 4, library)) return false;
    *category = (uint32_t)record[0] | (uint32_t)record[1] << 8 | (uint32_t)record[2] << 16 | (uint32_t)record[3] << 24;
    return true;
}
uint32_t app_settings_shelf_category(const char *library) {
    char key[12]; uint32_t category = UINT32_MAX;
    if (shelf_category_key(library, key)) (void)shelf_category_read(library, key, &category);
    return category;
}
static esp_err_t restore_category(const char *library, uint32_t category, restore_nvs_t *image) {
    char key[12];
    if (!shelf_category_key(library, key)) return ESP_ERR_INVALID_ARG;
    uint32_t saved;
    if (shelf_category_read(library, key, &saved) && saved == category) return ESP_OK;
    if (category == UINT32_MAX) {
        // 缺键已经表示“全部”；不要为默认分类分配 blob。/ A missing selection already means All; do not allocate a default blob.
        nvs_handle_t existing;
        esp_err_t found = nvs_open(NVS_NS, NVS_READONLY, &existing);
        if (found == ESP_OK) {
            size_t bytes = 0;
            found = nvs_get_blob(existing, key, NULL, &bytes);
            nvs_close(existing);
        }
        if (found == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    }
    uint8_t record[44] = {0};
    for (unsigned i = 0; i < 4; ++i) record[i] = (uint8_t)(category >> (8 * i));
    memcpy(record + 4, library, strlen(library) + 1);
    if (image) return restore_nvs_write(image, NVS_NS, key, NVS_TYPE_BLOB, record, sizeof(record));
    nvs_handle_t h;
    esp_err_t err = settings_write_open(&h);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(h, key, record, sizeof(record));
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    return err;
}
bool app_settings_set_shelf_category(const char *library, uint32_t category) {
    return restore_category(library, category, NULL) == ESP_OK;
}
uint8_t app_settings_book_tracking(void) { return s_book_tracking; }
void app_settings_set_book_tracking(uint8_t index) {
    if (index >= APP_BOOK_TRACK_COUNT || index == s_book_tracking) return;
    s_book_tracking = index;
    nvs_put_u8(NVS_KEY_BOOK_TRACK, 192+index);
}
uint8_t app_settings_book_indent(void) { return s_book_indent; }
void app_settings_set_book_indent(uint8_t em) {
    if (em > 3 || em == s_book_indent) return;
    s_book_indent = em;
    nvs_put_u8(NVS_KEY_BOOK_INDENT, em);
}
int8_t app_settings_book_indent_adjust(void) { return s_book_indent_adjust <= 120 ? (int8_t)((int)s_book_indent_adjust - 20) : (int8_t)(100 - (int)s_book_indent_adjust); }
void app_settings_set_book_indent_adjust(int8_t px) {
    if (px < -100 || px > 100 || px == app_settings_book_indent_adjust()) return;
    // 0..40保留旧配置语义，扩展负值使用121..200。/ Preserve legacy 0..40 encoding; extended negatives use 121..200.
    s_book_indent_adjust = (uint8_t)(px >= -20 ? px + 20 : 100 - px);
    nvs_put_u8(NVS_KEY_BOOK_INDENT_ADJUST, s_book_indent_adjust);
}
book_guide_t app_settings_guide_levels(void) { return s_guide; }
bool app_settings_set_guide_level(book_guide_field_t field, unsigned level) {
    if ((unsigned)field >= BOOK_GUIDE_FIELDS || level >= BOOK_GUIDE_LEVELS) return false;
    if (s_guide.level[field] == level) return true;
    nvs_handle_t h;
    if (settings_write_open(&h) != ESP_OK) return false;
    esp_err_t err = nvs_set_u8(h, s_guide_keys[field], (uint8_t)level);
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    if (err == ESP_OK) s_guide.level[field] = (uint8_t)level;
    return err == ESP_OK;
}
uint8_t app_settings_book_reading_line(void) { return s_book_reading_line; }
void app_settings_set_book_reading_line(uint8_t style) {
    if (style > 3 || style == s_book_reading_line) return;
    s_book_reading_line = style;
    nvs_put_u8(NVS_KEY_BOOK_RULE, style);
}
bool app_settings_book_reading_line_follow_text(void) { return s_book_reading_line_follow_text; }
void app_settings_set_book_reading_line_follow_text(bool enabled) {
    if (enabled == s_book_reading_line_follow_text) return;
    s_book_reading_line_follow_text = enabled;
    nvs_put_u8(NVS_KEY_BOOK_RULE_TEXT, enabled ? 1 : 0);
}
int8_t app_settings_book_reading_line_offset(void) { return (int8_t)((int)s_book_rule_offset - 4) * 2; }
void app_settings_set_book_reading_line_offset(int8_t offset_px) {
    if (offset_px < -8 || offset_px > 8 || offset_px % 2) return;
    uint8_t index = (uint8_t)(offset_px / 2 + 4);
    if (index == s_book_rule_offset) return;
    s_book_rule_offset = index;
    nvs_put_u8(NVS_KEY_BOOK_RULE_OFFSET, index);
}
uint8_t app_settings_book_line_spacing(void) { return s_book_line; }
void app_settings_set_book_line_spacing(uint8_t percent) {
    if (percent < BOOK_READER_LINE_MIN || percent > BOOK_READER_LINE_MAX) return;
    if (s_book_line == percent) return;
    s_book_line = percent;
    nvs_put_u8(NVS_KEY_BOOK_LINE, percent);
}
uint8_t app_settings_book_margin_left(void) { return s_book_margin_l; }
void app_settings_set_book_margin_left(uint8_t px) {
    if (px > 96 || s_book_margin_l == px) return;
    s_book_margin_l = px;
    nvs_put_u8(NVS_KEY_BOOK_MARGIN_L, px);
    // 降级回写：旧固件只认单一 bk_margin 且上限 48，按旧上限夹取。
    // Downgrade write: older firmware reads only the single bk_margin, whose ceiling is 48.
    nvs_put_u8(NVS_KEY_BOOK_MARGIN, px > 48 ? 48 : px);
}
uint8_t app_settings_book_margin_right(void) { return s_book_margin_r; }
void app_settings_set_book_margin_right(uint8_t px) {
    if (px > 96 || s_book_margin_r == px) return;
    s_book_margin_r = px;
    nvs_put_u8(NVS_KEY_BOOK_MARGIN_R, px);
}
uint8_t app_settings_book_margin_top(void) { return s_book_margin_t; }
void app_settings_set_book_margin_top(uint8_t px) {
    if (px > 138 || s_book_margin_t == px) return;
    s_book_margin_t = px;
    nvs_put_u8(NVS_KEY_BOOK_MARGIN_T, px);
}
uint8_t app_settings_book_margin_bottom(void) { return s_book_margin_b; }
void app_settings_set_book_margin_bottom(uint8_t px) {
    if (px > 138 || s_book_margin_b == px) return;
    s_book_margin_b = px;
    nvs_put_u8(NVS_KEY_BOOK_MARGIN_B, px);
}
// 非线性段距保留旧档位，并将25%置于几何中点。/ Nonlinear gaps retain legacy stops with 25% at the geometric midpoint.
uint8_t app_settings_book_paragraph_value(uint8_t level) {
    static const uint8_t values[APP_BOOK_PARAGRAPH_COUNT]={0,5,10,15,20,25,30,40,50,75,100};
    return values[level<APP_BOOK_PARAGRAPH_COUNT?level:APP_BOOK_PARAGRAPH_COUNT-1];
}
uint8_t app_settings_book_paragraph_level(uint8_t percent) {
    uint8_t best=0;
    unsigned distance=255;
    for(uint8_t i=0;i<APP_BOOK_PARAGRAPH_COUNT;++i) {
        int delta=(int)app_settings_book_paragraph_value(i)-(int)percent;
        unsigned d=(unsigned)(delta<0?-delta:delta);
        if(d<distance){distance=d;best=i;}
    }
    return best;
}
static bool save_book_toggle(const char *key, bool *state, bool enabled) {
    if (enabled == *state) return true;
    nvs_handle_t h;
    if (settings_write_open(&h) != ESP_OK) return false;
    esp_err_t err = nvs_set_u8(h, key, enabled ? 1 : 0);
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    if (err == ESP_OK) *state = enabled;
    return err == ESP_OK;
}
bool app_settings_book_styles(void) { return s_book_styles; }
bool app_settings_set_book_styles(bool enabled) {
    return save_book_toggle(NVS_KEY_BOOK_STYLES, &s_book_styles, enabled);
}
bool app_settings_book_text_ink(void) { return s_book_text_ink; }
bool app_settings_set_book_text_ink(bool enabled) {
    return save_book_toggle(NVS_KEY_BOOK_TEXT_INK, &s_book_text_ink, enabled);
}

uint8_t app_settings_book_paragraph_spacing(void) { return s_book_para; }
void app_settings_set_book_paragraph_spacing(uint8_t percent) {
    if (app_settings_book_paragraph_value(app_settings_book_paragraph_level(percent)) != percent) return;
    if (s_book_para == percent) return;
    s_book_para = percent;
    nvs_put_u8(NVS_KEY_BOOK_PARA, percent);
}

/* ---- 排版预设试排与提交 / Reader preset preview and commit ---- */

#define PRESET_DIRECT_FIELDS(X) \
    X(NVS_KEY_BOOK_PX, s_book_px, book_px, 48) \
    X(NVS_KEY_BOOK_AA, s_book_antialias, antialias, APP_BOOK_AA_STANDARD) \
    X(NVS_KEY_BOOK_FONTS, s_book_fonts, book_fonts, 1) \
    X(NVS_KEY_BOOK_MARGIN_L, s_book_margin_l, margin_left, 24) \
    X(NVS_KEY_BOOK_MARGIN_R, s_book_margin_r, margin_right, 24) \
    X(NVS_KEY_BOOK_MARGIN_T, s_book_margin_t, margin_top, 0) \
    X(NVS_KEY_BOOK_MARGIN_B, s_book_margin_b, margin_bottom, 0) \
    X(NVS_KEY_BOOK_LINE, s_book_line, line_spacing, BOOK_READER_LINE_DEFAULT) \
    X(NVS_KEY_BOOK_PARA, s_book_para, paragraph_spacing, 50) \
    X(NVS_KEY_BOOK_INDENT, s_book_indent, indent, 2) \
    X(NVS_KEY_BOOK_VERTICAL, s_book_vertical, vertical_text, 0) \
    X(NVS_KEY_BOOK_TEXT_INK, s_book_text_ink, text_ink, 1) \
    X(NVS_KEY_BOOK_STYLES, s_book_styles, book_styles, 1) \
    X(NVS_KEY_BOOK_TITLE_STYLE, s_book_title_style, title_style, APP_BOOK_TITLE_STYLE_DEFAULT) \
    X(NVS_KEY_BOOK_TITLE_SIZE, s_book_title_size, title_size, APP_BOOK_TITLE_SIZE_DEFAULT) \
    X(NVS_KEY_BOOK_RULE, s_book_reading_line, reading_line, 0) \
    X(NVS_KEY_BOOK_RULE_TEXT, s_book_reading_line_follow_text, reading_line_follow, 0) \
    X(NVS_KEY_HIDE_IMAGES, s_reader_hide_images, hide_images, 0) \
    X(NVS_KEY_STATUS, s_reader_statusbar, statusbar, 1) \
    X(NVS_KEY_CHROME_HEADER_H, s_reader_chrome_heights[0], chrome_height[0], APP_READER_HEADER_HEIGHT_DEFAULT) \
    X(NVS_KEY_CHROME_FOOTER_H, s_reader_chrome_heights[1], chrome_height[1], APP_READER_FOOTER_HEIGHT_DEFAULT) \
    X(NVS_KEY_READER_PROGRESS, s_reader_progress_bar, progress_bar, 1)

static uint8_t preset_weight_legacy(int8_t value) { return value / APP_BOOK_WEIGHT_SUBSTEPS + 2; }
static uint8_t preset_indent_encoded(int8_t value) { return value >= -20 ? value + 20 : 100 - value; }
static uint8_t preset_line_offset_encoded(int8_t value) { return value / 2 + 4; }

void reader_preset_preview_settings(const reader_preset_t *preset) {
#define PRESET_RAM(key, state, field, absent) state = preset->field;
    PRESET_DIRECT_FIELDS(PRESET_RAM)
#undef PRESET_RAM
    strlcpy(s_font, preset->font_path, sizeof(s_font));
    strlcpy(s_book_background, preset->background_path, sizeof(s_book_background));
    s_book_weight_fine = preset->weight_fine;
    s_book_weight = preset_weight_legacy(preset->weight_fine);
    s_book_tracking = preset->tracking;
    s_book_indent_adjust = preset_indent_encoded(preset->indent_adjust);
    s_guide = preset->guide;
    s_book_rule_offset = preset_line_offset_encoded(preset->reading_line_offset);
    s_reader_chrome_visible[0] = preset->chrome_visible[0] != 0;
    s_reader_chrome_visible[1] = preset->chrome_visible[1] != 0;
    memcpy(s_reader_chrome, preset->chrome_items, sizeof(s_reader_chrome));
}

static esp_err_t preset_erase_key(nvs_handle_t h, const char *key) {
    esp_err_t err = nvs_erase_key(h, key);
    return err == ESP_ERR_NVS_NOT_FOUND ? ESP_OK : err;
}

// 可见性缺键时仍要尊重升级前的全屏和两栏开关。/ Absent visibility retains the legacy fullscreen and two bar flags.
static esp_err_t preset_boot_chrome_visibility(nvs_handle_t h, uint8_t *out) {
    uint8_t full = 1, header = 1, footer = 1;
    esp_err_t err = nvs_get_u8(h, NVS_KEY_OPEN_FULL, &full);
    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) return err;
    if (full) {
        *out = 0;
        return ESP_OK;
    }
    err = nvs_get_u8(h, NVS_KEY_CHROME_HEADER_VISIBLE, &header);
    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) return err;
    err = nvs_get_u8(h, NVS_KEY_CHROME_FOOTER_VISIBLE, &footer);
    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) return err;
    *out = (header != 0) | ((footer != 0) << 1);
    return ESP_OK;
}

reader_preset_commit_result_t reader_preset_commit_settings(const reader_preset_t *preset, bool night) {
    const uint8_t legacy_weight = preset_weight_legacy(preset->weight_fine);
    // 非默认左右边距分别保存，不能省略为一个旧键：单侧写入后另一侧会回到默认 24。
    // Store non-default sides separately; a later single-side edit would otherwise reset the other side to 24.
    struct { const char *key; uint8_t after, boot_default, stored; bool exists; } values[] = {
#define PRESET_NVS(k, state, field, absent) { .key = (k), .after = preset->field, .boot_default = (absent) },
        PRESET_DIRECT_FIELDS(PRESET_NVS)
#undef PRESET_NVS
        { .key = NVS_KEY_BOOK_MARGIN, .after = preset->margin_left > 48 ? 48 : preset->margin_left, .boot_default = 24 },
        { .key = NVS_KEY_IMMERSIVE, .after = !preset->statusbar, .boot_default = 0 },
        { .key = NVS_KEY_BOOK_WEIGHT, .after = legacy_weight, .boot_default = 2 },
        { .key = NVS_KEY_BOOK_WEIGHT_FINE, .after = preset->weight_fine + APP_BOOK_WEIGHT_FINE_MAX,
          .boot_default = (legacy_weight - 2) * APP_BOOK_WEIGHT_SUBSTEPS + APP_BOOK_WEIGHT_FINE_MAX },
        { .key = NVS_KEY_BOOK_TRACK, .after = 192 + preset->tracking, .boot_default = 192 - APP_BOOK_TRACK_MIN },
        { .key = NVS_KEY_BOOK_INDENT_ADJUST, .after = preset_indent_encoded(preset->indent_adjust), .boot_default = 20 },
#define PRESET_GUIDE(i) { .key = s_guide_keys[i], .after = preset->guide.level[i], .boot_default = s_guide_defaults.level[i] }
        PRESET_GUIDE(BOOK_GUIDE_INK), PRESET_GUIDE(BOOK_GUIDE_DASH_LENGTH), PRESET_GUIDE(BOOK_GUIDE_DASH_DENSITY),
        PRESET_GUIDE(BOOK_GUIDE_DOT_SIZE), PRESET_GUIDE(BOOK_GUIDE_DOT_DENSITY),
#undef PRESET_GUIDE
        { .key = NVS_KEY_BOOK_RULE_OFFSET, .after = preset_line_offset_encoded(preset->reading_line_offset), .boot_default = 4 },
        { .key = NVS_KEY_CHROME_VISIBLE, .after = preset->chrome_visible[0] | (preset->chrome_visible[1] << 1) },
        { .key = s_reader_chrome_names[0], .after = preset->chrome_items[0][0], .boot_default = s_reader_chrome_defaults[0] },
        { .key = s_reader_chrome_names[1], .after = preset->chrome_items[0][1], .boot_default = s_reader_chrome_defaults[1] },
        { .key = s_reader_chrome_names[2], .after = preset->chrome_items[0][2], .boot_default = s_reader_chrome_defaults[2] },
        { .key = s_reader_chrome_names[3], .after = preset->chrome_items[1][0], .boot_default = s_reader_chrome_defaults[3] },
        { .key = s_reader_chrome_names[4], .after = preset->chrome_items[1][1], .boot_default = s_reader_chrome_defaults[4] },
        { .key = s_reader_chrome_names[5], .after = preset->chrome_items[1][2], .boot_default = s_reader_chrome_defaults[5] },
    };
    char old_font[sizeof(s_font)], old_background[sizeof(s_book_background)];
    struct { const char *key, *after; char *stored; size_t capacity; bool exists; } strings[] = {
        {NVS_KEY_FONT, preset->font_path, old_font, sizeof(old_font), false},
        {NVS_KEY_BOOK_BACKGROUND, preset->background_path, old_background, sizeof(old_background), false},
    };

    nvs_handle_t h;
    if (settings_write_open(&h) != ESP_OK) return READER_PRESET_COMMIT_FAILED;
    reader_preset_commit_result_t result = READER_PRESET_COMMIT_FAILED;
    // 不用 RAM 判断是否需要写；缺键仅在完成兼容键更新后仍与开机生效值等价时省略。
    // Compare with NVS, not RAM. Only omit missing keys whose boot value still matches after updating compatibility keys.
    size_t nv = 0, ns = 0;
    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
        if (night && (!strcmp(values[i].key, NVS_KEY_GUIDE_INK) || !strcmp(values[i].key, NVS_KEY_BOOK_AA) ||
                      !strcmp(values[i].key, NVS_KEY_HIDE_IMAGES))) continue;
        esp_err_t err = nvs_get_u8(h, values[i].key, &values[i].stored);
        if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) goto done;
        values[i].exists = err == ESP_OK;
        if (!values[i].exists && !strcmp(values[i].key, NVS_KEY_CHROME_VISIBLE) &&
            preset_boot_chrome_visibility(h, &values[i].boot_default) != ESP_OK) goto done;
        const uint8_t persisted = values[i].exists ? values[i].stored : values[i].boot_default;
        if (persisted != values[i].after) values[nv++] = values[i];
    }
    for (size_t i = 0; i < sizeof(strings) / sizeof(strings[0]); ++i) {
        if (night && !strcmp(strings[i].key, NVS_KEY_BOOK_BACKGROUND)) continue;
        size_t len = strings[i].capacity;
        esp_err_t err = nvs_get_str(h, strings[i].key, strings[i].stored, &len);
        if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) goto done;
        strings[i].exists = err == ESP_OK;
        if (strcmp(strings[i].exists ? strings[i].stored : "", strings[i].after)) strings[ns++] = strings[i];
    }
    if (!nv && !ns) {
        result = READER_PRESET_COMMIT_OK;
        goto done;
    }
    size_t vi = 0, si = 0;
    esp_err_t err = ESP_OK;
    for (; vi < nv && err == ESP_OK; ++vi) err = nvs_set_u8(h, values[vi].key, values[vi].after);
    for (; si < ns && err == ESP_OK; ++si) err = write_text(h, NULL, strings[si].key, strings[si].after);
    if (err == ESP_OK) err = nvs_commit(h);
    if (err == ESP_OK) {
        result = READER_PRESET_COMMIT_OK;
    } else {
        // NVS 多键更新不是原子操作；失败时逐键补偿，并单独报告补偿失败。
        // NVS multi-key updates are not atomic; compensate per key and report failed compensation separately.
        while (si) {
            --si;
            if ((strings[si].exists ? nvs_set_str(h, strings[si].key, strings[si].stored)
                                    : preset_erase_key(h, strings[si].key)) != ESP_OK)
                result = READER_PRESET_COMMIT_UNCERTAIN;
        }
        while (vi) {
            --vi;
            if ((values[vi].exists ? nvs_set_u8(h, values[vi].key, values[vi].stored)
                                   : preset_erase_key(h, values[vi].key)) != ESP_OK)
                result = READER_PRESET_COMMIT_UNCERTAIN;
        }
        if (nvs_commit(h) != ESP_OK) result = READER_PRESET_COMMIT_UNCERTAIN;
    }
done:
    settings_write_close(h);
    return result;
}
#undef PRESET_DIRECT_FIELDS

/* ---- 书架偏好 / Shelf preferences ---- */

uint8_t app_settings_shelf_style(void) { return s_shelf_style; }
void app_settings_set_shelf_style(uint8_t style) {
    if (style < 1 || style > APP_SHELF_STYLE_CLEAN) return;
    // 深色书轨已删除，旧样式1迁移到占据该位置的「无架九宫格」。
    // Retired dark-rail style 1 migrates to the clean grid that replaced it.
    if (style == 3 || style == 4) style = 2;
    if (style == 1) style = APP_SHELF_STYLE_CLEAN;
    if (s_shelf_style == style) return;
    s_shelf_style = style;
    nvs_put_u8(NVS_KEY_SHELF_STYLE, style);
}
static uint8_t shelf_grid_style_bit(uint8_t style) {
    return style == APP_SHELF_STYLE_CLEAN ? 1 : style == 2 ? 2 : 0;
}
bool app_settings_shelf_show_titles(uint8_t style) {
    return (s_shelf_titles & shelf_grid_style_bit(style)) != 0;
}
bool app_settings_set_shelf_show_titles(uint8_t style, bool show) {
    const uint8_t bit = shelf_grid_style_bit(style);
    if (!bit) return false;
    const uint8_t value = show ? s_shelf_titles | bit : s_shelf_titles & ~bit;
    if (value == s_shelf_titles) return true;
    nvs_handle_t h;
    if (settings_write_open(&h) != ESP_OK) return false;
    esp_err_t err = nvs_set_u8(h, NVS_KEY_SHELF_TITLES, value);
    if (err == ESP_OK) err = nvs_commit(h);
    settings_write_close(h);
    if (err == ESP_OK) s_shelf_titles = value;
    return err == ESP_OK;
}
bool app_settings_shelf_show_cover_progress(uint8_t style) {
    return (s_shelf_progress & shelf_grid_style_bit(style)) != 0;
}
bool app_settings_set_shelf_show_cover_progress(uint8_t style, bool show) {
    const uint8_t bit = shelf_grid_style_bit(style);
    if (!bit) return false;
    const uint8_t value = show ? s_shelf_progress | bit : s_shelf_progress & ~bit;
    if (value != s_shelf_progress && preference_save_u8(NVS_KEY_SHELF_PROGRESS, value) != ESP_OK) return false;
    s_shelf_progress = value;
    return true;
}
const char* app_settings_books_dir(void) { return s_books_dir; }
const char* app_settings_fonts_dir(void) { return s_fonts_dir; }
#ifndef APP_SETTINGS_BACKUP_ROOT
#define APP_SETTINGS_BACKUP_ROOT "/sdcard"
#endif
#define BACKUP_FILE APP_SETTINGS_BACKUP_ROOT "/Pico-settings.backup"
#define BACKUP_TEMP APP_SETTINGS_BACKUP_ROOT "/Pico-settings.backup.tmp"
#define BACKUP_PREVIOUS APP_SETTINGS_BACKUP_ROOT "/Pico-settings.backup.previous"

// All fields are bytes, so the v1 disk layout is independent of structure padding.
// 所有字段均为字节，v1 磁盘格式不依赖编译器的结构体填充。
typedef struct {
    char magic[8];
    uint8_t flags[17];
    char font[FONT_PATH_MAX];
    char system_font[FONT_PATH_MAX];
    char wallpaper[288];
    char books_dir[MEDIA_DIR_MAX];
    char fonts_dir[MEDIA_DIR_MAX];
    uint8_t checksum[4];
} settings_backup_v1_t;

typedef struct {
    char device_name[64];
    char avatar[288];
    char status_signature[96];
    uint8_t home_full_refresh;
    uint8_t checksum[4];
} settings_backup_profile_t;

typedef struct {
    wifi_transfer_wifi_backup_t credentials;
    uint8_t checksum[4];
} settings_backup_wifi_t;

// v42 appends the runtime-selectable cellular and business-route settings.
// v42 追加 4G 开关及业务路由设置，旧备份不读取此尾块。
typedef struct {
    uint8_t cellular_enabled;
    uint8_t route;
    uint8_t priority;
    uint8_t checksum[4];
} settings_backup_network_t;

// v45 固定 9 项快捷栏排列；v56 在文件尾追加完整 10 项排列，保持 v45–v55 历史备份兼容。
// V45 retains the fixed 9-item quick-bar layout; v56 appends the full 10-item layout so v45-v55 backups stay readable.
typedef struct { uint8_t count; uint8_t order[APP_QUICK_V45_ITEMS]; uint8_t checksum[4]; } settings_backup_quick_v45_t;
static uint32_t backup_quick_v45_checksum(const settings_backup_quick_v45_t *quick) {
    const uint8_t *bytes = (const uint8_t *)quick;
    uint32_t hash = 2166136261u;
    for (unsigned i = 0; i < 1u + APP_QUICK_V45_ITEMS; ++i) hash = (hash ^ bytes[i]) * 16777619u;
    return hash;
}
static bool backup_quick_v45_valid(const settings_backup_quick_v45_t *quick, app_quick_layout_t *out) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)quick->checksum[i] << (8 * i);
    if (stored != backup_quick_v45_checksum(quick)) return false;
    app_quick_layout_t candidate = {.count = quick->count};
    memcpy(candidate.order, quick->order, APP_QUICK_V45_ITEMS);
    candidate.order[APP_QUICK_V45_ITEMS] = APP_QUICK_SCREENSHOT;
    if (!app_quick_layout_valid(&candidate)) return false;
    if (out) *out = candidate;
    return true;
}
static void backup_quick_project_v45(const app_quick_layout_t *layout, settings_backup_quick_v45_t *out) {
    memset(out, 0, sizeof(*out));
    unsigned dst = 0, visible = 0;
    for (unsigned i = 0; i < APP_QUICK_ITEM_COUNT && dst < APP_QUICK_V45_ITEMS; ++i) {
        if (layout->order[i] < APP_QUICK_V45_ITEMS) {
            out->order[dst++] = layout->order[i];
            if (i < layout->count) ++visible;
        }
    }
    out->count = (uint8_t)visible;
    uint32_t hash = backup_quick_v45_checksum(out);
    for (unsigned i = 0; i < 4; ++i) out->checksum[i] = (uint8_t)(hash >> (8 * i));
}
typedef struct { app_quick_layout_t layout; uint8_t checksum[4]; } settings_backup_quick_t;
static uint32_t backup_quick_checksum(const settings_backup_quick_t *quick) {
    const uint8_t *bytes = (const uint8_t *)&quick->layout;
    uint32_t hash = 2166136261u;
    for (unsigned i = 0; i < sizeof(quick->layout); ++i) hash = (hash ^ bytes[i]) * 16777619u;
    return hash;
}
static bool backup_quick_valid(const settings_backup_quick_t *quick) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)quick->checksum[i] << (8 * i);
    return app_quick_layout_valid(&quick->layout) && stored == backup_quick_checksum(quick);
}

// PICOSETA为第10版八字节标识；映射块独立校验，不改旧网络/阅读数据块。
// PICOSETA is the eight-byte v10 identifier; independently check mappings without changing old network/history blocks.
typedef struct { uint8_t actions[3], checksum[4]; } settings_backup_keys_t;
static uint32_t backup_keys_checksum(const settings_backup_keys_t *keys) {
    uint32_t hash = 2166136261u;
    for (unsigned i = 0; i < 3; ++i) hash = (hash ^ keys->actions[i]) * 16777619u;
    return hash;
}
static bool backup_keys_valid(const settings_backup_keys_t *keys) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)keys->checksum[i] << (8 * i);
    for (unsigned i = 0; i < 3; ++i) if (!reader_key_stored_valid(keys->actions[i])) return false;
    return stored == backup_keys_checksum(keys);
}

typedef struct { uint8_t action, checksum[4]; } settings_backup_hold_t;
static uint32_t backup_hold_checksum(const settings_backup_hold_t *hold) {
    return (2166136261u ^ hold->action) * 16777619u;
}
static bool backup_hold_valid(const settings_backup_hold_t *hold) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)hold->checksum[i] << (8 * i);
    return reader_key_stored_valid(hold->action) && stored == backup_hold_checksum(hold);
}
// v12 追加独立校验的微调块，保留旧字段偏移与旧备份读取。/ V12 appends a sealed adjustment block, preserving legacy fields and readers.
typedef struct { uint8_t encoded, checksum[4]; } settings_backup_indent_adjust_t;
static uint32_t backup_indent_adjust_checksum(const settings_backup_indent_adjust_t *adjust) {
    return (2166136261u ^ adjust->encoded) * 16777619u;
}
static bool backup_indent_adjust_valid(const settings_backup_indent_adjust_t *adjust) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)adjust->checksum[i] << (8 * i);
    return adjust->encoded <= 200 && stored == backup_indent_adjust_checksum(adjust);
}
// v13 adds a checked reading-weight block; older backups restore native strokes.
typedef struct { uint8_t encoded, checksum[4]; } settings_backup_weight_t;
static uint32_t backup_weight_checksum(const settings_backup_weight_t *weight) {
    return (2166136261u ^ weight->encoded) * 16777619u;
}
static bool backup_weight_valid(const settings_backup_weight_t *weight) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)weight->checksum[i] << (8 * i);
    return (weight->encoded <= 4 || (weight->encoded>=128&&weight->encoded<=192)) && stored == backup_weight_checksum(weight);
}
// v18 adds the reader's remembered full-screen preference; older backups restore the default.
typedef struct { uint8_t open_full, checksum[4]; } settings_backup_open_full_t;
static uint32_t backup_open_full_checksum(const settings_backup_open_full_t *open_full) {
    return (2166136261u ^ open_full->open_full) * 16777619u;
}
static bool backup_open_full_valid(const settings_backup_open_full_t *open_full) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)open_full->checksum[i] << (8 * i);
    return open_full->open_full <= 1 && stored == backup_open_full_checksum(open_full);
}
// v19 追加章节题头样式；旧备份回落默认「静页余白」。
// V19 appends the chapter heading style; older backups fall back to the plain default.
typedef struct { uint8_t style, checksum[4]; } settings_backup_title_style_t;
static uint32_t backup_title_style_checksum(const settings_backup_title_style_t *style) {
    return (2166136261u ^ style->style) * 16777619u;
}
static bool backup_title_style_valid(const settings_backup_title_style_t *style) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)style->checksum[i] << (8 * i);
    return style->style < APP_BOOK_TITLE_STYLE_COUNT && stored == backup_title_style_checksum(style);
}
// v20 追加章节题头字号；旧备份回落基准档 48px。
// V20 appends the chapter heading size; older backups fall back to the 48 px reference level.
typedef struct { uint8_t px, checksum[4]; } settings_backup_title_size_t;
static uint32_t backup_title_size_checksum(const settings_backup_title_size_t *size) {
    return (2166136261u ^ size->px) * 16777619u;
}
static bool backup_title_size_valid(const settings_backup_title_size_t *size) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)size->checksum[i] << (8 * i);
    // 只认正好落在档位上的字号：备份里的数就是画面上的档位，不猜中间值。
    // Only an exact level is accepted: the number in the backup is the level on screen, never a guess.
    return size->px >= APP_BOOK_TITLE_SIZE_MIN && size->px <= APP_BOOK_TITLE_SIZE_MAX &&
           !((size->px - APP_BOOK_TITLE_SIZE_MIN) % APP_BOOK_TITLE_SIZE_STEP) &&
           stored == backup_title_size_checksum(size);
}
// v21 追加中键双击动作；旧备份回落「不操作」。
// V21 appends the middle double-press action; older backups fall back to no action.
typedef struct { uint8_t action, checksum[4]; } settings_backup_double_t;
static uint32_t backup_double_checksum(const settings_backup_double_t *dbl) {
    return (2166136261u ^ dbl->action) * 16777619u;
}
static bool backup_double_valid(const settings_backup_double_t *dbl) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)dbl->checksum[i] << (8 * i);
    return reader_key_stored_valid(dbl->action) && stored == backup_double_checksum(dbl);
}
// v25 追加音量键翻页；旧备份回落关闭。
// V25 appends the volume-key turn switch; older backups fall back to off.
typedef struct { uint8_t on, checksum[4]; } settings_backup_volume_t;
static uint32_t backup_volume_checksum(const settings_backup_volume_t *volume) {
    return (2166136261u ^ volume->on) * 16777619u;
}
static bool backup_volume_valid(const settings_backup_volume_t *volume) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)volume->checksum[i] << (8 * i);
    return volume->on <= 1 && stored == backup_volume_checksum(volume);
}
// v30 追加晃动翻页开关；旧备份回落默认关闭。
// V30 appends the shake-turn switch; older backups fall back to the off default.
typedef struct { uint8_t on, checksum[4]; } settings_backup_shake_t;
static uint32_t backup_shake_checksum(const settings_backup_shake_t *shake) {
    return (2166136261u ^ shake->on) * 16777619u;
}
static bool backup_shake_valid(const settings_backup_shake_t *shake) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)shake->checksum[i] << (8 * i);
    return shake->on <= 1 && stored == backup_shake_checksum(shake);
}
// v31 追加页眉页脚六槽内容；旧备份回落默认布局。
// V31 appends the six header/footer chrome slots; older backups fall back to the default layout.
typedef struct { uint8_t items[6], checksum[4]; } settings_backup_chrome_t;
// v32 追加两条信息栏高度，单独校验并兼容旧备份默认值。
// V32 appends independently checked bar heights, retaining defaults for legacy backups.
typedef struct { uint8_t header, footer, checksum[4]; } settings_backup_chrome_heights_t;
static uint32_t backup_chrome_heights_checksum(const settings_backup_chrome_heights_t *height) {
    return ((2166136261u ^ height->header) * 16777619u ^ height->footer) * 16777619u;
}
static bool backup_chrome_heights_valid(const settings_backup_chrome_heights_t *height) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)height->checksum[i] << (8 * i);
    return reader_chrome_heights_valid(height->header, height->footer) &&
        stored == backup_chrome_heights_checksum(height);
}
// v43 追加页眉页脚独立显隐；旧备份默认显示。
// V43 appends independent header/footer visibility; legacy backups show both bars.
typedef struct { uint8_t header, footer, checksum[4]; } settings_backup_chrome_visibility_t;
static uint32_t backup_chrome_visibility_checksum(const settings_backup_chrome_visibility_t *visibility) {
    return ((2166136261u ^ visibility->header) * 16777619u ^ visibility->footer) * 16777619u;
}
static bool backup_chrome_visibility_valid(const settings_backup_chrome_visibility_t *visibility) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)visibility->checksum[i] << (8 * i);
    return visibility->header <= 1 && visibility->footer <= 1 &&
        stored == backup_chrome_visibility_checksum(visibility);
}
// v33 追加版本化首页布局，独立校验且禁止重复实际组件。
// V33 appends an independently checked, versioned Home layout with unique real widgets.
typedef struct { uint8_t value, checksum[4]; } settings_backup_home_regions_t;
static uint32_t backup_home_regions_checksum(const settings_backup_home_regions_t *regions) {
    return (2166136261u ^ regions->value) * 16777619u;
}
static bool backup_home_regions_valid(const settings_backup_home_regions_t *regions) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)regions->checksum[i] << (8 * i);
    return app_home_components_value_valid(regions->value) && stored == backup_home_regions_checksum(regions);
}
// v34 追加进度条显隐；旧备份默认显示。/ V34 appends progress visibility; old backups show it.
typedef struct { uint8_t on, checksum[4]; } settings_backup_progress_bar_t;
// v36 复用布尔尾块格式，含义独立于进度条。/ V36 reuses the boolean tail layout independently of progress visibility.
typedef settings_backup_progress_bar_t settings_backup_touch_t;
// v37 追加票根背景，0透明、1封面；旧备份回落透明。/ V37 appends ticket backgrounds (0 transparent, 1 cover); older backups restore transparent.
typedef settings_backup_progress_bar_t settings_backup_ticket_background_t;
// v38追加日历子样式。/ V38 appends the calendar variant.
typedef settings_backup_progress_bar_t settings_backup_calendar_t;
// v39追加模式与九格映射；旧备份沿用原上下/左右模式及默认格子。/ V39 appends the mode and nine cells; older backups retain their original tap mode and default cells.
typedef struct { uint8_t mode, actions[APP_READER_TAP_CELLS], checksum[4]; } settings_backup_tap_t;
static uint32_t backup_tap_checksum(const settings_backup_tap_t *tap) {
    uint32_t hash = (2166136261u ^ tap->mode) * 16777619u;
    for (unsigned i = 0; i < APP_READER_TAP_CELLS; ++i) hash = (hash ^ tap->actions[i]) * 16777619u;
    return hash;
}
static bool backup_tap_valid(const settings_backup_tap_t *tap) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)tap->checksum[i] << (8 * i);
    return reader_tap_stored_valid(tap->mode, tap->actions) && stored == backup_tap_checksum(tap);
}
static uint32_t backup_progress_bar_checksum(const settings_backup_progress_bar_t *bar) {
    return (2166136261u ^ bar->on) * 16777619u;
}
static bool backup_progress_bar_valid(const settings_backup_progress_bar_t *bar) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)bar->checksum[i] << (8 * i);
    return bar->on <= 1 && stored == backup_progress_bar_checksum(bar);
}
// v35 追加书内样式开关；旧备份保留书内样式。/ V35 appends book-style control; older backups retain book styles.
typedef struct { uint8_t on, checksum[4]; } settings_backup_book_styles_t;
static uint32_t backup_book_styles_checksum(const settings_backup_book_styles_t *styles) {
    return (2166136261u ^ styles->on) * 16777619u;
}
static bool backup_book_styles_valid(const settings_backup_book_styles_t *styles) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)styles->checksum[i] << (8 * i);
    return styles->on <= 1 && stored == backup_book_styles_checksum(styles);
}
static uint32_t backup_chrome_checksum(const settings_backup_chrome_t *chrome) {
    uint32_t hash = 2166136261u;
    for (unsigned i = 0; i < 6; ++i) hash = (hash ^ chrome->items[i]) * 16777619u;
    return hash;
}
static bool backup_chrome_valid(const settings_backup_chrome_t *chrome) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)chrome->checksum[i] << (8 * i);
    for (unsigned i = 0; i < 6; ++i) if (chrome->items[i] >= APP_READER_SLOT_COUNT) return false;
    return stored == backup_chrome_checksum(chrome);
}
// v26 追加更新上键单击；旧备份回落「不操作」。
// V26 appends the up-key single press; older backups fall back to no action.
typedef struct { uint8_t action, checksum[4]; } settings_backup_up_t;
static uint32_t backup_up_checksum(const settings_backup_up_t *up) {
    return (2166136261u ^ up->action) * 16777619u;
}
static bool backup_up_valid(const settings_backup_up_t *up) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)up->checksum[i] << (8 * i);
    return up_key_stored_valid(up->action) && stored == backup_up_checksum(up);
}
// v27 追加书内字体、竖排正文与完整关机方式；旧备份回落开启、横排与扩展位。
// V27 appends embedded book fonts, vertical body text and the full shutdown style;
// older backups fall back to on, horizontal and the extension bit.
typedef struct { uint8_t on, checksum[4]; } settings_backup_book_fonts_t;
static uint32_t backup_book_fonts_checksum(const settings_backup_book_fonts_t *fonts) {
    return (2166136261u ^ fonts->on) * 16777619u;
}
static bool backup_book_fonts_valid(const settings_backup_book_fonts_t *fonts) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)fonts->checksum[i] << (8 * i);
    return fonts->on <= 1 && stored == backup_book_fonts_checksum(fonts);
}
typedef struct { uint8_t on, checksum[4]; } settings_backup_book_vertical_t;
static uint32_t backup_book_vertical_checksum(const settings_backup_book_vertical_t *vertical) {
    return (2166136261u ^ vertical->on) * 16777619u;
}
static bool backup_book_vertical_valid(const settings_backup_book_vertical_t *vertical) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)vertical->checksum[i] << (8 * i);
    return vertical->on <= 1 && stored == backup_book_vertical_checksum(vertical);
}
typedef struct { uint8_t style, checksum[4]; } settings_backup_shutdown_style_t;
static uint32_t backup_shutdown_style_checksum(const settings_backup_shutdown_style_t *style) {
    return (2166136261u ^ style->style) * 16777619u;
}
static bool backup_shutdown_style_valid(const settings_backup_shutdown_style_t *style) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)style->checksum[i] << (8 * i);
    return style->style <= APP_SHUTDOWN_LIGHT_60 && stored == backup_shutdown_style_checksum(style);
}
// v28 追加触摸震动开关与强度；旧备份回落开启、弱档。
// V28 appends the touch-vibration switch and intensity; older backups fall back to on and weak.
typedef struct { uint8_t on, level, checksum[4]; } settings_backup_haptic_t;
static uint32_t backup_haptic_checksum(const settings_backup_haptic_t *haptic) {
    return ((2166136261u ^ haptic->on) * 16777619u ^ haptic->level) * 16777619u;
}
static bool backup_haptic_valid(const settings_backup_haptic_t *haptic) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)haptic->checksum[i] << (8 * i);
    return haptic->on <= 1 && haptic->level <= APP_HAPTIC_STRONG && stored == backup_haptic_checksum(haptic);
}
// v29 追加四向边距；旧备份把单一 bk_margin 恢复成左右同值、上下 0。
// V29 appends the four per-side margins; older backups restore the single bk_margin as equal
// left/right insets with zero top/bottom.
typedef struct { uint8_t left, right, top, bottom, checksum[4]; } settings_backup_margins_t;
static uint32_t backup_margins_checksum(const settings_backup_margins_t *margins) {
    const uint8_t values[4] = {margins->left, margins->right, margins->top, margins->bottom};
    uint32_t hash = 2166136261u;
    for (unsigned i = 0; i < 4; ++i) hash = (hash ^ values[i]) * 16777619u;
    return hash;
}
static bool backup_margins_valid(const settings_backup_margins_t *margins) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)margins->checksum[i] << (8 * i);
    return margins->left <= 96 && margins->right <= 96 && margins->top <= 138 &&
           margins->bottom <= 138 && stored == backup_margins_checksum(margins);
}
typedef struct { char path[288]; uint8_t checksum[4]; } settings_backup_background_t;
static uint32_t backup_background_checksum(const settings_backup_background_t *background) {
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < sizeof(background->path); ++i) hash = (hash ^ (uint8_t)background->path[i]) * 16777619u;
    return hash;
}
static bool backup_background_valid(const settings_backup_background_t *background, bool allow_builtin) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)background->checksum[i] << (i * 8);
    return strnlen(background->path, sizeof(background->path)) < sizeof(background->path) &&
        (!background->path[0] ||
         (allow_builtin && app_settings_book_background_is_builtin(background->path)) ||
         !strncmp(background->path, "/sdcard/pictures/", 17)) &&
        stored == backup_background_checksum(background);
}
typedef struct { uint8_t component, minutes, checksum[4]; } settings_backup_home_t;
static uint32_t backup_home_checksum(const settings_backup_home_t *v) {
    return ((2166136261u ^ v->component) * 16777619u ^ v->minutes) * 16777619u;
}
static bool backup_home_valid(const settings_backup_home_t *v) {
    uint32_t crc = 0;
    for (unsigned i = 0; i < 4; ++i) crc |= (uint32_t)v->checksum[i] << (8*i);
    return v->component < APP_HOME_COMPONENT_COUNT && v->minutes >= 5 && v->minutes <= 180 && !(v->minutes % 5) && crc == backup_home_checksum(v);
}
static unsigned backup_version(const settings_backup_v1_t *backup) {
    if (memcmp(backup->magic, "PICOSET", 7)) return 0;
    unsigned char c = backup->magic[7];
    // v62 追加正文黑度与反码；v63 追加自动翻页间隔秒数与反码；v64 追加最近阅读卡片样式与反码。
    // V62 adds the text contrast flag and complement; V63 adds the auto-turn interval and complement; V64 adds the recent-reading style and complement.
    if (c == '+') return 62;
    if (c == ',') return 63;
    if (c == '-') return 64;
    if (c == '.') return 65;
    if (c == '/') return 66;
    if (c == ':') return 67;
    // W 追加 v32 信息栏高度；X 追加 v33 首页布局；Y 追加 v34 进度条显隐；Z 追加 v35 书内样式。
    // W appends v32 bar heights; X appends v33 Home regions; Y appends v34 progress visibility; Z appends v35 book styles.
    // a/b/c/d追加禁触、票根背景、日历子样式与九宫格；e允许时钟，f在阅读线低两位保存样式、bit2保存跟随正文，无新尾块。
    // a/b/c/d append touch lock, ticket backgrounds, calendar variants and tap grids; e accepts clocks, f packs guide style in bits 0–1 and text-follow in bit 2 without new tails.
    // j 追加 v45 快捷栏排列。A-F 为旧版；G/H 为 rc9x；K 为上游 rc96/97；L 为本地旧布局；M/N/O/P/Q 为本合并格式；R 追加 v27；S 追加 v28；T 追加 v29；U 追加 v30；V 追加 v31；g 追加 v42 网络设置；h 追加 v43 页眉页脚显隐；i 改为 v44 独立显隐语义。
    // j appends v45 quick-bar ordering. A-F are legacy; G/H are rc9x; K is upstream rc96/97; L is the old local layout; M/N/O/P/Q are this merge; R appends v27; S appends v28; T appends v29; U appends v30; V appends v31; g appends v42 network settings; h appends v43 chrome visibility; i marks v44 independent visibility semantics.
    // k追加v46关机配置；l扩展v47票根/日历，复用取景字节的位，图片像素不备份。
    // k adds v46 shutdown config; l extends v47 ticket/calendar options in the framing byte, excluding pixels.
    // m追加可迁移的偏好、天气和全量WiFi块；n在既有字段内记录书籍封面样式。
    // m appends portable preferences, weather and WiFi; n records the book-cover style in existing fields.
    // o 仅保存目录显示偏好；旧版逻辑归属不得写进目录偏好副本。
    // o stores only folder preferences; never import legacy assignments into a folder snapshot.
    // r 追加 v53 阅读标志字节（bit0 音量键反向、bit1 静音横屏提示）。
    // r appends v53 reader flags (bit 0 volume reverse, bit 1 mute landscape notice).
    // t 追加 v55 主题背景模式与自定义节气字节；u 追加 v56 完整 10 项快捷栏排列。
    // t appends v55 theme background mode/term; u appends v56 full 10-item quick-bar ordering.
    // v 追加 v57 电源键双击锁屏偏好；w 追加 v58 封面进度显隐。
    // v appends the v57 double-click power-lock preference; w appends v58 cover progress visibility.
    // x 复用原抗锯齿字段保存弱档，不增尾块。/ x reuses the existing AA field for Weak without adding a tail.
    // y 追加 v60 首页阅读统计卡片样式；z 追加 v61 壁纸速度偏好。/ y appends v60 Home stats style; z appends v61 wallpaper speed choices.
    return c >= '1' && c <= '9' ? c - '0' : c == 'A' ? 10 : c == 'B' ? 11 : c == 'C' ? 12 : c == 'D' ? 13 : c == 'E' ? 14 : c == 'F' ? 15 : c == 'G' ? 16 : c == 'H' ? 17 : c == 'I' ? 18 : c == 'J' ? 19 : c == 'K' ? 20 : c == 'L' ? 21 : c == 'M' ? 22 : c == 'N' ? 23 : c == 'O' ? 24 : c == 'P' ? 25 : c == 'Q' ? 26 : c == 'R' ? 27 : c == 'S' ? 28 : c == 'T' ? 29 : c == 'U' ? 30 : c == 'V' ? 31 : c == 'W' ? 32 : c == 'X' ? 33 : c == 'Y' ? 34 : c == 'Z' ? 35 : c == 'a' ? 36 : c == 'b' ? 37 : c == 'c' ? 38 : c == 'd' ? 39 : c == 'e' ? 40 : c == 'f' ? 41 : c == 'g' ? 42 : c == 'h' ? 43 : c == 'i' ? 44 : c == 'j' ? 45 : c == 'k' ? 46 : c == 'l' ? 47 : c == 'm' ? 48 : c == 'n' ? 49 : c == 'o' ? 50 : c == 'p' ? 51 : c == 'q' ? 52 : c == 'r' ? 53 : c == 's' ? 54 : c == 't' ? 55 : c == 'u' ? 56 : c == 'v' ? 57 : c == 'w' ? 58 : c == 'x' ? 59 : c == 'y' ? 60 : c == 'z' ? 61 : 0;
}

typedef struct { char encoded[OFF_CONFIG_BYTES]; uint8_t checksum[4]; } settings_backup_off_art_t;
static uint32_t backup_off_art_checksum(const settings_backup_off_art_t *art) {
    uint32_t hash = 2166136261u;
    for (unsigned i = 0; i < sizeof(art->encoded); ++i) hash = (hash ^ (uint8_t)art->encoded[i]) * 16777619u;
    return hash;
}
static bool backup_off_art_valid(const settings_backup_off_art_t *art, app_shutdown_wallpaper_t *value) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)art->checksum[i] << (8u * i);
    return stored == backup_off_art_checksum(art) && off_art_decode(art->encoded, value);
}

static void backup_erase_secret(void *ptr, size_t size) {
    volatile uint8_t *bytes = ptr;
    while (size--) *bytes++ = 0;
}

static uint32_t backup_wifi_checksum(const settings_backup_wifi_t *wifi) {
    const uint8_t *bytes = (const uint8_t *)wifi;
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < offsetof(settings_backup_wifi_t, checksum); ++i)
        hash = (hash ^ bytes[i]) * 16777619u;
    return hash;
}

static void backup_wifi_seal(settings_backup_wifi_t *wifi) {
    uint32_t hash = backup_wifi_checksum(wifi);
    for (int i = 0; i < 4; ++i) wifi->checksum[i] = (uint8_t)(hash >> (i * 8));
}

static bool backup_wifi_valid(const settings_backup_wifi_t *wifi) {
    uint32_t stored = 0;
    for (int i = 0; i < 4; ++i) stored |= (uint32_t)wifi->checksum[i] << (i * 8);
    return stored == backup_wifi_checksum(wifi) &&
           wifi_transfer_wifi_backup_valid(&wifi->credentials);
}

static uint32_t backup_network_checksum(const settings_backup_network_t *network) {
    const uint8_t *bytes = (const uint8_t *)network;
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < offsetof(settings_backup_network_t, checksum); ++i)
        hash = (hash ^ bytes[i]) * 16777619u;
    return hash;
}

static bool backup_network_valid(const settings_backup_network_t *network) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i)
        stored |= (uint32_t)network->checksum[i] << (8 * i);
    return network->cellular_enabled <= 1 &&
           network_route_valid((network_route_t)network->route) &&
           network_auto_priority_valid((network_auto_priority_t)network->priority) &&
           stored == backup_network_checksum(network);
}

enum {
    BK_SLEEP, BK_PICKUP, BK_SYS_SIZE, BK_SYS_CONTRAST, BK_LOCK,
    BK_BOOK_PX, BK_SHAKE, BK_FULL_PAGES, BK_TURN, BK_POWER_TURN,
    BK_IMMERSIVE, BK_TRACKING, BK_READING_LINE, BK_LINE_SPACING,
    BK_MARGIN, BK_PARAGRAPH, BK_SHELF,
};

static uint32_t backup_checksum(const settings_backup_v1_t *backup) {
    const uint8_t *data = (const uint8_t *)backup;
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < offsetof(settings_backup_v1_t, checksum); ++i)
        hash = (hash ^ data[i]) * 16777619u;
    return hash;
}

static uint32_t backup_indent_checksum(const settings_backup_v1_t *backup, uint8_t indent) {
    const uint8_t *data = (const uint8_t *)backup;
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < sizeof(*backup); ++i) hash = (hash ^ data[i]) * 16777619u;
    return (hash ^ indent) * 16777619u;
}
static uint32_t backup_rule_offset_checksum(const settings_backup_v1_t *backup, uint8_t indent,
                                            uint8_t rule_offset) {
    return (backup_indent_checksum(backup, indent) ^ rule_offset) * 16777619u;
}
static uint32_t backup_shutdown_checksum(const settings_backup_v1_t *backup, uint8_t indent,
                                         uint8_t rule_offset, uint8_t staged_shutdown) {
    return (backup_rule_offset_checksum(backup, indent, rule_offset) ^ staged_shutdown) * 16777619u;
}
static uint32_t backup_profile_checksum(const settings_backup_v1_t *backup, uint8_t indent,
                                        uint8_t rule_offset, uint8_t staged_shutdown,
                                        const settings_backup_profile_t *profile) {
    uint32_t hash = backup_shutdown_checksum(backup, indent, rule_offset, staged_shutdown);
    const uint8_t *data = (const uint8_t *)profile;
    for (size_t i = 0; i < offsetof(settings_backup_profile_t, checksum); ++i)
        hash = (hash ^ data[i]) * 16777619u;
    return hash;
}

static void backup_seal(settings_backup_v1_t *backup) {
    uint32_t value = backup_checksum(backup);
    for (int i = 0; i < 4; ++i) backup->checksum[i] = (uint8_t)(value >> (i * 8));
}

static bool backup_card_ready(board_sd_info_t *info) {
    memset(info, 0, sizeof(*info));
    return board_sd_get_info(info) == ESP_OK && info->mounted;
}

typedef struct {
    weather_location_t city;
    wifi_transfer_profiles_backup_t wifi;
    uint8_t bookmark_mode, auto_time, auto_ota, shelf_titles;
    uint8_t frontlight_on, frontlight_brightness, frontlight_cct;
    uint8_t weather_has_city, weather_auto_refresh;
    char card_identity[40];
    uint8_t last_category[2][4];
    uint8_t checksum[4];
} settings_backup_portable_t;
// 尾部对齐不属于文件；约束v48的原生城市和WiFi布局。/ Tail alignment is not on disk; pin the v48 city and WiFi layout.
#define BACKUP_PORTABLE_BYTES (offsetof(settings_backup_portable_t, checksum) + 4u)
_Static_assert(sizeof(weather_location_t) == 408 && BACKUP_PORTABLE_BYTES == 1262, "v48 portable layout");

static uint32_t backup_portable_checksum(const settings_backup_portable_t *value) {
    const uint8_t *bytes = (const uint8_t *)value;
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < offsetof(settings_backup_portable_t, checksum); ++i)
        hash = (hash ^ bytes[i]) * 16777619u;
    return hash;
}

static bool backup_portable_valid(const settings_backup_portable_t *value) {
    uint32_t stored = 0;
    for (unsigned i = 0; i < 4; ++i) stored |= (uint32_t)value->checksum[i] << (8u * i);
    return stored == backup_portable_checksum(value) &&
        value->bookmark_mode <= APP_BOOKMARK_MODE_FIT && value->auto_time <= 1 && value->auto_ota <= 1 &&
        value->shelf_titles <= 3 && value->frontlight_on <= 1 && value->frontlight_brightness >= 1 &&
        value->frontlight_brightness <= 100 && value->frontlight_cct <= 100 &&
        value->weather_has_city <= 1 && value->weather_auto_refresh <= 1 &&
        memchr(value->card_identity, 0, sizeof(value->card_identity)) &&
        (!value->weather_has_city || weather_location_valid(&value->city)) &&
        wifi_transfer_profiles_backup_valid(&value->wifi);
}

static esp_err_t backup_portable_capture(settings_backup_portable_t *value, const char *card_id) {
    memset(value, 0, sizeof(*value));
    value->bookmark_mode = s_bookmark_mode;
    value->auto_time = s_auto_time_sync;
    value->auto_ota = s_auto_ota;
    value->shelf_titles = s_shelf_titles;
    value->frontlight_on = s_frontlight_on;
    value->frontlight_brightness = s_frontlight_brightness;
    value->frontlight_cct = s_frontlight_cct;
    const app_weather_view_t *weather = app_weather_view();
    value->weather_has_city = weather->has_city;
    value->weather_auto_refresh = weather->auto_refresh;
    if (weather->has_city) value->city = weather->city;
    strlcpy(value->card_identity, card_id, sizeof(value->card_identity));
    uint32_t category[] = {app_settings_shelf_category("builtin"), app_settings_shelf_category(card_id)};
    for (unsigned library = 0; library < 2; ++library)
        for (unsigned i = 0; i < 4; ++i) value->last_category[library][i] = (uint8_t)(category[library] >> (8u * i));
    esp_err_t err = wifi_transfer_export_profiles_backup(&value->wifi);
    if (err != ESP_OK) return err;
    uint32_t checksum = backup_portable_checksum(value);
    for (unsigned i = 0; i < 4; ++i) value->checksum[i] = (uint8_t)(checksum >> (8u * i));
    return backup_portable_valid(value) ? ESP_OK : ESP_ERR_INVALID_STATE;
}

static char s_backup_bad_bookmark[25];
const char *app_settings_backup_bad_bookmark(void) { return s_backup_bad_bookmark; }
static esp_err_t settings_backup_save_file(bool portable_format) {
    s_backup_bad_bookmark[0] = 0;
    board_sd_info_t card;
    if (!backup_card_ready(&card)) return ESP_ERR_INVALID_STATE;
    if (portable_format && book_store_prepare_or_init_blank() != ESP_OK) return APP_BACKUP_INTERNAL_VOLUME;
    app_weather_init();
    app_home_components_init(app_weather_view()->enabled);
    settings_backup_v1_t backup = {0};
    // v27：在 v26 的上键单击尾部再追加书内字体、竖排正文与完整关机方式。
    // v27: appends embedded book fonts, vertical body text and the full shutdown style to v26.
    // v28：在 v27 尾部再追加触摸震动开关与强度。
    // v28: appends the touch-vibration switch and intensity after the v27 tail.
    // v29：在 v28 尾部再追加四向边距；旧槽位继续写左边距。
    // v29: appends the four per-side margins after the v28 tail; the legacy slot keeps the left inset.
    // v30：在 v29 尾部再追加晃动翻页开关。
    // v30: appends the shake-turn switch after the v29 tail.
    // v31：在 v30 尾部再追加页眉页脚六槽内容。
    // v31: appends the six header/footer chrome slots after the v30 tail.
    // v32：在 v31 尾部追加页眉页脚高度。/ V32 appends header/footer heights to v31.
    // v33：追加首页上下组件，不改变既有尾块顺序。/ V33 appends Home regions without reordering previous blocks.
    // v34：追加页脚和全屏进度条显隐。/ V34 appends footer/full-screen progress visibility.
    // v36：追加关闭触摸；恢复时缺少快捷键则恢复触摸。/ V36 adds touch lock; a missing recovery binding restores touch.
    // v37：追加票根背景选择。/ V37 appends the ticket background choice.
    // v38：追加日历子样式，主样式编号4表示日历。/ V38 appends the calendar variant; main style 4 selects calendar.
    // v40：主样式增加时钟5，沿用v39尾块布局。/ V40 accepts clock style 5 with the v39 tail layout.
    // v42：追加移动网络开关及业务路由；v43 追加页眉页脚独立显隐。
    // V42 appends cellular and business-route settings; V43 appends independent chrome visibility.
    // v50 仅备份目录显示偏好，不恢复书籍文件布局。/ V50 backs up folder preferences, never file placement.
    memcpy(backup.magic, portable_format ? "PICOSET:" : "PICOSETl", sizeof(backup.magic));
    uint8_t *f = backup.flags;
    f[BK_SLEEP] = s_sleep;
    f[BK_PICKUP] = s_pickup_wake;
    f[BK_SYS_SIZE] = s_system_size;
    f[BK_SYS_CONTRAST] = s_system_contrast;
    f[BK_LOCK] = !portable_format && s_lock_style == APP_LOCK_STYLE_BOOK_COVER ? 0 : s_lock_style;
    if (portable_format && s_clock_landscape) f[BK_LOCK] |= BACKUP_LOCK_LANDSCAPE_BIT;
    if (portable_format && s_lock_cover_crop) f[BK_LOCK] |= BACKUP_LOCK_COVER_CROP_BIT;
    f[BK_BOOK_PX] = s_book_px;
    // v15 起 0 为标准、1 为关闭；v59 起另用 2 表示弱，旧格式导出仍用 0。
    // Since v15, 0 is Standard and 1 is Off; v59 adds 2 for Weak, encoded as 0 in legacy exports.
    f[BK_SHAKE] = s_book_antialias == APP_BOOK_AA_OFF ? 1 :
                  portable_format && s_book_antialias == APP_BOOK_AA_WEAK ? 2 : 0;
    f[BK_FULL_PAGES] = s_reader_full_pages;
    f[BK_TURN] = s_reader_turn_effect;
    f[BK_POWER_TURN] = s_reader_power_turn;
    // BK_IMMERSIVE 槽位沿用旧沉浸位语义：1=状态栏隐藏。/ The BK_IMMERSIVE slot keeps the old
    // bit meaning: 1 = status bar hidden.
    f[BK_IMMERSIVE] = s_reader_statusbar ? 0 : 1;
    f[BK_TRACKING] = s_book_tracking;
    f[BK_READING_LINE] = s_book_reading_line | (s_book_reading_line_follow_text ? 4 : 0);
    f[BK_LINE_SPACING] = s_book_line;
    // 旧槽位只供旧固件读取，上限仍是 48；四向真值在 v29 尾块里。
    // The legacy slot only serves older firmware and keeps its 48 px ceiling; the real four
    // values live in the v29 tail block.
    f[BK_MARGIN] = s_book_margin_l > 48 ? 48 : s_book_margin_l;
    f[BK_PARAGRAPH] = s_book_para;
    f[BK_SHELF] = !portable_format && s_shelf_style == APP_SHELF_STYLE_NOTEPAD ? 5 : s_shelf_style;
    strlcpy(backup.font, !strcmp(s_font, "builtin") ? "" : s_font, sizeof(backup.font));
    strlcpy(backup.system_font, s_system_font, sizeof(backup.system_font));
    strlcpy(backup.wallpaper, s_wallpaper, sizeof(backup.wallpaper));
    strlcpy(backup.books_dir, s_books_dir, sizeof(backup.books_dir));
    strlcpy(backup.fonts_dir, s_fonts_dir, sizeof(backup.fonts_dir));
    backup_seal(&backup);
    uint8_t idle_index = s_auto_lock_minutes == 1 ? 1 : s_auto_lock_minutes == 5 ? 2 : s_auto_lock_minutes == 10 ? 3 : 0;
    // 扩展字节 bit0 仍按旧义记「非彻底断电」供旧固件读取（现恒为 1）；v27 独立块保存完整待机档位。
    // Extension bit 0 still records "not the removed full-off style" for older firmware (always 1 now); the v27 block preserves the complete standby style.
    uint8_t extension[7] = {s_book_indent, s_book_rule_offset, (s_shutdown_style != APP_SHUTDOWN_FULL ? 1 : 0) | (idle_index << 1) | ((uint8_t)s_main_refresh << 3)};
    uint32_t extension_hash = backup_shutdown_checksum(&backup, s_book_indent,
                                                        s_book_rule_offset, extension[2]);
    for (int i = 0; i < 4; ++i) extension[i + 3] = (uint8_t)(extension_hash >> (i * 8));
    settings_backup_profile_t profile = {0};
    strlcpy(profile.device_name, s_device_name, sizeof(profile.device_name));
    strlcpy(profile.avatar, s_avatar, sizeof(profile.avatar));
    strlcpy(profile.status_signature, s_status_signature, sizeof(profile.status_signature));
    // v5 及之后复用此字段的预留位；bit6 记录壁纸显示方式，旧固件会忽略它。
    // V5+ reuse reserved bits here; bit 6 stores wallpaper fit and older firmware ignores it.
    profile.home_full_refresh = (s_home_full_refresh ? 1 : 0) |
                                (s_reader_hide_images ? 2 : 0) |
                                (s_shelf_sort_mode == APP_SHELF_SORT_RECENT ? 4 : 0) |
                                (s_ble_turner ? 8 : 0) |
                                (s_reader_hold_refresh ? 16 : 0) |
                                (s_reader_vertical_turn ? 32 : 0) |
                                // v41 profile bit6 stores wallpaper fit; it was unused in older backups.
                                (s_wallpaper_mode == APP_WALLPAPER_MODE_FIT ? 64 : 0) |
                                (app_settings_main_fast_refresh() ? 128 : 0);
    uint32_t profile_hash = backup_profile_checksum(&backup, extension[0], extension[1], extension[2], &profile);
    for (int i = 0; i < 4; ++i) profile.checksum[i] = (uint8_t)(profile_hash >> (i * 8));

    settings_backup_keys_t keys = {0};
    memcpy(keys.actions, s_reader_keys, sizeof(keys.actions));
    uint32_t keys_hash = backup_keys_checksum(&keys);
    for (unsigned i = 0; i < 4; ++i) keys.checksum[i] = (uint8_t)(keys_hash >> (8 * i));
    settings_backup_hold_t hold = {.action = s_reader_hold_action};
    uint32_t hold_hash = backup_hold_checksum(&hold);
    for (unsigned i = 0; i < 4; ++i) hold.checksum[i] = (uint8_t)(hold_hash >> (8 * i));
    settings_backup_indent_adjust_t adjust = {.encoded = s_book_indent_adjust};
    uint32_t adjust_hash = backup_indent_adjust_checksum(&adjust);
    for (unsigned i = 0; i < 4; ++i) adjust.checksum[i] = (uint8_t)(adjust_hash >> (8 * i));
    settings_backup_weight_t weight = {.encoded = 128+s_book_weight_fine+APP_BOOK_WEIGHT_FINE_MAX};
    uint32_t weight_hash = backup_weight_checksum(&weight);
    for (unsigned i = 0; i < 4; ++i) weight.checksum[i] = (uint8_t)(weight_hash >> (8 * i));
    settings_backup_open_full_t open_full = {.open_full = 0}; // 保留旧块偏移。/ Reserved legacy block.
    uint32_t open_full_hash = backup_open_full_checksum(&open_full);
    for (unsigned i = 0; i < 4; ++i) open_full.checksum[i] = (uint8_t)(open_full_hash >> (8 * i));
    settings_backup_title_style_t title_style = {.style = s_book_title_style};
    uint32_t title_style_hash = backup_title_style_checksum(&title_style);
    for (unsigned i = 0; i < 4; ++i) title_style.checksum[i] = (uint8_t)(title_style_hash >> (8 * i));
    settings_backup_title_size_t title_size = {.px = s_book_title_size};
    uint32_t title_size_hash = backup_title_size_checksum(&title_size);
    for (unsigned i = 0; i < 4; ++i) title_size.checksum[i] = (uint8_t)(title_size_hash >> (8 * i));
    settings_backup_double_t double_action = {.action = s_reader_double_action};
    uint32_t double_hash = backup_double_checksum(&double_action);
    for (unsigned i = 0; i < 4; ++i) double_action.checksum[i] = (uint8_t)(double_hash >> (8 * i));
    settings_backup_volume_t volume = {.on = s_reader_volume_turn ? 1 : 0};
    uint32_t volume_hash = backup_volume_checksum(&volume);
    for (unsigned i = 0; i < 4; ++i) volume.checksum[i] = (uint8_t)(volume_hash >> (8 * i));
    settings_backup_up_t up_action = {.action = s_reader_up_action};
    uint32_t up_hash = backup_up_checksum(&up_action);
    for (unsigned i = 0; i < 4; ++i) up_action.checksum[i] = (uint8_t)(up_hash >> (8 * i));
    settings_backup_book_fonts_t book_fonts = {.on = s_book_fonts ? 1 : 0};
    uint32_t book_fonts_hash = backup_book_fonts_checksum(&book_fonts);
    for (unsigned i = 0; i < 4; ++i) book_fonts.checksum[i] = (uint8_t)(book_fonts_hash >> (8 * i));
    settings_backup_book_vertical_t book_vertical = {.on = s_book_vertical ? 1 : 0};
    uint32_t book_vertical_hash = backup_book_vertical_checksum(&book_vertical);
    for (unsigned i = 0; i < 4; ++i) book_vertical.checksum[i] = (uint8_t)(book_vertical_hash >> (8 * i));
    settings_backup_shutdown_style_t shutdown_style = {.style = (uint8_t)s_shutdown_style};
    uint32_t shutdown_style_hash = backup_shutdown_style_checksum(&shutdown_style);
    for (unsigned i = 0; i < 4; ++i) shutdown_style.checksum[i] = (uint8_t)(shutdown_style_hash >> (8 * i));
    settings_backup_haptic_t haptic = {.on = s_touch_haptics ? 1 : 0, .level = s_haptic_intensity};
    uint32_t haptic_hash = backup_haptic_checksum(&haptic);
    for (unsigned i = 0; i < 4; ++i) haptic.checksum[i] = (uint8_t)(haptic_hash >> (8 * i));
    settings_backup_margins_t margins = {.left = s_book_margin_l, .right = s_book_margin_r,
                                         .top = s_book_margin_t, .bottom = s_book_margin_b};
    uint32_t margins_hash = backup_margins_checksum(&margins);
    for (unsigned i = 0; i < 4; ++i) margins.checksum[i] = (uint8_t)(margins_hash >> (8 * i));
    settings_backup_shake_t shake = {.on = s_reader_shake_turn ? 1 : 0};
    uint32_t shake_hash = backup_shake_checksum(&shake);
    for (unsigned i = 0; i < 4; ++i) shake.checksum[i] = (uint8_t)(shake_hash >> (8 * i));
    settings_backup_chrome_t chrome = {0};
    memcpy(chrome.items, s_reader_chrome, sizeof(chrome.items));
    uint32_t chrome_hash = backup_chrome_checksum(&chrome);
    for (unsigned i = 0; i < 4; ++i) chrome.checksum[i] = (uint8_t)(chrome_hash >> (8 * i));
    settings_backup_wifi_t wifi = {0};
    esp_err_t wifi_err = portable_format ? ESP_OK : wifi_transfer_export_wifi_backup(&wifi.credentials);
    if (wifi_err != ESP_OK) { backup_erase_secret(&wifi, sizeof(wifi)); return wifi_err; }
    backup_wifi_seal(&wifi);
    settings_backup_background_t background = {0};
    strlcpy(background.path, s_book_background, sizeof(background.path));
    uint32_t background_hash = backup_background_checksum(&background);
    for (unsigned i = 0; i < 4; ++i) background.checksum[i] = (uint8_t)(background_hash >> (8 * i));

    FILE *file = fopen(BACKUP_TEMP, "wb");
    if (!file) { backup_erase_secret(&wifi, sizeof(wifi)); return APP_BACKUP_TF_WRITE; }
    bool ok = fwrite(&backup, 1, sizeof(backup), file) == sizeof(backup);
    if (ok) ok = fwrite(extension, 1, sizeof(extension), file) == sizeof(extension);
    if (ok) ok = fwrite(&profile, 1, sizeof(profile), file) == sizeof(profile);
    if (ok) ok = fwrite(&keys, 1, sizeof(keys), file) == sizeof(keys);
    if (ok) ok = fwrite(&hold, 1, sizeof(hold), file) == sizeof(hold);
    if (ok) ok = fwrite(&adjust, 1, sizeof(adjust), file) == sizeof(adjust);
    if (ok) ok = fwrite(&weight, 1, sizeof(weight), file) == sizeof(weight);
    if (ok) ok = fwrite(&wifi, 1, sizeof(wifi), file) == sizeof(wifi);
    if (ok) ok = fwrite(&background, 1, sizeof(background), file) == sizeof(background);
    settings_backup_home_t home = {.component=s_home_component, .minutes=s_home_goal_minutes};
    uint32_t home_hash = backup_home_checksum(&home);
    for (unsigned i = 0; i < 4; ++i) home.checksum[i] = home_hash >> (8*i);
    if (ok) ok = fwrite(&home, 1, sizeof(home), file) == sizeof(home);
    // 记录顺序与版本号一一对应：18 bookmark、21 open_full、22 title_style、23 title_size、24 double_action、25 volume turns、26 up action、27 book fonts/vertical/shutdown；28 haptic、29 margins、30 shake、31 chrome 尾块随后。
    // Record order matches the version numbers: 18 bookmark, 21 open_full, 22 title_style, 23 title_size, 24 double_action, 25 volume turns, 26 up action, 27 book fonts/vertical/shutdown; the 28 haptic, 29 margins, 30 shake and 31 chrome tail blocks follow.
    settings_backup_background_t bookmark = {0};
    strlcpy(bookmark.path,s_bookmark,sizeof(bookmark.path));
    uint32_t bookmark_hash=backup_background_checksum(&bookmark);
    for(unsigned i=0;i<4;++i)bookmark.checksum[i]=bookmark_hash>>(8*i);
    if(ok)ok=fwrite(&bookmark,1,sizeof(bookmark),file)==sizeof(bookmark);
    if (ok) ok = fwrite(&open_full, 1, sizeof(open_full), file) == sizeof(open_full);
    if (ok) ok = fwrite(&title_style, 1, sizeof(title_style), file) == sizeof(title_style);
    if (ok) ok = fwrite(&title_size, 1, sizeof(title_size), file) == sizeof(title_size);
    if (ok) ok = fwrite(&double_action, 1, sizeof(double_action), file) == sizeof(double_action);
    if (ok) ok = fwrite(&volume, 1, sizeof(volume), file) == sizeof(volume);
    if (ok) ok = fwrite(&up_action, 1, sizeof(up_action), file) == sizeof(up_action);
    if (ok) ok = fwrite(&book_fonts, 1, sizeof(book_fonts), file) == sizeof(book_fonts);
    if (ok) ok = fwrite(&book_vertical, 1, sizeof(book_vertical), file) == sizeof(book_vertical);
    if (ok) ok = fwrite(&shutdown_style, 1, sizeof(shutdown_style), file) == sizeof(shutdown_style);
    if (ok) ok = fwrite(&haptic, 1, sizeof(haptic), file) == sizeof(haptic);
    if (ok) ok = fwrite(&margins, 1, sizeof(margins), file) == sizeof(margins);
    if (ok) ok = fwrite(&shake, 1, sizeof(shake), file) == sizeof(shake);
    if (ok) ok = fwrite(&chrome, 1, sizeof(chrome), file) == sizeof(chrome);
    settings_backup_chrome_heights_t heights = {
        .header = s_reader_chrome_heights[0], .footer = s_reader_chrome_heights[1]};
    uint32_t heights_hash = backup_chrome_heights_checksum(&heights);
    for (unsigned i = 0; i < 4; ++i) heights.checksum[i] = (uint8_t)(heights_hash >> (8 * i));
    if (ok) ok = fwrite(&heights, 1, sizeof(heights), file) == sizeof(heights);
    settings_backup_home_regions_t regions = {.value = app_home_components_value()};
    uint32_t regions_hash = backup_home_regions_checksum(&regions);
    for (unsigned i = 0; i < 4; ++i) regions.checksum[i] = (uint8_t)(regions_hash >> (8 * i));
    if (ok) ok = fwrite(&regions, 1, sizeof(regions), file) == sizeof(regions);
    settings_backup_progress_bar_t progress_bar = {.on = s_reader_progress_bar ? 1 : 0};
    uint32_t progress_hash = backup_progress_bar_checksum(&progress_bar);
    for (unsigned i = 0; i < 4; ++i) progress_bar.checksum[i] = (uint8_t)(progress_hash >> (8 * i));
    if (ok) ok = fwrite(&progress_bar, 1, sizeof(progress_bar), file) == sizeof(progress_bar);
    settings_backup_book_styles_t book_styles = {.on = s_book_styles ? 1 : 0};
    uint32_t styles_hash = backup_book_styles_checksum(&book_styles);
    for (unsigned i = 0; i < 4; ++i) book_styles.checksum[i] = (uint8_t)(styles_hash >> (8 * i));
    if (ok) ok = fwrite(&book_styles, 1, sizeof(book_styles), file) == sizeof(book_styles);
    settings_backup_touch_t touch_lock = {.on = s_reader_touch_disabled ? 1 : 0};
    uint32_t touch_hash = backup_progress_bar_checksum(&touch_lock);
    for (unsigned i = 0; i < 4; ++i) touch_lock.checksum[i] = (uint8_t)(touch_hash >> (8 * i));
    if (ok) ok = fwrite(&touch_lock, 1, sizeof(touch_lock), file) == sizeof(touch_lock);
    settings_backup_ticket_background_t ticket_background = {.on = (uint8_t)s_ticket_background};
    uint32_t ticket_hash = backup_progress_bar_checksum(&ticket_background);
    for (unsigned i = 0; i < 4; ++i) ticket_background.checksum[i] = (uint8_t)(ticket_hash >> (8 * i));
    if (ok) ok = fwrite(&ticket_background, 1, sizeof(ticket_background), file) == sizeof(ticket_background);
    settings_backup_calendar_t calendar_style = {.on = (uint8_t)s_calendar_style};
    uint32_t calendar_hash = backup_progress_bar_checksum(&calendar_style);
    for (unsigned i = 0; i < 4; ++i) calendar_style.checksum[i] = (uint8_t)(calendar_hash >> (8 * i));
    if (ok) ok = fwrite(&calendar_style, 1, sizeof(calendar_style), file) == sizeof(calendar_style);
    settings_backup_tap_t tap = {.mode = (uint8_t)s_reader_tap_mode};
    memcpy(tap.actions, s_reader_tap_actions, sizeof(tap.actions));
    uint32_t tap_hash = backup_tap_checksum(&tap);
    for (unsigned i = 0; i < 4; ++i) tap.checksum[i] = (uint8_t)(tap_hash >> (8 * i));
    settings_backup_network_t network = {
        .cellular_enabled = s_cellular_enabled ? 1 : 0,
        .route = (uint8_t)s_network_route,
        .priority = (uint8_t)s_network_priority,
    };
    uint32_t network_hash = backup_network_checksum(&network);
    for (unsigned i = 0; i < 4; ++i) network.checksum[i] = (uint8_t)(network_hash >> (8 * i));
    if (ok) ok = fwrite(&tap, 1, sizeof(tap), file) == sizeof(tap);
    if (ok) ok = fwrite(&network, 1, sizeof(network), file) == sizeof(network);
    settings_backup_chrome_visibility_t visibility = {
        .header = s_reader_chrome_visible[0] ? 1 : 0,
        .footer = s_reader_chrome_visible[1] ? 1 : 0};
    uint32_t visibility_hash = backup_chrome_visibility_checksum(&visibility);
    for (unsigned i = 0; i < 4; ++i) visibility.checksum[i] = (uint8_t)(visibility_hash >> (8 * i));
    if (ok) ok = fwrite(&visibility, 1, sizeof(visibility), file) == sizeof(visibility);
    settings_backup_quick_v45_t quick_v45;
    backup_quick_project_v45(&s_quick_layout, &quick_v45);
    if (ok) ok = fwrite(&quick_v45, 1, sizeof(quick_v45), file) == sizeof(quick_v45);
    settings_backup_off_art_t off_art = {0};
    app_shutdown_wallpaper_t backup_art = s_off_art;
    if (!portable_format) {
        if (backup_art.style == APP_OFF_BOOK_COVER) backup_art.style = APP_OFF_SYSTEM;
        backup_art.cover_crop = 0;
    }
    off_art_encode(&backup_art, off_art.encoded);
    uint32_t off_hash = backup_off_art_checksum(&off_art);
    for (unsigned i = 0; i < 4; ++i) off_art.checksum[i] = (uint8_t)(off_hash >> (8u * i));
    if (ok) ok = fwrite(&off_art, 1, sizeof(off_art), file) == sizeof(off_art);
    backup_erase_secret(&wifi, sizeof(wifi));
    if (ok && portable_format) {
        settings_backup_portable_t portable;
        ok = backup_portable_capture(&portable, card.identity) == ESP_OK &&
            fwrite(&portable, 1, BACKUP_PORTABLE_BYTES, file) == BACKUP_PORTABLE_BYTES;
        backup_erase_secret(&portable, sizeof(portable));
    }
    if (ok && portable_format) {
        uint8_t selected = ui_language();
        uint8_t lang[2] = {selected, (uint8_t)(selected ^ 0xff)};
        ok = fwrite(lang, 1, sizeof(lang), file) == sizeof(lang);
    }
    if (ok && portable_format) {
        uint8_t gestures[2] = {s_gestures, (uint8_t)~s_gestures};
        ok = fwrite(gestures, 1, sizeof(gestures), file) == sizeof(gestures);
    }
    if (ok && portable_format) {
        uint8_t flags = (s_reader_volume_reverse ? 1u : 0u) | (s_reader_landscape_notice_muted ? 2u : 0u);
        uint8_t reader_flags[2] = {flags, (uint8_t)~flags};
        ok = fwrite(reader_flags, 1, sizeof(reader_flags), file) == sizeof(reader_flags);
    }
    if (ok && portable_format) {
        for (unsigned i = 0; i < EXTRA_KEYS && ok; ++i) {
            uint8_t pair[2] = {s_extra_keys[i], (uint8_t)~s_extra_keys[i]};
            ok = fwrite(pair, 1, sizeof(pair), file) == sizeof(pair);
        }
    }
    if (ok && portable_format) {
        uint8_t theme_bg[2] = {s_theme_bg, (uint8_t)~s_theme_bg};
        ok = fwrite(theme_bg, 1, sizeof(theme_bg), file) == sizeof(theme_bg);
    }
    if (ok && portable_format) {
        settings_backup_quick_t quick_v56 = {.layout = s_quick_layout};
        uint32_t quick_hash = backup_quick_checksum(&quick_v56);
        for (unsigned i = 0; i < 4; ++i) quick_v56.checksum[i] = (uint8_t)(quick_hash >> (8 * i));
        ok = fwrite(&quick_v56, 1, sizeof(quick_v56), file) == sizeof(quick_v56);
    }
    if (ok && portable_format) {
        const uint8_t value = s_power_double_lock;
        const uint8_t pair[2] = {value, (uint8_t)~value};
        ok = fwrite(pair, 1, sizeof(pair), file) == sizeof(pair);
    }
    if (ok && portable_format) {
        const uint8_t value = s_shelf_progress;
        const uint8_t pair[2] = {value, (uint8_t)~value};
        ok = fwrite(pair, 1, sizeof(pair), file) == sizeof(pair);
    }
    if (ok && portable_format) {
        const uint8_t value = app_home_stats_style();
        const uint8_t pair[2] = {value, (uint8_t)~value};
        ok = fwrite(pair, 1, sizeof(pair), file) == sizeof(pair);
    }
    if (ok && portable_format) {
        const uint8_t art_fast[4] = {s_lock_art_fast, (uint8_t)~s_lock_art_fast,
                                      s_off_art_fast, (uint8_t)~s_off_art_fast};
        ok = fwrite(art_fast, 1, sizeof(art_fast), file) == sizeof(art_fast);
    }
    if (ok && portable_format) {
        const uint8_t ink[2] = {s_book_text_ink, (uint8_t)~(uint8_t)s_book_text_ink};
        ok = fwrite(ink, 1, sizeof(ink), file) == sizeof(ink);
    }
    if (ok && portable_format) {
        const uint8_t auto_turn[2] = {s_reader_auto_turn_sec, (uint8_t)~s_reader_auto_turn_sec};
        ok = fwrite(auto_turn, 1, sizeof(auto_turn), file) == sizeof(auto_turn);
    }
    if (ok && portable_format) {
        const uint8_t value = app_home_reading_style();
        const uint8_t pair[2] = {value, (uint8_t)~value};
        ok = fwrite(pair, 1, sizeof(pair), file) == sizeof(pair);
    }
    // v65 按固定顺序追加五对档位与反码。/ V65 appends five level/complement pairs in wire order.
    for (int i = 0; ok && portable_format && i < BOOK_GUIDE_FIELDS; ++i) {
        const uint8_t pair[2] = {s_guide.level[i], (uint8_t)~s_guide.level[i]};
        ok = fwrite(pair, 1, sizeof(pair), file) == sizeof(pair);
    }
    // v67：时区编号和反码，不携带系统时钟。/ V67: zone ID and complement, never the clock.
    if (ok && portable_format) {
        const uint8_t zone = device_zone_current();
        const uint8_t pair[2] = {zone, (uint8_t)~zone};
        ok = fwrite(pair, 1, sizeof(pair), file) == sizeof(pair);
    }
    esp_err_t failure = ESP_FAIL;
    if (ok && portable_format) {
        esp_err_t journal = app_reading_journal_backup_write(file);
        if (journal == ESP_ERR_INVALID_STATE) failure = APP_BACKUP_INTERNAL_VOLUME;
        ok = journal == ESP_OK && book_folder_backup_write(file, card.identity) == ESP_OK;
    }
    if (ok) ok = book_history_backup_write(file, s_backup_bad_bookmark, sizeof(s_backup_bad_bookmark)) == ESP_OK;
    // 输出流错误或发布临时文件失败属于 TF；不能把源数据读取失败误报为卡满。
    // Only destination stream or publication failures implicate TF, not a failure to read source records.
    if (ferror(file)) { failure = APP_BACKUP_TF_WRITE; ok = false; }
    if (ok) {
        failure = APP_BACKUP_TF_WRITE;
        ok = fflush(file) == 0 && fsync(fileno(file)) == 0;
    }
    if (fclose(file) != 0) ok = false;
    bool rotated = false;
    if (ok && remove(BACKUP_PREVIOUS) != 0 && errno != ENOENT) ok = false;
    if (ok && rename(BACKUP_FILE, BACKUP_PREVIOUS) == 0) rotated = true;
    else if (ok && errno != ENOENT) ok = false;
    if (ok && rename(BACKUP_TEMP, BACKUP_FILE) != 0) ok = false;
    if (!ok && rotated) (void)rename(BACKUP_PREVIOUS, BACKUP_FILE);
    if (ok && rotated) (void)remove(BACKUP_PREVIOUS);
    if (!ok) { (void)remove(BACKUP_TEMP); return failure; }
    return ESP_OK;
}

esp_err_t app_settings_backup_save(void) {
    return settings_backup_save_file(true);
}

static bool backup_path_valid(const char *path, size_t capacity) {
    size_t len = strnlen(path, capacity);
    if (len == capacity) return false;
    if (!len) return true;
    if (strncmp(path, "/sdcard/", 8) || !path[8]) return false;
    for (size_t i = 8; i < len; ++i)
        if ((unsigned char)path[i] < 32 || path[i] == '\\' || path[i] == ':') return false;
    for (const char *part = path + 8; *part;) {
        const char *end = strchr(part, '/');
        size_t n = end ? (size_t)(end - part) : strlen(part);
        if (!n || (n == 1 && part[0] == '.') || (n == 2 && part[0] == '.' && part[1] == '.')) return false;
        if (!end) break;
        part = end + 1;
    }
    return true;
}

static bool backup_valid(const settings_backup_v1_t *backup) {
    const uint8_t *f = backup->flags;
    uint32_t checksum = 0;
    for (int i = 0; i < 4; ++i) checksum |= (uint32_t)backup->checksum[i] << (i * 8);
    const unsigned version = backup_version(backup);
    if (!version || checksum != backup_checksum(backup)) return false;
    // 旧本地 L=21 备份仍可能带 49..60 px 的边距；恢复时统一夹到 48。
    // Old local L=21 backups may carry a 49..60 px margin; restore clamps it to 48.
    const bool legacy_local_layout = version == 21 && backup->magic[7] == 'L';
    unsigned lock_style = version >= 49 ? f[BK_LOCK] & ~(BACKUP_LOCK_PROTOTYPE_BIT | BACKUP_LOCK_COVER_CROP_BIT) : f[BK_LOCK];
    if (version >= 66) lock_style &= ~BACKUP_LOCK_LANDSCAPE_BIT;
    if (f[BK_SLEEP] > APP_SLEEP_OFF || f[BK_PICKUP] > 1 ||
        f[BK_SYS_SIZE] < 100 || f[BK_SYS_SIZE] > 200 || f[BK_SYS_SIZE] % 10 ||
        f[BK_SYS_CONTRAST] < 100 || f[BK_SYS_CONTRAST] > 140 || f[BK_SYS_CONTRAST] % 10 ||
        lock_style > (version >= 49 ? APP_LOCK_STYLE_BOOK_COVER : version >= 40 ? APP_LOCK_STYLE_CLOCK : version >= 38 ? 4 : 3) || f[BK_BOOK_PX] < BOOK_READER_PX_MIN || f[BK_BOOK_PX] > BOOK_READER_PX_MAX ||
        f[BK_SHAKE] > (version >= 59 ? 2 : 1) || (f[BK_FULL_PAGES] != 0 && f[BK_FULL_PAGES] != 5 &&
                            f[BK_FULL_PAGES] != 10 && f[BK_FULL_PAGES] != 15 &&
                            f[BK_FULL_PAGES] != 30) ||
        f[BK_TURN] > 1 || f[BK_POWER_TURN] > 1 || f[BK_IMMERSIVE] > 1 ||
        f[BK_TRACKING] > (legacy_local_layout ? 4 : version>=20 ? APP_BOOK_TRACK_COUNT-1 : version==19 ? 20 : 4) || f[BK_READING_LINE] > (version >= 41 ? 7 : 2) ||
        f[BK_LINE_SPACING] < BOOK_READER_LINE_MIN || f[BK_LINE_SPACING] > BOOK_READER_LINE_MAX ||
        f[BK_MARGIN] > (legacy_local_layout ? 60 : 48) ||
        (version>=20 ?
         app_settings_book_paragraph_value(app_settings_book_paragraph_level(f[BK_PARAGRAPH])) != f[BK_PARAGRAPH] :
         f[BK_PARAGRAPH] > 75 || f[BK_PARAGRAPH] % 25) ||
        f[BK_SHELF] < 1 || (f[BK_SHELF] > (version >= 49 ? APP_SHELF_STYLE_NOTEPAD : 5) &&
                            f[BK_SHELF] != APP_SHELF_STYLE_CLEAN)) return false;
    if (strnlen(backup->books_dir, sizeof(backup->books_dir)) == sizeof(backup->books_dir) ||
        strnlen(backup->fonts_dir, sizeof(backup->fonts_dir)) == sizeof(backup->fonts_dir)) return false;
    return backup_path_valid(backup->font, sizeof(backup->font)) &&
           backup_path_valid(backup->system_font, sizeof(backup->system_font)) &&
           backup_path_valid(backup->wallpaper, sizeof(backup->wallpaper)) &&
           valid_media_dir(backup->books_dir) && valid_media_dir(backup->fonts_dir);
}

static bool backup_file_exists(const char *path, bool directory) {
    struct stat st;
    return stat(path, &st) == 0 && (directory ? S_ISDIR(st.st_mode) : S_ISREG(st.st_mode));
}

// 设置的编码只生成一次，预检与落盘以相同顺序消费；字符串借用已校验的恢复帧。/ Encode settings once for both passes; strings borrow the validated restore frame.
typedef struct { const char *key, *str; uint8_t u8; } restore_setting_t;
typedef struct { restore_setting_t *items; size_t count, capacity; } restore_settings_t;
static esp_err_t restore_add(restore_settings_t *plan, const char *key, const char *str, uint8_t u8) {
    if (plan->count == plan->capacity) {
        size_t cap = plan->capacity + 32;
        restore_setting_t *items = realloc(plan->items, cap * sizeof(*items));
        if (!items) return ESP_ERR_NO_MEM;
        plan->items = items; plan->capacity = cap;
    }
    plan->items[plan->count++] = (restore_setting_t){key, str, u8};
    return ESP_OK;
}
// 只省略原先就缺失且开机语义相同的键；已有值即使要恢复默认也必须覆盖。
// Omit only absent keys with the same boot default. Existing overrides must still be restored.
static bool restore_boot_default(const restore_setting_t *item) {
    const char *key = item->key;
    if (item->str) {
        if (!strcmp(key, NVS_KEY_BOOKS_DIR) || !strcmp(key, NVS_KEY_FONTS_DIR)) return true;
        if (!strcmp(key, NVS_KEY_DEVICE_NAME)) return !strcmp(item->str, DEFAULT_DEVICE_NAME);
        if (!strcmp(key, NVS_KEY_QUICK_LAYOUT)) {
            char encoded[APP_QUICK_ITEM_COUNT + 2];
            app_quick_layout_t defaults = APP_QUICK_LAYOUT_DEFAULT;
            quick_layout_encode(&defaults, encoded); return !strcmp(item->str, encoded);
        }
        if (!strcmp(key, NVS_KEY_OFF_ART)) {
            char encoded[OFF_CONFIG_BYTES];
            off_art_encode(&(app_shutdown_wallpaper_t){.show_hint = 1}, encoded); return !strcmp(item->str, encoded);
        }
        return omit_empty_text(key, item->str);
    }
    for (int i = 0; i < BOOK_GUIDE_FIELDS; ++i)
        if (!strcmp(key, s_guide_keys[i])) return item->u8 == s_guide_defaults.level[i];
    static const struct { const char *key; uint8_t value; } defaults[] = {
        {NVS_KEY_TOUCH_DISABLED,0}, {NVS_KEY_HOLD_ACTION,APP_READER_KEY_HOME}, {NVS_KEY_DOUBLE_ACTION,APP_READER_KEY_NONE},
        {NVS_KEY_SLEEP,APP_SLEEP_DEEP}, {NVS_KEY_SHUTDOWN_MODE,APP_SHUTDOWN_LIGHT}, {NVS_KEY_AUTO_LOCK,5},
        {NVS_KEY_BLE_TURNER,0}, {NVS_KEY_HOLD_REFRESH,0}, {NVS_KEY_VERTICAL_TURN,0}, {NVS_KEY_VOLUME_TURN,0},
        {NVS_KEY_VOLUME_REVERSE,0}, {NVS_KEY_LANDSCAPE_NOTICE,0}, {NVS_KEY_SHAKE_TURN,0}, {NVS_KEY_AUTO_TURN,APP_READER_AUTO_TURN_DEFAULT_SEC},
        {NVS_KEY_CHROME_HEADER_H,APP_READER_HEADER_HEIGHT_DEFAULT}, {NVS_KEY_CHROME_FOOTER_H,APP_READER_FOOTER_HEIGHT_DEFAULT},
        {NVS_KEY_READER_PROGRESS,1}, {NVS_KEY_UP_ACTION,APP_READER_KEY_NONE}, {NVS_KEY_BOOK_FONTS,1}, {NVS_KEY_BOOK_VERTICAL,0},
        {NVS_KEY_BOOK_STYLES,1}, {NVS_KEY_BOOK_TEXT_INK,1}, {NVS_KEY_TICKET_BACKGROUND,APP_TICKET_BACKGROUND_TRANSPARENT}, {NVS_KEY_TOUCH_HAPTIC,1}, {NVS_KEY_HAPTIC_LEVEL,APP_HAPTIC_WEAK},
        {NVS_KEY_CELLULAR,0}, {NVS_KEY_NETWORK_ROUTE,NETWORK_ROUTE_AUTO}, {NVS_KEY_NETWORK_PRIORITY,NETWORK_AUTO_WIFI_FIRST},
        {NVS_KEY_HOME_FULL,0}, {NVS_KEY_WALLPAPER_MODE,APP_WALLPAPER_MODE_CROP}, {NVS_KEY_LOCK_ART_FAST,0}, {NVS_KEY_OFF_ART_FAST,0}, {NVS_KEY_MAIN_REFRESH,APP_MAIN_REFRESH_WATER},
        {NVS_KEY_HOME_COMPONENT,APP_HOME_FOLDER}, {NVS_KEY_HOME_GOAL,30}, {NVS_KEY_HIDE_IMAGES,0}, {NVS_KEY_SHELF_RECENT,0},
        {NVS_KEY_PICKUP,0}, {NVS_KEY_SYS_SIZE,120}, {NVS_KEY_SYS_CONTRAST,100}, {NVS_KEY_LOCK_STYLE,0}, {NVS_KEY_BOOK_PX,48},
        {NVS_KEY_READER_FULL,DISPLAY_REFRESH_READER_CLEANUP_DEFAULT}, {NVS_KEY_READER_TURN,0}, {NVS_KEY_POWER_TURN,0},
        {NVS_KEY_IMMERSIVE,0}, {NVS_KEY_STATUS,1}, {NVS_KEY_BOOK_TITLE_STYLE,APP_BOOK_TITLE_STYLE_DEFAULT}, {NVS_KEY_BOOK_TITLE_SIZE,APP_BOOK_TITLE_SIZE_DEFAULT},
        {NVS_KEY_BOOK_TRACK,192-APP_BOOK_TRACK_MIN}, {NVS_KEY_BOOK_INDENT,2}, {NVS_KEY_BOOK_INDENT_ADJUST,20}, {NVS_KEY_BOOK_WEIGHT,2},
        {NVS_KEY_BOOK_AA,1}, {NVS_KEY_BOOK_RULE,0}, {NVS_KEY_BOOK_RULE_TEXT,0}, {NVS_KEY_BOOK_RULE_OFFSET,4},
        {NVS_KEY_BOOK_LINE,BOOK_READER_LINE_DEFAULT}, {NVS_KEY_BOOK_MARGIN,24}, {NVS_KEY_BOOK_MARGIN_T,0}, {NVS_KEY_BOOK_MARGIN_B,0},
        {NVS_KEY_BOOK_PARA,50}, {NVS_KEY_SHELF_STYLE,2}, {NVS_KEY_GESTURES,GESTURES_DEFAULT}, {NVS_KEY_BOOKMARK_MODE,APP_BOOKMARK_MODE_FIT},
        {NVS_KEY_ZONE,ZONE_BEIJING}, {NVS_KEY_AUTO_TIME,1}, {NVS_KEY_AUTO_OTA,1}, {NVS_KEY_SHELF_TITLES,1}, {NVS_KEY_SHELF_PROGRESS,SHELF_PROGRESS_DEFAULT},
        {NVS_KEY_FRONTLIGHT_ON,0}, {NVS_KEY_FRONTLIGHT_BRI,40}, {NVS_KEY_FRONTLIGHT_CCT,50},
        {NVS_KEY_THEME_BG,0}
    };
    static const uint8_t key_defaults[] = {APP_READER_KEY_PREV, APP_READER_KEY_TOOLS, APP_READER_KEY_NEXT};
    for (unsigned i = 0; i < EXTRA_KEYS; ++i) if (!strcmp(key, s_extra_names[i])) return item->u8 == APP_READER_KEY_NONE;
    for (unsigned i = 0; i < 3; ++i) if (!strcmp(key, s_reader_key_names[i])) return item->u8 == key_defaults[i];
    for (unsigned i = 0; i < 6; ++i) if (!strcmp(key, s_reader_chrome_names[i])) return item->u8 == s_reader_chrome_defaults[i];
    for (size_t i = 0; i < sizeof(defaults)/sizeof(defaults[0]); ++i)
        if (!strcmp(key, defaults[i].key)) return item->u8 == defaults[i].value;
    return false;
}
static esp_err_t restore_compact(restore_settings_t *plan) {
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READONLY, &h);
    bool opened = err == ESP_OK;
    if (!opened && err != ESP_ERR_NVS_NOT_FOUND) return err;
    size_t kept = 0;
    for (size_t i = 0; i < plan->count; ++i) {
        if (restore_boot_default(&plan->items[i])) {
            nvs_type_t type;
            err = opened ? nvs_find_key(h, plan->items[i].key, &type) : ESP_ERR_NVS_NOT_FOUND;
            if (err == ESP_ERR_NVS_NOT_FOUND) continue;
            if (err != ESP_OK) { nvs_close(h); return err; }
        }
        plan->items[kept++] = plan->items[i];
    }
    plan->count = kept;
    if (opened) nvs_close(h);
    return ESP_OK;
}
static esp_err_t restore_settings_write(const restore_settings_t *plan, restore_nvs_t *image) {
    nvs_handle_t h = 0;
    esp_err_t err = image ? ESP_OK : settings_write_open(&h);
    if (err != ESP_OK) return err;
    for (size_t i = 0; i < plan->count && err == ESP_OK; ++i) {
        const restore_setting_t *item = &plan->items[i];
        if (item->str) err = write_text(h, image, item->key, item->str);
        else if (image) err = restore_nvs_write(image, NVS_NS, item->key, NVS_TYPE_U8, &item->u8, 1);
        else err = nvs_set_u8(h, item->key, item->u8);
    }
    if (!image) {
        if (err == ESP_OK) err = nvs_commit(h);
        settings_write_close(h);
    }
    return err;
}
static esp_err_t restore_tail(unsigned version, const settings_backup_portable_t *portable,
                              const char *identity, restore_nvs_t *image) {
    esp_err_t err = ESP_OK;
    for (unsigned lib = 0; version >= 50 && lib < 2 && err == ESP_OK; ++lib) {
        if (lib && (!identity[0] || strcmp(portable->card_identity, identity))) continue;
        uint32_t selected = 0;
        for (unsigned i = 0; i < 4; ++i) selected |= (uint32_t)portable->last_category[lib][i] << (8u * i);
        err = restore_category(lib ? identity : "builtin", selected, image);
    }
    if (err == ESP_OK) err = wifi_transfer_merge_profiles_backup(&portable->wifi, image);
    if (err == ESP_OK && version >= 48)
        err = app_weather_restore_preferences(portable->weather_auto_refresh, portable->weather_has_city, &portable->city, image);
    return err;
}
static esp_err_t restore_history_at(FILE *file, long pos, restore_nvs_t *image) {
    if (pos < 0) return ESP_OK;
    return fseek(file, pos, SEEK_SET) == 0 ? book_history_backup_restore(file, image) : ESP_FAIL;
}
static esp_err_t restore_rehearse(const restore_settings_t *plan, FILE *file, long history, bool history_first,
                                 unsigned version, const settings_backup_portable_t *portable, const char *identity) {
    restore_nvs_t *image = NULL;
    esp_err_t err = restore_nvs_clone(&image);
    if (err == ESP_OK && history_first) err = restore_history_at(file, history, image);
    if (err == ESP_OK) err = restore_settings_write(plan, image);
    if (err == ESP_OK && !history_first) err = restore_history_at(file, history, image);
    if (err == ESP_OK) err = restore_tail(version, portable, identity, image);
    restore_nvs_free(image);
    return err;
}

esp_err_t app_settings_backup_restore(void) {
    board_sd_info_t card;
    if (!backup_card_ready(&card)) return APP_RESTORE_NO_CARD;
    FILE *file = fopen(BACKUP_FILE, "rb");
    if (!file && errno == ENOENT) file = fopen(BACKUP_PREVIOUS, "rb");
    if (!file) return errno == ENOENT ? ESP_ERR_NOT_FOUND : ESP_FAIL;
    settings_backup_v1_t backup;
    bool ok = fread(&backup, 1, sizeof(backup), file) == sizeof(backup);
    unsigned version = ok ? backup_version(&backup) : 0;
    // 本地旧布局 L=21 把 18..21 用在 open_full/title_style/title_size/double_action，且没有 bookmark。
    // The old local L=21 layout used 18..21 for open_full/title_style/title_size/double_action and had no bookmark.
    const bool legacy_local_layout = ok && version == 21 && backup.magic[7] == 'L';
    settings_backup_hold_t hold = {.action = APP_READER_KEY_HOME};
    uint8_t indent = 2, rule_offset = 4, staged_shutdown = 0;
    settings_backup_indent_adjust_t adjust = {.encoded = 20};
    settings_backup_weight_t weight = {.encoded = 2};
    settings_backup_open_full_t open_full = {.open_full = 1};
    // 旧备份未含题头字段时仍恢复它原来的默认；只对未设置的本机初始应用新默认。
    // Backups without the heading record retain their historical default; only unset local devices use the new default.
    settings_backup_title_style_t title_style = {.style = APP_BOOK_TITLE_STYLE_PLAIN};
    settings_backup_title_size_t title_size = {.px = APP_BOOK_TITLE_SIZE_DEFAULT};
    settings_backup_double_t double_action = {.action = APP_READER_KEY_NONE};
    settings_backup_volume_t volume = {.on = 0};
    settings_backup_up_t up_action = {.action = APP_READER_KEY_NONE};
    settings_backup_book_fonts_t book_fonts = {.on = 1};
    settings_backup_book_vertical_t book_vertical = {.on = 0};
    settings_backup_shutdown_style_t shutdown_style = {.style = APP_SHUTDOWN_STAGED};
    settings_backup_haptic_t haptic = {.on = 1, .level = APP_HAPTIC_WEAK};
    settings_backup_margins_t margins = {0};
    settings_backup_shake_t shake = {.on = 0};
    settings_backup_home_regions_t regions = {0};
    settings_backup_progress_bar_t progress_bar = {.on = 1};
    settings_backup_book_styles_t book_styles = {.on = 1};
    settings_backup_touch_t touch_lock = {.on = 0};
    settings_backup_ticket_background_t ticket_background = {.on = APP_TICKET_BACKGROUND_TRANSPARENT};
    settings_backup_calendar_t calendar_style = {.on = APP_CALENDAR_ALMANAC};
    settings_backup_tap_t tap = {0};
    memcpy(tap.actions, s_reader_tap_defaults, sizeof(tap.actions));
    settings_backup_network_t network = {
        .cellular_enabled = s_cellular_enabled ? 1 : 0,
        .route = (uint8_t)s_network_route,
        .priority = (uint8_t)s_network_priority,
    };
    settings_backup_chrome_heights_t heights = {
        .header = APP_READER_HEADER_HEIGHT_DEFAULT, .footer = APP_READER_FOOTER_HEIGHT_DEFAULT};
    settings_backup_chrome_visibility_t visibility = {.header = 1, .footer = 1};
    settings_backup_quick_t quick = {.layout = APP_QUICK_LAYOUT_DEFAULT};
    settings_backup_off_art_t off_art = {0};
    app_shutdown_wallpaper_t restored_off_art = {.show_hint = 1};
    settings_backup_chrome_t chrome = {.items = {
        APP_READER_SLOT_TITLE, APP_READER_SLOT_CLOCK, APP_READER_SLOT_ICON_BATTERY,
        APP_READER_SLOT_CHAPTER, APP_READER_SLOT_BLANK, APP_READER_SLOT_PAGE_PROGRESS}};
    settings_backup_profile_t profile = {.device_name = DEFAULT_DEVICE_NAME};
    settings_backup_keys_t keys = {.actions = {APP_READER_KEY_PREV, APP_READER_KEY_TOOLS, APP_READER_KEY_NEXT}};
    settings_backup_wifi_t wifi = {0};
    bool has_wifi = false;
    settings_backup_portable_t portable = {0};
    settings_backup_background_t background = {0}, bookmark = {0};
    settings_backup_home_t home = {.component=APP_HOME_FOLDER, .minutes=30};
    app_main_refresh_mode_t main_refresh = APP_MAIN_REFRESH_WATER;
    if (ok && !memcmp(backup.magic, "PICOSET2", 8)) {
        uint8_t extension[5];
        ok = fread(extension, 1, sizeof(extension), file) == sizeof(extension);
        if (ok) {
            indent = extension[0];
            uint32_t stored = 0;
            for (int i = 0; i < 4; ++i) stored |= (uint32_t)extension[i + 1] << (i * 8);
            ok = indent <= 3 && stored == backup_indent_checksum(&backup, indent);
        }
    } else if (ok && !memcmp(backup.magic, "PICOSET3", 8)) {
        uint8_t extension[6];
        ok = fread(extension, 1, sizeof(extension), file) == sizeof(extension);
        if (ok) {
            indent = extension[0]; rule_offset = extension[1];
            uint32_t stored = 0;
            for (int i = 0; i < 4; ++i) stored |= (uint32_t)extension[i + 2] << (i * 8);
            ok = indent <= 3 && rule_offset <= 8 &&
                 stored == backup_rule_offset_checksum(&backup, indent, rule_offset);
        }
    } else if (ok && (version >= 4)) {
        uint8_t extension[7];
        ok = fread(extension, 1, sizeof(extension), file) == sizeof(extension);
        if (ok) {
            indent = extension[0]; rule_offset = extension[1]; staged_shutdown = extension[2];
            uint32_t stored = 0;
            for (int i = 0; i < 4; ++i) stored |= (uint32_t)extension[i + 3] << (i * 8);
            ok = indent <= 3 && rule_offset <= 8 && staged_shutdown <= ((version >= 9) ? 23 : !memcmp(backup.magic, "PICOSET8", 8) ? 7 : 1) &&
                 stored == backup_shutdown_checksum(&backup, indent, rule_offset, staged_shutdown);
        }
        if (ok && (version >= 5)) {
            ok = fread(&profile, 1, sizeof(profile), file) == sizeof(profile);
            if (ok) {
                uint32_t stored = 0;
                for (int i = 0; i < 4; ++i) stored |= (uint32_t)profile.checksum[i] << (i * 8);
                ok = stored == backup_profile_checksum(&backup, indent, rule_offset,
                                                        staged_shutdown, &profile) &&
                     strnlen(profile.device_name, sizeof(profile.device_name)) < sizeof(profile.device_name) &&
                     profile.device_name[0] &&
                     strnlen(profile.status_signature, sizeof(profile.status_signature)) < sizeof(profile.status_signature) &&
                     // 位6由当前版本保存壁纸显示方式；旧版本会忽略，v9 在校验扩展内保存主页刷新模式。/ Bit 6 stores wallpaper fit for this version; older versions ignore it, while v9 stores main mode in its checked extension.
                     backup_path_valid(profile.avatar, sizeof(profile.avatar));
            }
        }
    }
    if (ok && (version >= 9)) main_refresh = (app_main_refresh_mode_t)(staged_shutdown >> 3);
    // 旧备份里的快刷（v9 的 1 或更早的位7）不再恢复，统一回落默认水波纹。
    // Fast refresh from older backups (1 in v9 or bit 7 earlier) no longer returns; it falls back to the water default.
    if (main_refresh != APP_MAIN_REFRESH_NORMAL && main_refresh != APP_MAIN_REFRESH_WATER)
        main_refresh = APP_MAIN_REFRESH_WATER;
    if (ok && version >= 10)
        ok = fread(&keys, 1, sizeof(keys), file) == sizeof(keys) && backup_keys_valid(&keys);
    if (ok && version >= 11)
        ok = fread(&hold, 1, sizeof(hold), file) == sizeof(hold) && backup_hold_valid(&hold);
    if (ok && version >= 12)
        ok = fread(&adjust, 1, sizeof(adjust), file) == sizeof(adjust) && backup_indent_adjust_valid(&adjust);
    if (ok && version >= 13)
        ok = fread(&weight, 1, sizeof(weight), file) == sizeof(weight) && backup_weight_valid(&weight) && (version>=17 || weight.encoded<=4);
    long history_position = -1;
    has_wifi = ok && version >= 7;
    if (has_wifi) ok = fread(&wifi, 1, sizeof(wifi), file) == sizeof(wifi) && backup_wifi_valid(&wifi);
    if (ok && version >= 14) ok = fread(&background, 1, sizeof(background), file) == sizeof(background) &&
        backup_background_valid(&background, true) &&
        (app_settings_book_background_is_builtin(background.path) ||
         backup_path_valid(background.path, sizeof(background.path)));
    if (ok && version >= 16) ok = fread(&home, 1, sizeof(home), file) == sizeof(home) && backup_home_valid(&home);
    if (legacy_local_layout) {
        // 旧本地格式：18 open_full、19 title_style、20 title_size、21 double_action。
        // The old local layout: 18 open_full, 19 title_style, 20 title_size, 21 double_action.
        if (ok && version >= 18) ok = fread(&open_full, 1, sizeof(open_full), file) == sizeof(open_full) && backup_open_full_valid(&open_full);
        if (ok && version >= 19) ok = fread(&title_style, 1, sizeof(title_style), file) == sizeof(title_style) && backup_title_style_valid(&title_style);
        if (ok && version >= 20) ok = fread(&title_size, 1, sizeof(title_size), file) == sizeof(title_size) && backup_title_size_valid(&title_size);
        if (ok && version >= 21) ok = fread(&double_action, 1, sizeof(double_action), file) == sizeof(double_action) && backup_double_valid(&double_action);
    } else {
        // 上游/新格式：18 bookmark、21 open_full、22 title_style、23 title_size、24 double_action；25 音量键、26 上键、27 书内字体/竖排/关机方式。
        // Upstream/new layout: 18 bookmark, 21 open_full, 22 title_style, 23 title_size, 24 double_action; 25 volume, 26 up key, 27 book fonts/vertical/shutdown.
        if (ok && version >= 18) ok = fread(&bookmark, 1, sizeof(bookmark), file) == sizeof(bookmark) &&
            backup_background_valid(&bookmark, false) && backup_path_valid(bookmark.path, sizeof(bookmark.path));
        if (ok && version >= 21) ok = fread(&open_full, 1, sizeof(open_full), file) == sizeof(open_full) && backup_open_full_valid(&open_full);
        if (ok && version >= 22) ok = fread(&title_style, 1, sizeof(title_style), file) == sizeof(title_style) && backup_title_style_valid(&title_style);
        if (ok && version >= 23) ok = fread(&title_size, 1, sizeof(title_size), file) == sizeof(title_size) && backup_title_size_valid(&title_size);
        if (ok && version >= 24) ok = fread(&double_action, 1, sizeof(double_action), file) == sizeof(double_action) && backup_double_valid(&double_action);
    }
    if (ok && version >= 25) ok = fread(&volume, 1, sizeof(volume), file) == sizeof(volume) && backup_volume_valid(&volume);
    if (ok && version >= 26) ok = fread(&up_action, 1, sizeof(up_action), file) == sizeof(up_action) && backup_up_valid(&up_action);
    if (ok && version >= 27) ok = fread(&book_fonts, 1, sizeof(book_fonts), file) == sizeof(book_fonts) && backup_book_fonts_valid(&book_fonts);
    if (ok && version >= 27) ok = fread(&book_vertical, 1, sizeof(book_vertical), file) == sizeof(book_vertical) && backup_book_vertical_valid(&book_vertical);
    if (ok && version >= 27) ok = fread(&shutdown_style, 1, sizeof(shutdown_style), file) == sizeof(shutdown_style) && backup_shutdown_style_valid(&shutdown_style);
    if (ok && version >= 28) ok = fread(&haptic, 1, sizeof(haptic), file) == sizeof(haptic) && backup_haptic_valid(&haptic);
    if (ok && version >= 29) ok = fread(&margins, 1, sizeof(margins), file) == sizeof(margins) && backup_margins_valid(&margins);
    if (ok && version >= 30) ok = fread(&shake, 1, sizeof(shake), file) == sizeof(shake) && backup_shake_valid(&shake);
    if (ok && version >= 31) ok = fread(&chrome, 1, sizeof(chrome), file) == sizeof(chrome) && backup_chrome_valid(&chrome);
    if (ok && version >= 32) ok = fread(&heights, 1, sizeof(heights), file) == sizeof(heights) && backup_chrome_heights_valid(&heights);
    if (ok && version >= 33) ok = fread(&regions, 1, sizeof(regions), file) == sizeof(regions) && backup_home_regions_valid(&regions);
    if (ok && version >= 34) ok = fread(&progress_bar, 1, sizeof(progress_bar), file) == sizeof(progress_bar) && backup_progress_bar_valid(&progress_bar);
    if (ok && version >= 35) ok = fread(&book_styles, 1, sizeof(book_styles), file) == sizeof(book_styles) && backup_book_styles_valid(&book_styles);
    if (ok && version >= 36) ok = fread(&touch_lock, 1, sizeof(touch_lock), file) == sizeof(touch_lock) && backup_progress_bar_valid(&touch_lock);
    if (ok && version >= 37) ok = fread(&ticket_background, 1, sizeof(ticket_background), file) == sizeof(ticket_background) && backup_progress_bar_valid(&ticket_background);
    if (ok && version >= 38) ok = fread(&calendar_style, 1, sizeof(calendar_style), file) == sizeof(calendar_style) && backup_progress_bar_valid(&calendar_style);
    if (ok && version >= 39) ok = fread(&tap, 1, sizeof(tap), file) == sizeof(tap) && backup_tap_valid(&tap);
    if (ok && version >= 42) ok = fread(&network, 1, sizeof(network), file) == sizeof(network) && backup_network_valid(&network);
    if (ok && version >= 43) ok = fread(&visibility, 1, sizeof(visibility), file) == sizeof(visibility) && backup_chrome_visibility_valid(&visibility);
    if (ok && version >= 45) {
        settings_backup_quick_v45_t quick_v45 = {0};
        ok = fread(&quick_v45, 1, sizeof(quick_v45), file) == sizeof(quick_v45) &&
            backup_quick_v45_valid(&quick_v45, &quick.layout);
    }
    if (ok && version >= 46) ok = fread(&off_art, 1, sizeof(off_art), file) == sizeof(off_art) &&
        backup_off_art_valid(&off_art, &restored_off_art) &&
        (version >= 49 || (restored_off_art.style != APP_OFF_BOOK_COVER && off_art.encoded[1] >= '0' && off_art.encoded[1] <= '7')) &&
        (version >= 47 || (off_art.encoded[0] >= '0' && off_art.encoded[0] <= '2' &&
                           off_art.encoded[1] >= '0' && off_art.encoded[1] <= '1'));
    if (ok && version >= 48) ok = fread(&portable, 1, BACKUP_PORTABLE_BYTES, file) == BACKUP_PORTABLE_BYTES &&
        backup_portable_valid(&portable);
    uint8_t lang[2] = {0};
    if (ok && version >= 51) ok = fread(lang, 1, 2, file) == 2 && lang[0] < UI_LANG_COUNT && (lang[0] ^ lang[1]) == 255;
    uint8_t gestures[2] = {0};
    if (ok && version >= 52) ok = fread(gestures, 1, 2, file) == 2 && gestures[0] < 6 && (gestures[0] ^ gestures[1]) == 255;
    uint8_t reader_flags[2] = {0};
    if (ok && version >= 53) ok = fread(reader_flags, 1, 2, file) == 2 && reader_flags[0] < 4 && (reader_flags[0] ^ reader_flags[1]) == 255;
    uint8_t extra[EXTRA_KEYS] = EXTRA_DEFAULTS;
    for (unsigned i = 0; ok && version >= 54 && i < EXTRA_KEYS; ++i) {
        uint8_t pair[2];
        ok = fread(pair, 1, 2, file) == 2 && (pair[0] ^ pair[1]) == 255 && reader_key_binding_valid(i + 6, pair[0]);
        if (ok) extra[i] = pair[0];
    }
    uint8_t theme_bg[2] = {0, 0xFF};
    if (ok && version >= 55) ok = fread(theme_bg, 1, 2, file) == 2 && (theme_bg[0] ^ theme_bg[1]) == 255 &&
        (theme_bg[0] >> 5) <= 2u && (theme_bg[0] & 0x1Fu) < 24u;
    if (ok && version >= 56) ok = fread(&quick, 1, sizeof(quick), file) == sizeof(quick) && backup_quick_valid(&quick);
    uint8_t power_double_lock[2] = {0, 0xFF};
    if (ok && version >= 57) ok = fread(power_double_lock, 1, 2, file) == 2 &&
        (power_double_lock[0] ^ power_double_lock[1]) == 255 && power_double_lock[0] <= 1;
    uint8_t shelf_progress[2];
    if (ok && version >= 58) ok = fread(shelf_progress, 1, 2, file) == 2 &&
        (shelf_progress[0] ^ shelf_progress[1]) == 255 && shelf_progress[0] <= SHELF_PROGRESS_DEFAULT;
    uint8_t stats_style[2] = {0, 0xFF};
    if (ok && version >= 60) ok = fread(stats_style, 1, 2, file) == 2 &&
        (stats_style[0] ^ stats_style[1]) == 255 && stats_style[0] < 3u;
    uint8_t art_fast[4];
    if (ok && version >= 61) ok = fread(art_fast, 1, sizeof(art_fast), file) == sizeof(art_fast) &&
        (art_fast[0] ^ art_fast[1]) == 255 && !(art_fast[0] & ~LOCK_ART_FAST_MASK) &&
        (art_fast[2] ^ art_fast[3]) == 255 && !(art_fast[2] & ~OFF_ART_FAST_MASK);
    uint8_t ink[2];
    if (ok && version >= 62) ok = fread(ink, 1, sizeof(ink), file) == sizeof(ink) &&
        ink[0] <= 1 && (ink[0] ^ ink[1]) == 255;
    uint8_t auto_turn[2] = {APP_READER_AUTO_TURN_DEFAULT_SEC, (uint8_t)~(uint8_t)APP_READER_AUTO_TURN_DEFAULT_SEC};
    if (ok && version >= 63) ok = fread(auto_turn, 1, sizeof(auto_turn), file) == sizeof(auto_turn) &&
        reader_auto_turn_valid(auto_turn[0]) && (auto_turn[0] ^ auto_turn[1]) == 255;
    uint8_t reading_style[2] = {0, 0xFF};
    if (ok && version >= 64) ok = fread(reading_style, 1, sizeof(reading_style), file) == sizeof(reading_style) &&
        (reading_style[0] ^ reading_style[1]) == 255 && reading_style[0] < APP_HOME_READING_STYLE_COUNT;
    book_guide_t guide = BOOK_GUIDE_DEFAULT;
    for (int i = 0; ok && version >= 65 && i < BOOK_GUIDE_FIELDS; ++i) {
        uint8_t pair[2];
        ok = fread(pair, 1, sizeof(pair), file) == sizeof(pair) && pair[0] < BOOK_GUIDE_LEVELS &&
             (pair[0] ^ pair[1]) == 255;
        if (ok) guide.level[i] = pair[0];
    }
    uint8_t zone[2] = {0};
    if (ok && version >= 67) ok = fread(zone, 1, sizeof(zone), file) == sizeof(zone) &&
        (zone[0] ^ zone[1]) == 255 && device_zone_valid(zone[0]);
    bool needs_volume = false;
    long user_data_position = -1;
    if (ok && version >= 48) {
        user_data_position = ftell(file);
        ok = user_data_position >= 0 && app_reading_journal_backup_read(file, false, &needs_volume) == ESP_OK &&
            (version >= 50 ? book_folder_backup_read : book_collection_backup_read)(file, card.identity, false, &needs_volume) == ESP_OK;
    }
    if (version < 39) tap.mode = (profile.home_full_refresh & 32) ? APP_READER_TAP_VERTICAL : APP_READER_TAP_HORIZONTAL;
    // 旧备份没有本块：chrome 保持默认值并照常写回，与其他设置的恢复语义一致。
    // Older backups lack the block: chrome keeps its defaults and is written back like every other setting.
    bool has_history = ok && version >= 6;
    if (has_history) {
        history_position = ftell(file);
        ok = history_position >= 0 && book_history_backup_validate(file);
    } else if (ok) ok = fgetc(file) == EOF && !ferror(file);
    if (!ok || !backup_valid(&backup)) {
        fclose(file);
        backup_erase_secret(&wifi, sizeof(wifi)); backup_erase_secret(&portable, sizeof(portable));
        return ESP_ERR_INVALID_RESPONSE;
    }

    bool lock_cover_crop = version >= 49 && (backup.flags[BK_LOCK] & BACKUP_LOCK_COVER_CROP_BIT) != 0;
    bool clock_landscape = version >= 66 ? (backup.flags[BK_LOCK] & BACKUP_LOCK_LANDSCAPE_BIT) != 0
                                         : s_clock_landscape;
    backup.flags[BK_LOCK] &= ~(BACKUP_LOCK_PROTOTYPE_BIT | BACKUP_LOCK_COVER_CROP_BIT | BACKUP_LOCK_LANDSCAPE_BIT);

    if ((needs_volume || has_history) && book_store_prepare_or_init_blank() != ESP_OK) {
        fclose(file);
        backup_erase_secret(&wifi, sizeof(wifi));
        backup_erase_secret(&portable, sizeof(portable));
        return APP_RESTORE_INTERNAL_VOLUME;
    }
    if (version < 48 && has_wifi && wifi.credentials.configured) {
        portable.wifi.count = 1;
        portable.wifi.items[0] = wifi.credentials;
    }
    backup_erase_secret(&wifi, sizeof(wifi));
    // 所有校验完成后才折算旧全屏与动作，v44 直接使用独立显隐。
    // Migrate only after all original checksums pass; v44 already stores independent visibility.
    if (version < 44 && open_full.open_full) visibility.header = visibility.footer = 0;
    for (unsigned i = 0; i < 3; ++i) keys.actions[i] = reader_action_migrate(keys.actions[i]);
    hold.action = reader_action_migrate(hold.action);
    double_action.action = reader_action_migrate(double_action.action);
    up_action.action = reader_action_migrate(up_action.action);
    for (unsigned i = 0; i < APP_READER_TAP_CELLS; ++i) tap.actions[i] = reader_action_migrate(tap.actions[i]);

    if (legacy_local_layout) {
        // 旧本地字距是 0..4 档，对应 -4/-2/0/+2/+4；先还原实际像素再映射到 31 档索引。
        // Old local tracking was 0..4 for -4/-2/0/+2/+4; restore the pixel value, then map to the 31-step index.
        int px = (int)backup.flags[BK_TRACKING] * 2 - 4;
        if (px < APP_BOOK_TRACK_MIN) px = APP_BOOK_TRACK_MIN;
        if (px > APP_BOOK_TRACK_MAX) px = APP_BOOK_TRACK_MAX;
        backup.flags[BK_TRACKING] = (uint8_t)(px - APP_BOOK_TRACK_MIN);
    } else if (version < 20) {
        int px=version<19?(int)backup.flags[BK_TRACKING]*2-4:(int)backup.flags[BK_TRACKING]-4;
        if(px<APP_BOOK_TRACK_MIN)px=APP_BOOK_TRACK_MIN;
        if(px>APP_BOOK_TRACK_MAX)px=APP_BOOK_TRACK_MAX;
        backup.flags[BK_TRACKING]=(uint8_t)(px-APP_BOOK_TRACK_MIN);
    }
    backup.flags[BK_MARGIN] = backup.flags[BK_MARGIN] > 48 ? 48 : backup.flags[BK_MARGIN];
    // v29 之前只有单一边距：按旧横排语义恢复成左右同值、上下 0。
    // Before v29 there was one margin: restore it as equal left/right insets with zero top/bottom.
    if (version < 29) {
        margins.left = margins.right = backup.flags[BK_MARGIN];
        margins.top = margins.bottom = 0;
    }
    if (version < 15) backup.flags[BK_SHAKE] = 0; // 旧晃动标志不改变AA。/ Old shake flags never affect AA.
    // 已删除组件的备份仍可恢复，其余字段不受影响。/ Restore retired widget backups without rejecting other preferences.
    if (home.component == 3) home.component = APP_HOME_CLOCK;
    // The backup contains paths, not the corresponding font or image bytes.
    // 备份只含资源路径；资源已被删除时回退到安全的内建选项。
    if (backup.font[0] && !backup_file_exists(backup.font, false)) backup.font[0] = 0;
    if (backup.system_font[0] && !backup_file_exists(backup.system_font, false)) backup.system_font[0] = 0;
    if (backup.wallpaper[0] && !backup_file_exists(backup.wallpaper, false)) {
        backup.wallpaper[0] = 0;
        if (backup.flags[BK_LOCK] == 1) backup.flags[BK_LOCK] = 0;
    }
    if (!backup.wallpaper[0] && backup.flags[BK_LOCK] == 1) backup.flags[BK_LOCK] = 0;
    // 已移除的书架样式保留旧编号的读取兼容，恢复时改为默认亚克力。
    // Accept retired IDs from old backups and restore the default acrylic style.
    if (backup.flags[BK_SHELF] == 3 || backup.flags[BK_SHELF] == 4) backup.flags[BK_SHELF] = 2;
    if (profile.avatar[0] && !backup_file_exists(profile.avatar, false)) profile.avatar[0] = 0;
    migrate_device_name(profile.device_name, sizeof(profile.device_name));
    strlcpy(backup.books_dir, "/sdcard/books", sizeof(backup.books_dir));
    strlcpy(backup.fonts_dir, "/sdcard/fonts", sizeof(backup.fonts_dir));
    // v27 用独立块保存关机方式；旧备份仍按扩展 bit0 回落（仅浅睡降级为彻底关机）。
    // 「彻底断电」档已移除：备份里读到的旧值并入彻底关机，仅浅睡和定时档原样保留。
    // V27 keeps the shutdown style in its own block; older backups still read extension bit 0,
    // where light-only degrades to full off. The removed full-off style merges into full off from
    // any backup; light-only and timed styles survive as is.
    app_shutdown_style_t shutdown_mode = version >= 27 ? (app_shutdown_style_t)shutdown_style.style
        : ((staged_shutdown & 1) ? APP_SHUTDOWN_STAGED : APP_SHUTDOWN_FULL);
    if (shutdown_mode < APP_SHUTDOWN_LIGHT || shutdown_mode > APP_SHUTDOWN_LIGHT_60)
        shutdown_mode = APP_SHUTDOWN_STAGED;

    restore_settings_t plan = {0};
    esp_err_t err = ESP_OK;
#define PLAN_U8(key, value) restore_add(&plan, key, NULL, (uint8_t)(value))
#define PLAN_STR(key, value) restore_add(&plan, key, value, 0)
    bool touch_disabled = touch_lock.on && reader_touch_binding(keys.actions, hold.action,
        double_action.action, up_action.action, extra);
    err = PLAN_U8(NVS_KEY_TOUCH_DISABLED, touch_disabled ? 1 : 0);
#define BACKUP_SET_U8(key, index) do { if (err == ESP_OK) err = PLAN_U8(key, backup.flags[index]); } while (0)
#define BACKUP_SET_STR(key, value) do { if (err == ESP_OK) err = PLAN_STR(key, value); } while (0)
    for (unsigned i = 0; i < 3 && err == ESP_OK; ++i) err = PLAN_U8(s_reader_key_names[i], keys.actions[i]);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_HOLD_ACTION, hold.action);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_DOUBLE_ACTION, double_action.action);
    BACKUP_SET_U8(NVS_KEY_SLEEP, BK_SLEEP);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_SHUTDOWN_MODE, (uint8_t)shutdown_mode);
    uint8_t idle_values[] = {0, 1, 5, 10};
    uint8_t idle_minutes = idle_values[(staged_shutdown >> 1) & 3];
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_AUTO_LOCK, idle_minutes);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_BLE_TURNER, (profile.home_full_refresh & 8) != 0);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_HOLD_REFRESH, (profile.home_full_refresh & 16) != 0);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_VERTICAL_TURN, tap.mode == APP_READER_TAP_VERTICAL);
    char tap_encoded[11];
    reader_tap_encode(tap_encoded, tap.mode, tap.actions);
    if (err == ESP_OK) err = PLAN_STR(NVS_KEY_TAP_CONFIG, tap_encoded);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_VOLUME_TURN, volume.on);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_SHAKE_TURN, shake.on);
    for (unsigned i = 0; i < 6 && err == ESP_OK; ++i)
        err = PLAN_U8(s_reader_chrome_names[i], chrome.items[i]);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_CHROME_HEADER_H, heights.header);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_CHROME_FOOTER_H, heights.footer);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_CHROME_VISIBLE, visibility.header | (visibility.footer << 1));
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_READER_PROGRESS, progress_bar.on);
    if (err == ESP_OK && version >= 33) err = PLAN_U8("home_regions", regions.value);
    for (unsigned i = 0; i < EXTRA_KEYS && err == ESP_OK; ++i) err = PLAN_U8(s_extra_names[i], extra[i]);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_UP_ACTION, up_action.action);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_BOOK_FONTS, book_fonts.on);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_BOOK_VERTICAL, book_vertical.on);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_BOOK_STYLES, book_styles.on);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_TICKET_BACKGROUND, ticket_background.on);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_TOUCH_HAPTIC, haptic.on);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_HAPTIC_LEVEL, haptic.level);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_CELLULAR, network.cellular_enabled);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_NETWORK_ROUTE, network.route);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_NETWORK_PRIORITY, network.priority);
    char quick_encoded[APP_QUICK_ITEM_COUNT + 2];
    quick_layout_encode(&quick.layout, quick_encoded);
    if (err == ESP_OK) err = PLAN_STR(NVS_KEY_QUICK_LAYOUT, quick_encoded);

    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_HOME_FULL, profile.home_full_refresh & 1);
    // v41 才定义 profile bit6 为壁纸显示方式；更早版本的同一位属于已撤下实验，必须回落裁剪。
    // v41 defines profile bit 6 as wallpaper fit; earlier backups used it for a retired experiment and must crop.
    app_wallpaper_mode_t restored_wallpaper_mode = version >= 41 && (profile.home_full_refresh & 64)
        ? APP_WALLPAPER_MODE_FIT : APP_WALLPAPER_MODE_CROP;
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_WALLPAPER_MODE, restored_wallpaper_mode);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_MAIN_REFRESH, (uint8_t)main_refresh);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_HOME_COMPONENT, home.component);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_HOME_GOAL, home.minutes);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_HIDE_IMAGES, (profile.home_full_refresh & 2) != 0);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_SHELF_RECENT, (profile.home_full_refresh & 4) != 0);
    if (err == ESP_OK) err = PLAN_STR(NVS_KEY_DEVICE_NAME, profile.device_name);
    if (err == ESP_OK) err = PLAN_STR(NVS_KEY_AVATAR, profile.avatar);
    if (err == ESP_OK) err = PLAN_STR(NVS_KEY_STATUS_SIGNATURE, profile.status_signature);
    BACKUP_SET_U8(NVS_KEY_PICKUP, BK_PICKUP);
    BACKUP_SET_U8(NVS_KEY_SYS_SIZE, BK_SYS_SIZE);
    BACKUP_SET_U8(NVS_KEY_SYS_CONTRAST, BK_SYS_CONTRAST);
    BACKUP_SET_U8(NVS_KEY_BOOK_PX, BK_BOOK_PX);

    BACKUP_SET_U8(NVS_KEY_READER_FULL, BK_FULL_PAGES);
    BACKUP_SET_U8(NVS_KEY_READER_TURN, BK_TURN);
    BACKUP_SET_U8(NVS_KEY_POWER_TURN, BK_POWER_TURN);
    // 旧槽位写旧键，状态栏新键按位取反；两键都落盘，升级/降级双向一致。/ Write the legacy
    // key from the legacy slot and the inverted status-bar key; both stay in sync across
    // upgrades and downgrades.
    BACKUP_SET_U8(NVS_KEY_IMMERSIVE, BK_IMMERSIVE);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_STATUS, backup.flags[BK_IMMERSIVE] ? 0 : 1);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_BOOK_TITLE_STYLE, title_style.style);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_BOOK_TITLE_SIZE, title_size.px);
    // 新编码：192..222 对应 -15..+15 px，兼容旧的 0..4 档与 128..148 中间格式。
    // New encoding: 192..222 maps -15..+15 px, alongside the legacy 0..4 and 128..148 forms.
    if(err==ESP_OK)err=PLAN_U8(NVS_KEY_BOOK_TRACK,192+backup.flags[BK_TRACKING]);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_BOOK_INDENT, indent);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_BOOK_INDENT_ADJUST, adjust.encoded);
    int fine_weight=weight.encoded<=4?((int)weight.encoded-2)*APP_BOOK_WEIGHT_SUBSTEPS:(int)weight.encoded-128-APP_BOOK_WEIGHT_FINE_MAX;
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_BOOK_WEIGHT, fine_weight/APP_BOOK_WEIGHT_SUBSTEPS+2);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_BOOK_WEIGHT_FINE, fine_weight+APP_BOOK_WEIGHT_FINE_MAX);
    const app_book_antialias_t antialias = backup.flags[BK_SHAKE] == 1 ? APP_BOOK_AA_OFF :
        backup.flags[BK_SHAKE] == 2 ? APP_BOOK_AA_WEAK : APP_BOOK_AA_STANDARD;
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_BOOK_AA, (uint8_t)antialias);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_BOOK_RULE, backup.flags[BK_READING_LINE] & 3);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_BOOK_RULE_TEXT, (backup.flags[BK_READING_LINE] & 4) ? 1 : 0);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_BOOK_RULE_OFFSET, rule_offset);
    BACKUP_SET_U8(NVS_KEY_BOOK_LINE, BK_LINE_SPACING);
    BACKUP_SET_U8(NVS_KEY_BOOK_MARGIN, BK_MARGIN);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_BOOK_MARGIN_L, margins.left);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_BOOK_MARGIN_R, margins.right);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_BOOK_MARGIN_T, margins.top);
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_BOOK_MARGIN_B, margins.bottom);
    BACKUP_SET_U8(NVS_KEY_BOOK_PARA, BK_PARAGRAPH);
    BACKUP_SET_U8(NVS_KEY_SHELF_STYLE, BK_SHELF);
    if (err == ESP_OK && version >= 67) err = PLAN_U8(NVS_KEY_ZONE, zone[0]);
    if (err == ESP_OK && version >= 52) err = PLAN_U8(NVS_KEY_GESTURES, gestures[0]);
    if (err == ESP_OK && version >= 55) err = PLAN_U8(NVS_KEY_THEME_BG, theme_bg[0]);
    if (err == ESP_OK && version >= 57) err = PLAN_U8(NVS_KEY_POWER_DBL_LOCK, power_double_lock[0]);
    if (err == ESP_OK && version >= 58) err = PLAN_U8(NVS_KEY_SHELF_PROGRESS, shelf_progress[0]);
    if (err == ESP_OK && version >= 60) err = PLAN_U8("stats_style", stats_style[0]);
    if (err == ESP_OK && version >= 62) err = PLAN_U8(NVS_KEY_BOOK_TEXT_INK, ink[0]);
    if (err == ESP_OK && version >= 63) err = PLAN_U8(NVS_KEY_AUTO_TURN, auto_turn[0]);
    for (int i = 0; err == ESP_OK && version >= 65 && i < BOOK_GUIDE_FIELDS; ++i)
        err = PLAN_U8(s_guide_keys[i], guide.level[i]);
    if (err == ESP_OK && version >= 64) err = PLAN_U8("reading_style", reading_style[0]);
    if (err == ESP_OK && version >= 61) err = PLAN_U8(NVS_KEY_LOCK_ART_FAST, art_fast[0]);
    if (err == ESP_OK && version >= 61) err = PLAN_U8(NVS_KEY_OFF_ART_FAST, art_fast[2]);
    if (err == ESP_OK && version >= 53) err = PLAN_U8(NVS_KEY_VOLUME_REVERSE, (reader_flags[0] & 1u) != 0);
    if (err == ESP_OK && version >= 53) err = PLAN_U8(NVS_KEY_LANDSCAPE_NOTICE, (reader_flags[0] & 2u) != 0);
    if (err == ESP_OK && version >= 51) err = PLAN_U8("setup_state", setup_state(lang[0], s_setup));
    if (err == ESP_OK) err = PLAN_U8(NVS_KEY_SHELF_V22, 1);
    if (background.path[0] && !app_settings_book_background_is_builtin(background.path) &&
        !backup_file_exists(background.path, false)) background.path[0] = 0;
    BACKUP_SET_STR(NVS_KEY_BOOK_BACKGROUND, background.path);
    BACKUP_SET_STR(NVS_KEY_FONT, backup.font);
    BACKUP_SET_STR(NVS_KEY_SYS_FONT, backup.system_font);
    if(bookmark.path[0] && !backup_file_exists(bookmark.path,false))bookmark.path[0]=0;
    if(!bookmark.path[0] && backup.flags[BK_LOCK]==3)backup.flags[BK_LOCK]=0;
    BACKUP_SET_STR(NVS_KEY_BOOKMARK, bookmark.path);
    if(err==ESP_OK)err=PLAN_U8(NVS_KEY_LOCK_STYLE,backup.flags[BK_LOCK]);
    if(err==ESP_OK)err=PLAN_U8(NVS_KEY_LOCK_FACE,lock_face_encode(backup.flags[BK_LOCK],calendar_style.on,lock_cover_crop,clock_landscape));
    BACKUP_SET_STR(NVS_KEY_WALLPAPER, backup.wallpaper);
    // 轮换依赖本卡目录，不把旧进度套在恢复的路径上。/ Never apply card-local progress to a restored wallpaper.
    BACKUP_SET_STR(NVS_KEY_ROTATION, "");
    char off_encoded[OFF_CONFIG_BYTES];
    off_art_encode(&restored_off_art, off_encoded);
    if (err == ESP_OK) err = PLAN_STR(NVS_KEY_OFF_ART, off_encoded);
    BACKUP_SET_STR(NVS_KEY_BOOKS_DIR, backup.books_dir);
    BACKUP_SET_STR(NVS_KEY_FONTS_DIR, backup.fonts_dir);
#undef BACKUP_SET_U8
#undef BACKUP_SET_STR
    if (version >= 48) {
        if (err == ESP_OK) err = PLAN_U8(NVS_KEY_BOOKMARK_MODE, portable.bookmark_mode);
        if (err == ESP_OK) err = PLAN_U8(NVS_KEY_AUTO_TIME, portable.auto_time);
        if (err == ESP_OK) err = PLAN_U8(NVS_KEY_AUTO_OTA, portable.auto_ota);
        if (err == ESP_OK) err = PLAN_U8(NVS_KEY_SHELF_TITLES, portable.shelf_titles);
        if (err == ESP_OK) err = PLAN_U8(NVS_KEY_FRONTLIGHT_ON, portable.frontlight_on);
        if (err == ESP_OK) err = PLAN_U8(NVS_KEY_FRONTLIGHT_BRI, portable.frontlight_brightness);
        if (err == ESP_OK) err = PLAN_U8(NVS_KEY_FRONTLIGHT_CCT, portable.frontlight_cct);
    }
#undef PLAN_U8
#undef PLAN_STR
    // 先生成稀疏写入清单，预检与落盘共用；只有备份包含替换历史时才试另一种顺序。
    // Rehearse and replay the same sparse plan; retry in a different order only for replacement histories.
    bool guarded = err == ESP_OK && epd_flash_begin();
    bool history_first = false;
    if (err == ESP_OK && !guarded) err = ESP_ERR_INVALID_STATE;
    if (err == ESP_OK) err = restore_compact(&plan);
    if (err == ESP_OK) {
        err = restore_rehearse(&plan, file, history_position, false, version, &portable, card.identity);
        if (err == ESP_ERR_NVS_NOT_ENOUGH_SPACE && has_history) {
            history_first = true;
            err = restore_rehearse(&plan, file, history_position, true, version, &portable, card.identity);
        }
    }
    // 内部 FAT 满时须在写任何实时配置前失败；暂存区不参与正常读取。
    // Fail on insufficient FAT space before writing any live settings; readers ignore staging.
    if (err == ESP_OK && has_history) {
        err = fseek(file,history_position,SEEK_SET) ? ESP_FAIL : book_history_backup_stage(file);
    }
    if (err == ESP_OK && history_first) err = restore_history_at(file, history_position, NULL);
    if (err == ESP_OK) err = restore_settings_write(&plan, NULL);
    free(plan.items);
    if (err != ESP_OK) goto finish_restore;

    if (version >= 48) {
        s_bookmark_mode = (app_bookmark_mode_t)portable.bookmark_mode;
        s_auto_time_sync = portable.auto_time;
        s_auto_ota = portable.auto_ota;
        s_shelf_titles = portable.shelf_titles;
        s_frontlight_on = portable.frontlight_on;
        s_frontlight_brightness = portable.frontlight_brightness;
        s_frontlight_cct = portable.frontlight_cct;
    }
    if (version >= 52) s_gestures = gestures[0];
    if (version >= 55) s_theme_bg = theme_bg[0];
    if (version >= 57) s_power_double_lock = power_double_lock[0] != 0;
    if (version >= 58) s_shelf_progress = shelf_progress[0];
    if (version >= 60) app_home_stats_style_apply(stats_style[0]);
    if (version >= 62) s_book_text_ink = ink[0] != 0;
    if (version >= 63) s_reader_auto_turn_sec = auto_turn[0];
    if (version >= 67) device_zone_apply(zone[0]);
    if (version >= 65) s_guide = guide;
    if (version >= 64) app_home_reading_style_apply(reading_style[0]);
    if (version >= 61) {
        s_lock_art_fast = art_fast[0];
        s_off_art_fast = art_fast[2];
    }
    if (version >= 53) {
        s_reader_volume_reverse = (reader_flags[0] & 1u) != 0;
        s_reader_landscape_notice_muted = (reader_flags[0] & 2u) != 0;
    }
    if (version >= 51) s_language = lang[0];
    if (version >= 33) app_home_components_apply(regions.value);
    memcpy(s_reader_keys, keys.actions, sizeof(s_reader_keys));
    s_reader_hold_action = hold.action;
    s_reader_double_action = double_action.action;
    memcpy(s_reader_chrome, chrome.items, sizeof(s_reader_chrome));
    s_reader_chrome_heights[0] = heights.header;
    s_reader_chrome_heights[1] = heights.footer;
    s_reader_chrome_visible[0] = visibility.header != 0;
    s_reader_chrome_visible[1] = visibility.footer != 0;
    s_quick_layout = quick.layout;
    s_reader_progress_bar = progress_bar.on != 0;
    s_book_weight = fine_weight/APP_BOOK_WEIGHT_SUBSTEPS+2;
    s_book_weight_fine = fine_weight;
    s_book_antialias = antialias;
    const uint8_t *f = backup.flags;
    s_sleep = (app_sleep_mode_t)f[BK_SLEEP];
    s_shutdown_style = shutdown_mode;
    s_book_fonts = book_fonts.on != 0;
    s_book_vertical = book_vertical.on != 0;
    s_book_styles = book_styles.on != 0;
    s_touch_haptics = haptic.on != 0;
    s_haptic_intensity = haptic.level;
    haptics_set_enabled(s_touch_haptics);
    haptics_set_intensity(s_haptic_intensity);
    s_auto_lock_minutes = idle_minutes;
    s_ble_turner = (profile.home_full_refresh & 8) != 0;
    s_reader_hold_refresh = (profile.home_full_refresh & 16) != 0;
    s_reader_tap_mode = (app_reader_tap_mode_t)tap.mode;
    s_reader_vertical_turn = s_reader_tap_mode == APP_READER_TAP_VERTICAL;
    memcpy(s_reader_tap_actions, tap.actions, sizeof(s_reader_tap_actions));
    s_home_full_refresh = (profile.home_full_refresh & 1) != 0;
    s_wallpaper_mode = restored_wallpaper_mode;
    s_rotation = WALL_ROTATION_DEFAULT;
    s_off_art = restored_off_art;
    s_main_refresh = main_refresh;
    s_reader_hide_images = (profile.home_full_refresh & 2) != 0;
    s_shelf_sort_mode = (profile.home_full_refresh & 4) != 0 ? APP_SHELF_SORT_RECENT : APP_SHELF_SORT_NAME;
    strlcpy(s_device_name, profile.device_name, sizeof(s_device_name));
    strlcpy(s_avatar, profile.avatar, sizeof(s_avatar));
    strlcpy(s_status_signature, profile.status_signature, sizeof(s_status_signature));
    s_pickup_wake = f[BK_PICKUP];
    s_system_size = f[BK_SYS_SIZE];
    s_system_contrast = f[BK_SYS_CONTRAST];
    s_lock_style = f[BK_LOCK];
    s_lock_cover_crop = lock_cover_crop;
    s_clock_landscape = clock_landscape;
    s_ticket_background = (app_ticket_background_t)ticket_background.on;
    s_calendar_style = (app_calendar_style_t)calendar_style.on;
    s_book_px = f[BK_BOOK_PX];

    s_reader_full_pages = f[BK_FULL_PAGES];
    s_reader_turn_effect = f[BK_TURN];
    s_reader_power_turn = f[BK_POWER_TURN];
    s_reader_volume_turn = volume.on != 0;
    s_reader_shake_turn = shake.on != 0;
    s_reader_touch_disabled = touch_disabled;
    memcpy(s_extra_keys, extra, sizeof(extra));
    s_reader_up_action = up_action.action;
    s_reader_statusbar = f[BK_IMMERSIVE] == 0;
    s_book_title_style = title_style.style;
    s_book_title_size = title_size.px;
    s_book_tracking = f[BK_TRACKING];
    s_book_indent = indent;
    s_book_indent_adjust = adjust.encoded;
    s_book_reading_line = f[BK_READING_LINE] & 3;
    s_book_reading_line_follow_text = (f[BK_READING_LINE] & 4) != 0;
    s_book_rule_offset = rule_offset;
    s_book_line = f[BK_LINE_SPACING];
    s_book_margin_l = margins.left;
    s_book_margin_r = margins.right;
    s_book_margin_t = margins.top;
    s_book_margin_b = margins.bottom;
    s_book_para = f[BK_PARAGRAPH];
    s_shelf_style = f[BK_SHELF] == 1 ? APP_SHELF_STYLE_CLEAN : f[BK_SHELF];
    strlcpy(s_book_background, background.path, sizeof(s_book_background));
    s_home_component = (app_home_component_t)home.component;
    s_home_goal_minutes = home.minutes;
    s_cellular_enabled = network.cellular_enabled != 0;
    s_network_route = (network_route_t)network.route;
    s_network_priority = (network_auto_priority_t)network.priority;
    strlcpy(s_font, backup.font, sizeof(s_font));
    strlcpy(s_system_font, backup.system_font, sizeof(s_system_font));
    strlcpy(s_wallpaper, backup.wallpaper, sizeof(s_wallpaper));
    strlcpy(s_bookmark,bookmark.path,sizeof(s_bookmark));
    if (version >= 48) {
        err = fseek(file, user_data_position, SEEK_SET) == 0 ? app_reading_journal_backup_read(file, true, NULL) : ESP_FAIL;
        if (err == ESP_OK) err = (version >= 50 ? book_folder_backup_read : book_collection_backup_read)(file, card.identity, true, NULL);
    }
    if (err == ESP_OK && has_history && !history_first) err = restore_history_at(file, history_position, NULL);
    if (err == ESP_OK) err = restore_tail(version, &portable, card.identity, NULL);
finish_restore:
    if (guarded) epd_flash_end();
    if (fclose(file) != 0 && err == ESP_OK) err = ESP_FAIL;
    backup_erase_secret(&portable, sizeof(portable));
    return err;
}
