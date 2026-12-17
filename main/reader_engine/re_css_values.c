/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：CSS 长度、灰阶、字体名、版式声明与简写展开。
 * English: CSS lengths, grayscale, font family keys, layout declarations and shorthand expansion.
 */
#include "re_css_values.h"
#include <limits.h>
#include <string.h>

#define S(a,b) ((re_css_span_t){a, (size_t)((b) - (a))})
#define PX(n) RE_CSS_LENGTH(n, RE_CSS_PX)
static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
static bool digit(char c) { return c >= '0' && c <= '9'; }
re_css_unit_t re_css_unit(re_css_len_t l) { return (re_css_unit_t)((uint32_t)l & 7u); }
int re_css_pixels(re_css_len_t l, int em, int rem, int basis, int automatic) {
    re_css_unit_t u = re_css_unit(l);
    if (!u || u > RE_CSS_FACTOR) return automatic;
    int64_t q = ((int64_t)l - u) / 8;
    if (u == RE_CSS_EM || u == RE_CSS_FACTOR) q *= em;
    else if (u == RE_CSS_REM) q *= rem;
    else if (u == RE_CSS_PERCENT) q = (q * basis) / 100;
    q = (q + (q < 0 ? -32 : 32)) / 64;
    return q < INT_MIN ? INT_MIN : q > INT_MAX ? INT_MAX : (int)q;
}
static bool number(re_css_span_t s, size_t *used, int32_t *q) {
    if (!s.len) return false;
    size_t i = 0, whole = 0, frac = 0, div = 1;
    bool negative = s.ptr[i] == '-';
    if (negative || s.ptr[i] == '+') ++i;
    size_t start = i;
    while (i < s.len && digit(s.ptr[i])) {
        if (whole <= 32768) whole = whole * 10 + (unsigned)(s.ptr[i] - '0');
        ++i;
    }
    bool any = i != start;
    if (i < s.len && s.ptr[i] == '.') {
        start = ++i;
        while (i < s.len && digit(s.ptr[i])) {
            if (div < 10000) { frac = frac * 10 + (unsigned)(s.ptr[i] - '0'); div *= 10; }
            ++i;
        }
        if (i == start) return false;
        any = true;
    }
    if (!any) return false;
    if (whole > 32767) return false;
    *used = i; *q = (int32_t)(whole * 64 + (frac * 64 + div / 2) / div);
    if (negative) *q = -*q;
    return true;
}
enum { ALLOW_AUTO = 1, ALLOW_FACTOR = 2, ALLOW_NEGATIVE = 4, ALLOW_PERCENT = 8, ALLOW_PLAIN = 16 };
static bool length(re_css_span_t s, unsigned flags, int32_t *out) {
    if ((flags & ALLOW_AUTO) && (re_css_eq(s, "auto") || re_css_eq(s, "none"))) { *out = 0; return true; }
    size_t used; int32_t q;
    if (!number(s, &used, &q) || (q < 0 && !(flags & ALLOW_NEGATIVE))) return false;
    re_css_span_t u = {s.ptr + used, s.len - used};
    re_css_unit_t unit;
    if (re_css_eq(u, "px") || (!u.len && (!q || (flags & ALLOW_PLAIN)))) unit = RE_CSS_PX;
    else if (re_css_eq(u, "em")) unit = RE_CSS_EM;
    else if (re_css_eq(u, "rem")) unit = RE_CSS_REM;
    else if ((flags & ALLOW_PERCENT) && re_css_eq(u, "%")) unit = RE_CSS_PERCENT;
    else if ((flags & ALLOW_FACTOR) && !u.len) unit = RE_CSS_FACTOR;
    else if (re_css_eq(u, "pt")) { unit = RE_CSS_PX; q = q * 4 / 3; }
    else return false;
    *out = RE_CSS_FRACTION(q, unit);
    return true;
}
static int hex(char c) {
    c = lower(c);
    return digit(c) ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}
static int gray(unsigned r, unsigned g, unsigned b, unsigned a) {
    if (!a) return RE_CSS_GRAY_TRANSPARENT;
    unsigned l = (299u * r + 587u * g + 114u * b) / 1000u;
    l = (a * l + (255 - a) * 255u) / 255u;
    return (int)((15u * l + 127u) / 255u);
}
static bool color(re_css_span_t s, int32_t *out) {
    static const struct { const char *name; uint32_t rgb; } named[] = {
        {"black", 0x000000}, {"white", 0xffffff}, {"gray", 0x808080}, {"grey", 0x808080},
        {"silver", 0xc0c0c0}, {"red", 0xff0000}, {"green", 0x008000}, {"blue", 0x0000ff},
        {"navy", 0x000080}, {"yellow", 0xffff00}, {"purple", 0x800080}, {"teal", 0x008080},
        {"orange", 0xffa500}, {"maroon", 0x800000}, {"olive", 0x808000}, {"aqua", 0x00ffff},
        {"lime", 0x00ff00}, {"fuchsia", 0xff00ff}, {"ivory", 0xfffff0}, {"beige", 0xf5f5dc},
        {"lightgray", 0xd3d3d3}, {"lightgrey", 0xd3d3d3}, {"darkgray", 0xa9a9a9}, {"darkgrey", 0xa9a9a9}
    };
    if (re_css_eq(s, "transparent")) { *out = RE_CSS_GRAY_TRANSPARENT; return true; }
    if (re_css_eq(s, "currentcolor")) { *out = RE_CSS_GRAY_CURRENT; return true; }
    if (s.len && s.ptr[0] == '#') {
        if (s.len != 4 && s.len != 5 && s.len != 7 && s.len != 9) return false;
        unsigned c[4] = {0, 0, 0, 255};
        size_t stride = s.len > 5 ? 2 : 1;
        for (size_t i = 1; i < s.len; i += stride) {
            int v = hex(s.ptr[i]), w = hex(s.ptr[i + stride - 1]);
            if (v < 0 || w < 0) return false;
            c[(i-1) / stride] = (unsigned)(v * 16 + w);
        }
        *out = gray(c[0], c[1], c[2], c[3]); return true;
    }
    if (s.len > 5 && s.ptr[s.len - 1] == ')') {
        bool rgba = re_css_eq((re_css_span_t){s.ptr, 5}, "rgba(");
        if (rgba || re_css_eq((re_css_span_t){s.ptr, 4}, "rgb(")) {
            const char *p = s.ptr + (rgba ? 5 : 4), *end = s.ptr + s.len - 1;
            unsigned c[4] = {0, 0, 0, 255};
            for (unsigned i = 0; i < (rgba ? 4u : 3u); ++i) {
                const char *sep = re_css_scan(p, end, ",");
                if ((i + 1u == (rgba ? 4u : 3u)) != (sep == end)) return false;
                re_css_span_t v = re_css_trim(S(p, sep));
                size_t used; int32_t q;
                if (!number(v, &used, &q)) return false;
                if (v.len == used + 1 && v.ptr[used] == '%') q = q * 255 / 100;
                else if (v.len != used) return false;
                else if (i == 3) q *= 255;
                c[i] = q <= 0 ? 0 : q >= 255 * 64 ? 255 : (unsigned)((q + 32) / 64);
                if (sep < end) p = sep + 1;
            }
            *out = gray(c[0], c[1], c[2], c[3]); return true;
        }
    }
    for (size_t i = 0; i < sizeof(named) / sizeof(*named); ++i) if (re_css_eq(s, named[i].name)) {
        unsigned n = named[i].rgb;
        *out = gray(n >> 16, (n >> 8) & 255, n & 255, 255); return true;
    }
    return false;
}
uint32_t re_css_family_key(const char *name, size_t len) {
    if (!name || !len) return 0;
    re_css_span_t s = re_css_trim(S(name, re_css_scan(name, name + len, ",")));
    if (!s.len) return 0;
    if (s.len >= 2 && (s.ptr[0] == '"' || s.ptr[0] == '\'') && s.ptr[s.len - 1] == s.ptr[0]) { ++s.ptr; s.len -= 2; }
    uint32_t h = UINT32_C(2166136261);
    bool space = false, any = false;
    for (size_t i = 0; i < s.len; ++i) {
        char c = lower(s.ptr[i]);
        if (re_css_space(c)) { space = any; continue; }
        if (!c) return 0;
        if (space) { h = (h ^ ' ') * UINT32_C(16777619); space = false; }
        h = (h ^ (unsigned char)c) * UINT32_C(16777619); any = true;
    }
    if (!any) return 0;
    h &= UINT32_C(0x7fffffff);
    return h ? h : 1;
}
static bool kw(re_css_span_t s, const char *const *list, size_t count, int32_t *out) {
    for (size_t i = 0; i < count; ++i) if (list[i] && re_css_eq(s, list[i])) { *out = (int32_t)i; return true; }
    return false;
}
#define KW(s, out, ...) kw(s, (const char *const[]){__VA_ARGS__}, sizeof((const char *const[]){__VA_ARGS__}) / sizeof(char *), out)
static bool global(re_css_span_t s, int32_t *out) {
    if (re_css_eq(s, "inherit")) *out = RE_CSS_INHERIT;
    else if (re_css_eq(s, "initial")) *out = RE_CSS_INITIAL;
    else if (re_css_eq(s, "unset")) *out = RE_CSS_UNSET;
    else if (re_css_eq(s, "revert")) *out = RE_CSS_REVERT;
    else return false;
    return true;
}
static bool long_value(re_css_property_t prop, re_css_span_t s, int32_t *out) {
    if (global(s, out)) return true;
    static const int32_t font_scale[] = {38, 48, 57, 64, 77, 96, 128};
    switch (prop) {
    case RE_CSS_FONT_SIZE: {
        int32_t size;
        if (re_css_eq(s, "smaller")) { *out = RE_CSS_SMALLER; return true; }
        if (re_css_eq(s, "larger")) { *out = RE_CSS_LARGER; return true; }
        if (KW(s, &size, "xx-small", "x-small", "small", "medium", "large", "x-large", "xx-large")) {
            *out = RE_CSS_FRACTION(font_scale[size], RE_CSS_REM); return true;
        }
        return length(s, ALLOW_PERCENT, out);
    }
    case RE_CSS_FONT_FAMILY: *out = (int32_t)re_css_family_key(s.ptr, s.len); return *out != 0;
    case RE_CSS_FONT_WEIGHT: {
        if (re_css_eq(s, "normal")) { *out = 400; return true; }
        if (re_css_eq(s, "bold")) { *out = 700; return true; }
        if (re_css_eq(s, "bolder")) { *out = RE_CSS_BOLDER; return true; }
        if (re_css_eq(s, "lighter")) { *out = RE_CSS_LIGHTER; return true; }
        size_t used; int32_t q;
        if (!number(s, &used, &q) || used != s.len || q < 64 || q > 1000 * 64 || q % 64) return false;
        *out = q / 64; return true;
    }
    case RE_CSS_FONT_ITALIC:
        if (re_css_eq(s, "oblique")) { *out = 1; return true; }
        return KW(s, out, "normal", "italic");
    case RE_CSS_LINE_HEIGHT:
        if (re_css_eq(s, "normal")) { *out = 0; return true; }
        return length(s, ALLOW_FACTOR | ALLOW_PERCENT, out);
    case RE_CSS_TEXT_ALIGN:
        if (re_css_eq(s, "left")) { *out = RE_CSS_START; return true; }
        if (re_css_eq(s, "right")) { *out = RE_CSS_END; return true; }
        return KW(s, out, "start", "end", "center", "justify");
    case RE_CSS_TEXT_INDENT: return length(s, ALLOW_PERCENT | ALLOW_NEGATIVE, out);
    case RE_CSS_WHITE_SPACE: return KW(s, out, "normal", "pre", "pre-wrap", "nowrap", "pre-line");
    case RE_CSS_TEXT_DECORATION: {
        int32_t bits = 0;
        if (re_css_eq(s, "none")) { *out = 0; return true; }
        while (s.len) {
            const char *end = s.ptr + s.len, *sep = re_css_scan(s.ptr, end, " \t\n\r\f");
            re_css_span_t a = re_css_trim(S(s.ptr, sep));
            int32_t bit = re_css_eq(a, "underline") ? RE_CSS_UNDERLINE : re_css_eq(a, "line-through") ? RE_CSS_STRIKE : 0;
            if (!bit || (bits & bit)) return false;
            bits |= bit; s = re_css_trim(S(sep, end));
        }
        *out = bits; return bits != 0;
    }
    case RE_CSS_LIST_STYLE:
        return KW(s, out, "none", "disc", "decimal", "circle", "square", "lower-alpha", "upper-alpha", "lower-roman", "upper-roman");
    case RE_CSS_DISPLAY:
        if (re_css_eq(s, "table-header-group") || re_css_eq(s, "table-footer-group")) { *out = RE_CSS_TABLE_GROUP; return true; }
        return KW(s, out, "inline", "block", "none", "list-item", "table", "table-row", "table-cell", "table-row-group", "inline-block", "flex");
    case RE_CSS_GAP: return length(s, ALLOW_PERCENT, out);
    case RE_CSS_JUSTIFY_CONTENT: return KW(s, out, "flex-start", "space-between", "space-around", "center", "flex-end");
    case RE_CSS_ALIGN_ITEMS: return KW(s, out, "stretch", "center", "flex-start", "flex-end");
    case RE_CSS_FLEX_GROW: return KW(s, out, "0", "1");
    case RE_CSS_FLEX_DIRECTION: return KW(s, out, "row", "column", "row-reverse", "column-reverse");
    case RE_CSS_FLEX_WRAP: return KW(s, out, "nowrap", "wrap", "wrap-reverse");
    case RE_CSS_VERTICAL_ALIGN:
        if (re_css_eq(s, "bottom")) { *out = RE_CSS_TEXT_BOTTOM; return true; }
        if (re_css_eq(s, "text-top")) { *out = RE_CSS_TOP; return true; }
        return KW(s, out, "baseline", "middle", "text-bottom", "super", "sub", "top");
    case RE_CSS_WIDTH: case RE_CSS_HEIGHT: case RE_CSS_MAX_WIDTH: case RE_CSS_MAX_HEIGHT:
        return length(s, ALLOW_AUTO | ALLOW_PERCENT, out);
    case RE_CSS_MARGIN_T: case RE_CSS_MARGIN_R: case RE_CSS_MARGIN_B: case RE_CSS_MARGIN_L:
        return length(s, ALLOW_AUTO | ALLOW_PERCENT | ALLOW_NEGATIVE, out);
    case RE_CSS_PADDING_T: case RE_CSS_PADDING_R: case RE_CSS_PADDING_B: case RE_CSS_PADDING_L:
        return length(s, ALLOW_PERCENT, out);
    case RE_CSS_BORDER_WIDTH_T: case RE_CSS_BORDER_WIDTH_R: case RE_CSS_BORDER_WIDTH_B: case RE_CSS_BORDER_WIDTH_L:
        if (re_css_eq(s, "thin")) { *out = PX(1); return true; }
        if (re_css_eq(s, "medium")) { *out = PX(3); return true; }
        if (re_css_eq(s, "thick")) { *out = PX(5); return true; }
        return length(s, 0, out);
    case RE_CSS_BORDER_STYLE_T: case RE_CSS_BORDER_STYLE_R: case RE_CSS_BORDER_STYLE_B: case RE_CSS_BORDER_STYLE_L:
        if (re_css_eq(s, "hidden")) { *out = RE_CSS_BORDER_NONE; return true; }
        if (re_css_eq(s, "double") || re_css_eq(s, "groove") || re_css_eq(s, "ridge") ||
            re_css_eq(s, "inset") || re_css_eq(s, "outset")) { *out = RE_CSS_SOLID; return true; }
        return KW(s, out, "none", "solid", "dashed", "dotted");
    case RE_CSS_BACKGROUND:
        if (re_css_eq(s, "none")) { *out = RE_CSS_GRAY_TRANSPARENT; return true; }
        return color(s, out);
    case RE_CSS_COLOR: case RE_CSS_BORDER_COLOR_T: case RE_CSS_BORDER_COLOR_R: case RE_CSS_BORDER_COLOR_B: case RE_CSS_BORDER_COLOR_L:
        return color(s, out);
    case RE_CSS_BREAK_BEFORE: case RE_CSS_BREAK_AFTER: case RE_CSS_BREAK_INSIDE:
        if (re_css_eq(s, "page") || re_css_eq(s, "left") || re_css_eq(s, "right")) { *out = RE_CSS_BREAK_ALWAYS; return true; }
        if (re_css_eq(s, "avoid-page")) { *out = RE_CSS_BREAK_AVOID; return true; }
        return KW(s, out, "auto", "always", "avoid");
    case RE_CSS_FLOAT: return KW(s, out, "none", "left", "right");
    case RE_CSS_CLEAR: return KW(s, out, "none", "left", "right", "both");
    default: return false;
    }
}

/* ---- 声明与简写 / Declarations and shorthands ---- */

enum { ALL = RE_CSS_PROP_COUNT, FONT, BACKGROUND, MARGIN, PADDING, BORDER_WIDTH, BORDER_STYLE, BORDER_COLOR, BORDER,
       BORDER_T, BORDER_R, BORDER_B, BORDER_L };
static const struct { const char *name; uint8_t prop; } names[] = {
    {"font", FONT}, {"font-size", RE_CSS_FONT_SIZE}, {"font-family", RE_CSS_FONT_FAMILY}, {"font-weight", RE_CSS_FONT_WEIGHT},
    {"font-style", RE_CSS_FONT_ITALIC}, {"line-height", RE_CSS_LINE_HEIGHT}, {"text-align", RE_CSS_TEXT_ALIGN},
    {"text-indent", RE_CSS_TEXT_INDENT}, {"white-space", RE_CSS_WHITE_SPACE}, {"text-decoration", RE_CSS_TEXT_DECORATION},
    {"text-decoration-line", RE_CSS_TEXT_DECORATION}, {"color", RE_CSS_COLOR},
    {"list-style-type", RE_CSS_LIST_STYLE}, {"list-style", RE_CSS_LIST_STYLE}, {"display", RE_CSS_DISPLAY},
    {"vertical-align", RE_CSS_VERTICAL_ALIGN}, {"width", RE_CSS_WIDTH}, {"height", RE_CSS_HEIGHT},
    {"max-width", RE_CSS_MAX_WIDTH}, {"max-height", RE_CSS_MAX_HEIGHT},
#define SIDES(n,p,s) {n "top" s, p##_T}, {n "right" s, p##_R}, {n "bottom" s, p##_B}, {n "left" s, p##_L}
    SIDES("margin-", RE_CSS_MARGIN, ""), SIDES("padding-", RE_CSS_PADDING, ""),
    SIDES("border-", RE_CSS_BORDER_WIDTH, "-width"), SIDES("border-", RE_CSS_BORDER_STYLE, "-style"),
    SIDES("border-", RE_CSS_BORDER_COLOR, "-color"), SIDES("border-", BORDER, ""),
#undef SIDES
    {"all", ALL}, {"margin", MARGIN}, {"padding", PADDING}, {"border", BORDER},
    {"border-width", BORDER_WIDTH}, {"border-style", BORDER_STYLE}, {"border-color", BORDER_COLOR},
    {"background", BACKGROUND}, {"background-color", RE_CSS_BACKGROUND},
    {"page-break-before", RE_CSS_BREAK_BEFORE}, {"page-break-after", RE_CSS_BREAK_AFTER}, {"page-break-inside", RE_CSS_BREAK_INSIDE},
    {"break-before", RE_CSS_BREAK_BEFORE}, {"break-after", RE_CSS_BREAK_AFTER}, {"break-inside", RE_CSS_BREAK_INSIDE},
    {"float", RE_CSS_FLOAT}, {"clear", RE_CSS_CLEAR}, {"gap", RE_CSS_GAP}, {"column-gap", RE_CSS_GAP},
    {"justify-content", RE_CSS_JUSTIFY_CONTENT}, {"align-items", RE_CSS_ALIGN_ITEMS},
    {"flex", RE_CSS_FLEX_GROW}, {"flex-grow", RE_CSS_FLEX_GROW},
    {"flex-direction", RE_CSS_FLEX_DIRECTION}, {"flex-wrap", RE_CSS_FLEX_WRAP}
};
static void put(re_css_decl_t *d, unsigned p, int32_t v, bool imp) {
    if (!d[p].important || imp) d[p] = (re_css_decl_t){.value = v, .prop = (uint8_t)p, .important = imp};
}
static bool font_stretch_kw(re_css_span_t s) {
    return re_css_eq(s, "ultra-condensed") || re_css_eq(s, "extra-condensed") || re_css_eq(s, "condensed") ||
           re_css_eq(s, "semi-condensed") || re_css_eq(s, "semi-expanded") || re_css_eq(s, "expanded") ||
           re_css_eq(s, "extra-expanded") || re_css_eq(s, "ultra-expanded");
}
// 展开 CSS font 简写：前导样式/字重/变体 + 必选字号（可选 /行高）+ 必选字族。
// Expand CSS font shorthand: optional style/weight/variant/stretch, required size (/line-height), required family.
static void font_shorthand(re_css_decl_t *d, re_css_span_t s, bool imp) {
    int32_t g = 0;
    if (global(s, &g)) {
        put(d, RE_CSS_FONT_ITALIC, g, imp); put(d, RE_CSS_FONT_WEIGHT, g, imp);
        put(d, RE_CSS_FONT_SIZE, g, imp); put(d, RE_CSS_LINE_HEIGHT, g, imp);
        put(d, RE_CSS_FONT_FAMILY, g, imp);
        return;
    }
    int32_t italic = 0, weight = 400, size = 0, lh = 0, family = 0;
    unsigned seen = 0, normals = 0;
    const char *p = s.ptr, *end = p + s.len;
    bool got_size = false;
    while (p < end) {
        re_css_gap(&p, end);
        if (p >= end) break;
        const char *w = re_css_scan(p, end, " \t\n\r\f/");
        re_css_span_t tok = re_css_trim(S(p, w));
        if (!tok.len) return;
        const char *after = w;
        re_css_gap(&after, end);
        bool slash = after < end && *after == '/';
        if (!slash && !(seen & 1) && (re_css_eq(tok, "italic") || re_css_eq(tok, "oblique"))) {
            italic = 1; seen |= 1; p = w; continue;
        }
        if (!slash && !(seen & 2) && re_css_eq(tok, "small-caps")) {
            seen |= 2; p = w; continue;
        }
        if (!slash && !(seen & 4) && !re_css_eq(tok, "normal") && long_value(RE_CSS_FONT_WEIGHT, tok, &weight)) {
            seen |= 4; p = w; continue;
        }
        if (!slash && !(seen & 8) && font_stretch_kw(tok)) {
            seen |= 8; p = w; continue;
        }
        if (!slash && re_css_eq(tok, "normal")) {
            if (++normals > 4) return;
            p = w; continue;
        }
        if (!long_value(RE_CSS_FONT_SIZE, tok, &size)) return;
        got_size = true;
        p = after;
        if (slash) {
            ++p;
            re_css_gap(&p, end);
            const char *lw = re_css_scan(p, end, " \t\n\r\f");
            re_css_span_t ltok = re_css_trim(S(p, lw));
            if (!ltok.len || !long_value(RE_CSS_LINE_HEIGHT, ltok, &lh)) return;
            p = lw;
        }
        break;
    }
    if (!got_size) return;
    re_css_span_t fam = re_css_trim(S(p, end));
    if (!fam.len || !long_value(RE_CSS_FONT_FAMILY, fam, &family)) return;
    put(d, RE_CSS_FONT_ITALIC, italic, imp);
    put(d, RE_CSS_FONT_WEIGHT, weight, imp);
    put(d, RE_CSS_FONT_SIZE, size, imp);
    put(d, RE_CSS_LINE_HEIGHT, lh, imp);
    put(d, RE_CSS_FONT_FAMILY, family, imp);
}
static bool bg_ignored_token(re_css_span_t t) {
    if (t.len > 4 && t.ptr[t.len - 1] == ')' &&
        (re_css_eq((re_css_span_t){t.ptr, 4}, "url(") ||
         (t.len > 16 && re_css_eq((re_css_span_t){t.ptr, 16}, "linear-gradient(")) ||
         (t.len > 16 && re_css_eq((re_css_span_t){t.ptr, 16}, "radial-gradient(")))) return true;
    int32_t dummy = 0;
    if (length(t, ALLOW_AUTO | ALLOW_PERCENT | ALLOW_NEGATIVE, &dummy)) return true;
    return re_css_eq(t, "none") || re_css_eq(t, "repeat") || re_css_eq(t, "no-repeat") ||
           re_css_eq(t, "repeat-x") || re_css_eq(t, "repeat-y") || re_css_eq(t, "space") || re_css_eq(t, "round") ||
           re_css_eq(t, "fixed") || re_css_eq(t, "scroll") || re_css_eq(t, "local") ||
           re_css_eq(t, "top") || re_css_eq(t, "bottom") || re_css_eq(t, "left") || re_css_eq(t, "right") ||
           re_css_eq(t, "center") || re_css_eq(t, "cover") || re_css_eq(t, "contain") ||
           re_css_eq(t, "border-box") || re_css_eq(t, "padding-box") || re_css_eq(t, "content-box") ||
           re_css_eq(t, "/");
}
// 从多词 background 简写中提取底色，保留与 url()/位置/平铺组合的兼容性。
// Extract background-color from a multi-token background shorthand, tolerating url(), repeat and position tokens.
static void background_shorthand(re_css_decl_t *d, re_css_span_t s, bool imp) {
    int32_t v = RE_CSS_GRAY_TRANSPARENT;
    if (global(s, &v)) { put(d, RE_CSS_BACKGROUND, v, imp); return; }
    bool has_color = false, any = false;
    const char *p = s.ptr, *end = p + s.len;
    while (p < end) {
        re_css_gap(&p, end);
        if (p >= end) break;
        const char *w = re_css_scan(p, end, " \t\n\r\f/");
        if (w == p && *w == '/') w = p + 1;
        re_css_span_t tok = re_css_trim(S(p, w));
        p = w;
        if (!tok.len) continue;
        any = true;
        int32_t c = 0;
        if (!has_color && color(tok, &c)) { v = c; has_color = true; continue; }
        if (bg_ignored_token(tok)) continue;
        return;
    }
    if (any) put(d, RE_CSS_BACKGROUND, v, imp);
}
static unsigned words(re_css_span_t s, re_css_span_t *v, unsigned cap) {
    unsigned n = 0;
    while (s.len && n < cap) {
        const char *end = s.ptr + s.len;
        const char *w = re_css_scan(s.ptr, end, " \t\n\r\f");
        v[n++] = re_css_trim(S(s.ptr, w));
        s = re_css_trim(S(w, end));
    }
    return s.len ? 0 : n;
}
static void declaration(re_css_decl_t *d, unsigned p, re_css_span_t s, bool imp) {
    int32_t v = 0;
    if (p < RE_CSS_PROP_COUNT) {
        if (long_value((re_css_property_t)p, s, &v)) put(d, p, v, imp);
        return;
    }
    if (p == FONT) { font_shorthand(d, s, imp); return; }
    if (p == BACKGROUND) { background_shorthand(d, s, imp); return; }
    bool generic = global(s, &v);
    if (p == ALL) {
        if (generic) for (unsigned i = 0; i < RE_CSS_PROP_COUNT; ++i) put(d, i, v, imp);
        return;
    }
    re_css_span_t tokens[4];
    unsigned n = generic ? 1 : words(s, tokens, 4);
    if (!n) return;
    if (p >= BORDER) {
        unsigned bits = 0;
        int32_t width = PX(3), style = RE_CSS_BORDER_NONE, colour = RE_CSS_GRAY_CURRENT;
        if (generic) width = style = colour = v;
        else for (unsigned i = 0; i < n; ++i) {
            if (!(bits & 1) && long_value(RE_CSS_BORDER_WIDTH_T, tokens[i], &width)) bits |= 1;
            else if (!(bits & 2) && long_value(RE_CSS_BORDER_STYLE_T, tokens[i], &style)) bits |= 2;
            else if (!(bits & 4) && long_value(RE_CSS_BORDER_COLOR_T, tokens[i], &colour)) bits |= 4;
            else return;
        }
        unsigned first = p == BORDER ? 0 : p - BORDER_T, end = p == BORDER ? 4 : first + 1;
        for (unsigned i = first; i < end; ++i) {
            put(d, RE_CSS_BORDER_WIDTH_T + i, width, imp); put(d, RE_CSS_BORDER_STYLE_T + i, style, imp);
            put(d, RE_CSS_BORDER_COLOR_T + i, colour, imp);
        }
        return;
    }
    const re_css_property_t bases[] = {RE_CSS_MARGIN_T, RE_CSS_PADDING_T, RE_CSS_BORDER_WIDTH_T, RE_CSS_BORDER_STYLE_T, RE_CSS_BORDER_COLOR_T};
    re_css_property_t base = bases[p - MARGIN];
    int32_t a[4] = {v, v, v, v};
    if (!generic) for (unsigned i = 0; i < n; ++i) if (!long_value(base, tokens[i], &a[i])) return;
    if (n < 2) a[1] = a[0];
    if (n < 3) a[2] = a[0];
    if (n < 4) a[3] = a[1];
    for (unsigned i = 0; i < 4; ++i) put(d, base + i, a[i], imp);
}
unsigned re_css_declarations(re_css_span_t s, re_css_decl_t d[RE_CSS_PROP_COUNT]) {
    if (!s.len) return 0;
    for (unsigned i = 0; i < RE_CSS_PROP_COUNT; ++i) d[i] = (re_css_decl_t){.prop = UINT8_MAX};
    const char *p = s.ptr, *end = p + s.len;
    re_css_property_token_t token;
    while (re_css_decl_next(&p,end,false,&token)) {
        for (size_t i = 0; token.value.len && i < sizeof(names) / sizeof(*names); ++i) {
            if (!re_css_eq(token.name,names[i].name)) continue;
            declaration(d,names[i].prop,token.value,token.important);
            break;
        }
    }
    unsigned n = 0;
    for (unsigned i = 0; i < RE_CSS_PROP_COUNT; ++i) if (d[i].prop != UINT8_MAX) d[n++] = d[i];
    return n;
}
