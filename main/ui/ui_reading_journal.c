/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * 中文：阅读统计纯绘制实现（瑞士极简编辑风 4bpp 灰阶图表、首页卡片、月历、多维图表、书单及单书统计详情）；
 *       不读卡、不分配动态内存、不保存状态。
 * English: Pure Swiss-editorial 4bpp reading-stats renderer (Home widget, Calendar, Charts, Books and Book Detail);
 *          performs zero storage IO, heap allocation or state mutations.
 */
#include "../ui/ui_locale.h"
#include "ui_reading_journal.h"
#include "ui_kit.h"
#include "ui_nav_layout.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

/* ---- 4bpp 真机墨水屏高对比调色板 / Real E-Ink Calibrated 4bpp Ink Palette ---- */

enum {
    INK_BLACK    = 0x00, ///< 全部可读文字统一纯黑（确保实屏锐利） / Pure black for all readable text
    INK_CHARCOAL = 0x00, ///< 次级标题纯黑 / Pure black secondary headings
    INK_SLATE    = 0x00, ///< 副文案统一纯黑（实屏绝不发虚） / Pure black for secondary copy
    INK_MID      = 0x00, ///< 刻度、星期与说明文字纯黑 / Pure black for captions & axes
    INK_MUTED    = 0x66, ///< 仅用于禁用项、弱图标与均线 / Disabled items, subtle icons & avg line only
    INK_RULE     = 0x66, ///< 清晰分隔线、边框与空热力框 / Crisp hairlines, borders & empty cells
    INK_TRACK    = 0xBB, ///< 进度条浅轨与虚线网格 / Progress track & soft dashed grid
    INK_TINT     = 0xFF, ///< 卡片纯白纸底 / Clean paper white card surface
    INK_WHITE    = 0xFF, ///< 纯白纸底 / Paper white
};

static const char *const k_week_full[7] = {"周一", "周二", "周三", "周四", "周五", "周六", "周日"};
static const char *const k_week_short[7] = {"一", "二", "三", "四", "五", "六", "日"};

/* ---- 基础纯绘制原语 / Low-level pure 4bpp drawing primitives ---- */

static inline void fill_rect(uint8_t *fb, int x, int y, int w, int h, uint8_t gray) {
    if (w <= 0 || h <= 0) return;
    ui_fill_rect_fast((EpdRect){x, y, w, h}, gray, fb);
}

static inline void plot_px(uint8_t *fb, int x, int y, uint8_t gray) {
    if (x < 0 || x >= UI_LOCK_WIDTH || y < 0 || y >= UI_LOCK_HEIGHT) return;
    epd_draw_pixel(x, y, gray, fb);
}

static void blend_px(uint8_t *fb, int x, int y, uint8_t ink, float alpha) {
    if (alpha <= 0.01f || x < 0 || x >= UI_LOCK_WIDTH || y < 0 || y >= UI_LOCK_HEIGHT) return;
    if (alpha >= 0.99f) {
        epd_draw_pixel(x, y, ink, fb);
        return;
    }
    int bg = (int)ui_read_pixel(fb, x, y) * 17;
    int out = (int)lroundf((float)bg * (1.0f - alpha) + (float)ink * alpha);
    if (out < 0) out = 0;
    if (out > 255) out = 255;
    epd_draw_pixel(x, y, (uint8_t)out, fb);
}

static void draw_dashed_hline(uint8_t *fb, int x0, int x1, int y, uint8_t gray, int dash, int gap) {
    for (int x = x0; x < x1; x += dash + gap) {
        int w = x + dash <= x1 ? dash : x1 - x;
        fill_rect(fb, x, y, w, 1, gray);
    }
}

static void draw_aa_circle(uint8_t *fb, float cx, float cy, float r, uint8_t gray) {
    int x0 = (int)floorf(cx - r - 1.5f), x1 = (int)ceilf(cx + r + 1.5f);
    int y0 = (int)floorf(cy - r - 1.5f), y1 = (int)ceilf(cy + r + 1.5f);
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            float d = hypotf((float)x + 0.5f - cx, (float)y + 0.5f - cy);
            float cov = r + 0.5f - d;
            if (cov > 0.0f) blend_px(fb, x, y, gray, cov > 1.0f ? 1.0f : cov);
        }
    }
}

static void draw_aa_segment(uint8_t *fb, float x0, float y0, float x1, float y1, float half_w, uint8_t gray) {
    float dx = x1 - x0, dy = y1 - y0;
    float len2 = dx * dx + dy * dy;
    if (len2 < 0.0001f) {
        draw_aa_circle(fb, x0, y0, half_w, gray);
        return;
    }
    float pad = half_w + 1.5f;
    int minx = (int)floorf((x0 < x1 ? x0 : x1) - pad);
    int maxx = (int)ceilf((x0 > x1 ? x0 : x1) + pad);
    int miny = (int)floorf((y0 < y1 ? y0 : y1) - pad);
    int maxy = (int)ceilf((y0 > y1 ? y0 : y1) + pad);
    for (int y = miny; y <= maxy; ++y) {
        for (int x = minx; x <= maxx; ++x) {
            float px = (float)x + 0.5f - x0;
            float py = (float)y + 0.5f - y0;
            float t = (px * dx + py * dy) / len2;
            if (t < 0.0f) t = 0.0f;
            else if (t > 1.0f) t = 1.0f;
            float dist = hypotf(px - t * dx, py - t * dy);
            float cov = half_w + 0.5f - dist;
            if (cov > 0.0f) blend_px(fb, x, y, gray, cov > 1.0f ? 1.0f : cov);
        }
    }
}

static void draw_top_rounded_bar(uint8_t *fb, int x, int y, int w, int h, int r, uint8_t gray) {
    if (w <= 0 || h <= 0) return;
    if (r > w / 2) r = w / 2;
    if (r > h) r = h;
    if (r <= 1) {
        fill_rect(fb, x, y, w, h, gray);
        return;
    }
    ui_fill_round_rect_raw(fb, (EpdRect){x, y, w, h}, r, gray);
    // 填平底角使柱底紧贴基线。/ Square off bottom corners so bars sit flush on the baseline.
    if (h > r) fill_rect(fb, x, y + h - r, w, r, gray);
}

static void remap_text_ink(uint8_t *fb, int x, int y, int px, const char *shown,
                           enum EpdFontFlags align, uint8_t ink_gray, uint8_t bg_gray) {
    if (ink_gray <= 0x10u || ink_gray >= 0xF0u) return;
    int w = ui_text_fixed_width_px(px, shown);
    if (w <= 0) return;
    int left = x;
    if (align == EPD_DRAW_ALIGN_CENTER) left -= w / 2;
    else if (align == EPD_DRAW_ALIGN_RIGHT) left -= w;
    int x0 = left - 2, x1 = left + w + 2;
    int y0 = y - (px * 3) / 4 - 2, y1 = y + (px * 3) / 4 + 2;
    if (x0 < 0) x0 = 0;
    if (x1 > UI_LOCK_WIDTH) x1 = UI_LOCK_WIDTH;
    if (y0 < 0) y0 = 0;
    if (y1 > UI_LOCK_HEIGHT) y1 = UI_LOCK_HEIGHT;
    unsigned ink_n = (ink_gray + 8u) / 17u;
    unsigned bg_n = (bg_gray + 8u) / 17u;
    if (bg_n <= ink_n) return;
    for (int py = y0; py < y1; ++py) {
        for (int px_i = x0; px_i < x1; ++px_i) {
            unsigned s = ui_read_pixel(fb, px_i, py);
            if (s < bg_n) {
                unsigned mapped = ink_n + (s * (bg_n - ink_n) + bg_n / 2u) / bg_n;
                if (mapped > bg_n) mapped = bg_n;
                epd_draw_pixel(px_i, py, (uint8_t)(mapped * 17u), fb);
            }
        }
    }
}

static void text_ink_on(uint8_t *fb, int x, int y, int px, const char *s,
                        enum EpdFontFlags align, uint8_t gray, uint8_t bg) {
    if (!s || !*s) return;
    const char *shown = ui_tr(s);
    if (gray == INK_WHITE) {
        ui_text_fixed_vc(fb, x, y, px, shown, align, true);
    } else {
        ui_text_fixed_vc(fb, x, y, px, shown, align, false);
        if (gray > 0x10u && gray < 0xF0u)
            remap_text_ink(fb, x, y, px, shown, align, gray, bg);
    }
}

static void text_ink(uint8_t *fb, int x, int y, int px, const char *s, enum EpdFontFlags align, uint8_t gray) {
    text_ink_on(fb, x, y, px, s, align, gray, INK_WHITE);
}

static void fitted_ink(uint8_t *fb, int x, int y, int px, const char *s, int max_w,
                       enum EpdFontFlags align, uint8_t gray) {
    if (!s || !*s) return;
    const char *shown = ui_tr(s);
    while (px > 14 && ui_text_fixed_width_px(px, shown) > max_w) --px;
    text_ink_on(fb, x, y, px, shown, align, gray, INK_WHITE);
}

static void fitted_ink_on(uint8_t *fb, int x, int y, int px, const char *s, int max_w,
                          enum EpdFontFlags align, uint8_t gray, uint8_t bg) {
    if (!s || !*s) return;
    const char *shown = ui_tr(s);
    while (px > 14 && ui_text_fixed_width_px(px, shown) > max_w) --px;
    text_ink_on(fb, x, y, px, shown, align, gray, bg);
}

static void ellipsize_raw(uint8_t *fb, int x, int y, int px, const char *value, int max_w, uint8_t gray) {
    if (!value || !*value) return;
    char buf[160];
    snprintf(buf, sizeof(buf), "%s", value);
    bool clipped = false;
    int dots_w = ui_text_fixed_width_px(px, "...");
    while (*buf && ui_text_fixed_width_px(px, buf) + (clipped ? dots_w : 0) > max_w) {
        size_t n = strlen(buf) - 1;
        while (n && ((uint8_t)buf[n] & 0xC0u) == 0x80u) --n;
        buf[n] = 0;
        clipped = true;
    }
    if (clipped) strncat(buf, "...", sizeof(buf) - strlen(buf) - 1);
    ui_text_fixed_vc(fb, x, y, px, buf, EPD_DRAW_ALIGN_LEFT, gray == INK_WHITE);
    if (gray > 0x10u && gray < 0xF0u) remap_text_ink(fb, x, y, px, buf, EPD_DRAW_ALIGN_LEFT, gray, INK_WHITE);
}

static void format_duration_short(uint64_t ms, char *out, size_t cap) {
    uint64_t mins = ms / 60000u;
    if (mins >= 60u) {
        uint64_t h = mins / 60u, m = mins % 60u;
        if (m) snprintf(out, cap, ui_tr("%llu时%llu分"), (unsigned long long)h, (unsigned long long)m);
        else snprintf(out, cap, ui_tr("%llu小时"), (unsigned long long)h);
    } else {
        snprintf(out, cap, ui_tr("%llu分钟"), (unsigned long long)mins);
    }
}

static void format_progress_span(uint8_t sp, uint8_t ep, uint64_t ms, uint32_t turns, char *out, size_t cap) {
    out[0] = 0;
    if (sp == READING_STATS_PCT_UNKNOWN && ep == READING_STATS_PCT_UNKNOWN) return;
    if (sp == READING_STATS_PCT_UNKNOWN) {
        snprintf(out, cap, "%u%%", (unsigned)ep);
        return;
    }
    if (ep == READING_STATS_PCT_UNKNOWN || ep == sp) {
        if (turns > 0 || ms >= 60000u) snprintf(out, cap, "%u%% (<1%%)", (unsigned)sp);
        else snprintf(out, cap, "%u%%", (unsigned)sp);
        return;
    }
    if (ep > sp) {
        snprintf(out, cap, "%u%%→%u%% (+%u%%)", (unsigned)sp, (unsigned)ep, (unsigned)(ep - sp));
    } else {
        snprintf(out, cap, "%u%%→%u%%", (unsigned)sp, (unsigned)ep);
    }
}

static void draw_hero_duration(uint8_t *fb, int x, int cy, uint64_t ms, int big_px, int unit_px, int max_w, uint8_t bg) {
    uint64_t mins = ms / 60000u;
    char h_str[24], m_str[24];
    snprintf(h_str, sizeof(h_str), "%llu", (unsigned long long)(mins / 60u));
    snprintf(m_str, sizeof(m_str), "%llu", (unsigned long long)(mins >= 60u ? mins % 60u : mins));
    const char *u_h = ui_tr("小时");
    const char *u_m = ui_tr(mins >= 60u ? "分" : "分钟");
    int w;
    do {
        w = ui_text_fixed_width_px(big_px, m_str) + ui_text_fixed_width_px(unit_px, u_m) + 8;
        if (mins >= 60u) w += ui_text_fixed_width_px(big_px, h_str) + ui_text_fixed_width_px(unit_px, u_h) + 22;
        if (w > max_w) --big_px;
    } while (w > max_w && big_px > 28);
    int u_off = (big_px - unit_px) / 3;
    if (mins >= 60u) {
        text_ink_on(fb, x, cy, big_px, h_str, EPD_DRAW_ALIGN_LEFT, INK_BLACK, bg);
        x += ui_text_fixed_width_px(big_px, h_str) + 6;
        text_ink_on(fb, x, cy + u_off, unit_px, u_h, EPD_DRAW_ALIGN_LEFT, INK_BLACK, bg);
        x += ui_text_fixed_width_px(unit_px, u_h) + 12;
    }
    text_ink_on(fb, x, cy, big_px, m_str, EPD_DRAW_ALIGN_LEFT, INK_BLACK, bg);
    x += ui_text_fixed_width_px(big_px, m_str) + 6;
    text_ink_on(fb, x, cy + u_off, unit_px, u_m, EPD_DRAW_ALIGN_LEFT, INK_BLACK, bg);
}

/* ---- 5档墨韵热力灰阶映射 / 5-level ink heatmap intensity ---- */

static unsigned heatmap_level(uint32_t value, reading_stats_metric_t metric) {
    if (!value) return 0;
    if (metric == READING_STATS_METRIC_TURNS) {
        if (value < 20u) return 1;
        if (value < 50u) return 2;
        if (value < 120u) return 3;
        return 4;
    }
    uint32_t mins = value / 60000u;
    if (mins == 0 && value > 0) return 1;
    if (mins < 15u) return 1;
    if (mins < 30u) return 2;
    if (mins < 60u) return 3;
    return 4;
}

static uint8_t heatmap_gray(unsigned level) {
    // 实机墨水屏 5 档阶梯：白底+清晰描边 / 浅墨 / 中墨 / 深墨 / 纯黑。
    // Real E-Ink 5-level ink scale: crisp white+border / light / mid / dark / solid black.
    static const uint8_t k_shades[5] = {INK_WHITE, 0xBB, 0x77, 0x33, INK_BLACK};
    return k_shades[level < 5u ? level : 4u];
}

/* ---- 放大高对比微图标（热力/柱状/趋势） / Large crisp micro-icons for style switcher ---- */

static void draw_micro_style_icon(uint8_t *fb, int cx, int cy, reading_stats_style_t style, bool active) {
    uint8_t fg = active ? INK_WHITE : INK_BLACK;
    uint8_t mid = active ? 0xCC : 0x44;
    if (style == READING_STATS_STYLE_HEATMAP) {
        // 3×3 清晰小方格 (20×20) / Crisp 3x3 grid (20x20)
        int x0 = cx - 10, y0 = cy - 10;
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 3; ++c) {
                uint8_t g = ((r + c) % 2 == 0) ? fg : mid;
                fill_rect(fb, x0 + c * 7, y0 + r * 7, 5, 5, g);
            }
        }
    } else if (style == READING_STATS_STYLE_BAR) {
        // 3 根清晰柱条 (21×20) / Crisp 3 vertical bars (21x20)
        fill_rect(fb, cx - 10, cy + 1, 5, 9, mid);
        fill_rect(fb, cx - 2, cy - 10, 5, 20, fg);
        fill_rect(fb, cx + 6, cy - 4, 5, 14, fg);
    } else {
        // 加粗清晰上扬趋势折线 (22×18) / Bold rising trend curve (22x18)
        float pts[4][2] = {
            {(float)(cx - 11), (float)(cy + 7)},
            {(float)(cx - 4), (float)(cy - 2)},
            {(float)(cx + 3), (float)(cy + 3)},
            {(float)(cx + 11), (float)(cy - 8)},
        };
        for (int i = 0; i < 3; ++i) draw_aa_segment(fb, pts[i][0], pts[i][1], pts[i + 1][0], pts[i + 1][1], 1.45f, fg);
        draw_aa_circle(fb, pts[3][0], pts[3][1], 2.6f, fg);
    }
}

/* ---- 通用 4bpp 图表引擎（首页与详情复用） / Shared 4bpp chart renderers ---- */

static void draw_heatmap_grid(uint8_t *fb, EpdRect area, const reading_journal_model_t *model,
                              const reading_journal_date_t *today, reading_stats_metric_t metric,
                              unsigned weeks, bool large) {
    if (!today || !today->serial || weeks < 4u) return;
    int top_y = area.y;
    int label_w = large ? 38 : 34;
    int grid_x = area.x + label_w;
    int grid_w = area.width - label_w;
    int gap_x = weeks > 16u ? 4 : 5;
    int gap_y = 5;
    int header_h = large ? 32 : 26;
    int footer_h = large ? 36 : 28;
    int avail_h = area.height - header_h - footer_h;
    int cell_w = (grid_w - (int)(weeks - 1u) * gap_x) / (int)weeks;
    int cell_h = (avail_h - 6 * gap_y) / 7;
    if (cell_w < 8) cell_w = 8;
    if (cell_h < 8) cell_h = 8;
    // 统一首页与详情的热力格比例：严格禁止纵向拉长成窄条（cell_h 永不超过 cell_w）。
    // Keep square/landscape proportions identical across Home and Detail; never stretch vertically.
    int max_cell_h = large ? (weeks <= 16u ? (cell_w * 84) / 100 : cell_w) : (cell_w * 74) / 100;
    if (max_cell_h < 10) max_cell_h = 10;
    if (cell_h > max_cell_h) cell_h = max_cell_h;
    int total_grid_w = (int)weeks * cell_w + (int)(weeks - 1u) * gap_x;
    int total_grid_h = 7 * cell_h + 6 * gap_y;
    grid_x = area.x + area.width - total_grid_w;
    int extra_v = avail_h - total_grid_h;
    int v_pad = (large && extra_v > 0) ? extra_v / 2 : 0;
    top_y += v_pad;
    int grid_y = top_y + header_h;

    // 末列周日为本周日，首格周一为起点。/ End column is today's week (Mon..Sun).
    int32_t this_mon = today->serial - today->weekday;
    int32_t start_mon = this_mon - (int32_t)(weeks - 1u) * 7;

    // 星期标签（一/三/五/日） / Weekday labels (Mon/Wed/Fri/Sun)
    int w_px = large ? 24 : 21;
    for (int row = 0; row < 7; row += 2) {
        int cy = grid_y + row * (cell_h + gap_y) + cell_h / 2;
        text_ink(fb, area.x + 2, cy, w_px, k_week_short[row], EPD_DRAW_ALIGN_LEFT, INK_BLACK);
    }

    unsigned active_days = 0;
    int last_month_labeled = -1;
    int last_label_x = -100;
    int radius = cell_w >= 24 ? 5 : 3;

    for (unsigned col = 0; col < weeks; ++col) {
        int cx = grid_x + (int)col * (cell_w + gap_x);
        // 月份标注：当该周周一或含1号时标出月份。/ Label month changes along the top edge.
        reading_journal_date_t mon_d;
        if (reading_stats_date_from_serial(start_mon + (int32_t)col * 7, &mon_d)) {
            int label_m = mon_d.month;
            for (int r = 0; r < 7; ++r) {
                reading_journal_date_t rd;
                if (reading_stats_date_from_serial(start_mon + (int32_t)col * 7 + r, &rd) && rd.day == 1) {
                    label_m = rd.month;
                    break;
                }
            }
            if (label_m != last_month_labeled && cx - last_label_x >= 48) {
                char m_lbl[16];
                snprintf(m_lbl, sizeof(m_lbl), ui_tr("%d月"), label_m);
                text_ink(fb, cx, top_y + header_h / 2 - 2, large ? 23 : 21, m_lbl, EPD_DRAW_ALIGN_LEFT, INK_BLACK);
                last_month_labeled = label_m;
                last_label_x = cx;
            }
        }
        for (int row = 0; row < 7; ++row) {
            int32_t serial = start_mon + (int32_t)col * 7 + row;
            int cy = grid_y + row * (cell_h + gap_y);
            EpdRect cell = {cx, cy, cell_w, cell_h};
            if (serial > today->serial) {
                // 本周未来日期用极细点框占位。/ Future cells in the current week stay subtle.
                ui_draw_round_rect_raw(fb, cell, radius, INK_TRACK);
                continue;
            }
            const reading_stats_day_t *d = reading_stats_find_day(model, serial);
            uint32_t val = 0;
            if (d) val = (metric == READING_STATS_METRIC_TURNS) ? d->turns : d->milliseconds;
            if (val > 0) ++active_days;
            unsigned lv = heatmap_level(val, metric);
            ui_fill_round_rect_raw(fb, cell, radius, heatmap_gray(lv));
            if (lv == 0) ui_draw_round_rect_raw(fb, cell, radius, INK_RULE);
            if (serial == today->serial) {
                // 今日高亮双框或白点标识。/ Highlight Today with crisp double border or inner white dot.
                if (lv >= 3) {
                    fill_rect(fb, cx + cell_w / 2 - 2, cy + cell_h / 2 - 2, 4, 4, INK_WHITE);
                } else {
                    ui_draw_round_rect_raw(fb, cell, radius, INK_BLACK);
                    ui_draw_round_rect_raw(fb, ui_inset_rect(cell, 1), radius > 1 ? radius - 1 : 0, INK_BLACK);
                }
            }
        }
    }

    // 底部图例与活跃天数 / Bottom legend & active day count
    int foot_y = grid_y + 7 * cell_h + 6 * gap_y + (large ? 22 : 16);
    char info[64];
    snprintf(info, sizeof(info), ui_tr("近%u周 · 活跃 %u 天"), weeks, active_days);
    text_ink(fb, area.x, foot_y, large ? 24 : 22, info, EPD_DRAW_ALIGN_LEFT, INK_BLACK);

    int sw = large ? 16 : 14;
    int sgap = 4;
    int lx = area.x + area.width;
    const char *more = ui_tr("多");
    const char *less = ui_tr("少");
    int more_w = ui_text_fixed_width_px(large ? 23 : 21, more);
    text_ink(fb, lx, foot_y, large ? 23 : 21, more, EPD_DRAW_ALIGN_RIGHT, INK_BLACK);
    lx -= more_w + 8;
    for (int lv = 4; lv >= 0; --lv) {
        lx -= sw;
        EpdRect box = {lx, foot_y - sw / 2, sw, sw};
        ui_fill_round_rect_raw(fb, box, 3, heatmap_gray((unsigned)lv));
        if (lv == 0) ui_draw_round_rect_raw(fb, box, 3, INK_RULE);
        lx -= sgap;
    }
    text_ink(fb, lx - 4, foot_y, large ? 23 : 21, less, EPD_DRAW_ALIGN_RIGHT, INK_BLACK);
}

static uint32_t nice_axis_ceil(uint32_t raw_max, reading_stats_metric_t metric) {
    if (metric == READING_STATS_METRIC_TURNS) {
        if (raw_max <= 20u) return 20u;
        if (raw_max <= 50u) return 50u;
        if (raw_max <= 100u) return 100u;
        uint32_t step = raw_max <= 500u ? 50u : 100u;
        return ((raw_max + step - 1u) / step) * step;
    }
    // 时长按分钟取整到优雅刻度。/ Round minutes up to clean editorial scale ticks.
    if (raw_max <= 30u) return 30u;
    if (raw_max <= 60u) return 60u;
    if (raw_max <= 90u) return 90u;
    if (raw_max <= 120u) return 120u;
    uint32_t step = raw_max <= 240u ? 30u : 60u;
    return ((raw_max + step - 1u) / step) * step;
}

static void format_axis_val(uint32_t v, reading_stats_metric_t metric, char *out, size_t cap) {
    if (metric == READING_STATS_METRIC_TURNS) {
        snprintf(out, cap, "%lu", (unsigned long)v);
    } else if (v >= 60u && v % 60u == 0) {
        snprintf(out, cap, "%luh", (unsigned long)(v / 60u));
    } else {
        snprintf(out, cap, "%lum", (unsigned long)v);
    }
}

static void draw_bar_series(uint8_t *fb, EpdRect area, const uint32_t *vals, const char (*labels)[16],
                            unsigned count, reading_stats_metric_t metric, const char *title_left,
                            bool large) {
    if (!count || count > 31u) return;
    int header_h = title_left && *title_left ? (large ? 30 : 24) : 6;
    int footer_h = large ? 32 : 24;
    int y_axis_w = large ? 54 : 46;
    int plot_x = area.x;
    int plot_w = area.width - y_axis_w;
    int plot_y = area.y + header_h + 8;
    int plot_h = area.height - header_h - footer_h - 14;
    if (plot_h < 40) return;

    uint32_t max_v = 0, peak_idx = 0;
    uint64_t sum_v = 0;
    unsigned nonzero = 0;
    for (unsigned i = 0; i < count; ++i) {
        if (vals[i] > max_v) { max_v = vals[i]; peak_idx = i; }
        sum_v += vals[i];
        if (vals[i] > 0) ++nonzero;
    }
    uint32_t ceil_v = nice_axis_ceil(max_v, metric);
    uint32_t avg_v = nonzero ? (uint32_t)(sum_v / count) : 0;

    if (title_left && *title_left) {
        text_ink(fb, area.x, area.y + header_h / 2, large ? 24 : 21, title_left, EPD_DRAW_ALIGN_LEFT, INK_BLACK);
        char right_s[48];
        if (metric == READING_STATS_METRIC_TURNS)
            snprintf(right_s, sizeof(right_s), ui_tr("日均 %lu 次"), (unsigned long)avg_v);
        else
            snprintf(right_s, sizeof(right_s), ui_tr("日均 %lu 分"), (unsigned long)avg_v);
        text_ink(fb, area.x + area.width, area.y + header_h / 2, large ? 23 : 20, right_s, EPD_DRAW_ALIGN_RIGHT, INK_BLACK);
    }

    // 水平参考网格线与右纵轴 / Horizontal dashed gridlines & right Y-axis
    for (int g = 0; g <= 2; ++g) {
        int gy = plot_y + (plot_h * g) / 2;
        if (g == 2) fill_rect(fb, plot_x, gy, plot_w, 1, INK_RULE);
        else draw_dashed_hline(fb, plot_x, plot_x + plot_w, gy, INK_TRACK, 4, 4);
        char tick[16];
        format_axis_val(g == 0 ? ceil_v : (g == 1 ? ceil_v / 2u : 0u), metric, tick, sizeof(tick));
        text_ink(fb, area.x + area.width, gy, large ? 21 : 19, tick, EPD_DRAW_ALIGN_RIGHT, INK_BLACK);
    }

    // 均线 / Dashed average reference line
    if (avg_v > 0 && avg_v < ceil_v) {
        int ay = plot_y + plot_h - (int)((uint64_t)avg_v * (uint64_t)plot_h / ceil_v);
        draw_dashed_hline(fb, plot_x, plot_x + plot_w, ay, INK_MUTED, 7, 5);
    }

    // 柱条计算 / Bar geometry
    int slot_w = plot_w / (int)count;
    int bar_w = slot_w >= 26 ? (slot_w * 62) / 100 : (slot_w >= 12 ? slot_w - 4 : slot_w - 2);
    if (bar_w < 4) bar_w = 4;
    if (bar_w > 34) bar_w = 34;
    int rad = bar_w >= 14 ? 5 : (bar_w >= 8 ? 3 : 1);

    for (unsigned i = 0; i < count; ++i) {
        int bx = plot_x + (int)i * slot_w + (slot_w - bar_w) / 2;
        int bh = vals[i] ? (int)((uint64_t)vals[i] * (uint64_t)plot_h / ceil_v) : 0;
        if (vals[i] > 0 && bh < 4) bh = 4;
        int by = plot_y + plot_h - bh;
        bool is_last = (i == count - 1u);
        bool is_peak = (max_v > 0 && i == peak_idx);
        if (bh == 0) {
            fill_rect(fb, bx, plot_y + plot_h - 2, bar_w, 2, INK_RULE);
        } else {
            uint8_t shade = is_last ? INK_BLACK : (is_peak ? INK_CHARCOAL : (vals[i] >= (metric == READING_STATS_METRIC_TURNS ? 50u : 30u) ? 0x55 : 0x88));
            draw_top_rounded_bar(fb, bx, by, bar_w, bh, rad, shade);
        }
        // 大图峰值或首页今日柱顶数值标注 / Callout above peak or last bar
        if (vals[i] > 0 && ((large && is_peak) || (!large && is_last))) {
            char vbuf[16];
            snprintf(vbuf, sizeof(vbuf), "%lu", (unsigned long)vals[i]);
            int vy = by - (large ? 14 : 11);
            if (vy < plot_y - 2) vy = plot_y - 2;
            text_ink(fb, bx + bar_w / 2, vy, large ? 19 : 16, vbuf, EPD_DRAW_ALIGN_CENTER, INK_BLACK);
        }
    }

    // X 轴稀疏日期标注 / Clean sparse X-axis labels
    int label_y = plot_y + plot_h + (large ? 20 : 16);
    unsigned step = count <= 12u ? 2u : (count <= 14u ? 4u : 6u);
    for (unsigned i = 0; i < count; ++i) {
        bool show = (i == 0 || i == count - 1u || (i % step == 0 && count - 1u - i >= step / 2u + 1u));
        if (!show || !labels[i][0]) continue;
        int cx = plot_x + (int)i * slot_w + slot_w / 2;
        enum EpdFontFlags al = i == 0 ? EPD_DRAW_ALIGN_LEFT : (i == count - 1u ? EPD_DRAW_ALIGN_RIGHT : EPD_DRAW_ALIGN_CENTER);
        int tx = i == 0 ? plot_x : (i == count - 1u ? plot_x + plot_w : cx);
        text_ink(fb, tx, label_y, i == count - 1u ? (large ? 22 : 20) : (large ? 21 : 19), labels[i], al, INK_BLACK);
    }
}

static void draw_curve_series(uint8_t *fb, EpdRect area, const uint32_t *vals, const char (*labels)[16],
                              unsigned count, reading_stats_metric_t metric, const char *title_left,
                              bool large) {
    if (count < 2u || count > 31u) return;
    int header_h = title_left && *title_left ? (large ? 30 : 24) : 6;
    int footer_h = large ? 32 : 24;
    int y_axis_w = large ? 54 : 46;
    int plot_x = area.x + 6;
    int plot_w = area.width - y_axis_w - 10;
    int plot_y = area.y + header_h + 10;
    int plot_h = area.height - header_h - footer_h - 16;
    if (plot_h < 40) return;

    uint32_t max_v = 0, peak_idx = 0;
    uint64_t sum_v = 0;
    for (unsigned i = 0; i < count; ++i) {
        if (vals[i] > max_v) { max_v = vals[i]; peak_idx = i; }
        sum_v += vals[i];
    }
    uint32_t ceil_v = nice_axis_ceil(max_v, metric);
    uint32_t avg_v = (uint32_t)(sum_v / count);

    if (title_left && *title_left) {
        text_ink(fb, area.x, area.y + header_h / 2, large ? 24 : 21, title_left, EPD_DRAW_ALIGN_LEFT, INK_BLACK);
        char right_s[64];
        if (metric == READING_STATS_METRIC_TURNS)
            snprintf(right_s, sizeof(right_s), ui_tr("峰值 %lu · 均 %lu"), (unsigned long)max_v, (unsigned long)avg_v);
        else
            snprintf(right_s, sizeof(right_s), ui_tr("峰值 %lu分 · 均 %lu分"), (unsigned long)max_v, (unsigned long)avg_v);
        text_ink(fb, area.x + area.width, area.y + header_h / 2, large ? 22 : 20, right_s, EPD_DRAW_ALIGN_RIGHT, INK_BLACK);
    }

    // 水平参考线与纵轴 / Horizontal gridlines & right Y-axis
    for (int g = 0; g <= 2; ++g) {
        int gy = plot_y + (plot_h * g) / 2;
        if (g == 2) fill_rect(fb, plot_x, gy, plot_w, 1, INK_RULE);
        else draw_dashed_hline(fb, plot_x, plot_x + plot_w, gy, INK_TRACK, 4, 4);
        char tick[16];
        format_axis_val(g == 0 ? ceil_v : (g == 1 ? ceil_v / 2u : 0u), metric, tick, sizeof(tick));
        text_ink(fb, area.x + area.width, gy, large ? 21 : 19, tick, EPD_DRAW_ALIGN_RIGHT, INK_BLACK);
    }

    // 计算节点坐标 / Compute node coordinates
    float px[31], py[31];
    for (unsigned i = 0; i < count; ++i) {
        px[i] = (float)plot_x + (float)i * (float)plot_w / (float)(count - 1u);
        float frac = (float)vals[i] / (float)ceil_v;
        py[i] = (float)(plot_y + plot_h) - frac * (float)plot_h;
    }

    // 曲线下方精细 4×4 拜耳抖动柔和渐变填充（0xDD -> 0xFF，无阶梯断层）
    // Silky 4x4 Bayer-dithered vertical fade (0xDD -> 0xFF) beneath the curve with zero contour banding.
    static const uint8_t k_bayer4[4][4] = {
        { 0,  8,  2, 10},
        {12,  4, 14,  6},
        { 3, 11,  1,  9},
        {15,  7, 13,  5},
    };
    int base_y = plot_y + plot_h;
    for (int x = plot_x; x <= plot_x + plot_w; ++x) {
        float pos = (float)(x - plot_x) * (float)(count - 1u) / (float)plot_w;
        unsigned idx = (unsigned)pos;
        if (idx >= count - 1u) idx = count - 2u;
        float t = pos - (float)idx;
        float st = 0.5f - 0.5f * cosf(t * 3.14159265f);
        float cy = py[idx] * (1.0f - st) + py[idx + 1u] * st;
        int y_start = (int)ceilf(cy);
        if (y_start < base_y) {
            int span = base_y - y_start;
            for (int y = y_start; y < base_y; ++y) {
                float grad = span > 1 ? (float)(y - y_start) / (float)span : 1.0f;
                // 连续灰阶 13.0 (0xDD) 渐隐至 15.0 (0xFF)，通过 4×4 抖动平滑过渡。
                float level_f = 13.0f + grad * 2.0f;
                int base_n = (int)floorf(level_f);
                float frac = level_f - (float)base_n;
                int nib = base_n + (frac * 16.0f > (float)k_bayer4[y & 3][x & 3] ? 1 : 0);
                if (nib > 15) nib = 15;
                if (nib < 15) plot_px(fb, x, y, (uint8_t)(nib * 17));
            }
        }
    }

    // 重绘基线与均线使层次分明 / Re-stroke baseline and average line above wash
    fill_rect(fb, plot_x, base_y, plot_w, 1, INK_RULE);
    if (avg_v > 0 && avg_v < ceil_v) {
        int ay = base_y - (int)((uint64_t)avg_v * (uint64_t)plot_h / ceil_v);
        draw_dashed_hline(fb, plot_x, plot_x + plot_w, ay, INK_MUTED, 7, 5);
    }

    // 抗锯齿平滑曲线描边（每段细分 4 步） / Anti-aliased smooth curve stroke (4 sub-segments per step)
    float half_w = large ? 1.55f : 1.35f;
    for (unsigned i = 0; i + 1u < count; ++i) {
        float lx = px[i], ly = py[i];
        for (int s = 1; s <= 4; ++s) {
            float t = (float)s / 4.0f;
            float st = 0.5f - 0.5f * cosf(t * 3.14159265f);
            float nx = px[i] + (px[i + 1u] - px[i]) * t;
            float ny = py[i] * (1.0f - st) + py[i + 1u] * st;
            draw_aa_segment(fb, lx, ly, nx, ny, half_w, INK_BLACK);
            lx = nx;
            ly = ny;
        }
    }

    // 高亮峰值点与末日点（黑环白芯） / Highlight peak and latest point with white-core black rings
    if (max_v > 0) {
        draw_aa_circle(fb, px[peak_idx], py[peak_idx], large ? 5.5f : 4.5f, INK_BLACK);
        draw_aa_circle(fb, px[peak_idx], py[peak_idx], large ? 2.5f : 2.0f, INK_WHITE);
        if (large) {
            char vbuf[16];
            snprintf(vbuf, sizeof(vbuf), "%lu", (unsigned long)max_v);
            int ly = (int)py[peak_idx] - 18;
            if (ly < plot_y - 4) ly = plot_y - 4;
            int tx = (int)px[peak_idx];
            if (tx < plot_x + 24) tx = plot_x + 24;
            if (tx > plot_x + plot_w - 24) tx = plot_x + plot_w - 24;
            text_ink(fb, tx, ly, 19, vbuf, EPD_DRAW_ALIGN_CENTER, INK_BLACK);
        }
    }
    unsigned last = count - 1u;
    draw_aa_circle(fb, px[last], py[last], large ? 5.5f : 4.5f, INK_BLACK);
    draw_aa_circle(fb, px[last], py[last], large ? 2.2f : 1.8f, INK_WHITE);

    // X 轴标注 / Sparse X-axis dates
    int label_y = base_y + (large ? 20 : 16);
    unsigned ticks[4] = {0, count / 3u, (count * 2u) / 3u, count - 1u};
    for (int k = 0; k < 4; ++k) {
        unsigned idx = ticks[k];
        if (k > 0 && idx == ticks[k - 1]) continue;
        enum EpdFontFlags al = k == 0 ? EPD_DRAW_ALIGN_LEFT : (k == 3 ? EPD_DRAW_ALIGN_RIGHT : EPD_DRAW_ALIGN_CENTER);
        text_ink(fb, (int)lroundf(px[idx]), label_y, k == 3 ? (large ? 22 : 20) : (large ? 21 : 19), labels[idx], al, INK_BLACK);
    }
}

static void collect_daily_series(const reading_journal_model_t *model, const reading_journal_date_t *today,
                                 unsigned days, reading_stats_metric_t metric,
                                 uint32_t *vals, char (*labels)[16]) {
    for (unsigned i = 0; i < days; ++i) {
        int32_t serial = today->serial - (int32_t)(days - 1u - i);
        const reading_stats_day_t *d = reading_stats_find_day(model, serial);
        vals[i] = d ? (metric == READING_STATS_METRIC_TURNS ? d->turns : d->milliseconds / 60000u) : 0;
        if (i == days - 1u) {
            snprintf(labels[i], 16, "%s", ui_tr("今日"));
        } else {
            reading_journal_date_t rd;
            if (reading_stats_date_from_serial(serial, &rd))
                snprintf(labels[i], 16, "%d.%02d", rd.month, rd.day);
            else
                labels[i][0] = 0;
        }
    }
}

static void collect_monthly_series(const reading_journal_model_t *model, const reading_journal_date_t *today,
                                   reading_stats_metric_t metric, uint32_t vals[12], char labels[12][16]) {
    uint32_t cur_ym = (uint32_t)(today->year * 100 + today->month);
    uint32_t yms[12] = {0};
    for (int i = 0; i < 12; ++i) {
        yms[i] = reading_stats_month_step(cur_ym, i - 11);
        vals[i] = 0;
        if (yms[i]) snprintf(labels[i], 16, ui_tr("%lu月"), (unsigned long)(yms[i] % 100u));
        else labels[i][0] = 0;
    }
    if (!model) return;
    for (unsigned i = 0; i < model->day_count; ++i) {
        reading_journal_date_t rd;
        if (!reading_stats_date_from_serial(model->days[i].serial, &rd)) continue;
        uint32_t ym = (uint32_t)(rd.year * 100 + rd.month);
        for (int m = 0; m < 12; ++m) {
            if (yms[m] == ym) {
                uint32_t add = metric == READING_STATS_METRIC_TURNS
                                   ? model->days[i].turns
                                   : model->days[i].milliseconds / 60000u;
                vals[m] += add;
                break;
            }
        }
    }
}

/* ---- 首页组件（684×472） / Home Widget (684x472) ---- */

static EpdRect widget_style_pill_rect(EpdRect region) {
    // 放大右上角三样式胶囊（204×52，单格 66×46）确保拇指精准点按。
    // Enlarged 204x52 style switcher pill (66x46 per icon) for effortless thumb accuracy.
    return (EpdRect){region.x + 408, region.y + 12, 204, 52};
}

int ui_reading_journal_widget_style_hit(EpdRect region, int x, int y) {
    EpdRect pill = widget_style_pill_rect(region);
    // 扩大垂直容差使手指点按轻松精准。/ Generous vertical touch target around the pill.
    EpdRect hit_box = {pill.x - 6, pill.y - 8, pill.width + 12, pill.height + 16};
    if (x < hit_box.x || x >= hit_box.x + hit_box.width || y < hit_box.y || y >= hit_box.y + hit_box.height)
        return -1;
    int idx = (x - pill.x) * 3 / pill.width;
    if (idx < 0) idx = 0;
    if (idx > 2) idx = 2;
    return idx;
}

void ui_reading_journal_widget(uint8_t *fb, EpdRect region, const reading_journal_model_t *model,
                               const reading_journal_date_t *today, reading_stats_style_t style,
                               const char *notice) {
    if (region.x || region.width != 684 || region.height != 472 || (region.y != 168 && region.y != 640)) return;
    int top = region.y;
    if ((unsigned)style >= READING_STATS_STYLE_COUNT) style = READING_STATS_STYLE_HEATMAP;
    fill_rect(fb, 0, top, 684, 472, INK_WHITE);
    fill_rect(fb, 36, top, 612, 1, INK_RULE);

    // 顶栏：标题 + 日期 + 放大版三样式切换胶囊 + 详情箭头 / Top bar
    text_ink(fb, 36, top + 38, 33, "阅读统计", EPD_DRAW_ALIGN_LEFT, INK_BLACK);
    if (today && today->serial) {
        char date_s[32];
        snprintf(date_s, sizeof(date_s), "%02d.%02d %s", today->month, today->day, ui_tr(k_week_full[today->weekday]));
        int title_w = ui_text_fixed_width_px(33, ui_tr("阅读统计"));
        text_ink(fb, 36 + title_w + 14, top + 40, 24, date_s, EPD_DRAW_ALIGN_LEFT, INK_BLACK);
    }

    EpdRect pill = widget_style_pill_rect(region);
    ui_fill_round_rect_raw(fb, pill, 26, INK_WHITE);
    ui_draw_round_rect_raw(fb, pill, 26, 0x33);
    for (unsigned s = 0; s < 3u; ++s) {
        EpdRect seg = {pill.x + 3 + (int)s * 66, pill.y + 3, 66, 46};
        if (style == (reading_stats_style_t)s) ui_fill_round_rect_raw(fb, seg, 23, INK_BLACK);
        draw_micro_style_icon(fb, seg.x + seg.width / 2, seg.y + seg.height / 2,
                              (reading_stats_style_t)s, style == (reading_stats_style_t)s);
    }
    ui_draw_icon(fb, 638, top + 38, 24, UI_ICON_CHEVRON_RIGHT, INK_BLACK);

    bool has_notice_block = (notice && *notice && (!today || !today->serial || strcmp(notice, "未检测到存储卡") == 0));

    // KPI 区：今日阅读大号时长 + 三列精简指标 / Hero KPI band
    reading_journal_totals_t today_tot = (today && today->serial && model)
                                             ? reading_journal_totals(model, (unsigned)today->day)
                                             : (reading_journal_totals_t){0};
    text_ink(fb, 36, top + 84, 24, "今日阅读", EPD_DRAW_ALIGN_LEFT, INK_BLACK);
    draw_hero_duration(fb, 36, top + 128, today_tot.milliseconds, 56, 25, 310, INK_WHITE);

    // 右侧三列瑞士编辑指标：本书 / 章 / 翻页 / Right 3 editorial KPI columns
    const char *kpi_lbl[3] = {"本书", "章", "翻页"};
    unsigned long kpi_val[3] = {today_tot.books, (unsigned long)today_tot.chapters, (unsigned long)today_tot.turns};
    int col_x[3] = {410, 502, 602};
    for (int i = 0; i < 3; ++i) {
        if (i > 0) fill_rect(fb, col_x[i] - 46, top + 88, 1, 56, INK_RULE);
        char vbuf[24];
        snprintf(vbuf, sizeof(vbuf), "%lu", kpi_val[i]);
        fitted_ink(fb, col_x[i], top + 104, 32, vbuf, 78, EPD_DRAW_ALIGN_CENTER, INK_BLACK);
        text_ink(fb, col_x[i], top + 139, 23, kpi_lbl[i], EPD_DRAW_ALIGN_CENTER, INK_BLACK);
    }

    fill_rect(fb, 36, top + 164, 612, 1, INK_RULE);

    // 主可视化画布 (top+170 .. top+414, 高度 244px) / Main chart canvas
    EpdRect chart_area = {36, top + 170, 612, 240};
    if (has_notice_block) {
        EpdRect card = {36, top + 206, 612, 156};
        ui_fill_round_rect_raw(fb, card, 16, INK_TINT);
        ui_draw_round_rect_raw(fb, card, 16, INK_RULE);
        ui_draw_icon(fb, 342, top + 258, 38, UI_ICON_CHART_COLUMN, INK_MID);
        fitted_ink(fb, 342, top + 314, 25, notice, 560, EPD_DRAW_ALIGN_CENTER, INK_CHARCOAL);
    } else if (today && today->serial && model) {
        if (style == READING_STATS_STYLE_HEATMAP) {
            draw_heatmap_grid(fb, chart_area, model, today, READING_STATS_METRIC_DURATION, 16u, false);
        } else if (style == READING_STATS_STYLE_BAR) {
            uint32_t vals[14];
            char labels[14][16];
            collect_daily_series(model, today, 14u, READING_STATS_METRIC_DURATION, vals, labels);
            draw_bar_series(fb, chart_area, vals, labels, 14u, READING_STATS_METRIC_DURATION, "近14天阅读时长", false);
        } else {
            uint32_t vals[30];
            char labels[30][16];
            collect_daily_series(model, today, 30u, READING_STATS_METRIC_DURATION, vals, labels);
            draw_curve_series(fb, chart_area, vals, labels, 30u, READING_STATS_METRIC_DURATION, "近30天阅读趋势", false);
        }
    }

    // 底栏：本月累计 + 今日最近在读书名 / Footer summary strip
    fill_rect(fb, 36, top + 418, 612, 1, INK_TRACK);
    if (notice && *notice) {
        fitted_ink(fb, 36, top + 444, 20, notice, 612, EPD_DRAW_ALIGN_LEFT, INK_MID);
    } else if (today && today->serial && model) {
        reading_journal_totals_t month_tot = reading_journal_totals(model, 0);
        char dur[32], left_s[96];
        format_duration_short(month_tot.milliseconds, dur, sizeof(dur));
        snprintf(left_s, sizeof(left_s), ui_tr("%d月已读 %u 天 · %s"), today->month, month_tot.days, dur);
        fitted_ink(fb, 36, top + 444, 23, left_s, 332, EPD_DRAW_ALIGN_LEFT, INK_BLACK);

        // 底栏不再显示书名，仅保留当日进度百分比 / Footer no longer shows the book title, only today's percentage.
        const reading_journal_record_t *latest = reading_journal_at(model, (unsigned)today->day, 0);
        if (latest && latest->end_pct != READING_STATS_PCT_UNKNOWN) {
            char pct_s[16];
            snprintf(pct_s, sizeof(pct_s), "%u%%", (unsigned)latest->end_pct);
            text_ink(fb, 648, top + 444, 23, pct_s, EPD_DRAW_ALIGN_RIGHT, INK_BLACK);
        } else {
            text_ink(fb, 648, top + 444, 23, "点击查看详情", EPD_DRAW_ALIGN_RIGHT, INK_BLACK);
        }
    }
}

/* ---- 全屏详情页共用几何常量 / Full-screen Detail Page Shared Geometry ---- */

static EpdRect top_tab_rect(void) { return (EpdRect){324, 80, 324, 56}; }
static EpdRect cal_prev_rect(void) { return (EpdRect){28, 174, 52, 52}; }
static EpdRect cal_next_rect(void) { return (EpdRect){258, 174, 52, 52}; }
static EpdRect cal_mode_pill_rect(void) { return (EpdRect){436, 668, 212, 46}; }
static EpdRect cal_book_row_rect(unsigned i) { return (EpdRect){36, 726 + (int)i * 108, 612, 102}; }
static EpdRect pager_prev_rect(void) { return (EpdRect){24, 1054, 72, 52}; }
static EpdRect pager_next_rect(void) { return (EpdRect){588, 1054, 72, 52}; }

static EpdRect chart_style_pill_rect(void) { return (EpdRect){36, 172, 330, 46}; }
static EpdRect chart_metric_pill_rect(void) { return (EpdRect){492, 172, 156, 46}; }
static EpdRect chart_range_tab_rect(unsigned i) { return (EpdRect){36 + (int)i * 108, 232, 98, 40}; }

static EpdRect book_sort_pill_rect(void) { return (EpdRect){348, 172, 300, 44}; }
static EpdRect book_list_row_rect(unsigned i) { return (EpdRect){36, 236 + (int)i * 160, 612, 152}; }

static EpdRect detail_back_rect(void) { return (EpdRect){24, 74, 152, 64}; }
static EpdRect detail_open_btn_rect(void) { return (EpdRect){496, 82, 152, 50}; }
static EpdRect detail_prev_rect(void) { return (EpdRect){408, 392, 48, 48}; }
static EpdRect detail_next_rect(void) { return (EpdRect){606, 392, 48, 48}; }

static void draw_segment_pill(uint8_t *fb, EpdRect box, const char *const *items, unsigned count,
                              unsigned active, int px) {
    int r = box.height / 2;
    ui_fill_round_rect_raw(fb, box, r, INK_WHITE);
    ui_draw_round_rect_raw(fb, box, r, 0x44);
    int inner_w = box.width - 6;
    int seg_w = inner_w / (int)count;
    for (unsigned i = 0; i < count; ++i) {
        int sx = box.x + 3 + (int)i * seg_w;
        int sw = (i + 1u == count) ? (box.x + box.width - 3 - sx) : seg_w;
        EpdRect seg = {sx, box.y + 3, sw, box.height - 6};
        if (i == active) ui_fill_round_rect_raw(fb, seg, seg.height / 2, INK_BLACK);
        fitted_ink_on(fb, seg.x + seg.width / 2, seg.y + seg.height / 2, px, items[i], seg.width - 8,
                      EPD_DRAW_ALIGN_CENTER, i == active ? INK_WHITE : INK_BLACK, INK_WHITE);
    }
}

static void draw_top_header(uint8_t *fb, reading_stats_tab_t active_tab) {
    text_ink(fb, 36, 108, 42, "阅读统计", EPD_DRAW_ALIGN_LEFT, INK_BLACK);
    static const char *const k_tabs[3] = {"月历", "图表", "书籍"};
    draw_segment_pill(fb, top_tab_rect(), k_tabs, 3u, (unsigned)active_tab, 25);
    fill_rect(fb, 36, 152, 612, 1, INK_RULE);
}

static void draw_stroke_round_rect(uint8_t *fb, EpdRect rect, int radius, int thickness, uint8_t color) {
    for (int i = 0; i < thickness; ++i) {
        EpdRect r = ui_inset_rect(rect, i);
        if (r.width <= 2 || r.height <= 2) break;
        int rad = radius - i;
        if (rad < 1) rad = 1;
        ui_draw_round_rect_raw(fb, r, rad, color);
    }
}

static void draw_footer_bar(uint8_t *fb) {
    // 对齐天气/组件详情页的双胶囊底栏（左：返回上一页，右：回到首页）。
    // Match the dual-capsule bottom bar of Weather/Components detail pages (left: Back, right: Home).
    ui_fill_rect_fast((EpdRect){0, UI_NAV_TOP, 684, 1216 - UI_NAV_TOP}, UI_GRAY_WHITE, fb);
    ui_fill_rect_fast((EpdRect){36, UI_NAV_TOP, 612, 1}, 0xd0, fb);

    const int nav_px = 25;
    const int icon_px = 22;

    EpdRect left = {36, 1130, 294, 62};
    draw_stroke_round_rect(fb, left, 31, 2, 0x70);
    const char *back_label = ui_tr("返回上一页");
    int bw = ui_text_fixed_width_px(nav_px, back_label);
    int b_total = icon_px + 8 + bw;
    int b_start = left.x + (left.width - b_total) / 2;
    int cy = left.y + left.height / 2;
    ui_draw_icon(fb, b_start + icon_px / 2, cy, icon_px, UI_ICON_CHEVRON_LEFT, INK_BLACK);
    ui_text_fixed_vc(fb, b_start + icon_px + 8, cy, nav_px, back_label, EPD_DRAW_ALIGN_LEFT, false);

    EpdRect right = {354, 1130, 294, 62};
    ui_fill_round_rect_raw(fb, right, 31, 0xe0);
    draw_stroke_round_rect(fb, right, 31, 2, 0x30);
    const char *home_label = ui_tr("回到首页");
    int hw = ui_text_fixed_width_px(nav_px, home_label);
    int h_total = icon_px + 10 + hw;
    int h_start = right.x + (right.width - h_total) / 2;
    ui_draw_icon(fb, h_start + icon_px / 2, cy, icon_px, UI_ICON_HOUSE, INK_BLACK);
    ui_text_fixed_vc(fb, h_start + icon_px + 10, cy, nav_px, home_label, EPD_DRAW_ALIGN_LEFT, false);
}

static void draw_pager_row(uint8_t *fb, unsigned page, unsigned pages) {
    if (pages <= 1u) return;
    if (page > 0) ui_draw_icon(fb, 56, 1080, 26, UI_ICON_CHEVRON_LEFT, INK_BLACK);
    if (page + 1u < pages) ui_draw_icon(fb, 628, 1080, 26, UI_ICON_CHEVRON_RIGHT, INK_BLACK);
    char buf[24];
    snprintf(buf, sizeof(buf), "%u / %u", page + 1u, pages);
    text_ink(fb, 342, 1080, 22, buf, EPD_DRAW_ALIGN_CENTER, INK_SLATE);
}

static void draw_empty_state(uint8_t *fb, int cy, const char *headline, const char *sub) {
    ui_draw_icon(fb, 342, cy - 34, 44, UI_ICON_BOOK_OPEN, INK_MUTED);
    fitted_ink(fb, 342, cy + 20, 26, headline, 580, EPD_DRAW_ALIGN_CENTER, INK_CHARCOAL);
    if (sub && *sub) fitted_ink(fb, 342, cy + 56, 21, sub, 580, EPD_DRAW_ALIGN_CENTER, INK_MID);
}

/* ---- Tab 1: 月历（按月 & 按日） / Tab 1: Monthly Calendar & Daily/Monthly Books ---- */

static void render_tab_calendar(uint8_t *fb, const reading_stats_ui_state_t *st,
                                const reading_stats_month_t *cal_m,
                                const reading_journal_date_t *today) {
    reading_journal_date_t m_info;
    uint32_t ym = st->cal_month ? st->cal_month : (uint32_t)(today->year * 100 + today->month);
    if (!reading_stats_month_info(ym, &m_info)) return;
    uint32_t today_ym = (uint32_t)(today->year * 100 + today->month);
    bool is_cur_month = (ym == today_ym);
    unsigned max_sel_day = is_cur_month ? (unsigned)today->day : (unsigned)m_info.days;
    unsigned sel_day = st->cal_selected_day;
    if (!sel_day || sel_day > max_sel_day) sel_day = max_sel_day;

    // 月份切换与月度大号总时长 / Month switcher & monthly total duration
    bool can_prev = reading_stats_month_step(ym, -1) != 0;
    bool can_next = ym < today_ym;
    ui_draw_icon(fb, 54, 200, 24, UI_ICON_CHEVRON_LEFT, can_prev ? INK_BLACK : INK_RULE);
    char m_lbl[32];
    snprintf(m_lbl, sizeof(m_lbl), ui_tr("%d年%d月"), m_info.year, m_info.month);
    text_ink(fb, 169, 200, 30, m_lbl, EPD_DRAW_ALIGN_CENTER, INK_BLACK);
    ui_draw_icon(fb, 284, 200, 24, UI_ICON_CHEVRON_RIGHT, can_next ? INK_BLACK : INK_RULE);

    reading_journal_totals_t m_tot = reading_stats_month_totals(cal_m, 0);
    char m_dur[32];
    format_duration_short(m_tot.milliseconds, m_dur, sizeof(m_dur));
    fitted_ink(fb, 648, 200, 32, m_dur, 310, EPD_DRAW_ALIGN_RIGHT, INK_BLACK);

    // 月度 4 项精简 KPI 条（放大加粗，确保实屏一目了然） / Monthly 4-column editorial KPI strip
    EpdRect strip = {36, 232, 612, 64};
    ui_fill_round_rect_raw(fb, strip, 12, INK_WHITE);
    ui_draw_round_rect_raw(fb, strip, 12, INK_RULE);
    const char *m_lbls[4] = {"阅读天数", "读书", "章节", "翻页"};
    unsigned long m_vals[4] = {m_tot.days, m_tot.books, (unsigned long)m_tot.chapters, (unsigned long)m_tot.turns};
    for (int i = 0; i < 4; ++i) {
        int cx = strip.x + (i * 2 + 1) * strip.width / 8;
        if (i > 0) fill_rect(fb, strip.x + i * strip.width / 4, strip.y + 12, 1, 40, INK_RULE);
        char line[32];
        snprintf(line, sizeof(line), "%lu %s", m_vals[i], i == 0 ? ui_tr("天") : (i == 1 ? ui_tr("本") : (i == 2 ? ui_tr("章") : ui_tr("次"))));
        fitted_ink(fb, cx, strip.y + 20, 25, line, 144, EPD_DRAW_ALIGN_CENTER, INK_BLACK);
        text_ink(fb, cx, strip.y + 47, 21, m_lbls[i], EPD_DRAW_ALIGN_CENTER, INK_BLACK);
    }

    // 星期栏 + 6行热力感月历 / Weekday row + 6-row intensity-aware calendar
    for (int col = 0; col < 7; ++col) {
        int cx = 36 + (2 * col + 1) * 612 / 14;
        text_ink(fb, cx, 318, 23, k_week_short[col], EPD_DRAW_ALIGN_CENTER, INK_BLACK);
    }

    for (int day = 1; day <= m_info.days; ++day) {
        int idx = m_info.first_weekday + day - 1;
        int cx = 36 + (2 * (idx % 7) + 1) * 612 / 14;
        int cy = 360 + (idx / 7) * 46;
        EpdRect box = {cx - 32, cy - 20, 64, 40};
        bool future = is_cur_month && day > today->day;
        bool is_today = is_cur_month && day == today->day;
        bool chosen = !future && (unsigned)day == sel_day;
        reading_journal_totals_t dt = future ? (reading_journal_totals_t){0} : reading_stats_month_totals(cal_m, (unsigned)day);
        unsigned lv = heatmap_level((uint32_t)(dt.milliseconds > UINT32_MAX ? UINT32_MAX : dt.milliseconds),
                                    READING_STATS_METRIC_DURATION);
        if (chosen) {
            ui_fill_round_rect_raw(fb, box, 10, INK_BLACK);
        } else if (lv >= 2u) {
            // 有一定阅读时长的日子用清晰灰底，兼顾黑字可读性与月度节奏感。
            // Visible gray tint on active reading days preserves crisp black numerals while showing rhythm.
            ui_fill_round_rect_raw(fb, box, 10, lv >= 3u ? 0xCC : 0xDD);
        }
        if (is_today && !chosen) {
            ui_draw_round_rect_raw(fb, box, 10, INK_BLACK);
            ui_draw_round_rect_raw(fb, ui_inset_rect(box, 1), 9, INK_BLACK);
        }
        char num[16];
        snprintf(num, sizeof(num), "%d", day);
        text_ink(fb, cx, cy - 2, 24, num, EPD_DRAW_ALIGN_CENTER,
                 chosen ? INK_WHITE : (future ? 0x77 : INK_BLACK));
        // 底部阅读指示点/条：无字遮挡，清晰标识强度 / Bottom intensity dot/bar
        if (!future && dt.books > 0) {
            int bar_w = lv >= 3u ? 18 : (lv == 2u ? 12 : 6);
            fill_rect(fb, cx - bar_w / 2, cy + 13, bar_w, 3, chosen ? INK_WHITE : INK_BLACK);
        }
    }

    // 日历微图例 / Calendar micro-legend
    fill_rect(fb, 36, 636, 14, 3, INK_BLACK);
    text_ink(fb, 58, 637, 22, "有阅读", EPD_DRAW_ALIGN_LEFT, INK_BLACK);
    ui_draw_round_rect_raw(fb, (EpdRect){148, 629, 16, 16}, 4, INK_BLACK);
    text_ink(fb, 172, 637, 22, "今天", EPD_DRAW_ALIGN_LEFT, INK_BLACK);
    text_ink(fb, 648, 637, 22, "点击书目查看单书统计", EPD_DRAW_ALIGN_RIGHT, INK_BLACK);
    fill_rect(fb, 36, 658, 612, 1, INK_RULE);

    // 下半区标题 + 「当日 / 本月」切换胶囊 / Lower list header + Day/Month mode pill
    static const char *const k_modes[2] = {"当日", "本月"};
    draw_segment_pill(fb, cal_mode_pill_rect(), k_modes, 2u, st->cal_show_month_books ? 1u : 0u, 22);

    if (!st->cal_show_month_books) {
        int wd = (m_info.first_weekday + (int)sel_day - 1) % 7;
        reading_journal_totals_t dt = reading_stats_month_totals(cal_m, sel_day);
        char head[96], d_dur[32];
        format_duration_short(dt.milliseconds, d_dur, sizeof(d_dur));
        snprintf(head, sizeof(head), ui_tr("%d月%u日 %s · %s"), m_info.month, sel_day, ui_tr(k_week_full[wd]), d_dur);
        fitted_ink(fb, 36, 692, 24, head, 400, EPD_DRAW_ALIGN_LEFT, INK_BLACK);

        if (!dt.books) {
            draw_empty_state(fb, 890,
                             (is_cur_month && sel_day == (unsigned)today->day) ? "今天还没有阅读记录" : "这天没有阅读记录",
                             "切换到「本月」可查看当月全部书单");
        } else {
            unsigned pages = (dt.books + 2u) / 3u;
            unsigned page = st->cal_page < pages ? st->cal_page : 0;
            for (unsigned i = 0; i < 3u; ++i) {
                const reading_journal_record_t *r = reading_stats_month_at(cal_m, sel_day, page * 3u + i);
                if (!r) break;
                EpdRect row = cal_book_row_rect(i);
                char r_dur[32], prog[40], meta[128];
                format_duration_short(r->milliseconds, r_dur, sizeof(r_dur));
                int dur_w = ui_text_fixed_width_px(23, r_dur);
                ellipsize_raw(fb, row.x, row.y + 26, 27, r->title, 612 - dur_w - 42, INK_BLACK);
                text_ink(fb, row.x + row.width - 26, row.y + 26, 23, r_dur, EPD_DRAW_ALIGN_RIGHT, INK_BLACK);
                ui_draw_icon(fb, row.x + row.width - 8, row.y + 26, 20, UI_ICON_CHEVRON_RIGHT, INK_MUTED);

                format_progress_span(r->start_pct, r->end_pct, r->milliseconds, r->turns, prog, sizeof(prog));
                if (prog[0])
                    snprintf(meta, sizeof(meta), ui_tr("进度 %s · %u 章 · 翻页 %lu 次"), prog, r->chapters, (unsigned long)r->turns);
                else
                    snprintf(meta, sizeof(meta), ui_tr("%u 章 · 翻页 %lu 次"), r->chapters, (unsigned long)r->turns);
                fitted_ink(fb, row.x, row.y + 68, 23, meta, 590, EPD_DRAW_ALIGN_LEFT, INK_BLACK);
                if (i < 2u && reading_stats_month_at(cal_m, sel_day, page * 3u + i + 1u))
                    fill_rect(fb, row.x, row.y + row.height + 2, row.width, 1, INK_TRACK);
            }
            draw_pager_row(fb, page, pages);
        }
    } else {
        unsigned bcount = reading_stats_month_books(cal_m, 0, NULL, 0);
        char head[64];
        snprintf(head, sizeof(head), ui_tr("%d月共读 %u 本书"), m_info.month, bcount);
        fitted_ink(fb, 36, 692, 24, head, 400, EPD_DRAW_ALIGN_LEFT, INK_BLACK);

        if (!bcount) {
            draw_empty_state(fb, 890, "本月还没有阅读记录", "阅读后将自动按月归档统计");
        } else {
            unsigned pages = (bcount + 2u) / 3u;
            unsigned page = st->cal_page < pages ? st->cal_page : 0;
            reading_stats_month_book_t books[3];
            (void)reading_stats_month_books(cal_m, page * 3u, books, 3u);
            for (unsigned i = 0; i < 3u; ++i) {
                unsigned idx = page * 3u + i;
                if (idx >= bcount) break;
                const reading_stats_month_book_t *b = &books[i];
                EpdRect row = cal_book_row_rect(i);
                char b_dur[32], prog[40], meta[128];
                format_duration_short(b->milliseconds, b_dur, sizeof(b_dur));
                int dur_w = ui_text_fixed_width_px(23, b_dur);
                ellipsize_raw(fb, row.x, row.y + 26, 27, b->title, 612 - dur_w - 42, INK_BLACK);
                text_ink(fb, row.x + row.width - 26, row.y + 26, 23, b_dur, EPD_DRAW_ALIGN_RIGHT, INK_BLACK);
                ui_draw_icon(fb, row.x + row.width - 8, row.y + 26, 20, UI_ICON_CHEVRON_RIGHT, INK_MUTED);

                format_progress_span(b->start_pct, b->end_pct, b->milliseconds, b->turns, prog, sizeof(prog));
                if (prog[0])
                    snprintf(meta, sizeof(meta), ui_tr("%u 天 · 进度 %s · %lu 章 · 翻页 %lu 次"),
                             b->days, prog, (unsigned long)b->chapters, (unsigned long)b->turns);
                else
                    snprintf(meta, sizeof(meta), ui_tr("%u 天 · %lu 章 · 翻页 %lu 次"),
                             b->days, (unsigned long)b->chapters, (unsigned long)b->turns);
                fitted_ink(fb, row.x, row.y + 68, 23, meta, 590, EPD_DRAW_ALIGN_LEFT, INK_BLACK);
                if (i < 2u && idx + 1u < bcount)
                    fill_rect(fb, row.x, row.y + row.height + 2, row.width, 1, INK_TRACK);
            }
            draw_pager_row(fb, page, pages);
        }
    }
}

/* ---- Tab 2: 图表（大屏热力/柱状/趋势 + 跨度 + 指标） / Tab 2: Full-Screen Charts ---- */

static void render_tab_chart(uint8_t *fb, const reading_stats_ui_state_t *st,
                             const reading_journal_model_t *model,
                             const reading_journal_date_t *today) {
    static const char *const k_styles[3] = {"热力图", "柱状图", "趋势图"};
    static const char *const k_metrics[2] = {"时长", "翻页"};
    draw_segment_pill(fb, chart_style_pill_rect(), k_styles, 3u, (unsigned)st->chart_style, 21);
    draw_segment_pill(fb, chart_metric_pill_rect(), k_metrics, 2u, (unsigned)st->chart_metric, 21);

    // 范围切换栏 / Range selector bar
    bool is_heat = (st->chart_style == READING_STATS_STYLE_HEATMAP);
    unsigned range_count = is_heat ? 2u : 3u;
    unsigned active_range = (unsigned)st->chart_range;
    if (active_range >= range_count) active_range = 0;
    const char *r_labels[3];
    if (is_heat) {
        r_labels[0] = "近16周";
        r_labels[1] = "近24周";
        r_labels[2] = "";
    } else {
        r_labels[0] = "近14天";
        r_labels[1] = "近30天";
        r_labels[2] = "近12月";
    }
    for (unsigned i = 0; i < range_count; ++i) {
        EpdRect rt = chart_range_tab_rect(i);
        bool on = (i == active_range);
        text_ink(fb, rt.x + rt.width / 2, rt.y + 18, 22, r_labels[i], EPD_DRAW_ALIGN_CENTER,
                 on ? INK_BLACK : INK_MID);
        if (on) fill_rect(fb, rt.x + 18, rt.y + 36, rt.width - 36, 3, INK_BLACK);
    }

    // 计算当前窗口聚合统计（热力图严格对齐整周起点） / Compute window KPI totals aligned to heatmap start
    unsigned window_days = 14u;
    int32_t start_serial;
    if (is_heat) {
        unsigned wks = active_range == 0 ? 16u : 24u;
        int32_t this_mon = today->serial - today->weekday;
        start_serial = this_mon - (int32_t)(wks - 1u) * 7;
        window_days = (unsigned)(today->serial - start_serial + 1);
    } else if (active_range == 0) {
        window_days = 14u;
        start_serial = today->serial - (int32_t)window_days + 1;
    } else if (active_range == 1) {
        window_days = 30u;
        start_serial = today->serial - (int32_t)window_days + 1;
    } else {
        window_days = 365u;
        start_serial = today->serial - (int32_t)window_days + 1;
    }
    reading_journal_date_t start_d;
    char span_s[48] = "";
    if (reading_stats_date_from_serial(start_serial, &start_d)) {
        snprintf(span_s, sizeof(span_s), "%02d.%02d - %02d.%02d",
                 start_d.month, start_d.day, today->month, today->day);
        text_ink(fb, 648, 250, 22, span_s, EPD_DRAW_ALIGN_RIGHT, INK_BLACK);
    }
    fill_rect(fb, 36, 276, 612, 1, INK_RULE);

    uint64_t total_ms = 0;
    uint32_t total_turns = 0, total_chapters = 0;
    uint32_t peak_ms = 0, peak_turns = 0;
    unsigned active_days = 0;
    for (unsigned i = 0; i < model->day_count; ++i) {
        const reading_stats_day_t *d = &model->days[i];
        if (d->serial < start_serial || d->serial > today->serial) continue;
        total_ms += d->milliseconds;
        total_turns += d->turns;
        total_chapters += d->chapters;
        if (d->milliseconds > peak_ms) peak_ms = d->milliseconds;
        if (d->turns > peak_turns) peak_turns = d->turns;
        if (d->milliseconds > 0 || d->turns > 0 || d->books > 0) ++active_days;
    }

    // 窗口主视觉 KPI / Hero window KPI
    if (st->chart_metric == READING_STATS_METRIC_DURATION) {
        text_ink(fb, 36, 304, 24, "周期累计时长", EPD_DRAW_ALIGN_LEFT, INK_BLACK);
        draw_hero_duration(fb, 36, 356, total_ms, 56, 25, 380, INK_WHITE);
        char s1[48], s2[48];
        snprintf(s1, sizeof(s1), ui_tr("日均 %llu 分钟"), (unsigned long long)(total_ms / 60000u / window_days));
        snprintf(s2, sizeof(s2), ui_tr("单日最高 %lu 分钟"), (unsigned long)(peak_ms / 60000u));
        text_ink(fb, 648, 336, 23, s1, EPD_DRAW_ALIGN_RIGHT, INK_BLACK);
        text_ink(fb, 648, 370, 23, s2, EPD_DRAW_ALIGN_RIGHT, INK_BLACK);
    } else {
        text_ink(fb, 36, 304, 24, "周期累计翻页", EPD_DRAW_ALIGN_LEFT, INK_BLACK);
        char big[32];
        snprintf(big, sizeof(big), "%lu", (unsigned long)total_turns);
        text_ink(fb, 36, 356, 56, big, EPD_DRAW_ALIGN_LEFT, INK_BLACK);
        int bw = ui_text_fixed_width_px(56, big);
        text_ink(fb, 36 + bw + 8, 366, 25, "次", EPD_DRAW_ALIGN_LEFT, INK_BLACK);
        char s1[48], s2[48];
        snprintf(s1, sizeof(s1), ui_tr("日均 %lu 次"), (unsigned long)(total_turns / window_days));
        snprintf(s2, sizeof(s2), ui_tr("单日最高 %lu 次"), (unsigned long)peak_turns);
        text_ink(fb, 648, 336, 23, s1, EPD_DRAW_ALIGN_RIGHT, INK_BLACK);
        text_ink(fb, 648, 370, 23, s2, EPD_DRAW_ALIGN_RIGHT, INK_BLACK);
    }

    // 与首页视觉完全统一的通栏无框图表区（全宽 612px，杜绝横向挤压）
    // Full-width 612px borderless editorial chart band matching Home widget proportions.
    fill_rect(fb, 36, 400, 612, 1, INK_RULE);
    EpdRect inner = {36, 412, 612, 332};
    if (is_heat) {
        draw_heatmap_grid(fb, inner, model, today, st->chart_metric, active_range == 0 ? 16u : 24u, true);
    } else if (active_range == 2u) {
        uint32_t vals[12];
        char labels[12][16];
        collect_monthly_series(model, today, st->chart_metric, vals, labels);
        if (st->chart_style == READING_STATS_STYLE_BAR)
            draw_bar_series(fb, inner, vals, labels, 12u, st->chart_metric, "近12个月趋势", true);
        else
            draw_curve_series(fb, inner, vals, labels, 12u, st->chart_metric, "近12个月趋势", true);
    } else {
        unsigned n = active_range == 0 ? 14u : 30u;
        uint32_t vals[30];
        char labels[30][16];
        collect_daily_series(model, today, n, st->chart_metric, vals, labels);
        const char *ct = active_range == 0 ? "近14天分布" : "近30天分布";
        if (st->chart_style == READING_STATS_STYLE_BAR)
            draw_bar_series(fb, inner, vals, labels, n, st->chart_metric, ct, true);
        else
            draw_curve_series(fb, inner, vals, labels, n, st->chart_metric, ct, true);
    }
    fill_rect(fb, 36, 756, 612, 1, INK_RULE);

    // 底部 2×2 高对比瑞士极简 KPI 卡片（大号加粗） / Bottom 2x2 high-contrast KPI cards
    reading_streak_view_t sv = reading_journal_streak_view(model, today);
    const char *c_title[4] = {"活跃天数", "连续达标", "累计翻页", "阅读书籍"};
    char c_val[4][32], c_sub[4][48];
    snprintf(c_val[0], sizeof(c_val[0]), ui_tr("%u 天"), active_days);
    snprintf(c_sub[0], sizeof(c_sub[0]), ui_tr("占比 %u%%"), window_days ? (active_days * 100u / window_days) : 0u);
    snprintf(c_val[1], sizeof(c_val[1]), ui_tr("%u 天"), sv.valid ? sv.days : 0u);
    snprintf(c_sub[1], sizeof(c_sub[1]), "%s", ui_tr("每日 30 分钟目标"));
    snprintf(c_val[2], sizeof(c_val[2]), ui_tr("%lu 次"), (unsigned long)total_turns);
    snprintf(c_sub[2], sizeof(c_sub[2]), ui_tr("活跃日均 %lu 次"), active_days ? (unsigned long)(total_turns / active_days) : 0ul);
    snprintf(c_val[3], sizeof(c_val[3]), ui_tr("%u 本"), model->book_count);
    snprintf(c_sub[3], sizeof(c_sub[3]), ui_tr("周期 %lu 章"), (unsigned long)total_chapters);

    for (int i = 0; i < 4; ++i) {
        EpdRect card = {36 + (i % 2) * 314, 780 + (i / 2) * 150, 298, 134};
        ui_fill_round_rect_raw(fb, card, 14, INK_WHITE);
        ui_draw_round_rect_raw(fb, card, 14, INK_RULE);
        text_ink(fb, card.x + 22, card.y + 30, 24, c_title[i], EPD_DRAW_ALIGN_LEFT, INK_BLACK);
        fitted_ink(fb, card.x + 22, card.y + 72, 38, c_val[i], card.width - 44, EPD_DRAW_ALIGN_LEFT, INK_BLACK);
        fitted_ink(fb, card.x + 22, card.y + 110, 22, c_sub[i], card.width - 44, EPD_DRAW_ALIGN_LEFT, INK_BLACK);
    }
}

/* ---- Tab 3: 书籍统计列表 / Tab 3: All-Books List ---- */

static void render_tab_books(uint8_t *fb, const reading_stats_ui_state_t *st,
                             const reading_journal_model_t *model) {
    char count_s[48];
    snprintf(count_s, sizeof(count_s), ui_tr("共统计 %u 本书"), model->book_count);
    text_ink(fb, 36, 194, 24, count_s, EPD_DRAW_ALIGN_LEFT, INK_SLATE);
    static const char *const k_sorts[3] = {"最近", "时长", "翻页"};
    draw_segment_pill(fb, book_sort_pill_rect(), k_sorts, 3u, (unsigned)st->book_sort, 20);
    fill_rect(fb, 36, 228, 612, 1, INK_TRACK);

    if (!model->book_count) {
        draw_empty_state(fb, 580, "还没有书籍统计记录", "开始阅读后将自动按书籍累计时长、进度与翻页");
        return;
    }

    unsigned indices[READING_STATS_MAX_BOOKS];
    unsigned total = reading_stats_sort_books(model, st->book_sort, indices, READING_STATS_MAX_BOOKS);
    unsigned pages = (total + 4u) / 5u;
    unsigned page = st->book_page < pages ? st->book_page : 0;

    for (unsigned i = 0; i < 5u; ++i) {
        unsigned pos = page * 5u + i;
        if (pos >= total) break;
        const reading_stats_book_t *b = &model->books[indices[pos]];
        EpdRect row = book_list_row_rect(i);

        // 书名 + 右侧箭头 / Book title + chevron
        ellipsize_raw(fb, row.x, row.y + 30, 30, b->title, 560, INK_BLACK);
        ui_draw_icon(fb, row.x + row.width - 10, row.y + 30, 22, UI_ICON_CHEVRON_RIGHT, INK_MID);

        // 极简进度条 + 百分比 / Editorial progress bar + percentage
        int bar_w = 510;
        EpdRect track = {row.x, row.y + 68, bar_w, 8};
        ui_fill_round_rect_raw(fb, track, 4, INK_TRACK);
        uint8_t pct = b->last_pct != READING_STATS_PCT_UNKNOWN ? b->last_pct : 0;
        if (pct > 0) {
            int fill_w = (bar_w * (int)pct) / 100;
            if (fill_w < 8) fill_w = 8;
            ui_fill_round_rect_raw(fb, (EpdRect){track.x, track.y, fill_w, track.height}, 4, INK_CHARCOAL);
        }
        char pct_s[16];
        if (b->last_pct != READING_STATS_PCT_UNKNOWN) snprintf(pct_s, sizeof(pct_s), "%u%%", (unsigned)b->last_pct);
        else snprintf(pct_s, sizeof(pct_s), "--");
        text_ink(fb, row.x + row.width, row.y + 72, 23, pct_s, EPD_DRAW_ALIGN_RIGHT, INK_BLACK);

        // 汇总数据行 / Summary metrics line
        char dur[32], meta[160];
        format_duration_short(b->total_ms, dur, sizeof(dur));
        snprintf(meta, sizeof(meta), ui_tr("%s · %u 天 · 翻页 %lu 次 · %lu 章"),
                 dur, b->reading_days, (unsigned long)b->total_turns, (unsigned long)b->total_chapters);
        fitted_ink(fb, row.x, row.y + 114, 24, meta, 612, EPD_DRAW_ALIGN_LEFT, INK_BLACK);

        if (i < 4u && pos + 1u < total) fill_rect(fb, row.x, row.y + row.height + 4, row.width, 1, INK_TRACK);
    }
    draw_pager_row(fb, page, pages);
}

/* ---- 二级页：单书统计详情（总计 + 高亮阅读日期的专属月历 + 当日记录） ---- */
/* ---- Subview: Per-Book Statistics Detail ---- */

static void render_book_detail(uint8_t *fb, const reading_stats_ui_state_t *st,
                               const reading_stats_book_detail_t *detail,
                               const reading_journal_date_t *today) {
    // 顶部返回 + 打开阅读按钮 / Top bar: Back + Open Reader pill
    ui_draw_icon(fb, 52, 108, 28, UI_ICON_CHEVRON_LEFT, INK_BLACK);
    text_ink(fb, 76, 108, 28, "返回", EPD_DRAW_ALIGN_LEFT, INK_BLACK);
    if (detail && detail->valid) {
        if (detail->file_exists) {
            EpdRect btn = detail_open_btn_rect();
            ui_fill_round_rect_raw(fb, btn, 25, INK_BLACK);
            text_ink(fb, btn.x + btn.width / 2, btn.y + btn.height / 2, 22, "打开阅读", EPD_DRAW_ALIGN_CENTER, INK_WHITE);
        } else {
            text_ink(fb, 648, 108, 21, "已移出书架", EPD_DRAW_ALIGN_RIGHT, INK_MUTED);
        }
    }
    fill_rect(fb, 36, 152, 612, 1, INK_TRACK);

    if (!detail || !detail->valid) {
        draw_empty_state(fb, 560, "未找到该书统计记录", "返回列表查看其他书籍");
        return;
    }

    const reading_stats_book_t *b = &detail->book;
    // 书名与首读/最近日期 / Title & first/last read dates
    ellipsize_raw(fb, 36, 188, 34, b->title, 612, INK_BLACK);
    reading_journal_date_t d_first, d_last;
    char span[96] = "";
    if (reading_stats_date_from_serial(b->first_day, &d_first) &&
        reading_stats_date_from_serial(b->last_day, &d_last)) {
        snprintf(span, sizeof(span), ui_tr("首读 %d.%02d.%02d · 最近 %d.%02d.%02d"),
                 d_first.year, d_first.month, d_first.day, d_last.year, d_last.month, d_last.day);
        text_ink(fb, 36, 224, 23, span, EPD_DRAW_ALIGN_LEFT, INK_BLACK);
    }

    // 大号进度条 + 进度推进 / Progress bar & delta
    EpdRect track = {36, 254, 512, 12};
    ui_fill_round_rect_raw(fb, track, 6, INK_TRACK);
    if (b->last_pct != READING_STATS_PCT_UNKNOWN && b->last_pct > 0) {
        int fw = (track.width * (int)b->last_pct) / 100;
        if (fw < 12) fw = 12;
        ui_fill_round_rect_raw(fb, (EpdRect){track.x, track.y, fw, track.height}, 6, INK_BLACK);
    }
    char pct_s[16];
    if (b->last_pct != READING_STATS_PCT_UNKNOWN) snprintf(pct_s, sizeof(pct_s), "%u%%", (unsigned)b->last_pct);
    else snprintf(pct_s, sizeof(pct_s), "--");
    text_ink(fb, 648, 260, 28, pct_s, EPD_DRAW_ALIGN_RIGHT, INK_BLACK);

    char prog_span[48];
    format_progress_span(b->first_pct, b->last_pct, b->total_ms, b->total_turns, prog_span, sizeof(prog_span));
    if (prog_span[0]) {
        char p_lbl[80];
        snprintf(p_lbl, sizeof(p_lbl), ui_tr("累计进度 %s"), prog_span);
        text_ink(fb, 36, 286, 22, p_lbl, EPD_DRAW_ALIGN_LEFT, INK_BLACK);
    }

    // 4 列核心指标条 / 4-column hero stats strip
    EpdRect strip = {36, 308, 612, 66};
    ui_fill_round_rect_raw(fb, strip, 14, INK_WHITE);
    ui_draw_round_rect_raw(fb, strip, 14, INK_RULE);
    char k_vals[4][32];
    format_duration_short(b->total_ms, k_vals[0], sizeof(k_vals[0]));
    snprintf(k_vals[1], sizeof(k_vals[1]), ui_tr("%u 天"), b->reading_days);
    snprintf(k_vals[2], sizeof(k_vals[2]), ui_tr("%lu 次"), (unsigned long)b->total_turns);
    snprintf(k_vals[3], sizeof(k_vals[3]), ui_tr("%lu 章"), (unsigned long)b->total_chapters);
    const char *k_lbls[4] = {"总时长", "阅读天数", "总翻页", "已读章节"};
    for (int i = 0; i < 4; ++i) {
        int cx = strip.x + (i * 2 + 1) * strip.width / 8;
        if (i > 0) fill_rect(fb, strip.x + i * strip.width / 4, strip.y + 14, 1, 38, INK_RULE);
        fitted_ink(fb, cx, strip.y + 23, 24, k_vals[i], 144, EPD_DRAW_ALIGN_CENTER, INK_BLACK);
        text_ink(fb, cx, strip.y + 51, 20, k_lbls[i], EPD_DRAW_ALIGN_CENTER, INK_BLACK);
    }

    // 专属「阅读日历」区：高亮在哪几天看过这本书 / Dedicated calendar showing exact reading days
    uint32_t ym = st->detail_month;
    if (!ym && today && today->serial) ym = (uint32_t)(today->year * 100 + today->month);
    reading_journal_date_t m_info;
    if (!reading_stats_month_info(ym, &m_info)) return;

    unsigned month_read_days = 0;
    for (unsigned i = 0; i < detail->day_count; ++i) {
        if (detail->days[i].month == ym) ++month_read_days;
    }
    text_ink(fb, 36, 416, 27, "阅读日历", EPD_DRAW_ALIGN_LEFT, INK_BLACK);
    char m_cnt[40];
    snprintf(m_cnt, sizeof(m_cnt), ui_tr("本月读过 %u 天"), month_read_days);
    text_ink(fb, 158, 418, 22, m_cnt, EPD_DRAW_ALIGN_LEFT, INK_BLACK);

    uint32_t today_ym = (today && today->serial) ? (uint32_t)(today->year * 100 + today->month) : 999912u;
    bool can_prev = reading_stats_month_step(ym, -1) != 0;
    bool can_next = ym < today_ym;
    ui_draw_icon(fb, 432, 416, 22, UI_ICON_CHEVRON_LEFT, can_prev ? INK_BLACK : INK_RULE);
    char m_lbl[24];
    snprintf(m_lbl, sizeof(m_lbl), ui_tr("%d年%d月"), m_info.year, m_info.month);
    text_ink(fb, 531, 416, 23, m_lbl, EPD_DRAW_ALIGN_CENTER, INK_BLACK);
    ui_draw_icon(fb, 630, 416, 22, UI_ICON_CHEVRON_RIGHT, can_next ? INK_BLACK : INK_RULE);

    // 星期栏加黑确保单书日历实屏清晰 / Crisp weekday header on single-book calendar
    for (int col = 0; col < 7; ++col) {
        int cx = 36 + (2 * col + 1) * 612 / 14;
        text_ink(fb, cx, 456, 22, k_week_short[col], EPD_DRAW_ALIGN_CENTER, INK_BLACK);
    }

    for (int day = 1; day <= m_info.days; ++day) {
        int idx = m_info.first_weekday + day - 1;
        int cx = 36 + (2 * (idx % 7) + 1) * 612 / 14;
        int cy = 498 + (idx / 7) * 48;
        EpdRect box = {cx - 30, cy - 20, 60, 40};
        const reading_stats_book_day_t *rec = reading_stats_book_detail_find_day(detail, ym, (unsigned)day);
        bool chosen = (st->detail_day == (unsigned)day);
        if (chosen) {
            ui_fill_round_rect_raw(fb, box, 10, INK_BLACK);
        } else if (rec) {
            unsigned lv = heatmap_level(rec->milliseconds, READING_STATS_METRIC_DURATION);
            ui_fill_round_rect_raw(fb, box, 10, lv >= 3u ? 0x55 : 0xBB);
        }
        char num[16];
        snprintf(num, sizeof(num), "%d", day);
        uint8_t ink = chosen ? INK_WHITE : (rec ? (heatmap_level(rec->milliseconds, READING_STATS_METRIC_DURATION) >= 3u ? INK_WHITE : INK_BLACK) : INK_MUTED);
        text_ink(fb, cx, cy - 1, 23, num, EPD_DRAW_ALIGN_CENTER, ink);
    }

    // 下方当日单书明细卡片 / Selected day detail card for this book
    EpdRect card = {36, 796, 612, 286};
    ui_fill_round_rect_raw(fb, card, 16, INK_TINT);
    ui_draw_round_rect_raw(fb, card, 16, INK_RULE);

    unsigned show_day = st->detail_day;
    if (!show_day || show_day > (unsigned)m_info.days) show_day = 1u;
    int wd = (m_info.first_weekday + (int)show_day - 1) % 7;
    char day_h[64];
    snprintf(day_h, sizeof(day_h), ui_tr("%d年%d月%u日 %s"), m_info.year, m_info.month, show_day, ui_tr(k_week_full[wd]));
    text_ink_on(fb, card.x + 24, card.y + 34, 24, day_h, EPD_DRAW_ALIGN_LEFT, INK_BLACK, INK_TINT);
    text_ink_on(fb, card.x + card.width - 24, card.y + 34, 20, "当日记录", EPD_DRAW_ALIGN_RIGHT, INK_MID, INK_TINT);
    fill_rect(fb, card.x + 24, card.y + 60, card.width - 48, 1, INK_RULE);

    const reading_stats_book_day_t *rec = reading_stats_book_detail_find_day(detail, ym, show_day);
    if (rec) {
        draw_hero_duration(fb, card.x + 24, card.y + 124, rec->milliseconds, 50, 22, 540, INK_TINT);
        char prog[48], line1[96], line2[96];
        format_progress_span(rec->start_pct, rec->end_pct, rec->milliseconds, rec->turns, prog, sizeof(prog));
        if (prog[0]) snprintf(line1, sizeof(line1), ui_tr("进度 %s"), prog);
        else snprintf(line1, sizeof(line1), ui_tr("进度 未记录"));
        text_ink_on(fb, card.x + 24, card.y + 192, 25, line1, EPD_DRAW_ALIGN_LEFT, INK_CHARCOAL, INK_TINT);
        snprintf(line2, sizeof(line2), ui_tr("翻页 %lu 次 · 阅读 %u 章"), (unsigned long)rec->turns, rec->chapters);
        text_ink_on(fb, card.x + 24, card.y + 240, 23, line2, EPD_DRAW_ALIGN_LEFT, INK_MID, INK_TINT);
    } else {
        text_ink_on(fb, 342, card.y + 150, 26, "当天未阅读此书", EPD_DRAW_ALIGN_CENTER, INK_SLATE, INK_TINT);
        text_ink_on(fb, 342, card.y + 196, 20, "点击带灰底标记的日期查看记录", EPD_DRAW_ALIGN_CENTER, INK_MID, INK_TINT);
    }
}

/* ---- 全屏统一渲染入口 / Full-screen Detail Entry ---- */

void ui_reading_stats_detail(uint8_t *fb, const reading_stats_ui_state_t *st,
                             const reading_journal_model_t *model,
                             const reading_stats_month_t *cal_month,
                             const reading_stats_book_detail_t *book_detail,
                             const reading_journal_date_t *today,
                             bool card_ready, const char *notice) {
    if (!st) return;
    if (st->book_detail_open) {
        render_book_detail(fb, st, book_detail, today);
        draw_footer_bar(fb);
        return;
    }
    draw_top_header(fb, st->tab);
    if (!card_ready) {
        draw_empty_state(fb, 560, "未检测到存储卡", "请插入存储卡查看阅读统计");
        draw_footer_bar(fb);
        return;
    }
    if (!today || !today->serial) {
        draw_empty_state(fb, 560, "日期未校准", "请先校准日期和时间");
        draw_footer_bar(fb);
        return;
    }
    if (st->tab == READING_STATS_TAB_CALENDAR) {
        render_tab_calendar(fb, st, cal_month, today);
    } else if (st->tab == READING_STATS_TAB_CHART) {
        render_tab_chart(fb, st, model, today);
    } else {
        render_tab_books(fb, st, model);
    }
    if (notice && *notice) {
        fitted_ink(fb, 342, 1102, 18, notice, 612, EPD_DRAW_ALIGN_CENTER, INK_MID);
    }
    draw_footer_bar(fb);
}

/* ---- 统一几何命中测试 / Unified Geometric Hit-Testing ---- */

static bool in_rect(EpdRect r, int x, int y) {
    return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height;
}

ui_reading_stats_hit_t ui_reading_stats_hit(const reading_stats_ui_state_t *st,
                                            const reading_journal_model_t *model,
                                            const reading_stats_month_t *cal_month,
                                            const reading_stats_book_detail_t *book_detail,
                                            const reading_journal_date_t *today,
                                            bool card_ready, int x, int y) {
    ui_reading_stats_hit_t none = {.kind = UI_STATS_HIT_NONE};
    if (!st) return none;

    // 双胶囊底栏（对齐天气/组件详情页）：左返回上一页，右回到首页。
    // Dual-capsule footer (aligned with Weather/Components detail): left Back, right Home.
    if (y >= UI_NAV_TOP) {
        if (x >= 36 && x < 330) return (ui_reading_stats_hit_t){.kind = UI_STATS_HIT_BACK};
        if (x >= 354 && x < 648) return (ui_reading_stats_hit_t){.kind = UI_STATS_HIT_HOME};
        return none;
    }

    // 单书统计详情页命中 / Book detail subview hits
    if (st->book_detail_open) {
        if (in_rect(detail_back_rect(), x, y)) return (ui_reading_stats_hit_t){.kind = UI_STATS_HIT_BACK};
        if (book_detail && book_detail->valid && book_detail->file_exists && in_rect(detail_open_btn_rect(), x, y)) {
            return (ui_reading_stats_hit_t){.kind = UI_STATS_HIT_OPEN_READER, .book_id = book_detail->book.book};
        }
        if (in_rect(detail_prev_rect(), x, y)) return (ui_reading_stats_hit_t){.kind = UI_STATS_HIT_DETAIL_MONTH_PREV};
        if (in_rect(detail_next_rect(), x, y)) return (ui_reading_stats_hit_t){.kind = UI_STATS_HIT_DETAIL_MONTH_NEXT};
        uint32_t ym = st->detail_month ? st->detail_month : (today && today->serial ? (uint32_t)(today->year * 100 + today->month) : 0);
        reading_journal_date_t m_info;
        if (ym && reading_stats_month_info(ym, &m_info) && x >= 36 && x < 648 && y >= 474 && y < 762) {
            int col = (x - 36) * 7 / 612;
            int row = (y - 474) / 48;
            int day = row * 7 + col - m_info.first_weekday + 1;
            if (day >= 1 && day <= m_info.days)
                return (ui_reading_stats_hit_t){.kind = UI_STATS_HIT_DETAIL_DAY, .value = (unsigned)day};
        }
        return none;
    }

    // 顶部三标签命中 / Top 3-tab capsule hits
    EpdRect tabs = top_tab_rect();
    if (in_rect((EpdRect){tabs.x, tabs.y - 6, tabs.width, tabs.height + 12}, x, y)) {
        int idx = (x - tabs.x) * 3 / tabs.width;
        if (idx < 0) idx = 0;
        if (idx > 2) idx = 2;
        return (ui_reading_stats_hit_t){.kind = UI_STATS_HIT_TAB, .value = (unsigned)idx};
    }

    if (!card_ready || !today || !today->serial || !model) return none;

    if (st->tab == READING_STATS_TAB_CALENDAR) {
        if (in_rect(cal_prev_rect(), x, y)) return (ui_reading_stats_hit_t){.kind = UI_STATS_HIT_MONTH_PREV};
        if (in_rect(cal_next_rect(), x, y)) return (ui_reading_stats_hit_t){.kind = UI_STATS_HIT_MONTH_NEXT};
        EpdRect mode_pill = cal_mode_pill_rect();
        if (in_rect((EpdRect){mode_pill.x, mode_pill.y - 6, mode_pill.width, mode_pill.height + 12}, x, y)) {
            unsigned m = (x - mode_pill.x) * 2 / mode_pill.width ? 1u : 0u;
            return (ui_reading_stats_hit_t){.kind = UI_STATS_HIT_CAL_MODE, .value = m};
        }
        // 日历点击 / Calendar cell hit
        uint32_t ym = st->cal_month ? st->cal_month : (uint32_t)(today->year * 100 + today->month);
        reading_journal_date_t m_info;
        if (reading_stats_month_info(ym, &m_info) && x >= 36 && x < 648 && y >= 337 && y < 613) {
            int col = (x - 36) * 7 / 612;
            int row = (y - 337) / 46;
            int day = row * 7 + col - m_info.first_weekday + 1;
            uint32_t today_ym = (uint32_t)(today->year * 100 + today->month);
            int max_day = (ym == today_ym) ? today->day : m_info.days;
            if (day >= 1 && day <= max_day)
                return (ui_reading_stats_hit_t){.kind = UI_STATS_HIT_CAL_DAY, .value = (unsigned)day};
        }
        // 分页箭头 / Pager hits
        if (in_rect(pager_prev_rect(), x, y)) return (ui_reading_stats_hit_t){.kind = UI_STATS_HIT_PAGE_PREV};
        if (in_rect(pager_next_rect(), x, y)) return (ui_reading_stats_hit_t){.kind = UI_STATS_HIT_PAGE_NEXT};
        // 书目行点击进单书统计详情 / Book row tap -> Book Detail
        for (unsigned i = 0; i < 3u; ++i) {
            if (!in_rect(cal_book_row_rect(i), x, y)) continue;
            if (!st->cal_show_month_books) {
                const reading_journal_record_t *r = reading_stats_month_at(cal_month, st->cal_selected_day, st->cal_page * 3u + i);
                if (r) return (ui_reading_stats_hit_t){.kind = UI_STATS_HIT_OPEN_BOOK_DETAIL, .book_id = r->book};
            } else {
                reading_stats_month_book_t book;
                unsigned idx = st->cal_page * 3u + i;
                if (idx < reading_stats_month_books(cal_month, idx, &book, 1u))
                    return (ui_reading_stats_hit_t){.kind = UI_STATS_HIT_OPEN_BOOK_DETAIL, .book_id = book.book};
            }
        }
        return none;
    }

    if (st->tab == READING_STATS_TAB_CHART) {
        EpdRect sp = chart_style_pill_rect();
        if (in_rect((EpdRect){sp.x, sp.y - 6, sp.width, sp.height + 12}, x, y)) {
            int idx = (x - sp.x) * 3 / sp.width;
            if (idx < 0) idx = 0;
            if (idx > 2) idx = 2;
            return (ui_reading_stats_hit_t){.kind = UI_STATS_HIT_CHART_STYLE, .value = (unsigned)idx};
        }
        EpdRect mp = chart_metric_pill_rect();
        if (in_rect((EpdRect){mp.x, mp.y - 6, mp.width, mp.height + 12}, x, y)) {
            unsigned idx = (x - mp.x) * 2 / mp.width ? 1u : 0u;
            return (ui_reading_stats_hit_t){.kind = UI_STATS_HIT_CHART_METRIC, .value = idx};
        }
        unsigned rc = (st->chart_style == READING_STATS_STYLE_HEATMAP) ? 2u : 3u;
        for (unsigned i = 0; i < rc; ++i) {
            if (in_rect(chart_range_tab_rect(i), x, y))
                return (ui_reading_stats_hit_t){.kind = UI_STATS_HIT_CHART_RANGE, .value = i};
        }
        return none;
    }

    // Tab 3: 书籍 / Books tab hits
    EpdRect sort_p = book_sort_pill_rect();
    if (in_rect((EpdRect){sort_p.x, sort_p.y - 6, sort_p.width, sort_p.height + 12}, x, y)) {
        int idx = (x - sort_p.x) * 3 / sort_p.width;
        if (idx < 0) idx = 0;
        if (idx > 2) idx = 2;
        return (ui_reading_stats_hit_t){.kind = UI_STATS_HIT_BOOK_SORT, .value = (unsigned)idx};
    }
    if (in_rect(pager_prev_rect(), x, y)) return (ui_reading_stats_hit_t){.kind = UI_STATS_HIT_PAGE_PREV};
    if (in_rect(pager_next_rect(), x, y)) return (ui_reading_stats_hit_t){.kind = UI_STATS_HIT_PAGE_NEXT};
    unsigned indices[READING_STATS_MAX_BOOKS];
    unsigned total = reading_stats_sort_books(model, st->book_sort, indices, READING_STATS_MAX_BOOKS);
    for (unsigned i = 0; i < 5u; ++i) {
        if (!in_rect(book_list_row_rect(i), x, y)) continue;
        unsigned pos = st->book_page * 5u + i;
        if (pos < total)
            return (ui_reading_stats_hit_t){.kind = UI_STATS_HIT_OPEN_BOOK_DETAIL, .book_id = model->books[indices[pos]].book};
    }
    return none;
}
