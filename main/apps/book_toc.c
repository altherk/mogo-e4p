/* SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: Apache-2.0 AND GPL-3.0-only
 *
 * 中文：阅读目录三标签页（目录 / 书签 / 划线）纯绘制与命中；新增原创部分适用 GPL-3.0-only。
 * English: Pure painting and hit testing for the unified 3-tab reading directory (Chapters / Bookmarks / Highlights); new original portions are GPL-3.0-only.
 * 用户修复：书名与章名统一使用当前系统字体的标题路径；原生字号、整行字体来源和灰阶抗锯齿保持一致，不放大补充点阵。
 * User fix: book/chapter names share the active system title path with native sizes, stable whole-line font selection and gray antialiasing, without enlarged bitmap supplements.
 * 冻结（2026-12-15 用户确认重设计）：目录页整合目录 / 书签 / 划线三标签页并统一为设置页 / 首页组件页同款纯白极简 iOS 风格（单张圆角分组纯白卡片 + 细分隔线 + 顶部分段胶囊栏 + 底部三圆点），全书进度跳转置于目录 Tab 右上角情景胶囊，与书签/划线 Tab 右上角「管理/完成」同位，系统字号上限钳位至 130%；目录折叠仍只改显示映射、点击折叠箭头绝不移动阅读进度，当前章节以左侧黑竖条 + 标题加粗 + 右侧黑点高亮，不铺大块灰/黑底以减轻残影；进度跳转与删除确认弹窗同用纯白圆角卡与双描边主按钮。
 * Frozen (2026-12-15 user-approved redesign): TOC integrates Chapters / Bookmarks / Highlights in the Settings / Home-Components pure-white minimalist iOS style (grouped white rounded card + hairline dividers + top 3-segment pill bar + bottom 3 dots). Whole-book progress jump sits in the Chapters top-right contextual pill mirroring Bookmarks/Highlights Edit; system font scale clamps at 130%. Folding changes row projection only and tapping a disclosure arrow never moves reading progress; the active chapter uses a left black accent bar + bold title + right solid dot with zero gray fill to avoid ghosting; jump and delete-confirm modals use pure-white cards with double-outlined primary buttons.
 */
#include "../ui/ui_locale.h"
#include "book_toc.h"
#include "../reader_engine/re_toc.h"

#include <stdio.h>
#include <string.h>
#include "book_source.h"
#include "ui_kit.h"
#include "ui_nav.h"

enum {
    TOC_LEFT = 36,
    TOC_RIGHT = 648,
    TOC_WIDTH = 612,

    TOC_TOP_Y = 76,
    TOC_TOP_H = 76,
    TOC_RIGHT_BTN_X = 524,
    TOC_RIGHT_BTN_Y = 88,
    TOC_RIGHT_BTN_W = 124,
    TOC_RIGHT_BTN_H = 52,

    TOC_SEG_X = 36,
    TOC_SEG_Y = 160,
    TOC_SEG_W = 612,
    TOC_SEG_H = 64,

    TOC_SUB_Y = 238,
    TOC_SUB_H = 36,

    TOC_CARD_TOP = 282,
    TOC_CARD_FULL_H = 774,
    TOC_CARD_RADIUS = 26,

    TOC_ROW_TOP = 282,
    TOC_ROW_STEP = 86,
    TOC_ROW_HEIGHT = 86,

    TOC_BM_ROW_H = 110,
    TOC_BM_EDIT_ROW_H = 114,
    TOC_HL_ROW_H = 154,
    TOC_HL_EDIT_ROW_H = 170,

    TOC_EDIT_BAR_Y = 986,
    TOC_EDIT_BAR_H = 64,

    TOC_PAGER_Y = 1076,
    TOC_PAGER_H = 60,

    TOC_DOT_Y = 1168,
    TOC_DOT_HIT_TOP = 1150,
    TOC_DOT_HIT_X = 240,
    TOC_DOT_HIT_W = 204,

    TOC_FONT_SCALE_MIN = 100,
    TOC_FONT_SCALE_MAX = 130,

    TOC_IOS_CARD_EDGE = 0x80,
    TOC_IOS_DIVIDER = 0x90,
    TOC_IOS_BADGE_FILL = 0xCC,
    TOC_IOS_TRACK_FILL = 0xCC,
    TOC_IOS_TRACK_EDGE = 0x90,
};

static re_toc_view_t toc_view;

/* ---- 字号缩放辅助（钳位 100%..130%） / Clamped Typography Helpers ---- */

static int toc_clamp_scale(int pct) {
    if (pct < TOC_FONT_SCALE_MIN) return TOC_FONT_SCALE_MIN;
    if (pct > TOC_FONT_SCALE_MAX) return TOC_FONT_SCALE_MAX;
    return pct;
}

static int toc_px(int base_px, int cap_px, int scale_pct) {
    int scaled = (base_px * toc_clamp_scale(scale_pct) + 50) / 100;
    return (cap_px > 0 && scaled > cap_px) ? cap_px : scaled;
}

/* ---- 目录折叠与可见窗口 / TOC Collapse & Row Projection ---- */

int book_toc_pages(size_t chapters) {
    return chapters ? (int)(1 + (chapters - 1) / BOOK_TOC_ROWS) : 1;
}

void book_toc_clear(void) {
    re_toc_view_reset(&toc_view, 0);
}

int book_toc_prepare(size_t count, size_t current) {
    if (toc_view.count != count) re_toc_view_reset(&toc_view, count);
    re_toc_view_reveal(&toc_view, current, book_navigation_level);
    size_t row = re_toc_view_row(&toc_view, current, book_navigation_level);
    return row == SIZE_MAX ? 0 : (int)(row / BOOK_TOC_ROWS);
}

size_t book_toc_visible_count(size_t count) {
    return toc_view.count == count ? toc_view.visible : count;
}

static size_t toc_page_entries(int page, size_t count, size_t out[BOOK_TOC_ROWS]) {
    if (page < 0 || page >= book_toc_pages(book_toc_visible_count(count))) return 0;
    size_t start = (size_t)page * BOOK_TOC_ROWS;
    if (toc_view.count == count)
        return re_toc_view_window(&toc_view, start, out, BOOK_TOC_ROWS, book_navigation_level);
    size_t n = 0;
    while (start < count && n < BOOK_TOC_ROWS) out[n++] = start++;
    return n;
}

void book_toc_warm_page(int page, size_t count) {
    size_t indices[BOOK_TOC_ROWS];
    size_t n = toc_page_entries(page, count, indices);
    char title[160];
    for (size_t i = 0; i < n; ++i)
        if (book_navigation_title_cached(indices[i], title, sizeof(title)) != ESP_OK)
            (void)book_navigation_title(indices[i], title, sizeof(title));
}

int book_toc_toggle(int hit) {
    if (hit > BOOK_TOC_TOGGLE_BASE) return -1;
    size_t entry = (size_t)((int64_t)BOOK_TOC_TOGGLE_BASE - hit);
    if (!re_toc_view_toggle(&toc_view, entry, book_navigation_level)) return -1;
    size_t row = re_toc_view_row(&toc_view, entry, book_navigation_level);
    return row == SIZE_MAX ? -1 : (int)(row / BOOK_TOC_ROWS);
}

static bool toc_parent(size_t count, size_t entry) {
    return toc_view.count == count && re_toc_view_has_children(&toc_view, entry, book_navigation_level);
}

static int toc_indent(size_t entry) {
    uint8_t level = book_navigation_level(entry);
    return 24 * (level < 3 ? level : 3);
}

EpdRect book_toc_row_rect(int row) {
    return (EpdRect){TOC_LEFT, TOC_ROW_TOP + row * TOC_ROW_STEP, TOC_WIDTH, TOC_ROW_HEIGHT};
}

EpdRect book_toc_jump_modal_rect(void) {
    return (EpdRect){44, 344, 596, 560};
}

EpdRect book_toc_confirm_modal_rect(void) {
    return (EpdRect){52, 456, 580, 272};
}

/* ---- 文本清洗、截短与双行折行 / Text Normalization, Fitting & 2-Line Wrapping ---- */

// 把 EPUB/TXT 中的换行、制表符和控制符收敛为一个空格，防止绘制越过本行。
// Collapse line breaks, tabs and controls from EPUB/TXT to one space so glyphs stay in one row.
static void one_line(char *dst, size_t cap, const char *src) {
    if (!cap) return;
    size_t out = 0;
    bool gap = false;
    for (const unsigned char *p = (const unsigned char *)(src ? src : ""); *p && out + 1 < cap;) {
        unsigned char c = *p;
        if (c <= 0x20 || c == 0x7f) { gap = out != 0; ++p; continue; }
        if (gap && out + 2 < cap) dst[out++] = ' ';
        gap = false;
        int bytes = c < 0x80 ? 1 : c >= 0xf0 ? 4 : c >= 0xe0 ? 3 : c >= 0xc0 ? 2 : 1;
        if (out + (size_t)bytes >= cap) break;
        for (int i = 0; i < bytes && *p; ++i) dst[out++] = (char)*p++;
    }
    while (out && dst[out - 1] == ' ') --out;
    dst[out] = 0;
}

static void fit_line(char *text, int px, int width) {
    size_t len = strlen(text);
    bool trimmed = false;
    while (len && (ui_text_fixed_width_px(px, text) > width || len > 96)) {
        do { --len; } while (len && ((unsigned char)text[len] & 0xc0) == 0x80);
        text[len] = 0;
        trimmed = true;
    }
    if (trimmed && len > 3) {
        // 添加省略号前预留字形宽度，避免跨过右侧图标或状态标记。
        // Reserve room for the ellipsis so its glyph cannot cross right-side markers.
        while (len && ui_text_fixed_width_px(px, text) + ui_text_fixed_width_px(px, "…") > width) {
            do { --len; } while (len && ((unsigned char)text[len] & 0xc0) == 0x80);
            text[len] = 0;
        }
        if (len + sizeof("…") <= 160) strcat(text, "…");
    }
}

// 用完整标题固定字体来源，截短后也不因缺字判断改变粗细。/ Keep the full title as the font sample so truncation cannot change the face or weight.
static void toc_title(uint8_t *fb, EpdRect box, int preferred_px, const char *text, uint8_t background) {
    char sample[160], shown[160];
    one_line(sample, sizeof(sample), text);
    memcpy(shown, sample, strlen(sample) + 1);
    int px = ui_text_effective_px(preferred_px);
    if (px > box.height - 2) px = box.height - 2;
    px = ui_text_title_fit(shown, px, box.width, sample);
    ui_text_title_background_vc(fb, box.x, box.y + box.height / 2, px, shown, sample,
                                EPD_DRAW_ALIGN_LEFT, background);
}

static void toc_title_styled(uint8_t *fb, EpdRect box, int px, const char *text,
                             enum EpdFontFlags align, bool bold) {
    char sample[160], shown[160];
    one_line(sample, sizeof(sample), text);
    memcpy(shown, sample, strlen(sample) + 1);
    if (px > box.height - 2) px = box.height - 2;
    if (px < 14) px = 14;
    px = ui_text_title_fit(shown, px, box.width, sample);
    int x = align == EPD_DRAW_ALIGN_CENTER ? box.x + box.width / 2 :
            align == EPD_DRAW_ALIGN_RIGHT ? box.x + box.width : box.x;
    int cy = box.y + box.height / 2;
    if (bold) ui_text_title_bold_vc(fb, x, cy, px, shown, sample, align);
    else ui_text_title_background_vc(fb, x, cy, px, shown, sample, align, UI_GRAY_WHITE);
}

// 划线引文最多折成两行，超长时第二行末尾加省略号；全程按 UTF-8 字符边界切分。
// Wrap a highlight quote into at most two lines with a UTF-8 ellipsis on overflow.
static void toc_draw_quote_two_lines(uint8_t *fb, EpdRect box, int px, const char *raw) {
    char sample[256];
    one_line(sample, sizeof(sample), raw);
    if (!sample[0]) return;
    int actual_px = px;
    (void)ui_text_title_measure(px, sample, sample, &actual_px);
    if (actual_px <= 0) actual_px = px;

    char line1[256] = {0}, line2[256] = {0};
    size_t total = strlen(sample);
    size_t pos = 0;
    while (pos < total) {
        unsigned char c = (unsigned char)sample[pos];
        size_t step = c < 0x80 ? 1 : c >= 0xf0 ? 4 : c >= 0xe0 ? 3 : c >= 0xc0 ? 2 : 1;
        if (pos + step > total) step = total - pos;
        char probe[256];
        size_t cur = strlen(line1);
        if (cur + step >= sizeof(probe)) break;
        memcpy(probe, line1, cur);
        memcpy(probe + cur, sample + pos, step);
        probe[cur + step] = 0;
        if (cur > 0 && ui_text_title_width_px(actual_px, probe, sample) > box.width) break;
        memcpy(line1, probe, cur + step + 1);
        pos += step;
    }
    while (pos < total && sample[pos] == ' ') ++pos;

    if (pos >= total) {
        ui_text_title_background_vc(fb, box.x, box.y + box.height / 2, actual_px, line1, sample,
                                    EPD_DRAW_ALIGN_LEFT, UI_GRAY_WHITE);
        return;
    }

    size_t rest_len = total - pos;
    if (rest_len >= sizeof(line2)) {
        rest_len = sizeof(line2) - 1;
        while (rest_len && ((unsigned char)sample[pos + rest_len] & 0xc0) == 0x80) --rest_len;
    }
    memcpy(line2, sample + pos, rest_len);
    line2[rest_len] = 0;

    bool clipped = (pos + rest_len) < total;
    size_t l2 = strlen(line2);
    while (l2 && ui_text_title_width_px(actual_px, line2, sample) > box.width) {
        do { --l2; } while (l2 && ((unsigned char)line2[l2] & 0xc0) == 0x80);
        line2[l2] = 0;
        clipped = true;
    }
    if (clipped) {
        int ell_w = ui_text_title_width_px(actual_px, "…", sample);
        while (l2 && ui_text_title_width_px(actual_px, line2, sample) + ell_w > box.width) {
            do { --l2; } while (l2 && ((unsigned char)line2[l2] & 0xc0) == 0x80);
            line2[l2] = 0;
        }
        if (l2 + sizeof("…") <= sizeof(line2)) strcat(line2, "…");
    }

    int half = box.height / 2;
    ui_text_title_background_vc(fb, box.x, box.y + half / 2 + 2, actual_px, line1, sample,
                                EPD_DRAW_ALIGN_LEFT, UI_GRAY_WHITE);
    ui_text_title_background_vc(fb, box.x, box.y + half + half / 2 - 2, actual_px, line2, sample,
                                EPD_DRAW_ALIGN_LEFT, UI_GRAY_WHITE);
}

/* ---- 纯白极简 iOS 绘制原语（与设置页/首页组件页一致） / Minimalist White iOS Primitives ---- */

static void toc_ios_card(uint8_t *fb, EpdRect rect, int radius, bool strong) {
    ui_fill_round_rect_raw(fb, rect, radius, UI_GRAY_WHITE);
    ui_draw_round_rect_raw(fb, rect, radius, strong ? 0x20 : TOC_IOS_CARD_EDGE);
    if (rect.width > 2 && rect.height > 2)
        ui_draw_round_rect_raw(fb, ui_inset_rect(rect, 1), radius > 0 ? radius - 1 : 0, strong ? 0x40 : 0xB0);
}

static void toc_ios_divider(uint8_t *fb, int y, int x, int width) {
    if (width <= 0) return;
    ui_fill_rect_fast((EpdRect){x, y, width, 1}, TOC_IOS_DIVIDER, fb);
}

static void toc_ios_pill(uint8_t *fb, EpdRect rect, const char *label, int px, bool primary) {
    int radius = rect.height >= 44 ? 20 : rect.height / 2;
    ui_fill_round_rect_raw(fb, rect, radius, UI_GRAY_WHITE);
    ui_draw_round_rect_raw(fb, rect, radius, primary ? 0x10 : TOC_IOS_CARD_EDGE);
    if (rect.width > 2 && rect.height > 2)
        ui_draw_round_rect_raw(fb, ui_inset_rect(rect, 1), radius > 0 ? radius - 1 : 0, primary ? 0x30 : 0xB0);
    const char *tr = ui_tr(label ? label : "");
    int fit = ui_text_fit_px(px, rect.width - 20, rect.height - 12, tr);
    if (fit <= 0) fit = px;
    if (primary) {
        ui_text_title_bold_vc(fb, rect.x + rect.width / 2, rect.y + rect.height / 2, fit, tr,
                              NULL, EPD_DRAW_ALIGN_CENTER);
    } else {
        ui_text_fixed_vc(fb, rect.x + rect.width / 2, rect.y + rect.height / 2, fit, tr,
                         EPD_DRAW_ALIGN_CENTER, false);
    }
}

static void toc_pager_icon_button(uint8_t *fb, EpdRect rect, ui_icon_t icon, bool enabled) {
    ui_fill_round_rect_raw(fb, rect, 14, UI_GRAY_WHITE);
    ui_draw_round_rect_raw(fb, rect, 14, enabled ? 0x40 : 0xC0);
    if (enabled && rect.width > 2 && rect.height > 2)
        ui_draw_round_rect_raw(fb, ui_inset_rect(rect, 1), 13, 0x40);
    ui_draw_icon(fb, rect.x + rect.width / 2, rect.y + rect.height / 2, 24,
                 icon, enabled ? UI_GRAY_BLACK : 0xB0);
}

static void toc_draw_checkbox(uint8_t *fb, int cx, int cy, bool selected) {
    if (selected) {
        epd_fill_circle(cx, cy, 15, UI_GRAY_BLACK, fb);
        ui_draw_icon(fb, cx, cy, 20, UI_ICON_CHECK, UI_GRAY_WHITE);
    } else {
        epd_draw_circle(cx, cy, 15, UI_GRAY_BLACK, fb);
        epd_draw_circle(cx, cy, 14, UI_GRAY_BLACK, fb);
    }
}

static void toc_draw_segmented_bar(uint8_t *fb, book_toc_tab_t active_tab, int scale_pct) {
    static const char *const k_tabs[BOOK_TOC_TAB_COUNT] = {"目录", "书签", "划线"};
    const EpdRect track = {TOC_SEG_X, TOC_SEG_Y, TOC_SEG_W, TOC_SEG_H};
    ui_fill_round_rect_raw(fb, track, 20, TOC_IOS_TRACK_FILL);
    ui_draw_round_rect_raw(fb, track, 20, TOC_IOS_TRACK_EDGE);
    int px = toc_px(24, 28, scale_pct);
    for (int i = 0; i < BOOK_TOC_TAB_COUNT; ++i) {
        int fit = ui_text_fit_px(px, 180, 44, ui_tr(k_tabs[i]));
        if (fit > 0 && fit < px) px = fit;
    }
    for (int i = 0; i < BOOK_TOC_TAB_COUNT; ++i) {
        const EpdRect seg = {TOC_SEG_X + 5 + i * 202, TOC_SEG_Y + 5, 198, TOC_SEG_H - 10};
        const char *label = ui_tr(k_tabs[i]);
        if ((int)active_tab == i) {
            ui_fill_round_rect_raw(fb, seg, 15, UI_GRAY_WHITE);
            ui_draw_round_rect_raw(fb, seg, 15, 0x20);
            ui_draw_round_rect_raw(fb, ui_inset_rect(seg, 1), 14, 0x40);
            ui_text_title_bold_vc(fb, seg.x + seg.width / 2, seg.y + seg.height / 2, px, label,
                                  NULL, EPD_DRAW_ALIGN_CENTER);
        } else {
            ui_text_title_ink_vc(fb, seg.x + seg.width / 2, seg.y + seg.height / 2, px, label,
                                 NULL, EPD_DRAW_ALIGN_CENTER, 0, TOC_IOS_TRACK_FILL >> 4);
        }
    }
}

static void toc_draw_page_dots(uint8_t *fb, book_toc_tab_t active_tab) {
    const int active_w = 34, dot_w = 10, gap = 12, h = 10;
    const int total_w = active_w + (BOOK_TOC_TAB_COUNT - 1) * dot_w + (BOOK_TOC_TAB_COUNT - 1) * gap;
    int x = (UI_LOCK_WIDTH - total_w) / 2;
    for (int i = 0; i < BOOK_TOC_TAB_COUNT; ++i) {
        const int w = (int)active_tab == i ? active_w : dot_w;
        ui_fill_round_rect_raw(fb, (EpdRect){x, TOC_DOT_Y, w, h}, h / 2,
                               (int)active_tab == i ? UI_GRAY_BLACK : 0xB0);
        x += w + gap;
    }
}

static void toc_draw_empty_card(uint8_t *fb, ui_icon_t icon, const char *title,
                                const char *subtitle, int scale_pct) {
    const EpdRect card = {TOC_LEFT, TOC_CARD_TOP, TOC_WIDTH, TOC_CARD_FULL_H};
    toc_ios_card(fb, card, TOC_CARD_RADIUS, false);
    const int cx = UI_LOCK_WIDTH / 2;
    const int badge_y = TOC_CARD_TOP + 276;
    ui_fill_round_rect_raw(fb, (EpdRect){cx - 41, badge_y - 41, 82, 82}, 22, 0xE0);
    ui_draw_icon(fb, cx, badge_y, 38, icon, 0x40);
    int title_px = toc_px(27, 31, scale_pct);
    int sub_px = toc_px(20, 24, scale_pct);
    char tbuf[160], sbuf[160];
    one_line(tbuf, sizeof(tbuf), ui_tr(title ? title : ""));
    fit_line(tbuf, title_px, 520);
    ui_text_title_bold_vc(fb, cx, badge_y + 82, title_px, tbuf, NULL, EPD_DRAW_ALIGN_CENTER);
    if (subtitle && *subtitle) {
        one_line(sbuf, sizeof(sbuf), ui_tr(subtitle));
        fit_line(sbuf, sub_px, 520);
        ui_text_fixed_ink_vc(fb, cx, badge_y + 128, sub_px, sbuf, EPD_DRAW_ALIGN_CENTER, 0x50);
    }
}

/* ---- 命中测试 / Hit Testing ---- */

static int toc_hit_common_chrome(uint16_t x, uint16_t y, book_toc_tab_t tab,
                                 bool can_edit, bool edit_active) {
    if (x < 108 && y >= TOC_TOP_Y && y < TOC_TOP_Y + TOC_TOP_H) return BOOK_TOC_BACK;
    if (ui_rect_hit((EpdRect){TOC_RIGHT_BTN_X, TOC_RIGHT_BTN_Y, TOC_RIGHT_BTN_W, TOC_RIGHT_BTN_H}, x, y)) {
        if (tab == BOOK_TOC_TAB_CHAPTERS) return BOOK_TOC_JUMP;
        if (can_edit) return BOOK_TOC_EDIT_TOGGLE;
    }
    if (!edit_active) {
        if (ui_rect_hit((EpdRect){TOC_SEG_X, TOC_SEG_Y, TOC_SEG_W, TOC_SEG_H}, x, y)) {
            int seg = ((int)x - TOC_SEG_X) * BOOK_TOC_TAB_COUNT / TOC_SEG_W;
            if (seg < 0) seg = 0;
            if (seg >= BOOK_TOC_TAB_COUNT) seg = BOOK_TOC_TAB_COUNT - 1;
            return BOOK_TOC_TAB_0 - seg;
        }
        if (y >= TOC_DOT_HIT_TOP && x >= TOC_DOT_HIT_X && x < TOC_DOT_HIT_X + TOC_DOT_HIT_W) {
            int seg = ((int)x - TOC_DOT_HIT_X) * BOOK_TOC_TAB_COUNT / TOC_DOT_HIT_W;
            if (seg < 0) seg = 0;
            if (seg >= BOOK_TOC_TAB_COUNT) seg = BOOK_TOC_TAB_COUNT - 1;
            return BOOK_TOC_TAB_0 - seg;
        }
    }
    return -1;
}

int book_toc_hit(uint16_t x, uint16_t y, int page, size_t chapters) {
    return book_toc_hit_tab(x, y, BOOK_TOC_TAB_CHAPTERS, page, chapters, NULL, NULL);
}

int book_toc_hit_tab(uint16_t x, uint16_t y, book_toc_tab_t tab,
                     int chapter_page, size_t chapters,
                     const book_toc_bookmarks_view_t *bookmarks,
                     const book_toc_highlights_view_t *highlights) {
    const bool bm_edit = tab == BOOK_TOC_TAB_BOOKMARKS && bookmarks && bookmarks->edit;
    const bool hl_edit = tab == BOOK_TOC_TAB_HIGHLIGHTS && highlights && highlights->edit;
    const bool edit_active = bm_edit || hl_edit;
    const bool can_edit = (tab == BOOK_TOC_TAB_BOOKMARKS && bookmarks && !bookmarks->read_error && bookmarks->total_count > 0) ||
                          (tab == BOOK_TOC_TAB_HIGHLIGHTS && highlights && highlights->available && highlights->total_count > 0);

    if ((tab == BOOK_TOC_TAB_BOOKMARKS && bookmarks && bookmarks->confirm) ||
        (tab == BOOK_TOC_TAB_HIGHLIGHTS && highlights && highlights->confirm)) {
        return book_toc_confirm_hit(x, y);
    }

    int chrome = toc_hit_common_chrome(x, y, tab, can_edit, edit_active);
    if (chrome != -1) return chrome;

    if (edit_active && y >= TOC_EDIT_BAR_Y && y < TOC_EDIT_BAR_Y + TOC_EDIT_BAR_H) {
        if (x >= TOC_LEFT && x < TOC_LEFT + 280) return BOOK_TOC_SELECT_ALL;
        if (x >= TOC_LEFT + 296 && x < TOC_RIGHT) return BOOK_TOC_DELETE_SELECTED;
    }

    if (tab == BOOK_TOC_TAB_CHAPTERS) {
        if (y >= TOC_PAGER_Y && y < TOC_PAGER_Y + TOC_PAGER_H) {
            if (x >= 36 && x < 122) return BOOK_TOC_SKIP_PREV;
            if (x >= 134 && x < 232) return BOOK_TOC_PREV;
            if (x >= 244 && x < 440) return BOOK_TOC_PAGE_JUMP;
            if (x >= 452 && x < 550) return BOOK_TOC_NEXT;
            if (x >= 562 && x < 648) return BOOK_TOC_SKIP_NEXT;
        }
        size_t indices[BOOK_TOC_ROWS];
        size_t n = toc_page_entries(chapter_page, chapters, indices);
        for (size_t row = 0; row < n; ++row) {
            size_t index = indices[row];
            EpdRect box = book_toc_row_rect((int)row);
            if (!ui_rect_hit(box, x, y)) continue;
            if (toc_parent(chapters, index) &&
                (book_navigation_chapter(index) == SIZE_MAX || x < box.x + toc_indent(index) + 64))
                return BOOK_TOC_TOGGLE_BASE - (int)index;
            return (int)index;
        }
        return -1;
    }

    if (tab == BOOK_TOC_TAB_BOOKMARKS && bookmarks && !bookmarks->read_error && bookmarks->count > 0) {
        if (y >= TOC_PAGER_Y && y < TOC_PAGER_Y + TOC_PAGER_H) {
            if (x >= 36 && x < 152) return BOOK_TOC_PREV;
            if (x >= 532 && x < 648) return BOOK_TOC_NEXT;
        }
        int row_h = bookmarks->edit ? TOC_BM_EDIT_ROW_H : TOC_BM_ROW_H;
        for (int row = 0; row < bookmarks->count; ++row) {
            EpdRect box = {TOC_LEFT, TOC_CARD_TOP + row * row_h, TOC_WIDTH, row_h};
            if (ui_rect_hit(box, x, y)) return row;
        }
        return -1;
    }

    if (tab == BOOK_TOC_TAB_HIGHLIGHTS && highlights && highlights->available && highlights->count > 0) {
        if (y >= TOC_PAGER_Y && y < TOC_PAGER_Y + TOC_PAGER_H) {
            if (x >= 36 && x < 152) return BOOK_TOC_PREV;
            if (x >= 532 && x < 648) return BOOK_TOC_NEXT;
        }
        int row_h = highlights->edit ? TOC_HL_EDIT_ROW_H : TOC_HL_ROW_H;
        for (int row = 0; row < highlights->count; ++row) {
            EpdRect box = {TOC_LEFT, TOC_CARD_TOP + row * row_h, TOC_WIDTH, row_h};
            if (ui_rect_hit(box, x, y)) return row;
        }
        return -1;
    }
    return -1;
}

int book_toc_jump_hit(uint16_t x, uint16_t y) {
    if (x >= 92 && x < 164 && y >= 488 && y < 546) return BOOK_TOC_JUMP_DEC;
    if (x >= 520 && x < 592 && y >= 488 && y < 546) return BOOK_TOC_JUMP_INC;
    if (x >= 74 && x < 332 && y >= 822 && y < 882) return BOOK_TOC_JUMP_CANCEL;
    if (x >= 352 && x < 610 && y >= 822 && y < 882) return BOOK_TOC_JUMP_CONFIRM;
    if (x >= 56 && x < 628 && y >= 560 && y < 686) return BOOK_TOC_JUMP_TRACK;
    return -1;
}

int book_toc_confirm_hit(uint16_t x, uint16_t y) {
    if (y >= 640 && y < 700) {
        if (x >= 80 && x < 332) return BOOK_TOC_CONFIRM_CANCEL;
        if (x >= 352 && x < 604) return BOOK_TOC_CONFIRM_DELETE;
    }
    EpdRect modal = book_toc_confirm_modal_rect();
    if (!ui_rect_hit(modal, x, y)) return BOOK_TOC_CONFIRM_CANCEL;
    return -1;
}

int book_toc_jump_percent(uint16_t x) {
    if (x <= 92) return 0;
    if (x >= 592) return 100;
    return (((int)x - 92) * 100 + 250) / 500;
}

int book_toc_page_from_percent(int percent, int pages) {
    if (pages <= 1 || percent <= 0) return 0;
    if (percent >= 100) return pages - 1;
    int page = (percent * pages + 99) / 100 - 1;
    return page < pages ? page : pages - 1;
}

/* ---- 各 Tab 内容绘制 / Per-Tab Content Painting ---- */

static void render_chapters_tab(uint8_t *fb, size_t chapters, size_t current, int page,
                                unsigned reading_percent, const char *message, int scale_pct) {
    char left_sub[48], right_sub[48];
    snprintf(left_sub, sizeof(left_sub), ui_tr("共 %u 节"), (unsigned)chapters);
    snprintf(right_sub, sizeof(right_sub), ui_tr("已读 %u%%"), reading_percent > 100 ? 100u : reading_percent);
    int sub_px = toc_px(20, 24, scale_pct);
    ui_text_fixed_ink_vc(fb, 48, TOC_SUB_Y + TOC_SUB_H / 2, sub_px, left_sub, EPD_DRAW_ALIGN_LEFT, 0x50);
    ui_text_fixed_ink_vc(fb, 636, TOC_SUB_Y + TOC_SUB_H / 2, sub_px, right_sub, EPD_DRAW_ALIGN_RIGHT, 0x50);

    if (message && *message) {
        toc_draw_empty_card(fb, UI_ICON_BOOK_OPEN, message, "", scale_pct);
    } else if (!chapters) {
        toc_draw_empty_card(fb, UI_ICON_BOOK_OPEN, "这本书没有可用目录", "", scale_pct);
    } else {
        size_t indices[BOOK_TOC_ROWS];
        size_t n = toc_page_entries(page, chapters, indices);
        int card_h = n ? (int)n * TOC_ROW_HEIGHT : TOC_CARD_FULL_H;
        toc_ios_card(fb, (EpdRect){TOC_LEFT, TOC_CARD_TOP, TOC_WIDTH, card_h}, TOC_CARD_RADIUS, false);

        int num_px = toc_px(19, 23, scale_pct);
        int title_px = toc_px(25, 30, scale_pct);
        for (size_t row = 0; row < n; ++row) {
            size_t index = indices[row];
            size_t source_index = book_navigation_chapter(index);
            EpdRect r = book_toc_row_rect((int)row);
            int cy = r.y + r.height / 2;
            int indent = toc_indent(index);
            bool parent = toc_parent(chapters, index);
            bool selected = index == current;

            if (row > 0)
                toc_ios_divider(fb, r.y, r.x + 24 + indent, r.width - 48 - indent);
            if (selected)
                ui_fill_round_rect_raw(fb, (EpdRect){r.x + 2, r.y + 18, 6, r.height - 36}, 3, UI_GRAY_BLACK);
            if (parent) {
                ui_draw_icon(fb, r.x + indent + 32, cy, 22,
                             re_toc_view_closed(&toc_view, index) ? UI_ICON_CHEVRON_RIGHT : UI_ICON_CHEVRON_DOWN,
                             UI_GRAY_BLACK);
            }

            char number[16];
            snprintf(number, sizeof(number), "%02u", (unsigned)index + 1);
            int num_x = r.x + indent + (parent ? 56 : 24);
            if (selected)
                ui_text_title_bold_vc(fb, num_x, cy, num_px, number, NULL, EPD_DRAW_ALIGN_LEFT);
            else
                ui_text_fixed_ink_vc(fb, num_x, cy, num_px, number, EPD_DRAW_ALIGN_LEFT, 0x60);

            char raw[160] = "", label[160];
            if (book_navigation_title_cached(index, raw, sizeof(raw)) != ESP_OK || !raw[0])
                snprintf(raw, sizeof(raw), ui_tr("第 %u 节"), (unsigned)index + 1);
            if (source_index != SIZE_MAX) {
                char spine_default[32];
                snprintf(spine_default, sizeof(spine_default), ui_tr("第 %u 节"), (unsigned)source_index + 1);
                if (strcmp(raw, spine_default) == 0)
                    snprintf(raw, sizeof(raw), ui_tr("第 %u 节"), (unsigned)index + 1);
            }
            one_line(label, sizeof(label), raw);
            if (!label[0]) snprintf(label, sizeof(label), ui_tr("第 %u 节"), (unsigned)index + 1);

            int text_x = num_x + 44;
            int text_w = (r.x + r.width - 52) - text_x;
            if (text_w < 80) text_w = 80;
            toc_title_styled(fb, (EpdRect){text_x, r.y + 10, text_w, r.height - 20},
                             title_px, label, EPD_DRAW_ALIGN_LEFT, selected);

            if (selected)
                epd_fill_circle(r.x + r.width - 30, cy, 7, UI_GRAY_BLACK, fb);
            else
                ui_draw_icon(fb, r.x + r.width - 30, cy, 20, UI_ICON_CHEVRON_RIGHT, 0x70);
        }
    }

    const int pages = book_toc_pages(book_toc_visible_count(chapters));
    bool has_prev = page > 0;
    bool has_next = page + 1 < pages;
    toc_pager_icon_button(fb, (EpdRect){36, TOC_PAGER_Y, 86, TOC_PAGER_H}, UI_ICON_PAGER_CHEVRON_FIRST, has_prev);
    toc_pager_icon_button(fb, (EpdRect){134, TOC_PAGER_Y, 98, TOC_PAGER_H}, UI_ICON_CHEVRON_LEFT, has_prev);
    char pos[32];
    snprintf(pos, sizeof(pos), "%d / %d", page + 1, pages);
    toc_ios_pill(fb, (EpdRect){244, TOC_PAGER_Y, 196, TOC_PAGER_H}, pos, toc_px(23, 27, scale_pct), true);
    toc_pager_icon_button(fb, (EpdRect){452, TOC_PAGER_Y, 98, TOC_PAGER_H}, UI_ICON_CHEVRON_RIGHT, has_next);
    toc_pager_icon_button(fb, (EpdRect){562, TOC_PAGER_Y, 86, TOC_PAGER_H}, UI_ICON_PAGER_CHEVRON_LAST, has_next);
}

static void render_edit_action_bar(uint8_t *fb, size_t selected_count, int scale_pct) {
    int btn_px = toc_px(23, 27, scale_pct);
    toc_ios_pill(fb, (EpdRect){TOC_LEFT, TOC_EDIT_BAR_Y, 280, TOC_EDIT_BAR_H}, "全选本页", btn_px, false);
    char label[48];
    snprintf(label, sizeof(label), ui_tr("删除已选 · %u"), (unsigned)selected_count);
    toc_ios_pill(fb, (EpdRect){TOC_LEFT + 296, TOC_EDIT_BAR_Y, 316, TOC_EDIT_BAR_H},
                 label, btn_px, selected_count > 0);
}

static void render_simple_pager(uint8_t *fb, int page, int pages, int scale_pct) {
    bool has_prev = page > 0;
    bool has_next = page + 1 < pages;
    toc_pager_icon_button(fb, (EpdRect){36, TOC_PAGER_Y, 116, TOC_PAGER_H}, UI_ICON_CHEVRON_LEFT, has_prev);
    toc_pager_icon_button(fb, (EpdRect){532, TOC_PAGER_Y, 116, TOC_PAGER_H}, UI_ICON_CHEVRON_RIGHT, has_next);
    char pos[32];
    snprintf(pos, sizeof(pos), "%d / %d", page + 1, pages > 0 ? pages : 1);
    ui_text_title_bold_vc(fb, UI_LOCK_WIDTH / 2, TOC_PAGER_Y + TOC_PAGER_H / 2,
                          toc_px(22, 26, scale_pct), pos, NULL, EPD_DRAW_ALIGN_CENTER);
}

static void render_bookmarks_tab(uint8_t *fb, const book_toc_bookmarks_view_t *bm, int scale_pct) {
    int sub_px = toc_px(20, 24, scale_pct);
    char left_sub[64], right_sub[48] = "";
    if (!bm || bm->read_error) {
        snprintf(left_sub, sizeof(left_sub), "%s", ui_tr("书签读取失败"));
    } else if (bm->edit) {
        snprintf(left_sub, sizeof(left_sub), ui_tr("已选 %u / %u 条"),
                 (unsigned)bm->selected_count, (unsigned)bm->total_count);
        snprintf(right_sub, sizeof(right_sub), "%s", ui_tr("点按条目多选"));
    } else {
        snprintf(left_sub, sizeof(left_sub), ui_tr("共 %u 条书签"), (unsigned)bm->total_count);
        if (bm->total_count > 0) snprintf(right_sub, sizeof(right_sub), "%s", ui_tr("按保存时间倒序"));
    }
    ui_text_fixed_ink_vc(fb, 48, TOC_SUB_Y + TOC_SUB_H / 2, sub_px, left_sub, EPD_DRAW_ALIGN_LEFT, 0x50);
    if (right_sub[0])
        ui_text_fixed_ink_vc(fb, 636, TOC_SUB_Y + TOC_SUB_H / 2, sub_px, right_sub, EPD_DRAW_ALIGN_RIGHT, 0x50);

    if (!bm || bm->read_error) {
        toc_draw_empty_card(fb, UI_ICON_BOOKMARK, "书签读取失败", "", scale_pct);
        return;
    }
    if (!bm->count || !bm->items) {
        toc_draw_empty_card(fb, UI_ICON_BOOKMARK, "还没有保存书签",
                            "阅读时点按底部工具栏“书签”即可保存当前位置", scale_pct);
        return;
    }

    int row_h = bm->edit ? TOC_BM_EDIT_ROW_H : TOC_BM_ROW_H;
    int card_h = bm->count * row_h;
    toc_ios_card(fb, (EpdRect){TOC_LEFT, TOC_CARD_TOP, TOC_WIDTH, card_h}, TOC_CARD_RADIUS, false);

    int title_px = toc_px(24, 29, scale_pct);
    int meta_px = toc_px(19, 23, scale_pct);
    for (int row = 0; row < bm->count; ++row) {
        const book_toc_bookmark_item_t *item = &bm->items[row];
        int y = TOC_CARD_TOP + row * row_h;
        int cy = y + row_h / 2;
        if (row > 0) toc_ios_divider(fb, y, TOC_LEFT + 92, TOC_WIDTH - 116);
        if (item->current)
            ui_fill_round_rect_raw(fb, (EpdRect){TOC_LEFT + 2, y + 22, 6, row_h - 44}, 3, UI_GRAY_BLACK);

        EpdRect badge = {TOC_LEFT + 24, cy - 24, 48, 48};
        ui_fill_round_rect_raw(fb, badge, 14, TOC_IOS_BADGE_FILL);
        ui_draw_icon(fb, badge.x + 24, cy, 24,
                     item->current ? UI_ICON_BOOKMARK_CHECK : UI_ICON_BOOKMARK, UI_GRAY_BLACK);

        char where[48];
        snprintf(where, sizeof(where), ui_tr(item->page ? "第 %u 页" : "章节 %u"),
                 item->page ? item->page : item->chapter);
        int right_limit = TOC_RIGHT - (bm->edit ? 76 : 54);
        int where_w = ui_text_fixed_width_px(meta_px, where);
        if (where_w > 180) where_w = 180;
        int text_x = TOC_LEFT + 90;
        int title_w = right_limit - where_w - 14 - text_x;
        if (title_w < 80) title_w = 80;

        toc_title_styled(fb, (EpdRect){text_x, y + 14, title_w, row_h / 2 - 12},
                         title_px, item->title ? item->title : "", EPD_DRAW_ALIGN_LEFT, item->current);
        ui_text_fixed_ink_vc(fb, right_limit, y + 14 + (row_h / 2 - 12) / 2,
                             meta_px, where, EPD_DRAW_ALIGN_RIGHT, 0x50);

        const char *sub = bm->edit ? (item->selected ? "已选中" : "点按选择")
                                   : (item->current ? "当前阅读位置" : "点按跳转到此处");
        ui_text_fixed_ink_vc(fb, text_x, y + row_h / 2 + (row_h / 2 - 16) / 2,
                             meta_px, ui_tr(sub), EPD_DRAW_ALIGN_LEFT, item->current ? UI_GRAY_BLACK : 0x60);

        if (bm->edit) toc_draw_checkbox(fb, TOC_RIGHT - 39, cy, item->selected);
        else ui_draw_icon(fb, TOC_RIGHT - 30, cy, 22, UI_ICON_CHEVRON_RIGHT, 0x70);
    }

    if (bm->edit) render_edit_action_bar(fb, bm->selected_count, scale_pct);
    render_simple_pager(fb, bm->page, bm->pages, scale_pct);
}

static void render_highlights_tab(uint8_t *fb, const book_toc_highlights_view_t *hl, int scale_pct) {
    int sub_px = toc_px(20, 24, scale_pct);
    char left_sub[64], right_sub[48] = "";
    if (!hl || !hl->available) {
        snprintf(left_sub, sizeof(left_sub), "%s", ui_tr("仅 TF 卡纯文字书籍支持"));
    } else if (hl->edit) {
        snprintf(left_sub, sizeof(left_sub), ui_tr("已选 %u / %u 条"),
                 (unsigned)hl->selected_count, (unsigned)hl->total_count);
        snprintf(right_sub, sizeof(right_sub), "%s", ui_tr("点按条目多选"));
    } else {
        snprintf(left_sub, sizeof(left_sub), ui_tr("共 %u 条划线"), (unsigned)hl->total_count);
        if (hl->total_count > 0) snprintf(right_sub, sizeof(right_sub), "%s", ui_tr("点按直跳正文"));
    }
    ui_text_fixed_ink_vc(fb, 48, TOC_SUB_Y + TOC_SUB_H / 2, sub_px, left_sub, EPD_DRAW_ALIGN_LEFT, 0x50);
    if (right_sub[0])
        ui_text_fixed_ink_vc(fb, 636, TOC_SUB_Y + TOC_SUB_H / 2, sub_px, right_sub, EPD_DRAW_ALIGN_RIGHT, 0x50);

    if (!hl || !hl->available) {
        toc_draw_empty_card(fb, UI_ICON_BOOK_OPEN, "当前书籍不支持划线笔记",
                            "仅 TF 卡中的纯文字书籍支持正文划线与注释保存", scale_pct);
        return;
    }
    if (!hl->count || !hl->items) {
        toc_draw_empty_card(fb, UI_ICON_TEXT_ALIGN_START, "还没有保存划线",
                            "在正文长按拖动即可划线或写注释", scale_pct);
        return;
    }

    int row_h = hl->edit ? TOC_HL_EDIT_ROW_H : TOC_HL_ROW_H;
    int card_h = hl->count * row_h;
    toc_ios_card(fb, (EpdRect){TOC_LEFT, TOC_CARD_TOP, TOC_WIDTH, card_h}, TOC_CARD_RADIUS, false);

    int quote_px = toc_px(23, 27, scale_pct);
    int meta_px = toc_px(19, 22, scale_pct);
    for (int row = 0; row < hl->count; ++row) {
        const book_toc_highlight_item_t *item = &hl->items[row];
        int y = TOC_CARD_TOP + row * row_h;
        int cy = y + row_h / 2;
        bool has_note = item->note && item->note[0];

        if (row > 0) toc_ios_divider(fb, y, TOC_LEFT + 24, TOC_WIDTH - 48);
        ui_fill_round_rect_raw(fb, (EpdRect){TOC_LEFT + 24, y + 22, 4, row_h - 44},
                               2, has_note ? UI_GRAY_BLACK : 0x80);

        int text_x = TOC_LEFT + 44;
        int text_w = (TOC_RIGHT - (hl->edit ? 76 : 54)) - text_x;
        if (text_w < 120) text_w = 120;

        toc_draw_quote_two_lines(fb, (EpdRect){text_x, y + 16, text_w, row_h - 66}, quote_px, item->quote);

        char meta[160] = "";
        if (has_note) {
            char clean_note[144];
            one_line(clean_note, sizeof(clean_note), item->note);
            snprintf(meta, sizeof(meta), "%s：%s", ui_tr("注释"), clean_note);
        } else if (item->chapter_title && item->chapter_title[0]) {
            one_line(meta, sizeof(meta), item->chapter_title);
        } else {
            snprintf(meta, sizeof(meta), ui_tr("第 %u 章"), item->chapter + 1u);
        }
        fit_line(meta, meta_px, text_w);
        ui_text_fixed_ink_vc(fb, text_x, y + row_h - 28, meta_px, meta,
                             EPD_DRAW_ALIGN_LEFT, has_note ? 0x20 : 0x50);

        if (hl->edit) toc_draw_checkbox(fb, TOC_RIGHT - 39, cy, item->selected);
        else ui_draw_icon(fb, TOC_RIGHT - 30, cy, 22, UI_ICON_CHEVRON_RIGHT, 0x70);
    }

    if (hl->edit) render_edit_action_bar(fb, hl->selected_count, scale_pct);
    render_simple_pager(fb, hl->page, hl->pages, scale_pct);
}

/* ---- 顶层渲染入口 / Top-Level Render Entry Points ---- */

void book_toc_render_view(uint8_t *fb, const char *book_title, book_toc_tab_t tab,
                          int font_scale_pct, size_t chapters, size_t current,
                          int chapter_page, unsigned reading_percent, const char *message,
                          const book_toc_bookmarks_view_t *bookmarks,
                          const book_toc_highlights_view_t *highlights) {
    (void)toc_title;
    int scale = toc_clamp_scale(font_scale_pct);
    ui_clear_page(fb);
    ui_fill_rect_fast((EpdRect){0, 0, UI_LOCK_WIDTH, UI_LOCK_HEIGHT}, UI_GRAY_WHITE, fb);
    ui_nav_status(fb);
    ui_nav_back(fb, TOC_LEFT, 79);

    char title[160];
    one_line(title, sizeof(title), book_title ? book_title : "");
    if (!title[0]) snprintf(title, sizeof(title), "%s", ui_tr("当前书籍"));
    toc_title_styled(fb, (EpdRect){136, 88, 376, 52}, toc_px(29, 34, scale),
                     title, EPD_DRAW_ALIGN_CENTER, true);

    EpdRect right_btn = {TOC_RIGHT_BTN_X, TOC_RIGHT_BTN_Y, TOC_RIGHT_BTN_W, TOC_RIGHT_BTN_H};
    int btn_px = toc_px(22, 26, scale);
    if (tab == BOOK_TOC_TAB_CHAPTERS) {
        char pct[24];
        snprintf(pct, sizeof(pct), "%u%%", reading_percent > 100 ? 100u : reading_percent);
        ui_fill_round_rect_raw(fb, right_btn, 26, UI_GRAY_WHITE);
        ui_draw_round_rect_raw(fb, right_btn, 26, TOC_IOS_CARD_EDGE);
        ui_draw_round_rect_raw(fb, ui_inset_rect(right_btn, 1), 25, 0xB0);
        int cy = right_btn.y + right_btn.height / 2;
        ui_text_title_bold_vc(fb, right_btn.x + right_btn.width / 2 - 10, cy, btn_px, pct,
                              NULL, EPD_DRAW_ALIGN_CENTER);
        ui_draw_icon(fb, right_btn.x + right_btn.width - 22, cy, 18, UI_ICON_CHEVRON_RIGHT, 0x40);
    } else if (tab == BOOK_TOC_TAB_BOOKMARKS && bookmarks && !bookmarks->read_error && bookmarks->total_count > 0) {
        toc_ios_pill(fb, right_btn, bookmarks->edit ? "完成" : "管理", btn_px, bookmarks->edit);
    } else if (tab == BOOK_TOC_TAB_HIGHLIGHTS && highlights && highlights->available && highlights->total_count > 0) {
        toc_ios_pill(fb, right_btn, highlights->edit ? "完成" : "管理", btn_px, highlights->edit);
    }

    toc_draw_segmented_bar(fb, tab, scale);

    if (tab == BOOK_TOC_TAB_CHAPTERS) {
        render_chapters_tab(fb, chapters, current, chapter_page, reading_percent, message, scale);
    } else if (tab == BOOK_TOC_TAB_BOOKMARKS) {
        render_bookmarks_tab(fb, bookmarks, scale);
    } else {
        render_highlights_tab(fb, highlights, scale);
    }

    toc_draw_page_dots(fb, tab);

    if (tab == BOOK_TOC_TAB_BOOKMARKS && bookmarks && bookmarks->confirm) {
        book_toc_render_delete_confirm(fb, BOOK_TOC_TAB_BOOKMARKS, bookmarks->selected_count, bookmarks->delete_error);
    } else if (tab == BOOK_TOC_TAB_HIGHLIGHTS && highlights && highlights->confirm) {
        book_toc_render_delete_confirm(fb, BOOK_TOC_TAB_HIGHLIGHTS, highlights->selected_count, highlights->delete_error);
    }
}

void book_toc_render(uint8_t *fb, const char *book_title, size_t chapters,
                     size_t current, int page, unsigned reading_percent,
                     const char *message) {
    book_toc_render_view(fb, book_title, BOOK_TOC_TAB_CHAPTERS, TOC_FONT_SCALE_MIN,
                         chapters, current, page, reading_percent, message, NULL, NULL);
}

/* ---- 统一纯白 iOS 弹窗 / Unified Minimalist White iOS Modals ---- */

static void toc_stepper(uint8_t *fb, EpdRect rect, const char *symbol) {
    ui_fill_round_rect_raw(fb, rect, 16, UI_GRAY_WHITE);
    ui_draw_round_rect_raw(fb, rect, 16, TOC_IOS_CARD_EDGE);
    ui_draw_round_rect_raw(fb, ui_inset_rect(rect, 1), 15, 0xB0);
    ui_text_fixed_vc(fb, rect.x + rect.width / 2, rect.y + rect.height / 2, 30, symbol,
                     EPD_DRAW_ALIGN_CENTER, false);
}

void book_toc_render_jump(uint8_t *fb, book_toc_jump_mode_t mode,
                          size_t chapters, int percent,
                          const char *preview_label, const char *preview_title) {
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    EpdRect card = book_toc_jump_modal_rect();
    toc_ios_card(fb, card, TOC_CARD_RADIUS, true);

    ui_text_title_bold_vc(fb, UI_LOCK_WIDTH / 2, 396, 30,
                          ui_tr(mode == BOOK_TOC_JUMP_MODE_PROGRESS ? "跳到阅读进度" : "跳到目录位置"),
                          NULL, EPD_DRAW_ALIGN_CENTER);
    ui_text_fixed_ink_vc(fb, UI_LOCK_WIDTH / 2, 444, 21,
                         ui_tr("拖动或微调百分比，先预览目标位置"), EPD_DRAW_ALIGN_CENTER, 0x50);

    toc_stepper(fb, (EpdRect){92, 488, 72, 58}, "−");
    toc_stepper(fb, (EpdRect){520, 488, 72, 58}, "+");
    char value[24];
    snprintf(value, sizeof(value), "%d%%", percent);
    ui_text_title_bold_vc(fb, UI_LOCK_WIDTH / 2, 517, 52, value, NULL, EPD_DRAW_ALIGN_CENTER);

    ui_fill_round_rect_raw(fb, (EpdRect){92, 608, 500, 8}, 4, TOC_IOS_TRACK_FILL);
    int width = 500 * percent / 100;
    if (width > 0) ui_fill_round_rect_raw(fb, (EpdRect){92, 608, width, 8}, 4, 0x20);
    int knob = 92 + width;
    epd_fill_circle(knob, 612, 22, UI_GRAY_WHITE, fb);
    epd_draw_circle(knob, 612, 22, UI_GRAY_BLACK, fb);
    epd_draw_circle(knob, 612, 21, 0x40, fb);

    static const char *const ticks[] = {"0%", "25%", "50%", "75%", "100%"};
    for (int i = 0; i < 5; ++i)
        ui_text_fixed_ink_vc(fb, 92 + i * 125, 662, 20, ticks[i], EPD_DRAW_ALIGN_CENTER, 0x50);

    EpdRect target_card = {74, 706, 536, 92};
    ui_fill_round_rect_raw(fb, target_card, 18, UI_GRAY_WHITE);
    ui_draw_round_rect_raw(fb, target_card, 18, TOC_IOS_DIVIDER);
    if (mode == BOOK_TOC_JUMP_MODE_PROGRESS) {
        char head[160];
        one_line(head, sizeof(head), preview_label && *preview_label ? preview_label : ui_tr("目标位置"));
        fit_line(head, 20, 492);
        ui_text_fixed_ink_vc(fb, 96, 732, 20, head, EPD_DRAW_ALIGN_LEFT, 0x50);
        char summary[160];
        one_line(summary, sizeof(summary), preview_title ? preview_title : "");
        if (!summary[0]) snprintf(summary, sizeof(summary), ui_tr("第 %u 节"), 1u);
        toc_title_styled(fb, (EpdRect){96, 750, 492, 36}, 24, summary, EPD_DRAW_ALIGN_LEFT, true);
    } else {
        ui_text_fixed_ink_vc(fb, 96, 732, 20, ui_tr("目标位置"), EPD_DRAW_ALIGN_LEFT, 0x50);
        int pages = book_toc_pages(chapters);
        int target = book_toc_page_from_percent(percent, pages);
        size_t first = (size_t)target * BOOK_TOC_ROWS + 1;
        size_t last = first + BOOK_TOC_ROWS - 1;
        if (last > chapters) last = chapters;
        char summary[160];
        if (chapters)
            snprintf(summary, sizeof(summary), ui_tr("约第 %d / %d 页 · 第 %u～%u 节"),
                     target + 1, pages, (unsigned)first, (unsigned)last);
        else
            snprintf(summary, sizeof(summary), "%s", ui_tr("这本书没有可用目录"));
        fit_line(summary, 24, 492);
        ui_text_title_bold_vc(fb, 96, 768, 24, summary, NULL, EPD_DRAW_ALIGN_LEFT);
    }

    toc_ios_pill(fb, (EpdRect){74, 822, 258, 60}, "取消", 25, false);
    toc_ios_pill(fb, (EpdRect){352, 822, 258, 60}, "确认跳转", 25, true);
}

void book_toc_render_delete_confirm(uint8_t *fb, book_toc_tab_t tab,
                                    size_t selected_count, bool delete_error) {
    EpdRect card = book_toc_confirm_modal_rect();
    toc_ios_card(fb, card, TOC_CARD_RADIUS, true);

    char title[96];
    if (delete_error) {
        snprintf(title, sizeof(title), "%s", ui_tr("删除失败，请重试"));
    } else if (tab == BOOK_TOC_TAB_BOOKMARKS) {
        snprintf(title, sizeof(title), ui_tr("删除选中的 %u 条书签？"), (unsigned)selected_count);
    } else {
        snprintf(title, sizeof(title), ui_tr("删除选中的 %u 条划线？"), (unsigned)selected_count);
    }
    const char *sub = tab == BOOK_TOC_TAB_BOOKMARKS
        ? ui_tr("只删除书签，不影响阅读进度")
        : ui_tr("删除后关联注释将一并清除，且无法恢复");

    ui_text_title_bold_vc(fb, UI_LOCK_WIDTH / 2, 524, 28, title, NULL, EPD_DRAW_ALIGN_CENTER);
    ui_text_fixed_ink_vc(fb, UI_LOCK_WIDTH / 2, 576, 20, sub, EPD_DRAW_ALIGN_CENTER, 0x50);
    toc_ios_pill(fb, (EpdRect){80, 640, 252, 60}, "取消", 25, false);
    toc_ios_pill(fb, (EpdRect){352, 640, 252, 60}, "确认删除", 25, true);
}
