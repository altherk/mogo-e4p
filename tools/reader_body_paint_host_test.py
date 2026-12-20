#!/usr/bin/env python3
"""中文：正文先画、外框后画，draw_reader_outer 不得清屏擦掉正文。
English: The body is painted before the chrome, so draw_reader_outer must not clear the frame.
SPDX-FileCopyrightText: 2026 mindreset
SPDX-License-Identifier: Apache-2.0
"""
from pathlib import Path
import subprocess
import re
import tempfile

ROOT = Path(__file__).resolve().parents[1]
BOOK = ROOT / 'main/apps/app_book.c'
KIT = ROOT / 'main/ui/ui_kit.c'


def function(name, path):
    import re
    text = path.read_text()
    scan = re.sub(r'//[^\n]*|/\*[\s\S]*?\*/|"(?:\\.|[^"\\])*"', lambda m: ' ' * len(m[0]), text)
    start = re.search(r'^(?:static )?(?:[A-Za-z_]\w*(?:\s+|\s*\*\s*))+' + name + r'\([^;{}]*?\)\s*\{', scan, re.M)
    assert start, name
    at, depth = start.end(), 1
    while depth:
        depth += (scan[at] == '{') - (scan[at] == '}')
        at += 1
    return text[start.start():at]


unit = r'''
#define READER_WIDTH 684
#define READER_HEIGHT 1216
#define READER_BAR_TOP 1096
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct {int x,y,width,height;} EpdRect;
enum EpdFontFlags {EPD_DRAW_ALIGN_LEFT, EPD_DRAW_ALIGN_CENTER, EPD_DRAW_ALIGN_RIGHT};
#define UI_LOCK_WIDTH 684
#define UI_LOCK_HEIGHT 1216
#define UI_GRAY_LIGHT 224
#define UI_GRAY_BLACK 0
#define UI_BAR_MARGIN 24
#define UI_BAR_H 96
#define UI_BAR_TOP (UI_LOCK_HEIGHT - 24 - UI_BAR_H)
#define READER_FOOTER_PROGRESS_SPACE 19
#define APP_READER_FOOTER_HEIGHT_DEFAULT 57
#define APP_READER_CHROME_HEIGHT_STEP 8
#define READER_EDGE_PROGRESS_SPACE 12
#define CHROME_SLOT_GAP 24
#define CHROME_ICON_W 42
#define CHROME_BATTERY_GAP 11
#define CHROME_SLOT_TEXT_MAX 64
enum {READER_PANEL_NONE,READER_PANEL_BACKGROUND_PREVIEW};
// 正文带提取真实几何；帧缓冲按旋转后的 684×1216、4bpp 行距取字节。
// Extract the real body geometry and use the rotated 684x1216 footprint at 4bpp row pitch.
static const int row_bytes=UI_LOCK_WIDTH/2;
enum {MARGIN_LEFT,MARGIN_RIGHT,MARGIN_TOP,MARGIN_BOTTOM,MARGIN_COUNT};
static int s_margin[MARGIN_COUNT]={36,36,0,0};
static bool statusbar_on=true,s_reader_progress_bar=true;
static int s_chrome_height[2]={80,57};
static bool s_chrome_visible[2]={true,true};
static int s_reader_panel=READER_PANEL_NONE,s_px=48;
static char s_reader_notice[64]="";
static const char s_landscape_turn_notice[] = "横屏阅读\n仅支持普通翻页";
static bool s_landscape_notice_open, s_landscape_notice_mute;
// 桩：只有正文与页眉/页脚/状态栏计数，别的页面函数都不参与。
// Stubs: only the body and a chrome call count; no other page function takes part.
static int chrome_calls,hairline_calls;
static EpdRect body_rect(void);
static bool app_settings_reader_statusbar(void){return statusbar_on;}
static int app_settings_book_tracking(void){return 0;}
static bool app_settings_book_vertical(void){return false;}
static unsigned app_settings_system_font_size(void){return 120;}
typedef int app_panel_font_t;
static bool panel_active;
static unsigned notices;
static app_panel_font_t app_font_begin_reader_panel(void){assert(!panel_active);panel_active=true;return 1;}
static void app_font_end_reader_panel(app_panel_font_t saved){assert(panel_active&&saved==1);panel_active=false;}
static void ui_reader_notice_draw(uint8_t *fb,const char *message,unsigned scale){assert(panel_active);++notices;(void)fb;(void)message;(void)scale;}
static void ui_reader_notice_confirm_draw(uint8_t *fb,const char *message,const char *checkbox,const char *confirm,bool muted,unsigned scale){(void)fb;(void)message;(void)checkbox;(void)confirm;(void)muted;(void)scale;}
static void ui_text_set_system_scale(bool on){(void)on;}
static void ui_nav_status(uint8_t *fb){(void)fb;++chrome_calls;}
static bool book_layout_page_chapter_title(size_t page,char *title,size_t capacity){(void)page;if(capacity)title[0]=0;return false;}
// 题头带与样式编号按固件取值；这个测试只关心正文是否被外框擦掉。
// Band and style index match the firmware; this test only checks the body surviving the chrome.
enum {APP_BOOK_TITLE_STYLE_PLAIN=3};
#define APP_BOOK_TITLE_SIZE_DEFAULT 48
static const char *reader_background_path(void){return "grid";}
// 题头带高按固件取值；draw_reader_outer 的实参要和真源码一致。
// The band height matches the firmware; draw_reader_outer passes it straight from the real source.
static const char *app_settings_book_background_path(void){return reader_background_path();}
static bool reader_images_hidden(void){return false;}
static void reader_view_images(uint8_t *fb,size_t page,EpdRect body,size_t current,size_t chapter,int top,bool hidden,bool bg){
    (void)fb;(void)page;(void)body;(void)current;(void)chapter;(void)top;(void)hidden;(void)bg;
}
static unsigned adoptions;
static size_t adopted_page;
static void book_layout_adopt_page(size_t page){++adoptions;adopted_page=page;}
static size_t fb_bytes(void){return (size_t)UI_LOCK_HEIGHT*UI_LOCK_WIDTH/2;}
static size_t marked_page=SIZE_MAX;
static bool bookmark_page_marked(size_t page){return page==marked_page;}
static void draw_reader_panel(uint8_t *fb){(void)fb;++chrome_calls;}
static void ui_reader_background_paint(uint8_t *fb,EpdRect r,bool top){(void)fb;(void)r;(void)top;}
static void ui_fill_rect_fast(EpdRect r,uint8_t gray,uint8_t *fb){
    assert(r.x>=0&&r.y>=0&&r.x+r.width<=UI_LOCK_WIDTH&&r.y+r.height<=UI_LOCK_HEIGHT);
    for(int y=r.y;y<r.y+r.height;++y)for(int x=r.x;x<r.x+r.width;++x){
        uint8_t *pixel=fb+y*row_bytes+x/2;unsigned shift=(x%2)*4;
        *pixel=(uint8_t)((*pixel&~(15u<<shift))|((gray>>4)<<shift));
    }
}
static void epd_draw_vline(int x,int y,int h,uint8_t gray,uint8_t *fb){ui_fill_rect_fast((EpdRect){x,y,1,h},gray,fb);}
static uint8_t ui_control_gray(uint8_t gray){return gray;}

static void ui_hairline(uint8_t *fb,int y,int x,int w,uint8_t gray){(void)fb;(void)y;(void)x;(void)w;(void)gray;++hairline_calls;++chrome_calls;}
static void ui_text_title_vc(uint8_t *fb,int x,int y,int px,const char *v,const char *face,int align){(void)fb;(void)x;(void)y;(void)px;(void)v;(void)face;(void)align;++chrome_calls;}
static void ui_text_vc(uint8_t *fb,int x,int y,int px,const char *v,int align,bool inv){(void)fb;(void)x;(void)y;(void)px;(void)v;(void)align;(void)inv;++chrome_calls;}
static void ui_text_box(uint8_t *fb,EpdRect box,int px,const char *v,int align,bool inv){ui_text_vc(fb,box.x,box.y,px,v,align,inv);}
static size_t book_layout_page_count(void){return 47;}
static int ui_text_title_fit(char *out,int preferred,int width,const char *source){(void)out;(void)preferred;(void)width;(void)source;return preferred;}
static int ui_content_width(void){return UI_LOCK_WIDTH;}
// 页脚两段各自记一次，用来验证整行走同一种字体、字号固定 28。
// Record both footer halves so the test can prove one face and a fixed 28 px.
static bool card_face;
static int footer_builtin_draws, footer_card_draws, footer_px, footer_top;
static void ui_text_fixed(uint8_t *fb,int x,int y,int px,const char *v,int align,bool inv){(void)fb;(void)x;(void)y;(void)v;(void)align;(void)inv;++chrome_calls;++footer_builtin_draws;footer_px=px;footer_top=y;}
static int ui_text_fixed_width_px(int px,const char *v){(void)v;return px*2;}
#define TTF_FONT_SLOT_SYSTEM 0
#define UI_INK_BLACK 0
#define UI_INK_WHITE 15
static bool ttf_font_ready(void){return card_face;}
static bool ttf_font_is_builtin(void){return !card_face;}
static int ttf_font_select(int slot){(void)slot;return TTF_FONT_SLOT_SYSTEM;}
static int ttf_text_width_px(int px,const char *v){(void)v;return px*2;}
static int ttf_ascender_px(int px){return px*3/4;}
static void ttf_measure_line_px(int px,const char *v,int *above,int *below){(void)v;*above=px*3/4;*below=px/4;}
static void ttf_draw_text_px(uint8_t *fb,int x,int y,int px,const char *v,int align,int fg,int bg){(void)fb;(void)x;(void)y;(void)v;(void)align;(void)fg;(void)bg;++footer_card_draws;footer_px=px;footer_top=y-px*3/4;}
static void fit_fixed_text(char *out,int px,int width){(void)out;(void)px;(void)width;}
static void copy_text(char *out,size_t cap,const char *in){snprintf(out,cap,"%s",in);}
// 章名带内建字库缺失的【】，用来证明页脚字体不再随标点变化。
// The title carries 【】, which the builtin face lacks, proving the footer face no longer
// follows the punctuation.
static void reader_footer_chapter_name(char *out,size_t cap){snprintf(out,cap,"%s","第2章【灵葫芦】");}
static unsigned percent(size_t page){return (unsigned)page*10;}
// 正文替身：把正文行带写成黑，代表排版已经画好的一页文字。
// Body stand-in: blacken the body row band, standing for a page the layout already painted.
static unsigned body_draws;
static void book_layout_draw_page(uint8_t *fb,size_t page,EpdRect rect,int px){
    (void)page;(void)px;++body_draws;
    memset(fb+rect.y*row_bytes,0x00,(size_t)rect.height*row_bytes);
}
static int ink_bytes(const uint8_t *fb,size_t from,size_t to){
    int count=0;
    for(size_t i=from;i<to;++i)if(fb[i]!=0xff)++count;
    return count;
}
static int body_ink(const uint8_t *fb){
    EpdRect body=body_rect();
    return ink_bytes(fb,(size_t)body.y*row_bytes,(size_t)(body.y+body.height)*row_bytes);
}
'''
unit += 'int epd_width(void){return 1216;}\n'
unit += 'int epd_height(void){return 684;}\n'
unit += function('ui_clear_page', KIT) + '\n'
chrome = ROOT / 'main/book/reader_chrome.c'
settings = (ROOT / 'main/settings/settings.h').read_text()
unit += re.search(r'typedef enum \{\s*APP_READER_SLOT_BLANK.*?\} app_reader_slot_item_t;', settings, re.S)[0] + '\n'
unit += re.search(r'typedef struct \{\s*const char \*title;.*?\} reader_chrome_data_t;', (ROOT / 'main/book/reader_chrome.h').read_text(), re.S)[0] + '\n'
unit += re.search(r'typedef struct \{\s*app_reader_slot_item_t item;.*?\} chrome_slot_t;', chrome.read_text(), re.S)[0] + '\n'
unit += r'''
static app_reader_slot_item_t footer_slots[3]={APP_READER_SLOT_CHAPTER,APP_READER_SLOT_BLANK,APP_READER_SLOT_PAGE_PROGRESS};
static app_reader_slot_item_t app_settings_reader_chrome_item(unsigned bar,unsigned slot){
    (void)bar;return footer_slots[slot];
}
static int footer_icon_cy,header_cy;
static void ui_nav_battery_draw(uint8_t *fb,int x,int y){(void)fb;(void)x;footer_icon_cy=y;}
static bool font_has_percent=true;
static bool ttf_font_has_text(const char *text){return font_has_percent||!text||!strchr(text,'%');}
static bool ui_font_has_text(const char *text){(void)text;return true;}
static void ui_text_fixed_vc(uint8_t *fb,int x,int cy,int px,const char *text,enum EpdFontFlags align,bool inv){(void)fb;(void)x;(void)cy;(void)text;(void)align;(void)inv;++chrome_calls;++footer_builtin_draws;footer_px=px;}
static void reader_chrome_draw_header(uint8_t *fb,const reader_chrome_data_t *data,int y){(void)fb;(void)data;header_cy=y;++chrome_calls;}
static void reader_chrome_data(reader_chrome_data_t *data){*data=(reader_chrome_data_t){.title="图书",.chapter="第2章【灵葫芦】",.page=2,.page_count=47,.percent=20,.clock="12:00",.battery=85,.date="11-07"};}
static int64_t s_dictionary_notice_until;
typedef struct {int unused;} book_layout_glyph_t;
typedef struct {bool active;char query[16];} reader_selection_t;
typedef struct {struct {size_t chapter,page;} position;} reader_session_t;
static reader_session_t s_reader_session;
typedef struct {bool open;} ui_reader_dictionary_t;
typedef struct {char query[8];} book_dictionary_result_t;
typedef struct {unsigned marker;} re_xpointer_t;
typedef struct {uint32_t id;uint16_t chapter;size_t start_byte;char chapter_title[96];char *quote,*note;bool has_position;re_xpointer_t start_position;} book_highlight_entry_t;
typedef struct {size_t count;book_highlight_entry_t *entries;} book_highlights_t;
typedef void (*ui_highlight_range_fn)(void);
typedef struct {int mode;} ui_reader_highlight_menu_t;
static reader_selection_t s_dictionary_selection;
typedef struct{bool active;}reader_sweep_t;
static reader_sweep_t s_sweep;
static reader_selection_t s_sweep_selection;
static ui_reader_dictionary_t s_dictionary_view;
static book_dictionary_result_t s_dictionary_result;
'''
annot = ROOT / 'main/apps/reader_annotations.c'
annot_h = annot.with_suffix('.h').read_text()
unit += annot_h[annot_h.index('typedef enum {'):annot_h.index('typedef enum {\n    READER_ANNOTATION_NOTE_MISS')]
unit += r'''
static struct {
    book_highlights_t records;
    bool loaded,available,editing,confirm,delete_error;
    int page;
    uint8_t *selection_bits;
    size_t selection_bytes;
    reader_annotations_list_view_t view;
} s_list;
#define s_highlights (s_list.records)
#define s_highlights_loaded (s_list.loaded)
#define s_highlight_list_page (s_list.page)
#define s_highlight_list_edit (s_list.editing)
static const book_highlights_t *reader_annotations_view(void){return s_list.loaded?&s_list.records:NULL;}
static uint32_t s_highlight_active_id;
enum {UI_HL_MENU_NONE = 0};
static ui_reader_highlight_menu_t s_highlight_menu;
static bool book_layout_vertical(void){return false;}
static unsigned app_settings_book_reading_line(void){return 0;}
typedef enum {APP_ANNOTATION_STYLE_HIGHLIGHT=0,APP_ANNOTATION_STYLE_UNDERLINE=1} app_annotation_style_t;
static app_annotation_style_t app_settings_annotation_style(void){return APP_ANNOTATION_STYLE_UNDERLINE;}
static const book_layout_glyph_t *book_layout_glyphs(size_t page,size_t *count){(void)page;*count=0;return NULL;}
static unsigned overlay_trace;
#define record_overlay(digit) (overlay_trace=overlay_trace*10+(digit))
static void ui_reader_dictionary_notice(uint8_t *fb){(void)fb;record_overlay(2);}
#define ui_reader_dictionary_selection_ex(f,s,g,c,v) ((void)(f),(void)(s),(void)(g),(void)(c),(void)(v),record_overlay(3))
#define ui_reader_dictionary_draw(f,d,r,q) ((void)(f),(void)(d),(void)(r),assert(!strcmp((q),"fallback")),record_overlay(4))
#define ui_reader_highlight_draw_projected(f,m,ch,skip,g,n,v,l,p,b) ((void)(f),(void)(m),(void)(ch),(void)(g),(void)(n),(void)(v),(void)(l),(void)(p),(void)(b),assert((skip)==9),record_overlay(1))
#define ui_reader_highlight_menu_draw(f,m) ((void)(f),(void)(m),record_overlay(5))
'''
for name in ('chrome_copy', 'cut_last_utf8', 'reader_chrome_slot_text', 'chrome_face_ready', 'chrome_face_width',
             'chrome_face_draw', 'chrome_face_vc', 'slot_measure', 'slot_trim', 'layout_slots', 'slot_place',
             'slot_battery_icon_left', 'reader_chrome_draw_footer_row'):
    unit += function(name, chrome) + '\n'
for name in ('clamp_radius', 'ui_fill_round_rect_raw', 'ui_fill_round_rect'):
    if name == 'ui_fill_round_rect_raw':
        unit += function('epd_fill_circle_helper', ROOT / 'components/epdiy/src/epdiy.c') + '\n'
    unit += function(name, KIT) + '\n'
for name in ('reader_footer_height', 'reader_area', 'body_rect_for_tracking', 'body_rect', 'progress_rect'):
    unit += function(name, BOOK) + '\n'
for name in ('reader_view_bookmark_in_header','reader_view_bookmark','reader_view_footer','reader_view_saved_marks','reader_view_selection'):
    unit += function(name, ROOT / 'main/apps/reader_view.c') + '\n'
unit += re.search(r'typedef struct \{[^}]+\} reader_view_page_t;',
                  (ROOT / 'main/apps/reader_view.h').read_text())[0] + '\n'
unit += r"""
static bool test_night;
#define MOGO_READER_NIGHT_27 1
static bool reader_night_active(void){return test_night;}
static void reader_night_invert(uint8_t *fb,EpdRect bounds){
    assert(bounds.x==0&&bounds.y==0&&bounds.width==UI_LOCK_WIDTH&&bounds.height==UI_LOCK_HEIGHT);
    for(size_t i=0;i<(size_t)row_bytes*UI_LOCK_HEIGHT;++i)fb[i]^=0xff;
}
"""
view = ROOT / 'main/apps/reader_view.c'
view_h = (ROOT / 'main/apps/reader_view.h').read_text()
unit += '\n'.join(line for line in view_h.splitlines() if re.match(r'^#define READER_(?:STATS|HIGHLIGHT)',line)) + '\n'
unit += re.search(r'typedef struct \{[^}]+\} reader_view_stats_t;',view_h)[0] + '\n'
unit += r'''
#define UI_GRAY_WHITE 255
static int ui_text_effective_px(int px){return px;}
static void ui_draw_control_frame(uint8_t *fb,EpdRect r,int radius,uint8_t gray){
    (void)radius;ui_fill_rect_fast((EpdRect){r.x,r.y,r.width,1},gray,fb);
}
static void epd_draw_line(int x,int y,int x2,int y2,uint8_t gray,uint8_t *fb){
    (void)x2;(void)y2;ui_fill_rect_fast((EpdRect){x,y,1,1},gray,fb);
}
static void fit_panel_text(char *text,int px,int width){(void)text;(void)px;(void)width;}
'''
for name in ('reader_panel_text_vc','reader_panel_text'):
    unit += function(name, ROOT / 'main/apps/reader_typography_ui.c') + '\n'
for name in ('reader_view_stats','reader_view_stats_recent'):
    unit += function(name, view) + '\n'
unit += r'''
typedef struct {int64_t now_ms;} app_ctx_t;
typedef int app_redraw_t;
enum { APP_REDRAW_NONE, APP_REDRAW_PAGE, READER_PANEL_MORE, READER_PANEL_STATS_RECENT };
#define ESP_OK 0
typedef int esp_err_t;
static unsigned deletes;
static bool fail_delete_save;
static bool reader_annotations_available(const reader_session_t *session){(void)session;return true;}
static bool book_highlights_delete(book_highlights_t *marks,uint32_t id){
    assert(marks->count==5&&id==marks->entries[4].id);--marks->count;++deletes;return true;
}
static int book_highlight_store_save(const book_highlights_t *marks){assert(marks->count==4);return fail_delete_save?-1:ESP_OK;}
'''
for name in ('annotation_selection_clear','annotation_selection_prepare','annotation_selected_at','annotation_selected_set',
             'annotation_selected_count','annotation_rows','annotation_pages','annotation_view_refresh',
             'reader_annotations_list_open','reader_annotations_list_view','reader_annotations_toggle_edit',
             'reader_annotations_select_all_page','reader_annotations_request_delete','reader_annotations_confirm_delete',
             'reader_annotations_page_step','reader_annotations_row_action'):
    unit += function(name, annot) + '\n'
for name in ('reader_view_header','reader_view_composite','reader_view_render'):
    unit += function(name, view) + '\n'
unit += function('draw_reader_frame', BOOK) + '\n'
unit += r'''
static void draw_reader(uint8_t *fb,size_t page){draw_reader_frame(fb,page,NULL);}
static void draw_reader_outer(uint8_t *fb,size_t page){
    uint8_t *prepared=malloc(fb_bytes());assert(prepared);
    memcpy(prepared,fb,fb_bytes());memset(fb,0x38,fb_bytes());
    const unsigned before=adoptions,draws=body_draws;
    draw_reader_frame(fb,page,prepared);
    assert(adoptions==before+1&&adopted_page==page&&body_draws==draws);
    free(prepared);
}
static uint8_t *white_frame(void){
    uint8_t *fb=malloc((size_t)UI_LOCK_WIDTH*UI_LOCK_HEIGHT/2);
    assert(fb);
    memset(fb,0xff,(size_t)UI_LOCK_WIDTH*UI_LOCK_HEIGHT/2);
    return fb;
}
int main(void){
    uint8_t *fb;
    fb=white_frame();s_highlights.count=1;s_highlights_loaded=true;s_highlight_active_id=9;
    s_dictionary_selection=(reader_selection_t){.active=true,.query="fallback"};
    s_dictionary_notice_until=10;s_dictionary_view.open=true;
    draw_reader_outer(fb,1);assert(overlay_trace==1234);
    overlay_trace=0;s_highlight_menu.mode=1;
    draw_reader_outer(fb,1);assert(overlay_trace==1235);
    overlay_trace=0;test_night=true;
    draw_reader_outer(fb,1);assert(overlay_trace==1235 && fb[100]==0);
    test_night=false;
    s_highlights_loaded=s_dictionary_selection.active=s_dictionary_view.open=false;
    s_dictionary_notice_until=0;s_highlight_menu.mode=0;
    assert(!notices);strcpy(s_reader_notice,"test");draw_reader_outer(fb,1);
    assert(notices==1&&!panel_active);s_reader_notice[0]=0;free(fb);
    // 一：窗口化整页重绘。正文先画、外框后画，正文必须留在帧缓冲里。
    // One: windowed full page repaint. The body is painted first and the chrome after it;
    // the body text must stay in the frame.
    fb=white_frame();
    statusbar_on=true;s_reader_panel=READER_PANEL_NONE;
    chrome_calls=0;
    draw_reader(fb,2);
    assert(chrome_calls>0);
    assert(body_ink(fb)>0);
    puts("PASS: draw_reader keeps the painted body under the chrome");
    free(fb);
    // 二：预绘命中。整帧来自预绘缓冲，外框只在它上面补画，正文同样不能被清掉。
    // Two: a prefetch hit. The frame comes from the prefetch buffer and the chrome is drawn over
    // it; the body must not be cleared here either.
    fb=white_frame();
    book_layout_draw_page(fb,3,body_rect(),s_px);
    chrome_calls=0;
    draw_reader_outer(fb,3);
    assert(chrome_calls>0);
    assert(body_ink(fb)>0);
    puts("PASS: draw_reader_outer keeps the prefetched body");
    free(fb);
    // 三：有卡上字体时页脚两段都走阅读字体，字号固定 28，不受章名标点影响。
    // Three: with a card face loaded both footer halves use it at a fixed 28 px, independent of
    // the punctuation in the chapter name.
    fb=white_frame();
    s_reader_panel=READER_PANEL_NONE;
    card_face=true;footer_builtin_draws=footer_card_draws=0;footer_px=0;
    draw_reader_outer(fb,2);
    assert(footer_card_draws==2&&!footer_builtin_draws&&footer_px==28);
    puts("PASS: footer keeps the reading face at 28 px");
    free(fb);
    // 四：没有卡上字体时两段一起退回内建补充位图，仍是 28。
    // Four: without a card face both halves fall back to the builtin supplement, still 28 px.
    fb=white_frame();
    card_face=false;footer_builtin_draws=footer_card_draws=0;footer_px=0;
    draw_reader_outer(fb,2);
    assert(footer_builtin_draws==2&&!footer_card_draws&&footer_px==28);
    puts("PASS: footer falls back to the builtin face at 28 px");
    free(fb);
    // 五：电量百分比与组合项同样优先走阅读字体，仅在阅读字体缺 '%' 或空轮廓时回退内建。
    // Five: battery percentage and percentage+icon slots share the reading face and fall back only when '%' is missing.
    footer_slots[0]=APP_READER_SLOT_BATTERY;footer_slots[1]=APP_READER_SLOT_BLANK;footer_slots[2]=APP_READER_SLOT_BATTERY_ICON;
    fb=white_frame();
    card_face=true;font_has_percent=true;footer_builtin_draws=footer_card_draws=0;footer_px=0;
    draw_reader_outer(fb,2);
    assert(footer_card_draws==2&&!footer_builtin_draws&&footer_px==28);
    free(fb);
    fb=white_frame();
    card_face=true;font_has_percent=false;footer_builtin_draws=footer_card_draws=0;footer_px=0;
    draw_reader_outer(fb,2);
    assert(footer_builtin_draws==2&&!footer_card_draws&&footer_px==28);
    free(fb);
    font_has_percent=true;card_face=false;
    footer_slots[0]=APP_READER_SLOT_CHAPTER;footer_slots[1]=APP_READER_SLOT_BLANK;footer_slots[2]=APP_READER_SLOT_PAGE_PROGRESS;
    puts("PASS: battery slots use the reading face and fall back on missing '%'");
    // 隐藏后页脚带缩小、文字位置不动；回收给正文的像素不会被外框清掉。
    // Hiding shrinks the footer band without moving text or clearing the pixels reclaimed by the body.
    footer_slots[1]=APP_READER_SLOT_ICON_BATTERY;
    for(int height=41;height<=121;height+=8){
        s_chrome_height[1]=height;
        for(size_t page=0;page<=10;page+=5){
            fb=white_frame();s_reader_progress_bar=true;footer_builtin_draws=footer_card_draws=0;
            draw_reader_outer(fb,page);
            EpdRect strip={36,1192-height+8,612,6};
            int first=UI_LOCK_HEIGHT,last=-1;
            for(int y=0;y<UI_LOCK_HEIGHT;++y)if(ink_bytes(fb,(size_t)y*row_bytes,(size_t)(y+1)*row_bytes)){
                if(y<first)first=y;last=y;
            }
            assert(first==strip.y&&last==strip.y+strip.height-1);
            int previous_top=footer_top,previous_draws=footer_builtin_draws;
            assert(previous_draws==2);
            assert(previous_top==1192-height+(height==41?21:height==49?24:27)&&footer_px==28);
            EpdRect band=progress_rect();
            assert(footer_icon_cy==previous_top+14);
            assert(footer_icon_cy-15>=strip.y+strip.height&&footer_icon_cy+15<=band.y+band.height);
            footer_icon_cy=0;
            assert(band.y+band.height<=UI_LOCK_HEIGHT);
            free(fb);fb=white_frame();s_reader_progress_bar=false;footer_builtin_draws=footer_card_draws=0;
            draw_reader_outer(fb,page);
            assert(ink_bytes(fb,0,(size_t)UI_LOCK_HEIGHT*row_bytes)==0);
            assert(footer_builtin_draws==previous_draws&&footer_top==previous_top);
            EpdRect no_bar=progress_rect();
            assert(no_bar.y==band.y+19&&no_bar.height==band.height-19);
            assert(footer_icon_cy==previous_top+14);
            assert(footer_icon_cy-15>=no_bar.y&&footer_icon_cy+15<=no_bar.y+no_bar.height);
            free(fb);
        }
    }
    footer_slots[1]=APP_READER_SLOT_BLANK;
    s_chrome_height[1]=57;s_reader_progress_bar=true;
    EpdRect with_progress=body_rect();
    s_reader_progress_bar=false;
    EpdRect without_progress=body_rect();
    assert(without_progress.height-with_progress.height==19);
    fb=white_frame();book_layout_draw_page(fb,3,body_rect(),s_px);draw_reader_outer(fb,3);
    assert(body_ink(fb)==without_progress.height*row_bytes);
    assert(ink_bytes(fb,(size_t)(with_progress.y+with_progress.height)*row_bytes,
                       (size_t)(without_progress.y+without_progress.height)*row_bytes)==19*row_bytes);free(fb);
    puts("PASS: footer bar is 6px at all heights; hidden progress preserves footer text and all 19 reclaimed body rows");
    // 页脚关闭时，开关控制屏底三行细线；绘制不得覆盖正文。
    // With the footer off, the switch controls the three-row line; painting must not touch body ink.
    s_chrome_visible[1]=false;
    for(int progress=0;progress<2;++progress)for(int height=41;height<=121;height+=8)
    for(size_t page=0;page<=10;page+=5){
        s_reader_progress_bar=progress;s_chrome_height[1]=height;
        fb=white_frame();footer_builtin_draws=footer_card_draws=0;
        draw_reader_outer(fb,page);
        assert(!footer_builtin_draws&&!footer_card_draws);
        const int strip_y=UI_LOCK_HEIGHT-9;
        assert(ink_bytes(fb,0,(size_t)strip_y*row_bytes)==0);
        for(int y=strip_y;y<strip_y+3;++y)
            assert(ink_bytes(fb,(size_t)y*row_bytes,(size_t)(y+1)*row_bytes)==(progress?306:0));
        assert(ink_bytes(fb,(size_t)(strip_y+3)*row_bytes,(size_t)UI_LOCK_HEIGHT*row_bytes)==0);
        assert(fb[(size_t)(strip_y+1)*row_bytes+100]==(!progress?0xff:(page?0x00:0x99)));
        assert(fb[(size_t)(strip_y+1)*row_bytes+250]==(!progress?0xff:(page==10?0x00:0x99)));
        book_layout_draw_page(fb,page,body_rect(),s_px);
        draw_reader_outer(fb,page);
        assert(body_ink(fb)==body_rect().height*row_bytes);
        free(fb);
    }
    puts("PASS: hidden footer draws the three-row line at 0/50/100% only when progress is enabled");
    // 正文填满时可见页眉下不留空行，其余边界留 9 行；预绘合成也不侵入留白。
    // A full text band leaves no gap below a visible header and nine elsewhere, even after prefetch.
    for(int compact=1;compact>=0;--compact)for(int status=0;status<2;++status)for(int visible=0;visible<4;++visible)
    for(int progress=0;progress<2;++progress){
        statusbar_on=status;s_chrome_visible[0]=visible&1;s_chrome_visible[1]=visible&2;
        s_chrome_height[0]=compact?40:80;s_chrome_height[1]=compact?41:57;s_reader_progress_bar=progress;
        for(int prefetched=0;prefetched<2;++prefetched){
            fb=white_frame();
            if(prefetched){book_layout_draw_page(fb,5,body_rect(),s_px);draw_reader_outer(fb,5);}
            else draw_reader(fb,5);
            EpdRect area=reader_area(),body=body_rect();
            // 页眉无底线，30 px 充电图标仍与下沿留有间距。/ No header rule; the 30 px charging icon still clears the bottom edge.
            assert(!hairline_calls);
            if(s_chrome_visible[0])assert(header_cy-15>=(status?80:0)&&header_cy+15<=area.y-2);
            assert(body.y-area.y==(s_chrome_visible[0]?0:9)&&area.y+area.height-body.y-body.height==9);
            assert(ink_bytes(fb,(size_t)area.y*row_bytes,(size_t)body.y*row_bytes)==0);
            assert(ink_bytes(fb,(size_t)(body.y+body.height)*row_bytes,
                               (size_t)(area.y+area.height)*row_bytes)==0);
            assert(body_ink(fb)==body.height*row_bytes);
            if(!s_chrome_visible[1])assert(body.y+body.height==UI_LOCK_HEIGHT-(progress?12:0)-9);
            if(!status&&!s_chrome_visible[0])assert(body.y==9);
            free(fb);
        }
    }
    puts("PASS: ordinary and prefetched draws preserve 0px below the header and 9px elsewhere for every bar/status/progress combination");
    // 真正两路合成的帧必须逐字节一致，不只是正文带都非白。/ Both frame paths must match byte-for-byte, not merely preserve non-white text rows.
    for(int compact=1;compact>=0;--compact)for(int status=0;status<2;++status)for(int visible=0;visible<4;++visible)for(int night=0;night<2;++night){
        statusbar_on=status;s_chrome_visible[0]=(visible&1)!=0;s_chrome_visible[1]=(visible&2)!=0;
        test_night=night;
        uint8_t *direct=white_frame(),*cached=white_frame();
        unsigned previous=adoptions;
        draw_reader(direct,3);assert(adoptions==previous);
        book_layout_draw_page(cached,3,body_rect(),s_px);draw_reader_outer(cached,3);
        assert(!memcmp(direct,cached,fb_bytes()));
        free(direct);free(cached);
    }
    test_night=false;
    puts("PASS: one compositor produces identical direct/prefetched pixels and only adopts the prefetched hit maps");
    // The indicator is exact black with no backing box; mark only the requested page, never paint over body text.
    marked_page=3;
    for(int header=0;header<2;++header)for(int margin=0;margin<=24;margin+=24)
    for(int inset=0;inset<=6;inset+=6)for(int prefetched=0;prefetched<2;++prefetched){
        s_margin[MARGIN_TOP]=inset;
        s_chrome_visible[0]=header;
        s_margin[MARGIN_RIGHT]=margin;
        uint8_t *plain=white_frame();
        draw_reader(plain,4);
        fb=white_frame();
        EpdRect area=reader_area(),body=body_rect();
        if(prefetched){book_layout_draw_page(fb,3,body,s_px);draw_reader_outer(fb,3);}
        else draw_reader(fb,3);
        const bool in_header=header&&!margin&&!inset;
        assert(reader_view_bookmark_in_header(body,area.y,READER_WIDTH)==in_header);
        const int h=margin||in_header?20:(header?6:7+inset),w=h*7/10,x=READER_WIDTH-4-w;
        const int y=margin?area.y+2:body.y-h;
        if(in_header)assert(y>=area.y-s_chrome_height[0]&&x>=READER_WIDTH-36);
        assert((margin&&x>=body.x+body.width)||(!margin&&y+h==body.y));
        for(int iy=0;iy<UI_LOCK_HEIGHT;++iy)for(int ix=0;ix<UI_LOCK_WIDTH;++ix){
            size_t byte=(size_t)iy*row_bytes+ix/2;
            unsigned shift=(ix%2)*4;
            uint8_t pixel=(fb[byte]>>shift)&15,before=(plain[byte]>>shift)&15;
            // The footer progress track legitimately differs between these two pages.
            if(iy>=area.y+area.height) continue;
            if(ix>=x&&ix<x+w&&iy>=y&&iy<y+h){
                // This fixture fills whole body rows, so the right gutter is tested against a blank body below.
                if(iy<body.y) assert(pixel==0||pixel==15);
            } else assert(pixel==before);
        }
        memset(fb,255,(size_t)UI_LOCK_HEIGHT*row_bytes);
        reader_view_bookmark(fb,body,area.y,READER_WIDTH);
        assert(((fb[(size_t)y*row_bytes+x/2]>>((x%2)*4))&15)==0);
        int center=x+w/2;
        assert(((fb[(size_t)(y+h-1)*row_bytes+center/2]>>((center%2)*4))&15)==15);
        free(plain);free(fb);
    }
    s_margin[MARGIN_TOP]=0;
    puts("PASS: pure black bookmark has a notched tail, stays out of the body, and follows the requested page on direct and prefetched paints");
    // 批量删除末页最后一条时在事件路径夹回上一页，绘制视图保持只读。
    // Deleting the final row on the last page clamps in the event path while the view stays read-only.
    book_highlight_entry_t entries[5]={0};
    entries[4]=(book_highlight_entry_t){.id=5,.quote="line\nbreak",.chapter_title="Title"};
    s_highlights=(book_highlights_t){.count=5,.entries=entries};
    s_highlights_loaded=true;
    reader_annotations_list_open(&s_reader_session);
    assert(reader_annotations_list_view()->row_count==5 && reader_annotations_list_view()->pages==1);
    assert(reader_annotations_toggle_edit(&s_reader_session)==READER_ANNOTATIONS_REDRAW);
    assert(reader_annotations_list_view()->pages==2 && reader_annotations_page_step(&s_reader_session,1));
    assert(reader_annotations_list_view()->page==1 && reader_annotations_list_view()->row_count==1);
    reader_annotations_target_t landing;
    assert(reader_annotations_row_action(&s_reader_session,0,&landing)==READER_ANNOTATIONS_REDRAW);
    assert(reader_annotations_list_view()->selected_count==1);
    assert(reader_annotations_request_delete(&s_reader_session)==READER_ANNOTATIONS_REDRAW && reader_annotations_list_view()->confirm);
    assert(reader_annotations_confirm_delete(&s_reader_session,true)==READER_ANNOTATIONS_REDRAW);
    assert(s_highlight_list_page==0 && s_highlights.count==4 && s_highlight_list_edit && deletes==1);
    s_highlights.count=5;
    assert(reader_annotations_toggle_edit(&s_reader_session)==READER_ANNOTATIONS_REDRAW);
    assert(reader_annotations_toggle_edit(&s_reader_session)==READER_ANNOTATIONS_REDRAW);
    assert(reader_annotations_page_step(&s_reader_session,1));
    assert(reader_annotations_select_all_page(&s_reader_session)==READER_ANNOTATIONS_REDRAW);
    assert(reader_annotations_request_delete(&s_reader_session)==READER_ANNOTATIONS_REDRAW);
    fail_delete_save=true;
    assert(reader_annotations_confirm_delete(&s_reader_session,true)==READER_ANNOTATIONS_DELETE_ERROR);
    assert(s_highlight_list_page==0 && s_highlights.count==4 && deletes==2 && reader_annotations_list_view()->delete_error);
    assert(reader_annotations_toggle_edit(&s_reader_session)==READER_ANNOTATIONS_REDRAW);
    entries[0]=(book_highlight_entry_t){.chapter=1,.start_byte=42,.start_position={173},.has_position=true};
    assert(reader_annotations_row_action(&s_reader_session,0,&landing)==READER_ANNOTATIONS_LAND);
    entries[0].start_position.marker=99;
    assert(landing.chapter==1&&landing.byte==42&&landing.has_position&&landing.position.marker==173);
    fb=white_frame();uint8_t *same=white_frame();
    memset(fb,0xff,(size_t)row_bytes*UI_LOCK_HEIGHT);
    const reader_view_stats_t stats={.percent=37,.elapsed_ms=72000,.turns=15,.bookmarks=2,.page=16,.pages=47};
    reader_view_stats(fb,&stats);
    assert(ink_bytes(fb,(size_t)READER_STATS_SHEET_TOP*row_bytes,(size_t)UI_LOCK_HEIGHT*row_bytes)>0);
    uint32_t days[30]={0};days[0]=1000;days[29]=10;
    reader_view_stats_recent(same,days);reader_view_stats_recent(same,NULL);
    assert(days[0]==1000&&days[29]==10&&stats.percent==37);
    free(same);free(fb);
    puts("PASS: read-only statistics and batch highlight list; deleting the final row clamps the event-owned page");
    return 0;
}
'''

with tempfile.TemporaryDirectory() as folder:
    src = Path(folder) / 'test.c'
    src.write_text(unit)
    flags = ['cc', '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-fsanitize=address,undefined', '-fno-omit-frame-pointer']
    subprocess.run(flags + [str(src), '-o', str(Path(folder) / 'test')], check=True)
    subprocess.run([str(Path(folder) / 'test')], check=True)
