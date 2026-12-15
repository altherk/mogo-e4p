/* SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：不执行脚本、不访问路径；所有 filepos 均保持原始编码的字节坐标。
 * English: No scripts or path access; filepos always uses original encoded byte coordinates.
 */
#include "book_mobi_markup.h"
#include "../reader_engine/re_html_entity.h"
#include "../reader_engine/re_legacy_text.h"
#include "esp_heap_caps.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

int book_mobi_image_index(const char *value,size_t len,uint32_t first,uint32_t records) {
    uint32_t index;
    if (!book_mobi_number(value,len,&index) || !index || first>=records || index>records-first) return -1;
    return (int)(first+index-1u);
}

bool book_mobi_utf8(const char *data, size_t len) {
    for (size_t i = 0; i < len;) {
        uint32_t cp;
        size_t n = re_utf8_read_nonzero(data + i, len - i, &cp);
        if (!n) return false;
        i += n;
    }
    return true;
}

static esp_err_t decode_size(const char *data, size_t len, uint32_t enc, size_t *bytes) {
    if (enc == 65001) {
        if (!book_mobi_utf8(data, len)) return ESP_ERR_INVALID_RESPONSE;
        *bytes = len;
        return ESP_OK;
    }
    if (enc != 1252) return ESP_ERR_NOT_SUPPORTED;
    if (len > (SIZE_MAX - 1u) / 3u) return ESP_ERR_INVALID_SIZE;
    size_t need = 0;
    for (size_t i = 0; i < len; ++i) {
        const uint8_t byte = (uint8_t)data[i];
        if (!byte) return ESP_ERR_INVALID_RESPONSE;
        const uint32_t cp = re_html_cp1252(byte);
        need += cp < 0x80u ? 1u : cp < 0x800u ? 2u : 3u;
    }
    *bytes = need;
    return ESP_OK;
}

static void decode_span(const char *data, size_t len, uint32_t enc, char *dst) {
    if (enc == 65001) { if (len) memcpy(dst, data, len); return; }
    for (size_t i = 0; i < len; ++i)
        dst += re_utf8_encode_scalar(re_html_cp1252((uint8_t)data[i]), dst);
}

esp_err_t book_mobi_decode(const char *data, size_t len, uint32_t enc, char **out, size_t *size) {
    *out = NULL; *size = 0;
    size_t n = 0;
    esp_err_t err = decode_size(data, len, enc, &n);
    if (err != ESP_OK) return err;
    if (n == SIZE_MAX) return ESP_ERR_INVALID_SIZE;
    char *s = heap_caps_malloc(n + 1u, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s) return ESP_ERR_NO_MEM;
    decode_span(data, len, enc, s);
    s[n] = 0;
    *out = s; *size = n;
    return ESP_OK;
}

static bool markup_reserve(book_palm_markup_buf_t *b, size_t add, size_t max) {
    if (b->limit && b->limit<max) max=b->limit;
    if (max == SIZE_MAX || b->len > max || add > max - b->len) return false;
    size_t need = b->len + add + 1u;
    if (need <= b->cap) return true;
    // 有界几何增长；不足时尽量留一块余量，不为最大章预分配。/ Grow within the cap with slack instead of reserving a whole maximum chapter.
    size_t cap = b->cap > max / 2u ? max + 1u : b->cap ? b->cap * 2u : 4096u;
    if (cap < need) cap = max + 1u - need > 4096u ? need + 4096u : max + 1u;
    if (cap > max + 1u) cap = max + 1u;
    char *s = heap_caps_realloc(b->s, cap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    // 空闲池放不下预留量时，用实际所需大小重试一次。/ When growth slack does not fit, retry once at the exact size.
    if (!s && cap != need) {
        cap = need;
        s = heap_caps_realloc(b->s, cap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (!s) return false;
    b->s = s; b->cap = cap;
    return true;
}

bool book_palm_markup_append(book_palm_markup_buf_t *b, const char *s, size_t len, size_t max) {
    if (!markup_reserve(b, len, max)) return false;
    if (len) memcpy(b->s + b->len, s, len);
    b->len += len; b->s[b->len] = 0;
    return true;
}

esp_err_t book_palm_markup_decode(book_palm_markup_buf_t *b, const char *raw, size_t len, uint32_t enc) {
    if (!len) return ESP_OK;
    size_t n = 0;
    esp_err_t err = decode_size(raw, len, enc, &n);
    if (err != ESP_OK) return err;
    if (!markup_reserve(b, n, HTML_TEXT_MAX_BYTES)) return ESP_ERR_NO_MEM;
    decode_span(raw, len, enc, b->s + b->len);
    b->len += n; b->s[b->len] = 0;
    return ESP_OK;
}

/* ---- 原始坐标适配 / Raw coordinate adaptation ---- */

static int compare_target(const void *a,const void *b) {
    const uint32_t x=((const re_legacy_site_t *)a)->raw,y=((const re_legacy_site_t *)b)->raw;
    return (x>y)-(x<y);
}

esp_err_t book_palm_target_add(book_palm_targets_t *targets,uint32_t raw,size_t max) {
    if (targets->count>=max || max>SIZE_MAX/sizeof(*targets->items)) return ESP_ERR_INVALID_SIZE;
    if (!targets->items) {
        targets->items=heap_caps_malloc(max*sizeof(*targets->items),MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!targets->items) return ESP_ERR_NO_MEM;
    }
    targets->items[targets->count++]=(re_legacy_site_t){.raw=raw};
    return ESP_OK;
}

static void sort_targets(book_palm_targets_t *targets,bool kf8) {
    if (targets->count>1) {
        qsort(targets->items,targets->count,sizeof(*targets->items),compare_target);
        if (kf8) {
            size_t unique=1;
            for (size_t i=1;i<targets->count;++i)
                if (targets->items[i].raw!=targets->items[unique-1].raw) targets->items[unique++]=targets->items[i];
            targets->count=unique;
        }
    }
}

esp_err_t book_palm_metadata_text(const uint8_t *s, size_t len, uint32_t enc, char *out, size_t cap) {
    char *utf8 = NULL; size_t bytes;
    esp_err_t err = book_mobi_decode((const char *)s, len, enc, &utf8, &bytes);
    if (err != ESP_OK) return err;
    size_t n = bytes < cap - 1 ? bytes : cap - 1;
    while (n && n < bytes && ((uint8_t)utf8[n] & 0xc0) == 0x80) --n;
    memcpy(out, utf8, n); out[n] = 0;
    free(utf8);
    return ESP_OK;
}

esp_err_t book_palm_copy_span(void *ctx, const uint8_t *bytes, size_t n) {
    char **cursor = ctx;
    memcpy(*cursor, bytes, n);
    *cursor += n;
    return ESP_OK;
}

esp_err_t book_palm_copy_title(const char *s, char *out, size_t cap) {
    if (!out || !cap) return ESP_ERR_INVALID_ARG;
    out[0] = 0;
    size_t len = strlen(s);
    if (len >= cap) return ESP_ERR_INVALID_SIZE;
    memcpy(out, s, len + 1);
    return ESP_OK;
}
void book_palm_mark_heading(html_text_t *out,const char *title) {
    size_t title_len = strlen(title);
    for (size_t j = 0; j < out->count; ++j) {
        if (!out->slice_blocks) return;
        html_slice_block_t *span=&out->slice_blocks[j];
        if (span->end_flags&(HTML_SLICE_IMAGE|HTML_SLICE_LINKED|HTML_SLICE_AUX)) continue;
        size_t from=span->start;
        size_t size=html_span_end(span)-from;
        while (size && isspace((unsigned char)out->utf8[from])) { ++from; --size; }
        while (size && isspace((unsigned char)out->utf8[from + size - 1])) --size;
        if (size==title_len && !memcmp(out->utf8+from,title,size)) {
            span->end_flags=(span->end_flags&~HTML_FLOW_LEVEL_MASK)|HTML_SLICE_SKIP|HTML_FLOW_HEADING|(1u<<HTML_FLOW_LEVEL_SHIFT);
            return;
        }
    }
}

int book_palm_record_art(void *ctx,const char *attrs,const char *end,char *path) {
    const book_palm_art_t *art=ctx;
    const char *value;
    size_t len;
    if (!re_legacy_markup_attr(attrs,end,RE_MARKUP_PALM,"recindex",&value,&len)) return 0;
    const int record=book_mobi_image_index(value,len,art->first,art->records);
    if (art->kf8 && (re_legacy_markup_attr(attrs,end,RE_MARKUP_PALM,"src",&value,&len) ||
        re_legacy_markup_attr(attrs,end,RE_MARKUP_PALM,"xlink:href",&value,&len) ||
        re_legacy_markup_attr(attrs,end,RE_MARKUP_PALM,"href",&value,&len))) return 0;
    if (record<0 || (uint32_t)record==art->boundary) return -1;
    snprintf(path,RE_LEGACY_RECORD_URI_CAP,art->kf8?"kf8-%u":"mobi-%u",(unsigned)record);
    return 1;
}

/* ---- 有界正文回放 / Bounded body replay ---- */

typedef enum { PALM_COLLECT, PALM_MAP, PALM_BODY } palm_pass_t;
typedef struct {
    const book_palm_projection_t *p;
    html_window_t window;
    html_styles_t styles;
    book_palm_targets_t targets;
    book_palm_markup_buf_t token;
    re_legacy_sites_t sites;
    palm_pass_t pass;
    size_t total,raw,utf8,next,amp;
    esp_err_t (*sink)(void *,const uint8_t *,size_t);
    void *sink_ctx;
} palm_replay_t;

static esp_err_t collect_tag(palm_replay_t *r,const mobi_token_t *t) {
    const book_palm_projection_t *p=r->p;
    if (p->collect) return p->collect(p->format,t,&r->targets);
    const char *v; size_t vn; uint32_t pos;
    if (!strcmp(t->name,"a") && book_mobi_attr(t,"filepos",&v,&vn) &&
        book_mobi_number(v,vn,&pos) && pos>=p->origin && pos-p->origin<p->len)
        return book_palm_target_add(&r->targets,pos-p->origin,PALM_TARGET_MAX);
    return ESP_OK;
}

static void map_token(palm_replay_t *r,const mobi_token_t *t) {
    if (t->tag) r->amp=SIZE_MAX;
    if (r->next==r->targets.count) return;
    // 分块时也保留实体开头；命中 UTF-8 内部字节归到标量起点。/ Carry entity starts across chunks and snap UTF-8 interior bytes to their scalar.
    for (size_t i=0;i<t->len;) {
        const size_t at=r->raw+i;
        const unsigned char c=(unsigned char)t->bytes[i];
        size_t n=1;
        if (t->tag) n=t->len;
        else if (r->p->encoding==65001u) {
            while (i+n<t->len && ((uint8_t)t->bytes[i+n]&0xc0u)==0x80u) ++n;
        }
        const size_t site=!t->tag && r->amp!=SIZE_MAX && at-r->amp<=32u?r->amp:at;
        while (r->next<r->targets.count && r->targets.items[r->next].raw<at+n)
            r->targets.items[r->next++].effective=(uint32_t)site;
        if (r->next==r->targets.count) break;
        if (!t->tag) {
            if (c=='&') r->amp=at;
            else if (c==';' || (r->p->art.kf8?re_legacy_ascii_space(c):isspace(c))) r->amp=SIZE_MAX;
        }
        i+=n;
    }
}

static esp_err_t emit_token(palm_replay_t *r,const mobi_token_t *t) {
    const book_palm_projection_t *p=r->p;
    r->token.len=0;
    esp_err_t err=ESP_OK;
    if (t->tag && p->rewrite) err=p->rewrite(p->format,t,&r->token);
    if (err==ESP_OK && !r->token.len && p->encoding!=65001u)
        err=book_palm_markup_decode(&r->token,t->bytes,t->len,p->encoding);
    if (err!=ESP_OK) return err;
    const char *bytes=r->token.len?r->token.s:t->bytes;
    const size_t n=r->token.len?r->token.len:t->len;
    if (n>HTML_TEXT_MAX_BYTES-r->utf8) return ESP_ERR_INVALID_SIZE;
    // 在对应字节送入词法窗口前发布站点；表中未发布的原始坐标不可见。/ Publish each site before its bytes reach the scanner; unpublished raw sites stay invisible.
    size_t from=0, utf8=0;
    while (r->next<r->targets.count && r->targets.items[r->next].effective<r->raw+t->len) {
        re_legacy_site_t *tgt=&r->targets.items[r->next++];
        const size_t pos=tgt->effective-r->raw;
        if (t->tag || p->encoding==65001u) utf8=pos;
        else while (from<pos) {
            ++from;
            while (((uint8_t)bytes[++utf8]&0xc0u)==0x80u) {}
        }
        tgt->effective=(uint32_t)(r->utf8+utf8);
    }
    if (r->next) r->sites.end=r->targets.items+r->next;
    r->utf8+=n;
    return r->sink(r->sink_ctx,(const uint8_t *)bytes,n);
}

static esp_err_t token_window(void *ctx,const char *bytes,size_t len,bool final,size_t *used) {
    palm_replay_t *r=ctx;
    while (*used<len) {
        mobi_token_t t;
        const size_t avail=len-*used;
        size_t n=book_mobi_token(bytes+*used,avail,final,&t);
        if (!n) {
            if (avail>MOBI_TAG_MAX) return ESP_ERR_INVALID_SIZE;
            break;
        }
        if (t.tag && n>MOBI_TAG_MAX) return ESP_ERR_INVALID_SIZE;
        if (!t.tag && !final && n==avail && r->p->encoding==65001u) {
            size_t i=n-1;
            while (i && n-i<4u && ((uint8_t)t.bytes[i]&0xc0u)==0x80u) --i;
            const unsigned char lead=(unsigned char)t.bytes[i];
            const size_t width=lead>=0xf0u && lead<=0xf4u?4u:lead>=0xe0u && lead<=0xefu?3u:
                lead>=0xc2u && lead<=0xdfu?2u:1u;
            if (n-i<width) n=i;
            if (!n) break;
            t.len=n;
        }
        esp_err_t err=ESP_OK;
        if (r->pass==PALM_COLLECT) {
            size_t decoded;
            err=decode_size(t.bytes,n,r->p->encoding,&decoded);
            if (err==ESP_OK && t.tag) err=collect_tag(r,&t);
        } else if (r->pass==PALM_MAP) map_token(r,&t);
        else err=emit_token(r,&t);
        if (err!=ESP_OK) return err;
        r->raw+=n;
        *used+=n;
    }
    return ESP_OK;
}

static esp_err_t raw_chunk(void *ctx,const uint8_t *bytes,size_t len) {
    palm_replay_t *r=ctx;
    if (!len) return ESP_OK;
    if (len>r->p->len-r->total) return ESP_ERR_INVALID_SIZE;
    r->total+=len;
    esp_err_t err=html_window_push(&r->window,bytes,len,MOBI_TAG_MAX*2u,token_window,r);
    if (err==ESP_OK && r->pass==PALM_COLLECT) err=html_styles_feed(&r->styles,bytes,len);
    return err;
}

static esp_err_t replay(palm_replay_t *r,palm_pass_t pass) {
    r->pass=pass;
    r->total=r->raw=r->next=0;
    r->amp=SIZE_MAX;
    esp_err_t err=r->p->read(r->p->source,raw_chunk,r);
    if (err==ESP_OK) err=html_window_push(&r->window,NULL,0,MOBI_TAG_MAX*2u,token_window,r);
    if (err==ESP_OK && (r->total!=r->p->len || r->raw!=r->total)) err=ESP_ERR_INVALID_SIZE;
    return err;
}

static esp_err_t replay_body(void *ctx,esp_err_t (*sink)(void *,const uint8_t *,size_t),void *sink_ctx) {
    palm_replay_t *r=ctx;
    r->sink=sink; r->sink_ctx=sink_ctx;
    return replay(r,PALM_BODY);
}

esp_err_t book_palm_project(const book_palm_projection_t *p,const char *anchor,size_t source_offset,
                            size_t *text_offset,html_text_t *out) {
    if (!out) return ESP_ERR_INVALID_ARG;
    memset(out,0,sizeof(*out));
    if (text_offset) *text_offset=0;
    if (p->len>(p->art.kf8?HTML_TEXT_MAX_BYTES:MOBI_SEGMENT_MAX)) return ESP_ERR_INVALID_SIZE;
    // 只允许一个原始窗口的 CP1252 扩展与当前标签的替换 URI。/ Allow one raw window of CP1252 expansion plus the current replacement URI.
    palm_replay_t r={.p=p,.styles={.palm=true},.token={.limit=MOBI_TAG_MAX*6u+64u}};
    const char *css=NULL;
    size_t css_len=0;
    bool borrowed=false;
    esp_err_t err=ESP_OK;
    if (source_offset<p->len) {
        err=book_palm_target_add(&r.targets,(uint32_t)source_offset,PALM_TARGET_MAX);
        if (err!=ESP_OK) goto done;
    }
    err=replay(&r,PALM_COLLECT);
    if (err==ESP_OK) err=html_styles_feed(&r.styles,NULL,0);
    if (err!=ESP_OK) goto done;
    free(r.styles.window.data); r.styles.window.data=NULL;
    if (r.styles.len && p->encoding!=65001u) {
        char *s;
        err=book_mobi_decode(r.styles.saved,r.styles.len,p->encoding,&s,&r.styles.len);
        if (err!=ESP_OK) goto done;
        free(r.styles.saved); r.styles.saved=s;
    }
    if (r.targets.count) {
        sort_targets(&r.targets,p->art.kf8);
        err=replay(&r,PALM_MAP);
        if (err!=ESP_OK) goto done;
    }
    if (p->css) css=p->css(p->format,&css_len,&borrowed);
    book_palm_art_t art=p->art;
    r.sites=(re_legacy_sites_t){.image=book_palm_record_art,.art=&art,.next=r.targets.items,.end=r.targets.items,
        .icon_note=p->icon_note,.icon_ctx=p->format,
        .family=art.kf8?"kf8":"mobi",.origin=p->origin,.extent=art.kf8?0u:(uint32_t)p->len};
    const size_t target=(!anchor || (art.kf8 && !*anchor)) && source_offset<p->len?source_offset:SIZE_MAX;
    err=html_read_palm(replay_body,&r,r.styles.saved,r.styles.len,css,css_len,anchor,target,text_offset,out,&r.sites,p->output);
    if (p->output==HTML_BODY_COORDINATES) out->count=0;

done:
    if (!borrowed) free((void *)css);
    free(r.styles.window.data); free(r.styles.saved); free(r.window.data);
    free(r.targets.items); free(r.token.s);
    return err;
}

#ifndef ESP_PLATFORM
esp_err_t book_palm_fixture_read(void *ctx,esp_err_t (*sink)(void *,const uint8_t *,size_t),void *sink_ctx) {
    const book_palm_fixture_t *view=ctx;
    return view->len?sink(sink_ctx,(const uint8_t *)view->raw,view->len):ESP_OK;
}

esp_err_t book_mobi_project_validated(const char *raw,size_t len,uint32_t start,uint32_t enc,
    uint32_t first_image,uint32_t records,const char *anchor,size_t source_offset,size_t *text_offset,
    html_text_t *out,bool coordinates_only) {
    book_palm_fixture_t view={raw,len};
    const book_palm_projection_t p={.read=book_palm_fixture_read,.source=&view,.len=len,.encoding=enc,
        .origin=start,.art={first_image,records,UINT32_MAX,false},.output=coordinates_only?HTML_BODY_COORDINATES:HTML_BODY_FLOW};
    return book_palm_project(&p,anchor,source_offset,text_offset,out);
}
#endif
