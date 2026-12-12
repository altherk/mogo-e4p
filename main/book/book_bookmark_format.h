/* 中文：阅读书签的持久化布局，供阅读页和路径迁移共用。
 * English: Persisted bookmark layouts shared by the reader and path relocation. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "book_path.h"
#include "../reader_engine/re_xpointer_wire.h"

// v2 的固定数组只用于读取旧记录；新记录按实际数量写入可变长度数组。
// The fixed v2 array is read-only compatibility data; new records use a variable-length array.
#define BOOKMARK_LEGACY_MAX 24
#define BOOKMARK_MAGIC_V3 UINT32_C(0x52504d33)
#define BOOKMARK_MAGIC_V4 UINT32_C(0x52504d34)

typedef struct {
    uint32_t magic, file_size, byte_off;
    uint16_t chapter;
    char path[BOOK_STORE_PATH_MAX];
} legacy_reader_bookmark_t;
typedef struct {
    uint16_t chapter, reserved;
    uint32_t byte_off, saved_s;
} reader_bookmark_entry_t;
typedef struct {
    uint32_t magic, file_size;
    uint16_t count, reserved;
    char path[BOOK_STORE_PATH_MAX];
    reader_bookmark_entry_t entries[BOOKMARK_LEGACY_MAX];
} reader_bookmarks_t;
/// 无上限书签记录；v4 原样保留标量条目，随后追加同数量固定宽度结构定位（全零表示未知）。
/// Unbounded bookmarks; v4 retains the scalar entries verbatim, followed by fixed-width structured positions (zero if unknown).
typedef struct {
    uint32_t magic, file_size, count, reserved;
    char path[BOOK_STORE_PATH_MAX];
    reader_bookmark_entry_t entries[];
} reader_bookmarks_unbounded_t;

static inline size_t reader_bookmarks_unbounded_header_size(void) {
    return offsetof(reader_bookmarks_unbounded_t, entries);
}
static inline bool reader_bookmarks_unbounded_size(uint32_t count, size_t *out) {
    const size_t header = reader_bookmarks_unbounded_header_size();
    if (!out || (size_t)count > (SIZE_MAX - header) / sizeof(reader_bookmark_entry_t)) return false;
    *out = header + (size_t)count * sizeof(reader_bookmark_entry_t);
    return true;
}

static inline bool reader_bookmarks_record_size(uint32_t magic, uint32_t count, size_t *out) {
    if (magic!=BOOKMARK_MAGIC_V3 && magic!=BOOKMARK_MAGIC_V4) return false;
    const size_t entry=sizeof(reader_bookmark_entry_t)+(magic==BOOKMARK_MAGIC_V4?RE_XP_WIRE_BYTES:0);
    const size_t header=reader_bookmarks_unbounded_header_size();
    if (!out || (size_t)count>(SIZE_MAX-header)/entry) return false;
    *out=header+(size_t)count*entry;
    return true;
}

// 固定头可脱离值体验证；之后必须校验已经完整读入的 v4 定位。/ Validate the fixed header alone before allocating; validate v4 positions after full read.
static inline bool reader_bookmarks_header_valid(const reader_bookmarks_unbounded_t *m, size_t len) {
    size_t expected;
    return m && len>=reader_bookmarks_unbounded_header_size() &&
        reader_bookmarks_record_size(m->magic,m->count,&expected) && expected==len &&
        (m->magic!=BOOKMARK_MAGIC_V4 || !m->reserved) && m->path[0]=='/' && memchr(m->path,0,sizeof(m->path));
}
static inline const uint8_t *reader_bookmarks_tail(const reader_bookmarks_unbounded_t *m) {
    return m->magic==BOOKMARK_MAGIC_V4?(const uint8_t *)(m->entries+m->count):NULL;
}
static inline bool reader_bookmark_position(const reader_bookmarks_unbounded_t *m, uint32_t i, re_xpointer_t *out) {
    const uint8_t *tail=reader_bookmarks_tail(m);
    return tail && i<m->count && out && re_xpointer_decode(tail+(size_t)i*RE_XP_WIRE_BYTES,RE_XP_WIRE_BYTES,out);
}
static inline bool reader_bookmark_set_position(reader_bookmarks_unbounded_t *m,uint32_t i,const re_xpointer_t *position) {
    uint8_t *tail=(uint8_t *)reader_bookmarks_tail(m);
    return tail && i<m->count && position && position->fragment==m->entries[i].chapter &&
        re_xpointer_encode(position,tail+(size_t)i*RE_XP_WIRE_BYTES);
}
static inline bool reader_bookmarks_record_valid(const reader_bookmarks_unbounded_t *m,size_t len) {
    if (!reader_bookmarks_header_valid(m,len)) return false;
    const uint8_t *tail=reader_bookmarks_tail(m);
    if (tail) {
        const uint8_t empty[RE_XP_WIRE_BYTES]={0};
        for (uint32_t i=0;i<m->count;++i,tail+=RE_XP_WIRE_BYTES) {
            re_xpointer_t pos;
            if (memcmp(tail,empty,sizeof(empty)) &&
                (!re_xpointer_decode(tail,RE_XP_WIRE_BYTES,&pos) || pos.fragment!=m->entries[i].chapter)) return false;
        }
    }
    return true;
}

// 先在旧条数口径下移动尾块条目，再压缩尾块；有效的索引由调用方保证。
// Move tail entries under the old count before compacting the trailer; caller supplies valid indices.
static inline void reader_bookmarks_copy_entry(reader_bookmarks_unbounded_t *m,uint32_t to,uint32_t from) {
    if (to==from) return;
    m->entries[to]=m->entries[from];
    uint8_t *tail=(uint8_t *)reader_bookmarks_tail(m);
    if (tail) memcpy(tail+(size_t)to*RE_XP_WIRE_BYTES,tail+(size_t)from*RE_XP_WIRE_BYTES,RE_XP_WIRE_BYTES);
}
static inline void reader_bookmarks_trim(reader_bookmarks_unbounded_t *m,uint32_t count) {
    uint8_t *tail=(uint8_t *)reader_bookmarks_tail(m);
    if (tail && count<m->count) memmove(m->entries+count,tail,(size_t)count*RE_XP_WIRE_BYTES);
    m->count=count;
}

static inline bool reader_bookmarks_equal(const reader_bookmarks_unbounded_t *a,const reader_bookmarks_unbounded_t *b) {
    if (a->count!=b->count || memcmp(a->entries,b->entries,(size_t)a->count*sizeof(*a->entries))) return false;
    const uint8_t *left=reader_bookmarks_tail(a),*right=reader_bookmarks_tail(b);
    if (left && right) return !memcmp(left,right,(size_t)a->count*RE_XP_WIRE_BYTES);
    const uint8_t *extra=left?left:right;
    if (extra) for (size_t i=0;i<(size_t)a->count*RE_XP_WIRE_BYTES;++i) if (extra[i]) return false;
    return true;
}

/// 校验全部记录版本并返回路径；原始字节须由对齐存储提供。/ Validate all record versions and return their owner; raw storage must be aligned.
static inline const char *reader_bookmarks_owner(const void *raw, size_t len) {
    if (!raw) return NULL;
    if (reader_bookmarks_record_valid(raw,len)) return ((const reader_bookmarks_unbounded_t *)raw)->path;
    const char *path = NULL;
    if (len == sizeof(reader_bookmarks_t)) {
        const reader_bookmarks_t *m = raw;
        if (m->magic == UINT32_C(0x52504d32) && m->count <= BOOKMARK_LEGACY_MAX) path = m->path;
    } else if (len == sizeof(legacy_reader_bookmark_t)) {
        const legacy_reader_bookmark_t *m = raw;
        if (m->magic == UINT32_C(0x52504d31)) path = m->path;
    }
    return path && path[0] == '/' && memchr(path, 0, BOOK_STORE_PATH_MAX) ? path : NULL;
}
