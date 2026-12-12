/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：以先序目录和折叠位图计算显示行，不移动书源条目或持久化界面状态。
 * English: Project a preorder TOC and collapse bitmap into rows without moving entries or persisting UI state.
 */
#include "re_toc.h"

void re_toc_view_reset(re_toc_view_t *view, size_t count) {
    *view = (re_toc_view_t){ .count = count, .visible = count };
}

bool re_toc_view_has_children(const re_toc_view_t *view, size_t entry, re_toc_level_fn level) {
    return view->count <= RE_TOC_MAX_ENTRIES && level && entry < view->count &&
           entry + 1 < view->count && level(entry + 1) > level(entry);
}

bool re_toc_view_closed(const re_toc_view_t *view, size_t entry) {
    return entry < view->count && entry < RE_TOC_MAX_ENTRIES && (view->closed[entry / 8u] & (1u << (entry % 8u)));
}

static void set_closed(re_toc_view_t *view, size_t entry, bool closed) {
    if (entry >= RE_TOC_MAX_ENTRIES || re_toc_view_closed(view, entry) == closed) return;
    if (closed) { view->closed[entry / 8u] |= (uint8_t)(1u << (entry % 8u)); ++view->closed_count; }
    else { view->closed[entry / 8u] &= (uint8_t)~(1u << (entry % 8u)); --view->closed_count; }
}

// 折叠组后的首个同级或祖先结束跳过；子组的折叠状态不丢失。/ Skip to the next sibling or ancestor without losing nested collapse state.
static size_t next_entry(const re_toc_view_t *view, size_t entry, re_toc_level_fn level) {
    if (!re_toc_view_closed(view, entry)) return entry + 1;
    uint8_t parent = level(entry);
    while (++entry < view->count && level(entry) > parent) {}
    return entry;
}

static void rebuild(re_toc_view_t *view, re_toc_level_fn level) {
    if (!view->closed_count) { view->visible = view->count; return; }
    size_t rows = 0;
    for (size_t i = 0; i < view->count; i = next_entry(view, i, level)) ++rows;
    view->visible = rows;
}

bool re_toc_view_toggle(re_toc_view_t *view, size_t entry, re_toc_level_fn level) {
    if (!re_toc_view_has_children(view, entry, level)) return false;
    set_closed(view, entry, !re_toc_view_closed(view, entry));
    rebuild(view, level);
    return true;
}

void re_toc_view_reveal(re_toc_view_t *view, size_t entry, re_toc_level_fn level) {
    if (!level || entry >= view->count || !view->closed_count) return;
    uint8_t depth = level(entry);
    for (size_t i = entry; depth && i; ) {
        --i;
        uint8_t ancestor = level(i);
        if (ancestor < depth) { set_closed(view, i, false); depth = ancestor; }
    }
    rebuild(view, level);
}

size_t re_toc_view_window(const re_toc_view_t *view, size_t row, size_t *entries, size_t capacity,
                          re_toc_level_fn level) {
    if (row >= view->visible || !capacity || !entries) return 0;
    size_t used = 0;
    if (!view->closed_count) {
        while (row < view->count && used < capacity) entries[used++] = row++;
        return used;
    }
    if (!level) return 0;
    size_t i = 0;
    while (row--) i = next_entry(view, i, level);
    while (i < view->count && used < capacity) {
        entries[used++] = i;
        i = next_entry(view, i, level);
    }
    return used;
}

size_t re_toc_view_row(const re_toc_view_t *view, size_t entry, re_toc_level_fn level) {
    if (entry >= view->count) return SIZE_MAX;
    if (!view->closed_count) return entry;
    if (!level) return SIZE_MAX;
    size_t row = 0;
    for (size_t i = 0; i <= entry; i = next_entry(view, i, level), ++row) if (i == entry) return row;
    return SIZE_MAX;
}
