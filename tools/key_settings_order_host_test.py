#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# 中文：验证按键页真实命中、十二项独立保存及原位返回。/ English: Exercise actual hit targets, all twelve edits and contextual return.
from pathlib import Path
import subprocess
import tempfile
from home_cover_cache_host_test import function
from reader_title_style_preview import enum_block

root = Path(__file__).resolve().parents[1]
book = root / 'main/apps/app_book.c'
settings = root / 'main/settings/settings.h'
controls = root / 'main/apps/reader_controls_ui.c'
key_sheet = controls.with_name('reader_controls_settings.c')
header = (root / 'main/apps/reader_controls_ui.h').read_text()
source = controls.read_text()
unit = '''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
typedef struct {int x,y,width,height;} EpdRect;
typedef struct {int64_t now_ms;bool user_activity;} app_ctx_t;
typedef enum {APP_REDRAW_NONE, APP_REDRAW_PAGE, APP_REDRAW_FULL} app_redraw_t;
enum {READER_PANEL_NONE, READER_PANEL_KEY_SETTINGS, READER_PANEL_KEY_PICKER, READER_PANEL_REFRESH_SETTINGS};
#define APP_KEY_UP 3
#define UI_LOCK_WIDTH 684
#define UI_LOCK_HEIGHT 1216
static int s_reader_panel;
static int64_t s_reader_notice_until;
static char s_reader_notice[128];
static bool volume,reverse,allow,save,fail_reverse;
static void invalidate_prep(void){}
static bool app_settings_reader_volume_turn(void){return volume;}
static bool app_settings_reader_volume_reverse(void){return reverse;}
static void app_settings_set_reader_volume_turn(bool on){volume=on;}
static bool app_settings_set_reader_volume_reverse(bool on){if(fail_reverse)return false;reverse=on;return true;}
static void copy_text(char *out,size_t cap,const char *s){snprintf(out,cap,"%s",s);}
static bool ui_rect_hit(EpdRect r,int x,int y){return x>=r.x&&x<r.x+r.width&&y>=r.y&&y<r.y+r.height;}
'''
unit += enum_block(settings,'APP_READER_KEY_PREV','app_reader_key_action_t') + enum_block(settings,'APP_KEY_SINGLE','app_key_gesture_t')
unit += '''
static unsigned seen[4][3];
static app_reader_key_action_t picked;
static bool app_settings_set_key_binding(unsigned k,app_key_gesture_t g,app_reader_key_action_t a){
 assert(k<4&&g<3);if(save){++seen[k][g];picked=a;}return save;
}
static bool app_settings_key_binding_allowed(unsigned k,app_key_gesture_t g,app_reader_key_action_t a){(void)k;(void)g;(void)a;return allow;}
'''
unit += header[header.index('#define READER_KEY_SETTINGS_TOP'):]
unit += source[source.index('static const unsigned s_reader_key_slots'):source.index('void reader_controls_keys_paint')]
unit += source[source.index('static const app_reader_key_action_t s_reader_key_order'):source.index('void reader_controls_key_title')]
unit += function('reader_controls_key_hit', controls) + '\n'
unit += function('reader_sheet_back_rect',book) + '\n'
unit += enum_block(key_sheet.with_suffix('.h'),'READER_KEY_SHEET_MISS','reader_key_sheet_t')
key_text = key_sheet.read_text()
unit += key_text[key_text.index('static struct {\n    unsigned tab;'):key_text.index('void reader_controls_key_begin(')]
unit += '#define s_key_tab s_keys.tab\n#define s_key_gesture s_keys.gesture\n#define s_reader_key_error s_keys.error\n'
for name in ('reader_controls_key_sheet_top','reader_controls_key_sheet_tap'):
    unit += function(name,key_sheet)+'\n'
a = function('reader_panel_action',book)
unit += 'static int hit(app_ctx_t *ctx,int x,int y){\n'+a[a.index('    if (s_reader_panel == READER_PANEL_KEY_SETTINGS ||'):a.index('    if (s_reader_panel == READER_PANEL_CHROME_SETTINGS)')]+'return APP_REDRAW_NONE;}\n'
unit += r'''
static bool body_visible, night_switch_visible;
static unsigned night_toggles;
static int64_t s_stats_activity_ms;
static int s_reader_slider;
static struct {bool active;} s_dictionary_selection;
typedef struct{bool active;}reader_sweep_t;
static reader_sweep_t s_sweep;
static bool s_sweep_confirm;
static void sweep_disarm(void){s_sweep.active=false;}
static app_redraw_t sweep_set_active(app_ctx_t *ctx,bool on){(void)ctx;s_sweep.active=on;return APP_REDRAW_PAGE;}
static app_redraw_t sweep_cancel_confirm(app_ctx_t *ctx){(void)ctx;s_sweep_confirm=false;return APP_REDRAW_PAGE;}
static bool s_scan_pending,s_clear_confirm,s_landscape_notice_open;
enum {SHELF,READING};
static int s_view=READING;
static const char *s_text="";
#define s_toolbar 0
static bool app_book_reader_body_visible(void){return body_visible;}
#if MOGO_READER_NIGHT_27
static bool reader_night_switch_visible(void){return night_switch_visible;}
static app_redraw_t reader_night_toggle(app_ctx_t *ctx){(void)ctx;++night_toggles;return APP_REDRAW_FULL;}
#endif
static app_redraw_t reader_toggle_touch(app_ctx_t *ctx){(void)ctx;return APP_REDRAW_NONE;}
static bool app_screenshot_capture(app_ctx_t *ctx){(void)ctx;return false;}
static app_redraw_t dictionary_dismiss(void){return APP_REDRAW_NONE;}
static app_redraw_t turn_page(app_ctx_t *ctx,int dir){(void)ctx;(void)dir;return APP_REDRAW_NONE;}
static app_redraw_t reader_jump_chapter(app_ctx_t *ctx,int dir){return turn_page(ctx,dir);}
typedef struct {app_redraw_t redraw;} edge_result_t;
static edge_result_t book_edge_back(app_ctx_t *ctx){(void)ctx;return (edge_result_t){APP_REDRAW_NONE};}
static app_redraw_t reader_return(app_ctx_t *ctx){return reader_toggle_touch(ctx);}
static app_redraw_t reader_manual_refresh(app_ctx_t *ctx){return reader_toggle_touch(ctx);}
static bool frontlight_ready(void){return false;}
static bool app_settings_frontlight_on(void){return false;}
static void app_settings_set_frontlight_on(bool on){(void)on;}
static int app_settings_frontlight_brightness(void){return 0;}
static int app_settings_frontlight_cct(void){return 0;}
static bool frontlight_apply(bool on,int brightness,int cct){(void)on;(void)brightness;(void)cct;return false;}
static void toggle_reader_tools_panel(void){}
static bool shake_turn;
static bool app_settings_reader_shake_turn(void){return shake_turn;}
static void app_settings_set_reader_shake_turn(bool on){shake_turn=on;}
'''
unit += function('reader_key_action',book) + '\n'
unit += r'''
int main(void){
 app_ctx_t ctx={0};s_reader_panel=READER_PANEL_KEY_SETTINGS;
 unsigned order[]={1,0,2,3};
 for(unsigned t=0;t<4;++t){
  EpdRect tab=reader_key_card(t);assert(s_reader_key_slots[t]==order[t]);
  hit(&ctx,tab.x+1,tab.y+1);assert(s_key_tab==t&&!strcmp(s_key_names[t],(const char*[]){"中键","左键","右键","上键"}[t]));
  assert(hit(&ctx,tab.x+tab.width,tab.y+1)==APP_REDRAW_NONE);
  for(int g=0;g<3;++g){
   EpdRect row=reader_key_row_rect(g);assert(row.y>=tab.y+tab.height&&row.y+row.height<=reader_key_row_rect(g+1).y);
   assert(s_key_gestures[g][0]&&hit(&ctx,row.x+10,row.y+10)==APP_REDRAW_PAGE&&s_reader_panel==READER_PANEL_KEY_PICKER&&s_key_gesture==(app_key_gesture_t)g);
   int index=2+(t+g)%2;EpdRect pick=reader_key_action_card(s_key_tab,index);save=false;allow=false;hit(&ctx,pick.x+1,pick.y+1);
   assert(s_reader_panel==READER_PANEL_KEY_PICKER&&strstr(s_reader_key_error,"触摸开关"));
   allow=true;hit(&ctx,pick.x+1,pick.y+1);assert(strstr(s_reader_key_error,"保存失败"));
   save=true;hit(&ctx,pick.x+1,pick.y+1);assert(s_reader_panel==READER_PANEL_KEY_SETTINGS&&s_key_tab==t&&seen[order[t]][g]==1);
   assert(picked==(index==2?APP_READER_KEY_PREV_CHAPTER:APP_READER_KEY_NEXT_CHAPTER));
   EpdRect lock=reader_key_action_card(s_key_tab,KEY_ACTION_COUNT-1);
   s_reader_panel=READER_PANEL_KEY_PICKER;
   assert(reader_key_action_count(s_key_tab)==14+MOGO_READER_NIGHT_27+(t==3));
#if MOGO_READER_NIGHT_27
   EpdRect night=reader_key_action_card(s_key_tab,12);
   assert(hit(&ctx,night.x+1,night.y+1)==APP_REDRAW_PAGE);
   assert(picked==APP_READER_KEY_NIGHT&&seen[order[t]][g]==2);
   s_reader_panel=READER_PANEL_KEY_PICKER;
#endif
   EpdRect shake=reader_key_action_card(s_key_tab,12+MOGO_READER_NIGHT_27);
   assert(hit(&ctx,shake.x+1,shake.y+1)==APP_REDRAW_PAGE);
   assert(picked==APP_READER_KEY_SHAKE&&seen[order[t]][g]==2+MOGO_READER_NIGHT_27);
   s_reader_panel=READER_PANEL_KEY_PICKER;
   assert(hit(&ctx,lock.x+1,lock.y+1)==(t==3?APP_REDRAW_PAGE:APP_REDRAW_NONE));
   if(t==3) assert(picked==APP_READER_KEY_LOCK&&seen[APP_KEY_UP][g]==3+MOGO_READER_NIGHT_27);
   s_reader_panel=READER_PANEL_KEY_SETTINGS;
  }
 }
 // 逐键验证动作、间隙与返回热区。/ Check the actions, gutters and Back for each key.
 for(unsigned tab=0;tab<4;++tab){
  s_key_tab=tab;
  for(int i=0;i<reader_key_action_count(s_key_tab);++i){
   s_reader_panel=READER_PANEL_KEY_PICKER;EpdRect r=reader_key_action_card(s_key_tab,i);
   assert(r.y>reader_sheet_back_rect(reader_controls_key_picker_top(s_key_tab)).y+64 && r.y+r.height<=1164);
   assert(r.height>=60 && hit(&ctx,r.x+r.width-1,r.y+r.height-1)==APP_REDRAW_PAGE && picked==s_reader_key_order[i]);
   if(i%2==0 && i+1<reader_key_action_count(s_key_tab)){EpdRect next=reader_key_action_card(s_key_tab,i+1);s_reader_panel=READER_PANEL_KEY_PICKER;
    assert(r.y==next.y && r.x+r.width<next.x && hit(&ctx,r.x+r.width,r.y+1)==APP_REDRAW_NONE);}
  }
 }
 assert(s_reader_key_order[10]==APP_READER_KEY_HIGHLIGHT && s_reader_key_order[11]==APP_READER_KEY_SCREENSHOT &&
        s_reader_key_order[12+MOGO_READER_NIGHT_27]==APP_READER_KEY_SHAKE &&
        s_reader_key_order[13+MOGO_READER_NIGHT_27]==APP_READER_KEY_NONE);
 night_switch_visible=true;
 assert(reader_key_action(&ctx,APP_READER_KEY_NIGHT)==APP_REDRAW_NONE && night_toggles==0);
 body_visible=true;night_switch_visible=false;
 assert(reader_key_action(&ctx,APP_READER_KEY_NIGHT)==APP_REDRAW_NONE && night_toggles==0);
 night_switch_visible=true;
 assert(reader_key_action(&ctx,APP_READER_KEY_NIGHT)==(MOGO_READER_NIGHT_27?APP_REDRAW_FULL:APP_REDRAW_NONE));
 assert(night_toggles==MOGO_READER_NIGHT_27);
 s_reader_panel=READER_PANEL_KEY_PICKER;EpdRect back=reader_sheet_back_rect(reader_controls_key_picker_top(s_key_tab));
 assert(hit(&ctx,back.x+1,back.y+1)==APP_REDRAW_PAGE && s_reader_panel==READER_PANEL_KEY_SETTINGS);
 s_reader_panel=READER_PANEL_KEY_PICKER;
 assert(hit(&ctx,342,reader_controls_key_picker_top(s_key_tab)-1)==APP_REDRAW_PAGE && s_reader_panel==READER_PANEL_NONE);
 s_reader_panel=READER_PANEL_KEY_SETTINGS;
 for(int i=3;i<5;++i){EpdRect r=reader_key_row_rect(i);assert(r.y+r.height<=1216);hit(&ctx,r.x+1,r.y+1);}assert(volume&&reverse);
 fail_reverse=true;ctx.now_ms=50;EpdRect rev=reader_key_row_rect(4);
 assert(hit(&ctx,rev.x+1,rev.y+1)==APP_REDRAW_PAGE && reverse && s_reader_panel==READER_PANEL_KEY_SETTINGS);
 assert(s_reader_notice_until==2050 && strstr(s_reader_notice,"设置未保存"));
 puts("PASS: physical tab order, all twelve hit targets, failure stays in picker, contextual return and volume controls");
}
'''
with tempfile.TemporaryDirectory() as folder:
    c, exe = Path(folder)/'keys.c', Path(folder)/'keys'
    c.write_text(unit)
    for night in (0, 1):
        subprocess.run(['cc',f'-DMOGO_READER_NIGHT_27={night}','-std=gnu11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',str(c),'-o',str(exe)],check=True)
        subprocess.run([str(exe)],check=True)
