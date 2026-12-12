/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：阅读预设抽屉的输入、显示快照与卡上事务，不依赖页面会话。
 * English: Input, paint snapshots and card transactions for reader presets, independent of the page session.
 */
#pragma once
#include "ui/ui_reader_presets.h"
#include "ui/ui_gesture.h"

typedef enum {
    READER_PRESET_PANEL_IDLE, ///< 无界面变化 / No UI change
    READER_PRESET_PANEL_FEEDBACK, ///< 重画指定卡片的更多按钮 / Repaint one card's more button
    READER_PRESET_PANEL_PARTIAL, ///< 重画抽屉，不重画正文 / Repaint the drawer, not the reader body
    READER_PRESET_PANEL_DISMISS, ///< 收起抽屉并返回正文 / Dismiss to the reader body
    READER_PRESET_PANEL_PARENT, ///< 返回排版父面板 / Return to typography settings
    READER_PRESET_PANEL_ENTER_EDITOR, ///< 切换到重命名页再启动键盘 / Enter rename view, then start the keyboard
} reader_presets_event_t;

typedef struct {
    reader_presets_event_t event; ///< 页面动作 / Page intent
    int slot; ///< 仅反馈事件使用的卡片号 / Card index for feedback only
    bool pressed; ///< 仅反馈事件使用的按钮状态 / Button state for feedback only
} reader_presets_input_t;

typedef enum {
    READER_PRESET_PANEL_RENAME_IDLE, ///< 无界面变化 / No UI change
    READER_PRESET_PANEL_RENAME_FIELD, ///< 重画输入框及键盘变化 / Paint field and keyboard changes
    READER_PRESET_PANEL_RENAME_KEYS, ///< 重画键盘变化 / Paint keyboard changes
    READER_PRESET_PANEL_RENAME_REDRAW, ///< 整页重画 / Repaint whole editor
    READER_PRESET_PANEL_RENAME_EXIT, ///< 取消或失卡退出 / Exit on cancel or card loss
    READER_PRESET_PANEL_RENAME_SAVED, ///< 成功保存后退出 / Exit after a successful save
} reader_presets_rename_t;

/// 离开抽屉清除交互，失卡或关书时可同时丢弃缓存。/ Reset interaction; optionally drop the cache on media loss or close.
void reader_presets_reset_state(bool clear_cache);
/// 仅事件路径可检查挂载与读取 TF，不可从 render 调用。/ Event-only mount check and TF read; never call from render.
void reader_presets_refresh_from_card(void);
/// 当前借用快照，不读盘；下一次面板事件前有效。/ Borrowed paint snapshot with no I/O, valid until the next panel event.
ui_reader_presets_view_t reader_presets_build_view(void);
bool reader_presets_has_saved(void);
/// 复制有效槽位；页面仍拥有试排、回滚和重排事务。/ Copy a valid slot; the page still owns trial, rollback and reflow.
bool reader_presets_get(int slot, reader_preset_t *out);
void reader_presets_notice(const char *message);
void reader_presets_applied(const reader_preset_t *target, int slot, bool font_available, bool bg_available, bool night_locked);

reader_presets_event_t reader_presets_tap(uint16_t x, uint16_t y);
reader_presets_input_t reader_presets_gesture(const ui_gesture_event_t *ev);
/// 页面持绘制锁调用；返回局刷区域，不直接推屏。/ Call under the draw lock; return the dirty rectangle without displaying it.
EpdRect reader_presets_paint_feedback(uint8_t *fb, int slot, bool pressed);
reader_presets_event_t reader_presets_take_refresh(void);
/// 一次取出一个等待重排的槽位；无请求返回 -1。/ Consume one slot awaiting reflow, or return -1.
int reader_presets_take_apply(void);
/// 优先关闭一层弹层；false 时页面返回父面板。/ Unwind one modal layer; false asks the page to go to its parent.
bool reader_presets_back(void);

void reader_presets_rename_begin_keyboard(void);
void reader_presets_draw_rename(uint8_t *fb);
reader_presets_rename_t reader_presets_rename_tap(int x, int y, int64_t now_ms);
