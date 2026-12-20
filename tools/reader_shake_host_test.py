"""中文：使用真实阅读轮询及手势机验证持触屏蔽、抬手恢复与休眠重试。
English: Test held-touch suppression, release recovery and sleep retries with the real tick and gesture engine.
"""
from pathlib import Path
import subprocess
import tempfile
from home_cover_cache_host_test import function

ROOT = Path(__file__).resolve().parents[1]
book = ROOT / 'main/apps/app_book.c'
unit = r'''
#include <assert.h>
#include <stdio.h>
#include "ui_gesture.h"
#include "book_policy.h"
#include "reader_orientation.h"
static reader_orientation_t s_orientation;
static int64_t s_orientation_retry_ms;
static display_orientation_t direction;
static unsigned rotations;
display_orientation_t display_orientation_get(void){return direction;}
static bool reader_orientation_apply(display_orientation_t next){direction=next;++rotations;return true;}
typedef enum {APP_REDRAW_NONE,APP_REDRAW_PAGE,APP_REDRAW_FULL} app_redraw_t;
#include "reader_motion.h"
#define ESP_OK 0
#define BOARD_VOLUME_UP 1
static int64_t s_stats_activity_ms;
static bool sensor_powered=true,sleep_fail,body_visible=true;
enum {READING,SHELF};static int s_view=READING;
static const char *s_text="正文";
typedef struct{bool active;}reader_sweep_t;
static reader_sweep_t s_sweep;
static bool s_sweep_confirm;
static struct {bool open;}s_dictionary_view;
static unsigned sleeps,turns,config_calls;
static bool config_fail;
static sc7a20h_sample_t next_sample;
static bool shake_enabled=true;
static bool app_settings_reader_shake_turn(void){return shake_enabled;}
static bool app_book_reader_body_visible(void){return body_visible;}
static void board_sensor_sleep(void *acc){(void)acc;++sleeps;if(!sleep_fail)sensor_powered=false;}
static bool sc7a20h_powered(void *acc){return acc&&sensor_powered;}
static int sc7a20h_apply_config(void *acc,const sc7a20h_sensor_config_t *cfg){
 assert(acc&&cfg->odr==SC7A20H_ODR_25&&cfg->mode==SC7A20H_MODE_HR&&cfg->axis_mask==SC7A20H_AXIS_XYZ);
 ++config_calls;if(config_fail)return -1;sensor_powered=true;return ESP_OK;
}
static int board_read_volume_keys(uint8_t *keys){*keys=0;return ESP_OK;}
static int board_accel_read(void *acc,sc7a20h_sample_t *sample){(void)acc;*sample=next_sample;return ESP_OK;}
static app_redraw_t turn_page(app_ctx_t *ctx,int dir){(void)ctx;assert(dir==1||dir==-1);++turns;return APP_REDRAW_PAGE;}
'''
unit += f'\n#include "{ROOT / "main/apps/reader_motion.c"}"\n'
unit += function('reader_shake_tick', book) + '\n'
unit += r'''
int main(void){
 ui_gesture_t gesture={0};ui_gesture_event_t event;
 app_touch_t touch={.touched=true,.count=1,.x=200,.y=120};
 app_ctx_t ctx={.touch=&touch,.acc=&gesture};
 for(int pass=0;pass<2;++pass){
  int start=3000+pass*4000;ui_gesture_reset(&gesture);reader_motion_reset_gate();
  touch.touched=true;touch.count=1;turns=0;
  for(int t=start;t<=start+2000;t+=50){
   ctx.now_ms=t;ctx.pressed=t==start;
   if(pass&&t>=start+100)touch.count=2;
   if(ui_gesture_feed(&gesture,&ctx,&event))reader_motion_touch(t);
   next_sample=(sc7a20h_sample_t){.z_mg=-1000,.x_mg=t==start+1500?-600:0};
   reader_shake_tick(&ctx);
  }
  assert(!turns&&touch.touched);
  touch.touched=false;touch.count=0;
  for(int t=start+2050;t<=start+3000;t+=50){
   ctx.now_ms=t;
   next_sample=(sc7a20h_sample_t){.z_mg=-1000,.x_mg=t==start+2250||t==start+2950?-600:0};
   reader_shake_tick(&ctx);
   if(t<start+2600)assert(!turns);
  }
  assert(turns==1);
 }
 body_visible=false;sleep_fail=true;s_motion.sensor_on=true;sleeps=0;
 for(int t=12000;t<=17000;t+=50){ctx.now_ms=t;reader_shake_tick(&ctx);}
 assert(sleeps>=2&&sleeps<=4&&s_motion.sensor_on&&sensor_powered);
 sleep_fail=false;ctx.now_ms=20000;reader_shake_tick(&ctx);assert(!sensor_powered&&!s_motion.sensor_on);
 s_dictionary_view.open=true;ctx.now_ms=23000;reader_shake_tick(&ctx);assert(sensor_powered);
 s_dictionary_view.open=false;ctx.now_ms=26000;reader_shake_tick(&ctx);assert(!sensor_powered);
 puts("PASS: held single/multitouch suppression, release quiet window and recovery, bounded sleep retries");
 // 自动旋转单独开启也负责采样；触摸/词典冻结候选，锁定且晃动关闭后交还传感器。
 // Auto-rotation alone owns sampling; touch/dictionary freeze candidates and disabling both controls returns the sensor.
 shake_enabled=false;body_visible=true;s_orientation.automatic=true;turns=0;touch.touched=false;
 next_sample=(sc7a20h_sample_t){.x_mg=-1000};
 for(int t=27000;t<=27500;t+=50){ctx.now_ms=t;app_redraw_t out=reader_shake_tick(&ctx);assert(out==(t==27500?APP_REDRAW_FULL:APP_REDRAW_NONE));}
 assert(rotations==1&&direction==DISPLAY_ORIENTATION_RIGHT&&s_orientation.locked==direction&&!turns&&sensor_powered);
 next_sample=(sc7a20h_sample_t){.x_mg=1000};touch.touched=true;
 for(int t=28000;t<=29000;t+=50){ctx.now_ms=t;assert(reader_shake_tick(&ctx)==APP_REDRAW_NONE);}
 touch.touched=false;s_dictionary_view.open=true;
 for(int t=30000;t<=31000;t+=50){ctx.now_ms=t;assert(reader_shake_tick(&ctx)==APP_REDRAW_NONE);}
 assert(rotations==1&&!s_orientation.candidate);
 s_dictionary_view.open=false;s_orientation.automatic=false;ctx.now_ms=32000;reader_shake_tick(&ctx);assert(!sensor_powered);
 const int expected[][2]={{-100,200},{200,100},{100,-200},{-200,-100}};
 sc7a20h_sample_t axes={100,200,300};
 for(int d=0;d<4;++d){direction=d;int x,y,z;reader_shake_screen_axes(direction,&axes,&x,&y,&z);assert(x==expected[d][0]&&y==expected[d][1]&&z==300);}
 puts("PASS: auto-only sensor ownership, stable reflow request, touch/dictionary suppression, lock sleep and shake axes in all orientations");
 body_visible=true;shake_enabled=true;reader_motion_after_sleep();
 unsigned calls=config_calls;config_fail=true;ctx.now_ms=34000;
 assert(reader_shake_tick(&ctx)==APP_REDRAW_NONE&&config_calls==calls+1&&!sensor_powered);
 for(int t=34050;t<36000;t+=50){ctx.now_ms=t;reader_shake_tick(&ctx);}
 assert(config_calls==calls+1&&!sensor_powered);
 config_fail=false;ctx.now_ms=36000;reader_shake_tick(&ctx);assert(sensor_powered&&config_calls==calls+2);
 reader_motion_after_sleep();ctx.now_ms=36050;reader_shake_tick(&ctx);assert(sensor_powered&&config_calls==calls+3);
 puts("PASS: wake requests reapply the reading config; failed I2C config backs off for two seconds");
}
'''
with tempfile.TemporaryDirectory(dir=ROOT/'build') as folder:
    path = Path(folder)
    stub = (ROOT/'tools/ui_gesture_stubs/app.h').read_text().replace('bool pressed, released, consumed;', 'bool pressed, released, consumed; void *acc;')
    (path/'app.h').write_text(stub)
    (path/'board_init.h').write_text('#pragma once\n')
    (path/'board_hardware.h').write_text('#pragma once\n')
    (path/'sc7a20h.h').write_text(r'''#pragma once
    typedef void *sc7a20h_handle_t;
    typedef struct { int x_mg,y_mg,z_mg; } sc7a20h_sample_t;
    typedef struct { int odr,fs,mode,osr,dlpf,hpf,axis_mask; } sc7a20h_sensor_config_t;
    enum { SC7A20H_ODR_25=25, SC7A20H_FS_2G=2, SC7A20H_MODE_HR=3, SC7A20H_OSR_OFF=0,
           SC7A20H_DLPF_OFF=0, SC7A20H_HPF_OFF=0, SC7A20H_AXIS_XYZ=7 };
    ''')
    (path/'test.c').write_text(unit)
    subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                    '-I'+str(path), '-I'+str(ROOT/'tools/ui_gesture_stubs'), '-I'+str(ROOT/'main/ui'), '-I'+str(ROOT/'main/book'), '-I'+str(ROOT/'main/apps'),
                    str(path/'test.c'), str(ROOT/'main/ui/ui_gesture.c'), str(ROOT/'main/book/reader_orientation.c'), '-o', str(path/'test')], check=True)
    subprocess.run([str(path/'test')], check=True)
