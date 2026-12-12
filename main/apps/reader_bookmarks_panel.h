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
    READER_BOOKMARKS_REDRAW, ///< 重画当前列表 / Repaint the current list
    READER_BOOKMARKS_DISMISS, ///< 收起书签 / Dismiss the sheet
    READER_BOOKMARKS_MORE, ///< 返回更多菜单 / Return to More
    READER_BOOKMARKS_NO_MEMORY, ///< 选择位图分配失败 / Cannot allocate selection bits
    READER_BOOKMARKS_READ_ERROR, ///< 读取快照失败 / Snapshot could not be read
    READER_BOOKMARKS_LAND, ///< 跳转到返回的书签 / Navigate to the returned bookmark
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
/// 事件路径修改当前页书签，仅成功后替换绘制快照。/ Toggle on the event path; replace the paint snapshot only on success.
reader_bookmarks_toggle_t reader_bookmarks_toggle(const reader_session_t *session);
/// 返回按值复制的目标，由页面决定何时卸下预绘、切章和保存进度。/ Copy out the target; the page owns prefetch handoff, navigation and progress.
reader_bookmarks_event_t reader_bookmarks_tap(const reader_session_t *session,int x,int y,reader_bookmarks_target_t *target);
/// 跳转失败后仅更新行的当前页状态，不读取章名。/ After a failed landing refresh row markers without rereading titles.
void reader_bookmarks_landing_failed(const reader_session_t *session);
/// 先退确认或编辑；false 时由页面返回父面板。/ Unwind confirmation or editing first; false returns to the parent sheet.
bool reader_bookmarks_back(const reader_session_t *session);
/// 清理编辑及选择，保留图标快照。/ Clear edit and selection state while retaining the marker snapshot.
void reader_bookmarks_reset_panel(void);
/// 关书后释放快照和选择位图。/ Release the snapshot and selection bits at book close.
void reader_bookmarks_close(void);
