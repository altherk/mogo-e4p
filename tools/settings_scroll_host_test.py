"""中文：设置主列表跟手、采样合并、短 DU 与局部 GL16与子页边界回归。
English: Root list tracking, coalesced input, short DU previews, local GL16 settle and unchanged selector bounds.
SPDX-License-Identifier: Apache-2.0
"""
from pathlib import Path
from refresh_test_support import area_boundary
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'main/apps/app_device_settings.c').read_text()

def block(text, start):
    at = text.index('{', start)
    depth, quote, comment, escape = 0, None, None, False
    while at < len(text):
        char, pair = text[at], text[at:at+2]
        if comment == 'line':
            if char == '\n': comment = None
        elif comment == 'block':
            if pair == '*/': comment = None; at += 1
        elif quote:
            if escape: escape = False
            elif char == '\\': escape = True
            elif char == quote: quote = None
        elif pair == '//': comment = 'line'; at += 1
        elif pair == '/*': comment = 'block'; at += 1
        elif char in "\"'": quote = char
        elif char == '{': depth += 1
        elif char == '}':
            depth -= 1
            if not depth: return text[start:at+1]
        at += 1
    raise AssertionError('Unclosed function')

def function(name):
    match = re.search(r'^static [^\n;{}]+\b'+name+r'\([^;{}]*\)\s*\{', source, re.M)
    assert match, name
    return block(source, match.start())

start = source.index('if (s_page == SETTINGS_MAIN) {', source.index('static app_redraw_t on_gesture'))
event_block = block(source, start)
unit = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "epdiy.h"
#include "app.h"
#include "display_geometry.h"
#include "ui_gesture.h"
typedef enum {APP_REDRAW_NONE,APP_REDRAW_AREA,APP_REDRAW_PAGE,APP_REDRAW_FULL} app_redraw_t;
enum {SETTINGS_MAIN,SETTINGS_UPGRADE,SETTINGS_SHELF_STYLE,
      SETTINGS_SYSTEM_FONT,SETTINGS_READING_BG,SETTINGS_AVATAR,SETTINGS_TEXT_EDIT,SETTINGS_PIN_ENTRY,
      SETTINGS_MEMORY,SETTINGS_LOCK_STYLE};
enum EpdDrawMode {MODE_GC16,MODE_GL16,MODE_DU};
#include "ui_nav_layout.h"
#define UI_TOUCH_SLOP_PX 24
#define UI_LOCK_WIDTH 684
#define SETTINGS_SCROLL_MAX 833
typedef int EpdWaveform;
typedef int network_route_t;
enum {APP_MAIN_REFRESH_NORMAL,APP_MAIN_REFRESH_FAST,APP_MAIN_REFRESH_WATER};
static const int E0470_WAVEFORM=0,E0470_FOLLOW_WAVEFORM=1,settings_soft=2,E0470_SETTINGS_SCROLL_DU6_WAVEFORM=3;
static int s_page,s_main_scroll,selected_mode,paint_mode;
static int app_settings_main_refresh_mode(void){return selected_mode;}
static const EpdWaveform *display_main_normal_waveform(void){return &settings_soft;}
static bool s_scroll_present_pending,s_input_layout,s_input_settle;
static bool s_memory_present_pending;
static EpdRect s_input_area;
static int pushes,row_taps,presented,fail;
static bool painted_binary,pushed_full;
static const EpdWaveform *pushed_wave;
static int memory_paints;
static void memory_render_content(uint8_t *fb){(void)fb;++memory_paints;}
static EpdRect pushed;
static enum EpdDrawMode pushed_mode;
static void render(app_ctx_t *ctx,uint8_t *fb){(void)ctx;(void)fb;paint_mode=selected_mode;}
static bool wallpaper_preview_open, wallpaper_preview_ready, reader_preview_ready;
static unsigned quick_preview_draws, preview_placeholders;
static bool ui_lock_style_preview_open(void){return wallpaper_preview_open;}
static bool ui_lock_style_preview_ready(void){return wallpaper_preview_ready;}
static bool ui_reader_bg_settings_file_preview_ready(void){return reader_preview_ready;}
static int update_display_full_clean_once(void *hl){(void)hl;++quick_preview_draws;return 0;}
static int update_display_full_clean_once_if_needed(void *hl){(void)hl;++preview_placeholders;return 0;}
static int record(const EpdWaveform *wave,enum EpdDrawMode mode,EpdRect area,bool full){
 ++pushes;pushed=area;pushed_mode=mode;pushed_full=full;pushed_wave=wave;
 if(!fail)presented=s_main_scroll;
 return fail;
}
static int update_display_area_diff_with(void *hl,const int *wave,enum EpdDrawMode mode,EpdRect area){(void)hl;return record(wave,mode,area,false);}
static int update_display_area_full_with(void *hl,const int *wave,enum EpdDrawMode mode,EpdRect area){(void)hl;return record(wave,mode,area,true);}
static int update_display_area_diff_padded(void *hl,const int *wave,enum EpdDrawMode mode,EpdRect area,int pad_y,int pad_x){
 assert(pad_y==1&&pad_x==1);return update_display_area_diff_with(hl,wave,mode,area);}
static void guard_draw_result(void *hl,int status){(void)hl;assert(status==fail);}
static bool display_present_begin(void){return true;}
static bool ended_idle, skip_scan;
static void display_list_present_end_idle(bool held){assert(held);ended_idle=true;}
static void display_present_end(bool held){assert(held);ended_idle=false;}
static bool main_transition_armed;
static void display_main_transition_cancel(void){main_transition_armed=false;}
static EpdRect ui_pinpad_full(void){return(EpdRect){0,0,684,1216};}
static EpdRect upgrade_progress_area(void){return(EpdRect){52,468,580,64};}
''' + '\nenum EpdDrawError {EPD_DRAW_SUCCESS};\n' + area_boundary(root)
unit += (root/'main/display/display_list.h').read_text().replace('#pragma once','').replace('#include "display_refresh.h"','')
unit += source[source.index('enum { LIST_TOP'):source.index('static void list_drag_reset')]
unit += r'''
// 主列表滚动夹具不打开存储恢复确认。/ Main-list scrolling never opens storage recovery confirmation.
static bool recovery_present(app_ctx_t *ctx,app_redraw_t redraw){(void)ctx;(void)redraw;return false;}
static unsigned ghost_resets;
void display_list_ghost_reset(void){++ghost_resets;}
static bool s_rbg_scroll_pending;
static bool ui_reader_bg_settings_take_scroll_pending(void){bool p=s_rbg_scroll_pending;s_rbg_scroll_pending=false;return p;}
static list_live_t current_list;
static bool custom_font, untrusted_back;
static int paint_delta, bounds_reads;
static list_live_t list_live_read(void){return current_list;}
static bool display_local_feedback_ready(void){return !fail&&!untrusted_back&&!main_transition_armed;}
#define SETTINGS_POWER_ROWS 3
#define SETTINGS_ROW_H 82
#define SETTINGS_VERSION_GAP 40
static int settings_profile_height(void){return 106;}
static int list_power_y(const list_live_t *live){return 1800+live->cellular*SETTINGS_ROW_H;}
static void paint_main_list_slice(uint8_t *fb,EpdRect keep,const void *arg){
 (void)fb;(void)keep;assert(arg);paint_mode=selected_mode;
}
bool display_list_paint(EpdiyHighlevelState *hl,EpdRect a,display_list_painter_t paint,
                        const void *arg,bool binary,int delta,int edge_top,int edge_bottom){
 (void)hl;assert(a.y==160&&a.y+a.height==UI_NAV_TOP);
 if(delta) assert(binary&&edge_top>=LIST_REPAINT_EDGE&&edge_bottom>=LIST_REPAINT_EDGE);
 paint(NULL,(EpdRect){0},arg);painted_binary=binary;paint_delta=delta;
 return true;
}
enum EpdDrawError display_list_refresh(EpdiyHighlevelState *hl,EpdRect a,bool preview,bool *preview_scanned){
 (void)hl;
 assert(!main_transition_armed && preview_scanned);
 *preview_scanned=preview&&!fail&&!skip_scan;
 if(skip_scan)return EPD_DRAW_SUCCESS;
 return record(preview?&E0470_SETTINGS_SCROLL_DU6_WAVEFORM:&E0470_WAVEFORM,preview?MODE_DU:MODE_GL16,a,!preview);
}
'''
unit += r'''
// 用简化绘图替身验证实际分组裁剪，不估算宿主字体性能。
// Use deterministic paint doubles to check the real group culling, not host typography speed.
#define UI_GRAY_WHITE 0xff
#define UI_GRAY_BLACK 0
#define EPD_DRAW_ALIGN_LEFT 0
#define UI_ICON_CHEVRON_RIGHT 7
static void stamp(uint8_t *fb,int y,int count,int bit){
 for(int i=0;i<count;++i)if(y+i>=0&&y+i<1216)fb[y+i]|=bit;
}
static int ui_text_effective_px(int px){(void)px;return 44;}
static const char *settings_version_text(void){return "Version";}
static int settings_version_px(const char *text){assert(!strcmp(text,"Version"));return 24;}
static void list_profile_name(char name[64]){strcpy(name,"Profile");}
static void ui_text_ink_y_px(int px,const char *text,bool centered,int *top,int *end){
 assert(px>0);
 if(!centered)++bounds_reads;
 if(top)*top=custom_font?(centered?-91:-72):-3;
 if(end)*end=custom_font?(!strcmp(text,"Profile")?125:123):47;
}

static void ui_text(uint8_t *fb,int x,int y,int px,const char *t,int align,bool inv){
 (void)x;(void)px;(void)t;(void)align;(void)inv;stamp(fb,y-(custom_font?72:3),custom_font?195:50,1);
}
static void settings_card(uint8_t *fb,EpdRect a,int radius,int fill,int line){
 (void)radius;(void)fill;(void)line;stamp(fb,a.y,a.height,2);
}
static void settings_divider(uint8_t *fb,int y,int x,int width){(void)x;(void)width;stamp(fb,y,2,4);}
static void setting_icon(uint8_t *fb,int index,int x,int y){(void)index;(void)x;stamp(fb,y-16,32,8);}
static void settings_pair(uint8_t *fb,EpdRect a,int lp,const char *l,int vp,const char *v){
 (void)lp;(void)l;(void)vp;(void)v;stamp(fb,a.y,a.height,16);
}
static void ui_draw_icon(uint8_t *fb,int x,int y,int px,int icon,int gray){
 (void)x;(void)icon;(void)gray;stamp(fb,y-px/2,px,32);
}
'''
unit += function('list_repaint_hits')+'\n'+function('setting_group')+'\n'
for name in ('list_measure_repaint_bounds','list_repaint_edges','list_live_equal','list_drag_reset','list_drag_retouch','list_drag_discard','list_drag_slop','list_drag_event','list_drag_tick','list_drag_present','memory_area_hint','settings_present'):
    unit += function(name)+'\n'
unit += '\nstatic app_redraw_t event(app_ctx_t *ctx,const ui_gesture_event_t *ev){(void)ctx;'+event_block+'if(ev->type==UI_GESTURE_TAP)++row_taps;return APP_REDRAW_NONE;}\n'
unit += r'''
static ui_gesture_t recognizer;
static app_touch_t touch;
static app_ctx_t ctx;
static void feed(int x,int y,bool down,bool press,int64_t now){
 touch=(app_touch_t){.count=down?1:0,.touched=down,.x=x,.y=y};
 ctx=(app_ctx_t){.touch=&touch,.pressed=press,.released=!down,.now_ms=now};
 ui_gesture_event_t gesture;
 if(ui_gesture_feed_drag(&recognizer,&ctx,&gesture,s_page==SETTINGS_MAIN,false,
     press?list_drag_slop(&ctx,x,y):0))
  assert(event(&ctx,&gesture)==APP_REDRAW_NONE);
}
static void reset(int page,int offset){
 s_page=page;presented=s_main_scroll=offset;list_drag_discard();s_scroll_present_pending=false;ui_gesture_reset(&recognizer);
}
static void tick(void){
 app_redraw_t redraw=list_drag_tick(&ctx);
 if(redraw==APP_REDRAW_AREA){
  // 同一主页面的区刷进入 present 前也会挂起底栏保护。/ app_present arms nav protection even for same-root area updates.
  main_transition_armed=s_page==SETTINGS_MAIN;
  assert(settings_present(&ctx,redraw));
  display_main_transition_cancel();
 }
}
static void tick_at(int64_t now){
 ctx.now_ms=now;
 tick();
}
static void assert_preview(int offset,int count){
 assert(presented==offset&&pushes==count&&paint_mode==selected_mode&&painted_binary);
 assert(pushed_mode==MODE_DU&&!pushed_full&&pushed_wave==&E0470_SETTINGS_SCROLL_DU6_WAVEFORM);
 assert(ended_idle);
 assert(pushed.x==0&&pushed.y==160&&pushed.width==684&&pushed.y+pushed.height==UI_NAV_TOP);
}
static void assert_settle(int offset,int count){
 assert(presented==offset&&pushes==count&&paint_mode==selected_mode&&!painted_binary);
 assert(pushed_mode==MODE_GL16&&pushed_full&&pushed_wave==&E0470_WAVEFORM);
 assert(pushed.x==0&&pushed.y==160&&pushed.width==684&&pushed.y+pushed.height==UI_NAV_TOP);
}
static void check_group_clipping(void){
 static const int icons[4]={0};
 static const char *const rows[4]={"a","b","c","d"};
 for(int scroll=0;scroll<=180;scroll+=15){
  s_main_scroll=scroll;
  for(int edge=210;edge<900;edge+=29){
   const EpdRect keep={0,edge,684,190};
   uint8_t full[1216]={0},crop[1216]={0};
   setting_group(full,235,"group",284,icons,rows,rows,4,(EpdRect){0});
   setting_group(crop,235,"group",284,icons,rows,rows,4,keep);
   for(int y=LIST_TOP;y<UI_NAV_TOP;++y){
    if(y<keep.y||y>=keep.y+keep.height)assert(full[y]==crop[y]);
   }
  }
 }
 // 检查异常高的自定义字，覆盖标题退出/进入旧视口时留在屏内的上下溢出。
 // Use tall custom ink to exercise title overhang when crossing either visibility gate.
 custom_font=true;
 const list_repaint_bounds_t b=list_measure_repaint_bounds();
 assert(b.title==81&&b.profile_bottom==180&&b.version_top==-71);
 int top,bottom;
 list_repaint_edges(&current_list,&b,0,20,&top,&bottom);assert(top==200&&bottom==81);
 list_repaint_edges(&current_list,&b,1040,1050,&top,&bottom);assert(top==81&&bottom==147);
 const int anchors[]={LIST_TOP-44,UI_NAV_TOP};
 for(unsigned i=0;i<sizeof(anchors)/sizeof(anchors[0]);++i)for(int d=-25;d<=25;d+=5){
  const int center=anchors[i];
  uint8_t old[1216]={0},next[1216]={0};
  s_main_scroll=0;setting_group(old,center, "group",center+49,icons,rows,rows,4,(EpdRect){0});
  s_main_scroll=d;setting_group(next,center, "group",center+49,icons,rows,rows,4,(EpdRect){0});
  const int start=LIST_TOP+(d<0?-d:0)+b.title, end=UI_NAV_TOP-(d>0?d:0)-b.title;
  for(int y=start;y<end;++y)assert(next[y]==old[y+d]);
 }
 custom_font=false;
}
int main(void){
 check_group_clipping();
 // 自定义字体也复用；同次接触复用度量，状态变化或不可信显示基准则重新建立。
 // Allow custom-font overlap; reuse measurements within the same contact and invalidate stale state.
 custom_font=true;reset(SETTINGS_MAIN,220);
 int prior_reads=bounds_reads;
 feed(300,800,true,true,2100);feed(300,780,true,false,2120);tick();assert(!paint_delta&&bounds_reads==prior_reads);
 feed(300,769,true,false,2130);tick();assert(paint_delta==11&&bounds_reads==prior_reads+LIST_GROUP_COUNT);
 feed(300,766,true,false,2135);tick();assert(paint_delta==3&&bounds_reads==prior_reads+LIST_GROUP_COUNT);
 current_list.route=2;
 feed(300,756,true,false,2140);tick();assert(!paint_delta);
 feed(300,762,true,false,2150);tick();assert(paint_delta==-6&&bounds_reads==prior_reads+2*LIST_GROUP_COUNT);
 feed(300,750,true,false,2160);tick();assert(paint_delta==12);
 untrusted_back=true;feed(300,730,true,false,2170);tick();assert(!paint_delta);untrusted_back=false;
 feed(300,722,true,false,2180);tick();assert(!paint_delta);
 feed(300,713,true,false,2190);tick();assert(paint_delta==9);
 int after_drag=pushes;feed(300,713,false,false,2200);tick();assert(pushes==after_drag);
 feed(300,800,true,true,2210);feed(300,776,true,false,2230);tick();assert(!paint_delta);
 custom_font=false;reset(SETTINGS_MAIN,100);
 // 错误和无差分不能保持供电。/ A failed or unchanged preview cannot keep the rails.
 feed(300,800,true,true,2250);feed(300,780,true,false,2270);tick();assert(ended_idle);
 skip_scan=true;feed(300,760,true,false,2290);tick();assert(!ended_idle);skip_scan=false;
 fail=1;feed(300,740,true,false,2310);tick();assert(!ended_idle);fail=0;
 reset(SETTINGS_MAIN,100);
 for(int mode=0;mode<3;++mode){
  selected_mode=mode;reset(SETTINGS_MAIN,100);int before=pushes,taps=row_taps;
  feed(300,800,true,true,0);feed(300,788,true,false,5);tick();assert(pushes==before);
  feed(300,787,true,false,10);tick();assert_preview(113,before+1);tick();assert(pushes==before+1);
  for(int y=770;y>=600;y-=10)feed(300,y,true,false,800-y);
  feed(300,740,true,false,205);assert(pushes==before+1);tick();assert_preview(160,before+2);
  // 最后一段位移只补 DU；新轻点把 GL16 顺延到最新松手之后。/ Publish the final delta with DU; a new tap postpones GL16 until its lift.
  feed(300,750,false,false,220);assert(pushes==before+2&&row_taps==taps);
  tick();assert_preview(150,before+3);
  feed(300,700,true,true,400);feed(300,700,false,false,420);tick();assert(row_taps==taps+1&&pushes==before+3);
  tick_at(1020);tick_at(1219);assert(pushes==before+3);
  tick_at(1220);assert_settle(150,before+4);tick_at(2020);assert(pushes==before+4);
  reset(SETTINGS_MAIN,100);before=pushes;taps=row_taps;
  feed(300,800,true,true,0);feed(300,788,false,false,10);tick();assert(pushes==before&&row_taps==taps+1);
  feed(300,800,true,true,20);feed(300,787,false,false,30);tick();assert_preview(113,before+1);
  tick_at(829);assert(pushes==before+1);tick_at(830);assert_settle(113,before+2);
  assert(row_taps==taps+1);
  reset(SETTINGS_MAIN,10);before=pushes;
  feed(300,300,true,true,0);feed(300,410,true,false,20);tick();assert_preview(0,before+1);
  feed(300,430,true,false,25);tick();assert(pushes==before+1);
  feed(300,430,false,false,30);tick();assert(pushes==before+1);tick_at(830);assert_settle(0,before+2);
  reset(SETTINGS_MAIN,800);before=pushes;
  feed(300,800,true,true,0);feed(300,200,false,false,20);tick();assert_preview(833,before+1);
  tick_at(820);assert_settle(833,before+2);tick();assert(pushes==before+2);
  reset(SETTINGS_MAIN,0);before=pushes;
  feed(300,800,true,true,0);feed(300,830,true,false,5);tick();feed(300,840,false,false,10);tick();assert(pushes==before);
  // 回放内新按下抢占旧抬手；新拖从已上屏的坐标开始。/ A new press in replay preempts old release and starts from the committed position.
  reset(SETTINGS_MAIN,0);before=pushes;
  feed(300,800,true,true,0);feed(300,700,true,false,10);tick();assert_preview(100,before+1);
  feed(300,600,false,false,20);feed(300,500,true,true,22);tick();assert(pushes==before+1);
  feed(300,450,true,false,30);tick();assert_preview(150,before+2);
  feed(300,450,false,false,40);tick();assert(pushes==before+2);
  feed(300,450,true,true,839);tick_at(840);assert(pushes==before+2);
  feed(300,400,true,false,850);tick();assert_preview(200,before+3);
  feed(300,400,false,false,860);tick();tick_at(1659);assert(pushes==before+3);
  tick_at(1660);assert_settle(200,before+4);
  reset(SETTINGS_MAIN,100);before=pushes;
  feed(300,800,true,true,0);feed(460,680,true,false,20);feed(460,680,false,false,25);tick();assert(pushes==before);
  for(int y=150;y<=UI_NAV_TOUCH_TOP;y+=UI_NAV_TOUCH_TOP-150){reset(SETTINGS_MAIN,100);feed(300,y,true,true,0);feed(300,y-125,true,false,20);tick();assert(pushes==before);}
  reset(SETTINGS_MAIN,0);feed(300,800,true,true,0);feed(300,700,true,false,10);tick();feed(300,610,true,false,20);
  touch.count=2;ctx.pressed=false;ui_gesture_event_t canceled;assert(ui_gesture_feed(&recognizer,&ctx,&canceled)&&canceled.type==UI_GESTURE_CANCEL);
  event(&ctx,&canceled);tick();assert_preview(100,before+1);
  feed(300,610,false,false,25);tick();tick_at(824);assert(pushes==before+1);
  tick_at(825);assert_settle(100,before+2);
  reset(SETTINGS_MAIN,0);feed(300,800,true,true,0);feed(300,500,true,false,20);
  fail=1;tick();fail=0;tick();assert(presented==0&&s_main_scroll==0&&!s_drag.dragging&&!s_list_preview&&!painted_binary);
  reset(SETTINGS_MAIN,0);before=pushes;
  feed(300,800,true,true,0);feed(300,700,true,false,10);tick();assert_preview(100,before+1);
  feed(300,700,false,false,20);tick();assert(pushes==before+1);
  fail=1;tick_at(820);fail=0;tick_at(1820);assert_settle(100,before+2);
  assert(s_main_scroll==100&&!s_drag.dragging&&!s_list_preview);
  for(int redraw=APP_REDRAW_PAGE;redraw<=APP_REDRAW_FULL;++redraw){
   reset(SETTINGS_MAIN,100);before=pushes;
   feed(300,800,true,true,0);feed(300,800,true,false,600);feed(300,760,true,false,700);tick();assert_preview(140,before+1);
   feed(300,710,false,false,710);tick();assert_preview(190,before+2);
   const unsigned before_reset=ghost_resets;
   assert(!settings_present(&ctx,redraw));tick_at(1510);assert(pushes==before+2&&!s_list_preview);
   assert(ghost_resets==before_reset+1);
  }
  const int pages[]={SETTINGS_SHELF_STYLE,SETTINGS_SYSTEM_FONT,SETTINGS_AVATAR};
  for(unsigned i=0;i<sizeof(pages)/sizeof(pages[0]);++i){
   s_page=pages[i];s_scroll_present_pending=true;assert(settings_present(&ctx,APP_REDRAW_AREA));
   assert(pushed_mode==MODE_GL16&&!pushed_full&&pushed_wave==(mode==0?&settings_soft:&E0470_WAVEFORM)&&pushed.y==(s_page==SETTINGS_SHELF_STYLE?242:190)&&pushed.y+pushed.height==UI_NAV_TOP);
  }
  s_page=SETTINGS_READING_BG;s_rbg_scroll_pending=true;assert(settings_present(&ctx,APP_REDRAW_AREA));
  assert(pushed_mode==MODE_GL16&&!pushed_full&&pushed_wave==(mode==0?&settings_soft:&E0470_WAVEFORM)&&pushed.y==600&&pushed.y+pushed.height==UI_NAV_TOP&&!s_rbg_scroll_pending);
  s_page=SETTINGS_MEMORY;s_memory_present_pending=true;
  int memory_before=memory_paints;before=pushes;
  assert(settings_present(&ctx,APP_REDRAW_AREA)&&!s_memory_present_pending);
  assert(memory_paints==memory_before+1&&pushes==before+1&&pushed_mode==MODE_GL16);
  assert(pushed.y==218&&pushed.y+pushed.height==UI_NAV_REFRESH_END);
  assert(!settings_present(&ctx,APP_REDRAW_AREA)&&pushes==before+1);
 }
 s_page=SETTINGS_UPGRADE;assert(settings_present(&ctx,APP_REDRAW_AREA)&&pushed.y==468&&pushed.height==64);
 assert(!settings_present(&ctx,APP_REDRAW_NONE));
 s_page=SETTINGS_LOCK_STYLE;wallpaper_preview_open=true;
 assert(settings_present(&ctx,APP_REDRAW_PAGE)&&preview_placeholders==1&&!quick_preview_draws);
 wallpaper_preview_ready=true;
 assert(settings_present(&ctx,APP_REDRAW_FULL)&&quick_preview_draws==1);
 wallpaper_preview_open=false;
 assert(!settings_present(&ctx,APP_REDRAW_FULL)&&quick_preview_draws==1);
 s_page=SETTINGS_READING_BG;reader_preview_ready=true;
 assert(settings_present(&ctx,APP_REDRAW_PAGE)&&quick_preview_draws==2);
 reader_preview_ready=false;
 assert(!settings_present(&ctx,APP_REDRAW_PAGE)&&quick_preview_draws==2);
 puts("PASS: real gesture tracking, coalescing, reversal, final lift, single local settle, cancellation, failure and unchanged subpage bounds");
}
'''
with tempfile.TemporaryDirectory(prefix='mogo-settings-scroll-') as directory:
    path=Path(directory)/'settings.c';binary=path.with_suffix('');path.write_text(unit)
    subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',
                        '-I'+str(root/'tools/ui_gesture_stubs'),'-I'+str(root/'main/ui'),'-I'+str(root/'main/display'),str(path),str(root/'main/ui/ui_gesture.c'),'-o',str(binary)],check=True)
    subprocess.run([str(binary)],check=True)
