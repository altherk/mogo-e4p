/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：阅读书签快照与列表意图；调用期间只借用当前会话。
 * English: Reader bookmark snapshots and list intents; borrows the active session only during calls.
 */
#pragma once
#include "book/book_bookmark_format.h"
#include "book/reader_session.h"
#include "reader_view.h"

typedef enum {
    READER_BOOKMARKS_NONE,       ///< 无状态变化 / No state change
    READER_BOOKMARKS_REDRAW,     ///< 重画当前列表 / Repaint the current list
    READER_BOOKMARKS_NO_MEMORY,  ///< 选择位图分配失败 / Cannot allocate selection bits
    READER_BOOKMARKS_READ_ERROR, ///< 读取快照失败 / Snapshot could not be read
    READER_BOOKMARKS_LAND,       ///< 跳转到返回的书签 / Navigate to the returned bookmark
} reader_bookmarks_event_t;

typedef enum {
    READER_BOOKMARKS_UNCHANGED, ///< 无可切换页 / No eligible page to toggle
    READER_BOOKMARKS_SAVED, ///< 已提交存储和显示快照 / Storage and paint snapshot committed
    READER_BOOKMARKS_SAVE_ERROR, ///< 保留旧快照且提示失败 / Retain the old snapshot and report failure
} reader_bookmarks_toggle_t;

typedef struct {
    reader_bookmark_entry_t mark; ///< 原格式的书位 / Original-format bookmark location
    re_xpointer_t position; ///< 可选结构坐标 / Optional structural position
    bool structural; ///< 结构坐标是否有效 / Whether the structural position is valid
} reader_bookmarks_target_t;

/// 同步书签快照并尝试升级当前已验证的章；会读写存储，仅在事件路径调用。/ Load and try to upgrade the verified chapter; event-only storage I/O.
void reader_bookmarks_load(const reader_session_t *session);
/// 打开列表并准备可见题名；画屏前调用，不在 render 调用。/ Open and prepare row titles before paint, never in render.
void reader_bookmarks_open(const reader_session_t *session);
/// 持有的只读绘制快照，下次列表事件前有效；不读书源。/ Owned read-only paint snapshot, valid until the next list event; no source reads.
const reader_view_bookmarks_t *reader_bookmarks_view(void);
/// 查询当前快照；不读存储或切换布局。/ Query the current snapshot without I/O or changing layout.
bool reader_bookmarks_marked(const reader_session_t *session,size_t page);
size_t reader_bookmarks_count(void);
/// 纯查询当前是否处于批量编辑态或删除确认态。/ Pure queries for batch edit and delete-confirm states.
bool reader_bookmarks_editing(void);
bool reader_bookmarks_confirming(void);
/// 事件路径修改当前页书签，仅成功后替换绘制快照。/ Toggle on the event path; replace the paint snapshot only on success.
reader_bookmarks_toggle_t reader_bookmarks_toggle(const reader_session_t *session);
/// 切换批量管理态。/ Toggle batch edit mode.
reader_bookmarks_event_t reader_bookmarks_toggle_edit(const reader_session_t *session);
/// 全选当前页书签。/ Select all bookmarks on the active page.
reader_bookmarks_event_t reader_bookmarks_select_all_page(const reader_session_t *session);
/// 打开删除确认弹窗。/ Open the delete confirmation modal when at least one row is selected.
reader_bookmarks_event_t reader_bookmarks_request_delete(const reader_session_t *session);
/// 确认或取消删除选中书签。/ Confirm or cancel deleting selected bookmarks.
reader_bookmarks_event_t reader_bookmarks_confirm_delete(const reader_session_t *session, bool confirm);
/// 翻动书签页；仅页码变化时返回 true 并刷新行标题。/ Step bookmark pages; returns true and refreshes row titles only when the page changes.
bool reader_bookmarks_page_step(const reader_session_t *session, int delta);
/// 点按可见行：编辑态切换勾选，普通态返回按值复制的跳转目标。/ Tap a visible row: toggle selection in edit mode, or copy out a landing target.
reader_bookmarks_event_t reader_bookmarks_row_action(const reader_session_t *session, int row, reader_bookmarks_target_t *target);
/// 跳转失败后仅更新行的当前页状态，不读取章名。/ After a failed landing refresh row markers without rereading titles.
void reader_bookmarks_landing_failed(const reader_session_t *session);
/// 先退确认或编辑；false 时由页面返回上一级。/ Unwind confirmation or editing first; false returns to the caller.
bool reader_bookmarks_back(const reader_session_t *session);
/// 清理编辑及选择，保留图标快照。/ Clear edit and selection state while retaining the marker snapshot.
void reader_bookmarks_reset_panel(void);
/// 关书后释放快照和选择位图。/ Release the snapshot and selection bits at book close.
void reader_bookmarks_close(void);
