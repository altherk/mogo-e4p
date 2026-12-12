/* SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：不执行脚本、不访问文件系统路径；所有内部资源均改写为有界 kf8-<rec> 标识。
 * English: No script execution or filesystem path access; all internal resources map to bounded kf8-<rec> IDs.
 */
#include "book_kf8_markup.h"
#include "book_mobi_markup.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

bool book_kf8_parse_base32(const char *s, size_t len, uint32_t *out) {
    if (!s || !len || len > 16u || !out) return false;
    uint32_t value = 0;
    for (size_t i = 0; i < len; ++i) {
        unsigned char c = (unsigned char)s[i];
        uint32_t digit;
        if (c >= '0' && c <= '9') digit = (uint32_t)(c - '0');
        else if (c >= 'A' && c <= 'V') digit = (uint32_t)(c - 'A' + 10u);
        else if (c >= 'a' && c <= 'v') digit = (uint32_t)(c - 'a' + 10u);
        else return false;
        if (value > (UINT32_MAX - digit) / 32u) return false;
        value = value * 32u + digit;
    }
    *out = value;
    return true;
}

static bool ascii_space(unsigned char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
}

static bool has_word(const char *s, size_t len, const char *word) {
    size_t wn = strlen(word);
    size_t i = 0;
    while (i < len) {
        while (i < len && ascii_space((unsigned char)s[i])) ++i;
        size_t start = i;
        while (i < len && !ascii_space((unsigned char)s[i])) ++i;
        if (i - start == wn && !strncasecmp(s + start, word, wn)) return true;
    }
    return false;
}

static bool contains_ci(const char *s, size_t len, const char *needle) {
    size_t nn = strlen(needle);
    if (!nn || len < nn) return false;
    for (size_t i = 0; i + nn <= len; ++i) {
        if (!strncasecmp(s + i, needle, nn)) return true;
    }
    return false;
}

/* 中文：从形如 kindle:embed:0005?mime=image/jpeg 的 URI 中提取 1-based 资源号并映射 PDB 记录号。
 * English: Extract a 1-based resource index from kindle:embed:XXXX... and resolve its PDB record index. */
bool book_kf8_resolve_embed_uri(const char *uri, size_t len, uint32_t first_image,
                              uint32_t records, uint32_t boundary, uint32_t *out_rec) {
    if (len < 14u || strncasecmp(uri, "kindle:embed:", 13) != 0) return false;
    const char *p = uri + 13;
    size_t rem = len - 13u;
    size_t token_len = 0;
    while (token_len < rem && p[token_len] != '?' && p[token_len] != '#' &&
           !ascii_space((unsigned char)p[token_len])) {
        ++token_len;
    }
    uint32_t num = 0;
    if (!book_kf8_parse_base32(p, token_len, &num) || !num) return false;
    if (first_image >= records || num - 1u >= records - first_image) return false;
    uint32_t rec = first_image + (num - 1u);
    if (rec == boundary) return false;
    *out_rec = rec;
    return true;
}

/* 中文：从 kindle:flow:XXXX... 中解析流序号（>= 1）。
 * English: Parse a nonzero FDST flow index from kindle:flow:XXXX.... */
bool book_kf8_parse_flow_uri(const char *uri, size_t len, uint32_t *out_flow) {
    if (len < 13u || strncasecmp(uri, "kindle:flow:", 12) != 0) return false;
    const char *p = uri + 12;
    size_t rem = len - 12u;
    size_t token_len = 0;
    while (token_len < rem && p[token_len] != '?' && p[token_len] != '#' &&
           !ascii_space((unsigned char)p[token_len])) {
        ++token_len;
    }
    uint32_t flow = 0;
    if (!book_kf8_parse_base32(p, token_len, &flow) || !flow) return false;
    *out_flow = flow;
    return true;
}

/* 中文：解析 kindle:pos:fid:XXXX:off:YYYYYYYYYY。
 * English: Parse kindle:pos:fid:XXXX:off:YYYYYYYYYY. */
bool book_kf8_parse_pos_uri(const char *uri, size_t len, uint32_t *out_fid, uint32_t *out_off) {
    if (len < 21u || strncasecmp(uri, "kindle:pos:fid:", 15) != 0) return false;
    const char *fid_s = uri + 15;
    const char *end = uri + len;
    const char *colon = memchr(fid_s, ':', (size_t)(end - fid_s));
    if (!colon || (size_t)(end - colon) < 6u || strncasecmp(colon, ":off:", 5) != 0) return false;
    const char *off_s = colon + 5;
    size_t off_len = 0;
    while (off_s + off_len < end && off_s[off_len] != '?' && off_s[off_len] != '#' &&
           !ascii_space((unsigned char)off_s[off_len])) {
        ++off_len;
    }
    return book_kf8_parse_base32(fid_s, (size_t)(colon - fid_s), out_fid) &&
           book_kf8_parse_base32(off_s, off_len, out_off);
}

static bool css_flow(const mobi_token_t *t,uint16_t *index) {
    const char *href=NULL,*rel=NULL,*type=NULL;
    size_t href_len=0,rel_len=0,type_len=0;
    if (!book_mobi_attr(t,"href",&href,&href_len) || !href_len) return false;
    const bool is_css=(book_mobi_attr(t,"rel",&rel,&rel_len) && has_word(rel,rel_len,"stylesheet")) ||
        (book_mobi_attr(t,"type",&type,&type_len) && type_len==8u && !strncasecmp(type,"text/css",8)) ||
        contains_ci(href,href_len,"mime=text/css");
    uint32_t flow;
    if (!is_css || !book_kf8_parse_flow_uri(href,href_len,&flow) || flow>UINT16_MAX) return false;
    *index=(uint16_t)flow;
    return true;
}

esp_err_t book_kf8_rewrite_css(const char *css, size_t len, uint32_t first_image,
                               uint32_t records, uint32_t boundary,
                               char **out, size_t *out_len) {
    if (!out || !out_len) return ESP_ERR_INVALID_ARG;
    *out = NULL;
    *out_len = 0;
    if (!css || !len) return ESP_OK;
    if (len > KF8_CSS_TOTAL_MAX) return ESP_ERR_INVALID_SIZE;
    book_palm_markup_buf_t b = {0};
    char quote = 0;
    bool comment = false;
    size_t i = 0;
    while (i < len) {
        if (!quote && !comment && i + 4u <= len && !strncasecmp(css + i, "url(", 4) &&
            (!i || !(isalnum((unsigned char)css[i - 1u]) || css[i - 1u] == '_' || css[i - 1u] == '-'))) {
            size_t at = i + 4u;
            while (at < len && ascii_space((unsigned char)css[at])) ++at;
            char q = at < len && (css[at] == '\'' || css[at] == '"') ? css[at++] : 0;
            size_t start = at;
            while (at < len && (q ? css[at] != q : css[at] != ')')) ++at;
            size_t stop = at;
            if (q && at < len) ++at;
            while (at < len && ascii_space((unsigned char)css[at])) ++at;
            while (stop > start && ascii_space((unsigned char)css[stop - 1u])) --stop;
            uint32_t rec = 0;
            if (at < len && css[at] == ')' &&
                book_kf8_resolve_embed_uri(css + start, stop - start, first_image, records, boundary, &rec)) {
                char rep[48];
                int n = snprintf(rep, sizeof(rep), "url('kf8-%u')", (unsigned)rec);
                if (n <= 0 || !book_palm_markup_append(&b, rep, (size_t)n, KF8_CSS_TOTAL_MAX)) {
                    free(b.s);
                    return ESP_ERR_NO_MEM;
                }
                i = at + 1u;
                continue;
            }
        }
        char c = css[i++];
        if (!book_palm_markup_append(&b, &c, 1u, KF8_CSS_TOTAL_MAX)) {
            free(b.s);
            return ESP_ERR_NO_MEM;
        }
        if (comment) {
            if (c == '/' && i >= 2u && css[i - 2u] == '*') comment = false;
        } else if (quote) {
            if (c == '\\' && i < len) {
                char esc = css[i++];
                if (!book_palm_markup_append(&b, &esc, 1u, KF8_CSS_TOTAL_MAX)) {
                    free(b.s);
                    return ESP_ERR_NO_MEM;
                }
            } else if (c == quote) {
                quote = 0;
            }
        } else if (c == '/' && i < len && css[i] == '*') {
            comment = true;
        } else if (c == '\'' || c == '"') {
            quote = c;
        }
    }
    *out = b.s;
    *out_len = b.len;
    return ESP_OK;
}

/* 中文：在 SVG 辅助流中查找首个位图 <image xlink:href="kindle:embed:...">。
 * English: Locate the first raster <image xlink:href="kindle:embed:..."> inside an SVG flow. */
static bool svg_extract_embed(const char *svg, size_t len, uint32_t first_image,
                              uint32_t records, uint32_t boundary, uint32_t *out_rec) {
    const char *at = svg, *end = svg + len;
    while (at < end) {
        const char *lt = memchr(at, '<', (size_t)(end - at));
        if (!lt) break;
        mobi_token_t t;
        size_t used = book_mobi_token(lt, (size_t)(end - lt), true, &t);
        if (!used) break;
        at = lt + used;
        if (!t.tag || t.comment || t.closing) continue;
        if (strcmp(t.name, "image") != 0 && strcmp(t.name, "svg:image") != 0) continue;
        const char *val = NULL;
        size_t vlen = 0;
        if ((book_mobi_attr(&t, "xlink:href", &val, &vlen) ||
             book_mobi_attr(&t, "href", &val, &vlen)) &&
            book_kf8_resolve_embed_uri(val, vlen, first_image, records, boundary, out_rec)) {
            return true;
        }
    }
    return false;
}

static const kf8_chapter_frag_t *find_frag(const kf8_chapter_frag_t *frags, size_t count, uint32_t fid) {
    size_t lo = 0, hi = count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2u;
        if (frags[mid].frag_id < fid) lo = mid + 1u;
        else hi = mid;
    }
    return lo < count && frags[lo].frag_id == fid ? &frags[lo] : NULL;
}

static bool kf8_image_tag(const mobi_token_t *t) {
    return t->tag && !t->comment && !t->closing &&
        (!strcmp(t->name,"img") || !strcmp(t->name,"image") || !strcmp(t->name,"svg:image"));
}

static bool kf8_image_uri(const mobi_token_t *t,const char **value,size_t *len) {
    return book_mobi_attr(t,"src",value,len) || book_mobi_attr(t,"xlink:href",value,len) ||
           book_mobi_attr(t,"href",value,len);
}

static esp_err_t append_tag_replace_span(book_palm_markup_buf_t *out, const mobi_token_t *t, uint32_t encoding,
                                         const char *val, size_t vlen, const char *replacement) {
    size_t prefix = (size_t)(val - t->bytes);
    size_t suffix_start = prefix + vlen;
    esp_err_t err = book_palm_markup_decode(out, t->bytes, prefix, encoding);
    if (err != ESP_OK) return err;
    size_t rlen = strlen(replacement);
    if (rlen && !book_palm_markup_append(out, replacement, rlen, HTML_TEXT_MAX_BYTES)) return ESP_ERR_NO_MEM;
    return book_palm_markup_decode(out, t->bytes + suffix_start, t->len - suffix_start, encoding);
}

typedef struct {
    kf8_read_flow_fn read_flow;
    kf8_chapter_css_fn read_css;
    void *flow_ctx;
    const kf8_chapter_frag_t *frags;
    size_t frag_count,len;
    uint32_t encoding;
    book_palm_art_t art;
    uint16_t links[KF8_CSS_FLOW_MAX];
    size_t link_count;
    bool overflow,past_head;
} kf8_projection_t;

static bool local_pos(const kf8_projection_t *f,uint32_t fid,uint32_t off,uint32_t *pos) {
    const kf8_chapter_frag_t *frag=find_frag(f->frags,f->frag_count,fid);
    if (!frag || off>frag->len || frag->assembled_off>=f->len) return false;
    *pos=frag->assembled_off+off;
    if (*pos>=f->len) *pos=(uint32_t)(f->len-1u);
    return true;
}

static esp_err_t collect_kf8(void *ctx,const mobi_token_t *t,book_palm_targets_t *targets) {
    kf8_projection_t *f=ctx;
    if (t->comment) return ESP_OK;
    if (!f->past_head) {
        uint16_t index;
        if (t->closing?!strcmp(t->name,"head"):!strcmp(t->name,"body")) f->past_head=true;
        else if (!strcmp(t->name,"link") && css_flow(t,&index)) {
            if (f->link_count<KF8_CSS_FLOW_MAX) f->links[f->link_count++]=index;
            else f->overflow=true;
        }
    }
    const char *v; size_t vn;
    uint32_t fid,off,pos;
    if (!strcmp(t->name,"a") && targets->count<PALM_TARGET_MAX && book_mobi_attr(t,"href",&v,&vn) &&
        book_kf8_parse_pos_uri(v,vn,&fid,&off) && local_pos(f,fid,off,&pos))
        return book_palm_target_add(targets,pos,PALM_TARGET_MAX);
    return ESP_OK;
}

static const char *linked_css(void *ctx,size_t *len,bool *borrowed) {
    kf8_projection_t *f=ctx;
    return f->read_css(f->flow_ctx,f->links,f->link_count,f->overflow,len,borrowed);
}

static esp_err_t rewrite_kf8(void *ctx,const mobi_token_t *t,book_palm_markup_buf_t *out) {
    const kf8_projection_t *f=ctx;
    if (t->comment) return ESP_OK;
    if (!strcmp(t->name,"mbp:pagebreak"))
        return book_palm_markup_append(out,"<br/>",5u,HTML_TEXT_MAX_BYTES)?ESP_OK:ESP_ERR_NO_MEM;
    const char *v; size_t vn;
    if (kf8_image_tag(t) && kf8_image_uri(t,&v,&vn) && vn>=7u && !strncasecmp(v,"kindle:",7)) {
        uint32_t rec=0,flow;
        char rep[32]="";
        const book_palm_art_t *a=&f->art;
        bool found=book_kf8_resolve_embed_uri(v,vn,a->first,a->records,a->boundary,&rec);
        if (!found && f->read_flow && book_kf8_parse_flow_uri(v,vn,&flow)) {
            char *svg=NULL;
            size_t len=0;
            found=f->read_flow(f->flow_ctx,flow,&svg,&len,KF8_SVG_FLOW_MAX)==ESP_OK && svg &&
                svg_extract_embed(svg,len,a->first,a->records,a->boundary,&rec);
            free(svg);
        }
        if (found) snprintf(rep,sizeof(rep),"kf8-%u",(unsigned)rec);
        return append_tag_replace_span(out,t,f->encoding,v,vn,rep);
    }
    if (!strcmp(t->name,"a") && book_mobi_attr(t,"href",&v,&vn) && vn>=7u && !strncasecmp(v,"kindle:",7)) {
        uint32_t fid,off,pos;
        char rep[48]="";
        if (book_kf8_parse_pos_uri(v,vn,&fid,&off)) {
            if (local_pos(f,fid,off,&pos)) snprintf(rep,sizeof(rep),"#kf8-%u",(unsigned)pos);
            else snprintf(rep,sizeof(rep),"kf8-pos:%u:%u",(unsigned)fid,(unsigned)off);
        }
        return append_tag_replace_span(out,t,f->encoding,v,vn,rep);
    }
    return ESP_OK;
}

esp_err_t book_kf8_project(html_read_fn read,void *source,size_t len,uint32_t encoding,book_palm_art_t art,
    const kf8_chapter_frag_t *frags,size_t frag_count,kf8_read_flow_fn read_flow,void *flow_ctx,
    kf8_chapter_css_fn read_css,const char *anchor,size_t source_offset,size_t *text_offset,html_text_t *out,html_body_output_t output) {
    kf8_projection_t f={.read_flow=read_flow,.read_css=read_css,.flow_ctx=flow_ctx,.frags=frags,.frag_count=frag_count,
        .len=len,.encoding=encoding,.art=art};
    const book_palm_projection_t p={.read=read,.source=source,.len=len,.encoding=encoding,.art=art,.format=&f,
        .collect=collect_kf8,.rewrite=rewrite_kf8,.css=read_css?linked_css:NULL,.output=output};
    return book_palm_project(&p,anchor,source_offset,text_offset,out);
}

#ifndef ESP_PLATFORM
typedef struct { kf8_read_flow_fn read; void *ctx; const char *css; size_t len; } kf8_fixture_t;

static esp_err_t fixture_flow(void *ctx,uint32_t flow,char **out,size_t *len,size_t cap) {
    const kf8_fixture_t *f=ctx;
    return f->read(f->ctx,flow,out,len,cap);
}

static const char *fixture_css(void *ctx,const uint16_t *links,size_t count,bool overflow,size_t *len,bool *borrowed) {
    (void)links; (void)count; (void)overflow;
    const kf8_fixture_t *f=ctx;
    *len=f->len; *borrowed=true;
    return f->css;
}

esp_err_t book_kf8_markup(const char *raw,size_t len,uint32_t encoding,uint32_t first_image,uint32_t records,uint32_t boundary,
    const kf8_chapter_frag_t *frags,size_t frag_count,kf8_read_flow_fn read_flow,void *flow_ctx,const char *css,size_t css_len,
    const char *anchor,size_t source_offset,size_t *text_offset,html_text_t *out) {
    if (!raw && len) return ESP_ERR_INVALID_SIZE;
    book_palm_fixture_t view={raw,len};
    kf8_fixture_t f={read_flow,flow_ctx,css,css_len};
    return book_kf8_project(book_palm_fixture_read,&view,len,encoding,(book_palm_art_t){first_image,records,boundary,true},
        frags,frag_count,read_flow?fixture_flow:NULL,&f,fixture_css,anchor,source_offset,text_offset,out,HTML_BODY_FLOW);
}
#endif
