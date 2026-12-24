/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：只读扫描 /sdcard/dictionaries（含一层子文件夹），按用户保存的开关与顺序提供候选。
 *      绝不修改卡上的词库文件；不读隐藏目录（如 .install）。
 * English: Read-only scan of /sdcard/dictionaries (one subfolder level), offering candidates in
 *          the user's saved order and enabled flags. Never modifies card files or hidden folders.
 */
#include "book_dictionary_catalog.h"
#ifdef ESP_PLATFORM
#include "epdiy.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "nvs.h"
#else
/* 宿主回归用无状态替身：只读扫描与候选顺序可测，持久化由固件 NVS 实现。 */
/* Stateless host shim: read-only scan and candidate order are testable; persistence is firmware NVS. */
typedef int esp_err_t;
typedef int nvs_handle_t;
#define ESP_OK 0
#define ESP_ERR_NOT_FOUND 0x102
#define NVS_READONLY 0
#define NVS_READWRITE 1
static esp_err_t nvs_open(const char *ns, int mode, nvs_handle_t *out) { (void)ns; (void)mode; (void)out; return ESP_ERR_NOT_FOUND; }
static esp_err_t nvs_get_str(nvs_handle_t h, const char *key, char *out, size_t *size) { (void)h; (void)key; (void)out; (void)size; return ESP_ERR_NOT_FOUND; }
static esp_err_t nvs_set_str(nvs_handle_t h, const char *key, const char *value) { (void)h; (void)key; (void)value; return ESP_ERR_NOT_FOUND; }
static esp_err_t nvs_erase_key(nvs_handle_t h, const char *key) { (void)h; (void)key; return ESP_ERR_NOT_FOUND; }
static esp_err_t nvs_commit(nvs_handle_t h) { (void)h; return ESP_ERR_NOT_FOUND; }
static void nvs_close(nvs_handle_t h) { (void)h; }
static bool epd_flash_begin(void) { return false; }
static void epd_flash_end(void) {}
#endif
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define DICT_ROOT "/sdcard/dictionaries"
#define DICT_NVS_NS "rp_dict"
#define DICT_NVS_KEY "dict_cfg"
#define DICT_CFG_MAX 3500u
#define DICT_SCAN_MAX 64u
#define DICT_SCAN_DEPTH 2

#ifdef ESP_PLATFORM
static const char *TAG = "dict_catalog";
#endif

/* 大临时缓冲放堆上（优先 PSRAM）：主任务栈仅 16 KiB，目录扫描/配置缓冲若上栈会溢出重启。 */
/* Keep large scratch buffers on the heap (PSRAM first): the 16 KiB main task stack overflows otherwise. */
static void *catalog_alloc(size_t size) {
#ifdef ESP_PLATFORM
    void *p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p ? p : malloc(size);
#else
    return malloc(size);
#endif
}

static bool is_regular(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}
static bool is_dir(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}
static bool has_suffix(const char *name, const char *suffix) {
    size_t n = strlen(name), s = strlen(suffix);
    return n >= s && !strcasecmp(name + n - s, suffix);
}
static bool hidden_name(const char *name) { return name[0] == '.'; }

static void base_name(const char *rel, char *out, size_t cap) {
    const char *slash = strrchr(rel, '/');
    const char *p = slash ? slash + 1 : rel;
    size_t n = strnlen(p, cap - 1);
    memcpy(out, p, n);
    out[n] = 0;
}
static void stem_name(const char *rel, char *out, size_t cap) {
    char base[BOOK_DICT_REL_MAX];
    base_name(rel, base, sizeof(base));
    char *dot = strrchr(base, '.');
    if (dot) *dot = 0;
    size_t n = strnlen(base, cap - 1);
    memcpy(out, base, n);
    out[n] = 0;
}

/* 读取 .ifo 的 bookname 作为显示名；读取失败时退回文件名。 */
/* Read bookname from .ifo for display; fall back to the file stem. */
static void display_name(const char *full, const char *rel, char *out, size_t cap) {
    stem_name(rel, out, cap);
    if (!has_suffix(rel, ".ifo")) return;
    FILE *f = fopen(full, "rb");
    if (!f) return;
    char line[256];
    for (int i = 0; i < 40 && fgets(line, sizeof(line), f); ++i) {
        if (strncmp(line, "bookname=", 9)) continue;
        const char *p = line + 9;
        while (*p == ' ' || *p == '\t') ++p;
        size_t n = strcspn(p, "\r\n");
        if (n && n < cap) {
            memcpy(out, p, n);
            out[n] = 0;
        }
        break;
    }
    fclose(f);
}

static void add_item(const char *root, book_dictionary_item_t *items, size_t *count, size_t cap, const char *rel) {
    if (*count >= cap) return;
    for (size_t i = 0; i < *count; ++i)
        if (!strcmp(items[i].rel, rel)) return;
    book_dictionary_item_t *item = &items[*count];
    memset(item, 0, sizeof(*item));
    size_t n = strnlen(rel, sizeof(item->rel) - 1);
    memcpy(item->rel, rel, n);
    item->rel[n] = 0;
    /* 路径缓冲放堆上：主任务与查词任务的栈都很紧，扫描路径不能再压栈。 */
    /* Keep the path buffer on the heap: both the main and lookup task stacks are tight. */
    char *full = catalog_alloc(224);
    if (!full) return;
    int len = snprintf(full, 224, "%s/%s", root, rel);
    if (len >= 0 && (size_t)len < 224)
        display_name(full, rel, item->name, sizeof(item->name));
    free(full);
    if (len < 0 || (size_t)len >= 224) return;
    item->enabled = true;
    ++*count;
}

/* 目录扫描的临时缓冲全部放堆上（每次递归各一份），栈帧保持很小，避免主任务 16 KiB 栈溢出。 */
/* All directory-scan scratch buffers live on the heap (one set per recursion level) so the stack
   frame stays tiny and cannot overflow the 16 KiB main task or the lookup worker. */
typedef struct {
    char names[DICT_SCAN_MAX][256];
    char dir[224];
    char rel[BOOK_DICT_REL_MAX];
    char full[224];
    char key[256];
} scan_scratch_t;

static void scan_dir(const char *root, const char *sub, int depth,
                     book_dictionary_item_t *items, size_t *count, size_t cap) {
    if (depth > DICT_SCAN_DEPTH || *count >= cap) return;
    scan_scratch_t *s = catalog_alloc(sizeof(*s));
    if (!s) return;
    int len = sub[0] ? snprintf(s->dir, sizeof(s->dir), "%s/%s", root, sub)
                     : snprintf(s->dir, sizeof(s->dir), "%s", root);
    if (len < 0 || (size_t)len >= sizeof(s->dir)) { free(s); return; }
    DIR *d = opendir(s->dir);
    if (!d) { free(s); return; }
    size_t total = 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL && total < DICT_SCAN_MAX) {
        if (hidden_name(e->d_name)) continue;
        size_t n = strlen(e->d_name);
        if (n >= sizeof(s->names[0])) continue;
        memcpy(s->names[total], e->d_name, n + 1);
        ++total;
    }
    closedir(d);
    /* 字典序稳定排序，保证未配置时顺序可复现。/ Stable lexicographic order for reproducible defaults. */
    for (size_t i = 1; i < total; ++i) {
        memcpy(s->key, s->names[i], sizeof(s->key));
        size_t j = i;
        while (j && strcmp(s->names[j - 1], s->key) > 0) {
            memcpy(s->names[j], s->names[j - 1], sizeof(s->key));
            --j;
        }
        memcpy(s->names[j], s->key, sizeof(s->key));
    }
    for (size_t i = 0; i < total; ++i) {
        if (*count >= cap) break;
        int r = sub[0] ? snprintf(s->rel, sizeof(s->rel), "%s/%s", sub, s->names[i])
                       : snprintf(s->rel, sizeof(s->rel), "%s", s->names[i]);
        if (r < 0 || (size_t)r >= sizeof(s->rel)) continue;
        r = snprintf(s->full, sizeof(s->full), "%s/%s", root, s->rel);
        if (r < 0 || (size_t)r >= sizeof(s->full)) continue;
        if (is_dir(s->full)) {
            if (depth < DICT_SCAN_DEPTH) scan_dir(root, s->rel, depth + 1, items, count, cap);
        } else if (is_regular(s->full) && (has_suffix(s->names[i], ".ifo") || has_suffix(s->names[i], ".mgdict"))) {
            add_item(root, items, count, cap, s->rel);
        }
    }
    free(s);
}

static void load_saved(book_dictionary_item_t *items, size_t count) {
    nvs_handle_t h;
    if (nvs_open(DICT_NVS_NS, NVS_READONLY, &h) != ESP_OK) return;
    char *cfg = catalog_alloc(DICT_CFG_MAX);
    if (!cfg) { nvs_close(h); return; }
    size_t size = DICT_CFG_MAX;
    esp_err_t err = nvs_get_str(h, DICT_NVS_KEY, cfg, &size);
    nvs_close(h);
    if (err != ESP_OK || size == 0 || size >= DICT_CFG_MAX) { free(cfg); return; }
    /* 格式：rel:1|rel:0；按保存顺序重排并应用开关。 */
    /* Format: rel:1|rel:0; reorder and apply flags in saved order. */
    book_dictionary_item_t *ordered = catalog_alloc(sizeof(*ordered) * BOOK_DICT_CATALOG_MAX);
    if (!ordered) { free(cfg); return; }
    size_t used = 0;
    char *save = NULL;
    for (char *part = strtok_r(cfg, "|", &save); part; part = strtok_r(NULL, "|", &save)) {
        char *colon = strrchr(part, ':');
        if (!colon || (colon[1] != '0' && colon[1] != '1')) continue;
        *colon = 0;
        for (size_t i = 0; i < count && used < BOOK_DICT_CATALOG_MAX; ++i) {
            if (!strcmp(items[i].rel, part)) {
                ordered[used++] = items[i];
                ordered[used - 1].enabled = colon[1] == '1';
                break;
            }
        }
    }
    bool seen[BOOK_DICT_CATALOG_MAX] = {0};
    for (size_t i = 0; i < used; ++i)
        for (size_t j = 0; j < count; ++j)
            if (!strcmp(items[j].rel, ordered[i].rel)) { seen[j] = true; break; }
    for (size_t j = 0; j < count && used < BOOK_DICT_CATALOG_MAX; ++j)
        if (!seen[j]) ordered[used++] = items[j];
    memcpy(items, ordered, used * sizeof(*items));
    free(ordered);
    free(cfg);
}

size_t book_dictionary_catalog_list_at(const char *root, book_dictionary_item_t *out, size_t cap) {
    if (!root || !out || !cap) return 0;
    size_t count = 0;
    /* 手工包与旧版兼容路径优先，随后递归扫描目录及一层子文件夹。 */
    /* Manual packages and legacy paths first, then recursive scan of root and one subfolder level. */
    static const char *const fixed[] = {
        "chinese.mgdict", "installed/chinese.mgdict", ".previous/chinese.mgdict",
        "english-zh.mgdict", "english-en.mgdict"
    };
    for (size_t i = 0; i < sizeof(fixed) / sizeof(fixed[0]); ++i) {
        char full[224];
        int len = snprintf(full, sizeof(full), "%s/%s", root, fixed[i]);
        if (len >= 0 && (size_t)len < sizeof(full) && is_regular(full))
            add_item(root, out, &count, cap, fixed[i]);
    }
    if (cap < BOOK_DICT_CATALOG_MAX) {
        book_dictionary_item_t *all = catalog_alloc(sizeof(*all) * BOOK_DICT_CATALOG_MAX);
        if (all) {
            size_t n = 0;
            scan_dir(root, "", 1, all, &n, BOOK_DICT_CATALOG_MAX);
            for (size_t i = 0; i < n && count < cap; ++i) add_item(root, out, &count, cap, all[i].rel);
            free(all);
        }
    } else {
        scan_dir(root, "", 1, out, &count, cap);
    }
    load_saved(out, count);
    return count;
}

size_t book_dictionary_catalog_list(book_dictionary_item_t *out, size_t cap) {
    return book_dictionary_catalog_list_at(DICT_ROOT, out, cap);
}

bool book_dictionary_catalog_save(const book_dictionary_item_t *items, size_t count) {
    if (!items || count > BOOK_DICT_CATALOG_MAX) return false;
    char *cfg = catalog_alloc(DICT_CFG_MAX);
    if (!cfg) return false;
    size_t used = 0;
    for (size_t i = 0; i < count; ++i) {
        if (strpbrk(items[i].rel, "|:") || !items[i].rel[0]) { free(cfg); return false; }
        int n = snprintf(cfg + used, DICT_CFG_MAX - used, "%s%s:%d",
                         used ? "|" : "", items[i].rel, items[i].enabled ? 1 : 0);
        if (n < 0 || (size_t)n >= DICT_CFG_MAX - used) { free(cfg); return false; }
        used += (size_t)n;
    }
    if (!epd_flash_begin()) { free(cfg); return false; }
    nvs_handle_t h;
    esp_err_t err = nvs_open(DICT_NVS_NS, NVS_READWRITE, &h);
    if (err == ESP_OK) {
        err = used ? nvs_set_str(h, DICT_NVS_KEY, cfg) : nvs_erase_key(h, DICT_NVS_KEY);
        if (err == ESP_OK) err = nvs_commit(h);
        nvs_close(h);
    }
    epd_flash_end();
    free(cfg);
#ifdef ESP_PLATFORM
    if (err != ESP_OK) ESP_LOGW(TAG, "save config: %s", esp_err_to_name(err));
#endif
    return err == ESP_OK;
}

static bool kind_matches(const char *rel, book_dictionary_kind_t kind) {
    char base[BOOK_DICT_REL_MAX];
    base_name(rel, base, sizeof(base));
    if (!has_suffix(rel, ".mgdict")) return true; /* StarDict 对中英查询均适用 */
    if (!strcmp(base, "chinese.mgdict")) return kind == BOOK_DICTIONARY_CHINESE;
    if (!strcmp(base, "english-zh.mgdict")) return kind == BOOK_DICTIONARY_EN_ZH;
    if (!strcmp(base, "english-en.mgdict")) return kind == BOOK_DICTIONARY_EN_EN;
    if (strstr(base, "en-en") || strstr(base, "en_EN") || strstr(base, "EN-EN")) return kind == BOOK_DICTIONARY_EN_EN;
    if (strstr(base, "en-zh") || strstr(base, "en_ZH") || strstr(base, "EN-ZH")) return kind == BOOK_DICTIONARY_EN_ZH;
    if (strstr(base, "chinese") || strstr(base, "zh") || strstr(base, "ZH")) return kind == BOOK_DICTIONARY_CHINESE;
    /* 根目录保留给手工命名包与 StarDict .ifo；子文件夹内的自定义 MGDICT 才按关键词/通用纳入。 */
    /* Root is reserved for manual named packages and StarDict .ifo; custom MGDICTs live in subfolders. */
    return strchr(rel, '/') != NULL;
}

bool book_dictionary_catalog_candidate_at(const char *root, book_dictionary_kind_t kind,
    size_t index, char *path, size_t capacity) {
    if (!root || !path || !capacity) return false;
    book_dictionary_item_t *items = catalog_alloc(sizeof(*items) * BOOK_DICT_CATALOG_MAX);
    if (!items) return false;
    size_t count = book_dictionary_catalog_list_at(root, items, BOOK_DICT_CATALOG_MAX);
    bool found = false;
    size_t ordinal = 0;
    for (size_t i = 0; i < count; ++i) {
        if (!items[i].enabled || !kind_matches(items[i].rel, kind)) continue;
        if (ordinal++ != index) continue;
        int len = snprintf(path, capacity, "%s/%s", root, items[i].rel);
        found = len >= 0 && (size_t)len < capacity;
        break;
    }
    free(items);
    return found;
}

void book_dictionary_catalog_counts(size_t *enabled, size_t *total) {
    if (enabled) *enabled = 0;
    if (total) *total = 0;
    book_dictionary_item_t *items = catalog_alloc(sizeof(*items) * BOOK_DICT_CATALOG_MAX);
    if (!items) return;
    size_t count = book_dictionary_catalog_list(items, BOOK_DICT_CATALOG_MAX);
    size_t on = 0;
    for (size_t i = 0; i < count; ++i) if (items[i].enabled) ++on;
    free(items);
    if (enabled) *enabled = on;
    if (total) *total = count;
}

bool book_dictionary_catalog_candidate(book_dictionary_kind_t kind, size_t index, char *path, size_t capacity) {
    return book_dictionary_catalog_candidate_at(DICT_ROOT, kind, index, path, capacity);
}
