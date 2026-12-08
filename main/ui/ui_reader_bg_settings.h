/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：阅读背景设置页模块：顶部实时效果预览、内置纯白/方格/点阵与 3 列 9:16 自定义图片画廊，
 * 支持点选即用及长按/按钮进入全屏样例预览。
 * English: Reading-background settings view: live reading preview hero, built-in white/grid/dots
 * presets and a 3-column 9:16 custom gallery with tap-to-apply and full-screen sample preview.
 *
 * 冻结：render() 必须纯绘制，绝不在绘制中访问 TF 卡、解码或分配内存；所有扫描、缩略图解码
 * 与全尺寸底图准备在 open/tick/media 回调中完成。
 * Frozen: render() must stay pure painting with zero SD I/O, decoding or allocation; all scanning,
 * thumbnail decoding and full-size preparation happen in open/tick/media callbacks.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "app.h"
#include "ui_gesture.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 打开阅读背景设置页并扫描 TF 图片目录。/ Open reading-background settings and scan SD pictures.
void ui_reader_bg_settings_open(void);
/// 关闭并释放缩略图与底图预览缓存。/ Close and release thumbnail and background preview caches.
void ui_reader_bg_settings_close(void);
/// 纯绘制当前视图（设置主视图或全屏预览）。/ Pure painting for the active settings or preview view.
void ui_reader_bg_settings_render(uint8_t *fb);
/// 当前全屏预览是否已载入 TF 图片（不含内置图案）。/ Whether the full-screen preview has loaded an SD image, excluding built-in patterns.
bool ui_reader_bg_settings_file_preview_ready(void);
/// 空闲 tick：逐张解码可见缩略图或完成待定底图准备。/ Idle tick: decode visible thumbnails or pending background.
app_redraw_t ui_reader_bg_settings_tick(bool touched);
/// 处理点按、长按与翻页手势。/ Handle taps, long-presses and paging swipes.
app_redraw_t ui_reader_bg_settings_gesture(const ui_gesture_event_t *ev);
/// 返回上一级：预览态退回设置页并返回 true，否则返回 false。/ Step back from preview (true) or let caller leave (false).
bool ui_reader_bg_settings_back(void);
/// 横滑归属：画廊与预览区由本页消费，避免误切顶层主标签。/ Claim horizontal swipes inside gallery and preview.
app_horizontal_zone_t ui_reader_bg_settings_zone(int x, int y);
/// 失卡清理：释放 TF 图片与缓存，保留内置背景可用。/ Release SD images on media loss while keeping built-in presets usable.
void ui_reader_bg_settings_media_lost(void);
/// 插卡恢复：重新扫描自定义图片目录。/ Rescan custom pictures when media becomes ready.
void ui_reader_bg_settings_media_ready(void);
/// 消费一次翻页差分刷新标志，供设置页 present() 走平滑局刷。/ Consume one gallery-scroll flag for differential presentation.
bool ui_reader_bg_settings_take_scroll_pending(void);
/// 格式化当前阅读背景摘要，供设置主列表与阅读更多面板显示。/ Format active reading-background summary for Settings and Reader More.
const char *ui_reader_bg_settings_summary(char *buf, size_t cap);

/// 阅读内半屏抽屉顶边 Y 坐标（上半屏保留真实阅读正文实时预览）。/ Top Y of the in-reader half-sheet (upper half previews live book body).
#define UI_READER_BG_SHEET_TOP 560

/// 打开阅读内半屏背景抽屉（仅扫描目录与管理缩略图，不释放阅读正文缓存）。
/// Open the in-reader background sheet (scans pictures and manages thumbnails without releasing reader background RAM).
void ui_reader_bg_sheet_open(void);
/// 关闭阅读内抽屉并释放缩略图与目录（保留阅读正文背景缓存）。
/// Close the in-reader sheet and free thumbnails/catalogue while keeping the active reader background cached.
void ui_reader_bg_sheet_close(void);
/// 在 draw_sheet(fb, UI_READER_BG_SHEET_TOP, "阅读背景") 之后纯绘制抽屉内部控件。
/// Pure painting for the in-reader sheet body after the caller draws the sheet shell and back icon.
void ui_reader_bg_sheet_render(uint8_t *fb);
/// 空闲 tick：解码可见缩略图或验证并应用点选的自定义图片；background_changed 置真表示背景已切换。
/// Idle tick: decode visible thumbnails or validate/apply a tapped custom photo; sets background_changed on switch.
app_redraw_t ui_reader_bg_sheet_tick(bool touched, bool *background_changed);
/// 处理抽屉内的点按与翻页手势；background_changed 置真表示背景已切换。
/// Handle taps and paging swipes inside the sheet; sets background_changed on switch.
app_redraw_t ui_reader_bg_sheet_gesture(const ui_gesture_event_t *ev, bool *background_changed);
/// 抽屉横滑归属：图片画廊区域内由抽屉消费横滑。/ Claim horizontal swipes inside the sheet's custom gallery.
app_horizontal_zone_t ui_reader_bg_sheet_zone(int x, int y);

#ifdef __cplusplus
}
#endif
