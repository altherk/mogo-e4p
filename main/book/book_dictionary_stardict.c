/*
 * SPDX-FileCopyrightText: 2026 mogo
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * 中文：StarDict 2.4.2 纯文本词库读取器。只读取，使用 PSRAM 缓存全部词头与数据偏移，
 *      所有长度先校验后读取；与 MGDICT 共享 book_dictionary_result_t 契约。
 * English: StarDict 2.4.2 plain-text reader. Read-only, caches all headwords and data
 *          offsets in PSRAM, validates lengths before reads and shares the result contract.
 */
#include "book_dictionary_stardict.h"
#include "esp_heap_caps.h"
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define STARDICT_IDX_MAX_BYTES  (64u * 1024u * 1024u)
#define STARDICT_ENTRY_MAX      (64u * 1024u) /* 单条释义读取上限，超出才判损坏 / per-entry read cap */
#define STARDICT_WORD_MAX       128u
#define STARDICT_IDX_REC_EXTRA  9u          /* NUL + 4-byte offset + 4-byte size */
#define STARDICT_CACHE_MAGIC    0x53544332u /* "STC2"，索引已按 strcmp 排序 / index sorted by strcmp */
#define STARDICT_TRUNCATE_MARK  "\xe2\x80\xa6" /* … */

/* PSRAM 清零分配。宿主替身头只提供 malloc/realloc，故不直接用 heap_caps_calloc，
   避免与各宿主测试自带的堆替身重复定义。/ Zeroed PSRAM allocation. Host shims only provide
   malloc/realloc, so heap_caps_calloc is avoided to keep host shims free of duplicate definitions. */
static void *stardict_calloc(size_t count, size_t size) {
    if (size && count > SIZE_MAX / size) return NULL;
    void *p = heap_caps_malloc(count * size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p) memset(p, 0, count * size);
    return p;
}

typedef struct { const char *key; uint32_t off, len; } stardict_row_t;

/* 缓存的词条表：按 .ifo 路径缓存，词头已排序，可直接二分；词头与偏移都在 PSRAM。
   Cached entry table keyed by .ifo path; headwords stay sorted for binary search. */
typedef struct {
    uint32_t magic;
    char path[192];
    uint32_t ifo_words;  /* .ifo 声明的词数，用作缓存键 / declared word count, used as cache key */
    uint32_t word_count; /* 实际入表的词条数 / entries actually indexed */
    uint32_t idx_size;
    bool sorted;         /* 词头已按 strcmp 排序，二分可靠 / headwords sorted by strcmp */
    char *keys;       /* 连续词头池，NUL 分隔 / contiguous NUL-separated headword pool */
    size_t keys_used;
    uint32_t *key_ptr;/* 每个词头在 keys 中的偏移 / offset of each headword in keys */
    uint32_t *data_off;
    uint32_t *data_len;
} stardict_cache_t;

static stardict_cache_t *s_cache;

static void cache_free(stardict_cache_t *c) {
    if (!c) return;
    free(c->keys);
    free(c->key_ptr);
    free(c->data_off);
    free(c->data_len);
    free(c);
}

static void cache_release(void) {
    cache_free(s_cache);
    s_cache = NULL;
}

static char *trim(char *s) {
    while (*s && isspace((unsigned char)*s)) ++s;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
    return s;
}

static uint32_t be32(const unsigned char *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static bool read_at(FILE *f, uint32_t off, void *buf, size_t n) {
    return !fseek(f, (long)off, SEEK_SET) && fread(buf, 1, n, f) == n;
}

/* 轻量 UTF-8 合法序列校验：只验证编码，不施加选词规则。
   Lightweight UTF-8 validation; encoding only, no selection rules. */
static bool utf8_valid(const char *text, size_t bytes) {
    const unsigned char *p = (const unsigned char *)text;
    for (size_t i = 0; i < bytes;) {
        unsigned c = p[i];
        size_t n = c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : c < 0xf8 ? 4 : 0;
        if (!n || i + n > bytes) return false;
        uint32_t cp = n == 1 ? c : c & (0x7fu >> (n + 1));
        for (size_t j = 1; j < n; ++j) {
            if ((p[i + j] & 0xc0) != 0x80) return false;
            cp = (cp << 6) | (p[i + j] & 0x3f);
        }
        if ((n == 2 && cp < 0x80) || (n == 3 && cp < 0x800) ||
            (n == 4 && cp < 0x10000) || (cp >= 0xd800 && cp <= 0xdfff) || cp > 0x10ffff) return false;
        i += n;
    }
    return true;
}

/* 读一个 UTF-8 标量，返回字节数；非法序列返回 0。/ Read one UTF-8 scalar, zero on a malformed sequence. */
static size_t utf8_next(const unsigned char *p, size_t avail, uint32_t *cp) {
    if (!avail) return 0;
    const unsigned c = p[0];
    const size_t n = c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : c < 0xf8 ? 4 : 0;
    if (!n || n > avail) return 0;
    uint32_t v = n == 1 ? c : c & (0x7fu >> (n + 1));
    for (size_t j = 1; j < n; ++j) {
        if ((p[j] & 0xc0) != 0x80) return 0;
        v = (v << 6) | (p[j] & 0x3f);
    }
    *cp = v;
    return n;
}

/* 查询归一：折叠 ASCII 大小写，把弯撇号和各类连字符统一成 ASCII。
   折叠只会缩短或保持字节数，所以输出缓冲不小于输入即可。
   Fold ASCII case and unify curly apostrophes and dash variants; output never grows past the input. */
static size_t fold_key(const char *in, size_t len, char *out, size_t cap) {
    size_t used = 0;
    for (size_t i = 0; i < len;) {
        uint32_t cp = 0;
        const size_t n = utf8_next((const unsigned char *)in + i, len - i, &cp);
        if (!n) return 0;
        i += n;
        if (cp >= 'A' && cp <= 'Z') cp += 32;
        else if (cp == 0x2018 || cp == 0x2019 || cp == 0x201b) cp = '\'';
        else if (cp >= 0x2010 && cp <= 0x2015) cp = '-';
        const size_t need = cp < 0x80 ? 1 : cp < 0x800 ? 2 : cp < 0x10000 ? 3 : 4;
        if (used + need + 1 > cap) return 0;
        if (cp < 0x80) out[used++] = (char)cp;
        else if (cp < 0x800) {
            out[used++] = (char)(0xc0 | (cp >> 6));
            out[used++] = (char)(0x80 | (cp & 0x3f));
        } else if (cp < 0x10000) {
            out[used++] = (char)(0xe0 | (cp >> 12));
            out[used++] = (char)(0x80 | ((cp >> 6) & 0x3f));
            out[used++] = (char)(0x80 | (cp & 0x3f));
        } else {
            out[used++] = (char)(0xf0 | (cp >> 18));
            out[used++] = (char)(0x80 | ((cp >> 12) & 0x3f));
            out[used++] = (char)(0x80 | ((cp >> 6) & 0x3f));
            out[used++] = (char)(0x80 | (cp & 0x3f));
        }
    }
    out[used] = 0;
    return used;
}

/* 归一后相等。词头与查询各自折叠一次，只在精确匹配失败后的回退扫描里使用。
   Equal after folding; used only by the fallback scan after an exact miss. */
static bool fold_equal(const char *a, size_t alen, const char *b, size_t blen) {
    if (alen > STARDICT_WORD_MAX || blen > STARDICT_WORD_MAX) return false;
    char fa[STARDICT_WORD_MAX + 1], fb[STARDICT_WORD_MAX + 1];
    const size_t na = fold_key(a, alen, fa, sizeof(fa));
    const size_t nb = fold_key(b, blen, fb, sizeof(fb));
    return na && na == nb && !memcmp(fa, fb, na);
}

static int row_compare(const void *a, const void *b) {
    return strcmp(((const stardict_row_t *)a)->key, ((const stardict_row_t *)b)->key);
}

bool book_stardict_is_ifo(const char *path) {
    if (!path) return false;
    size_t n = strlen(path);
    return n > 4 && !strcasecmp(path + n - 4, ".ifo");
}

bool book_stardict_parse_ifo(const char *path, uint32_t *word_count, uint32_t *idx_size,
                             char *book_name, size_t name_cap, char *same_seq, size_t seq_cap) {
    if (!path || !word_count || !idx_size) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    char line[768];
    bool seen_version = false, seen_count = false, seen_idx = false;
    *word_count = 0; *idx_size = 0;
    if (name_cap) book_name[0] = 0;
    if (seq_cap) same_seq[0] = 0;
    while (fgets(line, sizeof(line), f)) {
        char *value = strchr(line, '=');
        if (!value) continue;
        *value++ = 0;
        char *key = trim(line);
        value = trim(value);
        if (!*key) continue;
        if (!strcmp(key, "version")) {
            /* 2.4.x 与 3.0.x 的 .idx 布局一致。/ Both versions share the .idx layout. */
            seen_version = !strncmp(value, "2.4.", 4) || !strncmp(value, "3.0.", 4);
        } else if (!strcmp(key, "wordcount")) {
            char *end = NULL;
            unsigned long long v = strtoull(value, &end, 10);
            if (end == value || v == 0 || v > 0x7fffffffu) { fclose(f); return false; }
            *word_count = (uint32_t)v; seen_count = true;
        } else if (!strcmp(key, "idxfilesize")) {
            char *end = NULL;
            unsigned long long v = strtoull(value, &end, 10);
            if (end == value || v == 0 || v > STARDICT_IDX_MAX_BYTES) { fclose(f); return false; }
            *idx_size = (uint32_t)v; seen_idx = true;
        } else if (!strcmp(key, "bookname") && name_cap) {
            snprintf(book_name, name_cap, "%s", value);
        } else if (!strcmp(key, "sametypesequence") && seq_cap) {
            snprintf(same_seq, seq_cap, "%s", value);
        }
    }
    fclose(f);
    return seen_version && seen_count && seen_idx;
}

/* 在 .ifo 同目录里找一个后缀匹配的数据文件：词干与 .ifo 相同者优先。
   词干不匹配且存在多个候选时拒绝而不是任选其一——猜错会读到别的词库的释义。
   Pick a sibling data file by suffix, preferring the one sharing the .ifo stem.
   Refuse when no stem match exists and several candidates do: guessing would read another
   dictionary's definitions. */
static bool pick_sibling(const char *ifo_path, const char *suffix, char *out, size_t cap) {
    const char *slash = strrchr(ifo_path, '/');
    const char *name = slash ? slash + 1 : ifo_path;
    const size_t name_len = strlen(name);
    if (name_len < 5) return false; /* 至少一个字符 + ".ifo" */
    const size_t stem_len = name_len - 4;
    const size_t dir_len = slash ? (size_t)(slash - ifo_path) : 0;
    char dir[192];
    if (dir_len >= sizeof(dir)) return false;
    snprintf(dir, sizeof(dir), "%.*s", (int)dir_len, ifo_path);
    if (!dir[0]) snprintf(dir, sizeof(dir), ".");
    DIR *d = opendir(dir);
    if (!d) return false;
    const size_t suffix_len = strlen(suffix);
    /* d_name 最长 255 字节：缓冲取 256 并用定长拷贝，避免 snprintf 触发 -Wformat-truncation。 */
    /* d_name is at most 255 bytes: size the buffer at 256 and copy by length, so snprintf
       cannot trip -Wformat-truncation. */
    char best[256] = {0};
    int best_score = 2;
    unsigned matches = 0;
    struct dirent *entry;
    while ((entry = readdir(d)) != NULL) {
        const char *cand = entry->d_name;
        const size_t len = strlen(cand);
        if (cand[0] == '.' || len <= suffix_len) continue;
        if (strcasecmp(cand + len - suffix_len, suffix)) continue;
        const int score = (len - suffix_len == stem_len && !strncasecmp(cand, name, stem_len)) ? 0 : 1;
        if (score > best_score) continue;
        if (score == best_score) {
            ++matches;
            if (best[0] && strcmp(cand, best) >= 0) continue;
        } else {
            matches = 1;
        }
        if (len >= sizeof(best)) continue;
        memcpy(best, cand, len + 1);
        best_score = score;
    }
    closedir(d);
    /* 唯一候选或词干命中才接受；多个异名候选无法判定归属。 */
    /* Accept a lone candidate or a stem match; several unrelated names are ambiguous. */
    if (!best[0] || (best_score && matches > 1)) return false;
    const int written = snprintf(out, cap, "%s/%s", dir, best);
    return written > 0 && (size_t)written < cap;
}

bool book_stardict_data_paths(const char *ifo_path, char *idx_path, size_t idx_cap,
                              char *dict_path, size_t dict_cap) {
    if (!ifo_path || !idx_path || !dict_path || !idx_cap || !dict_cap) return false;
    const size_t n = strlen(ifo_path);
    if (n < 5 || n + 1 > idx_cap || n + 1 > dict_cap) return false;
    memcpy(idx_path, ifo_path, n - 4);
    memcpy(idx_path + n - 4, ".idx", 5);
    memcpy(dict_path, ifo_path, n - 4);
    memcpy(dict_path + n - 4, ".dict", 6);
    struct stat st;
    /* 常见包三件套同名；不同名时回退到同目录后缀扫描。 */
    if (stat(idx_path, &st) || !S_ISREG(st.st_mode))
        if (!pick_sibling(ifo_path, ".idx", idx_path, idx_cap)) return false;
    if (stat(dict_path, &st) || !S_ISREG(st.st_mode))
        if (!pick_sibling(ifo_path, ".dict", dict_path, dict_cap) &&
            !pick_sibling(ifo_path, ".dict.dz", dict_path, dict_cap)) return false;
    return true;
}

/* 构建/复用词表。索引在 PSRAM 中，词头排序所以能二分；失配路径或词数变化时重建。 */
static const stardict_cache_t *idx_cache(const char *ifo_path, uint32_t word_count, uint32_t idx_size,
                                         book_dictionary_cancel_fn cancelled, void *context) {
    stardict_cache_t *c = s_cache;
    if (c && c->magic == STARDICT_CACHE_MAGIC && c->ifo_words == word_count &&
        c->idx_size == idx_size && !strcmp(c->path, ifo_path)) return c;
    if (word_count == 0 || word_count > (idx_size / STARDICT_IDX_REC_EXTRA)) return NULL;
    cache_release();
    c = stardict_calloc(1, sizeof(*c));
    if (!c) return NULL;
    c->key_ptr = stardict_calloc(word_count, sizeof(*c->key_ptr));
    c->data_off = stardict_calloc(word_count, sizeof(*c->data_off));
    c->data_len = stardict_calloc(word_count, sizeof(*c->data_len));
    if (!c->key_ptr || !c->data_off || !c->data_len) { cache_free(c); return NULL; }
    char idx_path[256], dict_unused[256];
    if (!book_stardict_data_paths(ifo_path, idx_path, sizeof(idx_path), dict_unused, sizeof(dict_unused))) {
        cache_free(c); return NULL;
    }
    FILE *f = fopen(idx_path, "rb");
    if (!f) { cache_free(c); return NULL; }
    unsigned char *buf = heap_caps_malloc(idx_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buf) { fclose(f); cache_free(c); return NULL; }
    bool ok = read_at(f, 0, buf, idx_size);
    fclose(f);
    if (!ok) { free(buf); cache_free(c); return NULL; }

    /* 第一遍：统计可入表词头与词头池总长；跳过空/超长/非法 UTF-8 词头而不是整体失败。
       Pass one counts usable headwords and pool bytes; unusable ones are skipped, not fatal. */
    size_t pool = 0;
    uint32_t accepted = 0;
    uint32_t p = 0;
    for (uint32_t i = 0; i < word_count && p < idx_size; ++i) {
        if (cancelled && cancelled(context)) { free(buf); cache_free(c); return NULL; }
        const unsigned char *z = memchr(buf + p, 0, idx_size - p);
        if (!z) break;
        const size_t len = (size_t)(z - (buf + p));
        const size_t after = (size_t)(z - buf) + 1;
        if (after + 8u > idx_size) break;
        if (len > 0 && len <= STARDICT_WORD_MAX && utf8_valid((const char *)buf + p, len)) {
            pool += len + 1;
            ++accepted;
        }
        p = (uint32_t)(after + 8u);
    }
    if (!accepted || !pool) { free(buf); cache_free(c); return NULL; }
    c->keys = heap_caps_malloc(pool, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!c->keys) { free(buf); cache_free(c); return NULL; }

    p = 0;
    uint32_t n = 0;
    for (uint32_t i = 0; i < word_count && p < idx_size && n < accepted; ++i) {
        const unsigned char *z = memchr(buf + p, 0, idx_size - p);
        if (!z) break;
        const size_t len = (size_t)(z - (buf + p));
        const size_t after = (size_t)(z - buf) + 1;
        if (after + 8u > idx_size) break;
        if (len > 0 && len <= STARDICT_WORD_MAX && utf8_valid((const char *)buf + p, len)) {
            c->key_ptr[n] = (uint32_t)c->keys_used;
            memcpy(c->keys + c->keys_used, buf + p, len + 1);
            c->keys_used += len + 1;
            c->data_off[n] = be32(buf + after);
            c->data_len[n] = be32(buf + after + 4);
            ++n;
        }
        p = (uint32_t)(after + 8u);
    }
    free(buf);
    c->magic = STARDICT_CACHE_MAGIC;
    snprintf(c->path, sizeof(c->path), "%s", ifo_path);
    c->ifo_words = word_count;
    c->word_count = n;
    c->idx_size = idx_size;
    /* StarDict 的 .idx 常按不区分大小写排序，与 strcmp 字节序不一致；统一重排后二分才可靠。
       排序失败时保留原序，由查询侧的线性回退兜底。
       StarDict .idx files are often case-insensitively sorted, which differs from strcmp byte order.
       Re-sort so binary search is reliable; keep the original order and lean on the linear fallback if it fails. */
    stardict_row_t *rows = heap_caps_malloc((size_t)n * sizeof(*rows), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (rows) {
        for (uint32_t i = 0; i < n; ++i)
            rows[i] = (stardict_row_t){c->keys + c->key_ptr[i], c->data_off[i], c->data_len[i]};
        qsort(rows, n, sizeof(*rows), row_compare);
        for (uint32_t i = 0; i < n; ++i) {
            c->key_ptr[i] = (uint32_t)(rows[i].key - c->keys);
            c->data_off[i] = rows[i].off;
            c->data_len[i] = rows[i].len;
        }
        free(rows);
        c->sorted = true;
    }
    s_cache = c;
    return c;
}

/* StarDict 里以 NUL 结尾的文本型字段；其余类型（长度前缀/二进制）暂不支持。 */
static bool type_is_cstr(char t) { return t && strchr("mgtxkhwWn", t) != NULL; }

/* 把 .dict 词条内容映射到 result：优先取纯文本释义字段 'm'。
   sametypesequence 存在时按类型序列逐字段走；否则首字节是本条类型。 */
static book_dictionary_status_t fill_entry(const unsigned char *data, uint32_t data_len,
                                           const char *same_seq, book_dictionary_result_t *r) {
    const char *text = NULL;
    uint32_t text_len = 0;
    if (same_seq && same_seq[0]) {
        for (const char *p = same_seq; *p; ++p)
            if (!type_is_cstr(*p)) return BOOK_DICTIONARY_UNSUPPORTED;
        uint32_t pos = 0;
        for (const char *p = same_seq; *p && pos <= data_len; ++p) {
            const unsigned char *z = pos < data_len ? memchr(data + pos, 0, data_len - pos) : NULL;
            const uint32_t field_len = z ? (uint32_t)(z - (data + pos)) : data_len - pos;
            if (*p == 'm' && !text) { text = (const char *)data + pos; text_len = field_len; }
            pos += field_len + (z ? 1u : 0u);
        }
        if (!text) return BOOK_DICTIONARY_UNSUPPORTED;
    } else {
        /* 无 sametypesequence：首字节是类型，'m' 后接纯文本到结尾。 */
        if (data_len < 2 || !type_is_cstr((char)data[0])) return BOOK_DICTIONARY_UNSUPPORTED;
        if (data[0] != 'm') return BOOK_DICTIONARY_UNSUPPORTED;
        text = (const char *)data + 1;
        text_len = data_len - 1;
    }
    if (text_len == 0) return BOOK_DICTIONARY_CORRUPT;
    /* 释义超出卡片缓冲时按 UTF-8 边界截断并补省略号；整本词库不因个别长词条被判损坏。
       Truncate at a UTF-8 boundary with an ellipsis; one long entry must not fail the whole lookup. */
    const size_t cap = sizeof(r->definition);
    const size_t mark = sizeof(STARDICT_TRUNCATE_MARK) - 1;
    size_t keep = text_len;
    bool truncated = false;
    if (keep + 1 > cap) {
        keep = cap - 1 - mark;
        while (keep && ((unsigned char)text[keep] & 0xc0) == 0x80) --keep;
        truncated = true;
    }
    if (!utf8_valid(text, keep)) return BOOK_DICTIONARY_CORRUPT;
    memcpy(r->definition, text, keep);
    if (truncated) memcpy(r->definition + keep, STARDICT_TRUNCATE_MARK, mark);
    r->definition[keep + (truncated ? mark : 0)] = 0;
    return BOOK_DICTIONARY_OK;
}

book_dictionary_status_t book_stardict_lookup(const char *ifo_path, const char *query,
    book_dictionary_result_t *result, book_dictionary_cancel_fn cancelled, void *context) {
    if (!result) return BOOK_DICTIONARY_CORRUPT;
    memset(result, 0, sizeof(*result));
    result->status = BOOK_DICTIONARY_CORRUPT;
    size_t qn = query ? strnlen(query, BOOK_DICTIONARY_QUERY_MAX + 1) : 0;
    if (!query || !qn || qn > BOOK_DICTIONARY_QUERY_MAX || !utf8_valid(query, qn))
        return result->status;
    memcpy(result->query, query, qn + 1);
    if (cancelled && cancelled(context)) return result->status = BOOK_DICTIONARY_CANCELLED;

    uint32_t word_count = 0, idx_size = 0;
    char book_name[sizeof(result->source)], same_seq[16];
    if (!book_stardict_parse_ifo(ifo_path, &word_count, &idx_size,
                                 book_name, sizeof(book_name), same_seq, sizeof(same_seq)))
        return BOOK_DICTIONARY_UNSUPPORTED;
    snprintf(result->source, sizeof(result->source), "%s", book_name[0] ? book_name : "StarDict");

    const stardict_cache_t *c = idx_cache(ifo_path, word_count, idx_size, cancelled, context);
    if (!c) return cancelled && cancelled(context) ? BOOK_DICTIONARY_CANCELLED : BOOK_DICTIONARY_BUSY;

    char idx_path[256], dict_path[256];
    if (!book_stardict_data_paths(ifo_path, idx_path, sizeof(idx_path), dict_path, sizeof(dict_path)))
        return BOOK_DICTIONARY_IO;
    FILE *fd = fopen(dict_path, "rb");
    if (!fd) return BOOK_DICTIONARY_MISSING;
    /* dictzip（gzip 魔数）需要解压后随机访问，此读取器不支持，明确返回 UNSUPPORTED。 */
    unsigned char magic[2] = {0};
    if (read_at(fd, 0, magic, sizeof(magic)) && magic[0] == 0x1f && magic[1] == 0x8b) {
        fclose(fd);
        return result->status = BOOK_DICTIONARY_UNSUPPORTED;
    }

    book_dictionary_status_t status = BOOK_DICTIONARY_NOT_FOUND;
    const uint32_t entries = c->word_count; /* 实际入表词数，可能少于 .ifo 声明值 */
    uint32_t hit = entries;
    uint32_t lo = 0, hi = entries;
    while (lo < hi) {
        if (cancelled && cancelled(context)) { status = BOOK_DICTIONARY_CANCELLED; break; }
        uint32_t mid = lo + (hi - lo) / 2;
        int order = strcmp(query, c->keys + c->key_ptr[mid]);
        if (order > 0) lo = mid + 1;
        else hi = mid;
    }
    if (status == BOOK_DICTIONARY_NOT_FOUND && lo < entries && !strcmp(query, c->keys + c->key_ptr[lo]))
        hit = lo;
    /* 索引没能重排时二分会漏词，先补一次精确线性扫描（无额外 IO）。 */
    if (status == BOOK_DICTIONARY_NOT_FOUND && hit >= entries && !c->sorted) {
        for (uint32_t i = 0; i < entries; ++i) {
            if (cancelled && cancelled(context)) { status = BOOK_DICTIONARY_CANCELLED; break; }
            if (!strcmp(query, c->keys + c->key_ptr[i])) { hit = i; break; }
        }
    }
    /* 精确未命中再扫一遍归一形式，容忍大小写、弯撇号与连字符变体。 */
    if (status == BOOK_DICTIONARY_NOT_FOUND && hit >= entries) {
        for (uint32_t i = 0; i < entries; ++i) {
            if (cancelled && cancelled(context)) { status = BOOK_DICTIONARY_CANCELLED; break; }
            const char *key = c->keys + c->key_ptr[i];
            if (fold_equal(query, qn, key, strlen(key))) { hit = i; break; }
        }
    }
    if (status == BOOK_DICTIONARY_NOT_FOUND && hit < entries) {
        uint32_t off = c->data_off[hit], len = c->data_len[hit];
        if (len == 0 || len > STARDICT_ENTRY_MAX) status = BOOK_DICTIONARY_CORRUPT;
        else {
            unsigned char *data = heap_caps_malloc(len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            if (!data) status = BOOK_DICTIONARY_BUSY;
            else if (!read_at(fd, off, data, len)) status = BOOK_DICTIONARY_IO;
            else status = fill_entry(data, len, same_seq, result);
            free(data);
        }
    }
    fclose(fd);
    if (cancelled && cancelled(context)) status = BOOK_DICTIONARY_CANCELLED;
    result->status = status;
    return status;
}
