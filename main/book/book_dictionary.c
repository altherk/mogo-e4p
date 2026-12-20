/* SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：校验定长索引与独立压缩词条，所有偏移和长度先检查再读。
 * English: Validate fixed index rows and independent compressed entries before reading offsets. */
#include "book_dictionary.h"
#include "book_dictionary_stardict.h"
#include "reader_selection.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
#include <sys/stat.h>
#include <dirent.h>
#include <strings.h>

static uint32_t u32(const unsigned char *p) { return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24; }
static unsigned u16(const unsigned char *p) { return p[0] | (unsigned)p[1]<<8; }
static bool read_at(FILE *f, uint32_t off, void *p, size_t n) { return !fseek(f, (long)off, SEEK_SET) && fread(p, 1, n, f) == n; }
static bool range(uint32_t off, uint32_t n, uint32_t end) { return off <= end && n <= end - off; }
/* 词库文件存在性：1 存在常规文件，0 不存在，-1 其它 stat 错误（保留为候选以便报告读卡错误）。
   Dictionary file presence: 1 regular file, 0 absent, -1 other stat error (kept as a candidate so lookup reports it). */
static int path_state(const char *path) {
    struct stat info;
    if (!stat(path, &info)) return S_ISREG(info.st_mode) ? 1 : 0;
    return errno == ENOENT || errno == ENOTDIR ? 0 : -1;
}

/* 是否为可候选的 StarDict 入口：排除隐藏项与非 .ifo 后缀。/ Whether a directory entry is a candidate .ifo. */
static bool stardict_entry(const char *name) {
    const size_t n = strlen(name);
    return n >= 5 && name[0] != '.' && !strcasecmp(name + n - 4, ".ifo");
}

/* 按字典序取目录内第 rank 个 StarDict 入口；隐藏项跳过，保证多次扫描顺序稳定。
   Pick the rank-th StarDict entry in lexicographic order; hidden names are skipped for stable order. */
static bool nth_stardict_ifo(const char *root, size_t rank, char *path, size_t capacity) {
    DIR *dir = opendir(root);
    if (!dir) return false;
    /* d_name 最长 255 字节：缓冲取 256 并用定长拷贝，避免 snprintf 触发 -Wformat-truncation。 */
    /* d_name is at most 255 bytes: size the buffer at 256 and copy by length, so snprintf
       cannot trip -Wformat-truncation. */
    char floor[256] = {0}, chosen[256] = {0};
    bool found = true;
    for (size_t pass = 0; pass <= rank; ++pass) {
        chosen[0] = 0;
        rewinddir(dir);
        struct dirent *entry;
        while ((entry = readdir(dir)) != NULL) {
            const char *name = entry->d_name;
            if (!stardict_entry(name)) continue;
            const size_t n = strlen(name);
            if (n >= sizeof(chosen)) continue;
            if (floor[0] && strcmp(name, floor) <= 0) continue;
            if (chosen[0] && strcmp(name, chosen) >= 0) continue;
            memcpy(chosen, name, n + 1);
        }
        if (!chosen[0]) { found = false; break; }
        memcpy(floor, chosen, strlen(chosen) + 1);
    }
    closedir(dir);
    if (!found) return false;
    const int length = snprintf(path, capacity, "%s/%s", root, chosen);
    if (length < 0 || (size_t)length >= capacity) { path[0] = 0; return false; }
    return true;
}

bool book_dictionary_candidate_path(const char *root, book_dictionary_kind_t kind, size_t index,
    char *path, size_t capacity) {
    if (!root || !path || !capacity) return false;
    path[0] = 0;
    size_t ordinal = index;
    if (kind != BOOK_DICTIONARY_CHINESE) {
        const char *file = kind == BOOK_DICTIONARY_EN_ZH ? "english-zh.mgdict" :
                           kind == BOOK_DICTIONARY_EN_EN ? "english-en.mgdict" : NULL;
        if (!file) return false;
        int length = snprintf(path, capacity, "%s/%s", root, file);
        if (length < 0 || (size_t)length >= capacity) { path[0] = 0; return false; }
        /* 手工英文包优先；随后是目录内全部 StarDict .ifo，英汉/英英都能依次使用。
           The manual English package wins; every StarDict .ifo follows and serves both EN-ZH and EN-EN. */
        if (path_state(path) != 0) {
            if (ordinal == 0) return true;
            --ordinal;
        }
        if (nth_stardict_ifo(root, ordinal, path, capacity)) return true;
        if (index != 0) return false;
        /* 未安装任何该语种词库时返回默认手工路径，供卡片给出安装指引。
           With no dictionary for this language, return the manual path so the card shows the install hint. */
        length = snprintf(path, capacity, "%s/%s", root, file);
        if (length < 0 || (size_t)length >= capacity) { path[0] = 0; return false; }
        return true;
    }
    static const char *const names[] = {"chinese.mgdict", "installed/chinese.mgdict", ".previous/chinese.mgdict"};
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
        int length = snprintf(path, capacity, "%s/%s", root, names[i]);
        if (length < 0 || (size_t)length >= capacity) { path[0] = 0; return false; }
        if (path_state(path) == 0) continue;
        if (ordinal == 0) return true;
        --ordinal;
    }
    /* MGDICT 之后依次使用目录内按字典序排列的 StarDict .ifo。
       After MGDICT, query the StarDict .ifo files in lexicographic order. */
    if (nth_stardict_ifo(root, ordinal, path, capacity)) return true;
    if (index != 0) return false;
    const int length = snprintf(path, capacity, "%s/%s", root, names[0]);
    if (length < 0 || (size_t)length >= capacity) { path[0] = 0; return false; }
    return true;
}

bool book_dictionary_path(const char *root, book_dictionary_kind_t kind, char *path, size_t capacity) {
    return book_dictionary_candidate_path(root, kind, 0, path, capacity);
}

book_dictionary_status_t book_dictionary_lookup(const char *path, const char *query,
    book_dictionary_result_t *r, book_dictionary_cancel_fn cancelled, void *context) {
    if (!r) return BOOK_DICTIONARY_CORRUPT;
    memset(r, 0, sizeof(*r)); r->status = BOOK_DICTIONARY_CORRUPT;
    size_t qn = query ? strnlen(query, 129) : 0;
    if (!path || !qn || qn > 128 || !reader_selection_utf8(query, qn)) return r->status;
    memcpy(r->query, query, qn + 1);
    if (cancelled && cancelled(context)) return r->status = BOOK_DICTIONARY_CANCELLED;
    /* 按路径后缀分发：.ifo 为 StarDict，其余为 MGDICT。保持旧包校验语义不变。 */
    if (book_stardict_is_ifo(path))
        return book_stardict_lookup(path, query, r, cancelled, context);
    FILE *f = fopen(path, "rb");
    if (!f) return r->status = errno == ENOENT ? BOOK_DICTIONARY_MISSING : BOOK_DICTIONARY_IO;
    unsigned char header[64], row[20]; unsigned char *compressed = NULL, *raw = NULL;
    if (fseek(f, 0, SEEK_END)) { r->status = BOOK_DICTIONARY_IO; goto done; }
    long length = ftell(f);
    if (length < 64 || length > INT32_MAX || !read_at(f, 0, header, 64)) goto done;
    if (memcmp(header, "MGDICT\r\n", 8)) goto done;
    if (u32(header + 8) != 1) { r->status = BOOK_DICTIONARY_UNSUPPORTED; goto done; }
    uint32_t total = u32(header+12), count = u32(header+16), index = u32(header+20), keys = u32(header+24),
        data = u32(header+28), meta = u32(header+32), meta_n = u32(header+36);
    if (total != (uint32_t)length || !count || count > 1000000 || index != 64 ||
        count > (total - 64)/20 || keys != index + count*20 || keys > data || data > meta ||
        !range(meta, meta_n, total) || meta_n == 0 || meta_n >= sizeof(r->source) || meta + meta_n != total ||
        u32(header+60) != (uint32_t)crc32(0, header, 60)) goto done;
    if (!read_at(f, meta, r->source, meta_n) || !reader_selection_utf8(r->source, meta_n) ||
        u32(header+40) != (uint32_t)crc32(0, (const unsigned char *)r->source, meta_n)) goto done;
    uint32_t lo = 0, hi = count;
    while (lo < hi) {
        if (cancelled && cancelled(context)) { r->status = BOOK_DICTIONARY_CANCELLED; goto done; }
        uint32_t mid = lo + (hi - lo)/2;
        if (!read_at(f, index + mid*20, row, 20)) { r->status = BOOK_DICTIONARY_IO; goto done; }
        if (u16(row+18)) goto done;
        unsigned kn = u16(row+16); uint32_t ko = u32(row);
        if (!kn || kn > 128 || ko < keys || !range(ko, kn, data)) goto done;
        char key[129] = {0};
        if (!read_at(f, ko, key, kn)) { r->status = BOOK_DICTIONARY_IO; goto done; }
        if (!reader_selection_utf8(key, kn)) goto done;
        int order = strcmp(query, key);
        if (order > 0) { lo = mid+1; continue; }
        if (order < 0) { hi = mid; continue; }
        uint32_t off = u32(row+4); unsigned cn = u16(row+8), rn = u16(row+10);
        if (!cn || cn > BOOK_DICTIONARY_RAW_MAX || rn < 8 || rn > BOOK_DICTIONARY_RAW_MAX ||
            off < data || !range(off, cn, meta)) goto done;
        compressed = malloc(cn); raw = malloc(rn);
        if (!compressed || !raw) { r->status = BOOK_DICTIONARY_BUSY; goto done; }
        if (!read_at(f, off, compressed, cn)) { r->status = BOOK_DICTIONARY_IO; goto done; }
        uLongf decoded = rn;
        if (uncompress(raw, &decoded, compressed, cn) != Z_OK || decoded != rn ||
            (uint32_t)crc32(0, raw, rn) != u32(row+12)) goto done;
        char *fields[] = {r->reading, r->definition, r->example, r->variant};
        size_t caps[] = {sizeof(r->reading),sizeof(r->definition),sizeof(r->example),sizeof(r->variant)};
        size_t at = 8;
        for (unsigned i = 0; i < 4; ++i) {
            unsigned n = u16(raw + i*2);
            if (n >= caps[i] || n > rn-at || (n && !reader_selection_utf8((char *)raw+at, n))) goto done;
            memcpy(fields[i], raw+at, n); fields[i][n] = 0; at += n;
        }
        if (at != rn) goto done;
        r->status = BOOK_DICTIONARY_OK; goto done;
    }
    r->status = BOOK_DICTIONARY_NOT_FOUND;
done:
    free(raw); free(compressed); fclose(f);
    if (cancelled && cancelled(context)) r->status = BOOK_DICTIONARY_CANCELLED;
    return r->status;
}
