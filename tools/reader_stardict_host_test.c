/*
 * SPDX-FileCopyrightText: 2026 mogo
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：真实 StarDict 读取器的成功、归一、截断与格式边界。
 * English: Actual StarDict reader success, folding, truncation and format boundaries.
 */
#include "book_dictionary.h"
#include "book_dictionary_stardict.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

#define WORK_CAP 1024

/* mkdir 在 POSIX 带权限位、在 mingw 只收路径；统一成一个调用点。
   mkdir takes a mode on POSIX but only a path on mingw, so funnel both through one call site. */
static int make_dir(const char *path) {
#ifdef _WIN32
    return mkdir(path);
#else
    return mkdir(path, 0700);
#endif
}

typedef struct { const char *word; const char *text; size_t text_len; } entry_t;

static void put32(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8); p[3] = (unsigned char)v;
}

static void join(char *out, size_t cap, const char *dir, const char *name) {
    const int n = snprintf(out, cap, "%s/%s", dir, name);
    assert(n > 0 && (size_t)n < cap);
}

/* 写一份 StarDict 三件套并指定书名；dict_name 允许与 ifo 词干不同，用于验证同目录后缀扫描。 */
static void write_trio_named(const char *dir, const char *stem, const char *dict_name, const char *version,
                             const char *same_seq, const char *book_name, const entry_t *entries, size_t count) {
    char ifo[WORK_CAP], idx[WORK_CAP], dict[WORK_CAP];
    join(ifo, sizeof(ifo), dir, stem); strncat(ifo, ".ifo", sizeof(ifo) - strlen(ifo) - 1);
    join(idx, sizeof(idx), dir, stem); strncat(idx, ".idx", sizeof(idx) - strlen(idx) - 1);
    join(dict, sizeof(dict), dir, dict_name);

    size_t idx_bytes = 0;
    for (size_t i = 0; i < count; ++i) idx_bytes += strlen(entries[i].word) + 1 + 8;

    FILE *f = fopen(dict, "wb");
    assert(f);
    for (size_t i = 0; i < count; ++i) assert(fwrite(entries[i].text, 1, entries[i].text_len, f) == entries[i].text_len);
    assert(fclose(f) == 0);

    f = fopen(idx, "wb");
    assert(f);
    uint32_t offset = 0;
    for (size_t i = 0; i < count; ++i) {
        const size_t len = strlen(entries[i].word);
        unsigned char tail[8];
        put32(tail, offset);
        put32(tail + 4, (uint32_t)entries[i].text_len);
        assert(fwrite(entries[i].word, 1, len, f) == len);
        assert(fputc(0, f) != EOF);
        assert(fwrite(tail, 1, sizeof(tail), f) == sizeof(tail));
        offset += (uint32_t)entries[i].text_len;
    }
    assert(fclose(f) == 0);

    f = fopen(ifo, "wb");
    assert(f);
    fprintf(f, "StarDict's dict ifo file\nversion=%s\nwordcount=%zu\nidxfilesize=%zu\nbookname=%s\n",
            version, count, idx_bytes, book_name);
    if (same_seq) fprintf(f, "sametypesequence=%s\n", same_seq);
    assert(fclose(f) == 0);
}
static void write_trio(const char *dir, const char *stem, const char *dict_name, const char *version,
                       const char *same_seq, const entry_t *entries, size_t count) {
    write_trio_named(dir, stem, dict_name, version, same_seq, "Host Fixture", entries, count);
}

static void put64(unsigned char *p, uint64_t v) {
    for (int i = 7; i >= 0; --i) { p[i] = (unsigned char)v; v >>= 8; }
}

/* 构造任意格式的 StarDict 包：可选 64 位偏移、gzip 压缩索引、dictzip 分块压缩数据。 */
/* Build a StarDict package in arbitrary variants: optional 64-bit offsets, gzipped index and dictzip data. */
static void write_pack(const char *dir, const char *stem, const char *same_seq, int idxbits,
                       int dz_chlen, int gz_idx, const entry_t *entries, size_t count) {
    char ifo[WORK_CAP], idx[WORK_CAP], dict[WORK_CAP];
    join(ifo, sizeof(ifo), dir, stem); strncat(ifo, ".ifo", sizeof(ifo) - strlen(ifo) - 1);
    join(idx, sizeof(idx), dir, stem); strncat(idx, gz_idx ? ".idx.gz" : ".idx", sizeof(idx) - strlen(idx) - 1);
    join(dict, sizeof(dict), dir, stem); strncat(dict, dz_chlen > 0 ? ".dict.dz" : ".dict", sizeof(dict) - strlen(dict) - 1);
    const int ob = idxbits == 64 ? 8 : 4;

    char *blob = malloc(1);
    assert(blob);
    size_t blob_len = 0;
    uint32_t *offsets = malloc(count * sizeof(*offsets) + 1);
    assert(offsets);
    for (size_t i = 0; i < count; ++i) {
        offsets[i] = (uint32_t)blob_len;
        blob = realloc(blob, blob_len + entries[i].text_len + 1);
        assert(blob);
        memcpy(blob + blob_len, entries[i].text, entries[i].text_len);
        blob_len += entries[i].text_len;
    }

    size_t idx_len = 0;
    for (size_t i = 0; i < count; ++i) idx_len += strlen(entries[i].word) + 1 + (size_t)ob + 4;
    unsigned char *idxbuf = malloc(idx_len + 1);
    assert(idxbuf);
    size_t at = 0;
    for (size_t i = 0; i < count; ++i) {
        const size_t wl = strlen(entries[i].word);
        memcpy(idxbuf + at, entries[i].word, wl + 1); at += wl + 1;
        if (ob == 8) put64(idxbuf + at, offsets[i]);
        else put32(idxbuf + at, offsets[i]);
        at += (size_t)ob;
        put32(idxbuf + at, (uint32_t)entries[i].text_len); at += 4;
    }
    assert(at == idx_len);

    FILE *f = fopen(dict, "wb");
    assert(f);
    if (dz_chlen > 0) {
        z_stream zs;
        memset(&zs, 0, sizeof(zs));
        assert(deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY) == Z_OK);
        const size_t chunks = blob_len ? (blob_len + (size_t)dz_chlen - 1) / (size_t)dz_chlen : 1;
        unsigned char **comp = calloc(chunks, sizeof(*comp));
        uint32_t *clen = calloc(chunks, sizeof(*clen));
        assert(comp && clen);
        for (size_t c = 0; c < chunks; ++c) {
            const size_t off = c * (size_t)dz_chlen;
            const size_t n = off < blob_len ? (blob_len - off > (size_t)dz_chlen ? (size_t)dz_chlen : blob_len - off) : 0;
            const size_t cap = n * 2 + 256;
            comp[c] = malloc(cap);
            assert(comp[c]);
            zs.next_in = (Bytef *)(blob + off);
            zs.avail_in = (uInt)n;
            zs.next_out = comp[c];
            zs.avail_out = (uInt)cap;
            const int flush = c + 1 == chunks ? Z_FINISH : Z_FULL_FLUSH;
            assert(deflate(&zs, flush) == (flush == Z_FINISH ? Z_STREAM_END : Z_OK));
            clen[c] = (uint32_t)(cap - zs.avail_out);
            assert(clen[c] > 0 && clen[c] <= 0xffff);
        }
        assert(deflateEnd(&zs) == Z_OK);
        const unsigned char gz[10] = {0x1f, 0x8b, 0x08, 0x04, 0, 0, 0, 0, 0, 3};
        assert(fwrite(gz, 1, sizeof(gz), f) == sizeof(gz));
        const uint32_t slen = 6 + (uint32_t)chunks * 2;
        const uint32_t xlen = 4 + slen;
        assert(xlen <= 0xffff);
        unsigned char h[2] = {(unsigned char)xlen, (unsigned char)(xlen >> 8)};
        assert(fwrite(h, 1, 2, f) == 2);
        assert(fputc('R', f) != EOF && fputc('A', f) != EOF);
        h[0] = (unsigned char)slen; h[1] = (unsigned char)(slen >> 8);
        assert(fwrite(h, 1, 2, f) == 2);
        const unsigned char ra[6] = {1, 0, (unsigned char)dz_chlen, (unsigned char)(dz_chlen >> 8),
                                     (unsigned char)chunks, (unsigned char)(chunks >> 8)};
        assert(fwrite(ra, 1, 6, f) == 6);
        for (size_t c = 0; c < chunks; ++c) {
            h[0] = (unsigned char)clen[c]; h[1] = (unsigned char)(clen[c] >> 8);
            assert(fwrite(h, 1, 2, f) == 2);
        }
        for (size_t c = 0; c < chunks; ++c) {
            assert(fwrite(comp[c], 1, clen[c], f) == clen[c]);
            free(comp[c]);
        }
        free(comp); free(clen);
    } else {
        assert(blob_len == 0 || fwrite(blob, 1, blob_len, f) == blob_len);
    }
    assert(fclose(f) == 0);

    f = fopen(idx, "wb");
    assert(f);
    if (gz_idx) {
        unsigned char *gz = malloc(idx_len * 2 + 256);
        assert(gz);
        z_stream zs;
        memset(&zs, 0, sizeof(zs));
        assert(deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 15 + 16, 8, Z_DEFAULT_STRATEGY) == Z_OK);
        zs.next_in = idxbuf; zs.avail_in = (uInt)idx_len;
        zs.next_out = gz; zs.avail_out = (uInt)(idx_len * 2 + 256);
        assert(deflate(&zs, Z_FINISH) == Z_STREAM_END);
        const size_t got = (idx_len * 2 + 256) - zs.avail_out;
        assert(deflateEnd(&zs) == Z_OK);
        assert(fwrite(gz, 1, got, f) == got);
        free(gz);
    } else {
        assert(fwrite(idxbuf, 1, idx_len, f) == idx_len);
    }
    assert(fclose(f) == 0);

    f = fopen(ifo, "wb");
    assert(f);
    fprintf(f, "StarDict's dict ifo file\nversion=2.4.2\nwordcount=%zu\nidxfilesize=%zu\nbookname=Pack Fixture\n", count, idx_len);
    if (idxbits == 64) fprintf(f, "idxoffsetbits=64\n");
    if (same_seq) fprintf(f, "sametypesequence=%s\n", same_seq);
    assert(fclose(f) == 0);
    free(idxbuf);
    free(offsets);
    free(blob);
}

static char *repeat(const char *unit, size_t times, size_t *out_len) {
    const size_t unit_len = strlen(unit);
    char *buf = malloc(unit_len * times + 1);
    assert(buf);
    for (size_t i = 0; i < times; ++i) memcpy(buf + i * unit_len, unit, unit_len);
    buf[unit_len * times] = 0;
    *out_len = unit_len * times;
    return buf;
}

static book_dictionary_status_t ask(const char *dir, const char *stem, const char *query,
                                    book_dictionary_result_t *r) {
    char ifo[WORK_CAP];
    join(ifo, sizeof(ifo), dir, stem); strncat(ifo, ".ifo", sizeof(ifo) - strlen(ifo) - 1);
    return book_dictionary_lookup(ifo, query, r, NULL, NULL);
}

static void case_basic(const char *dir) {
    const entry_t entries[] = {
        {"apple", "a round fruit", 14},
        {"Banana", "a long curved fruit", 19},
        {"cherry", "a small red fruit", 17},
    };
    write_trio(dir, "basic", "basic.dict", "2.4.2", "m", entries, 3);
    book_dictionary_result_t r;
    assert(ask(dir, "basic", "apple", &r) == BOOK_DICTIONARY_OK);
    assert(!strcmp(r.definition, "a round fruit"));
    assert(!strcmp(r.source, "Host Fixture"));
    /* 精确命中优先；未命中才走归一，所以大小写与撇号变体都能查到。 */
    assert(ask(dir, "basic", "Apple", &r) == BOOK_DICTIONARY_OK);
    assert(!strcmp(r.definition, "a round fruit"));
    assert(ask(dir, "basic", "BANANA", &r) == BOOK_DICTIONARY_OK);
    assert(!strcmp(r.definition, "a long curved fruit"));
    assert(ask(dir, "basic", "banana", &r) == BOOK_DICTIONARY_OK);
    assert(ask(dir, "basic", "durian", &r) == BOOK_DICTIONARY_NOT_FOUND);
    /* 空查询与超长查询都不能读文件。 */
    assert(ask(dir, "basic", "", &r) == BOOK_DICTIONARY_CORRUPT);
}

static void case_unsorted(const char *dir) {
    /* .idx 逆序写入：建索引时必须重排，否则二分会漏词。 */
    const entry_t entries[] = {
        {"zebra", "striped horse", 13},
        {"mango", "sweet stone fruit", 16},
        {"apple", "a round fruit", 14},
    };
    write_trio(dir, "unsorted", "unsorted.dict", "2.4.2", "m", entries, 3);
    book_dictionary_result_t r;
    assert(ask(dir, "unsorted", "apple", &r) == BOOK_DICTIONARY_OK);
    assert(!strcmp(r.definition, "a round fruit"));
    assert(ask(dir, "unsorted", "mango", &r) == BOOK_DICTIONARY_OK);
    assert(ask(dir, "unsorted", "zebra", &r) == BOOK_DICTIONARY_OK);
    assert(ask(dir, "unsorted", "Zebra", &r) == BOOK_DICTIONARY_OK);
}

static void case_truncate(const char *dir) {
    size_t ascii_len = 0, wide_len = 0, huge_len = 0;
    char *ascii = repeat("a", 9000, &ascii_len);
    char *huge = repeat("b", 70000, &huge_len);
    /* 前置一个 ASCII 字节，让 5628 的截断点落在汉字中间，强制回退到字符边界。 */
    size_t unit_len = 0;
    char *units = repeat("\xe4\xb8\xad", 3000, &unit_len); /* 中，三字节 */
    char *wide = malloc(unit_len + 2);
    assert(wide);
    wide[0] = 'x';
    memcpy(wide + 1, units, unit_len);
    wide[unit_len + 1] = 0;
    wide_len = unit_len + 1;
    free(units);
    const entry_t entries[] = {
        {"longascii", ascii, ascii_len},
        {"longwide", wide, wide_len},
        {"toobig", huge, huge_len},
        {"short", "ok", 2},
    };
    write_trio(dir, "trunc", "trunc.dict", "2.4.2", "m", entries, 4);
    book_dictionary_result_t r;

    /* 超过卡片缓冲的释义要截断并补省略号，而不是把整条判为损坏。 */
    assert(ask(dir, "trunc", "longascii", &r) == BOOK_DICTIONARY_OK);
    assert(strlen(r.definition) == sizeof(r.definition) - 1);
    assert(!strcmp(r.definition + strlen(r.definition) - 3, "\xe2\x80\xa6"));

    /* 截断点必须落在 UTF-8 边界上，不能留下半个汉字。 */
    assert(ask(dir, "trunc", "longwide", &r) == BOOK_DICTIONARY_OK);
    const size_t wide_used = strlen(r.definition);
    assert(wide_used > sizeof(r.definition) - 4 && wide_used < sizeof(r.definition));
    assert(!strcmp(r.definition + wide_used - 3, "\xe2\x80\xa6"));
    for (size_t i = 0; i + 1 < wide_used; ++i)
        if ((unsigned char)r.definition[i] == 0xe4) assert((unsigned char)r.definition[i + 1] == 0xb8);

    /* 超过单条读取上限才真的判损坏。 */
    assert(ask(dir, "trunc", "toobig", &r) == BOOK_DICTIONARY_CORRUPT);
    assert(ask(dir, "trunc", "short", &r) == BOOK_DICTIONARY_OK);
    assert(!strcmp(r.definition, "ok"));
    free(ascii); free(wide); free(huge);
}

static void case_sibling(const char *root) {
    /* .dict 与 .ifo 不同名：同目录后缀扫描必须能找到。放在独立子目录里，
       否则其他用例的 .dict 会让归属变得有歧义。 */
    char dir[WORK_CAP];
    join(dir, sizeof(dir), root, "sibling");
    assert(!make_dir(dir));
    const entry_t entries[] = {{"delta", "a river mouth", 13}};
    write_trio(dir, "sibling", "renamed-data.dict", "2.4.2", "m", entries, 1);
    char ifo[WORK_CAP], idx[WORK_CAP], dict[WORK_CAP];
    join(ifo, sizeof(ifo), dir, "sibling.ifo");
    assert(book_stardict_data_paths(ifo, idx, sizeof(idx), dict, sizeof(dict)));
    assert(strstr(dict, "renamed-data.dict"));
    book_dictionary_result_t r;
    assert(ask(dir, "sibling", "delta", &r) == BOOK_DICTIONARY_OK);
    assert(!strcmp(r.definition, "a river mouth"));
}

static void case_ambiguous(const char *root) {
    /* 一个目录里有两个都与 .ifo 异名的 .dict：无法判定归属，必须拒绝而不是猜一个。 */
    char dir[WORK_CAP];
    join(dir, sizeof(dir), root, "ambiguous");
    assert(!make_dir(dir));
    const entry_t first[] = {{"one", "first book", 10}};
    const entry_t second[] = {{"two", "second book", 11}};
    write_trio(dir, "amb", "alpha-data.dict", "2.4.2", "m", first, 1);
    write_trio(dir, "amb", "beta-data.dict", "2.4.2", "m", second, 1);
    char ifo[WORK_CAP], idx[WORK_CAP], dict[WORK_CAP];
    join(ifo, sizeof(ifo), dir, "amb.ifo");
    assert(!book_stardict_data_paths(ifo, idx, sizeof(idx), dict, sizeof(dict)));
}

static void case_dictzip(const char *dir) {
    const entry_t entries[] = {{"echo", "a reflected sound", 17}};
    write_trio(dir, "dz", "dz.dict", "2.4.2", "m", entries, 1);
    char dict[WORK_CAP];
    join(dict, sizeof(dict), dir, "dz.dict");
    FILE *f = fopen(dict, "wb");
    assert(f);
    const unsigned char gzip[4] = {0x1f, 0x8b, 0x08, 0x00};
    assert(fwrite(gzip, 1, sizeof(gzip), f) == sizeof(gzip));
    assert(fclose(f) == 0);
    book_dictionary_result_t r;
    assert(ask(dir, "dz", "echo", &r) == BOOK_DICTIONARY_UNSUPPORTED);
}

static void case_dictzip_real(const char *root) {
    /* 真实 dictzip：小块长度强制多块，第二个词条跨块读取。 */
    char dir[WORK_CAP];
    join(dir, sizeof(dir), root, "dzreal");
    assert(!make_dir(dir));
    const char a[] = "0123456789abcdef";
    const char b[] = "ABCDEFGHIJKLMNOPQRSTUVWX";
    const entry_t entries[] = {{"alpha", a, 16}, {"beta", b, 24}};
    write_pack(dir, "dzr", "m", 32, 16, 0, entries, 2);
    book_dictionary_result_t r;
    assert(ask(dir, "dzr", "alpha", &r) == BOOK_DICTIONARY_OK);
    assert(!strcmp(r.definition, a));
    assert(ask(dir, "dzr", "beta", &r) == BOOK_DICTIONARY_OK);
    assert(!strcmp(r.definition, b));
    assert(ask(dir, "dzr", "gamma", &r) == BOOK_DICTIONARY_NOT_FOUND);
}

static void case_idx_variants(const char *root) {
    const char a[] = "first meaning";
    const char b[] = "second meaning";
    const entry_t entries[] = {{"large", a, sizeof(a) - 1}, {"zebra", b, sizeof(b) - 1}};
    char dir[WORK_CAP];
    join(dir, sizeof(dir), root, "variants");
    assert(!make_dir(dir));
    /* 64 位索引偏移：偏移字段 8 字节大端。 */
    write_pack(dir, "idx64", "m", 64, 0, 0, entries, 2);
    book_dictionary_result_t r;
    assert(ask(dir, "idx64", "zebra", &r) == BOOK_DICTIONARY_OK);
    assert(!strcmp(r.definition, b));
    assert(ask(dir, "idx64", "large", &r) == BOOK_DICTIONARY_OK);
    assert(!strcmp(r.definition, a));
    /* gzip 压缩的 .idx.gz 索引。 */
    write_pack(dir, "idxgz", "m", 32, 0, 1, entries, 2);
    assert(ask(dir, "idxgz", "zebra", &r) == BOOK_DICTIONARY_OK);
    assert(!strcmp(r.definition, b));
}

static void case_types(const char *root) {
    char dir[WORK_CAP];
    join(dir, sizeof(dir), root, "types");
    assert(!make_dir(dir));
    /* 无 sametypesequence：逐字段解析，跳过大写二进制类型 W，取 'm' 文本。 */
    const unsigned char mixed[] = {'t', 'f', 'o', 'n', 0,
                                   'W', 0, 0, 0, 3, 'x', 'y', 'z',
                                   'm', 'm', 'e', 'a', 'n', 'i', 'n', 'g', 0};
    const unsigned char fallback[] = {'x', 'h', 'i', 0};
    const entry_t no_seq[] = {
        {"mixed", (const char *)mixed, sizeof(mixed)},
        {"xon", (const char *)fallback, sizeof(fallback)},
    };
    write_pack(dir, "nos", NULL, 32, 0, 0, no_seq, 2);
    /* sametypesequence=Wm：先跳过带 4 字节长度的二进制块，再取文本。 */
    const unsigned char with_seq[] = {0, 0, 0, 2, 'z', 'z', 'd', 'e', 'f', 0};
    /* 末字段省略长度前缀（mW 的 W）与结尾 NUL（tm 的 m）。 */
    /* Last field omits its size prefix (W in mW) and trailing NUL (m in tm). */
    const unsigned char tail_bin[] = {'m', 'e', 'a', 'n', 'i', 'n', 'g', 0, 0x89, 'P', 'N', 'G', 0xff};
    const unsigned char tail_text[] = {'f', 'o', 'n', 0, 's', 'e', 'n', 's', 'e'};
    const entry_t seq[] = {
        {"bin", (const char *)with_seq, sizeof(with_seq)},
        {"mb", (const char *)tail_bin, sizeof(tail_bin)},
        {"tm", (const char *)tail_text, sizeof(tail_text)},
    };
    write_pack(dir, "bins", "Wm", 32, 0, 0, seq, 3);
    write_pack(dir, "bin_tail", "mW", 32, 0, 0, &(entry_t){"mb", (const char *)tail_bin, sizeof(tail_bin)}, 1);
    write_pack(dir, "text_tail", "tm", 32, 0, 0, &(entry_t){"tm", (const char *)tail_text, sizeof(tail_text)}, 1);
    book_dictionary_result_t r;
    assert(ask(dir, "nos", "mixed", &r) == BOOK_DICTIONARY_OK);
    assert(!strcmp(r.definition, "meaning"));
    assert(ask(dir, "nos", "xon", &r) == BOOK_DICTIONARY_OK);
    assert(!strcmp(r.definition, "hi"));
    assert(ask(dir, "bins", "bin", &r) == BOOK_DICTIONARY_OK);
    assert(!strcmp(r.definition, "def"));
    assert(ask(dir, "bin_tail", "mb", &r) == BOOK_DICTIONARY_OK);
    assert(!strcmp(r.definition, "meaning"));
    assert(ask(dir, "text_tail", "tm", &r) == BOOK_DICTIONARY_OK);
    assert(!strcmp(r.definition, "sense"));
}

static void case_bom(const char *root) {
    char dir[WORK_CAP], ifo[WORK_CAP];
    join(dir, sizeof(dir), root, "bom");
    assert(!make_dir(dir));
    const entry_t entries[] = {{"fox", "a small wild dog", 16}};
    write_pack(dir, "bomd", "m", 32, 0, 0, entries, 1);
    join(ifo, sizeof(ifo), dir, "bomd.ifo");
    FILE *f = fopen(ifo, "rb");
    assert(f);
    assert(fseek(f, 0, SEEK_END) == 0);
    const long len = ftell(f);
    assert(len > 0);
    char *old = malloc((size_t)len + 1);
    assert(old);
    assert(fseek(f, 0, SEEK_SET) == 0);
    assert(fread(old, 1, (size_t)len, f) == (size_t)len);
    fclose(f);
    f = fopen(ifo, "wb");
    assert(f);
    const unsigned char bom[3] = {0xef, 0xbb, 0xbf};
    assert(fwrite(bom, 1, 3, f) == 3);
    for (long i = 0; i < len; ++i) {
        if (old[i] == '\n') assert(fputc('\r', f) != EOF);
        assert(fputc((unsigned char)old[i], f) != EOF);
    }
    assert(fclose(f) == 0);
    free(old);
    book_dictionary_result_t r;
    assert(ask(dir, "bomd", "fox", &r) == BOOK_DICTIONARY_OK);
    assert(!strcmp(r.definition, "a small wild dog"));
}

static void case_bad_headword(const char *dir) {
    /* 单个非法词头只跳过自己，其余词条仍然可查。 */
    const entry_t entries[] = {
        {"\xff\xfe", "broken headword", 15},
        {"valid", "still readable", 14},
    };
    write_trio(dir, "badhead", "badhead.dict", "2.4.2", "m", entries, 2);
    book_dictionary_result_t r;
    assert(ask(dir, "badhead", "valid", &r) == BOOK_DICTIONARY_OK);
    assert(!strcmp(r.definition, "still readable"));
}

static void case_version(const char *dir) {
    const entry_t entries[] = {{"fox", "a small wild dog", 16}};
    write_trio(dir, "oldver", "oldver.dict", "1.0.0", "m", entries, 1);
    book_dictionary_result_t r;
    assert(ask(dir, "oldver", "fox", &r) == BOOK_DICTIONARY_UNSUPPORTED);
    write_trio(dir, "newver", "newver.dict", "3.0.0", "m", entries, 1);
    assert(ask(dir, "newver", "fox", &r) == BOOK_DICTIONARY_OK);
    write_trio(dir, "barever", "barever.dict", "3.0", "m", entries, 1);
    assert(ask(dir, "barever", "fox", &r) == BOOK_DICTIONARY_OK);
}

static void case_gbk(const char *root) {
    /* 旧版 StarDict 常省略 encoding 且用 GBK 存释义（如牛津英汉双解）：应转为 UTF-8。 */
    char dir[WORK_CAP], ifo[WORK_CAP];
    join(dir, sizeof(dir), root, "gbk");
    assert(!make_dir(dir));
    const entry_t legacy[] = {{"book", "\xca\xe9", 2}}; /* GBK「书」 */
    write_trio(dir, "legacy", "legacy.dict", "2.4.2", "m", legacy, 1);
    book_dictionary_result_t r;
    assert(ask(dir, "legacy", "book", &r) == BOOK_DICTIONARY_OK);
    assert(!strcmp(r.definition, "\xe4\xb9\xa6"));
    const entry_t declared[] = {{"read", "\xb6\xc1", 2}}; /* GBK「读」 */
    write_trio(dir, "declared", "declared.dict", "3.0", "m", declared, 1);
    join(ifo, sizeof(ifo), dir, "declared.ifo");
    FILE *f = fopen(ifo, "ab");
    assert(f);
    assert(fputs("encoding=GBK\n", f) >= 0);
    assert(fclose(f) == 0);
    assert(ask(dir, "declared", "read", &r) == BOOK_DICTIONARY_OK);
    assert(!strcmp(r.definition, "\xe8\xaf\xbb"));
    /* 明确声明 UTF-8 的词库出现非法字节仍判损坏，不静默按 GBK 猜测。 */
    const entry_t utf8_bad[] = {{"bad", "\xff\xfe", 2}};
    write_trio(dir, "utf8bad", "utf8bad.dict", "3.0.0", "m", utf8_bad, 1);
    join(ifo, sizeof(ifo), dir, "utf8bad.ifo");
    f = fopen(ifo, "ab");
    assert(f);
    assert(fputs("encoding=UTF-8\n", f) >= 0);
    assert(fclose(f) == 0);
    assert(ask(dir, "utf8bad", "bad", &r) == BOOK_DICTIONARY_CORRUPT);
}

static void case_path(const char *root) {
    /* 路径回退只看目录里有哪些 .ifo，所以必须放在独立子目录里，避免被其他用例的词库干扰。 */
    char dir[WORK_CAP];
    join(dir, sizeof(dir), root, "paths");
    assert(!make_dir(dir));
    char path[WORK_CAP], expected[WORK_CAP];
    const entry_t entries[] = {{"golf", "a ball game", 11}};
    write_trio(dir, "fallback", "fallback.dict", "2.4.2", "m", entries, 1);
    join(expected, sizeof(expected), dir, "fallback.ifo");

    /* 没有手工英文包时，英汉/英英都回退到同目录的 .ifo。 */
    assert(book_dictionary_path(dir, BOOK_DICTIONARY_EN_ZH, path, sizeof(path)) && !strcmp(path, expected));
    assert(book_dictionary_path(dir, BOOK_DICTIONARY_EN_EN, path, sizeof(path)) && !strcmp(path, expected));
    assert(book_dictionary_path(dir, BOOK_DICTIONARY_CHINESE, path, sizeof(path)) && !strcmp(path, expected));

    /* 手工英文包存在时优先用它。 */
    char manual[WORK_CAP];
    join(manual, sizeof(manual), dir, "english-zh.mgdict");
    FILE *f = fopen(manual, "wb");
    assert(f); assert(fputs("placeholder", f) >= 0); assert(fclose(f) == 0);
    assert(book_dictionary_path(dir, BOOK_DICTIONARY_EN_ZH, path, sizeof(path)) && !strcmp(path, manual));
    /* 英英仍无手工包，继续回退到 .ifo。 */
    assert(book_dictionary_path(dir, BOOK_DICTIONARY_EN_EN, path, sizeof(path)) && !strcmp(path, expected));
    /* 手工包之后的候选是目录内 .ifo；没有更多词库时返回 false。 */
    assert(book_dictionary_candidate_path(dir, BOOK_DICTIONARY_EN_ZH, 0, path, sizeof(path)) && !strcmp(path, manual));
    assert(book_dictionary_candidate_path(dir, BOOK_DICTIONARY_EN_ZH, 1, path, sizeof(path)) && !strcmp(path, expected));
    assert(!book_dictionary_candidate_path(dir, BOOK_DICTIONARY_EN_ZH, 2, path, sizeof(path)));
    assert(!book_dictionary_candidate_path(dir, BOOK_DICTIONARY_EN_EN, 1, path, sizeof(path)));

    /* 缓冲不足必须失败，不能截断出半个路径。 */
    assert(!book_dictionary_path(dir, BOOK_DICTIONARY_EN_ZH, path, 4));
    assert(!book_dictionary_path(dir, BOOK_DICTIONARY_CHINESE, path, 4));
    assert(!book_dictionary_path(NULL, BOOK_DICTIONARY_CHINESE, path, sizeof(path)));
}

static void case_chain(const char *root) {
    /* 同一语种存在多个 StarDict 时按字典序形成候选列表，未命中的词库由下一个词库继续查询。 */
    char dir[WORK_CAP];
    join(dir, sizeof(dir), root, "chain");
    assert(!make_dir(dir));
    const entry_t first[] = {{"alpha", "from first", sizeof("from first") - 1}};
    const entry_t second[] = {{"beta", "from second", sizeof("from second") - 1}};
    write_trio_named(dir, "a-first", "a-first.dict", "2.4.2", "m", "First Fixture", first, 1);
    write_trio_named(dir, "b-second", "b-second.dict", "2.4.2", "m", "Second Fixture", second, 1);
    char path[WORK_CAP], first_ifo[WORK_CAP], second_ifo[WORK_CAP];
    join(first_ifo, sizeof(first_ifo), dir, "a-first.ifo");
    join(second_ifo, sizeof(second_ifo), dir, "b-second.ifo");
    for (int k = 0; k < 3; ++k) {
        const book_dictionary_kind_t kind = (book_dictionary_kind_t)k;
        assert(book_dictionary_candidate_path(dir, kind, 0, path, sizeof(path)) && !strcmp(path, first_ifo));
        assert(book_dictionary_candidate_path(dir, kind, 1, path, sizeof(path)) && !strcmp(path, second_ifo));
        assert(!book_dictionary_candidate_path(dir, kind, 2, path, sizeof(path)));
    }
    assert(!book_dictionary_candidate_path(dir, BOOK_DICTIONARY_CHINESE, 0, path, 4));
    book_dictionary_result_t r;
    assert(book_dictionary_lookup(first_ifo, "beta", &r, NULL, NULL) == BOOK_DICTIONARY_NOT_FOUND);
    assert(book_dictionary_lookup(second_ifo, "beta", &r, NULL, NULL) == BOOK_DICTIONARY_OK);
    assert(!strcmp(r.definition, "from second") && !strcmp(r.source, "Second Fixture"));
    assert(book_dictionary_lookup(first_ifo, "alpha", &r, NULL, NULL) == BOOK_DICTIONARY_OK);
    assert(!strcmp(r.source, "First Fixture"));
}

int main(int argc, char **argv) {
    assert(argc == 2);
    const char *dir = argv[1];
    case_basic(dir);
    case_unsorted(dir);
    case_truncate(dir);
    case_sibling(dir);
    case_ambiguous(dir);
    case_dictzip(dir);
    case_dictzip_real(dir);
    case_idx_variants(dir);
    case_types(dir);
    case_bom(dir);
    case_bad_headword(dir);
    case_version(dir);
    case_gbk(dir);
    case_path(dir);
    case_chain(dir);
    puts("PASS: StarDict exact/folded lookup, index re-sort, UTF-8 truncation, renamed .dict, dictzip, "
         "64-bit offsets, gzip index, type sequences, BOM, bad headwords, version gate, path fallback "
         "and ordered multi-dictionary candidates");
    return 0;
}
