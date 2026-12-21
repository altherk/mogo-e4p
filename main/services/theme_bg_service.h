/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * 中文：多主题背景的 TF 卡缓存管理与平台在线目录/下载服务；固件不内置图片，按需下载并校验 SHA-256。
 * English: TF-card cache management and online catalog/download service for multi-pack header themes; no images are bundled in firmware.
 */
#pragma once

#include "theme_bg_model.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    THEME_BG_STATE_IDLE = 0,
    THEME_BG_STATE_SYNCING,
    THEME_BG_STATE_READY,
    THEME_BG_STATE_DISABLED,
    THEME_BG_STATE_EMPTY,
    THEME_BG_STATE_ITEM_MISSING,
    THEME_BG_STATE_NO_CARD,
    THEME_BG_STATE_NO_SPACE,
    THEME_BG_STATE_UNAVAILABLE,
    THEME_BG_STATE_CANCELLED,
    THEME_BG_STATE_FAILED,
} theme_bg_state_t;

typedef struct {
    theme_bg_state_t state;
    bool busy;
    uint8_t total;
    uint8_t done;
    uint8_t downloaded;
    uint8_t skipped;
    uint8_t failed;
    int8_t current_term;                   ///< 二十四节气下载中的下标 0..23，或 -1 / Downloading solar-term index, or -1
    char busy_pack[THEME_BG_CODE_MAX];     ///< 当前同步中的主题包标识（目录同步为空） / Syncing pack code, or empty for catalog
    char current_key[THEME_BG_CODE_MAX];   ///< 当前下载中的画面键名 / Currently downloading item key
    uint32_t installed_mask;               ///< 二十四节气本地已装位图 / Installed bitmask for solar_terms
    uint8_t installed_count;               ///< 二十四节气本地已装张数 / Installed count for solar_terms
    uint32_t revision;                     ///< 状态变更序号，供页面轮询重绘 / Monotonic revision for UI polling
    char notice[97];                       ///< 界面提示文案 / UI status notice
} theme_bg_status_t;

typedef struct {
    char code[THEME_BG_CODE_MAX];
    char name[THEME_BG_NAME_MAX];
    char description[THEME_BG_DESC_MAX];
    theme_bg_rotation_t rotation;
    bool enabled;
    bool active;
    uint8_t total_count;
    uint8_t installed_count;
} theme_bg_pack_summary_t;

typedef struct {
    uint8_t count;
    theme_bg_pack_summary_t packs[THEME_BG_MAX_PACKS];
} theme_bg_catalog_view_t;

typedef struct {
    char code[THEME_BG_CODE_MAX];
    char name[THEME_BG_NAME_MAX];
    char description[THEME_BG_DESC_MAX];
    theme_bg_rotation_t rotation;
    bool enabled;
    bool active_pack;
    uint8_t total_count;
    uint8_t installed_count;
    uint8_t item_count;
    int8_t active_index;
    theme_bg_item_view_t items[THEME_BG_MAX_ITEMS];
} theme_bg_pack_view_t;

typedef struct {
    bool active;
    char pack_code[THEME_BG_CODE_MAX];
    char pack_name[THEME_BG_NAME_MAX];
    char item_key[THEME_BG_CODE_MAX];
    char item_name[THEME_BG_NAME_MAX];
    char path[160];
    theme_bg_rotation_t rotation;
    uint8_t installed_count;
    uint8_t total_count;
} theme_bg_active_detail_t;

/// 启动时初始化互斥锁与状态（不阻塞访问 TF 卡）。/ Initialize service state at boot without blocking on TF I/O.
void theme_bg_service_init(void);

/// 扫描 TF 卡目录及各主题已安装文件并更新缓存；仅在非绘制路径调用。
/// Scan locally cached catalog and installed artworks on TF card; call outside render().
void theme_bg_refresh_local(void);

/// 失卡/重新挂载通知（失卡不访问 TF 卡）。/ Media lost/ready hooks (media-lost never touches TF).
void theme_bg_on_media_lost(void);
void theme_bg_on_media_ready(void);

/// 读取或保存主题背景模式、激活系列与固定画面。/ Read or persist mode, active pack code, and pinned item.
theme_bg_mode_t theme_bg_mode(void);
uint8_t theme_bg_fixed_term(void);
bool theme_bg_set_mode(theme_bg_mode_t mode, uint8_t fixed_term);
const char *theme_bg_active_pack_code(void);
const char *theme_bg_active_fixed_key(void);
bool theme_bg_select(const char *pack_code, theme_bg_mode_t mode, const char *fixed_key);

/// 轻量只读查询（含二十四节气兼容接口及多主题目录/详情快照）。
/// Lightweight thread-safe queries (including solar_terms compat and multi-pack catalog/detail snapshots).
uint32_t theme_bg_installed_mask(void);
uint8_t theme_bg_installed_count(void);
uint32_t theme_bg_asset_generation(void);
void theme_bg_get_catalog(theme_bg_catalog_view_t *out);
bool theme_bg_get_pack_view(const char *pack_code, theme_bg_pack_view_t *out);

/// 当前设备本地时间对应的节气序号（0..23）与本地日序；未对时返回 -1。
/// Current local solar term (0..23) and local day number; returns -1 if clock is unsynced.
int theme_bg_current_calendar_term(void);
int32_t theme_bg_current_local_day(void);

/// 解析当前应显示的背景图完整详情（非绘制路径调用）；无可用背景返回 false。
/// Resolve full active header background detail (call outside render()); returns false if off or unavailable.
bool theme_bg_resolve_active_detail(theme_bg_active_detail_t *out);
/// 兼容接口：解析当前应显示的背景图路径。/ Compatibility helper returning active term and path.
bool theme_bg_resolve_active(int *term_index_out, char *path_out, size_t path_cap);

/// 获取线程安全的状态快照。/ Capture a thread-safe status snapshot.
void theme_bg_get_status(theme_bg_status_t *out);
bool theme_bg_busy(void);

/// 后台任务：同步多主题云端目录、同步指定主题包全部画面或单张画面。
/// Background jobs: sync cloud catalog, sync all artworks of a pack, or download one artwork.
bool theme_bg_start_sync_catalog(void);
bool theme_bg_start_sync_pack(const char *pack_code);
bool theme_bg_start_download_pack_item(const char *pack_code, const char *item_key);
bool theme_bg_start_sync_all(void);
bool theme_bg_start_download_one(uint8_t term_index);

/// 非阻塞取消下载；休眠/切出页面时调用。/ Non-blocking cancel signal.
void theme_bg_cancel(void);
/// 有界等待下载任务交还 TF 卡与网络租约。/ Boundedly quiesce active download jobs for storage/sleep handoff.
bool theme_bg_quiesce(unsigned timeout_ms);

/// 清空指定主题包（或默认节气包）本地缓存（下载中拒绝）。/ Clear cached files for a pack (rejected while busy).
bool theme_bg_clear_pack_cache(const char *pack_code);
bool theme_bg_clear_cache(void);

// ---- 用户自定义本地背景图 / User-provided local header background ----
// 貉在 Where 不再提供原 MOGO 在线主题系列与同步目录；用户通过网页传文件把
// 符合规格的 PNG 放入 /sdcard/pictures/，在此选择即可作为顶部背景。
// Where no longer ships the original MOGO online theme catalog/sync. Users upload
// spec-compliant PNGs into /sdcard/pictures/ (via the web file transfer) and pick one here.
#define THEME_BG_CUSTOM_DIR        "/sdcard/pictures"
#define THEME_BG_CUSTOM_NAME_MAX   96u
#define THEME_BG_CUSTOM_MAX_ITEMS  24u
#define THEME_BG_CUSTOM_SELECT_FILE THEME_BG_ROOT_DIR "/custom.selected"

typedef struct {
    char name[THEME_BG_CUSTOM_NAME_MAX];  ///< 图片文件名（不含目录）/ Image file name (no directory)
} theme_bg_custom_item_t;

/// 扫描 /sdcard/pictures/ 下符合规格的 PNG，刷新本地图片列表（非绘制路径调用）。
/// Scan spec-compliant PNGs in /sdcard/pictures/ and refresh the local image list (call outside render()).
uint8_t theme_bg_custom_scan(void);
/// 读取本地图片列表快照（只读，可在绘制路径调用）。/ Read-only list snapshot (safe in render()).
uint8_t theme_bg_custom_list(theme_bg_custom_item_t *out, uint8_t cap);
/// 选中或清除自定义背景（name 为空表示清除）。/ Select or clear the custom background (empty name clears).
bool theme_bg_custom_select(const char *name);
/// 当前选中的文件名（空串表示未选，只读）。/ Currently selected file name (empty if none, read-only).
const char *theme_bg_custom_selected(void);
/// 当前生效的自定义背景完整路径（空串表示无）。/ Full path of the active custom background (empty if none).
void theme_bg_custom_path(char *out, size_t cap);

#ifdef __cplusplus
}
#endif
