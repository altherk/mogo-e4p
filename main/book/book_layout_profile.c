/*
 * SPDX-FileCopyrightText: 2026 mogo
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * 中文：每本书独立排版快照存储。文件 /sdcard/.readpico/book-layouts.bin，
 *      FNV-1a 路径哈希匹配 + 完整路径校验碰撞，CRC 校验；.tmp 暂存、经 .bak 中转发布
 *      （FatFs 不能 rename 覆盖已有目标），中断留下的 .bak 可读回。
 * English: Per-book typography snapshot store at /sdcard/.readpico/book-layouts.bin,
 *          FNV-1a path hash with full-path collision check, CRC; .tmp staged and published
 *          through .bak (FatFs cannot rename over an existing target), readable after interruption.
 */
#include "book_layout_profile.h"
#include "esp_heap_caps.h"
#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef BOOK_LAYOUT_PARENT
#define BOOK_LAYOUT_PARENT "/sdcard/.readpico"
#endif
#ifndef BOOK_LAYOUT_PATH
#define BOOK_LAYOUT_PATH BOOK_LAYOUT_PARENT "/book-layouts.bin"
#endif
#define BOOK_LAYOUT_TMP BOOK_LAYOUT_PATH ".tmp"
/* FatFs 不能让 rename 覆盖已存在目标：发布时主文件先改名为 .bak，再改名 .tmp，成功后才删 .bak。
   中断留下的 .bak 由读侧兜底。/ FatFs cannot rename over an existing target: publish moves the
   primary to .bak first, then the .tmp into place and removes .bak only after success; readers
   fall back to a leftover .bak from an interrupted publish. */
#define BOOK_LAYOUT_BAK BOOK_LAYOUT_PATH ".bak"
#define BOOK_LAYOUT_MAGIC UINT32_C(0x424c5031) /* "BLP1" */
#define BOOK_LAYOUT_PATH_MAX 288u

/* PSRAM 清零分配。宿主替身头只提供 malloc/realloc，故不直接用 heap_caps_calloc，
   避免与各宿主测试自带的堆替身重复定义。/ Zeroed PSRAM allocation. Host shims only provide
   malloc/realloc, so heap_caps_calloc is avoided to keep host shims free of duplicate definitions. */
static void *layout_calloc(size_t count, size_t size) {
    if (size && count > SIZE_MAX / size) return NULL;
    void *p = heap_caps_malloc(count * size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p) memset(p, 0, count * size);
    return p;
}

/* 磁盘上的紧凑快照：语义字段（不经 NVS 偏移编码），字符串定长。 */
typedef struct __attribute__((packed)) {
    uint64_t path_hash;
    char path[BOOK_LAYOUT_PATH_MAX];
    uint8_t used;
    uint8_t book_px;
    int8_t weight_fine;
    uint8_t antialias;
    uint8_t book_fonts;
    uint8_t margin_left, margin_right, margin_top, margin_bottom;
    uint8_t line_spacing, paragraph_spacing, tracking, indent;
    int8_t indent_adjust;
    uint8_t vertical_text, text_ink, book_styles;
    uint8_t title_style, title_size;
    uint8_t reading_line, reading_line_follow;
    int8_t reading_line_offset;
    uint8_t hide_images, statusbar;
    uint8_t chrome_visible[2], chrome_height[2], chrome_items[2][3];
    uint8_t progress_bar;
    book_guide_t guide;
    char name[READER_PRESET_NAME_MAX];
    char font_path[READER_PRESET_FONT_PATH_MAX];
    char background_path[READER_PRESET_BG_PATH_MAX];
} layout_disk_t;

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint32_t version;
    uint32_t count;
    uint32_t payload_crc;
} layout_header_t;

#define BOOK_LAYOUT_VERSION 1u

static uint64_t path_hash(const char *s) {
    uint64_t h = UINT64_C(1469598103934665603);
    for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
        h ^= *p;
        h *= UINT64_C(1099511628211);
    }
    return h;
}

static uint32_t crc32_update(uint32_t crc, const void *data, size_t len) {
    const unsigned char *p = (const unsigned char *)data;
    crc = ~crc;
    for (size_t i = 0; i < len; ++i) {
        crc ^= p[i];
        for (int b = 0; b < 8; ++b) crc = (crc >> 1) ^ (0xEDB88320u & -(crc & 1u));
    }
    return ~crc;
}

static void disk_to_preset(const layout_disk_t *d, reader_preset_t *p) {
    memset(p, 0, sizeof(*p));
    p->used = d->used != 0;
    p->book_px = d->book_px;
    p->weight_fine = d->weight_fine;
    p->antialias = d->antialias;
    p->book_fonts = d->book_fonts;
    p->margin_left = d->margin_left; p->margin_right = d->margin_right;
    p->margin_top = d->margin_top; p->margin_bottom = d->margin_bottom;
    p->line_spacing = d->line_spacing; p->paragraph_spacing = d->paragraph_spacing;
    p->tracking = d->tracking; p->indent = d->indent;
    p->indent_adjust = d->indent_adjust;
    p->vertical_text = d->vertical_text; p->text_ink = d->text_ink;
    p->book_styles = d->book_styles;
    p->title_style = d->title_style; p->title_size = d->title_size;
    p->reading_line = d->reading_line; p->reading_line_follow = d->reading_line_follow;
    p->reading_line_offset = d->reading_line_offset;
    p->hide_images = d->hide_images; p->statusbar = d->statusbar;
    memcpy(p->chrome_visible, d->chrome_visible, sizeof(p->chrome_visible));
    memcpy(p->chrome_height, d->chrome_height, sizeof(p->chrome_height));
    memcpy(p->chrome_items, d->chrome_items, sizeof(p->chrome_items));
    p->progress_bar = d->progress_bar;
    p->guide = d->guide;
    snprintf(p->name, sizeof(p->name), "%s", d->name);
    snprintf(p->font_path, sizeof(p->font_path), "%s", d->font_path);
    snprintf(p->background_path, sizeof(p->background_path), "%s", d->background_path);
    reader_preset_sanitize(p);
}

static void preset_to_disk(const char *path, const reader_preset_t *p, layout_disk_t *d) {
    memset(d, 0, sizeof(*d));
    d->path_hash = path_hash(path);
    snprintf(d->path, sizeof(d->path), "%s", path);
    d->used = p->used ? 1 : 0;
    d->book_px = p->book_px;
    d->weight_fine = p->weight_fine;
    d->antialias = p->antialias;
    d->book_fonts = p->book_fonts;
    d->margin_left = p->margin_left; d->margin_right = p->margin_right;
    d->margin_top = p->margin_top; d->margin_bottom = p->margin_bottom;
    d->line_spacing = p->line_spacing; d->paragraph_spacing = p->paragraph_spacing;
    d->tracking = p->tracking; d->indent = p->indent;
    d->indent_adjust = p->indent_adjust;
    d->vertical_text = p->vertical_text; d->text_ink = p->text_ink;
    d->book_styles = p->book_styles;
    d->title_style = p->title_style; d->title_size = p->title_size;
    d->reading_line = p->reading_line; d->reading_line_follow = p->reading_line_follow;
    d->reading_line_offset = p->reading_line_offset;
    d->hide_images = p->hide_images; d->statusbar = p->statusbar;
    memcpy(d->chrome_visible, p->chrome_visible, sizeof(d->chrome_visible));
    memcpy(d->chrome_height, p->chrome_height, sizeof(d->chrome_height));
    memcpy(d->chrome_items, p->chrome_items, sizeof(d->chrome_items));
    d->progress_bar = p->progress_bar;
    d->guide = p->guide;
    snprintf(d->name, sizeof(d->name), "%s", p->name);
    snprintf(d->font_path, sizeof(d->font_path), "%s", p->font_path);
    snprintf(d->background_path, sizeof(d->background_path), "%s", p->background_path);
}

static bool path_valid(const char *path) {
    return path && path[0] && strnlen(path, BOOK_LAYOUT_PATH_MAX) < BOOK_LAYOUT_PATH_MAX;
}

static esp_err_t load_from(const char *file, const char *book_path, reader_preset_t *out) {
    FILE *f = fopen(file, "rb");
    if (!f) return errno == ENOENT ? ESP_ERR_NOT_FOUND : ESP_FAIL;
    layout_header_t hdr;
    esp_err_t err = ESP_ERR_NOT_FOUND;
    if (fread(&hdr, 1, sizeof(hdr), f) != sizeof(hdr) || hdr.magic != BOOK_LAYOUT_MAGIC ||
        hdr.version != BOOK_LAYOUT_VERSION || hdr.count > BOOK_LAYOUT_PROFILE_MAX) {
        err = ESP_ERR_INVALID_STATE;
        goto done;
    }
    /* 删掉最后一条记录后仓库是空的：这是"没有快照"，不是"文件损坏"。
       rewrite() 允许写出 count==0 的文件，读侧必须与之一致，否则每次读都会被当成坏文件。
       An emptied store means "no snapshot", not "corrupt": rewrite() can publish count==0. */
    if (hdr.count == 0) {
        if (hdr.payload_crc != crc32_update(0, NULL, 0)) err = ESP_ERR_INVALID_STATE;
        goto done;
    }
    const uint64_t hash = path_hash(book_path);
    uint32_t crc = 0;
    for (uint32_t i = 0; i < hdr.count; ++i) {
        layout_disk_t d;
        if (fread(&d, 1, sizeof(d), f) != sizeof(d)) { err = ESP_ERR_INVALID_STATE; goto done; }
        crc = crc32_update(crc, &d, sizeof(d));
        if (d.path_hash == hash && !strcmp(d.path, book_path)) {
            disk_to_preset(&d, out);
            err = ESP_OK;
        }
    }
    /* 校验和覆盖整个载荷，任何不匹配都视为文件损坏，即使命中了记录也不采信。 */
    if (crc != hdr.payload_crc) err = ESP_ERR_INVALID_STATE;
done:
    fclose(f);
    return err;
}

esp_err_t book_layout_profile_load(const char *book_path, reader_preset_t *out) {
    if (!path_valid(book_path) || !out) return ESP_ERR_INVALID_ARG;
    const esp_err_t err = load_from(BOOK_LAYOUT_PATH, book_path, out);
    // 主文件缺失可能是上次发布中断（已改名为 .bak、新文件尚未就位）：回退读 .bak 恢复。
    // A missing primary may be an interrupted publish (renamed to .bak before the new file landed):
    // recover from .bak. A present but corrupt primary still reports corruption, never a stale backup.
    if (err == ESP_ERR_NOT_FOUND) {
        const esp_err_t bak = load_from(BOOK_LAYOUT_BAK, book_path, out);
        if (bak != ESP_ERR_NOT_FOUND) return bak;
    }
    return err;
}

bool book_layout_profile_has(const char *book_path) {
    reader_preset_t p;
    return book_layout_profile_load(book_path, &p) == ESP_OK;
}

/* 读取并校验现有仓库，按实际记录数分配（空仓库也留一格给新增）：
   旧实现每次写都按 BOOK_LAYOUT_PROFILE_MAX(256) 条预分配约 200 KiB PSRAM，开书末尾 PSRAM
   紧张或碎片化时会分配失败，排版快照便静默丢失。现在通常只分配 1~2 条（约 1~2 KiB）。
   Read and validate the existing store, allocating only the actual record count (plus one spare
   slot for an append). The old fixed 256-record allocation (~200 KiB PSRAM) could fail right
   after opening a book, silently losing layout snapshots; now it is typically 1-2 KiB. */
static esp_err_t read_store(layout_disk_t **items_out, uint32_t *count_out) {
    *items_out = NULL;
    *count_out = 0;
    FILE *f = fopen(BOOK_LAYOUT_PATH, "rb");
    if (!f) {
        if (errno != ENOENT) return ESP_FAIL;
        // 上次发布中断只留下 .bak 时，以它为当前仓库继续读写，避免静默丢掉旧快照。
        // After an interrupted publish only .bak exists: treat it as the current store so its records survive.
        f = fopen(BOOK_LAYOUT_BAK, "rb");
        if (!f) {
            if (errno != ENOENT) return ESP_FAIL;
            layout_disk_t *empty = layout_calloc(1, sizeof(layout_disk_t));
            if (!empty) return ESP_ERR_NO_MEM;
            *items_out = empty;
            return ESP_OK;
        }
    }
    layout_header_t hdr;
    if (fread(&hdr, 1, sizeof(hdr), f) != sizeof(hdr) || hdr.magic != BOOK_LAYOUT_MAGIC ||
        hdr.version != BOOK_LAYOUT_VERSION || hdr.count > BOOK_LAYOUT_PROFILE_MAX) {
        fclose(f);
        return ESP_ERR_INVALID_STATE;
    }
    const uint32_t slots = hdr.count < BOOK_LAYOUT_PROFILE_MAX ? hdr.count + 1u : hdr.count;
    layout_disk_t *items = layout_calloc(slots, sizeof(layout_disk_t));
    if (!items) { fclose(f); return ESP_ERR_NO_MEM; }
    esp_err_t err = ESP_OK;
    uint32_t count = 0;
    uint32_t crc = 0;
    for (; count < hdr.count; ++count) {
        if (fread(&items[count], 1, sizeof(items[count]), f) != sizeof(items[count])) {
            err = ESP_ERR_INVALID_STATE;
            break;
        }
        crc = crc32_update(crc, &items[count], sizeof(items[count]));
    }
    if (err == ESP_OK && crc != hdr.payload_crc) err = ESP_ERR_INVALID_STATE;
    fclose(f);
    if (err != ESP_OK) { free(items); return err; }
    *items_out = items;
    *count_out = count;
    return ESP_OK;
}

/* 读取全部记录到数组，做增删改后整体原子重写。 */
static esp_err_t rewrite(const char *book_path, const reader_preset_t *snapshot, bool erase) {
    layout_disk_t *items = NULL;
    uint32_t count = 0;
    const esp_err_t loaded = read_store(&items, &count);
    if (loaded != ESP_OK) return loaded;
    const uint64_t hash = path_hash(book_path);
    uint32_t found = count;
    for (uint32_t i = 0; i < count; ++i)
        if (items[i].path_hash == hash && !strcmp(items[i].path, book_path)) { found = i; break; }
    if (erase) {
        if (found < count) { memmove(&items[found], &items[found + 1], (count - found - 1) * sizeof(layout_disk_t)); --count; }
    } else {
        layout_disk_t d;
        preset_to_disk(book_path, snapshot, &d);
        if (found < count) items[found] = d;
        else if (count < BOOK_LAYOUT_PROFILE_MAX) items[count++] = d;
        else { free(items); return ESP_ERR_NO_MEM; }
    }
    FILE *out = fopen(BOOK_LAYOUT_TMP, "wb");
    if (!out) {
        /* 首次写入时 .readpico 可能尚未建立，补建一次后重试。 */
        struct stat st;
        if (stat(BOOK_LAYOUT_PARENT, &st) == 0 ? !S_ISDIR(st.st_mode)
                                               : (mkdir(BOOK_LAYOUT_PARENT, 0755) != 0 && errno != EEXIST)) {
            free(items);
            return ESP_FAIL;
        }
        out = fopen(BOOK_LAYOUT_TMP, "wb");
        if (!out) { free(items); return ESP_FAIL; }
    }
    layout_header_t hdr = {.magic = BOOK_LAYOUT_MAGIC, .version = BOOK_LAYOUT_VERSION, .count = count, .payload_crc = 0};
    for (uint32_t i = 0; i < count; ++i)
        hdr.payload_crc = crc32_update(hdr.payload_crc, &items[i], sizeof(items[i]));
    bool ok = fwrite(&hdr, 1, sizeof(hdr), out) == sizeof(hdr);
    for (uint32_t i = 0; ok && i < count; ++i)
        ok = fwrite(&items[i], 1, sizeof(items[i]), out) == sizeof(items[i]);
    const bool closed = fclose(out) == 0;
    free(items);
    if (!ok || !closed) { (void)remove(BOOK_LAYOUT_TMP); return ESP_FAIL; }
    // FatFs 上 rename 不能覆盖已有目标：旧主文件先挪到 .bak 再发布；发布失败回滚，成功才删 .bak。
    // FatFs cannot rename onto an existing target: move the old primary to .bak, then publish;
    // roll back on failure and drop .bak only after success.
    struct stat st;
    const bool had_primary = stat(BOOK_LAYOUT_PATH, &st) == 0;
    if (had_primary) {
        (void)remove(BOOK_LAYOUT_BAK);
        if (rename(BOOK_LAYOUT_PATH, BOOK_LAYOUT_BAK) != 0) { (void)remove(BOOK_LAYOUT_TMP); return ESP_FAIL; }
    }
    if (rename(BOOK_LAYOUT_TMP, BOOK_LAYOUT_PATH) != 0) {
        (void)remove(BOOK_LAYOUT_TMP);
        if (had_primary) (void)rename(BOOK_LAYOUT_BAK, BOOK_LAYOUT_PATH);
        return ESP_FAIL;
    }
    (void)remove(BOOK_LAYOUT_BAK);
    return ESP_OK;
}

esp_err_t book_layout_profile_save(const char *book_path, const reader_preset_t *snapshot) {
    if (!path_valid(book_path) || !snapshot) return ESP_ERR_INVALID_ARG;
    reader_preset_t p = *snapshot;
    reader_preset_sanitize(&p);
    p.used = true;
    return rewrite(book_path, &p, false);
}

esp_err_t book_layout_profile_remove(const char *book_path) {
    if (!path_valid(book_path)) return ESP_ERR_INVALID_ARG;
    return rewrite(book_path, NULL, true);
}
