/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：HTML 字符引用与 Unicode 标量编码，不执行 I/O。
 * English: HTML character references and Unicode scalar encoding; no I/O.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/// 输入不含前导 &；返回已匹配输入字节数，0 表示原样保留。/ Input omits `&`; returns matched bytes or 0 for literal text.
size_t re_html_entity(const char *data, size_t len, bool attr, char out[8], size_t *out_len);
uint32_t re_html_numeric_value(uint32_t code);
uint32_t re_html_cp1252(uint8_t byte);
#include "re_utf8_scalar.h"
