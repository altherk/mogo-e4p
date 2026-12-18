#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 chopper1026
# SPDX-License-Identifier: GPL-3.0-only
"""中文：真实阅读统计页面交互、内置字库与4bpp瑞士极简图表绘制检查，可导出PNG预览。
English: Test real reading-stats interactions, builtin fonts and 4bpp Swiss-editorial charts, with optional PNG exports."""
import argparse
from pathlib import Path
import platform
import re
import subprocess
import tempfile

from PIL import Image
import reader_title_style_preview as host
from run_reader_baseline import toolchain

ROOT = Path(__file__).resolve().parents[1]
KIT = ROOT / "main/ui/ui_kit.c"


def source(path):
    return re.sub(r"^#include[^\n]*\n", "", (ROOT / path).read_text(), flags=re.M)


def unit():
    code = host.host_preamble().replace("#define UI_GRAY_LIGHT 224", "#define UI_GRAY_LIGHT 144")
    begin, end = code.index("static struct {void *p;"), code.index("static enum EpdRotation")
    code = code[:begin] + r'''
void *heap_caps_malloc(size_t n,int c){(void)c;return malloc(n);}
void *heap_caps_calloc(size_t n,size_t z,int c){(void)c;return calloc(n,z);}
void *heap_caps_realloc(void *p,size_t n,int c){(void)c;return realloc(p,n);}
void heap_caps_free(void *p){free(p);}
size_t heap_caps_get_free_size(int c){(void)c;return 16*1024*1024;}
size_t heap_caps_get_largest_free_block(int c){(void)c;return 16*1024*1024;}
void lock_pin_wipe(void *p,unsigned n){memset(p,0,n);}
''' + code[end:]
    code = re.sub(r"^static [^\n]*\bui_font_\w+\([^\n]*\n", "", code, flags=re.M)
    code += r'''
#undef UI_ICON_CHEVRON_RIGHT
#undef UI_ICON_CHEVRON_LEFT
#undef UI_ICON_ANIMATE_CIRCLE_CHEVRON_LEFT
#include <math.h>
#include <time.h>
#include "time/device_zone.h"
#include "app.h"
#include "esp_heap_caps.h"
#include "ui_gesture.h"
#include "ui_font.h"
#include "assets/ui_icons.h"
#include "reading_journal.h"
#include "ui_nav_layout.h"
#define UI_KEY_1 1
#define UI_KEY_2 2
#define UI_KEY_3 3
static unsigned app_settings_system_font_size(void){return 120;}
uint8_t ui_read_pixel(const uint8_t *fb,int x,int y);
static void ui_clear_page(uint8_t *f){memset(f,255,684*1216/2);}
'''
    code += host.epdiy_slices()
    code += host.function("ui_control_gray", ROOT / "main/ui/ui_kit.h")
    code += "\n".join(host.function(name, KIT) for name in (
        "clamp_radius", "draw_arc", "ui_draw_round_rect_raw", "ui_draw_round_rect",
        "ui_fill_round_rect_raw", "ui_fill_round_rect", "ui_inset_rect",
        "ui_draw_separator", "icon_row_decode", "icon_nibble", "ui_draw_icon",
        "ui_read_pixel", "ui_text_use_builtin", "ui_text_fixed_context_width_px",
        "ui_text_fixed_width_px", "ui_text_fixed_context_vc", "ui_text_fixed_vc",
        "ui_text_fixed_context_aa_vc"))
    code += r'''
static unsigned text_checks;
static int allowed_top=0,allowed_bottom=1216;
static void checked_text(uint8_t *f,int x,int y,int px,const char *s,enum EpdFontFlags align,bool white){
    if(!ui_font_has_text(s)){fprintf(stderr,"Missing glyph in built-in font: %s\n",s);abort();}
    int above=0,below=0;ui_font_measure_line_px(px,s,&above,&below);
    int width=ui_text_fixed_width_px(px,s),left=x;
    if(align==EPD_DRAW_ALIGN_CENTER)left-=width/2;else if(align==EPD_DRAW_ALIGN_RIGHT)left-=width;
    int baseline=y+(above-below)/2;
    if(left<20||left+width>epd_rotated_display_width()-20||baseline-above<allowed_top||baseline+below>=allowed_bottom){
        fprintf(stderr,"Text out of bounds: %s (%d,%d,%d), left=%d..%d, y=%d..%d allowed %d..%d\n",
                s,x,y,px,left,left+width,baseline-above,baseline+below,allowed_top,allowed_bottom);
        abort();
    }
    ++text_checks;ui_text_fixed_vc(f,x,y,px,s,align,white);
}
static void checked_aa_text(uint8_t *f,int x,int y,int px,const char *s,const char *sample,
                            enum EpdFontFlags align,uint8_t gray,uint8_t bg){
    if(!ui_font_has_text(s)){fprintf(stderr,"Missing AA glyph in built-in font: %s\n",s);abort();}
    int above=0,below=0;ui_font_measure_line_px(px,s,&above,&below);
    int width=ui_text_fixed_width_px(px,s),left=x;
    if(align==EPD_DRAW_ALIGN_CENTER)left-=width/2;else if(align==EPD_DRAW_ALIGN_RIGHT)left-=width;
    int baseline=y+(above-below)/2;
    if(left<20||left+width>epd_rotated_display_width()-20||baseline-above<allowed_top||baseline+below>=allowed_bottom){
        fprintf(stderr,"AA text out of bounds: %s (%d,%d,%d), left=%d..%d, y=%d..%d allowed %d..%d\n",
                s,x,y,px,left,left+width,baseline-above,baseline+below,allowed_top,allowed_bottom);
        abort();
    }
    ++text_checks;ui_text_fixed_context_aa_vc(f,x,y,px,s,sample,align,gray,bg);
}
#define ui_text_fixed_vc checked_text
#define ui_text_fixed_context_aa_vc checked_aa_text
'''
    code += source("main/services/reading_journal_model.c")
    code += '\n#include "ui_reading_journal.h"\n'
    code += source("main/ui/ui_reading_journal.c")
    code += '\n#include "ui_reading_streak.h"\n'
    code += source("main/ui/ui_reading_streak.c").replace("static void fitted(", "static void streak_fitted(").replace("fitted(fb,", "streak_fitted(fb,")
    code += r'''
#undef ui_text_fixed_vc
#undef ui_text_fixed_context_aa_vc
static reading_journal_model_t journal;
static reading_stats_month_t hist_nov;
static reading_stats_book_detail_t book_detail;
static reading_journal_date_t today;
static bool card_ready = true;
static uint8_t s_style_pref = 0;
static int poll_calls, flush_calls, nav = -1, open_book_calls = 0;
static char opened_book_path[288];
static bool fail_book_detail, replace_book_after_detail;

static uint8_t app_home_stats_style(void) { return s_style_pref; }
static bool app_book_request_open_from_home(const char *path) {
    ++open_book_calls;
    snprintf(opened_book_path, sizeof(opened_book_path), "%s", path ? path : "");
    return true;
}
static const reading_journal_model_t *app_reading_journal_model_stub(void) { return &journal; }
static const reading_stats_month_t *app_reading_journal_month_stub(uint32_t ym) {
    if (ym == 202611) return &hist_nov;
    return &journal.active;
}
static const reading_stats_book_detail_t *app_reading_journal_book_detail_stub(void) { return &book_detail; }
static const char *app_reading_journal_open_book_path_stub(void) {
    if (replace_book_after_detail) book_detail.file_exists = false;
    return book_detail.file_exists ? book_detail.book.path : NULL;
}
static const reading_journal_date_t *app_reading_journal_today_stub(void) { return &today; }
static bool app_reading_journal_card_ready_stub(void) { return card_ready; }
static const char *app_reading_journal_notice_stub(void) { return card_ready ? "" : "未检测到存储卡"; }
static bool app_reading_journal_poll_stub(void) { ++poll_calls; return false; }
static bool app_reading_journal_flush_stub(void) { ++flush_calls; return true; }
static void app_reading_journal_select_month_stub(uint32_t ym) { (void)ym; }
static bool app_reading_journal_load_book_detail_stub(uint64_t bid) {
    reading_stats_book_detail_clear(&book_detail);
    const reading_stats_book_t *bk = reading_stats_find_book(&journal, bid);
    if (!bk || fail_book_detail) return false;
    book_detail.book = *bk;
    book_detail.valid = true;
    book_detail.file_exists = (strstr(bk->path, "deleted") == NULL);
    (void)reading_stats_book_detail_append_month(&book_detail, &hist_nov, bid);
    (void)reading_stats_book_detail_append_month(&book_detail, &journal.active, bid);
    return true;
}
#define app_reading_journal_model app_reading_journal_model_stub
#define app_reading_journal_month app_reading_journal_month_stub
#define app_reading_journal_book_detail app_reading_journal_book_detail_stub
#define app_reading_journal_open_book_path app_reading_journal_open_book_path_stub
#define app_reading_journal_today app_reading_journal_today_stub
#define app_reading_journal_card_ready app_reading_journal_card_ready_stub
#define app_reading_journal_notice app_reading_journal_notice_stub
#define app_reading_journal_poll app_reading_journal_poll_stub
#define app_reading_journal_flush app_reading_journal_flush_stub
#define app_reading_journal_select_month app_reading_journal_select_month_stub
#define app_reading_journal_load_book_detail app_reading_journal_load_book_detail_stub

static void ui_nav_status(uint8_t *f) {
    ui_text_fixed_vc(f, 36, 40, 26, "11:28", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_fixed_vc(f, 342, 40, 24, "mogo", EPD_DRAW_ALIGN_CENTER, false);
    ui_text_fixed_vc(f, 648, 40, 26, "88%", EPD_DRAW_ALIGN_RIGHT, false);
}
static void ui_nav_request(app_ctx_t *ctx, int tab) { (void)ctx; nav = tab; }
'''
    code += source("main/apps/app_reading_journal.c")
    code += r'''
static reading_journal_date_t mk_date(int y, int m, int d) {
    struct tm t = {.tm_year = y - 1900, .tm_mon = m - 1, .tm_mday = d, .tm_hour = 12};
    reading_journal_date_t out;
    assert(reading_journal_date(((int64_t)timegm(&t) - 8 * 3600) * 1000, &out));
    return out;
}

static void save_raw(const char *dir, const char *name, const uint8_t *fb) {
    if (!dir || !*dir) return;
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.raw", dir, name);
    uint8_t *pixels = malloc(684 * 1216);
    assert(pixels);
    for (int y = 0; y < 1216; ++y) {
        for (int x = 0; x < 684; ++x) {
            pixels[y * 684 + x] = (uint8_t)(ui_read_pixel(fb, x, y) * 17u);
        }
    }
    FILE *f = fopen(path, "wb");
    assert(f && fwrite(pixels, 1, 684 * 1216, f) == 684 * 1216 && fclose(f) == 0);
    free(pixels);
}

static void seed_rich_data(void) {
    reading_journal_clear(&journal);
    reading_stats_month_clear(&hist_nov);
    hist_nov.month = 202611;
    today = mk_date(2026, 12, 7);
    (void)reading_journal_sync(&journal, &today);

    static const unsigned mins_pat[14] = {0, 22, 48, 35, 72, 18, 95, 12, 55, 40, 0, 64, 82, 58};
    static const unsigned turns_pat[14] = {0, 32, 76, 54, 118, 28, 162, 18, 88, 66, 0, 102, 134, 96};
    for (int i = 110; i >= 8; --i) {
        int32_t s = today.serial - i;
        unsigned m = mins_pat[(unsigned)i % 14u];
        unsigned t = turns_pat[(unsigned)i % 14u];
        if ((i % 9) == 0) { m = 0; t = 0; }
        if (m == 0) continue;
        reading_stats_day_t *ds = upsert_day(&journal, s);
        if (ds) {
            ds->milliseconds = m * 60000u;
            ds->turns = t;
            ds->chapters = (uint16_t)(1 + (i % 4));
            ds->books = (uint16_t)(1 + (i % 2));
        }
    }

    const char *p1 = "/sdcard/books/santi.epub";
    const char *p2 = "/sdcard/books/huozhe.epub";
    const char *p3 = "/sdcard/books/deleted-bainian.epub";
    uint64_t b1 = reading_journal_book_id(p1, 2048000);
    uint64_t b2 = reading_journal_book_id(p2, 850000);
    uint64_t b3 = reading_journal_book_id(p3, 1520000);

    int nov_days[] = {4, 6, 9, 12, 15, 18, 21, 24, 27, 29};
    uint8_t pct = 8;
    for (unsigned k = 0; k < sizeof(nov_days) / sizeof(nov_days[0]); ++k) {
        unsigned d = (unsigned)nov_days[k];
        reading_journal_date_t dd = mk_date(2026, 11, (int)d);
        uint8_t next_pct = (uint8_t)(pct + 4);
        assert(reading_stats_month_add(&hist_nov, d, b1, "三体全集", k + 1, (35 + k * 4) * 60000u, 52 + k * 6, pct, NULL, NULL));
        assert(reading_stats_month_add(&hist_nov, d, b1, "三体全集", k + 2, 10 * 60000u, 14, next_pct, NULL, NULL));
        reading_stats_day_t *ds = upsert_day(&journal, dd.serial);
        if (ds) { ds->milliseconds = (45 + k * 4) * 60000u; ds->turns = 66 + k * 6; ds->chapters = 2; ds->books = 1; }
        reading_stats_book_t *bk = upsert_book(&journal, b1, p1, "三体全集", 2048000, dd.serial);
        if (bk) {
            bk->total_ms += (45 + k * 4) * 60000u; bk->total_turns += 66 + k * 6; bk->total_chapters += 2; bk->reading_days += 1;
            if (bk->first_pct == READING_STATS_PCT_UNKNOWN) bk->first_pct = pct;
            bk->last_pct = next_pct;
        }
        pct = next_pct;
        if (k % 3 == 0) {
            assert(reading_stats_month_add(&hist_nov, d, b2, "活着", k + 1, 28 * 60000u, 44, 20 + k * 5, NULL, NULL));
            assert(reading_stats_month_add(&hist_nov, d, b2, "活着", k + 1, 0, 12, 26 + k * 5, NULL, NULL));
            reading_stats_book_t *bk2 = upsert_book(&journal, b2, p2, "活着", 850000, dd.serial);
            if (bk2) {
                bk2->total_ms += 28 * 60000u; bk2->total_turns += 56; bk2->total_chapters += 1; bk2->reading_days += 1;
                if (bk2->first_pct == READING_STATS_PCT_UNKNOWN) bk2->first_pct = 20;
                bk2->last_pct = (uint8_t)(26 + k * 5);
            }
        }
        if (k == 5 || k == 8) {
            assert(reading_stats_month_add(&hist_nov, d, b3, "百年孤独", k, 40 * 60000u, 70, 45, NULL, NULL));
            assert(reading_stats_month_add(&hist_nov, d, b3, "百年孤独", k + 1, 0, 10, 56, NULL, NULL));
            reading_stats_book_t *bk3 = upsert_book(&journal, b3, p3, "百年孤独", 1520000, dd.serial);
            if (bk3) {
                bk3->total_ms += 40 * 60000u; bk3->total_turns += 80; bk3->total_chapters += 2; bk3->reading_days += 1;
                bk3->first_pct = 45; bk3->last_pct = 56;
            }
        }
    }
    (void)ensure_month_listed(&journal, 202611);

    for (int d = 1; d <= 7; ++d) {
        reading_journal_date_t dd = mk_date(2026, 12, d);
        uint32_t m_ms = (uint32_t)(d == 4 ? 18 : (d == 7 ? 52 : 34 + d * 8)) * 60000u;
        uint32_t m_t = (uint32_t)(30 + d * 14);
        assert(reading_stats_record(&journal, &dd, p1, "三体全集", 2048000, (unsigned)(12 + d), m_ms, m_t, 50 + d * 3));
        assert(reading_stats_record(&journal, &dd, p1, "三体全集", 2048000, (unsigned)(13 + d), 0, 12, 53 + d * 3));
        if (d == 2 || d == 5 || d == 7) {
            assert(reading_stats_record(&journal, &dd, p2, "活着", 850000, (unsigned)(5 + d), 22 * 60000u, 38, 60 + d * 2));
            assert(reading_stats_record(&journal, &dd, p2, "活着", 850000, (unsigned)(6 + d), 0, 10, 65 + d * 2));
        }
        if (d == 7) {
            assert(reading_stats_record(&journal, &dd, "/sdcard/books/renjian.epub", "人间失格", 420000, 1, 14 * 60000u, 24, 12));
            assert(reading_stats_record(&journal, &dd, "/sdcard/books/renjian.epub", "人间失格", 420000, 2, 0, 8, 19));
        }
    }
    (void)reading_journal_streak_import(&journal, &today);
}

static void render_home_composite(uint8_t *fb, reading_stats_style_t style, const char *out_dir, const char *name) {
    ui_clear_page(fb);
    ui_nav_status(fb);
    reading_streak_view_t sv = reading_journal_streak_view(&journal, &today);
    ui_reading_streak_draw(fb, &sv);
    EpdRect top_slot = {0, 168, 684, 472};
    allowed_top = 168; allowed_bottom = 640;
    ui_reading_journal_widget(fb, top_slot, &journal, &today, style, "");
    EpdRect bot_slot = {0, 640, 684, 472};
    allowed_top = 640; allowed_bottom = 1112;
    ui_reading_journal_widget(fb, bot_slot, &journal, &today, (reading_stats_style_t)((style + 1) % 3), "");
    allowed_top = 0; allowed_bottom = 1216;
    ui_draw_separator(fb, UI_NAV_TOP, 0, 684, 0x90);
    ui_draw_icon(fb, 342, 1164, 44, UI_ICON_HOUSE, 0);
    save_raw(out_dir, name, fb);
}

int main(int argc, char **argv) {
    const char *out_dir = argc > 1 ? argv[1] : "";
    assert(ttf_font_open_builtin() == ESP_OK);
    uint8_t *fb = malloc(684 * 1216 / 2);
    assert(fb);
    seed_rich_data();

    EpdRect top_slot = {0, 168, 684, 472};
    assert(ui_reading_journal_widget_style_hit(top_slot, 441, 168 + 38) == READING_STATS_STYLE_HEATMAP);
    assert(ui_reading_journal_widget_style_hit(top_slot, 510, 168 + 38) == READING_STATS_STYLE_BAR);
    assert(ui_reading_journal_widget_style_hit(top_slot, 578, 168 + 38) == READING_STATS_STYLE_CURVE);
    assert(ui_reading_journal_widget_style_hit(top_slot, 120, 168 + 200) == -1);
    render_home_composite(fb, READING_STATS_STYLE_HEATMAP, out_dir, "01-home-heatmap-bar");
    render_home_composite(fb, READING_STATS_STYLE_CURVE, out_dir, "02-home-curve-heatmap");

    app_ctx_t ctx = {.fb = fb};
    enter(&ctx);
    render(&ctx, fb);
    save_raw(out_dir, "03-detail-calendar-day", fb);

    ui_gesture_event_t tap = {.type = UI_GESTURE_TAP, .x0 = 600, .y0 = 692};
    assert(gesture(&ctx, &tap) == APP_REDRAW_PAGE && s_ui.cal_show_month_books);
    render(&ctx, fb);
    save_raw(out_dir, "04-detail-calendar-month-books", fb);

    tap.x0 = 54; tap.y0 = 200;
    assert(gesture(&ctx, &tap) == APP_REDRAW_PAGE && s_ui.cal_month == 202611);
    render(&ctx, fb);
    save_raw(out_dir, "05-detail-calendar-nov-history", fb);

    tap.x0 = 495; tap.y0 = 108;
    assert(gesture(&ctx, &tap) == APP_REDRAW_PAGE && s_ui.tab == READING_STATS_TAB_CHART);
    s_ui.chart_style = READING_STATS_STYLE_HEATMAP;
    render(&ctx, fb);
    save_raw(out_dir, "06-detail-chart-heatmap", fb);

    tap.x0 = 200; tap.y0 = 195;
    assert(gesture(&ctx, &tap) == APP_REDRAW_PAGE && s_ui.chart_style == READING_STATS_STYLE_BAR);
    render(&ctx, fb);
    save_raw(out_dir, "07-detail-chart-bar", fb);

    tap.x0 = 310; tap.y0 = 195;
    assert(gesture(&ctx, &tap) == APP_REDRAW_PAGE && s_ui.chart_style == READING_STATS_STYLE_CURVE);
    tap.x0 = 190; tap.y0 = 252;
    assert(gesture(&ctx, &tap) == APP_REDRAW_PAGE && s_ui.chart_range == READING_STATS_RANGE_30D);
    render(&ctx, fb);
    save_raw(out_dir, "08-detail-chart-curve-30d", fb);

    tap.x0 = 610; tap.y0 = 195;
    assert(gesture(&ctx, &tap) == APP_REDRAW_PAGE && s_ui.chart_metric == READING_STATS_METRIC_TURNS);
    tap.x0 = 300; tap.y0 = 252;
    assert(gesture(&ctx, &tap) == APP_REDRAW_PAGE && s_ui.chart_range == READING_STATS_RANGE_12M);
    render(&ctx, fb);

    tap.x0 = 600; tap.y0 = 108;
    assert(gesture(&ctx, &tap) == APP_REDRAW_PAGE && s_ui.tab == READING_STATS_TAB_BOOKS);
    render(&ctx, fb);
    save_raw(out_dir, "09-detail-books-list", fb);

    tap.x0 = 200; tap.y0 = 280;
    fail_book_detail = true;
    assert(gesture(&ctx, &tap) == APP_REDRAW_PAGE && !s_ui.book_detail_open);
    fail_book_detail = false;
    assert(gesture(&ctx, &tap) == APP_REDRAW_PAGE && s_ui.book_detail_open);
    render(&ctx, fb);
    save_raw(out_dir, "10-detail-book-single", fb);

    tap.x0 = 432; tap.y0 = 416;
    assert(gesture(&ctx, &tap) == APP_REDRAW_PAGE && s_ui.detail_month == 202611);
    render(&ctx, fb);
    save_raw(out_dir, "11-detail-book-single-nov", fb);

    tap.x0 = 560; tap.y0 = 108;
    (void)gesture(&ctx, &tap);
    assert(open_book_calls == 1 && nav == 1 && strstr(opened_book_path, "santi.epub") != NULL);
    replace_book_after_detail = true;
    assert(gesture(&ctx, &tap) == APP_REDRAW_PAGE && open_book_calls == 1 && !book_detail.file_exists);

    // 验证双胶囊底栏命中（对齐天气组件详情页）：左胶囊返回上一页，右胶囊回到首页。
    tap.x0 = 180; tap.y0 = 1160;
    assert(gesture(&ctx, &tap) == APP_REDRAW_PAGE && !s_ui.book_detail_open && !ctx.request_return);
    tap.x0 = 500; tap.y0 = 1160;
    nav = -1;
    assert(gesture(&ctx, &tap) == APP_REDRAW_NONE && nav == 0);
    tap.x0 = 180; tap.y0 = 1160;
    assert(gesture(&ctx, &tap) == APP_REDRAW_NONE && ctx.request_return);
    ctx.request_return = false;

    s_ui.book_detail_open = true;
    app_back_result_t back = edge_back(&ctx);
    assert(back.accepted && back.redraw == APP_REDRAW_PAGE && !s_ui.book_detail_open && !ctx.request_return);
    back = edge_back(&ctx);
    assert(back.accepted && ctx.request_return);

    card_ready = false;
    enter(&ctx);
    render(&ctx, fb);
    save_raw(out_dir, "12-detail-no-card", fb);
    allowed_top = 168; allowed_bottom = 640;
    ui_reading_journal_widget(fb, top_slot, &journal, &today, READING_STATS_STYLE_HEATMAP, "未检测到存储卡");

    free(fb);
    reading_stats_book_detail_clear(&book_detail);
    reading_stats_month_clear(&hist_nov);
    reading_journal_clear(&journal);
    printf("PASS: reading stats 4bpp UI & interactions verified (%u checked text draws)\n", text_checks);
    return 0;
}
'''
    return code


def write_native_assets(work):
    (work / "miniz.h").write_text('''#pragma once
#include <stddef.h>
#include <zlib.h>
typedef struct {int state;} tinfl_decompressor;
typedef int tinfl_status;
#define TINFL_STATUS_DONE 0
#define TINFL_FLAG_PARSE_ZLIB_HEADER 1
#define TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF 4
#define tinfl_init(s) ((s)->state=0)
static inline tinfl_status tinfl_decompress(tinfl_decompressor *s,const unsigned char *in,size_t *n,unsigned char *base,unsigned char *out,size_t *m,int flags){(void)s;(void)base;(void)flags;uLongf size=*m;int result=uncompress(out,&size,in,*n);*m=size;return result==Z_OK?0:-1;}
''')
    payload = (ROOT / "main/assets/ui-hanzi.bin").read_bytes()
    with (work / "assets.c").open("a") as assets:
        assets.write('const uint8_t hanzi[] asm("_binary_ui_hanzi_bin_start")={' + ",".join(map(str, payload)) + '};\n')
        assets.write(f'asm(".globl _binary_ui_hanzi_bin_end\\n.set _binary_ui_hanzi_bin_end, _binary_ui_hanzi_bin_start + {len(payload)}");\n')


def run(output):
    if output:
        output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="journal-ui-") as directory:
        work = Path(directory)
        host.write_shims(work)
        with (work / "esp_heap_caps.h").open("a") as header:
            header.write("\nvoid *heap_caps_realloc(void *,size_t,int);\n")
        (work / "epdiy.h").write_text((work / "epdiy.h").read_text().replace(
            "EPD_DRAW_ALIGN_LEFT, EPD_DRAW_ALIGN_CENTER, EPD_DRAW_ALIGN_RIGHT",
            "EPD_DRAW_ALIGN_LEFT=2, EPD_DRAW_ALIGN_CENTER=8, EPD_DRAW_ALIGN_RIGHT=4"))
        write_native_assets(work)
        (work / "test.c").write_text(unit())
        env, compiler = toolchain(work)
        flags = compiler + [
            "-std=gnu11", "-Wall", "-Wextra", "-Werror",
            "-Wno-unused-variable", "-Wno-unused-function", "-Wno-deprecated-declarations",
            "-fsanitize=address,undefined", "-g"
        ]
        for folder in (work, ROOT / "main", ROOT / "main/ui", ROOT / "main/font", ROOT / "main/boot",
                       ROOT / "main/diagnostics", ROOT / "main/display", ROOT / "main/settings",
                       ROOT / "main/app", ROOT / "main/services"):
            flags += ["-I" + str(folder)]
        units = [work / "test.c", work / "assets.c", ROOT / "main/time/device_zone.c"] + [
            ROOT / "main/font" / name
            for name in ("ttf_font.c", "ttf_font_source.c", "ttf_block_cache.c",
                         "ttf_glyph_cache.c", "ui_font.c", "ui_hanzi.c")
        ]
        linker = "-Wl,-dead_strip" if platform.system() == "Darwin" else "-Wl,--gc-sections"
        subprocess.run(flags + list(map(str, units)) + [linker, "-lm", "-lz", "-o", str(work / "test")],
                       env=env, check=True)
        out_arg = str(output) if output else ""
        subprocess.run([str(work / "test"), out_arg], env=env, check=True)
    if output:
        for raw in sorted(output.glob("*.raw")):
            img = Image.frombytes("L", (684, 1216), raw.read_bytes())
            img.save(raw.with_suffix(".png"))
            raw.unlink()
        print(f"Exported native 4bpp PNG previews to {output}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    run(args.output.resolve() if args.output else None)
