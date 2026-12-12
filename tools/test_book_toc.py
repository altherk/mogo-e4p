"""Exercise the firmware's real directory layout and title normalization on the host."""
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "main/apps/book_toc.c"

STUBS = {
    "epdiy.h": """#pragma once
#include <stdint.h>
typedef struct {int x,y,width,height;} EpdRect;
enum EpdFontFlags {EPD_DRAW_ALIGN_LEFT=0, EPD_DRAW_ALIGN_CENTER=1, EPD_DRAW_ALIGN_RIGHT=2};
void epd_fill_rect(EpdRect rect, uint8_t color, uint8_t *fb);
void epd_fill_circle(int x,int y,int radius,uint8_t color,uint8_t *fb);
void epd_draw_circle(int x,int y,int radius,uint8_t color,uint8_t *fb);
""",
    "book_source.h": """#pragma once
#include <stddef.h>
#include <stdint.h>
typedef int esp_err_t;
#define ESP_OK 0
esp_err_t book_navigation_title(size_t position, char *out, size_t cap);
size_t book_navigation_chapter(size_t position);
uint8_t book_navigation_level(size_t position);
esp_err_t book_navigation_title_cached(size_t position, char *out, size_t cap);
""",
    "ui_kit.h": """#pragma once
#include <stdbool.h>
#include "epdiy.h"
#define UI_LOCK_WIDTH 684
#define UI_LOCK_HEIGHT 1216
#define UI_GRAY_WHITE 255
#define UI_GRAY_BLACK 0
void ui_clear_page(uint8_t *fb);
void ui_fill_rect_fast(EpdRect rect, uint8_t gray, uint8_t *framebuffer);
void ui_fill_round_rect(uint8_t *fb, EpdRect r, int radius, uint8_t gray);
void ui_fill_rect_fast(EpdRect rect, uint8_t gray, uint8_t *fb);
void ui_draw_round_rect(uint8_t *fb, EpdRect r, int radius, uint8_t gray);
void ui_text_fixed(uint8_t *fb,int x,int y,int px,const char *text,enum EpdFontFlags align,bool inverse);
int ui_text_fixed_width_px(int px,const char *text);
int ui_text_effective_px(int px);
EpdRect ui_inset_rect(EpdRect rect,int d);
void ui_text_box(uint8_t *fb,EpdRect box,int px,const char *text,enum EpdFontFlags align,bool inverse);
int ui_text_title_fit(char *text,int px,int width,const char *sample);
void ui_text_title_background_vc(uint8_t *fb,int x,int y,int px,const char *text,const char *sample,enum EpdFontFlags align,uint8_t background);
bool ui_rect_hit(EpdRect r,int x,int y);
void ui_hairline(uint8_t *fb,int y,int x,int width,uint8_t gray);
""",
    "ui_nav.h": """#pragma once
#include <stdint.h>
void ui_nav_status(uint8_t *fb);
void ui_nav_back(uint8_t *fb,int x,int y);
""",
}

HARNESS = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "book_toc.c"
static int cards;
static int labels;
static int large_titles,skip_labels,jump_summary,borders,pager_labels,jump_labels;
static int progress_titles,toc_modal_titles,step_labels,current_badges,selected_dots;
static size_t nav_shift,seen_sources[8];
static int seen_count, live_title_reads, arrow_pixels;
static bool hierarchy;
static const uint8_t levels[] = {0, 1, 2, 1, 0, 0, 1, 2, 3, 4, 5, 0};
uint8_t book_navigation_level(size_t i) { return hierarchy && i < sizeof(levels) ? levels[i] : 0; }
static int title_fits,title_draws,white_titles,gray_cards;
void epd_fill_rect(EpdRect rect,uint8_t color,uint8_t *fb){(void)rect;(void)color;(void)fb;}
void ui_fill_rect_fast(EpdRect rect,uint8_t color,uint8_t *fb){
    if (color == UI_GRAY_BLACK && rect.width <= 13 && rect.height <= 13) ++arrow_pixels;
    epd_fill_rect(rect,color,fb);
}
void epd_fill_circle(int x,int y,int radius,uint8_t color,uint8_t *fb){
    (void)fb;
    if(color==UI_GRAY_BLACK){assert(radius==8 && x==TOC_RIGHT-34 && y>=TOC_ROW_TOP);selected_dots++;}
}
void epd_draw_circle(int x,int y,int radius,uint8_t color,uint8_t *fb){(void)x;(void)y;(void)radius;(void)color;(void)fb;}
void ui_clear_page(uint8_t *fb){(void)fb;}
void ui_fill_round_rect(uint8_t *fb,EpdRect r,int radius,uint8_t gray){
    (void)fb;(void)radius;
    // 仅允许轨道(高 8px)和实黑确认键(0x40)使用非白填充；目录行、页码胶囊与预览卡全部纯白。
    // Only the 8px slider track and solid-black Confirm button use non-white fills; rows, pager pills and preview cards stay pure white.
    if(gray!=UI_GRAY_WHITE && !(r.height==8 && (gray==0x80 || gray==0x40)) && !(r.y==850 && gray==0x40)) gray_cards++;
    cards++;
}
void ui_draw_round_rect(uint8_t *fb,EpdRect r,int radius,uint8_t gray){(void)fb;(void)r;(void)radius;assert(gray<=0x60);borders++;}
void ui_text_fixed(uint8_t *fb,int x,int y,int px,const char *text,enum EpdFontFlags align,bool inverse){
    (void)fb;(void)x;(void)y;(void)px;(void)align;(void)inverse;
    assert(!strchr(text,'\n') && !strchr(text,'\r') && !strchr(text,'\t'));
    if(px==30) large_titles++;
    if(strstr(text,"10页")){assert(px>=24);skip_labels++;}
    if(strstr(text,"上页")||strstr(text,"下页")){assert(px>=26);pager_labels++;}
    if(strstr(text,"进度跳转")){assert(px>=28);jump_labels++;}
    if(strstr(text,"跳到阅读进度")) progress_titles++;
    if(strstr(text,"跳到目录位置")) toc_modal_titles++;
    if(!strcmp(text,"−")||!strcmp(text,"+")) step_labels++;
    if(!strcmp(text,"当前")) current_badges++;
    if(strstr(text,"第 99～105 节")) jump_summary++;
    labels++;
}
int ui_text_fixed_width_px(int px,const char *text){int width=0;for(;*text;text++)if(((unsigned char)*text&0xc0)!=0x80)width+=((unsigned char)*text<128?px/2:px);return width;}
int ui_text_effective_px(int px){return px;}
int ui_text_title_fit(char *text,int px,int width,const char *sample){
    assert(!strcmp(text,sample));++title_fits;
    while(*text&&ui_text_fixed_width_px(px,text)>width){size_t n=strlen(text)-1;while(n&&((unsigned char)text[n]&0xc0)==0x80)--n;text[n]=0;}
    return px;
}
void ui_text_title_background_vc(uint8_t *fb,int x,int y,int px,const char *text,const char *sample,enum EpdFontFlags align,uint8_t background){
    assert(title_fits==title_draws+1&&strstr(sample,text)==sample);++title_draws;
    assert(background==UI_GRAY_WHITE);
    if(px==30) white_titles++;
    ui_text_fixed(fb,x,y,px,text,align,false);
}
EpdRect ui_inset_rect(EpdRect r,int d){return (EpdRect){r.x+d,r.y+d,r.width-2*d,r.height-2*d};}
void ui_text_box(uint8_t *fb,EpdRect box,int px,const char *text,enum EpdFontFlags align,bool inverse){assert(box.width>0&&box.height>0);ui_text_fixed(fb,box.x,box.y,px,text,align,inverse);}
bool ui_rect_hit(EpdRect r,int x,int y){return x>=r.x&&x<r.x+r.width&&y>=r.y&&y<r.y+r.height;}
void ui_hairline(uint8_t *fb,int y,int x,int width,uint8_t gray){(void)fb;(void)y;(void)x;(void)width;(void)gray;}
void ui_nav_status(uint8_t *fb){(void)fb;}
void ui_nav_back(uint8_t *fb,int x,int y){(void)fb;(void)x;(void)y;}
esp_err_t book_navigation_title_cached(size_t position,char *out,size_t cap){
    size_t index=book_navigation_chapter(position);
    if(seen_count<8)seen_sources[seen_count++]=index;
    const char *name=index==0?"第一章\n重叠\t标题":"普通章节";
    snprintf(out,cap,"%s",name);
    return ESP_OK;
}
esp_err_t book_navigation_title(size_t position,char *out,size_t cap){
    ++live_title_reads; return book_navigation_title_cached(position,out,cap);
}
size_t book_navigation_chapter(size_t position){return hierarchy && position == 0 ? SIZE_MAX : position+nav_shift;}
int main(void){
    assert(book_toc_pages(0)==1 && book_toc_pages(7)==1 && book_toc_pages(8)==2);
    assert(book_toc_hit(58,110,0,8)==BOOK_TOC_BACK);
    assert(book_toc_hit(100,270,0,8)==0);
    assert(book_toc_hit(100,270,1,8)==7);
    assert(book_toc_hit(100,TOC_ROW_TOP+TOC_ROW_STEP,1,8)==-1);
    assert(book_toc_hit(600,1060,0,8)==BOOK_TOC_SKIP_NEXT);
    assert(book_toc_hit(98,1060,0,80)==BOOK_TOC_SKIP_PREV);
    assert(book_toc_hit(190,1060,0,80)==BOOK_TOC_PREV);
    assert(book_toc_hit(340,1060,0,80)==BOOK_TOC_PAGE_JUMP);
    assert(book_toc_hit(480,1060,0,80)==BOOK_TOC_NEXT);
    assert(book_toc_hit(320,1130,0,80)==BOOK_TOC_JUMP);
    assert(book_toc_jump_hit(120,540)==BOOK_TOC_JUMP_DEC);
    assert(book_toc_jump_hit(550,540)==BOOK_TOC_JUMP_INC);
    assert(book_toc_jump_hit(120,880)==BOOK_TOC_JUMP_CANCEL);
    assert(book_toc_jump_hit(480,880)==BOOK_TOC_JUMP_CONFIRM);
    assert(book_toc_jump_hit(342,640)==BOOK_TOC_JUMP_TRACK);
    assert(book_toc_jump_percent(92)==0 && book_toc_jump_percent(592)==100);
    assert(book_toc_page_from_percent(0,24)==0);
    assert(book_toc_page_from_percent(4,24)==0);
    assert(book_toc_page_from_percent(60,24)==14);
    assert(book_toc_page_from_percent(100,24)==23);
    char title[160]; one_line(title,sizeof(title),"  第一章\n 重叠\t标题  ");
    assert(strcmp(title,"第一章 重叠 标题")==0);
    char long_title[160]; memset(long_title,'A',sizeof(long_title)-1);long_title[159]=0;
    fit_line(long_title,30,100);assert(strstr(long_title,"…")!=NULL);
    uint8_t fb=0;
    book_toc_render(&fb,"书名\n下一行",8,1,0,42,"");
    assert(cards==13 && labels>=16 && large_titles==7 && skip_labels==2);
    assert(borders==28 && pager_labels==2 && jump_labels==1);
    assert(title_draws==8 && white_titles==7 && selected_dots==1 && current_badges==0 && gray_cards==0);
    book_toc_render_jump(&fb,BOOK_TOC_JUMP_MODE_PROGRESS,168,60,"目标位置 · 第 12 / 48 节","第十二章\n夜航");
    assert(progress_titles==1 && step_labels==2 && title_draws==9 && gray_cards==0);
    book_toc_render_jump(&fb,BOOK_TOC_JUMP_MODE_TOC,168,60,NULL,NULL);
    assert(toc_modal_titles==1 && jump_summary==1 && step_labels==4 && gray_cards==0);
    nav_shift=1;seen_count=0;book_toc_render(&fb,"目录",4,1,0,100,"");
    assert(seen_count==4&&seen_sources[0]==1&&seen_sources[3]==4 && selected_dots==2 && gray_cards==0);
    hierarchy = true;
    nav_shift = 0;
    size_t count = sizeof(levels);
    assert(book_toc_prepare(count,8)==1 && book_toc_visible_count(count)==count);
    assert(book_toc_hit(60,270,0,count)==BOOK_TOC_TOGGLE_BASE);
    assert(book_toc_hit(400,270,0,count)==BOOK_TOC_TOGGLE_BASE);
    assert(book_toc_hit(80,378,0,count)==BOOK_TOC_TOGGLE_BASE-1);
    assert(book_toc_hit(230,378,0,count)==1);
    assert(book_toc_toggle(BOOK_TOC_TOGGLE_BASE-1)==0 && book_toc_visible_count(count)==11);
    assert(book_toc_hit(230,486,0,count)==3);
    assert(book_toc_toggle(BOOK_TOC_TOGGLE_BASE)==0 && book_toc_visible_count(count)==9);
    assert(book_toc_hit(230,378,0,count)==4);
    assert(book_toc_toggle(BOOK_TOC_TOGGLE_BASE)==0 && book_toc_visible_count(count)==11);
    assert(book_toc_prepare(count,2)==0);
    assert(book_toc_visible_count(count)==12 && book_toc_hit(230,486,0,count)==2);
    assert(book_toc_toggle(BOOK_TOC_TOGGLE_BASE-2)==-1);
    seen_count=0;arrow_pixels=0;
    book_toc_render(&fb,"目录",count,2,0,42,"");
    assert(seen_count==7 && seen_sources[0]==SIZE_MAX && seen_sources[2]==2 && arrow_pixels==28);
    assert(!live_title_reads);
    assert(book_toc_toggle(BOOK_TOC_TOGGLE_BASE-5)==0 && book_toc_visible_count(count)==7);
    book_toc_clear();
    assert(book_toc_prepare(count,8)==1 && book_toc_visible_count(count)==12);
    puts("book_toc: nested collapse, pure groups, current reveal, original destinations, pure paint and existing modal behavior passed");
    return 0;
}
'''

with tempfile.TemporaryDirectory() as tmp:
    directory = Path(tmp)
    for name, content in STUBS.items():
        (directory / name).write_text(content)
    harness = directory / "test.c"
    harness.write_text(HARNESS)
    output = directory / "test"
    subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                    "-fsanitize=address,undefined", "-I", str(directory),
                    "-I", str(SOURCE.parent), str(harness), str(ROOT / "main/reader_engine/re_toc.c"), "-o", str(output)], check=True)
    subprocess.run([str(output)], check=True)
