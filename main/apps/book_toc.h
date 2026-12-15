/* SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: Apache-2.0 AND GPL-3.0-only
 *
 * 中文：阅读目录三标签页（目录 / 书签 / 划线）的布局、纯绘制与命中定义；新增原创部分适用 GPL-3.0-only。
 * English: Layout, pure painting and hit testing for the unified 3-tab reading directory (Chapters / Bookmarks / Highlights); new original portions are GPL-3.0-only.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "epdiy.h"

#define BOOK_TOC_ROWS 9
#define BOOK_TOC_BOOKMARK_ROWS 7
#define BOOK_TOC_BOOKMARK_EDIT_ROWS 6
#define BOOK_TOC_HIGHLIGHT_ROWS 5
#define BOOK_TOC_HIGHLIGHT_EDIT_ROWS 4

#define BOOK_TOC_BACK (-2)
#define BOOK_TOC_PREV (-3)
#define BOOK_TOC_NEXT (-4)
#define BOOK_TOC_SKIP_PREV (-5)
#define BOOK_TOC_SKIP_NEXT (-6)
#define BOOK_TOC_JUMP (-7)
#define BOOK_TOC_JUMP_CANCEL (-8)
#define BOOK_TOC_JUMP_CONFIRM (-9)
#define BOOK_TOC_JUMP_TRACK (-10)
#define BOOK_TOC_PAGE_JUMP (-11)
#define BOOK_TOC_JUMP_DEC (-12)
#define BOOK_TOC_JUMP_INC (-13)
#define BOOK_TOC_EDIT_TOGGLE (-14)
#define BOOK_TOC_SELECT_ALL (-15)
#define BOOK_TOC_DELETE_SELECTED (-16)
#define BOOK_TOC_CONFIRM_CANCEL (-17)
#define BOOK_TOC_CONFIRM_DELETE (-18)
#define BOOK_TOC_TAB_0 (-20)
#define BOOK_TOC_TAB_1 (-21)
#define BOOK_TOC_TAB_2 (-22)
#define BOOK_TOC_TOGGLE_BASE (-32)

typedef enum {
    BOOK_TOC_TAB_CHAPTERS = 0,   ///< 目录 / Directory
    BOOK_TOC_TAB_BOOKMARKS = 1,  ///< 书签 / Bookmarks
    BOOK_TOC_TAB_HIGHLIGHTS = 2, ///< 划线 / Highlights
    BOOK_TOC_TAB_COUNT = 3,
} book_toc_tab_t;

typedef enum {
    BOOK_TOC_JUMP_MODE_PROGRESS = 0, ///< 跳到全书阅读进度 / Jump to whole-book reading progress
    BOOK_TOC_JUMP_MODE_TOC = 1,      ///< 跳到目录分页位置 / Jump to a TOC listing page
} book_toc_jump_mode_t;

typedef struct {
    const char *title;
    unsigned page, chapter;
    bool current, selected;
} book_toc_bookmark_item_t;

typedef struct {
    const book_toc_bookmark_item_t *items;
    int count, page, pages;
    size_t total_count, selected_count;
    bool edit, read_error, confirm, delete_error;
} book_toc_bookmarks_view_t;

typedef struct {
    const char *quote;
    const char *note;
    const char *chapter_title;
    unsigned chapter;
    bool selected;
} book_toc_highlight_item_t;

typedef struct {
    const book_toc_highlight_item_t *items;
    int count, page, pages;
    size_t total_count, selected_count;
    bool available, edit, confirm, delete_error;
} book_toc_highlights_view_t;

/// 关书时丢弃当前书的显示状态。/ Discard the current book's display state on close.
void book_toc_clear(void);
/// 保留本次阅读的折叠偏好并展开当前条目祖先，返回页码。/ Reveal the current entry and return its page, retaining other folds for this session.
int book_toc_prepare(size_t count, size_t current);
/// 读取当前可见行数；不改变原书条目与顺序。/ Query the visible row count without changing source order or numbering.
size_t book_toc_visible_count(size_t count);
/// 非绘制阶段预读此页的缺省 spine 标题。/ Prepare uncached spine headings outside paint.
void book_toc_warm_page(int page, size_t count);
/// 展开或折叠命中组；返回该组当前页的位置，非法操作返回 -1。/ Toggle a hit group and return its page, or -1 for an invalid action.
int book_toc_toggle(int hit);
int book_toc_pages(size_t chapters);

/// 目录 Tab 命中测试（兼容旧调用入口）。/ Hit-test the Chapters tab (legacy entry point).
int book_toc_hit(uint16_t x, uint16_t y, int page, size_t chapters);
/// 三标签页统一命中测试：返回控制码、BOOK_TOC_TAB_0..2、折叠码或可见行号/章号。
/// Unified 3-tab hit test returning control codes, tab codes, fold toggle codes, or chapter/row indices.
int book_toc_hit_tab(uint16_t x, uint16_t y, book_toc_tab_t tab,
                     int chapter_page, size_t chapters,
                     const book_toc_bookmarks_view_t *bookmarks,
                     const book_toc_highlights_view_t *highlights);
int book_toc_jump_hit(uint16_t x, uint16_t y);
int book_toc_confirm_hit(uint16_t x, uint16_t y);
int book_toc_jump_percent(uint16_t x);
int book_toc_page_from_percent(int percent, int pages);
EpdRect book_toc_row_rect(int row);
EpdRect book_toc_jump_modal_rect(void);
EpdRect book_toc_confirm_modal_rect(void);

/// 统一绘制目录 / 书签 / 划线三标签页（纯绘制，font_scale_pct 钳位至 100..130）。
/// Pure paint for the unified 3-tab TOC view (font_scale_pct clamped to 100..130).
void book_toc_render_view(uint8_t *fb, const char *book_title, book_toc_tab_t tab,
                          int font_scale_pct, size_t chapters, size_t current,
                          int chapter_page, unsigned reading_percent, const char *message,
                          const book_toc_bookmarks_view_t *bookmarks,
                          const book_toc_highlights_view_t *highlights);
/// 兼容入口：按默认 100% 字号绘制目录 Tab。/ Compatibility wrapper painting the Chapters tab at 100% scale.
void book_toc_render(uint8_t *fb, const char *book_title, size_t chapters,
                     size_t current, int page, unsigned reading_percent,
                     const char *message);
void book_toc_render_jump(uint8_t *fb, book_toc_jump_mode_t mode,
                          size_t chapters, int percent,
                          const char *preview_label, const char *preview_title);
void book_toc_render_delete_confirm(uint8_t *fb, book_toc_tab_t tab,
                                    size_t selected_count, bool delete_error);
