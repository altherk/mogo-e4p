/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：阅读排版抽屉的控件几何与绘制，不写设置、不打开文件或触发推屏。
 * English: Paint and hit geometry for typography; never save settings, open files or present frames.
 */
#pragma once
#include "settings.h"
#include "ui/ui_kit.h"

/// 字体与排版面板的只读快照；字符串只借用至绘制返回。/ Read-only typography snapshot; strings are borrowed for the duration of paint.
typedef struct {
    int px,weight,rule;
    const char *face,*heading;
    app_book_antialias_t antialias;
    bool night_locked;
} reader_typography_t;

/// 绘制抽屉内容，页面拥有外壳、设置和推屏。/ Paint the sheet contents; the page owns the shell, settings and screen updates.
void reader_typography_paint(uint8_t *fb,const reader_typography_t *values);

/// 绘制与触摸分发共享的整行位置。/ Full-width row positions shared by paint and touch routing.
#define s_font_card reader_font_card(0)
#define s_weight_card reader_font_card(1)
#define s_title_style_card reader_font_card(2)
#define s_layout_card reader_font_card(3)
#define s_book_display_card reader_font_card(4)
#define s_rule_card reader_font_card(5)
#define s_antialias_card reader_font_card(6)

extern const EpdRect s_rule_follow,s_rule_offset_up,s_rule_offset_reset,s_rule_offset_down;

void reader_panel_text_vc(uint8_t *fb,int x,int cy,int px,const char *text,
                                  enum EpdFontFlags align,bool inverted);
void reader_panel_text(uint8_t *fb,int x,int y,int px,const char *text,
                               enum EpdFontFlags align,bool inverted);
/// 统一滑条行：参数名 - 减小按钮 - 滑动轨道 - 增大按钮；滑块圆角矩形且只显示纯数值。
/// Unified slider row: label - minus - track - plus; rounded-rect knob shows only the numeric value.
void draw_pill_slider(uint8_t* fb, EpdRect r, const char* label, const char* value,
                             int index, int count, int label_px, int value_px);
EpdRect reader_slider_minus_rect(EpdRect r);
EpdRect reader_slider_plus_rect(EpdRect r);
EpdRect reader_slider_track_rect(EpdRect r);
int reader_font_top(void);
EpdRect reader_font_card(int index);
EpdRect reader_slider_rect(int slider);
void draw_reader_size_slider(uint8_t *fb, int px);
void draw_font_pair(uint8_t *fb, EpdRect card, const char *title, const char *value, ui_icon_t icon);
void reader_weight_value(char *out,size_t size,int steps);
EpdRect reader_weight_rect(int index);
int reader_weight_step(int x,int y);
void reader_typography_weight_paint(uint8_t *fb,int weight);
/// 根据当前样式收起无关调节行。/ Collapse irrelevant rows for the active style.
int reader_rule_top(int style);
/// 当前抽屉中的样式选项。/ Style option within the current sheet.
EpdRect rule_style_rect(int style, int index);
/// 命中时返回 0..4 并输出参数，否则返回 -1。/ Return a level and field on hit, or -1.
int reader_rule_level_hit(int style, bool night, int x, int y, book_guide_field_t *field);
/// 绘制当前样式及可用档位。/ Paint active style and available levels.
void reader_typography_rule_paint(uint8_t *fb, int selected, bool follow, int line_offset, book_guide_t guide, bool night);
EpdRect indent_choice_rect(int index);
EpdRect indent_adjust_rect(int index);
int indent_adjust_hit(int x, int y);
void reader_typography_indent_nudge_paint(uint8_t *fb,int value,int pressed_control);
void reader_typography_indent_paint(uint8_t *fb,int indent);
int reader_font_picker_top(void);
EpdRect reader_font_pick_rect(int slot);
