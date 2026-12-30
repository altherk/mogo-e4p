#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 chopper1026
# SPDX-License-Identifier: GPL-3.0-only
"""中文：验证真实阅读触摸开关、快捷键、双击及实体键恢复路径。
English: Exercise actual reader touch toggles, bindings, double presses and physical-key recovery.
"""
from pathlib import Path
import subprocess
import tempfile
from home_cover_cache_host_test import function

ROOT = Path(__file__).resolve().parents[1]
book = ROOT / 'main/apps/app_book.c'
settings = (ROOT / 'main/settings/settings.h').read_text()
start = settings.index('typedef enum {\n    APP_READER_KEY_PREV')
end = settings.index('} app_reader_key_action_t;', start) + len('} app_reader_key_action_t;')
unit = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef struct { bool touched; } app_touch_t;
typedef struct {int64_t now_ms; bool user_activity,request_return;app_touch_t *touch;} app_ctx_t;
typedef enum {APP_REDRAW_NONE,APP_REDRAW_AREA,APP_REDRAW_PAGE,APP_REDRAW_FULL} app_redraw_t;
typedef struct {app_redraw_t redraw; bool accepted;} app_back_result_t;
static app_back_result_t book_edge_back(app_ctx_t *ctx){(void)ctx;return (app_back_result_t){APP_REDRAW_PAGE,true};}
enum {SHELF,READING,TOC,READER_PANEL_NONE,READER_PANEL_TOOLS,READER_PANEL_NOTE,READER_PANEL_BACKGROUND};
static void ui_reader_bg_sheet_close(void){}
#define ESP_OK 0
typedef enum {APP_KEY_SINGLE,APP_KEY_DOUBLE,APP_KEY_HOLD} app_key_gesture_t;
#define APP_KEY_UP 3
static bool s_scan_pending,s_clear_confirm;
static char s_open_error[8];
#define READER_VOLUME_POLL_MS 30
#define BOARD_VOLUME_UP 1
static int s_view=READING,s_reader_panel=READER_PANEL_NONE,s_reader_slider=-1,s_pressed_control=-1;
static int64_t s_stats_activity_ms,s_reader_notice_until;
static char s_reader_notice[128];
static bool s_reader_tools_toggle,s_landscape_notice_open,s_landscape_notice_mute;
static struct {bool active;} s_dictionary_selection;
typedef struct{bool active;}reader_sweep_t;
static reader_sweep_t s_sweep;
static bool s_sweep_confirm;
static void sweep_disarm(void){s_sweep.active=false;}
static app_redraw_t sweep_set_active(app_ctx_t *ctx,bool on){(void)ctx;s_sweep.active=on;return APP_REDRAW_PAGE;}
static app_redraw_t sweep_cancel_confirm(app_ctx_t *ctx){(void)ctx;s_sweep_confirm=false;return APP_REDRAW_PAGE;}
#define UI_KEY_2 1
static const char *s_text;
#define s_toolbar (s_reader_panel != READER_PANEL_NONE)
static bool disabled,bound,fail_save,volume_enabled=true,volume_reverse;
static uint8_t volume_keys;
static unsigned turns,volume_reads,invalidations;
static int last_turn_dir;
static bool app_settings_reader_touch_disabled(void){return disabled;}
static bool app_settings_reader_touch_toggle_bound(void){return bound;}
static bool app_settings_set_reader_touch_disabled(bool on){if(fail_save||(on&&!bound))return false;disabled=on;return true;}
static void reader_indent_hold_cancel(void){}
static void dictionary_cancel(void){s_dictionary_selection.active=false;}
static void invalidate_prep(void){++invalidations;}
static void copy_text(char *out,size_t cap,const char *text){snprintf(out,cap,"%s",text);}
static bool app_book_reader_body_visible(void){return s_view==READING&&s_reader_panel==READER_PANEL_NONE&&!s_landscape_notice_open;}
static app_redraw_t dictionary_dismiss(void){dictionary_cancel();return APP_REDRAW_PAGE;}
static app_redraw_t reader_jump_chapter(app_ctx_t *ctx,int dir){(void)ctx;(void)dir;assert(0);return APP_REDRAW_NONE;}
static app_redraw_t turn_page(app_ctx_t *ctx,int direction){(void)ctx;assert(direction==1||direction==-1);last_turn_dir=direction;++turns;s_reader_panel=READER_PANEL_NONE;return APP_REDRAW_PAGE;}
static app_redraw_t reader_return(app_ctx_t *ctx){ctx->request_return=true;return APP_REDRAW_PAGE;}
static app_redraw_t reader_manual_refresh(app_ctx_t *ctx){(void)ctx;return APP_REDRAW_FULL;}
static int app_screenshot_capture(app_ctx_t *ctx){(void)ctx;return 0;}
static bool frontlight_ready(void){return false;}
static bool app_settings_frontlight_on(void){return false;}
static void app_settings_set_frontlight_on(bool on){(void)on;}
static unsigned app_settings_frontlight_brightness(void){return 40;}
static unsigned app_settings_frontlight_cct(void){return 50;}
static int frontlight_apply(bool on,unsigned brightness,unsigned cct){(void)on;(void)brightness;(void)cct;return 0;}
static int board_read_volume_keys(uint8_t *keys){++volume_reads;*keys=volume_keys;return ESP_OK;}
static bool app_settings_reader_volume_turn(void){return volume_enabled;}
static bool app_settings_reader_volume_reverse(void){return volume_reverse;}
static bool shake_turn;
static bool app_settings_reader_shake_turn(void){return shake_turn;}
static void app_settings_set_reader_shake_turn(bool on){shake_turn=on;}
'''
unit += settings[start:end] + '\n'
unit += r'''
static app_reader_key_action_t up_action=APP_READER_KEY_TOUCH;
static app_reader_key_action_t app_settings_key_binding(unsigned key,app_key_gesture_t gesture){(void)key;(void)gesture;return up_action;}
static app_redraw_t on_key(app_ctx_t *ctx,int key){(void)ctx;(void)key;return APP_REDRAW_NONE;}
static void reader_chapter_scrubber_reset(void){}
'''
header = book.with_name('reader_controller_input.h').read_text()
end = header.index('} reader_key_route_t;') + len('} reader_key_route_t;')
unit += header[header.rindex('typedef enum {', 0, end):end] + '\n'
unit += function('reader_controller_key_route', book.with_name('reader_controller.c')) + '\n'
unit += function('reader_volume_poll', ROOT/'main/apps/reader_motion.c') + '\n'
for name in ('reader_notice_tick','reader_toggle_touch','screen_touch_disabled','toggle_reader_tools_panel',
             'reader_key_action',
             'app_book_reader_keys_active','app_book_key_gesture','reader_volume_tick'):
    unit += function(name, book) + '\n'
unit += r'''
static void key_priority(void){
 const app_reader_key_action_t modal[] = {APP_READER_KEY_BACK,APP_READER_KEY_HOME,APP_READER_KEY_REFRESH,APP_READER_KEY_FRONTLIGHT};
 for (unsigned k=0;k<=APP_KEY_UP;++k) for (unsigned g=0;g<=APP_KEY_HOLD;++g) {
  assert(reader_controller_key_route(k,g,APP_READER_KEY_TOUCH,true,true)==READER_KEY_BYPASS);
  assert(reader_controller_key_route(k,g,APP_READER_KEY_SCREENSHOT,true,true)==READER_KEY_BYPASS);
  const bool tap = k!=APP_KEY_UP && g==APP_KEY_SINGLE;
  assert(reader_controller_key_route(k,g,APP_READER_KEY_TOOLS,true,true)==(tap?READER_KEY_PHYSICAL_TAP:READER_KEY_IGNORED));
  assert(reader_controller_key_route(k,g,APP_READER_KEY_TOOLS,false,true)==(tap?READER_KEY_PHYSICAL_TAP:k==APP_KEY_UP?READER_KEY_IGNORED:READER_KEY_BOUND_ACTION));
  for (unsigned i=0;i<sizeof(modal)/sizeof(*modal);++i)
   assert(reader_controller_key_route(k,g,modal[i],false,true)==(tap?READER_KEY_PHYSICAL_TAP:READER_KEY_BOUND_ACTION));
 }
}
int main(void){
 key_priority();
 app_touch_t contact={0};app_ctx_t ctx={.now_ms=1000,.touch=&contact};
 s_view=READING;s_reader_panel=READER_PANEL_TOOLS;up_action=APP_READER_KEY_BACK;
 assert(app_book_key_gesture(&ctx,APP_KEY_UP,APP_KEY_SINGLE)==APP_REDRAW_PAGE);up_action=APP_READER_KEY_TOUCH;s_reader_panel=READER_PANEL_NONE;
 assert(!screen_touch_disabled(&ctx));
 reader_toggle_touch(&ctx);assert(!disabled&&strstr(s_reader_notice,"按键控制")&&strstr(s_reader_notice,"触摸开关")&&s_reader_notice_until==3000);
 ctx.now_ms=2999;assert(reader_notice_tick(&ctx)==APP_REDRAW_NONE&&s_reader_notice[0]);
 ctx.now_ms=3000;assert(reader_notice_tick(&ctx)==APP_REDRAW_PAGE&&!s_reader_notice[0]);
 assert(reader_notice_tick(&ctx)==APP_REDRAW_NONE);
 s_view=SHELF;reader_toggle_touch(&ctx);ctx.now_ms+=2000;
 assert(reader_notice_tick(&ctx)==APP_REDRAW_NONE&&!s_reader_notice[0]);s_view=READING;
 bound=true;fail_save=true;reader_toggle_touch(&ctx);assert(!disabled&&strstr(s_reader_notice,"未保存"));
 fail_save=false;s_reader_panel=READER_PANEL_TOOLS;s_dictionary_selection.active=true;s_reader_slider=2;s_pressed_control=1;
 reader_key_action(&ctx,APP_READER_KEY_TOUCH);
 assert(disabled&&screen_touch_disabled(&ctx)&&!s_dictionary_selection.active&&s_reader_panel==READER_PANEL_NONE&&s_reader_slider==-1&&s_pressed_control==-1&&ctx.user_activity);
 assert(strstr(s_reader_notice,"触摸已关闭")&&strstr(s_reader_notice,"快捷键恢复"));
 for(int view=SHELF;view<=TOC;++view){s_view=view;assert(screen_touch_disabled(&ctx)==(view==READING));}s_view=READING;
 // 十二项均可从阅读弹层恢复，写入失败保持禁触。/ All twelve bindings recover from reader sheets; a failed save retains touch lock.
 s_reader_panel=READER_PANEL_TOOLS;up_action=APP_READER_KEY_TOUCH;
 for (unsigned k=0;k<4;++k) for (unsigned g=0;g<3;++g) {
  assert(app_book_key_gesture(&ctx,k,g)==APP_REDRAW_PAGE&&!disabled&&!turns);
  reader_toggle_touch(&ctx);
 }
 fail_save=true;reader_key_action(&ctx,APP_READER_KEY_TOUCH);assert(disabled);fail_save=false;
 // 上键恢复在正文、工具栏和说明弹层均可用，音量键在禁触工具栏中仍可翻页。
 // Up-key recovery works in the body, toolbar and note sheet; volume turns work in locked reader sheets.
 for(int panel=READER_PANEL_NONE;panel<=READER_PANEL_NOTE;++panel){
  disabled=true;s_reader_panel=panel;ctx.now_ms+=1000;
  assert(app_book_key_gesture(&ctx,APP_KEY_UP,APP_KEY_SINGLE)==APP_REDRAW_PAGE&&!disabled);
 }
 disabled=true;s_reader_panel=READER_PANEL_TOOLS;up_action=APP_READER_KEY_NEXT;
 ctx.now_ms+=1000;
 assert(app_book_key_gesture(&ctx,APP_KEY_UP,APP_KEY_SINGLE)==APP_REDRAW_PAGE&&turns==1);
 disabled=false;s_reader_panel=READER_PANEL_TOOLS;
 assert(app_book_key_gesture(&ctx,APP_KEY_UP,APP_KEY_SINGLE)==APP_REDRAW_NONE&&turns==1);
 up_action=APP_READER_KEY_REFRESH;
 assert(app_book_key_gesture(&ctx,APP_KEY_UP,APP_KEY_SINGLE)==APP_REDRAW_FULL);
 s_view=SHELF;assert(app_book_key_gesture(&ctx,APP_KEY_UP,APP_KEY_SINGLE)==APP_REDRAW_NONE);s_view=READING;
 disabled=true;s_reader_panel=READER_PANEL_TOOLS;ctx.now_ms+=1000;volume_keys=0;reader_volume_tick(&ctx);
 ctx.now_ms+=80;volume_keys=1;assert(reader_volume_tick(&ctx)==APP_REDRAW_PAGE&&turns==2&&last_turn_dir==-1);
 ctx.now_ms+=80;volume_keys=2;assert(reader_volume_tick(&ctx)==APP_REDRAW_PAGE&&turns==3&&last_turn_dir==1);
 // 开启反向后：上音量键下一页(+1)，下音量键上一页(-1)。/ Reversed: Up goes next (+1), Down goes previous (-1).
 volume_reverse=true;
 ctx.now_ms+=80;volume_keys=0;reader_volume_tick(&ctx);
 ctx.now_ms+=80;volume_keys=1;assert(reader_volume_tick(&ctx)==APP_REDRAW_PAGE&&turns==4&&last_turn_dir==1);
 ctx.now_ms+=80;volume_keys=2;assert(reader_volume_tick(&ctx)==APP_REDRAW_PAGE&&turns==5&&last_turn_dir==-1);
 volume_reverse=false;
 // 横屏确认提示期间屏蔽音量翻页与普通上键，仍保留触摸恢复快捷键。
 // Landscape confirmation blocks volume turns and ordinary up-key actions while keeping touch recovery.
 s_landscape_notice_open=true;
 ctx.now_ms+=80;volume_keys=0;reader_volume_tick(&ctx);
 ctx.now_ms+=80;volume_keys=1;assert(reader_volume_tick(&ctx)==APP_REDRAW_NONE&&turns==5);
 up_action=APP_READER_KEY_NEXT;assert(app_book_key_gesture(&ctx,APP_KEY_UP,APP_KEY_SINGLE)==APP_REDRAW_NONE);
 up_action=APP_READER_KEY_TOUCH;assert(app_book_key_gesture(&ctx,APP_KEY_UP,APP_KEY_SINGLE)==APP_REDRAW_PAGE&&!disabled&&!s_landscape_notice_open);
 s_view=SHELF;unsigned before=volume_reads;ctx.now_ms+=1000;reader_volume_tick(&ctx);assert(volume_reads==before);
 assert(invalidations>=10);
 puts("PASS: actual reader touch toggle prerequisites, failures, page scope, panel recovery, all twelve key bindings, up-key and volume dispatch");
}
'''
with tempfile.TemporaryDirectory(prefix='touch-lock-') as directory:
    folder = Path(directory)
    source, binary = folder / 'test.c', folder / 'test'
    source.write_text(unit)
    subprocess.run(['cc', '-std=gnu11', '-Wall', '-Wextra', '-Werror',
                    '-fsanitize=address,undefined', str(source), '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
