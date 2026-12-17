/* SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include "epdiy.h"
#include "ui_gesture.h"
/// 设置页内的选择器；render纯绘制，tick接收文件任务及准备内置样式。
/// In-page selector: render only paints; tick receives file results and prepares built-in faces.
void ui_lock_style_open(const uint8_t *background);
/// 离页停止任务并保留有界小图；介质失效才丢弃。/ Leave while retaining bounded thumbnails until media invalidation.
void ui_lock_style_close(void);
void ui_lock_style_media_lost(void);
void ui_lock_style_media_ready(void);
void ui_lock_style_render(uint8_t *fb);
/// 大图预览状态只读；成品使用单轮快速输出。/ Read-only large-preview state; ready images use a single clear.
bool ui_lock_style_preview_open(void);
bool ui_lock_style_preview_ready(void);
/// 仅当前可见批次全部就绪/失败时返回true，调用方执行一次整屏GC16。
/// True once a changed visible batch settles (ready or failed); present one whole-screen GC16.
bool ui_lock_style_tick(int64_t now_ms);
/// 已完成批次的区域；未完成结果及不可见预读不触发刷新。/ Completed batch bounds; intermediate/invisible results never repaint.
EpdRect ui_lock_style_dirty(void);
/// 图片格保留分页，预览不切签。/ Thumbnail cells retain paging; previews do not switch tabs.
app_horizontal_zone_t ui_lock_style_zone(int x, int y);
/// 待机与关机标签共用点按行为。/ Step between standby and shutdown using the tap action.
bool ui_lock_style_step_tab(int delta);
bool ui_lock_style_gesture(const ui_gesture_event_t *event);
/// 长按预览 → 相册 → 壁纸主页；仅主页返回 false，交由设置页处理。
/// Unwind preview → album → overview. Only the overview delegates Back to Settings.
bool ui_lock_style_back(void);
