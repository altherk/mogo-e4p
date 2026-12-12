/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：流式词法与阅读所需的 HTML 隐式树规则；不执行脚本、不解析外部实体。
 * English: Streaming tokenizer and reader-oriented HTML tree repair. Never executes scripts or resolves external entities.
 */
#include "re_html.h"
#include "re_html_entity.h"
#include "re_legacy_text.h"
#include <string.h>
#include <strings.h>

#define TOKEN_MAX 8191u
#define ATTR_COUNT_MAX 96u
#define NAME_MAX 127u
#define RAW_STYLE_LIMIT (256u * 1024u)

typedef enum { DATA, LT, TAG, DECL, COMMENT, CDATA, RAW_LT, DROP_TAG } state_t;
typedef enum { DETECT, UTF8, CP1252, UTF16LE, UTF16BE } encoding_t;
#define SLICE_SOURCE_TARGET (256u * 1024u)
#define SLICE_MEMORY_TARGET (384u * 1024u)
#define SLICE_TEXT_TARGET (48u * 1024u)
#define SLICE_BUDGET_PROBE 1024u
#define SLICE_SLOTS 4u

typedef struct {
    re_arena_t work[SLICE_SLOTS];
    unsigned current, retained, head_slot, best;
    bool keep_head;
    const re_dom_t *head;
    uint32_t index, start, wanted, delivered, last_probe;
    re_html_slice_t selected;
    re_html_slice_fn visit;
    re_html_choose_fn choose;
    const re_html_slice_input_t *input;
    void *ctx;
} slice_walk_t;
typedef struct {
    char *out;
    size_t cap, used;
    unsigned candidate, excluded;
    bool gap, clipped, found;
} heading_probe_t;
struct re_html {
    heading_probe_t *heading_probe;
    const re_doc_t *doc;
    uint32_t palm_start,palm_end;
    re_dom_t *dom;
    slice_walk_t *slices;
    esp_err_t error;
    bool done, plain, cr, ref_active, ref_number;
    re_markup_tag_scan_t tag;
    encoding_t encoding;
    state_t state;
    re_tag_t raw;
    unsigned depth, nesting, trail;
    uint32_t stack[RE_DOM_MAX_DEPTH + 1u];
    uint32_t input, utf_start, mark, text_at, ref_at, ref_value;
    uint32_t utf_value;
    unsigned utf_need, utf_first_min, utf_first_max, byte_count, start_n;
    uint8_t start[4], byte;
    uint16_t high;
    uint32_t high_at;
    unsigned ref_base;
    size_t tok_n, text_n, ref_n;
    char token[TOKEN_MAX + 1u], decoded[RE_DOM_STRING_MAX], text[RE_HTML_TEXT_CHUNK], ref[36];
};

static bool space(uint32_t c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }
static unsigned lower(uint32_t c) { return c >= 'A' && c <= 'Z' ? c + 32u : c; }
static bool letter(uint32_t c) { c = lower(c); return c >= 'a' && c <= 'z'; }
static bool alnum(uint32_t c) { return letter(c) || (c >= '0' && c <= '9'); }
static bool name_char(uint32_t c) { return alnum(c) || c == '-' || c == '_' || c == ':' || c == '.'; }
static bool eq(const char *p, size_t n, const char *s) { return strlen(s) == n && !memcmp(p, s, n); }
static bool word_case(const char *s, const char *wanted, bool fold) {
    size_t n = strlen(wanted);
    if (!s) return false;
    while (*s) {
        while (space((uint8_t)*s)) ++s;
        const char *a = s;
        while (*s && !space((uint8_t)*s)) ++s;
        if ((size_t)(s - a) == n && !(fold ? strncasecmp(a, wanted, n) : memcmp(a, wanted, n))) return true;
    }
    return false;
}
static bool word(const char *s, const char *wanted) { return word_case(s, wanted, false); }
static uint32_t parent(const re_html_t *p) { return p->stack[p->depth]; }
static re_tag_t top(const re_html_t *p) { return (re_tag_t)re_dom_node(p->dom, parent(p))->tag; }
static void failure(re_html_t *p, esp_err_t error) { if (p->error == ESP_OK) p->error = error; }
static void close_text(re_html_t *p) {
    if (p->text_n && p->error == ESP_OK)
        failure(p, re_dom_add_text(p->dom, parent(p), p->text, p->text_n, p->text_at, NULL));
    p->text_n = 0;
}
// 一个字符引用可展开为两个 UTF-8 字符；截断只发生在字符边界。
// An entity can expand into two UTF-8 scalars; truncate only between scalars.
static void heading_text(heading_probe_t *h, const char *s, size_t n) {
    if (!h->candidate || h->excluded || h->clipped) return;
    for (size_t i = 0; i < n;) {
        unsigned c = (uint8_t)s[i];
        size_t bytes = c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
        if (space(c) || (c == 0xc2 && (uint8_t)s[i + 1] == 0xa0)) h->gap = h->used != 0;
        else {
            if (bytes + h->gap >= h->cap - h->used) { h->clipped = true; return; }
            if (h->gap) h->out[h->used++] = ' ';
            memcpy(h->out + h->used, s + i, bytes);
            h->used += bytes;
            h->gap = false;
        }
        i += bytes;
    }
}
static void append_text(re_html_t *p, const char *s, size_t n, uint32_t at) {
    if (p->raw == RE_TAG_SCRIPT || p->error != ESP_OK) return;
    if (p->heading_probe) { heading_text(p->heading_probe, s, n); return; }
    if (n > RE_HTML_TEXT_CHUNK - p->text_n) close_text(p);
    if (!p->text_n) p->text_at = at;
    memcpy(p->text + p->text_n, s, n);
    p->text_n += n;
}
static void literal(re_html_t *p, uint32_t cp, uint32_t at) {
    char text[4]; size_t n = re_utf8_encode_scalar(cp, text);
    append_text(p, text, n, at);
}
static bool refs_enabled(const re_html_t *p) { return !p->plain && p->raw != RE_TAG_STYLE && p->raw != RE_TAG_SCRIPT; }
static int hex(uint32_t c) {
    if (c >= '0' && c <= '9') return (int)(c - '0');
    c = lower(c);
    return c >= 'a' && c <= 'f' ? (int)(c - 'a' + 10u) : -1;
}
static void ref_flush(re_html_t *p) {
    if (!p->ref_active) return;
    if (p->ref_number) literal(p, re_html_numeric_value(p->ref_value), p->ref_at);
    else {
        char out[8]; size_t n;
        size_t read = re_html_entity(p->ref, p->ref_n, false, out, &n);
        if (read) append_text(p, out, n, p->ref_at);
        else literal(p, '&', p->ref_at);
        uint32_t unit = p->encoding == UTF16BE || p->encoding == UTF16LE ? 2u : 1u;
        for (size_t i = read; i < p->ref_n; ++i)
            literal(p, (uint8_t)p->ref[i], p->ref_at + unit * ((uint32_t)i + 1u));
    }
    p->ref_active = p->ref_number = false;
    p->ref_n = 0;
}
static void text_cp(re_html_t *p, uint32_t c, uint32_t off) {
    if (p->ref_active) {
        if (p->ref_number) {
            int n = hex(c);
            if (n >= 0 && (unsigned)n < p->ref_base) {
                if (p->ref_value <= 0x10ffffu) p->ref_value = p->ref_value * p->ref_base + (unsigned)n;
                return;
            }
            ref_flush(p);
            if (c == ';') return;
        } else if (p->ref_n && p->ref[0] == '#') {
            bool first = p->ref_n == 1u;
            if (first && lower(c) == 'x') { p->ref[p->ref_n++] = 'x'; return; }
            unsigned base = first ? 10u : 16u;
            int n = hex(c);
            if (n >= 0 && (unsigned)n < base) {
                p->ref_number = true; p->ref_base = base; p->ref_value = (unsigned)n; return;
            }
            ref_flush(p);
        } else if (!p->ref_n && c == '#') { p->ref[p->ref_n++] = '#'; return; }
        else if (c == ';') { p->ref[p->ref_n++] = ';'; ref_flush(p); return; }
        else if (alnum(c) && p->ref_n < 31u) { p->ref[p->ref_n++] = (char)c; return; }
        else ref_flush(p);
    }
    if (c == '&' && refs_enabled(p)) { p->ref_active = true; p->ref_at = off; }
    else literal(p, c, off);
}

/* ---- 容错树构造 / Tolerant tree construction ---- */
static bool heading(re_tag_t t) { return t >= RE_TAG_H1 && t <= RE_TAG_H6; }
static bool cell(re_tag_t t) { return t == RE_TAG_TD || t == RE_TAG_TH; }
static bool rowgroup(re_tag_t t) { return t == RE_TAG_TBODY || t == RE_TAG_THEAD || t == RE_TAG_TFOOT; }
static bool void_tag(re_tag_t t) {
    switch (t) {
    case RE_TAG_AREA: case RE_TAG_BASE: case RE_TAG_BR: case RE_TAG_COL: case RE_TAG_EMBED:
    case RE_TAG_HR: case RE_TAG_IMG: case RE_TAG_INPUT: case RE_TAG_LINK: case RE_TAG_META:
    case RE_TAG_PARAM: case RE_TAG_SOURCE: case RE_TAG_TRACK: case RE_TAG_WBR: case RE_TAG_PAGEBREAK: return true;
    default: return false;
    }
}
static bool closes_p(re_tag_t t) {
    if (heading(t)) return true;
    switch (t) {
    case RE_TAG_P: case RE_TAG_DIV: case RE_TAG_ADDRESS: case RE_TAG_ARTICLE: case RE_TAG_ASIDE:
    case RE_TAG_BLOCKQUOTE: case RE_TAG_DL: case RE_TAG_DT: case RE_TAG_DD: case RE_TAG_FIGURE: case RE_TAG_FIGCAPTION:
    case RE_TAG_FOOTER: case RE_TAG_HEADER: case RE_TAG_HR: case RE_TAG_LI: case RE_TAG_MAIN: case RE_TAG_NAV:
    case RE_TAG_OL: case RE_TAG_PRE: case RE_TAG_SECTION: case RE_TAG_TABLE: case RE_TAG_UL: case RE_TAG_CENTER:
    case RE_TAG_PAGEBREAK: return true;
    default: return false;
    }
}
static re_tag_t stack_tag(const re_html_t *p, unsigned i) { return (re_tag_t)re_dom_node(p->dom, p->stack[i])->tag; }
static void heading_unwind(heading_probe_t *h, unsigned depth) {
    if (h->candidate > depth) h->candidate = 0;
    if (h->excluded > depth) h->excluded = 0;
}
static void pop_matching(re_html_t *p, re_tag_t t, const char *name, size_t n) {
    for (unsigned i = p->depth; i; --i) {
        re_tag_t tag = stack_tag(p, i);
        if (tag == t && (tag != RE_TAG_OTHER || eq(name, n, re_dom_name(p->dom, p->stack[i])))) {
            p->depth = i - 1u;
            heading_probe_t *h = p->heading_probe;
            if (h) {
                if (h->candidate == i && h->used) { h->out[h->used] = 0; h->found = true; }
                heading_unwind(h, p->depth);
            }
            if (t == p->raw) p->raw = RE_TAG_ROOT;
            return;
        }
    }
}
static void auto_close(re_html_t *p, re_tag_t incoming) {
    for (unsigned i = p->depth; i; --i) {
        re_tag_t t = stack_tag(p, i);
        if (closes_p(incoming) && t == RE_TAG_P) { p->depth = i - 1u; break; }
        if (t == RE_TAG_TABLE || cell(t) || t == RE_TAG_TEMPLATE || t == RE_TAG_BODY || t == RE_TAG_HTML) break;
    }
    if (incoming == RE_TAG_HEAD || incoming == RE_TAG_BODY || incoming == RE_TAG_HTML) return;
    for (unsigned i = p->depth; i; --i) {
        re_tag_t t = stack_tag(p, i);
        if ((incoming == RE_TAG_LI && t == RE_TAG_LI) ||
            ((incoming == RE_TAG_DT || incoming == RE_TAG_DD) && (t == RE_TAG_DT || t == RE_TAG_DD)) ||
            (heading(incoming) && heading(t)) || (incoming == RE_TAG_TR && t == RE_TAG_TR) ||
            (cell(incoming) && cell(t)) || (rowgroup(incoming) && rowgroup(t)) ||
            ((incoming == RE_TAG_RT || incoming == RE_TAG_RP) && (t == RE_TAG_RT || t == RE_TAG_RP)) ||
            ((incoming == RE_TAG_OPTION || incoming == RE_TAG_OPTGROUP) && t == RE_TAG_OPTION) ||
            (incoming == RE_TAG_OPTGROUP && t == RE_TAG_OPTGROUP) || (incoming == RE_TAG_A && t == RE_TAG_A)) {
            p->depth = i - 1u;
            if (incoming == RE_TAG_OPTGROUP && top(p) == RE_TAG_OPTGROUP) --p->depth;
            break;
        }
        if (t == RE_TAG_TABLE || t == RE_TAG_TEMPLATE || t == RE_TAG_BODY || t == RE_TAG_HTML ||
            (incoming == RE_TAG_LI && (t == RE_TAG_UL || t == RE_TAG_OL)) ||
            ((incoming == RE_TAG_DT || incoming == RE_TAG_DD) && t == RE_TAG_DL) ||
            (cell(incoming) && t == RE_TAG_TR) ||
            ((incoming == RE_TAG_RT || incoming == RE_TAG_RP) && t == RE_TAG_RUBY) ||
            ((incoming == RE_TAG_OPTION || incoming == RE_TAG_OPTGROUP) && t == RE_TAG_SELECT)) break;
    }
}
static void imply(re_html_t *p, re_tag_t t) {
    if (p->depth >= RE_DOM_MAX_DEPTH || p->error != ESP_OK) return;
    uint32_t id;
    esp_err_t err = re_dom_add_element(p->dom, parent(p), t, NULL, 0, RE_NODE_SYNTHETIC, p->mark, &id);
    if (err == ESP_OK) p->stack[++p->depth] = id;
    failure(p, err);
}
static size_t decode_attr(re_html_t *p, const char *s, size_t n) {
    size_t used = 0;
    for (size_t i = 0; i < n;) {
        char value[8]; size_t len = 0;
        size_t count = s[i] == '&' ? re_html_entity(s + i + 1u, n - i - 1u, true, value, &len) : 0;
        if (count) {
            if (len > sizeof(p->decoded) - used) return SIZE_MAX;
            memcpy(p->decoded + used, value, len); used += len; i += count + 1u;
        } else {
            if (used == sizeof(p->decoded)) return SIZE_MAX;
            p->decoded[used++] = s[i++];
        }
    }
    return used;
}
static bool attributes(re_html_t *p, uint32_t node, size_t at) {
    const char *cursor=p->token+at,*end=p->token+p->tok_n;
    unsigned count=0;
    while (p->error==ESP_OK) {
        re_markup_attr_t attr;
        re_markup_result_t result=re_markup_attr_next(&cursor,end,RE_MARKUP_HTML,&attr);
        if (result!=RE_MARKUP_ATTR) return result==RE_MARKUP_SELF_CLOSE;
        if (attr.name_len>NAME_MAX || count++>=ATTR_COUNT_MAX) continue;
        char *name=p->token+(attr.name-p->token);
        for (size_t i=0;i<attr.name_len;++i) name[i]=(char)lower((uint8_t)name[i]);
        size_t decoded=decode_attr(p,attr.value,attr.value_len);
        if (decoded!=SIZE_MAX) failure(p,re_dom_set_attr(p->dom,node,name,attr.name_len,p->decoded,decoded));
    }
    return false;
}
// 目录、版权等非正文题头沿用 EPUB 的显式标记；不扫描文件名或标题字面量。
// Match explicit auxiliary markers (contents, copyright, etc.); never guess from filenames or title text.
static bool heading_excluded(const re_dom_t *dom, uint32_t node, re_tag_t t, uint16_t flags) {
    if (flags & RE_NODE_HIDDEN || t == RE_TAG_NAV || t == RE_TAG_ASIDE) return true;
    static const char *const attrs[] = {"epub:type", "type", "role", "id", "class"};
    static const char *const markers[] = {"toc", "contents", "doc-toc", "copyright", "doc-copyright",
        "titlepage", "cover", "frontmatter", "colophon", "imprint", "dedication", "abstract", "footnote", "doc-footnote"};
    for (size_t a = 0; a < sizeof(attrs) / sizeof(*attrs); ++a) {
        const char *value = re_dom_attr(dom, node, attrs[a]);
        if (value) for (size_t m = 0; m < sizeof(markers) / sizeof(*markers); ++m)
            if (word_case(value, markers[m], true)) return true;
    }
    return false;
}
static bool heading_separator(re_tag_t t) {
    return t == RE_TAG_BR || t == RE_TAG_HR || t == RE_TAG_IMG || t == RE_TAG_IMAGE ||
           t == RE_TAG_P || t == RE_TAG_DIV || t == RE_TAG_LI ||
           t == RE_TAG_TR || t == RE_TAG_BLOCKQUOTE;
}
// 图号和书位只允许各自的单一原始属性；合并展示属性会改变历史兼容含义。
// Palm art and positions admit only their sole raw attribute; mixing authored attributes changes legacy meaning.
static bool palm_attribute(const char *at,size_t len,const char *name,bool slash,re_markup_attr_t *attr) {
    const char *end=at+len;
    while (at<end && space((uint8_t)*at)) ++at;
    const char *first=at;
    if (re_markup_attr_next(&at,end,RE_MARKUP_PALM,attr)!=RE_MARKUP_ATTR ||
        attr->name!=first || !eq(first,attr->name_len,name)) return false;
    while (at<end && space((uint8_t)*at)) ++at;
    return at==end || (slash && at+1==end && *at=='/');
}
bool re_html_filepos(const char *attrs,size_t len,uint32_t *offset) {
    re_markup_attr_t attr;
    return palm_attribute(attrs,len,"filepos",false,&attr) && re_legacy_palm_number(attr.value,attr.value_len,offset);
}
int re_html_image_record(const re_doc_t *doc,const char *at,size_t len,char *uri) {
    re_markup_attr_t attr;
    if (!doc || doc->hybrid || !doc->ops->image_record || !palm_attribute(at,len,"recindex",true,&attr)) return -1;
    const int record=doc->ops->image_record(doc->state,attr.value,attr.value_len);
    if (record>=0) re_legacy_mobi_image_uri(uri,(unsigned)record);
    return record;
}
static bool record_image(re_html_t *p,uint32_t node,size_t at) {
    char uri[RE_LEGACY_RECORD_URI_CAP];
    if (re_html_image_record(p->doc,p->token+at,p->tok_n-at,uri)<0) return false;
    failure(p,re_dom_set_attr(p->dom,node,"src",3,uri,strlen(uri)));
    return true;
}

static bool record_link(re_html_t *p,uint32_t node,size_t at) {
    uint32_t absolute;
    if (!re_html_filepos(p->token+at,p->tok_n-at,&absolute)) return false;
    char uri[RE_LEGACY_MOBI_LINK_CAP];
    const size_t n=re_legacy_mobi_link_uri(uri,absolute,absolute>=p->palm_start && absolute<p->palm_end);
    failure(p,re_dom_set_attr(p->dom,node,"href",4,uri,n));
    failure(p,re_dom_add_flags(p->dom,node,RE_NODE_PALM_POSITION));
    return true;
}

static void tag_done(re_html_t *p) {
    char *s = p->token;
    bool close = p->tok_n && *s == '/';
    size_t start = close, at = start;
    while (at < p->tok_n && name_char((uint8_t)s[at])) { s[at] = (char)lower((uint8_t)s[at]); ++at; }
    size_t count = at - start;
    if (!count || count > NAME_MAX) return;
    re_tag_t t = re_dom_tag(s + start, count);
    if (p->raw != RE_TAG_ROOT && (!close || t != p->raw)) return;
    ref_flush(p); close_text(p);
    heading_probe_t *h = p->heading_probe;
    if (close) {
        if (h && h->candidate && !h->excluded && heading_separator(t)) h->gap = h->used != 0;
        pop_matching(p, t, s + start, count);
        return;
    }
    if (t != RE_TAG_TITLE && t != RE_TAG_STYLE && t != RE_TAG_SCRIPT && t != RE_TAG_META &&
        t != RE_TAG_LINK && t != RE_TAG_BASE && t != RE_TAG_TEMPLATE && top(p) == RE_TAG_HEAD) --p->depth;
    auto_close(p, t);
    if (h) heading_unwind(h, p->depth);
    if ((t == RE_TAG_TR || cell(t)) && top(p) == RE_TAG_TABLE) imply(p, RE_TAG_TBODY);
    if (cell(t) && rowgroup(top(p))) imply(p, RE_TAG_TR);
    if (p->error != ESP_OK) return;
    uint32_t node;
    uint16_t flags = t == RE_TAG_HEAD || t == RE_TAG_SCRIPT || t == RE_TAG_STYLE || t == RE_TAG_TITLE ||
                     t == RE_TAG_TEMPLATE ? RE_NODE_HIDDEN : 0;
    esp_err_t error = re_dom_add_element(p->dom, parent(p), t, s, count, flags, p->mark, &node);
    failure(p, error);
    if (error != ESP_OK) return;
    bool self=false;
    if (!(t==RE_TAG_A && p->palm_end && record_link(p,node,at)))
        self=(t==RE_TAG_IMG && p->doc && record_image(p,node,at)) || attributes(p,node,at);
    if (re_dom_attr(p->dom, node, "hidden")) flags |= RE_NODE_HIDDEN;
    const char *classes = re_dom_attr(p->dom, node, "class");
    if (word(re_dom_attr(p->dom, node, "epub:type"), "noteref") ||
        word(re_dom_attr(p->dom, node, "role"), "doc-noteref") || word(classes, "noteref") ||
        word(classes, "duokan-footnote") || word(classes, "calibre_footnote")) flags |= RE_NODE_NOTEREF;
    if (flags) failure(p, re_dom_add_flags(p->dom, node, flags));
    bool exclude = h && !h->excluded && heading_excluded(p->dom, node, t, flags);
    if (h && h->candidate && !h->excluded && !exclude && heading_separator(t)) h->gap = h->used != 0;
    if (!self && !void_tag(t) && p->depth < RE_DOM_MAX_DEPTH) {
        p->stack[++p->depth] = node;
        if (exclude) h->excluded = p->depth;
        if (h && !h->excluded && t >= RE_TAG_H1 && t <= RE_TAG_H3) {
            h->candidate = p->depth;
            h->used = 0;
            h->gap = h->clipped = false;
        }
        if (t == RE_TAG_SCRIPT || t == RE_TAG_STYLE || t == RE_TAG_TITLE || t == RE_TAG_TEXTAREA) p->raw = t;
    }
}

/* ---- 字节流词法 / Stream tokenizer ---- */
static void token_cp(re_html_t *p, uint32_t c) {
    char bytes[4]; size_t n = re_utf8_encode_scalar(c, bytes);
    if (n > TOKEN_MAX - p->tok_n) { p->tok_n = 0; p->state = DROP_TAG; return; }
    memcpy(p->token + p->tok_n, bytes, n); p->tok_n += n;
}
static void after_lt(re_html_t *p, uint32_t off) {
    p->mark = off; p->tok_n = p->nesting = p->trail = 0;
    p->tag=(re_markup_tag_scan_t){0};
    p->state = p->raw != RE_TAG_ROOT ? RAW_LT : LT;
}
static void scanner(re_html_t *p, uint32_t c, uint32_t off) {
    if (p->plain) { literal(p, c, off); return; }
    if (p->cr && c == '\n') { p->cr = false; return; }
    p->cr = c == '\r';
    if (p->cr) c = '\n';
again:
    switch (p->state) {
    case DATA:
        if (c == '<') { ref_flush(p); after_lt(p, off); }
        else text_cp(p, c, off);
        return;
    case LT:
        if (!p->tok_n && c == '!') { token_cp(p, c); p->state = DECL; return; }
        if (!p->tok_n && c == '?') { p->state = DECL; token_cp(p, c); return; }
        if (!p->tok_n && c == '/') { token_cp(p, c); return; }
        if (letter(c)) { token_cp(p, c); p->state = TAG; return; }
        p->state = DATA;
        if (p->tok_n && c == '>') return;
        literal(p, '<', p->mark);
        if (p->tok_n) literal(p, '/', p->mark);
        goto again;
    case RAW_LT: {
        const char *name = re_dom_name(p->dom, parent(p));
        size_t n = strlen(name);
        if ((!p->tok_n && c == '/') || (p->tok_n && p->tok_n <= n && lower(c) == (uint8_t)name[p->tok_n - 1u])) {
            token_cp(p, c); return;
        }
        if (p->tok_n == n + 1u && (space(c) || c == '/' || c == '>')) { p->state = TAG; goto again; }
        literal(p, '<', p->mark);
        for (size_t i = 0; i < p->tok_n; ++i) literal(p, (uint8_t)p->token[i], p->mark);
        p->state = DATA; goto again;
    }
    case TAG: {
        re_markup_tag_event_t event=re_markup_tag_feed(&p->tag,c,true);
        if (event!=RE_MARKUP_TAG_BODY) {
            tag_done(p); p->state=DATA;
            if (event==RE_MARKUP_TAG_RESTART) goto again;
        } else token_cp(p,c);
        return;
    }
    case DROP_TAG:
        if (c == '<' || c == '>') { p->state = DATA; if (c == '<') goto again; }
        return;
    case DECL:
        if (p->tag.quote) { if (p->tag.quote == c) p->tag.quote = 0; return; }
        if (c == '"' || c == '\'') { p->tag.quote = c; return; }
        if (p->tok_n < 8u) {
            token_cp(p, c);
            if (eq(p->token, p->tok_n, "!--")) { p->state = COMMENT; p->trail = 2u; return; }
            if (eq(p->token, p->tok_n, "![CDATA[")) { p->state = CDATA; p->trail = 0; return; }
        }
        if (c == '[') ++p->nesting;
        if (c == ']' && p->nesting) --p->nesting;
        if (c == '>' && !p->nesting) p->state = DATA;
        return;
    case COMMENT:
        if (re_markup_comment_feed(&p->trail,c,true)) p->state=DATA;
        return;
    case CDATA:
        if (c == ']') {
            if (p->trail < 2u) ++p->trail;
            else literal(p, ']', off);
            return;
        }
        if (c == '>' && p->trail == 2u) { p->trail = 0; p->state = DATA; return; }
        for (; p->trail; --p->trail) literal(p, ']', off);
        literal(p, c, off); return;
    }
}

/* ---- Unicode 与公开入口 / Unicode and public entry points ---- */
static void scalar(re_html_t *p, uint32_t c, uint32_t src) {
    if (!p->plain && !src && c == 0xfeffu) return;
    scanner(p, c ? c : 0xfffdu, src);
}
static void decode(re_html_t *p, uint8_t b, uint32_t off) {
    if (p->encoding == CP1252) { scalar(p, re_html_cp1252(b), off); return; }
    if (p->encoding == UTF16BE || p->encoding == UTF16LE) {
        if (!p->byte_count) { p->byte_count = 1; p->byte = b; return; }
        p->byte_count = 0;
        uint16_t unit = p->encoding == UTF16LE ? (uint16_t)(p->byte | (uint16_t)b << 8u) : (uint16_t)(b | (uint16_t)p->byte << 8u);
        if (p->high) {
            uint16_t high = p->high; p->high = 0;
            if (unit >= 0xdc00u && unit <= 0xdfffu) { scalar(p, 0x10000u + ((uint32_t)(high - 0xd800u) << 10u) + (unit - 0xdc00u), p->high_at); return; }
            scalar(p, 0xfffdu, p->high_at);
        }
        if (unit >= 0xd800u && unit <= 0xdbffu) { p->high = unit; p->high_at = off - 1u; return; }
        scalar(p, unit >= 0xdc00u && unit <= 0xdfffu ? 0xfffdu : unit, off - 1u); return;
    }
    if (p->utf_need) {
        if (b >= p->utf_first_min && b <= p->utf_first_max) {
            p->utf_value = (p->utf_value << 6u) | (b & 63u);
            p->utf_first_min = 0x80u; p->utf_first_max = 0xbfu;
            if (!--p->utf_need) scalar(p, p->utf_value, p->utf_start);
            return;
        }
        p->utf_need = 0; scalar(p, 0xfffdu, p->utf_start);
    }
    if (b < 0x80u) { scalar(p, b, off); return; }
    p->utf_start = off; p->utf_first_min = 0x80u; p->utf_first_max = 0xbfu;
    if (b >= 0xc2u && b <= 0xdfu) { p->utf_need = 1u; p->utf_value = b & 31u; }
    else if (b >= 0xe0u && b <= 0xefu) {
        p->utf_need = 2u; p->utf_value = b & 15u;
        if (b == 0xe0u) p->utf_first_min = 0xa0u;
        if (b == 0xedu) p->utf_first_max = 0x9fu;
    } else if (b >= 0xf0u && b <= 0xf4u) {
        p->utf_need = 3u; p->utf_value = b & 7u;
        if (b == 0xf0u) p->utf_first_min = 0x90u;
        if (b == 0xf4u) p->utf_first_max = 0x8fu;
    } else scalar(p, 0xfffdu, off);
}
static void detect(re_html_t *p) {
    const uint8_t *b = p->start;
    unsigned skip = 0, n = p->start_n;
    p->encoding = UTF8;
    if (n >= 2u && b[0] == 0xfeu && b[1] == 0xffu) { p->encoding = UTF16BE; skip = 2u; }
    else if (n >= 2u && b[0] == 0xffu && b[1] == 0xfeu) { p->encoding = UTF16LE; skip = 2u; }
    else if (n >= 3u && b[0] == 0xefu && b[1] == 0xbbu && b[2] == 0xbfu) skip = 3u;
    else if (n == 4u && b[0] == 0 && b[1] == '<' && b[2] == 0 && b[3] != 0) p->encoding = UTF16BE;
    else if (n == 4u && b[0] == '<' && b[1] == 0 && b[2] != 0 && b[3] == 0) p->encoding = UTF16LE;
    for (unsigned i = skip; i < n && p->error == ESP_OK; ++i) decode(p, b[i], i);
}
/* ---- 有界大章切片 / Bounded large-fragment slices ---- */
static esp_err_t deliver(re_html_t *p) {
    slice_walk_t *s = p->slices;
    esp_err_t err = re_dom_seal(p->dom);
    if (err != ESP_OK) return err;
    re_html_slice_t slice = {.dom = p->dom, .index = s->index,
                             .source_start = s->start, .source_end = p->input};
    ++s->delivered;
    if (s->visit) return s->visit(s->ctx, &slice);
    if (s->keep_head && !s->index) {
        // 无作者样式的首片不常驻，普通纯文字大章保留原来的峰值。 / Do not pin a text-only head that has no author styles.
        for (uint32_t id=1;id<re_dom_count(p->dom);++id) {
            const re_node_t *node=re_dom_node(p->dom,id);
            if (!(node->flags&RE_NODE_TAIL_OPEN) && (node->tag==RE_TAG_STYLE || node->tag==RE_TAG_LINK)) {
                s->head_slot=s->current;s->head=p->dom;
                break;
            }
        }
    }
    unsigned score = s->choose ? s->choose(s->ctx, &slice) : s->wanted == s->index;
    if (score > s->best) {
        if (s->retained < SLICE_SLOTS && s->retained!=s->head_slot) re_arena_reset(&s->work[s->retained]);
        s->best = score;
        s->retained = s->current;
        s->selected = slice;
    }
    return ESP_OK;
}
static esp_err_t continued_tree(re_html_t *p) {
    slice_walk_t *s = p->slices;
    const re_dom_t *old = p->dom;
    unsigned to = 0;
    while (to==s->current || to==s->retained || to==s->head_slot) ++to;
    re_dom_t *next = re_dom_create(&s->work[to]);
    if (!next) return ESP_ERR_NO_MEM;
    if (!re_dom_set_slice(next, re_dom_text_bytes(old))) return ESP_ERR_INVALID_SIZE;
    uint32_t ids[RE_DOM_MAX_DEPTH + 1u] = {0};
    for (unsigned i = 1; i <= p->depth; ++i) {
        uint32_t prev = p->stack[i];
        const re_node_t *n = re_dom_node(old, prev);
        const char *name = re_dom_name(old, prev);
        uint32_t ord = re_dom_ordinal(old, prev);
        if (!ord || !re_dom_set_children_seen(next, ids[i - 1u], ord - 1u, false)) return ESP_ERR_INVALID_SIZE;
        esp_err_t err = re_dom_add_element(next, ids[i - 1u], (re_tag_t)n->tag, name, strlen(name),
            (uint16_t)((n->flags & ~RE_NODE_TAIL_OPEN) | RE_NODE_CONTINUED), re_dom_source(old, prev), &ids[i]);
        if (err != ESP_OK) return err;
        uint32_t cursor = n->text_off;
        re_dom_attr_t attr;
        while (re_dom_attr_next(old, &cursor, &attr)) {
            err = re_dom_set_attr(next, ids[i], attr.name, strlen(attr.name), attr.value, strlen(attr.value));
            if (err != ESP_OK) return err;
        }
    }
    for (unsigned i = 0; i <= p->depth; ++i) {
        uint32_t prev = p->stack[i];
        if (!re_dom_set_children_seen(next, ids[i], re_dom_children_seen(old, prev),
                                       (re_dom_node(old, prev)->flags & RE_NODE_SAW_ELEMENT) != 0)) return ESP_ERR_INVALID_SIZE;
    }
    memcpy(p->stack, ids, (p->depth + 1u) * sizeof(*ids));
    p->dom = next;
    if (s->current!=s->retained && s->current!=s->head_slot) re_arena_reset(&s->work[s->current]);
    s->current = to;
    s->start = s->last_probe = p->input;
    ++s->index;
    return ESP_OK;
}
static void maybe_slice(re_html_t *p) {
    slice_walk_t *s = p->slices;
    if (p->error != ESP_OK || p->state != DATA || p->ref_active || p->utf_need || p->byte_count || p->high || p->encoding == DETECT) return;
    if (p->input - s->start < SLICE_SOURCE_TARGET && s->work[s->current].committed < SLICE_MEMORY_TARGET) {
        if (p->input - s->last_probe < SLICE_BUDGET_PROBE) return;
        s->last_probe=p->input;
        // 还要给计算样式、分页指令和选择映射留空间，不能用源字节数估算密集正文成本。
        // Reserve room for computed styles, paint and selection mapping; raw length understates dense text costs.
        if (re_dom_text_bytes(p->dom)-re_dom_text_start(p->dom)<SLICE_TEXT_TARGET) return;
    }
    // 短 <style> 完整交给 CSS 层，不让正常样式表因为恰好跨切片而消失。
    // Keep ordinary style sheets intact even when they straddle the soft slice boundary.
    if (p->raw == RE_TAG_STYLE && p->input - re_dom_source(p->dom, parent(p)) <= RAW_STYLE_LIMIT) return;
    close_text(p);
    if (p->error != ESP_OK) return;
    for (unsigned i = 0; i <= p->depth; ++i) {
        if (!re_dom_mark_open_tail(p->dom, p->stack[i])) { failure(p, ESP_ERR_INVALID_SIZE); return; }
    }
    esp_err_t err = deliver(p);
    if (err == ESP_OK) err = continued_tree(p);
    failure(p, err);
}

static void init_parser(re_html_t *p, re_fragment_kind_t kind) {
    p->plain = kind == RE_FRAGMENT_TEXT_UTF8 || kind == RE_FRAGMENT_TEXT_CP1252;
    p->encoding = kind == RE_FRAGMENT_HTML_DETECT ? DETECT :
                  kind == RE_FRAGMENT_TEXT_CP1252 || kind == RE_FRAGMENT_HTML_CP1252 ? CP1252 : UTF8;
}
re_html_t *re_html_begin(re_arena_t *arena, re_fragment_kind_t kind) {
    if ((unsigned)kind > RE_FRAGMENT_HTML_CP1252) return NULL;
    re_html_t *p = re_arena_calloc(arena, 1, sizeof(*p));
    if (!p || !(p->dom = re_dom_create(arena))) return NULL;
    init_parser(p, kind);
    return p;
}
esp_err_t re_html_feed(re_html_t *p, const uint8_t *bytes, size_t n) {
    if (!p || (!bytes && n) || p->done) return ESP_ERR_INVALID_ARG;
    if (n > UINT32_MAX - p->input) failure(p, ESP_ERR_INVALID_SIZE);
    for (size_t i = 0; i < n && p->error == ESP_OK; ++i) {
        uint32_t off = p->input++;
        if (p->encoding == DETECT) {
            p->start[p->start_n++] = bytes[i];
            if (p->start_n == sizeof(p->start)) detect(p);
        } else decode(p, bytes[i], off);
        if (p->slices) maybe_slice(p);
        if (p->heading_probe && p->heading_probe->found) break;
    }
    return p->error;
}
esp_err_t re_html_heading_prefix(const uint8_t *bytes, size_t n, char *out, size_t cap) {
    if (!out || !cap) return ESP_ERR_INVALID_ARG;
    out[0] = 0;
    if (!bytes && n) return ESP_ERR_INVALID_ARG;
    if (n > RE_HTML_HEADING_PREFIX_MAX) return ESP_ERR_INVALID_SIZE;
    if (!n) return ESP_OK;
    re_arena_t arena;
    re_arena_init(&arena, RE_ARENA_BLOCK_SMALL, 1024u * 1024u, RE_ARENA_READER_RESERVE);
    re_html_t *p = re_html_begin(&arena, RE_FRAGMENT_HTML_DETECT);
    heading_probe_t h = {.out = out, .cap = cap};
    esp_err_t err = ESP_ERR_NO_MEM;
    if (p) {
        p->heading_probe = &h;
        err = re_html_feed(p, bytes, n);
    }
    // 不调用 finish：缺少右尖括号或闭标签的前缀不能冒充完整题头。
    // Do not finish the parser: a clipped end tag or absent closing tag does not qualify.
    if (!h.found || err != ESP_OK) out[0] = 0;
    re_arena_reset(&arena);
    return err;
}
esp_err_t re_html_finish(re_html_t *p, re_dom_t **out) {
    if (!out) return ESP_ERR_INVALID_ARG;
    *out = NULL;
    if (!p || p->done) return ESP_ERR_INVALID_ARG;
    p->done = true;
    if (p->error != ESP_OK) return p->error;
    if (p->encoding == DETECT) detect(p);
    if (p->high) scalar(p, 0xfffdu, p->high_at);
    if (p->byte_count || p->utf_need) scalar(p, 0xfffdu, p->byte_count ? p->input - 1u : p->utf_start);
    if (p->state == TAG && !p->tag.quote) tag_done(p);
    if (p->state == LT || p->state == RAW_LT) {
        literal(p, '<', p->mark);
        for (size_t i = 0; i < p->tok_n; ++i) literal(p, (uint8_t)p->token[i], p->mark);
    }
    if (p->state == CDATA) for (; p->trail; --p->trail) literal(p, ']', p->input);
    ref_flush(p); close_text(p);
    if (p->error == ESP_OK) failure(p, re_dom_seal(p->dom));
    if (p->error == ESP_OK) *out = p->dom;
    return p->error;
}
static esp_err_t feed_doc(void *p, const uint8_t *bytes, size_t n) { return re_html_feed(p, bytes, n); }
static void bind_doc(re_html_t *p,const re_doc_t *doc,size_t fragment) {
    p->doc=doc->ops->image_record?doc:NULL;
    if (p->doc && doc->format==RE_DOC_MOBI6 && !doc->hybrid) {
        const re_doc_ops_t *ops=doc->ops;
        p->palm_start=ops->offset(doc->state,fragment);
        p->palm_end=fragment+1<ops->count(doc->state)?ops->offset(doc->state,fragment+1):ops->total(doc->state);
    }
}
esp_err_t re_html_load(re_arena_t *arena, const re_doc_t *doc, size_t fragment, re_dom_t **out) {
    if (!out) return ESP_ERR_INVALID_ARG;
    *out = NULL;
    if (!arena || fragment >= re_doc_count(doc)) return ESP_ERR_INVALID_ARG;
    re_html_t *p = re_html_begin(arena, re_doc_fragment_kind(doc));
    if (!p) return ESP_ERR_NO_MEM;
    bind_doc(p,doc,fragment);
    esp_err_t err = re_doc_stream_fragment(doc, fragment, feed_doc, p);
    return err == ESP_OK ? re_html_finish(p, out) : err;
}

static esp_err_t feed_observed(void *ctx,const uint8_t *bytes,size_t n) {
    re_html_t *p=ctx;
    const re_html_slice_input_t *input=p->slices->input;
    while (n) {
        const size_t take=n>2048u?2048u:n;
        esp_err_t err=input->feed(input->ctx,bytes,take);
        if (err==ESP_OK) err=re_html_feed(p,bytes,take);
        if (err!=ESP_OK) return err;
        bytes+=take; n-=take;
    }
    return ESP_OK;
}

static esp_err_t run_slices(const re_doc_t *doc, size_t fragment, slice_walk_t *slices) {
    if (fragment >= re_doc_count(doc)) return ESP_ERR_INVALID_ARG;
    re_fragment_kind_t kind = re_doc_fragment_kind(doc);
    if ((unsigned)kind > RE_FRAGMENT_HTML_CP1252) return ESP_ERR_INVALID_ARG;
    re_arena_t scratch;
    slices->retained=slices->head_slot=SLICE_SLOTS;
    re_arena_init(&scratch, RE_ARENA_BLOCK_SMALL, RE_ARENA_BLOCK_SMALL, RE_ARENA_READER_RESERVE);
    for (unsigned i = 0; i < SLICE_SLOTS; ++i)
        re_arena_init(&slices->work[i], RE_ARENA_BLOCK_SMALL, RE_ARENA_CHAPTER_BUDGET, RE_ARENA_READER_RESERVE);
    re_html_t *p = re_arena_calloc(&scratch, 1, sizeof(*p));
    esp_err_t err = ESP_ERR_NO_MEM;
    if (p && (p->dom = re_dom_create(&slices->work[0]))) {
        if (!re_dom_set_slice(p->dom, 0)) err = ESP_ERR_INVALID_SIZE;
        else {
            init_parser(p, kind);
            p->slices = slices;
            bind_doc(p,doc,fragment);
            err=re_doc_stream_fragment(doc,fragment,slices->input?feed_observed:feed_doc,p);
            if (err==ESP_OK && slices->input) err=slices->input->finish(slices->input->ctx);
            if (err == ESP_OK && (slices->start != p->input || !slices->index)) {
                re_dom_t *final = NULL;
                err = re_html_finish(p, &final);
                if (err == ESP_OK) err = deliver(p);
            }
        }
    }
    re_arena_reset(&scratch);
    return err;
}
static void reset_slices(slice_walk_t *slices) {
    for (unsigned i = 0; i < SLICE_SLOTS; ++i) re_arena_reset(&slices->work[i]);
}
esp_err_t re_html_walk_observed(const re_doc_t *doc,size_t fragment,const re_html_slice_input_t *input,
    re_html_slice_fn visit,void *ctx) {
    if (!visit || (input && (!input->feed || !input->finish))) return ESP_ERR_INVALID_ARG;
    slice_walk_t slices={.visit=visit,.ctx=ctx,.input=input};
    esp_err_t err=run_slices(doc,fragment,&slices);
    reset_slices(&slices);
    return err;
}
esp_err_t re_html_walk_slices(const re_doc_t *doc,size_t fragment,re_html_slice_fn visit,void *ctx) {
    return re_html_walk_observed(doc,fragment,NULL,visit,ctx);
}
static void take_slice(re_arena_t *to,re_arena_t *from) {
    re_arena_reset(to);
    *to=*from;
    *from=(re_arena_t){0};
}
esp_err_t re_html_select_slice(const re_doc_t *doc,size_t fragment,uint32_t index,re_html_choose_fn choose,void *ctx,
    re_arena_t *storage,re_html_slice_t *out,re_arena_t *head_storage,const re_dom_t **head) {
    if (!storage || !out || (!!head_storage!=!!head) || storage==head_storage) return ESP_ERR_INVALID_ARG;
    slice_walk_t slices={.wanted=index,.choose=choose,.ctx=ctx,.keep_head=head!=NULL};
    esp_err_t err=run_slices(doc,fragment,&slices);
    if (err==ESP_OK && slices.retained>=SLICE_SLOTS) err=ESP_ERR_NOT_FOUND;
    if (err==ESP_OK) {
        take_slice(storage,&slices.work[slices.retained]);
        *out=slices.selected;
        out->count=slices.delivered;
        if (head) {
            if (slices.head_slot<SLICE_SLOTS && slices.head_slot!=slices.retained) {
                take_slice(head_storage,&slices.work[slices.head_slot]);
                *head=slices.head;
            } else {
                re_arena_reset(head_storage);
                *head=NULL;
            }
        }
    }
    reset_slices(&slices);
    return err;
}
esp_err_t re_html_read_slice(const re_doc_t *doc,size_t fragment,uint32_t index,
    re_arena_t *storage,re_html_slice_t *out) {
    return re_html_select_slice(doc,fragment,index,NULL,NULL,storage,out,NULL,NULL);
}
esp_err_t re_html_choose_slice(const re_doc_t *doc,size_t fragment,re_html_choose_fn choose,void *ctx,
    re_arena_t *storage,re_html_slice_t *out) {
    if (!choose) return ESP_ERR_INVALID_ARG;
    return re_html_select_slice(doc,fragment,0,choose,ctx,storage,out,NULL,NULL);
}

typedef struct { const char *anchor; size_t len; uint32_t offset; } exact_location_t;
static uint32_t exact_node(const re_dom_t *dom,const exact_location_t *target) {
    if (target->anchor) return re_dom_find_id(dom,target->anchor,target->len);
    return re_dom_find_source_element(dom,target->offset);
}
static unsigned exact_location_rank(void *ctx,const re_html_slice_t *slice) {
    const exact_location_t *target=ctx;
    if (!target->anchor && (target->offset<slice->source_start || target->offset>=slice->source_end)) return 0;
    uint32_t id=exact_node(slice->dom,target);
    if (!id) return 0; // 节点 0 是根，不是命中。/ Node zero is the root, not a match.
    const re_node_t *node=re_dom_node(slice->dom,id);
    return node && !(node->flags&RE_NODE_CONTINUED)?1:0;
}
esp_err_t re_html_find_slice(const re_doc_t *doc,size_t fragment,const char *anchor,uint32_t source_offset,
    re_arena_t *storage,re_html_slice_t *out,uint32_t *node) {
    if (!node || (anchor?!*anchor:source_offset==UINT32_MAX)) return ESP_ERR_INVALID_ARG;
    exact_location_t target={anchor,anchor?strlen(anchor):0,source_offset};
    esp_err_t err=re_html_choose_slice(doc,fragment,exact_location_rank,&target,storage,out);
    if (err==ESP_OK) *node=exact_node(out->dom,&target);
    return err;
}
