#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""中文：真实九格几何、编辑事务与正文九动作回归。/ Real grid geometry, editing transactions and nine body actions."""
from pathlib import Path
import re
import subprocess
import tempfile
from home_cover_cache_host_test import function
from reader_session_test_state import position_state
from run_reader_baseline import toolchain

ROOT = Path(__file__).resolve().parents[1]
BOOK = ROOT/'main/apps/app_book.c'
UI = ROOT/'main/ui/ui_reader_tap_grid.c'
SETTINGS = ROOT/'main/settings/settings.h'
CONTROLS = ROOT/'main/apps/reader_controls_settings.c'
source = BOOK.read_text()
unit = position_state(page=0) + r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "book_reader_input.h"
#include "settings.h"
#include "ui_reader_tap_grid.h"
enum {READING,SHELF,READER_PANEL_NONE,READER_PANEL_TOOLS,READER_PANEL_TURN_SETTINGS,READER_PANEL_REFRESH_SETTINGS,READER_PANEL_TAP_GRID,READER_PANEL_BACKGROUND};
static void ui_reader_bg_sheet_close(void){}
typedef struct {uint8_t count;} app_touch_t;
typedef struct {int64_t now_ms;bool user_activity,released,consumed;const app_touch_t *touch;} app_ctx_t;
typedef enum {APP_REDRAW_NONE,APP_REDRAW_PAGE,APP_REDRAW_FULL} app_redraw_t;
typedef struct {app_redraw_t redraw;bool accepted;} app_back_result_t;
typedef enum {
    E0470_TURN_LTR = 0, E0470_TURN_RTL = 1, E0470_TURN_TTB = 2, E0470_TURN_BTT = 3,
    E0470_TURN_TL_BR = 4, E0470_TURN_TR_BL = 5, E0470_TURN_BL_TR = 6, E0470_TURN_BR_TL = 7,
} e0470_turn_dir_t;
#define UI_SWIPE_MIN_PX 120
typedef enum {UI_GESTURE_TAP,UI_GESTURE_SWIPE_L,UI_GESTURE_SWIPE_R,UI_GESTURE_SWIPE_U,UI_GESTURE_SWIPE_D,UI_GESTURE_CANCEL} ui_gesture_type_t;
typedef struct {ui_gesture_type_t type;uint16_t x0,y0,x,y;} ui_gesture_event_t;
static bool s_water_turn_pending;
static e0470_turn_dir_t s_water_turn_dir;
static int s_view=READING,s_reader_panel=READER_PANEL_NONE,s_reader_slider;
static int64_t s_stats_activity_ms,s_reader_notice_until;
static char s_reader_notice[128];
static bool s_reader_tools_toggle, s_clear_confirm, s_landscape_notice_open;
static char *s_text="book";
static struct {bool active;} s_dictionary_selection;
typedef struct{bool active;}reader_sweep_t;
static reader_sweep_t s_sweep;
static bool s_sweep_confirm;
static bool s_scan_pending;
static void sweep_disarm(void){s_sweep.active=false;s_sweep_confirm=false;}
static app_redraw_t sweep_set_active(app_ctx_t *ctx,bool on){(void)ctx;s_sweep.active=on;return APP_REDRAW_PAGE;}
static app_redraw_t sweep_cancel_confirm(app_ctx_t *ctx){(void)ctx;s_sweep_confirm=false;return APP_REDRAW_PAGE;}
static app_redraw_t __attribute__((unused)) sweep_gesture(app_ctx_t *ctx,const ui_gesture_event_t *ev,bool *handled){(void)ctx;(void)ev;*handled=false;return APP_REDRAW_NONE;}
static EpdRect current_body={36,96,612,1104};
static bool status_bar, s_chrome_visible[2], s_reader_progress_bar=true;
static int screen_height=1216, s_chrome_height[2]={80,100};
#define READER_HEIGHT screen_height
#define READER_FOOTER_PROGRESS_SPACE 19
#define READER_EDGE_PROGRESS_SPACE 12
#ifndef UI_BAR_MARGIN
#define UI_BAR_MARGIN 20
#endif
bool app_settings_reader_statusbar(void){return status_bar;}
static int screen_width=684;
#define READER_WIDTH screen_width
#define READER_BAR_TOP 1096
#define READER_CHAPTER_BAR_HEIGHT 84
#define READER_CHAPTER_SCRUBBER_HEIGHT 152
#define READER_CHAPTER_BAR_GAP 18
#define READER_CHAPTER_BAR_SHADOW 4
#define READER_CHAPTER_BAR_TOP (READER_BAR_TOP - READER_CHAPTER_BAR_GAP - READER_CHAPTER_BAR_HEIGHT)
#define READER_CHAPTER_SCRUBBER_TOP (READER_BAR_TOP - READER_CHAPTER_BAR_GAP - READER_CHAPTER_SCRUBBER_HEIGHT)
static bool s_chapter_scrubber_open,s_chapter_scrubber_dragging,s_chapter_scrubber_preview_painted,s_chapter_scrubber_feedback_pending,s_chapter_scrubber_feedback_settle;
static int64_t s_chapter_scrubber_next_preview_ms;
static EpdRect body_rect(void){return current_body;}

static bool ui_rect_hit(EpdRect r,int x,int y){return x>=r.x&&x<r.x+r.width&&y>=r.y&&y<r.y+r.height;}
static unsigned invalidates,saves,turns,homes,refreshes,lights,panel_calls,links,toc_opens,bookmark_toggles,screenshots;
static bool fail_save,shake,light_on,light_ready=true,image_slots,rtl;
static int last_direction,link_at=-1;
static struct {struct {unsigned count;} links;} s_reader_controller;
static bool native_link;
static unsigned native_hits,return_hits;
enum {READER_JUMP_RETURN};
static EpdRect reader_return_link_rect(void){return (EpdRect){90,190,30,30};}
static bool reader_structural_land(app_ctx_t *ctx,int intent,const void *target){
 (void)ctx;assert(intent==READER_JUMP_RETURN&&!target);++return_hits;return true;
}
static bool reader_follow_native_link(app_ctx_t *ctx,int x,int y){
 (void)ctx;(void)x;(void)y;if(!native_link)return false;++native_hits;return true;
}
static app_reader_tap_mode_t configured_mode;
static uint8_t configured[9];
bool app_settings_reader_shake_turn(void){return shake;}
void app_settings_set_reader_shake_turn(bool on){shake=on;}
app_reader_tap_mode_t app_settings_reader_tap_mode(void){return configured_mode;}
static unsigned reads;
app_reader_key_action_t app_settings_reader_tap_action(unsigned cell){assert(cell<9);++reads;return configured[cell];}
bool app_settings_reader_vertical_turn(void){return configured_mode==APP_READER_TAP_VERTICAL;}
bool app_settings_book_vertical(void){return rtl;}
bool app_settings_set_reader_tap_config(app_reader_tap_mode_t mode,const uint8_t *actions){
 ++saves;if(fail_save)return false;configured_mode=mode;memcpy(configured,actions,9);return true;
}
static void invalidate_prep(void){++invalidates;}
static void copy_text(char *out,size_t cap,const char *in){snprintf(out,cap,"%s",in);}
static app_redraw_t reader_toggle_touch(app_ctx_t *ctx){(void)ctx;assert(0);return APP_REDRAW_NONE;}
static app_redraw_t dictionary_dismiss(void){s_dictionary_selection.active=false;return APP_REDRAW_PAGE;}
static app_redraw_t reader_jump_chapter(app_ctx_t *ctx,int dir){(void)ctx;(void)dir;assert(0);return APP_REDRAW_NONE;}
static app_redraw_t turn_page(app_ctx_t *ctx,int direction){(void)ctx;++turns;last_direction=direction;s_water_turn_pending=true;s_water_turn_dir=direction>0?E0470_TURN_RTL:E0470_TURN_LTR;return APP_REDRAW_PAGE;}
static app_redraw_t reader_return(app_ctx_t *ctx){(void)ctx;++homes;return APP_REDRAW_PAGE;}
// 全局返回不应从九宫格触发。/ A tap-grid action must not dispatch global Back.
static app_back_result_t book_edge_back(app_ctx_t *ctx){(void)ctx;assert(0);return (app_back_result_t){APP_REDRAW_NONE,false};}
static app_redraw_t reader_open_toc(app_ctx_t *ctx){(void)ctx;++toc_opens;return APP_REDRAW_PAGE;}
static bool already_bookmarked;
static bool bookmark_toggle_current(void){++bookmark_toggles;already_bookmarked=!already_bookmarked;return true;}
static app_redraw_t reader_manual_refresh(app_ctx_t *ctx){(void)ctx;++refreshes;return APP_REDRAW_FULL;}
static int app_screenshot_capture(app_ctx_t *ctx){(void)ctx;++screenshots;return 0;}
static bool frontlight_ready(void){return light_ready;}
bool app_settings_frontlight_on(void){return light_on;}
void app_settings_set_frontlight_on(bool on){light_on=on;}
uint8_t app_settings_frontlight_brightness(void){return 30;}
uint8_t app_settings_frontlight_cct(void){return 50;}
static bool frontlight_apply(bool on,unsigned b,unsigned c){assert(on==light_on&&b==30&&c==50);++lights;return true;}
static int reader_image_slots(int page){(void)page;return image_slots;}
static int book_layout_link_at(size_t page,int x,int y){(void)page;(void)x;(void)y;return link_at;}
static bool note_open_link(int link){assert(link==link_at);++links;return true;}
static EpdRect book_layout_image_rect(void){return (EpdRect){0,0,684,1216};}
static EpdRect ui_rect_union(EpdRect a,EpdRect b){
 int x=a.x<b.x?a.x:b.x,y=a.y<b.y?a.y:b.y;
 int r=a.x+a.width>b.x+b.width?a.x+a.width:b.x+b.width;
 int bot=a.y+a.height>b.y+b.height?a.y+a.height:b.y+b.height;
 return (EpdRect){x,y,r-x,bot-y};
}
'''
unit += re.search(r'^#define s_toolbar .*', source, re.M)[0]+'\n'
unit += f'\n#include "{CONTROLS.with_suffix(".h")}"\n'
unit += '#include "ui_reader_settings.h"\n'
for name in ('ui_reader_tap_cancel_rect','ui_reader_tap_save_rect','ui_reader_tap_picker_back_rect','ui_reader_tap_option_rect'):
    unit += function(name,UI)+'\n'
for name in ('ui_reader_turn_mode_rect','ui_reader_turn_shake_rect'):
    unit += function(name,ROOT/'main/ui/ui_reader_settings.c')+'\n'
unit += r'''
static char action_labels[APP_READER_KEY_COUNT][8];
static const char *reader_controls_key_label(app_reader_key_action_t action){
 assert((unsigned)action<sizeof(action_labels)/sizeof(*action_labels));
 snprintf(action_labels[action],sizeof(action_labels[action]),"%u",(unsigned)action);
 return action_labels[action];
}
static const char *paint_labels[APP_READER_TAP_CELLS];
static bool paint_error,paint_picker;
static int paint_cell,paint_option;
void ui_reader_tap_grid_draw(uint8_t *fb,const EpdRect cells[9],const char *const labels[9],int selected,const char *error){
 (void)fb;
 for(unsigned i=0;i<9;++i){EpdRect r=book_reader_grid_cell(current_body,i);assert(!memcmp(&cells[i],&r,sizeof(r)));paint_labels[i]=labels[i];}
 paint_cell=selected;paint_error=error && *error;paint_picker=false;
}
void ui_reader_tap_picker_draw(uint8_t *fb,unsigned slot,const char *const choices[UI_READER_TAP_ACTION_COUNT],int selected){
 (void)fb;assert((int)slot==paint_cell && choices[0]);paint_picker=true;paint_option=selected;
}
'''
# 编入真实的输入与绘制实现；只替换画笔及设置后端。/ Compile the real input and paint logic, stubbing only canvas and settings.
unit += "\nstatic struct {" + CONTROLS.read_text().split("/* ---- 按键动作选择",1)[0].split("static struct {",1)[1] + "\n"
unit += function('reader_sheet_back_rect',BOOK)+'\n'
for name in ('app_book_reader_body_visible','reader_short_tap_slop','share_top_edge_tap','reader_footer_height','reader_area','reader_chapter_bar_rect','reader_chapter_scrubber_rect','reader_chapter_float_rect','reader_chapter_scrubber_reset','reader_grid_tap_area','reader_tap_grid_action','reader_turn_settings_action','toggle_reader_tools_panel','reader_key_action','reader_grid_dispatch','reader_swipe_vector_dir','reader_swipe_turn_for_dir'):
    unit += function(name,BOOK)+'\n'
unit += r'''
static app_redraw_t reader_panel_action(app_ctx_t *ctx,uint16_t x,uint16_t y){
 ++panel_calls;return s_reader_panel==READER_PANEL_TAP_GRID?reader_tap_grid_action(ctx,x,y):APP_REDRAW_NONE;
}
'''
action = function('action_at',BOOK)
a = action.index('    if (s_view == READING) {')
b = action.index('    if (s_view == SHELF) {',a)
# 仅提取产品的点击分支，不给宿主头文件定义 ESP_PLATFORM。/ Enable device link routing only in the extracted tap branch.
unit += '#define ESP_PLATFORM\nstatic app_redraw_t reading_tap(app_ctx_t *ctx,uint16_t x,uint16_t y){\n'+action[a:b]+'return APP_REDRAW_NONE;}\n#undef ESP_PLATFORM\n'
gesture = function('gesture_event', BOOK)
a = gesture.index('        if (s_view == READING && (!s_toolbar')
b = gesture.index(' else if (s_view == SHELF', a)
unit += 'static app_redraw_t reading_swipe(app_ctx_t *ctx,const ui_gesture_event_t *ev){\n'+gesture[a:b]+'return APP_REDRAW_NONE;}\n'
unit += r'''
static void tap(app_ctx_t *ctx,EpdRect r){assert(r.width>0&&r.height>0);reader_tap_grid_action(ctx,r.x+r.width/2,r.y+r.height/2);}
static void enter(app_ctx_t *ctx){EpdRect r=ui_reader_turn_mode_rect(2);reader_turn_settings_action(ctx,r.x+10,r.y+10);assert(s_reader_panel==READER_PANEL_TAP_GRID&&!s_grid.picker&&s_grid.selected==-1);}
static void test_reader_edges(app_ctx_t *ctx){
 const int widths[]={684,1216},left[]={0,24,0,96,12,96},right[]={0,24,96,0,96,12};
 unsigned checks=0;
 image_slots=false;link_at=-1;s_dictionary_selection.active=false;
 s_reader_panel=READER_PANEL_NONE;
 configured_mode=APP_READER_TAP_SWIPE;assert(reader_short_tap_slop(ctx)==0);
 configured_mode=APP_READER_TAP_GRID;assert(reader_short_tap_slop(ctx)==40);
 s_reader_panel=READER_PANEL_TOOLS;assert(reader_short_tap_slop(ctx)==0);s_reader_panel=READER_PANEL_NONE;
 s_dictionary_selection.active=true;assert(reader_short_tap_slop(ctx)==0);s_dictionary_selection.active=false;
 s_view=SHELF;assert(reader_short_tap_slop(ctx)==0);s_view=READING;
 for(unsigned orientation=0;orientation<2;++orientation)for(unsigned margin=0;margin<6;++margin)for(unsigned bars=0;bars<8;++bars)
 for(unsigned progress=0;progress<2;++progress){
  s_reader_progress_bar=progress;
  screen_width=widths[orientation];int height=widths[1-orientation];
  screen_height=height; status_bar=bars&1; s_chrome_visible[0]=bars&2; s_chrome_visible[1]=bars&4;
  EpdRect area=reader_area();
  current_body=(EpdRect){left[margin],area.y+24,screen_width-left[margin]-right[margin],area.height-60};
  EpdRect body=current_body;
  for(unsigned cell=0;cell<9;++cell)configured[cell]=cell%2?APP_READER_KEY_NEXT:APP_READER_KEY_PREV;
  for(unsigned mode=0;mode<3;++mode)for(unsigned writing=0;writing<2;++writing)for(unsigned row=0;row<3;++row){
   configured_mode=(app_reader_tap_mode_t)mode;rtl=writing;
   int y=body.y+body.height*(2*row+1)/6;
   for(int x=0;x<screen_width;++x){
    int projected=x<body.x?body.x:(x>=body.x+body.width?body.x+body.width-1:x);
    int expected=book_reader_tap_direction(body,projected,y,mode==APP_READER_TAP_VERTICAL,rtl);
    if(mode==APP_READER_TAP_GRID){int cell=book_reader_grid_hit(body,projected,y);expected=configured[cell]==APP_READER_KEY_PREV?-1:1;}
    s_reader_panel=READER_PANEL_NONE;turns=0;assert(reader_short_tap_slop(ctx)==40);
    assert(reading_tap(ctx,x,y)==APP_REDRAW_PAGE&&turns==1&&last_direction==expected);++checks;
   }
   const int outside[][2]={{screen_width,y},{65535,y},{0,body.y-1},{screen_width-1,body.y+body.height}};
   for(unsigned i=0;i<4;++i){
    turns=0;
    if (mode == APP_READER_TAP_GRID && i >= 2) {
     int cell = i == 2 ? 0 : 8;
     int expected = configured[cell] == APP_READER_KEY_PREV ? -1 : 1;
     assert(reading_tap(ctx,outside[i][0],outside[i][1])==APP_REDRAW_PAGE&&turns==1&&last_direction==expected);
    } else assert(reading_tap(ctx,outside[i][0],outside[i][1])==APP_REDRAW_NONE&&!turns);
    ++checks;
   }
   for(unsigned side=0;side<2;++side){
    int x=side?screen_width-1:0;
    ui_gesture_event_t ev={.type=UI_GESTURE_SWIPE_L,.x0=x,.y0=y,.x=(uint16_t)(x>=160?x-160:0),.y=(uint16_t)y};
    turns=0;ctx->user_activity=false;
    assert(reading_swipe(ctx,&ev)==APP_REDRAW_PAGE&&turns==1&&last_direction==(rtl?-1:1)&&s_water_turn_dir==E0470_TURN_RTL&&ctx->user_activity);++checks;
   }
  }
  configured_mode=APP_READER_TAP_GRID;
  s_reader_panel=READER_PANEL_NONE;
  assert(share_top_edge_tap(ctx)==!s_chrome_visible[0]);
  s_reader_panel=READER_PANEL_TOOLS;assert(!share_top_edge_tap(ctx));
  s_reader_panel=READER_PANEL_NONE;
  for(int col=0;col<3;++col){
   int x=body.x+body.width*(2*col+1)/6;
   for(int y=0;y<=80;++y){
    turns=0; bool accepts=!s_chrome_visible[0] || y>=area.y;
    assert((reading_tap(ctx,x,y)==APP_REDRAW_PAGE)==accepts && turns==(unsigned)accepts);
    if(accepts)assert(last_direction==(configured[col]==APP_READER_KEY_PREV?-1:1));
   }
  }
  const int ys[]={0,area.y-1,area.y,area.y+area.height-1,area.y+area.height,height-1};
  for(unsigned i=0;i<sizeof(ys)/sizeof(*ys);++i){
   if(ys[i]<0||ys[i]>=height)continue;
   bool accepts=(!s_chrome_visible[0] || ys[i]>=area.y) && (!s_chrome_visible[1] || ys[i]<area.y+area.height);
   s_reader_panel=READER_PANEL_NONE;turns=0;
   assert((reading_tap(ctx,body.x+3,ys[i])==APP_REDRAW_PAGE)==accepts && turns==(unsigned)accepts);++checks;
  }
  for(unsigned row=0;row<3;++row)for(unsigned side=0;side<2;++side){
   int x=side?screen_width-1:0,y=body.y+body.height*(2*row+1)/6;
   s_reader_panel=READER_PANEL_TAP_GRID;s_grid.picker=false;
   assert(reader_tap_grid_action(ctx,x,y)==APP_REDRAW_PAGE&&s_grid.picker&&s_grid.selected==(int)(row*3+(side?2:0)));++checks;
  }
 }
 printf("PASS: %u edge/interior dispatch checks across both widths, asymmetric margins, independent chrome and progress switches, three modes and RTL; edge swipes and grid editing\n",checks);
}
int main(void){
 app_ctx_t ctx={.now_ms=123};
 // Every pixel belongs to exactly one cell, with matching boundaries in each orientation and full-screen/margin geometry.
 const EpdRect bodies[]={{36,96,612,1104},{96,24,492,1178},{0,0,1216,684},{71,112,1067,524},{0,0,1,1},{0,0,2,2}};
 for(unsigned k=0;k<sizeof(bodies)/sizeof(*bodies);++k){
  EpdRect body=bodies[k];unsigned area=0;
  for(unsigned i=0;i<9;++i){
   EpdRect r=book_reader_grid_cell(body,i);area+=r.width*r.height;
   if(r.width&&r.height){assert(book_reader_grid_hit(body,r.x,r.y)==(int)i);assert(book_reader_grid_hit(body,r.x+r.width-1,r.y+r.height-1)==(int)i);}
  }
  assert(area==(unsigned)(body.width*body.height));
  for(int y=body.y;y<body.y+body.height;++y)for(int x=body.x;x<body.x+body.width;++x){
   int hit=book_reader_grid_hit(body,x,y);assert(hit>=0&&hit<9);assert(ui_rect_hit(book_reader_grid_cell(body,hit),x,y));
  }
  assert(book_reader_grid_hit(body,body.x-1,body.y)==-1&&book_reader_grid_hit(body,body.x+body.width,body.y)==-1);
  assert(book_reader_grid_hit(body,body.x,body.y-1)==-1&&book_reader_grid_hit(body,body.x,body.y+body.height)==-1);
 }
 assert(!book_reader_grid_cell(current_body,9).width&&book_reader_grid_hit((EpdRect){0},0,0)==-1);
 for(unsigned i=0;i<9;++i)configured[i]=APP_READER_KEY_NEXT;
 enter(&ctx);assert(!saves&&configured_mode==APP_READER_TAP_HORIZONTAL);
 for(unsigned cell=0;cell<9;++cell)for(unsigned option=0;option<UI_READER_TAP_ACTION_COUNT;++option){
  EpdRect r=book_reader_grid_cell(current_body,cell);tap(&ctx,r);assert(s_grid.picker&&s_grid.selected==(int)cell);
  const unsigned before=saves, prior_reads=reads;
  assert(reader_tap_grid_action(&ctx,342,640)==APP_REDRAW_NONE&&s_grid.picker);
  reader_controls_grid_paint(NULL,current_body);assert(paint_picker&&paint_cell==(int)cell&&!paint_error);
  assert(paint_option>=0&&paint_option<UI_READER_TAP_ACTION_COUNT&&s_tap_order[paint_option]==s_grid.actions[cell]);
  tap(&ctx,ui_reader_tap_option_rect(option));
  reader_controls_grid_paint(NULL,current_body);assert(!paint_picker&&paint_cell==(int)cell&&
      !strcmp(paint_labels[cell],reader_tap_label(s_tap_order[option]))&&s_grid.actions[cell]==s_tap_order[option]);
  assert(saves==before&&reads==prior_reads&&configured[cell]==APP_READER_KEY_NEXT);
 }
 tap(&ctx,book_reader_grid_cell(current_body,0));tap(&ctx,ui_reader_tap_picker_back_rect());assert(!s_grid.picker);
 fail_save=true;tap(&ctx,ui_reader_tap_save_rect());assert(s_reader_panel==READER_PANEL_TAP_GRID&&s_grid.failed&&configured_mode==APP_READER_TAP_HORIZONTAL);
 reader_controls_grid_paint(NULL,current_body);assert(paint_error&&!paint_picker);
 fail_save=false;tap(&ctx,ui_reader_tap_cancel_rect());assert(s_reader_panel==READER_PANEL_TURN_SETTINGS);
 enter(&ctx);for(unsigned i=0;i<9;++i)assert(s_grid.actions[i]==APP_READER_KEY_NEXT);
 tap(&ctx,book_reader_grid_cell(current_body,0));assert(s_grid.picker);
 tap(&ctx,ui_reader_tap_cancel_rect());assert(s_reader_panel==READER_PANEL_TURN_SETTINGS&&!s_grid.picker&&configured_mode==APP_READER_TAP_HORIZONTAL);
 enter(&ctx);tap(&ctx,book_reader_grid_cell(current_body,4));assert(s_grid.picker);
 tap(&ctx,ui_reader_tap_option_rect(2));tap(&ctx,ui_reader_tap_save_rect());assert(configured_mode==APP_READER_TAP_GRID&&configured[4]==APP_READER_KEY_TOOLS&&s_reader_panel==READER_PANEL_TURN_SETTINGS);
 for(unsigned mode=0;mode<2;++mode){EpdRect r=ui_reader_turn_mode_rect(mode);reader_turn_settings_action(&ctx,r.x,r.y);assert(configured_mode==(app_reader_tap_mode_t)mode&&configured[4]==APP_READER_KEY_TOOLS);}
 {
  EpdRect r=ui_reader_turn_mode_rect(3);
  reader_turn_settings_action(&ctx,r.x+10,r.y+10);
  assert(configured_mode==APP_READER_TAP_SWIPE&&configured[4]==APP_READER_KEY_TOOLS);
  s_reader_panel=READER_PANEL_NONE;turns=0;link_at=-1;native_link=false;s_reader_controller.links.count=0;
  assert(reading_tap(&ctx,342,600)==APP_REDRAW_NONE&&!turns&&s_reader_panel==READER_PANEL_NONE);
  link_at=0;
  assert(reading_tap(&ctx,342,600)==APP_REDRAW_PAGE&&links==1&&!turns);
  link_at=-1;links=0;
  for(unsigned writing=0;writing<2;++writing){
   rtl=writing;
   const struct {ui_gesture_type_t type; int dx, dy; int dir; e0470_turn_dir_t water;} swipes[]={
    {UI_GESTURE_SWIPE_R, 180, 0, -1, E0470_TURN_LTR},
    {UI_GESTURE_SWIPE_D, 0, 180, -1, E0470_TURN_TTB},
    {UI_GESTURE_SWIPE_L, -180, 0, 1, E0470_TURN_RTL},
    {UI_GESTURE_SWIPE_U, 0, -180, 1, E0470_TURN_BTT},
    {UI_GESTURE_SWIPE_L, -160, -120, 1, E0470_TURN_BR_TL},
    {UI_GESTURE_SWIPE_L, -160, 120, 1, E0470_TURN_TR_BL},
    {UI_GESTURE_SWIPE_R, 160, -120, -1, E0470_TURN_BL_TR},
    {UI_GESTURE_SWIPE_R, 160, 120, -1, E0470_TURN_TL_BR},
   };
   for(unsigned k=0;k<sizeof(swipes)/sizeof(*swipes);++k){
    ui_gesture_event_t ev={.type=swipes[k].type,.x0=342,.y0=600,.x=(uint16_t)(342+swipes[k].dx),.y=(uint16_t)(600+swipes[k].dy)};
    turns=0;ctx.user_activity=false;
    assert(reading_swipe(&ctx,&ev)==APP_REDRAW_PAGE&&turns==1&&last_direction==swipes[k].dir&&s_water_turn_dir==swipes[k].water&&ctx.user_activity);
   }
  }
  // 验证 4 种翻页模式 × 横排/竖排 × 8 方向（含 45° 等距和二维达标 CANCEL 补认）及波纹严格跟手。
  // Verify all 4 turn modes x horizontal/vertical text x 8 swipe directions (including 45-degree & Euclidean CANCEL recovery) and finger-following ripple.
  {
   const app_touch_t released_touch = {.count = 0};
   app_ctx_t sctx = {.now_ms = 500, .released = true, .consumed = false, .touch = &released_touch};
   const struct {ui_gesture_type_t type; int dx, dy; int base_dir; bool horiz; e0470_turn_dir_t water;} cases[] = {
    {UI_GESTURE_SWIPE_L, -180, -40,  1, true,  E0470_TURN_RTL},
    {UI_GESTURE_SWIPE_R,  180,  40, -1, true,  E0470_TURN_LTR},
    {UI_GESTURE_SWIPE_U,  -40, -180, 1, false, E0470_TURN_BTT},
    {UI_GESTURE_SWIPE_D,   40,  180,-1, false, E0470_TURN_TTB},
    {UI_GESTURE_CANCEL,  -150, -150, 1, true,  E0470_TURN_BR_TL},
    {UI_GESTURE_CANCEL,  -100,  100, 1, true,  E0470_TURN_TR_BL},
    {UI_GESTURE_CANCEL,   100, -100,-1, true,  E0470_TURN_BL_TR},
    {UI_GESTURE_CANCEL,   150,  150,-1, true,  E0470_TURN_TL_BR},
   };
   for (unsigned mode = 0; mode < 4; ++mode) for (unsigned writing = 0; writing < 2; ++writing) {
    configured_mode = (app_reader_tap_mode_t)mode;
    rtl = writing;
    for (unsigned k = 0; k < sizeof(cases) / sizeof(*cases); ++k) {
     ui_gesture_event_t ev = {.type = cases[k].type, .x0 = 342, .y0 = 600,
      .x = (uint16_t)(342 + cases[k].dx), .y = (uint16_t)(600 + cases[k].dy)};
     int want_dir = (cases[k].horiz && mode != APP_READER_TAP_SWIPE && rtl) ? -cases[k].base_dir : cases[k].base_dir;
     turns = 0; sctx.user_activity = false;
     assert(reading_swipe(&sctx, &ev) == APP_REDRAW_PAGE && turns == 1 &&
            last_direction == want_dir && s_water_turn_dir == cases[k].water && sctx.user_activity);
    }
    // 短斜拖（<120px）或非抬手 CANCEL 不得误翻页。
    // Short diagonal drags (<120px) and non-release CANCEL must not turn pages.
    ui_gesture_event_t short_diag = {.type = UI_GESTURE_CANCEL, .x0 = 342, .y0 = 600, .x = 272, .y = 530};
    turns = 0;
    assert(reading_swipe(&sctx, &short_diag) == APP_REDRAW_NONE && turns == 0);
    sctx.released = false;
    ui_gesture_event_t aborted_diag = {.type = UI_GESTURE_CANCEL, .x0 = 342, .y0 = 600, .x = 192, .y = 450};
    assert(reading_swipe(&sctx, &aborted_diag) == APP_REDRAW_NONE && turns == 0);
    sctx.released = true;
   }
   // 非滑动触发（如上下翻页模式轻点）保持原有左右波纹方向。
   // Non-swipe triggers (e.g. vertical tap mode) keep default horizontal ripple directions.
   configured_mode = APP_READER_TAP_VERTICAL; rtl = false;
   turns = 0;
   assert(reading_tap(&sctx, 342, current_body.y + 10) == APP_REDRAW_PAGE && turns == 1 && last_direction == -1 && s_water_turn_dir == E0470_TURN_LTR);
   turns = 0;
   assert(reading_tap(&sctx, 342, current_body.y + current_body.height - 10) == APP_REDRAW_PAGE && turns == 1 && last_direction == 1 && s_water_turn_dir == E0470_TURN_RTL);
  }
  rtl=false;
  EpdRect r0=ui_reader_turn_mode_rect(0);
  reader_turn_settings_action(&ctx,r0.x,r0.y);
  assert(configured_mode==APP_READER_TAP_HORIZONTAL);
 }
 EpdRect r=ui_reader_turn_shake_rect();reader_turn_settings_action(&ctx,r.x,r.y);assert(shake);
 unsigned before=saves;assert(reader_turn_settings_action(&ctx,342,1160)==APP_REDRAW_NONE&&before==saves);
 configured_mode=APP_READER_TAP_GRID;
 for(unsigned cell=0;cell<9;++cell)for(unsigned option=0;option<UI_READER_TAP_ACTION_COUNT;++option){
  s_reader_panel=READER_PANEL_NONE;s_reader_tools_toggle=false;configured[cell]=s_tap_order[option];
  turns=homes=refreshes=lights=toc_opens=bookmark_toggles=screenshots=0;light_on=false;
  EpdRect r=book_reader_grid_cell(current_body,cell);app_redraw_t result=reading_tap(&ctx,r.x+r.width/2,r.y+r.height/2);
  assert(turns==(option<2));if(option<2)assert(last_direction==(option==0?-1:1));
  assert(toc_opens==(option==3)&&bookmark_toggles==(option==4));
  assert(homes==(option==5)&&refreshes==(option==6)&&lights==(option==7)&&screenshots==(option==8));
  if(option==2)assert(s_reader_panel==READER_PANEL_TOOLS&&s_reader_tools_toggle);
  assert(result==(option==6?APP_REDRAW_FULL:option>=7?APP_REDRAW_NONE:APP_REDRAW_PAGE));
 }
 s_reader_panel=READER_PANEL_NONE;configured[0]=APP_READER_KEY_TOGGLE_BOOKMARK;
 already_bookmarked=false;bookmark_toggles=0;
 assert(reading_tap(&ctx,100,200)==APP_REDRAW_PAGE&&bookmark_toggles==1&&already_bookmarked);
 assert(reading_tap(&ctx,100,200)==APP_REDRAW_PAGE&&bookmark_toggles==2&&!already_bookmarked);
 s_reader_panel=READER_PANEL_TOOLS;
 assert(reader_grid_dispatch(&ctx,APP_READER_KEY_TOGGLE_BOOKMARK)==APP_REDRAW_NONE&&bookmark_toggles==2);
 s_reader_panel=READER_PANEL_NONE;turns=0;configured[0]=APP_READER_KEY_PREV;rtl=true;
 assert(reading_tap(&ctx,100,200)==APP_REDRAW_PAGE&&last_direction==-1); // Explicit actions do not mirror for vertical text.
 image_slots=true;assert(reading_tap(&ctx,0,200)==APP_REDRAW_PAGE&&last_direction==-1); // 左右留白归边缘格，插图页同样适用。/ Side margins map to edge cells on image pages too.
 assert(reading_tap(&ctx,0,20)==APP_REDRAW_PAGE&&last_direction==-1); // 隐藏栏后屏幕上边缘归入第一行。/ With chrome hidden, the top screen edge maps to the first row.
 link_at=0;turns=0;native_link=true;s_reader_controller.links.count=1;
 assert(reading_tap(&ctx,100,200)==APP_REDRAW_PAGE&&return_hits==1&&!native_hits&&!links&&!turns);
 s_reader_controller.links.count=0;
 assert(reading_tap(&ctx,100,200)==APP_REDRAW_PAGE&&native_hits==1&&!links&&!turns);
 native_link=false;
 assert(reading_tap(&ctx,100,200)==APP_REDRAW_PAGE&&links==1&&!turns);link_at=-1;
 enter(&ctx);turns=0;assert(reading_tap(&ctx,100,200)==APP_REDRAW_PAGE&&s_grid.picker&&!turns);
 test_reader_edges(&ctx);
 puts("PASS: exhaustive grid boundaries/rotation/margins, 81 draft edits and real body dispatches, gaps, Back/Cancel, failed saves, mode switches, footnotes and panel isolation");
}
'''
with tempfile.TemporaryDirectory(prefix='reader-tap-grid-') as directory:
    folder=Path(directory)
    env,compiler=toolchain(folder)
    c=folder/'test.c';binary=folder/'test';c.write_text(unit)
    subprocess.run(compiler+['-std=gnu11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-omit-frame-pointer',
        '-I'+str(ROOT/'tools/reader_settings_stubs'),'-I'+str(ROOT/'tools/settings_backup_stubs'),
        '-I'+str(ROOT/'main/ui'),'-I'+str(ROOT/'main/book'),'-I'+str(ROOT/'main/settings'),str(c),'-o',str(binary)],env=env,check=True)
    subprocess.run([str(binary)],env=env,check=True)
