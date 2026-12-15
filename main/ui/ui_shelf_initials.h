/*
 * 中文：书架底部首字母快捷检索抽屉的几何、命中与纯绘制，不持有书目状态或触发 I/O。
 * English: Geometry, hit-testing and pure painting for the shelf quick-initials drawer; owns no catalog state or I/O.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "ui_kit.h"

/// 抽屉顶边（完整覆盖封面书架第三行，留出前两行完整预览）。/ Drawer top edge (cleanly covers grid row 2 while showing full rows 0-1).
#define UI_SHELF_INITIALS_TOP 752
#define UI_SHELF_INITIALS_HEIGHT (UI_LOCK_HEIGHT - UI_SHELF_INITIALS_TOP)

/// 抽屉内控件编号：0..25 为 A..Z，26 为 #，27 为清空，28..30 为顶栏动作。
/// Drawer control IDs: 0..25 for A..Z, 26 for #, 27 for Clear, 28..30 for header actions.
enum {
    UI_SHELF_INITIALS_NONE = -1,
    UI_SHELF_INITIALS_OTHER = 26,
    UI_SHELF_INITIALS_CLEAR = 27,
    UI_SHELF_INITIALS_BACKSPACE = 28,
    UI_SHELF_INITIALS_KEYBOARD = 29,
    UI_SHELF_INITIALS_CLOSE = 30,
    UI_SHELF_INITIALS_CONTROL_COUNT = 31,
};

typedef struct {
    const char *prefix;     ///< 当前首字母前缀（A-Z/#，可为空）。/ Active initials prefix (A-Z/#, may be empty).
    const char *query;      ///< 当前全键盘搜索词（前缀为空时展示）。/ Active full-keyboard query when prefix is empty.
    int match_count;        ///< 当前可见匹配本数。/ Current visible matched book count.
    uint32_t avail_mask;    ///< 下一步有匹配图书的字母位掩码（bit 0..25=A..Z，bit 26=#）。/ Available next-letter bitmask.
    int pressed;            ///< 当前按下控件编号，无按下为 UI_SHELF_INITIALS_NONE。/ Pressed control ID or NONE.
} ui_shelf_initials_view_t;

/// 返回抽屉整体矩形。/ Return the drawer bounding box.
EpdRect ui_shelf_initials_sheet_rect(void);
/// 返回指定控件矩形；越界返回空矩形。/ Return the control rect or an empty rect if out of range.
EpdRect ui_shelf_initials_control_rect(int control);
/// 命中测试：返回控件编号，未命中按钮返回 UI_SHELF_INITIALS_NONE。
/// Hit-test a point inside the drawer; returns UI_SHELF_INITIALS_NONE when not on a control.
int ui_shelf_initials_hit(int x, int y);
/// 判断某控件在当前状态下是否可点击。/ Check whether a control is enabled for the given view state.
bool ui_shelf_initials_control_enabled(const ui_shelf_initials_view_t *view, int control);
/// 纯绘制整个首字母抽屉。/ Paint the complete initials drawer.
void ui_shelf_initials_draw(uint8_t *fb, const ui_shelf_initials_view_t *view);
/// 仅重绘单个按键（用于按下与抬起局刷反馈）。/ Repaint one control for press/release partial feedback.
void ui_shelf_initials_draw_control(uint8_t *fb, const ui_shelf_initials_view_t *view, int control);
