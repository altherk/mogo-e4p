"""Exercise the firmware's unified 3-tab directory layout, hit testing and pure painting on the host."""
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
typedef enum {
    UI_ICON_CHEVRON_LEFT,
    UI_ICON_CHEVRON_RIGHT,
    UI_ICON_CHEVRON_DOWN,
    UI_ICON_PAGER_CHEVRON_FIRST,
    UI_ICON_PAGER_CHEVRON_LAST,
    UI_ICON_BOOKMARK,
    UI_ICON_BOOKMARK_CHECK,
    UI_ICON_BOOK_OPEN,
    UI_ICON_TEXT_ALIGN_START,
    UI_ICON_CHECK,
} ui_icon_t;
void ui_clear_page(uint8_t *fb);
void ui_fill_rect_fast(EpdRect rect, uint8_t gray, uint8_t *framebuffer);
void ui_fill_round_rect(uint8_t *fb, EpdRect r, int radius, uint8_t gray);
void ui_fill_round_rect_raw(uint8_t *fb, EpdRect r, int radius, uint8_t gray);
void ui_draw_round_rect(uint8_t *fb, EpdRect r, int radius, uint8_t gray);
void ui_draw_round_rect_raw(uint8_t *fb, EpdRect r, int radius, uint8_t gray);
void ui_draw_icon(uint8_t *fb, int cx, int cy, int size, ui_icon_t icon, uint8_t gray);
void ui_text_fixed(uint8_t *fb,int x,int y,int px,const char *text,enum EpdFontFlags align,bool inverse);
void ui_text_fixed_vc(uint8_t *fb,int x,int cy,int px,const char *text,enum EpdFontFlags align,bool inverse);
void ui_text_fixed_ink_vc(uint8_t *fb,int x,int cy,int px,const char *text,enum EpdFontFlags align,uint8_t gray);
int ui_text_fixed_width_px(int px,const char *text);
int ui_text_effective_px(int px);
int ui_text_fit_px(int px,int width_limit,int height_limit,const char *text);
EpdRect ui_inset_rect(EpdRect rect,int d);
void ui_text_box(uint8_t *fb,EpdRect box,int px,const char *text,enum EpdFontFlags align,bool inverse);
int ui_text_title_fit(char *text,int px,int width,const char *sample);
int ui_text_title_measure(int preferred_px,const char *text,const char *sample,int *out_px);
int ui_text_title_width_px(int px,const char *text,const char *sample);
void ui_text_title_background_vc(uint8_t *fb,int x,int y,int px,const char *text,const char *sample,enum EpdFontFlags align,uint8_t background);
void ui_text_title_bold_vc(uint8_t *fb,int x,int y,int px,const char *text,const char *sample,enum EpdFontFlags align);
void ui_text_title_ink_vc(uint8_t *fb,int x,int y,int px,const char *text,const char *sample,enum EpdFontFlags align,uint8_t ink,uint8_t paper);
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
static int labels, bold_labels, title_fits, title_draws;
static int progress_titles, toc_modal_titles, step_labels, confirm_titles;
static int selected_dots, disclosure_icons, check_icons, badge_rects;
static size_t nav_shift, seen_sources[16];
static int seen_count, live_title_reads;
static bool hierarchy;
static const uint8_t levels[] = {0, 1, 2, 1, 0, 0, 1, 2, 3, 4, 5, 0};
uint8_t book_navigation_level(size_t i) { return hierarchy && i < sizeof(levels) ? levels[i] : 0; }
void epd_fill_rect(EpdRect rect,uint8_t color,uint8_t *fb){(void)rect;(void)color;(void)fb;}
void ui_fill_rect_fast(EpdRect rect,uint8_t color,uint8_t *fb){epd_fill_rect(rect,color,fb);}
void epd_fill_circle(int x,int y,int radius,uint8_t color,uint8_t *fb){
    (void)fb;
    if (color == UI_GRAY_BLACK && radius == 7 && x == TOC_RIGHT - 30 && y >= TOC_ROW_TOP) selected_dots++;
}
void epd_draw_circle(int x,int y,int radius,uint8_t color,uint8_t *fb){(void)x;(void)y;(void)radius;(void)color;(void)fb;}
void ui_clear_page(uint8_t *fb){(void)fb;}
void ui_fill_round_rect(uint8_t *fb,EpdRect r,int radius,uint8_t gray){(void)fb;(void)r;(void)radius;(void)gray;}
void ui_fill_round_rect_raw(uint8_t *fb,EpdRect r,int radius,uint8_t gray){
    (void)fb;(void)radius;
    if (r.width == 48 && r.height == 48 && gray == TOC_IOS_BADGE_FILL) badge_rects++;
}
void ui_draw_round_rect(uint8_t *fb,EpdRect r,int radius,uint8_t gray){(void)fb;(void)r;(void)radius;(void)gray;}
void ui_draw_round_rect_raw(uint8_t *fb,EpdRect r,int radius,uint8_t gray){(void)fb;(void)r;(void)radius;(void)gray;}
void ui_draw_icon(uint8_t *fb,int cx,int cy,int size,ui_icon_t icon,uint8_t gray){
    (void)fb;(void)cx;(void)cy;(void)size;(void)gray;
    if ((icon == UI_ICON_CHEVRON_RIGHT || icon == UI_ICON_CHEVRON_DOWN) && size == 22 && gray == UI_GRAY_BLACK)
        disclosure_icons++;
    if (icon == UI_ICON_CHECK) check_icons++;
}
void ui_text_fixed(uint8_t *fb,int x,int y,int px,const char *text,enum EpdFontFlags align,bool inverse){
    (void)fb;(void)x;(void)y;(void)px;(void)align;(void)inverse;
    assert(!strchr(text,'\n') && !strchr(text,'\r') && !strchr(text,'\t'));
    if (strstr(text,"跳到阅读进度")) progress_titles++;
    if (strstr(text,"跳到目录位置")) toc_modal_titles++;
    if (!strcmp(text,"−") || !strcmp(text,"+")) step_labels++;
    if (strstr(text,"删除选中的")) confirm_titles++;
    labels++;
}
void ui_text_fixed_vc(uint8_t *fb,int x,int cy,int px,const char *text,enum EpdFontFlags align,bool inverse){
    ui_text_fixed(fb,x,cy,px,text,align,inverse);
}
void ui_text_fixed_ink_vc(uint8_t *fb,int x,int cy,int px,const char *text,enum EpdFontFlags align,uint8_t gray){
    (void)gray;
    ui_text_fixed(fb,x,cy,px,text,align,false);
}
int ui_text_fixed_width_px(int px,const char *text){
    int width = 0;
    for (; *text; text++)
        if (((unsigned char)*text & 0xc0) != 0x80) width += ((unsigned char)*text < 128 ? px / 2 : px);
    return width;
}
int ui_text_effective_px(int px){return px;}
int ui_text_fit_px(int px,int width_limit,int height_limit,const char *text){
    (void)height_limit;
    while (px > 12 && ui_text_fixed_width_px(px, text) > width_limit) --px;
    return px;
}
int ui_text_title_fit(char *text,int px,int width,const char *sample){
    assert(!strcmp(text, sample));
    ++title_fits;
    while (*text && ui_text_fixed_width_px(px, text) > width) {
        size_t n = strlen(text) - 1;
        while (n && ((unsigned char)text[n] & 0xc0) == 0x80) --n;
        text[n] = 0;
    }
    return px;
}
int ui_text_title_measure(int preferred_px,const char *text,const char *sample,int *out_px){
    (void)sample;
    if (out_px) *out_px = preferred_px;
    return ui_text_fixed_width_px(preferred_px, text);
}
int ui_text_title_width_px(int px,const char *text,const char *sample){
    (void)sample;
    return ui_text_fixed_width_px(px, text);
}
void ui_text_title_background_vc(uint8_t *fb,int x,int y,int px,const char *text,const char *sample,enum EpdFontFlags align,uint8_t background){
    assert(background == UI_GRAY_WHITE);
    if (sample) ++title_draws;
    ui_text_fixed(fb,x,y,px,text,align,false);
}
void ui_text_title_bold_vc(uint8_t *fb,int x,int y,int px,const char *text,const char *sample,enum EpdFontFlags align){
    if (sample) ++title_draws;
    ++bold_labels;
    ui_text_fixed(fb,x,y,px,text,align,false);
}
void ui_text_title_ink_vc(uint8_t *fb,int x,int y,int px,const char *text,const char *sample,enum EpdFontFlags align,uint8_t ink,uint8_t paper){
    (void)sample;(void)ink;(void)paper;
    ui_text_fixed(fb,x,y,px,text,align,false);
}
EpdRect ui_inset_rect(EpdRect r,int d){return (EpdRect){r.x+d,r.y+d,r.width-2*d,r.height-2*d};}
void ui_text_box(uint8_t *fb,EpdRect box,int px,const char *text,enum EpdFontFlags align,bool inverse){
    assert(box.width>0&&box.height>0);
    ui_text_fixed(fb,box.x,box.y,px,text,align,inverse);
}
bool ui_rect_hit(EpdRect r,int x,int y){return x>=r.x&&x<r.x+r.width&&y>=r.y&&y<r.y+r.height;}
void ui_hairline(uint8_t *fb,int y,int x,int width,uint8_t gray){(void)fb;(void)y;(void)x;(void)width;(void)gray;}
void ui_nav_status(uint8_t *fb){(void)fb;}
void ui_nav_back(uint8_t *fb,int x,int y){(void)fb;(void)x;(void)y;}
esp_err_t book_navigation_title_cached(size_t position,char *out,size_t cap){
    size_t index = book_navigation_chapter(position);
    if (seen_count < 16) seen_sources[seen_count++] = index;
    const char *name = index == 0 ? "第一章\n重叠\t标题" : "普通章节";
    snprintf(out, cap, "%s", name);
    return ESP_OK;
}
esp_err_t book_navigation_title(size_t position,char *out,size_t cap){
    ++live_title_reads;
    return book_navigation_title_cached(position,out,cap);
}
size_t book_navigation_chapter(size_t position){return hierarchy && position == 0 ? SIZE_MAX : position+nav_shift;}

int main(void){
    assert(BOOK_TOC_ROWS == 9);
    assert(book_toc_pages(0)==1 && book_toc_pages(9)==1 && book_toc_pages(10)==2);
    assert(book_toc_hit(58,110,0,10)==BOOK_TOC_BACK);
    assert(book_toc_hit(580,110,0,10)==BOOK_TOC_JUMP);
    assert(book_toc_hit(100,190,0,10)==BOOK_TOC_TAB_0);
    assert(book_toc_hit(340,190,0,10)==BOOK_TOC_TAB_1);
    assert(book_toc_hit(580,190,0,10)==BOOK_TOC_TAB_2);
    assert(book_toc_hit(260,1170,0,10)==BOOK_TOC_TAB_0);
    assert(book_toc_hit(342,1170,0,10)==BOOK_TOC_TAB_1);
    assert(book_toc_hit(420,1170,0,10)==BOOK_TOC_TAB_2);
    assert(book_toc_hit(100,TOC_ROW_TOP+10,0,10)==0);
    assert(book_toc_hit(100,TOC_ROW_TOP+10,1,10)==9);
    assert(book_toc_hit(100,TOC_ROW_TOP+TOC_ROW_STEP+10,1,10)==-1);
    assert(book_toc_hit(80,1100,0,80)==BOOK_TOC_SKIP_PREV);
    assert(book_toc_hit(180,1100,0,80)==BOOK_TOC_PREV);
    assert(book_toc_hit(340,1100,0,80)==BOOK_TOC_PAGE_JUMP);
    assert(book_toc_hit(500,1100,0,80)==BOOK_TOC_NEXT);
    assert(book_toc_hit(600,1100,0,80)==BOOK_TOC_SKIP_NEXT);

    assert(book_toc_jump_hit(120,515)==BOOK_TOC_JUMP_DEC);
    assert(book_toc_jump_hit(550,515)==BOOK_TOC_JUMP_INC);
    assert(book_toc_jump_hit(120,850)==BOOK_TOC_JUMP_CANCEL);
    assert(book_toc_jump_hit(480,850)==BOOK_TOC_JUMP_CONFIRM);
    assert(book_toc_jump_hit(342,612)==BOOK_TOC_JUMP_TRACK);
    assert(book_toc_confirm_hit(120,665)==BOOK_TOC_CONFIRM_CANCEL);
    assert(book_toc_confirm_hit(480,665)==BOOK_TOC_CONFIRM_DELETE);
    assert(book_toc_confirm_hit(10,10)==BOOK_TOC_CONFIRM_CANCEL);
    assert(book_toc_jump_percent(92)==0 && book_toc_jump_percent(592)==100);
    assert(book_toc_page_from_percent(0,24)==0 && book_toc_page_from_percent(100,24)==23);

    char title[160]; one_line(title,sizeof(title),"  第一章\n 重叠\t标题  ");
    assert(strcmp(title,"第一章 重叠 标题")==0);
    char long_title[160]; memset(long_title,'A',sizeof(long_title)-1); long_title[159]=0;
    fit_line(long_title,30,100); assert(strstr(long_title,"…")!=NULL);

    uint8_t fb = 0;
    book_toc_render(&fb,"书名\n下一行",10,1,0,42,"");
    assert(selected_dots == 1 && title_draws == 10 && bold_labels >= 3);
    book_toc_render_jump(&fb,BOOK_TOC_JUMP_MODE_PROGRESS,168,60,"目标位置 · 第 12 / 48 节","第十二章\n夜航");
    assert(progress_titles == 1 && step_labels == 2);
    book_toc_render_jump(&fb,BOOK_TOC_JUMP_MODE_TOC,168,60,NULL,NULL);
    assert(toc_modal_titles == 1 && step_labels == 4);

    // 嵌套折叠测试：折叠不移动进度，点击箭头返回折叠码，纯绘制不触发磁盘读题。
    hierarchy = true;
    size_t count = sizeof(levels);
    assert(book_toc_prepare(count, 9) == 1 && book_toc_visible_count(count) == count);
    assert(book_toc_hit(60, TOC_ROW_TOP + 20, 0, count) == BOOK_TOC_TOGGLE_BASE);
    assert(book_toc_hit(400, TOC_ROW_TOP + 20, 0, count) == BOOK_TOC_TOGGLE_BASE);
    assert(book_toc_hit(80, TOC_ROW_TOP + TOC_ROW_STEP + 20, 0, count) == BOOK_TOC_TOGGLE_BASE - 1);
    assert(book_toc_hit(230, TOC_ROW_TOP + TOC_ROW_STEP + 20, 0, count) == 1);
    assert(book_toc_toggle(BOOK_TOC_TOGGLE_BASE - 1) == 0 && book_toc_visible_count(count) == 11);
    assert(book_toc_toggle(BOOK_TOC_TOGGLE_BASE) == 0 && book_toc_visible_count(count) == 9);
    assert(book_toc_prepare(count, 2) == 0 && book_toc_visible_count(count) == 12);
    seen_count = 0; disclosure_icons = 0;
    book_toc_render(&fb,"目录",count,2,0,42,"");
    assert(seen_count == 9 && seen_sources[0] == SIZE_MAX && seen_sources[2] == 2 && disclosure_icons > 0);
    assert(!live_title_reads);

    // 书签 Tab 与编辑态测试
    book_toc_bookmark_item_t bm_items[2] = {
        {"第一章", 14, 1, true, true},
        {"第二章", 0, 2, false, false},
    };
    book_toc_bookmarks_view_t bm = {
        .items = bm_items, .count = 2, .page = 0, .pages = 2,
        .total_count = 8, .selected_count = 1, .edit = true, .confirm = false,
    };
    assert(book_toc_hit_tab(580, 110, BOOK_TOC_TAB_BOOKMARKS, 0, count, &bm, NULL) == BOOK_TOC_EDIT_TOGGLE);
    assert(book_toc_hit_tab(340, 190, BOOK_TOC_TAB_BOOKMARKS, 0, count, &bm, NULL) == -1); // 编辑态锁定 Tab 切换
    assert(book_toc_hit_tab(100, TOC_EDIT_BAR_Y + 20, BOOK_TOC_TAB_BOOKMARKS, 0, count, &bm, NULL) == BOOK_TOC_SELECT_ALL);
    assert(book_toc_hit_tab(450, TOC_EDIT_BAR_Y + 20, BOOK_TOC_TAB_BOOKMARKS, 0, count, &bm, NULL) == BOOK_TOC_DELETE_SELECTED);
    assert(book_toc_hit_tab(200, TOC_CARD_TOP + 20, BOOK_TOC_TAB_BOOKMARKS, 0, count, &bm, NULL) == 0);
    assert(book_toc_hit_tab(200, TOC_CARD_TOP + TOC_BM_EDIT_ROW_H + 20, BOOK_TOC_TAB_BOOKMARKS, 0, count, &bm, NULL) == 1);
    bm.confirm = true;
    assert(book_toc_hit_tab(420, 665, BOOK_TOC_TAB_BOOKMARKS, 0, count, &bm, NULL) == BOOK_TOC_CONFIRM_DELETE);
    book_toc_render_view(&fb, "三体", BOOK_TOC_TAB_BOOKMARKS, 130, count, 2, 0, 32, "", &bm, NULL);
    assert(badge_rects == 2 && check_icons == 1 && confirm_titles == 1);

    // 划线 Tab（双行引文 + 不支持态）
    book_toc_highlight_item_t hl_items[2] = {
        {"宇宙就是一座黑暗森林，每个文明都是带枪的猎人，像幽灵般潜行于林间。", "核心隐喻", "黑暗森林", 17, true},
        {"给岁月以文明。", NULL, "地下城", 15, false},
    };
    book_toc_highlights_view_t hl = {
        .items = hl_items, .count = 2, .page = 0, .pages = 1,
        .total_count = 2, .selected_count = 0, .available = true, .edit = false,
    };
    assert(book_toc_hit_tab(580, 110, BOOK_TOC_TAB_HIGHLIGHTS, 0, count, NULL, &hl) == BOOK_TOC_EDIT_TOGGLE);
    assert(book_toc_hit_tab(200, TOC_CARD_TOP + 20, BOOK_TOC_TAB_HIGHLIGHTS, 0, count, NULL, &hl) == 0);
    assert(book_toc_hit_tab(200, TOC_CARD_TOP + TOC_HL_ROW_H + 20, BOOK_TOC_TAB_HIGHLIGHTS, 0, count, NULL, &hl) == 1);
    book_toc_render_view(&fb, "三体", BOOK_TOC_TAB_HIGHLIGHTS, 130, count, 2, 0, 32, "", NULL, &hl);
    hl.available = false; hl.count = 0; hl.total_count = 0;
    assert(book_toc_hit_tab(580, 110, BOOK_TOC_TAB_HIGHLIGHTS, 0, count, NULL, &hl) == -1);
    book_toc_render_view(&fb, "三体", BOOK_TOC_TAB_HIGHLIGHTS, 100, count, 2, 0, 32, "", NULL, &hl);

    book_toc_clear();
    puts("book_toc: unified 3-tab layout, nested collapse, batch edit, modals and pure paint passed");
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
