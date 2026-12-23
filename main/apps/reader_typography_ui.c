/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：阅读排版抽屉的控件几何与绘制，不写设置、不打开文件或触发推屏。
 * English: Paint and hit geometry for typography; never save settings, open files or present frames.
 */
#include "reader_typography_ui.h"
#include "book/book_font_size.h"
#include "font/ttf_font.h"
#include "ui/ui_locale.h"
#include "ui/ui_reader_settings.h"
#include <stdio.h>
#include <string.h>

#define BOOK_PX_MIN BOOK_READER_PX_MIN
#define BOOK_PX_MAX BOOK_READER_PX_MAX

void reader_panel_text_vc(uint8_t *fb,int x,int cy,int px,const char *text,
                                  enum EpdFontFlags align,bool inverted) {
    int width=align==EPD_DRAW_ALIGN_LEFT?642-x:align==EPD_DRAW_ALIGN_RIGHT?x-42:
              2*(x<342?x-42:642-x);
    int left=align==EPD_DRAW_ALIGN_LEFT?x:align==EPD_DRAW_ALIGN_RIGHT?x-width:x-width/2;
    ui_text_box(fb,(EpdRect){left,cy-22,width,44},px,text,align,inverted);
}

void reader_panel_text(uint8_t *fb,int x,int y,int px,const char *text,
                               enum EpdFontFlags align,bool inverted) {
    int height=ui_text_effective_px(px);if(height>44)height=44;
    reader_panel_text_vc(fb,x,y+height/2,px,text,align,inverted);
}

// 统一滑条行的几何：整行 612 px，左参数名、减号按钮、轨道、加号按钮，绘制与命中共用。
// Unified row geometry: label, minus button, track, plus button; shared by paint and hit testing.
EpdRect reader_slider_minus_rect(EpdRect r) {
    return (EpdRect){r.x + 160, r.y + (r.height - 48) / 2, 52, 48};
}
EpdRect reader_slider_plus_rect(EpdRect r) {
    return (EpdRect){r.x + 548, r.y + (r.height - 48) / 2, 52, 48};
}
EpdRect reader_slider_track_rect(EpdRect r) {
    return (EpdRect){r.x + 220, r.y + (r.height - 48) / 2, 320, 48};
}

void draw_pill_slider(uint8_t* fb, EpdRect r, const char* label, const char* value,
                             int index, int count, int label_px, int value_px) {
    // 静止和拖动都只生成黑白像素，避免切换波形时重刷滑杆。/ Use binary pixels at rest and in motion to avoid a waveform settle.
    int cy = r.y + r.height / 2;
    ui_text_box_bw(fb, (EpdRect){r.x + 6, r.y + 8, 146, r.height - 16}, label_px, label, EPD_DRAW_ALIGN_LEFT, false);
    const EpdRect buttons[] = {reader_slider_minus_rect(r), reader_slider_plus_rect(r)};
    const char *const signs[] = {"−", "+"};
    for (int i = 0; i < 2; ++i) {
        ui_fill_round_rect(fb, buttons[i], 12, 0xf0);
        ui_draw_control_frame(fb, buttons[i], 12, 0x50);
        ui_text_box_bw(fb, buttons[i], 28, signs[i], EPD_DRAW_ALIGN_CENTER, false);
    }
    EpdRect track_area = reader_slider_track_rect(r);
    int x0 = track_area.x + 12, x1 = track_area.x + track_area.width - 12;
    int span = x1 - x0 - 56;
    int cx = x0 + 28 + (count > 1 ? span * index / (count - 1) : 0);
    EpdRect track = {x0, cy - 3, x1 - x0, 6};
    ui_draw_round_rect(fb, track, 3, UI_GRAY_BLACK);
    track.width = cx - track.x;
    if (track.width > 0) ui_fill_round_rect(fb, track, 3, UI_GRAY_BLACK);
    EpdRect knob = {cx - 28, cy - 20, 56, 40};
    ui_fill_round_rect(fb, knob, 10, UI_GRAY_WHITE);
    ui_draw_control_frame(fb, knob, 10, UI_GRAY_BLACK);
    if (value && value[0]) ui_text_box_bw(fb, knob, value_px, value, EPD_DRAW_ALIGN_CENTER, false);
}

static int reader_ui_extra(int maximum) {
    int scale = app_settings_system_font_size();
    if (scale < 100) scale = 100;
    if (scale > 200) scale = 200;
    return (scale-100)*maximum/100;
}

int reader_font_top(void) { return 388-reader_ui_extra(182); }

EpdRect reader_font_card(int index) {
    if (index < 0 || index >= 7) return (EpdRect){0, 0, 0, 0};
    return (EpdRect){36, 616-reader_ui_extra(182)+index*(84+reader_ui_extra(26)),
                     612, 76+reader_ui_extra(26)};
}

EpdRect reader_slider_rect(int slider) {
    // 字号滑杆位于排版整行列表上方；排版设置内 1..7 每行一种参数，绘制与拖动共用位置。
    // Size rail sits above the typography list; layout rows 1..7 use one full-width row per parameter.
    if (slider == 0) return (EpdRect){36,508-reader_ui_extra(182),612,76};
    if (slider >= 1 && slider <= 7) return (EpdRect){36, 516 + (slider - 1) * 66, 612, 66};
    return (EpdRect){0, 0, 0, 0};
}

void draw_reader_size_slider(uint8_t *fb, int px) {
    char label[16];
    snprintf(label, sizeof(label), "%d", px);
    draw_pill_slider(fb, reader_slider_rect(0), "字号", label,
                     px - BOOK_PX_MIN, BOOK_PX_MAX - BOOK_PX_MIN + 1, 24, 18);
}

// 字体名称复用已加载的阅读字库，不替换成内建界面字形。/ Preview the loaded reader face without substituting the built-in UI face.
static void draw_reading_font_name(uint8_t *fb,EpdRect box,const char *name) {
    char shown[TTF_FONT_NAME_MAX];
    const char *localized=ui_tr(name);
    size_t len=strlen(localized);
    if (len>=sizeof(shown)) {
        len=sizeof(shown)-1;
        while (len && ((unsigned char)localized[len]&0xc0)==0x80) --len;
    }
    memcpy(shown,localized,len);
    shown[len]=0;
    int prior_slot=ttf_font_select(TTF_FONT_SLOT_SYSTEM);
    bool prior_aa=ttf_get_antialias();ttf_set_antialias(true);
    int px=ui_text_effective_px(27),above=0,below=0;
    while(px>1){
        ttf_measure_line_px(px,shown,&above,&below);
        if(above+below+2<=box.height)break;
        --px;
    }
    while(*shown && ttf_text_width_px(px,shown)>box.width){
        size_t n=strlen(shown)-1;
        while(n && ((unsigned char)shown[n]&0xc0)==0x80)--n;
        shown[n]=0;
    }
    ttf_measure_line_px(px,shown,&above,&below);
    ttf_draw_text_px(fb,box.x,box.y+box.height/2+(above-below)/2,px,shown,
                     EPD_DRAW_ALIGN_LEFT,UI_INK_BLACK,UI_INK_WHITE);
    ttf_set_antialias(prior_aa);ttf_font_select(prior_slot);
}

void draw_font_pair(uint8_t *fb, EpdRect card, const char *title, const char *value, ui_icon_t icon) {
    ui_text_box(fb, (EpdRect){card.x+20, card.y+8, 244, card.height-16}, 27, title, EPD_DRAW_ALIGN_LEFT, false);
    EpdRect value_box = {card.x+278, card.y+8, card.width-332, card.height-16};
    if (!strcmp(title, "阅读字体")) draw_reading_font_name(fb, value_box, value);
    else ui_text_box(fb, value_box, 24, value, EPD_DRAW_ALIGN_RIGHT, false);
    ui_draw_icon(fb, card.x+card.width-20, card.y+card.height/2, 26,
                 icon, 0x38);
    ui_hairline(fb, card.y+card.height-1, card.x+20, card.width-40, 0xa0);
}

void reader_weight_value(char *out,size_t size,int steps){
    if(!steps){snprintf(out,size,ui_tr("标准"));return;}
    unsigned amount=steps<0?-steps:steps,whole=amount/16,fraction=(amount%16)*625;
    snprintf(out,size,"%c%u.%04u",steps<0?'-':'+',whole,fraction);
    size_t n=strlen(out);while(n&&out[n-1]=='0')out[--n]=0;if(n&&out[n-1]=='.')out[--n]=0;
}

EpdRect reader_weight_rect(int index) { return (EpdRect){index?542:56,909,86,86}; }

int reader_weight_step(int x,int y) {
    if(ui_rect_hit(reader_weight_rect(0),x,y))return -1;
    if(ui_rect_hit(reader_weight_rect(1),x,y))return 1;
    return 0;
}

void reader_typography_paint(uint8_t *fb,const reader_typography_t *values) {
    draw_reader_size_slider(fb, values->px);
    draw_font_pair(fb, s_font_card, "阅读字体", values->face, UI_ICON_CHEVRON_RIGHT);
    char weight_value[20];reader_weight_value(weight_value,sizeof(weight_value),values->weight);
    draw_font_pair(fb, s_weight_card, "字重", weight_value, UI_ICON_CHEVRON_RIGHT);
    draw_font_pair(fb, s_title_style_card, "标题样式", values->heading, UI_ICON_CHEVRON_RIGHT);
    draw_font_pair(fb, s_layout_card, "行距与边距", "段距 · 缩进", UI_ICON_CHEVRON_RIGHT);
    draw_font_pair(fb, s_book_display_card, "精排设置", "样式 · 字体 · 插图", UI_ICON_CHEVRON_RIGHT);
    const bool night_locked = values->night_locked;
    const app_book_antialias_t aa = night_locked ? APP_BOOK_AA_OFF : values->antialias;
    draw_font_pair(fb, s_antialias_card, "抗锯齿",
                   aa == APP_BOOK_AA_WEAK ? "弱" : aa == APP_BOOK_AA_OFF ? "关闭" : "标准",
                   night_locked ? UI_ICON_LOCK : UI_ICON_ROTATE_CW);
    static const char *const rule_names[] = {"无", "虚线", "点线", "实线"};
    draw_font_pair(fb, s_rule_card, "阅读线", rule_names[values->rule], UI_ICON_CHEVRON_RIGHT);
}

void reader_typography_weight_paint(uint8_t *fb,int weight) {
    reader_panel_text_vc(fb, 342, 730, 22, "调整阅读文字粗细", EPD_DRAW_ALIGN_CENTER, false);
    int prior_slot=ttf_font_select(TTF_FONT_SLOT_SYSTEM);
    int prior_weight=ttf_get_stroke_adjust_fine();
    ttf_set_stroke_adjust_fine_scoped(weight);
    ttf_draw_text_px(fb, 342, 833, 48, ui_tr("阅读文字 Aa 123"), EPD_DRAW_ALIGN_CENTER, 0, 15);
    ttf_set_stroke_adjust_fine_scoped(prior_weight);
    ttf_font_select(prior_slot);
    ui_fill_round_rect(fb,(EpdRect){36,895,612,114},57,0xe0);
    ui_draw_control_frame(fb,(EpdRect){36,895,612,114},57,0x30);
    for(int i=0;i<2;++i){EpdRect control=reader_weight_rect(i);epd_fill_circle(control.x+43,952,43,UI_GRAY_WHITE,fb);ui_draw_control_frame(fb,control,43,0x30);}
    ui_fill_rect_fast((EpdRect){87,951,24,3},weight<=-APP_BOOK_WEIGHT_FINE_MAX?UI_GRAY_LIGHT:UI_GRAY_BLACK,fb);
    ui_fill_rect_fast((EpdRect){573,951,24,3},weight>=APP_BOOK_WEIGHT_FINE_MAX?UI_GRAY_LIGHT:UI_GRAY_BLACK,fb);
    ui_fill_rect_fast((EpdRect){584,941,3,24},weight>=APP_BOOK_WEIGHT_FINE_MAX?UI_GRAY_LIGHT:UI_GRAY_BLACK,fb);
    char value[20];reader_weight_value(value,sizeof(value),weight);
    reader_panel_text_vc(fb,342,936,44,value,EPD_DRAW_ALIGN_CENTER,false);
    reader_panel_text_vc(fb,342,975,20,"像素 · 每次 1/16",EPD_DRAW_ALIGN_CENTER,false);
    reader_panel_text_vc(fb, 342, 1030, 20, "标准保留字体原始笔画", EPD_DRAW_ALIGN_CENTER, false);
    reader_panel_text_vc(fb, 342, 1070, 20, "同时适用于导入字体和书内字体", EPD_DRAW_ALIGN_CENTER, false);
}

/* ---- 阅读线 / Reading guides ---- */

const EpdRect s_rule_follow = {36, 978, 612, 108};
const EpdRect s_rule_offset_up = {204, 1106, 136, 80};
const EpdRect s_rule_offset_reset = {350, 1106, 152, 80};
const EpdRect s_rule_offset_down = {512, 1106, 136, 80};

int reader_rule_top(int style) {
    return !style ? 970 : style == 3 ? 634 : 450;
}

EpdRect rule_style_rect(int style, int index) {
    return (EpdRect){36 + index * 156, reader_rule_top(style) + 110, 144, 110};
}

static EpdRect rule_level_rect(int row, int level) {
    return (EpdRect){204 + level * 90, 690 + row * 92, 84, 88};
}

static book_guide_field_t rule_field(int style, int row) {
    if (style == 3 || !row) return BOOK_GUIDE_INK;
    if (style == 2) return row == 1 ? BOOK_GUIDE_DOT_SIZE : BOOK_GUIDE_DOT_DENSITY;
    return row == 1 ? BOOK_GUIDE_DASH_LENGTH : BOOK_GUIDE_DASH_DENSITY;
}

int reader_rule_level_hit(int style, bool night, int x, int y, book_guide_field_t *field) {
    if (!style) return -1;
    for (int row = style == 3 ? 2 : 0; row < 3; ++row) {
        book_guide_field_t candidate = rule_field(style, row);
        if (night && candidate == BOOK_GUIDE_INK) continue;
        for (int level = 0; level < BOOK_GUIDE_LEVELS; ++level) {
            if (!ui_rect_hit(rule_level_rect(row, level), x, y)) continue;
            *field = candidate;
            return level;
        }
    }
    return -1;
}

static void rule_label(uint8_t *fb, int y, const char *label, const char *value) {
    ui_text_box(fb, (EpdRect){36, y+3, 156, 44}, 26, label, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){36, y+48, 156, 36}, 21, value, EPD_DRAW_ALIGN_LEFT, false);
}

static void rule_level_sample(uint8_t *fb, EpdRect r, book_guide_field_t field, int level, bool active) {
    int cx = r.x + r.width/2, cy = r.y + r.height/2;
    r.y += 10;
    r.height -= 20;
    const int value = book_guide_value(field, level);
    if (field == BOOK_GUIDE_INK) {
        // 色样必须保留正文灰阶，不走控件三色映射。/ Preserve body grays instead of the three-tone control palette.
        if (active) ui_draw_control_frame(fb, r, 13, UI_GRAY_BLACK);
        ui_fill_round_rect_raw(fb, (EpdRect){r.x+7,r.y+7,r.width-14,r.height-14}, 8, value);
        if (active) ui_draw_icon(fb, cx, cy, 32, UI_ICON_CHECK, value >= 0x90 ? UI_GRAY_BLACK : UI_GRAY_WHITE);
        return;
    }
    if (active) ui_fill_round_rect(fb, r, 13, UI_GRAY_BLACK);
    else ui_draw_round_rect(fb, r, 13, UI_GRAY_BLACK);
    uint8_t ink = active ? UI_GRAY_WHITE : UI_GRAY_BLACK;
    if (field == BOOK_GUIDE_DASH_LENGTH) {
        ui_fill_rect_fast((EpdRect){cx-value, cy-2, 2*value, 4}, ink, fb);
    } else if (field == BOOK_GUIDE_DOT_SIZE) {
        epd_fill_circle(cx, cy, value, ink, fb);
    } else {
        for (int j = 0; j < level + 2; ++j) {
            int x = cx - 28 + j * 56 / (level + 1);
            if (field == BOOK_GUIDE_DOT_DENSITY) epd_fill_circle(x, cy, 2, ink, fb);
            else ui_fill_rect_fast((EpdRect){x-4, cy-2, 8, 4}, ink, fb);
        }
    }
}

void reader_typography_rule_paint(uint8_t *fb, int selected, bool follow, int line_offset, book_guide_t guide, bool night) {
    static const char *const names[] = {"无", "虚线", "点线", "实线"};
    for (int i = 0; i < 4; ++i) {
        EpdRect card = rule_style_rect(selected, i);
        bool active = selected == i;
        ui_draw_control_frame(fb, card, 20, UI_GRAY_BLACK);
        if (active) {
            ui_draw_control_frame(fb, (EpdRect){card.x+2, card.y+2, card.width-4, card.height-4}, 18, UI_GRAY_BLACK);
            epd_fill_circle(card.x+card.width-21, card.y+25, 12, UI_GRAY_BLACK, fb);
            ui_draw_icon(fb, card.x+card.width-21, card.y+25, 19, UI_ICON_CHECK, UI_GRAY_WHITE);
        }
        ui_text_box(fb, (EpdRect){card.x+12,card.y+10,card.width-46,48}, 26, names[i], EPD_DRAW_ALIGN_CENTER, false);
        if (i == 2) {
            for (int j = 0; j < 8; ++j) epd_fill_circle(card.x+26+13*j, card.y+79, 2, UI_GRAY_BLACK, fb);
        } else if (i) {
            int start = card.x + 25, end = card.x + card.width - 25;
            int span = i == 1 ? 12 : end - start, step = i == 1 ? 20 : end - start;
            for (int x = start; x < end; x += step)
                ui_fill_rect_fast((EpdRect){x, card.y+78, x + span <= end ? span : end - x, 3}, UI_GRAY_BLACK, fb);
        } else ui_text_box(fb, (EpdRect){card.x+8,card.y+60,card.width-16,38}, 19, "不显示", EPD_DRAW_ALIGN_CENTER, false);
    }
    if (!selected) return;
    static const char *const labels[] = {"线条深浅", "短横长度", "虚线密度", "圆点大小", "点线密度"};
    static const char *const tones[] = {"很浅", "浅灰", "中灰", "深灰", "纯黑"};
    static const char *const densities[] = {"很疏", "较疏", "适中", "较密", "很密"};
    for (int row = selected == 3 ? 2 : 0; row < 3; ++row) {
        book_guide_field_t field = rule_field(selected, row);
        int y = rule_level_rect(row, 0).y, level = guide.level[field];
        if (field == BOOK_GUIDE_INK && night) {
            rule_label(fb, y, labels[field], "夜间纯白");
            ui_draw_icon(fb, 606, y+44, 34, UI_ICON_LOCK, UI_GRAY_BLACK);
            continue;
        }
        char pixels[16];
        snprintf(pixels, sizeof(pixels), "%d px", book_guide_value(field, level));
        const char *value = field == BOOK_GUIDE_INK ? tones[level] :
            field == BOOK_GUIDE_DASH_LENGTH || field == BOOK_GUIDE_DOT_SIZE ? pixels : densities[level];
        rule_label(fb, y, labels[field], value);
        for (int i = 0; i < BOOK_GUIDE_LEVELS; ++i)
            rule_level_sample(fb, rule_level_rect(row, i), field, i, i == level);
    }
    ui_hairline(fb, s_rule_follow.y, 36, 612, 0xa0);
    ui_text_box(fb, (EpdRect){36, s_rule_follow.y+8, 480, 46}, 27, "跟随正文", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){36, s_rule_follow.y+56, 480, 42}, 20,
                follow ? "仅显示在文字下方" : "沿正文区域铺满整行", EPD_DRAW_ALIGN_LEFT, false);
    ui_reader_settings_switch(fb, (EpdRect){573, s_rule_follow.y+33, 75, 42}, follow);
    ui_hairline(fb, s_rule_follow.y+s_rule_follow.height-1, 36, 612, 0xa0);
    char offset[16];
    snprintf(offset, sizeof(offset), "%+d px", line_offset);
    rule_label(fb, s_rule_offset_up.y-4, "上下位置", line_offset ? offset : "居中");
    const EpdRect controls[] = {s_rule_offset_up, s_rule_offset_reset, s_rule_offset_down};
    const char *const moves[] = {"上移 2px", "恢复居中", "下移 2px"};
    for (int i = 0; i < 3; ++i) {
        ui_fill_round_rect_raw(fb, controls[i], 16, 0xe0);
        ui_draw_round_rect(fb, controls[i], 16, UI_GRAY_BLACK);
        ui_text_box(fb, (EpdRect){controls[i].x+8, controls[i].y+8, controls[i].width-16, controls[i].height-16},
                    22, moves[i], EPD_DRAW_ALIGN_CENTER, false);
    }
}

EpdRect indent_choice_rect(int index) { return (EpdRect){214 + index * 108, 1000, 100, 80}; }

EpdRect indent_adjust_rect(int index) {
    const EpdRect controls[] = {{214,1092,100,90}, {322,1092,208,90}, {538,1092,100,90}};
    return controls[index];
}

int indent_adjust_hit(int x, int y) {
    for(int i=0;i<3;++i){
        EpdRect r=indent_adjust_rect(i);
        r.x-=4;r.width+=8;r.y-=6;r.height+=16;
        if(ui_rect_hit(r,x,y))return i;
    }
    return -1;
}

void reader_typography_indent_nudge_paint(uint8_t *fb,int value,int pressed_control) {
    char adjustment[28];snprintf(adjustment,sizeof(adjustment),ui_tr("%+d px · 复位"),value);
    const char *labels[]={"−",adjustment,"+"};
    for(int i=0;i<3;++i){
        EpdRect control=indent_adjust_rect(i);
        bool pressed=pressed_control==i;
        ui_fill_round_rect(fb,control,16,pressed?UI_GRAY_BLACK:0xf0);
        ui_draw_control_frame(fb,control,16,0x50);
        ui_text_box(fb,(EpdRect){control.x+8,control.y+5,control.width-16,control.height-10},i==1?22:31,labels[i],EPD_DRAW_ALIGN_CENTER,pressed);
    }
}

void reader_typography_indent_paint(uint8_t *fb,int indent) {
    EpdRect indent_row=indent_choice_rect(0);
    ui_text_box(fb,(EpdRect){42,indent_row.y,154,indent_row.height},24,"首行缩进",EPD_DRAW_ALIGN_LEFT,false);
    static const char* indent_names[] = {"无", "1字", "2字", "3字"};
    for (int i = 0; i < 4; ++i) {
        EpdRect choice = indent_choice_rect(i);
        bool selected = i == indent;
        ui_fill_round_rect(fb, choice, 16, selected ? UI_GRAY_BLACK : 0xe4);
        ui_draw_control_frame(fb, choice, 16, selected ? UI_GRAY_BLACK : 0x98);
        ui_text_box(fb,(EpdRect){choice.x+8,choice.y+5,choice.width-16,choice.height-10},23,indent_names[i],EPD_DRAW_ALIGN_CENTER,selected);
    }
    // 标签、长按与局部刷新共用微调行的高度。/ The label, hold hits and local refresh share the nudge row height.
    EpdRect adjust_row=indent_adjust_rect(0);
    ui_text_box(fb,(EpdRect){42,adjust_row.y,154,adjust_row.height},24,"缩进微调",EPD_DRAW_ALIGN_LEFT,false);
}

int reader_font_picker_top(void) { return app_settings_system_font_size()>=150?270:584; }

EpdRect reader_font_pick_rect(int slot) {
    bool large=app_settings_system_font_size()>=150;
    int columns=large?2:3;
    return (EpdRect){36+(slot%columns)*(large?314:204),
                     reader_font_picker_top()+(large?150:131)+(slot/columns)*146,
                     large?298:180,126};
}
