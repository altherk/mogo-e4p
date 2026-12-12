/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：只借用输入的 CSS 数据区间与分隔规则。
 * English: CSS span and delimiter rules borrowing the input buffer.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>

typedef struct {
    const char *ptr; ///< 输入中的借用起点 / Borrowed start in the input
    size_t len; ///< 区间字节数，不含终止符 / Byte length, without a terminator
} re_css_span_t;
typedef struct {
    re_css_span_t name,value; ///< 属性名与未解码的值 / Property name and undecoded value
    bool important; ///< 原生配置验证过的 !important / Native-profile validated !important
} re_css_property_token_t;
typedef struct {
    re_css_span_t prefix,body; ///< 原始选择器或 at-rule 前缀，以及不含花括号的正文 / Raw selector or at-rule prefix and body without braces
} re_css_rule_token_t;

bool re_css_space(char c);
bool re_css_eq(re_css_span_t text,const char *lowercase);
bool re_css_comment(const char **cursor,const char *end);
/// 跳过空白与注释；仅注释不算后代选择器分隔。/ Skip whitespace and comments; a comment alone is not a descendant separator.
bool re_css_gap(const char **cursor,const char *end);
re_css_span_t re_css_trim(re_css_span_t text);
/// 跳过注释、引号和括号；未找到分隔符时返回 end。/ Skip comments, quotes and bracketed groups; return end on miss.
const char *re_css_scan(const char *p,const char *end,const char *delimiters);
/// 发出一个键值对；旧配置保留 !important 文字和纯字节边界。/ Yield a declaration; the legacy profile retains literal !important and byte boundaries.
bool re_css_decl_next(const char **cursor,const char *end,bool compat,re_css_property_token_t *out);
/// 发出一段前缀与正文；原生配置支持嵌套块，旧配置只读到首个结束花括号。/ Yield a prefix and body; native mode balances braces, legacy mode ends at the first closing brace.
bool re_css_rule_next(const char **cursor,const char *end,bool compat,re_css_rule_token_t *out);

typedef enum {
    RE_CSS_LEGACY_IGNORE,RE_CSS_LEGACY_ALIGN,RE_CSS_LEGACY_INDENT,RE_CSS_LEGACY_BEFORE,
    RE_CSS_LEGACY_AFTER,RE_CSS_LEGACY_FAMILY,RE_CSS_LEGACY_BACKGROUND,
} re_css_legacy_property_t;
/// 返回历史配置计入规则上限的属性。/ Identify declarations counted against the historical rule quota.
re_css_legacy_property_t re_css_legacy_property(re_css_span_t key);
