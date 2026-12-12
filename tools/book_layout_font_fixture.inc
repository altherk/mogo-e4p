/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：供原生分页宿主集成测试共享的确定性字体替身。
 * English: Deterministic font stand-in shared by native pagination integration tests.
 * 冻结：只用于宿主测试。/ Frozen: Host testing only.
 */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "book_layout.h"
#include "book_hyphen_en.h"
#include "reader_session_layout.h"
#include "ttf_font.h"
esp_err_t book_open(const char *path) { assert(path && path[0]); return ESP_OK; }
void book_close(void) {}
int test_heap_fail_after = -1;
size_t test_heap_largest;
static bool test_zero_width;
static char drawn[20000];
static bool capture_lines;
static char captured[128][512];
static unsigned captured_count;
static size_t measured_codepoints;
static size_t measure_calls;
static int first_draw_px, last_draw_px, first_draw_x, last_draw_x;
static int first_draw_y, last_draw_y, captured_y[128];
static int last_tracking_px;
static int fitted_target;
static int test_cjk_advance;
static int test_opener_bearing;
static int test_em_percent;
static int test_em_ascender;
static int image_probe_count;
static int rotated_draws;
static int last_rotated_x, last_rotated_y;
static int vertical_draws, first_vertical_x, last_vertical_x, first_vertical_y, last_vertical_y;
static bool probe_image(void *ctx, int image, int *width, int *height) {
    assert(ctx == &image_probe_count && image >= 0);
    ++image_probe_count;
    *width = 80; *height = 20;
    return true;
}
int test_guide_segments;
int test_guide_first_x;
int test_guide_first_y;
int test_guide_second_y;
int test_guide_last_y;
int test_guide_height;
uint8_t test_guide_gray;
EpdRect test_guide_rects[4096];
// 宿主假字体：一个可配置就绪位的槽表 + 一个可配置的当前槽，用来验证按 run 换字体。
// Host stand-in font: a slot table with configurable readiness plus a current slot, enough to
// check that measuring follows the runs.
static unsigned test_slot_ready_mask = 1u;
static int test_slot;
static bool weak_curve;
static uint32_t test_draw_failures;
static bool test_fail_next_draw;
bool ttf_swap_weak_antialias(bool weak) {
    bool prior = weak_curve;
    weak_curve = weak;
    return prior;
}
uint32_t ttf_font_draw_failures(void) {
    return test_draw_failures;
}
// 每个槽每字额外加宽，用来把“量宽到底走了哪个槽”变成看得见的折行差异。
// Extra per-glyph width per slot, so which slot measured a glyph shows up as a wrap change.
static int test_slot_advance[TTF_FONT_SLOTS];
void ttf_draw_set_runs(const ttf_run_t* runs, size_t count) {
    if (runs != NULL && count > 0) ttf_font_select(runs[0].slot);
}
int ttf_font_select(int slot) {
    int previous = test_slot;
    if (slot >= 0 && slot < TTF_FONT_SLOTS) test_slot = slot;
    return previous;
}
int ttf_font_selected(void) { return test_slot; }
bool ttf_font_slot_ready(int slot) {
    return slot >= 0 && slot < TTF_FONT_SLOTS && (test_slot_ready_mask & (1u << slot)) != 0;
}
int ttf_text_width_px(int px, const char* text) {
    int n = 0, width = 0;
    for (; *text; text++) if (((unsigned char)*text & 0xc0) != 0x80) {
        n++;
        width += test_zero_width&&*text=='~'?0:(unsigned char)*text >= 0x80 && test_cjk_advance ? test_cjk_advance :
                 *text == 'i' ? px / 2 : *text == 'W' ? px + px / 2 : px;
    }
    measured_codepoints += (size_t)n;
    measure_calls++;
    return width + n * test_slot_advance[test_slot];
}
int ttf_ascender_px(int px) { return px; }
int ttf_em_px(int px) {
    if (test_em_percent <= 0 || test_em_percent >= 100) return px;
    int em = px * test_em_percent / 100;
    return em > 0 ? em : 1;
}
int ttf_em_ascender_px(int px) {
    if (test_em_ascender > 0) return test_em_ascender;
    return ttf_em_px(px);
}
int ttf_text_left_bearing_px(int px, const char* text) {
    (void)px; (void)text; return test_opener_bearing;
}
void ttf_draw_text_px(uint8_t* fb, int x, int y, int px, const char* text,
                      enum EpdFontFlags align, uint8_t fg, uint8_t bg) {
    (void)fb; (void)align;
    if (test_fail_next_draw) { test_fail_next_draw=false; ++test_draw_failures; }
    assert(fg <= 15 && bg <= 15);
    if (!drawn[0]) { first_draw_px = px; first_draw_x = x; first_draw_y = y; }
    last_draw_px = px;
    last_draw_x = x;
    last_draw_y = y;
    assert(strlen(drawn) + strlen(text) < sizeof(drawn));
    strcat(drawn, text);
    if(capture_lines){assert(captured_count<128&&strlen(text)<512);captured_y[captured_count]=y;strcpy(captured[captured_count++],text);}
}
void ttf_draw_text_px_spaced(uint8_t* fb, int x, int y, int px, const char* text,
                             int tracking_px, uint8_t fg, uint8_t bg) {
    last_tracking_px = tracking_px;
    ttf_draw_text_px(fb, x, y, px, text, EPD_DRAW_ALIGN_LEFT, fg, bg);
}
void ttf_draw_text_px_fitted(uint8_t* fb, int x, int y, int px, const char* text,
                             int tracking_px, int target_width, uint8_t fg, uint8_t bg) {
    fitted_target = target_width;
    ttf_draw_text_px_spaced(fb, x, y, px, text, tracking_px, fg, bg);
}
// 竖排的旋转绘制：宿主替身只记录调用与落点，用来验证拉丁文走了旋转路径。
// Rotated drawing for vertical setting: the host stand-in only records the call and where it
// landed, enough to check that Latin takes the rotated path.
int ttf_draw_text_px_rotated(uint8_t* fb, int x, int y, int px, const char* text,
                             uint8_t fg, uint8_t bg) {
    (void)fb; (void)fg; (void)bg;
    ++rotated_draws;
    last_rotated_x = x;
    last_rotated_y = y;
    if (!drawn[0]) { first_draw_px = px; first_draw_x = x; first_draw_y = y; }
    last_draw_px = px;
    last_draw_x = x;
    last_draw_y = y;
    assert(strlen(drawn) + strlen(text) < sizeof(drawn));
    strcat(drawn, text);
    return ttf_text_width_px(px, text);
}
// 竖排整列绘制：排版把一整列交给字体引擎，替身只记录起点与内容。
// Whole-column vertical drawing: layout hands a column to the font engine, so the stand-in only
// records where it started and what it carried.
int ttf_draw_text_px_vertical(uint8_t* fb, int x, int y, int px, const char* text,
                              int tracking_px, uint8_t fg, uint8_t bg) {
    (void)fb; (void)fg; (void)bg;
    ++vertical_draws;
    if (vertical_draws == 1) { first_vertical_x = x; first_vertical_y = y; }
    last_vertical_x = x;
    last_vertical_y = y;
    last_tracking_px = tracking_px;
    if (!drawn[0]) { first_draw_px = px; first_draw_x = x; first_draw_y = y; }
    last_draw_px = px;
    last_draw_x = x;
    last_draw_y = y;
    assert(strlen(drawn) + strlen(text) < sizeof(drawn));
    strcat(drawn, text);
    return ttf_text_width_px(px, text);
}
static int test_rotated_ink_width;
int ttf_vertical_rotated_ink_width_px(int px, const char *text) {
    (void)px;
    return strchr(text, '|') ? test_rotated_ink_width : 0;
}
int ttf_vertical_text_height_px(int px, const char* text, int tracking_px) {
    int total = ttf_text_width_px(px, text);
    if (tracking_px > 0) {
        int glyphs = 0;
        for (const char* c = text; *c; ++c) if (((unsigned char)*c & 0xc0) != 0x80) ++glyphs;
        if (glyphs > 1) total += tracking_px * (glyphs - 1);
    }
    return total;
}
static void observe_test(const char *text, int x, int y, int px, int tracking, bool vertical, const ttf_glyph_observer_t *observer) {
    if (!observer || !observer->record) return;
    for (size_t at = 0; text[at];) {
        size_t n = 1; while (text[at+n] && ((unsigned char)text[at+n]&0xc0)==0x80) ++n;
        char one[5]={0}; assert(n<=4); memcpy(one,text+at,n);
        int advance=0;
        for(size_t j=0;j<n;++j) if(((unsigned char)one[j]&0xc0)!=0x80)
            advance += test_zero_width&&one[j]=='~'?0:(unsigned char)one[j]>=0x80&&test_cjk_advance?test_cjk_advance:one[j]=='i'?px/2:one[j]=='W'?px+px/2:px;
        advance += test_slot_advance[test_slot];
        uint32_t cp=(unsigned char)one[0];
        if(n>1){cp&=n==2?0x1f:n==3?0x0f:0x07;for(size_t j=1;j<n;++j)cp=(cp<<6)|((unsigned char)one[j]&0x3f);}
        ttf_glyph_position_t position={at,at+n,cp,x,vertical?y:y-px,vertical?px:advance,vertical?advance:px};
        observer->record(observer->context,&position);
        if(vertical)y+=advance+tracking;else x+=advance+tracking;
        at+=n;
    }
}
void ttf_draw_text_px_observed(uint8_t *fb,int x,int y,int px,const char *text,enum EpdFontFlags align,uint8_t fg,uint8_t bg,const ttf_glyph_observer_t *o){
    ttf_draw_text_px(fb,x,y,px,text,align,fg,bg);observe_test(text,x,y,px,0,false,o);
}
void ttf_draw_text_px_spaced_observed(uint8_t *fb,int x,int y,int px,const char *text,int tracking,uint8_t fg,uint8_t bg,const ttf_glyph_observer_t *o){
    ttf_draw_text_px_spaced(fb,x,y,px,text,tracking,fg,bg);observe_test(text,x,y,px,tracking,false,o);
}
void ttf_draw_text_px_fitted_observed(uint8_t *fb,int x,int y,int px,const char *text,int tracking,int width,uint8_t fg,uint8_t bg,const ttf_glyph_observer_t *o){
    ttf_draw_text_px_fitted(fb,x,y,px,text,tracking,width,fg,bg);observe_test(text,x,y,px,tracking,false,o);
}
int ttf_draw_text_px_vertical_observed(uint8_t *fb,int x,int y,int px,const char *text,int tracking,uint8_t fg,uint8_t bg,const ttf_glyph_observer_t *o){
    int result=ttf_draw_text_px_vertical(fb,x,y,px,text,tracking,fg,bg);observe_test(text,x,y,px,tracking,true,o);return result;
}
