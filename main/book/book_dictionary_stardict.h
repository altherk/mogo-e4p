/*
 * SPDX-FileCopyrightText: 2026 mogo
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * 中文：StarDict 2.4.2 纯文本词库读取器，仅供 book_dictionary 内部格式分发使用。
 *      只读取，不写卡；解析 .ifo 元数据、.idx 变长索引与 .dict 数据。
 * English: StarDict 2.4.2 plain-text reader for internal format dispatch by book_dictionary.
 *          Read-only; parses .ifo metadata, .idx variable index and .dict data.
 */
#pragma once
#include "book_dictionary.h"
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/// 路径是否为可作为 StarDict 入口的 .ifo 文件。/ Whether the path is a usable .ifo entry.
bool book_stardict_is_ifo(const char *path);

/// 读取 .ifo 元数据（词数、索引长度、书名、sametypesequence）到调用方缓冲。
/// Parse .ifo metadata (word count, index size, book name, same-type sequence).
bool book_stardict_parse_ifo(const char *path, uint32_t *word_count, uint32_t *idx_size,
                             char *book_name, size_t name_cap, char *same_seq, size_t seq_cap);

/// 由 .ifo 路径推导 .idx 与 .dict 路径。/ Derive .idx and .dict paths from the .ifo path.
bool book_stardict_data_paths(const char *ifo_path, char *idx_path, size_t idx_cap,
                              char *dict_path, size_t dict_cap);

/// 执行一次 StarDict 查询，填充与 MGDICT 相同的 result 结构。
/// Perform one StarDict lookup, filling the same result structure as MGDICT.
book_dictionary_status_t book_stardict_lookup(const char *ifo_path, const char *query,
    book_dictionary_result_t *result, book_dictionary_cancel_fn cancelled, void *context);

#ifdef __cplusplus
}
#endif
