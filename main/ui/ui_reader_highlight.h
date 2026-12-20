/*
 * SPDX-FileCopyrightText: 2026 mogo
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * 中文：阅读页划线展示、悬浮操作框与竖屏多行注释编辑视图；纯绘制与命中，不执行磁盘 I/O。
 * English: Reader highlight underlines, floating action popup and portrait multi-line note
 *          editor view; paint and hit-testing only, with no disk I/O.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "epdiy.h"
#include "../book/book_layout.h"
#include "../book/book_highlight_store.h"
#include "ui_text_edit.h"

typedef enum {
    UI_HL_MENU_NONE = 0,
    UI_HL_MENU_SELECT,     ///< 新选区松手：划线 / 查词 / New selection release: Highlight / Dictionary
    UI_HL_MENU_JUST_SAVED, ///< 刚保存划线：写注释 / 删除 / Just highlighted: Add note / Delete
    UI_HL_MENU_EXISTING,   ///< 长按已有划线：注释 / 重新划线 / 删除 [/ 查词] / Existing highlight actions
} ui_hl_menu_mode_t;

typedef enum {
    UI_HL_ACTION_NONE = -1,
    UI_HL_ACTION_HIGHLIGHT,
    UI_HL_ACTION_DICTIONARY,
    UI_HL_ACTION_NOTE,
    UI_HL_ACTION_REHIGHLIGHT,
    UI_HL_ACTION_DELETE,
} ui_hl_action_t;

typedef struct {
    ui_hl_menu_mode_t mode;
    bool can_highlight;
    bool can_dictionary;
    bool has_note;
    bool placed_below;
    EpdRect box;
    int anchor_x;
    int count;
    ui_hl_action_t actions[4];
    EpdRect buttons[4];
} ui_reader_highlight_menu_t;

/// 绘制当前页已保存的标注：fill_band 为真画浅灰高亮底色，否则画文字下方细实线/双线加末端点标；跳过 skip_id。
/// Draw saved annotations on the current page: fill_band paints a light-gray highlight band, otherwise
/// an underline with the trailing dot; skip_id is omitted.
void ui_reader_highlight_draw_saved(uint8_t *fb, const book_highlights_t *highlights, uint16_t chapter,
                                    uint32_t skip_id, const book_layout_glyph_t *glyphs, size_t glyph_count,
                                    bool vertical, bool reading_line_active, bool fill_band);

/// 在绘制时纯查询当前布局的投影；不做 I/O 或修改原划线。/ Query the active layout projection at paint time, without I/O or edits to stored highlights.
typedef void (*ui_highlight_range_fn)(const book_highlight_entry_t *entry,uint32_t *start,uint32_t *end);
void ui_reader_highlight_draw_projected(uint8_t *fb,const book_highlights_t *highlights,uint16_t chapter,
                                        uint32_t skip_id,const book_layout_glyph_t *glyphs,size_t glyph_count,
                                        bool vertical,bool reading_line_active,ui_highlight_range_fn project,
                                        bool fill_band);

/// 计算悬浮框的按钮与位置（默认在选区上方，近顶边自动翻到选区下方）。
/// Compute floating popup geometry (above selection by default, flipping below near the top edge).
bool ui_reader_highlight_menu_layout(ui_reader_highlight_menu_t *menu, ui_hl_menu_mode_t mode,
                                     bool can_highlight, bool can_dictionary, bool has_note,
                                     EpdRect sel_bounds, int screen_w, int screen_h, int top_safe_y);

/// 绘制悬浮操作框。/ Paint the floating action popup.
void ui_reader_highlight_menu_draw(uint8_t *fb, const ui_reader_highlight_menu_t *menu);

/// 命中测试悬浮框按钮；点在框外返回 UI_HL_ACTION_NONE。/ Hit-test floating popup buttons.
ui_hl_action_t ui_reader_highlight_menu_hit(const ui_reader_highlight_menu_t *menu, int x, int y);

/// 竖屏多行注释编辑页区域常量与纯绘制/命中接口（无底栏，底部键盘固定 top = 688）。
/// Portrait multi-line note editor geometry and paint/hit APIs (no bottom nav; keyboard top = 688).
#define UI_HL_EDITOR_KEYBOARD_TOP 688
EpdRect ui_reader_highlight_editor_field_rect(void);
EpdRect ui_reader_highlight_editor_clear_rect(void);
void ui_reader_highlight_editor_draw(uint8_t *fb, const char *quote, const ui_text_edit_t *edit, const char *notice);
EpdRect ui_reader_highlight_editor_draw_field(uint8_t *fb, const ui_text_edit_t *edit);
bool ui_reader_highlight_editor_tap_field(ui_text_edit_t *edit, int x, int y);
