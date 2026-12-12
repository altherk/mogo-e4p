/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：XPointer 的协议、结构校验和固定宽度序列化。
 * English: XPointer wire validation and fixed-width serialization.
 */
#include "re_xpointer_wire_internal.h"
#include <string.h>

_Static_assert(sizeof(re_xpointer_t) == RE_XP_WIRE_BYTES, "XPointer record size");
#define SPINE_TRAILER (RE_XP_PATH_MAX_BYTES-2u)
static uint16_t physical_fragment(const re_xpointer_t *xp) {
    return xp->flags&RE_XP_KF8_SPINE?
        (uint16_t)(xp->path[SPINE_TRAILER] | ((unsigned)xp->path[SPINE_TRAILER+1u]<<8)):xp->fragment;
}
bool re_xpointer_valid(const re_xpointer_t *xp) {
    if (!xp) return false;
    size_t path_cap=RE_XP_PATH_MAX_BYTES;
    if (xp->flags&RE_XP_KF8_SPINE) {
        if (!(xp->flags&RE_XP_HYBRID_KF8) || physical_fragment(xp)==xp->fragment) return false;
        path_cap=SPINE_TRAILER;
    }
    if (xp->path_len>path_cap) return false;
    uint8_t kind=xp->flags & (uint8_t)~(RE_XP_HYBRID_KF8|RE_XP_KF8_SPINE);
    if (kind == RE_XP_HINT_ONLY) {
        if (xp->path_len || xp->offset || xp->text_off_hint == RE_XP_NO_HINT) return false;
    } else if (kind == RE_XP_ELEMENT) {
        if (xp->offset) return false;
    } else if (kind || !xp->path_len) return false;
    for (size_t at = 0; at < xp->path_len;) {
        uint32_t index;
        if (!re_xp_read_index(xp->path, xp->path_len, &at, &index)) return false;
    }
    for (size_t i=xp->path_len;i<path_cap;++i) if (xp->path[i]) return false;
    return true;
}
bool re_xpointer_pack_hybrid(re_xpointer_t *xp,uint16_t legacy) {
    if (!re_xpointer_valid(xp) || (xp->flags&RE_XP_HYBRID_KF8)) return false;
    if (xp->fragment!=legacy) {
        if (xp->path_len>SPINE_TRAILER) {
            if ((xp->flags&RE_XP_ELEMENT) || xp->text_off_hint==RE_XP_NO_HINT) return false;
            memset(xp->path,0,sizeof(xp->path));
            xp->path_len=0; xp->offset=0; xp->flags=RE_XP_HINT_ONLY;
        }
        xp->path[SPINE_TRAILER]=(uint8_t)xp->fragment;
        xp->path[SPINE_TRAILER+1u]=(uint8_t)(xp->fragment>>8);
        xp->fragment=legacy;
        xp->flags |= RE_XP_KF8_SPINE;
    }
    xp->flags |= RE_XP_HYBRID_KF8;
    return true;
}
bool re_xpointer_unpack_hybrid(const re_xpointer_t *xp,uint16_t legacy,uint16_t physical,re_xpointer_t *out) {
    if (!out || !re_xpointer_valid(xp) || !(xp->flags&RE_XP_HYBRID_KF8) ||
        xp->fragment!=legacy || physical_fragment(xp)!=physical) return false;
    *out=*xp;
    out->fragment=physical;
    if (out->flags&RE_XP_KF8_SPINE) out->path[SPINE_TRAILER]=out->path[SPINE_TRAILER+1u]=0;
    out->flags &= (uint8_t)~(RE_XP_HYBRID_KF8|RE_XP_KF8_SPINE);
    return true;
}
bool re_xpointer_same_origin(const re_xpointer_t *a,const re_xpointer_t *b) {
    return re_xpointer_valid(a) && re_xpointer_valid(b) && a->fragment==b->fragment &&
        !((a->flags^b->flags)&RE_XP_HYBRID_KF8) && physical_fragment(a)==physical_fragment(b);
}
static void put32(uint8_t *p, uint32_t u) { for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(u >> (8u * i)); }
static uint32_t get32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8u | (uint32_t)p[2] << 16u | (uint32_t)p[3] << 24u; }
bool re_xpointer_encode(const re_xpointer_t *xp, uint8_t out[RE_XP_WIRE_BYTES]) {
    if (!out || !re_xpointer_valid(xp)) return false;
    out[0] = (uint8_t)xp->fragment; out[1] = (uint8_t)(xp->fragment >> 8u);
    out[2] = xp->path_len; out[3] = xp->flags;
    put32(out + 4, xp->offset); put32(out + 8, xp->text_off_hint);
    memcpy(out + 12, xp->path, RE_XP_PATH_MAX_BYTES);
    return true;
}
bool re_xpointer_decode(const uint8_t *s, size_t n, re_xpointer_t *out) {
    if (!out || !s || n != RE_XP_WIRE_BYTES) return false;
    re_xpointer_t v = {.fragment = (uint16_t)(s[0] | (unsigned)s[1] << 8u), .path_len = s[2], .flags = s[3],
                       .offset = get32(s + 4), .text_off_hint = get32(s + 8)};
    memcpy(v.path, s + 12, sizeof(v.path));
    if (!re_xpointer_valid(&v)) return false;
    *out = v;
    return true;
}
