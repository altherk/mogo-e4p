/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：查询前缀压缩的 HTML 标准实体表，兼容有界的旧式无分号引用。
 * English: Prefix-compressed normative HTML entities, including bounded legacy semicolon omissions.
 */
#include "re_html_entity.h"
#include "re_html_entities.inc"
#include <string.h>

uint32_t re_html_numeric_value(uint32_t c) {
    static const uint16_t map[] = {0x20ac,0x81,0x201a,0x0192,0x201e,0x2026,0x2020,0x2021,
        0x02c6,0x2030,0x0160,0x2039,0x0152,0x8d,0x017d,0x8f,
        0x90,0x2018,0x2019,0x201c,0x201d,0x2022,0x2013,0x2014,
        0x02dc,0x2122,0x0161,0x203a,0x0153,0x9d,0x017e,0x0178};
    if (c >= 0x80u && c < 0xa0u) return map[c - 0x80u];
    if (!c || c > 0x10ffffu || (c >= 0xd800u && c <= 0xdfffu)) return 0xfffdu;
    return c;
}
uint32_t re_html_cp1252(uint8_t c) {
    uint32_t cp = re_html_numeric_value(c);
    return (cp >= 0x80u && cp < 0xa0u) ? 0xfffdu : cp;
}
static bool alnum(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); }
static int digit(char c, unsigned radix) {
    if (c >= '0' && c <= '9') return c - '0';
    if (radix != 16) return -1;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
static const uint8_t *unpack_cp(const uint8_t *p, uint32_t *value) {
    unsigned shift = 0;
    *value = 0;
    while (*p & 0x80u) { *value |= (uint32_t)(*p++ & 0x7fu) << shift; shift += 7u; }
    *value |= (uint32_t)*p++ << shift;
    return p;
}
static int compare(const char *s, size_t n, const char *key, size_t m) {
    size_t common = n < m ? n : m;
    int c = memcmp(s, key, common);
    return c ? c : (n > m) - (n < m);
}
static inline char name_char(unsigned c) {
    return (char)(c<10?'0'+c:c<36?'A'+c-10:'a'+c-36);
}
// 块首的前缀总是零，按需取字母，不先解开整名。/ Block heads have no prefix; compare letters on demand.
static int compare_head(const char *s,size_t n,const uint8_t *p) {
    unsigned len=*p++&7u;
    if (!len) len=*p++;
    unsigned lane=0,bits=0;
    for (unsigned i=0;i<len && i<n;++i) {
        if (bits<6) { lane|=(unsigned)*p++<<bits; bits+=8; }
        int cmp=(unsigned char)s[i]-name_char(lane&63u);
        if (cmp) return cmp;
        lane>>=6; bits-=6;
    }
    return (n>len)-(n<len);
}
// 每条记录独立按字节对齐；相邻记录只借前一个名称的已解码前缀。
// Each record is byte-aligned; only its prefix borrows the previous decoded name.
static const uint8_t *unpack_name(const uint8_t *p,char key[32],unsigned *len,unsigned *flag) {
    *flag=*p++;
    unsigned prefix=(*flag>>3)&7u,suffix=*flag&7u;
    if (prefix==7u) prefix=*p++;
    if (!suffix) suffix=*p++;
    unsigned lane=0,bits=0;
    for (unsigned i=0;i<suffix;++i) {
        if (bits<6) { lane|=(unsigned)*p++<<bits; bits+=8; }
        key[prefix+i]=name_char(lane&63u);
        lane>>=6; bits-=6;
    }
    *len=prefix+suffix;
    return p;
}
static size_t named(const char *s, size_t n, bool semi, char out[8]) {
    unsigned lo = 0, hi = (unsigned)(sizeof(entity_blocks) / sizeof(*entity_blocks));
    char key[32];
    while (lo + 1u < hi) {
        unsigned mid = lo + (hi - lo) / 2u;
        if (compare_head(s,n,entity_data + entity_blocks[mid])>=0) lo=mid;
        else hi=mid;
    }
    const uint8_t *p = entity_data + entity_blocks[lo];
    for (unsigned i = lo * 16u; i < HTML_ENTITY_COUNT && i < (lo + 1u) * 16u; ++i) {
        unsigned len,flag;
        p=unpack_name(p,key,&len,&flag);
        int cmp=compare(s,n,key,len);
        if (cmp < 0) return 0;
        uint32_t a, b = 0;
        p = unpack_cp(p, &a);
        if (flag & 64u) p = unpack_cp(p, &b);
        if (!cmp) {
            if (!semi && !(flag & 128u)) return 0;
            size_t k = re_utf8_encode_scalar(a, out);
            return b ? k + re_utf8_encode_scalar(b, out + k) : k;
        }
    }
    return 0;
}

size_t re_html_entity(const char *s, size_t n, bool attr, char out[8], size_t *written) {
    *written = 0;
    if (!n) return 0;
    if (*s == '#') {
        unsigned rad = n > 1u && (s[1] == 'x' || s[1] == 'X') ? 16u : 10u;
        size_t i = rad == 16 ? 2 : 1, start = i;
        uint32_t cp = 0;
        while (i < n) {
            int d = digit(s[i], rad);
            if (d < 0) break;
            if (cp <= 0x10ffffu) cp = cp * rad + (unsigned)d;
            ++i;
        }
        if (i == start) return 0;
        *written = re_utf8_encode_scalar(re_html_numeric_value(cp), out);
        return i + (i < n && s[i] == ';');
    }
    size_t k = 0;
    while (k < n && k < 31u && alnum(s[k])) ++k;
    // 分号只可能紧跟最长词；旧式引用更短，无需对每个不可能的长前缀再查表。
    // A semicolon can only follow the full name; skip impossible long prefixes for legacy names.
    if (k && k < n && s[k]==';' && (*written=named(s,k,true,out))) return k+1;
    if (k>HTML_ENTITY_LEGACY_MAX) k=HTML_ENTITY_LEGACY_MAX;
    for (; k; --k) {
        if (attr && k < n && (alnum(s[k]) || s[k]=='=')) continue;
        if ((*written=named(s,k,false,out))) return k;
    }
    return 0;
}
