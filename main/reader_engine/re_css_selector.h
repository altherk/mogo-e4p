/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：阅读器 CSS 的内部选择器字节码与右侧索引。
 * English: Internal selector bytecode and rightmost index for reader CSS.
 */
#pragma once
#include "re_dom.h"
#include "re_css_lex.h"

#define RE_SEL_TERMS 32u
#define RE_SEL_STRINGS 512u
#define RE_SEL_BUCKETS 128u

typedef struct {
    uint16_t name, value; ///< 选择器字符串池下标 / Selector string-pool offsets
    uint8_t op; ///< 比较或组合操作 / Match or combinator opcode
} re_sel_term_t;
typedef struct {
    uint32_t specificity; ///< 依次各 8 位 ID、类/属性/伪类、标签 / ID, class-like and tag counts, eight bits each
    uint16_t bytes; ///< 字符串池用量 / String pool bytes
    uint8_t count, bucket; ///< 匹配项数及右侧规则桶 / Term count and rightmost rule bucket
    re_sel_term_t terms[RE_SEL_TERMS]; ///< 从右向左的匹配项 / Match terms right-to-left
    char strings[RE_SEL_STRINGS]; ///< 以零结尾的解码标识符和值 / NUL-terminated decoded names and values
} re_sel_build_t;
/// 解码选择器；不支持的语法拒绝整条分支。/ Decode one selector; reject branches with unsupported syntax.
bool re_sel_compile(re_css_span_t selector, re_sel_build_t *out);
bool re_sel_match(const re_sel_term_t *terms, unsigned count, const char *strings,
                  const re_dom_t *dom, uint32_t node);
uint8_t re_sel_tag_bucket(re_css_span_t name);
uint8_t re_sel_id_bucket(re_css_span_t name);
uint8_t re_sel_class_bucket(re_css_span_t name);
