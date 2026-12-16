/*
 * SPDX-FileCopyrightText: 2026 mogo
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * 中文：阅读排版样式（5 槽位预设）纯绘制界面与共用命中几何实现。
 * English: Pure-paint UI and shared hit-test implementation for 5 reader typography presets.
 */
#include "ui_reader_presets.h"
#include "ui_kit.h"
#include "ui_locale.h"
#include "ui_nav.h"
#include "ui_text_input.h"
#include "ui_keyboard.h"
#include "../settings/settings.h"

#include <stdio.h>
#include <string.h>

/* ---- 布局常量 / Layout metrics ---- */

#define PRESET_CARD_X 36
#define PRESET_CARD_W 612
#define PRESET_CARD_Y0 (UI_READER_PRESETS_SHEET_TOP + 106)
#define PRESET_CARD_H 122
#define PRESET_CARD_GAP 14
#define PRESET_CARD_PITCH (PRESET_CARD_H + PRESET_CARD_GAP)

_Static_assert(PRESET_CARD_Y0 + (READER_PRESET_SLOTS - 1) * PRESET_CARD_PITCH + PRESET_CARD_H <= 1156,
               "Five preset cards must fit above the sheet footer");

/* ---- 文案与摘要格式化 / Copy and summary formatting ---- */

static void copy_str(char *dst, size_t cap, const char *src) {
    if (!dst || !cap) return;
    if (!src) { dst[0] = 0; return; }
    snprintf(dst, cap, "%s", src);
}

static void append_part(char *buf, size_t cap, const char *part) {
    if (!buf || !cap || !part || !part[0]) return;
    size_t len = strlen(buf);
    if (len >= cap - 1) return;
    if (len > 0) {
        int added = snprintf(buf + len, cap - len, " · %s", part);
        (void)added;
    } else {
        snprintf(buf, cap, "%s", part);
    }
}

void ui_reader_presets_display_name(const reader_preset_t *preset, int slot, char *out, size_t cap) {
    if (!out || !cap) return;
    if (preset && preset->used && preset->name[0]) {
        copy_str(out, cap, preset->name);
    } else {
        snprintf(out, cap, ui_tr("预设 %u"), (unsigned)(slot + 1));
    }
}

static void format_font_short_name(const char *path, char *out, size_t cap) {
    if (!out || !cap) return;
    if (!path || !path[0]) {
        copy_str(out, cap, ui_tr("内置字体"));
        return;
    }
    const char *slash = strrchr(path, '/');
    const char *base = slash ? slash + 1 : path;
    const char *dot = strrchr(base, '.');
    size_t len = (dot && dot > base) ? (size_t)(dot - base) : strlen(base);
    if (!len) {
        copy_str(out, cap, ui_tr("内置字体"));
        return;
    }
    if (len >= cap) len = cap - 1;
    while (len > 0 && ((unsigned char)base[len] & 0xC0) == 0x80) --len;
    memcpy(out, base, len);
    out[len] = 0;
}

static void format_weight_short(int steps, char *out, size_t cap) {
    if (!out || !cap) return;
    if (!steps) { out[0] = 0; return; }
    unsigned amount = (unsigned)(steps < 0 ? -steps : steps);
    unsigned whole = amount / 16u;
    unsigned frac = (amount % 16u) * 625u;
    snprintf(out, cap, "%c%u.%04u", steps < 0 ? '-' : '+', whole, frac);
    size_t n = strlen(out);
    while (n > 0 && out[n - 1] == '0') out[--n] = 0;
    if (n > 0 && out[n - 1] == '.') out[--n] = 0;
}

static void format_line_primary(const reader_preset_t *p, char *out, size_t cap) {
    char font[48];
    char size_str[20];
    char weight_str[24];
    format_font_short_name(p->font_path, font, sizeof(font));
    snprintf(size_str, sizeof(size_str), "%u px", (unsigned)p->book_px);
    out[0] = 0;
    append_part(out, cap, font);
    append_part(out, cap, size_str);
    format_weight_short(p->weight_fine, weight_str, sizeof(weight_str));
    if (weight_str[0]) {
        char wlabel[36];
        snprintf(wlabel, sizeof(wlabel), "%s%s", ui_tr("字重"), weight_str);
        append_part(out, cap, wlabel);
    }
}

static void format_line_secondary(const reader_preset_t *p, char *out, size_t cap) {
    out[0] = 0;
    unsigned traits = 0;
    if (p->vertical_text) {
        append_part(out, cap, ui_tr("竖排"));
        ++traits;
    }
    char spacing[28];
    snprintf(spacing, sizeof(spacing), ui_tr("行距%u%%"), p->line_spacing > 100 ? p->line_spacing - 100u : 0u);
    append_part(out, cap, spacing);
    ++traits;

    if (p->background_path[0]) {
        if (strcmp(p->background_path, APP_BOOK_BACKGROUND_BUILTIN_GRID) == 0) {
            append_part(out, cap, ui_tr("方格背景"));
        } else if (strcmp(p->background_path, APP_BOOK_BACKGROUND_BUILTIN_DOTS) == 0) {
            append_part(out, cap, ui_tr("点阵背景"));
        } else {
            append_part(out, cap, ui_tr("图片背景"));
        }
        ++traits;
    }
    if (p->reading_line > 0 && traits < 4) {
        static const char *const rules[] = {"", "虚线阅读线", "点线阅读线", "实线阅读线"};
        append_part(out, cap, ui_tr(rules[p->reading_line < 4 ? p->reading_line : 0]));
        ++traits;
    }
    if (!p->chrome_visible[0] && !p->chrome_visible[1] && traits < 4) {
        append_part(out, cap, ui_tr("无页眉页脚"));
        ++traits;
    } else if (!p->chrome_visible[0] && traits < 4) {
        append_part(out, cap, ui_tr("无页眉"));
        ++traits;
    } else if (!p->chrome_visible[1] && traits < 4) {
        append_part(out, cap, ui_tr("无页脚"));
        ++traits;
    }
    if (p->hide_images && traits < 4) {
        append_part(out, cap, ui_tr("隐藏插图"));
        ++traits;
    }
    if (!p->book_styles && traits < 4) {
        append_part(out, cap, ui_tr("统一排版"));
        ++traits;
    }
    if (traits < 3) {
        char margin[28];
        snprintf(margin, sizeof(margin), ui_tr("边距%u"), (unsigned)p->margin_left);
        append_part(out, cap, margin);
    }
}

/* ---- 矢量辅助原语 / Vector drawing primitives ---- */

static void draw_dashed_hline(uint8_t *fb, int x, int y, int w, int dash, int gap, int thickness, uint8_t gray) {
    if (w <= 0) return;
    int step = dash + gap;
    if (step <= 0) step = 1;
    for (int dx = 0; dx < w; dx += step) {
        int seg = dx + dash <= w ? dash : w - dx;
        ui_fill_rect_fast((EpdRect){x + dx, y, seg, thickness}, gray, fb);
    }
}

static void draw_dashed_vline(uint8_t *fb, int x, int y, int h, int dash, int gap, int thickness, uint8_t gray) {
    if (h <= 0) return;
    int step = dash + gap;
    if (step <= 0) step = 1;
    for (int dy = 0; dy < h; dy += step) {
        int seg = dy + dash <= h ? dash : h - dy;
        ui_fill_rect_fast((EpdRect){x, y + dy, thickness, seg}, gray, fb);
    }
}

static void draw_dashed_card_frame(uint8_t *fb, EpdRect r, int inset, uint8_t gray) {
    draw_dashed_hline(fb, r.x + inset, r.y, r.width - inset * 2, 10, 7, 2, gray);
    draw_dashed_hline(fb, r.x + inset, r.y + r.height - 2, r.width - inset * 2, 10, 7, 2, gray);
    draw_dashed_vline(fb, r.x, r.y + inset, r.height - inset * 2, 10, 7, 2, gray);
    draw_dashed_vline(fb, r.x + r.width - 2, r.y + inset, r.height - inset * 2, 10, 7, 2, gray);
    // 四个圆润转角小短弧标。/ Subtle corner L-ticks for rounded dashed aesthetic.
    ui_fill_rect_fast((EpdRect){r.x + 4, r.y + 4, 6, 2}, gray, fb);
    ui_fill_rect_fast((EpdRect){r.x + 4, r.y + 4, 2, 6}, gray, fb);
    ui_fill_rect_fast((EpdRect){r.x + r.width - 10, r.y + 4, 6, 2}, gray, fb);
    ui_fill_rect_fast((EpdRect){r.x + r.width - 6, r.y + 4, 2, 6}, gray, fb);
    ui_fill_rect_fast((EpdRect){r.x + 4, r.y + r.height - 6, 6, 2}, gray, fb);
    ui_fill_rect_fast((EpdRect){r.x + 4, r.y + r.height - 10, 2, 6}, gray, fb);
    ui_fill_rect_fast((EpdRect){r.x + r.width - 10, r.y + r.height - 6, 6, 2}, gray, fb);
    ui_fill_rect_fast((EpdRect){r.x + r.width - 6, r.y + r.height - 10, 2, 6}, gray, fb);
}

/* ---- 矢量迷你书页微缩图 / Vector miniature page thumbnail ---- */

static void draw_mini_page(uint8_t *fb, EpdRect page, const reader_preset_t *p, bool active) {
    const bool is_grid = p->background_path[0] &&
                         strcmp(p->background_path, APP_BOOK_BACKGROUND_BUILTIN_GRID) == 0;
    const bool is_dots = p->background_path[0] &&
                         strcmp(p->background_path, APP_BOOK_BACKGROUND_BUILTIN_DOTS) == 0;
    const bool is_photo = p->background_path[0] && !is_grid && !is_dots;

    // 纸页底色与背景纹理。/ Paper base tone and background motif.
    ui_fill_round_rect_raw(fb, page, 8, is_photo ? 0xe8 : UI_GRAY_WHITE);
    if (is_grid) {
        for (int gx = page.x + 8; gx < page.x + page.width - 3; gx += 9) {
            ui_fill_rect_fast((EpdRect){gx, page.y + 4, 1, page.height - 8}, 0xd0, fb);
        }
        for (int gy = page.y + 8; gy < page.y + page.height - 3; gy += 9) {
            ui_fill_rect_fast((EpdRect){page.x + 4, gy, page.width - 8, 1}, 0xd0, fb);
        }
    } else if (is_dots) {
        for (int gy = page.y + 8; gy < page.y + page.height - 4; gy += 9) {
            for (int gx = page.x + 8; gx < page.x + page.width - 4; gx += 9) {
                ui_fill_rect_fast((EpdRect){gx, gy, 2, 2}, 0xb0, fb);
            }
        }
    } else if (is_photo) {
        // 底部轻盈山影轮廓，直观标识自定义图片背景。/ Subtle mountain silhouette indicating custom photo background.
        int by = page.y + page.height - 14;
        for (int s = 0; s < 10; ++s) {
            ui_fill_rect_fast((EpdRect){page.x + 12 + s, by - s / 2, 20 - s * 2, 1}, 0xc8, fb);
        }
        epd_fill_circle(page.x + page.width - 14, page.y + 18, 4, 0xc0, fb);
    }

    // 纸页外框（当前生效加粗深墨框）。/ Crisp page border, darker when active.
    ui_draw_round_rect_raw(fb, page, 8, active ? UI_GRAY_BLACK : 0x58);
    if (active) {
        ui_draw_round_rect_raw(fb, ui_inset_rect(page, 1), 7, UI_GRAY_BLACK);
    }

    int inner_top = page.y + 5;
    int inner_bot = page.y + page.height - 5;

    // 状态栏微标。/ Statusbar micro dots.
    if (p->statusbar) {
        ui_fill_rect_fast((EpdRect){page.x + 7, inner_top, 10, 2}, 0x80, fb);
        ui_fill_rect_fast((EpdRect){page.x + page.width - 14, inner_top, 7, 2}, 0x80, fb);
        inner_top += 4;
    }
    // 页眉细条。/ Header bar.
    if (p->chrome_visible[0]) {
        ui_fill_rect_fast((EpdRect){page.x + 7, inner_top + 1, 18, 2}, 0x60, fb);
        ui_hairline(fb, inner_top + 5, page.x + 5, page.width - 10, 0xb0);
        inner_top += 8;
    }
    // 页脚与进度条细线。/ Footer bar and optional progress hairline.
    if (p->chrome_visible[1]) {
        if (p->progress_bar) {
            ui_fill_rect_fast((EpdRect){page.x + 7, inner_bot - 2, page.width - 14, 1}, 0xb8, fb);
            ui_fill_rect_fast((EpdRect){page.x + 7, inner_bot - 2, (page.width - 14) / 2, 2}, 0x40, fb);
            inner_bot -= 4;
        }
        ui_fill_rect_fast((EpdRect){page.x + page.width - 20, inner_bot - 2, 13, 2}, 0x68, fb);
        inner_bot -= 5;
    }

    // 映射到迷你纸页的留白比例。/ Map real margins proportionally into the mini page.
    int ml = 5 + (int)p->margin_left * 7 / 96;
    int mr = 5 + (int)p->margin_right * 7 / 96;
    int mt = (int)p->margin_top * 5 / 138;
    int mb = (int)p->margin_bottom * 5 / 138;
    int bx = page.x + ml;
    int bw = page.width - ml - mr;
    int by = inner_top + 2 + mt;
    int bh = inner_bot - by - mb;
    if (bw < 14) { bx = page.x + 6; bw = page.width - 12; }
    if (bh < 16) { by = inner_top + 2; bh = inner_bot - by; }

    int stroke = p->weight_fine >= 8 ? 3 : p->weight_fine <= -8 ? 1 : 2;
    uint8_t ink = p->weight_fine >= 8 ? UI_GRAY_BLACK : 0x30;

    // 迷你书页按比例缩小线段和间隔，最少保留一像素。/ Scale marks and gaps to the miniature with a one-pixel minimum.
    const book_guide_t guide = book_guide_normalize(p->guide);
    const book_guide_field_t size = p->reading_line == 2 ? BOOK_GUIDE_DOT_SIZE : BOOK_GUIDE_DASH_LENGTH;
    const book_guide_field_t density = p->reading_line == 2 ? BOOK_GUIDE_DOT_DENSITY : BOOK_GUIDE_DASH_DENSITY;
    const int mark = (book_guide_value(size, guide.level[size]) + 2) / 3;
    const int gap = (book_guide_value(density, guide.level[density]) + 2) / 3;
    const uint8_t tone = book_guide_value(BOOK_GUIDE_INK, guide.level[BOOK_GUIDE_INK]);
    if (p->vertical_text) {
        // 竖排正文：从右向左排列纵列，列距随行距变化。/ Vertical body columns from right to left.
        int col_step = 5 + (int)(p->line_spacing > 100 ? p->line_spacing - 100 : 0) * 4 / 50;
        if (col_step < 5) col_step = 5;
        int col = 0;
        for (int cx = bx + bw - stroke; cx >= bx && col < 7; cx -= col_step, ++col) {
            int top_pad = (col == 0 && p->indent > 0) ? 5 : 0;
            int col_h = (col == 0) ? bh - 4 : (col % 3 == 2 ? bh - 9 : bh - top_pad);
            if (col_h > 6) {
                ui_fill_rect_fast((EpdRect){cx, by + top_pad, stroke, col_h},
                                  col == 0 ? UI_GRAY_BLACK : ink, fb);
            }
            if (p->reading_line > 0 && cx - 2 >= bx) {
                int gy = by + (p->reading_line_follow ? top_pad : 0);
                int gh = p->reading_line_follow ? col_h : bh;
                draw_dashed_vline(fb, cx - 2, gy, gh, p->reading_line == 3 ? gh : mark, gap, 1, tone);
            }
        }
        return;
    }

    // 横排题头微特征。/ Mini horizontal heading accents.
    int cur_y = by;
    if (bh >= 28) {
        if (p->title_style == APP_BOOK_TITLE_STYLE_DIAMOND) {
            const int mid = bx + bw / 2;
            ui_hairline(fb, cur_y + 2, mid - 9, 19, 0x70);
            for (int i = -2; i <= 2; ++i) {
                int half = 2 - (i < 0 ? -i : i);
                ui_fill_rect_fast((EpdRect){mid - half, cur_y + 2 + i, 2 * half + 1, 1}, UI_GRAY_BLACK, fb);
            }
            ui_fill_rect_fast((EpdRect){bx + bw / 4, cur_y + 7, bw / 2, 2}, UI_GRAY_BLACK, fb);
            cur_y += 12;
        } else if (p->title_style == APP_BOOK_TITLE_STYLE_EMBLEM) {
            ui_fill_round_rect_raw(fb, (EpdRect){bx + bw / 2 - 7, cur_y, 14, 4}, 2, 0x30);
            ui_fill_rect_fast((EpdRect){bx + bw / 4, cur_y + 6, bw / 2, 2}, UI_GRAY_BLACK, fb);
            cur_y += 12;
        } else if (p->title_style == APP_BOOK_TITLE_STYLE_FRAME) {
            ui_fill_rect_fast((EpdRect){bx, cur_y, 3, 9}, UI_GRAY_BLACK, fb);
            ui_draw_round_rect_raw(fb, (EpdRect){bx, cur_y, bw, 9}, 2, 0x70);
            ui_fill_rect_fast((EpdRect){bx + 6, cur_y + 4, bw / 2, 2}, 0x30, fb);
            cur_y += 13;
        } else if (p->title_style == APP_BOOK_TITLE_STYLE_MARK) {
            ui_fill_rect_fast((EpdRect){bx, cur_y, 3, 9}, UI_GRAY_BLACK, fb);
            ui_fill_rect_fast((EpdRect){bx + 6, cur_y + 3, bw * 2 / 3, 2}, UI_GRAY_BLACK, fb);
            cur_y += 12;
        } else {
            ui_fill_rect_fast((EpdRect){bx + bw / 5, cur_y + 2, bw * 3 / 5, 2}, UI_GRAY_BLACK, fb);
            ui_hairline(fb, cur_y + 6, bx + bw / 4, bw / 2, 0x80);
            cur_y += 10;
        }
    }

    // 横排正文行：行距与首行缩进、阅读线直观可见。/ Horizontal body lines showing leading, indent and guide lines.
    int line_step = 6 + (int)(p->line_spacing > 100 ? p->line_spacing - 100 : 0) * 5 / 50;
    if (line_step < 6) line_step = 6;
    int row = 0;
    for (int ly = cur_y; ly + stroke <= by + bh && row < 6; ly += line_step, ++row) {
        int indent_px = (row == 0 && p->indent > 0) ? (2 + (int)p->indent * 2) : 0;
        if (indent_px > bw / 3) indent_px = bw / 3;
        int lw = bw - indent_px;
        if (row == 3 || row == 5) lw = lw * 2 / 3;
        if (lw > 4) {
            ui_fill_rect_fast((EpdRect){bx + indent_px, ly, lw, stroke}, ink, fb);
        }
        if (p->reading_line > 0 && ly + stroke + 1 < by + bh) {
            int gy = ly + stroke + 1;
            int gx = p->reading_line_follow ? (bx + indent_px) : bx;
            int gw = p->reading_line_follow ? lw : bw;
            draw_dashed_hline(fb, gx, gy, gw, p->reading_line == 3 ? gw : mark, gap, 1, tone);
        }
    }
}

/* ---- 几何辅助 / Shared geometry ---- */

EpdRect ui_reader_presets_entry_rect(int font_sheet_top) {
    return (EpdRect){516, font_sheet_top + 31, 134, 52};
}

void ui_reader_presets_draw_entry(uint8_t *fb, int font_sheet_top, bool has_saved_presets) {
    EpdRect pill = ui_reader_presets_entry_rect(font_sheet_top);
    ui_fill_round_rect_raw(fb, pill, 26, has_saved_presets ? 0xe8 : 0xf2);
    ui_draw_control_frame(fb, pill, 26, has_saved_presets ? 0x38 : 0x70);
    ui_draw_icon(fb, pill.x + 26, pill.y + pill.height / 2, 22, UI_ICON_COPY, 0x20);
    ui_text_box(fb, (EpdRect){pill.x + 42, pill.y + 6, pill.width - 52, pill.height - 12},
                22, ui_tr("预设"), EPD_DRAW_ALIGN_CENTER, false);
}

EpdRect ui_reader_presets_card_rect(int slot) {
    if (slot < 0 || slot >= READER_PRESET_SLOTS) return (EpdRect){0, 0, 0, 0};
    return (EpdRect){PRESET_CARD_X, PRESET_CARD_Y0 + slot * PRESET_CARD_PITCH, PRESET_CARD_W, PRESET_CARD_H};
}

EpdRect ui_reader_presets_more_rect(int slot) {
    EpdRect card = ui_reader_presets_card_rect(slot);
    if (!card.width) return (EpdRect){0, 0, 0, 0};
    return (EpdRect){card.x + card.width - 74, card.y + 24, 58, 74};
}

void ui_reader_presets_draw_more_button(uint8_t *fb, int slot, bool active, bool pressed) {
    if (!fb) return;
    EpdRect more = ui_reader_presets_more_rect(slot);
    if (!more.width) return;
    if (pressed) {
        ui_fill_round_rect_raw(fb, more, 16, UI_GRAY_BLACK);
        ui_draw_round_rect_raw(fb, more, 16, UI_GRAY_BLACK);
        ui_draw_icon(fb, more.x + more.width / 2, more.y + more.height / 2, 26, UI_ICON_ELLIPSIS, UI_GRAY_WHITE);
    } else {
        ui_fill_round_rect_raw(fb, more, 16, active ? 0xe4 : 0xee);
        ui_draw_round_rect_raw(fb, more, 16, active ? 0x40 : 0x80);
        ui_draw_icon(fb, more.x + more.width / 2, more.y + more.height / 2, 26, UI_ICON_ELLIPSIS, UI_GRAY_BLACK);
    }
}

/* ---- 弹层几何 / Modal geometry ---- */

static EpdRect action_modal_box(void) {
    return (EpdRect){76, 512, 532, 466};
}

static EpdRect action_modal_row(int index) {
    EpdRect box = action_modal_box();
    if (index < 0 || index >= 3) return (EpdRect){0, 0, 0, 0};
    return (EpdRect){box.x + 28, box.y + 114 + index * 86, box.width - 56, 74};
}

static EpdRect action_modal_cancel_rect(void) {
    EpdRect box = action_modal_box();
    return (EpdRect){box.x + 28, box.y + box.height - 86, box.width - 56, 62};
}

static EpdRect confirm_modal_box(void) {
    return (EpdRect){64, 580, 556, 326};
}

static EpdRect confirm_modal_button(bool right) {
    EpdRect box = confirm_modal_box();
    int bw = 236;
    return (EpdRect){right ? box.x + box.width - 28 - bw : box.x + 28, box.y + box.height - 92, bw, 66};
}

/* ---- 卡片与抽屉绘制 / Card and drawer painting ---- */

static void draw_empty_card(uint8_t *fb, int slot) {
    EpdRect card = ui_reader_presets_card_rect(slot);
    ui_fill_round_rect_raw(fb, card, 20, 0xf8);
    draw_dashed_card_frame(fb, card, 14, 0x88);

    // 左侧虚线迷你书页轮廓 + 加号图标。/ Left dashed mini-page outline with plus icon.
    EpdRect mini = {card.x + 20, card.y + 18, 62, 86};
    ui_fill_round_rect_raw(fb, mini, 8, UI_GRAY_WHITE);
    draw_dashed_card_frame(fb, mini, 8, 0x98);
    ui_draw_icon(fb, mini.x + mini.width / 2, mini.y + mini.height / 2, 24, UI_ICON_PLUS, 0x50);

    char slot_name[32];
    snprintf(slot_name, sizeof(slot_name), ui_tr("预设 %u"), (unsigned)(slot + 1));
    ui_text_box(fb, (EpdRect){card.x + 102, card.y + 24, 340, 38}, 25, slot_name, EPD_DRAW_ALIGN_LEFT, false);

    // 右上角轻柔「空槽位」标签。/ Subtle "Empty" pill on the right.
    EpdRect tag = {card.x + card.width - 122, card.y + 24, 98, 34};
    ui_fill_round_rect_raw(fb, tag, 17, 0xec);
    ui_text_fixed_ink_vc(fb, tag.x + tag.width / 2, tag.y + tag.height / 2, 18,
                         ui_tr("空槽位"), EPD_DRAW_ALIGN_CENTER, 0x58);

    ui_text_fixed_ink_vc(fb, card.x + 102, card.y + 84, 21,
                         ui_tr("点击保存当前排版"), EPD_DRAW_ALIGN_LEFT, 0x58);
}

static void draw_saved_card(uint8_t *fb, int slot, const reader_preset_t *p, bool active, bool more_pressed) {
    EpdRect card = ui_reader_presets_card_rect(slot);
    ui_fill_round_rect_raw(fb, card, 20, UI_GRAY_WHITE);
    if (active) {
        ui_draw_control_frame(fb, card, 20, UI_GRAY_BLACK);
        ui_draw_control_frame(fb, ui_inset_rect(card, 2), 18, UI_GRAY_BLACK);
    } else {
        ui_draw_control_frame(fb, card, 20, 0x80);
    }

    // 左侧矢量迷你书页微缩图。/ Left vector miniature page thumbnail.
    EpdRect mini = {card.x + 20, card.y + 18, 62, 86};
    draw_mini_page(fb, mini, p, active);

    // 预设名称 + 当前匹配胶囊标。/ Preset name + active pill badge.
    char name[READER_PRESET_NAME_MAX];
    ui_reader_presets_display_name(p, slot, name, sizeof(name));
    int name_w = active ? 344 : 426;
    ui_text_value_box(fb, (EpdRect){card.x + 100, card.y + 14, name_w, 36},
                      26, name, EPD_DRAW_ALIGN_LEFT, false);

    if (active) {
        EpdRect badge = {card.x + 452, card.y + 17, 72, 30};
        ui_fill_round_rect_raw(fb, badge, 15, UI_GRAY_BLACK);
        ui_text_fixed_vc(fb, badge.x + badge.width / 2, badge.y + badge.height / 2,
                         18, ui_tr("当前"), EPD_DRAW_ALIGN_CENTER, true);
    }

    // 中间两行参数摘要。/ Two crisp metadata lines.
    char line1[96];
    char line2[96];
    format_line_primary(p, line1, sizeof(line1));
    format_line_secondary(p, line2, sizeof(line2));
    ui_text_value_box(fb, (EpdRect){card.x + 100, card.y + 52, 426, 30},
                      20, line1, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_value_box(fb, (EpdRect){card.x + 100, card.y + 84, 426, 26},
                      18, line2, EPD_DRAW_ALIGN_LEFT, false);

    // 右侧「···」操作胶囊。/ Right-side more button with press highlight support.
    ui_reader_presets_draw_more_button(fb, slot, active, more_pressed);
}

static EpdRect read_retry_rect(void) { return (EpdRect){218, 825, 248, 70}; }

static void draw_unavailable_state(uint8_t *fb, bool card_mounted) {
    EpdRect box = {52, 556, 580, 380};
    ui_fill_round_rect_raw(fb, box, 24, 0xf6);
    draw_dashed_card_frame(fb, box, 16, 0x90);
    epd_fill_circle(342, 668, 42, 0xe8, fb);
    ui_draw_icon(fb, 342, 668, 42, UI_ICON_FOLDER, 0x38);
    if (card_mounted) {
        ui_text_box(fb, (EpdRect){84, 738, 516, 46}, 28, "无法读取排版预设", EPD_DRAW_ALIGN_CENTER, false);
        ui_draw_button(fb, read_retry_rect(), "重试读取", false);
        return;
    }
    ui_text_box(fb, (EpdRect){84, 738, 516, 46}, 28, "请先插入 TF 卡", EPD_DRAW_ALIGN_CENTER, false);
    ui_text_box(fb, (EpdRect){84, 796, 516, 40}, 21, "排版预设保存在 TF 卡中", EPD_DRAW_ALIGN_CENTER, false);
    ui_text_box(fb, (EpdRect){84, 838, 516, 40}, 21, "插卡后即可一键保存与切换", EPD_DRAW_ALIGN_CENTER, false);
}

// 零黑闪半透明微点磨砂遮罩：避免 15->灰阶(1..14) 触发 E0470 GL16 的 13 拍黑饱和段；
// 白底仅 12.5% 菱形微点直接落黑（15->0），底层卡片隔行透白（0->15），开/关均零黑闪且耗时 < 5ms。
// Zero-flash translucent scrim: avoids white->midgray (15->1..14) GL16 black-saturation flash;
// 12.5% diamond micro-dots darken directly (15->0) while alternating rows veil underlying ink (0->15).
static void draw_fast_acrylic_backdrop(uint8_t *fb, EpdRect rect, EpdRect modal_box) {
    if (!fb || rect.width <= 0 || rect.height <= 0) return;
    const EpdRect hole = ui_inset_rect(modal_box, 18);
    const int x_end = rect.x + rect.width;
    const int y_end = rect.y + rect.height;

    for (int y = rect.y; y < y_end; y += 2) {
        const bool in_hole_y = hole.width > 0 && hole.height > 0 &&
                               y >= hole.y && y < hole.y + hole.height;
        const int phase = (y & 2) ? 2 : 0;
        if (in_hole_y) {
            if (hole.x > rect.x) {
                ui_fill_rect_fast((EpdRect){rect.x, y, hole.x - rect.x, 1}, UI_GRAY_WHITE, fb);
                for (int x = rect.x + phase; x < hole.x; x += 4) {
                    epd_draw_pixel(x, y, UI_GRAY_BLACK, fb);
                }
            }
            const int rx = hole.x + hole.width;
            if (rx < x_end) {
                ui_fill_rect_fast((EpdRect){rx, y, x_end - rx, 1}, UI_GRAY_WHITE, fb);
                int x = rx;
                int rem = (x - rect.x - phase) & 3;
                if (rem) x += 4 - rem;
                for (; x < x_end; x += 4) {
                    epd_draw_pixel(x, y, UI_GRAY_BLACK, fb);
                }
            }
        } else {
            ui_fill_rect_fast((EpdRect){rect.x, y, rect.width, 1}, UI_GRAY_WHITE, fb);
            for (int x = rect.x + phase; x < x_end; x += 4) {
                epd_draw_pixel(x, y, UI_GRAY_BLACK, fb);
            }
        }
    }
    ui_fill_rect_fast((EpdRect){rect.x + 8, rect.y + 1, rect.width - 16, 1}, UI_GRAY_BLACK, fb);
}

static void draw_modal_overlay(uint8_t *fb, const ui_reader_presets_view_t *view) {
    if (!view || view->modal == UI_PRESET_MODAL_NONE) return;
    if (view->modal_slot < 0 || view->modal_slot >= READER_PRESET_SLOTS) return;
    const reader_preset_t *p = view->store ? &view->store->slots[view->modal_slot] : NULL;
    char name[READER_PRESET_NAME_MAX];
    ui_reader_presets_display_name(p, view->modal_slot, name, sizeof(name));

    const EpdRect modal_rect = view->modal == UI_PRESET_MODAL_ACTIONS ? action_modal_box() : confirm_modal_box();
    // 抽屉区域覆以高速磨砂亚克力遮罩，保持柔和质感同时大幅提速。
    // Fast frosted backdrop over the sheet area, preserving the soft look at a fraction of the cost.
    draw_fast_acrylic_backdrop(fb, (EpdRect){0, UI_READER_PRESETS_SHEET_TOP, UI_LOCK_WIDTH,
                                             UI_LOCK_HEIGHT - UI_READER_PRESETS_SHEET_TOP}, modal_rect);

    if (view->modal == UI_PRESET_MODAL_ACTIONS) {
        EpdRect box = action_modal_box();
        ui_fill_round_rect_raw(fb, box, 24, UI_GRAY_WHITE);
        ui_draw_control_frame(fb, box, 24, UI_GRAY_BLACK);
        ui_text_value_box(fb, (EpdRect){box.x + 28, box.y + 24, box.width - 56, 42},
                          28, name, EPD_DRAW_ALIGN_CENTER, false);
        ui_text_box(fb, (EpdRect){box.x + 28, box.y + 68, box.width - 56, 30},
                    20, "选择要执行的操作", EPD_DRAW_ALIGN_CENTER, false);
        ui_hairline(fb, box.y + 104, box.x + 28, box.width - 56, 0xc0);

        static const char *const labels[3] = {"用当前配置替换", "重命名预设", "删除此预设"};
        static const ui_icon_t icons[3] = {UI_ICON_REFRESH_CW, UI_ICON_TYPE, UI_ICON_UNDO_2};
        for (int i = 0; i < 3; ++i) {
            EpdRect row = action_modal_row(i);
            ui_fill_round_rect_raw(fb, row, 16, i == 2 ? 0xf4 : 0xf8);
            ui_draw_control_frame(fb, row, 16, i == 2 ? 0x38 : 0x70);
            ui_draw_icon(fb, row.x + 34, row.y + row.height / 2, 26, icons[i], 0x20);
            ui_text_box(fb, (EpdRect){row.x + 68, row.y + 10, row.width - 110, row.height - 20},
                        25, labels[i], EPD_DRAW_ALIGN_LEFT, false);
            ui_draw_icon(fb, row.x + row.width - 26, row.y + row.height / 2, 22, UI_ICON_CHEVRON_RIGHT, 0x58);
        }

        EpdRect cancel = action_modal_cancel_rect();
        ui_draw_button(fb, cancel, "取消", false);
        return;
    }

    const bool is_replace = view->modal == UI_PRESET_MODAL_CONFIRM_REPLACE;
    EpdRect box = confirm_modal_box();
    ui_fill_round_rect_raw(fb, box, 24, UI_GRAY_WHITE);
    ui_draw_control_frame(fb, box, 24, UI_GRAY_BLACK);
    ui_text_box(fb, (EpdRect){box.x + 28, box.y + 28, box.width - 56, 44},
                29, is_replace ? "替换此预设？" : "删除此预设？", EPD_DRAW_ALIGN_CENTER, false);

    char msg1[128];
    snprintf(msg1, sizeof(msg1),
             is_replace ? ui_tr("将用当前排版覆盖「%s」") : ui_tr("将清空预设「%s」"), name);
    ui_text_value_box(fb, (EpdRect){box.x + 28, box.y + 94, box.width - 56, 40},
                      23, msg1, EPD_DRAW_ALIGN_CENTER, false);
    ui_text_box(fb, (EpdRect){box.x + 28, box.y + 144, box.width - 56, 38},
                20, is_replace ? "原有预设名称会保留" : "不影响当前正在使用的阅读排版",
                EPD_DRAW_ALIGN_CENTER, false);

    ui_draw_button(fb, confirm_modal_button(false), "取消", false);
    ui_draw_button(fb, confirm_modal_button(true), is_replace ? "确认替换" : "确认删除", true);
}

void ui_reader_presets_draw(uint8_t *fb, const ui_reader_presets_view_t *view) {
    if (!fb || !view) return;
    unsigned used = (view->card_mounted && view->store) ? reader_preset_used_count(view->store) : 0;

    // 抽屉右上角计数胶囊。/ Compact count pill on the top-right of the sheet header.
    EpdRect counter = {566, UI_READER_PRESETS_SHEET_TOP + 38, 84, 38};
    ui_fill_round_rect_raw(fb, counter, 19, 0xec);
    char count_text[16];
    snprintf(count_text, sizeof(count_text), "%u / %u", used, (unsigned)READER_PRESET_SLOTS);
    ui_text_fixed_ink_vc(fb, counter.x + counter.width / 2, counter.y + counter.height / 2,
                         20, count_text, EPD_DRAW_ALIGN_CENTER, 0x30);

    if (!view->card_mounted || !view->store) {
        draw_unavailable_state(fb, view->card_mounted);
    } else {
        for (int i = 0; i < READER_PRESET_SLOTS; ++i) {
            const reader_preset_t *p = &view->store->slots[i];
            if (p->used) draw_saved_card(fb, i, p, i == view->active_slot, i == view->pressed_more_slot);
            else draw_empty_card(fb, i);
        }
    }

    // 底部轻提示栏。/ Footer hint / feedback line.
    const char *hint = !view->store ? "" : (view->notice && view->notice[0])
        ? view->notice
        : ui_tr("点按切换 · 点「···」或长按可替换、改名与删除");
    ui_text_value_box(fb, (EpdRect){36, 1164, 612, 38}, 19, hint, EPD_DRAW_ALIGN_CENTER, false);

    draw_modal_overlay(fb, view);
}

/* ---- 命中测试 / Hit testing ---- */

ui_preset_hit_t ui_reader_presets_hit_test(const ui_reader_presets_view_t *view, uint16_t x, uint16_t y) {
    ui_preset_hit_t res = {UI_PRESET_HIT_NONE, -1};
    if (!view) return res;

    if (view->modal != UI_PRESET_MODAL_NONE) {
        res.slot = view->modal_slot;
        if (view->modal == UI_PRESET_MODAL_ACTIONS) {
            if (ui_rect_hit(action_modal_row(0), x, y)) { res.kind = UI_PRESET_HIT_MODAL_REPLACE; return res; }
            if (ui_rect_hit(action_modal_row(1), x, y)) { res.kind = UI_PRESET_HIT_MODAL_RENAME; return res; }
            if (ui_rect_hit(action_modal_row(2), x, y)) { res.kind = UI_PRESET_HIT_MODAL_DELETE; return res; }
            if (ui_rect_hit(action_modal_cancel_rect(), x, y) || !ui_rect_hit(action_modal_box(), x, y)) {
                res.kind = UI_PRESET_HIT_MODAL_CANCEL;
                return res;
            }
            return (ui_preset_hit_t){UI_PRESET_HIT_NONE, -1};
        }
        if (ui_rect_hit(confirm_modal_button(true), x, y)) { res.kind = UI_PRESET_HIT_MODAL_CONFIRM; return res; }
        if (ui_rect_hit(confirm_modal_button(false), x, y) || !ui_rect_hit(confirm_modal_box(), x, y)) {
            res.kind = UI_PRESET_HIT_MODAL_CANCEL;
            return res;
        }
        return (ui_preset_hit_t){UI_PRESET_HIT_NONE, -1};
    }

    if (y < UI_READER_PRESETS_SHEET_TOP) {
        res.kind = UI_PRESET_HIT_OUTSIDE;
        return res;
    }
    EpdRect back = {32, UI_READER_PRESETS_SHEET_TOP + 25, 64, 64};
    if (ui_rect_hit(back, x, y)) {
        res.kind = UI_PRESET_HIT_BACK;
        return res;
    }
    if (!view->card_mounted) return res;
    if (!view->store) {
        if (ui_rect_hit(read_retry_rect(), x, y)) res.kind = UI_PRESET_HIT_RETRY;
        return res;
    }

    for (int i = 0; i < READER_PRESET_SLOTS; ++i) {
        EpdRect card = ui_reader_presets_card_rect(i);
        if (!ui_rect_hit(card, x, y)) continue;
        if (view->store->slots[i].used) {
            // 扩大右侧「···」点按热区，避免在边缘误触切换。/ Generous hit padding around the more button.
            EpdRect more = ui_reader_presets_more_rect(i);
            EpdRect more_hit = {more.x - 10, card.y, card.x + card.width - (more.x - 10), card.height};
            if (ui_rect_hit(more_hit, x, y)) {
                res.kind = UI_PRESET_HIT_CARD_MORE;
                res.slot = i;
                return res;
            }
        }
        res.kind = UI_PRESET_HIT_CARD;
        res.slot = i;
        return res;
    }
    return res;
}

int ui_reader_presets_long_press_slot(const ui_reader_presets_view_t *view, uint16_t x, uint16_t y) {
    if (!view || !view->card_mounted || !view->store || view->modal != UI_PRESET_MODAL_NONE) return -1;
    for (int i = 0; i < READER_PRESET_SLOTS; ++i) {
        if (!view->store->slots[i].used) continue;
        if (ui_rect_hit(ui_reader_presets_card_rect(i), x, y)) return i;
    }
    return -1;
}

/* ---- 重命名编辑页 / Preset rename screen ---- */

EpdRect ui_reader_presets_rename_back_rect(void) {
    return (EpdRect){36, 79, 58, 58};
}

EpdRect ui_reader_presets_rename_save_rect(void) {
    return (EpdRect){544, 72, 112, 70};
}

EpdRect ui_reader_presets_rename_clear_rect(void) {
    return (EpdRect){536, 336, 112, 46};
}

EpdRect ui_reader_presets_rename_field_rect(void) {
    return (EpdRect){36, 394, 612, 86};
}

void ui_reader_presets_rename_draw(uint8_t *fb, const reader_preset_t *preset, int slot,
                                   const ui_text_edit_t *edit, const char *notice) {
    if (!fb || !edit) return;
    ui_clear_page(fb);
    ui_nav_status(fb);
    ui_nav_back(fb, 36, 79);
    ui_text_vc(fb, 342, 107, 34, "重命名预设", EPD_DRAW_ALIGN_CENTER, false);
    ui_text_vc(fb, 646, 107, 26, "保存", EPD_DRAW_ALIGN_RIGHT, false);

    // 顶部展示被重命名样式的迷你书页预览卡。/ Preview card of the preset being renamed.
    EpdRect card = {36, 174, 612, 128};
    ui_fill_round_rect_raw(fb, card, 20, 0xf8);
    ui_draw_control_frame(fb, card, 20, 0x90);
    if (preset && preset->used) {
        draw_mini_page(fb, (EpdRect){card.x + 20, card.y + 21, 62, 86}, preset, true);
        char cur_name[READER_PRESET_NAME_MAX];
        char line1[96];
        char line2[96];
        ui_reader_presets_display_name(preset, slot, cur_name, sizeof(cur_name));
        format_line_primary(preset, line1, sizeof(line1));
        format_line_secondary(preset, line2, sizeof(line2));
        ui_text_value_box(fb, (EpdRect){card.x + 102, card.y + 18, 488, 36},
                          26, cur_name, EPD_DRAW_ALIGN_LEFT, false);
        ui_text_value_box(fb, (EpdRect){card.x + 102, card.y + 56, 488, 30},
                          20, line1, EPD_DRAW_ALIGN_LEFT, false);
        ui_text_value_box(fb, (EpdRect){card.x + 102, card.y + 88, 488, 26},
                          18, line2, EPD_DRAW_ALIGN_LEFT, false);
    }

    ui_text(fb, 36, 344, 24, "预设名称", EPD_DRAW_ALIGN_LEFT, false);
    EpdRect clear = ui_reader_presets_rename_clear_rect();
    ui_fill_round_rect_raw(fb, clear, 16, 0xf0);
    ui_draw_round_rect_raw(fb, clear, 16, 0x80);
    ui_text_box(fb, (EpdRect){clear.x + 8, clear.y + 4, clear.width - 16, clear.height - 8},
                20, "清空", EPD_DRAW_ALIGN_CENTER, false);

    ui_text_input_draw(fb, edit, ui_reader_presets_rename_field_rect(), 31, false, NULL);

    const char *tip = (notice && notice[0]) ? notice : ui_tr("留空并保存将恢复默认名称");
    ui_text_fixed_ink_vc(fb, 36, 512, 21, tip, EPD_DRAW_ALIGN_LEFT,
                         (notice && notice[0]) ? UI_GRAY_BLACK : 0x58);
    ui_keyboard_draw(fb, UI_READER_PRESETS_RENAME_KB_TOP);
}
