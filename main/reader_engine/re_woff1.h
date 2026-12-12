/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：有界还原 EPUB 内嵌 WOFF1 到普通 SFNT 内存字体。
 * English: Bounded reconstruction of embedded WOFF1 as a regular in-memory SFNT font.
 */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#define RE_WOFF1_WORK_BUDGET (64u * 1024u)
/// 校验封装和目录，成功时返回 SFNT 精确大小（不解压表）。/ Validate the envelope and return its exact SFNT size, without inflating tables.
esp_err_t re_woff1_size(const void *src, size_t src_size, size_t limit, size_t *sfnt_size);
/// 写入与原件不重叠的目标缓冲；失败不得使用目标。/ Decode into a disjoint output buffer; discard output on error.
esp_err_t re_woff1_unpack(const void *src, size_t src_size, void *dst, size_t dst_size, size_t reserve);
