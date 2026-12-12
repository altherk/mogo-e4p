/*
 * 中文：翻页模式、九宫格草稿与按键设置的输入、保存和只读绘制；不持有页面或正文。
 * English: Turn-mode, tap-grid draft and key-binding input, saving, and pure painting, without page or body ownership.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "epdiy.h"

typedef enum {
    READER_TAP_CONTROL_MISS, ///< 留白不触发 / Inert gap
    READER_TAP_CONTROL_REDRAW, ///< 保持当前面板 / Keep the current sheet
    READER_TAP_CONTROL_CLOSE, ///< 收起翻页模式 / Dismiss turn modes
    READER_TAP_CONTROL_PARENT, ///< 回到当前面板的上一级 / Return to this sheet's parent
    READER_TAP_CONTROL_EDIT, ///< 打开九宫格草稿 / Open the tap-grid draft
    READER_TAP_CONTROL_SAVE_ERROR, ///< 普通翻页模式未保存 / Standard turn mode was not saved
} reader_tap_control_t;

/// 点击翻页模式设置；进入九宫格时仅复制当前配置，不启用草稿。
/// Tap turn-mode settings; opening a tap-grid copies preferences without activating the draft.
reader_tap_control_t reader_controls_turn_tap(EpdRect back,uint16_t x,uint16_t y);
/// 九宫格使用与正文相同的版心、竖直触摸区和左右留白映射；仅保存按钮提交草稿。
/// The draft shares body area, vertical touch range and side-margin mapping; only Save commits the draft.
reader_tap_control_t reader_controls_grid_tap(EpdRect body,EpdRect tappable,int screen_width,uint16_t x,uint16_t y);
/// 先关闭动作选择器；否则交给页面返回上一级。/ Dismiss the action picker first; otherwise the page goes back.
bool reader_controls_grid_back(void);
/// 以模块持有的草稿作只读绘制；不读卡、不保存、不推屏。/ Paint only the owned draft; no media reads, saving or presentation.
void reader_controls_grid_paint(uint8_t *fb,EpdRect body);

typedef enum {
    READER_KEY_SHEET_MISS, ///< 留白或当前页签 / Inert gap or current tab
    READER_KEY_SHEET_REDRAW, ///< 保持当前面板 / Remain on the current sheet
    READER_KEY_SHEET_EDIT, ///< 进入所选动作选择器 / Enter the selected action picker
    READER_KEY_SHEET_SAVED, ///< 保存后回到按键列表 / Return to key list after saving
    READER_KEY_SHEET_REVERSE_ERROR, ///< 音量反向未保存，由外层显示提示 / Outer page reports failed volume-reverse saving
} reader_key_sheet_t;

/// 进入按键控制总从中键页签开始。/ Enter key settings on the middle-key tab.
void reader_controls_key_begin(void);
int reader_controls_key_sheet_top(bool picker);
/// 动作选择器题签并入当前选中的键和手势。/ The action picker title combines the active key and gesture.
void reader_controls_key_sheet_title(char *out,size_t cap);
/// 只读配置与面板状态；直接用相同的键位几何绘制。/ Paint with shared key geometry and read-only settings/state.
void reader_controls_key_sheet_paint(uint8_t *fb,bool picker);
/// 命中交互，不切画面或推屏；禁止去掉最后一个触摸开关。/ Handle a control without changing the displayed page or removing the last touch toggle.
reader_key_sheet_t reader_controls_key_sheet_tap(bool picker,uint16_t x,uint16_t y);
