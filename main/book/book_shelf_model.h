/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 从阅读页提取的书架条目、筛选、排序和批量选择规则；不访问存储或绘图。
 * Shelf entries, filtering, sorting and selection extracted from the reader page; no I/O or painting.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "book_path.h"

typedef struct {
    char name[256];                 ///< 显示书名。/ Display title.
    char author[128];               ///< 作者。/ Author.
    char path[BOOK_STORE_PATH_MAX]; ///< 完整书源路径。/ Full source path.
    uint32_t size;                 ///< 文件字节数。/ File size in bytes.
    int64_t modified;              ///< 枚举时的文件修改时间，不持久化。/ Source mtime at enumeration, not persisted.
    uint16_t chapter;              ///< 已保存章节。/ Saved chapter.
    bool is_flash;                 ///< 内置存储标记。/ Internal-storage marker.
    bool has_progress;             ///< 已有阅读记录。/ Saved reading progress exists.
    uint8_t pct;                   ///< 已保存百分比。/ Saved percentage.
    uint32_t recent;               ///< 最近阅读顺序。/ Recent-reading order.
    bool selected;                 ///< 批量选择。/ Batch selection.
    bool removed;                  ///< 已删文件待清理。/ Deleted file awaiting cleanup.
    bool search_match;             ///< 已计算的搜索匹配结果。/ Precomputed search match.
    bool favorite;                 ///< 收藏标记。/ Favorite marker.
    uint32_t category_id;          ///< 当前扫描从路径推导的显示 ID，零为根目录。/ Display ID derived from this scan; zero means root.
    bool author_checked;           ///< 本次扫描已核对作者，不持久化占位文案。/ Author resolved this scan; never persist placeholders.
    bool author_pending;           ///< 已查得、待当前页合并显示；不持久化。/ Resolved but not yet revealed in the current page batch; RAM only.
    bool new_book;                 ///< 本次完整扫描新发现。/ Newly discovered by this complete scan.
} book_shelf_entry_t;

typedef enum {
    BOOK_SHELF_SORT_NAME = 0,   ///< 按名称。/ Sort by display title.
    BOOK_SHELF_SORT_RECENT = 1, ///< 按最近阅读。/ Sort by recent reading.
    BOOK_SHELF_SORT_ADDED = 2,  ///< 按最近添加（文件修改时间）。/ Sort by recently added (file mtime).
    BOOK_SHELF_SORT_COUNT,
} book_shelf_sort_t;

/// 书架默认阅读状态分类：已读为进度 100%，未读含未读完与未开始。
/// Built-in reading-state categories: finished means 100%, unread includes partial and untouched books.
typedef enum {
    BOOK_SHELF_READ_ALL = 0,
    BOOK_SHELF_READ_FINISHED = 1,
    BOOK_SHELF_READ_UNFINISHED = 2,
    BOOK_SHELF_READ_COUNT,
} book_shelf_read_state_t;

/// 保留的分类选择 ID，用于把默认阅读状态分类记进原有书库偏好。
/// Reserved selection IDs so built-in reading-state categories reuse the existing shelf preference.
#define BOOK_SHELF_READ_ID_FINISHED   (UINT32_MAX - 1u)
#define BOOK_SHELF_READ_ID_UNFINISHED (UINT32_MAX - 2u)

typedef struct {
    const char *root;          ///< 书架根目录，调用期间借用。/ Shelf root borrowed for the call.
    const char *category_path; ///< 已选目录；NULL 表示全部。/ Selected folder; NULL means all.
    bool uncategorized;       ///< 仅未分类书籍，优先于目录。/ Uncategorized only, before folder selection.
    int filter;               ///< 原筛选值：0 全部、1 卡、2 内置。/ Existing filter: 0 all, 1 card, 2 flash.
    bool recent_sort;         ///< 兼容旧字段：等同于 BOOK_SHELF_SORT_RECENT。/ Legacy flag matching BOOK_SHELF_SORT_RECENT.
    uint8_t sort_mode;        ///< 排序模式（book_shelf_sort_t）。/ Sort mode (book_shelf_sort_t).
    bool logical_categories;  ///< 分类按稳定ID而非文件夹筛选。/ Filter by stable IDs rather than folders.
    uint32_t category_id;     ///< 逻辑分类ID，未分类由uncategorized区分。/ Logical category ID; uncategorized is selected separately.
    uint8_t read_state;       ///< 默认阅读状态分类（book_shelf_read_state_t），0 为不过滤。/ Built-in read-state filter, 0 disables it.
} book_shelf_query_t;

/// 条目是否读完；无进度视为未读。/ Whether an entry is finished; missing progress counts as unread.
static inline bool book_shelf_entry_finished(const book_shelf_entry_t *entry) {
    return entry && entry->has_progress && entry->pct >= 100;
}

/// 规范化查询排序模式，兼容仅设置 recent_sort 的调用方。/ Resolve effective sort mode, keeping legacy recent_sort callers working.
static inline book_shelf_sort_t book_shelf_query_sort_mode(const book_shelf_query_t *query) {
    if (!query) return BOOK_SHELF_SORT_NAME;
    if (query->sort_mode < BOOK_SHELF_SORT_COUNT &&
        (query->sort_mode != BOOK_SHELF_SORT_NAME || !query->recent_sort)) {
        return (book_shelf_sort_t)query->sort_mode;
    }
    return query->recent_sort ? BOOK_SHELF_SORT_RECENT : BOOK_SHELF_SORT_NAME;
}

/// 复用原目录边界规则；无文件访问。/ Apply the original folder boundary rules without I/O.
bool book_shelf_category_matches(const book_shelf_query_t *query, const char *path);
/// 判断条目是否属于当前分类与来源筛选范围（不含搜索词匹配）。/ Check category and source scope without search_match.
bool book_shelf_scope_matches(const book_shelf_query_t *query, const book_shelf_entry_t *entry);
/// 复用原可见性规则，不额外剔除待清理条目。/ Apply original visibility rules, including pending cleanup entries.
bool book_shelf_matches(const book_shelf_query_t *query, const book_shelf_entry_t *entry);
/// 原排序比较规则；不修改条目或查询。/ Original ordering without changing entries or query.
int book_shelf_compare(const book_shelf_query_t *query, const book_shelf_entry_t *a, const book_shelf_entry_t *b);
/// 原地排序并返回可见前缀长度；仅单 UI 任务同步调用，不分配内存。
/// Sort in place and return the visible prefix; synchronous single-UI-task calls only, with no allocation.
int book_shelf_sort(book_shelf_entry_t *entries, int count, const book_shelf_query_t *query);
/// 计入不可见条目的已选状态。/ Include selected entries outside the visible prefix.
size_t book_shelf_selected_count(const book_shelf_entry_t *entries, int count);
/// 清除全部选择。/ Clear all selection.
void book_shelf_clear_selection(book_shelf_entry_t *entries, int count);
/// 只切换可见前缀内的条目。/ Toggle an entry only within the visible prefix.
void book_shelf_toggle_selection(book_shelf_entry_t *entries, int visible_count, int index);
/// 选中批量页的可见条目，保留其他页的选择。/ Select a visible batch page, preserving other selections.
void book_shelf_select_page(book_shelf_entry_t *entries, int visible_count, int page, int rows);
