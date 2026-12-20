/*
 * SPDX-FileCopyrightText: 2026 mogo
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * 中文：阅读页划线展示、悬浮操作框与竖屏多行注释编辑视图实现。
 * English: Reader highlight underlines, floating popup and portrait multi-line note editor implementation.
 */
#include "ui_reader_highlight.h"
#include "ui_locale.h"
#include "ui_kit.h"
#include "ui_nav.h"
#include "ui_keyboard.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    int x0, y0, x1, y1;
} hl_span_t;

static int hl_abs(int v) { return v < 0 ? -v : v; }

static size_t utf8_char_bytes(const char *s, size_t max_len) {
    if (!s || !max_len || !s[0]) return 0;
    unsigned char c = (unsigned char)s[0];
    size_t n = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 1;
    return n <= max_len ? n : max_len;
}

/* ---- 已保存划线绘制 / Saved highlight underline drawing ---- */

static void draw_clamped_rect(uint8_t *fb, int x0, int y0, int x1, int y1, int w, int h, uint8_t gray) {
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    if (x1 > x0 && y1 > y0) ui_fill_rect_fast((EpdRect){x0, y0, x1 - x0, y1 - y0}, gray, fb);
}

#define HL_BAND_GRAY 0xC0

// 浅灰高亮底色：只把比底色更亮的纸面像素压到浅灰，保留更深的墨迹与抗锯齿字边。
// Light-gray band: darken only pixels lighter than the band so ink and antialiased glyph edges stay intact.
static void blend_clamped_band(uint8_t *fb, int x0, int y0, int x1, int y1, int w, int h) {
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    if (x1 <= x0 || y1 <= y0) return;
    const uint8_t nib = HL_BAND_GRAY >> 4;
    const EpdRect physical = ui_rotate_rect_to_fb((EpdRect){x0, y0, x1 - x0, y1 - y0});
    const size_t stride = (size_t)epd_width() / 2;
    const int start = physical.x, end = physical.x + physical.width;
    if (physical.width <= 0 || physical.height <= 0) return;
    for (int y = physical.y; y < physical.y + physical.height; ++y) {
        uint8_t *row = fb + (size_t)y * stride;
        int x = start;
        if (x & 1) {
            if ((row[x / 2] >> 4) > nib) row[x / 2] = (uint8_t)((row[x / 2] & 0x0F) | (nib << 4));
            ++x;
        }
        while (x + 1 < end) {
            uint8_t b = row[x / 2], hi = b >> 4, lo = b & 0x0F;
            if (hi > nib) hi = nib;
            if (lo > nib) lo = nib;
            row[x / 2] = (uint8_t)((hi << 4) | lo);
            x += 2;
        }
        if (x < end && (row[x / 2] & 0x0F) > nib)
            row[x / 2] = (uint8_t)((row[x / 2] & 0xF0) | nib);
    }
}

void ui_reader_highlight_draw_projected(uint8_t *fb, const book_highlights_t *highlights, uint16_t chapter,
                                    uint32_t skip_id, const book_layout_glyph_t *glyphs, size_t glyph_count,
                                    bool vertical, bool reading_line_active, ui_highlight_range_fn project,
                                    bool fill_band) {
    if (!fb || !highlights || !highlights->count || !glyphs || !glyph_count) return;
    const int width = epd_rotated_display_width();
    const int height = epd_rotated_display_height();
    // 若开启阅读线，横排略贴近字底避开阅读线重叠。/ Nudge closer to glyph bottom when reading guides are on.
    const int h_off = reading_line_active ? 1 : 2;

    for (size_t h = 0; h < highlights->count; ++h) {
        const book_highlight_entry_t *e = &highlights->entries[h];
        if (e->chapter != chapter) continue;
        if (skip_id && e->id == skip_id) continue;

        uint32_t start=e->start_byte,end=e->end_byte;
        if (project) project(e,&start,&end);
        if (start>=end) continue;
        hl_span_t spans[64], bands[64];
        size_t span_count = 0, band_count = 0;
        for (size_t i = 0; i < glyph_count; ++i) {
            uint32_t gs = glyphs[i].start, ge = gs + glyphs[i].length;
            if (ge<=start || gs>=end) continue;
            if (!vertical) {
                int gx0 = glyphs[i].x, gx1 = glyphs[i].x + glyphs[i].width;
                int gy0 = glyphs[i].y, gy1 = glyphs[i].y + glyphs[i].height;
                int base = gy1;
                int tol = glyphs[i].height / 2 + 8;
                if (span_count > 0 && hl_abs((spans[span_count - 1].y0 - h_off) - base) <= tol &&
                    gx0 >= spans[span_count - 1].x0 - 8) {
                    if (gx0 < spans[span_count - 1].x0) spans[span_count - 1].x0 = gx0;
                    if (gx1 > spans[span_count - 1].x1) spans[span_count - 1].x1 = gx1;
                    if (base + h_off > spans[span_count - 1].y0) {
                        spans[span_count - 1].y0 = base + h_off;
                        spans[span_count - 1].y1 = base + h_off + 2;
                    }
                } else if (span_count < 64) {
                    spans[span_count++] = (hl_span_t){gx0, base + h_off, gx1, base + h_off + 2};
                }
                if (band_count > 0 && hl_abs(bands[band_count - 1].y0 - gy0) <= 4 &&
                    gx0 >= bands[band_count - 1].x0 - 8) {
                    if (gx0 < bands[band_count - 1].x0) bands[band_count - 1].x0 = gx0;
                    if (gx1 > bands[band_count - 1].x1) bands[band_count - 1].x1 = gx1;
                    if (gy0 < bands[band_count - 1].y0) bands[band_count - 1].y0 = gy0;
                    if (gy1 > bands[band_count - 1].y1) bands[band_count - 1].y1 = gy1;
                } else if (band_count < 64) {
                    bands[band_count++] = (hl_span_t){gx0, gy0, gx1, gy1};
                }
            } else {
                int gy0 = glyphs[i].y, gy1 = glyphs[i].y + glyphs[i].height;
                int col_x = glyphs[i].x >= 6 ? glyphs[i].x - 4 : glyphs[i].x + glyphs[i].width + 2;
                int tol = glyphs[i].width / 2 + 8;
                if (span_count > 0 && hl_abs(spans[span_count - 1].x0 - col_x) <= tol &&
                    gy0 >= spans[span_count - 1].y0 - 8) {
                    if (gy0 < spans[span_count - 1].y0) spans[span_count - 1].y0 = gy0;
                    if (gy1 > spans[span_count - 1].y1) spans[span_count - 1].y1 = gy1;
                } else if (span_count < 64) {
                    spans[span_count++] = (hl_span_t){col_x, gy0, col_x + 2, gy1};
                }
                int bx0 = glyphs[i].x, bx1 = glyphs[i].x + glyphs[i].width;
                if (band_count > 0 && hl_abs(bands[band_count - 1].x0 - bx0) <= 4 &&
                    gy0 >= bands[band_count - 1].y0 - 8) {
                    if (bx0 < bands[band_count - 1].x0) bands[band_count - 1].x0 = bx0;
                    if (bx1 > bands[band_count - 1].x1) bands[band_count - 1].x1 = bx1;
                    if (gy0 < bands[band_count - 1].y0) bands[band_count - 1].y0 = gy0;
                    if (gy1 > bands[band_count - 1].y1) bands[band_count - 1].y1 = gy1;
                } else if (band_count < 64) {
                    bands[band_count++] = (hl_span_t){bx0, gy0, bx1, gy1};
                }
            }
        }
        if (!span_count) continue;

        if (fill_band) {
            // 高亮模式：在字形行段铺浅灰底色，不覆盖已有墨迹。
            // Highlight style: wash light gray behind glyph runs without covering existing ink.
            for (size_t s = 0; s < band_count; ++s)
                blend_clamped_band(fb, bands[s].x0, bands[s].y0, bands[s].x1, bands[s].y1, width, height);
            continue;
        }

        // 划线模式：双实线加尾部小圆/方点样式。
        // Underline style: double solid line with a trailing dot.
        for (size_t s = 0; s < span_count; ++s) {
            draw_clamped_rect(fb, spans[s].x0, spans[s].y0, spans[s].x1, spans[s].y1, width, height, UI_GRAY_BLACK);
            if (!vertical) {
                draw_clamped_rect(fb, spans[s].x0, spans[s].y0 + 4, spans[s].x1, spans[s].y0 + 5,
                                  width, height, UI_GRAY_BLACK);
            } else {
                int x2 = spans[s].x0 >= 3 ? spans[s].x0 - 3 : spans[s].x1 + 2;
                draw_clamped_rect(fb, x2, spans[s].y0, x2 + 1, spans[s].y1, width, height, UI_GRAY_BLACK);
            }
        }
        if (!vertical) {
            const hl_span_t *last = &spans[span_count - 1];
            draw_clamped_rect(fb, last->x1 + 2, last->y0 - 1, last->x1 + 7, last->y0 + 4,
                              width, height, UI_GRAY_BLACK);
        } else {
            // 竖排的末端点标跟随最后一行所在列 / Vertical trailing dot follows the last column
            const hl_span_t *last = &spans[span_count - 1];
            const int x0 = last->x0;
            int last_y1 = last->y1;
            for (size_t s = 0; s < span_count; ++s)
                if (spans[s].x0 == x0 && spans[s].y1 > last_y1) last_y1 = spans[s].y1;
            draw_clamped_rect(fb, x0 - 1, last_y1 + 2, x0 + 4, last_y1 + 7,
                              width, height, UI_GRAY_BLACK);
        }
    }
}

void ui_reader_highlight_draw_saved(uint8_t *fb,const book_highlights_t *highlights,uint16_t chapter,
                                    uint32_t skip_id,const book_layout_glyph_t *glyphs,size_t glyph_count,
                                    bool vertical,bool reading_line_active,bool fill_band) {
    ui_reader_highlight_draw_projected(fb,highlights,chapter,skip_id,glyphs,glyph_count,vertical,
                                       reading_line_active,NULL,fill_band);
}

/* ---- 悬浮操作框 / Floating action popup ---- */

static const char *menu_action_label(ui_hl_action_t action, bool has_note) {
    switch (action) {
        case UI_HL_ACTION_HIGHLIGHT:   return "划线";
        case UI_HL_ACTION_DICTIONARY:  return "查词";
        case UI_HL_ACTION_NOTE:        return has_note ? "查看注释" : "写注释";
        case UI_HL_ACTION_REHIGHLIGHT: return "重新划线";
        case UI_HL_ACTION_DELETE:      return "删除";
        default: return "";
    }
}

enum {
    HL_MENU_TEXT_PX = 42,
    HL_MENU_BOX_H = 84,
    HL_MENU_RADIUS = 16,
    HL_MENU_PAD_X = 12,
    HL_MENU_BTN_PAD_X = 36,
    HL_MENU_TEXT_MARGIN_X = 16,
    HL_MENU_TEXT_MARGIN_Y = 18,
    HL_MENU_SCREEN_MARGIN_X = 12,
};

bool ui_reader_highlight_menu_layout(ui_reader_highlight_menu_t *menu, ui_hl_menu_mode_t mode,
                                     bool can_highlight, bool can_dictionary, bool has_note,
                                     EpdRect sel_bounds, int screen_w, int screen_h, int top_safe_y) {
    if (!menu) return false;
    memset(menu, 0, sizeof(*menu));
    if (mode == UI_HL_MENU_NONE || screen_w <= 0 || screen_h <= 0) return false;

    menu->mode = mode;
    menu->can_highlight = can_highlight;
    menu->can_dictionary = can_dictionary;
    menu->has_note = has_note;

    if (mode == UI_HL_MENU_SELECT) {
        if (can_highlight) menu->actions[menu->count++] = UI_HL_ACTION_HIGHLIGHT;
        if (can_dictionary) menu->actions[menu->count++] = UI_HL_ACTION_DICTIONARY;
    } else if (mode == UI_HL_MENU_JUST_SAVED) {
        menu->actions[menu->count++] = UI_HL_ACTION_NOTE;
        menu->actions[menu->count++] = UI_HL_ACTION_DELETE;
    } else if (mode == UI_HL_MENU_EXISTING) {
        menu->actions[menu->count++] = UI_HL_ACTION_NOTE;
        menu->actions[menu->count++] = UI_HL_ACTION_REHIGHLIGHT;
        menu->actions[menu->count++] = UI_HL_ACTION_DELETE;
        if (can_dictionary) menu->actions[menu->count++] = UI_HL_ACTION_DICTIONARY;
    }
    if (menu->count == 0) {
        menu->mode = UI_HL_MENU_NONE;
        return false;
    }

    const int pad_x = HL_MENU_PAD_X;
    const int box_h = HL_MENU_BOX_H;
    int max_w = screen_w - HL_MENU_SCREEN_MARGIN_X * 2;
    if (max_w < 160) max_w = 160;
    const int avail_w = max_w - pad_x * 2;
    const int min_btn_w = menu->count <= 2 ? 152 : menu->count == 3 ? 124 : 116;

    // 按实际标签宽度分配按钮槽宽，避免长词被窄等分槽压小字号。
    // Allocate button widths from measured label widths so longer labels do not shrink the font.
    int widths[4] = {0};
    int sum_w = 0;
    for (int i = 0; i < menu->count; ++i) {
        const char *label = menu_action_label(menu->actions[i], menu->has_note);
        int want = ui_text_fixed_width_px(HL_MENU_TEXT_PX, label) + HL_MENU_BTN_PAD_X;
        if (want < min_btn_w) want = min_btn_w;
        widths[i] = want;
        sum_w += want;
    }

    int total_w = pad_x * 2 + sum_w;
    if (sum_w > avail_w) {
        total_w = max_w;
        int assigned = 0;
        for (int i = 0; i < menu->count; ++i) {
            int bw = (i == menu->count - 1) ? (avail_w - assigned) : (widths[i] * avail_w) / sum_w;
            if (bw < 1) bw = 1;
            widths[i] = bw;
            assigned += bw;
        }
    }

    int center_x = sel_bounds.x + sel_bounds.width / 2;
    int bx = center_x - total_w / 2;
    if (bx < HL_MENU_SCREEN_MARGIN_X) bx = HL_MENU_SCREEN_MARGIN_X;
    if (bx + total_w > screen_w - HL_MENU_SCREEN_MARGIN_X) bx = screen_w - HL_MENU_SCREEN_MARGIN_X - total_w;

    int by = sel_bounds.y - box_h - 14;
    bool below = false;
    if (by < top_safe_y) {
        below = true;
        by = sel_bounds.y + sel_bounds.height + 24;
        if (by + box_h > screen_h - 16) by = screen_h - 16 - box_h;
        if (by < 16) by = 16;
    }

    menu->placed_below = below;
    menu->box = (EpdRect){bx, by, total_w, box_h};
    int ax = center_x;
    if (ax < bx + 24) ax = bx + 24;
    if (ax > bx + total_w - 24) ax = bx + total_w - 24;
    menu->anchor_x = ax;

    int cur_x = bx + pad_x;
    for (int i = 0; i < menu->count; ++i) {
        menu->buttons[i] = (EpdRect){cur_x, by, widths[i], box_h};
        cur_x += widths[i];
    }
    return true;
}

void ui_reader_highlight_menu_draw(uint8_t *fb, const ui_reader_highlight_menu_t *menu) {
    if (!fb || !menu || menu->mode == UI_HL_MENU_NONE || menu->count <= 0) return;

    const EpdRect b = menu->box;
    // 轻微阴影边提升纯白纸面与夜间黑底的悬浮辨识度。/ Crisp shadow + white pill for day & night contrast.
    ui_fill_round_rect(fb, (EpdRect){b.x + 2, b.y + 3, b.width, b.height}, HL_MENU_RADIUS, 0x80);
    ui_fill_round_rect(fb, b, HL_MENU_RADIUS, UI_GRAY_WHITE);
    ui_draw_round_rect(fb, b, HL_MENU_RADIUS, UI_GRAY_BLACK);
    ui_draw_round_rect(fb, (EpdRect){b.x + 1, b.y + 1, b.width - 2, b.height - 2}, HL_MENU_RADIUS - 1, UI_GRAY_BLACK);

    // 指向选区的小三角。/ Small pointer caret toward the selection.
    const int tip_h = 8;
    for (int d = 0; d < tip_h; ++d) {
        int half = tip_h - 1 - d;
        int y = menu->placed_below ? (b.y - 1 - d) : (b.y + b.height + d);
        if (y < 0 || y >= epd_rotated_display_height()) continue;
        if (half > 0) {
            ui_fill_rect_fast((EpdRect){menu->anchor_x - half, y, half * 2 + 1, 1}, UI_GRAY_WHITE, fb);
        }
        epd_draw_pixel(menu->anchor_x - half, y, UI_GRAY_BLACK, fb);
        epd_draw_pixel(menu->anchor_x + half, y, UI_GRAY_BLACK, fb);
    }

    // 统一按钮字号并绘制分隔线与标签。/ Fit uniform button font size and draw dividers + labels.
    int px = HL_MENU_TEXT_PX;
    for (int i = 0; i < menu->count; ++i) {
        const char *label = menu_action_label(menu->actions[i], menu->has_note);
        px = ui_text_fit_px(px, menu->buttons[i].width - HL_MENU_TEXT_MARGIN_X,
                            b.height - HL_MENU_TEXT_MARGIN_Y, label);
    }
    for (int i = 0; i < menu->count; ++i) {
        const EpdRect r = menu->buttons[i];
        if (i > 0) {
            ui_fill_rect_fast((EpdRect){r.x, b.y + 18, 1, b.height - 36}, 0xB0, fb);
        }
        const char *label = menu_action_label(menu->actions[i], menu->has_note);
        ui_text_fixed_vc(fb, r.x + r.width / 2, r.y + r.height / 2, px, label, EPD_DRAW_ALIGN_CENTER, false);
    }
}

ui_hl_action_t ui_reader_highlight_menu_hit(const ui_reader_highlight_menu_t *menu, int x, int y) {
    if (!menu || menu->mode == UI_HL_MENU_NONE || menu->count <= 0) return UI_HL_ACTION_NONE;
    // 稍微放宽 6px 触摸容差，手指轻点不易误触关闭。/ Add 6px touch slop around the popup pill.
    EpdRect hit = {menu->box.x - 6, menu->box.y - 6, menu->box.width + 12, menu->box.height + 12};
    if (!ui_rect_hit(hit, x, y)) return UI_HL_ACTION_NONE;
    for (int i = 0; i < menu->count; ++i) {
        if (x < menu->buttons[i].x + menu->buttons[i].width || i == menu->count - 1) {
            return menu->actions[i];
        }
    }
    return menu->actions[menu->count - 1];
}

/* ---- 竖屏多行注释编辑页 / Portrait multi-line note editor ---- */

enum {
    NOTE_FIELD_X = 36,
    NOTE_FIELD_Y = 324,
    NOTE_FIELD_W = 612,
    NOTE_FIELD_H = 310,
    NOTE_TEXT_PX = 32,
    NOTE_LINE_H = 42,
    NOTE_PAD_X = 16,
    NOTE_PAD_Y = 12,
    NOTE_VISIBLE_LINES = 7,
    NOTE_MAX_WRAP_LINES = 48,
};

typedef struct {
    size_t start;
    size_t end;     // 不含换行符 / Excludes trailing '\n'
    size_t next;    // 下一行起点 / Next line start byte offset
} wrap_line_t;

EpdRect ui_reader_highlight_editor_field_rect(void) {
    return (EpdRect){NOTE_FIELD_X, NOTE_FIELD_Y, NOTE_FIELD_W, NOTE_FIELD_H};
}

EpdRect ui_reader_highlight_editor_clear_rect(void) {
    return (EpdRect){544, 274, 104, 42};
}

static size_t wrap_utf8_lines(const char *text, int max_w, int px, wrap_line_t *lines, size_t max_lines) {
    if (!lines || !max_lines) return 0;
    size_t total = text ? strlen(text) : 0;
    if (!total) {
        lines[0] = (wrap_line_t){0, 0, 0};
        return 1;
    }
    size_t count = 0;
    size_t pos = 0;
    char buf[256];
    while (pos < total && count < max_lines) {
        size_t line_start = pos;
        size_t used = 0;
        buf[0] = 0;
        while (pos < total) {
            if (text[pos] == '\n') {
                size_t end = pos;
                ++pos;
                lines[count++] = (wrap_line_t){line_start, end, pos};
                goto next_line;
            }
            size_t step = utf8_char_bytes(text + pos, total - pos);
            if (!step) break;
            if (used + step >= sizeof(buf)) break;
            memcpy(buf + used, text + pos, step);
            buf[used + step] = 0;
            if (used > 0 && ui_text_fixed_width_px(px, buf) > max_w) {
                buf[used] = 0;
                break;
            }
            used += step;
            pos += step;
        }
        lines[count++] = (wrap_line_t){line_start, pos, pos};
    next_line:;
    }
    // 末尾是换行符时补一个空尾行，确保光标落到新行可见。/ Add trailing empty line after final '\n'.
    if (total > 0 && text[total - 1] == '\n' && count < max_lines) {
        lines[count++] = (wrap_line_t){total, total, total};
    }
    return count ? count : 1;
}

static size_t locate_cursor_line(const wrap_line_t *lines, size_t line_count, size_t cursor) {
    for (size_t i = 0; i < line_count; ++i) {
        if (cursor <= lines[i].end) return i;
        if (i + 1 == line_count) return i;
        if (cursor < lines[i + 1].start) return i;
    }
    return line_count ? line_count - 1 : 0;
}

static size_t compute_scroll_first(size_t line_count, size_t cursor_line) {
    if (line_count <= NOTE_VISIBLE_LINES) return 0;
    if (cursor_line < NOTE_VISIBLE_LINES) return 0;
    size_t first = cursor_line + 1 - NOTE_VISIBLE_LINES;
    if (first + NOTE_VISIBLE_LINES > line_count) first = line_count - NOTE_VISIBLE_LINES;
    return first;
}

static void draw_note_header_row(uint8_t *fb, const ui_text_edit_t *edit) {
    EpdRect band = {36, 274, 612, 44};
    ui_fill_rect_fast(band, UI_GRAY_WHITE, fb);
    size_t used = edit && edit->text ? strlen(edit->text) : 0;
    size_t cap = edit && edit->capacity > 0 ? edit->capacity - 1 : BOOK_HIGHLIGHT_NOTE_MAX;
    char label[64];
    snprintf(label, sizeof(label), "%s（%u/%u）", ui_tr("注释内容"), (unsigned)used, (unsigned)cap);
    ui_text_fixed_vc(fb, 36, 295, 26, label, EPD_DRAW_ALIGN_LEFT, false);
    if (used > 0) {
        EpdRect clr = ui_reader_highlight_editor_clear_rect();
        ui_fill_round_rect(fb, clr, 12, UI_GRAY_WHITE);
        ui_draw_round_rect(fb, clr, 12, 0x60);
        ui_text_fixed_vc(fb, clr.x + clr.width / 2, clr.y + clr.height / 2, 24, "清空",
                         EPD_DRAW_ALIGN_CENTER, false);
    }
}

EpdRect ui_reader_highlight_editor_draw_field(uint8_t *fb, const ui_text_edit_t *edit) {
    EpdRect field = ui_reader_highlight_editor_field_rect();
    if (!fb || !edit || !edit->text) return (EpdRect){0};

    draw_note_header_row(fb, edit);
    ui_fill_rect_fast(field, UI_GRAY_WHITE, fb);
    ui_draw_round_rect(fb, field, 12, UI_GRAY_BLACK);

    const int inner_w = field.width - NOTE_PAD_X * 2;
    const size_t total = strlen(edit->text);
    if (total == 0) {
        // 空内容时绘制占位提示与左端常亮光标。/ Draw placeholder and leading steady caret when empty.
        ui_fill_rect_fast((EpdRect){field.x + NOTE_PAD_X, field.y + NOTE_PAD_Y + 4, 2, NOTE_TEXT_PX + 2},
                          UI_GRAY_BLACK, fb);
        int ph_px = ui_text_fit_px(28, inner_w - 10, 42, "输入注释（留空保存即仅保留划线）");
        ui_text_fixed(fb, field.x + NOTE_PAD_X + 10, field.y + NOTE_PAD_Y + 4, ph_px,
                      "输入注释（留空保存即仅保留划线）", EPD_DRAW_ALIGN_LEFT, false);
        return (EpdRect){36, 274, 612, NOTE_FIELD_Y + NOTE_FIELD_H - 274};
    }

    wrap_line_t lines[NOTE_MAX_WRAP_LINES];
    size_t line_count = wrap_utf8_lines(edit->text, inner_w, NOTE_TEXT_PX, lines, NOTE_MAX_WRAP_LINES);
    size_t cursor_line = locate_cursor_line(lines, line_count, edit->cursor);
    size_t first = compute_scroll_first(line_count, cursor_line);

    char buf[256];
    for (size_t row = 0; row < NOTE_VISIBLE_LINES && first + row < line_count; ++row) {
        const wrap_line_t *ln = &lines[first + row];
        size_t len = ln->end > ln->start ? ln->end - ln->start : 0;
        if (len >= sizeof(buf)) len = sizeof(buf) - 1;
        memcpy(buf, edit->text + ln->start, len);
        buf[len] = 0;
        int y = field.y + NOTE_PAD_Y + (int)row * NOTE_LINE_H;
        if (len > 0) {
            ui_text_fixed(fb, field.x + NOTE_PAD_X, y, NOTE_TEXT_PX, buf, EPD_DRAW_ALIGN_LEFT, false);
        }
        if (first + row == cursor_line) {
            size_t prefix = edit->cursor > ln->start ? edit->cursor - ln->start : 0;
            if (prefix > len) prefix = len;
            char pre[256];
            memcpy(pre, edit->text + ln->start, prefix);
            pre[prefix] = 0;
            int cx = field.x + NOTE_PAD_X + (prefix ? ui_text_fixed_width_px(NOTE_TEXT_PX, pre) : 0);
            if (cx > field.x + field.width - NOTE_PAD_X) cx = field.x + field.width - NOTE_PAD_X;
            ui_fill_rect_fast((EpdRect){cx, y + 2, 2, NOTE_TEXT_PX + 2}, UI_GRAY_BLACK, fb);
        }
    }
    return (EpdRect){36, 274, 612, NOTE_FIELD_Y + NOTE_FIELD_H - 274};
}

bool ui_reader_highlight_editor_tap_field(ui_text_edit_t *edit, int x, int y) {
    EpdRect field = ui_reader_highlight_editor_field_rect();
    if (!edit || !edit->text || !ui_rect_hit(field, x, y)) return false;

    const int inner_w = field.width - NOTE_PAD_X * 2;
    wrap_line_t lines[NOTE_MAX_WRAP_LINES];
    size_t line_count = wrap_utf8_lines(edit->text, inner_w, NOTE_TEXT_PX, lines, NOTE_MAX_WRAP_LINES);
    size_t cursor_line = locate_cursor_line(lines, line_count, edit->cursor);
    size_t first = compute_scroll_first(line_count, cursor_line);

    int row = (y - (field.y + NOTE_PAD_Y)) / NOTE_LINE_H;
    if (row < 0) row = 0;
    size_t idx = first + (size_t)row;
    if (idx >= line_count) idx = line_count - 1;

    const wrap_line_t *ln = &lines[idx];
    int rel_x = x - (field.x + NOTE_PAD_X);
    if (rel_x <= 0) { ui_text_edit_place(edit, ln->start); return true; }

    size_t best = ln->start;
    int best_dist = rel_x;
    char pre[256];
    size_t pos = ln->start;
    while (pos < ln->end) {
        size_t step = utf8_char_bytes(edit->text + pos, ln->end - pos);
        if (!step) break;
        pos += step;
        size_t len = pos - ln->start;
        if (len >= sizeof(pre)) break;
        memcpy(pre, edit->text + ln->start, len);
        pre[len] = 0;
        int w = ui_text_fixed_width_px(NOTE_TEXT_PX, pre);
        int dist = hl_abs(w - rel_x);
        if (dist <= best_dist) { best_dist = dist; best = pos; }
    }
    ui_text_edit_place(edit, best);
    return true;
}

static void draw_quote_preview(uint8_t *fb, const char *quote) {
    EpdRect box = {36, 152, 612, 114};
    ui_fill_round_rect(fb, box, 12, UI_GRAY_WHITE);
    ui_draw_round_rect(fb, box, 12, 0xA0);
    ui_fill_rect_fast((EpdRect){box.x + 14, box.y + 16, 4, box.height - 32}, UI_GRAY_BLACK, fb);
    if (!quote || !quote[0]) return;

    // 最多显示 2 行大号摘录原文预览，超出以省略号结尾。/ Show at most 2 large wrapped lines of quote preview.
    wrap_line_t lines[6];
    const int px = 28;
    const int text_x = box.x + 30;
    const int max_w = box.width - 44;
    size_t count = wrap_utf8_lines(quote, max_w, px, lines, 6);
    size_t show = count > 2 ? 2 : count;
    char buf[256];
    for (size_t i = 0; i < show; ++i) {
        size_t len = lines[i].end > lines[i].start ? lines[i].end - lines[i].start : 0;
        if (len >= sizeof(buf) - 4) len = sizeof(buf) - 5;
        memcpy(buf, quote + lines[i].start, len);
        buf[len] = 0;
        if (i == 1 && count > 2) {
            while (len > 0 && ui_text_fixed_width_px(px, buf) + 32 > max_w) {
                --len;
                while (len > 0 && ((unsigned char)buf[len] & 0xC0) == 0x80) --len;
                buf[len] = 0;
            }
            strcat(buf, "…");
        }
        int y = show == 1 ? (box.y + (box.height - px) / 2) : (box.y + 16 + (int)i * 40);
        ui_text_fixed(fb, text_x, y, px, buf, EPD_DRAW_ALIGN_LEFT, false);
    }
}

void ui_reader_highlight_editor_draw(uint8_t *fb, const char *quote, const ui_text_edit_t *edit, const char *notice) {
    if (!fb) return;
    ui_clear_page(fb);
    ui_nav_status(fb);
    ui_text_fixed_vc(fb, 36, 107, 30, "取消", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_fixed_vc(fb, UI_LOCK_WIDTH / 2, 107, 34, "划线注释", EPD_DRAW_ALIGN_CENTER, false);
    ui_text_fixed_vc(fb, 648, 107, 30, "保存", EPD_DRAW_ALIGN_RIGHT, false);
    ui_draw_separator(fb, 142, 36, 612, 0xA0);

    draw_quote_preview(fb, quote);
    (void)ui_reader_highlight_editor_draw_field(fb, edit);
    ui_keyboard_draw(fb, UI_HL_EDITOR_KEYBOARD_TOP);

    if (notice && notice[0]) {
        ui_text_fixed_vc(fb, UI_LOCK_WIDTH / 2, 655, 24, notice, EPD_DRAW_ALIGN_CENTER, false);
    }
}
