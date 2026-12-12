/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：GBK、Big5 共用的只读定长分组查表，无缓存、分配或文件 I/O。
 * English: Read-only fixed-block lookup shared by GBK and Big5; no cache, allocation or file I/O.
 */
#pragma once
#include <stdint.h>

/// 输入已校验表内下标；后两个零字节供位域安全预读。/ Caller validates the index; two trailing zero bytes permit safe bit-field read-ahead.
uint16_t book_text_table_read(const uint16_t *offsets,const uint8_t *modes,const uint8_t *data,unsigned index);
