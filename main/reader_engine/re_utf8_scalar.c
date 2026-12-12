/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：严格解码独立 UTF-8 单元，不决定格式级替换规则。
 * English: Strict UTF-8 unit decoding without format-specific replacement policy.
 */
#include "re_utf8_scalar.h"

size_t re_utf8_read_scalar(const char *text, size_t len, uint32_t *cp) {
    if (!len) return 0;
    const uint8_t *s=(const uint8_t *)text;
    const uint32_t lead=s[0];
    if (lead<0x80) { if (cp) *cp=lead; return 1; }
    if (lead<0xc2 || lead>0xf4) return 0;
    const size_t n=lead<0xe0?2:lead<0xf0?3:4;
    if (n>len) return 0;
    uint32_t value=lead&(0x7fu>>n);
    for (size_t i=1;i<n;++i) {
        if ((s[i]&0xc0u)!=0x80u) return 0;
        value=(value<<6)|(s[i]&63u);
    }
    if ((n==3 && (value<0x800u || (value>=0xd800u && value<=0xdfffu))) ||
        (n==4 && (value<0x10000u || value>0x10ffffu))) return 0;
    if (cp) *cp=value;
    return n;
}

size_t re_utf8_encode_scalar(uint32_t c, char out[4]) {
    if (c < 0x80u) { out[0] = (char)c; return 1; }
    if (c < 0x800u) { out[0] = (char)(0xc0u | (c >> 6)); out[1] = (char)(0x80u | (c & 63u)); return 2; }
    if (c < 0x10000u) {
        out[0] = (char)(0xe0u | (c >> 12)); out[1] = (char)(0x80u | ((c >> 6) & 63u));
        out[2] = (char)(0x80u | (c & 63u)); return 3;
    }
    out[0] = (char)(0xf0u | (c >> 18)); out[1] = (char)(0x80u | ((c >> 12) & 63u));
    out[2] = (char)(0x80u | ((c >> 6) & 63u)); out[3] = (char)(0x80u | (c & 63u)); return 4;
}
