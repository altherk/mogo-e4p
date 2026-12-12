/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：将 CSS 声明解为阅读器的类型化长属性。
 * English: Decode CSS declarations to the reader's typed longhand properties.
 */
#pragma once
#include "re_css.h"
#include "re_css_selector.h"

#define RE_CSS_INHERIT INT32_MIN
#define RE_CSS_INITIAL (INT32_MIN + 1)
#define RE_CSS_UNSET (INT32_MIN + 2)
#define RE_CSS_REVERT (INT32_MIN + 3)
#define RE_CSS_SMALLER (INT32_MIN + 4)
#define RE_CSS_LARGER (INT32_MIN + 5)
#define RE_CSS_BOLDER 1100
#define RE_CSS_LIGHTER 1200

typedef struct { int32_t value; uint8_t prop; bool important; } re_css_decl_t;
/// 每个长属性只保留最后同等优先级声明，或最后一个 important 声明。
/// Keep one declaration per longhand: the last important one, otherwise the final normal one.
unsigned re_css_declarations(re_css_span_t src, re_css_decl_t out[RE_CSS_PROP_COUNT]);
