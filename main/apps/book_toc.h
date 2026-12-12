/* SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：阅读目录独立页面的布局、绘制与命中定义。
 * English: Layout, rendering and hit testing for the standalone reading directory.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>
#include "epdiy.h"

#define BOOK_TOC_ROWS 7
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
#define BOOK_TOC_TOGGLE_BASE (-32)

typedef enum {
    BOOK_TOC_JUMP_MODE_PROGRESS = 0, ///< 跳到全书阅读进度 / Jump to whole-book reading progress
    BOOK_TOC_JUMP_MODE_TOC = 1,      ///< 跳到目录分页位置 / Jump to a TOC listing page
} book_toc_jump_mode_t;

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
int book_toc_hit(uint16_t x, uint16_t y, int page, size_t chapters);
int book_toc_jump_hit(uint16_t x, uint16_t y);
int book_toc_jump_percent(uint16_t x);
int book_toc_page_from_percent(int percent, int pages);
EpdRect book_toc_row_rect(int row);
void book_toc_render(uint8_t *fb, const char *book_title, size_t chapters,
                     size_t current, int page, unsigned reading_percent,
                     const char *message);
void book_toc_render_jump(uint8_t *fb, book_toc_jump_mode_t mode,
                          size_t chapters, int percent,
                          const char *preview_label, const char *preview_title);
