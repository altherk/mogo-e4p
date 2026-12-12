/* SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：按原始 TTF 偏移访问独立压缩块，不映射或常驻完整轮廓表。
 * English: Read independently compressed glyf blocks at original TTF offsets without mapping the whole outline table.
 */
#include "builtin_font_pack.h"
#include "miniz.h"
#include <string.h>
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#endif
#ifndef EXT_RAM_BSS_ATTR
#define EXT_RAM_BSS_ATTR
#endif

#define OUTLINE_BLOCK_MAX 8192u
#define PACK_HEADER 24u
extern const uint8_t packed_font_start[] asm("_binary_builtin_font_btf_start");
extern const uint8_t packed_font_end[] asm("_binary_builtin_font_btf_end");

typedef struct {
    const uint8_t *index, *prefix, *suffix, *boxes, *data; ///< 只读嵌入段 / Read-only embedded regions
    uint32_t size, glyf, glyf_bytes, blocks, glyphs, data_bytes; ///< 有界的原始及压缩数据尺寸 / Bounded original and encoded sizes
} pack_view_t;

typedef struct {
    uint32_t start, end; ///< 当前解码块的原始 glyf 范围 / Original glyf range for the current decoded block
    tinfl_decompressor inflate; ///< ROM 解码器工作区 / ROM inflate workspace
    uint8_t bytes[OUTLINE_BLOCK_MAX]; ///< 单个完整解码块 / One complete decoded block
} outline_cache_t;

static EXT_RAM_BSS_ATTR outline_cache_t s_ui, s_reader;
_Static_assert(sizeof(s_ui) + sizeof(s_reader) <= 40u * 1024u,"bounded built-in font scratch");

static uint32_t le32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static bool view(pack_view_t *p) {
    const uint8_t *src = packed_font_start;
    const size_t bytes = (uintptr_t)packed_font_end - (uintptr_t)src;
    if (bytes < PACK_HEADER || memcmp(src,"BTF1",4)) return false;
    const uint32_t size=le32(src+4), glyf=le32(src+8), glyf_bytes=le32(src+12);
    const uint32_t blocks=le32(src+16), glyphs=le32(src+20);
    if (glyf < 12 || glyf >= size || !glyf_bytes || glyf_bytes > size-glyf ||
        !blocks || blocks > 2048 || !glyphs || glyphs > UINT16_MAX) return false;
    const size_t index_bytes=(blocks+1)*8u, prefix_and_suffix=size-glyf_bytes, box_bytes=glyphs*8u;
    const size_t fixed = PACK_HEADER+index_bytes+box_bytes;
    if (fixed > bytes || prefix_and_suffix >= bytes-fixed || bytes-fixed-prefix_and_suffix > UINT32_MAX) return false;
    const uint8_t *index=src+PACK_HEADER, *prefix=index+index_bytes, *boxes=prefix+prefix_and_suffix;
    const uint32_t data_bytes=(uint32_t)(bytes-fixed-prefix_and_suffix);
    if (le32(index) || le32(index+4) || le32(index+blocks*8u)!=glyf_bytes || le32(index+blocks*8u+4)!=data_bytes) return false;
    *p=(pack_view_t){.index=index,.prefix=prefix,.suffix=prefix+glyf,.boxes=boxes,.data=boxes+box_bytes,
        .size=size,.glyf=glyf,.glyf_bytes=glyf_bytes,.blocks=blocks,.glyphs=glyphs,.data_bytes=data_bytes};
    return true;
}

const uint8_t *builtin_font_prefix(size_t *bytes) {
    pack_view_t p;
    const bool ok=view(&p);
    if (bytes) *bytes=ok?p.glyf:0;
    return ok?p.prefix:NULL;
}

uint32_t builtin_font_size(void) {
    pack_view_t p;
    return view(&p)?p.size:0;
}

const uint8_t *builtin_font_box(int glyph) {
    pack_view_t p;
    return glyph >= 0 && view(&p) && (uint32_t)glyph < p.glyphs?p.boxes+(uint32_t)glyph*8u:NULL;
}

static bool prepare(outline_cache_t *cache,const pack_view_t *p,uint32_t off) {
    if (off >= cache->start && off < cache->end) return true;
    uint32_t low=0, high=p->blocks;
    while (high-low > 1) {
        uint32_t mid=low+(high-low)/2;
        if (off<le32(p->index+mid*8u)) high=mid;
        else low=mid;
    }
    const uint8_t *entry=p->index+low*8u;
    uint32_t start=le32(entry), end=le32(entry+8), from=le32(entry+4), to=le32(entry+12);
    cache->end=0;
    if (off<start || off>=end || end>p->glyf_bytes || end-start>sizeof(cache->bytes) || from>=to || to>p->data_bytes) return false;
    tinfl_init(&cache->inflate);
    size_t input=to-from, output=end-start;
    tinfl_status status=tinfl_decompress(&cache->inflate,p->data+from,&input,cache->bytes,cache->bytes,&output,
        TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
    if (status!=TINFL_STATUS_DONE || input!=to-from || output!=end-start) return false;
    cache->start=start;
    cache->end=end;
    return true;
}

bool builtin_font_read(builtin_font_consumer_t consumer,uint32_t offset,void *dst,size_t bytes) {
    pack_view_t p;
    if (!view(&p) || offset>p.size || bytes>p.size-offset || (!dst && bytes)) return false;
    if (consumer!=BUILTIN_FONT_UI && consumer!=BUILTIN_FONT_READER) return false;
    outline_cache_t *cache=consumer==BUILTIN_FONT_UI?&s_ui:&s_reader;
    uint8_t *out=dst;
    while (bytes) {
        size_t n;
        const uint8_t *src;
        if (offset<p.glyf) {
            src=p.prefix+offset;
            n=p.glyf-offset;
        } else if (offset-p.glyf<p.glyf_bytes) {
            const uint32_t relative=offset-p.glyf;
            if (!prepare(cache,&p,relative)) return false;
            src=cache->bytes+(relative-cache->start);
            n=cache->end-relative;
        } else {
            src=p.suffix+(offset-p.glyf-p.glyf_bytes);
            n=bytes;
        }
        if (n>bytes) n=bytes;
        memcpy(out,src,n);
        offset+=(uint32_t)n; out+=n; bytes-=n;
    }
    return true;
}
