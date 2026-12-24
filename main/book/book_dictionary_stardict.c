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
#include "gbk.h"
#include "esp_heap_caps.h"
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <zlib.h>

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
    bool offset64;       /* .ifo 的 idxoffsetbits=64 / 64-bit offsets declared by .ifo */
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
        uint32_t cp = n == 1 ? c : c & (0xffu >> (n + 1));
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
    uint32_t v = n == 1 ? c : c & (0xffu >> (n + 1));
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

typedef struct {
    uint32_t word_count;
    uint32_t idx_size;
    bool offset64;
    char encoding[32];
} stardict_ifo_t;

static bool parse_ifo_full(const char *path, stardict_ifo_t *info, char *book_name, size_t name_cap,
                           char *same_seq, size_t seq_cap) {
    if (!path || !info) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    char line[768];
    bool seen_version = false, seen_count = false, seen_idx = false, bad = false;
    info->word_count = 0; info->idx_size = 0; info->offset64 = false;
    info->encoding[0] = 0;
    if (name_cap) book_name[0] = 0;
    if (seq_cap) same_seq[0] = 0;
    bool first_line = true;
    while (!bad && fgets(line, sizeof(line), f)) {
        char *text = line;
        if (first_line) {
            first_line = false;
            /* 部分打包工具写入 UTF-8 BOM，不能让首行键名失配。/ Some packers emit a UTF-8 BOM; do not let it hide the first key. */
            if ((unsigned char)text[0] == 0xef && (unsigned char)text[1] == 0xbb &&
                (unsigned char)text[2] == 0xbf) text += 3;
        }
        char *value = strchr(text, '=');
        if (!value) continue;
        *value++ = 0;
        char *key = trim(text);
        value = trim(value);
        if (!*key) continue;
        if (!strcmp(key, "version")) {
            /* 2.4.x 与 3.0.x 的 .idx 布局一致，也接受不带小版本号的 2.4 / 3.0。
               Both versions share the .idx layout; accept bare 2.4 / 3.0 too. */
            seen_version = !strncmp(value, "2.4", 3) || !strncmp(value, "3.0", 3);
        } else if (!strcmp(key, "encoding") && *value) {
            snprintf(info->encoding, sizeof(info->encoding), "%s", value);
        } else if (!strcmp(key, "wordcount")) {
            char *end = NULL;
            unsigned long long v = strtoull(value, &end, 10);
            if (end == value || v == 0 || v > 0x7fffffffu) { bad = true; break; }
            info->word_count = (uint32_t)v; seen_count = true;
        } else if (!strcmp(key, "idxfilesize")) {
            char *end = NULL;
            unsigned long long v = strtoull(value, &end, 10);
            if (end == value || v == 0 || v > STARDICT_IDX_MAX_BYTES) { bad = true; break; }
            info->idx_size = (uint32_t)v; seen_idx = true;
        } else if (!strcmp(key, "idxoffsetbits")) {
            if (!strcmp(value, "64")) info->offset64 = true;
            else if (!strcmp(value, "32")) info->offset64 = false;
            else bad = true;
        } else if (!strcmp(key, "bookname") && name_cap) {
            snprintf(book_name, name_cap, "%s", value);
        } else if (!strcmp(key, "sametypesequence") && seq_cap) {
            /* 截断类型序列会让后续字段全部错位，宁可拒绝。/ A truncated sequence would shift every later field, so refuse it. */
            if (strlen(value) >= seq_cap) bad = true;
            else snprintf(same_seq, seq_cap, "%s", value);
        }
    }
    fclose(f);
    return !bad && seen_version && seen_count && seen_idx;
}

bool book_stardict_parse_ifo(const char *path, uint32_t *word_count, uint32_t *idx_size,
                             char *book_name, size_t name_cap, char *same_seq, size_t seq_cap) {
    if (!word_count || !idx_size) return false;
    stardict_ifo_t info;
    if (!parse_ifo_full(path, &info, book_name, name_cap, same_seq, seq_cap)) return false;
    *word_count = info.word_count;
    *idx_size = info.idx_size;
    return true;
}

/* 在 .ifo 同目录里按后缀列表找数据文件：词干相同者优先，其次才接受目录里唯一候选。
   多个异名候选时拒绝而不是任选其一——猜错会读到别的词库的索引或释义。
   Pick a data file in the .ifo directory from the suffix list: same-stem candidates win, and
   an unrelated name is accepted only when it is the sole candidate. Refuse when several
   unrelated candidates exist because guessing would read another dictionary's data. */
static bool pick_sibling(const char *ifo_path, const char *const *suffixes, size_t suffix_count,
                         char *out, size_t cap) {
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
    /* d_name 最长 255 字节：缓冲取 256 并用定长拷贝，避免 snprintf 触发 -Wformat-truncation。 */
    /* d_name is at most 255 bytes: size the buffer at 256 and copy by length, so snprintf
       cannot trip -Wformat-truncation. */
    char best[256] = {0};
    int best_score = 2;
    int best_suffix = -1;
    unsigned matches = 0;
    struct dirent *entry;
    while ((entry = readdir(d)) != NULL) {
        const char *cand = entry->d_name;
        if (cand[0] == '.') continue;
        const size_t len = strlen(cand);
        int which = -1;
        size_t suffix_len = 0;
        for (size_t i = 0; i < suffix_count; ++i) {
            const size_t n = strlen(suffixes[i]);
            if (len > n && !strcasecmp(cand + len - n, suffixes[i])) { which = (int)i; suffix_len = n; break; }
        }
        if (which < 0) continue;
        const bool stem_match = len - suffix_len == stem_len && !strncasecmp(cand, name, stem_len);
        const int score = stem_match ? 0 : 1;
        if (score > best_score) continue;
        if (score == best_score) {
            if (stem_match) {
                if (which > best_suffix) continue;
                if (which == best_suffix) {
                    ++matches;
                    if (best[0] && strcmp(cand, best) >= 0) continue;
                } else {
                    matches = 1;
                }
            } else {
                ++matches;
                if (best[0] && strcmp(cand, best) >= 0) continue;
            }
        } else {
            matches = 1;
        }
        if (len >= sizeof(best)) continue;
        memcpy(best, cand, len + 1);
        best_score = score;
        best_suffix = which;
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
    static const char *const idx_suffixes[] = {".idx", ".idx.gz"};
    static const char *const dict_suffixes[] = {".dict", ".dict.dz"};
    /* 先直接试与 .ifo 同词干的标准文件名，再回退同目录后缀扫描。 */
    /* Try the standard same-stem names first, then fall back to suffix scanning in the directory. */
    char stem[256];
    if (n - 4 >= sizeof(stem)) return false;
    memcpy(stem, ifo_path, n - 4);
    stem[n - 4] = 0;
    struct stat st;
    bool have_idx = false, have_dict = false;
    int w = snprintf(idx_path, idx_cap, "%s.idx", stem);
    if (w > 0 && (size_t)w < idx_cap && !stat(idx_path, &st) && S_ISREG(st.st_mode)) have_idx = true;
    if (!have_idx) {
        w = snprintf(idx_path, idx_cap, "%s.idx.gz", stem);
        if (w > 0 && (size_t)w < idx_cap && !stat(idx_path, &st) && S_ISREG(st.st_mode)) have_idx = true;
    }
    if (!have_idx && !pick_sibling(ifo_path, idx_suffixes, 2, idx_path, idx_cap)) return false;
    w = snprintf(dict_path, dict_cap, "%s.dict", stem);
    if (w > 0 && (size_t)w < dict_cap && !stat(dict_path, &st) && S_ISREG(st.st_mode)) have_dict = true;
    if (!have_dict) {
        w = snprintf(dict_path, dict_cap, "%s.dict.dz", stem);
        if (w > 0 && (size_t)w < dict_cap && !stat(dict_path, &st) && S_ISREG(st.st_mode)) have_dict = true;
    }
    if (!have_dict && !pick_sibling(ifo_path, dict_suffixes, 2, dict_path, dict_cap)) return false;
    return true;
}

/* 把整份 gzip 压缩的 .idx.gz 解压到已分配的 idx_size 缓冲；输出长度必须与 .ifo 声明一致。 */
/* Inflate a whole gzip-compressed .idx.gz into the allocated buffer; its length must match .ifo. */
static bool read_idx_gz(FILE *f, unsigned char *buf, uint32_t size) {
    /* 输入缓冲放堆上：查词任务只有 10 KiB 栈，4 KiB 栈数组叠加 zlib 会溢出重启。 */
    /* Input buffer on the heap: the lookup task has a 10 KiB stack and a 4 KiB local plus zlib overflowed it. */
    unsigned char *in = stardict_calloc(1, 4096);
    if (!in) return false;
    z_stream zs;
    memset(&zs, 0, sizeof(zs));
    if (inflateInit2(&zs, 15 + 16) != Z_OK) { free(in); return false; }
    uint32_t produced = 0;
    bool ok = false;
    for (;;) {
        if (zs.avail_in == 0) {
            const size_t n = fread(in, 1, 4096, f);
            if (!n) break;
            zs.next_in = in;
            zs.avail_in = (uInt)n;
        }
        if (produced >= size) { ok = true; break; }
        zs.next_out = buf + produced;
        zs.avail_out = size - produced;
        const int zr = inflate(&zs, Z_NO_FLUSH);
        produced = (uint32_t)zs.total_out;
        if (zr == Z_STREAM_END) { ok = produced == size; break; }
        if (zr != Z_OK && zr != Z_BUF_ERROR) break;
        if (zr == Z_BUF_ERROR && (zs.avail_in != 0 || feof(f))) break;
    }
    inflateEnd(&zs);
    free(in);
    return ok && produced == size;
}

/* 构建/复用词表。索引在 PSRAM 中，词头排序所以能二分；失配路径或词数变化时重建。 */
static const stardict_cache_t *idx_cache(const char *ifo_path, uint32_t word_count, uint32_t idx_size,
                                         bool offset64, book_dictionary_cancel_fn cancelled, void *context) {
    stardict_cache_t *c = s_cache;
    if (c && c->magic == STARDICT_CACHE_MAGIC && c->ifo_words == word_count &&
        c->idx_size == idx_size && c->offset64 == offset64 && !strcmp(c->path, ifo_path)) return c;
    const uint32_t offset_bytes = offset64 ? 8u : 4u;
    const uint32_t rec_extra = offset_bytes + 4u; /* NUL 之后的偏移与长度 / offset and length after the NUL */
    if (word_count == 0 || word_count > (idx_size / (1u + rec_extra))) return NULL;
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
    /* 按魔数判断是否 gzip，而不是只看扩展名：有些包把压缩索引仍命名为 .idx。 */
    /* Detect gzip by magic rather than extension: some packs keep a compressed index named .idx. */
    unsigned char magic[2] = {0};
    const bool gz = fread(magic, 1, sizeof(magic), f) == sizeof(magic) &&
                    magic[0] == 0x1f && magic[1] == 0x8b;
    rewind(f);
    const bool ok = gz ? read_idx_gz(f, buf, idx_size) : read_at(f, 0, buf, idx_size);
    fclose(f);
    if (!ok) { free(buf); cache_free(c); return NULL; }

    /* 第一遍：统计可入表词头与词头池总长；跳过空/超长/非法 UTF-8 词头而不是整体失败。
       64 位偏移超出 4 GiB 的词条同样跳过，避免截断后读错位置。
       Pass one counts usable headwords and pool bytes; unusable ones are skipped, not fatal.
       Entries whose 64-bit offset exceeds 4 GiB are skipped too so truncated offsets never read elsewhere. */
    size_t pool = 0;
    uint32_t accepted = 0;
    uint32_t p = 0;
    for (uint32_t i = 0; i < word_count && p < idx_size; ++i) {
        if (cancelled && cancelled(context)) { free(buf); cache_free(c); return NULL; }
        const unsigned char *z = memchr(buf + p, 0, idx_size - p);
        if (!z) break;
        const size_t len = (size_t)(z - (buf + p));
        const size_t after = (size_t)(z - buf) + 1;
        if (after + rec_extra > idx_size) break;
        const bool off_ok = !offset64 || be32(buf + after) == 0;
        if (off_ok && len > 0 && len <= STARDICT_WORD_MAX && utf8_valid((const char *)buf + p, len)) {
            pool += len + 1;
            ++accepted;
        }
        p = (uint32_t)(after + rec_extra);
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
        if (after + rec_extra > idx_size) break;
        const bool off_ok = !offset64 || be32(buf + after) == 0;
        if (off_ok && len > 0 && len <= STARDICT_WORD_MAX && utf8_valid((const char *)buf + p, len)) {
            c->key_ptr[n] = (uint32_t)c->keys_used;
            memcpy(c->keys + c->keys_used, buf + p, len + 1);
            c->keys_used += len + 1;
            c->data_off[n] = be32(buf + after + offset_bytes - 4);
            c->data_len[n] = be32(buf + after + offset_bytes);
            ++n;
        }
        p = (uint32_t)(after + rec_extra);
    }
    free(buf);
    c->magic = STARDICT_CACHE_MAGIC;
    snprintf(c->path, sizeof(c->path), "%s", ifo_path);
    c->ifo_words = word_count;
    c->word_count = n;
    c->idx_size = idx_size;
    c->offset64 = offset64;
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

/* 大写类型（W/P/X 等）是 4 字节大端长度前缀的二进制块，其余小写类型为 NUL 结尾文本。
   Uppercase types (W/P/X ...) are binary blobs with a 4-byte big-endian length; lowercase types are NUL-terminated text. */
static bool type_is_binary(char t) { return t >= 'A' && t <= 'Z'; }

static void take_text_field(const unsigned char *data, uint32_t pos, uint32_t len, bool is_m,
                            const unsigned char **m_text, uint32_t *m_len,
                            const unsigned char **any_text, uint32_t *any_len) {
    if (!*any_text) { *any_text = data + pos; *any_len = len; }
    if (is_m && !*m_text) { *m_text = data + pos; *m_len = len; }
}

/* 把 .dict 词条内容映射到 result：优先取纯文本释义字段 'm'，没有 'm' 时退回第一个文本字段。
   有 sametypesequence 时按类型序列逐字段走；没有时每个字段自带 1 字节类型。
   Map a .dict entry to result: prefer the 'm' plain-text field, else the first text field.
   With sametypesequence the type order is fixed; otherwise every field carries a leading type byte. */
/* 旧版 StarDict（尤其 2006 年前后的中文词库）常省略 encoding= 并用 GBK/GB2312 存释义。
   .ifo 未声明编码时，若文本不是合法 UTF-8，就按已有 GBK 表转码；声明 UTF-8 的坏字节仍判损坏。
   Legacy StarDict dictionaries often omit encoding= and store GBK/GB2312 definitions. When the
   .ifo declares no encoding and the text is not valid UTF-8, decode via the built-in GBK table. */
static bool legacy_gbk_encoding(const char *encoding) {
    return !strcasecmp(encoding, "gbk") || !strcasecmp(encoding, "gb2312") ||
           !strcasecmp(encoding, "gb18030") || !strcasecmp(encoding, "cp936") ||
           !strcasecmp(encoding, "ms936") || !strcasecmp(encoding, "gb_2312-80");
}

static book_dictionary_status_t fill_entry(const unsigned char *data, uint32_t data_len,
                                           const char *same_seq, const char *encoding,
                                           book_dictionary_result_t *r) {
    const unsigned char *m_text = NULL, *any_text = NULL;
    uint32_t m_len = 0, any_len = 0;
    if (same_seq && same_seq[0]) {
        uint32_t pos = 0;
        for (const char *p = same_seq; *p; ++p) {
            /* 规范：设置 sametypesequence 时，末字段省略结束符/长度前缀，长度由条目总长决定。
               Spec: with sametypesequence the last field omits its terminator/size marker;
               its length is the remainder of the entry. */
            const bool last = p[1] == 0;
            if (last && pos > data_len) return BOOK_DICTIONARY_CORRUPT;
            if (type_is_binary(*p)) {
                uint32_t flen;
                if (last) {
                    flen = data_len - pos;
                } else {
                    if (pos > data_len || data_len - pos < 4) return BOOK_DICTIONARY_CORRUPT;
                    flen = be32(data + pos);
                    pos += 4;
                    if (flen > data_len - pos) return BOOK_DICTIONARY_CORRUPT;
                }
                pos += flen;
                continue;
            }
            const uint32_t begin = pos;
            uint32_t flen;
            if (last) {
                flen = data_len - pos;
                if (flen && data[data_len - 1] == 0) --flen; /* 容忍仍带结尾 NUL 的打包器 / tolerate packers that keep the NUL */
                pos = data_len;
            } else {
                const unsigned char *z = pos < data_len ? memchr(data + pos, 0, data_len - pos) : NULL;
                flen = z ? (uint32_t)(z - (data + pos)) : data_len - pos;
                pos += flen + (z ? 1u : 0u);
            }
            take_text_field(data, begin, flen, *p == 'm', &m_text, &m_len, &any_text, &any_len);
        }
    } else {
        uint32_t pos = 0;
        while (pos < data_len) {
            const char t = (char)data[pos++];
            if (type_is_binary(t)) {
                if (data_len - pos < 4) return BOOK_DICTIONARY_CORRUPT;
                const uint32_t flen = be32(data + pos);
                pos += 4;
                if (flen > data_len - pos) return BOOK_DICTIONARY_CORRUPT;
                pos += flen;
                continue;
            }
            const uint32_t begin = pos;
            const unsigned char *z = memchr(data + pos, 0, data_len - pos);
            const uint32_t flen = z ? (uint32_t)(z - (data + pos)) : data_len - pos;
            pos += flen + (z ? 1u : 0u);
            take_text_field(data, begin, flen, t == 'm', &m_text, &m_len, &any_text, &any_len);
        }
    }
    const char *text = (const char *)(m_text ? m_text : any_text);
    uint32_t text_len = m_text ? m_len : any_len;
    if (!text) return BOOK_DICTIONARY_UNSUPPORTED;
    if (text_len == 0) return BOOK_DICTIONARY_CORRUPT;
    char *converted = NULL;
    book_dictionary_status_t status = BOOK_DICTIONARY_OK;
    if (!utf8_valid(text, text_len) && (!encoding[0] || legacy_gbk_encoding(encoding))) {
        const size_t conv_cap = (size_t)text_len * 3u + 1u;
        converted = malloc(conv_cap);
        if (!converted) return BOOK_DICTIONARY_BUSY;
        if (!gbk_to_utf8(text, text_len, converted, conv_cap) ||
            !utf8_valid(converted, strlen(converted))) {
            status = BOOK_DICTIONARY_CORRUPT;
            goto done;
        }
        text = converted;
        text_len = (uint32_t)strlen(converted);
    }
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
    if (!utf8_valid(text, keep)) { status = BOOK_DICTIONARY_CORRUPT; goto done; }
    memcpy(r->definition, text, keep);
    if (truncated) memcpy(r->definition + keep, STARDICT_TRUNCATE_MARK, mark);
    r->definition[keep + (truncated ? mark : 0)] = 0;
done:
    free(converted);
    return status;
}

/* ---- dictzip（.dict.dz）随机读取 ---- */
typedef struct {
    uint32_t chlen;     /* 每块解压后的固定长度 / uncompressed length of a full chunk */
    uint32_t chcnt;     /* 块数 / chunk count */
    uint32_t data_start;/* 压缩数据起始偏移 / start offset of compressed chunks */
    uint32_t max_clen;  /* 最大压缩块长 / largest compressed chunk */
    uint16_t *sizes;    /* 各块压缩长度 / compressed length per chunk */
} dictzip_t;

static uint32_t le16(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8);
}

static void dictzip_free(dictzip_t *d) {
    if (!d) return;
    free(d->sizes);
    d->sizes = NULL;
}

static bool skip_cstr_field(FILE *f) {
    int c;
    while ((c = fgetc(f)) != EOF && c) {}
    return c == 0;
}

/* 解析 gzip 头里的 RA 扩展字段（dictzip 随机访问表）。失败返回 false，由调用方报不支持。 */
/* Parse the RA extra field (dictzip random-access table) in the gzip header. */
static bool dictzip_parse(FILE *f, dictzip_t *d) {
    memset(d, 0, sizeof(*d));
    if (fseek(f, 0, SEEK_SET)) return false;
    unsigned char h[10];
    if (fread(h, 1, sizeof(h), f) != sizeof(h)) return false;
    if (h[0] != 0x1f || h[1] != 0x8b || h[2] != 8 || (h[3] & 0xe0)) return false;
    const unsigned flg = h[3];
    if (flg & 0x04) {
        unsigned char xl[2];
        if (fread(xl, 1, 2, f) != 2) return false;
        uint32_t left = le16(xl);
        while (left >= 4) {
            unsigned char sh[4];
            if (fread(sh, 1, 4, f) != 4) { dictzip_free(d); return false; }
            const uint32_t slen = le16(sh + 2);
            left -= 4;
            if (slen > left) { dictzip_free(d); return false; }
            uint32_t pay = slen;
            if (sh[0] == 'R' && sh[1] == 'A' && !d->sizes) {
                if (pay < 6) { dictzip_free(d); return false; }
                unsigned char ra[6];
                if (fread(ra, 1, 6, f) != 6) { dictzip_free(d); return false; }
                pay -= 6;
                const uint32_t ver = le16(ra), chlen = le16(ra + 2), chcnt = le16(ra + 4);
                if (ver != 1 || !chlen || !chcnt || (uint64_t)chcnt * 2u > pay) {
                    dictzip_free(d); return false;
                }
                uint16_t *sizes = heap_caps_malloc((size_t)chcnt * sizeof(*sizes),
                                                   MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
                if (!sizes) { dictzip_free(d); return false; }
                for (uint32_t i = 0; i < chcnt; ++i) {
                    unsigned char b[2];
                    if (fread(b, 1, 2, f) != 2) { free(sizes); dictzip_free(d); return false; }
                    sizes[i] = (uint16_t)le16(b);
                    if (!sizes[i]) { free(sizes); dictzip_free(d); return false; }
                    if (sizes[i] > d->max_clen) d->max_clen = sizes[i];
                }
                pay -= chcnt * 2u;
                d->sizes = sizes;
                d->chlen = chlen;
                d->chcnt = chcnt;
            }
            if (pay && fseek(f, (long)pay, SEEK_CUR)) { dictzip_free(d); return false; }
            left -= slen;
        }
        if (left && fseek(f, (long)left, SEEK_CUR)) { dictzip_free(d); return false; }
    }
    if ((flg & 0x08) && !skip_cstr_field(f)) { dictzip_free(d); return false; }
    if ((flg & 0x10) && !skip_cstr_field(f)) { dictzip_free(d); return false; }
    if (flg & 0x02) {
        unsigned char crc[2];
        if (fread(crc, 1, 2, f) != 2) { dictzip_free(d); return false; }
    }
    const long start = ftell(f);
    if (!d->sizes || start < 0) { dictzip_free(d); return false; }
    d->data_start = (uint32_t)start;
    if (fseek(f, 0, SEEK_END)) { dictzip_free(d); return false; }
    const long file_len = ftell(f);
    uint64_t total = (uint64_t)d->data_start;
    for (uint32_t i = 0; i < d->chcnt; ++i) total += d->sizes[i];
    if (file_len < 0 || total > (uint64_t)file_len) { dictzip_free(d); return false; }
    return true;
}

/* 按需解压覆盖 [off, off+len) 的块，返回原始词条字节；每块在 Z_FULL_FLUSH 边界可独立解开。 */
/* Inflate only the chunks covering [off, off+len); each chunk decodes independently at a Z_FULL_FLUSH boundary. */
static bool dictzip_read(FILE *fd, const dictzip_t *d, uint32_t off, uint8_t *dst, uint32_t len,
                         book_dictionary_cancel_fn cancelled, void *context) {
    if (!len) return true;
    if ((uint64_t)off + len > (uint64_t)d->chlen * d->chcnt) return false;
    uint8_t *comp = heap_caps_malloc(d->max_clen, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    uint8_t *out = heap_caps_malloc(d->chlen, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!comp || !out) { free(comp); free(out); return false; }
    uint32_t chunk = off / d->chlen, skip = off % d->chlen, done = 0;
    bool ok = true;
    while (ok && done < len) {
        if (chunk >= d->chcnt || (cancelled && cancelled(context))) { ok = false; break; }
        uint32_t coff = d->data_start;
        for (uint32_t i = 0; i < chunk; ++i) coff += d->sizes[i];
        const uint32_t clen = d->sizes[chunk];
        if (!clen || clen > d->max_clen || fseek(fd, (long)coff, SEEK_SET) ||
            fread(comp, 1, clen, fd) != clen) { ok = false; break; }
        z_stream zs;
        memset(&zs, 0, sizeof(zs));
        if (inflateInit2(&zs, -15) != Z_OK) { ok = false; break; }
        zs.next_in = comp;
        zs.avail_in = clen;
        zs.next_out = out;
        zs.avail_out = d->chlen;
        const int zr = inflate(&zs, Z_FINISH);
        const size_t produced = (size_t)zs.total_out;
        inflateEnd(&zs);
        if (produced == 0 || (zr != Z_STREAM_END && produced < d->chlen)) { ok = false; break; }
        if (skip >= produced) { skip -= (uint32_t)produced; ++chunk; continue; }
        uint32_t avail = (uint32_t)produced - skip;
        uint32_t take = len - done;
        if (take > avail) take = avail;
        memcpy(dst + done, out + skip, take);
        done += take;
        skip = 0;
        ++chunk;
    }
    free(comp);
    free(out);
    return ok && done == len;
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

    stardict_ifo_t info;
    char book_name[sizeof(result->source)], same_seq[32];
    if (!parse_ifo_full(ifo_path, &info, book_name, sizeof(book_name), same_seq, sizeof(same_seq)))
        return BOOK_DICTIONARY_UNSUPPORTED;
    snprintf(result->source, sizeof(result->source), "%s", book_name[0] ? book_name : "StarDict");

    const stardict_cache_t *c = idx_cache(ifo_path, info.word_count, info.idx_size, info.offset64,
                                          cancelled, context);
    if (!c) return cancelled && cancelled(context) ? BOOK_DICTIONARY_CANCELLED : BOOK_DICTIONARY_BUSY;

    char idx_path[256], dict_path[256];
    if (!book_stardict_data_paths(ifo_path, idx_path, sizeof(idx_path), dict_path, sizeof(dict_path)))
        return BOOK_DICTIONARY_IO;
    FILE *fd = fopen(dict_path, "rb");
    if (!fd) return BOOK_DICTIONARY_MISSING;
    /* dictzip（gzip 头 + RA 块表）按块随机解压；普通 .dict 直接按偏移读取。 */
    /* Dictzip (gzip header with RA table) inflates only the needed chunks; plain .dict is read directly. */
    dictzip_t dz;
    bool compressed = false;
    unsigned char magic[2] = {0};
    if (read_at(fd, 0, magic, sizeof(magic)) && magic[0] == 0x1f && magic[1] == 0x8b) {
        if (!dictzip_parse(fd, &dz)) {
            dictzip_free(&dz);
            fclose(fd);
            return result->status = BOOK_DICTIONARY_UNSUPPORTED;
        }
        compressed = true;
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
            else {
                const bool got = compressed ? dictzip_read(fd, &dz, off, data, len, cancelled, context)
                                            : read_at(fd, off, data, len);
                status = !got ? BOOK_DICTIONARY_IO : fill_entry(data, len, same_seq, info.encoding, result);
            }
            free(data);
        }
    }
    if (compressed) dictzip_free(&dz);
    fclose(fd);
    if (cancelled && cancelled(context)) status = BOOK_DICTIONARY_CANCELLED;
    result->status = status;
    return status;
}
