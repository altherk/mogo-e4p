/* SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：书源编码和章节解析，不依赖界面。
 * English: Source encoding and chapter parsing without UI dependencies.
 * 冻结：保留原文件偏移，无效编码替换，不写文件。
 * Frozen: Preserve original byte offsets, replace invalid encoding, never write files.
 */
#include "gbk.h"
#include "book_text_table.h"
#include "gbk_compact_table.inc"
static inline uint16_t read_word(const uint8_t *p) { return (uint16_t)(p[0] | (unsigned)p[1]<<8); }

uint16_t book_text_table_read(const uint16_t *offsets,const uint8_t *modes,const uint8_t *data,unsigned index) {
    const unsigned block=index>>5, inner=index&31u, mode=modes[block];
    const uint8_t *p=data+offsets[block];
    if (mode==16) return read_word(p+inner*2u);
    if (mode==17) {
        const uint32_t mask=p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
        const uint32_t prefix=mask&(UINT32_MAX>>(31u-inner));
        const unsigned group=(unsigned)__builtin_popcount(prefix)-1u;
        const uint16_t base=read_word(p+4u+group*2u);
        const unsigned first=31u-(unsigned)__builtin_clz(prefix);
        return base?(uint16_t)(base+inner-first):0;
    }
    const uint16_t base=read_word(p);
    if (!mode) return base;
    const unsigned bit=inner*mode;
    p+=2+(bit>>3);
    const uint32_t lane=p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16;
    return (uint16_t)(base+((lane>>(bit&7u))&((1u<<mode)-1u)));
}

uint32_t gbk_codepoint(unsigned char a, unsigned char b) {
    if (a < 0x81 || a > 0xfe || b < 0x40 || b > 0xfe || b == 0x7f) return 0xfffd;
    return book_text_table_read(s_gbk_offset,s_gbk_mode,s_gbk_payload,(a - 0x81) * 190 + b - 0x40 - (b > 0x7f));
}
size_t gbk_to_utf8(const char *src, size_t n, char *dst, size_t cap) {
    size_t out = 0;
    if (!dst || !cap) return 0;
    for (size_t i = 0; src && i < n;) {
        unsigned char a = (unsigned char)src[i++]; uint32_t cp = a;
        if (a >= 0x80) {
            cp = 0xfffd;
            if (a >= 0x81 && a <= 0xfe && i < n) {
                unsigned char b = (unsigned char)src[i];
                if (b >= 0x40 && b <= 0xfe && b != 0x7f) { cp = gbk_codepoint(a, b); ++i; }
            }
        }
        size_t bytes = cp < 0x80 ? 1 : cp < 0x800 ? 2 : 3;
        if (bytes >= cap - out) break;
        if (bytes == 1) dst[out++] = (char)cp;
        else if (bytes == 2) { dst[out++] = 0xc0 | (cp >> 6); dst[out++] = 0x80 | (cp & 63); }
        else { dst[out++] = 0xe0 | (cp >> 12); dst[out++] = 0x80 | ((cp >> 6) & 63); dst[out++] = 0x80 | (cp & 63); }
    }
    dst[out] = 0; return out;
}
