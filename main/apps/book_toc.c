/* SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：目录只呈现章节导航，和书架列表、旧示例菜单完全分离。
 * English: The directory only navigates chapters and shares no shelf or demo-menu rendering.
 * 用户修复：书名与章名统一使用当前系统字体的标题路径；原生字号、整行字体来源和灰阶抗锯齿保持一致，不放大补充点阵。
 * User fix: book/chapter names share the active system title path with native sizes, stable whole-line font selection and gray antialiasing, without enlarged bitmap supplements.
 * 用户2026-11-27修订：目录页与跳转弹窗改用纯白卡片，当前章节改为加粗黑框加右侧实心黑圆点（移除灰底与「当前」字样以减轻正文残影）；底栏升级为全书阅读进度百分比跳转入口，分页栏中间页码胶囊保留目录跳页入口。
 * User revision 2026-11-27: use pure-white cards throughout TOC and its jump modal, highlight the active chapter with a thicker black border and right-side solid black dot instead of a gray fill or text badge to reduce body-text ghosting, upgrade the footer bar to whole-book reading progress jump, and retain TOC-page jump on the center page pill.
 * 冻结：折叠只改显示映射；点击缩进箭头不能跳正文，现行白底与选中态保持。原因：浏览结构不能移动阅读进度。
 * Frozen: Collapse changes row projection only; tapping its arrow never moves reading position. Retain white cards and selection styling so structural browsing does not move progress.
 */
#include "../ui/ui_locale.h"
#include "book_toc.h"
#include "../reader_engine/re_toc.h"

#include <stdio.h>
#include <string.h>
#include "book_source.h"
#include "ui_kit.h"
#include "ui_nav.h"

enum { TOC_LEFT = 36, TOC_RIGHT = 648, TOC_ROW_TOP = 252,
       TOC_ROW_STEP = 108, TOC_ROW_HEIGHT = 94 };

int book_toc_pages(size_t chapters) {
    return chapters ? (int)(1 + (chapters - 1) / BOOK_TOC_ROWS) : 1;
}

static re_toc_view_t toc_view;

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
    return (EpdRect){TOC_LEFT, TOC_ROW_TOP + row * TOC_ROW_STEP,
                     TOC_RIGHT - TOC_LEFT, TOC_ROW_HEIGHT};
}

// 把 EPUB/TXT 中的换行、制表符和控制符收敛为一个空格，防止绘制越过本行。
// Collapse line breaks, tabs and controls from EPUB/TXT to one space so glyphs stay in one row.
static void one_line(char *dst, size_t cap, const char *src) {
    if (!cap) return;
    size_t out = 0;
    bool gap = false;
    for (const unsigned char *p = (const unsigned char *)src; *p && out + 1 < cap;) {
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
        // Cut a little more before adding the ellipsis so its glyph cannot cross the status area.
        // 添加省略号前预留字形宽度，避免跨过右侧当前章节标记。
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

int book_toc_hit(uint16_t x, uint16_t y, int page, size_t chapters) {
    if (x < 100 && y >= 76 && y < 151) return BOOK_TOC_BACK;
    if (y >= 1018 && y < 1086) {
        if (x >= 36 && x < 136) return BOOK_TOC_SKIP_PREV;
        if (x >= 146 && x < 258) return BOOK_TOC_PREV;
        if (x >= 268 && x < 416) return BOOK_TOC_PAGE_JUMP;
        if (x >= 426 && x < 538) return BOOK_TOC_NEXT;
        if (x >= 548 && x < 648) return BOOK_TOC_SKIP_NEXT;
    }
    if (x >= 36 && x < 648 && y >= 1100 && y < 1174) return BOOK_TOC_JUMP;
    size_t indices[BOOK_TOC_ROWS];
    size_t n = toc_page_entries(page, chapters, indices);
    for (size_t row = 0; row < n; ++row) {
        size_t index = indices[row];
        EpdRect box = book_toc_row_rect((int)row);
        if (!ui_rect_hit(box, x, y)) continue;
        if (toc_parent(chapters, index) && (book_navigation_chapter(index) == SIZE_MAX ||
                x < box.x + toc_indent(index) + 50)) return BOOK_TOC_TOGGLE_BASE - (int)index;
        return (int)index;
    }
    return -1;
}

int book_toc_jump_hit(uint16_t x, uint16_t y) {
    if (x >= 92 && x < 164 && y >= 514 && y < 574) return BOOK_TOC_JUMP_DEC;
    if (x >= 520 && x < 592 && y >= 514 && y < 574) return BOOK_TOC_JUMP_INC;
    if (x >= 75 && x < 330 && y >= 850 && y < 907) return BOOK_TOC_JUMP_CANCEL;
    if (x >= 354 && x < 609 && y >= 850 && y < 907) return BOOK_TOC_JUMP_CONFIRM;
    if (x >= 75 && x < 609 && y >= 600 && y < 711) return BOOK_TOC_JUMP_TRACK;
    return -1;
}

int book_toc_jump_percent(uint16_t x) {
    if (x <= 92) return 0;
    if (x >= 592) return 100;
    return ((int)x - 92) * 100 / 500;
}

int book_toc_page_from_percent(int percent, int pages) {
    if (pages <= 1 || percent <= 0) return 0;
    if (percent >= 100) return pages - 1;
    int page = (percent * pages + 99) / 100 - 1;
    return page < pages ? page : pages - 1;
}

// 白色卡片靠清晰深色轮廓分层；选中态加粗一圈内框，不铺灰底以减轻正文残影。
// White cards rely on crisp dark outlines; selected cards add one inner stroke instead of a gray fill to avoid body ghosting.
static void toc_border(uint8_t *fb, EpdRect rect, int radius, bool selected) {
    uint8_t gray = selected ? 0x38 : 0x60;
    ui_draw_round_rect(fb, rect, radius, gray);
    ui_draw_round_rect(fb, (EpdRect){rect.x + 1, rect.y + 1, rect.width - 2, rect.height - 2},
                       radius - 1, gray);
    if (selected && rect.width > 4 && rect.height > 4 && radius > 2)
        ui_draw_round_rect(fb, (EpdRect){rect.x + 2, rect.y + 2, rect.width - 4, rect.height - 4},
                           radius - 2, gray);
}

static void toc_pill(uint8_t *fb, EpdRect rect, const char *text, int px, bool selected) {
    ui_fill_round_rect(fb, rect, 20, UI_GRAY_WHITE);
    toc_border(fb, rect, 20, selected);
    char label[160];
    one_line(label, sizeof(label), text);
    fit_line(label, px, rect.width - 16);
    ui_text_box(fb, ui_inset_rect(rect, 8), px, label, EPD_DRAW_ALIGN_CENTER, false);
}

static void toc_draw_disclosure(uint8_t *fb, int x, int y, bool closed) {
    for (int i = 0; i < 7; ++i) {
        int span = 13 - 2 * i;
        EpdRect r = closed ? (EpdRect){x + i, y - span / 2, 1, span} :
                             (EpdRect){x - span / 2, y + i - 3, span, 1};
        ui_fill_rect_fast(r, UI_GRAY_BLACK, fb);
    }
}

void book_toc_render(uint8_t *fb, const char *book_title, size_t chapters,
                     size_t current, int page, unsigned reading_percent,
                     const char *message) {
    ui_clear_page(fb);
    ui_fill_rect_fast((EpdRect){0, 0, UI_LOCK_WIDTH, UI_LOCK_HEIGHT}, UI_GRAY_WHITE, fb);
    ui_nav_status(fb);
    ui_nav_back(fb, TOC_LEFT, 79);
    ui_text_box(fb, (EpdRect){120, 79, 444, 72}, 34, "目录", EPD_DRAW_ALIGN_CENTER, false);

    char title[160];
    one_line(title, sizeof(title), book_title ? book_title : "");
    if (!title[0]) strcpy(title, ui_tr("当前书籍"));
    toc_title(fb, (EpdRect){TOC_LEFT, 160, 420, 48}, 23, title, UI_GRAY_WHITE);
    char total[48];
    snprintf(total, sizeof(total), ui_tr("%u 节"), (unsigned)chapters);
    ui_text_box(fb, (EpdRect){482, 160, 166, 48}, 23, total, EPD_DRAW_ALIGN_RIGHT, false);
    ui_fill_rect_fast((EpdRect){TOC_LEFT, 213, TOC_RIGHT - TOC_LEFT, 2}, UI_GRAY_BLACK, fb);

    if (message && *message) {
        char info[160]; one_line(info, sizeof(info), message); fit_line(info, ui_text_effective_px(23), 540);
        ui_text_box(fb, (EpdRect){72, 408, 540, 72}, 23, info, EPD_DRAW_ALIGN_CENTER, false);
    } else if (!chapters) {
        ui_text_box(fb, (EpdRect){72, 408, 540, 72}, 25, "这本书没有可用目录", EPD_DRAW_ALIGN_CENTER, false);
    } else {
        size_t indices[BOOK_TOC_ROWS];
        size_t n = toc_page_entries(page, chapters, indices);
        for (size_t row = 0; row < n; ++row) {
            size_t index = indices[row];
            size_t source_index = book_navigation_chapter(index);
            EpdRect r = book_toc_row_rect((int)row);
            int indent = toc_indent(index);
            bool parent = toc_parent(chapters, index);
            bool selected = index == current;
            ui_fill_round_rect(fb, r, 20, UI_GRAY_WHITE);
            toc_border(fb, r, 20, selected);
            char number[16]; snprintf(number, sizeof(number), "%02u", (unsigned)index + 1);
            if (parent) toc_draw_disclosure(fb, r.x + indent + 20, r.y + r.height / 2,
                                            re_toc_view_closed(&toc_view, index));
            ui_text_box(fb, (EpdRect){r.x + indent + (parent ? 48 : 14), r.y + 11, 49, 72},
                        21, number, EPD_DRAW_ALIGN_LEFT, false);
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
            int inset = indent + (parent ? 105 : 79);
            toc_title(fb, (EpdRect){r.x + inset, r.y + 9, (selected ? 547 : 574) - inset, 76}, 30, label,
                      UI_GRAY_WHITE);
            if (selected)
                epd_fill_circle(r.x + r.width - 34, r.y + r.height / 2, 8, UI_GRAY_BLACK, fb);
        }
    }
    const int pages = book_toc_pages(book_toc_visible_count(chapters));
    toc_pill(fb, (EpdRect){36, 1018, 100, 68}, "« 10页", 24, false);
    toc_pill(fb, (EpdRect){146, 1018, 112, 68}, "‹ 上页", 26, false);
    char position[32]; snprintf(position, sizeof(position), "%02d / %02d", page + 1, pages);
    toc_pill(fb, (EpdRect){268, 1018, 148, 68}, position, 25, true);
    toc_pill(fb, (EpdRect){426, 1018, 112, 68}, "下页 ›", 26, false);
    toc_pill(fb, (EpdRect){548, 1018, 100, 68}, "10页 »", 24, false);
    EpdRect jump = {36, 1100, 612, 74};
    ui_fill_round_rect(fb, jump, 21, UI_GRAY_WHITE);
    toc_border(fb, jump, 21, false);
    ui_text_box(fb, (EpdRect){58, 1109, 388, 56}, 28, "进度跳转", EPD_DRAW_ALIGN_LEFT, false);
    unsigned pct = reading_percent > 100 ? 100 : reading_percent;
    char percent[24];
    snprintf(percent, sizeof(percent), "%u%%  ›", pct);
    ui_text_box(fb, (EpdRect){468, 1109, 158, 56}, 28, percent, EPD_DRAW_ALIGN_RIGHT, false);
}

static void toc_stepper(uint8_t *fb, EpdRect rect, const char *symbol) {
    ui_fill_round_rect(fb, rect, 16, UI_GRAY_WHITE);
    toc_border(fb, rect, 16, false);
    ui_text_box(fb, ui_inset_rect(rect, 6), 30, symbol, EPD_DRAW_ALIGN_CENTER, false);
}

void book_toc_render_jump(uint8_t *fb, book_toc_jump_mode_t mode,
                          size_t chapters, int percent,
                          const char *preview_label, const char *preview_title) {
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    EpdRect card = {44, 356, 596, 572};
    ui_fill_round_rect(fb, card, 30, UI_GRAY_WHITE);
    toc_border(fb, card, 30, true);
    ui_text_box(fb, (EpdRect){(342) - 250, 393, 500, 44}, 32,
                mode == BOOK_TOC_JUMP_MODE_PROGRESS ? "跳到阅读进度" : "跳到目录位置",
                EPD_DRAW_ALIGN_CENTER, false);
    ui_text_box(fb, (EpdRect){(342) - 250, 450, 500, 44}, 24, "选择百分比，先预览目标位置",
                EPD_DRAW_ALIGN_CENTER, false);
    toc_stepper(fb, (EpdRect){92, 514, 72, 60}, "−");
    toc_stepper(fb, (EpdRect){520, 514, 72, 60}, "+");
    char value[24]; snprintf(value, sizeof(value), "%d%%", percent);
    ui_text_fixed(fb, 342, 515, 55, value, EPD_DRAW_ALIGN_CENTER, false);
    ui_fill_round_rect(fb, (EpdRect){92, 637, 500, 8}, 4, 0x80);
    int width = 500 * percent / 100;
    if (width) ui_fill_round_rect(fb, (EpdRect){92, 637, width, 8}, 4, 0x40);
    int knob = 92 + width;
    epd_fill_circle(knob, 641, 25, UI_GRAY_WHITE, fb);
    epd_draw_circle(knob, 641, 25, UI_GRAY_BLACK, fb);
    static const char *ticks[] = {"0", "25", "50", "75", "100%"};
    for (int i = 0; i < 5; ++i)
        ui_text_box(fb, (EpdRect){(92 + i * 125) - 250, 678, 500, 44}, 24, ticks[i], EPD_DRAW_ALIGN_CENTER, false);
    EpdRect target_card = {75, 740, 534, 84};
    ui_fill_round_rect(fb, target_card, 19, UI_GRAY_WHITE);
    toc_border(fb, target_card, 19, false);
    if (mode == BOOK_TOC_JUMP_MODE_PROGRESS) {
        char head[160];
        one_line(head, sizeof(head), preview_label && *preview_label ? preview_label : ui_tr("目标位置"));
        fit_line(head, ui_text_effective_px(23), 486);
        ui_text_box(fb, (EpdRect){99, 747, 486, 30}, 23, head, EPD_DRAW_ALIGN_LEFT, false);
        char summary[160];
        one_line(summary, sizeof(summary), preview_title ? preview_title : "");
        if (!summary[0]) snprintf(summary, sizeof(summary), ui_tr("第 %u 节"), 1u);
        toc_title(fb, (EpdRect){99, 783, 486, 34}, 25, summary, UI_GRAY_WHITE);
    } else {
        ui_text_box(fb, (EpdRect){99, 747, 486, 30}, 23, "目标位置", EPD_DRAW_ALIGN_LEFT, false);
        int pages = book_toc_pages(chapters);
        int target = book_toc_page_from_percent(percent, pages);
        size_t first = (size_t)target * BOOK_TOC_ROWS + 1;
        size_t last = first + BOOK_TOC_ROWS - 1;
        if (last > chapters) last = chapters;
        char summary[160];
        if (chapters)
            snprintf(summary, sizeof(summary), ui_tr("约第 %d / %d 页 · 第 %u～%u 节"),
                     target + 1, pages, (unsigned)first, (unsigned)last);
        else snprintf(summary, sizeof(summary), ui_tr("这本书没有可用目录"));
        fit_line(summary, 25, 486);
        ui_text_box(fb, (EpdRect){99, 783, 486, 34}, 25, summary, EPD_DRAW_ALIGN_LEFT, false);
    }
    toc_pill(fb, (EpdRect){75, 850, 255, 57}, "取消", 26, false);
    ui_fill_round_rect(fb, (EpdRect){354, 850, 255, 57}, 20, 0x40);
    ui_text_box(fb, (EpdRect){362, 858, 239, 41}, 26, "跳转", EPD_DRAW_ALIGN_CENTER, true);
}
