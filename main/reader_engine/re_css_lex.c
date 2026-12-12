/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：原生与旧书位投影共用的 CSS 区间词法，不分配或解释属性值。
 * English: Borrowed CSS tokens shared by native layout and the legacy position projection; no allocation or value interpretation.
 */
#include "re_css_lex.h"
#include <string.h>

bool re_css_space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }
static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 'a' - 'A') : c; }
bool re_css_eq(re_css_span_t a, const char *word) {
    if (a.len != strlen(word)) return false;
    for (size_t i = 0; i < a.len; ++i) if (lower(a.ptr[i]) != word[i]) return false;
    return true;
}
bool re_css_comment(const char **p, const char *end) {
    const char *s = *p;
    if (end - s < 2 || s[0] != '/' || s[1] != '*') return false;
    s += 2;
    while (end - s >= 2 && (s[0] != '*' || s[1] != '/')) ++s;
    *p = end - s >= 2 ? s + 2 : end;
    return true;
}
bool re_css_gap(const char **p, const char *end) {
    bool ws = false;
    while (*p < end) {
        if (re_css_space(**p)) { ++*p; ws = true; }
        else if (!re_css_comment(p, end)) break;
    }
    return ws;
}
re_css_span_t re_css_trim(re_css_span_t text) {
    if (!text.len) return text;
    const char *p = text.ptr, *end = p + text.len;
    re_css_gap(&p, end);
    const char *s = p, *last = p;
    char quote = 0;
    while (s < end) {
        if (!quote && re_css_comment(&s, end)) continue;
        char c = *s++;
        if (c == '\\' && s < end) ++s;
        else if (quote) { if (c == quote) quote = 0; }
        else if (c == '\'' || c == '"') quote = c;
        else if (re_css_space(c)) continue;
        last = s;
    }
    return (re_css_span_t){p, (size_t)(last - p)};
}
const char *re_css_scan(const char *p, const char *end, const char *delims) {
    char quote = 0;
    size_t brackets = 0, parens = 0;
    for (; p < end; ++p) {
        char c = *p;
        if (c == '\\' && end - p >= 2) { ++p; continue; }
        if (quote) { if (c == quote) quote = 0; continue; }
        if (re_css_comment(&p, end)) { --p; continue; }
        if (c == '\'' || c == '"') quote = c;
        else if (!brackets && !parens && c && strchr(delims, c)) return p;
        else if (c == '[') ++brackets;
        else if (c == '(') ++parens;
        else if (c == ']' && brackets) --brackets;
        else if (c == ')' && parens) --parens;
    }
    return end;
}

// 旧布局按字面分隔，原生配置才解释引号、转义和括号。
// Legacy layout uses literal delimiters; only the native profile interprets quotes, escapes and nesting.
static const char *literal(const char *p,const char *end,char c) {
    const char *found=memchr(p,c,(size_t)(end-p));
    return found?found:end;
}

static re_css_span_t span(const char *p,const char *end) {
    return (re_css_span_t){p,(size_t)(end-p)};
}

static re_css_span_t value_span(const char *p,const char *end,bool compat) {
    if (!compat) return re_css_trim(span(p,end));
    while (p<end && re_css_space(*p)) ++p;
    while (p<end && re_css_space(end[-1])) --end;
    return span(p,end);
}

bool re_css_decl_next(const char **cursor,const char *end,bool compat,re_css_property_token_t *out) {
    const char *p=*cursor;
    while (p<end) {
        if (compat) {
            while (p<end && (re_css_space(*p) || *p==';')) ++p;
            if (re_css_comment(&p,end)) continue;
        }
        const char *semi=compat?literal(p,end,';'):re_css_scan(p,end,";");
        const char *colon=compat?literal(p,semi,':'):re_css_scan(p,semi,":");
        *cursor=semi<end?semi+1:end;
        if (colon<semi) {
            const char *bang=compat?semi:re_css_scan(colon+1,semi,"!");
            const bool important=bang!=semi;
            if (!important || re_css_eq(re_css_trim(span(bang+1,semi)),"important")) {
                *out=(re_css_property_token_t){value_span(p,colon,compat),value_span(colon+1,bang,compat),important};
                return true;
            }
        }
        p=*cursor;
    }
    *cursor=end;
    return false;
}

static const char *block_end(const char *p,const char *end,bool compat) {
    if (compat) return literal(p,end,'}');
    unsigned depth=1;
    while (p<end) {
        const char *mark=re_css_scan(p,end,"{}");
        if (mark==end || (*mark=='}' && --depth==0)) return mark;
        if (*mark=='{') ++depth;
        p=mark+1;
    }
    return end;
}

bool re_css_rule_next(const char **cursor,const char *end,bool compat,re_css_rule_token_t *out) {
    const char *p=*cursor;
    while (p<end) {
        const char *open;
        if (compat) {
            while (p<end && re_css_space(*p)) ++p;
            if (re_css_comment(&p,end)) continue;
            open=literal(p,end,'{');
            if (p<open && *p=='@') {
                const char *semi=literal(p,open,';');
                if (semi<open) { p=semi+1;continue; }
            }
        } else {
            open=re_css_scan(p,end,"{};");
            if (open<end && *open!='{') { p=open+1;continue; }
        }
        if (open==end) break;
        const char *close=block_end(open+1,end,compat);
        if (close==end) break;
        *out=(re_css_rule_token_t){span(p,open),span(open+1,close)};
        *cursor=close+1;
        return true;
    }
    *cursor=end;
    return false;
}

re_css_legacy_property_t re_css_legacy_property(re_css_span_t key) {
    static const char *const names[]={"text-align","text-indent","margin-top","margin-bottom","font-family","background-image"};
    for (unsigned i=0;i<sizeof(names)/sizeof(*names);++i)
        if (re_css_eq(key,names[i])) return (re_css_legacy_property_t)(i+1);
    return RE_CSS_LEGACY_IGNORE;
}
