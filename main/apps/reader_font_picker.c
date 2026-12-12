/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：从阅读页迁出的字体选择面板，管理目录页、预览准备及卡片绘制。
 * English: Reading font sheet extracted from the book page: catalog paging, preview prep and card paint.
 */
#include "reader_font_picker.h"
#include "reader_typography_ui.h"
#include "font/ttf_font_preview.h"
#include "ui/ui_locale.h"
#include <stdio.h>
#include <string.h>

#define BOOK_FONT_PAGE 9

static int s_font_page;
static bool s_font_picker_page_pending;

static int font_picker_page_count(int count) {
    return count > 0 ? (count - 1) / BOOK_FONT_PAGE + 1 : 1;
}

void reader_font_picker_begin(void) {
    int count = ttf_font_scan();
    s_font_page = 0;
    s_font_picker_page_pending = false;
    const char *active = ttf_font_path();
    for (int i = 0; i < count; ++i) {
        const ttf_font_item_t *item = ttf_font_item(i);
        if (item && !strcmp(active, item->path)) {
            s_font_page = i / BOOK_FONT_PAGE;
            break;
        }
    }
}

bool reader_font_picker_turn(bool forward) {
    int next = s_font_page + (forward ? 1 : -1);
    if (next < 0 || next >= font_picker_page_count(ttf_font_count())) return false;
    s_font_page = next;
    s_font_picker_page_pending = true;
    return true;
}

bool reader_font_picker_take_refresh(void) {
    const bool pending = s_font_picker_page_pending;
    s_font_picker_page_pending = false;
    return pending;
}

const ttf_font_item_t *reader_font_picker_hit(int x, int y) {
    int count = ttf_font_count(), start = s_font_page * BOOK_FONT_PAGE;
    for (int slot = 0; slot < BOOK_FONT_PAGE && start + slot < count; ++slot) {
        if (ui_rect_hit(reader_font_pick_rect(slot), x, y)) return ttf_font_item(start + slot);
    }
    return NULL;
}

static void font_picker_label_spec(const reader_font_picker_text_t *text, const ttf_font_item_t *item, EpdRect card,
                                   char *label, size_t cap,
                                   int *max_px, int *max_w, int *max_h) {
    text->copy(label, cap, ttf_font_localized_name(item->name));
    *max_w = card.width - 32;
    *max_h = card.height - 24;
    *max_px = ui_text_effective_px(25);
    text->fit(label, *max_px, *max_w);
}
void reader_font_picker_prepare(const reader_font_picker_text_t *text) {
    int count = ttf_font_count();
    int start = s_font_page * BOOK_FONT_PAGE;
    ui_text_set_system_scale(true);
    for (int slot = 0; slot < BOOK_FONT_PAGE && start + slot < count; ++slot) {
        const ttf_font_item_t *item = ttf_font_item(start + slot);
        if (!item) continue;
        EpdRect card = reader_font_pick_rect(slot);
        char label[TTF_FONT_NAME_MAX];
        int max_px = 0, max_w = 0, max_h = 0;
        font_picker_label_spec(text, item, card, label, sizeof(label), &max_px, &max_w, &max_h);
        (void)ttf_font_preview_prepare(item->path, label, max_px, max_w, max_h);
    }
    ui_text_set_system_scale(false);
}
void reader_font_picker_paint(uint8_t *fb, int top, const reader_font_picker_text_t *text) {
    int count = ttf_font_count();
    int pages = font_picker_page_count(count);
    char current[96];
    snprintf(current, sizeof(current), ui_tr("当前选择 · %s  %d/%d"), ttf_font_display_name(), s_font_page + 1, pages);
    text->fit(current, ui_text_effective_px(20), 540);
    ui_text_box(fb,(EpdRect){90,top+94,504,32},20,current,EPD_DRAW_ALIGN_CENTER,false);
    int start = s_font_page * BOOK_FONT_PAGE;
    const char *active = ttf_font_path();
    for (int slot = 0; slot < BOOK_FONT_PAGE && start + slot < count; ++slot) {
        const ttf_font_item_t *item = ttf_font_item(start + slot);
        if (!item) continue;
        EpdRect card = reader_font_pick_rect(slot);
        bool selected = !strcmp(active, item->path);
        // 阅读字体卡片统一纯白底，去除灰底；选中态用加粗黑框和角点区分，避免浅灰残影与白边。
        // Keep reading-font cards pure white (no gray fills); indicate selection with a bold frame and corner dot.
        ui_fill_round_rect(fb, card, 18, UI_GRAY_WHITE);
        ui_draw_control_frame(fb, card, 18, selected ? UI_GRAY_BLACK : 0x88);
        if (selected) {
            ui_draw_control_frame(fb, (EpdRect){card.x + 1, card.y + 1, card.width - 2, card.height - 2},
                                  17, UI_GRAY_BLACK);
        }
        char label[TTF_FONT_NAME_MAX];
        int max_px = 0, max_w = 0, max_h = 0;
        font_picker_label_spec(text, item, card, label, sizeof(label), &max_px, &max_w, &max_h);
        if (!ttf_font_preview_draw_cached(fb, card.x + card.width / 2, card.y + card.height / 2,
                                          item->path, label, max_px, max_w, max_h)) {
            char fallback[TTF_FONT_NAME_MAX];
            text->copy(fallback, sizeof(fallback), ttf_font_localized_name(item->name));
            text->fit(fallback, max_px, max_w);
            ui_text_box(fb, ui_inset_rect(card, 16), 25, fallback, EPD_DRAW_ALIGN_CENTER, false);
        }
        if (selected) epd_fill_circle(card.x+card.width-22,card.y+22,7,UI_GRAY_BLACK,fb);
    }
    if (!count) reader_panel_text_vc(fb, 342, 780, 24, "所选字体目录中没有可用字体", EPD_DRAW_ALIGN_CENTER, false);
}
