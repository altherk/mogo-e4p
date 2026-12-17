/*
 * SPDX-FileCopyrightText: 2026 mogo
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * 中文：TF 卡阅读划线双轨存储实现：内部精确二进制索引（.readpico/highlights/<hash>.bin）
 *       与对外可读 UTF-8 摘录文件（/sdcard/highlights/<书名>.txt）原子同步。
 * English: Dual-track TF-card highlight store implementation synchronizing the internal binary
 *          coordinate index (.readpico/highlights/<hash>.bin) and human-readable UTF-8 TXT export.
 */
#include "book_highlight_store.h"
#include "../time/device_zone.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

#ifndef HIGHLIGHT_INTERNAL_PARENT
#define HIGHLIGHT_INTERNAL_PARENT "/sdcard/.readpico"
#endif
#ifndef HIGHLIGHT_INTERNAL_ROOT
#define HIGHLIGHT_INTERNAL_ROOT HIGHLIGHT_INTERNAL_PARENT "/highlights"
#endif
#ifndef HIGHLIGHT_EXPORT_ROOT
#define HIGHLIGHT_EXPORT_ROOT "/sdcard/highlights"
#endif
#ifndef HIGHLIGHT_PATH_PREFIX
#define HIGHLIGHT_PATH_PREFIX "/sdcard/"
#endif

#define HIGHLIGHT_MAGIC UINT32_C(0x4D474831) /* "MGH1" */
#define HIGHLIGHT_VERSION_LEGACY UINT32_C(1)
#define HIGHLIGHT_VERSION_STRUCTURE UINT32_C(2)
#define HIGHLIGHT_POSITION_BYTES (2u * RE_XP_WIRE_BYTES)
#define HIGHLIGHT_MAX_FILE_BYTES (4u * 1024u * 1024u)

/* ---- 内存与工具函数 / Memory and utility helpers ---- */

static void *hl_alloc(size_t size) {
    if (!size) size = 1;
#ifdef ESP_PLATFORM
    void *p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p ? p : malloc(size);
#else
    return malloc(size);
#endif
}

static void *hl_realloc(void *ptr, size_t size) {
#ifdef ESP_PLATFORM
    void *p = heap_caps_realloc(ptr, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p ? p : realloc(ptr, size);
#else
    return realloc(ptr, size);
#endif
}

static bool card_path(const char *path) {
    size_t pfx = strlen(HIGHLIGHT_PATH_PREFIX);
    return path && !strncmp(path, HIGHLIGHT_PATH_PREFIX, pfx) && path[pfx] != '\0' &&
           strnlen(path, BOOK_STORE_PATH_MAX) < BOOK_STORE_PATH_MAX;
}

static uint64_t path_hash(const char *path) {
    uint64_t hash = UINT64_C(14695981039346656037);
    for (const unsigned char *p = (const unsigned char *)path; *p; ++p)
        hash = (hash ^ *p) * UINT64_C(1099511628211);
    return hash;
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

// 按 UTF-8 字符边界截断复制。/ Copy string truncated cleanly on a UTF-8 scalar boundary.
static size_t copy_utf8_bounded(char *dst, size_t cap, const char *src, size_t src_len) {
    if (!dst || !cap) return 0;
    if (!src || !src_len) { dst[0] = 0; return 0; }
    size_t max_bytes = cap - 1;
    size_t limit = src_len < max_bytes ? src_len : max_bytes;
    // 若截断落在多字节延续字节处，退回前导字节之前，不越界读取 src[src_len]。
    // Step back before a UTF-8 lead byte if truncated mid-sequence, without reading past src[src_len].
    while (limit > 0 && limit < src_len && ((unsigned char)src[limit] & 0xC0) == 0x80) --limit;
    if (limit > 0) {
        size_t pos = limit;
        while (pos > 0 && ((unsigned char)src[pos - 1] & 0xC0) == 0x80) --pos;
        if (pos > 0) {
            unsigned char lead = (unsigned char)src[pos - 1];
            size_t need = lead < 0x80 ? 1 : (lead & 0xE0) == 0xC0 ? 2 :
                          (lead & 0xF0) == 0xE0 ? 3 : (lead & 0xF8) == 0xF0 ? 4 : 1;
            if (limit - (pos - 1) < need) limit = pos - 1;
        }
    }
    memcpy(dst, src, limit);
    dst[limit] = 0;
    return limit;
}

static char *dup_utf8_bounded(const char *src, size_t src_len, size_t max_bytes) {
    if (!src || !src_len) return NULL;
    size_t cap = (src_len < max_bytes ? src_len : max_bytes) + 1;
    char *out = hl_alloc(cap);
    if (!out) return NULL;
    size_t used = copy_utf8_bounded(out, cap, src, src_len);
    if (!used) { free(out); return NULL; }
    return out;
}

static void derive_title_from_path(const char *path, char *out, size_t cap) {
    if (!out || !cap) return;
    out[0] = 0;
    if (!path || !path[0]) return;
    const char *slash = strrchr(path, '/');
    const char *base = slash ? slash + 1 : path;
    const char *dot = strrchr(base, '.');
    size_t len = (dot && dot > base) ? (size_t)(dot - base) : strlen(base);
    copy_utf8_bounded(out, cap, base, len);
}

static void free_entry(book_highlight_entry_t *e) {
    if (!e) return;
    free(e->quote);
    free(e->note);
    memset(e, 0, sizeof(*e));
}

/* ---- 内存模型操作 / In-memory highlight operations ---- */

void book_highlights_init(book_highlights_t *list, const char *path, uint32_t file_size, const char *book_title) {
    if (!list) return;
    memset(list, 0, sizeof(*list));
    if (path) copy_utf8_bounded(list->path, sizeof(list->path), path, strlen(path));
    list->file_size = file_size;
    if (book_title && book_title[0]) {
        copy_utf8_bounded(list->book_title, sizeof(list->book_title), book_title, strlen(book_title));
    } else if (path && path[0]) {
        derive_title_from_path(path, list->book_title, sizeof(list->book_title));
    }
    list->next_id = 1;
}

void book_highlights_free(book_highlights_t *list) {
    if (!list) return;
    for (size_t i = 0; i < list->count; ++i) free_entry(&list->entries[i]);
    free(list->entries);
    memset(list, 0, sizeof(*list));
}

static bool ensure_capacity(book_highlights_t *list, size_t need) {
    if (need <= list->capacity) return true;
    size_t cap = list->capacity ? list->capacity * 2 : 8;
    while (cap < need) cap *= 2;
    book_highlight_entry_t *next = hl_realloc(list->entries, cap * sizeof(*next));
    if (!next) return false;
    list->entries = next;
    list->capacity = cap;
    return true;
}

// 合并多段注释，按序用换行拼接并截断在 BOOK_HIGHLIGHT_NOTE_MAX 字节内。
// Join multiple non-empty notes in order with newlines, capped at BOOK_HIGHLIGHT_NOTE_MAX.
static char *merge_notes(const char *const *parts, size_t part_count) {
    char buf[BOOK_HIGHLIGHT_NOTE_MAX + 1];
    size_t used = 0;
    buf[0] = 0;
    for (size_t i = 0; i < part_count; ++i) {
        const char *p = parts[i];
        if (!p || !p[0]) continue;
        // 避免完全重复拼接同一句注释。/ Avoid duplicating an identical note string.
        if (used > 0 && strcmp(buf, p) == 0) continue;
        if (used > 0) {
            if (used + 1 >= BOOK_HIGHLIGHT_NOTE_MAX) break;
            buf[used++] = '\n';
            buf[used] = 0;
        }
        size_t rem = BOOK_HIGHLIGHT_NOTE_MAX - used;
        if (!rem) break;
        size_t added = copy_utf8_bounded(buf + used, rem + 1, p, strlen(p));
        used += added;
    }
    if (!used) return NULL;
    char *out = hl_alloc(used + 1);
    if (!out) return NULL;
    memcpy(out, buf, used + 1);
    return out;
}

static bool overlap(const book_highlight_entry_t *entry,uint16_t chapter,uint32_t start,uint32_t end,
                    const book_highlight_projection_t *projection,uint32_t *a,uint32_t *b) {
    if (entry->chapter!=chapter) return false;
    *a=entry->start_byte; *b=entry->end_byte;
    return (!projection || projection->read(entry,a,b)) && *a<end && start<*b;
}

typedef struct {
    const char *text;
    size_t len;
    book_highlight_window_fn read;
    const void *ctx;
} highlight_source_t;

static esp_err_t insert_merged(book_highlights_t *list, uint32_t preferred_id, uint16_t chapter,
                               uint32_t start_byte, uint32_t end_byte, int64_t created_at,
                               const char *chapter_title,const highlight_source_t *source,
                               const char *extra_note,const book_highlight_projection_t *projection,uint32_t *out_id) {
    if (!list || (!source->text && !source->read) || start_byte >= end_byte || end_byte > source->len)
        return ESP_ERR_INVALID_ARG;

    uint32_t merged_start = start_byte;
    uint32_t merged_end = end_byte;
    int64_t merged_time = created_at;
    char merged_ch_title[BOOK_HIGHLIGHT_CHAPTER_TITLE_MAX] = {0};
    if (chapter_title && chapter_title[0]) {
        copy_utf8_bounded(merged_ch_title, sizeof(merged_ch_title), chapter_title, strlen(chapter_title));
    }

    // 扫描同章重叠区间。/ Find all overlapping highlights in the same chapter.
    size_t overlap_count = 0;
    for (size_t i = 0; i < list->count; ++i) {
        const book_highlight_entry_t *e = &list->entries[i];
        uint32_t a,b;
        if (overlap(e,chapter,merged_start,merged_end,projection,&a,&b)) {
            if (a<merged_start) merged_start=a;
            if (b>merged_end) merged_end=b;
            if (!merged_time && e->created_at) merged_time = e->created_at;
            if (!merged_ch_title[0] && e->chapter_title[0]) {
                copy_utf8_bounded(merged_ch_title, sizeof(merged_ch_title),
                                  e->chapter_title, strlen(e->chapter_title));
            }
            ++overlap_count;
        }
    }
    if (merged_end > source->len || merged_start >= merged_end) return ESP_ERR_INVALID_ARG;
    book_highlight_entry_t anchored={.chapter=chapter,.start_byte=merged_start,.end_byte=merged_end};
    if (projection) {
        if (!projection->write(chapter,merged_start,merged_end,&anchored.start_position,&anchored.end_position) ||
            anchored.start_position.fragment!=chapter || anchored.end_position.fragment!=chapter ||
            !re_xpointer_valid(&anchored.start_position) || !re_xpointer_valid(&anchored.end_position) ||
            anchored.end_position.text_off_hint==RE_XP_NO_HINT ||
            anchored.start_position.text_off_hint>=anchored.end_position.text_off_hint) return ESP_ERR_NOT_FOUND;
        anchored.has_position=true;
        // 仅用于排序：旧固件无法打开此超限章节。实际显示、合并和跳转只使用结构区间。
        // Sort keys only: legacy builds cannot open this oversized fragment; paint, merge and jumps use the XPointers.
        anchored.start_byte=anchored.start_position.text_off_hint;
        anchored.end_byte=anchored.end_position.text_off_hint;
    }

    // 收集被合并条目的注释与新注释。/ Collect notes from overlapped entries plus any new note.
    const char **note_parts = NULL;
    size_t note_part_cap = overlap_count + 1;
    size_t note_part_n = 0;
    if (note_part_cap > 0) {
        note_parts = hl_alloc(note_part_cap * sizeof(*note_parts));
        if (!note_parts) return ESP_ERR_NO_MEM;
    }
    for (size_t i = 0; i < list->count; ++i) {
        const book_highlight_entry_t *e = &list->entries[i];
        uint32_t a,b;
        if (overlap(e,chapter,merged_start,merged_end,projection,&a,&b)) {
            if (e->note && e->note[0]) note_parts[note_part_n++] = e->note;
        }
    }
    if (extra_note && extra_note[0]) note_parts[note_part_n++] = extra_note;

    // 截断时保留一字节前瞻，UTF-8 位于边界处仍与读取整章一致。
    // Keep one lookahead byte so clipping at a UTF-8 boundary agrees with reading the whole chapter.
    size_t bytes=merged_end-merged_start;
    const char *quote;
    if (source->read) {
        if (bytes>BOOK_HIGHLIGHT_QUOTE_MAX+1u) bytes=BOOK_HIGHLIGHT_QUOTE_MAX+1u;
        quote=source->read(source->ctx,chapter,merged_start,merged_end,bytes);
        if (!quote) { free(note_parts); return ESP_ERR_NOT_FOUND; }
    } else quote=source->text+merged_start;
    char *new_quote=dup_utf8_bounded(quote,bytes,BOOK_HIGHLIGHT_QUOTE_MAX);
    if (!new_quote) { free(note_parts); return ESP_ERR_NO_MEM; }

    char *new_note = NULL;
    if (note_part_n > 0) {
        new_note = merge_notes(note_parts, note_part_n);
        if (!new_note) { free(new_quote); free(note_parts); return ESP_ERR_NO_MEM; }
    }
    free(note_parts);

    // 保证数组容量（最多净增 1 条）。/ Ensure capacity before mutating the array.
    if (overlap_count == 0 && !ensure_capacity(list, list->count + 1)) {
        free(new_quote);
        free(new_note);
        return ESP_ERR_NO_MEM;
    }

    // 移除所有被合并的旧条目。/ Remove all overlapped entries.
    size_t write = 0;
    for (size_t i = 0; i < list->count; ++i) {
        book_highlight_entry_t *e = &list->entries[i];
        uint32_t a,b;
        if (overlap(e,chapter,merged_start,merged_end,projection,&a,&b)) {
            free_entry(e);
        } else {
            if (write != i) list->entries[write] = *e;
            ++write;
        }
    }
    list->count = write;

    // 确定插入位置以保持 (chapter, start_byte) 升序。/ Insert in sorted (chapter, start_byte) order.
    size_t pos = 0;
    while (pos < list->count) {
        const book_highlight_entry_t *e = &list->entries[pos];
        if (e->chapter > chapter || (e->chapter == chapter && e->start_byte > anchored.start_byte)) break;
        ++pos;
    }
    if (pos < list->count) {
        memmove(&list->entries[pos + 1], &list->entries[pos],
                (list->count - pos) * sizeof(list->entries[0]));
    }

    if (list->next_id == 0) list->next_id = 1;
    uint32_t assigned_id = preferred_id ? preferred_id : list->next_id++;
    if (assigned_id >= list->next_id) list->next_id = assigned_id + 1;

    book_highlight_entry_t *dst = &list->entries[pos];
    *dst=anchored;
    dst->id = assigned_id;
    dst->created_at = merged_time;
    copy_utf8_bounded(dst->chapter_title, sizeof(dst->chapter_title), merged_ch_title, strlen(merged_ch_title));
    dst->quote = new_quote;
    dst->note = new_note;
    ++list->count;
    if (out_id) *out_id = assigned_id;
    return ESP_OK;
}

esp_err_t book_highlights_upsert(book_highlights_t *list, uint16_t chapter, uint32_t start_byte, uint32_t end_byte,
                                 int64_t created_at, const char *chapter_title, const char *chapter_text,
                                 size_t chapter_len, const char *note, uint32_t *out_id) {
    const highlight_source_t source={.text=chapter_text,.len=chapter_len};
    return insert_merged(list,0,chapter,start_byte,end_byte,created_at,chapter_title,&source,note,NULL,out_id);
}

static esp_err_t update_range(book_highlights_t *list,uint32_t id,uint32_t new_start,uint32_t new_end,
    const highlight_source_t *source,const book_highlight_projection_t *projection,uint32_t *out_id) {
    if (!list || !id || (!source->text && !source->read) || new_start >= new_end || new_end > source->len)
        return ESP_ERR_INVALID_ARG;
    size_t idx = list->count;
    for (size_t i = 0; i < list->count; ++i) {
        if (list->entries[i].id == id) { idx = i; break; }
    }
    if (idx == list->count) return ESP_ERR_NOT_FOUND;
    uint32_t a,b;
    if (projection && !projection->read(&list->entries[idx],&a,&b)) return ESP_ERR_NOT_FOUND;

    // 暂存原条目元数据，移出原范围后重新合并。/ Detach target entry, then re-insert with new range.
    book_highlight_entry_t saved = list->entries[idx];
    memmove(&list->entries[idx], &list->entries[idx + 1],
            (list->count - idx - 1) * sizeof(list->entries[0]));
    --list->count;

    esp_err_t err = insert_merged(list, saved.id, saved.chapter, new_start, new_end, saved.created_at,
                                  saved.chapter_title, source, saved.note, projection,out_id);
    if (err != ESP_OK) {
        // 失败时把原条目插回原位。/ Roll back on failure.
        memmove(&list->entries[idx + 1], &list->entries[idx],
                (list->count - idx) * sizeof(list->entries[0]));
        list->entries[idx] = saved;
        ++list->count;
        return err;
    }
    free_entry(&saved);
    return ESP_OK;
}

esp_err_t book_highlights_update_range(book_highlights_t *list,uint32_t id,uint32_t from,uint32_t to,
                                       const char *text,size_t len,uint32_t *out_id) {
    const highlight_source_t source={.text=text,.len=len};
    return update_range(list,id,from,to,&source,NULL,out_id);
}

esp_err_t book_highlights_change_projected(book_highlights_t *list,uint32_t id,uint16_t chapter,
    uint32_t from,uint32_t to,int64_t created_at,const char *chapter_title,
    const char *text,size_t len,const book_highlight_projection_t *projection,uint32_t *out_id) {
    if (!projection || !projection->read || !projection->write) return ESP_ERR_INVALID_ARG;
    const highlight_source_t source={.text=text,.len=len};
    return id?update_range(list,id,from,to,&source,projection,out_id):
        insert_merged(list,0,chapter,from,to,created_at,chapter_title,&source,NULL,projection,out_id);
}

esp_err_t book_highlights_change_window(book_highlights_t *list,uint32_t id,uint16_t chapter,
    uint32_t from,uint32_t to,int64_t created_at,const char *chapter_title,book_highlight_window_fn read,
    const void *ctx,uint32_t *out_id) {
    const highlight_source_t source={.len=UINT32_MAX,.read=read,.ctx=ctx};
    return id?update_range(list,id,from,to,&source,NULL,out_id):
        insert_merged(list,0,chapter,from,to,created_at,chapter_title,&source,NULL,NULL,out_id);
}

esp_err_t book_highlights_set_note(book_highlights_t *list, uint32_t id, const char *note) {
    book_highlight_entry_t *e = book_highlights_find_by_id(list, id);
    if (!e) return ESP_ERR_NOT_FOUND;
    if (!note || !note[0]) {
        free(e->note);
        e->note = NULL;
        return ESP_OK;
    }
    char *copy = dup_utf8_bounded(note, strlen(note), BOOK_HIGHLIGHT_NOTE_MAX);
    if (!copy) return ESP_ERR_NO_MEM;
    free(e->note);
    e->note = copy;
    return ESP_OK;
}

bool book_highlights_delete(book_highlights_t *list, uint32_t id) {
    if (!list || !id) return false;
    for (size_t i = 0; i < list->count; ++i) {
        if (list->entries[i].id == id) {
            free_entry(&list->entries[i]);
            if (i + 1 < list->count) {
                memmove(&list->entries[i], &list->entries[i + 1],
                        (list->count - i - 1) * sizeof(list->entries[0]));
            }
            --list->count;
            return true;
        }
    }
    return false;
}

const book_highlight_entry_t *book_highlights_find_at(const book_highlights_t *list, uint16_t chapter, uint32_t byte_off) {
    if (!list) return NULL;
    for (size_t i = 0; i < list->count; ++i) {
        const book_highlight_entry_t *e = &list->entries[i];
        if (e->chapter == chapter && byte_off >= e->start_byte && byte_off < e->end_byte) return e;
    }
    return NULL;
}

book_highlight_entry_t *book_highlights_find_by_id(book_highlights_t *list, uint32_t id) {
    if (!list || !id) return NULL;
    for (size_t i = 0; i < list->count; ++i) {
        if (list->entries[i].id == id) return &list->entries[i];
    }
    return NULL;
}

/* ---- 磁盘路径与原子写入 / On-disk paths and atomic I/O ---- */

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t file_size;
    uint32_t next_id;
    uint32_t count;
    uint32_t payload_crc;
    char path[BOOK_STORE_PATH_MAX];
    char book_title[BOOK_HIGHLIGHT_TITLE_MAX];
    char export_name[BOOK_HIGHLIGHT_EXPORT_NAME_MAX];
} highlight_file_header_t;

typedef struct {
    uint32_t id;
    uint16_t chapter;
    uint16_t chapter_title_len;
    uint32_t start_byte;
    uint32_t end_byte;
    int64_t created_at;
    uint32_t quote_len;
    uint32_t note_len;
} highlight_disk_entry_t;

typedef char slot_path_t[sizeof(HIGHLIGHT_INTERNAL_ROOT) + sizeof("/0123456789abcdef.bin.tmp")];

static bool slot_path(const char *path, const char *suffix, slot_path_t out) {
    if (!card_path(path)) return false;
    int n = snprintf(out, sizeof(slot_path_t), "%s/%016llx.bin%s",
                     HIGHLIGHT_INTERNAL_ROOT, (unsigned long long)path_hash(path), suffix);
    return n > 0 && (size_t)n < sizeof(slot_path_t);
}

static bool export_full_path(const char *name, char *out, size_t cap) {
    if (!name || !name[0] || strchr(name, '/') || strchr(name, '\\')) return false;
    int n = snprintf(out, cap, "%s/%s", HIGHLIGHT_EXPORT_ROOT, name);
    return n > 0 && (size_t)n < cap;
}

static esp_err_t remove_if_present(const char *path) {
    return !remove(path) || errno == ENOENT ? ESP_OK : ESP_FAIL;
}

static esp_err_t ensure_dir(const char *dir) {
    return !mkdir(dir, 0775) || errno == EEXIST ? ESP_OK : ESP_FAIL;
}

static esp_err_t ensure_roots(void) {
    if (ensure_dir(HIGHLIGHT_INTERNAL_PARENT) != ESP_OK) return ESP_FAIL;
    if (ensure_dir(HIGHLIGHT_INTERNAL_ROOT) != ESP_OK) return ESP_FAIL;
    return ensure_dir(HIGHLIGHT_EXPORT_ROOT);
}

static void sanitize_export_stem(const char *title, char *out, size_t cap) {
    if (!out || cap < 2) return;
    char raw[96];
    size_t used = 0;
    if (title) {
        for (const unsigned char *p = (const unsigned char *)title; *p && used + 1 < sizeof(raw); ) {
            if (*p < 0x20 || strchr("/\\:*?\"<>|", (char)*p)) {
                if (used > 0 && raw[used - 1] != '_') raw[used++] = '_';
                ++p;
                continue;
            }
            size_t bytes = *p < 0x80 ? 1 : (*p & 0xE0) == 0xC0 ? 2 :
                           (*p & 0xF0) == 0xE0 ? 3 : (*p & 0xF8) == 0xF0 ? 4 : 1;
            if (used + bytes >= sizeof(raw)) break;
            for (size_t k = 0; k < bytes && p[k]; ++k) raw[used++] = (char)p[k];
            p += bytes;
        }
    }
    while (used > 0 && (raw[used - 1] == ' ' || raw[used - 1] == '.' || raw[used - 1] == '_')) --used;
    size_t start = 0;
    while (start < used && (raw[start] == ' ' || raw[start] == '.' || raw[start] == '_')) ++start;
    if (start >= used) {
        copy_utf8_bounded(out, cap, "book", 4);
        return;
    }
    copy_utf8_bounded(out, cap, raw + start, used - start);
}

// 绑定稳定且不冲突的导出 TXT 文件名。/ Bind a stable, collision-free TXT filename under HIGHLIGHT_EXPORT_ROOT.
static void resolve_export_name(book_highlights_t *list) {
    char stem[96];
    char fallback[BOOK_HIGHLIGHT_TITLE_MAX];
    const char *src_title = list->book_title[0] ? list->book_title : NULL;
    if (!src_title) {
        derive_title_from_path(list->path, fallback, sizeof(fallback));
        src_title = fallback;
    }
    sanitize_export_stem(src_title, stem, sizeof(stem));

    char plain[BOOK_HIGHLIGHT_EXPORT_NAME_MAX];
    snprintf(plain, sizeof(plain), "%s.txt", stem);

    char suffixed[BOOK_HIGHLIGHT_EXPORT_NAME_MAX];
    uint32_t h32 = (uint32_t)(path_hash(list->path) & 0xFFFFFFFFu);
    snprintf(suffixed, sizeof(suffixed), "%s-%08x.txt", stem, (unsigned)h32);

    // 若已绑定且仍匹配当前书名，直接沿用。/ Reuse already-bound name if it still matches the book title.
    if (!strcmp(list->export_name, plain) || !strcmp(list->export_name, suffixed)) return;

    char probe[sizeof(HIGHLIGHT_EXPORT_ROOT) + BOOK_HIGHLIGHT_EXPORT_NAME_MAX + 8];
    struct stat st;
    if (export_full_path(plain, probe, sizeof(probe)) && stat(probe, &st) != 0 && errno == ENOENT) {
        copy_utf8_bounded(list->export_name, sizeof(list->export_name), plain, strlen(plain));
    } else {
        copy_utf8_bounded(list->export_name, sizeof(list->export_name), suffixed, strlen(suffixed));
    }
}

// 保留旧字符、注释和位置字段；新尾块仍受相同负载 CRC 校验。/ Preserve legacy strings and positions; cover the new trailer with the same payload CRC.
static bool position_pair_valid(const book_highlight_entry_t *e) {
    return e->start_position.fragment==e->chapter && re_xpointer_same_origin(&e->start_position,&e->end_position) &&
        e->start_position.text_off_hint<e->end_position.text_off_hint && e->end_position.text_off_hint!=RE_XP_NO_HINT;
}

static bool payload_chunk(FILE *file,uint32_t *crc,const void *data,size_t len) {
    if (!len) return true;
    if (crc) *crc=crc32_update(*crc,data,len);
    return !file || fwrite(data,1,len,file)==len;
}

static bool binary_payload(FILE *file,const book_highlights_t *list,bool structural,uint32_t *crc) {
    size_t used=sizeof(highlight_file_header_t);
    for (size_t i=0;i<list->count;++i) {
        const book_highlight_entry_t *e=&list->entries[i];
        size_t title=strnlen(e->chapter_title,sizeof(e->chapter_title));
        size_t quote=e->quote?strnlen(e->quote,BOOK_HIGHLIGHT_QUOTE_MAX+1):0;
        size_t note=e->note?strnlen(e->note,BOOK_HIGHLIGHT_NOTE_MAX+1):0;
        if (title>=sizeof(e->chapter_title) || quote>BOOK_HIGHLIGHT_QUOTE_MAX || note>BOOK_HIGHLIGHT_NOTE_MAX ||
            e->start_byte>=e->end_byte) return false;
        highlight_disk_entry_t d={0};
        d.id=e->id;d.chapter=e->chapter;d.chapter_title_len=(uint16_t)title;d.start_byte=e->start_byte;
        d.end_byte=e->end_byte;d.created_at=e->created_at;d.quote_len=(uint32_t)quote;d.note_len=(uint32_t)note;
        uint8_t tail[HIGHLIGHT_POSITION_BYTES]={0};
        if (e->has_position && (!structural || !position_pair_valid(e) || !re_xpointer_encode(&e->start_position,tail) ||
            !re_xpointer_encode(&e->end_position,tail+RE_XP_WIRE_BYTES))) return false;
        size_t bytes=sizeof(d)+title+quote+note+(structural?sizeof(tail):0);
        if (bytes>HIGHLIGHT_MAX_FILE_BYTES-used) return false;
        used+=bytes;
        if (!payload_chunk(file,crc,&d,sizeof(d)) || !payload_chunk(file,crc,e->chapter_title,title) ||
            !payload_chunk(file,crc,e->quote,quote) || !payload_chunk(file,crc,e->note,note) ||
            (structural && !payload_chunk(file,crc,tail,sizeof(tail)))) return false;
    }
    return true;
}

static esp_err_t write_binary_file(const char *filename, const book_highlights_t *list) {
    if (list->count>UINT32_MAX) return ESP_ERR_INVALID_SIZE;
    bool structural=false;
    for (size_t i=0;i<list->count && !structural;++i) structural=list->entries[i].has_position;
    // 先验证完整负载并计算校验和，再写临时文件。/ Verify and seal the entire payload before writing the temporary file.
    highlight_file_header_t hdr={0};
    if (!binary_payload(NULL,list,structural,&hdr.payload_crc)) return ESP_ERR_INVALID_ARG;
    hdr.magic=HIGHLIGHT_MAGIC;
    hdr.version=structural?HIGHLIGHT_VERSION_STRUCTURE:HIGHLIGHT_VERSION_LEGACY;
    hdr.file_size=list->file_size;hdr.next_id=list->next_id;hdr.count=(uint32_t)list->count;
    copy_utf8_bounded(hdr.path,sizeof(hdr.path),list->path,strlen(list->path));
    copy_utf8_bounded(hdr.book_title,sizeof(hdr.book_title),list->book_title,strlen(list->book_title));
    copy_utf8_bounded(hdr.export_name,sizeof(hdr.export_name),list->export_name,strlen(list->export_name));
    FILE *f=fopen(filename,"wb");
    if (!f) return ESP_FAIL;
    bool ok=fwrite(&hdr,1,sizeof(hdr),f)==sizeof(hdr) && binary_payload(f,list,structural,NULL) && fflush(f)==0;
    if (fclose(f)) ok=false;
    if (!ok) { (void)remove(filename); return ESP_FAIL; }
    return ESP_OK;
}

static esp_err_t write_txt_export(const book_highlights_t *list) {
    char dst[sizeof(HIGHLIGHT_EXPORT_ROOT) + BOOK_HIGHLIGHT_EXPORT_NAME_MAX + 8];
    char tmp[sizeof(dst) + 8];
    if (!export_full_path(list->export_name, dst, sizeof(dst))) return ESP_ERR_INVALID_ARG;
    snprintf(tmp, sizeof(tmp), "%s.tmp", dst);

    FILE *f = fopen(tmp, "wb");
    if (!f) return ESP_FAIL;

    char title_buf[BOOK_HIGHLIGHT_TITLE_MAX];
    const char *title = list->book_title[0] ? list->book_title : NULL;
    if (!title) {
        derive_title_from_path(list->path, title_buf, sizeof(title_buf));
        title = title_buf[0] ? title_buf : "未命名书籍";
    }

    bool ok = fprintf(f, "《%s》\n共 %u 条划线\n", title, (unsigned)list->count) > 0;
    for (size_t i = 0; ok && i < list->count; ++i) {
        const book_highlight_entry_t *e = &list->entries[i];
        if (fputs("\n────────────────────────────────\n", f) == EOF) { ok = false; break; }

        char time_str[64] = {0};
        if (e->created_at > 0) {
            time_t ts = device_local_seconds(e->created_at);
            struct tm tm_val;
            if (gmtime_r(&ts, &tm_val)) {
                snprintf(time_str, sizeof(time_str), "%04d-%02d-%02d %02d:%02d",
                         tm_val.tm_year + 1900, tm_val.tm_mon + 1, tm_val.tm_mday,
                         tm_val.tm_hour, tm_val.tm_min);
            }
        }
        if (e->chapter_title[0] && time_str[0]) {
            ok = fprintf(f, "%s · %s\n\n", e->chapter_title, time_str) > 0;
        } else if (e->chapter_title[0]) {
            ok = fprintf(f, "%s\n\n", e->chapter_title) > 0;
        } else if (time_str[0]) {
            ok = fprintf(f, "%s\n\n", time_str) > 0;
        }
        if (ok && e->quote && e->quote[0]) {
            ok = fprintf(f, "%s\n", e->quote) > 0;
        }
        if (ok && e->note && e->note[0]) {
            ok = fprintf(f, "\n注释：%s\n", e->note) > 0;
        }
    }

    if (ok && fflush(f) != 0) ok = false;
    if (fclose(f) != 0) ok = false;
    if (!ok) { (void)remove(tmp); return ESP_FAIL; }

    // FATFS 上 rename 到已存在目标可能返回 EEXIST，先原子式回退或替换。
    // On FATFS, rename over an existing file can fail; stage via .bak then clean up.
    char bak[sizeof(dst) + 8];
    snprintf(bak, sizeof(bak), "%s.bak", dst);
    struct stat st;
    bool had_dst = stat(dst, &st) == 0;
    if (had_dst) {
        (void)remove_if_present(bak);
        if (rename(dst, bak) != 0) { (void)remove(tmp); return ESP_FAIL; }
    }
    if (rename(tmp, dst) != 0) {
        (void)remove(tmp);
        if (had_dst) (void)rename(bak, dst);
        return ESP_FAIL;
    }
    if (had_dst) (void)remove_if_present(bak);
    return ESP_OK;
}

static esp_err_t read_binary_slot(const char *filename, const char *owner, bool check_size,
                                  uint32_t expected_size, book_highlights_t *out) {
    struct stat st;
    if (stat(filename, &st) != 0) return errno == ENOENT ? ESP_ERR_NOT_FOUND : ESP_FAIL;
    if (!S_ISREG(st.st_mode) || st.st_size < (off_t)sizeof(highlight_file_header_t) ||
        (uint64_t)st.st_size > HIGHLIGHT_MAX_FILE_BYTES) {
        return ESP_ERR_INVALID_STATE;
    }

    FILE *f = fopen(filename, "rb");
    if (!f) return ESP_FAIL;

    highlight_file_header_t hdr={0};
    esp_err_t err = ESP_OK;
    if (fread(&hdr, 1, sizeof(hdr), f) != sizeof(hdr)) {
        err = ESP_FAIL;
    } else if (hdr.magic != HIGHLIGHT_MAGIC ||
               (hdr.version!=HIGHLIGHT_VERSION_LEGACY && hdr.version!=HIGHLIGHT_VERSION_STRUCTURE) ||
               !memchr(hdr.path, 0, sizeof(hdr.path)) || !card_path(hdr.path) ||
               !memchr(hdr.book_title, 0, sizeof(hdr.book_title)) ||
               !memchr(hdr.export_name, 0, sizeof(hdr.export_name)) ||
               (owner && strcmp(hdr.path, owner) != 0)) {
        err = ESP_ERR_INVALID_STATE;
    } else if (check_size && hdr.file_size != expected_size) {
        err = ESP_ERR_INVALID_SIZE;
    }

    bool structural=hdr.version==HIGHLIGHT_VERSION_STRUCTURE;
    if (err==ESP_OK && hdr.count>((size_t)st.st_size-sizeof(hdr))/(sizeof(highlight_disk_entry_t)+(structural?HIGHLIGHT_POSITION_BYTES:0)))
        err=ESP_ERR_INVALID_STATE;
    book_highlights_t loaded={0};
    if (err == ESP_OK) {
        book_highlights_init(&loaded,hdr.path,hdr.file_size,hdr.book_title);
        copy_utf8_bounded(loaded.export_name, sizeof(loaded.export_name),
                          hdr.export_name, strlen(hdr.export_name));
        loaded.next_id = hdr.next_id ? hdr.next_id : 1;
        if (hdr.count > 0 && !ensure_capacity(&loaded, hdr.count)) err = ESP_ERR_NO_MEM;
    }

    uint32_t crc = 0;
    for (uint32_t i = 0; err == ESP_OK && i < hdr.count; ++i) {
        highlight_disk_entry_t d;
        if (fread(&d, 1, sizeof(d), f) != sizeof(d)) { err = ESP_ERR_INVALID_STATE; break; }
        if (d.chapter_title_len >= BOOK_HIGHLIGHT_CHAPTER_TITLE_MAX ||
            d.quote_len > BOOK_HIGHLIGHT_QUOTE_MAX || d.note_len > BOOK_HIGHLIGHT_NOTE_MAX ||
            d.start_byte >= d.end_byte) {
            err = ESP_ERR_INVALID_STATE;
            break;
        }
        crc = crc32_update(crc, &d, sizeof(d));
        book_highlight_entry_t e;
        memset(&e, 0, sizeof(e));
        e.id = d.id;
        e.chapter = d.chapter;
        e.start_byte = d.start_byte;
        e.end_byte = d.end_byte;
        e.created_at = d.created_at;
        if (d.chapter_title_len) {
            if (fread(e.chapter_title, 1, d.chapter_title_len, f) != d.chapter_title_len) {
                err = ESP_ERR_INVALID_STATE; break;
            }
            e.chapter_title[d.chapter_title_len] = 0;
            crc = crc32_update(crc, e.chapter_title, d.chapter_title_len);
        }
        if (d.quote_len) {
            e.quote = hl_alloc(d.quote_len + 1);
            if (!e.quote) { err = ESP_ERR_NO_MEM; break; }
            if (fread(e.quote, 1, d.quote_len, f) != d.quote_len) {
                free_entry(&e); err = ESP_ERR_INVALID_STATE; break;
            }
            e.quote[d.quote_len] = 0;
            crc = crc32_update(crc, e.quote, d.quote_len);
        }
        if (d.note_len) {
            e.note = hl_alloc(d.note_len + 1);
            if (!e.note) { free_entry(&e); err = ESP_ERR_NO_MEM; break; }
            if (fread(e.note, 1, d.note_len, f) != d.note_len) {
                free_entry(&e); err = ESP_ERR_INVALID_STATE; break;
            }
            e.note[d.note_len] = 0;
            crc = crc32_update(crc, e.note, d.note_len);
        }
        if (structural) {
            uint8_t tail[HIGHLIGHT_POSITION_BYTES],empty[HIGHLIGHT_POSITION_BYTES]={0};
            if (fread(tail,1,sizeof(tail),f)!=sizeof(tail)) { free_entry(&e); err=ESP_ERR_INVALID_STATE; break; }
            if (memcmp(tail,empty,sizeof(tail))) {
                if (!re_xpointer_decode(tail,RE_XP_WIRE_BYTES,&e.start_position) ||
                    !re_xpointer_decode(tail+RE_XP_WIRE_BYTES,RE_XP_WIRE_BYTES,&e.end_position) ||
                    !position_pair_valid(&e)) { free_entry(&e); err=ESP_ERR_INVALID_STATE; break; }
                e.has_position=true;
            }
            crc=crc32_update(crc,tail,sizeof(tail));
        }
        if (e.id >= loaded.next_id) loaded.next_id = e.id + 1;
        loaded.entries[loaded.count++] = e;
    }

    if (err == ESP_OK) {
        // 核对文件末尾与负载 CRC32。/ Verify exact EOF and payload CRC32.
        int extra = fgetc(f);
        if (extra != EOF || ferror(f) || crc != hdr.payload_crc) err = ESP_ERR_INVALID_STATE;
    }
    (void)fclose(f);

    if (err != ESP_OK) {
        book_highlights_free(&loaded);
        return err;
    }
    if (out) {
        book_highlights_free(out);
        *out = loaded;
    } else {
        book_highlights_free(&loaded);
    }
    return ESP_OK;
}

esp_err_t book_highlight_store_load(const char *path, uint32_t file_size, book_highlights_t *out) {
    if (!out || !card_path(path)) return ESP_ERR_INVALID_ARG;
    slot_path_t primary, bak;
    if (!slot_path(path, "", primary) || !slot_path(path, ".bak", bak)) return ESP_ERR_INVALID_ARG;
    esp_err_t err = read_binary_slot(primary, path, true, file_size, out);
    if (err == ESP_ERR_NOT_FOUND) err = read_binary_slot(bak, path, true, file_size, out);
    return err;
}

static esp_err_t save_binary_index(const book_highlights_t *list,bool require_existing) {
    slot_path_t primary, bak, tmp;
    if (!slot_path(list->path, "", primary) || !slot_path(list->path, ".bak", bak) ||
        !slot_path(list->path, ".tmp", tmp)) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err=write_binary_file(tmp,list);
    if (err!=ESP_OK) return err;

    struct stat st;
    bool had_primary = stat(primary, &st) == 0;
    if (require_existing && !had_primary && stat(bak,&st)!=0) { (void)remove_if_present(tmp); return ESP_ERR_NOT_FOUND; }
    if (had_primary) {
        (void)remove_if_present(bak);
        if (rename(primary, bak) != 0) { (void)remove_if_present(tmp); return ESP_FAIL; }
    }
    if (rename(tmp, primary) != 0) {
        (void)remove_if_present(tmp);
        if (had_primary) (void)rename(bak, primary);
        return ESP_FAIL;
    }
    if (had_primary) (void)remove_if_present(bak);

    return ESP_OK;
}

esp_err_t book_highlight_store_save_positions(const book_highlights_t *list) {
    if (!list || !list->count || !card_path(list->path)) return ESP_ERR_INVALID_ARG;
    return save_binary_index(list,true);
}

esp_err_t book_highlight_store_save(book_highlights_t *list) {
    if (!list || !card_path(list->path)) return ESP_ERR_INVALID_ARG;
    if (list->count == 0) {
        char txt_path[sizeof(HIGHLIGHT_EXPORT_ROOT) + BOOK_HIGHLIGHT_EXPORT_NAME_MAX + 8];
        if (list->export_name[0] && export_full_path(list->export_name, txt_path, sizeof(txt_path))) {
            (void)remove_if_present(txt_path);
        }
        list->export_name[0] = 0;
        slot_path_t primary, bak, tmp;
        if (slot_path(list->path, "", primary)) (void)remove_if_present(primary);
        if (slot_path(list->path, ".bak", bak)) (void)remove_if_present(bak);
        if (slot_path(list->path, ".tmp", tmp)) (void)remove_if_present(tmp);
        return ESP_OK;
    }

    if (ensure_roots() != ESP_OK) return ESP_FAIL;
    resolve_export_name(list);

    esp_err_t err=save_binary_index(list,false);
    if (err!=ESP_OK) return err;

    // 同步导出对外可读 TXT 文件。/ Synchronize the human-readable TXT export.
    return write_txt_export(list);
}

esp_err_t book_highlight_store_remove(const char *path) {
    if (!card_path(path)) return ESP_OK;
    slot_path_t primary, bak, tmp;
    if (!slot_path(path, "", primary) || !slot_path(path, ".bak", bak) ||
        !slot_path(path, ".tmp", tmp)) {
        return ESP_ERR_INVALID_ARG;
    }

    book_highlights_t existing;
    memset(&existing, 0, sizeof(existing));
    esp_err_t load_err = read_binary_slot(primary, path, false, 0, &existing);
    if (load_err == ESP_ERR_NOT_FOUND) load_err = read_binary_slot(bak, path, false, 0, &existing);
    if (load_err == ESP_OK && existing.export_name[0]) {
        char txt_path[sizeof(HIGHLIGHT_EXPORT_ROOT) + BOOK_HIGHLIGHT_EXPORT_NAME_MAX + 8];
        if (export_full_path(existing.export_name, txt_path, sizeof(txt_path))) {
            (void)remove_if_present(txt_path);
        }
    }
    book_highlights_free(&existing);

    esp_err_t e1 = remove_if_present(primary);
    esp_err_t e2 = remove_if_present(bak);
    esp_err_t e3 = remove_if_present(tmp);
    return (e1 == ESP_OK && e2 == ESP_OK && e3 == ESP_OK) ? ESP_OK : ESP_FAIL;
}

esp_err_t book_highlight_store_relocate(const char *old_path, const char *new_path,
                                        uint32_t file_size, const char *new_title) {
    if (!card_path(old_path) || !card_path(new_path)) return ESP_OK;
    if (!strcmp(old_path, new_path)) return ESP_OK;

    slot_path_t old_primary, old_bak, old_tmp;
    if (!slot_path(old_path, "", old_primary) || !slot_path(old_path, ".bak", old_bak) ||
        !slot_path(old_path, ".tmp", old_tmp)) {
        return ESP_ERR_INVALID_ARG;
    }

    book_highlights_t loaded;
    memset(&loaded, 0, sizeof(loaded));
    esp_err_t err = read_binary_slot(old_primary, old_path, false, 0, &loaded);
    if (err == ESP_ERR_NOT_FOUND) err = read_binary_slot(old_bak, old_path, false, 0, &loaded);
    if (err == ESP_ERR_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;

    char old_export[BOOK_HIGHLIGHT_EXPORT_NAME_MAX];
    copy_utf8_bounded(old_export, sizeof(old_export), loaded.export_name, strlen(loaded.export_name));

    copy_utf8_bounded(loaded.path, sizeof(loaded.path), new_path, strlen(new_path));
    if (file_size > 0) loaded.file_size = file_size;
    if (new_title && new_title[0]) {
        copy_utf8_bounded(loaded.book_title, sizeof(loaded.book_title), new_title, strlen(new_title));
    } else {
        derive_title_from_path(new_path, loaded.book_title, sizeof(loaded.book_title));
    }
    // 若新书名对应同一无后缀导出名则保留，否则重新解析以免保留旧书名 TXT。
    // Preserve export_name if the new title maps to the same plain filename; otherwise re-resolve.
    char new_stem[96], new_plain[BOOK_HIGHLIGHT_EXPORT_NAME_MAX];
    sanitize_export_stem(loaded.book_title, new_stem, sizeof(new_stem));
    snprintf(new_plain, sizeof(new_plain), "%s.txt", new_stem);
    if (strcmp(loaded.export_name, new_plain) != 0) loaded.export_name[0] = 0;

    err = book_highlight_store_save(&loaded);
    if (err == ESP_OK) {
        (void)remove_if_present(old_primary);
        (void)remove_if_present(old_bak);
        (void)remove_if_present(old_tmp);
        if (old_export[0] && strcmp(old_export, loaded.export_name) != 0) {
            char old_txt[sizeof(HIGHLIGHT_EXPORT_ROOT) + BOOK_HIGHLIGHT_EXPORT_NAME_MAX + 8];
            if (export_full_path(old_export, old_txt, sizeof(old_txt))) {
                (void)remove_if_present(old_txt);
            }
        }
    }
    book_highlights_free(&loaded);
    return err;
}
