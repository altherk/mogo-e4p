/* SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：单任务查询交还；任务仅拥有复制的查询，不借用章节。
 * English: Single-job lookup handoff; the worker owns copied queries, never chapter pointers. */
#pragma once
#include "book_dictionary.h"
/// 重请求先交还旧任务，锁屏/拔卡/离页必须调用取消。/ Drain old work before replacement; cancel before lock, media loss or exit.
bool reader_dictionary_start(book_dictionary_kind_t kind, const char *query);
/// 仅查询指定序号的启用词典，供来源切换使用；序号越界时返回 false。
/// Query only the enabled dictionary at index, for source switching; false when out of range.
bool reader_dictionary_start_at(book_dictionary_kind_t kind, const char *query, size_t candidate_index);
/// 当前语种启用词典数。/ Number of enabled dictionaries for the language.
size_t reader_dictionary_candidate_count(book_dictionary_kind_t kind);
/// 上次 poll 交还结果命中的候选序号；没有命中时为 0。/ Candidate index of the last delivered result.
size_t reader_dictionary_matched_index(void);
bool reader_dictionary_poll(book_dictionary_result_t *result);
void reader_dictionary_cancel(void);
