/* SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：有界的离线词库查询，无字体、UI 或网络依赖。
 * English: Bounded offline lookup without font, UI or network dependencies. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define BOOK_DICTIONARY_RAW_MAX 8192u
#define BOOK_DICTIONARY_QUERY_MAX 128u
/// 单次查询最多顺次尝试的词库数，防止目录异常时无界扫描。
/// Maximum dictionaries tried in one lookup so an abnormal directory cannot scan without bound.
#define BOOK_DICTIONARY_CANDIDATE_MAX 32u

typedef enum { BOOK_DICTIONARY_OK, BOOK_DICTIONARY_MISSING, BOOK_DICTIONARY_NOT_FOUND,
    BOOK_DICTIONARY_UNSUPPORTED, BOOK_DICTIONARY_CORRUPT, BOOK_DICTIONARY_IO,
    BOOK_DICTIONARY_CANCELLED, BOOK_DICTIONARY_BUSY } book_dictionary_status_t;
typedef enum { BOOK_DICTIONARY_CHINESE, BOOK_DICTIONARY_EN_ZH, BOOK_DICTIONARY_EN_EN } book_dictionary_kind_t;
typedef struct {
    book_dictionary_status_t status;
    book_dictionary_kind_t kind;
    char query[129], reading[512], definition[5632], example[1024], variant[129], source[160];
} book_dictionary_result_t;
typedef bool (*book_dictionary_cancel_fn)(void *context);
/// 中文兼容旧目录；英文仅使用独立手工文件。按顺序取第 index 个候选词库：手工文件与中文旧目录在前，
/// 随后是 dictionaries 目录内按字典序排列的 StarDict .ifo；没有任何词库时 index 0 仍返回默认手工路径。
/// Chinese keeps legacy paths; English uses standalone files only. The index-th candidate comes from manual/legacy
/// files first, then lexicographically sorted StarDict .ifo entries; index 0 is the default manual path when none exist.
bool book_dictionary_candidate_path(const char *root, book_dictionary_kind_t kind, size_t index,
    char *path, size_t capacity);
/// 首个候选词库路径，等价于 candidate_path(index=0)。/ First candidate path, equivalent to candidate_path(index=0).
bool book_dictionary_path(const char *root, book_dictionary_kind_t kind, char *path, size_t capacity);
/// 每次独立只读打开并关闭；取消回调仅观察调用方令牌。/ Open and close read-only per lookup; cancellation observes caller tokens only.
book_dictionary_status_t book_dictionary_lookup(const char *path, const char *query,
    book_dictionary_result_t *result, book_dictionary_cancel_fn cancelled, void *context);
