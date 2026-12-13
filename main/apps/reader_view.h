/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：阅读页纯绘制组件，不拥有会话、刷新策略或读书源。
 * English: Pure reader page painting, without session state, presentation policy, or book I/O.
 */
#pragma once
#include "book/reader_chrome.h"
#include "epdiy.h"
#include "ui/ui_reader_dictionary.h"
#include "ui/ui_reader_highlight.h"
#include <stddef.h>
#include <stdint.h>

#define READER_FOOTER_PROGRESS_SPACE 19

#define READER_BOOKMARK_SHEET_TOP 560
#define READER_BOOKMARK_VISIBLE_ROWS 6

typedef struct {
    char title[96];
    unsigned page,chapter; ///< 已准备的页号／章号（从 1 起）；0 表示无页号。/ Prepared one-based page/chapter; zero means no page number.
    bool current,selected;
} reader_view_bookmark_row_t;
typedef struct {
    reader_view_bookmark_row_t row[READER_BOOKMARK_VISIBLE_ROWS];
    int step,row_count,page,pages;
    size_t selected_count;
    bool edit,read_error,confirm,delete_error;
} reader_view_bookmarks_t;
/// 共用书签列表几何；step 取自 reader_view_bookmark_step。/ Shared bookmark geometry; obtain step from reader_view_bookmark_step.
int reader_view_bookmark_step(int scale);
int reader_view_bookmark_rows(int step,bool edit);
EpdRect reader_view_bookmark_rect(int step,int row);
/// 仅画书签快照；fit_title 只度量当前字体并剪裁局部副本。/ Paint a prepared snapshot; fit_title only measures the active face and trims its local copy.
void reader_view_bookmarks(uint8_t *fb,const reader_view_bookmarks_t *sheet,void (*fit_title)(char *,int,int));

/// 只绘制已有正文之外的书签标记，不改行列位置。/ Paint the bookmark outside the body without moving lines or columns.
void reader_view_bookmark(uint8_t *fb,EpdRect body,int top,int screen_width);
/// 仅补画页眉；状态栏下方与全屏顶部共用此位置规则。/ Paint the header with the same positioning in full frames and status-band refreshes.
void reader_view_header(uint8_t *fb,const reader_chrome_data_t *data,int width,int height,bool statusbar,bool background);
/// 仅补画页脚；数据为 NULL 时隐藏文字槽，保留可选进度线。/ Paint only the footer. NULL hides text slots and keeps the optional progress line.
void reader_view_footer(uint8_t *fb,EpdRect track,bool bar,unsigned progress,const reader_chrome_data_t *data);
/// 收集达到指定可见面积的已解码插图边界。/ Collect decoded art meeting the requested visible pixel area.
unsigned reader_view_art_regions(size_t page,EpdRect body,int leading_top,bool background,
                                 int min_pixels,EpdRect *out,unsigned capacity);
/// 绘制已准备的插图；缺图时 notice.x/y 是提示中心，width/height 为可用空间。
/// Paint prepared art; for missing art, notice.x/y are the label center and width/height its available space.
void reader_view_illustration(uint8_t *fb,EpdRect slot,EpdRect notice,int leading_top,bool leading,
    const uint8_t *gray,int width,int height,bool comic);
/// 在正文反色前绘制已保存划线，可由当前章投影坐标。/ Paint saved highlights before body inversion, optionally projecting onto the active chapter.
void reader_view_saved_marks(uint8_t *fb,size_t page,const book_highlights_t *marks,uint16_t chapter,
    uint32_t skip_id,bool reading_line,ui_highlight_range_fn project);
/// 反色后补选区及字典卡片；划线菜单优先于释义。/ Add selection and dictionary sheet after inversion, prioritizing the highlight menu.
void reader_view_selection(uint8_t *fb,size_t page,bool notice,const reader_selection_t *selection,
    const ui_reader_highlight_menu_t *menu,const ui_reader_dictionary_t *dictionary,const book_dictionary_result_t *result);
#define READER_DICTIONARY_HISTORY_MAX 128u
/// 用已返回的释义更新独立面板；不查询字典、不触摸章节。/ Update the sheet from a completed lookup without performing a lookup or accessing the chapter.
void reader_view_dictionary_ready(ui_reader_dictionary_t *view,const book_dictionary_result_t *result,size_t depth);
/// 使用固定深度的页历史翻页，拒绝过期的边界动作。/ Traverse bounded definition history, rejecting stale actions at either boundary.
bool reader_view_dictionary_step(ui_reader_dictionary_t *view,const book_dictionary_result_t *result,
    size_t history[READER_DICTIONARY_HISTORY_MAX],size_t *depth,ui_dictionary_action_t action);
/// 选区两个端点的命中框，拖动方向由事件层决定。/ Hit either selection handle; the event layer owns the drag direction.
bool reader_view_selection_handle(const reader_selection_t *selection,const book_layout_glyph_t *glyphs,
    size_t count,int x,int y,bool *first);
/// 计算划线工具菜单所依附的选区外框。/ Compute the selection rectangle that anchors the highlight menu.
EpdRect reader_view_selection_bounds(const reader_selection_t *selection,const book_layout_glyph_t *glyphs,
    size_t count,int width,int height);
/// 反相区间不碰 4bpp 相邻像素。/ Invert an area without disturbing adjacent packed pixels.
void reader_night_invert(uint8_t *fb,EpdRect bounds);
typedef struct {
    EpdRect bounds,body,progress_track;
    size_t page;
    int bookmark_top;
    size_t chapter;
    unsigned progress,notice_font;
    uint32_t selected_highlight;
    bool statusbar,night,marked,progress_bar,reading_line,dictionary_notice,landscape_muted;
    const reader_chrome_data_t *header,*footer;
    int header_height,leading_top;
    bool header_background,art_hidden,art_background;
    size_t current_page; ///< 准备插图的可见页 / Visible page for which art was prepared
    const book_highlights_t *highlights;
    const reader_selection_t *selection;
    const ui_reader_highlight_menu_t *highlight_menu;
    const ui_reader_dictionary_t *dictionary;
    const book_dictionary_result_t *dictionary_result;
    const char *notice,*landscape_notice;
    ui_highlight_range_fn project_highlight;
    void (*panel)(uint8_t *fb); ///< 页面弹层 / Page-owned sheet
    void (*return_link)(uint8_t *fb); ///< 文内跳转返回按钮 / Internal-link return control
} reader_view_page_t;

/// 绘制或接管预绘正文，随后合成外框。仅在调用期间借用数据；不准备页面或推屏。
/// Draw or adopt the prepared body, then composite overlays. Borrow inputs for this call; never prepare a page or present it.
void reader_view_render(uint8_t *fb,const reader_view_page_t *snapshot,int px,const uint8_t *prepared,size_t bytes);

#define READER_STATS_SHEET_TOP 768
#define READER_STATS_RECENT_TOP 584
#define READER_HIGHLIGHTS_SHEET_TOP 560
#define READER_HIGHLIGHT_LIST_ROWS 5

typedef struct {
    unsigned percent, elapsed_ms, turns, bookmarks;
    unsigned page, pages; ///< 从 0 起的页号；页数为 0 时隐藏页码。/ Zero-based page; zero total hides page numbers.
} reader_view_stats_t;
/// 只画已准备的统计；没有可用日期时 days 为 NULL。/ Paint prepared statistics only; pass NULL days when time is unavailable.
void reader_view_stats(uint8_t *fb,const reader_view_stats_t *stats);
void reader_view_stats_recent(uint8_t *fb,const uint32_t days[30]);
/// 手势与绘制共用卡片几何；不更改划线记录或列表位置。/ Share card geometry with input; never mutate highlights or the list position.
int reader_view_highlights_pages(size_t count);
EpdRect reader_view_highlight_row(int row);
void reader_view_highlights(uint8_t *fb,bool supported,const book_highlights_t *marks,int page,bool edit,
                            void (*fit_text)(char *,int,int));
