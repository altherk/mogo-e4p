/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：离线词典目录清单（含子文件夹递归）、启用开关与查询顺序持久化。
 * English: Offline dictionary catalog (including subfolders), enable flags and lookup order.
 */
#pragma once
#include "book_dictionary.h"
#include <stdbool.h>
#include <stddef.h>

#define BOOK_DICT_CATALOG_MAX 24u
#define BOOK_DICT_REL_MAX 96u
#define BOOK_DICT_NAME_MAX 96u

typedef struct {
    char rel[BOOK_DICT_REL_MAX];   ///< 相对 /sdcard/dictionaries 的路径 / Path relative to dictionaries root
    char name[BOOK_DICT_NAME_MAX]; ///< 卡片与设置页显示名 / Display name
    bool enabled;                  ///< 是否参与查词 / Whether lookup uses this dictionary
} book_dictionary_item_t;

/// 扫描指定词库根目录并按已保存顺序返回；未记录的新词库默认启用并追加到末尾。
/// Scan a dictionary root in saved order; newly found ones default enabled and append at the end.
size_t book_dictionary_catalog_list_at(const char *root, book_dictionary_item_t *out, size_t cap);

/// 扫描 /sdcard/dictionaries 并按已保存顺序返回。
/// Scan /sdcard/dictionaries in saved order.
size_t book_dictionary_catalog_list(book_dictionary_item_t *out, size_t cap);

/// 统计词库总数与启用数（内部使用堆缓冲，不在调用方任务栈上分配大数组）。
/// Count dictionaries and enabled ones using heap scratch instead of caller stack arrays.
void book_dictionary_catalog_counts(size_t *enabled, size_t *total);

/// 持久化启用开关与查询顺序；items 顺序即下次查词顺序。
/// Persist enable flags and lookup order; array order is the next lookup order.
bool book_dictionary_catalog_save(const book_dictionary_item_t *items, size_t count);

/// 按语种取指定根目录第 index 个启用的候选词库完整路径；false 表示没有更多候选。
/// Resolve the index-th enabled candidate path under root; false when exhausted.
bool book_dictionary_catalog_candidate_at(const char *root, book_dictionary_kind_t kind,
    size_t index, char *path, size_t capacity);

/// 按语种取 /sdcard/dictionaries 第 index 个启用的候选词库完整路径。
/// Resolve the index-th enabled candidate path under /sdcard/dictionaries.
bool book_dictionary_catalog_candidate(book_dictionary_kind_t kind, size_t index, char *path, size_t capacity);
