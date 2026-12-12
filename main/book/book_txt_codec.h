/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：TXT 的无 I/O 编码探测与单元转码。
 * English: I/O-free TXT encoding detection and unit conversion.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    BOOK_TXT_UTF8 = 0, ///< UTF-8 / UTF-8
    BOOK_TXT_GBK, ///< 旧 GBK / Legacy GBK
    BOOK_TXT_UTF16LE, ///< 小端 UTF-16 / Little-endian UTF-16
    BOOK_TXT_UTF16BE, ///< 大端 UTF-16 / Big-endian UTF-16
    BOOK_TXT_GB18030, ///< GB18030 / GB18030
    BOOK_TXT_BIG5, ///< Big5（含 HKSCS）/ Big5 including HKSCS
} book_txt_encoding_t;

/// 单元对应一个或两个标量；extra 为 0 表示无第二标量。/ A source unit gives one or two scalars; a zero extra means none.
typedef struct { uint32_t cp, extra; } book_txt_unit_t;
/// 验证一个 UTF-8 标量；无效时消费一个字节。/ Validate one UTF-8 scalar; consume one byte on error.
size_t book_txt_utf8_one(const unsigned char *s, size_t n, uint32_t *cp);
/// 编码一个标量，将 NUL 替换为 U+FFFD。/ Encode one scalar, replacing NUL with U+FFFD.
size_t book_txt_utf8_encode(uint32_t cp, char out[4]);
/// 解码一个源单元并返回消费的字节数。/ Decode one source unit and return the consumed byte count.
size_t book_txt_decode(book_txt_encoding_t enc, const unsigned char *s, size_t n, book_txt_unit_t *unit);
/// 根据主要样本探测编码；size 可含跨样本单元的最多 3 个后续字节。/ Detect from the main sample; size may include up to three lookahead bytes.
book_txt_encoding_t book_txt_detect_encoding(const unsigned char *s, size_t size, size_t sample, uint32_t *bom);
/// 是否采用 UTF-16 码元。/ Whether this encoding uses UTF-16 code units.
bool book_txt_is_utf16(book_txt_encoding_t enc);
