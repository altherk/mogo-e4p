/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：与格式与页面无关的文档目录层级及可见行映射。
 * English: Format- and UI-independent document TOC hierarchy and visible-row mapping.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RE_TOC_LEVELS 6u
#define RE_TOC_MAX_ENTRIES 8192u

/// 目录项的有效层级，自零起且不超过六层。/ Zero-based level within the six supported layers.
static inline uint8_t re_toc_bound_level(size_t level) {
    return (uint8_t)(level < RE_TOC_LEVELS ? level : RE_TOC_LEVELS - 1u);
}

typedef uint8_t (*re_toc_level_fn)(size_t entry);

typedef struct {
    size_t count, visible; ///< 原始条数与可见行数 / Source and visible counts
    size_t closed_count; ///< 已折叠的组数 / Number of collapsed groups
    uint8_t closed[(RE_TOC_MAX_ENTRIES + 7u) / 8u]; ///< 按原始条目编号存位图 / Bitmap keyed by immutable source indices
} re_toc_view_t;

/// 重置为空或完整展开的新目录。/ Initialize an empty or fully expanded directory.
void re_toc_view_reset(re_toc_view_t *view, size_t count);
/// 指定目录项是否有子级、是否折叠；不依赖显示行号。/ Query children or collapse state by source index.
bool re_toc_view_has_children(const re_toc_view_t *view, size_t entry, re_toc_level_fn level);
bool re_toc_view_closed(const re_toc_view_t *view, size_t entry);
/// 展开所有祖先或切换组的折叠状态；此后行号可能改变。/ Reveal ancestors or toggle a group, potentially changing row indices.
void re_toc_view_reveal(re_toc_view_t *view, size_t entry, re_toc_level_fn level);
bool re_toc_view_toggle(re_toc_view_t *view, size_t entry, re_toc_level_fn level);
/// 只读解析一段连续可见行，条目编号不会被折叠层级改写。/ Resolve a contiguous visible window without changing source indices.
size_t re_toc_view_window(const re_toc_view_t *view, size_t row, size_t *entries, size_t capacity,
                          re_toc_level_fn level);
/// 返回条目的可见行；隐藏或越界时返回 SIZE_MAX。/ Return an entry's visible row, or SIZE_MAX when hidden or out of range.
size_t re_toc_view_row(const re_toc_view_t *view, size_t entry, re_toc_level_fn level);
