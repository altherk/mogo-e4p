/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：从 Palm 系列 INDX 提取 NCX 层级，不解释各格式的正文坐标。
 * English: Read NCX hierarchy from Palm-family INDX tables without resolving body coordinates.
 */
#pragma once
#include "book_kf8_indx.h"

#define BOOK_PALM_NCX_TITLE 160u

typedef struct {
    uint32_t pos; ///< 解压后的源位置，缺失为 UINT32_MAX / Decompressed source position, or UINT32_MAX
    uint32_t fid, offset; ///< KF8 的片段号和片段内地址，片段号缺失为 UINT32_MAX / KF8 fragment and offset; absent fragment is UINT32_MAX
    const char *title; ///< 已校验的 UTF-8，空条目为 NULL / Validated UTF-8, or NULL for an untitled node
} book_palm_ncx_target_t;

/// 按先序访问标题；无标题父项自动提升其子级。标签内的目标由格式适配层解析。
/// Visit titles in preorder, promoting children of untitled nodes. The format adapter resolves targets.
typedef esp_err_t (*book_palm_ncx_visit_fn)(void *ctx, const book_palm_ncx_target_t *target, uint8_t level);
esp_err_t book_palm_ncx_walk(uint32_t index_record, uint32_t record_count, uint32_t encoding,
                              size_t max_entries, kf8_read_record_fn read_record, void *source,
                              book_palm_ncx_visit_fn visit, void *user);
