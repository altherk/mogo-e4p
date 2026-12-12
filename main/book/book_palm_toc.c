/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：保留 HTML 目录的链接、嵌套列表和无地址的分组。
 * English: Preserve HTML contents links, nested lists and groups without addresses.
 */
#include "book_palm_toc.h"
#include "../reader_engine/re_toc.h"
#include "../reader_engine/re_legacy_text.h"
#include "../reader_engine/re_css_match.h"
#include "esp_heap_caps.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define PSRAM_CAPS (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#define CAPTURE_LABEL 1u
#define CAPTURE_LINK 2u

static bool attr_is(const mobi_token_t *token, const char *name, const char *text) {
    const char *value; size_t len;
    if (!book_mobi_attr(token, name, &value, &len)) return false;
    size_t n = strlen(text);
    for (size_t i = 0; i < len;) {
        while (i < len && isspace((unsigned char)value[i])) ++i;
        size_t start = i;
        while (i < len && !isspace((unsigned char)value[i])) ++i;
        if (i - start == n && !strncasecmp(value + start, text, n)) return true;
    }
    return false;
}
bool book_palm_toc_marker(const mobi_token_t *t) {
    return t->tag && !t->closing && !strcmp(t->name, "nav") &&
        (attr_is(t, "epub:type", "toc") || attr_is(t, "role", "doc-toc") || attr_is(t, "id", "toc"));
}

static size_t frame(const book_palm_toc_t *t) {
    if (!t->lists) return 0;
    return t->lists < BOOK_PALM_TOC_STACK ? t->lists - 1u : BOOK_PALM_TOC_STACK - 1u;
}
static esp_err_t publish(book_palm_toc_t *t, book_palm_toc_target_t target,
                          book_palm_toc_emit_fn emit, void *ctx) {
    size_t i = frame(t);
    bool added = false;
    esp_err_t err = t->used ? emit(ctx, target, t->stack[i].level, t->label, t->used, &added) : ESP_OK;
    if (added) { t->stack[i].emitted = true; t->any = true; }
    t->used = 0; t->capture = 0;
    return err;
}
esp_err_t book_palm_toc_consume(book_palm_toc_t *t, const mobi_token_t *token,
                                book_palm_toc_resolve_fn resolve, book_palm_toc_emit_fn emit, void *ctx) {
    if (token->comment) return ESP_OK;
    if (!token->tag) {
        if (t->capture == CAPTURE_LABEL || t->capture == CAPTURE_LINK) {
            size_t room = sizeof(t->label) - t->used;
            size_t n = token->len < room ? token->len : room;
            while (n && n < token->len && ((uint8_t)token->bytes[n] & 0xc0) == 0x80) --n;
            memcpy(t->label + t->used, token->bytes, n); t->used += n;
        }
        return ESP_OK;
    }
    bool list = !strcmp(token->name, "ol") || !strcmp(token->name, "ul") || !strcmp(token->name, "dl");
    bool item = !strcmp(token->name, "li") || !strcmp(token->name, "dt") || !strcmp(token->name, "dd");
    bool link = !strcmp(token->name, "a");
    if (list) {
        if (token->closing) {
            if (t->lists) --t->lists;
            t->capture = 0;
        } else {
            if (t->capture == CAPTURE_LABEL) {
                esp_err_t err = publish(t, (book_palm_toc_target_t){.section = UINT32_MAX}, emit, ctx);
                if (err != ESP_OK) return err;
            }
            size_t parent = frame(t);
            uint8_t depth = t->lists ? re_toc_bound_level(t->stack[parent].level + t->stack[parent].emitted) : 0;
            if (t->lists < UINT16_MAX) ++t->lists;
            if (t->lists <= BOOK_PALM_TOC_STACK) {
                t->stack[frame(t)].level = depth;
                t->stack[frame(t)].emitted = false;
            }
        }
    } else if (item) {
        t->used = 0;
        t->capture = token->closing ? 0 : CAPTURE_LABEL;
        if (!token->closing) t->stack[frame(t)].emitted = false;
    } else if (link && !token->closing) {
        t->used = 0;
        t->capture = resolve(ctx, token, &t->target) ? CAPTURE_LINK : CAPTURE_LABEL;
    } else if (link && token->closing && t->capture == CAPTURE_LINK) {
        return publish(t, t->target, emit, ctx);
    }
    return ESP_OK;
}

// 只消费已知无输出、无属性的内联标记；不解释段落、样式、隐藏或图像。
// Consume only known non-emitting inline tags without attributes; do not interpret blocks, style, hidden text or art.
static size_t inline_label_tag(const char *tag, size_t len) {
    static const char *const names[] = {"b", "i", "em", "span", "strong", "small", "sup", "sub"};
    size_t start = len > 1 && tag[1]=='/' ? 2 : 1;
    for (size_t i=0; i<sizeof(names)/sizeof(*names); ++i) {
        size_t n = strlen(names[i]);
        if (start+n < len && tag[start+n]=='>' && !memcmp(tag+start,names[i],n)) return start+n+1;
    }
    return 0;
}

static bool simple_label(const char *text, size_t len) {
    for (size_t at = 0; at < len;) {
        const char *tag = memchr(text + at, '<', len - at);
        if (!tag) return true;
        at = (size_t)(tag - text);
        size_t n = inline_label_tag(tag,len-at);
        if (!n) return false;
        at += n;
    }
    return true;
}

// 目录只需要历史字节，不生成正文块、字体区间、锚点或图片资源表。
// Contents need historical bytes only, not body blocks, font runs, anchors or asset tables.
typedef struct { re_css_span_t selector,background; unsigned priority; } label_rule_t;
typedef struct {
    label_rule_t *rules;
    size_t used;
    bool scoped,oom;
} label_styles_t;

static bool label_decl(const char *at,const char *end,re_css_span_t *image) {
    bool accepted=false;
    re_css_property_token_t token;
    while (re_css_decl_next(&at,end,true,&token)) {
        const re_css_legacy_property_t prop=re_css_legacy_property(token.name);
        accepted|=prop!=RE_CSS_LEGACY_IGNORE;
        if (prop==RE_CSS_LEGACY_BACKGROUND) *image=token.value;
    }
    return accepted;
}

static void label_sheet(void *ctx,const char *at,const char *end) {
    label_styles_t *s=ctx;
    re_css_rule_token_t raw;
    while (!s->oom && s->used<RE_CSS_LEGACY_RULES && re_css_rule_next(&at,end,true,&raw)) {
        const char *a=raw.prefix.ptr,*b=a+raw.prefix.len;
        if (*a=='@') continue;
        re_css_span_t bg={0};
        if (!label_decl(raw.body.ptr,raw.body.ptr+raw.body.len,&bg)) continue;
        while (a<b && s->used<RE_CSS_LEGACY_RULES) {
            const char *comma=memchr(a,',',(size_t)(b-a));
            const char *stop=comma?comma:b;
            re_css_span_t selector={a,(size_t)(stop-a)};
            unsigned priority;
            bool scoped;
            if (re_css_legacy_selector(&selector,&priority,&scoped)) {
                if (!s->rules && !(s->rules=heap_caps_malloc(RE_CSS_LEGACY_RULES*sizeof(*s->rules),PSRAM_CAPS))) {
                    s->oom=true;
                    break;
                }
                s->rules[s->used++]=(label_rule_t){selector,bg,priority};
                s->scoped|=scoped;
            }
            a=comma?comma+1:b;
        }
    }
}

static bool label_attr(const char *at,const char *end,const char *name,const char **value,size_t *length) {
    return re_legacy_markup_attr(at,end,RE_MARKUP_XHTML,name,value,length);
}

static bool label_background(const label_styles_t *s,const re_css_legacy_node_t *ancestors,size_t depth,
                             const char *attrs,const char *end) {
    re_css_span_t selected={0};
    unsigned best=0;
    for (size_t i=0;i<s->used;++i) {
        const label_rule_t *r=&s->rules[i];
        if (!r->background.ptr) continue;
        const bool body=re_css_eq(r->selector,"body");
        const unsigned priority=body?0:r->priority;
        if (priority>=best && (body || re_css_legacy_match(ancestors,depth,"body",attrs,end,r->selector))) {
            selected=r->background;
            best=priority;
        }
    }
    const char *inline_css;
    size_t n;
    if (label_attr(attrs,end,"style",&inline_css,&n)) (void)label_decl(inline_css,inline_css+n,&selected);
    if (!selected.ptr) return false;
    char path[RE_LEGACY_IMAGE_PATH_MAX+1];
    return re_legacy_background_path(selected.ptr,selected.len,path);
}

typedef struct {
    re_legacy_fold_t fold;
    char *output;
    size_t cap,used,blocks,images;
    const label_styles_t *styles;
    re_css_legacy_node_t *ancestors;
} label_writer_t;

static int label_scalar(void *ctx,uint32_t cp) {
    label_writer_t *w=ctx;
    char bytes[5];
    size_t prefix;
    const size_t n=re_legacy_fold_scalar(&w->fold,w->blocks!=0,cp,bytes,&prefix);
    if (n>w->cap-w->used) return ESP_ERR_INVALID_SIZE;
    if (w->output) memcpy(w->output+w->used,bytes,n);
    w->used+=n;
    return ESP_OK;
}

static esp_err_t label_block(label_writer_t *w) {
    if (!w->fold.active) return ESP_OK;
    if (w->blocks==RE_LEGACY_BLOCK_MAX) return ESP_ERR_INVALID_SIZE;
    ++w->blocks;
    w->fold=(re_legacy_fold_t){0};
    return ESP_OK;
}

static int label_image(void *ctx,const char *path,bool decorative) {
    (void)path; (void)decorative;
    label_writer_t *w=ctx;
    if (w->images==RE_LEGACY_IMAGE_MAX) return ESP_OK;
    ++w->images;
    esp_err_t err=label_block(w);
    if (err==ESP_OK) err=label_scalar(w,0xfffc);
    return err==ESP_OK?label_block(w):err;
}

static size_t label_position(void *ctx,bool next_block) {
    const label_writer_t *w=ctx;
    return w->used+(next_block && !w->fold.active && w->blocks?1u:0u);
}
static int label_tag(void *ctx,const re_legacy_tag_event_t *tag) {
    label_writer_t *w=ctx;
    if (!tag->closing && !strcmp(tag->name,"body") && label_background(w->styles,w->ancestors,tag->depth,tag->attrs,tag->end))
        return label_image(w,NULL,false);
    return tag->block?label_block(w):ESP_OK;
}
static esp_err_t label_walk(label_writer_t *w,const char *html,size_t len,const label_styles_t *styles,
                            re_css_legacy_node_t *ancestors) {
    w->styles=styles; w->ancestors=ancestors;
    const re_legacy_scan_ops_t ops={.context=w,.frames=ancestors,.borrow_ancestor_attrs=true,.position=label_position,
        .scalar=label_scalar,.image=label_image,.tag=label_tag};
    bool malformed;
    const esp_err_t err=re_legacy_scan(html,len,&ops,&malformed);
    return malformed?ESP_ERR_INVALID_RESPONSE:err==ESP_OK?label_block(w):err;
}

static esp_err_t complex_label(const char *html,size_t len,char **out,size_t *bytes) {
    if (len>RE_LEGACY_BODY_BYTES) return ESP_ERR_INVALID_SIZE;
    label_styles_t styles={0};
    re_css_legacy_style_sheets(html,len,label_sheet,&styles);
    re_css_legacy_node_t *ancestors=NULL;
    char *text=NULL;
    esp_err_t err=ESP_ERR_NO_MEM;
    if (styles.oom) goto done;
    if (styles.scoped && !(ancestors=heap_caps_malloc(RE_CSS_LEGACY_DEPTH*sizeof(*ancestors),PSRAM_CAPS))) goto done;
    // 先计数并检查完整词法，再为标签精确分配；失败不接触输入或输出。
    // Count and validate the complete label first, then allocate exactly; leave both caller values untouched on failure.
    label_writer_t count={.cap=RE_LEGACY_BODY_BYTES};
    err=label_walk(&count,html,len,&styles,ancestors);
    if (err!=ESP_OK) goto done;
    text=heap_caps_malloc(count.used+1,PSRAM_CAPS);
    if (!text) { err=ESP_ERR_NO_MEM; goto done; }
    label_writer_t write={.output=text,.cap=count.used};
    err=label_walk(&write,html,len,&styles,ancestors);
    if (err==ESP_OK && write.used!=count.used) err=ESP_ERR_INVALID_STATE;
    if (err!=ESP_OK) goto done;
    text[count.used]=0;
    *out=text; *bytes=count.used; text=NULL;
done:
    free(text); free(ancestors); free(styles.rules);
    return err;
}

esp_err_t book_palm_toc_label(char **label, size_t *len) {
    if (!label || !*label || !len) return ESP_ERR_INVALID_ARG;
    char *text = *label;
    if (!simple_label(text, *len)) {
        // CNCX 可含真实标记；分段、隐藏内容与旧缓存中的标签仍须一致。
        // CNCX can contain real markup; preserve block breaks, hidden content and labels in old caches.
        char *projected=NULL;
        size_t bytes=0;
        esp_err_t err=complex_label(text,*len,&projected,&bytes);
        if (err != ESP_OK) return err;
        free(text);
        *label=projected;
        *len=bytes;
        return ESP_OK;
    }
    size_t used = 0;
    bool gap = false;
    for (size_t at = 0; at < *len;) {
        if (text[at]=='<') { at += inline_label_tag(text+at,*len-at); continue; }
        uint32_t cp;
        size_t span = text[at] == '&' ? re_legacy_entity(text + at, *len - at, &cp) : 0;
        const bool reference = span != 0;
        if (!span) span = re_utf8_read_nonzero(text + at, *len - at, &cp);
        if (!span) return ESP_ERR_INVALID_RESPONSE;
        if (cp == 0xa0 || (cp < 0x80 && re_legacy_ascii_space((unsigned char)cp))) {
            gap = used != 0;
        } else {
            // 旧实体不扩展字节数；空白已先消耗，写端始终不越过读端。
            // Legacy references never expand in bytes; the pending gap is already consumed input.
            if (gap) text[used++] = ' ';
            if (reference) {
                char bytes[4];
                const size_t n = re_utf8_encode_scalar(cp, bytes);
                memcpy(text + used, bytes, n);
                used += n;
            } else {
                memmove(text + used, text + at, span);
                used += span;
            }
            gap = false;
        }
        at += span;
    }
    text[used] = 0;
    *len = used;
    return ESP_OK;
}
