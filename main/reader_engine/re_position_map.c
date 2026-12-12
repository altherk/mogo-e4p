/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：旧正文坐标证明和引文定位；不猜测丢失或重新排序的正文。
 * English: Prove legacy text coordinates and anchor quotes without guessing omitted or reordered content.
 */
#include "re_position_map.h"
#include <string.h>

#define QUOTE_MAX 4096u
#define QUOTE_RADIUS_MAX (64u * 1024u)

struct re_position_span { uint32_t old, dom, len; };
#define SPANS_PER_PAGE 1024u

// 高频词界可能产生大量跨度；按页存连续索引，不要求一个整章大小的连续块。
// Frequent word boundaries can produce many spans. Page the index instead of requiring a chapter-sized contiguous block.
static re_position_span_t **span_pages(re_arena_t *arena,uint32_t count) {
    const uint32_t pages=(count-1u)/SPANS_PER_PAGE+1u;
    re_position_span_t **out=re_arena_calloc(arena,pages,sizeof(*out));
    if (!out) return NULL;
    for (uint32_t i=0;i<pages;++i) {
        const uint32_t remaining=count-i*SPANS_PER_PAGE;
        out[i]=re_arena_calloc(arena,remaining<SPANS_PER_PAGE?remaining:SPANS_PER_PAGE,sizeof(**out));
        if (!out[i]) return NULL;
    }
    return out;
}
static re_position_span_t *span_at(re_position_span_t *const *pages,uint32_t at) {
    return &pages[at/SPANS_PER_PAGE][at%SPANS_PER_PAGE];
}

size_t re_position_space_bytes(const char *s, size_t left) {
    if (!left) return 0;
    unsigned char c = (unsigned char)s[0];
    if (c == ' ' || (c >= '\t' && c <= '\r')) return 1;
    if (c == 0xc2 && left >= 2 && (unsigned char)s[1] == 0xa0) return 2;
    if (c == 0xe3 && left >= 3 && (unsigned char)s[1] == 0x80 && (unsigned char)s[2] == 0x80) return 3;
    return 0;
}

static uint32_t containing_block(const re_dom_t *dom,uint32_t id);

static uint32_t body_block(const re_dom_t *dom,uint32_t id) {
    const uint32_t body=re_dom_body(dom);
    if (!body) return 0;
    while (id && id!=body) {
        const re_node_t *n=re_dom_node(dom,id);
        if (n->parent==body) return containing_block(dom,id)==id?id:0;
        id=n->parent;
    }
    return 0;
}

static bool has_break(const re_dom_t *dom,uint32_t prev,uint32_t next,bool assets) {
    for (uint32_t gap=prev+1;gap<next;++gap) {
        const re_node_t *separator=re_dom_node(dom,gap);
        if (!(separator->flags&RE_NODE_HIDDEN) && (separator->tag==RE_TAG_BR ||
            (assets && (separator->tag==RE_TAG_IMG || separator->tag==RE_TAG_IMAGE)))) return true;
    }
    return false;
}

static esp_err_t match_spans(const re_dom_t *dom, const char *old, uint32_t len, re_position_skip_fn skip,
                            void *ctx, bool strict, re_position_span_t **out, uint32_t cap,
                            uint32_t *count,uint32_t *part_end,re_dom_window_t *window) {
    re_position_span_t span = {0};
    uint32_t at=0,n=0,previous_block=0,previous_text=0,last=0,next=0;
    bool boundary=false;
    const uint32_t first=window?window->first:0;
    for (uint32_t id = re_dom_next_text(dom, first); id; id = re_dom_next_text(dom, id + 1)) {
        if (window && window->next && id>=window->next) break;
        if (strict) {
            uint32_t block=containing_block(dom,id);
            boundary |= previous_text && (block!=previous_block || has_break(dom,previous_text,id,skip!=NULL));
            previous_block=block; previous_text=id;
        }
        const char *text = re_dom_text(dom, id);
        uint32_t base = re_dom_text_offset(dom, id), size = re_dom_node(dom, id)->text_len;
        for (uint32_t i = 0; i < size;) {
            size_t ws = re_position_space_bytes(text + i, size - i);
            if (ws) { boundary=true; i += (uint32_t)ws; continue; }
            uint32_t gap_start=at;
            while (at < len) {
                uint32_t next = skip ? skip(ctx, at) : at;
                if (next < at || next > len) return ESP_ERR_INVALID_ARG;
                if (next != at) { at = next; continue; }
                ws = re_position_space_bytes(old + at, len - at);
                if (!ws) break;
                at += (uint32_t)ws;
            }
            if (window) {
                if (!span.len && body_block(dom,id)!=first) return ESP_ERR_NOT_FOUND;
                if (at==len && last!=id) {
                    next=body_block(dom,id);
                    if (!next || next==body_block(dom,last)) return ESP_ERR_NOT_FOUND;
                    goto end;
                }
                last=id;
            }
            if (at == len || old[at] != text[i] || (strict && span.len && boundary!=(at!=gap_start))) return ESP_ERR_NOT_FOUND;
            boundary=false;
            if (!span.len || at != span.old + span.len || base + i != span.dom + span.len) {
                if (span.len) {
                    if (n >= cap) return ESP_ERR_INVALID_SIZE;
                    if (out) *span_at(out,n)=span;
                    ++n;
                }
                span = (re_position_span_t){.old=at,.dom=base+i};
            }
            ++span.len; ++at; ++i;
        }
    }
    bool seam=false;
    while (at < len) {
        uint32_t next = skip ? skip(ctx, at) : at;
        if (next < at || next > len) return ESP_ERR_INVALID_ARG;
        if (next != at) { at = next; continue; }
        size_t ws = re_position_space_bytes(old + at, len - at);
        if (!ws) {
            if (!part_end || !seam) return ESP_ERR_NOT_FOUND;
            break;
        }
        seam |= old[at]=='\n';
        at += (uint32_t)ws;
    }
end:
    if (window && !body_block(dom,last)) return ESP_ERR_NOT_FOUND;
    if (!span.len) {
        if (!skip || !re_dom_is_slice(dom) || at!=len || !len) return ESP_ERR_NOT_FOUND;
        *count=0;
        return ESP_OK;
    }
    if (n >= cap) return ESP_ERR_INVALID_SIZE;
    if (out) *span_at(out,n)=span;
    *count = n + 1;
    if (part_end) *part_end=at;
    if (window && !window->next) window->next=next;
    return ESP_OK;
}

static esp_err_t build_map(re_position_map_t *out,re_arena_t *arena,const re_dom_t *dom,
                           const char *old,uint32_t len,re_position_skip_fn skip,void *ctx,bool strict,
                           uint32_t start,uint32_t *end,re_dom_window_t *window) {
    uint32_t count=0,used=len;
    uint32_t *part_end=end?&used:NULL;
    esp_err_t err=match_spans(dom,old+start,len-start,skip,ctx,strict,NULL,UINT32_MAX,&count,part_end,window);
    if (err!=ESP_OK) return err;
    if (out) {
        re_arena_mark_t mark=re_arena_mark(arena);
        re_position_span_t **pages=NULL;
        if (count) {
            pages=span_pages(arena,count);
            if (!pages) { re_arena_rewind(arena,mark); return ESP_ERR_NO_MEM; }
            err=match_spans(dom,old+start,len-start,skip,ctx,strict,pages,count,&count,part_end,window);
            if (err!=ESP_OK) { re_arena_rewind(arena,mark); return err; }
        }
        if (start) for (uint32_t i=0;i<count;++i) span_at(pages,i)->old+=start;
        *out=(re_position_map_t){.pages=pages,.count=count,.old_end=start+used,.dom_end=re_dom_text_bytes(dom),
            .dom_start=re_dom_text_start(dom),.old_start=start};
        if (window) {
            out->dom_start=span_at(pages,0)->dom;
            const re_position_span_t *tail=span_at(pages,count-1u);
            out->dom_end=tail->dom+tail->len;
        }
    }
    if (end) *end=start+used;
    return ESP_OK;
}
esp_err_t re_position_map_build(re_position_map_t *out,re_arena_t *arena,const re_dom_t *dom,
                                const char *old,uint32_t len,re_position_skip_fn skip,void *ctx) {
    if (!out || !arena || !dom || !old || re_dom_is_slice(dom)) return ESP_ERR_INVALID_ARG;
    return build_map(out,arena,dom,old,len,skip,ctx,false,0,NULL,NULL);
}
bool re_position_equivalent(const re_dom_t *dom,const char *old,uint32_t len,re_position_skip_fn skip,void *ctx) {
    uint32_t n;
    return dom && old && !re_dom_is_slice(dom) &&
        match_spans(dom,old,len,skip,ctx,true,NULL,UINT32_MAX,&n,NULL,NULL)==ESP_OK;
}
esp_err_t re_position_map_build_equivalent(re_position_map_t *out,re_arena_t *arena,const re_dom_t *dom,
    const char *old,uint32_t len,re_position_skip_fn skip,void *ctx) {
    if (!out || !arena || !dom || !old || re_dom_is_slice(dom)) return ESP_ERR_INVALID_ARG;
    return build_map(out,arena,dom,old,len,skip,ctx,true,0,NULL,NULL);
}
esp_err_t re_position_map_build_slice(re_position_map_t *out,re_arena_t *arena,const re_dom_t *dom,
    const char *local,uint32_t len,re_position_skip_fn skip,void *ctx) {
    if (!out || !arena || !dom || !local || !re_dom_is_slice(dom)) return ESP_ERR_INVALID_ARG;
    return build_map(out,arena,dom,local,len,skip,ctx,false,0,NULL,NULL);
}

typedef struct {
    const re_position_source_t *source;
    const char *bytes;
    uint32_t begin,end;
} proof_cursor_t;

static esp_err_t proof_bytes(proof_cursor_t *cursor,uint32_t at,size_t needed,const char **out) {
    if (at>=cursor->begin && at<cursor->end && needed<=cursor->end-at) {
        *out=cursor->bytes+(at-cursor->begin);
        return ESP_OK;
    }
    const re_position_source_t *source=cursor->source;
    size_t available=0;
    const char *bytes=NULL;
    esp_err_t err=source->window(source->context,at,needed,&bytes,&available);
    if (err!=ESP_OK) return err;
    if (!bytes || available<needed || available>source->end-at) return ESP_ERR_INVALID_RESPONSE;
    cursor->bytes=bytes;cursor->begin=at;cursor->end=at+(uint32_t)available;
    *out=bytes;
    return ESP_OK;
}

static esp_err_t proof_skip_space(proof_cursor_t *cursor,uint32_t *offset) {
    uint32_t at=*offset,end=cursor->source->end;
    while (at<end) {
        const char *bytes;
        // 最多前看一个旧空白标量，包含跨窗口的 NBSP／全角空格。
        // Look ahead by at most one legacy whitespace scalar, including split NBSP and ideographic space.
        const size_t n=end-at<3?end-at:3;
        esp_err_t err=proof_bytes(cursor,at,n,&bytes);
        if (err!=ESP_OK) return err;
        const size_t ws=re_position_space_bytes(bytes,n);
        if (!ws) break;
        at+=(uint32_t)ws;
    }
    *offset=at;
    return ESP_OK;
}

// 两次读取之间若映射发生变化即丢弃候选；源完整性仍由文档本身验证。
// Reject a changed map between the two reads; document integrity is still checked by the source.
static void proof_hash(uint64_t *digest,const re_position_span_t *run) {
    *digest=((*digest^run->old)*UINT64_C(1099511628211)^run->dom)*UINT64_C(1099511628211)^run->len;
}

static esp_err_t slice_match(re_position_slice_proof_t *state,const re_dom_t *dom,const re_position_source_t *source,
    re_position_span_t **out,uint32_t capacity,uint32_t *used,bool images,re_position_slice_event_fn observe,void *ctx,uint64_t *digest) {
    re_position_span_t run={0};
    uint32_t count=0,previous_node=0;
    const uint32_t nodes=re_dom_count(dom);
    uint32_t text_id=re_dom_next_text(dom,0),pos=state->old_at;
    proof_cursor_t old={.source=source};
    for (uint32_t id=images?1:text_id; id && id<nodes; id=images?id+1:text_id) {
        if (id!=text_id) {
            const re_node_t *node=re_dom_node(dom,id);
            if ((node->flags&RE_NODE_HIDDEN) || (node->tag!=RE_TAG_IMG && node->tag!=RE_TAG_IMAGE)) continue;
            uint32_t at=pos;
            esp_err_t err=proof_skip_space(&old,&at);
            if (err!=ESP_OK) return err;
            if ((state->seen_text && at==pos) || source->end-at<3) return ESP_ERR_NOT_FOUND;
            const char *bytes;
            err=proof_bytes(&old,at,3,&bytes);
            if (err!=ESP_OK) return err;
            if (memcmp(bytes,"\xef\xbf\xbc",3)) return ESP_ERR_NOT_FOUND;
            if (digest) proof_hash(digest,&(re_position_span_t){.old=at,.dom=UINT32_MAX,.len=id});
            if (observe) {
                if (!observe(ctx,dom,id,at,at+3)) return ESP_ERR_NOT_SUPPORTED;
                old.begin=old.end=0;
            }
            pos=at+3;
            state->seen_text=state->boundary=true;
            previous_node=id;
            continue;
        }
        text_id=re_dom_next_text(dom,id+1);
        uint32_t block=containing_block(dom,id);
        const re_node_t *parent=block?re_dom_node(dom,block):NULL;
        uint32_t block_source=parent?re_dom_source(dom,block):0;
        uint16_t tag=parent?parent->tag:0;
        if (state->seen_node) {
            bool same=(parent!=NULL)==state->had_block && (!parent ||
                (block_source==state->block_source && tag==state->block_tag &&
                 (previous_node || (parent->flags&RE_NODE_CONTINUED))));
            state->boundary |= !same || has_break(dom,previous_node,id,false);
        }
        state->seen_node=true;
        state->had_block=parent!=NULL;
        state->block_source=block_source;
        state->block_tag=tag;
        previous_node=id;
        const char *text=re_dom_text(dom,id);
        uint32_t len=re_dom_node(dom,id)->text_len,logical=re_dom_text_offset(dom,id);
        uint32_t first=UINT32_MAX;
        for (uint32_t i=0;i<len;) {
            uint32_t ws=(uint32_t)re_position_space_bytes(text+i,len-i);
            if (ws) { state->boundary=true; i+=ws; continue; }
            uint32_t at=pos;
            esp_err_t err=proof_skip_space(&old,&at);
            if (err!=ESP_OK) return err;
            if (at==source->end || (state->seen_text && state->boundary!=(at!=pos))) return ESP_ERR_NOT_FOUND;
            const char *bytes;
            err=proof_bytes(&old,at,1,&bytes);
            if (err!=ESP_OK) return err;
            if (*bytes!=text[i]) return ESP_ERR_NOT_FOUND;
            if (first==UINT32_MAX) first=at;
            state->seen_text=true;
            state->boundary=false;
            if (!run.len || at!=run.old+run.len || logical+i!=run.dom+run.len) {
                if (run.len) {
                    if (count>=capacity) return ESP_ERR_INVALID_SIZE;
                    if (out) *span_at(out,count)=run;
                    if (digest) proof_hash(digest,&run);
                    ++count;
                }
                run=(re_position_span_t){.old=at,.dom=logical+i};
            }
            ++run.len;
            pos=at+1;
            ++i;
        }
        if (observe && first!=UINT32_MAX) {
            if (!observe(ctx,dom,id,first,pos)) return ESP_ERR_NOT_SUPPORTED;
            old.begin=old.end=0;
        }
    }
    // 断片可能只有 br 或其它标记；把尾部的断行带到下一片。
    // A slice may contain only markup; carry its trailing break to the next slice.
    if (state->seen_node) state->boundary|=has_break(dom,previous_node,re_dom_count(dom),false);
    state->old_at=pos;
    state->logical=re_dom_text_bytes(dom);
    ++state->index;
    if (run.len) {
        if (count>=capacity) return ESP_ERR_INVALID_SIZE;
        if (out) *span_at(out,count)=run;
        if (digest) proof_hash(digest,&run);
        ++count;
    }
    *used=count;
    return ESP_OK;
}

esp_err_t re_position_slice_match_source(re_position_slice_proof_t *proof,uint32_t index,const re_dom_t *dom,
    const re_position_source_t *source,re_position_map_t *map,re_arena_t *arena,bool images,re_position_slice_event_fn observe,void *ctx) {
    if (!proof || !dom || !source || !source->window || !re_dom_is_slice(dom) || proof->old_at>source->end ||
        proof->index!=index || index==UINT32_MAX || proof->logical!=re_dom_text_start(dom) || ((map!=NULL)!=(arena!=NULL)))
        return ESP_ERR_INVALID_ARG;
    const re_position_slice_proof_t initial=*proof;
    re_position_slice_proof_t next=initial;
    uint32_t count;
    uint64_t digest=0;
    esp_err_t err=slice_match(&next,dom,source,NULL,UINT32_MAX,&count,images,observe,ctx,map?&digest:NULL);
    if (err!=ESP_OK) return err;
    if (map) {
        re_position_span_t **pages=NULL;
        if (count) {
            re_arena_mark_t mark=re_arena_mark(arena);
            pages=span_pages(arena,count);
            if (!pages) { re_arena_rewind(arena,mark); return ESP_ERR_NO_MEM; }
            re_position_slice_proof_t replay=initial;
            uint32_t emitted=0;
            uint64_t replay_digest=0;
            err=slice_match(&replay,dom,source,pages,count,&emitted,images,NULL,NULL,&replay_digest);
            if (err==ESP_OK && (emitted!=count || replay.old_at!=next.old_at || digest!=replay_digest)) err=ESP_ERR_INVALID_RESPONSE;
            if (err!=ESP_OK) { re_arena_rewind(arena,mark); return err; }
        }
        *map=(re_position_map_t){.pages=pages,.count=count,.old_start=initial.old_at,.old_end=next.old_at,
            .dom_start=initial.logical,.dom_end=next.logical};
    }
    *proof=next;
    return ESP_OK;
}

esp_err_t re_position_slice_end(const re_position_slice_proof_t *proof,const re_position_source_t *source) {
    if (!proof || !proof->seen_text || !source || !source->window || proof->old_at>source->end) return ESP_ERR_INVALID_ARG;
    proof_cursor_t cursor={.source=source};
    uint32_t at=proof->old_at;
    esp_err_t err=proof_skip_space(&cursor,&at);
    return err!=ESP_OK?err:at==source->end?ESP_OK:ESP_ERR_NOT_FOUND;
}

static bool part_start(const char *old,uint32_t len,uint32_t at) {
    if (!at) return true;
    if ((old[at]&0xc0)==0x80 || re_position_space_bytes(old+at,len-at)) return false;
    // 允许段首缩进，但不得把旧词或同段空格当独立片段边界。
    // Allow indentation, but never start inside an old word or at a word space within a paragraph.
    while (at) {
        uint32_t prev=at-1;
        while (prev && at-prev<4 && (old[prev]&0xc0)==0x80) --prev;
        if (re_position_space_bytes(old+prev,at-prev)!=at-prev) return false;
        if (old[prev]=='\n') return true;
        at=prev;
    }
    return false;
}

esp_err_t re_position_map_match_part(re_position_map_t *out,re_arena_t *arena,const re_dom_t *dom,
    const char *old,uint32_t len,uint32_t start,uint32_t *end) {
    if ((out!=NULL)!=(arena!=NULL) || !dom || !old || !end || start>=len || re_dom_is_slice(dom)) return ESP_ERR_INVALID_ARG;
    if (!part_start(old,len,start)) return ESP_ERR_NOT_FOUND;
    return build_map(out,arena,dom,old,len,NULL,NULL,true,start,end,NULL);
}

esp_err_t re_position_map_match_window(re_position_map_t *out,re_arena_t *arena,const re_dom_t *dom,
    const char *old,uint32_t len,uint32_t first,re_dom_window_t *window) {
    if ((out!=NULL)!=(arena!=NULL) || !dom || !old || !len || !window || re_dom_is_slice(dom)) return ESP_ERR_INVALID_ARG;
    if (!first) {
        for (uint32_t id=re_dom_next_text(dom,0); id && !first; id=re_dom_next_text(dom,id+1)) {
            const char *text=re_dom_text(dom,id);
            uint32_t n=re_dom_node(dom,id)->text_len,i=0;
            while (i<n) {
                uint32_t ws=(uint32_t)re_position_space_bytes(text+i,n-i);
                if (!ws) { first=body_block(dom,id); if (!first) return ESP_ERR_NOT_FOUND; break; }
                i+=ws;
            }
        }
    }
    const re_node_t *root=first?re_dom_node(dom,first):NULL;
    if (!root || root->parent!=re_dom_body(dom) || body_block(dom,first)!=first) return ESP_ERR_NOT_FOUND;
    re_dom_window_t matched={.first=first};
    esp_err_t err=build_map(out,arena,dom,old,len,NULL,NULL,true,0,NULL,&matched);
    if (err==ESP_OK) *window=matched;
    return err;
}

static bool translate(const re_position_map_t *map, bool to_dom, uint32_t at, uint32_t *out) {
    if (!map || !map->count || !map->pages || !out || at > (to_dom ? map->old_end : map->dom_end) ||
        at < (to_dom ? map->old_start : map->dom_start)) return false;
    uint32_t lo = 0, hi = map->count;
    while (lo < hi) {
        uint32_t mid = lo + (hi-lo)/2;
        const re_position_span_t *s = span_at(map->pages,mid);
        if ((to_dom ? s->old : s->dom) + s->len <= at) lo = mid + 1;
        else hi = mid;
    }
    if (lo == map->count) *out = to_dom ? map->dom_end : map->old_end;
    else {
        const re_position_span_t *s = span_at(map->pages,lo);
        uint32_t base = to_dom ? s->old : s->dom;
        *out = (to_dom ? s->dom : s->old) + (at > base ? at - base : 0);
    }
    return true;
}

bool re_position_to_dom(const re_position_map_t *map, uint32_t old, uint32_t *logical) {
    return translate(map, true, old, logical);
}
bool re_position_to_old(const re_position_map_t *map, uint32_t logical, uint32_t *old) {
    return translate(map, false, logical, old);
}

bool re_position_old_span(const re_position_map_t *map, uint32_t start, uint32_t end,
                          uint32_t *old_start, uint32_t *old_end) {
    uint32_t a,b,check;
    if (!old_start || !old_end || end<=start || !re_position_to_old(map,start,&a) ||
        !re_position_to_old(map,end-1,&b) || b>=map->old_end || b<a || b-a!=end-start-1 ||
        !re_position_to_dom(map,a,&check) || check!=start || !re_position_to_dom(map,b,&check) || check!=end-1) return false;
    *old_start=a; *old_end=b+1;
    return true;
}

// 仅文本节点分属不同块时补空格；不在行内样式边界拆词。/ Add a space across block boundaries, never between inline runs in a word.
static uint32_t containing_block(const re_dom_t *dom, uint32_t id) {
    while (id) {
        const re_node_t *n = re_dom_node(dom, id);
        switch (n->tag) {
        case RE_TAG_BODY: case RE_TAG_P: case RE_TAG_DIV: case RE_TAG_SECTION: case RE_TAG_ASIDE:
        case RE_TAG_H1: case RE_TAG_H2: case RE_TAG_H3: case RE_TAG_H4: case RE_TAG_H5: case RE_TAG_H6:
        case RE_TAG_LI: case RE_TAG_TD: case RE_TAG_TH: case RE_TAG_PRE: case RE_TAG_BLOCKQUOTE:
        case RE_TAG_DD: case RE_TAG_DT: case RE_TAG_FIGCAPTION: return id;
        default: id = n->parent;
        }
    }
    return 0;
}

static size_t slice_text(const re_dom_t *dom,bool assets,bool legacy_space,char *buffer,re_position_asset_fn observe,void *ctx) {
    size_t used=0;
    uint32_t block=0,id=re_dom_next_text(dom,0);
    bool line_break=false;
    for (uint32_t i=1;(id || assets) && i<re_dom_count(dom);++i) {
        const re_node_t *node=re_dom_node(dom,i);
        if (node->flags&RE_NODE_HIDDEN) continue;
        if (node->tag==RE_TAG_BR) line_break=true;
        re_dom_image_t picture;
        bool image=assets && re_dom_image(dom,i,&picture) && picture.src && *picture.src;
        if (id!=i && !image) continue;
        uint32_t current=containing_block(dom,node->parent);
        if (used && (line_break || current!=block)) {
            if (buffer) buffer[used]='\n';
            ++used;
        }
        if (image) {
            if (buffer) {
                if (observe) observe(ctx,i,(uint32_t)used);
                memcpy(buffer+used,"\xef\xbf\xbc",3);
            }
            used+=3;
        } else {
            const char *t=re_dom_text(dom,id);
            if (legacy_space) {
                // 只折叠旧书位使用的 NBSP；DOM 和排版仍保留禁止断行语义。
                // Fold NBSP in legacy coordinates only, leaving native nonbreaking layout intact.
                for (uint32_t j=0;j<node->text_len;++j) {
                    char ch=t[j];
                    if ((uint8_t)ch==0xc2 && j+1<node->text_len && (uint8_t)t[j+1]==0xa0) { ++j;ch=' '; }
                    if (buffer) buffer[used]=ch;
                    ++used;
                }
            } else {
                if (buffer) memcpy(buffer+used,t,node->text_len);
                used+=node->text_len;
            }
            id=re_dom_next_text(dom,id+1);
        }
        line_break=false; block=current;
    }
    if (buffer) buffer[used]=0;
    return used;
}
esp_err_t re_position_slice_project(const re_dom_t *dom,bool assets,bool legacy_space,char *buffer,size_t cap,size_t *bytes,
    re_position_asset_fn observe,void *ctx) {
    if (!dom || !bytes) return ESP_ERR_INVALID_ARG;
    size_t used=slice_text(dom,assets,legacy_space,NULL,NULL,NULL);
    if (used>UINT32_MAX || (buffer && cap<=used)) return ESP_ERR_INVALID_SIZE;
    if (buffer) (void)slice_text(dom,assets,legacy_space,buffer,observe,ctx);
    *bytes=used;
    return ESP_OK;
}
esp_err_t re_position_slice_text(const re_dom_t *dom,char *buffer,size_t cap,size_t *bytes) {
    return re_position_slice_project(dom,false,false,buffer,cap,bytes,NULL,NULL);
}

typedef struct { uint32_t node, from; } quote_point_t;
typedef struct {
    const unsigned char *needle;
    const uint16_t *prefix;
    quote_point_t *ring;
    uint32_t len, pos, count, low, high, hint, distance;
    bool found, tied;
    quote_point_t first, last;
    uint32_t end;
} quote_search_t;

static void quote_byte(quote_search_t *s, unsigned char c, uint32_t id, uint32_t from,
                        uint32_t to, uint32_t logical, const re_dom_t *dom) {
    while (s->pos && s->needle[s->pos] != c) s->pos = s->prefix[s->pos - 1];
    if (s->needle[s->pos] == c) ++s->pos;
    s->ring[s->count++ % s->len] = (quote_point_t){id,from};
    if (s->pos != s->len) return;
    s->pos = s->prefix[s->pos - 1];
    quote_point_t first = s->ring[(s->count - s->len) % s->len];
    uint32_t at = re_dom_text_offset(dom, first.node) + first.from;
    if (at < s->low || at > s->high || logical < at) return;
    uint32_t distance = at > s->hint ? at-s->hint : s->hint-at;
    if (s->found && distance > s->distance) return;
    if (s->found && distance == s->distance) { s->tied = true; return; }
    s->first = first; s->last = (quote_point_t){id,from}; s->end = to;
    s->distance = distance; s->found = true; s->tied = false;
}

esp_err_t re_position_find_quote(re_arena_t *scratch, const re_dom_t *dom, uint16_t fragment,
                                 uint32_t hint, uint32_t radius, const re_position_map_t *clip, const char *quote, size_t len,
                                 re_xpointer_t *start, re_xpointer_t *end) {
    if (!scratch || !dom || !quote || !len || len > QUOTE_MAX || radius > QUOTE_RADIUS_MAX || !start || !end || start == end)
        return ESP_ERR_INVALID_ARG;
    if (clip && (!clip->count || hint<clip->dom_start || hint>clip->dom_end)) return ESP_ERR_INVALID_ARG;
    re_arena_mark_t mark = re_arena_mark(scratch);
    unsigned char *needle = re_arena_alloc(scratch,len);
    uint16_t *prefix = re_arena_calloc(scratch,len,sizeof(*prefix));
    quote_point_t *ring = re_arena_calloc(scratch,len,sizeof(*ring));
    esp_err_t err = ESP_ERR_NO_MEM;
    if (!needle || !prefix || !ring) goto finish;
    uint32_t n = 0;
    bool pending = false;
    for (size_t i = 0; i < len;) {
        size_t ws = re_position_space_bytes(quote+i,len-i);
        if (ws) { pending = n != 0; i += ws; continue; }
        if (pending) { needle[n++] = ' '; pending = false; }
        needle[n++] = (unsigned char)quote[i++];
    }
    err = ESP_ERR_NOT_FOUND;
    if (!n) goto finish;
    for (uint32_t i = 1, k = 0; i < n; ++i) {
        while (k && needle[k] != needle[i]) k = prefix[k-1];
        if (needle[k] == needle[i]) ++k;
        prefix[i] = (uint16_t)k;
    }
    quote_search_t search = {.needle=needle,.prefix=prefix,.ring=ring,.len=n,.hint=hint,
        .low=hint > radius ? hint-radius : 0,.high=radius > UINT32_MAX-hint ? UINT32_MAX : hint+radius};
    uint32_t off = 0, previous = 0, prev_id = 0;
    uint32_t limit = search.high > UINT32_MAX-QUOTE_RADIUS_MAX ? UINT32_MAX : search.high+QUOTE_RADIUS_MAX;
    if (clip) {
        if (search.low<clip->dom_start) search.low=clip->dom_start;
        if (limit>=clip->dom_end) limit=clip->dom_end-1u;
    }
    pending = false;
    for (uint32_t id = re_dom_text_seek(dom,search.low,&off); id; id = re_dom_next_text(dom,id+1), off = 0) {
        uint32_t base = re_dom_text_offset(dom,id), size = re_dom_node(dom,id)->text_len;
        uint32_t block = containing_block(dom,id);
        if (search.count && previous != block) pending = true;
        if (prev_id && !pending && has_break(dom,prev_id,id,false)) pending=true;
        previous=block; prev_id=id;
        const char *text = re_dom_text(dom,id);
        for (uint32_t i = off; i < size && base+i <= limit; ++i) {
            size_t ws = re_position_space_bytes(text+i,size-i);
            if (ws) { pending = search.count != 0; i += (uint32_t)ws-1; continue; }
            if (pending) { quote_byte(&search,' ',id,i,i,base+i,dom); pending = false; }
            quote_byte(&search,(unsigned char)text[i],id,i,i+1,base+i,dom);
        }
        if (base+size > limit) break;
    }
    re_xpointer_t a,b;
    if (search.found && !search.tied && re_xpointer_make(dom,fragment,search.first.node,search.first.from,&a) &&
        re_xpointer_make(dom,fragment,search.last.node,search.end,&b)) {
        *start = a; *end = b; err = ESP_OK;
    }
finish:
    re_arena_rewind(scratch,mark);
    return err;
}
