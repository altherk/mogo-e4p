/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：阅读设置面板的绘制和命中几何，不写设置、不触发重排。
 * English: Paint and hit geometry for reader controls, without setting changes or reflow.
 */
#include "reader_controls_ui.h"
#include "ui/ui_reader_heading.h"
#include "ui/ui_reader_settings.h"
#include "ui/ui_kit.h"
#include "ui/ui_locale.h"
#include "settings.h"
#include "font/ttf_font.h"
#include <stdio.h>
#include <string.h>

_Static_assert(TITLE_STYLE_BAND_WINDOW_TOP ==
                   (READER_HEADING_BAND_HEIGHT - READER_HEADING_BLOCK_HEIGHT) / 2,
               "preview window must keep showing the centred heading block");
_Static_assert(TITLE_STYLE_WINDOW_HEIGHT == READER_HEADING_BLOCK_HEIGHT,
               "preview window height must equal the heading block height");
_Static_assert(TITLE_STYLE_VIEW_TOP + TITLE_STYLE_VIEW_HEIGHT == TITLE_STYLE_VIEW_BOTTOM,
               "viewport bottom must follow from its top and height");
_Static_assert(TITLE_STYLE_VIEW_HEIGHT == TITLE_STYLE_VIEW_SLOTS * TITLE_STYLE_CARD_PITCH,
               "viewport must hold whole slots only");
_Static_assert(TITLE_STYLE_SHEET_TOP == UI_LOCK_HEIGHT / 3,
               "sheet covers two thirds of the screen");

// 槽顶含滚动量：负值表示该槽已滚到视口上方。
// Slot top including the scroll offset: a negative value means the slot has scrolled above the viewport.
static int title_style_slot_y(int scroll,int slot) {
    return TITLE_STYLE_VIEW_TOP - scroll + slot * TITLE_STYLE_CARD_PITCH;
}

static const char* const s_title_style_names[] = {"中央章徽", "边框索引", "左锋题签", "静页余白", "跟随原书（默认）", "菱形章徽"};
static const char* const s_title_style_details[] = {
    "胶囊式章节序号居中悬于章名上方",
    "完整细框搭配主题色粗边，结构清晰醒目",
    "左对齐标题，以主题色竖线强调",
    "极简居中标题，以细线收束留白",
    "保留原书章节标题、扉页插图与顺序",
    "居中章名上方配菱形与两侧短线",
};
const char *reader_title_style_name(int style) {
    return style >= 0 && style < APP_BOOK_TITLE_STYLE_COUNT ? ui_tr(s_title_style_names[style]) : "";
}
EpdRect reader_controls_heading_card_rect(int scroll,int index) {
    // 原书卡排第一，持久化的旧四档值不重新编号。
    // Show the book option first without changing any persisted decoration value.
    int slot=index+1;
    if(index==APP_BOOK_TITLE_STYLE_ORIGINAL)slot=1;
    else if(index<APP_BOOK_TITLE_STYLE_ORIGINAL)++slot;
    return (EpdRect){36, title_style_slot_y(scroll,slot), 612, TITLE_STYLE_CARD_HEIGHT};
}
static EpdRect title_style_window_rect(int scroll,int index) {
    EpdRect card = reader_controls_heading_card_rect(scroll,index);
    return (EpdRect){card.x, card.y + TITLE_STYLE_WINDOW_TOP, card.width, TITLE_STYLE_WINDOW_HEIGHT};
}
// 卡片上方那行说明：没有横排题头的书先说清楚，其余时候显示选中样式的描述。
// The line above the cards: a book without a horizontal heading says so, otherwise the selected
// style's description.
static const char *title_style_note(const reader_controls_heading_t *panel) {
    if (!panel->book_has_headings) return "当前书籍没有章节题头，样式对 EPUB / MOBI / AZW3 生效";
    if (panel->vertical) return ui_tr("竖排保留原文，按列显示题头装饰");
    return ui_tr(s_title_style_details[panel->selected]);
}
// 字号行：左标签加「−／当前值 · 复位／+」三段，与「缩进微调」同款；绘制与命中共用同一组矩形。
// 行顶相对槽 0 计算，随滚动一起移动。
// The size row: a left label plus the -/value-reset/+ trio, the same shape as the indent nudge, with
// one set of rectangles shared by painting and hit testing. Its top is relative to slot 0 and moves
// with the scroll.
#define TITLE_STYLE_SIZE_ROW_TOP 76
EpdRect reader_controls_heading_size_rect(int scroll,int index) {
    const EpdRect controls[] = {{214, TITLE_STYLE_SIZE_ROW_TOP, 100, 64},
                                {322, TITLE_STYLE_SIZE_ROW_TOP, 208, 64},
                                {538, TITLE_STYLE_SIZE_ROW_TOP, 100, 64}};
    if (index<0 || index>=3) return (EpdRect){0};
    EpdRect rect = controls[index];
    rect.y += title_style_slot_y(scroll,0);
    return rect;
}

// 面板里只显示当前档位，改档立刻重画面板；预览固定基准档，所以这里的反馈就是数字与位置本身。
// The row only reports the current level and a tap repaints the panel; previews stay at the reference
// level, so this row's feedback is the number itself.
static void draw_heading_size_row(uint8_t *fb,const reader_controls_heading_t *panel) {
    char value[32];
    snprintf(value, sizeof(value), ui_tr("%d px · 复位"), panel->size);
    const char *labels[] = {"−", value, "+"};
    ui_text_box(fb, (EpdRect){42, reader_controls_heading_size_rect(panel->scroll,0).y, 154, 64}, 24, "标题字号",
                EPD_DRAW_ALIGN_LEFT, false);
    for (int i = 0; i < 3; ++i) {
        EpdRect control = reader_controls_heading_size_rect(panel->scroll,i);
        ui_fill_round_rect(fb, control, 16, 0xf0);
        ui_draw_control_frame(fb, control, 16, 0x50);
        ui_text_box(fb, (EpdRect){control.x + 8, control.y + 5, control.width - 16, control.height - 10},
                    i == 1 ? 22 : 31, labels[i], EPD_DRAW_ALIGN_CENTER, false);
    }
}

void reader_controls_heading_paint(uint8_t *fb,const reader_controls_heading_t *panel) {
    const char *title=panel->title && *panel->title?panel->title:"远方来信";
    const char *label=panel->title && *panel->title?(panel->label?panel->label:""):"第十二章";
    // 只画完整落在视口里的槽；滚动步长与槽高同为 230，落点永远对齐，不会切出半张卡。
    // Paint only slots fully inside the viewport; the step equals the slot height, so a card is never
    // cut in half.
    int first = panel->scroll / TITLE_STYLE_CARD_PITCH;
    int selected = panel->selected;
    for (int slot = first; slot < first + TITLE_STYLE_VIEW_SLOTS && slot <= APP_BOOK_TITLE_STYLE_COUNT; ++slot) {
        if (slot == 0) {
            int y = title_style_slot_y(panel->scroll,0);
            ui_text_box(fb,(EpdRect){36,y+12,612,30},19,title_style_note(panel),EPD_DRAW_ALIGN_CENTER,false);
            draw_heading_size_row(fb,panel);
            char current[64];
            snprintf(current, sizeof(current), ui_tr("当前样式 · %s"), reader_title_style_name(selected));
            ui_text_box(fb,(EpdRect){42,y+160,360,30},19,current,EPD_DRAW_ALIGN_LEFT,false);
            ui_text_box(fb,(EpdRect){420,y+160,222,30},19,"上滑查看更多",EPD_DRAW_ALIGN_RIGHT,false);
            continue;
        }
        int i=slot-1;
        if(slot==1)i=APP_BOOK_TITLE_STYLE_ORIGINAL;
        else if(i<=APP_BOOK_TITLE_STYLE_ORIGINAL)--i;
        EpdRect card = reader_controls_heading_card_rect(panel->scroll,i);
        bool active = i == selected;
        // 卡片底 → 预览窗底 → 内容 → 卡片边框：白色预览窗铺到卡片边缘，边框必须最后画，
        // 否则底边与左右两边会被它擦掉，卡片看着像开口的。
        // Card fill, window fill, content, then the card frame: the white window reaches the card's
        // edge, so the frame has to come last or the bottom and side borders are erased.
        ui_fill_round_rect(fb, card, 20, active ? 0xe6 : 0xf2);
        EpdRect window = title_style_window_rect(panel->scroll,i);
        ui_fill_rect_fast(window, UI_GRAY_WHITE, fb);
        ui_hairline(fb, window.y, window.x, window.width, 0xb0);
        ui_text_box(fb,(EpdRect){card.x+16,card.y+2,card.width-60,36},21,reader_title_style_name(i),EPD_DRAW_ALIGN_LEFT,false);
        if (active) epd_fill_circle(card.x+card.width-27,card.y+16,7,UI_GRAY_BLACK,fb);
        // 预览使用对应绘制器的装饰，但固定字号方便对比。字号控件只修改正文。
        // Preview the active renderer's ornament at a fixed size for comparison, independently of the body size.
        const int prior_slot = ttf_font_select(TTF_FONT_SLOT_SYSTEM);
        if (i==APP_BOOK_TITLE_STYLE_ORIGINAL) {
            ui_text_box(fb,(EpdRect){window.x+28,window.y+43,window.width-56,53},34,
                        title,EPD_DRAW_ALIGN_LEFT,false);
            ttf_font_select(prior_slot);
            ui_text_box(fb,(EpdRect){window.x+28,window.y+98,window.width-56,40},21,
                        ui_tr(s_title_style_details[i]),EPD_DRAW_ALIGN_LEFT,false);
        }
        else {
            draw_reader_title_style(fb, (EpdRect){window.x, window.y - TITLE_STYLE_BAND_WINDOW_TOP,
                                              window.width, READER_HEADING_BAND_HEIGHT},
                                i, APP_BOOK_TITLE_SIZE_DEFAULT, label,
                                title);
            ttf_font_select(prior_slot);
        }
        ui_draw_control_frame(fb, card, 20, active ? UI_GRAY_BLACK : 0x88);
        if (active) ui_draw_control_frame(fb,(EpdRect){card.x+1,card.y+1,card.width-2,card.height-2},19,UI_GRAY_BLACK);
    }
    // 滚动条按槽位总高度与三槽视口的比例定位。
    // Position the scroll thumb by the ratio of content slots to the three-slot viewport.
    const int track_top = TITLE_STYLE_VIEW_TOP + 8;
    const int track_height = TITLE_STYLE_VIEW_HEIGHT - 16;
    const int content_height = (APP_BOOK_TITLE_STYLE_COUNT + 1) * TITLE_STYLE_CARD_PITCH;
    const int max_scroll = content_height - TITLE_STYLE_VIEW_HEIGHT;
    int thumb_height = track_height * TITLE_STYLE_VIEW_HEIGHT / content_height;
    int thumb_top = track_top + (track_height - thumb_height) * panel->scroll / max_scroll;
    ui_fill_round_rect(fb,(EpdRect){660,track_top,4,track_height},2,0xd8);
    ui_fill_round_rect(fb,(EpdRect){660,thumb_top,4,thumb_height},2,0x78);
}

/* ---- 阅读工具栏 / Reader toolbar ---- */

static void draw_reader_tool_icon(uint8_t* fb, int cx, int cy, int kind, bool selected) {
    // 阅读工具栏图标全部来自 Lucide；已保存的书签用带勾的一档区分未保存。
    // Reader toolbar icons all come from Lucide; a saved bookmark uses the check
    // variant for the saved state.
    static const ui_icon_t tools[] = {
        UI_ICON_LIST, UI_ICON_BOOKMARK, UI_ICON_TYPE,
        UI_ICON_SLIDERS_HORIZONTAL, UI_ICON_ELLIPSIS,
    };
    if (kind < 0 || kind >= BOOK_TOOL_COUNT) return;
    const ui_icon_t icon = kind == 1 && selected ? UI_ICON_BOOKMARK_CHECK : tools[kind];
    ui_draw_icon(fb, cx, cy, 40, icon, 0x38);
}

// 悬浮章节栏中央章名优先复用已装载的阅读字库，避免被内建 UI 字库截断缺轮廓；
// 仅在使用内建字体时回退到 ui_text_value_box 以保留位图补字。
// Paint the floating chapter title with the active reading TTF when loaded, avoiding missing
// builtin UI outlines; fall back to ui_text_value_box only when the builtin face is active.
void reader_controls_chapter_bar_title(uint8_t *fb, EpdRect box, int max_px, const char *title) {
    if (!fb || !title || !*title || box.width <= 0 || box.height <= 0) return;
    if (!ttf_font_ready() || ttf_font_is_builtin()) {
        ui_text_value_box(fb, box, 22, title, EPD_DRAW_ALIGN_CENTER, false);
        return;
    }
    int prior_slot = ttf_font_select(TTF_FONT_SLOT_SYSTEM);
    bool prior_aa = ttf_get_antialias();
    ttf_set_antialias(true);
    int px = ui_text_effective_px(22);
    if (max_px > 0 && px > max_px) px = max_px;
    int above = 0, below = 0;
    while (px > 12) {
        ttf_measure_line_px(px, title, &above, &below);
        if (above + below + 2 <= box.height) break;
        --px;
    }
    int min_px = px * 3 / 4;
    if (min_px < 12) min_px = 12;
    char shown[128];
    snprintf(shown, sizeof(shown), "%s", title);
    if (ttf_text_width_px(min_px, shown) <= box.width) {
        while (px > min_px && ttf_text_width_px(px, shown) > box.width) --px;
    } else {
        px = min_px;
        size_t lo = 0, hi = strnlen(title, sizeof(shown) - sizeof("…")), best = 0;
        while (lo <= hi) {
            size_t mid = lo + (hi - lo) / 2, end = mid;
            while (end && ((unsigned char)title[end] & 0xc0) == 0x80) --end;
            memcpy(shown, title, end);
            memcpy(shown + end, "…", sizeof("…"));
            if (ttf_text_width_px(px, shown) <= box.width) { best = end; lo = mid + 1; }
            else if (mid) hi = mid - 1;
            else break;
        }
        memcpy(shown, title, best);
        memcpy(shown + best, "…", sizeof("…"));
    }
    ttf_measure_line_px(px, shown, &above, &below);
    ttf_draw_text_px(fb, box.x + box.width / 2, box.y + box.height / 2 + (above - below) / 2,
                     px, shown, EPD_DRAW_ALIGN_CENTER, UI_INK_BLACK, UI_INK_WHITE);
    ttf_set_antialias(prior_aa);
    ttf_font_select(prior_slot);
}

void reader_controls_chapter_bar_paint(uint8_t *fb,EpdRect bar,EpdRect prev,EpdRect next,
                                       const char *title,bool can_prev,bool can_next) {
    EpdRect shadow = {bar.x + 2, bar.y + 4, bar.width, bar.height};
    ui_fill_round_rect(fb, shadow, 20, 0xC8);
    ui_fill_round_rect(fb, bar, 20, UI_GRAY_WHITE);
    ui_draw_control_frame(fb, bar, 20, UI_GRAY_BLACK);
    const int cy = bar.y + bar.height / 2;
    // 细竖线分隔左右章节跳转按钮与中间章节名，两钮共用同一适配字号；禁用态平滑淡化抗锯齿像素。
    // Thin vertical dividers separate the chapter title; Previous and Next share one fitted size,
    // and disabled labels smoothly lift antialiased ink toward white to avoid hollow stroke edges.
    ui_fill_rect_fast((EpdRect){prev.x + prev.width, bar.y + 20, 1, bar.height - 40}, 0xB8, fb);
    ui_fill_rect_fast((EpdRect){next.x - 1, bar.y + 20, 1, bar.height - 40}, 0xB8, fb);
    int px = ui_text_effective_px(24);
    px = ui_text_fit_px(px, prev.width - 62, bar.height - 20, "上一章");
    px = ui_text_fit_px(px, next.width - 62, bar.height - 20, "下一章");
    ui_draw_icon(fb, prev.x + 26, cy, 26, UI_ICON_CHEVRON_LEFT, can_prev ? UI_GRAY_BLACK : 0xA0);
    EpdRect prev_label = {prev.x + 44, prev.y + 8, prev.width - 56, prev.height - 16};
    ui_text_fixed_vc(fb, prev_label.x + prev_label.width / 2, cy, px, "上一章", EPD_DRAW_ALIGN_CENTER, false);
    if (!can_prev)
        for (int y = prev_label.y; y < prev_label.y + prev_label.height; ++y)
            for (int x = prev_label.x; x < prev_label.x + prev_label.width; ++x) {
                uint8_t p = ui_read_pixel(fb, x, y);
                if (p < 15) epd_draw_pixel(x, y, (uint8_t)((10 + (p * 5 + 7) / 15) << 4), fb);
            }
    if (title && *title) {
        EpdRect mid = {prev.x + prev.width + 14, bar.y + 10, next.x - (prev.x + prev.width) - 28, bar.height - 20};
        reader_controls_chapter_bar_title(fb, mid, px, title);
    }
    ui_draw_icon(fb, next.x + next.width - 26, cy, 26, UI_ICON_CHEVRON_RIGHT, can_next ? UI_GRAY_BLACK : 0xA0);
    EpdRect next_label = {next.x + 12, next.y + 8, next.width - 56, next.height - 16};
    ui_text_fixed_vc(fb, next_label.x + next_label.width / 2, cy, px, "下一章", EPD_DRAW_ALIGN_CENTER, false);
    if (!can_next)
        for (int y = next_label.y; y < next_label.y + next_label.height; ++y)
            for (int x = next_label.x; x < next_label.x + next_label.width; ++x) {
                uint8_t p = ui_read_pixel(fb, x, y);
                if (p < 15) epd_draw_pixel(x, y, (uint8_t)((10 + (p * 5 + 7) / 15) << 4), fb);
            }
}

void reader_controls_chapter_bar_progress_paint(uint8_t *fb, EpdRect bar, EpdRect prev, EpdRect next,
                                                const char *title, bool can_prev, bool can_next,
                                                const reader_controls_chapter_progress_t *progress) {
    if (!progress || !progress->active) {
        reader_controls_chapter_bar_paint(fb, bar, prev, next, title, can_prev, can_next);
        return;
    }
    // 复用切章栏外壳与左右按钮，中间改绘双行章名+章内进度与极细进度线。
    // Reuse the floating bar shell and side buttons, drawing a two-line title/progress summary and thin indicator line in the center.
    reader_controls_chapter_bar_paint(fb, bar, prev, next, NULL, can_prev, can_next);
    const int mid_x = prev.x + prev.width;
    const int mid_w = next.x - mid_x;
    if (mid_w <= 28) return;
    if (title && *title) {
        EpdRect title_box = {mid_x + 14, bar.y + 7, mid_w - 28, 30};
        reader_controls_chapter_bar_title(fb, title_box, 20, title);
    }
    char sub[48];
    unsigned num = 0, den = 1;
    if (progress->sliced) {
        unsigned pct = progress->current > 100u ? 100u : progress->current;
        snprintf(sub, sizeof(sub), ui_tr("章内 %u%%"), pct);
        num = pct;
        den = 100u;
    } else {
        unsigned total = progress->total ? progress->total : 1u;
        unsigned cur = progress->current ? progress->current : 1u;
        if (cur > total) cur = total;
        snprintf(sub, sizeof(sub), ui_tr("第 %u / %u 页"), cur, total);
        num = cur > 1u ? cur - 1u : 0u;
        den = total > 1u ? total - 1u : 1u;
    }
    int sub_px = ui_text_effective_px(18);
    if (sub_px > 21) sub_px = 21;
    sub_px = ui_text_fit_px(sub_px, mid_w - 24, 22, sub);
    ui_text_fixed_ink_vc(fb, mid_x + mid_w / 2, bar.y + 50, sub_px, sub, EPD_DRAW_ALIGN_CENTER, 0x50);
    const int inset = mid_w > 56 ? 20 : 12;
    const int line_w = mid_w - inset * 2;
    if (line_w >= 16) {
        const int line_y = bar.y + bar.height - 12;
        ui_fill_round_rect_raw(fb, (EpdRect){mid_x + inset, line_y, line_w, 4}, 2, 0xD4);
        int fill_w = (int)((uint64_t)line_w * num / den);
        if (fill_w < 4) fill_w = 4;
        if (fill_w > line_w) fill_w = line_w;
        ui_fill_round_rect_raw(fb, (EpdRect){mid_x + inset, line_y, fill_w, 4}, 2, 0x20);
    }
}

EpdRect reader_controls_chapter_scrubber_track_rect(EpdRect bar) {
    const int top_h = 72;
    const int bot_cy = bar.y + top_h + (bar.height - top_h) / 2;
    const int track_x = bar.x + 108;
    int track_w = bar.width - 216;
    if (track_w < 16) track_w = 16;
    return (EpdRect){track_x, bot_cy - 4, track_w, 8};
}

EpdRect reader_controls_chapter_scrubber_control_rect(EpdRect bar, reader_controls_scrubber_hit_t kind) {
    const int top_h = 72;
    const int bot_cy = bar.y + top_h + (bar.height - top_h) / 2;
    switch (kind) {
        case READER_SCRUBBER_HIT_BACK:
            return (EpdRect){bar.x + 8, bar.y + 8, 138, 56};
        case READER_SCRUBBER_HIT_UNDO:
            return (EpdRect){bar.x + bar.width - 150, bar.y + 13, 136, 46};
        case READER_SCRUBBER_HIT_MINUS:
            return (EpdRect){bar.x + 18, bot_cy - 24, 64, 48};
        case READER_SCRUBBER_HIT_PLUS:
            return (EpdRect){bar.x + bar.width - 18 - 64, bot_cy - 24, 64, 48};
        case READER_SCRUBBER_HIT_TRACK: {
            EpdRect track = reader_controls_chapter_scrubber_track_rect(bar);
            return (EpdRect){track.x - 16, bar.y + top_h + 1, track.width + 32, bar.height - top_h - 1};
        }
        case READER_SCRUBBER_HIT_BODY:
            return bar;
        default:
            return (EpdRect){0, 0, 0, 0};
    }
}

reader_controls_scrubber_hit_t reader_controls_chapter_scrubber_hit(EpdRect bar, int x, int y) {
    static const reader_controls_scrubber_hit_t order[] = {
        READER_SCRUBBER_HIT_BACK,
        READER_SCRUBBER_HIT_UNDO,
        READER_SCRUBBER_HIT_MINUS,
        READER_SCRUBBER_HIT_PLUS,
        READER_SCRUBBER_HIT_TRACK,
    };
    for (size_t i = 0; i < sizeof(order) / sizeof(order[0]); ++i)
        if (ui_rect_hit(reader_controls_chapter_scrubber_control_rect(bar, order[i]), x, y))
            return order[i];
    return ui_rect_hit(bar, x, y) ? READER_SCRUBBER_HIT_BODY : READER_SCRUBBER_HIT_NONE;
}

unsigned reader_controls_chapter_scrubber_value_at(EpdRect bar, int x, bool sliced, unsigned total) {
    EpdRect track = reader_controls_chapter_scrubber_track_rect(bar);
    int dx = x - track.x;
    if (dx < 0) dx = 0;
    if (dx > track.width) dx = track.width;
    if (sliced)
        return (unsigned)(((uint64_t)dx * 100u + (uint64_t)track.width / 2u) / (uint64_t)track.width);
    if (total <= 1u) return 1u;
    unsigned span = total - 1u;
    unsigned offset = (unsigned)(((uint64_t)dx * span + (uint64_t)track.width / 2u) / (uint64_t)track.width);
    return 1u + (offset > span ? span : offset);
}

static void fade_disabled_rect(uint8_t *fb, EpdRect r) {
    for (int y = r.y; y < r.y + r.height; ++y)
        for (int x = r.x; x < r.x + r.width; ++x) {
            uint8_t p = ui_read_pixel(fb, x, y);
            if (p < 15) epd_draw_pixel(x, y, (uint8_t)((10 + (p * 5 + 7) / 15) << 4), fb);
        }
}

static void draw_scrubber_stepper(uint8_t *fb, EpdRect rect, const char *symbol, bool enabled) {
    ui_fill_round_rect_raw(fb, rect, 14, UI_GRAY_WHITE);
    ui_draw_round_rect_raw(fb, rect, 14, enabled ? 0x70 : 0xC8);
    if (enabled) ui_draw_round_rect_raw(fb, ui_inset_rect(rect, 1), 13, 0xB0);
    ui_text_fixed_ink_vc(fb, rect.x + rect.width / 2, rect.y + rect.height / 2, 30, symbol,
                         EPD_DRAW_ALIGN_CENTER, UI_GRAY_BLACK);
    if (!enabled) fade_disabled_rect(fb, ui_inset_rect(rect, 3));
}

void reader_controls_chapter_scrubber_paint(uint8_t *fb, EpdRect bar,
                                            const reader_controls_chapter_scrubber_t *scrubber) {
    if (!fb || !scrubber || bar.width <= 0 || bar.height <= 0) return;
    EpdRect shadow = {bar.x + 2, bar.y + 4, bar.width, bar.height};
    ui_fill_round_rect(fb, shadow, 20, 0xC8);
    ui_fill_round_rect(fb, bar, 20, UI_GRAY_WHITE);
    ui_draw_control_frame(fb, bar, 20, UI_GRAY_BLACK);

    const int top_h = 72;
    const int top_cy = bar.y + top_h / 2;
    const EpdRect back_r = reader_controls_chapter_scrubber_control_rect(bar, READER_SCRUBBER_HIT_BACK);
    const EpdRect undo_r = reader_controls_chapter_scrubber_control_rect(bar, READER_SCRUBBER_HIT_UNDO);
    const EpdRect minus_r = reader_controls_chapter_scrubber_control_rect(bar, READER_SCRUBBER_HIT_MINUS);
    const EpdRect plus_r = reader_controls_chapter_scrubber_control_rect(bar, READER_SCRUBBER_HIT_PLUS);
    const EpdRect track = reader_controls_chapter_scrubber_track_rect(bar);
    const int bot_cy = track.y + track.height / 2;

    // 上行左：返回切章栏。/ Top-left: return to chapter-jump bar.
    ui_draw_icon(fb, back_r.x + 22, top_cy, 26, UI_ICON_CHEVRON_LEFT, UI_GRAY_BLACK);
    int back_px = ui_text_effective_px(25);
    if (back_px > 28) back_px = 28;
    back_px = ui_text_fit_px(back_px, back_r.width - 42, 44, "返回");
    ui_text_fixed_ink_vc(fb, back_r.x + 40, top_cy, back_px, "返回", EPD_DRAW_ALIGN_LEFT, UI_GRAY_BLACK);

    // 上行右：回原页胶囊按钮。/ Top-right: return-to-origin pill button.
    unsigned total = scrubber->sliced ? 100u : (scrubber->total >= 2u ? scrubber->total : 2u);
    unsigned val = scrubber->value;
    unsigned origin = scrubber->origin;
    if (scrubber->sliced) {
        if (val > 100u) val = 100u;
        if (origin > 100u) origin = 100u;
    } else {
        if (val < 1u) val = 1u;
        if (val > total) val = total;
        if (origin < 1u) origin = 1u;
        if (origin > total) origin = total;
    }
    char undo_label[32];
    if (scrubber->sliced) snprintf(undo_label, sizeof(undo_label), "%s", ui_tr("回原位"));
    else snprintf(undo_label, sizeof(undo_label), ui_tr("回第%u页"), origin);
    ui_fill_round_rect_raw(fb, undo_r, 23, UI_GRAY_WHITE);
    ui_draw_round_rect_raw(fb, undo_r, 23, scrubber->can_undo ? 0x20 : 0xC8);
    if (scrubber->can_undo) ui_draw_round_rect_raw(fb, ui_inset_rect(undo_r, 1), 22, 0x60);
    int undo_px = ui_text_effective_px(23);
    if (undo_px > 26) undo_px = 26;
    undo_px = ui_text_fit_px(undo_px, undo_r.width - 18, 36, undo_label);
    ui_text_fixed_ink_vc(fb, undo_r.x + undo_r.width / 2, top_cy, undo_px, undo_label,
                         EPD_DRAW_ALIGN_CENTER, UI_GRAY_BLACK);
    if (!scrubber->can_undo) fade_disabled_rect(fb, ui_inset_rect(undo_r, 3));

    // 上行中：当前或拖动预览的页码与百分比。/ Top-center: current or drag-preview page and percentage.
    char mid_label[64];
    if (scrubber->sliced) {
        if (scrubber->dragging) snprintf(mid_label, sizeof(mid_label), ui_tr("章内 %u%% · 松手跳转"), val);
        else snprintf(mid_label, sizeof(mid_label), ui_tr("章内 %u%%"), val);
    } else {
        unsigned pct = (unsigned)(((uint64_t)(val - 1u) * 100u + (total - 1u) / 2u) / (total - 1u));
        if (pct > 100u) pct = 100u;
        if (scrubber->dragging) snprintf(mid_label, sizeof(mid_label), ui_tr("第 %u / %u 页 · 松手跳转"), val, total);
        else snprintf(mid_label, sizeof(mid_label), ui_tr("第 %u / %u 页 · %u%%"), val, total, pct);
    }
    const int mid_left = back_r.x + back_r.width + 4;
    const int mid_right = undo_r.x - 4;
    const int mid_w = mid_right - mid_left;
    if (mid_w > 24) {
        int mid_px = ui_text_effective_px(scrubber->dragging ? 24 : 26);
        if (mid_px > 29) mid_px = 29;
        mid_px = ui_text_fit_px(mid_px, mid_w - 8, 46, mid_label);
        ui_text_fixed_ink_vc(fb, (mid_left + mid_right) / 2, top_cy, mid_px, mid_label,
                             EPD_DRAW_ALIGN_CENTER, UI_GRAY_BLACK);
    }

    // 细分隔线。/ Hairline row divider.
    ui_fill_rect_fast((EpdRect){bar.x + 20, bar.y + top_h, bar.width - 40, 1}, 0xD8, fb);

    // 下行：−/+ 按钮与宽滑杆轨道。/ Bottom row: -/+ steppers and wide slider track.
    const bool can_minus = scrubber->sliced ? val > 0u : val > 1u;
    const bool can_plus = scrubber->sliced ? val < 100u : val < total;
    draw_scrubber_stepper(fb, minus_r, "−", can_minus);
    draw_scrubber_stepper(fb, plus_r, "+", can_plus);

    unsigned num = scrubber->sliced ? val : val - 1u;
    unsigned den = scrubber->sliced ? 100u : total - 1u;
    unsigned orig_num = scrubber->sliced ? origin : origin - 1u;
    int fill_w = (int)((uint64_t)track.width * num / den);
    if (fill_w < 0) fill_w = 0;
    if (fill_w > track.width) fill_w = track.width;
    int knob_x = track.x + fill_w;

    ui_fill_round_rect_raw(fb, track, 4, 0xCC);
    if (fill_w > 0)
        ui_fill_round_rect_raw(fb, (EpdRect){track.x, track.y, fill_w, track.height}, 4, 0x20);

    // 跳离原页后在轨道上标出进入时的原位置刻度。/ Mark entry origin on the track once moved away.
    if (scrubber->can_undo) {
        int orig_x = track.x + (int)((uint64_t)track.width * orig_num / den);
        ui_fill_round_rect_raw(fb, (EpdRect){orig_x - 2, bot_cy - 10, 4, 20}, 2, 0x88);
    }

    const int knob_r = scrubber->dragging ? 21 : 19;
    epd_fill_circle(knob_x, bot_cy, knob_r, UI_GRAY_WHITE, fb);
    epd_draw_circle(knob_x, bot_cy, knob_r, UI_GRAY_BLACK, fb);
    epd_draw_circle(knob_x, bot_cy, knob_r - 1, 0x40, fb);
    if (scrubber->dragging) epd_draw_circle(knob_x, bot_cy, knob_r - 2, 0x60, fb);
}

void reader_controls_toolbar_paint(uint8_t *fb,EpdRect band,const EpdRect tools[BOOK_TOOL_COUNT],bool marked) {
    ui_fill_rect_fast(band, UI_GRAY_WHITE, fb);
    // 1px 浅灰线在白底工具栏上几乎看不见；结构分隔改用深色双像素。
    // A 1 px light-gray rule reads as almost nothing on the white bar; use the dark two-pixel separator.
    ui_draw_separator(fb, band.y, 0, band.width, 0x70);
    const char *labels[] = {"目录", "书签", "排版", "设置", "更多"};
    // 同组共用字号，包括两种书签状态，切换时其他标签也不会跳动。
    // Fit both bookmark states so changing state never resizes its neighbors.
    int px = ui_text_effective_px(24);
    for (int i = 0; i < BOOK_TOOL_COUNT; ++i)
        px = ui_text_fit_px(px, tools[i].width - 12, 40, labels[i]);
    px = ui_text_fit_px(px, tools[1].width - 12, 40, "已书签");
    for (int i = 0; i < BOOK_TOOL_COUNT; ++i) {
        EpdRect rect = tools[i];
        int cx = rect.x + rect.width / 2;
        bool bookmarked = i == 1 && marked;
        draw_reader_tool_icon(fb, cx, rect.y + 42, i, bookmarked);
        ui_text_fixed_vc(fb, cx, rect.y + 83, px, bookmarked ? "已书签" : labels[i], EPD_DRAW_ALIGN_CENTER, false);
    }
}


/* ---- 页眉页脚设置 / Header and footer settings ---- */
// 最后一项跨两列；显示顺序独立于备份中的枚举值。/ The last choice spans two columns; visual order is independent of stored IDs.
static const app_reader_slot_item_t s_chrome_item_order[] = {
    APP_READER_SLOT_TITLE, APP_READER_SLOT_CHAPTER, APP_READER_SLOT_PAGE,
    APP_READER_SLOT_CLOCK, APP_READER_SLOT_DATE, APP_READER_SLOT_PERCENT,
    APP_READER_SLOT_BATTERY, APP_READER_SLOT_ICON_BATTERY, APP_READER_SLOT_PAGE_PROGRESS,
    APP_READER_SLOT_BLANK, APP_READER_SLOT_BATTERY_ICON,
};
_Static_assert(sizeof(s_chrome_item_order)/sizeof(*s_chrome_item_order)==APP_READER_SLOT_COUNT,
               "chrome grid must include every choice");
static const EpdRect s_chrome_reset = {484, 23, 164, 70};
static const EpdRect s_chrome_progress = {36, 1110, 612, 90};

static EpdRect chrome_slot_rect(int bar,int slot) {
    return (EpdRect){58+194*slot,bar?365:163,180,62};
}
static EpdRect chrome_choice_rect(int index) {
    return (EpdRect){36+208*(index%3),548+80*(index/3),index==10?404:196,66};
}
static EpdRect chrome_bar_rect(int bar) {
    return (EpdRect){36,917+93*bar,612,80};
}
static EpdRect chrome_height_button(EpdRect row,bool grow) {
    return (EpdRect){grow?578:403,row.y,63,row.height};
}

reader_controls_chrome_action_t reader_controls_chrome_hit(int x,int y) {
    if (ui_rect_hit(s_chrome_reset,x,y)) return (reader_controls_chrome_action_t){.kind=READER_CHROME_ACTION_RESET};
    if (ui_rect_hit(s_chrome_progress,x,y)) return (reader_controls_chrome_action_t){.kind=READER_CHROME_ACTION_PROGRESS};
    for (int bar=0;bar<2;++bar) {
        for (int slot=0;slot<3;++slot) {
            if (ui_rect_hit(chrome_slot_rect(bar,slot),x,y))
                return (reader_controls_chrome_action_t){.kind=READER_CHROME_ACTION_PICK_SLOT,.bar=bar,.slot=slot};
        }
        EpdRect row=chrome_bar_rect(bar);
        if (!ui_rect_hit(row,x,y)) continue;
        if (x<216) return (reader_controls_chrome_action_t){.kind=READER_CHROME_ACTION_VISIBILITY,.bar=bar};
        for (int i=0;i<2;++i) {
            if (ui_rect_hit(chrome_height_button(row,i!=0),x,y))
                return (reader_controls_chrome_action_t){.kind=READER_CHROME_ACTION_HEIGHT,.bar=bar,.delta=i?1:-1};
        }
    }
    for (int i=0;i<APP_READER_SLOT_COUNT;++i) {
        if (ui_rect_hit(chrome_choice_rect(i),x,y))
            return (reader_controls_chrome_action_t){.kind=READER_CHROME_ACTION_SELECT_ITEM,.item=s_chrome_item_order[i]};
    }
    return (reader_controls_chrome_action_t){0};
}

static void chrome_preview_battery(uint8_t *fb,int x,int cy,const reader_chrome_data_t *data,bool selected) {
    const uint8_t ink=selected?UI_GRAY_WHITE:UI_GRAY_BLACK;
    ui_draw_round_rect_raw(fb,(EpdRect){x,cy-11,40,22},5,ink);
    ui_draw_round_rect_raw(fb,(EpdRect){x+1,cy-10,38,20},4,ink);
    ui_fill_rect_fast((EpdRect){x+41,cy-4,3,8},ink,fb);
    const int level=data->battery>100?100:data->battery;
    if (level>0) ui_fill_rect_fast((EpdRect){x+4,cy-7,(level*32+99)/100,14},ink,fb);
    if (data->charging) {
        ui_draw_icon(fb,x+20,cy,24,UI_ICON_ZAP,selected?UI_GRAY_BLACK:UI_GRAY_WHITE);
        ui_draw_icon(fb,x+20,cy,18,UI_ICON_ZAP,ink);
    }
}

static void chrome_preview_slot(uint8_t *fb,const reader_controls_chrome_t *v,const reader_chrome_data_t *data,
                                unsigned bar,unsigned slot) {
    const EpdRect r=chrome_slot_rect(bar,slot);
    const bool active=v->bar==bar && v->slot==slot;
    const app_reader_slot_item_t item=v->item[bar][slot];
    if (active || v->visible[bar]) ui_fill_round_rect_raw(fb,r,11,active?UI_GRAY_BLACK:0xe0);
    else ui_draw_round_rect_raw(fb,r,11,0xa0);
    EpdRect text=ui_inset_rect(r,7);
    // 隐藏时保留编辑入口，显示已配项而非假装该栏仍可见。/ Hidden rows stay editable, showing assignments instead of live values.
    if (!v->visible[bar]) {
        ui_text_box(fb,text,27,reader_chrome_item_label(item),EPD_DRAW_ALIGN_CENTER,active);
        return;
    }
    if (item==APP_READER_SLOT_ICON_BATTERY || item==APP_READER_SLOT_BATTERY_ICON) {
        const bool combined=item==APP_READER_SLOT_BATTERY_ICON;
        chrome_preview_battery(fb,r.x+(combined?109:68),r.y+r.height/2,data,active);
        if (!combined) return;
        text.width=91;
    }
    char value[96];
    reader_chrome_slot_text(data,item,value,sizeof(value));
    if (item==APP_READER_SLOT_TITLE || item==APP_READER_SLOT_CHAPTER)
        ui_text_value_box(fb,text,30,*value?value:reader_chrome_item_label(item),EPD_DRAW_ALIGN_CENTER,active);
    else ui_text_box(fb,text,item==APP_READER_SLOT_BLANK?36:28,*value?value:item==APP_READER_SLOT_BLANK?"+":"--",
                     EPD_DRAW_ALIGN_CENTER,active);
}

static void chrome_preview(uint8_t *fb,const reader_controls_chrome_t *v,const reader_chrome_data_t *data) {
    ui_draw_round_rect_raw(fb,(EpdRect){36,145,612,301},17,0x50);
    for (unsigned bar=0;bar<2;++bar) for (unsigned slot=0;slot<3;++slot)
        chrome_preview_slot(fb,v,data,bar,slot);
    // 正文仅为排版示例，不从书源抽取或重新分页。/ The body is illustrative; never read or repaginate the book for it.
    ui_text_box(fb,(EpdRect){58,254,568,38},32,"雨停时，山谷还笼在薄雾里。我推开木窗，",EPD_DRAW_ALIGN_CENTER,false);
    ui_text_box(fb,(EpdRect){58,295,568,38},32,"看见溪水绕过老桥，顺着石阶下的小路……",EPD_DRAW_ALIGN_CENTER,false);
    if (v->progress) {
        EpdRect line={59,v->visible[1]?345:435,566,v->visible[1]?6:3};
        ui_fill_rect_fast(line,0xc0,fb);
        line.width=(int)((data->percent>100?100:data->percent)*line.width/100);
        if (line.width) ui_fill_rect_fast(line,UI_GRAY_BLACK,fb);
    }
}

static void chrome_bar_controls(uint8_t *fb,const reader_controls_chrome_t *v,int bar) {
    const EpdRect row=chrome_bar_rect(bar);
    const int cy=row.y+row.height/2;
    ui_text_box(fb,(EpdRect){48,cy-28,80,56},36,bar?"页脚":"页眉",EPD_DRAW_ALIGN_LEFT,false);
    ui_reader_settings_switch(fb,(EpdRect){135,cy-19,69,39},v->visible[bar]);
    ui_text_box(fb,(EpdRect){234,cy-25,110,50},28,"栏高",EPD_DRAW_ALIGN_RIGHT,false);
    ui_draw_round_rect_raw(fb,(EpdRect){403,cy-29,238,58},16,0x70);
    char value[16];
    snprintf(value,sizeof(value),"%d px",v->height[bar]);
    ui_text_box(fb,(EpdRect){471,cy-24,102,48},30,value,EPD_DRAW_ALIGN_CENTER,false);
    for (int i=0;i<2;++i) {
        const EpdRect button=chrome_height_button(row,i!=0);
        const int cx=button.x+button.width/2;
        const int low=bar?APP_READER_FOOTER_HEIGHT_MIN:APP_READER_HEADER_HEIGHT_MIN;
        const int high=bar?APP_READER_FOOTER_HEIGHT_MAX:APP_READER_HEADER_HEIGHT_MAX;
        const uint8_t ink=(i?v->height[bar]>=high:v->height[bar]<=low)?0xa0:UI_GRAY_BLACK;
        ui_fill_rect_fast((EpdRect){i?578:465,cy-14,1,28},0xb0,fb);
        ui_fill_rect_fast((EpdRect){cx-10,cy-1,21,3},ink,fb);
        if (i) ui_fill_rect_fast((EpdRect){cx-1,cy-10,3,21},ink,fb);
    }
}

void reader_controls_chrome_paint(uint8_t *fb,const reader_controls_chrome_t *v,const reader_chrome_data_t *data) {
    static const char *const titles[2][3] = {
        {"页眉左侧内容", "页眉中间内容", "页眉右侧内容"},
        {"页脚左侧内容", "页脚中间内容", "页脚右侧内容"},
    };
    ui_text_box(fb,(EpdRect){206,21,272,74},43,"页眉页脚",EPD_DRAW_ALIGN_CENTER,false);
    ui_text_box(fb,s_chrome_reset,30,"恢复默认",EPD_DRAW_ALIGN_RIGHT,false);
    ui_hairline(fb,113,36,612,0x60);
    chrome_preview(fb,v,data);
    ui_text_box(fb,(EpdRect){38,473,298,62},36,titles[v->bar][v->slot],EPD_DRAW_ALIGN_LEFT,false);
    const char *hint=v->visible[v->bar]?"点预览中的位置切换":"此栏已隐藏，仍可编辑";
    ui_text_box(fb,(EpdRect){344,479,302,50},26,v->error?v->error:hint,EPD_DRAW_ALIGN_RIGHT,false);
    for (int i=0;i<APP_READER_SLOT_COUNT;++i) {
        EpdRect r=chrome_choice_rect(i);
        const app_reader_slot_item_t item=s_chrome_item_order[i];
        const bool selected=v->item[v->bar][v->slot]==item;
        if (selected) {
            ui_fill_round_rect_raw(fb,r,14,0xe0);
            ui_draw_control_frame(fb,r,14,UI_GRAY_BLACK);
            ui_draw_round_rect_raw(fb,ui_inset_rect(r,2),12,UI_GRAY_BLACK);
        } else ui_draw_round_rect_raw(fb,r,14,0x70);
        ui_text_box(fb,ui_inset_rect(r,8),30,reader_chrome_item_label(item),EPD_DRAW_ALIGN_CENTER,false);
    }
    ui_hairline(fb,897,36,612,0x60);
    for (int bar=0;bar<2;++bar) chrome_bar_controls(fb,v,bar);
    ui_hairline(fb,1103,36,612,0x70);
    ui_text_box(fb,(EpdRect){48,s_chrome_progress.y,488,s_chrome_progress.height},36,"页脚进度条",EPD_DRAW_ALIGN_LEFT,false);
    ui_reader_settings_switch(fb,(EpdRect){569,s_chrome_progress.y+26,69,39},v->progress);
}

/* ---- 阅读按键与音量控件 / Reader key and volume controls ---- */
const char *reader_controls_key_label(app_reader_key_action_t action) {
    static const char *const labels[APP_READER_KEY_COUNT] = {
        [APP_READER_KEY_PREV] = "上一页",
        [APP_READER_KEY_NEXT] = "下一页",
        [APP_READER_KEY_PREV_CHAPTER] = "上一章",
        [APP_READER_KEY_NEXT_CHAPTER] = "下一章",
        [APP_READER_KEY_TOOLS] = "阅读工具栏",
        [APP_READER_KEY_LEGACY_FULLSCREEN] = "阅读工具栏",
        [APP_READER_KEY_BACK] = "返回",
        [APP_READER_KEY_HOME] = "返回主页",
        [APP_READER_KEY_REFRESH] = "手动全刷",
        [APP_READER_KEY_NONE] = "不操作",
        // 旧测试固件存过的 7 是已撤销动作，按不操作显示。/ Stored 7 is the withdrawn action and reads as no-op.
        [APP_READER_KEY_LEGACY_BACK] = "不操作",
        [APP_READER_KEY_FRONTLIGHT] = "前光开关",
        [APP_READER_KEY_TOUCH] = "触摸开关",
        [APP_READER_KEY_OPEN_TOC] = "打开目录",
        [APP_READER_KEY_TOGGLE_BOOKMARK] = "切换书签",
        [APP_READER_KEY_SCREENSHOT] = "截屏",
        [APP_READER_KEY_LOCK] = "锁屏",
        [APP_READER_KEY_NIGHT] = "夜间模式",
        [APP_READER_KEY_HIGHLIGHT] = "划线模式",
        [APP_READER_KEY_SHAKE] = "晃动翻页开关",
    };
    return labels[action >= 0 && action < APP_READER_KEY_COUNT ? action : APP_READER_KEY_NONE];
}
// 可见顺序遵循盖板；顶键在最右独立列出。绘制与命中共用几何。
// Follow the cover order, with the upper key last. Paint and hit testing share geometry.
static const unsigned s_reader_key_slots[] = {1, 0, 2, APP_KEY_UP};
static const char *const s_key_names[] = {"中键", "左键", "右键", "上键"};
static const char *const s_key_gestures[] = {"单击", "双击", "长按"};
static EpdRect reader_key_card(unsigned tab) { return (EpdRect){36 + (int)tab * 155, 422, 147, 112}; }
static EpdRect reader_key_row_rect(int row) {
    return row < 3 ? (EpdRect){36, 619 + row * 88, 612, 88} : (EpdRect){36, 970 + (row-3)*98, 612, 98};
}
void reader_controls_keys_paint(uint8_t *fb,const reader_controls_keys_t *keys) {
    if (!keys || keys->tab>=READER_KEY_TABS) return;
    for (unsigned tab = 0; tab < 4; ++tab) {
        EpdRect r = reader_key_card(tab);
        bool active = tab == keys->tab;
        uint8_t ink = active ? UI_GRAY_WHITE : UI_GRAY_BLACK;
        if (active) ui_fill_round_rect(fb, r, 16, UI_GRAY_BLACK);
        else ui_draw_control_frame(fb, r, 16, 0xa0);
        int cx = r.x + r.width/2, cy = r.y + 33;
        if (!tab) {
            epd_draw_circle(cx,cy,11,ink,fb); epd_draw_circle(cx,cy,10,ink,fb);
        } else {
            ui_draw_icon(fb,cx,cy,27,tab == 1 ? UI_ICON_CHEVRON_LEFT : tab == 2 ? UI_ICON_CHEVRON_RIGHT : UI_ICON_CHEVRON_UP,ink);
        }
        ui_text_box(fb,(EpdRect){r.x+6,r.y+54,r.width-12,44},25,s_key_names[tab],EPD_DRAW_ALIGN_CENTER,active);
    }
    ui_text_box(fb,(EpdRect){42,558,600,44},23,"按键动作",EPD_DRAW_ALIGN_LEFT,false);
    ui_text_box(fb,(EpdRect){42,558,600,44},20,s_key_names[keys->tab],EPD_DRAW_ALIGN_RIGHT,false);
    ui_draw_separator(fb,612,36,612,0x38);
    for (int row = 0; row < APP_KEY_GESTURES; ++row) {
        EpdRect r = reader_key_row_rect(row);
        int cy = r.y + r.height/2;
        // 节奏标记：一点、两点、一条长线。不靠灰度分辨手势。/ One dot, two dots, one bar: distinguish rhythms without gray tones.
        if (row == APP_KEY_HOLD) ui_fill_round_rect(fb,(EpdRect){52,cy-3,29,6},3,UI_GRAY_BLACK);
        else {
            epd_fill_circle(row == APP_KEY_DOUBLE ? 58 : 66,cy,4,UI_GRAY_BLACK,fb);
            if (row == APP_KEY_DOUBLE) epd_fill_circle(74,cy,4,UI_GRAY_BLACK,fb);
        }
        ui_text_box(fb,(EpdRect){100,r.y+12,178,64},28,s_key_gestures[row],EPD_DRAW_ALIGN_LEFT,false);
        const char *label = reader_controls_key_label(keys->binding[row]);
        ui_text_box(fb,(EpdRect){284,r.y+12,304,64},26,label,EPD_DRAW_ALIGN_RIGHT,false);
        ui_draw_icon(fb,625,cy,20,UI_ICON_CHEVRON_RIGHT,0x48);
        ui_hairline(fb,r.y+r.height-1,36,612,0xb0);
    }
    ui_text_box(fb,(EpdRect){42,911,600,44},23,"音量键",EPD_DRAW_ALIGN_LEFT,false);
    ui_draw_separator(fb,966,36,612,0x38);
    for (int row = 3; row < READER_KEY_ROW_COUNT; ++row) {
        EpdRect r = reader_key_row_rect(row);
        bool on = row == 3 ? keys->volume : keys->reverse;
        ui_text_box(fb,(EpdRect){52,r.y+(row==3?19:5),470,55},26,row==3?"音量键翻页":"音量键反向",EPD_DRAW_ALIGN_LEFT,false);
        if (row == 4) ui_text_box(fb,(EpdRect){52,r.y+54,470,36},21,on?"上键下一页，下键上一页":"上键上一页，下键下一页",EPD_DRAW_ALIGN_LEFT,false);
        ui_reader_settings_switch(fb,(EpdRect){561,r.y+30,69,39},on);
        if (row == 3) ui_hairline(fb,r.y+r.height-1,36,612,0xb0);
    }
}
// 页面、章节、返回、工具与开关依次成对；仅调整展示，不改变持久化编号。
// Pair pages, chapters, destinations, tools and toggles without renumbering stored actions.
static const app_reader_key_action_t s_reader_key_order[] = {
    APP_READER_KEY_PREV, APP_READER_KEY_NEXT,
    APP_READER_KEY_PREV_CHAPTER, APP_READER_KEY_NEXT_CHAPTER,
    APP_READER_KEY_BACK, APP_READER_KEY_HOME,
    APP_READER_KEY_TOOLS, APP_READER_KEY_REFRESH,
    APP_READER_KEY_FRONTLIGHT, APP_READER_KEY_TOUCH,
    APP_READER_KEY_HIGHLIGHT, APP_READER_KEY_SCREENSHOT,
#if MOGO_READER_NIGHT_27
    APP_READER_KEY_NIGHT, APP_READER_KEY_SHAKE,
#else
    APP_READER_KEY_SHAKE,
#endif
    APP_READER_KEY_NONE,
    APP_READER_KEY_LOCK,
};
#define KEY_ACTION_COUNT ((int)(sizeof(s_reader_key_order) / sizeof(s_reader_key_order[0])))

static int reader_key_action_count(unsigned tab) {
    return KEY_ACTION_COUNT - (s_reader_key_slots[tab] != APP_KEY_UP);
}
int reader_controls_key_picker_top(unsigned tab) {
    if (tab>=READER_KEY_TABS) return UI_LOCK_HEIGHT/2;
    return UI_LOCK_HEIGHT / 2 - (reader_key_action_count(tab) > 12 ? 56 : 0);
}
// 同一矩形用于绘制与点击；分组留白和列间距不接受点击。
// Share paint and hit bounds; gutters and group spacing are not tap targets.
// 最多九行两列的动作选择器：60px 卡高、62px 行距，末行底边停在底部提示上方。
// Action picker with two columns, up to nine rows: 60 px cards on a 62 px pitch keep the last row above the footer hint.
#define KEY_PICKER_CARD_HEIGHT 60
#define KEY_PICKER_ROW_STEP 62
static EpdRect reader_key_action_card(unsigned tab,int index) {
    const int row = index / 2;
    const int y = reader_controls_key_picker_top(tab) + 100 + row * KEY_PICKER_ROW_STEP + (row >= 2 ? 14 : 0);
    const int margin = 36, gap = 16, width = UI_LOCK_WIDTH - 2 * margin;
    const int column = (width - gap) / 2;
    const bool full_row = index % 2 == 0 && s_reader_key_order[index] == APP_READER_KEY_LOCK;
    return (EpdRect){margin + (index % 2) * (column + gap), y, full_row ? width : column, KEY_PICKER_CARD_HEIGHT};
}
unsigned reader_controls_key_slot(unsigned tab) {
    return tab<READER_KEY_TABS?s_reader_key_slots[tab]:APP_KEY_UP;
}
void reader_controls_key_title(char *out,size_t cap,unsigned tab,app_key_gesture_t gesture) {
    if (!out || !cap) return;
    if (tab>=READER_KEY_TABS || (unsigned)gesture>=APP_KEY_GESTURES) { *out=0; return; }
    snprintf(out,cap,"%s · %s",ui_tr(s_key_names[tab]),ui_tr(s_key_gestures[gesture]));
}
void reader_controls_key_picker_paint(uint8_t *fb,unsigned tab,app_reader_key_action_t current,const char *error) {
    if (tab>=READER_KEY_TABS) return;
    const ui_icon_t directions[] = {UI_ICON_CHEVRON_LEFT, UI_ICON_CHEVRON_RIGHT,
                                    UI_ICON_PAGER_CHEVRON_FIRST, UI_ICON_PAGER_CHEVRON_LAST};
    for (int i = 0; i < reader_key_action_count(tab); ++i) {
        const app_reader_key_action_t action = s_reader_key_order[i];
        const EpdRect r = reader_key_action_card(tab,i);
        const int cy = r.y + r.height / 2;
        const bool selected = current == action;
        if (selected) {
            ui_draw_control_frame(fb, r, 10, UI_GRAY_BLACK);
            epd_fill_circle(r.x + r.width - 24, cy, 13, UI_GRAY_BLACK, fb);
            ui_draw_icon(fb, r.x + r.width - 24, cy, 18, UI_ICON_CHECK, UI_GRAY_WHITE);
        } else if (i < 4 || action == APP_READER_KEY_NONE) {
            ui_draw_round_rect(fb, r, 10, UI_GRAY_LIGHT);
        } else {
            ui_hairline(fb, r.y + r.height - 1, r.x, r.width, UI_GRAY_LIGHT);
        }
        int inset = 16;
        if (i < 4) {
            ui_draw_icon(fb, r.x + 29, cy, 25, directions[i], UI_GRAY_BLACK);
            inset = 56;
        }
        ui_text_box(fb, (EpdRect){r.x + inset, r.y + 6, r.width - inset - 46, r.height - 12},
                    28, reader_controls_key_label(action), EPD_DRAW_ALIGN_LEFT, false);
    }
    ui_text_box(fb,(EpdRect){42,1164,600,44},20, error && *error ? error : "从底部上滑可随时打开阅读工具栏", EPD_DRAW_ALIGN_CENTER, false);
}

reader_controls_key_action_t reader_controls_key_hit(bool picker,unsigned tab,int x,int y) {
    reader_controls_key_action_t hit={0};
    if (tab>=READER_KEY_TABS) return hit;
    if (picker) {
        for (int i=0;i<reader_key_action_count(tab);++i) {
            if (ui_rect_hit(reader_key_action_card(tab,i),x,y))
                return (reader_controls_key_action_t){.kind=READER_KEY_SELECT,.value=s_reader_key_order[i]};
        }
        return hit;
    }
    for (unsigned i=0;i<READER_KEY_TABS;++i)
        if (ui_rect_hit(reader_key_card(i),x,y)) return (reader_controls_key_action_t){.kind=READER_KEY_TAB,.value=(int)i};
    for (int row=0;row<READER_KEY_ROW_COUNT;++row) {
        if (!ui_rect_hit(reader_key_row_rect(row),x,y)) continue;
        if (row<APP_KEY_GESTURES) return (reader_controls_key_action_t){.kind=READER_KEY_EDIT,.value=row};
        return (reader_controls_key_action_t){.kind=row==3?READER_KEY_VOLUME:READER_KEY_REVERSE};
    }
    return hit;
}
