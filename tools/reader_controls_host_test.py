"""Actual font AA control and invariant bottom-edge tools gesture.
SPDX-License-Identifier: Apache-2.0
"""
from pathlib import Path
import re,subprocess,tempfile
from home_cover_cache_host_test import function
ROOT=Path(__file__).resolve().parents[1]
book=ROOT/'main/apps/app_book.c'
typography=book.with_name('reader_typography_ui.c')
s=book.read_text()+'\n'+(ROOT/'main/apps/reader_controls_ui.h').read_text()+'\n'+typography.with_suffix('.h').read_text()
unit=r'''
#define READER_WIDTH 684
#define READER_HEIGHT 1216
#define READER_BAR_TOP 1096
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef struct {int x,y,width,height;} EpdRect;
typedef struct {bool consumed,user_activity;int64_t now_ms;} app_ctx_t;
typedef enum { APP_READER_TAP_HORIZONTAL, APP_READER_TAP_VERTICAL, APP_READER_TAP_GRID, APP_READER_TAP_SWIPE } app_reader_tap_mode_t;
typedef enum {
    E0470_TURN_LTR = 0, E0470_TURN_RTL = 1, E0470_TURN_TTB = 2, E0470_TURN_BTT = 3,
    E0470_TURN_TL_BR = 4, E0470_TURN_TR_BL = 5, E0470_TURN_BL_TR = 6, E0470_TURN_BR_TL = 7,
} e0470_turn_dir_t;
#define UI_SWIPE_MIN_PX 120
typedef enum {UI_GESTURE_SWIPE_U,UI_GESTURE_SWIPE_D,UI_GESTURE_SWIPE_L,UI_GESTURE_SWIPE_R,UI_GESTURE_TAP,UI_GESTURE_CANCEL,UI_GESTURE_PRESS,UI_GESTURE_MOVE} ui_gesture_type_t;
typedef struct {ui_gesture_type_t type;unsigned x0,y0,x,y;} ui_gesture_event_t;
typedef enum {APP_REDRAW_NONE,APP_REDRAW_PAGE} app_redraw_t;
enum {READING,SHELF,READER_PANEL_NONE,READER_PANEL_TOOLS,READER_PANEL_FONT_SETTINGS,READER_PANEL_LAYOUT_SETTINGS,READER_PANEL_TITLE_STYLE,READER_PANEL_BOOK_DISPLAY,READER_PANEL_BACKGROUND_PREVIEW};
#define UI_LOCK_WIDTH 684
#define UI_LOCK_HEIGHT 1216
static int s_view=READING,s_reader_panel=READER_PANEL_NONE,s_reader_slider=3,s_pressed_control=2;
static bool s_reader_tools_toggle;
static char *s_text="text";
static bool s_clear_confirm,s_scan_pending,s_landscape_notice_open;
static int64_t s_stats_activity_ms,s_reader_notice_until;
static unsigned invalidations;
static void invalidate_prep(void){++invalidations;}
typedef enum { APP_BOOK_AA_OFF, APP_BOOK_AA_STANDARD, APP_BOOK_AA_WEAK } app_book_antialias_t;
#define MOGO_READER_NIGHT_27 1
static bool s_night_enabled;
static bool book_is_epub_comic(void){return false;}
static app_book_antialias_t aa=APP_BOOK_AA_STANDARD;
static bool locked,raster_aa=true,weak_raster,save_fail;
static void lock_draw(void){assert(!locked);locked=true;}
static void unlock_draw(void){assert(locked);locked=false;}
static app_book_antialias_t app_settings_book_antialias(void){return aa;}
static bool vertical_book;
static bool app_settings_book_vertical(void){return vertical_book;}
static bool app_settings_set_book_antialias(app_book_antialias_t mode){assert(locked);if(save_fail)return false;aa=mode;return true;}
static void book_layout_set_weak_antialias(bool weak){assert(locked);weak_raster=weak;}
static void ttf_set_antialias(bool on){assert(locked);raster_aa=on;}
static bool ui_rect_hit(EpdRect r,int x,int y){return x>=r.x&&x<r.x+r.width&&y>=r.y&&y<r.y+r.height;}
static char s_reader_notice[64];
static void copy_text(char *to,size_t cap,const char *from){snprintf(to,cap,"%s",from);}
static int64_t esp_timer_get_time(void){return 1000000;}
'''
unit+='static unsigned font_scale=100;\nstatic unsigned app_settings_system_font_size(void){return font_scale;}\n'
unit+=function('reader_sheet_back_rect',book)+'\n'+function('reader_ui_extra',typography)+'\n'+function('reader_font_card',typography)+'\n'
for name in ['s_font_card','s_weight_card','s_title_style_card','s_layout_card','s_book_display_card','s_rule_card','s_antialias_card']:
 unit+=re.search(r'^#define '+name+r' .*',s,re.M)[0]+'\n'
for name in ('TITLE_STYLE_SHEET_TOP',):
 unit+=re.search(r'^#define '+name+r' .*',s,re.M)[0]+'\n'
unit+=function('reader_swipe_vector_dir',book)+'\n'+function('reader_tools_swipe',book)+'\n'+function('reader_swipe_turn_for_dir',book)+'\n'
unit+=function('reader_night_active',book)+'\n'
style=book.with_name('reader_style_settings.c')
unit+=re.search(r'static struct \{ int scroll; bool drag; \} s_heading;',style.read_text())[0]+'\n'
unit+=function('reader_style_heading_begin',style)+'\n'
action=function('reader_panel_action',book)
a=action.index('        if (ui_rect_hit(s_book_display_card, x, y)) {')
b=action.index('        if (y >= top) return APP_REDRAW_NONE;',a)
unit+='static app_redraw_t tap_format(int x,int y){\n'+action[a:b]+'return APP_REDRAW_NONE;}\n'
a=action.index('        if (ui_rect_hit(s_title_style_card, x, y)) {')
b=action.index('        if (ui_rect_hit(s_antialias_card, x, y)) {',a)
unit+='static app_redraw_t tap_title(int x,int y){\n'+action[a:b]+'return APP_REDRAW_NONE;}\n'
a=action.index('        if (y < TITLE_STYLE_SHEET_TOP || ui_rect_hit(reader_sheet_back_rect(TITLE_STYLE_SHEET_TOP), x, y)) {')
b=action.index('        uint8_t value;',a)
unit+='static app_redraw_t title_back(int x,int y){\n'+action[a:b]+'return APP_REDRAW_NONE;}\n'
a=action.index('        if (ui_rect_hit(s_antialias_card, x, y)) {')
b=action.index('        if (ui_rect_hit(layout, x, y)) {',a)
unit+='static app_redraw_t tap_aa(int x,int y){\n'+action[a:b]+'return APP_REDRAW_NONE;}\n'
unit+=r'''
static void reset(app_ctx_t *ctx){
 s_view=READING;s_text="text";s_reader_panel=READER_PANEL_NONE;s_clear_confirm=s_scan_pending=s_landscape_notice_open=false;
 s_reader_slider=3;s_pressed_control=2;invalidations=0;s_reader_tools_toggle=false;
 *ctx=(app_ctx_t){.now_ms=2200};
}
int main(void){
 app_ctx_t ctx;ui_gesture_event_t e={.type=UI_GESTURE_SWIPE_U,.x0=342,.y0=1160,.x=342,.y=980};
 for(int vertical=0;vertical<2;++vertical)for(int immersive=0;immersive<2;++immersive){
  (void)immersive;reset(&ctx);assert(reader_tools_swipe(&ctx,&e));
  assert(s_reader_panel==READER_PANEL_TOOLS&&s_reader_slider==-1&&s_pressed_control==-1);
  assert(ctx.user_activity&&s_stats_activity_ms==2200&&invalidations==1);
  assert(!reader_tools_swipe(&ctx,&e)&&invalidations==1); // Already open stays open.
  assert(reader_swipe_turn_for_dir(E0470_TURN_BTT,vertical?APP_READER_TAP_VERTICAL:APP_READER_TAP_HORIZONTAL)==1);
  assert(reader_swipe_turn_for_dir(E0470_TURN_RTL,vertical?APP_READER_TAP_VERTICAL:APP_READER_TAP_HORIZONTAL)==1);
 }
 for(unsigned y=1000;y<1220;++y){reset(&ctx);e.y0=y;e.y=y-180;bool allowed=y>=1096&&y<1216;assert(reader_tools_swipe(&ctx,&e)==allowed);assert(s_reader_tools_toggle==allowed);if(!allowed)assert(s_reader_panel==READER_PANEL_NONE&&!invalidations);}
 e.y0=1160;e.y=980;
 for(unsigned x=0;x<=684;++x){reset(&ctx);e.x0=x;e.x=x;assert(reader_tools_swipe(&ctx,&e)==(x<684));}e.x0=342;e.x=342;
 // 底部起手的斜向滑动（如右下角往左上角、左下角往右上角）不呼出工具栏，留给斜向翻页。
 // Corner diagonal swipes from the bottom 120px do not open tools, leaving them for diagonal page turns.
 {
  const ui_gesture_event_t diags[]={
   {.type=UI_GESTURE_SWIPE_U,.x0=620,.y0=1160,.x=480,.y=980},
   {.type=UI_GESTURE_SWIPE_L,.x0=620,.y0=1160,.x=440,.y=1020},
   {.type=UI_GESTURE_SWIPE_U,.x0=60,.y0=1160,.x=200,.y=980},
   {.type=UI_GESTURE_SWIPE_R,.x0=60,.y0=1160,.x=240,.y=1020},
  };
  for(unsigned i=0;i<sizeof(diags)/sizeof(diags[0]);++i){
   reset(&ctx);assert(!reader_tools_swipe(&ctx,&diags[i]));
   assert(s_reader_panel==READER_PANEL_NONE&&!s_reader_tools_toggle&&!invalidations);
  }
 }
 for(int type=UI_GESTURE_SWIPE_D;type<=UI_GESTURE_MOVE;++type){reset(&ctx);e.type=type;assert(!reader_tools_swipe(&ctx,&e));}e.type=UI_GESTURE_SWIPE_U;
 for(int panel=READER_PANEL_TOOLS;panel<=READER_PANEL_BACKGROUND_PREVIEW;++panel){reset(&ctx);s_reader_panel=panel;assert(!reader_tools_swipe(&ctx,&e));}
 reset(&ctx);ctx.consumed=true;assert(!reader_tools_swipe(&ctx,&e));
 reset(&ctx);s_clear_confirm=true;assert(!reader_tools_swipe(&ctx,&e));
 reset(&ctx);s_landscape_notice_open=true;assert(!reader_tools_swipe(&ctx,&e));
 reset(&ctx);s_scan_pending=true;assert(!reader_tools_swipe(&ctx,&e));
 reset(&ctx);s_view=SHELF;assert(!reader_tools_swipe(&ctx,&e));
 reset(&ctx);s_text=NULL;assert(!reader_tools_swipe(&ctx,&e));
 const EpdRect cards[]={s_font_card,s_weight_card,s_title_style_card,s_layout_card,s_book_display_card,s_rule_card,s_antialias_card};
 for(unsigned i=0;i<7;++i){EpdRect r=cards[i];assert(r.x>=36&&r.y>=580&&r.x+r.width<=648&&r.y+r.height<=1200);
  for(unsigned j=0;j<i;++j){EpdRect q=cards[j];assert(r.x+r.width<=q.x||q.x+q.width<=r.x||r.y+r.height<=q.y||q.y+q.height<=r.y);}}
 for(font_scale=100;font_scale<=200;font_scale+=10){
  EpdRect format=s_book_display_card;
  s_reader_panel=READER_PANEL_FONT_SETTINGS;
  assert(tap_format(format.x+format.width/2,format.y+format.height/2)==APP_REDRAW_PAGE);
  assert(s_reader_panel==READER_PANEL_BOOK_DISPLAY);
  EpdRect title=s_title_style_card;
  for(int corner=0;corner<4;++corner){
   s_reader_panel=READER_PANEL_FONT_SETTINGS;s_reader_slider=3;s_heading.scroll=214;s_heading.drag=true;
   assert(tap_title(title.x+((corner&1)?title.width-1:0),title.y+((corner&2)?title.height-1:0))==APP_REDRAW_PAGE);
   assert(s_reader_panel==READER_PANEL_TITLE_STYLE&&s_reader_slider==-1&&!s_heading.scroll&&!s_heading.drag);
  }
  const int gaps[][2]={{35,title.y},{648,title.y},{36,title.y-1},{36,title.y+title.height}};
  for(unsigned i=0;i<sizeof(gaps)/sizeof(gaps[0]);++i){
   s_reader_panel=READER_PANEL_FONT_SETTINGS;
   assert(tap_title(gaps[i][0],gaps[i][1])==APP_REDRAW_NONE&&s_reader_panel==READER_PANEL_FONT_SETTINGS);
  }
 }
 font_scale=100;
 const int returns[][2]={{64,TITLE_STYLE_SHEET_TOP+57},{32,TITLE_STYLE_SHEET_TOP+25},{95,TITLE_STYLE_SHEET_TOP+88},{342,TITLE_STYLE_SHEET_TOP-1}};
 for(unsigned i=0;i<sizeof(returns)/sizeof(returns[0]);++i){
  s_reader_panel=READER_PANEL_TITLE_STYLE;
  assert(title_back(returns[i][0],returns[i][1])==APP_REDRAW_PAGE&&s_reader_panel==READER_PANEL_FONT_SETTINGS);
 }
 s_reader_panel=READER_PANEL_TITLE_STYLE;
 assert(title_back(342,TITLE_STYLE_SHEET_TOP+100)==APP_REDRAW_NONE&&s_reader_panel==READER_PANEL_TITLE_STYLE);
 assert(title_back(342,1170)==APP_REDRAW_NONE&&s_reader_panel==READER_PANEL_TITLE_STYLE);
 invalidations=0;
 assert(aa==APP_BOOK_AA_STANDARD&&raster_aa&&!weak_raster);
 assert(tap_aa(400,1150)==APP_REDRAW_PAGE&&aa==APP_BOOK_AA_WEAK&&raster_aa&&weak_raster&&!locked&&invalidations==1);
 s_night_enabled=true;
 assert(tap_aa(400,1150)==APP_REDRAW_NONE&&aa==APP_BOOK_AA_WEAK&&weak_raster&&invalidations==1);
 s_night_enabled=false;
 save_fail=true;
 assert(tap_aa(400,1150)==APP_REDRAW_PAGE&&aa==APP_BOOK_AA_WEAK&&raster_aa&&weak_raster&&!locked&&s_reader_notice_until==2800);
 save_fail=false;
 assert(tap_aa(400,1150)==APP_REDRAW_PAGE&&aa==APP_BOOK_AA_OFF&&!raster_aa&&!weak_raster&&!locked);
 assert(tap_aa(400,1150)==APP_REDRAW_PAGE&&aa==APP_BOOK_AA_STANDARD&&raster_aa&&!weak_raster&&!locked);
 assert(tap_aa(35,1150)==APP_REDRAW_NONE&&tap_aa(650,1150)==APP_REDRAW_NONE);
 puts("PASS: AA row/save/cache behavior, seven full-width controls, direct heading entry/reset/return at 100–200%, bottom120px tools priority, modal/input cancellation and physical-key boundary");
}
'''
assert 'if (reader_tools_swipe(ctx, ev)) return APP_REDRAW_PAGE;' in function('gesture_event',book)
with tempfile.TemporaryDirectory(dir=ROOT/'build') as folder:
 p=Path(folder);(p/'test.c').write_text(unit)
 subprocess.run(['cc','-std=gnu11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',str(p/'test.c'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
