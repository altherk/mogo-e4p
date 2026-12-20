/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：从 app_book 提取的阅读设置绘制与共用几何；调用方持有设置和页面状态。
 * English: Reader-setting painting and shared geometry extracted from app_book; callers own settings and page state.
 */
#include "../ui/ui_locale.h"
#include "ui_reader_settings.h"
#include "ui_kit.h"
#include <stdio.h>

static int settings_extra(unsigned scale, int maximum) {
    if (scale < 100) scale = 100;
    if (scale > 200) scale = 200;
    return (int)(scale - 100) * maximum / 100;
}

int ui_reader_settings_top(unsigned system_font_size) {
    return 412 - settings_extra(system_font_size, 140);
}

ui_reader_settings_group_t ui_reader_settings_group(int index) {
    static const ui_reader_settings_group_t groups[UI_READER_SETTINGS_COUNT] = {
        UI_READER_SETTINGS_REFRESH, UI_READER_SETTINGS_REFRESH,
        UI_READER_SETTINGS_INPUT, UI_READER_SETTINGS_INPUT,
        UI_READER_SETTINGS_PAGE, UI_READER_SETTINGS_PAGE,
        UI_READER_SETTINGS_PAGE, UI_READER_SETTINGS_INPUT,
        UI_READER_SETTINGS_INPUT,
    };
    return index >= 0 && index < UI_READER_SETTINGS_COUNT ? groups[index] : UI_READER_SETTINGS_GROUP_COUNT;
}

EpdRect ui_reader_settings_tab_rect(unsigned system_font_size, int index) {
    if (index < 0 || index >= UI_READER_SETTINGS_GROUP_COUNT) return (EpdRect){0, 0, 0, 0};
    return (EpdRect){36 + index * 208, ui_reader_settings_top(system_font_size) + 108, 196, 64};
}

EpdRect ui_reader_settings_rect(unsigned system_font_size, int index) {
    static const int rows[UI_READER_SETTINGS_COUNT] = {0, 1, 0, 1, 0, 1, 2, 2, 3};
    if (index < 0 || index >= UI_READER_SETTINGS_COUNT) return (EpdRect){0, 0, 0, 0};
    int extra = settings_extra(system_font_size, 28);
    return (EpdRect){36, ui_reader_settings_top(system_font_size) + 196 + rows[index] * (120 + extra),
                     612, 112 + extra};
}

static void draw_settings_switch(uint8_t *fb, EpdRect track, bool on, bool locked) {
    ui_fill_round_rect(fb, track, 19, on ? (locked ? 0x80 : 0x38) : 0xc4);
    int cx = track.x + (on ? 49 : 20);
    epd_fill_circle(cx, track.y + 19, 16, UI_GRAY_WHITE, fb);
    epd_draw_circle(cx, track.y + 19, 16, locked ? 0x68 : UI_GRAY_BLACK, fb);
    if (locked) ui_draw_icon(fb, cx, track.y + 19, 20, UI_ICON_LOCK, 0x38);
}

void ui_reader_settings_switch(uint8_t *fb, EpdRect track, bool on) {
    draw_settings_switch(fb, track, on, false);
}

void ui_reader_settings_locked_switch(uint8_t *fb, EpdRect track, bool on) {
    draw_settings_switch(fb, track, on, true);
}

static void draw_reading_card(uint8_t *fb, unsigned scale, int index, const char *title,
                              const char *value, ui_icon_t icon) {
    EpdRect card = ui_reader_settings_rect(scale, index);
    ui_text_box(fb, (EpdRect){card.x+20, card.y+8, 490, card.height/2-8}, 27, title, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){card.x+20, card.y+card.height/2, 490, card.height/2-8}, 23, value, EPD_DRAW_ALIGN_LEFT, false);
    ui_draw_icon(fb, card.x+card.width-38, card.y+card.height/2, 30,
                 icon, 0x38);
    ui_hairline(fb, card.y+card.height-1, card.x+20, card.width-40, 0xa0);
}

static void draw_reading_toggle(uint8_t *fb, EpdRect row, const char *title,
                                const char *detail, bool on, bool locked) {
    ui_text_box(fb, (EpdRect){row.x+20, row.y+8, row.width-134, row.height/2-8}, 27, title, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){row.x+20, row.y+row.height/2, row.width-134, row.height/2-8}, 21,
                detail ? detail : on ? "开启" : "关闭", EPD_DRAW_ALIGN_LEFT, false);
    draw_settings_switch(fb, (EpdRect){row.x+row.width-90, row.y+row.height/2-19, 69, 39}, on, locked);
    ui_hairline(fb, row.y+row.height-1, row.x+20, row.width-40, 0xa0);
}

int ui_book_display_top(unsigned scale) {
    return 1200 - 132 - UI_BOOK_DISPLAY_COUNT * (120 + settings_extra(scale, 28));
}

EpdRect ui_book_display_rect(unsigned scale, int row) {
    if (row < 0 || row >= UI_BOOK_DISPLAY_COUNT) return (EpdRect){0};
    int step = 120 + settings_extra(scale, 28);
    return (EpdRect){36, ui_book_display_top(scale) + 108 + row * step, 612, step - 8};
}

void ui_book_display_draw(uint8_t *fb, unsigned scale, const bool values[UI_BOOK_DISPLAY_COUNT], bool night) {
    static const char *const titles[] = {"书内样式", "书内字体", "正文黑度优化", "隐藏插图", "标注样式"};
    static const char *const details[] = {"关闭后使用统一排版", "使用书中自带的字体", "加深书内样式中的灰色文字", "跳过正文图片，保留原书文件", ""};
    for (int i = 0; i < UI_BOOK_DISPLAY_COUNT; ++i) {
        // 标注样式跟随同一系统开关：开是文字下方划线，关是浅灰底色高亮。/ Annotation style: on draws underline, off fills a light-gray highlight band.
        const char *detail = i == UI_BOOK_ANNOTATION_UNDERLINE
            ? (values[i] ? "划线：文字下方画线" : "高亮：文字浅灰底色") : details[i];
        draw_reading_toggle(fb, ui_book_display_rect(scale, i), titles[i], detail, values[i],
                            night && i == UI_BOOK_HIDE_IMAGES);
    }
}

void ui_reader_settings_draw(uint8_t *fb, const ui_reader_settings_values_t *values) {
    static const char *const tabs[] = {"操作", "页面", "刷新"};
    unsigned scale = values->system_font_size;
    for (int i = 0; i < UI_READER_SETTINGS_GROUP_COUNT; ++i) {
        EpdRect tab = ui_reader_settings_tab_rect(scale, i);
        bool selected = values->group == (ui_reader_settings_group_t)i;
        ui_fill_round_rect(fb, tab, 16, selected ? UI_GRAY_BLACK : 0xec);
        ui_text_box(fb, (EpdRect){tab.x+12, tab.y+6, tab.width-24, tab.height-12}, 28, tabs[i], EPD_DRAW_ALIGN_CENTER, selected);
    }
    if (values->group == UI_READER_SETTINGS_INPUT) {
        const char *turn_value = values->swipe_turn ? "仅滑动 · 四向滑动"
            : values->grid_tap ? "九宫格 · 自定义点按"
            : values->vertical_turn ? "上下点按 · 左右滑动"
            : "左右点按 · 左右滑动";
        char auto_turn[32];
        unsigned sec = values->auto_turn_sec ? values->auto_turn_sec : 10u;
        if (values->auto_turn_on) snprintf(auto_turn, sizeof(auto_turn), ui_tr("开启 · 每 %u 秒"), sec);
        else snprintf(auto_turn, sizeof(auto_turn), ui_tr("关闭 · %u 秒"), sec);
        draw_reading_card(fb, scale, 2, "翻页方式", turn_value, UI_ICON_CHEVRON_RIGHT);
        draw_reading_card(fb, scale, 3, "按键控制", "短按、长按与双击动作", UI_ICON_CHEVRON_RIGHT);
        draw_reading_toggle(fb, ui_reader_settings_rect(scale, 7), "关闭触摸", "先在按键控制绑定触摸开关", values->touch_disabled, false);
        draw_reading_card(fb, scale, 8, "自动翻页", auto_turn, UI_ICON_CHEVRON_RIGHT);
    } else if (values->group == UI_READER_SETTINGS_PAGE) {
        draw_reading_toggle(fb, ui_reader_settings_rect(scale, 4), "状态栏", "阅读时显示时间与电量", values->statusbar, false);
        draw_reading_card(fb, scale, 5, "页眉页脚", "显示内容、栏高与进度条", UI_ICON_CHEVRON_RIGHT);
        draw_reading_toggle(fb, ui_reader_settings_rect(scale, 6), "竖排文字", "从右到左排列正文", values->vertical_text, false);
    } else if (values->group == UI_READER_SETTINGS_REFRESH) {
        char interval[24];
        if (values->full_pages) snprintf(interval, sizeof(interval), ui_tr("每 %u 页"), values->full_pages);
        else snprintf(interval, sizeof(interval), "%s", ui_tr("不强制"));
        draw_reading_card(fb, scale, 0, "自动全刷", interval, UI_ICON_ROTATE_CW);
        draw_reading_card(fb, scale, 1, "翻页效果", values->turn_effect ? "水波纹" : "普通",
                          values->night_locked ? UI_ICON_LOCK : UI_ICON_ROTATE_CW);
    }
}

EpdRect ui_reader_turn_mode_rect(unsigned mode) {
    return mode < UI_READER_TURN_MODE_COUNT ? (EpdRect){36, 290 + (int)mode * 180, 612, 166} : (EpdRect){0};
}
EpdRect ui_reader_turn_shake_rect(void) { return (EpdRect){36, 1020, 612, 100}; }

void ui_reader_turn_settings_draw(uint8_t *fb, unsigned mode, bool shake) {
    static const char *const titles[UI_READER_TURN_MODE_COUNT] = {"左右翻页", "上下翻页", "九宫格翻页", "滑动翻页"};
    static const char *const details[UI_READER_TURN_MODE_COUNT] = {
        "左右各半，轻点翻页", "上 1/3，下 2/3", "九个区域，自定义动作", "仅手滑翻页，四向滑动",
    };
    for (unsigned i = 0; i < UI_READER_TURN_MODE_COUNT; ++i) {
        EpdRect card = ui_reader_turn_mode_rect(i);
        bool selected = mode == i;
        ui_fill_round_rect(fb, card, 20, selected ? 0xe8 : UI_GRAY_WHITE);
        ui_draw_control_frame(fb, card, 20, selected ? UI_GRAY_BLACK : 0x80);
        if (selected) ui_draw_control_frame(fb, (EpdRect){card.x+2,card.y+2,card.width-4,card.height-4},18,UI_GRAY_BLACK);
        EpdRect diagram = {60, card.y + 15, 128, 136};
        ui_fill_round_rect(fb, diagram, 10, UI_GRAY_WHITE);
        ui_draw_control_frame(fb, diagram, 10, 0x60);
        if (i == 0) {
            ui_fill_rect_fast((EpdRect){diagram.x+64,diagram.y+1,1,134},0x60,fb);
            ui_draw_icon(fb,diagram.x+32,diagram.y+68,26,UI_ICON_CHEVRON_LEFT,UI_GRAY_BLACK);
            ui_draw_icon(fb,diagram.x+96,diagram.y+68,26,UI_ICON_CHEVRON_RIGHT,UI_GRAY_BLACK);
        } else if (i == 1) {
            ui_hairline(fb,diagram.y+45,diagram.x+1,126,0x60);
            ui_draw_icon(fb,diagram.x+64,diagram.y+23,24,UI_ICON_CHEVRON_UP,UI_GRAY_BLACK);
            ui_draw_icon(fb,diagram.x+64,diagram.y+91,26,UI_ICON_CHEVRON_DOWN,UI_GRAY_BLACK);
        } else if (i == 2) {
            for(int k=1;k<3;++k){
                ui_fill_rect_fast((EpdRect){diagram.x+k*128/3,diagram.y+1,1,134},0x60,fb);
                ui_hairline(fb,diagram.y+k*45,diagram.x+1,126,0x60);
            }
            ui_fill_round_rect(fb,(EpdRect){diagram.x+45,diagram.y+46,38,44},6,UI_GRAY_BLACK);
            ui_text_box(fb,(EpdRect){diagram.x+46,diagram.y+47,36,42},24,"＋",EPD_DRAW_ALIGN_CENTER,true);
        } else {
            epd_fill_circle(diagram.x+64,diagram.y+68,5,0x60,fb);
            ui_draw_icon(fb,diagram.x+28,diagram.y+68,22,UI_ICON_CHEVRON_LEFT,UI_GRAY_BLACK);
            ui_draw_icon(fb,diagram.x+100,diagram.y+68,22,UI_ICON_CHEVRON_RIGHT,UI_GRAY_BLACK);
            ui_draw_icon(fb,diagram.x+64,diagram.y+28,22,UI_ICON_CHEVRON_UP,UI_GRAY_BLACK);
            ui_draw_icon(fb,diagram.x+64,diagram.y+108,22,UI_ICON_CHEVRON_DOWN,UI_GRAY_BLACK);
        }
        ui_text_box(fb,(EpdRect){216,card.y+24,340,50},30,titles[i],EPD_DRAW_ALIGN_LEFT,false);
        ui_text_box(fb,(EpdRect){216,card.y+84,370,52},22,details[i],EPD_DRAW_ALIGN_LEFT,false);
        epd_draw_circle(610,card.y+52,12,UI_GRAY_BLACK,fb);
        if(selected)epd_fill_circle(610,card.y+52,7,UI_GRAY_BLACK,fb);
        if(i==2)ui_draw_icon(fb,610,card.y+116,26,UI_ICON_CHEVRON_RIGHT,UI_GRAY_BLACK);
    }
    EpdRect row=ui_reader_turn_shake_rect();
    ui_text_box(fb,(EpdRect){row.x+20,row.y+4,440,44},26,"晃动翻页",EPD_DRAW_ALIGN_LEFT,false);
    ui_text_box(fb,(EpdRect){row.x+20,row.y+50,440,38},20,"左晃上一页，右晃下一页",EPD_DRAW_ALIGN_LEFT,false);
    ui_reader_settings_switch(fb,(EpdRect){row.x+row.width-90,row.y+30,69,39},shake);
}

EpdRect ui_reader_auto_turn_toggle_rect(void) { return (EpdRect){36, 756, 612, 112}; }

EpdRect ui_reader_auto_turn_option_rect(unsigned index) {
    return index < UI_READER_AUTO_TURN_OPTION_COUNT
        ? (EpdRect){38 + (int)index * 124, 948, 112, 84} : (EpdRect){0};
}

uint8_t ui_reader_auto_turn_option_sec(unsigned index) {
    static const uint8_t options[UI_READER_AUTO_TURN_OPTION_COUNT] = {5, 10, 15, 20, 30};
    return index < UI_READER_AUTO_TURN_OPTION_COUNT ? options[index] : 0;
}

void ui_reader_auto_turn_settings_draw(uint8_t *fb, bool active, uint8_t seconds) {
    static const char *const labels[UI_READER_AUTO_TURN_OPTION_COUNT] = {"5秒", "10秒", "15秒", "20秒", "30秒"};
    draw_reading_toggle(fb, ui_reader_auto_turn_toggle_rect(), "自动翻页", "退出阅读或锁屏自动停止", active, false);
    ui_text_box(fb, (EpdRect){56, 888, 572, 44}, 24, "翻页间隔", EPD_DRAW_ALIGN_LEFT, false);
    for (unsigned i = 0; i < UI_READER_AUTO_TURN_OPTION_COUNT; ++i) {
        EpdRect pill = ui_reader_auto_turn_option_rect(i);
        bool selected = ui_reader_auto_turn_option_sec(i) == seconds;
        ui_fill_round_rect(fb, pill, 18, selected ? UI_GRAY_BLACK : UI_GRAY_WHITE);
        if (!selected) ui_draw_control_frame(fb, pill, 18, 0x70);
        ui_text_box(fb, (EpdRect){pill.x + 8, pill.y + 12, pill.width - 16, pill.height - 24},
                    26, labels[i], EPD_DRAW_ALIGN_CENTER, selected);
    }
    ui_text_box(fb, (EpdRect){56, 1060, 572, 48}, 21, "手动翻页重新计时，末页自动停止", EPD_DRAW_ALIGN_LEFT, false);
}
