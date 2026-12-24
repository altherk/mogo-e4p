"""中文：设置 4 页首尾循环横向切页、内容带局部刷新与子页边界回归。
English: 4-tab cyclic horizontal settings paging, content-band local refresh, and unchanged subpage bounds.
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
        char, pair = text[at], text[at:at + 2]
        if comment == 'line':
            if char == '\n':
                comment = None
        elif comment == 'block':
            if pair == '*/':
                comment = None
                at += 1
        elif quote:
            if escape:
                escape = False
            elif char == '\\':
                escape = True
            elif char == quote:
                quote = None
        elif pair == '//':
            comment = 'line'
            at += 1
        elif pair == '/*':
            comment = 'block'
            at += 1
        elif char in "\"'":
            quote = char
        elif char == '{':
            depth += 1
        elif char == '}':
            depth -= 1
            if not depth:
                return text[start:at + 1]
        at += 1
    raise AssertionError('Unclosed function')


def function(name):
    match = re.search(r'^static [^\n;{}]+\b' + name + r'\([^;{}]*\)\s*\{', source, re.M)
    assert match, name
    return block(source, match.start())


tab_enum = source[source.index('typedef enum {\n    SETTINGS_TAB_CONNECT'):source.index('} settings_main_tab_t;') + len('} settings_main_tab_t;')]
tab_metrics = source[source.index('enum {\n    SETTINGS_CONTENT_TOP'):source.index('static const char *const s_tab_title')]
swipe_start = source.index('if (s_page == SETTINGS_MAIN &&', source.index('static app_redraw_t on_gesture'))
swipe_block = block(source, swipe_start)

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
typedef enum {APP_HORIZONTAL_DEFAULT,APP_HORIZONTAL_LOCAL,APP_HORIZONTAL_TABS,APP_HORIZONTAL_BLOCK} app_horizontal_zone_t;
enum {SETTINGS_MAIN,SETTINGS_UPGRADE,SETTINGS_SHELF_STYLE,
      SETTINGS_SYSTEM_FONT,SETTINGS_READING_BG,SETTINGS_AVATAR,SETTINGS_TEXT_EDIT,SETTINGS_PIN_ENTRY,
      SETTINGS_MEMORY,SETTINGS_LOCK_STYLE,SETTINGS_POWER_LOG};
static bool s_upload_open;
static const EpdRect s_upload_area={50,450,584,120};
enum EpdDrawMode {MODE_GC16,MODE_GL16,MODE_DU};
#include "ui_nav_layout.h"
#define UI_LOCK_WIDTH 684
typedef int EpdWaveform;
enum {APP_MAIN_REFRESH_NORMAL,APP_MAIN_REFRESH_FAST,APP_MAIN_REFRESH_WATER};
typedef enum {E0470_TURN_RTL=0,E0470_TURN_LTR=1} e0470_turn_dir_t;
static const int E0470_WAVEFORM=0,E0470_FOLLOW_WAVEFORM=1,settings_soft=2;
static int s_page,s_main_tab,selected_mode,paint_mode;
static void dictionary_counts_refresh(void){}
static char s_notice[96];
static int app_settings_main_refresh_mode(void){return selected_mode;}
static const EpdWaveform *display_main_normal_waveform(void){return &settings_soft;}
static bool s_tab_present_pending,s_tab_switch_water,s_scroll_present_pending,s_input_layout,s_input_settle;
static e0470_turn_dir_t s_tab_turn_dir=E0470_TURN_RTL;
static bool s_memory_present_pending,s_rbg_scroll_pending;
static EpdRect s_input_area;
static int pushes,water_pushes,memory_paints;
static e0470_turn_dir_t water_dir;
static EpdRect water_area;
static bool pushed_full,main_transition_armed;
static const EpdWaveform *pushed_wave;
static EpdRect pushed;
static enum EpdDrawMode pushed_mode;
static bool wallpaper_preview_open, wallpaper_preview_ready, reader_preview_ready, lock_step_ok;
static unsigned quick_preview_draws, preview_placeholders;
static void render(app_ctx_t *ctx,uint8_t *fb){(void)ctx;(void)fb;paint_mode=selected_mode;}
static void memory_render_content(uint8_t *fb){(void)fb;++memory_paints;}
static bool ui_lock_style_preview_open(void){return wallpaper_preview_open;}
static bool ui_lock_style_preview_ready(void){return wallpaper_preview_ready;}
static bool ui_reader_bg_settings_file_preview_ready(void){return reader_preview_ready;}
static bool ui_reader_bg_settings_take_scroll_pending(void){bool p=s_rbg_scroll_pending;s_rbg_scroll_pending=false;return p;}
static bool ui_keyboard_contains(int x,int y,int top){(void)x;return y>=top;}
static app_horizontal_zone_t ui_reader_bg_settings_zone(int x,int y){(void)x;(void)y;return APP_HORIZONTAL_LOCAL;}
static app_horizontal_zone_t ui_lock_style_zone(int x,int y){(void)x;(void)y;return APP_HORIZONTAL_TABS;}
static bool ui_lock_style_step_tab(int d){(void)d;return lock_step_ok;}
static int update_display_full_clean_once(void *hl){(void)hl;++quick_preview_draws;return 0;}
static int update_display_full_clean_once_if_needed(void *hl){(void)hl;++preview_placeholders;return 0;}
static int record(const EpdWaveform *wave,enum EpdDrawMode mode,EpdRect area,bool full){
 ++pushes;pushed=area;pushed_mode=mode;pushed_full=full;pushed_wave=wave;return 0;
}
static int update_display_area_diff_with(void *hl,const int *wave,enum EpdDrawMode mode,EpdRect area){(void)hl;return record(wave,mode,area,false);}
static int update_display_area_full_with(void *hl,const int *wave,enum EpdDrawMode mode,EpdRect area){(void)hl;return record(wave,mode,area,true);}
static int update_display_area_diff_padded(void *hl,const int *wave,enum EpdDrawMode mode,EpdRect area,int pad_y,int pad_x){
 assert(pad_y==1&&pad_x==1);return update_display_area_diff_with(hl,wave,mode,area);}
static void guard_draw_result(void *hl,int status){(void)hl;assert(status==0);}
static void display_main_transition_cancel(void){main_transition_armed=false;}
static bool recovery_present(app_ctx_t *ctx,app_redraw_t redraw){(void)ctx;(void)redraw;return false;}
static EpdRect ui_pinpad_full(void){return(EpdRect){0,0,684,1216};}
static EpdRect upgrade_progress_area(void){return(EpdRect){52,468,580,64};}
static display_rect_t memory_area_hint(app_ctx_t *ctx){(void)ctx;return (display_rect_t){0,218,684,UI_NAV_REFRESH_END-218};}
enum EpdDrawError {EPD_DRAW_SUCCESS};
static enum EpdDrawError update_display_main_water_area(void *hl,EpdRect area,e0470_turn_dir_t dir){
 (void)hl;++water_pushes;water_area=area;water_dir=dir;return EPD_DRAW_SUCCESS;
}
''' + area_boundary(root) + '\n' + tab_enum + '\n' + tab_metrics + '\n'
unit += function('settings_main_switch_tab') + '\n'
unit += function('settings_zone') + '\n'
unit += function('settings_step_tab') + '\n'
unit += function('settings_present') + '\n'
unit += 'static app_redraw_t main_swipe(const ui_gesture_event_t *ev){\n' + swipe_block + '\nreturn APP_REDRAW_NONE;\n}\n'
unit += r'''
int main(void){
 app_ctx_t ctx={0};
 // 1. Horizontal zone ownership on SETTINGS_MAIN and cyclic wrap via step_tab.
 s_page=SETTINGS_MAIN;s_main_tab=SETTINGS_TAB_CONNECT;
 assert(settings_zone(&ctx,300,500)==APP_HORIZONTAL_TABS);
 assert(settings_zone(&ctx,300,UI_NAV_TOUCH_TOP-1)==APP_HORIZONTAL_TABS);
 assert(settings_zone(&ctx,300,UI_NAV_TOUCH_TOP)==APP_HORIZONTAL_DEFAULT);
 assert(settings_step_tab(&ctx,0)==APP_REDRAW_NONE&&s_main_tab==0);
 // Forward wrap 0 -> 1 -> 2 -> 3 -> 0 (RTL water ripple)
 for(int i=1;i<=4;++i){
  strcpy(s_notice,"old");s_tab_present_pending=false;s_tab_switch_water=false;
  assert(settings_step_tab(&ctx,1)==APP_REDRAW_AREA&&s_main_tab==(i%4)&&s_tab_present_pending&&s_tab_switch_water&&s_tab_turn_dir==E0470_TURN_RTL&&!s_notice[0]);
 }
 // Backward wrap 0 -> 3 -> 2 -> 1 -> 0 (LTR water ripple)
 for(int i=3;i>=0;--i){
  s_tab_present_pending=false;s_tab_switch_water=false;
  assert(settings_step_tab(&ctx,-1)==APP_REDRAW_AREA&&s_main_tab==i&&s_tab_present_pending&&s_tab_switch_water&&s_tab_turn_dir==E0470_TURN_LTR);
 }
 // 2. Direct swipe fallback when global gestures are disabled.
 ui_gesture_event_t sw_l={.type=UI_GESTURE_SWIPE_L,.x0=500,.y0=500};
 ui_gesture_event_t sw_r={.type=UI_GESTURE_SWIPE_R,.x0=200,.y0=500};
 ui_gesture_event_t sw_nav={.type=UI_GESTURE_SWIPE_L,.x0=500,.y0=UI_NAV_TOUCH_TOP};
 assert(main_swipe(&sw_nav)==APP_REDRAW_NONE&&s_main_tab==0);
 assert(main_swipe(&sw_l)==APP_REDRAW_AREA&&s_main_tab==1);
 assert(main_swipe(&sw_r)==APP_REDRAW_AREA&&s_main_tab==0);
 assert(main_swipe(&sw_r)==APP_REDRAW_AREA&&s_main_tab==3);
 assert(main_swipe(&sw_l)==APP_REDRAW_AREA&&s_main_tab==0);

 // 3. Content-band local refresh on tab switches: water ripple in WATER mode, GL16 in NORMAL mode or inline toggle.
 for(int mode=0;mode<3;++mode){
  selected_mode=mode;s_page=SETTINGS_MAIN;
  main_transition_armed=true;s_tab_present_pending=true;s_tab_switch_water=true;s_tab_turn_dir=E0470_TURN_LTR;
  int before=pushes,wbefore=water_pushes;
  assert(settings_present(&ctx,APP_REDRAW_AREA)&&!s_tab_present_pending&&!s_tab_switch_water&&!main_transition_armed);
  if(mode==APP_MAIN_REFRESH_WATER){
   assert(water_pushes==wbefore+1&&pushes==before&&water_dir==E0470_TURN_LTR);
   assert(water_area.y==SETTINGS_CONTENT_TOP&&water_area.y+water_area.height==UI_NAV_REFRESH_END);
  }else{
   assert(water_pushes==wbefore&&pushes==before+1&&pushed_mode==MODE_GL16&&!pushed_full);
   assert(pushed_wave==(mode==0?&settings_soft:&E0470_WAVEFORM));
   assert(pushed.y==SETTINGS_CONTENT_TOP&&pushed.y+pushed.height==UI_NAV_REFRESH_END);
  }
  // Inline toggle (s_tab_switch_water==false) always uses crisp GL16, never water ripple.
  s_tab_present_pending=true;s_tab_switch_water=false;before=pushes;wbefore=water_pushes;
  assert(settings_present(&ctx,APP_REDRAW_AREA)&&!s_tab_present_pending);
  assert(water_pushes==wbefore&&pushes==before+1&&pushed_mode==MODE_GL16&&!pushed_full);
  // Page/full redraw clears pending tab-area flag and falls through to normal page present.
  s_tab_present_pending=true;s_tab_switch_water=true;
  assert(!settings_present(&ctx,APP_REDRAW_PAGE)&&!s_tab_present_pending&&!s_tab_switch_water);

  // 4. Unchanged subpage refresh bounds.
  const int pages[]={SETTINGS_SHELF_STYLE,SETTINGS_SYSTEM_FONT,SETTINGS_AVATAR};
  for(unsigned i=0;i<sizeof(pages)/sizeof(pages[0]);++i){
   s_page=pages[i];s_scroll_present_pending=true;assert(settings_present(&ctx,APP_REDRAW_AREA));
   assert(pushed_mode==MODE_GL16&&!pushed_full&&pushed_wave==(mode==0?&settings_soft:&E0470_WAVEFORM));
   assert(pushed.y==(s_page==SETTINGS_SHELF_STYLE?242:190)&&pushed.y+pushed.height==UI_NAV_TOP);
  }
  s_page=SETTINGS_READING_BG;s_rbg_scroll_pending=true;assert(settings_present(&ctx,APP_REDRAW_AREA));
  assert(pushed_mode==MODE_GL16&&!pushed_full&&pushed_wave==(mode==0?&settings_soft:&E0470_WAVEFORM));
  assert(pushed.y==600&&pushed.y+pushed.height==UI_NAV_TOP&&!s_rbg_scroll_pending);
  s_page=SETTINGS_MEMORY;s_memory_present_pending=true;
  int memory_before=memory_paints;before=pushes;
  assert(settings_present(&ctx,APP_REDRAW_AREA)&&!s_memory_present_pending);
  assert(memory_paints==memory_before+1&&pushes==before+1&&pushed_mode==MODE_GL16);
  assert(pushed.y==218&&pushed.y+pushed.height==UI_NAV_REFRESH_END);
  assert(!settings_present(&ctx,APP_REDRAW_AREA)&&pushes==before+1);
 }
 s_page=SETTINGS_POWER_LOG;s_upload_open=true;
 assert(settings_present(&ctx,APP_REDRAW_AREA)&&pushed.y==450&&pushed.height==120);
 s_upload_open=false;
 s_page=SETTINGS_UPGRADE;assert(settings_present(&ctx,APP_REDRAW_AREA)&&pushed.y==468&&pushed.height==64);
 assert(!settings_present(&ctx,APP_REDRAW_NONE));
 s_page=SETTINGS_LOCK_STYLE;wallpaper_preview_open=true;
 assert(settings_present(&ctx,APP_REDRAW_PAGE)&&preview_placeholders==1&&!quick_preview_draws);
 wallpaper_preview_ready=true;
 assert(settings_present(&ctx,APP_REDRAW_FULL)&&quick_preview_draws==1);
 wallpaper_preview_open=false;
 assert(!settings_present(&ctx,APP_REDRAW_FULL)&&quick_preview_draws==1);
 lock_step_ok=true;assert(settings_step_tab(&ctx,1)==APP_REDRAW_PAGE);
 s_page=SETTINGS_READING_BG;reader_preview_ready=true;
 assert(settings_present(&ctx,APP_REDRAW_PAGE)&&quick_preview_draws==2);
 reader_preview_ready=false;
 assert(!settings_present(&ctx,APP_REDRAW_PAGE)&&quick_preview_draws==2);
 puts("PASS: 4-tab cyclic horizontal settings paging, content-band refresh and unchanged subpage bounds");
}
'''
with tempfile.TemporaryDirectory(prefix='mogo-settings-tabs-') as directory:
    path = Path(directory) / 'settings.c'
    binary = path.with_suffix('')
    path.write_text(unit)
    subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                    '-I' + str(root / 'tools/ui_gesture_stubs'), '-I' + str(root / 'main/ui'),
                    '-I' + str(root / 'main/display'), str(path), '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
