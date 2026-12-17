/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：读书用 CSS 规则集、级联与章级计算样式去重。
 * English: Reader stylesheet rules, cascading, and chapter-scoped computed style interning.
 */
#include "re_css_values.h"
#include <string.h>
#include <strings.h>

#define S(a,b) ((re_css_span_t){a, (size_t)((b) - (a))})
#define PX(n) RE_CSS_LENGTH(n, RE_CSS_PX)
#define EM(n) RE_CSS_FRACTION(n, RE_CSS_EM)
#define FACTOR(n) RE_CSS_FRACTION(n, RE_CSS_FACTOR)
#define STYLE_BUCKETS 1024u
#define STYLE_PAGE 32u
#define MAX_FONT_PX 256u

typedef struct rule {
    struct rule *next;
    const re_css_decl_t *decls;
    uint32_t order, specificity;
    uint8_t bucket, tests, count;
    re_sel_term_t selector[];
} rule_t;
struct re_css {
    re_arena_t *arena;
    rule_t *buckets[RE_SEL_BUCKETS];
    uint32_t count;
};
typedef struct { re_style_t style; uint32_t hash, next; } style_entry_t;
struct re_css_styles {
    re_css_prefs_t prefs;
    uint32_t node_count, used, heading;
    uint32_t *nodes;
    style_entry_t **pages;
};
typedef struct {
    re_css_t *css;
    rule_t *first, *last;
    uint32_t count;
} sheet_build_t;

re_css_t *re_css_create(re_arena_t *arena) {
    re_css_t *css = re_arena_calloc(arena, 1, sizeof(*css));
    if (css) css->arena = arena;
    return css;
}
uint32_t re_css_rule_count(const re_css_t *css) { return css ? css->count : 0; }
static esp_err_t add_rule(sheet_build_t *b, re_css_span_t sel, re_css_span_t body) {
    re_css_decl_t parsed[RE_CSS_PROP_COUNT], *decls = NULL;
    unsigned count = re_css_declarations(body, parsed);
    if (!count) return ESP_OK;
    const char *p = sel.ptr, *end = p + sel.len;
    while (p < end) {
        const char *comma = re_css_scan(p, end, ",");
        re_sel_build_t save;
        if (re_sel_compile(S(p, comma), &save)) {
            if (b->count == RE_CSS_RULE_LIMIT - b->css->count) return ESP_ERR_INVALID_SIZE;
            if (!decls) {
                decls = re_arena_alloc(b->css->arena, count * sizeof(*decls));
                if (!decls) return ESP_ERR_NO_MEM;
                memcpy(decls, parsed, count * sizeof(*decls));
            }
            size_t tests = save.count * sizeof(re_sel_term_t);
            rule_t *r = re_arena_alloc(b->css->arena, sizeof(*r) + tests + save.bytes);
            if (!r) return ESP_ERR_NO_MEM;
            *r = (rule_t){.decls = decls, .order = b->css->count + ++b->count, .specificity = save.specificity,
                          .tests = save.count, .bucket = save.bucket, .count = (uint8_t)count};
            memcpy(r->selector, save.terms, tests);
            memcpy((char *)r->selector + tests, save.strings, save.bytes);
            if (b->last) b->last->next = r;
            else b->first = r;
            b->last = r;
        }
        p = comma == end ? end : comma + 1;
    }
    return ESP_OK;
}
static bool relevant_media(re_css_span_t s) {
    const char *p = s.ptr, *end = p + s.len;
    while (p < end) {
        const char *sep = re_css_scan(p, end, ",");
        re_css_span_t word = re_css_trim(S(p, sep));
        if (re_css_eq(word, "all") || re_css_eq(word, "screen")) return true;
        p = sep == end ? end : sep + 1;
    }
    return false;
}
static esp_err_t sheet(sheet_build_t *b, const char *p, const char *end, unsigned depth) {
    re_css_rule_token_t rule;
    while (re_css_rule_next(&p,end,false,&rule)) {
        re_css_span_t key = re_css_trim(rule.prefix);
        if (key.len) {
            esp_err_t err = ESP_OK;
            if (key.ptr[0] != '@') err = add_rule(b, key, rule.body);
            else if (depth < 3 && key.len > 6 && re_css_eq((re_css_span_t){key.ptr, 6}, "@media") &&
                     re_css_space(key.ptr[6]) && relevant_media((re_css_span_t){key.ptr + 6, key.len - 6})) {
                err = sheet(b, rule.body.ptr, rule.body.ptr + rule.body.len, depth + 1);
            }
            if (err != ESP_OK) return err;
        }
    }
    return ESP_OK;
}
esp_err_t re_css_add_sheet(re_css_t *css, const char *src, size_t len) {
    if (!css || (!src && len)) return ESP_ERR_INVALID_ARG;
    if (len > RE_CSS_SHEET_LIMIT) return ESP_ERR_INVALID_SIZE;
    if (!len) return ESP_OK;
    if (len >= 3 && !memcmp(src, "\xef\xbb\xbf", 3)) { src += 3; len -= 3; }
    sheet_build_t b = {.css = css};
    re_arena_mark_t mark = re_arena_mark(css->arena);
    esp_err_t err = sheet(&b, src, src + len, 0);
    if (err != ESP_OK) { re_arena_rewind(css->arena, mark); return err; }
    for (rule_t *r = b.first; r;) {
        rule_t *next = r->next;
        r->next = css->buckets[r->bucket]; css->buckets[r->bucket] = r;
        r = next;
    }
    css->count += b.count;
    return ESP_OK;
}

/* ---- 默认书样 / User-agent book defaults ---- */

static void initial(re_style_t *s, int base, uint32_t family) {
    *s = (re_style_t){.value = {
        [RE_CSS_FONT_SIZE] = base, [RE_CSS_FONT_FAMILY] = (int32_t)family, [RE_CSS_FONT_WEIGHT] = 400,
        [RE_CSS_LIST_STYLE] = RE_CSS_DISC, [RE_CSS_BACKGROUND] = RE_CSS_GRAY_TRANSPARENT,
        [RE_CSS_MARGIN_T] = PX(0), [RE_CSS_MARGIN_R] = PX(0), [RE_CSS_MARGIN_B] = PX(0), [RE_CSS_MARGIN_L] = PX(0),
        [RE_CSS_BORDER_WIDTH_T] = PX(3), [RE_CSS_BORDER_WIDTH_R] = PX(3),
        [RE_CSS_BORDER_WIDTH_B] = PX(3), [RE_CSS_BORDER_WIDTH_L] = PX(3),
        [RE_CSS_BORDER_COLOR_T] = RE_CSS_GRAY_CURRENT, [RE_CSS_BORDER_COLOR_R] = RE_CSS_GRAY_CURRENT,
        [RE_CSS_BORDER_COLOR_B] = RE_CSS_GRAY_CURRENT, [RE_CSS_BORDER_COLOR_L] = RE_CSS_GRAY_CURRENT
    }};
}
static bool inherited(unsigned p) {
    return p <= RE_CSS_LIST_STYLE && p != RE_CSS_TEXT_DECORATION;
}
static void ua(re_style_t *s, const re_style_t *start, const re_style_t *parent, unsigned tag) {
    *s = *start;
    int32_t *v = s->value;
    if (parent) for (unsigned i = 0; i <= RE_CSS_LIST_STYLE; ++i) if (inherited(i)) v[i] = parent->value[i];
    switch (tag) {
    case RE_TAG_ROOT: case RE_TAG_HTML: case RE_TAG_BODY: case RE_TAG_DIV: case RE_TAG_SECTION:
    case RE_TAG_ARTICLE: case RE_TAG_NAV: case RE_TAG_ASIDE: case RE_TAG_MAIN: case RE_TAG_HEADER:
    case RE_TAG_FOOTER: case RE_TAG_ADDRESS: case RE_TAG_FIGURE: case RE_TAG_FIGCAPTION:
    case RE_TAG_CAPTION: case RE_TAG_DL: case RE_TAG_DT: case RE_TAG_DD: case RE_TAG_CENTER:
        v[RE_CSS_DISPLAY] = RE_CSS_BLOCK;
        if (tag == RE_TAG_CENTER || tag == RE_TAG_CAPTION) v[RE_CSS_TEXT_ALIGN] = RE_CSS_CENTER;
        if (tag == RE_TAG_DD) v[RE_CSS_MARGIN_L] = EM(128);
        if (tag == RE_TAG_ADDRESS) v[RE_CSS_FONT_ITALIC] = 1;
        break;
    case RE_TAG_P:
        v[RE_CSS_DISPLAY] = RE_CSS_BLOCK; v[RE_CSS_MARGIN_T] = v[RE_CSS_MARGIN_B] = EM(32); break;
    case RE_TAG_H1: case RE_TAG_H2: case RE_TAG_H3: case RE_TAG_H4: case RE_TAG_H5: case RE_TAG_H6: {
        static const uint8_t sizes[] = {128, 96, 77, 64, 56, 48};
        v[RE_CSS_DISPLAY] = RE_CSS_BLOCK; v[RE_CSS_FONT_SIZE] = EM(sizes[tag - RE_TAG_H1]);
        v[RE_CSS_FONT_WEIGHT] = 700; v[RE_CSS_MARGIN_T] = EM(44); v[RE_CSS_MARGIN_B] = EM(32);
        v[RE_CSS_BREAK_INSIDE] = RE_CSS_BREAK_AVOID; v[RE_CSS_BREAK_AFTER] = RE_CSS_BREAK_AVOID; break;
    }
    case RE_TAG_PRE: case RE_TAG_CODE:
        if (tag == RE_TAG_PRE) {
            v[RE_CSS_DISPLAY] = RE_CSS_BLOCK; v[RE_CSS_WHITE_SPACE] = RE_CSS_WS_PRE;
            v[RE_CSS_MARGIN_T] = v[RE_CSS_MARGIN_B] = EM(32);
        }
        v[RE_CSS_FONT_FAMILY] = (int32_t)re_css_family_key("monospace", 9); break;
    case RE_TAG_BLOCKQUOTE:
        v[RE_CSS_DISPLAY] = RE_CSS_BLOCK; v[RE_CSS_MARGIN_L] = v[RE_CSS_MARGIN_R] = EM(80);
        v[RE_CSS_MARGIN_T] = v[RE_CSS_MARGIN_B] = EM(44); break;
    case RE_TAG_UL: case RE_TAG_OL:
        v[RE_CSS_DISPLAY] = RE_CSS_BLOCK; v[RE_CSS_LIST_STYLE] = tag == RE_TAG_OL ? RE_CSS_DECIMAL : RE_CSS_DISC;
        v[RE_CSS_PADDING_L] = EM(96); v[RE_CSS_MARGIN_T] = v[RE_CSS_MARGIN_B] = EM(32); break;
    case RE_TAG_LI: v[RE_CSS_DISPLAY] = RE_CSS_LIST_ITEM; break;
    case RE_TAG_TABLE: v[RE_CSS_DISPLAY] = RE_CSS_TABLE; break;
    case RE_TAG_THEAD: case RE_TAG_TBODY: case RE_TAG_TFOOT: v[RE_CSS_DISPLAY] = RE_CSS_TABLE_GROUP; break;
    case RE_TAG_TR: v[RE_CSS_DISPLAY] = RE_CSS_TABLE_ROW; break;
    case RE_TAG_TH: case RE_TAG_TD:
        v[RE_CSS_DISPLAY] = RE_CSS_TABLE_CELL; v[RE_CSS_PADDING_T] = v[RE_CSS_PADDING_B] = EM(8);
        v[RE_CSS_PADDING_L] = v[RE_CSS_PADDING_R] = EM(16);
        if (tag == RE_TAG_TH) { v[RE_CSS_FONT_WEIGHT] = 700; v[RE_CSS_TEXT_ALIGN] = RE_CSS_CENTER; }
        break;
    case RE_TAG_B: case RE_TAG_STRONG: v[RE_CSS_FONT_WEIGHT] = 700; break;
    case RE_TAG_I: case RE_TAG_EM: v[RE_CSS_FONT_ITALIC] = 1; break;
    case RE_TAG_A: case RE_TAG_U: v[RE_CSS_TEXT_DECORATION] = RE_CSS_UNDERLINE; break;
    case RE_TAG_S: v[RE_CSS_TEXT_DECORATION] = RE_CSS_STRIKE; break;
    case RE_TAG_RT: v[RE_CSS_FONT_SIZE] = EM(32); break;
    case RE_TAG_SMALL: case RE_TAG_SUP: case RE_TAG_SUB:
        v[RE_CSS_FONT_SIZE] = EM(48);
        if (tag != RE_TAG_SMALL) v[RE_CSS_VERTICAL_ALIGN] = tag == RE_TAG_SUP ? RE_CSS_SUPER : RE_CSS_SUB;
        break;
    case RE_TAG_IMG: case RE_TAG_IMAGE:
        v[RE_CSS_DISPLAY] = RE_CSS_INLINE_BLOCK; v[RE_CSS_MAX_WIDTH] = RE_CSS_LENGTH(100, RE_CSS_PERCENT); break;
    case RE_TAG_HR:
        v[RE_CSS_DISPLAY] = RE_CSS_BLOCK; v[RE_CSS_MARGIN_T] = v[RE_CSS_MARGIN_B] = EM(32);
        v[RE_CSS_BORDER_WIDTH_T] = PX(1); v[RE_CSS_BORDER_STYLE_T] = RE_CSS_SOLID; break;
    case RE_TAG_PAGEBREAK:
        v[RE_CSS_DISPLAY] = RE_CSS_BLOCK; v[RE_CSS_BREAK_BEFORE] = RE_CSS_BREAK_ALWAYS; break;
    case RE_TAG_RP: case RE_TAG_COL: case RE_TAG_COLGROUP: case RE_TAG_META: case RE_TAG_SCRIPT:
    case RE_TAG_TITLE: case RE_TAG_STYLE: case RE_TAG_TEMPLATE: case RE_TAG_HEAD: case RE_TAG_LINK: case RE_TAG_BASE:
        v[RE_CSS_DISPLAY] = RE_CSS_NONE; break;
    default: break;
    }
}

/* ---- 级联与共享 / Cascade and interning ---- */

typedef struct { uint32_t rank; int32_t value; } winner_t;
static void apply(winner_t *w, const re_css_decl_t *d, unsigned n, uint32_t rank) {
    for (unsigned i = 0; i < n; ++i) {
        uint32_t key = rank | (d[i].important ? UINT32_C(0x80000000) : 0);
        if (key >= w[d[i].prop].rank) w[d[i].prop] = (winner_t){key, d[i].value};
    }
}
static void bucket(const re_css_t *css, const re_dom_t *dom, uint32_t id, unsigned b, winner_t *w, uint32_t *seen) {
    uint32_t bit = 1u << (b & 31u);
    if (seen[b >> 5] & bit) return;
    seen[b >> 5] |= bit;
    for (const rule_t *r = css->buckets[b]; r; r = r->next) {
        // 每个计数不超过 32，压缩为 6 位，保留最高位给 important 和 inline。
        // At most 32 of each specificity component; use six bits, leaving high bits for important and inline.
        uint32_t spec = ((r->specificity & 0x3f0000u) >> 4) | ((r->specificity & 0x3f00u) >> 2) | (r->specificity & 0x3fu);
        uint32_t rank = (spec << 12) | r->order;
        if (re_sel_match(r->selector, r->tests, (const char *)(r->selector + r->tests), dom, id)) apply(w, r->decls, r->count, rank);
    }
}
static void author(const re_css_t *css, const re_dom_t *dom, uint32_t id, winner_t *w) {
    if (css && css->count) {
        uint32_t seen[RE_SEL_BUCKETS / 32u] = {0};
        bucket(css, dom, id, 0, w, seen);
        const char *tag = re_dom_name(dom, id);
        if (*tag) bucket(css, dom, id, re_sel_tag_bucket((re_css_span_t){tag, strlen(tag)}), w, seen);
        const char *iid = re_dom_attr(dom, id, "id");
        if (iid && *iid) bucket(css, dom, id, re_sel_id_bucket((re_css_span_t){iid, strlen(iid)}), w, seen);
        const char *cls = re_dom_attr(dom, id, "class");
        while (cls && *cls) {
            while (re_css_space(*cls)) ++cls;
            const char *x = cls;
            while (*cls && !re_css_space(*cls)) ++cls;
            if (x < cls) bucket(css, dom, id, re_sel_class_bucket(S(x, cls)), w, seen);
        }
    }
    const char *inline_style = re_dom_attr(dom, id, "style");
    if (inline_style && *inline_style) {
        re_css_decl_t d[RE_CSS_PROP_COUNT];
        unsigned n = re_css_declarations((re_css_span_t){inline_style, strlen(inline_style)}, d);
        apply(w, d, n, UINT32_C(0x40000000));
    }
}
static int32_t q64(re_css_len_t n) { return (int32_t)(((int64_t)n - re_css_unit(n)) / 8); }
static int32_t em_value(int32_t n, int32_t em, int32_t rem, bool pc) {
    re_css_unit_t u = re_css_unit(n);
    if (u != RE_CSS_EM && u != RE_CSS_REM && !(pc && u == RE_CSS_PERCENT)) return n;
    int64_t q = (int64_t)q64(n) * q64(u == RE_CSS_REM ? rem : em) / (u == RE_CSS_PERCENT ? 6400 : 64);
    if (q > INT32_MAX / 8 - 1) q = INT32_MAX / 8 - 1;
    if (q < INT32_MIN / 8 + 1) q = INT32_MIN / 8 + 1;
    return RE_CSS_FRACTION(q, RE_CSS_PX);
}
// 正文字号是栅格高度，缩进与盒尺寸的 em/rem 须按实际字身等比换算，与单字宽度一致。
// Font size is raster height; scale em/rem lengths by the typographic em ratio to match glyph width.
static int32_t length_em(int32_t size, unsigned body_em, unsigned font_px) {
    if (!body_em || body_em >= font_px) return size;
    int64_t q = ((int64_t)q64(size) * body_em + font_px / 2) / font_px;
    if (q < 0) q = 0;
    if (q > INT32_MAX / 8 - 1) q = INT32_MAX / 8 - 1;
    return RE_CSS_FRACTION((int32_t)q, RE_CSS_PX);
}
static bool substantive_text(const re_dom_t *dom,uint32_t id) {
    const unsigned char *p=(const unsigned char *)re_dom_text(dom,id);
    const unsigned char *end=p+re_dom_node(dom,id)->text_len;
    while (p<end && re_css_space(*p)) ++p;
    return p<end;
}
static bool has_token(const char *s, const char *word) {
    while (s && *s) {
        while (re_css_space(*s)) ++s;
        const char *p = s;
        while (*s && !re_css_space(*s)) ++s;
        if (re_css_eq(S(p, s), word)) return true;
    }
    return false;
}
static bool has_any_token(const char *s, const char *const *words, size_t count) {
    for (size_t i = 0; i < count; ++i) if (has_token(s, words[i])) return true;
    return false;
}
static bool note_href_external(const char *href) {
    if (*href == '/' || *href == '\\') return true;
    const char *p = href;
    while (*p && *p != '/' && *p != '\\' && *p != '#' && *p != '?' && *p != ':') ++p;
    if (*p != ':') return false;
    return strncasecmp(href, "kindle:pos:fid:", 15) && strncasecmp(href, "mobi-pos:", 9) &&
           strncasecmp(href, "kf8-pos:", 8);
}
static bool note_href_target_like(const char *href, const char *filepos) {
    if (filepos && *filepos) return true;
    if (!href || !*href) return false;
    if (strchr(href, '#')) return true;
    if (!strncasecmp(href, "kindle:pos:fid:", 15) || !strncasecmp(href, "mobi-pos:", 9) ||
        !strncasecmp(href, "kf8-pos:", 8)) return true;
    const char *base = href;
    for (const char *p = href; *p && *p != '?'; ++p) if (*p == '/' || *p == '\\') base = p + 1;
    static const char *const files[] = {"notes", "note", "footnotes", "endnotes", "rearnotes", "annotations"};
    for (size_t i = 0; i < sizeof(files) / sizeof(*files); ++i) {
        size_t n = strlen(files[i]);
        if (!strncasecmp(base, files[i], n) &&
            (base[n] == '.' || base[n] == '_' || base[n] == '-' || (base[n] >= '0' && base[n] <= '9'))) return true;
    }
    return false;
}
static bool note_marker_text(const char *s, size_t n) {
    if (!n || n > 20) return false;
    if ((s[0] == '[' && s[n - 1] == ']') || (s[0] == '(' && s[n - 1] == ')')) { ++s; n -= 2; }
    else if (n >= 6 &&
             ((!memcmp(s, "\xe3\x80\x94", 3) && !memcmp(s + n - 3, "\xe3\x80\x95", 3)) ||
              (!memcmp(s, "\xe3\x80\x90", 3) && !memcmp(s + n - 3, "\xe3\x80\x91", 3)) ||
              (!memcmp(s, "\xef\xbc\x88", 3) && !memcmp(s + n - 3, "\xef\xbc\x89", 3)) ||
              (!memcmp(s, "\xef\xbc\xbb", 3) && !memcmp(s + n - 3, "\xef\xbc\xbd", 3)))) {
        s += 3; n -= 6;
    }
    if (!n) return false;
    if ((n == 1 && *s == '*') || (n == 2 && !memcmp(s, "**", 2))) return true;
    if (n == 3) {
        const unsigned char b0 = (unsigned char)s[0], b1 = (unsigned char)s[1], b2 = (unsigned char)s[2];
        if (!memcmp(s, "\xe2\x80\xa0", 3) || !memcmp(s, "\xe2\x80\xa1", 3) || !memcmp(s, "\xe2\x80\xbb", 3) ||
            (b0 == 0xe2 && b1 == 0x91 && b2 >= 0xa0 && b2 <= 0xb3) ||
            (b0 == 0xe3 && b1 == 0x89 && b2 >= 0x91 && b2 <= 0x9f) ||
            (b0 == 0xe3 && b1 == 0x8a && b2 >= 0xb1 && b2 <= 0xbf)) return true;
    }
    if (n > 3 && (!memcmp(s, "\xe6\xb3\xa8", 3) || !memcmp(s, "\xe8\xa8\xbb", 3))) { s += 3; n -= 3; }
    if (n > 4) return false;
    for (size_t i = 0; i < n; ++i) if (s[i] < '0' || s[i] > '9') return false;
    return true;
}
static bool has_script_ancestor(const re_dom_t *dom, uint32_t id) {
    for (uint32_t p = re_dom_node(dom, id)->parent; p; p = re_dom_node(dom, p)->parent) {
        unsigned t = re_dom_node(dom, p)->tag;
        if (t == RE_TAG_SUP || t == RE_TAG_SUB) return true;
        if (t == RE_TAG_P || t == RE_TAG_DIV || t == RE_TAG_LI || t == RE_TAG_BODY || t == RE_TAG_HTML) break;
    }
    return false;
}
static void note_scan_subtree(const re_dom_t *dom, uint32_t root, char *label, size_t cap,
                              size_t *label_len, bool *overflow, bool *has_text, bool *has_script) {
    uint32_t cur = root;
    unsigned left = 48;
    while (cur && left--) {
        const re_node_t *n = re_dom_node(dom, cur);
        if (cur != root && (n->tag == RE_TAG_SUP || n->tag == RE_TAG_SUB)) *has_script = true;
        if (n->tag == RE_TAG_TEXT) {
            const char *s = re_dom_text(dom, cur);
            for (const char *end = s + n->text_len; s < end; ++s) {
                if (re_css_space(*s)) continue;
                *has_text = true;
                if (*label_len + 1 < cap) label[(*label_len)++] = *s;
                else *overflow = true;
            }
        }
        if (n->first_child) cur = n->first_child;
        else {
            while (cur != root && !n->next_sibling) { cur = n->parent; n = re_dom_node(dom, cur); }
            cur = cur == root ? 0 : n->next_sibling;
        }
    }
    if (cur) *overflow = true;
    label[*label_len] = 0;
}
static bool subtree_has_visible(const re_dom_t *dom, uint32_t root, unsigned *left) {
    uint32_t cur = root;
    while (cur && *left) {
        --*left;
        const re_node_t *n = re_dom_node(dom, cur);
        if (!(n->flags & (RE_NODE_HIDDEN | RE_NODE_FLOW_MARK))) {
            if (n->tag == RE_TAG_TEXT && substantive_text(dom, cur)) return true;
            if (n->tag == RE_TAG_IMG || n->tag == RE_TAG_IMAGE || n->tag == RE_TAG_SVG) return true;
        }
        if (n->first_child && !(n->flags & RE_NODE_HIDDEN)) cur = n->first_child;
        else {
            while (cur != root && !n->next_sibling) { cur = n->parent; n = re_dom_node(dom, cur); }
            cur = cur == root ? 0 : n->next_sibling;
        }
    }
    return false;
}
static bool note_block_tag(unsigned tag) {
    return tag == RE_TAG_P || tag == RE_TAG_DIV || tag == RE_TAG_LI || tag == RE_TAG_DD || tag == RE_TAG_ASIDE ||
           tag == RE_TAG_SECTION || tag == RE_TAG_ARTICLE || tag == RE_TAG_BLOCKQUOTE || tag == RE_TAG_FIGURE ||
           tag == RE_TAG_TD || tag == RE_TAG_TH || (tag >= RE_TAG_H1 && tag <= RE_TAG_H6);
}
static bool leading_id_block_backlink(const re_dom_t *dom, uint32_t id) {
    uint32_t blk = 0;
    for (uint32_t p = re_dom_node(dom, id)->parent; p; p = re_dom_node(dom, p)->parent) {
        unsigned tag = re_dom_node(dom, p)->tag;
        if (tag == RE_TAG_BODY || tag == RE_TAG_HTML) break;
        if (note_block_tag(tag)) { blk = p; break; }
    }
    if (!blk || !(re_dom_node(dom, blk)->flags & RE_NODE_HAS_ID)) return false;
    unsigned left = 64;
    for (uint32_t cur = id; cur && cur != blk && left; cur = re_dom_node(dom, cur)->parent) {
        for (uint32_t prev = re_dom_node(dom, cur)->prev_sibling; prev && left; prev = re_dom_node(dom, prev)->prev_sibling)
            if (subtree_has_visible(dom, prev, &left)) return false;
    }
    return true;
}
static bool note_target(const re_dom_t *dom,uint32_t id) {
    static const char *const target_epub[] = {"footnote", "endnote", "rearnote"};
    static const char *const target_role[] = {"doc-footnote", "doc-endnote", "doc-rearnote"};
    return has_any_token(re_dom_attr(dom,id,"epub:type"),target_epub,sizeof(target_epub)/sizeof(*target_epub)) ||
           has_any_token(re_dom_attr(dom,id,"role"),target_role,sizeof(target_role)/sizeof(*target_role));
}
static bool note_ref_classify(const re_dom_t *dom, uint32_t id, bool *has_text_out, bool *has_script_out) {
    const re_node_t *n = dom ? re_dom_node(dom, id) : NULL;
    if (!n || n->tag != RE_TAG_A) return false;
    const char *href = re_dom_attr(dom, id, "href"), *filepos = re_dom_attr(dom, id, "filepos");
    if ((!href || !*href) && (!filepos || !*filepos)) return false;
    if (href && *href && note_href_external(href)) return false;
    if (has_token(re_dom_attr(dom, id, "role"), "doc-backlink")) return false;
    for (uint32_t p = n->parent; p; p = re_dom_node(dom, p)->parent) {
        if (re_dom_node(dom,p)->tag==RE_TAG_NAV || note_target(dom,p)) return false;
    }
    static const char *const ref_cls[] = {"noteref", "footnote", "endnote", "rearnote", "duokan-footnote", "calibre_footnote"};
    const uint32_t parent = n->parent;
    const bool semantic = (n->flags & RE_NODE_NOTEREF) ||
        has_token(re_dom_attr(dom, id, "epub:type"), "noteref") ||
        has_token(re_dom_attr(dom, id, "role"), "doc-noteref") ||
        has_any_token(re_dom_attr(dom, id, "class"), ref_cls, sizeof(ref_cls) / sizeof(*ref_cls)) ||
        (parent && ((re_dom_node(dom, parent)->flags & RE_NODE_NOTEREF) ||
                    has_token(re_dom_attr(dom, parent, "epub:type"), "noteref") ||
                    has_token(re_dom_attr(dom, parent, "role"), "doc-noteref")));
    char label[28];
    size_t label_len = 0;
    bool overflow = false, has_text = false, has_script = false;
    note_scan_subtree(dom, id, label, sizeof(label), &label_len, &overflow, &has_text, &has_script);
    if (has_text_out) *has_text_out = has_text;
    if (has_script_out) *has_script_out = has_script;
    if (semantic) return true;
    if (!note_href_target_like(href, filepos) || leading_id_block_backlink(dom, id)) return false;
    if (has_script || has_script_ancestor(dom, id)) return true;
    return !overflow && note_marker_text(label, label_len);
}
bool re_css_note_ref_link(const re_dom_t *dom, uint32_t id) {
    return note_ref_classify(dom, id, NULL, NULL);
}
static void compute_node(re_style_t *s, const re_style_t *start, const re_style_t *parent, const re_css_prefs_t *pref,
                          const re_css_t *css, const re_dom_t *d, uint32_t id, int32_t *rem) {
    const re_node_t *node = re_dom_node(d, id);
    unsigned tag = node->tag;
    if (tag == RE_TAG_TEXT) { *s = *parent; return; }
    ua(s, start, parent, (node->flags&RE_NODE_PROJECTED_PARAGRAPH)?RE_TAG_P:tag);
    int32_t *v = s->value;
    if (id && pref->book_style) {
        winner_t w[RE_CSS_PROP_COUNT] = {0};
        author(css, d, id, w);
        for (unsigned p = 0; p < RE_CSS_PROP_COUNT; ++p) if (w[p].rank) {
            int32_t x = w[p].value;
            if (x == RE_CSS_INHERIT || (x == RE_CSS_UNSET && inherited(p))) v[p] = (parent ? parent : start)->value[p];
            else if (x == RE_CSS_INITIAL || x == RE_CSS_UNSET) v[p] = start->value[p];
            else if (x != RE_CSS_REVERT) v[p] = x;
        }
    } else if (id && !pref->force_size && !pref->plain_text && tag == RE_TAG_A) {
        // 关闭书内样式时，行内注释引用保持角标形态并与正文区分，避免与已有上下标叠缩。
        // With book styles off, render inline note references as superscripts without double-shrinking sup/sub.
        bool has_text = false, has_script = false;
        if (note_ref_classify(d, id, &has_text, &has_script)) {
            v[RE_CSS_TEXT_DECORATION] &= ~RE_CSS_UNDERLINE;
            if (has_text && !has_script && !has_script_ancestor(d, id)) {
                v[RE_CSS_FONT_SIZE] = EM(48);
                v[RE_CSS_VERTICAL_ALIGN] = RE_CSS_SUPER;
            }
        }
    }
    if (pref->force_family) v[RE_CSS_FONT_FAMILY] = (int32_t)pref->font_family;
    if (pref->force_size) v[RE_CSS_FONT_SIZE] = start->value[RE_CSS_FONT_SIZE];
    const int32_t parent_size = (parent ? parent : start)->value[RE_CSS_FONT_SIZE];
    if (v[RE_CSS_FONT_SIZE] == RE_CSS_LARGER) v[RE_CSS_FONT_SIZE] = EM(77);
    if (v[RE_CSS_FONT_SIZE] == RE_CSS_SMALLER) v[RE_CSS_FONT_SIZE] = EM(53);
    int32_t fs = em_value(v[RE_CSS_FONT_SIZE], parent_size, *rem, true);
    if (fs > PX(MAX_FONT_PX)) fs = PX(MAX_FONT_PX);
    v[RE_CSS_FONT_SIZE] = fs;
    int32_t weight = (parent ? parent : start)->value[RE_CSS_FONT_WEIGHT];
    if (v[RE_CSS_FONT_WEIGHT] == RE_CSS_BOLDER) v[RE_CSS_FONT_WEIGHT] = weight < 350 ? 400 : weight < 550 ? 700 : 900;
    if (v[RE_CSS_FONT_WEIGHT] == RE_CSS_LIGHTER) v[RE_CSS_FONT_WEIGHT] = weight < 550 ? 100 : weight < 750 ? 400 : 700;
    if (tag == RE_TAG_HTML) *rem = fs;
    if (pref->line_percent) {
        // 正文字号是栅格高度，不一定等于字身。与纯文本共用字身倍率，保留作者的相对字号。
        // Raster height need not equal the em. Match plain-text pitch while respecting relative type sizes.
        // 注释统一字号时，标题标签同样使用注释字身。/ Size-locked note headings use the same em as the note text.
        if (pref->body_em && (pref->force_size || !(tag >= RE_TAG_H1 && tag <= RE_TAG_H6))) {
            int px = re_css_pixels(fs, 16, 16, 0, pref->font_px);
            if (px < 1) px = 1;
            int pitch = pref->body_em * pref->line_percent / 100;
            v[RE_CSS_LINE_HEIGHT] = PX((pitch * px + pref->font_px / 2) / pref->font_px);
        } else v[RE_CSS_LINE_HEIGHT] = FACTOR((pref->line_percent * 64 + 50) / 100);
    }
    if (pref->plain_text && !id) {
        v[RE_CSS_WHITE_SPACE] = RE_CSS_WS_PRE_WRAP;
        if (pref->plain_line_px) v[RE_CSS_LINE_HEIGHT] = PX(pref->plain_line_px);
        v[RE_CSS_TEXT_ALIGN] = pref->force_align ? pref->paragraph_align : RE_CSS_START;
    }
    if (tag == RE_TAG_P) {
        if (pref->force_space) { v[RE_CSS_MARGIN_T] = PX(0); v[RE_CSS_MARGIN_B] = pref->paragraph_space; }
        // 居中与右对齐段落不强加正文首行缩进，避免题词、图注和落款偏移。
        // Never force body first-line indent onto centered or right-aligned paragraphs.
        if (pref->force_indent && v[RE_CSS_TEXT_ALIGN] != RE_CSS_CENTER && v[RE_CSS_TEXT_ALIGN] != RE_CSS_END)
            v[RE_CSS_TEXT_INDENT] = pref->paragraph_indent;
        if (pref->force_align) v[RE_CSS_TEXT_ALIGN] = pref->paragraph_align;
    }
    const int32_t em = length_em(fs, pref->body_em, pref->font_px);
    const int32_t rem_em = length_em(*rem, pref->body_em, pref->font_px);
    v[RE_CSS_LINE_HEIGHT] = em_value(v[RE_CSS_LINE_HEIGHT], fs, *rem, true);
    // 竖排缩进按字身换算，不改变列距和盒尺寸；继承的像素值不再缩放。
    // Resolve vertical indents in ems without changing column pitch, box metrics or inherited pixel lengths.
    const unsigned vertical_em = pref->vertical_indent_em;
    const re_css_unit_t unit = re_css_unit(v[RE_CSS_TEXT_INDENT]);
    if (vertical_em && (unit == RE_CSS_EM || unit == RE_CSS_REM)) {
        const int32_t base = length_em(unit == RE_CSS_EM ? fs : *rem, vertical_em, pref->font_px);
        v[RE_CSS_TEXT_INDENT] = em_value(v[RE_CSS_TEXT_INDENT], base, base, false);
    } else v[RE_CSS_TEXT_INDENT] = em_value(v[RE_CSS_TEXT_INDENT], em, rem_em, false);
    for (unsigned p = RE_CSS_WIDTH; p <= RE_CSS_BORDER_WIDTH_L; ++p) v[p] = em_value(v[p], em, rem_em, false);
    v[RE_CSS_GAP] = em_value(v[RE_CSS_GAP], em, rem_em, false);
    if (v[RE_CSS_COLOR] == RE_CSS_GRAY_CURRENT) v[RE_CSS_COLOR] = (parent ? parent : start)->value[RE_CSS_COLOR];
    for (unsigned p = RE_CSS_BORDER_COLOR_T; p <= RE_CSS_BACKGROUND; ++p) {
        if (v[p] == RE_CSS_GRAY_CURRENT) v[p] = v[RE_CSS_COLOR];
    }
    if (pref->night) {
        // 最终反色由合成层执行；此时墨迹仍为黑色。
        // The compositor inverts later, so source ink remains black.
        if (v[RE_CSS_COLOR] < RE_CSS_GRAY_TRANSPARENT) v[RE_CSS_COLOR] = 0;
        v[RE_CSS_BACKGROUND] = RE_CSS_GRAY_TRANSPARENT;
    }
    if (parent) v[RE_CSS_TEXT_DECORATION] |= parent->value[RE_CSS_TEXT_DECORATION];
    if (node->flags & RE_NODE_HIDDEN) v[RE_CSS_DISPLAY] = RE_CSS_NONE;
}
static style_entry_t *entry(const re_css_styles_t *s, uint32_t id) {
    return &s->pages[id / STYLE_PAGE][id % STYLE_PAGE];
}
static bool intern(re_arena_t *arena, re_css_styles_t *out, uint32_t *buckets, const re_style_t *s, uint32_t node) {
    uint32_t h = UINT32_C(2166136261);
    for (unsigned p = 0; p < RE_CSS_PROP_COUNT; ++p) h = (h ^ (uint32_t)s->value[p]) * UINT32_C(16777619);
    uint32_t *b = &buckets[(h ^ (h >> 16)) & (STYLE_BUCKETS - 1u)];
    for (uint32_t i = *b; i; i = entry(out, i - 1)->next) {
        const style_entry_t *e = entry(out, i - 1);
        if (h == e->hash && !memcmp(s->value, e->style.value, sizeof(s->value))) { out->nodes[node] = i - 1; return true; }
    }
    uint32_t id = out->used;
    if (id % STYLE_PAGE == 0 && !(out->pages[id / STYLE_PAGE] = re_arena_alloc(arena, STYLE_PAGE * sizeof(style_entry_t)))) return false;
    *entry(out, id) = (style_entry_t){.style = *s, .hash = h, .next = *b};
    *b = ++out->used; out->nodes[node] = id;
    return true;
}
// 只穿过普通正文容器。引用、列表、表格、诗节和装饰盒内的段落仍使用局部留白。
// Only cross plain prose containers. Preserve local insets inside quotes, lists, tables, verse and decorated boxes.
static bool verse_tokens(const char *tokens) {
    return has_token(tokens,"poem") || has_token(tokens,"poetry") || has_token(tokens,"verse") || has_token(tokens,"stanza");
}
static bool prose_box(const re_dom_t *dom,uint32_t id,const int32_t *v) {
    switch (re_dom_node(dom,id)->tag) {
    case RE_TAG_P: case RE_TAG_DIV: case RE_TAG_MAIN: case RE_TAG_ARTICLE: case RE_TAG_SECTION: break;
    default: return false;
    }
    if (v[RE_CSS_DISPLAY]!=RE_CSS_BLOCK || v[RE_CSS_FLOAT]!=RE_CSS_NO_FLOAT || v[RE_CSS_TEXT_INDENT]<0 ||
        v[RE_CSS_WIDTH] || v[RE_CSS_WHITE_SPACE]==RE_CSS_WS_PRE || v[RE_CSS_WHITE_SPACE]==RE_CSS_WS_PRE_WRAP ||
        v[RE_CSS_WHITE_SPACE]==RE_CSS_WS_PRE_LINE || v[RE_CSS_BACKGROUND]<15) return false;
    for (unsigned i=0;i<4;++i) if (v[RE_CSS_BORDER_STYLE_T+i]!=RE_CSS_BORDER_NONE) return false;
    return !verse_tokens(re_dom_attr(dom,id,"class")) && !verse_tokens(re_dom_attr(dom,id,"epub:type"));
}
// 只包裹图片或题头的块保留装饰；以题头开篇的整章仍按正文处理。
// Preserve art-only wrappers, not entire chapters that happen to start with a heading.
static bool artwork_only(const re_dom_t *dom,const re_node_t *n) {
    bool found=false;
    for (uint32_t i=n->first_child;i;i=re_dom_node(dom,i)->next_sibling) {
        const re_node_t *child=re_dom_node(dom,i);
        if (child->tag==RE_TAG_TEXT && !substantive_text(dom,i)) continue;
        if (child->tag==RE_TAG_A && child->first_child && !re_dom_node(dom,child->first_child)->next_sibling)
            child=re_dom_node(dom,child->first_child);
        unsigned tag=child->tag;
        if (tag!=RE_TAG_IMG && tag!=RE_TAG_IMAGE && tag!=RE_TAG_SVG && !(tag>=RE_TAG_H1 && tag<=RE_TAG_H6)) return false;
        found=true;
    }
    return found;
}
static bool prose_path(const re_css_styles_t *styles,const re_dom_t *dom,uint32_t id,const int32_t *v) {
    if (!prose_box(dom,id,v)) return false;
    for (uint32_t p=re_dom_node(dom,id)->parent;p;p=re_dom_node(dom,p)->parent) {
        unsigned tag=re_dom_node(dom,p)->tag;
        if (tag==RE_TAG_BODY || tag==RE_TAG_HTML) break;
        if (!prose_box(dom,p,re_css_style(styles,p)->value)) return false;
    }
    return true;
}
bool re_css_reader_indent(const re_css_styles_t *styles,const re_dom_t *dom,uint32_t id) {
    const re_node_t *n=re_dom_node(dom,id);
    if (!styles || !styles->prefs.force_indent || !n || n->tag!=RE_TAG_P ||
        (n->flags&(RE_NODE_CONTINUED|RE_NODE_PROJECTED_PARAGRAPH))) return false;
    const re_style_t *s=re_css_style(styles,id);
    return s && s->value[RE_CSS_TEXT_ALIGN]!=RE_CSS_CENTER && s->value[RE_CSS_TEXT_ALIGN]!=RE_CSS_END &&
        prose_path(styles,dom,id,s->value) && !artwork_only(dom,n);
}
// 只认普通段落和沿用段落颜色的行内容器；不借用首行缩进判定，续片也要保持相同墨色。
// Accept plain blocks and inline wrappers sharing their ink, independently of indentation and slice boundaries.
bool re_css_prose_text(const re_css_styles_t *styles,const re_dom_t *dom,uint32_t id) {
    static const char *const secondary[]={"note","footnote","endnote","rearnote","caption","figcaption"};
    const re_node_t *text=re_dom_node(dom,id);
    const re_style_t *s=re_css_style(styles,id);
    if (!s || !text || text->tag!=RE_TAG_TEXT || s->value[RE_CSS_FONT_SIZE]<PX(styles->prefs.font_px) ||
        s->value[RE_CSS_TEXT_ALIGN]==RE_CSS_CENTER || s->value[RE_CSS_TEXT_ALIGN]==RE_CSS_END) return false;
    bool found_block=false;
    for (uint32_t p=text->parent;p;p=re_dom_node(dom,p)->parent) {
        const re_node_t *n=re_dom_node(dom,p);
        if (n->flags&RE_NODE_NOTEREF) return false;
        if (n->text_len && (note_target(dom,p) ||
            has_any_token(re_dom_attr(dom,p,"class"),secondary,sizeof(secondary)/sizeof(*secondary)))) return false;
        if (n->tag==RE_TAG_BODY || n->tag==RE_TAG_HTML) break;
        const int32_t *v=re_css_style(styles,p)->value;
        if (!found_block) {
            if (v[RE_CSS_COLOR]!=s->value[RE_CSS_COLOR]) return false;
            if (n->tag==RE_TAG_SPAN && v[RE_CSS_DISPLAY]==RE_CSS_INLINE &&
                v[RE_CSS_BACKGROUND]==RE_CSS_GRAY_TRANSPARENT && v[RE_CSS_VERTICAL_ALIGN]==RE_CSS_BASELINE) continue;
            found_block=true;
        }
        if (!prose_box(dom,p,v)) return false;
    }
    return found_block;
}
static void reader_insets(const re_css_styles_t *styles,const re_dom_t *dom,uint32_t id,int32_t *v) {
    const re_node_t *n=re_dom_node(dom,id);
    if (n->tag==RE_TAG_HTML || n->tag==RE_TAG_BODY) {
        v[RE_CSS_MARGIN_T]=v[RE_CSS_MARGIN_B]=v[RE_CSS_PADDING_T]=v[RE_CSS_PADDING_B]=PX(0);
    } else {
        if (v[RE_CSS_MARGIN_L]==PX(0) && v[RE_CSS_MARGIN_R]==PX(0) && !v[RE_CSS_PADDING_L] && !v[RE_CSS_PADDING_R]) return;
        if (!prose_path(styles,dom,id,v) || artwork_only(dom,n)) return;
    }
    v[RE_CSS_MARGIN_L]=v[RE_CSS_MARGIN_R]=v[RE_CSS_PADDING_L]=v[RE_CSS_PADDING_R]=PX(0);
}
static bool theme_contents(const re_dom_t *dom,uint32_t id,unsigned *left,bool *has_text) {
    const re_node_t *n=re_dom_node(dom,id);
    if (!*left) return false;
    --*left;
    if (n->flags&(RE_NODE_HIDDEN|RE_NODE_FLOW_MARK)) return true;
    if ((n->flags&RE_NODE_NOTEREF) || n->tag==RE_TAG_IMG || n->tag==RE_TAG_IMAGE || n->tag==RE_TAG_SVG ||
        (n->tag==RE_TAG_A && (re_dom_attr(dom,id,"href") || re_dom_attr(dom,id,"filepos")))) return false;
    if (n->tag==RE_TAG_TEXT && substantive_text(dom,id)) *has_text=true;
    for (uint32_t child=n->first_child;child;child=re_dom_node(dom,child)->next_sibling)
        if (!theme_contents(dom,child,left,has_text)) return false;
    return true;
}
static bool heading_scan_visible(const re_css_styles_t *styles,const re_dom_t *dom,uint32_t parent) {
    for (;parent;parent=re_dom_node(dom,parent)->parent) {
        const re_node_t *n=re_dom_node(dom,parent);
        if (n->tag==RE_TAG_FIGCAPTION || (n->flags&RE_NODE_PROJECTED_AUX) ||
            re_css_style(styles,parent)->value[RE_CSS_DISPLAY]==RE_CSS_NONE) return false;
    }
    return true;
}
static void heading_overlay(re_style_t *style,const re_css_prefs_t *pref) {
    int32_t *v=style->value;
    unsigned px=pref->heading_px;
    if (!px) px=(unsigned)re_css_pixels(v[RE_CSS_FONT_SIZE],16,16,0,16);
    if (px<16) px=16;
    if (px>128) px=128;
    v[RE_CSS_DISPLAY]=RE_CSS_BLOCK;
    v[RE_CSS_FONT_SIZE]=PX(px);
    v[RE_CSS_LINE_HEIGHT]=PX(px*5u/4u);
    if (v[RE_CSS_FONT_WEIGHT]<600) v[RE_CSS_FONT_WEIGHT]=600;
    v[RE_CSS_TEXT_ALIGN]=pref->heading_theme==RE_HEADING_EMBLEM || pref->heading_theme==RE_HEADING_PLAIN ||
        pref->heading_theme==RE_HEADING_DIAMOND?RE_CSS_CENTER:RE_CSS_START;
    v[RE_CSS_TEXT_INDENT]=0;
    v[RE_CSS_WIDTH]=v[RE_CSS_HEIGHT]=0;
    // 装饰题头移除了原底色，前景同步归黑，避免反白标题在白底隐身。
    // Decorated headings strip their backdrop, so reset foreground to black to avoid white-on-white text.
    v[RE_CSS_COLOR]=0;
    v[RE_CSS_BACKGROUND]=RE_CSS_GRAY_TRANSPARENT;
    v[RE_CSS_MARGIN_R]=v[RE_CSS_MARGIN_L]=PX(0);
    v[RE_CSS_PADDING_T]=PX(px/3u+4u);
    v[RE_CSS_PADDING_B]=PX(px/3u+4u);
    v[RE_CSS_PADDING_L]=v[RE_CSS_PADDING_R]=PX(px/3u);
    for (unsigned i=0;i<4;++i) v[RE_CSS_BORDER_STYLE_T+i]=RE_CSS_BORDER_NONE;
}
static esp_err_t compute(re_arena_t *arena, const re_css_t *css, const re_dom_t *dom,
                         const re_css_prefs_t *prefs, re_css_styles_t **result) {
    if (!arena || !result || !re_dom_count(dom)) return ESP_ERR_INVALID_ARG;
    re_css_styles_t *s = re_arena_calloc(arena, 1, sizeof(*s));
    if (!s) return ESP_ERR_NO_MEM;
    s->prefs = prefs ? *prefs : (re_css_prefs_t){.book_style = true, .antialias = true};
    if (!s->prefs.font_px) s->prefs.font_px = 16;
    if (s->prefs.font_px > MAX_FONT_PX) s->prefs.font_px = MAX_FONT_PX;
    if (s->prefs.body_em > s->prefs.font_px) s->prefs.body_em = s->prefs.font_px;
    if (s->prefs.body_ascent > s->prefs.body_em) s->prefs.body_ascent = s->prefs.body_em;
    if (s->prefs.line_percent > 1000) s->prefs.line_percent = 1000;
    if (s->prefs.paragraph_align > RE_CSS_JUSTIFY) s->prefs.paragraph_align = RE_CSS_START;
    if (s->prefs.heading_theme > RE_HEADING_DIAMOND) s->prefs.heading_theme = 0;
    if (s->prefs.night) s->prefs.antialias = false;
    s->node_count = re_dom_count(dom);
    s->nodes = re_arena_alloc(arena, (size_t)s->node_count * sizeof(*s->nodes));
    s->pages = re_arena_alloc(arena, ((s->node_count + STYLE_PAGE - 1u) / STYLE_PAGE) * sizeof(*s->pages));
    uint32_t *buckets = re_arena_calloc(arena, STYLE_BUCKETS, sizeof(*buckets));
    if (!s->nodes || !s->pages || !buckets) return ESP_ERR_NO_MEM;
    re_style_t start, computed;
    int32_t rem = PX(s->prefs.font_px);
    initial(&start, rem, s->prefs.font_family);
    bool scan_heading=s->prefs.heading_theme && !re_dom_text_start(dom);
    for (uint32_t i = 0; i < s->node_count; ++i) {
        const re_node_t *n = re_dom_node(dom, i);
        const re_style_t *parent = i ? &entry(s, s->nodes[n->parent])->style : NULL;
        compute_node(&computed, &start, parent, &s->prefs, css, dom, i, &rem);
        if (s->prefs.reader_margins && s->prefs.book_style && n->tag!=RE_TAG_TEXT) reader_insets(s,dom,i,computed.value);
        if (scan_heading && !(n->flags&(RE_NODE_HIDDEN|RE_NODE_CONTINUED|RE_NODE_FLOW_MARK)) &&
            computed.value[RE_CSS_DISPLAY]!=RE_CSS_NONE) {
            if (n->tag>=RE_TAG_H1 && n->tag<=RE_TAG_H3 && heading_scan_visible(s,dom,n->parent)) {
                unsigned left=192;
                bool text=false;
                if (theme_contents(dom,i,&left,&text) && text) {
                    s->heading=i; scan_heading=false;
                    heading_overlay(&computed,&s->prefs);
                }
            } else if (n->tag==RE_TAG_TEXT && substantive_text(dom,i) && heading_scan_visible(s,dom,n->parent)) scan_heading=false;
        }
        if (!intern(arena, s, buckets, &computed, i)) return ESP_ERR_NO_MEM;
    }
    *result = s;
    return ESP_OK;
}
esp_err_t re_css_compute(re_arena_t *arena, const re_css_t *css, const re_dom_t *dom,
                         const re_css_prefs_t *prefs, re_css_styles_t **result) {
    re_arena_mark_t mark = re_arena_mark(arena);
    esp_err_t err = compute(arena, css, dom, prefs, result);
    if (err != ESP_OK) re_arena_rewind(arena, mark);
    return err;
}
const re_style_t *re_css_style(const re_css_styles_t *s, uint32_t node) {
    return s && node < s->node_count ? &entry(s, s->nodes[node])->style : NULL;
}
uint32_t re_css_unique_styles(const re_css_styles_t *s) { return s ? s->used : 0; }
uint32_t re_css_heading(const re_css_styles_t *s) { return s?s->heading:0; }
const re_css_prefs_t *re_css_prefs(const re_css_styles_t *s) { return s ? &s->prefs : NULL; }

/* ---- 文档作者资源 / Document author resources ---- */

typedef struct { re_arena_t arena; char *data; size_t len,capacity,expected; esp_err_t err; } sheet_input_t;
static esp_err_t sheet_sink(void *ctx, const uint8_t *data, size_t len) {
    sheet_input_t *in = ctx;
    if (!len || in->err != ESP_OK) return in->err;
    size_t limit=in->expected==SIZE_MAX?RE_CSS_SHEET_LIMIT:in->expected;
    if (len>limit-in->len) return in->err=ESP_ERR_INVALID_SIZE;
    if (limit>in->capacity) {
        // 本资源还未接收首段；清空上一个暂存区，不同时驻留两个源。
        // The current resource has not copied its first chunk yet. Drop prior staging before allocating a larger buffer.
        re_arena_reset(&in->arena);
        in->data=re_arena_alloc(&in->arena,limit);
        if (!in->data) return in->err=ESP_ERR_NO_MEM;
        in->capacity=limit;
    }
    memcpy(in->data + in->len, data, len); in->len += len;
    return ESP_OK;
}
esp_err_t re_css_add_dom(re_css_t *css, const re_doc_t *doc, size_t frag, const re_dom_t *dom) {
    if (!css || !dom || (doc && frag >= re_doc_count(doc))) return ESP_ERR_INVALID_ARG;
    sheet_input_t in = {0};
    const size_t reserve=css->arena->reserve==RE_ARENA_REPLAY_RESERVE?RE_ARENA_REPLAY_RESERVE:RE_ARENA_READER_RESERVE;
    re_arena_init(&in.arena, RE_ARENA_BLOCK_SMALL, RE_CSS_SHEET_LIMIT + RE_ARENA_BLOCK_SMALL, reserve);
    in.arena.bank=css->arena->bank;
    esp_err_t result = ESP_OK;
    unsigned sources = 0;
    for (uint32_t id = 1; id < re_dom_count(dom) && sources < 32; ++id) {
        const re_node_t *n = re_dom_node(dom, id);
        if (n->tag != RE_TAG_STYLE && n->tag != RE_TAG_LINK) continue;
        if (n->flags & (RE_NODE_CONTINUED | RE_NODE_TAIL_OPEN)) continue;
        const char *type = re_dom_attr(dom, id, "type"), *media = re_dom_attr(dom, id, "media");
        if ((type && *type && !re_css_eq((re_css_span_t){type, strlen(type)}, "text/css")) ||
            (media && *media && !relevant_media((re_css_span_t){media, strlen(media)}))) continue;
        in.len = 0; in.err = ESP_OK; in.expected=SIZE_MAX;
        esp_err_t err = ESP_OK;
        if (n->tag == RE_TAG_LINK) {
            const char *rel = re_dom_attr(dom, id, "rel"), *href = re_dom_attr(dom, id, "href");
            if (!doc || !href || !*href || !has_token(rel, "stylesheet") || has_token(rel, "alternate") ||
                re_dom_attr(dom, id, "disabled")) continue;
            ++sources;
            in.expected=re_doc_resource_size(doc,frag,href);
            if (in.expected!=SIZE_MAX && in.expected>RE_CSS_SHEET_LIMIT) continue;
            err = re_doc_stream_resource(doc, frag, href, RE_CSS_SHEET_LIMIT, sheet_sink, &in);
        } else {
            uint32_t first = n->first_child;
            if (!first) continue;
            ++sources;
            const re_node_t *a = re_dom_node(dom, first);
            if (!a->next_sibling && a->tag == RE_TAG_TEXT) {
                err = re_css_add_sheet(css, re_dom_text(dom, first), a->text_len);
                if (err != ESP_ERR_NO_MEM) continue;
            } else {
                in.expected=0;
                for (uint32_t i=first;i;i=re_dom_node(dom,i)->next_sibling) {
                    const re_node_t *child=re_dom_node(dom,i);
                    if (child->tag==RE_TAG_TEXT) in.expected+=child->text_len;
                    if (in.expected>RE_CSS_SHEET_LIMIT) break;
                }
                if (in.expected>RE_CSS_SHEET_LIMIT) continue;
                for (uint32_t i=first;i && err==ESP_OK;i=re_dom_node(dom,i)->next_sibling) {
                    const re_node_t *child=re_dom_node(dom,i);
                    if (child->tag==RE_TAG_TEXT) err=sheet_sink(&in,(const uint8_t *)re_dom_text(dom,i),child->text_len);
                }
            }
        }
        if (err==ESP_OK && in.err==ESP_OK && (in.expected==SIZE_MAX || in.len==in.expected))
            err=re_css_add_sheet(css,in.data,in.len);
        if (err == ESP_ERR_NO_MEM || in.err == ESP_ERR_NO_MEM) { result = ESP_ERR_NO_MEM; break; }
    }
    re_arena_reset(&in.arena);
    return result;
}
