/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * 中文：多主题背景的在线目录同步、按包下载、SHA-256 校验、TF 卡缓存与生命周期交还。
 * English: Online catalog sync, per-pack download, SHA-256 verification, TF-card caching and lifecycle handoff for multi-pack header themes.
 *
 * 冻结：为官网跨境不可达提供备用下载。优先官方 HTTPS；主题可退到预置 IP 的限时签名快照，不跟随重定向或外链；
 * 下载中不修改用户书籍或设置，休眠/USB/格式化前必须经 quiesce 交还存储与网络。
 * Frozen: Prefer official HTTPS. Themes may fail over to an expiring signed release on a pinned IP; no redirects or external URLs;
 * never alter user books or unrelated settings, and always hand off storage/network via quiesce.
 */
#include "theme_bg_service.h"
#include "../time/device_zone.h"
#include "theme_bg_release.h"
#include "../time/time_sync_policy.h"
#include <arpa/inet.h>
#include <time.h>
#include "../diagnostics/network_diagnostics.h"
#include "../settings/settings.h"
#include "../time/calendar.h"
#include "../ui/ui_locale.h"
#include "ble_page_turner.h"
#include "board_sd.h"
#include "esp_attr.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_tls_errors.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "memory_manager.h"
#include "memory_peak.h"
#include "network_http.h"
#include "network_service.h"
#include "ota_online.h"
#include "psa/crypto.h"
#include <errno.h>
#include <dirent.h>
#include <strings.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#include "nvs.h"

#ifndef CONFIG_PICO_COMPONENT_API_ORIGIN
#define CONFIG_PICO_COMPONENT_API_ORIGIN "https://mogo.mantake.shop"
#endif

#define THEME_BG_ROOT_DIR     "/sdcard/.readpico"
#define THEME_BG_BASE_DIR     "/sdcard/.readpico/theme-backgrounds"
#define THEME_BG_STAGING_DIR  "/sdcard/.readpico/theme-backgrounds/.staging"
#define THEME_BG_CATALOG_PATH THEME_BG_BASE_DIR "/catalog.bin"
#define THEME_BG_CATALOG_TMP  THEME_BG_STAGING_DIR "/catalog.part"
#define THEME_BG_INDEX_TMP    THEME_BG_STAGING_DIR "/index.part"
#define THEME_BG_DL_PART      THEME_BG_STAGING_DIR "/dl.part"
#define THEME_BG_DL_BAK       THEME_BG_STAGING_DIR "/dl.bak"

#define THEME_BG_TASK_STACK_BYTES   10240u
#define THEME_BG_SESSION_US         (180LL * 1000000LL)
#define THEME_BG_CONNECT_US         (8LL * 1000000LL)
#define THEME_BG_RESPONSE_US        (8LL * 1000000LL)
#define THEME_BG_CELL_CONNECT_US    (20LL * 1000000LL)
#define THEME_BG_CELL_RESPONSE_US   (12LL * 1000000LL)
#define THEME_BG_IO_POLL_MS         200
#define THEME_BG_MIN_FREE_ALL       (2u * 1024u * 1024u)
#define THEME_BG_MIN_FREE_ONE       (512u * 1024u)

static const char *TAG = "theme_bg";

// 旧版单包索引兼容结构（solar_terms v1）。/ Legacy v1 index for solar_terms migration.
typedef struct {
    uint8_t present;
    uint8_t pad[3];
    uint32_t size_bytes;
    char sha256[65];
    uint8_t pad2[3];
} theme_bg_legacy_entry_t;

typedef struct {
    uint8_t magic[4];
    uint32_t version;
    uint32_t revision;
    theme_bg_legacy_entry_t entries[THEME_BG_TERM_COUNT];
} theme_bg_legacy_index_t;

// 多主题包本地持久化索引（v2 "MTBP"）。/ Multi-pack per-pack local index (v2 "MTBP").
typedef struct {
    uint8_t present;
    uint8_t order;
    uint8_t pad[2];
    uint32_t size_bytes;
    char key[THEME_BG_CODE_MAX];
    char name[THEME_BG_NAME_MAX];
    char subtitle[THEME_BG_SUBTITLE_MAX];
    char sha256[65];
    uint8_t pad2[2];
} theme_bg_pack_item_index_t;

typedef struct {
    uint8_t magic[4];
    uint32_t version;
    uint32_t revision;
    uint8_t rotation;
    uint8_t enabled;
    uint8_t total_count;
    uint8_t item_count;
    char code[THEME_BG_CODE_MAX];
    char name[THEME_BG_NAME_MAX];
    char description[THEME_BG_DESC_MAX];
    uint8_t pad[3];
    theme_bg_pack_item_index_t items[THEME_BG_MAX_ITEMS];
} theme_bg_pack_index_t;

// 云端目录本地缓存（"MTBC" v1）。/ Locally cached cloud catalog ("MTBC" v1).
typedef struct {
    uint8_t magic[4];
    uint32_t version;
    uint8_t pack_count;
    uint8_t pad[3];
    theme_bg_catalog_pack_t packs[THEME_BG_MAX_PACKS];
} theme_bg_catalog_file_t;

typedef enum {
    REQ_SYNC_CATALOG = 0,
    REQ_SYNC_PACK = 1,
    REQ_DOWNLOAD_ITEM = 2,
} req_kind_t;

static SemaphoreHandle_t s_lock;
static atomic_bool s_busy;
static atomic_bool s_cancel;
static atomic_uint_least32_t s_asset_gen = 1u;
static bool s_local_scanned;
static bool s_catalog_inited;
static theme_bg_status_t s_status;
static req_kind_t s_req_kind;
static char s_req_pack[THEME_BG_CODE_MAX];
static char s_req_item[THEME_BG_CODE_MAX];
static int64_t s_deadline;
static network_http_session_t s_http_session;

// 用户自定义本地背景图（貉在 Where：不再从在线主题系列下载，用户把合规 PNG 放入 /sdcard/pictures/ 后选择）。
// User-provided local header background (Where: no more online packs; pick a compliant PNG in /sdcard/pictures/).
static theme_bg_custom_item_t s_custom_items[THEME_BG_CUSTOM_MAX_ITEMS];
static uint8_t s_custom_count;
static char s_custom_selected[THEME_BG_CUSTOM_NAME_MAX];

EXT_RAM_BSS_ATTR static theme_bg_catalog_file_t s_catalog;
EXT_RAM_BSS_ATTR static theme_bg_pack_index_t s_packs[THEME_BG_MAX_PACKS];

static void lock_take(void) {
    if (s_lock) xSemaphoreTake(s_lock, portMAX_DELAY);
}
static void lock_give(void) {
    if (s_lock) xSemaphoreGive(s_lock);
}

static bool is_cancelled(void) {
    return atomic_load(&s_cancel) || (s_deadline > 0 && esp_timer_get_time() >= s_deadline);
}

static int http_wait_ms(int64_t until) {
    if (until > s_deadline) until = s_deadline;
    int64_t rem = (until - esp_timer_get_time() + 999) / 1000;
    return rem > THEME_BG_IO_POLL_MS ? THEME_BG_IO_POLL_MS : (int)rem;
}

static bool pack_dir_path(const char *pack_code, char *out, size_t cap) {
    if (!theme_bg_identifier_valid(pack_code) || !out || !cap) return false;
    int n = snprintf(out, cap, THEME_BG_BASE_DIR "/%s", pack_code);
    return n > 0 && (size_t)n < cap;
}

static bool pack_index_path(const char *pack_code, char *out, size_t cap) {
    if (!theme_bg_identifier_valid(pack_code) || !out || !cap) return false;
    int n = snprintf(out, cap, THEME_BG_BASE_DIR "/%s/index.bin", pack_code);
    return n > 0 && (size_t)n < cap;
}

static bool item_file_path(const char *pack_code, const char *item_key, char *out, size_t cap) {
    if (!theme_bg_identifier_valid(pack_code) || !theme_bg_identifier_valid(item_key) || !out || !cap) return false;
    int n = snprintf(out, cap, THEME_BG_BASE_DIR "/%s/%s.png", pack_code, item_key);
    return n > 0 && (size_t)n < cap;
}

static bool ensure_dir(const char *path) {
    return mkdir(path, 0775) == 0 || errno == EEXIST;
}

static bool ensure_base_dirs(void) {
    return ensure_dir(THEME_BG_ROOT_DIR) &&
           ensure_dir(THEME_BG_BASE_DIR) &&
           ensure_dir(THEME_BG_STAGING_DIR);
}

static bool ensure_pack_dirs(const char *pack_code) {
    char pdir[128];
    return ensure_base_dirs() && pack_dir_path(pack_code, pdir, sizeof(pdir)) && ensure_dir(pdir);
}

static bool safe_replace_file(const char *src, const char *dst) {
    (void)unlink(THEME_BG_DL_BAK);
    bool backed_up = false;
    struct stat st;
    if (stat(dst, &st) == 0) {
        if (rename(dst, THEME_BG_DL_BAK) != 0) return false;
        backed_up = true;
    }
    if (rename(src, dst) != 0) {
        if (backed_up) (void)rename(THEME_BG_DL_BAK, dst);
        return false;
    }
    if (backed_up) (void)unlink(THEME_BG_DL_BAK);
    return true;
}

static bool verify_local_png_file(const char *path, uint32_t *size_out) {
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode) ||
        st.st_size < (off_t)THEME_BG_PNG_MIN_BYTES ||
        st.st_size > (off_t)THEME_BG_PNG_MAX_BYTES) {
        return false;
    }
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    uint8_t hdr[33];
    size_t n = fread(hdr, 1, sizeof(hdr), f);
    fclose(f);
    if (!theme_bg_png_header_valid(hdr, n)) return false;
    if (size_out) *size_out = (uint32_t)st.st_size;
    return true;
}

// ---- 用户自定义本地背景图（貉在 Where）/ User-provided local header background (Where) ----

static uint32_t custom_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

// 有界文本拷贝（截断到目标容量，始终以 NUL 结尾）；避免 snprintf %s 触发 format-truncation 告警。
// Bounded copy (truncates to destination capacity, always NUL-terminated); keeps %s snprintf from tripping format-truncation.
static void custom_copy_text(char *dst, size_t cap, const char *src) {
    if (!dst || !cap) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t n = strnlen(src, cap - 1u);
    memcpy(dst, src, n);
    dst[n] = '\0';
}

// 只校验 PNG 文件头与 IHDR 基本合法性；尺寸/位深交给解码器缩放到 684x200。
// Validate PNG signature and basic IHDR only; decoder scales to 684x200.
static bool custom_png_valid(const char *path) {
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode) ||
        st.st_size < (off_t)THEME_BG_PNG_MIN_BYTES ||
        st.st_size > (off_t)THEME_BG_PNG_MAX_BYTES) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    uint8_t hdr[33];
    size_t n = fread(hdr, 1, sizeof(hdr), f);
    fclose(f);
    if (n < 33u) return false;
    static const uint8_t sig[8] = {0x89u, 'P', 'N', 'G', 0x0Du, 0x0Au, 0x1Au, 0x0Au};
    if (memcmp(hdr, sig, sizeof(sig)) != 0) return false;
    if (custom_be32(hdr + 8) != 13u || memcmp(hdr + 12, "IHDR", 4) != 0) return false;
    uint32_t w = custom_be32(hdr + 16), h = custom_be32(hdr + 20);
    if (w == 0u || h == 0u || w > 8192u || h > 8192u) return false;
    uint8_t depth = hdr[24], color = hdr[25];
    // 接受灰度/灰度+Alpha/RGB/RGBA/调色板，位深 1/2/4/8/16；无隔行（解码器限制）。
    if (depth != 1u && depth != 2u && depth != 4u && depth != 8u && depth != 16u) return false;
    if (color != 0u && color != 2u && color != 3u && color != 4u && color != 6u) return false;
    if (hdr[28] != 0u) return false;
    return true;
}

static bool custom_name_valid(const char *name) {
    if (!name || !name[0] || name[0] == '.') return false;
    size_t len = strlen(name);
    if (len >= THEME_BG_CUSTOM_NAME_MAX || len < 5u) return false;
    if (strchr(name, '/') || strchr(name, '\\')) return false;
    const char *ext = name + len - 4;
    return strcasecmp(ext, ".png") == 0;
}

static bool custom_selected_path(char *out, size_t cap) {
    if (!out || !cap) return false;
    out[0] = '\0';
    if (!s_custom_selected[0] || !custom_name_valid(s_custom_selected)) return false;
    int n = snprintf(out, cap, "%s/%s", THEME_BG_CUSTOM_DIR, s_custom_selected);
    return n > 0 && (size_t)n < cap;
}

// 从服务私有小文件读回上次选择；只保存文件名，路径固定指向 /sdcard/pictures/。
static void custom_selection_load(void) {
    s_custom_selected[0] = '\0';
    FILE *f = fopen(THEME_BG_CUSTOM_SELECT_FILE, "rb");
    if (!f) return;
    char buf[THEME_BG_CUSTOM_NAME_MAX];
    size_t n = fread(buf, 1, sizeof(buf) - 1u, f);
    fclose(f);
    buf[n] = '\0';
    char *nl = strpbrk(buf, "\r\n");
    if (nl) *nl = '\0';
    if (custom_name_valid(buf)) snprintf(s_custom_selected, sizeof(s_custom_selected), "%s", buf);
}

static void custom_selection_save(void) {
    if (!ensure_base_dirs()) return;
    FILE *f = fopen(THEME_BG_CUSTOM_SELECT_FILE, "wb");
    if (!f) return;
    fputs(s_custom_selected, f);
    fclose(f);
}

uint8_t theme_bg_custom_scan(void) {
    board_sd_info_t card;
    if (board_sd_get_info(&card) != ESP_OK || !card.mounted) {
        lock_take();
        s_custom_count = 0;
        lock_give();
        return 0;
    }
    theme_bg_custom_item_t found[THEME_BG_CUSTOM_MAX_ITEMS];
    uint8_t count = 0;
    DIR *dir = opendir(THEME_BG_CUSTOM_DIR);
    if (dir) {
        struct dirent *entry;
        while (count < THEME_BG_CUSTOM_MAX_ITEMS && (entry = readdir(dir)) != NULL) {
            if (!custom_name_valid(entry->d_name)) continue;
            char path[160];
            int n = snprintf(path, sizeof(path), "%s/%s", THEME_BG_CUSTOM_DIR, entry->d_name);
            if (n <= 0 || (size_t)n >= sizeof(path) || !custom_png_valid(path)) continue;
            custom_copy_text(found[count].name, sizeof(found[count].name), entry->d_name);
            ++count;
        }
        closedir(dir);
    }
    lock_take();
    memcpy(s_custom_items, found, sizeof(found[0]) * count);
    s_custom_count = count;
    bool selected_still_valid = false;
    for (uint8_t i = 0; i < count; ++i) {
        if (strcmp(s_custom_items[i].name, s_custom_selected) == 0) { selected_still_valid = true; break; }
    }
    if (s_custom_selected[0] && !selected_still_valid) {
        s_custom_selected[0] = '\0';
        custom_selection_save();
        atomic_fetch_add(&s_asset_gen, 1u);
        ++s_status.revision;
    }
    lock_give();
    return count;
}

uint8_t theme_bg_custom_list(theme_bg_custom_item_t *out, uint8_t cap) {
    if (!out || !cap) return 0;
    lock_take();
    uint8_t n = s_custom_count < cap ? s_custom_count : cap;
    memcpy(out, s_custom_items, sizeof(out[0]) * n);
    lock_give();
    return n;
}

const char *theme_bg_custom_selected(void) {
    return s_custom_selected;
}

void theme_bg_custom_path(char *out, size_t cap) {
    lock_take();
    custom_selected_path(out, cap);
    lock_give();
}

bool theme_bg_custom_select(const char *name) {
    if (!s_lock) theme_bg_service_init();
    if (atomic_load(&s_busy)) return false;
    if (name && name[0]) {
        if (!custom_name_valid(name)) return false;
        char path[160];
        int n = snprintf(path, sizeof(path), "%s/%s", THEME_BG_CUSTOM_DIR, name);
        if (n <= 0 || (size_t)n >= sizeof(path) || !custom_png_valid(path)) return false;
    }
    lock_take();
    snprintf(s_custom_selected, sizeof(s_custom_selected), "%s", name ? name : "");
    custom_selection_save();
    atomic_fetch_add(&s_asset_gen, 1u);
    ++s_status.revision;
    lock_give();
    return true;
}

static void init_solar_pack_defaults(theme_bg_pack_index_t *idx) {
    memset(idx, 0, sizeof(*idx));
    memcpy(idx->magic, "MTBP", 4);
    idx->version = 2u;
    idx->rotation = (uint8_t)THEME_BG_ROTATION_SOLAR_TERM;
    idx->enabled = 1u;
    idx->total_count = THEME_BG_TERM_COUNT;
    idx->item_count = THEME_BG_TERM_COUNT;
    snprintf(idx->code, sizeof(idx->code), "%s", THEME_BG_DEFAULT_PACK);
    snprintf(idx->name, sizeof(idx->name), "%s", "二十四节气");
    snprintf(idx->description, sizeof(idx->description), "%s", "传统水墨风 · 随节气日历自动更替");
    for (uint8_t i = 0; i < THEME_BG_TERM_COUNT; ++i) {
        const theme_bg_term_info_t *info = theme_bg_term_at(i);
        idx->items[i].order = (uint8_t)(i + 1u);
        if (info) {
            snprintf(idx->items[i].key, sizeof(idx->items[i].key), "%s", info->key);
            snprintf(idx->items[i].name, sizeof(idx->items[i].name), "%s", info->name);
        }
    }
}

static void init_catalog_defaults_locked(void) {
    if (s_catalog_inited) return;
    memset(&s_catalog, 0, sizeof(s_catalog));
    memcpy(s_catalog.magic, "MTBC", 4);
    s_catalog.version = 1u;
    s_catalog.pack_count = 1u;
    snprintf(s_catalog.packs[0].code, sizeof(s_catalog.packs[0].code), "%s", THEME_BG_DEFAULT_PACK);
    snprintf(s_catalog.packs[0].name, sizeof(s_catalog.packs[0].name), "%s", "二十四节气");
    snprintf(s_catalog.packs[0].description, sizeof(s_catalog.packs[0].description), "%s", "传统水墨风 · 随节气日历自动更替");
    s_catalog.packs[0].rotation = THEME_BG_ROTATION_SOLAR_TERM;
    s_catalog.packs[0].enabled = true;
    s_catalog.packs[0].total_count = THEME_BG_TERM_COUNT;
    memset(s_packs, 0, sizeof(s_packs));
    init_solar_pack_defaults(&s_packs[0]);
    s_catalog_inited = true;
}

static int find_pack_slot_locked(const char *pack_code) {
    if (!pack_code || !pack_code[0]) return -1;
    for (uint8_t i = 0; i < s_catalog.pack_count && i < THEME_BG_MAX_PACKS; ++i) {
        if (strcmp(s_catalog.packs[i].code, pack_code) == 0) return (int)i;
    }
    return -1;
}

static bool save_catalog_file(const theme_bg_catalog_file_t *cat) {
    if (!ensure_base_dirs()) return false;
    FILE *f = fopen(THEME_BG_CATALOG_TMP, "wb");
    if (!f) return false;
    bool ok = fwrite(cat, 1, sizeof(*cat), f) == sizeof(*cat) &&
              fflush(f) == 0 && fsync(fileno(f)) == 0;
    if (fclose(f) != 0) ok = false;
    if (ok) ok = safe_replace_file(THEME_BG_CATALOG_TMP, THEME_BG_CATALOG_PATH);
    if (!ok) (void)unlink(THEME_BG_CATALOG_TMP);
    return ok;
}

static bool load_catalog_file(theme_bg_catalog_file_t *out) {
    FILE *f = fopen(THEME_BG_CATALOG_PATH, "rb");
    if (!f) return false;
    theme_bg_catalog_file_t *tmp = mm_alloc(MM_OWNER_NETWORK, MM_POOL_PSRAM, sizeof(*tmp), 0, 0);
    if (!tmp) { fclose(f); return false; }
    bool ok = fread(tmp, 1, sizeof(*tmp), f) == sizeof(*tmp) &&
              memcmp(tmp->magic, "MTBC", 4) == 0 && tmp->version == 1u &&
              tmp->pack_count >= 1u && tmp->pack_count <= THEME_BG_MAX_PACKS;
    fclose(f);
    if (ok) {
        for (uint8_t i = 0; i < tmp->pack_count; ++i) {
            tmp->packs[i].code[THEME_BG_CODE_MAX - 1] = '\0';
            tmp->packs[i].name[THEME_BG_NAME_MAX - 1] = '\0';
            tmp->packs[i].description[THEME_BG_DESC_MAX - 1] = '\0';
            if (!theme_bg_identifier_valid(tmp->packs[i].code)) { ok = false; break; }
        }
    }
    if (ok) *out = *tmp;
    (void)mm_free(tmp);
    return ok;
}

static bool save_pack_index_file(const char *pack_code, const theme_bg_pack_index_t *idx) {
    char dst[128];
    if (!ensure_pack_dirs(pack_code) || !pack_index_path(pack_code, dst, sizeof(dst))) return false;
    FILE *f = fopen(THEME_BG_INDEX_TMP, "wb");
    if (!f) return false;
    bool ok = fwrite(idx, 1, sizeof(*idx), f) == sizeof(*idx) &&
              fflush(f) == 0 && fsync(fileno(f)) == 0;
    if (fclose(f) != 0) ok = false;
    if (ok) ok = safe_replace_file(THEME_BG_INDEX_TMP, dst);
    if (!ok) (void)unlink(THEME_BG_INDEX_TMP);
    return ok;
}

static void load_pack_index_file(const theme_bg_catalog_pack_t *meta, theme_bg_pack_index_t *out) {
    bool is_solar = strcmp(meta->code, THEME_BG_DEFAULT_PACK) == 0;
    if (is_solar) {
        init_solar_pack_defaults(out);
    } else {
        memset(out, 0, sizeof(*out));
        memcpy(out->magic, "MTBP", 4);
        out->version = 2u;
        out->rotation = (uint8_t)meta->rotation;
        out->enabled = meta->enabled ? 1u : 0u;
        out->total_count = meta->total_count;
        snprintf(out->code, sizeof(out->code), "%s", meta->code);
        snprintf(out->name, sizeof(out->name), "%s", meta->name);
        snprintf(out->description, sizeof(out->description), "%s", meta->description);
    }

    char path[128];
    if (!pack_index_path(meta->code, path, sizeof(path))) return;
    FILE *f = fopen(path, "rb");
    if (!f) return;

    uint8_t magic[4] = {0};
    if (fread(magic, 1, 4, f) != 4) { fclose(f); return; }
    rewind(f);

    if (memcmp(magic, "MTBP", 4) == 0) {
        theme_bg_pack_index_t *tmp = mm_alloc(MM_OWNER_NETWORK, MM_POOL_PSRAM, sizeof(*tmp), 0, 0);
        if (tmp && fread(tmp, 1, sizeof(*tmp), f) == sizeof(*tmp) && tmp->version == 2u &&
            tmp->item_count <= THEME_BG_MAX_ITEMS) {
            tmp->code[THEME_BG_CODE_MAX - 1] = '\0';
            tmp->name[THEME_BG_NAME_MAX - 1] = '\0';
            tmp->description[THEME_BG_DESC_MAX - 1] = '\0';
            for (uint8_t i = 0; i < tmp->item_count; ++i) {
                tmp->items[i].key[THEME_BG_CODE_MAX - 1] = '\0';
                tmp->items[i].name[THEME_BG_NAME_MAX - 1] = '\0';
                tmp->items[i].subtitle[THEME_BG_SUBTITLE_MAX - 1] = '\0';
                tmp->items[i].sha256[64] = '\0';
                if (tmp->items[i].present > 1u) tmp->items[i].present = 0u;
            }
            if (strcmp(tmp->code, meta->code) == 0) *out = *tmp;
        }
        if (tmp) (void)mm_free(tmp);
    } else if (is_solar && memcmp(magic, "MTBG", 4) == 0) {
        theme_bg_legacy_index_t leg;
        if (fread(&leg, 1, sizeof(leg), f) == sizeof(leg) && leg.version == 1u) {
            out->revision = leg.revision;
            for (uint8_t i = 0; i < THEME_BG_TERM_COUNT; ++i) {
                out->items[i].present = leg.entries[i].present ? 1u : 0u;
                out->items[i].size_bytes = leg.entries[i].size_bytes;
                memcpy(out->items[i].sha256, leg.entries[i].sha256, 65u);
                out->items[i].sha256[64] = '\0';
            }
        }
    }
    fclose(f);

    // 保留目录最新名称/简介/启停元信息。/ Keep latest catalog metadata.
    if (meta->name[0]) snprintf(out->name, sizeof(out->name), "%s", meta->name);
    if (meta->description[0]) snprintf(out->description, sizeof(out->description), "%s", meta->description);
    out->rotation = (uint8_t)meta->rotation;
    out->enabled = meta->enabled ? 1u : 0u;
    if (meta->total_count > out->total_count) out->total_count = meta->total_count;
}

static uint8_t count_pack_installed(const theme_bg_pack_index_t *idx, uint32_t *mask_out) {
    uint32_t mask = 0;
    uint8_t n = 0;
    for (uint8_t i = 0; i < idx->item_count && i < THEME_BG_MAX_ITEMS; ++i) {
        if (idx->items[i].present) {
            ++n;
            if (i < 32u) mask |= (1u << i);
        }
    }
    if (mask_out) *mask_out = mask;
    return n;
}

static void scan_single_pack_files(const theme_bg_catalog_pack_t *meta, theme_bg_pack_index_t *out) {
    load_pack_index_file(meta, out);
    char path[160];
    for (uint8_t i = 0; i < out->item_count && i < THEME_BG_MAX_ITEMS; ++i) {
        uint32_t fsize = 0;
        if (item_file_path(meta->code, out->items[i].key, path, sizeof(path)) &&
            verify_local_png_file(path, &fsize)) {
            if (!out->items[i].present || out->items[i].size_bytes != fsize) {
                out->items[i].size_bytes = fsize;
                out->items[i].sha256[0] = '\0';
            }
            out->items[i].present = 1u;
        } else {
            out->items[i].present = 0u;
            out->items[i].size_bytes = 0u;
            out->items[i].sha256[0] = '\0';
        }
    }
}

static void scan_local_files(void) {
    board_sd_info_t card;
    if (board_sd_get_info(&card) != ESP_OK || !card.mounted) {
        lock_take();
        init_catalog_defaults_locked();
        s_local_scanned = false;
        s_status.installed_mask = 0;
        s_status.installed_count = 0;
        for (uint8_t p = 0; p < s_catalog.pack_count && p < THEME_BG_MAX_PACKS; ++p) {
            for (uint8_t i = 0; i < s_packs[p].item_count && i < THEME_BG_MAX_ITEMS; ++i) {
                s_packs[p].items[i].present = 0u;
            }
        }
        lock_give();
        return;
    }

    theme_bg_catalog_file_t *cat = mm_alloc(MM_OWNER_NETWORK, MM_POOL_PSRAM, sizeof(*cat), 0, 0);
    theme_bg_pack_index_t *tmp_idx = mm_alloc(MM_OWNER_NETWORK, MM_POOL_PSRAM, sizeof(*tmp_idx), 0, 0);
    if (!cat || !tmp_idx) {
        if (cat) (void)mm_free(cat);
        if (tmp_idx) (void)mm_free(tmp_idx);
        return;
    }

    if (!load_catalog_file(cat)) {
        lock_take();
        init_catalog_defaults_locked();
        *cat = s_catalog;
        lock_give();
    }

    // 确保内置 solar_terms 始终存在于目录中。/ Ensure built-in solar_terms is always present.
    bool has_solar = false;
    for (uint8_t p = 0; p < cat->pack_count && p < THEME_BG_MAX_PACKS; ++p) {
        if (strcmp(cat->packs[p].code, THEME_BG_DEFAULT_PACK) == 0) { has_solar = true; break; }
    }
    if (!has_solar && cat->pack_count < THEME_BG_MAX_PACKS) {
        theme_bg_catalog_pack_t *dst = &cat->packs[cat->pack_count++];
        memset(dst, 0, sizeof(*dst));
        snprintf(dst->code, sizeof(dst->code), "%s", THEME_BG_DEFAULT_PACK);
        snprintf(dst->name, sizeof(dst->name), "%s", "二十四节气");
        snprintf(dst->description, sizeof(dst->description), "%s", "传统水墨风 · 随节气日历自动更替");
        dst->rotation = THEME_BG_ROTATION_SOLAR_TERM;
        dst->enabled = true;
        dst->total_count = THEME_BG_TERM_COUNT;
    }

    uint32_t solar_mask = 0;
    uint8_t solar_count = 0;
    lock_take();
    s_catalog = *cat;
    s_catalog_inited = true;
    uint32_t prev_mask = s_status.installed_mask;
    lock_give();

    for (uint8_t p = 0; p < cat->pack_count && p < THEME_BG_MAX_PACKS; ++p) {
        scan_single_pack_files(&cat->packs[p], tmp_idx);
        uint32_t pmask = 0;
        uint8_t pcnt = count_pack_installed(tmp_idx, &pmask);
        if (strcmp(cat->packs[p].code, THEME_BG_DEFAULT_PACK) == 0) {
            solar_mask = pmask;
            solar_count = pcnt;
        }
        lock_take();
        s_packs[p] = *tmp_idx;
        lock_give();
    }

    lock_take();
    s_status.installed_mask = solar_mask;
    s_status.installed_count = solar_count;
    s_local_scanned = true;
    if (prev_mask != solar_mask) {
        ++s_status.revision;
        atomic_fetch_add(&s_asset_gen, 1u);
    }
    lock_give();

    (void)mm_free(tmp_idx);
    (void)mm_free(cat);
}

// 单下载任务独占；切换后本任务不再尝试纽约。/ Single-worker state; never bounce between origins in one job.
static bool s_signed, s_mirror, s_ready;
EXT_RAM_BSS_ATTR static theme_bg_release_t s_release;
EXT_RAM_BSS_ATTR static char s_wire[THEME_RELEASE_LIMIT + 1];

static int64_t verified_clock(void) {
    time_t now = time(NULL);
    uint32_t sync = app_settings_time_sync_last();
    return app_time_sync_clock_valid(sync) && now >= sync && now <= UINT32_MAX ? now : 0;
}
static bool release_current(void) {
    int64_t now = verified_clock();
    return s_ready && s_release.issued <= now && now < s_release.expires;
}
static bool mirror_configured(void) {
    struct in_addr addr;
    return inet_pton(AF_INET, CONFIG_MOGO_THEME_MIRROR_IPV4, &addr) == 1 &&
           strlen(CONFIG_MOGO_THEME_SIGNER_HEX) == 130;
}
static bool release_path(const char *path) {
    if (!strcmp(path, THEME_RELEASE_INDEX)) return true;
    size_t prefix = sizeof(THEME_RELEASE_OBJECT)-1;
    return !strncmp(path, THEME_RELEASE_OBJECT, prefix) && strlen(path+prefix)==64 &&
           strspn(path+prefix, "0123456789abcdef")==64;
}
static bool build_origin_url(const char *path, char *url, size_t cap) {
    if (s_mirror) {
        if (!mirror_configured() || !release_path(path)) return false;
        int n = snprintf(url, cap, "http://%s:%u%s", CONFIG_MOGO_THEME_MIRROR_IPV4,
                         (unsigned)CONFIG_MOGO_THEME_MIRROR_PORT, path);
        return n > 0 && (size_t)n < cap;
    }
    const char *origin = CONFIG_PICO_COMPONENT_API_ORIGIN;
    size_t olen = strlen(origin);
    if (strncmp(origin, "https://", 8) != 0 || olen < 9 || olen > 200 ||
        strchr(origin + 8, '/') || strchr(origin + 8, '?') ||
        strchr(origin + 8, '#') || strchr(origin + 8, '@')) {
        return false;
    }
    int n = snprintf(url, cap, "%s%s", origin, path);
    return n > 0 && (size_t)n < cap;
}

static esp_http_client_handle_t theme_client(esp_http_client_config_t *cfg, network_bearer_t bearer,
                                            esp_err_t *err) {
    if (!s_mirror) return network_http_client_init(cfg, bearer, &s_http_session, err);
    // 明文 TCP 不支持 IDF 异步建连；限制阻塞以便交还存储。/ IDF plain TCP needs a bounded synchronous connect.
    cfg->is_async = false;
    cfg->crt_bundle_attach = NULL;
    cfg->timeout_ms = 1000;
    return esp_http_client_init(cfg);
}

static bool http_get_json_once(const char *path, char *body, size_t cap, network_bearer_t bearer, bool *retryable) {
    *retryable = false;
    body[0] = '\0';
    char url[512];
    if (is_cancelled() || !build_origin_url(path, url, sizeof(url))) return false;

    const int64_t connect_us = bearer == NETWORK_BEARER_CELLULAR ? THEME_BG_CELL_CONNECT_US : THEME_BG_CONNECT_US;
    const int64_t response_us = bearer == NETWORK_BEARER_CELLULAR ? THEME_BG_CELL_RESPONSE_US : THEME_BG_RESPONSE_US;
    int64_t started = esp_timer_get_time();

    esp_http_client_config_t cfg = {
        .url = url,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = (int)(connect_us / 1000),
        .is_async = true,
        .disable_auto_redirect = true,
        .buffer_size = 1024,
        .buffer_size_tx = 1024,
    };
    esp_err_t init_err = ESP_OK;
    esp_http_client_handle_t client = theme_client(&cfg, bearer, &init_err);
    if (!client) {
        *retryable = init_err == ESP_ERR_ESP_TLS_CANNOT_RESOLVE_HOSTNAME && !is_cancelled();
        network_diagnostics_http_failure("theme_bg", NULL, "init", init_err, bearer);
        return false;
    }
    esp_http_client_set_header(client, "Accept", "application/json");
    esp_http_client_set_header(client, "Accept-Encoding", "identity");

    bool ok = false;
    bool transport_err = true;
    const char *phase = "open";
    long res = ESP_FAIL;
    esp_err_t opened = ESP_FAIL;
    while (!is_cancelled() && esp_timer_get_time() - started < connect_us) {
        opened = esp_http_client_open(client, 0);
        if (opened != ESP_ERR_HTTP_EAGAIN) break;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    transport_err = opened != ESP_OK;
    res = opened;

    if (!is_cancelled() && opened == ESP_OK) {
        phase = "headers";
        int64_t until = esp_timer_get_time() + response_us;
        int64_t length = -1;
        while (!is_cancelled()) {
            int wait = http_wait_ms(until);
            if (wait <= 0) { res = ESP_ERR_TIMEOUT; break; }
            if (esp_http_client_set_timeout_ms(client, wait) != ESP_OK) break;
            length = esp_http_client_fetch_headers(client);
            res = (long)length;
            if (length != -ESP_ERR_HTTP_EAGAIN) break;
            vTaskDelay(pdMS_TO_TICKS(20));
        }
        transport_err = length < 0 || esp_timer_get_time() >= until;
        int status = esp_http_client_get_status_code(client);
        if (length >= 0 && status != 200) {
            phase = "status";
            res = status;
            transport_err = status >= 500 && status < 600;
        } else if (!is_cancelled() && esp_timer_get_time() < until && length >= 0 && (size_t)length < cap) {
            phase = "body";
            transport_err = true;
            size_t used = 0;
            until = esp_timer_get_time() + response_us;
            while (!is_cancelled() && used + 1u < cap) {
                int wait = http_wait_ms(until);
                if (wait <= 0) { res = ESP_ERR_TIMEOUT; break; }
                if (esp_http_client_set_timeout_ms(client, wait) != ESP_OK) break;
                size_t chunk = (cap - 1u) - used;
                if (chunk > 512u) chunk = 512u;
                int n = esp_http_client_read(client, body + used, (int)chunk);
                res = n;
                if (n == -ESP_ERR_HTTP_EAGAIN) { vTaskDelay(pdMS_TO_TICKS(20)); continue; }
                if (n < 0) break;
                if (n == 0) { ok = esp_http_client_is_complete_data_received(client); break; }
                used += (size_t)n;
                until = esp_timer_get_time() + response_us;
            }
            body[used] = '\0';
            if (used + 1u == cap) ok = esp_http_client_is_complete_data_received(client);
            if (ok) transport_err = false;
            ok = ok && !is_cancelled() && !memchr(body, 0, used);
        }
    }
    ok = ok && !is_cancelled();
    *retryable = !ok && !is_cancelled() && transport_err;
    if (!s_mirror && !is_cancelled()) network_http_note_result(&s_http_session, !transport_err);
    if (!ok && !atomic_load(&s_cancel))
        network_diagnostics_http_failure("theme_bg", client, phase, res, bearer);
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return ok;
}

static bool load_release(network_bearer_t bearer, bool *retryable) {
    s_ready = false;
    if (!http_get_json_once(THEME_RELEASE_INDEX, s_wire, sizeof(s_wire), bearer, retryable)) return false;
    if (!theme_bg_release_verify(s_wire, strlen(s_wire), CONFIG_MOGO_THEME_SIGNER_HEX, verified_clock(), &s_release) ||
        !theme_bg_release_accept(s_release.version)) return false;
    s_ready = true;
    return true;
}

static bool switch_to_mirror(network_bearer_t bearer) {
    if (!s_signed || s_mirror || is_cancelled()) return false;
    // 绑定本任务正在使用的目录或系列，不能因其他系列复用同一图片而越过下架。
    // Pin the job's metadata: a shared image hash must not resurrect a withdrawn pack.
    const char *pack = s_req_kind == REQ_SYNC_CATALOG ? NULL : s_req_pack;
    const char *active = s_ready ? theme_bg_release_digest(&s_release, pack) : NULL;
    char expected[65] = {0};
    if (active) memcpy(expected, active, sizeof(expected));
    s_mirror = true;
    bool ignored = false;
    if (!load_release(bearer, &ignored)) return false;
    active = theme_bg_release_digest(&s_release, pack);
    if (expected[0] && (!active || strcmp(expected, active))) {
        s_ready = false;
        return false;
    }
    return true;
}

static bool http_get_json(const char *path, char *body, size_t cap, network_bearer_t bearer) {
    const char *pack = strrchr(path, '/');
    pack = !strcmp(path, "/api/v2/components/theme-backgrounds") ? NULL : pack + 1;
    char expected[65] = {0}, object[96];
    if (s_signed) {
        if (!release_current()) return false;
        const char *digest = theme_bg_release_digest(&s_release, pack);
        if (!digest) return false;
        memcpy(expected, digest, sizeof(expected));
        snprintf(object, sizeof(object), THEME_RELEASE_OBJECT "%s", expected);
        path = object;
    }
    const unsigned attempts = s_signed || bearer == NETWORK_BEARER_CELLULAR ? 2u : 1u;
    for (unsigned a = 0; a < attempts && !is_cancelled(); ++a) {
        bool retryable = false;
        if (http_get_json_once(path, body, cap, bearer, &retryable))
            return !s_signed || (release_current() && theme_bg_release_hash_matches(body, expected));
        if (!retryable || a + 1u == attempts || is_cancelled()) break;
        if (s_signed) {
            if (!switch_to_mirror(bearer)) break;
            const char *current = theme_bg_release_digest(&s_release, pack);
            if (!current || strcmp(current, expected)) break;
        } else vTaskDelay(pdMS_TO_TICKS(200));
    }
    return false;
}

static bool download_item_once(
    const char *pack_code,
    const theme_bg_pack_manifest_item_t *item,
    uint8_t *io_buf,
    size_t io_cap,
    network_bearer_t bearer,
    bool *retryable
) {
    *retryable = false;
    char url[512];
    char final_path[160];
    char object[96];
    if (s_signed) snprintf(object, sizeof(object), THEME_RELEASE_OBJECT "%s", item->sha256);
    if (is_cancelled() || (s_signed && !release_current()) ||
        !build_origin_url(s_signed ? object : item->url, url, sizeof(url)) ||
        !item_file_path(pack_code, item->key, final_path, sizeof(final_path))) {
        return false;
    }

    const int64_t connect_us = bearer == NETWORK_BEARER_CELLULAR ? THEME_BG_CELL_CONNECT_US : THEME_BG_CONNECT_US;
    const int64_t response_us = bearer == NETWORK_BEARER_CELLULAR ? THEME_BG_CELL_RESPONSE_US : THEME_BG_RESPONSE_US;
    int64_t started = esp_timer_get_time();

    esp_http_client_config_t cfg = {
        .url = url,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = (int)(connect_us / 1000),
        .is_async = true,
        .disable_auto_redirect = true,
        .buffer_size = 2048,
        .buffer_size_tx = 1024,
    };
    esp_err_t init_err = ESP_OK;
    esp_http_client_handle_t client = theme_client(&cfg, bearer, &init_err);
    if (!client) {
        *retryable = init_err == ESP_ERR_ESP_TLS_CANNOT_RESOLVE_HOSTNAME && !is_cancelled();
        return false;
    }
    esp_http_client_set_header(client, "Accept", "image/png");
    esp_http_client_set_header(client, "Accept-Encoding", "identity");

    FILE *file = NULL;
    bool own_part = false;
    psa_hash_operation_t hash = PSA_HASH_OPERATION_INIT;
    bool hash_active = false;
    bool ok = false;
    bool transport_err = true;

    esp_err_t opened = ESP_FAIL;
    while (!is_cancelled() && esp_timer_get_time() - started < connect_us) {
        opened = esp_http_client_open(client, 0);
        if (opened != ESP_ERR_HTTP_EAGAIN) break;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    transport_err = opened != ESP_OK;
    if (is_cancelled() || opened != ESP_OK) goto done;

    int64_t until = esp_timer_get_time() + response_us;
    int64_t content_len = -1;
    while (!is_cancelled()) {
        int wait = http_wait_ms(until);
        if (wait <= 0) break;
        if (esp_http_client_set_timeout_ms(client, wait) != ESP_OK) break;
        content_len = esp_http_client_fetch_headers(client);
        if (content_len != -ESP_ERR_HTTP_EAGAIN) break;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    transport_err = content_len < 0 || esp_timer_get_time() >= until;
    if (is_cancelled() || transport_err) goto done;
    transport_err = false;

    int status = esp_http_client_get_status_code(client);
    if (status != 200) { transport_err = status >= 500 && status < 600; goto done; }
    if (content_len > 0 && ((uint64_t)content_len < THEME_BG_PNG_MIN_BYTES ||
                            (uint64_t)content_len > THEME_BG_PNG_MAX_BYTES ||
                            (uint32_t)content_len != item->size_bytes)) {
        goto done;
    }

    if (psa_crypto_init() != PSA_SUCCESS || psa_hash_setup(&hash, PSA_ALG_SHA_256) != PSA_SUCCESS) goto done;
    hash_active = true;

    if (!ensure_pack_dirs(pack_code)) goto done;
    file = fopen(THEME_BG_DL_PART, "wb");
    if (!file) goto done;
    own_part = true;

    uint8_t header[33];
    size_t header_len = 0;
    uint32_t total = 0;
    transport_err = true;
    until = esp_timer_get_time() + response_us;
    while (!is_cancelled()) {
        int wait = http_wait_ms(until);
        if (wait <= 0) break;
        if (esp_http_client_set_timeout_ms(client, wait) != ESP_OK) break;
        int n = esp_http_client_read(client, (char *)io_buf, (int)io_cap);
        if (n == -ESP_ERR_HTTP_EAGAIN) { vTaskDelay(pdMS_TO_TICKS(20)); continue; }
        if (n < 0) break;
        if (n == 0) {
            if (esp_http_client_is_complete_data_received(client)) transport_err = false;
            break;
        }
        if (total + (uint32_t)n > THEME_BG_PNG_MAX_BYTES || total + (uint32_t)n > item->size_bytes) {
            transport_err = false;
            goto done;
        }
        if (header_len < sizeof(header)) {
            size_t copy = sizeof(header) - header_len;
            if (copy > (size_t)n) copy = (size_t)n;
            memcpy(header + header_len, io_buf, copy);
            header_len += copy;
        }
        if (psa_hash_update(&hash, io_buf, (size_t)n) != PSA_SUCCESS) {
            transport_err = false;
            goto done;
        }
        if (fwrite(io_buf, 1, (size_t)n, file) != (size_t)n) {
            transport_err = false;
            goto done;
        }
        total += (uint32_t)n;
        until = esp_timer_get_time() + response_us;
    }

    if (is_cancelled() || transport_err || total != item->size_bytes ||
        !theme_bg_png_header_valid(header, header_len)) {
        goto done;
    }

    uint8_t digest[32];
    size_t digest_len = 0;
    if (psa_hash_finish(&hash, digest, sizeof(digest), &digest_len) != PSA_SUCCESS || digest_len != 32u) {
        goto done;
    }
    hash_active = false;

    char hex[65];
    theme_bg_sha256_hex(digest, hex);
    if (strcmp(hex, item->sha256) != 0) {
        ESP_LOGW(TAG, "sha256 mismatch for %s/%s", pack_code, item->key);
        goto done;
    }

    if (fflush(file) != 0 || fsync(fileno(file)) != 0) goto done;
    int close_err = fclose(file);
    file = NULL;
    if (close_err != 0 || is_cancelled() || (s_signed && !release_current())) goto done;

    if (!safe_replace_file(THEME_BG_DL_PART, final_path)) goto done;
    own_part = false;
    ok = true;

done:
    if (hash_active) psa_hash_abort(&hash);
    if (file) fclose(file);
    if (own_part) (void)unlink(THEME_BG_DL_PART);
    *retryable = !ok && !is_cancelled() && transport_err;
    if (!s_mirror && !is_cancelled()) network_http_note_result(&s_http_session, !transport_err);
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return ok;
}

static bool download_item(
    const char *pack_code,
    const theme_bg_pack_manifest_item_t *item,
    uint8_t *io_buf,
    size_t io_cap,
    network_bearer_t bearer
) {
    const unsigned attempts = s_signed || bearer == NETWORK_BEARER_CELLULAR ? 2u : 1u;
    for (unsigned a = 0; a < attempts && !is_cancelled(); ++a) {
        bool retryable = false;
        if (download_item_once(pack_code, item, io_buf, io_cap, bearer, &retryable)) return true;
        if (!retryable || a + 1u == attempts || is_cancelled()) break;
        if (s_signed) {
            if (!switch_to_mirror(bearer)) break;
        } else vTaskDelay(pdMS_TO_TICKS(200));
    }
    return false;
}

static void set_result(theme_bg_state_t state, const char *notice) {
    lock_take();
    s_status.state = state;
    s_status.current_term = -1;
    s_status.current_key[0] = '\0';
    snprintf(s_status.notice, sizeof(s_status.notice), "%s", ui_tr(notice));
    ++s_status.revision;
    lock_give();
}

// 后台任务内写入最终状态但不单独递增 revision，由 done: 释放网络与缓冲并置 busy=false 时一次原子提交，避免连续双刷。
// Record final worker state without bumping revision yet; done: clears busy=false and bumps revision once atomically.
static void set_worker_result(theme_bg_state_t state, const char *notice) {
    lock_take();
    s_status.state = state;
    s_status.current_term = -1;
    s_status.current_key[0] = '\0';
    snprintf(s_status.notice, sizeof(s_status.notice), "%s", ui_tr(notice));
    lock_give();
}

static int find_item_in_index(const theme_bg_pack_index_t *idx, const char *key) {
    for (uint8_t i = 0; i < idx->item_count && i < THEME_BG_MAX_ITEMS; ++i) {
        if (strcmp(idx->items[i].key, key) == 0) return (int)i;
    }
    return -1;
}

static void merge_manifest_into_pack_index(const theme_bg_pack_manifest_t *man, theme_bg_pack_index_t *idx) {
    bool is_solar = strcmp(man->code, THEME_BG_DEFAULT_PACK) == 0;
    snprintf(idx->code, sizeof(idx->code), "%s", man->code);
    snprintf(idx->name, sizeof(idx->name), "%s", man->name);
    snprintf(idx->description, sizeof(idx->description), "%s", man->description);
    idx->rotation = (uint8_t)man->rotation;
    idx->enabled = man->enabled ? 1u : 0u;
    idx->revision = man->revision;
    idx->total_count = is_solar ? THEME_BG_TERM_COUNT : man->total_count;

    if (is_solar) {
        idx->item_count = THEME_BG_TERM_COUNT;
        for (uint8_t i = 0; i < THEME_BG_TERM_COUNT; ++i) {
            const theme_bg_term_info_t *info = theme_bg_term_at(i);
            idx->items[i].order = (uint8_t)(i + 1u);
            if (info) {
                snprintf(idx->items[i].key, sizeof(idx->items[i].key), "%s", info->key);
                snprintf(idx->items[i].name, sizeof(idx->items[i].name), "%s", info->name);
            }
        }
        return;
    }

    // 自定义包：以清单中的画面项顺序为准，保留本地已下载项的 present/sha256。
    // Custom packs: adopt manifest item order while preserving local present/sha256 state.
    // 独占下载任务的快照放在 PSRAM，避免近 7 KiB 的栈拷贝。/ Keep the single-worker snapshot in PSRAM, not on the TLS task stack.
    EXT_RAM_BSS_ATTR static theme_bg_pack_index_t prev;
    prev = *idx;
    idx->item_count = man->item_count;
    for (uint8_t i = 0; i < man->item_count && i < THEME_BG_MAX_ITEMS; ++i) {
        memset(&idx->items[i], 0, sizeof(idx->items[i]));
        idx->items[i].order = man->items[i].order;
        snprintf(idx->items[i].key, sizeof(idx->items[i].key), "%s", man->items[i].key);
        snprintf(idx->items[i].name, sizeof(idx->items[i].name), "%s", man->items[i].name);
        snprintf(idx->items[i].subtitle, sizeof(idx->items[i].subtitle), "%s", man->items[i].subtitle);
        int old = find_item_in_index(&prev, man->items[i].key);
        if (old >= 0 && prev.items[old].present) {
            idx->items[i].present = 1u;
            idx->items[i].size_bytes = prev.items[old].size_bytes;
            memcpy(idx->items[i].sha256, prev.items[old].sha256, 65u);
        }
    }
}

static void download_worker(void *arg) {
    memory_peak_token_t peak_token = (memory_peak_token_t)(uintptr_t)arg;

    char *json_buf = is_cancelled() ? NULL : mm_alloc(MM_OWNER_NETWORK, MM_POOL_PSRAM, THEME_BG_BODY_LIMIT + 1u, 0, 0);
    uint8_t *io_buf = is_cancelled() ? NULL : mm_alloc(MM_OWNER_NETWORK, MM_POOL_PSRAM, 4096u, 0, 0);
    theme_bg_pack_manifest_t *manifest = is_cancelled() ? NULL : mm_alloc(MM_OWNER_NETWORK, MM_POOL_PSRAM, sizeof(*manifest), 0, 0);
    theme_bg_catalog_t *parsed_cat = is_cancelled() ? NULL : mm_alloc(MM_OWNER_NETWORK, MM_POOL_PSRAM, sizeof(*parsed_cat), 0, 0);
    theme_bg_pack_index_t *local_idx = is_cancelled() ? NULL : mm_alloc(MM_OWNER_NETWORK, MM_POOL_PSRAM, sizeof(*local_idx), 0, 0);
    memory_peak_finish(peak_token);

    network_lease_t lease = {0};
    req_kind_t req_kind = s_req_kind;
    char req_pack[THEME_BG_CODE_MAX];
    char req_item[THEME_BG_CODE_MAX];
    snprintf(req_pack, sizeof(req_pack), "%s", s_req_pack);
    snprintf(req_item, sizeof(req_item), "%s", s_req_item);

    if (is_cancelled()) { set_worker_result(THEME_BG_STATE_CANCELLED, "已取消下载"); goto done; }
    if (!json_buf || !io_buf || !manifest || !parsed_cat || !local_idx) {
        set_worker_result(THEME_BG_STATE_FAILED, "内存不足，请稍后重试");
        goto done;
    }

    board_sd_info_t card;
    if (board_sd_get_info(&card) != ESP_OK || !card.mounted) {
        set_worker_result(THEME_BG_STATE_NO_CARD, "请先插入 TF 卡");
        goto done;
    }
    if (req_kind != REQ_SYNC_CATALOG) {
        if (board_sd_refresh_space() != ESP_OK || board_sd_get_info(&card) != ESP_OK || !card.mounted) {
            set_worker_result(THEME_BG_STATE_NO_CARD, "TF 卡暂不可用");
            goto done;
        }
        uint64_t min_free = (req_kind == REQ_SYNC_PACK) ? THEME_BG_MIN_FREE_ALL : THEME_BG_MIN_FREE_ONE;
        if (card.free_bytes < min_free) {
            set_worker_result(THEME_BG_STATE_NO_SPACE, "TF 卡可用空间不足");
            goto done;
        }
    }
    if (ble_pt_connected()) {
        set_worker_result(THEME_BG_STATE_UNAVAILABLE, "翻页器正在使用，请先关闭蓝牙");
        goto done;
    }

    lock_take();
    bool already_scanned = s_local_scanned;
    lock_give();
    if (!already_scanned) scan_local_files();

    // 等当前在途 EPD 扫描完全结束后再调用 network_service_acquire()（其内部可能触发 esp_wifi_init/phy_init），
    // 防止 WiFi 初始化读取 NVS 校准与 prio-23 任务抢占导致 20 MHz 扫描欠载降频。
    // Wait for any active EPD scan to complete before network_service_acquire() (esp_wifi_init/phy_init) to avoid 20 MHz underrun.
    bool display_held = pico_online_display_begin();
    pico_online_display_end(display_held);
    if (is_cancelled()) { set_worker_result(THEME_BG_STATE_CANCELLED, "已取消下载"); goto done; }

    esp_err_t acquire = network_service_acquire(NETWORK_USE_WEATHER_MANUAL, &lease);
    if (acquire != ESP_OK || !network_service_wait_ready_cancelable(&lease, 30000, is_cancelled)) {
        const char *hint = memory_peak_hint(acquire);
        set_worker_result(is_cancelled() ? THEME_BG_STATE_CANCELLED : THEME_BG_STATE_UNAVAILABLE,
                          is_cancelled() ? "已取消下载" : (hint ? hint : "当前联网方式不可用，请检查网络设置"));
        goto done;
    }

    s_mirror = s_ready = false;
    memset(&s_release, 0, sizeof(s_release));
    s_signed = mirror_configured() && verified_clock() != 0;
    if (s_signed) {
        bool retryable = false;
        if (!load_release(lease.bearer, &retryable) && !(retryable && switch_to_mirror(lease.bearer))) {
            set_worker_result(is_cancelled() ? THEME_BG_STATE_CANCELLED : THEME_BG_STATE_FAILED,
                              is_cancelled() ? "已取消下载" : "获取主题清单失败，请稍后重试");
            goto done;
        }
    }
    if (req_kind == REQ_SYNC_CATALOG) {
        // 同步目录全程静默拉取并落盘，不在 TLS/SD 期间触发中途整屏刷新，完成后由 done: 一次原子呈现。
        // Keep catalog sync silent during TLS/SD I/O; done: presents the final state in one atomic refresh.
        if (!http_get_json("/api/v2/components/theme-backgrounds", json_buf, THEME_BG_BODY_LIMIT + 1u, lease.bearer)) {
            set_worker_result(is_cancelled() ? THEME_BG_STATE_CANCELLED : THEME_BG_STATE_FAILED,
                              is_cancelled() ? "已取消同步" : "获取主题目录失败，请稍后重试");
            goto done;
        }
        if (!theme_bg_catalog_parse(json_buf, strlen(json_buf), parsed_cat) || parsed_cat->pack_count == 0) {
            set_worker_result(THEME_BG_STATE_FAILED, "主题目录格式异常");
            goto done;
        }

        theme_bg_catalog_file_t *cat_file = mm_alloc(MM_OWNER_NETWORK, MM_POOL_PSRAM, sizeof(*cat_file), 0, 0);
        if (!cat_file) { set_worker_result(THEME_BG_STATE_FAILED, "内存不足，请稍后重试"); goto done; }
        memset(cat_file, 0, sizeof(*cat_file));
        memcpy(cat_file->magic, "MTBC", 4);
        cat_file->version = 1u;
        cat_file->pack_count = parsed_cat->pack_count;
        memcpy(cat_file->packs, parsed_cat->packs, sizeof(parsed_cat->packs));
        (void)save_catalog_file(cat_file);
        (void)mm_free(cat_file);

        // 同时为已启用但尚未建立本地索引的新主题系列拉取一次元数据（不下载图片），让用户进入即见列表。
        // Also fetch lightweight item metadata for newly discovered enabled packs so opening them shows items immediately.
        for (uint8_t p = 0; p < parsed_cat->pack_count && !is_cancelled(); ++p) {
            const theme_bg_catalog_pack_t *cp = &parsed_cat->packs[p];
            if (!cp->enabled || strcmp(cp->code, THEME_BG_DEFAULT_PACK) == 0) continue;
            char mpath[96];
            snprintf(mpath, sizeof(mpath), "/api/v2/components/theme-backgrounds/%s", cp->code);
            if (http_get_json(mpath, json_buf, THEME_BG_BODY_LIMIT + 1u, lease.bearer) &&
                theme_bg_pack_manifest_parse(json_buf, strlen(json_buf), cp->code, manifest)) {
                scan_single_pack_files(cp, local_idx);
                merge_manifest_into_pack_index(manifest, local_idx);
                (void)save_pack_index_file(cp->code, local_idx);
            }
        }

        scan_local_files();
        char synced_msg[96];
        snprintf(synced_msg, sizeof(synced_msg), ui_tr("目录已同步，共 %u 套主题"),
                 (unsigned)parsed_cat->pack_count);
        set_worker_result(THEME_BG_STATE_READY, synced_msg);
        goto done;
    }

    // 同步指定主题包或单张画面。/ Sync a pack or single item.
    char manifest_url[96];
    snprintf(manifest_url, sizeof(manifest_url), "/api/v2/components/theme-backgrounds/%s", req_pack);
    if (!http_get_json(manifest_url, json_buf, THEME_BG_BODY_LIMIT + 1u, lease.bearer)) {
        set_worker_result(is_cancelled() ? THEME_BG_STATE_CANCELLED : THEME_BG_STATE_FAILED,
                          is_cancelled() ? "已取消下载" : "获取主题清单失败，请稍后重试");
        goto done;
    }
    if (!theme_bg_pack_manifest_parse(json_buf, strlen(json_buf), req_pack, manifest)) {
        set_worker_result(THEME_BG_STATE_FAILED, "主题清单格式异常");
        goto done;
    }
    if (!manifest->enabled) {
        set_worker_result(THEME_BG_STATE_DISABLED, "该主题暂未开放下载");
        goto done;
    }
    if (manifest->item_count == 0) {
        set_worker_result(THEME_BG_STATE_EMPTY, "平台暂未上传该主题图片");
        goto done;
    }

    uint8_t queue[THEME_BG_MAX_ITEMS];
    uint8_t qcount = 0;
    if (req_kind == REQ_DOWNLOAD_ITEM) {
        for (uint8_t i = 0; i < manifest->item_count; ++i) {
            if (strcmp(manifest->items[i].key, req_item) == 0) {
                queue[qcount++] = i;
                break;
            }
        }
        if (qcount == 0) {
            set_worker_result(THEME_BG_STATE_ITEM_MISSING, "该画面暂未上传图片");
            goto done;
        }
    } else {
        for (uint8_t i = 0; i < manifest->item_count; ++i) queue[qcount++] = i;
    }

    lock_take();
    init_catalog_defaults_locked();
    int pslot = find_pack_slot_locked(req_pack);
    if (pslot >= 0) {
        *local_idx = s_packs[pslot];
    } else {
        memset(local_idx, 0, sizeof(*local_idx));
        memcpy(local_idx->magic, "MTBP", 4);
        local_idx->version = 2u;
    }
    s_status.total = qcount;
    s_status.done = 0;
    s_status.downloaded = 0;
    s_status.skipped = 0;
    s_status.failed = 0;
    lock_give();

    merge_manifest_into_pack_index(manifest, local_idx);
    bool index_dirty = true;
    int64_t last_progress_us = esp_timer_get_time();

    for (uint8_t qi = 0; qi < qcount && !is_cancelled(); ++qi) {
        const theme_bg_pack_manifest_item_t *item = &manifest->items[queue[qi]];
        int slot_idx = find_item_in_index(local_idx, item->key);
        if (slot_idx < 0) continue;

        int solar_idx = strcmp(req_pack, THEME_BG_DEFAULT_PACK) == 0 ? theme_bg_term_find_key(item->key) : -1;
        lock_take();
        s_status.current_term = (int8_t)solar_idx;
        snprintf(s_status.current_key, sizeof(s_status.current_key), "%s", item->key);
        snprintf(s_status.notice, sizeof(s_status.notice), "%s %s (%u/%u)",
                 ui_tr("正在下载"), ui_tr(item->name), (unsigned)(qi + 1u), (unsigned)qcount);
        lock_give();

        char final_path[160];
        uint32_t fsize = 0;
        bool up_to_date = local_idx->items[slot_idx].present &&
                          local_idx->items[slot_idx].size_bytes == item->size_bytes &&
                          strcmp(local_idx->items[slot_idx].sha256, item->sha256) == 0 &&
                          item_file_path(req_pack, item->key, final_path, sizeof(final_path)) &&
                          verify_local_png_file(final_path, &fsize) && fsize == item->size_bytes;
        if (up_to_date) {
            lock_take();
            s_status.skipped++;
            s_status.done++;
            lock_give();
            continue;
        }

        if (download_item(req_pack, item, io_buf, 4096u, lease.bearer)) {
            local_idx->items[slot_idx].present = 1u;
            local_idx->items[slot_idx].size_bytes = item->size_bytes;
            memcpy(local_idx->items[slot_idx].sha256, item->sha256, 65u);
            index_dirty = true;

            int64_t now_us = esp_timer_get_time();
            bool emit_progress = (req_kind == REQ_SYNC_PACK && qcount > 1u &&
                                  now_us - last_progress_us >= 2500000LL);
            if (emit_progress) last_progress_us = now_us;

            lock_take();
            int ps = find_pack_slot_locked(req_pack);
            if (ps >= 0) {
                s_packs[ps] = *local_idx;
                if (strcmp(req_pack, THEME_BG_DEFAULT_PACK) == 0) {
                    uint32_t smask = 0;
                    s_status.installed_count = count_pack_installed(&s_packs[ps], &smask);
                    s_status.installed_mask = smask;
                }
            }
            s_status.downloaded++;
            s_status.done++;
            if (emit_progress) ++s_status.revision;
            atomic_fetch_add(&s_asset_gen, 1u);
            lock_give();
        } else if (!is_cancelled()) {
            lock_take();
            s_status.failed++;
            s_status.done++;
            lock_give();
        }
    }

    if (index_dirty) {
        (void)save_pack_index_file(req_pack, local_idx);
        lock_take();
        int ps = find_pack_slot_locked(req_pack);
        if (ps >= 0) {
            s_packs[ps] = *local_idx;
            s_catalog.packs[ps].total_count = local_idx->total_count;
            s_catalog.packs[ps].revision = local_idx->revision;
            s_catalog.packs[ps].enabled = local_idx->enabled != 0;
        }
        lock_give();
    }

    if (is_cancelled()) {
        set_worker_result(THEME_BG_STATE_CANCELLED, "已取消下载");
        goto done;
    }

    uint8_t failed = 0, downloaded = 0;
    lock_take();
    failed = s_status.failed;
    downloaded = s_status.downloaded;
    lock_give();
    uint8_t pack_installed = count_pack_installed(local_idx, NULL);
    uint8_t pack_total = local_idx->total_count > 0 ? local_idx->total_count : local_idx->item_count;

    if (req_kind == REQ_DOWNLOAD_ITEM && failed == 0) {
        (void)theme_bg_select(req_pack, THEME_BG_MODE_FIXED, req_item);
        int slot_idx = find_item_in_index(local_idx, req_item);
        const char *iname = slot_idx >= 0 ? local_idx->items[slot_idx].name : req_item;
        char msg[96];
        snprintf(msg, sizeof(msg), "%s：%s", ui_tr("已安装并固定显示"), ui_tr(iname));
        set_worker_result(THEME_BG_STATE_READY, msg);
    } else if (failed == 0) {
        char msg[96];
        snprintf(msg, sizeof(msg), "%s（%u/%u）",
                 ui_tr(downloaded > 0 ? "主题背景已更新" : "本地主题背景已是最新"),
                 (unsigned)pack_installed, (unsigned)pack_total);
        set_worker_result(THEME_BG_STATE_READY, msg);
    } else {
        char msg[96];
        snprintf(msg, sizeof(msg), "%s（%u/%u）",
                 ui_tr("部分下载失败，可稍后重试"), (unsigned)pack_installed, (unsigned)pack_total);
        set_worker_result(THEME_BG_STATE_FAILED, msg);
    }

done:
    network_service_release(&lease);
    if (local_idx) (void)mm_free(local_idx);
    if (parsed_cat) (void)mm_free(parsed_cat);
    if (manifest) (void)mm_free(manifest);
    if (io_buf) (void)mm_free(io_buf);
    if (json_buf) (void)mm_free(json_buf);
    lock_take();
    s_status.busy = false;
    s_status.current_term = -1;
    s_status.busy_pack[0] = '\0';
    s_status.current_key[0] = '\0';
    ++s_status.revision;
    lock_give();
    atomic_store(&s_busy, false);
    vTaskDelete(NULL);
}

static bool start_job(req_kind_t kind, const char *pack_code, const char *item_key) {
    if (!s_lock) theme_bg_service_init();
    if (atomic_load(&s_busy)) return false;
    if (kind != REQ_SYNC_CATALOG && !theme_bg_identifier_valid(pack_code)) return false;
    if (kind == REQ_DOWNLOAD_ITEM && !theme_bg_identifier_valid(item_key)) return false;

    memory_peak_token_t peak_token = 0;
    esp_err_t peak = memory_peak_try_begin(MEMORY_PEAK_WEATHER, &peak_token);
    if (peak != ESP_OK) {
        const char *hint = memory_peak_hint(peak);
        set_result(THEME_BG_STATE_UNAVAILABLE, hint ? hint : "资源切换中，请稍后重试");
        return false;
    }

    lock_take();
    init_catalog_defaults_locked();
    s_req_kind = kind;
    snprintf(s_req_pack, sizeof(s_req_pack), "%s", pack_code ? pack_code : "");
    snprintf(s_req_item, sizeof(s_req_item), "%s", item_key ? item_key : "");
    s_deadline = esp_timer_get_time() + THEME_BG_SESSION_US;
    atomic_store(&s_cancel, false);
    atomic_store(&s_busy, true);
    s_status.state = THEME_BG_STATE_SYNCING;
    s_status.busy = true;
    s_status.total = 0;
    s_status.done = 0;
    s_status.downloaded = 0;
    s_status.skipped = 0;
    s_status.failed = 0;
    s_status.current_term = (kind == REQ_DOWNLOAD_ITEM && pack_code && strcmp(pack_code, THEME_BG_DEFAULT_PACK) == 0)
                                ? (int8_t)theme_bg_term_find_key(item_key)
                                : -1;
    snprintf(s_status.busy_pack, sizeof(s_status.busy_pack), "%s", pack_code ? pack_code : "");
    snprintf(s_status.current_key, sizeof(s_status.current_key), "%s", item_key ? item_key : "");
    snprintf(s_status.notice, sizeof(s_status.notice), "%s",
             ui_tr(kind == REQ_SYNC_CATALOG ? "正在同步云端主题目录…"
                   : kind == REQ_DOWNLOAD_ITEM ? "正在下载所选背景图…" : "正在同步主题背景…"));
    ++s_status.revision;
    lock_give();

    // TLS 软件大整数运算与 SDMMC 读写须与 Idle 同级，避免抢占主循环与 EPD 喂线任务导致欠载降频。
    // Run TLS bignum crypto and SDMMC I/O at idle priority so UI and EPD feed tasks never underrun.
    if (xTaskCreate(download_worker, "theme_bg_dl", THEME_BG_TASK_STACK_BYTES,
                    (void *)(uintptr_t)peak_token, tskIDLE_PRIORITY, NULL) == pdPASS) {
        return true;
    }

    memory_peak_finish(peak_token);
    atomic_store(&s_busy, false);
    lock_take();
    s_status.busy = false;
    s_status.busy_pack[0] = '\0';
    s_status.current_key[0] = '\0';
    s_status.state = THEME_BG_STATE_FAILED;
    snprintf(s_status.notice, sizeof(s_status.notice), "%s", ui_tr("内存不足，请稍后重试"));
    ++s_status.revision;
    lock_give();
    return false;
}

void theme_bg_service_init(void) {
    if (!s_lock) s_lock = xSemaphoreCreateMutex();
    custom_selection_load();
    lock_take();
    init_catalog_defaults_locked();
    lock_give();
}

void theme_bg_refresh_local(void) {
    if (!s_lock) theme_bg_service_init();
    if (atomic_load(&s_busy)) return;
    scan_local_files();
    theme_bg_custom_scan();
}

void theme_bg_on_media_lost(void) {
    atomic_store(&s_cancel, true);
    lock_take();
    init_catalog_defaults_locked();
    s_local_scanned = false;
    s_status.installed_mask = 0;
    s_status.installed_count = 0;
    for (uint8_t p = 0; p < s_catalog.pack_count && p < THEME_BG_MAX_PACKS; ++p) {
        for (uint8_t i = 0; i < s_packs[p].item_count && i < THEME_BG_MAX_ITEMS; ++i) {
            s_packs[p].items[i].present = 0u;
        }
    }
    ++s_status.revision;
    atomic_fetch_add(&s_asset_gen, 1u);
    lock_give();
}

void theme_bg_on_media_ready(void) {
    lock_take();
    s_local_scanned = false;
    ++s_status.revision;
    atomic_fetch_add(&s_asset_gen, 1u);
    lock_give();
}

theme_bg_mode_t theme_bg_mode(void) {
    theme_bg_mode_t mode = THEME_BG_MODE_AUTO;
    theme_bg_config_decode(app_settings_theme_bg_raw(), &mode, NULL);
    return mode;
}

uint8_t theme_bg_fixed_term(void) {
    uint8_t term = 0;
    theme_bg_config_decode(app_settings_theme_bg_raw(), NULL, &term);
    return term;
}

const char *theme_bg_active_pack_code(void) {
    return app_settings_theme_bg_pack();
}

const char *theme_bg_active_fixed_key(void) {
    const char *key = app_settings_theme_bg_item();
    if (key && key[0]) return key;
    if (strcmp(theme_bg_active_pack_code(), THEME_BG_DEFAULT_PACK) == 0) {
        const theme_bg_term_info_t *info = theme_bg_term_at(theme_bg_fixed_term());
        if (info) return info->key;
    }
    return "";
}

bool theme_bg_select(const char *pack_code, theme_bg_mode_t mode, const char *fixed_key) {
    const char *target_pack = (pack_code && pack_code[0]) ? pack_code : theme_bg_active_pack_code();
    if (!theme_bg_identifier_valid(target_pack)) return false;

    uint8_t fixed_term = theme_bg_fixed_term();
    const char *save_item = fixed_key ? fixed_key : "";
    if (strcmp(target_pack, THEME_BG_DEFAULT_PACK) == 0 && save_item[0]) {
        int ti = theme_bg_term_find_key(save_item);
        if (ti >= 0) fixed_term = (uint8_t)ti;
    }
    if (!app_settings_set_theme_bg_pack(target_pack)) return false;
    if (!app_settings_set_theme_bg_item(save_item)) return false;
    uint8_t encoded = theme_bg_config_encode(mode, fixed_term);
    if (!app_settings_set_theme_bg_raw(encoded)) return false;

    atomic_fetch_add(&s_asset_gen, 1u);
    lock_take();
    ++s_status.revision;
    lock_give();
    return true;
}

bool theme_bg_set_mode(theme_bg_mode_t mode, uint8_t fixed_term) {
    const theme_bg_term_info_t *info = theme_bg_term_at(fixed_term);
    return theme_bg_select(THEME_BG_DEFAULT_PACK, mode, info ? info->key : "");
}

uint32_t theme_bg_installed_mask(void) {
    lock_take();
    uint32_t mask = s_status.installed_mask;
    lock_give();
    return mask;
}

uint8_t theme_bg_installed_count(void) {
    lock_take();
    uint8_t n = s_status.installed_count;
    lock_give();
    return n;
}

uint32_t theme_bg_asset_generation(void) {
    return atomic_load(&s_asset_gen);
}

int theme_bg_current_calendar_term(void) {
    struct timeval tv;
    if (gettimeofday(&tv, NULL) != 0) return -1;
    int64_t ms = (int64_t)tv.tv_sec * 1000LL + (int64_t)(tv.tv_usec / 1000);
    return calendar_solar_term_from_utc(ms);
}

int32_t theme_bg_current_local_day(void) {
    struct timeval tv;
    if (gettimeofday(&tv, NULL) != 0 || tv.tv_sec < 1704067200LL) return -1;
    return (int32_t)(device_local_seconds(tv.tv_sec) / 86400LL);
}

void theme_bg_get_catalog(theme_bg_catalog_view_t *out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    const char *active_code = theme_bg_active_pack_code();
    lock_take();
    init_catalog_defaults_locked();
    out->count = s_catalog.pack_count;
    for (uint8_t i = 0; i < s_catalog.pack_count && i < THEME_BG_MAX_PACKS; ++i) {
        const theme_bg_catalog_pack_t *src = &s_catalog.packs[i];
        theme_bg_pack_summary_t *dst = &out->packs[i];
        snprintf(dst->code, sizeof(dst->code), "%s", src->code);
        snprintf(dst->name, sizeof(dst->name), "%s", src->name);
        snprintf(dst->description, sizeof(dst->description), "%s", src->description);
        dst->rotation = src->rotation;
        dst->enabled = src->enabled;
        dst->active = strcmp(src->code, active_code) == 0;
        dst->installed_count = count_pack_installed(&s_packs[i], NULL);
        dst->total_count = src->total_count > 0 ? src->total_count : s_packs[i].item_count;
        if (dst->total_count < dst->installed_count) dst->total_count = dst->installed_count;
    }
    lock_give();
}

static void fill_pack_view_locked(int slot, theme_bg_pack_view_t *out) {
    const theme_bg_catalog_pack_t *cat = &s_catalog.packs[slot];
    const theme_bg_pack_index_t *idx = &s_packs[slot];
    const char *active_code = theme_bg_active_pack_code();
    theme_bg_mode_t mode = theme_bg_mode();
    const char *fixed_key = theme_bg_active_fixed_key();

    memset(out, 0, sizeof(*out));
    snprintf(out->code, sizeof(out->code), "%s", cat->code);
    snprintf(out->name, sizeof(out->name), "%s", cat->name);
    snprintf(out->description, sizeof(out->description), "%s", cat->description);
    out->rotation = cat->rotation;
    out->enabled = cat->enabled;
    out->active_pack = strcmp(cat->code, active_code) == 0;
    out->item_count = idx->item_count;
    out->installed_count = count_pack_installed(idx, NULL);
    out->total_count = cat->total_count > 0 ? cat->total_count : idx->item_count;
    if (out->total_count < out->installed_count) out->total_count = out->installed_count;
    for (uint8_t i = 0; i < idx->item_count && i < THEME_BG_MAX_ITEMS; ++i) {
        snprintf(out->items[i].key, sizeof(out->items[i].key), "%s", idx->items[i].key);
        snprintf(out->items[i].name, sizeof(out->items[i].name), "%s", idx->items[i].name);
        snprintf(out->items[i].subtitle, sizeof(out->items[i].subtitle), "%s", idx->items[i].subtitle);
        out->items[i].installed = idx->items[i].present != 0;
    }
    theme_bg_mode_t resolve_mode = out->active_pack ? mode : THEME_BG_MODE_AUTO;
    int resolved = theme_bg_resolve_pack_item(
        resolve_mode,
        out->rotation,
        out->active_pack ? fixed_key : "",
        theme_bg_current_calendar_term(),
        theme_bg_current_local_day(),
        out->items,
        out->item_count);
    out->active_index = (int8_t)resolved;
}

bool theme_bg_get_pack_view(const char *pack_code, theme_bg_pack_view_t *out) {
    if (!out || !pack_code || !pack_code[0]) return false;
    lock_take();
    init_catalog_defaults_locked();
    int slot = find_pack_slot_locked(pack_code);
    if (slot < 0) {
        lock_give();
        memset(out, 0, sizeof(*out));
        out->active_index = -1;
        return false;
    }
    fill_pack_view_locked(slot, out);
    lock_give();
    return true;
}

bool theme_bg_resolve_active_detail(theme_bg_active_detail_t *out) {
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    if (!s_lock) theme_bg_service_init();

    theme_bg_mode_t mode = theme_bg_mode();
    if (mode == THEME_BG_MODE_OFF) return false;

    // 用户自定义本地图片优先：选中且文件仍有效时直接作为顶部背景，不访问任何在线主题系列。
    // User-provided local image takes priority: when selected and still valid, use it directly without touching online packs.
    char custom_path[160];
    if (custom_selected_path(custom_path, sizeof(custom_path)) && custom_png_valid(custom_path)) {
        snprintf(out->path, sizeof(out->path), "%s", custom_path);
        snprintf(out->pack_code, sizeof(out->pack_code), "%s", "custom");
        snprintf(out->pack_name, sizeof(out->pack_name), "%s", ui_tr("自定义图片"));
        custom_copy_text(out->item_key, sizeof(out->item_key), s_custom_selected);
        custom_copy_text(out->item_name, sizeof(out->item_name), s_custom_selected);
        out->rotation = THEME_BG_ROTATION_DAILY;
        out->installed_count = 1;
        out->total_count = 1;
        out->active = true;
        return true;
    }

    lock_take();
    bool scanned = s_local_scanned;
    lock_give();
    if (!scanned && !atomic_load(&s_busy)) {
        scan_local_files();
    }

    const char *active_code = theme_bg_active_pack_code();
    theme_bg_pack_view_t *view = mm_alloc(MM_OWNER_NETWORK, MM_POOL_PSRAM, sizeof(*view), 0, 0);
    if (!view) return false;
    bool found = theme_bg_get_pack_view(active_code, view);
    if (!found && strcmp(active_code, THEME_BG_DEFAULT_PACK) != 0) {
        found = theme_bg_get_pack_view(THEME_BG_DEFAULT_PACK, view);
    }
    bool ok = false;
    if (found && view->active_index >= 0 && view->active_index < (int)view->item_count) {
        const theme_bg_item_view_t *item = &view->items[view->active_index];
        if (item->installed && item_file_path(view->code, item->key, out->path, sizeof(out->path))) {
            out->active = true;
            snprintf(out->pack_code, sizeof(out->pack_code), "%s", view->code);
            snprintf(out->pack_name, sizeof(out->pack_name), "%s", view->name);
            snprintf(out->item_key, sizeof(out->item_key), "%s", item->key);
            snprintf(out->item_name, sizeof(out->item_name), "%s", item->name);
            out->rotation = view->rotation;
            out->installed_count = view->installed_count;
            out->total_count = view->total_count;
            ok = true;
        }
    }
    (void)mm_free(view);
    return ok;
}

bool theme_bg_resolve_active(int *term_index_out, char *path_out, size_t path_cap) {
    if (term_index_out) *term_index_out = -1;
    if (path_out && path_cap) path_out[0] = '\0';
    theme_bg_active_detail_t detail = {0};
    if (!theme_bg_resolve_active_detail(&detail)) return false;
    if (term_index_out && strcmp(detail.pack_code, THEME_BG_DEFAULT_PACK) == 0) {
        *term_index_out = theme_bg_term_find_key(detail.item_key);
    }
    if (path_out && path_cap) {
        snprintf(path_out, path_cap, "%s", detail.path);
    }
    return true;
}

void theme_bg_get_status(theme_bg_status_t *out) {
    if (!out) return;
    lock_take();
    *out = s_status;
    lock_give();
}

bool theme_bg_busy(void) {
    return atomic_load(&s_busy);
}

bool theme_bg_start_sync_catalog(void) {
    return start_job(REQ_SYNC_CATALOG, "", "");
}

bool theme_bg_start_sync_pack(const char *pack_code) {
    return start_job(REQ_SYNC_PACK, pack_code, "");
}

bool theme_bg_start_download_pack_item(const char *pack_code, const char *item_key) {
    return start_job(REQ_DOWNLOAD_ITEM, pack_code, item_key);
}

bool theme_bg_start_sync_all(void) {
    return theme_bg_start_sync_pack(THEME_BG_DEFAULT_PACK);
}

bool theme_bg_start_download_one(uint8_t term_index) {
    const theme_bg_term_info_t *info = theme_bg_term_at(term_index);
    if (!info) return false;
    return theme_bg_start_download_pack_item(THEME_BG_DEFAULT_PACK, info->key);
}

void theme_bg_cancel(void) {
    atomic_store(&s_cancel, true);
}

bool theme_bg_quiesce(unsigned timeout_ms) {
    if (!atomic_load(&s_busy)) return true;
    atomic_store(&s_cancel, true);
    TickType_t start = xTaskGetTickCount();
    while (atomic_load(&s_busy) &&
           xTaskGetTickCount() - start < pdMS_TO_TICKS(timeout_ms)) {
        vTaskDelay(1);
    }
    return !atomic_load(&s_busy);
}

bool theme_bg_clear_pack_cache(const char *pack_code) {
    if (!s_lock) theme_bg_service_init();
    if (atomic_load(&s_busy) || !theme_bg_identifier_valid(pack_code)) return false;

    board_sd_info_t card;
    if (board_sd_get_info(&card) != ESP_OK || !card.mounted) {
        set_result(THEME_BG_STATE_NO_CARD, "请先插入 TF 卡");
        return false;
    }

    lock_take();
    init_catalog_defaults_locked();
    int slot = find_pack_slot_locked(pack_code);
    theme_bg_pack_index_t *snapshot = mm_alloc(MM_OWNER_NETWORK, MM_POOL_PSRAM, sizeof(*snapshot), 0, 0);
    if (slot >= 0 && snapshot) *snapshot = s_packs[slot];
    lock_give();

    char path[160];
    if (slot >= 0 && snapshot) {
        for (uint8_t i = 0; i < snapshot->item_count && i < THEME_BG_MAX_ITEMS; ++i) {
            if (item_file_path(pack_code, snapshot->items[i].key, path, sizeof(path))) {
                (void)unlink(path);
            }
        }
    }
    if (strcmp(pack_code, THEME_BG_DEFAULT_PACK) == 0) {
        for (uint8_t i = 0; i < THEME_BG_TERM_COUNT; ++i) {
            const theme_bg_term_info_t *info = theme_bg_term_at(i);
            if (info && item_file_path(pack_code, info->key, path, sizeof(path))) {
                (void)unlink(path);
            }
        }
    }
    if (pack_index_path(pack_code, path, sizeof(path))) (void)unlink(path);
    (void)unlink(THEME_BG_INDEX_TMP);
    (void)unlink(THEME_BG_DL_PART);
    (void)unlink(THEME_BG_DL_BAK);
    if (snapshot) (void)mm_free(snapshot);

    lock_take();
    if (slot >= 0) {
        for (uint8_t i = 0; i < s_packs[slot].item_count && i < THEME_BG_MAX_ITEMS; ++i) {
            s_packs[slot].items[i].present = 0u;
            s_packs[slot].items[i].size_bytes = 0u;
            s_packs[slot].items[i].sha256[0] = '\0';
        }
        if (strcmp(pack_code, THEME_BG_DEFAULT_PACK) == 0) {
            s_status.installed_mask = 0;
            s_status.installed_count = 0;
        }
    }
    s_status.state = THEME_BG_STATE_IDLE;
    s_local_scanned = true;
    snprintf(s_status.notice, sizeof(s_status.notice), "%s", ui_tr("已清空本地主题背景缓存"));
    ++s_status.revision;
    atomic_fetch_add(&s_asset_gen, 1u);
    lock_give();
    return true;
}

bool theme_bg_clear_cache(void) {
    return theme_bg_clear_pack_cache(THEME_BG_DEFAULT_PACK);
}
