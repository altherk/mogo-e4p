/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：有界 CSS 选择器编译与匹配；不承担排版或资源加载。
 * English: Bounded CSS selector compilation and matching, without layout or resource I/O.
 */
#include "re_css_selector.h"
#include "re_css_match.h"
#include <string.h>

enum { TAG = 1, ID, CLASS, ATTR, ATTR_EQ, ATTR_WORD, FIRST, LAST, PARENT, ANCESTOR, ADJACENT };

static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 'a' - 'A') : c; }
static bool ident(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
           c == '-' || c == '_' || (unsigned char)c >= 128;
}
static bool ident_start(const char *s, const char *end) {
    if (s < end && *s == '-' && ++s < end && *s == '-') return true;
    return s < end && (*s == '\\' || (ident(*s) && !(*s >= '0' && *s <= '9') && *s != '-'));
}
static int hex(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    c = lower(c);
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}
static bool append(re_sel_build_t *b, char c) {
    if (b->bytes == RE_SEL_STRINGS) return false;
    b->strings[b->bytes++] = c;
    return true;
}
static bool utf8(re_sel_build_t *b, uint32_t cp) {
    if (!cp || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) cp = 0xfffd;
    if (cp < 0x80) return append(b, (char)cp);
    unsigned bytes = cp < 0x800 ? 2 : cp < 0x10000 ? 3 : 4;
    if (!append(b, (char)((0xffu << (8u - bytes)) | (cp >> (6 * (bytes - 1)))))) return false;
    while (--bytes) if (!append(b, (char)(0x80 | ((cp >> (6 * (bytes - 1))) & 0x3f)))) return false;
    return true;
}
static bool token(const char **p, const char *end, re_sel_build_t *b, bool string, uint16_t *off) {
    const char *s = *p;
    char quote = string && s < end && (*s == '"' || *s == '\'') ? *s++ : 0;
    if (!quote && !ident_start(s, end)) return false;
    uint16_t start = b->bytes;
    while (s < end && (quote ? *s != quote : ident(*s) || *s == '\\')) {
        char c = *s++;
        if (c == '\\') {
            if (s == end) return false;
            unsigned digits = 0;
            uint32_t cp = 0;
            while (s < end && digits < 6 && hex(*s) >= 0) { cp = (cp << 4) | (unsigned)hex(*s++); ++digits; }
            if (digits) {
                if (s < end && re_css_space(*s) && *s++ == '\r' && s < end && *s == '\n') ++s;
                if (!utf8(b, cp)) return false;
                continue;
            }
            c = *s++;
            if (c == '\n' || c == '\r' || c == '\f') {
                if (!quote) return false;
                if (c == '\r' && s < end && *s == '\n') ++s;
                continue;
            }
        } else if (c == '\n' || c == '\r' || c == '\f') return false;
        if (!c || !append(b, c)) return false;
    }
    if (quote) { if (s == end || *s++ != quote) return false; }
    else if (start == b->bytes) return false;
    if (!append(b, 0)) return false;
    *off = start; *p = s;
    return true;
}
static void fold(char *s) { for (; *s; ++s) *s = lower(*s); }
static bool term(re_sel_build_t *b, unsigned op, uint16_t name, uint16_t value) {
    if (b->count == RE_SEL_TERMS) return false;
    b->terms[b->count++] = (re_sel_term_t){.name = name, .value = value, .op = (uint8_t)op};
    return true;
}
static bool attribute(const char **p, const char *end, re_sel_build_t *b) {
    uint16_t name, value = 0;
    unsigned op = ATTR;
    re_css_gap(p, end);
    if (!token(p, end, b, false, &name)) return false;
    if (*p < end && **p == '|') {
        ++*p;
        b->strings[b->bytes - 1] = ':';
        uint16_t local;
        if (!token(p, end, b, false, &local)) return false;
    }
    fold(b->strings + name);
    re_css_gap(p, end);
    if (*p < end && **p == '=') { ++*p; op = ATTR_EQ; }
    else if (end - *p >= 2 && (*p)[0] == '~' && (*p)[1] == '=') { *p += 2; op = ATTR_WORD; }
    if (op != ATTR) {
        re_css_gap(p, end);
        if (!token(p, end, b, true, &value)) return false;
        re_css_gap(p, end);
    }
    return *p < end && *(*p)++ == ']' && term(b, op, name, value);
}
static uint8_t bucket(re_css_span_t s, unsigned seed) {
    uint32_t h = seed;
    for (size_t i = 0; i < s.len; ++i) h = (h ^ (unsigned char)s.ptr[i]) * UINT32_C(16777619);
    return (uint8_t)(1 + ((h ^ (h >> 16)) % (RE_SEL_BUCKETS - 1u)));
}
uint8_t re_sel_tag_bucket(re_css_span_t n) { return bucket(n, UINT32_C(2166136261)); }
uint8_t re_sel_id_bucket(re_css_span_t n) { return bucket(n, UINT32_C(532767391)); }
uint8_t re_sel_class_bucket(re_css_span_t n) { return bucket(n, UINT32_C(1475957693)); }

bool re_sel_compile(re_css_span_t selector, re_sel_build_t *b) {
    if (!selector.len) return false;
    const char *s = selector.ptr, *end = s + selector.len;
    uint8_t starts[12], counts[12], joins[12];
    unsigned groups = 0;
    b->specificity = 0; b->bytes = 0; b->count = 0; b->bucket = 0;
    re_css_gap(&s, end);
    while (s < end && groups < sizeof(starts)) {
        uint16_t name;
        unsigned start = b->count, key = 0;
        uint8_t keyed = 0;
        bool has = false;
        if (*s == '*') { ++s; has = true; }
        else if (ident_start(s, end)) {
            if (!token(&s, end, b, false, &name) || !term(b, TAG, name, 0)) return false;
            fold(b->strings + name);
            re_css_span_t x = {b->strings + name, strlen(b->strings + name)};
            keyed = re_sel_tag_bucket(x); key = 1;
            ++b->specificity; has = true;
        }
        for (; s < end; has = true) {
            if (re_css_comment(&s, end)) { if (!has) return false; }
            else if (*s == '#' || *s == '.') {
                bool id = *s++ == '#';
                if (!token(&s, end, b, false, &name) || !term(b, id ? ID : CLASS, name, 0)) return false;
                b->specificity += id ? 0x10000u : 0x100u;
                if (key < (id ? 3u : 2u)) {
                    re_css_span_t x = {b->strings + name, strlen(b->strings + name)};
                    keyed = id ? re_sel_id_bucket(x) : re_sel_class_bucket(x); key = id ? 3u : 2u;
                }
            } else if (*s == '[') {
                ++s;
                if (!attribute(&s, end, b)) return false;
                b->specificity += 0x100u;
            } else if (*s == ':') {
                ++s;
                if (!token(&s, end, b, false, &name)) return false;
                fold(b->strings + name);
                const char *pc = b->strings + name;
                unsigned op = !strcmp(pc, "first-child") ? FIRST : !strcmp(pc, "last-child") ? LAST : 0;
                if (!op || !term(b, op, 0, 0)) return false;
                b->specificity += 0x100u;
            } else break;
        }
        if (!has) return false;
        starts[groups] = (uint8_t)start; counts[groups] = (uint8_t)(b->count - start);
        ++groups;
        bool ws = re_css_gap(&s, end);
        if (s == end) { b->bucket = keyed; break; }
        unsigned op;
        if (*s == '>' || *s == '+') { op = *s++ == '>' ? PARENT : ADJACENT; re_css_gap(&s, end); }
        else if (ws) op = ANCESTOR;
        else return false;
        if (s == end) return false;
        joins[groups - 1] = (uint8_t)op;
    }
    if (s != end || !groups || b->count + groups - 1 > RE_SEL_TERMS) return false;
    re_sel_term_t compiled[RE_SEL_TERMS];
    unsigned n = 0;
    while (groups) {
        --groups;
        for (unsigned j = 0; j < counts[groups]; ++j) compiled[n++] = b->terms[starts[groups] + j];
        if (groups) compiled[n++] = (re_sel_term_t){.op = joins[groups - 1]};
    }
    memcpy(b->terms, compiled, n * sizeof(*compiled)); b->count = (uint8_t)n;
    return true;
}
static uint32_t sibling(const re_dom_t *dom, uint32_t id, bool prev, unsigned *steps) {
    const re_node_t *n = re_dom_node(dom, id);
    for (uint32_t i = prev ? n->prev_sibling : n->next_sibling; i && *steps;) {
        --*steps;
        n = re_dom_node(dom, i);
        if (n->tag != RE_TAG_TEXT) return i;
        i = prev ? n->prev_sibling : n->next_sibling;
    }
    return 0;
}
typedef struct {
    const re_sel_term_t *terms;
    size_t count;
    const char *str;
    const re_dom_t *dom;
} selector_view_t;

static uint32_t ast_parent(const void *context,uint32_t id) {
    const selector_view_t *view=context;
    return re_dom_node(view->dom,id)->parent;
}

static uint32_t ast_previous(const void *context,uint32_t id,unsigned *steps) {
    const selector_view_t *view=context;
    return sibling(view->dom,id,true,steps);
}

static bool ast_compound(const void *context,uint32_t id,size_t start,unsigned *steps,re_css_match_next_t *next) {
    const selector_view_t *view=context;
    const re_dom_t *d=view->dom;
    const re_node_t *n=re_dom_node(d,id);
    if (!n || n->tag==RE_TAG_TEXT) return false;
    const re_sel_term_t *t=view->terms;
    const char *str=view->str;
    --*steps;
    for (size_t i=start;i<view->count && *steps;++i) {
        --*steps;
        const char *x = str + t[i].name;
        switch (t[i].op) {
        case TAG: if (strcmp(re_dom_name(d, id), x)) return false; break;
        case FIRST: if (!(n->flags & RE_NODE_FIRST_ELEMENT)) return false; break;
        case LAST:
            if ((re_dom_node(d, n->parent)->flags & RE_NODE_TAIL_OPEN) || sibling(d, id, false, steps)) return false;
            break;
        case PARENT: case ADJACENT: case ANCESTOR:
            *next=(re_css_match_next_t){.cursor=i+1,
                .relation=t[i].op==PARENT?RE_CSS_MATCH_PARENT:t[i].op==ADJACENT?RE_CSS_MATCH_ADJACENT:RE_CSS_MATCH_ANCESTOR};
            return true;
        default: {
            const char *a = re_dom_attr(d, id, t[i].op == ID ? "id" : t[i].op == CLASS ? "class" : x);
            if (!a) return false;
            if (t[i].op == ATTR_WORD || t[i].op == CLASS) {
                const char *value=t[i].op==CLASS?x:str+t[i].value;
                if (!re_css_match_word(a,strlen(a),(re_css_span_t){value,strlen(value)},false)) return false;
            } else if (t[i].op != ATTR && strcmp(a, t[i].op == ID ? x : str + t[i].value)) return false;
            break;
        }
        }
    }
    return *steps != 0;
}
bool re_sel_match(const re_sel_term_t *t, unsigned n, const char *str, const re_dom_t *d, uint32_t id) {
    const selector_view_t view={.terms=t,.count=n,.str=str,.dom=d};
    const re_css_match_ops_t ops={.context=&view,.compound=ast_compound,.parent=ast_parent,.previous=ast_previous};
    return re_css_match_chain(&ops,id,0,RE_SEL_TERMS+1u,3072);
}
