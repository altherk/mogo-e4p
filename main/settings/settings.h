/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * NVS 里的用户设置：睡眠档、字体路径、上次唤醒/开机原因、拿起唤醒开关。
 *
 * User settings in NVS: sleep mode, font path, last wake/boot reason,
 * pickup-wake switch.
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "../book/book_reading_line.h"
#include "../services/network_policy.h"
#include "../app/app_quick_items.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 默认深睡。浅睡：按键回原页；拿起唤醒默认关。软睡：SOFT_SLEEP 拉低 EN，再短按开机。关机：EN=0，长按开机。
/// Default is deep. Light: key returns to the page; pickup-wake defaults off. Soft sleep: SOFT_SLEEP drops EN, then a short press boots. Off: EN=0, long-press to boot.
typedef enum {
    APP_SLEEP_LIGHT = 0,
    APP_SLEEP_DEEP = 1,
    APP_SLEEP_OFF = 2,
} app_sleep_mode_t;

void app_settings_init(void);
/// 快捷栏显隐与顺序；保存失败时保留原值。/ Quick-bar visibility/order; a failed save retains the previous value.
const app_quick_layout_t *app_settings_quick_layout(void);
bool app_settings_set_quick_layout(const app_quick_layout_t *layout);
app_sleep_mode_t app_settings_sleep_mode(void);
void app_settings_set_sleep_mode(app_sleep_mode_t mode);
const char* app_sleep_mode_name(app_sleep_mode_t mode);
/// 锁屏睡眠方式，默认仅浅睡。彻底关机：显示独立关机画面后按原厂脉冲断电，长按电源键约 1 秒冷开机；仅浅睡：显示锁屏且不断电，按键/拿起返回原页面。
/// 电源菜单「关机」固定立即断电，与本设置无关。
/// APP_SHUTDOWN_FULL 是旧档位：仅为 NVS/备份兼容保留编号，读取时并入彻底关机，界面不再提供。
/// 定时档在每次锁屏浅睡开始后计时，唤醒取消本轮计时；到时彻底关机，长按电源键约 1 秒开机。
/// Lock sleep style, light-only by default. Full off: show independent shutdown art then pulse off (a one-second hold cold-boots); light-only keeps the lock until key/pickup wake.
/// The power menu's 关机 always powers off immediately and ignores this setting.
/// APP_SHUTDOWN_FULL is a legacy value kept for NVS/backup compatibility; loads merge into full off and the UI no longer offers it.
/// Timed styles count from each locked light-sleep entry; waking cancels that countdown. Expiry powers off fully, requiring a one-second power-key hold to boot.
typedef enum {
    /// 旧档位保留编号，读取时并入彻底关机。/ Legacy ID; loads merge into full off.
    APP_SHUTDOWN_FULL = 0,
    APP_SHUTDOWN_STAGED = 1,
    APP_SHUTDOWN_LIGHT = 2,
    APP_SHUTDOWN_LIGHT_10 = 3,
    APP_SHUTDOWN_LIGHT_30 = 4,
    APP_SHUTDOWN_LIGHT_60 = 5,
} app_shutdown_style_t;
app_shutdown_style_t app_settings_shutdown_style(void);
void app_settings_set_shutdown_style(app_shutdown_style_t style);
/// 定时浅睡分钟数；非定时档返回 0。/ Timed light-sleep minutes; zero for untimed styles.
uint8_t app_settings_shutdown_minutes(void);
/// 首页进入时强制全刷；默认关闭。/ Full refresh when entering Home; off by default.
bool app_settings_home_full_refresh(void);
void app_settings_set_home_full_refresh(bool enabled);
/// 触摸震动开关与强度（0 弱 / 1 中 / 2 强）；默认开启、弱档。
/// / Touch vibration switch and intensity (0 weak / 1 medium / 2 strong); on and weak by default.
bool app_settings_touch_haptics(void);
/// 手势操作开关。/ Gesture controls enabled.
bool app_settings_gestures(void);
/// 边缘宽度档位 0..2：窄、标准、宽。/ Edge preset 0..2: narrow, standard, wide.
unsigned app_settings_gesture_width(void);
/// 单侧起手区域的像素宽度。/ Pixel width of each edge zone.
int app_settings_gesture_edge_px(void);
/// 提交后才修改两项生效值。/ Publish both values only after a successful commit.
bool app_settings_set_gestures(bool enabled, unsigned width);
void app_settings_set_touch_haptics(bool on);
uint8_t app_settings_haptic_intensity(void);
void app_settings_set_haptic_intensity(uint8_t intensity);
/// 电量校准日志（串口 + TF 卡 batt.log），调试开关，默认关闭；设备本地设置，不进配置备份。
/// Battery calibration log (serial + TF batt.log), a debug switch that defaults off; it stays
/// device-local and is not part of config backups.
bool app_settings_batt_log(void);
void app_settings_set_batt_log(bool on);
/// 系统日志（TF 卡 /sdcard/logs/sys.log），用于定位重启、欠载、刷屏与字体故障；默认关闭，设备本地设置，不进配置备份。
/// System diagnostic log (/sdcard/logs/sys.log) for reboots, underruns, display and font issues;
/// defaults off, device-local, excluded from config backups.
bool app_settings_sys_log(void);
void app_settings_set_sys_log(bool on);
/// 已撤下的首页组件与目标，仅为旧 NVS/配置备份保留；首页不再使用。
/// Retired Home widget/goal fields kept for legacy NVS/profile compatibility; Home no longer consumes them.
typedef enum {
    APP_HOME_FOLDER = 0, APP_HOME_CLOCK = 1, APP_HOME_ASTERISK = 2,
    // 3为旧组件的保留编号，不能重排已有配置。/ ID 3 is retired; preserve existing persisted IDs.
    APP_HOME_MOON = 4, APP_HOME_KEHAI = 5, APP_HOME_DALI = 6, APP_HOME_CAT = 7, APP_HOME_HOUSE = 8, APP_HOME_COMPONENT_COUNT = 9
} app_home_component_t;
app_home_component_t app_settings_home_component(void);
esp_err_t app_settings_set_home_component(app_home_component_t component);
uint8_t app_settings_home_goal_minutes(void);
esp_err_t app_settings_set_home_goal_minutes(uint8_t minutes);
/// 主页刷新模式，只控制四个主页面；默认水波纹。/ Main-tab refresh mode; water ripple by default.
typedef enum {
    APP_MAIN_REFRESH_NORMAL = 0, ///< 普通灰阶 / Ordinary grayscale
    APP_MAIN_REFRESH_FAST = 1,   ///< 已撤下，仅为旧存档保留数值 / Retired; kept only for stored profiles
    APP_MAIN_REFRESH_WATER = 2,  ///< 水波纹灰阶 / Staggered grayscale
} app_main_refresh_mode_t;
app_main_refresh_mode_t app_settings_main_refresh_mode(void);
void app_settings_set_main_refresh_mode(app_main_refresh_mode_t mode);
/// 黑白渲染路径的开关；快刷撤下后恒为 false，仅保留内部判断。/ Monochrome path flag; always false now that fast refresh is retired.
bool app_settings_main_fast_refresh(void);
/// 无操作自动锁屏分钟数：0 关闭，1/5/10；默认 5 分钟。/ Idle lock timeout: off, 1/5/10; five minutes by default.
uint8_t app_settings_auto_lock_minutes(void);
void app_settings_set_auto_lock_minutes(uint8_t minutes);
/// 电源键双击锁屏与浅睡唤醒（默认关闭）。/ Double-click power to lock and wake from light sleep (default off).
bool app_settings_power_double_lock(void);
/// 保存双击锁屏偏好；失败时保留旧值。/ Save the double-click preference, keeping the old value on failure.
bool app_settings_set_power_double_lock(bool enabled);
/// 持久化时区，提交失败不改变当前时区。/ Persist the zone without changing live state on failure.
bool app_settings_set_zone(uint8_t id);
/// 自动对时开关（默认开）。开机/唤醒后距上次成功对时超过阈值才联网校时，深睡期间不可能对时。
/// Auto time sync, on by default. It goes online only when the last successful sync is older than
/// the interval, and only while the host runs; deep sleep cannot reach the network at all.
bool app_settings_auto_time_sync(void);
void app_settings_set_auto_time_sync(bool on);
/// 自动 OTA 检查默认开启；v48 起随配置备份。/ Automatic OTA checks default on and are included from backup v48.
bool app_settings_auto_ota(void);
void app_settings_set_auto_ota(bool on);
/// 4G 模组开关；统一固件按运行时能力决定是否生效，并与 Wi-Fi 互斥。
/// Cellular modem switch; effective only after runtime capability detection and mutually exclusive with Wi-Fi.
bool app_settings_cellular_enabled(void);
void app_settings_set_cellular_enabled(bool enabled);
/// 4G 模组能力是否已探测并持久化；能力是硬件事实，不随用户开关变化。
/// Whether 4G capability has been probed and persisted; this hardware fact is independent of the user switch.
bool app_settings_cellular_capability_known(void);
bool app_settings_cellular_capable(void);
void app_settings_set_cellular_capability(bool capable);

/// 业务联网路由；打开某个承载时会选择对应路由。
/// Business bearer preference; enabling a bearer selects the corresponding route.
network_route_t app_settings_network_route(void);
void app_settings_set_network_route(network_route_t route);
network_auto_priority_t app_settings_network_auto_priority(void);
void app_settings_set_network_auto_priority(network_auto_priority_t priority);

/// 上次成功对时的 UTC 秒与上次尝试的 UTC 秒（0 = 从未）。设备本地运行记录，不随设置备份迁移。
/// Last successful and last attempted sync in UTC seconds (zero means never). Device-local runtime
/// records; they deliberately stay out of the settings backup.
uint32_t app_settings_time_sync_last(void);
void app_settings_set_time_sync_last(uint32_t utc);
uint32_t app_settings_time_sync_attempt(void);
void app_settings_set_time_sync_attempt(uint32_t utc);
const char *app_settings_device_name(void);
void app_settings_set_device_name(const char *name);
const char *app_settings_avatar_path(void);
void app_settings_set_avatar_path(const char *path);
const char *app_settings_status_signature(void);
void app_settings_set_status_signature(const char *signature);
/// 空路径表示固件内建字体；非空为 SD 上的 TTF。首次启动默认 /sdcard/fonts/MiSans-Medium.ttf。
/// Empty path is the built-in font; non-empty is a TTF on the SD card. Defaults to MiSans on first boot.
const char* app_settings_font_path(void);
void app_settings_set_font_path(const char* path);
/// 词典卡片字体；空值表示跟随当前阅读字体。/ Dictionary card font; empty follows the current reader face.
const char* app_settings_dictionary_font_path(void);
void app_settings_set_dictionary_font_path(const char* path);
/// 系统界面字体；空值使用内建思源黑体并从 TF 卡补字。/ UI font; empty uses built-in Source Han Sans with SD fallback.
const char* app_settings_system_font_path(void);
void app_settings_set_system_font_path(const char* path);
/// 系统字号 100..200%，每档 10%。/ System UI size 100..200%, in 10% steps.
uint8_t app_settings_system_font_size(void);
void app_settings_set_system_font_size(uint8_t percent);
/// 系统界面灰阶对比度，100..140%。/ System UI grayscale contrast, 100..140%.
uint8_t app_settings_system_contrast(void);
void app_settings_set_system_contrast(uint8_t percent);
/// 锁屏样式和壁纸路径。/ Lock style and wallpaper image path.
/// 锁屏：0阅读票根、1壁纸、2书架拼贴、3透明书封、4日历、5简约时钟、6书籍封面。/ Lock: ticket (0), wallpaper (1), collage (2), transparent cover (3), calendar (4), clock (5), book cover (6).
enum { APP_LOCK_STYLE_CLOCK = 5, APP_LOCK_STYLE_BOOK_COVER = 6 };
uint8_t app_settings_lock_style(void);
void app_settings_set_lock_style(uint8_t style);
/// 待机封面是否居中裁剪铺满；旧配置默认完整显示。/ Whether standby covers center-crop to fill; older settings default to contain.
bool app_settings_lock_cover_crop(void);
/// 简约时钟方向独立保存，默认竖屏。/ Independently remembered clock orientation; portrait by default.
bool app_settings_clock_landscape(void);
typedef enum {
    APP_OFF_SYSTEM = 0, ///< 系统关机画面 / Built-in shutdown face
    APP_OFF_CUSTOM,     ///< 独立关机壁纸 / Independent shutdown wallpaper
    APP_OFF_TICKET = 3, ///< 阅读票根；编号2为已移除的留白 / Reading ticket; retired white uses ID 2
    APP_OFF_COLLAGE,    ///< 书架拼贴 / Library collage
    APP_OFF_CALENDAR,   ///< 日历 / Calendar
    APP_OFF_BOOK_COVER, ///< 书籍封面 / Book cover
} app_off_style_t;
typedef struct app_shutdown_wallpaper {
    uint8_t style;      ///< 关机样式 / Shutdown style
    uint8_t fit;        ///< 0裁剪、1完整显示 / Crop (0), contain (1)
    uint8_t show_hint;  ///< 非默认关机画面上的开机提示 / Boot hint over non-default shutdown art
    uint8_t slot;       ///< TF双槽之一 / SD cache slot
    uint8_t ticket_background; ///< 关机票根背景，独立记忆 / Independently remembered shutdown ticket background
    uint8_t calendar_style; ///< 关机日历版式，独立记忆 / Independently remembered shutdown calendar face
    uint8_t cover_crop; ///< 关机封面取景，独立于自定义图片 / Shutdown cover cropping, independent of custom images
    uint32_t image_id;  ///< 已保存像素身份 / Saved pixel identity
    char path[288];    ///< 原始图片路径，用于重新选择 / Original path for reselection
} app_shutdown_wallpaper_t;
/// 与浅睡锁屏独立；单键提交成功后才更新内存值。/ Independent from light-sleep art; publish only after a single-key commit.
const app_shutdown_wallpaper_t *app_settings_shutdown_wallpaper(void);
bool app_settings_shutdown_wallpaper_valid(const app_shutdown_wallpaper_t *value);
bool app_settings_set_shutdown_wallpaper(const app_shutdown_wallpaper_t *value);
/// 阅读票根背景独立记忆，默认透明；仅在持久化成功后更新。/ Remember ticket backgrounds independently; default transparent and publish only after persistence.
typedef enum {
    APP_TICKET_BACKGROUND_TRANSPARENT = 0,
    APP_TICKET_BACKGROUND_COVER = 1,
} app_ticket_background_t;
app_ticket_background_t app_settings_ticket_background(void);
bool app_settings_set_ticket_background(app_ticket_background_t background);
/// 日历子样式独立记忆；选择时与主样式原子保存。/ Remember the calendar variant; atomically persist it with the active style.
typedef enum {
    APP_CALENDAR_ALMANAC = 0,
    APP_CALENDAR_MONTH = 1,
} app_calendar_style_t;
app_calendar_style_t app_settings_calendar_style(void);
bool app_settings_set_calendar_style(app_calendar_style_t style);
const char* app_settings_bookmark_path(void);
void app_settings_set_bookmark_path(const char *path);
/// 透明书封显示方式：裁切填满或保持完整画布；默认完整显示。/ Transparent-cover fit: crop to fill or preserve the full canvas; fit by default.
typedef enum {
    APP_BOOKMARK_MODE_CROP = 0,
    APP_BOOKMARK_MODE_FIT = 1,
} app_bookmark_mode_t;
app_bookmark_mode_t app_settings_bookmark_mode(void);
bool app_settings_set_bookmark_mode(app_bookmark_mode_t mode);
const char* app_settings_wallpaper_path(void);
void app_settings_set_wallpaper_path(const char* path);
/// 壁纸显示方式：裁剪填满或保持原比例完整显示；默认裁剪填满。/ Wallpaper fit: crop to fill or preserve the full image; crop to fill by default.
typedef enum {
    APP_WALLPAPER_MODE_CROP = 0,
    APP_WALLPAPER_MODE_FIT = 1,
} app_wallpaper_mode_t;
app_wallpaper_mode_t app_settings_wallpaper_mode(void);
bool app_settings_set_wallpaper_mode(app_wallpaper_mode_t mode);
/// 该待机或关机样式是否允许另选速度。/ Whether this standby or shutdown style exposes a refresh choice.
bool app_settings_wallpaper_refresh_selectable(bool shutdown, uint8_t style);
/// 固定快速样式总返回 true；其余样式缺省为标准。/ Fixed-fast styles return true; configurable styles default to Standard.
bool app_settings_wallpaper_fast(bool shutdown, uint8_t style);
/// 独立保存待机/关机各样式偏好，不切换正在使用的壁纸。/ Persist each style independently without applying artwork.
bool app_settings_set_wallpaper_fast(bool shutdown, uint8_t style, bool fast);
/// 上次浅睡唤醒源（app_wake_source_t），掉电也保留。/ Last light-sleep wake source (app_wake_source_t); kept across power loss.
uint8_t app_settings_last_wake(void);
void app_settings_set_last_wake(uint8_t src);
/// 最近一次非 0 的 PMU wake_reason。STATUS 报 0 时用这个回显。/ Last non-zero PMU wake_reason. Used when STATUS reports 0.
uint8_t app_settings_last_boot(void);
void app_settings_set_last_boot(uint8_t reason);
/// 浅睡拿起唤醒。默认关；有加速度计也不会自动开。/ Light-sleep pickup wake. Defaults off; an accelerometer does not turn it on.
bool app_settings_pickup_wake(void);
void app_settings_set_pickup_wake(bool on);
/// 阅读默认字号，18..90，默认 48。/ Default reading size, 18..90, initially 48.
/// Reading stroke weight -2..2: thin, lighter, native, heavier, bold.
int8_t app_settings_book_weight(void);
#define APP_BOOK_WEIGHT_SUBSTEPS 16
#define APP_BOOK_WEIGHT_FINE_MAX 32
/// 一档为1/16像素，旧像素值继续兼容。/ One step is 1/16 pixel; legacy pixel values remain compatible.
int8_t app_settings_book_weight_fine(void);
bool app_settings_set_book_weight_fine(int8_t steps);
bool app_settings_set_book_weight(int8_t level);
/// 阅读抗锯齿档位，与既有 NVS 开关编码兼容。/ Reading AA modes retain legacy NVS switch values.
typedef enum {
    APP_BOOK_AA_OFF = 0, ///< 关闭 / Off
    APP_BOOK_AA_STANDARD = 1, ///< 标准（默认） / Standard (default)
    APP_BOOK_AA_WEAK = 2, ///< 弱 / Weak
} app_book_antialias_t;
app_book_antialias_t app_settings_book_antialias(void);
bool app_settings_set_book_antialias(app_book_antialias_t mode);
uint8_t app_settings_book_px(void);
/// 无效字号恢复 48。/ Invalid sizes fall back to 48.
void app_settings_set_book_px(uint8_t px);
/// 内置阅读背景标识（与 /sdcard/pictures/ 路径共用 bk_bg 键）。
/// Built-in reading-background identifiers sharing the bk_bg key with /sdcard/pictures/ paths.
#define APP_BOOK_BACKGROUND_BUILTIN_GRID "builtin:grid"
#define APP_BOOK_BACKGROUND_BUILTIN_DOTS "builtin:dots"
/// Reading backgrounds are built-in presets or images from /sdcard/pictures; empty means white.
bool app_settings_book_background_is_builtin(const char *path);
/// 校验白底、内置标识或图片目录路径，不访问文件。/ Validate white, built-in or Pictures paths without I/O.
bool app_settings_book_background_path_valid(const char *path);
const char *app_settings_book_background_path(void);
bool app_settings_set_book_background_path(const char *path);
/// 移动后的背景路径；移出图片目录时清除，写入失败保留原值。/ Relocate a background; clear outside Pictures, retain the old setting on write failure.
bool app_settings_relocate_book_background(const char *path);
/// 阅读时每 5/10/15/30 页全刷；0 关闭周期全刷，手动全刷仍可用。
/// Full-screen cleanup every 5/10/15/30 turns; 0 disables periodic cleanup only.
uint8_t app_settings_reader_full_pages(void);
void app_settings_set_reader_full_pages(uint8_t pages);
/// 阅读翻页效果：0默认，1采用PR17快速水波纹；沿用原设置值和默认效果。/ Reader turn effect: 0 default, 1 PR17 fast ripple; retain stored values and the default effect.
uint8_t app_settings_reader_turn_effect(void);
void app_settings_set_reader_turn_effect(uint8_t effect);
/// 阅读正文里短按电源键翻下一页；默认关闭。/ Short power press turns forward only in reader body; off by default.
bool app_settings_reader_power_turn(void);
void app_settings_set_reader_power_turn(bool on);
/// 阅读正文里用侧键音量键翻页：音量+上一页、音量-下一页；默认关闭。
/// Turn pages with the side volume keys in the reader body: up goes back, down forward; off by default.
bool app_settings_reader_volume_turn(void);
void app_settings_set_reader_volume_turn(bool on);
/// 音量键翻页反向：关闭时音量+上一页/音量-下一页，开启后音量+下一页/音量-上一页；默认关闭，保存失败保留原值。
/// Reverse volume-key turning: off maps up/down to previous/next, on swaps them; defaults off and retains the old value on failure.
bool app_settings_reader_volume_reverse(void);
bool app_settings_set_reader_volume_reverse(bool reversed);
/// 横屏阅读提示「今后不再提示」：默认关闭（每次切入横屏都提示），勾选并确认后持久化；保存失败保留原值。
/// Suppress the landscape reading notice ("don't show again"): defaults off so each portrait-to-landscape entry prompts; retains the old value on failure.
bool app_settings_reader_landscape_notice_muted(void);
bool app_settings_set_reader_landscape_notice_muted(bool muted);
/// 阅读正文里横向晃动翻页：左晃上一页、右晃下一页；默认关闭。
/// Shake the reader body horizontally to turn: left goes back, right forward; off by default.
bool app_settings_reader_shake_turn(void);
void app_settings_set_reader_shake_turn(bool on);
/// 阅读自动翻页间隔秒数（5/10/15/20/30，默认 10 秒）；启停状态仅本次阅读有效，退出阅读或锁屏自动停止。
/// Reader auto-turn interval in seconds (5/10/15/20/30, default 10); active state is session-only and stops on exit or lock.
#define APP_READER_AUTO_TURN_DEFAULT_SEC 10
uint8_t app_settings_reader_auto_turn_sec(void);
bool app_settings_set_reader_auto_turn_sec(uint8_t seconds);
/// 阅读页关闭屏幕触摸，保留底部三键；默认关闭，开启须已有触摸开关快捷键。
/// Disable reader screen touch while retaining the panel keys; off by default and requires a touch-toggle binding.
bool app_settings_reader_touch_disabled(void);
bool app_settings_reader_touch_toggle_bound(void);
/// 保存失败或缺少恢复快捷键时返回 false，保持原值。/ Keep the old value on persistence failure or a missing recovery binding.
bool app_settings_set_reader_touch_disabled(bool on);
/// 系统统一的已保存标注显示样式：高亮底色 / 文字下方划线。/ System-wide saved annotation style: highlight band or underline.
typedef enum {
    APP_ANNOTATION_STYLE_HIGHLIGHT = 0, ///< 高亮：文字浅灰底色 / Highlight: light-gray band behind the text
    APP_ANNOTATION_STYLE_UNDERLINE = 1, ///< 划线：文字下方划线 / Underline below the text
} app_annotation_style_t;
app_annotation_style_t app_settings_annotation_style(void);
/// 保存失败保持原值。/ Keep the old value on persistence failure.
bool app_settings_set_annotation_style(app_annotation_style_t style);
/// 阅读页顶部状态栏显隐；与页眉页脚分别控制。/ Reader status visibility is independent of header and footer.
bool app_settings_reader_statusbar(void);
void app_settings_set_reader_statusbar(bool on);
/// 阅读时跳过书内插图页；原图仍保留在 EPUB 中。/ Skip inline illustrations while reading without changing the EPUB.
bool app_settings_reader_hide_images(void);
void app_settings_set_reader_hide_images(bool on);
/// 使用书内自带 TTF（EPUB @font-face 或包内字体）；默认开启，关掉后正文回到系统字体。
/// Use embedded book TTFs (CSS @font-face or a packaged face); on by default. Turning it off
/// puts body text back on the system face.
bool app_settings_book_fonts(void);
void app_settings_set_book_fonts(bool on);
/// 竖排正文（自上而下成列、列序自右向左）；默认关闭，只影响正文排版与插图分页。
/// Vertical body text (columns run down, ordered right to left); off by default, and only the
/// body layout and illustration pagination are affected.
bool app_settings_book_vertical(void);
void app_settings_set_book_vertical(bool on);
/// 装饰题头按 6 px 调节，默认沿用 48 px；横排经典样式在 78 px 以上加高题头带。
/// Decorated headings step by 6 px from the historical 48 px default. Classic horizontal bands grow above 78 px.
#define APP_BOOK_TITLE_SIZE_MIN 36      ///< 最小章名 px / Smallest chapter-title px
#define APP_BOOK_TITLE_SIZE_MAX 108     ///< 最大章名 px / Largest chapter-title px
#define APP_BOOK_TITLE_SIZE_STEP 6      ///< 档位步长 / Step between levels
#define APP_BOOK_TITLE_SIZE_DEFAULT 48  ///< 历史尺寸，升级不变画面 / Historical size
/// 阅读页章节题头字号（章名 px）；越界值夹到最近一档，0 视为未设置并回到基准档。
/// Reader chapter heading size in chapter-title px; out-of-range values snap to the nearest level
/// and zero counts as unset and returns to the reference.
uint8_t app_settings_book_title_size(void);
void app_settings_set_book_title_size(uint8_t px);
/// 旧四档编号不变；只有从未保存样式的设备默认跟随原书。新增原书模式避免折叠语义标题前后的内容。
/// Preserve all four old values. The new default for unset preferences follows the book so semantic headings stay in flow.
typedef enum {
    APP_BOOK_TITLE_STYLE_EMBLEM, ///< 中央章徽：胶囊编号居中悬于章名上方 / Centred emblem
    APP_BOOK_TITLE_STYLE_FRAME,  ///< 边框索引：细框加左侧粗边 / Framed index
    APP_BOOK_TITLE_STYLE_MARK,   ///< 左锋题签：左侧竖线加左对齐文字 / Left mark
    APP_BOOK_TITLE_STYLE_PLAIN,  ///< 静页余白：编号、章名、细线居中 / Plain quiet page
    APP_BOOK_TITLE_STYLE_ORIGINAL, ///< 跟随原书标题 / Follow the book
    APP_BOOK_TITLE_STYLE_DIAMOND, ///< 菱形章徽：居中菱形与短横线 / Centered diamond between rules
    APP_BOOK_TITLE_STYLE_COUNT
} app_book_title_style_t;
#define APP_BOOK_TITLE_STYLE_DEFAULT APP_BOOK_TITLE_STYLE_ORIGINAL
/// 阅读页章节题头样式，越界值回落到默认。/ Reader chapter heading style; an out-of-range value falls back to the default.
uint8_t app_settings_book_title_style(void);
void app_settings_set_book_title_style(uint8_t style);
typedef enum {
    APP_READER_KEY_PREV, ///< 上一页 / Previous page
    APP_READER_KEY_NEXT, ///< 下一页 / Next page
    APP_READER_KEY_TOOLS, ///< 阅读工具栏 / Reader toolbar
    APP_READER_KEY_LEGACY_FULLSCREEN, ///< 旧编号3保留，载入时迁移为工具栏。/ Retired ID 3, migrated to tools on load.
    APP_READER_KEY_HOME, ///< 返回主页（本次开书来源） / Return to the opening origin
    APP_READER_KEY_REFRESH, ///< 手动全刷 / Manual full refresh
    APP_READER_KEY_NONE, ///< 不操作 / No action
    /// 本地测试固件把 7 存成已撤销的「返回」动作；保留占位，免得旧值在升级后被读成前光开关。
    /// Local test builds stored 7 for a withdrawn back action; keep it reserved so a stale
    /// value never turns into the frontlight toggle.
    APP_READER_KEY_LEGACY_BACK,
    APP_READER_KEY_FRONTLIGHT, ///< 开关前光 / Toggle the frontlight
    APP_READER_KEY_TOUCH, ///< 开关阅读触摸 / Toggle reader screen touch
    APP_READER_KEY_BACK, ///< 返回当前画面的上一级 / Unwind one visible layer
    APP_READER_KEY_PREV_CHAPTER, ///< 上一章 / Previous chapter
    APP_READER_KEY_NEXT_CHAPTER, ///< 下一章 / Next chapter
    APP_READER_KEY_BINDING_COUNT, ///< 实体按键的动作上限，不含九宫格专用项。/ Physical-key action limit, excluding grid-only actions.
    APP_READER_KEY_OPEN_TOC = APP_READER_KEY_BINDING_COUNT, ///< 打开目录 / Open the table of contents
    APP_READER_KEY_TOGGLE_BOOKMARK, ///< 仅九宫格：添加或取消当前页书签（编号 14）。/ Tap-grid only: toggle current-page bookmark (ID 14).
    APP_READER_KEY_SCREENSHOT, ///< 截屏（编号 15，按键控制与九宫格共用）。/ Screenshot (ID 15, shared by keys and tap grid).
    APP_READER_KEY_LOCK, ///< 仅实体上键（编号 16）：锁屏及待机唤醒。/ Physical Up only (ID 16): lock and wake from standby.
    APP_READER_KEY_NIGHT, ///< 夜间模式开关（编号 17，仅按键）。/ Night mode toggle (ID 17, keys only).
    APP_READER_KEY_HIGHLIGHT, ///< 划线模式（编号 18）：进入/退出滑动划线。/ Sweep highlight mode (ID 18).
    APP_READER_KEY_SHAKE, ///< 晃动翻页开关（编号 19，仅按键）：开关晃动翻页。/ Shake page-turn toggle (ID 19, keys only).
    APP_READER_KEY_COUNT
} app_reader_key_action_t;

typedef enum {
    APP_READER_TAP_HORIZONTAL,
    APP_READER_TAP_VERTICAL,
    APP_READER_TAP_GRID,
    APP_READER_TAP_SWIPE,
} app_reader_tap_mode_t;
#define APP_READER_TAP_CELLS 9
app_reader_tap_mode_t app_settings_reader_tap_mode(void);
app_reader_key_action_t app_settings_reader_tap_action(unsigned cell);
/// 八个正文动作；不包含按键专用的触摸开关和历史占位。/ Eight body actions, excluding key-only touch recovery and legacy values.
bool app_settings_reader_tap_action_valid(app_reader_key_action_t action);
/// 模式与九格一起原子保存；失败不改变当前配置。/ Atomically persist the mode and all nine cells, retaining the current configuration on failure.
bool app_settings_set_reader_tap_config(app_reader_tap_mode_t mode, const uint8_t actions[APP_READER_TAP_CELLS]);
typedef enum {
    APP_KEY_SINGLE, ///< 单击 / Single press
    APP_KEY_DOUBLE, ///< 双击 / Double press
    APP_KEY_HOLD,   ///< 长按 / Hold
    APP_KEY_GESTURES
} app_key_gesture_t;
#define APP_KEY_UP 3
/// 四键按左、中、右、上编号；手势互不覆盖。/ Bind gestures independently on Left, Middle, Right and Up.
app_reader_key_action_t app_settings_key_binding(unsigned key, app_key_gesture_t gesture);
/// 保存成功才更新映射。/ Publish a binding only after a successful commit.
bool app_settings_set_key_binding(unsigned key, app_key_gesture_t gesture, app_reader_key_action_t action);
/// 禁触时保留至少一个恢复绑定。/ Keep at least one recovery binding while touch is disabled.
bool app_settings_key_binding_allowed(unsigned key, app_key_gesture_t gesture, app_reader_key_action_t action);
/// 三个短按功能，0/1/2对应左/中/右；长按独立配置。/ Short actions indexed left/middle/right, with a separate hold action.
app_reader_key_action_t app_settings_reader_key_action(unsigned key);
/// 验证范围，关闭触摸期间不得移除最后一个恢复绑定；3为中键长按，4为中键双击，5为上键单击。
/// Validate ranges and retain the last recovery binding while touch is disabled; 3 is hold, 4 double press, 5 up key.
bool app_settings_reader_key_action_allowed(unsigned key, app_reader_key_action_t action);
/// 返回是否成功保存；失败不改变映射。/ Return successful persistence, leaving the mapping unchanged on failure.
bool app_settings_set_reader_key_action(unsigned key, app_reader_key_action_t action);
/// 中键长按，默认返回主页；与短按独立保存。/ Middle hold defaults to Home and persists independently.
app_reader_key_action_t app_settings_reader_hold_action(void);
bool app_settings_set_reader_hold_action(app_reader_key_action_t action);
/// 中键双击，默认不操作；绑定后单击需等双击窗口结束才生效。/ Middle double press defaults to no action; once bound, a single click waits for the double-press window.
app_reader_key_action_t app_settings_reader_double_action(void);
bool app_settings_set_reader_double_action(app_reader_key_action_t action);
/// 上键单击默认不操作；所有按键映射中的返回、返回主页、手动全刷和前光开关在普通页面全局生效。
/// The upper key defaults to no action; mapped Back, Home, full refresh and frontlight actions are global on ordinary pages.
app_reader_key_action_t app_settings_reader_up_action(void);
bool app_settings_set_reader_up_action(app_reader_key_action_t action);
/// 一次提交整套推荐设置，1为翻页，2为首页/工具栏/工具栏。/ Commit preset 1 (page turns) or 2 (Home/tools/tools) together.
void app_settings_set_reader_key_preset(unsigned preset);
/// 页眉/页脚槽位内容：两条信息条各分左/中/右三格，每格自选一项。
/// Header/footer slot content: each bar splits into left/center/right slots, each picking one item.
typedef enum {
    APP_READER_SLOT_BLANK,         ///< 不显示 / Nothing
    APP_READER_SLOT_TITLE,         ///< 书名 / Book title
    APP_READER_SLOT_CHAPTER,       ///< 章节名 / Chapter name
    APP_READER_SLOT_PAGE,          ///< 本章页码 x/y / Chapter page x/y
    APP_READER_SLOT_PAGE_PROGRESS, ///< 页码与全书进度 / Chapter page plus book progress
    APP_READER_SLOT_PERCENT,       ///< 全书进度百分比 / Whole-book progress percentage
    APP_READER_SLOT_CLOCK,         ///< 时间 HH:MM / Clock
    APP_READER_SLOT_BATTERY,       ///< 电量百分比 / Battery percentage
    APP_READER_SLOT_DATE,          ///< 日期与星期 / Date and weekday
    APP_READER_SLOT_ICON_BATTERY,  ///< 电量图标 / Battery icon
    APP_READER_SLOT_BATTERY_ICON,  ///< 电量百分比·电量图标 / Battery percentage and icon
    APP_READER_SLOT_COUNT
} app_reader_slot_item_t;
/// 槽位内容，bar 0=页眉 1=页脚，slot 0/1/2=左/中/右；越界回落「不显示」。
/// Slot item by bar (0 header, 1 footer) and slot (0/1/2 = left/center/right); out-of-range reads as blank.
app_reader_slot_item_t app_settings_reader_chrome_item(unsigned bar, unsigned slot);
/// 返回是否成功保存；失败不改变槽位。/ Return successful persistence, leaving the slot unchanged on failure.
bool app_settings_set_reader_chrome_item(unsigned bar, unsigned slot, app_reader_slot_item_t item);
/// 信息条高度，单位 px；bar 0=页眉、1=页脚，按 8px 调节并保持原默认布局。
/// Bar height in px; bar 0=header, 1=footer, in 8px steps with the original default geometry.
#define APP_READER_HEADER_HEIGHT_DEFAULT 80
#define APP_READER_HEADER_HEIGHT_MIN 40
#define APP_READER_HEADER_HEIGHT_MAX 144
#define APP_READER_FOOTER_HEIGHT_DEFAULT 57
#define APP_READER_FOOTER_HEIGHT_MIN 41
#define APP_READER_FOOTER_HEIGHT_MAX 121
#define APP_READER_CHROME_HEIGHT_STEP 8
uint8_t app_settings_reader_chrome_height(unsigned bar);
/// 同时保存两条高度；无效值或保存失败不改变内存。/ Save both heights; invalid values or failed writes leave memory unchanged.
bool app_settings_set_reader_chrome_heights(uint8_t header, uint8_t footer);
/// 页眉页脚独立显隐；bar 0=页眉、1=页脚。/ Independent header/footer visibility; bar 0=header, 1=footer.
bool app_settings_reader_chrome_visible(unsigned bar);
/// 同时保存两条显隐状态；保存失败不改变内存。/ Save both visibility states; failed writes leave memory unchanged.
bool app_settings_set_reader_chrome_visibility(bool header, bool footer);
/// 页脚内进度条，默认显示；关闭后回收预留带并重排。不控制隐藏页脚后的屏底细线。
/// In-footer progress, shown by default; disabling it reclaims its band and reflows. Does not control the bottom line shown with the footer hidden.
bool app_settings_reader_progress_bar(void);
/// 保存失败返回 false，保持原显示状态。/ Failed persistence returns false and keeps visibility unchanged.
bool app_settings_set_reader_progress_bar(bool on);
/// 六槽一次提交恢复默认布局：页眉 书名/时间/电量图标，页脚 章节名/空/页码·进度。
/// Restore all six slots to the default layout in one commit: header title/clock/battery icon,
/// footer chapter/blank/page·progress.
/// 同时恢复默认高度并显示页眉、页脚及进度条；保存失败返回 false，内存布局不变。
/// Also restore default heights and show both bars and progress; failure preserves the in-memory layout.
bool app_settings_set_reader_chrome_default(void);
/// 旧长按设置API保留用于历史备份兼容。/ Retained legacy hold APIs for historical backup compatibility.
bool app_settings_reader_hold_refresh(void);
void app_settings_set_reader_hold_refresh(bool on);
/// 上1/3与下2/3轻点分区；默认左右各半。/ Upper 1/3 and lower 2/3 tap regions; default horizontal halves.
bool app_settings_reader_vertical_turn(void);
void app_settings_set_reader_vertical_turn(bool on);
/// 书架排序偏好重启后保持（0 按名称、1 按最近阅读、2 按最近添加）。/ Persist the shelf sort mode across restarts (0 name, 1 recent read, 2 recent added).
enum {
    APP_SHELF_SORT_NAME = 0,
    APP_SHELF_SORT_RECENT = 1,
    APP_SHELF_SORT_ADDED = 2,
    APP_SHELF_SORT_COUNT = 3,
};
uint8_t app_settings_shelf_sort_mode(void);
void app_settings_set_shelf_sort_mode(uint8_t mode);
bool app_settings_shelf_recent_sort(void);
void app_settings_set_shelf_recent_sort(bool on);
/// 按只读书库身份保存稳定分类ID；未保存时返回UINT32_MAX（全部），v48 起按身份恢复。
/// Persist a stable category ID per read-only library identity; missing values return UINT32_MAX (all); v50 restores folder selection by identity.
uint32_t app_settings_shelf_category(const char *library);
bool app_settings_set_shelf_category(const char *library, uint32_t category);
/// 蓝牙翻页器：启用 BLE HID 主机，好让蓝牙翻页器连上并翻页；默认关闭。
/// 关掉会把整个 BLE 栈拆掉，把 NimBLE 占的内存还回去。
/// Bluetooth page-turner: bring up the BLE HID host so a remote can pair and turn pages; off
/// by default. Turning it off tears the whole stack down and returns NimBLE's memory.
bool app_settings_ble_turner(void);
void app_settings_set_ble_turner(bool on);
/// 前光：开关、亮度 1..100%、色温 0..100%（0 全暖，50 冷暖同开，100 全冷）。
/// v48 起作为用户偏好备份；只有支持前光的设备会应用。
/// Frontlight: on/off, brightness 1..100%, colour temperature 0..100% (0 warm only,
/// 50 both, 100 cool only). Backed up from v48; applied only on supported devices.
bool app_settings_frontlight_on(void);
void app_settings_set_frontlight_on(bool on);
uint8_t app_settings_frontlight_brightness(void);
void app_settings_set_frontlight_brightness(uint8_t percent);
uint8_t app_settings_frontlight_cct(void);
void app_settings_set_frontlight_cct(uint8_t percent);
/// 字间距默认0px，31档以0居中。/ Default 0px, centered among 31 tracking stops.
#define APP_BOOK_TRACK_MIN (-15)
#define APP_BOOK_TRACK_MAX 15
#define APP_BOOK_TRACK_COUNT (APP_BOOK_TRACK_MAX-APP_BOOK_TRACK_MIN+1)
/// 字间距索引0..30对应-15..+15px，每档1px。/ Tracking indices 0..30 map to -15..+15px, in 1px steps.
uint8_t app_settings_book_tracking(void);
void app_settings_set_book_tracking(uint8_t index);
/// 普通正文首行缩进 0..3 字，默认两字。/ First-line indent: 0..3 em, default 2.
uint8_t app_settings_book_indent(void);
void app_settings_set_book_indent(uint8_t em);
/// 正文首行缩进微调，-100..100像素，默认0；无缩进时不生效。/ First-line adjustment in pixels, -100..100 (default 0); ignored with no indent.
int8_t app_settings_book_indent_adjust(void);
void app_settings_set_book_indent_adjust(int8_t px);
/// 正文阅读线：0 无，1 虚线，2 点线，3 实线。/ Body reading guides: none, dashed, dotted or solid.
uint8_t app_settings_book_reading_line(void);
void app_settings_set_book_reading_line(uint8_t style);
/// 阅读线只跟随文字范围，默认关闭；随重启和备份保存。/ Limit guides to text spans; default off, persisted and backed up.
bool app_settings_book_reading_line_follow_text(void);
void app_settings_set_book_reading_line_follow_text(bool enabled);
/// 阅读线相对默认位置 -8..+8 像素，2 像素一步，默认 0。/ Guide offset in 2 px steps.
int8_t app_settings_book_reading_line_offset(void);
void app_settings_set_book_reading_line_offset(int8_t offset_px);
/// 获取日间墨色及虚线、点线的独立档位。/ Get daytime ink and independent dash/dot levels.
book_guide_t app_settings_guide_levels(void);
/// 保存单档，失败不更改运行值。/ Persist a single level, keeping live state intact on failure.
bool app_settings_set_guide_level(book_guide_field_t field, unsigned level);
/// 存储行高倍率 100..200，显示额外行距 0..100%。/ Store 100..200% pitch; display 0..100% extra leading.
uint8_t app_settings_book_line_spacing(void);
void app_settings_set_book_line_spacing(uint8_t percent);
/// 阅读页四向边距，左右 0..96 像素、上下 0..138 像素；界面按 6 像素一档。默认左/右 24、上/下 0。
/// Reader margins: left/right 0..96 px, top/bottom 0..138 px, 6 px per UI step; default 24/24/0/0.
uint8_t app_settings_book_margin_left(void);
void app_settings_set_book_margin_left(uint8_t px);
uint8_t app_settings_book_margin_right(void);
void app_settings_set_book_margin_right(uint8_t px);
uint8_t app_settings_book_margin_top(void);
void app_settings_set_book_margin_top(uint8_t px);
uint8_t app_settings_book_margin_bottom(void);
void app_settings_set_book_margin_bottom(uint8_t px);
/// 段距11档，25%居中，0..100%。/ Eleven paragraph-gap stops centered on 25%, spanning 0..100%.
#define APP_BOOK_PARAGRAPH_COUNT 11
uint8_t app_settings_book_paragraph_value(uint8_t level);
uint8_t app_settings_book_paragraph_level(uint8_t percent);
uint8_t app_settings_book_paragraph_spacing(void);
void app_settings_set_book_paragraph_spacing(uint8_t percent);
/// 书内样式默认开启；关闭后正文由阅读设置统一排版并忽略空白行，保留标题和图片。
/// Book styles default on; off uses reader typography and skips blank lines, retaining headings and images.
bool app_settings_book_styles(void);
/// 保存失败返回 false，内存不变。/ Failed persistence returns false without changing memory.
bool app_settings_set_book_styles(bool enabled);
/// 书内正文黑度优化默认开启，持久化失败保留原值。/ Darker authored text defaults on; keep the prior value on save failure.
bool app_settings_book_text_ink(void);
bool app_settings_set_book_text_ink(bool enabled);
/// 书架样式：2 亚克力、5 列表、6 便签本、7 无架九宫格；旧 1 迁移为 7，旧 3/4 回退 2。
/// Shelf styles: acrylic (2), list (5), notepad (6), clean grid (7); legacy 1 migrates to 7, 3/4 fall back to 2.
enum { APP_SHELF_STYLE_NOTEPAD = 6, APP_SHELF_STYLE_CLEAN = 7 };
uint8_t app_settings_shelf_style(void);
void app_settings_set_shelf_style(uint8_t style);
/// 无架九宫格与亚克力独立记忆封面下书名，默认开启；列表始终按原样绘制。
/// Clean grid and acrylic remember captions separately (on by default); list rendering is unchanged.
bool app_settings_shelf_show_titles(uint8_t style);
/// 不支持的样式或保存失败返回 false，不修改内存状态。/ Unsupported styles or failed saves leave state unchanged.
bool app_settings_set_shelf_show_titles(uint8_t style, bool show);
/// 无架九宫格与亚克力独立记忆封面进度显隐，默认开启；其他样式无封面角标。
/// Clean grid and acrylic remember cover progress visibility separately (on by default); other styles have no cover badge.
bool app_settings_shelf_show_cover_progress(uint8_t style);
/// 不支持的样式或保存失败返回 false，不修改内存状态。/ Unsupported styles or failed saves leave state unchanged.
bool app_settings_set_shelf_show_cover_progress(uint8_t style, bool show);
/// 固定 TF 根目录：/sdcard/books 与 /sdcard/fonts；旧配置/备份不能修改。/ Fixed TF roots, unaffected by legacy settings/backups.
const char* app_settings_books_dir(void);
const char* app_settings_fonts_dir(void);

/// 将设置、阅读记录和 WiFi 凭据保存到 TF 卡根目录；备份含明文密码，需妥善保管。
/// Save settings, reading records and WiFi credentials to TF root; keep the plaintext-secret backup private.
esp_err_t app_settings_backup_save(void);
/// 最近一次备份遇到的损坏书签文件名，否则为空。/ Corrupt bookmark filename from the last backup, or empty.
const char *app_settings_backup_bad_bookmark(void);
enum {
    APP_RESTORE_NO_CARD = -2,         ///< TF 未挂载 / TF not mounted
    APP_RESTORE_INTERNAL_VOLUME = -3, ///< 本次恢复需要的内部 FAT 不可用 / Required internal FAT unavailable for restore
    APP_BACKUP_INTERNAL_VOLUME = -4,  ///< 无法挂载机内卷或加载手账 / Internal volume or journal unavailable for export
    APP_BACKUP_TF_WRITE = -5          ///< TF 备份文件无法写入或发布 / Cannot write or publish the TF backup file
};
/// 校验备份后恢复 NVS；缺失的外部字体或壁纸回退到内建资源。
/// Validate before restoring NVS; missing external assets fall back safely.
esp_err_t app_settings_backup_restore(void);

/// 主页顶部主题背景编码（mode << 5 | fixed_term）；默认 0（按节气日历轮转）。
/// Encoded main-page header theme background (mode << 5 | fixed_term); defaults to 0 (solar-term rotation).
uint8_t app_settings_theme_bg_raw(void);
bool app_settings_set_theme_bg_raw(uint8_t raw);
/// 主题背景激活的系列标识（默认 "solar_terms"）与自定义固定画面键名（空串回落旧字段）。
/// Active theme background pack code (defaults to "solar_terms") and fixed item key (empty falls back to legacy term).
const char *app_settings_theme_bg_pack(void);
bool app_settings_set_theme_bg_pack(const char *pack_code);
const char *app_settings_theme_bg_item(void);
bool app_settings_set_theme_bg_item(const char *item_key);

/// 同页选择保存成功后才发布；书籍封面的 option 为 0 完整显示、1 裁剪填满；时钟为 0 竖屏、1 横屏。
/// Publish an inline selection only after saving; Book Cover uses option 0 to contain or 1 to crop; Clock uses 0 for portrait or 1 for landscape.
bool app_settings_select_lock(uint8_t style,const char *image,unsigned option);

#ifdef __cplusplus
}
#endif
