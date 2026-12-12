/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：流式 UTF-8、UTF-16 和旧 CJK 编码的标量转码与有界探测。
 * English: Streaming scalar conversion and bounded detection for UTF-8, UTF-16 and legacy CJK encodings.
 */
#include "book_txt_codec.h"
#include "book_txt_legacy_tables.inc"
#include "gbk.h"
#include "book_text_table.h"
#include "../reader_engine/re_utf8_scalar.h"
#include <string.h>

size_t book_txt_utf8_one(const unsigned char *s, size_t n, uint32_t *cp) {
    const size_t used=re_utf8_read_scalar((const char *)s,n,cp);
    if (used) return used;
    *cp=0xfffdu;
    return n!=0;
}

bool book_txt_is_utf16(book_txt_encoding_t enc) {
    return enc == BOOK_TXT_UTF16LE || enc == BOOK_TXT_UTF16BE;
}
static uint16_t utf16_word(const unsigned char *s, bool big_endian) {
    return big_endian ? ((uint16_t)s[0] << 8) | s[1] : ((uint16_t)s[1] << 8) | s[0];
}
static size_t utf16_one(const unsigned char *s, size_t n, bool big_endian, uint32_t *cp) {
    *cp = 0xfffd;
    if (n < 2) return n;
    uint16_t a = utf16_word(s, big_endian);
    if (a < 0xd800 || a >= 0xe000) { *cp = a; return 2; }
    if (a < 0xdc00 && n >= 4) {
        uint16_t b = utf16_word(s + 2, big_endian);
        if (b >= 0xdc00 && b < 0xe000) {
            *cp = 0x10000u + ((uint32_t)(a - 0xd800) << 10) + (b - 0xdc00); return 4;
        }
    }
    return 2;
}

size_t book_txt_utf8_encode(uint32_t cp, char out[4]) {
    return re_utf8_encode_scalar(cp?cp:0xfffdu,out);
}

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
static bool lead(unsigned c) { return c >= 0x81 && c <= 0xfe; }
static bool digit(unsigned c) { return c >= '0' && c <= '9'; }
static bool gbk_trail(unsigned c) { return c >= 0x40 && c <= 0xfe && c != 0x7f; }

static uint32_t gb18030_pair(unsigned a, unsigned b) {
    unsigned pointer = (a - 0x81) * 190 + b - (b < 0x7f ? 0x40 : 0x41);
    size_t lo = 0, hi = COUNT(s_txt_gb18030_overlay);
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (s_txt_gb18030_overlay[mid].last < pointer) lo = mid + 1;
        else hi = mid;
    }
    if (lo < COUNT(s_txt_gb18030_overlay) && s_txt_gb18030_overlay[lo].first <= pointer)
        return (uint32_t)s_txt_gb18030_overlay[lo].cp + pointer - s_txt_gb18030_overlay[lo].first;
    return gbk_codepoint((unsigned char)a, (unsigned char)b);
}
static uint32_t gb18030_four(const unsigned char *s) {
    uint32_t pointer = (((s[0] - 0x81u) * 10u + s[1] - '0') * 126u + s[2] - 0x81u) * 10u + s[3] - '0';
    if (pointer == 7457) return 0xe7c7;
    if (pointer >= 189000) return pointer <= 1237575 ? 0x10000u + pointer - 189000 : 0xfffd;
    if (pointer > 39419) return 0xfffd;
    size_t lo = 0, hi = COUNT(s_txt_gb18030_ranges);
    while (lo + 1 < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (s_txt_gb18030_ranges[mid].pointer <= pointer) lo = mid;
        else hi = mid;
    }
    return (uint32_t)s_txt_gb18030_ranges[lo].cp + pointer - s_txt_gb18030_ranges[lo].pointer;
}
static uint32_t big5_pair(unsigned a, unsigned b, uint32_t *extra) {
    if (!((b >= 0x40 && b <= 0x7e) || (b >= 0xa1 && b <= 0xfe))) return 0xfffd;
    unsigned pointer = (a - 0x81) * 157 + b - (b < 0x7f ? 0x40 : 0x62);
    switch (pointer) {
    case 1133: case 1135: case 1164: case 1166:
        *extra = pointer == 1133 || pointer == 1164 ? 0x0304 : 0x030c;
        return pointer < 1164 ? 0x00ca : 0x00ea;
    }
    if (pointer < TXT_BIG5_FIRST || pointer - TXT_BIG5_FIRST >= TXT_BIG5_COUNT) return 0xfffd;
    uint16_t cp = book_text_table_read(s_txt_big5_offset,s_txt_big5_mode,s_txt_big5_payload,pointer-TXT_BIG5_FIRST);
    if (cp >= 0xd800 && cp < 0xe000) return 0x20000u + s_txt_big5_extension[cp - 0xd800];
    return cp ? cp : 0xfffd;
}
size_t book_txt_decode(book_txt_encoding_t enc, const unsigned char *s, size_t n, book_txt_unit_t *unit) {
    *unit = (book_txt_unit_t){.cp = 0xfffd};
    if (!n) return 0;
    if (enc == BOOK_TXT_UTF8) return book_txt_utf8_one(s, n, &unit->cp);
    if (book_txt_is_utf16(enc)) return utf16_one(s, n, enc == BOOK_TXT_UTF16BE, &unit->cp);
    if (s[0] < 128) { unit->cp = s[0]; return 1; }
    if (enc == BOOK_TXT_GB18030 && s[0] == 0x80) { unit->cp = 0x20ac; return 1; }
    if (!lead(s[0]) || n < 2) return 1;
    if (enc == BOOK_TXT_BIG5) {
        unit->cp = big5_pair(s[0], s[1], &unit->extra);
        return unit->cp != 0xfffd || s[1] >= 0x80 ? 2 : 1;
    }
    if (enc == BOOK_TXT_GB18030 && digit(s[1]) && n >= 4 && lead(s[2]) && digit(s[3])) {
        unit->cp = gb18030_four(s);
        return 4;
    }
    if (!gbk_trail(s[1])) return 1;
    unit->cp = enc == BOOK_TXT_GB18030 ? gb18030_pair(s[0], s[1]) : gbk_codepoint(s[0], s[1]);
    return 2;
}

static int native_score(uint32_t cp) {
    // 两套编码有许多重叠字节组合；高频字与原生标点仅作弱证据，不改变合法字节的解码。
    // Overlapping byte patterns are common; frequent words and punctuation are only weak detection evidence.
    switch (cp) {
    case 0x3001: case 0x3002: case 0xff0c: case 0xff01: case 0xff1f: case 0xff1a:
    case 0x300c: case 0x300d: case 0x300e: case 0x300f: case 0x300a: case 0x300b:
        return 4;
    // 的 一 是 在 不 有 人 了 中 文 第 章 卷 目 錄 录 書 书 這 这 個 个 來 来 開 开 門 门 時 时 國 国 說 说 我 他 你。
    // Common glyphs shared across Chinese prose, including traditional and simplified forms.
    case 0x7684: case 0x4e00: case 0x662f: case 0x5728: case 0x4e0d: case 0x6709:
    case 0x4eba: case 0x4e86: case 0x4e2d: case 0x6587: case 0x7b2c: case 0x7ae0:
    case 0x5377: case 0x76ee: case 0x9304: case 0x5f55: case 0x66f8: case 0x4e66:
    case 0x9019: case 0x8fd9: case 0x500b: case 0x4e2a: case 0x4f86: case 0x6765:
    case 0x958b: case 0x5f00: case 0x9580: case 0x95e8: case 0x6642: case 0x65f6:
    case 0x570b: case 0x56fd: case 0x8aaa: case 0x8bf4: case 0x6211: case 0x4ed6:
    case 0x4f60:
        return 2;
    }
    if (cp == 0xfffd) return -7;
    if (cp >= 0xe000 && cp <= 0xf8ff) return -4;
    return 0;
}
static book_txt_encoding_t detect_cjk(const unsigned char *s, size_t n, size_t limit) {
    int score[2] = {0};
    unsigned four = 0, useful_overlay = 0;
    for (unsigned trial = 0; trial < 2; ++trial) {
        book_txt_encoding_t enc = trial ? BOOK_TXT_BIG5 : BOOK_TXT_GB18030;
        for (size_t i = 0; i < limit;) {
            book_txt_unit_t unit;
            size_t k = book_txt_decode(enc, s + i, n - i, &unit);
            score[trial] += native_score(unit.cp);
            if (!trial && k == 4 && unit.cp != 0xfffd) ++four;
            if (!trial && s[i] == 0x80 && k == 1) ++useful_overlay;
            if (!trial && k == 2 && unit.cp != 0xfffd) {
                uint32_t legacy = gbk_codepoint(s[i], s[i + 1]);
                if (legacy != unit.cp && (legacy == 0xfffd || unit.cp < 0xe000 || unit.cp > 0xf8ff)) ++useful_overlay;
            }
            i += k;
        }
    }
    if (score[1] >= score[0] + (four ? 14 : 5)) return BOOK_TXT_BIG5;
    // 无明确证据时优先保留旧 GBK 的映射和既有阅读偏移。
    // With no clear evidence, retain the GBK mapping and existing reading offsets.
    return four || useful_overlay ? BOOK_TXT_GB18030 : BOOK_TXT_GBK;
}

book_txt_encoding_t book_txt_detect_encoding(const unsigned char *s, size_t n, size_t sample, uint32_t *bom) {
    *bom = 0;
    if (n >= 3 && !memcmp(s, "\xef\xbb\xbf", 3)) { *bom = 3; return BOOK_TXT_UTF8; }
    if (n >= 2 && s[0] == 0xff && s[1] == 0xfe) { *bom = 2; return BOOK_TXT_UTF16LE; }
    if (n >= 2 && s[0] == 0xfe && s[1] == 0xff) { *bom = 2; return BOOK_TXT_UTF16BE; }
    size_t limit = n < sample ? n : sample;
    if (memchr(s, 0, limit)) {
        // 无 BOM 只在存在明显单侧 ASCII（含换行）证据时推断 UTF-16。
        // Without a BOM, infer UTF-16 only from strong one-sided ASCII evidence, including line endings.
        unsigned ascii[2] = {0}, lines[2] = {0};
        for (size_t i = 0; i + 1 < limit; i += 2) for (unsigned side = 0; side < 2; ++side) {
            unsigned a = s[i + side];
            if (!s[i + 1 - side] && (a == '\r' || a == '\n' || a == '\t' || (a >= 32 && a < 127))) {
                ++ascii[side]; if (a == '\r' || a == '\n') ++lines[side];
            }
        }
        for (unsigned i = 0; i < 2; ++i) {
            if ((ascii[i] >= 4 || lines[i] >= 2) && ascii[i] > 4 * ascii[1 - i] &&
                (lines[i] >= 2 || ascii[i] >= (limit + 7) / 8)) return i ? BOOK_TXT_UTF16BE : BOOK_TXT_UTF16LE;
        }
    }
    for (size_t i = 0; i < limit;) {
        uint32_t cp; size_t k = book_txt_utf8_one(s + i, n - i, &cp);
        if (k == 1 && s[i] >= 0x80) return detect_cjk(s, n, limit);
        i += k;
    }
    return BOOK_TXT_UTF8;
}
