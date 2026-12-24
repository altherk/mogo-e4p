#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 chopper1026
# SPDX-License-Identifier: GPL-3.0-only
"""中文：运行真实阅读页编排，核对长按划线悬浮框、查词切换、释放、取消、关闭和迟到结果。
English: Run real reader interaction module and page adapters for hold/floating highlight menu/dictionary switch, cancel, dismissal and stale results.
"""
from pathlib import Path
import subprocess, sys, tempfile
from home_cover_cache_host_test import function
from reader_font_reflow_test_code import FONT_REFLOW, layout_declaration

ROOT = Path(__file__).resolve().parents[1]
BOOK = ROOT / "main/apps/app_book.c"
VIEW = ROOT / "main/apps/reader_view.c"
SELECTION_UI = ROOT / "main/apps/reader_selection_ui.c"
ANNOTATIONS = SELECTION_UI.with_name("reader_annotations.c")

unit = r'''
#include <assert.h>
#define READER_WIDTH 684
#define READER_HEIGHT 1216
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "reader_selection_ui.h"
#include "reader_annotations.h"
#include "reader_selection.h"
#include "book_dictionary.h"
#include "book_highlight_store.h"
#include "ui_reader_dictionary.h"
#include "ui_reader_highlight.h"
// 词典独立字体面板的宿主替身：只记录调用，不触碰真实字形。
// Host stand-ins for the dedicated dictionary face panel: record calls only, no real glyph work.
static int s_panel_prepare_calls, s_panel_release_calls;
void ttf_font_prepare_panel(const char *path) { assert(path); ++s_panel_prepare_calls; }
void ttf_font_release_panel(void) { ++s_panel_release_calls; }
static const char *s_dictionary_font_path;
const char *app_settings_dictionary_font_path(void) { return s_dictionary_font_path ? s_dictionary_font_path : ""; }
#define UI_LOCK_WIDTH 684
#define UI_LOCK_HEIGHT 1216
enum {READING,SHELF,MODE_DU};
static int s_view=READING,s_mode;static const char *s_text="踽踽独行";static size_t s_text_len=12;
static bool s_toolbar,s_clear_confirm,s_landscape_notice_open,storage;
// 面板互斥：真实 app_book.c 用 s_reader_panel 判断是否有面板打开，夹具默认无面板。
// Panel exclusion: real app_book.c checks s_reader_panel for any open panel; the fixture keeps none open.
typedef enum { READER_PANEL_NONE } reader_panel_t;
static reader_panel_t s_reader_panel;
static reader_selection_t s_dictionary_selection;static ui_reader_dictionary_t s_dictionary_view;
static book_dictionary_result_t s_dictionary_result;
static bool s_dictionary_feedback_pending,s_dictionary_presented;static EpdRect s_area;

static ui_reader_highlight_menu_t s_highlight_menu;static uint32_t s_highlight_active_id;
static bool s_highlight_rehighlight_mode;
static char s_reader_notice[128];static int64_t s_reader_notice_until;
static reader_session_t s_reader_session;
static int64_t s_dictionary_notice_until;
static unsigned generation=1,queries,cancels,draws,note_opens,saves;static bool pending,ready,map_missing,card_book=true;static size_t fixture_pages=1;
static book_layout_glyph_t glyphs[]={{0,3,10,120,30,40},{3,3,40,120,30,40},{6,3,70,120,30,40},{9,3,100,120,30,40}};
const book_layout_glyph_t *book_layout_glyphs(size_t page,size_t *n){(void)page;*n=4;return map_missing?NULL:glyphs;}
uint32_t book_layout_generation(void){return generation;}
bool book_layout_vertical(void){return false;}
static bool highlight_card_book(void){return card_book;}
static void highlights_snapshot_load(void){reader_annotations_load(&s_reader_session);}
bool book_is_epub_comic(void){return !card_book;}
bool book_file_path_is_highlight_export(const char *path){(void)path;return false;}
esp_err_t book_chapter_title_cached(size_t ch,char *out,size_t cap){snprintf(out,cap,"第 %u 章",(unsigned)ch+1);return ESP_OK;}
esp_err_t book_chapter_title(size_t ch,char *out,size_t cap){return book_chapter_title_cached(ch,out,cap);}
static const char history_bytes[]="xxABCDyy";
static bool seed_legacy;
esp_err_t book_highlight_store_load(const char *path,uint32_t size,book_highlights_t *out){
    assert(!strcmp(path,out->path)&&size==out->file_size);
    if(!seed_legacy)return ESP_ERR_NOT_FOUND;
    const char *old=history_bytes;
    uint32_t id;
    assert(book_highlights_upsert(out,0,2,4,0,"旧章",old,8,NULL,&id)==ESP_OK);
    assert(book_highlights_upsert(out,0,4,6,0,"旧章",old,8,NULL,&id)==ESP_OK);
    out->entries[1].quote[1]=0;
    return ESP_OK;
}
static bool highlight_note_begin(uint32_t id){assert(id!=0);++note_opens;return true;}
static bool map_slice,read_native,write_native,identity_slice;
bool book_layout_slice_is_identity(void){return identity_slice;}
bool book_layout_slice_has_legacy_coordinates(void){return identity_slice||reader_session_has_legacy_slice(&s_reader_session);}
bool book_layout_slice_contains_legacy(uint32_t a,uint32_t b){
    return a<b && (identity_slice?b<=4:reader_session_has_legacy_slice(&s_reader_session)&&a>=2&&b<=6);
}
const char *book_layout_slice_history_window(const void *ctx,size_t begin,size_t end){
    assert(!ctx&&s_reader_session.slice_history);
    return begin>=2&&begin<end&&end<=6?history_bytes+begin:NULL;
}
static unsigned migration_writes;
esp_err_t book_highlight_store_save_positions(const book_highlights_t *marks){assert(marks->count);++migration_writes;return ESP_OK;}
bool book_layout_slice_local_range(uint32_t *from,uint32_t *to,bool clip){
    if(identity_slice)return *from<*to&&*to<=4;
    if(!map_slice)return false;
    uint32_t a=*from,b=*to;
    if(clip){if(a<2)a=2;if(b>6)b=6;}
    if(a<2||b>6||a>=b)return false;
    *from=a-2;*to=b-2;return true;
}
bool book_layout_slice_legacy_range(uint32_t *from,uint32_t *to){
    if(identity_slice)return *from<*to&&*to<=4;
    if(!map_slice||*from>=*to||*to>4)return false;
    *from+=2;*to+=2;return true;
}
bool book_layout_native_anchor_range(uint16_t fragment,uint32_t from,uint32_t to,re_xpointer_t *a,re_xpointer_t *b){
    if(!write_native)return false;
    *a=(re_xpointer_t){.fragment=fragment,.flags=RE_XP_HINT_ONLY,.text_off_hint=100000+from};
    *b=*a;b->text_off_hint=100000+to;return true;
}
bool book_layout_native_quote(uint16_t fragment,uint32_t hint,const char *q,size_t len,re_xpointer_t *a,re_xpointer_t *b){
    (void)fragment;(void)hint;(void)q;(void)len;(void)a;(void)b;return false;
}
bool book_layout_native_range(uint16_t fragment,const re_xpointer_t *a,const re_xpointer_t *b,uint32_t *from,uint32_t *to){
    if(!read_native||fragment!=a->fragment||fragment!=b->fragment)return false;
    *from=a->text_off_hint-100000;*to=b->text_off_hint-100000;return true;
}
static bool note_composing,fail_store;
static ui_text_edit_t *note_keyboard;
static char painted_notice[128],painted_draft[128],painted_quote[128];
esp_err_t book_highlight_store_save(book_highlights_t *list){(void)list;++saves;return fail_store?ESP_ERR_NOT_FOUND:ESP_OK;}
void ui_keyboard_begin(ui_text_edit_t *edit,bool ascii_only){assert(!ascii_only);note_keyboard=edit;}
void ui_keyboard_end(void){note_keyboard=NULL;}
bool ui_keyboard_pending(void){return note_composing;}
ui_keyboard_result_t ui_keyboard_tap(int x,int y,int top,int64_t now){(void)x;(void)y;(void)top;(void)now;return UI_KEYBOARD_NONE;}
EpdRect ui_reader_highlight_editor_clear_rect(void){return(EpdRect){420,162,120,49};}
bool ui_reader_highlight_editor_tap_field(ui_text_edit_t *edit,int x,int y){(void)edit;(void)x;(void)y;return false;}
bool ui_rect_hit(EpdRect r,uint16_t x,uint16_t y){return x>=r.x&&y>=r.y&&x<r.x+r.width&&y<r.y+r.height;}
void ui_reader_highlight_editor_draw(uint8_t *fb,const char *quote,const ui_text_edit_t *edit,const char *notice){
    (void)fb;snprintf(painted_quote,sizeof(painted_quote),"%s",quote);
    snprintf(painted_draft,sizeof(painted_draft),"%s",edit->text);snprintf(painted_notice,sizeof(painted_notice),"%s",notice);
}
static size_t candidate_count=1,last_index,last_matched;
static char last_query[129];
static bool edit_opens;
void reader_dictionary_cancel(void){++cancels;pending=false;}
bool reader_dictionary_start(book_dictionary_kind_t kind,const char *q){assert(kind==s_dictionary_view.kind&&q&&*q);++queries;pending=true;snprintf(last_query,sizeof(last_query),"%s",q);return true;}
bool reader_dictionary_poll(book_dictionary_result_t *r){if(!ready)return false;ready=false;pending=false;r->status=BOOK_DICTIONARY_OK;snprintf(r->query,sizeof(r->query),"%s",last_query);last_matched=last_index;return true;}
bool reader_dictionary_start_at(book_dictionary_kind_t kind,const char *q,size_t index){assert(index<candidate_count);last_index=index;return reader_dictionary_start(kind,q);}
size_t reader_dictionary_candidate_count(book_dictionary_kind_t kind){(void)kind;return candidate_count;}
size_t reader_dictionary_matched_index(void){return last_matched;}
static void invalidate_prep(void){}
static void lock_draw(void){}
static void unlock_draw(void){}
static void copy_text(char *to,size_t cap,const char *from){snprintf(to,cap,"%s",from);}
static bool usb_storage_active(void){return storage;}
FONT_LAYOUT_DECLARATIONS
static reader_font_layout_t s_font_layout = { .path = "reader.ttf" };
static const char *active_font="reader.ttf";
static uint64_t active_font_layout_key;
static const char *ttf_font_path(void){return active_font;}
static uint64_t ttf_font_layout_key(void){return active_font_layout_key;}
static void render(app_ctx_t *ctx,uint8_t *fb){(void)ctx;(void)fb;++draws;}
EpdRect ui_reader_dictionary_selection_ex(uint8_t *fb,const reader_selection_t *s,const book_layout_glyph_t *g,size_t n,bool vertical){(void)fb;(void)vertical;uint32_t a,b;assert(reader_selection_range(s,g,n,&a,&b));return(EpdRect){10,120,120,45};}
ui_dictionary_action_t ui_reader_dictionary_action(const ui_reader_dictionary_t *v,int x,int y){
    if(y>=v->top+18 && y<v->top+74){
        if(x>=436 && x<504)return UI_DICTIONARY_EDIT;
        if(x>=504 && x<572)return UI_DICTIONARY_SOURCE;
        if(x>=572)return UI_DICTIONARY_CLOSE;
    }
    if(y<v->top)return UI_DICTIONARY_CLOSE;
    if(v->kind!=BOOK_DICTIONARY_CHINESE && x==269)return UI_DICTIONARY_EN_ZH;
    if(v->kind!=BOOK_DICTIONARY_CHINESE && x==410)return UI_DICTIONARY_EN_EN;
    if(y==v->top+500 && x==50 && v->offset)return UI_DICTIONARY_PREV;
    if(y==v->top+500 && x==550 && v->next_offset)return UI_DICTIONARY_NEXT;
    return UI_DICTIONARY_NONE;
}
size_t ui_reader_dictionary_next_page(const book_dictionary_result_t *r,size_t off){return r->status==BOOK_DICTIONARY_OK && off+1<fixture_pages ? off+1 : 0;}
static bool stub_menu_layout(ui_reader_highlight_menu_t *menu,ui_hl_menu_mode_t mode,bool can_hl,bool can_dict,bool has_note,EpdRect bounds,int sw,int sh,int top_safe){
    (void)bounds;(void)sw;(void)sh;(void)top_safe;
    memset(menu,0,sizeof(*menu));menu->mode=mode;menu->can_highlight=can_hl;menu->can_dictionary=can_dict;menu->has_note=has_note;
    if(mode==UI_HL_MENU_SELECT){
        if(can_hl)menu->actions[menu->count++]=UI_HL_ACTION_HIGHLIGHT;
        if(can_dict)menu->actions[menu->count++]=UI_HL_ACTION_DICTIONARY;
    } else if(mode==UI_HL_MENU_JUST_SAVED){
        menu->actions[menu->count++]=UI_HL_ACTION_NOTE;
        menu->actions[menu->count++]=UI_HL_ACTION_DELETE;
    } else if(mode==UI_HL_MENU_EXISTING){
        menu->actions[menu->count++]=UI_HL_ACTION_NOTE;
        menu->actions[menu->count++]=UI_HL_ACTION_REHIGHLIGHT;
        menu->actions[menu->count++]=UI_HL_ACTION_DELETE;
        if(can_dict)menu->actions[menu->count++]=UI_HL_ACTION_DICTIONARY;
    }
    menu->box=(EpdRect){100,40,400,68};
    for(int i=0;i<menu->count;++i)menu->buttons[i]=(EpdRect){100+i*100,40,100,68};
    return menu->count>0;
}
bool ui_reader_highlight_menu_layout(ui_reader_highlight_menu_t *m,ui_hl_menu_mode_t mode,bool ch,bool cd,bool hn,EpdRect b,int sw,int sh,int ts){return stub_menu_layout(m,mode,ch,cd,hn,b,sw,sh,ts);}
ui_hl_action_t ui_reader_highlight_menu_hit(const ui_reader_highlight_menu_t *m,int x,int y){
    if(m->mode==UI_HL_MENU_NONE||y<m->box.y||y>=m->box.y+m->box.height||x<m->box.x||x>=m->box.x+m->box.width)return UI_HL_ACTION_NONE;
    for(int i=0;i<m->count;++i)if(x<m->buttons[i].x+m->buttons[i].width)return m->actions[i];
    return UI_HL_ACTION_NONE;
}
static app_redraw_t dictionary_dismiss(void);
static app_redraw_t dict_edit_begin(const char *query){(void)query;return edit_opens?APP_REDRAW_PAGE:APP_REDRAW_NONE;}
'''

unit = unit.replace("FONT_LAYOUT_DECLARATIONS", layout_declaration())
unit += function("reader_font_layout_matches", FONT_REFLOW) + "\n"
for name in ('reader_view_selection_handle', 'reader_view_selection_bounds', 'dictionary_next_offset',
             'reader_view_dictionary_ready', 'reader_view_dictionary_step'):
    unit += function(name, VIEW) + "\n"

# 只借用页面的真实适配层；手势和查词状态机作为独立翻译单元编译。
# Borrow the real page adapters; compile the selection and lookup state machine as its own translation unit.
adapter = BOOK.read_text().split("static reader_selection_ui_t s_selection_ui =", 1)[1].split(
    "static app_redraw_t dictionary_tick(", 1)[0]
unit += "static reader_selection_ui_t s_selection_ui =" + adapter + function("dictionary_tick", BOOK) + "\n"

unit += r'''
static uint8_t fb[684*1216/2];static app_touch_t touch;
static app_ctx_t ctx;
static app_redraw_t event_at(ui_gesture_type_t type,int x0,int y0,int x,int y){ui_gesture_event_t e={.type=type,.x0=x0,.y0=y0,.x=x,.y=y};bool handled=false;return dictionary_gesture(&ctx,&e,&handled);}
static app_redraw_t event(ui_gesture_type_t type,int x,int y){return event_at(type,15,130,x,y);}
int main(void){
 ui_reader_dictionary_t v={.kind=BOOK_DICTIONARY_CHINESE,.loading=true};
 book_dictionary_result_t result={.status=BOOK_DICTIONARY_OK};
 size_t history[READER_DICTIONARY_HISTORY_MAX],depth=0;
 fixture_pages=READER_DICTIONARY_HISTORY_MAX+2;
 assert(!reader_view_dictionary_step(&v,&result,history,&depth,UI_DICTIONARY_NEXT));
 reader_view_dictionary_ready(&v,&result,depth);
 for (size_t i=0;i<READER_DICTIONARY_HISTORY_MAX;++i)
    assert(reader_view_dictionary_step(&v,&result,history,&depth,UI_DICTIONARY_NEXT) && v.offset==i+1);
 assert(!v.next_offset && !reader_view_dictionary_step(&v,&result,history,&depth,UI_DICTIONARY_NEXT));
 for (size_t i=READER_DICTIONARY_HISTORY_MAX;i>0;--i)
    assert(reader_view_dictionary_step(&v,&result,history,&depth,UI_DICTIONARY_PREV) && v.offset==i-1);
 assert(!depth && !reader_view_dictionary_step(&v,&result,history,&depth,UI_DICTIONARY_PREV));
 fixture_pages=1;
 ctx.fb=fb;ctx.touch=&touch;ctx.now_ms=500;memset(fb,255,sizeof(fb));
 strcpy(s_reader_session.book.path,"/sdcard/books/demo.txt");
 strcpy(s_reader_session.book.title,"测试书");s_reader_session.book.file_size=12;
 s_reader_session.content.utf8=(char *)s_text;s_reader_session.content.len=s_text_len;
 highlights_snapshot_load();
 assert(dictionary_long_drag(&ctx));s_toolbar=true;assert(!dictionary_long_drag(&ctx));s_toolbar=false;
 s_landscape_notice_open=true;assert(!dictionary_long_drag(&ctx));s_landscape_notice_open=false;

 // TF 卡书籍先呈现划线菜单；按住不可发布异步释义。/ TF books offer a highlight menu; never publish an async result while held.
 unsigned before=queries;
 assert(event(UI_GESTURE_LONG_PRESS,15,130)==APP_REDRAW_AREA);
 assert(s_dictionary_selection.active&&s_dictionary_selection.dragging&&queries==before);
 assert(s_dictionary_feedback_pending&&s_mode==MODE_DU&&s_area.width==120);
 ctx.now_ms=580;assert(event(UI_GESTURE_MOVE,115,130)==APP_REDRAW_NONE&&queries==before);
 ctx.now_ms=650;assert(event(UI_GESTURE_MOVE,115,130)==APP_REDRAW_AREA);
 assert(!strcmp(s_dictionary_selection.query,"踽踽独行")&&queries==before);
 assert(event(UI_GESTURE_RELEASE,115,130)==APP_REDRAW_PAGE&&queries==before&&s_highlight_menu.mode==UI_HL_MENU_SELECT&&!s_dictionary_view.open);
 // 点击「查词」按钮（第 2 个按钮 x=250,y=60）打开字典卡片。
 assert(event_at(UI_GESTURE_TAP,250,60,250,60)==APP_REDRAW_PAGE&&queries==before+1&&s_dictionary_view.open&&s_highlight_menu.mode==UI_HL_MENU_NONE);
 ready=true;touch.touched=true;assert(dictionary_tick(&ctx)==APP_REDRAW_NONE&&ready&&s_dictionary_view.loading);
 touch.touched=false;assert(dictionary_tick(&ctx)==APP_REDRAW_PAGE&&!s_dictionary_view.loading);
 assert(event(UI_GESTURE_SWIPE_L,15,130)==APP_REDRAW_PAGE&&!s_dictionary_selection.active);

 // 2) 点击「划线」立即保存并就地切换为「写注释」「删除」，点空白保留划线退出。
 assert(event(UI_GESTURE_LONG_PRESS,15,130)==APP_REDRAW_AREA);
 assert(event(UI_GESTURE_RELEASE,45,130)==APP_REDRAW_PAGE&&s_highlight_menu.mode==UI_HL_MENU_SELECT);
 assert(event_at(UI_GESTURE_TAP,150,60,150,60)==APP_REDRAW_PAGE&&reader_annotations_view()->count==1&&saves==1&&s_highlight_menu.mode==UI_HL_MENU_JUST_SAVED);
 assert(event_at(UI_GESTURE_TAP,50,500,50,500)==APP_REDRAW_PAGE&&!s_dictionary_selection.active&&reader_annotations_view()->count==1);

 // 3) 长按已划线区域自动框选整条，松手弹出「写注释 / 重新划线 / 删除 / 查词」。
 assert(event(UI_GESTURE_LONG_PRESS,15,130)==APP_REDRAW_AREA&&s_selection_ui.existing_hold&&s_highlight_active_id==1);
 assert(event(UI_GESTURE_RELEASE,15,130)==APP_REDRAW_PAGE&&!s_selection_ui.existing_hold&&s_highlight_menu.mode==UI_HL_MENU_EXISTING);
 // 点「写注释」进入注释编辑页回调。
 assert(event_at(UI_GESTURE_TAP,150,60,150,60)==APP_REDRAW_PAGE&&note_opens==1);
 // 点「删除」清空划线并关闭悬浮框。
 assert(event_at(UI_GESTURE_TAP,350,60,350,60)==APP_REDRAW_PAGE&&reader_annotations_view()->count==0&&saves==2&&!s_dictionary_selection.active);

 // 4) 拖动取消、布局代次失效、USB 与切字体失效。/ Drag cancellation, stale generation, USB and font changes.
 assert(event(UI_GESTURE_LONG_PRESS,15,130)==APP_REDRAW_AREA);before=queries;
 assert(event(UI_GESTURE_CANCEL,15,130)==APP_REDRAW_AREA&&!s_dictionary_selection.active&&queries==before);
 assert(s_dictionary_feedback_pending&&s_mode==MODE_DU&&s_area.width==120);
 s_dictionary_presented=true;touch.touched=true;assert(dictionary_tick(&ctx)==APP_REDRAW_NONE);
 touch.touched=false;assert(dictionary_tick(&ctx)==APP_REDRAW_PAGE);s_dictionary_presented=false;
 assert(event(UI_GESTURE_LONG_PRESS,15,130)==APP_REDRAW_AREA);assert(event(UI_GESTURE_RELEASE,15,130)==APP_REDRAW_PAGE);
 ++generation;assert(dictionary_tick(&ctx)==APP_REDRAW_PAGE&&!s_dictionary_selection.active);
 --generation;assert(event(UI_GESTURE_LONG_PRESS,15,130)==APP_REDRAW_AREA);storage=true;
 assert(dictionary_tick(&ctx)==APP_REDRAW_PAGE&&!s_dictionary_selection.active);storage=false;
 assert(event(UI_GESTURE_LONG_PRESS,15,130)==APP_REDRAW_AREA);active_font="changed.ttf";
 assert(dictionary_tick(&ctx)==APP_REDRAW_PAGE&&!s_dictionary_selection.active);active_font="reader.ttf";
 assert(event(UI_GESTURE_LONG_PRESS,15,130)==APP_REDRAW_AREA);++s_reader_session.position.chapter;
 assert(dictionary_tick(&ctx)==APP_REDRAW_PAGE&&!s_dictionary_selection.active);--s_reader_session.position.chapter;
 map_missing=true;assert(event(UI_GESTURE_LONG_PRESS,15,130)==APP_REDRAW_AREA);
 assert(s_dictionary_notice_until==ctx.now_ms+2400&&s_area.width==268&&!s_dictionary_selection.active);
 ctx.now_ms=s_dictionary_notice_until;touch.touched=true;assert(dictionary_tick(&ctx)==APP_REDRAW_NONE);
 touch.touched=false;assert(dictionary_tick(&ctx)==APP_REDRAW_PAGE&&!s_dictionary_notice_until);map_missing=false;

 // 5) 内置书籍（card_book=false）直接查词并保留完整英汉/英英翻页。
 card_book=false;
 s_text="Book";s_text_len=4;
 for(unsigned i=0;i<4;++i)glyphs[i]=(book_layout_glyph_t){i,1,10+i*20,120,20,40};
 assert(event(UI_GESTURE_LONG_PRESS,15,130)==APP_REDRAW_AREA&&!strcmp(s_dictionary_selection.query,"Book"));
 assert(event(UI_GESTURE_RELEASE,15,130)==APP_REDRAW_PAGE&&s_dictionary_view.open&&s_dictionary_view.kind==BOOK_DICTIONARY_EN_ZH);
 fixture_pages=3;ready=true;assert(dictionary_tick(&ctx)==APP_REDRAW_PAGE);
 ui_gesture_event_t tap={.type=UI_GESTURE_TAP,.x0=550,.y0=s_dictionary_view.top+500};bool handled=false;
 assert(dictionary_gesture(&ctx,&tap,&handled)==APP_REDRAW_PAGE&&s_dictionary_view.offset==1&&s_dictionary_view.next_offset==2);
 tap.x0=410;
 assert(dictionary_gesture(&ctx,&tap,&handled)==APP_REDRAW_PAGE&&s_dictionary_view.kind==BOOK_DICTIONARY_EN_EN);
 // 顶部“词典”按钮按命中序号循环切换来源；底部来源行只读，英汉/英英与“修改”沿用当前查询词。
 candidate_count=3;last_matched=0;s_selection_ui.source_index=0;
 tap.x0=600;tap.y0=s_dictionary_view.top+550;
 assert(dictionary_gesture(&ctx,&tap,&handled)==APP_REDRAW_NONE);
 tap.x0=538;tap.y0=s_dictionary_view.top+46;
 assert(dictionary_gesture(&ctx,&tap,&handled)==APP_REDRAW_PAGE&&s_dictionary_view.loading&&last_index==1);
 ready=true;assert(dictionary_tick(&ctx)==APP_REDRAW_PAGE&&s_selection_ui.source_index==1);
 assert(dictionary_gesture(&ctx,&tap,&handled)==APP_REDRAW_PAGE&&last_index==2);
 ready=true;assert(dictionary_tick(&ctx)==APP_REDRAW_PAGE&&s_selection_ui.source_index==2);
 assert(dictionary_gesture(&ctx,&tap,&handled)==APP_REDRAW_PAGE&&last_index==0);
 ready=true;assert(dictionary_tick(&ctx)==APP_REDRAW_PAGE&&s_selection_ui.source_index==0);
 tap.x0=470;tap.y0=s_dictionary_view.top+46;
 edit_opens=true;assert(dictionary_gesture(&ctx,&tap,&handled)==APP_REDRAW_PAGE);edit_opens=false;
 snprintf(s_dictionary_result.query,sizeof(s_dictionary_result.query),"edited");
 tap.x0=269;tap.y0=s_dictionary_view.top+500;
 assert(dictionary_gesture(&ctx,&tap,&handled)==APP_REDRAW_PAGE&&!strcmp(last_query,"edited")&&s_dictionary_view.kind==BOOK_DICTIONARY_EN_ZH);
 candidate_count=1;tap.x0=538;tap.y0=s_dictionary_view.top+46;
 assert(dictionary_gesture(&ctx,&tap,&handled)==APP_REDRAW_PAGE&&s_reader_notice_until==ctx.now_ms+2200);
 s_reader_notice_until=0;last_index=0;last_matched=0;
 assert(dictionary_dismiss()==APP_REDRAW_PAGE);
 const char *original="Note 文";
 uint32_t note_id=0;
 assert(reader_annotations_change(&s_reader_session,0,0,6,&note_id) && note_id);
 assert(reader_annotations_note_stage(note_id)&&!note_keyboard);
 reader_annotations_note_begin();
 assert(note_keyboard && ui_text_edit_insert(note_keyboard,original));
 const unsigned prior_saves=saves;
 reader_annotations_note_paint(fb);
 assert(saves==prior_saves&&!reader_annotations_has_note(note_id)&&!strcmp(painted_draft,original)&&!strcmp(painted_quote,"踽踽"));
 note_composing=true;
 assert(reader_annotations_note_tap(600,120,ctx.now_ms)==READER_ANNOTATION_NOTE_REDRAW&&saves==prior_saves&&note_keyboard);
 reader_annotations_note_paint(fb);assert(strstr(painted_notice,"候选字"));
 note_composing=false;fail_store=true;
 assert(reader_annotations_note_tap(600,120,ctx.now_ms)==READER_ANNOTATION_NOTE_REDRAW&&saves==prior_saves+1&&note_keyboard);
 reader_annotations_note_paint(fb);assert(strstr(painted_notice,"TF 卡")&&!strcmp(painted_draft,original));
 fail_store=false;
 assert(reader_annotations_note_tap(600,120,ctx.now_ms)==READER_ANNOTATION_NOTE_SAVED&&saves==prior_saves+2&&!note_keyboard);
 assert(reader_annotations_has_note(note_id)&&!strcmp(reader_annotations_view()->entries[0].note,original));
 assert(reader_annotations_note_stage(note_id));reader_annotations_note_begin();
 assert(reader_annotations_note_tap(430,180,ctx.now_ms)==READER_ANNOTATION_NOTE_REDRAW&&note_keyboard&&!note_keyboard->text[0]);
 assert(reader_annotations_note_tap(60,120,ctx.now_ms)==READER_ANNOTATION_NOTE_CANCEL&&saves==prior_saves+2&&!note_keyboard);
 assert(!strcmp(reader_annotations_view()->entries[0].note,original));
 reader_annotations_clear();
 assert(!reader_annotations_view()&&!reader_annotations_note_stage(note_id));
 // 历史窗口与仅结构两条路径必须写入各自的持久化坐标。/ History-window and structural-only paths persist different coordinate namespaces.
 s_reader_session.sliced=true;s_reader_session.content=(html_text_t){.utf8="ABCD",.len=4};
 s_reader_session.slice_meta.len=8;
 s_reader_session.slice_history=(struct book_slice_history *)&s_reader_session;
 s_reader_session.layout_owned=true;
 card_book=true;highlights_snapshot_load();
 map_slice=write_native=true;read_native=false;
 uint32_t mark=0,a=0,b=0;
 assert(reader_annotations_change(&s_reader_session,0,1,3,&mark));
 const book_highlight_entry_t *stored=&reader_annotations_view()->entries[0];
 assert(stored->start_byte==3&&stored->end_byte==5&&stored->has_position&&!strcmp(stored->quote,"BC"));
 assert(reader_annotations_hit(&s_reader_session,0,1,&a,&b)==mark&&a==1&&b==3);
 map_slice=false;
 assert(reader_annotations_range(&s_reader_session,mark,&a,&b)&&a==UINT32_MAX&&b==UINT32_MAX);
 assert(!reader_annotations_change(&s_reader_session,mark,1,2,&mark));
 read_native=true;
 assert(reader_annotations_range(&s_reader_session,mark,&a,&b)&&a==1&&b==3);
 assert(!migration_writes);
 map_slice=true;
 s_reader_session.layout_owned=false;
 assert(!reader_session_legacy_window(&s_reader_session,0,3,5,2));
 s_reader_session.layout_owned=true;
 assert(!reader_session_legacy_window(&s_reader_session,0,1,3,2));
 assert(!memcmp(reader_session_legacy_window(&s_reader_session,0,3,5,2),"BC",2));
 seed_legacy=true;highlights_snapshot_load();seed_legacy=false;
 assert(migration_writes==1&&reader_annotations_view()->count==2);
 assert(reader_annotations_view()->entries[0].has_position&&!reader_annotations_view()->entries[1].has_position);
 reader_annotations_upgrade(&s_reader_session);assert(migration_writes==1);
 s_reader_session.slice_history=NULL;s_reader_session.slice_meta=(reader_slice_meta_t){0};highlights_snapshot_load();
 assert(reader_annotations_change(&s_reader_session,0,0,2,&mark));
 stored=&reader_annotations_view()->entries[0];
 assert(stored->start_byte==100000&&stored->end_byte==100002&&stored->has_position);
 assert(reader_annotations_range(&s_reader_session,mark,&a,&b)&&a==0&&b==2);
 // 身份映射不持有旧影子；新划线仍写旧字节与完整原文。/ Identity slices write old offsets and the complete quote without an old shadow.
 identity_slice=s_reader_session.identity=true;read_native=false;highlights_snapshot_load();
 assert(reader_annotations_change(&s_reader_session,0,1,4,&mark));
 stored=&reader_annotations_view()->entries[0];
 assert(stored->start_byte==1&&stored->end_byte==4&&stored->has_position&&!strcmp(stored->quote,"BCD"));
 assert(reader_annotations_range(&s_reader_session,mark,&a,&b)&&a==1&&b==4);
 reader_annotations_clear();
 puts("PASS: highlight/dictionary routing, note retry/cancel, distinct structural/legacy ranges and verified quote upgrade");
}
'''

with tempfile.TemporaryDirectory(dir=ROOT / "build") as folder:
    work = Path(folder)
    (work / "test.c").write_text(unit)
    header = (ROOT / "tools/ui_gesture_stubs/app.h").read_text()
    header += "\ntypedef enum { APP_REDRAW_NONE, APP_REDRAW_AREA, APP_REDRAW_PAGE } app_redraw_t;\n"
    (work / "app.h").write_text(header)
    # 屏蔽 book_highlight_store.c 中的磁盘保存，只复用其内存模型函数。
    store_src = (ROOT / "main/book/book_highlight_store.c").read_text()
    store_src = store_src.replace(
        "esp_err_t book_highlight_store_save(book_highlights_t *list) {",
        "esp_err_t book_highlight_store_save_unused(book_highlights_t *list) {",
    )
    for name in ("load", "save_positions"):
        store_src = store_src.replace(f"esp_err_t book_highlight_store_{name}(", f"esp_err_t book_highlight_store_{name}_unused(")
    (work / "store.c").write_text(store_src)
    subprocess.run(
        [
            "cc", "-std=c11", "-DREADER_NATIVE_TEXT_HOST", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
            "-fsanitize=address,undefined", "-ffunction-sections", "-fdata-sections",
            "-I" + str(work),
            "-I" + str(ROOT / "main/font"),
            "-I" + str(ROOT / "tools/ui_gesture_stubs"),
            "-I" + str(ROOT / "main/ui"),
            "-I" + str(ROOT / "main/apps"),
            "-I" + str(ROOT / "main"),
            "-I" + str(ROOT / "main/book"),
            "-I" + str(ROOT / "main/settings"),
            "-I" + str(ROOT / "main/services"),
            "-I" + str(ROOT / "tools/book_layout_stubs"),
            "-I" + str(ROOT / "tools/book_source_host_stubs"),
            str(work / "test.c"),
            str(SELECTION_UI), str(ANNOTATIONS),
            str(work / "store.c"),
            str(ROOT / "main/reader_engine/re_xpointer_wire.c"),
            str(ROOT / "main/book/reader_selection.c"),
            str(ROOT / "main/book/reader_session.c"),
            str(ROOT / "main/ui/ui_text_edit.c"),
            "-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections",
            "-o", str(work / "test"),
        ],
        check=True,
    )
    subprocess.run([str(work / "test")], check=True)
