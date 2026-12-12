/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：经书源验证后，事务性组装已分页 DOM、样式与已封页指令。
 * English: Transactional assembly of verified DOM, computed styles and sealed page commands.
 */
#pragma once
#include "re_layout_v.h"
#include "re_html.h"

#define RE_CHAPTER_WHOLE UINT32_MAX
#define RE_CHAPTER_FIRST (UINT32_MAX-1u)
#define RE_CHAPTER_LAST (UINT32_MAX-2u)
// 范围查询：从给定切片向后或向前找最近可读切片（包含该切片）。
// Range queries pick the nearest readable slice from the requested index, inclusive.
#define RE_CHAPTER_RANGE_INDEX 0x3fffffffu
#define RE_CHAPTER_FROM(index) (0x40000000u | (uint32_t)(index))
#define RE_CHAPTER_THROUGH(index) (0x80000000u | (uint32_t)(index))
// 接替旧分页后保留其整章 4096 页上限。/ Keep the former 4096-page whole-chapter limit on the native index.
#define RE_CHAPTER_PAGE_LIMIT 4096u
#define RE_CHAPTER_RULE_BUDGET (512u * 1024u)

typedef struct re_chapter_data re_chapter_data_t;
typedef struct {
    re_arena_t storage; ///< 章树、样式和驻留页共享的 PSRAM Arena / Shared PSRAM arena for DOM, styles, and retained pages
    const re_chapter_data_t *data; ///< 不透明只读索引 / Opaque immutable chapter index
} re_chapter_t;
typedef struct {
    re_css_prefs_t style; ///< 用户排版设置的快照 / Snapshot of reader typography choices
    re_layout_geometry_t geometry; ///< 版心与图片策略 / Viewport and illustration policy
    re_layout_metrics_t metrics; ///< 仅在分页时借用，不能保留 I/O 回调 / Borrowed only while paginating, never retained for paint
    size_t arena_budget; ///< 组内剩余预算，零使用默认章上限 / Remaining group budget, zero uses the chapter default
    bool vertical; ///< 竖排简化 / Use simplified vertical layout
    bool index_only; ///< 只驻留页首索引，不保留绘制指令 / Retain page starts but not paint commands
    bool index_on_pressure; ///< 仅在驻留封页内存不足时用同一树重试索引；度量必须可重放 / On retained page OOM retry with the same tree; metrics must be replayable
    bool (*cancelled)(void *ctx); ///< 可选，建立下一页前检查 / Optionally queried before retaining another page
    void *cancel_ctx;
} re_chapter_options_t;

/// 变量初次置零；成功后替换前一章，失败、取消、CRC 错误不动旧章。
/// Zero-initialize the owner. Success replaces the old chapter; failure, cancel or CRC error leaves it intact.
esp_err_t re_chapter_load(re_chapter_t *chapter, const re_doc_t *doc, uint16_t fragment, uint32_t slice,
                          const re_chapter_options_t *options);
/// 用已验证的兼容数据填充新树，只在回调期间借用；调用方不封装、不保留 DOM 或持久化合成路径。
/// Populate a fresh tree from verified compatibility data; do not seal it, retain the borrow, or persist synthetic paths.
typedef esp_err_t (*re_chapter_populate_fn)(void *ctx,re_dom_t *dom);
/// 封装整章并按同一预算分页；无书源 I/O，失败保留旧章。/ Seal and paginate a whole projected chapter under the same budget; no source I/O, keep the old chapter on failure.
esp_err_t re_chapter_build(re_chapter_t *chapter,uint16_t fragment,const re_chapter_options_t *options,
    re_chapter_populate_fn populate,void *ctx);
/// 保留结构坐标所属切片；经整个源校验后才交接新树，并返回重排后的页号。
/// Keep the slice containing a structural target. Verify the source before publishing or returning a page number.
esp_err_t re_chapter_load_position(re_chapter_t *chapter, const re_doc_t *doc, const re_xpointer_t *target,
                                   const re_chapter_options_t *options, uint32_t *page);
/// 自定义分片筛选；complete 仅在整条源流校验通过后调用，失败保留旧章。/ Custom slice selection; complete runs only after source verification and can reject the candidate.
typedef struct {
    re_html_choose_fn choose;
    esp_err_t (*complete)(void *ctx,const re_html_slice_t *selected);
    void *ctx;
} re_chapter_slice_choice_t;
esp_err_t re_chapter_load_chosen(re_chapter_t *chapter,const re_doc_t *doc,uint16_t fragment,
    const re_chapter_options_t *options,const re_chapter_slice_choice_t *choice);
uint32_t re_chapter_slice(const re_chapter_t *chapter);
uint32_t re_chapter_slice_count(const re_chapter_t *chapter);
/// 已校验切片的章内源字节半开区间。/ Verified half-open fragment source byte range of a slice.
bool re_chapter_slice_bytes(const re_chapter_t *chapter,uint32_t *begin,uint32_t *end);
void re_chapter_reset(re_chapter_t *chapter);
const re_dom_t *re_chapter_dom(const re_chapter_t *chapter);
const re_css_styles_t *re_chapter_styles(const re_chapter_t *chapter);
uint32_t re_chapter_page_count(const re_chapter_t *chapter);
const re_page_t *re_chapter_page(const re_chapter_t *chapter, uint32_t page);
/// 页首节点（仅当前 DOM 有效）；找到时写出节点内偏移，调用方须提供地址。
/// Page origin node (only valid in the current DOM); writes the local offset to a required output when found.
uint32_t re_chapter_page_origin(const re_chapter_t *chapter,uint32_t page,uint32_t *offset);
/// 在无驻留页的情况下也可查页首。/ Read an indexed page start even when the page is not retained.
bool re_chapter_page_start(const re_chapter_t *chapter,uint32_t page,re_xpointer_t *position);
/// 读取已验证的调用方页首字节；未填、越界或超长局部偏移占槽时返回 RE_DOM_NO_OFFSET。
/// Read the caller's verified page byte; RE_DOM_NO_OFFSET if unset, invalid, or using the extended origin slot.
uint32_t re_chapter_page_byte(const re_chapter_t *chapter,uint32_t page);
/// 仅在候选发布前记录已验证的页字节；不会修改 DOM 位置或翻页重放校验。
/// Record the verified page byte before publication; does not change DOM origin or replay validation.
bool re_chapter_set_page_byte(re_chapter_t *chapter,uint32_t page,uint32_t byte);
/// 校验全部页首后才认可派生数据；回调只能填暂存表，不得发布或保留页。
/// Verify every indexed start; callbacks stage metadata only and must not publish it or retain pages.
esp_err_t re_chapter_replay_index(const re_chapter_t *chapter,const re_layout_metrics_t *metrics,
                                  re_layout_page_fn visit,void *ctx);
/// 先丢弃页后归还章节；首次使用置零，最后用 re_arena_reset 归还页 Arena。
/// Reset the page arena before releasing the chapter; zero-initialize the view and use re_arena_reset at teardown.
typedef struct { re_arena_t storage; const re_page_t *page; } re_chapter_view_t;
/// 用已存几何及调用方提供的原度量重建一页。只在成功后交接；旧页借用收回后方可调用，不在绘制回调中使用。
/// Rebuild a page using the stored geometry and the caller’s original metrics. Publish on success only; return old borrows first and call outside drawing.
esp_err_t re_chapter_materialize(const re_chapter_t *chapter,uint32_t page,const re_chapter_options_t *options,
    re_chapter_view_t *view);
/// 使用可重排结构定位查页；缺失时不改 page。/ Find a repaginated structural target; do not overwrite page on a miss.
bool re_chapter_locate(const re_chapter_t *chapter, const re_xpointer_t *target, uint32_t *page);
