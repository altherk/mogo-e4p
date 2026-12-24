/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：从阅读页拆出的选区、划线菜单与查词交互边界。
 * English: Selection, highlight menu and dictionary interaction boundary extracted from the reading page.
 */
#pragma once
#include "reader_view.h"
#include "ui/ui_gesture.h"

/// 页渲染共用的会话数据由调用方持有；仅手势细节和查词历史留在交互对象中。
/// The caller owns state shared with the compositor; the interaction object owns drag details and query history.
typedef struct {
    reader_selection_t *selection; ///< 向正文合成器公开的选区 / Selection shared with the body compositor
    ui_reader_dictionary_t *dictionary; ///< 向合成器公开的释义卡 / Dictionary card shared with the compositor
    book_dictionary_result_t *result; ///< 调用方可独立放到 PSRAM / Can be placed separately in PSRAM
    ui_reader_highlight_menu_t *menu; ///< 向合成器公开的悬浮菜单 / Floating menu shared with the compositor
    uint32_t *highlight_id; ///< 已选择的划线 ID / ID of the selected highlight
    bool *rehighlight; ///< 调整划线端点，也被页面命中查询使用 / Range editing, also used for the page hit test
    bool *feedback; ///< 只对当前手势置位 / Feedback for the current gesture only
    int64_t *notice_until; ///< 查词提示过期时刻 / Dictionary notice expiry
    size_t history[READER_DICTIONARY_HISTORY_MAX], history_count; ///< 本次查词的分页历史 / Pagination history of the active lookup
    size_t source_index; ///< 当前命中的词典序号，供点击来源切换 / Active dictionary index for source cycling
    size_t character, chapter; ///< 逐字查词索引、选区所属章节 / Character lookup index and owning chapter
    int64_t feedback_ms; ///< 选区局部刷新的节流时刻 / Throttle timestamp for partial selection feedback
    bool existing_hold; ///< 长按现有划线且尚未释放 / Holding an existing highlight, before release
} reader_selection_ui_t;

/// 一次调用借用的阅读视图；不在模块中保留正文或字形。
/// Reading frame borrowed for one call; chapter text and glyphs are never retained by this module.
typedef struct {
    const char *text; ///< 当前已绑定的正文 / Currently bound body text
    size_t len, page, chapter; ///< 正文长度和当前书位 / Text length and current reading position
    int width, height; ///< 当前旋转方向的屏幕边界 / Screen dimensions in the current orientation
    bool reading, blocked, presented; ///< 阅读态、禁止开启、前一帧曾画弹层 / Reader active, entry blocked, and overlay previously presented
    bool (*stale)(void); ///< 存储或字体变化已使选区无效 / Storage or font change invalidated selection
} reader_selection_ui_frame_t;

/// 只在手势或轮询中调用；绘制、存储与精确坐标换算由页面实现。
/// Invoked only during input or polling; the page implements rendering, persistence and exact coordinate projection.
typedef struct {
    void (*render)(app_ctx_t *, uint8_t *); ///< 重绘正文与叠层 / Repaint body and overlays
    void (*invalidate)(void); ///< 收回无锁预绘 / Invalidate prefetch without acquiring the draw lock
    void (*invalidate_locked)(void); ///< 持绘制锁收回预绘 / Invalidate prefetch while holding the draw lock
    void (*copy_text)(char *,size_t,const char *); ///< 保持页面原有译文和 UTF-8 字节边界 / Preserve page translation and UTF-8 boundaries
    void (*notice)(const char *,int64_t); ///< 发出页面提示 / Post a page notice
    bool (*card_book)(void); ///< 当前书支持 TF 划线 / This book supports TF-backed highlights
    bool (*highlights_loaded)(void); ///< 快照是否已加载 / Whether the highlight snapshot is loaded
    void (*highlights_load)(void); ///< 加载当前书的划线快照 / Load the current book's highlights
    uint32_t (*hit)(uint16_t,uint32_t,uint32_t *,uint32_t *); ///< 按可见字节命中，返回划线 ID / Hit by visible byte, returning the highlight ID
    bool (*has_note)(uint32_t); ///< 选中划线是否有注释 / Whether the selected highlight has a note
    bool (*range)(uint32_t,uint32_t *,uint32_t *); ///< 读取划线的可见范围 / Read projected range of a highlight
    bool (*change)(uint32_t,uint32_t,uint32_t,uint32_t *); ///< 保存新建或更新的划线 / Save a new or updated highlight
    bool (*remove_failed)(uint32_t); ///< 删除并保存，返回是否写盘失败 / Remove and save; report write failure
    bool (*note)(uint32_t); ///< 打开注释编辑 / Open the note editor
    app_redraw_t (*edit_query)(const char *query); ///< 打开弹窗内改词编辑 / Open the in-sheet query editor
} reader_selection_ui_hooks_t;

/// 清空选区和菜单并取消后台查询。/ Clear selection and menu and cancel the background lookup.
void reader_selection_ui_cancel(reader_selection_ui_t *state);
/// 完整处理一次选区手势；只有区域反馈写入 area。/ Handle one selection gesture; write area only for partial feedback.
app_redraw_t reader_selection_ui_gesture(reader_selection_ui_t *state,const reader_selection_ui_frame_t *frame,
    const reader_selection_ui_hooks_t *hooks,app_ctx_t *ctx,const ui_gesture_event_t *event,bool *handled,EpdRect *area);
/// 回收过期选区或交还准备好的释义；触点按下时不切换释义。/ Expire stale selections or deliver results only after touch release.
app_redraw_t reader_selection_ui_tick(reader_selection_ui_t *state,const reader_selection_ui_frame_t *frame,
    const reader_selection_ui_hooks_t *hooks,app_ctx_t *ctx);
/// 用编辑后的新词重新发起查词（保持释义卡打开）。/ Re-run lookup with an edited query while keeping the sheet open.
void reader_selection_ui_set_query(reader_selection_ui_t *state,const reader_selection_ui_hooks_t *hooks,const char *query);
