/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：阅读书签兼容入口，拥有旧 NVS 路径与 TF 回退／迁移顺序。
 * English: Reader bookmark compatibility, owning the legacy NVS route and card fallback/migration ordering.
 */
#include "book_bookmark_compat.h"
#include "book_bookmark_store.h"
#include "nvs.h"
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

static void bookmark_key(const char* path, char key[11]) {
    uint32_t hash = UINT32_C(2166136261);
    for (const unsigned char* p = (const unsigned char*)path; *p; ++p)
        hash = (hash ^ *p) * UINT32_C(16777619);
    snprintf(key, 11, "m_%08lx", (unsigned long)hash);
}
reader_bookmarks_unbounded_t *book_bookmark_alloc(uint32_t count) {
    size_t bytes = 0;
    if (!reader_bookmarks_unbounded_size(count, &bytes)) return NULL;
    reader_bookmarks_unbounded_t *marks = calloc(1, bytes);
    if (!marks) return NULL;
    marks->magic = BOOKMARK_MAGIC_V3;
    marks->count = count;
    return marks;
}
static reader_bookmarks_unbounded_t *bookmark_from_legacy(const legacy_reader_bookmark_t *old) {
    if (!old) return NULL;
    reader_bookmarks_unbounded_t *marks = book_bookmark_alloc(1);
    if (!marks) return NULL;
    marks->file_size = old->file_size;
    memcpy(marks->path,old->path,strlen(old->path)+1);
    marks->entries[0] = (reader_bookmark_entry_t){.chapter = old->chapter, .byte_off = old->byte_off};
    return marks;
}
static reader_bookmarks_unbounded_t *bookmark_from_v2(const reader_bookmarks_t *old) {
    if (!old || old->count > BOOKMARK_LEGACY_MAX) return NULL;
    reader_bookmarks_unbounded_t *marks = book_bookmark_alloc(old->count);
    if (!marks) return NULL;
    marks->file_size = old->file_size;
    memcpy(marks->path,old->path,strlen(old->path)+1);
    memcpy(marks->entries, old->entries, (size_t)old->count * sizeof(old->entries[0]));
    return marks;
}
static esp_err_t bookmark_read_handle(nvs_handle_t h,const char *path,uint32_t file_size,reader_bookmarks_unbounded_t **out) {
    char key[11]; bookmark_key(path, key);
    size_t size = 0;
    esp_err_t err = nvs_get_blob(h, key, NULL, &size);
    if (err != ESP_OK) return err == ESP_ERR_NVS_NOT_FOUND ? ESP_ERR_NOT_FOUND : err;
    if (size < sizeof(uint32_t)) return ESP_ERR_INVALID_STATE;
    void *raw = malloc(size);
    if (!raw) return ESP_ERR_NO_MEM;
    err = nvs_get_blob(h, key, raw, &size);
    if (err == ESP_OK) {
        reader_bookmarks_unbounded_t *v3 = raw;
        reader_bookmarks_t *v2 = raw;
        legacy_reader_bookmark_t *v1 = raw;
        const char *owner = reader_bookmarks_owner(raw, size);
        if (!owner || strcmp(owner, path)) err = ESP_ERR_INVALID_STATE;
        else if (v3->file_size != file_size) err = ESP_ERR_INVALID_SIZE;
        else if (out) {
            if (v3->magic == BOOKMARK_MAGIC_V3 || v3->magic == BOOKMARK_MAGIC_V4) { *out = v3; raw = NULL; }
            else *out = v2->magic == UINT32_C(0x52504d32) ? bookmark_from_v2(v2) : bookmark_from_legacy(v1);
            if (!*out) err = ESP_ERR_NO_MEM;
        }
    }
    free(raw);
    return err;
}
static bool card_owner(const char *path) {
    return !strncmp(path,"/sdcard/",8);
}
static esp_err_t bookmark_legacy_erase(const char *path,uint32_t file_size) {
    nvs_handle_t h;
    esp_err_t err = nvs_open("rp_marks", NVS_READONLY, &h);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;
    err = bookmark_read_handle(h,path,file_size,NULL);
    nvs_close(h);
    if (err == ESP_ERR_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK && err != ESP_ERR_INVALID_SIZE) return err;
    err = nvs_open("rp_marks", NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    char key[11]; bookmark_key(path, key);
    err = nvs_erase_key(h, key);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}
// 仅迁移当前已挂载 TF 卡上文件存在且大小匹配的旧 NVS 书签；内置书、异卡或损坏侧车一律保留不动。
// Migrate only legacy NVS bookmarks whose TF-card book is present with matching size; leave internal books, other cards, and corrupt sidecars untouched.
size_t book_bookmark_migrate_card_nvs(void) {
    size_t migrated = 0;
    for (unsigned pass = 0; pass < 16; ++pass) {
        nvs_handle_t h;
        if (nvs_open("rp_marks", NVS_READONLY, &h) != ESP_OK) break;
        char erase_keys[16][16];
        size_t erase_count = 0;
        nvs_iterator_t it = NULL;
        for (esp_err_t next = nvs_entry_find_in_handle(h, NVS_TYPE_ANY, &it);
             next == ESP_OK && erase_count < 16; next = nvs_entry_next(&it)) {
            nvs_entry_info_t info = {0};
            if (nvs_entry_info(it, &info) != ESP_OK) continue;
            if (info.type != NVS_TYPE_BLOB || strncmp(info.key, "m_", 2) || strlen(info.key) != 10) continue;
            size_t size = 0;
            if (nvs_get_blob(h, info.key, NULL, &size) != ESP_OK || size < sizeof(uint32_t) || size > 65536u) continue;
            void *raw = malloc(size);
            if (!raw) break;
            if (nvs_get_blob(h, info.key, raw, &size) != ESP_OK) { free(raw); continue; }
            const char *owner = reader_bookmarks_owner(raw, size);
            char expected[11];
            if (!owner || strncmp(owner, "/sdcard/", 8)) { free(raw); continue; }
            bookmark_key(owner, expected);
            if (strcmp(expected, info.key)) { free(raw); continue; }
            uint32_t magic = 0, file_size = 0;
            memcpy(&magic, raw, sizeof(magic));
            if (magic == BOOKMARK_MAGIC_V3 || magic == BOOKMARK_MAGIC_V4) file_size = ((const reader_bookmarks_unbounded_t *)raw)->file_size;
            else if (magic == UINT32_C(0x52504d32)) file_size = ((const reader_bookmarks_t *)raw)->file_size;
            else if (magic == UINT32_C(0x52504d31)) file_size = ((const legacy_reader_bookmark_t *)raw)->file_size;
            else { free(raw); continue; }
            struct stat st;
            if (stat(owner, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 0 ||
                (uint64_t)st.st_size != (uint64_t)file_size) {
                free(raw);
                continue;
            }
            reader_bookmarks_unbounded_t *existing = NULL;
            esp_err_t load_err = book_bookmark_store_load(owner, file_size, &existing);
            free(existing);
            bool ready_to_erase = false;
            if (load_err == ESP_OK) {
                ready_to_erase = true;
            } else if (load_err == ESP_ERR_NOT_FOUND) {
                reader_bookmarks_unbounded_t *converted = NULL;
                const reader_bookmarks_unbounded_t *marks = NULL;
                if (magic == BOOKMARK_MAGIC_V3 || magic == BOOKMARK_MAGIC_V4) marks = raw;
                else if (magic == UINT32_C(0x52504d32)) marks = converted = bookmark_from_v2(raw);
                else marks = converted = bookmark_from_legacy(raw);
                if (marks && (!marks->count || book_bookmark_store_save(marks) == ESP_OK))
                    ready_to_erase = true;
                free(converted);
            }
            free(raw);
            if (ready_to_erase) memcpy(erase_keys[erase_count++],info.key,11);
        }
        if (it) nvs_release_iterator(it);
        nvs_close(h);
        if (!erase_count) break;
        if (nvs_open("rp_marks", NVS_READWRITE, &h) != ESP_OK) break;
        size_t erased = 0;
        for (size_t i = 0; i < erase_count; ++i) {
            if (nvs_erase_key(h, erase_keys[i]) == ESP_OK) ++erased;
        }
        esp_err_t commit_err = erased ? nvs_commit(h) : ESP_OK;
        nvs_close(h);
        if (commit_err != ESP_OK || !erased) break;
        migrated += erased;
        if (erase_count < 16) break;
    }
    return migrated;
}
esp_err_t book_bookmark_compat_load(const char *path,uint32_t file_size,reader_bookmarks_unbounded_t **out) {
    if (!out) return ESP_ERR_INVALID_ARG;
    *out = NULL;
    if (!path || !*path) return ESP_ERR_INVALID_ARG;
    if (card_owner(path)) {
        esp_err_t err = book_bookmark_store_load(path,file_size,out);
        if (err == ESP_ERR_INVALID_SIZE) return ESP_ERR_NOT_FOUND;
        if (err != ESP_ERR_NOT_FOUND) return err;
    }
    nvs_handle_t h;
    esp_err_t err = nvs_open("rp_marks", NVS_READONLY, &h);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_ERR_NOT_FOUND;
    if (err != ESP_OK) return err;
    err = bookmark_read_handle(h,path,file_size,out);
    nvs_close(h);
    return err == ESP_ERR_INVALID_SIZE ? ESP_ERR_NOT_FOUND : err;
}
esp_err_t book_bookmark_compat_save(const reader_bookmarks_unbounded_t *marks) {
    if (!marks || marks->path[0]!='/' || !memchr(marks->path,0,sizeof(marks->path))) return ESP_ERR_INVALID_ARG;
    const char *path=marks->path;
    if (card_owner(path)) {
        esp_err_t err = book_bookmark_store_save(marks);
        // 已提交的卡记录优先；旧键清理失败可在后续编辑重试。/ The committed file wins; later edits can retry legacy cleanup.
        if (err == ESP_OK) (void)bookmark_legacy_erase(path,marks->file_size);
        return err;
    }
    nvs_handle_t h;
    esp_err_t err = nvs_open("rp_marks", NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    char key[11]; bookmark_key(path, key);
    size_t bytes;
    err = reader_bookmarks_record_size(marks->magic,marks->count,&bytes) ? nvs_set_blob(h, key, marks, bytes) : ESP_ERR_INVALID_SIZE;
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}
esp_err_t book_bookmark_compat_remove(const char *path,uint32_t file_size) {
    if (!path || !*path) return ESP_ERR_INVALID_ARG;
    // 先清旧键，避免最后一个卡书签删除后复活。/ Clear legacy first so removing the last card bookmark cannot resurrect it.
    esp_err_t err = bookmark_legacy_erase(path,file_size);
    return err==ESP_OK && card_owner(path)?book_bookmark_store_remove(path):err;
}
