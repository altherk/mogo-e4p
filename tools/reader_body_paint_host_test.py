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


unit = re.search(r'^#define READER_HEADING_TITLE_BYTES[^\n]*',
                 (ROOT / 'main/ui/ui_reader_heading.h').read_text(), re.M)[0] + '\n' + r'''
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
static char s_chapter_heading_title[128]="",s_chapter_heading_label[64]="",s_reader_notice[64]="";
static const char s_landscape_turn_notice[] = "横屏阅读\n仅支持普通翻页";
static bool s_landscape_notice_open, s_landscape_notice_mute;
static int s_chapter_lead_height,s_chapter_lead_width;
// 桩：只有正文与页眉/页脚/状态栏计数，别的页面函数都不参与。
// Stubs: only the body and a chrome call count; no other page function takes part.
static int chrome_calls;
static EpdRect body_rect(void);
static bool app_settings_reader_statusbar(void){return statusbar_on;}
static int app_settings_book_tracking(void){return 0;}
static bool app_settings_book_vertical(void){return false;}
static unsigned app_settings_system_font_size(void){return 120;}
static void ui_reader_notice_draw(uint8_t *fb,const char *message,unsigned scale){(void)fb;(void)message;(void)scale;}
static void ui_reader_notice_confirm_draw(uint8_t *fb,const char *message,const char *checkbox,const char *confirm,bool muted,unsigned scale){(void)fb;(void)message;(void)checkbox;(void)confirm;(void)muted;(void)scale;}
static void ui_text_set_system_scale(bool on){(void)on;}
static void ui_nav_status(uint8_t *fb){(void)fb;++chrome_calls;}
static void draw_reader_header(uint8_t *fb){(void)fb;++chrome_calls;}
static bool book_layout_page_has_chapter_lead(size_t page){return page==0;}
static int book_layout_chapter_lead_y(size_t page){(void)page;return 0;}
static void draw_vertical_heading(uint8_t *fb,EpdRect body){(void)fb;(void)body;++chrome_calls;}
static void draw_vertical_heading_text(uint8_t *fb,EpdRect body,const char *title,const char *label){(void)title;(void)label;draw_vertical_heading(fb,body);}
static bool book_layout_page_chapter_title(size_t page,char *title,size_t capacity){(void)page;if(capacity)title[0]=0;return false;}
// 题头带与样式编号按固件取值；这个测试只关心正文是否被外框擦掉。
// Band and style index match the firmware; this test only checks the body surviving the chrome.
enum {APP_BOOK_TITLE_STYLE_PLAIN=3};
#define APP_BOOK_TITLE_SIZE_DEFAULT 48
static unsigned app_settings_book_title_style(void){return APP_BOOK_TITLE_STYLE_PLAIN;}
static const char *reader_background_path(void){return "grid";}
static unsigned app_settings_book_title_size(void){return APP_BOOK_TITLE_SIZE_DEFAULT;}
// 题头带高按固件取值；draw_reader_outer 的实参要和真源码一致。
// The band height matches the firmware; draw_reader_outer passes it straight from the real source.
static EpdRect reader_heading_band(int top){return (EpdRect){36,top,612,294};}
static void draw_reader_title_style(uint8_t *fb,EpdRect band,int style,int size,const char *label,const char *title){(void)fb;(void)band;(void)style;(void)size;(void)label;(void)title;++chrome_calls;}
static void draw_reader_images(uint8_t *fb,size_t page,EpdRect body){(void)fb;(void)page;(void)body;}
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

static void ui_hairline(uint8_t *fb,int y,int x,int w,uint8_t gray){(void)fb;(void)y;(void)x;(void)w;(void)gray;++chrome_calls;}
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
static void book_layout_draw_page(uint8_t *fb,size_t page,EpdRect rect,int px){
    (void)page;(void)px;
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
static void ui_nav_battery_draw(uint8_t *fb,int x,int y){(void)fb;(void)x;(void)y;}
static bool font_has_percent=true;
static bool ttf_font_has_text(const char *text){return font_has_percent||!text||!strchr(text,'%');}
static bool ui_font_has_text(const char *text){(void)text;return true;}
static void ui_text_fixed_vc(uint8_t *fb,int x,int cy,int px,const char *text,enum EpdFontFlags align,bool inv){(void)fb;(void)x;(void)cy;(void)text;(void)align;(void)inv;++chrome_calls;++footer_builtin_draws;footer_px=px;}
static void reader_chrome_data(reader_chrome_data_t *data){*data=(reader_chrome_data_t){.title="图书",.chapter="第2章【灵葫芦】",.page=2,.page_count=47,.percent=20,.clock="12:00",.battery=85,.date="11-07"};}
static int64_t s_dictionary_notice_until;
typedef struct {int unused;} book_layout_glyph_t;
static struct {bool active;char query[8];} s_dictionary_selection;
static struct {bool open;} s_dictionary_view;
static struct {char query[8];} s_dictionary_result;
static struct {size_t count;} s_highlights;
static bool s_highlights_loaded;
static uint32_t s_highlight_active_id;
enum {UI_HL_MENU_NONE = 0};
static struct {int mode;} s_highlight_menu;
static bool book_layout_vertical(void){return false;}
static unsigned app_settings_book_reading_line(void){return 0;}
static const book_layout_glyph_t *book_layout_glyphs(size_t page,size_t *count){(void)page;*count=0;return NULL;}
static void ui_reader_dictionary_notice(uint8_t *fb){(void)fb;}
#define ui_reader_dictionary_selection(...) ((void)glyphs,(void)count)
#define ui_reader_dictionary_selection_ex(...) ((void)glyphs,(void)count)
#define ui_reader_dictionary_draw(...) ((void)s_dictionary_view,(void)s_dictionary_result)
#define ui_reader_highlight_draw_saved(...) ((void)hl_glyphs,(void)skip_id)
#define ui_reader_highlight_menu_draw(...) ((void)0)
'''
for name in ('chrome_copy', 'cut_last_utf8', 'slot_text', 'chrome_face_ready', 'chrome_face_width',
             'chrome_face_draw', 'chrome_face_vc', 'slot_measure', 'slot_trim', 'layout_slots', 'slot_place',
             'slot_battery_icon_left', 'reader_chrome_draw_footer_row'):
    unit += function(name, chrome) + '\n'
for name in ('clamp_radius', 'ui_fill_round_rect_raw', 'ui_fill_round_rect'):
    if name == 'ui_fill_round_rect_raw':
        unit += function('epd_fill_circle_helper', ROOT / 'components/epdiy/src/epdiy.c') + '\n'
    unit += function(name, KIT) + '\n'
for name in ('reader_footer_height', 'reader_area', 'body_rect_for_tracking', 'body_rect', 'progress_rect'):
    unit += function(name, BOOK) + '\n'
unit += function('draw_reader_bookmark_mark', BOOK) + '\n'
unit += function('draw_reader_composite', BOOK) + '\n'
unit += function('draw_reader_outer', BOOK) + '\n'
unit += function('draw_reader', BOOK) + '\n'
unit += r'''
static uint8_t *white_frame(void){
    uint8_t *fb=malloc((size_t)UI_LOCK_WIDTH*UI_LOCK_HEIGHT/2);
    assert(fb);
    memset(fb,0xff,(size_t)UI_LOCK_WIDTH*UI_LOCK_HEIGHT/2);
    return fb;
}
int main(void){
    uint8_t *fb;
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
    for(int height=57;height<=121;height+=8){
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
            assert(previous_top==1192-height+27&&footer_px==28);
            free(fb);fb=white_frame();s_reader_progress_bar=false;footer_builtin_draws=footer_card_draws=0;
            draw_reader_outer(fb,page);
            assert(ink_bytes(fb,0,(size_t)UI_LOCK_HEIGHT*row_bytes)==0);
            assert(footer_builtin_draws==previous_draws&&footer_top==previous_top);
            free(fb);
        }
    }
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
    for(int progress=0;progress<2;++progress)for(int height=57;height<=121;height+=8)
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
    // 填满正文排版带后仍留有9行白，预绘补画外框也必须保留这些边界。
    // Even a fully painted text band leaves nine white rows; prefetched chrome preserves them.
    for(int status=0;status<2;++status)for(int visible=0;visible<4;++visible)
    for(int progress=0;progress<2;++progress){
        statusbar_on=status;s_chrome_visible[0]=visible&1;s_chrome_visible[1]=visible&2;
        s_chrome_height[1]=57;s_reader_progress_bar=progress;
        for(int prefetched=0;prefetched<2;++prefetched){
            fb=white_frame();
            if(prefetched){book_layout_draw_page(fb,5,body_rect(),s_px);draw_reader_outer(fb,5);}
            else draw_reader(fb,5);
            EpdRect area=reader_area(),body=body_rect();
            assert(body.y-area.y==9&&area.y+area.height-body.y-body.height==9);
            assert(ink_bytes(fb,(size_t)area.y*row_bytes,(size_t)body.y*row_bytes)==0);
            assert(ink_bytes(fb,(size_t)(body.y+body.height)*row_bytes,
                               (size_t)(area.y+area.height)*row_bytes)==0);
            assert(body_ink(fb)==body.height*row_bytes);
            if(!s_chrome_visible[1])assert(body.y+body.height==UI_LOCK_HEIGHT-(progress?12:0)-9);
            if(!status&&!s_chrome_visible[0])assert(body.y==9);
            free(fb);
        }
    }
    puts("PASS: ordinary and prefetched draws preserve 9px white gaps for every bar/status/progress combination");
    // The indicator is exact black with no backing box; mark only the requested page, never paint over body text.
    marked_page=3;
    for(int margin=0;margin<=24;margin+=24)for(int prefetched=0;prefetched<2;++prefetched){
        s_margin[MARGIN_RIGHT]=margin;
        uint8_t *plain=white_frame();
        draw_reader(plain,4);
        fb=white_frame();
        EpdRect area=reader_area(),body=body_rect();
        if(prefetched){book_layout_draw_page(fb,3,body,s_px);draw_reader_outer(fb,3);}
        else draw_reader(fb,3);
        const int h=margin?20:7,w=h*7/10,x=READER_WIDTH-4-w,y=area.y+2;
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
        draw_reader_bookmark_mark(fb,3,body);
        assert(((fb[(size_t)y*row_bytes+x/2]>>((x%2)*4))&15)==0);
        int center=x+w/2;
        assert(((fb[(size_t)(y+h-1)*row_bytes+center/2]>>((center%2)*4))&15)==15);
        free(plain);free(fb);
    }
    puts("PASS: pure black bookmark has a notched tail, stays out of the body, and follows the requested page on direct and prefetched paints");
    return 0;
}
'''

with tempfile.TemporaryDirectory() as folder:
    src = Path(folder) / 'test.c'
    src.write_text(unit)
    flags = ['cc', '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-fsanitize=address,undefined', '-fno-omit-frame-pointer']
    subprocess.run(flags + [str(src), '-o', str(Path(folder) / 'test')], check=True)
    subprocess.run([str(Path(folder) / 'test')], check=True)
