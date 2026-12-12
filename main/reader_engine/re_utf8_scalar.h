/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：读写独立 Unicode 标量；流、NUL 限制与错误替换由调用者负责。
 * English: Read and write Unicode scalars; callers own streaming, NUL policy and error replacement.
 */
#pragma once
#include <stddef.h>
#include <stdint.h>

/// 严格读取一个标量（允许 NUL）；非法或截断返回零，不改可选输出。
/// Read one strict scalar (including NUL); return zero on invalid or truncated input and leave optional output unchanged.
size_t re_utf8_read_scalar(const char *text, size_t len, uint32_t *cp);

/// 文本叶及旧 C 字符串正文另拒绝嵌入 NUL。/ Text leaves and legacy C-string bodies also reject embedded NUL.
static inline size_t re_utf8_read_nonzero(const char *text,size_t len,uint32_t *cp) {
    return len && *text ? re_utf8_read_scalar(text,len,cp) : 0;
}

/// 编码调用者已验证的标量。/ Encode a caller-validated scalar.
size_t re_utf8_encode_scalar(uint32_t c, char out[4]);
