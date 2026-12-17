#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# 中文：实际密码锁循环和手势，在取消/错误/多指/低内存/深睡时不能返回页面。
# English: Actual auth loop and gestures cannot release the app on cancel/errors/multitouch/OOM/deep sleep.
from pathlib import Path
import subprocess
import tempfile
from home_cover_cache_host_test import function
ROOT=Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as folder:
 p=Path(folder)
 (p/'app.h').write_text((ROOT/'tools/ui_gesture_stubs/app.h').read_text())
 (p/'app_touch.h').write_text((ROOT/'main/app/app_touch.h').read_text())
 (p/'esp_err.h').write_text('#pragma once\ntypedef int esp_err_t;\n#define ESP_ERR_INVALID_ARG 3\n')
 (p/'cst836u.h').write_text('#pragma once\n#include <stdbool.h>\n#include <stdint.h>\n#define CST836U_MAX_POINTS 2\n#define CST836U_RAW_LEN 15\ntypedef struct {bool active;uint8_t id,event;uint16_t x,y;} cst836u_point_t;\ntypedef struct {bool touched;uint8_t count;uint16_t x,y;cst836u_point_t points[2];uint8_t raw[15];} cst836u_touch_t;\nint cst836u_read(void *,cst836u_touch_t *);\n')
 (p/'epdiy.h').write_text((ROOT/'tools/ui_gesture_stubs/epdiy.h').read_text())
 unit=r'''
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <setjmp.h>
#include "ui_pinpad.h"
#include "ui_locale.h"
#include "cst836u.h"
#include "platform/s31_input.h"
#define FRAME_BYTES (684u*1216u/2u)
#define PAD_W 684
#define PAD_H 1216
#define LOW_W 76
#define LOW_H 136
#define RADIUS 72
#define ART_MAGIC UINT32_C(0x50414432)
#define LOCK_SCREEN_CACHE_PARENT "FOLDER"
#define LOCK_ART_PATH LOCK_SCREEN_CACHE_PARENT "/locks/pin-background.bin"
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
#define ESP_OK 0
#define EPD_DRAW_SUCCESS 0
#define MODE_GL16 1
#define MODE_DU 2
#define APP_SLEEP_DEEP 0
#define APP_WAKE_KEY 1
#define APP_LOCK_STYLE_CLOCK 5
#define APP_WAKE_PICKUP 2
#define APP_WAKE_TIMEOUT 3
#define DEVICE_POWER_KEY_NONE 0
#define pdMS_TO_TICKS(x) (x)
typedef void *cst836u_handle_t;typedef void *sc7a20h_handle_t;typedef int esp_err_t;
typedef struct EpdiyHighlevelState {int unused;} EpdiyHighlevelState;
typedef int ble_pt_event_t;typedef int ble_pt_raw_t;
typedef struct {uint32_t magic,rotation,style,checksum;uint64_t wallpaper;} art_header_t;
static const int xs[3]={158,342,526},ys[4]={544,703,862,1021},E0470_WAVEFORM=0,E0470_FOLLOW_WAVEFORM=1;
#define UI_BUILTIN_IMAGE_LOCK 0
static uint8_t framebuffer[FRAME_BYTES];
static uint8_t selected_style;
enum {APP_TICKET_BACKGROUND_TRANSPARENT,APP_TICKET_BACKGROUND_COVER};
static unsigned ticket_background;
static uint64_t calendar_key=0x43414c0100000000;
static uint64_t lock_calendar_key(void){return calendar_key;}
static uint64_t lock_calendar_frame_key(void){return calendar_key;}
static unsigned app_settings_ticket_background(void){return ticket_background;}
static const char *wallpaper="";
static unsigned app_settings_wallpaper_mode(void){return 0;}
static bool rotate_art;
static unsigned art_revision;
static unsigned lock_wallpaper_revision(void){return art_revision;}
uint8_t app_settings_lock_style(void){return selected_style;}
const char *app_settings_wallpaper_path(void){return wallpaper;}
const char *app_settings_bookmark_path(void){return wallpaper;}

static unsigned clock_draws,clock_presented,pad_backgrounds,original_allocs;
static unsigned stage,idx,waits,verified,ready,held,pushes,fulls,wiped,stops,entries,settles;
static bool enabled_storage=true,valid_storage=true,low_memory,boot_scenario,display_failure;
static uint64_t now;
static int power_pending;
static struct {int x,y,count,error;} samples[128];static unsigned sample_count;
static void add(int x,int y,int count,int error){samples[sample_count++]=(typeof(samples[0])){x,y,count,error};}
static void tap(int x,int y){add(x,y,1,0);add(x,y,0,0);}
static void display_orientation_touch(uint16_t *x,uint16_t *y){(void)x;(void)y; }
static void correct(void){tap(158,862);tap(526,544);tap(526,862);tap(158,544);}
void lock_pin_wipe(void *bytes,unsigned n){volatile uint8_t *p=bytes;while(n--)*p++=0;++wiped;}
static bool lock_pin_available(void){return valid_storage;}
static bool lock_pin_enabled(void){return valid_storage&&enabled_storage;}
static bool lock_pin_verify(const char pin[5]){++verified;return valid_storage&&!strcmp(pin,"7391");}
static uint8_t *epd_hl_get_framebuffer(EpdiyHighlevelState *h){(void)h;return framebuffer;}
enum EpdRotation epd_get_rotation(void){return 1;}
static void epd_poweron(void){}
static void epd_poweroff(void){}
static bool ui_builtin_image_draw(uint8_t *fb,int image){assert(image==UI_BUILTIN_IMAGE_LOCK);memset(fb,224,FRAME_BYTES);return true;}
static size_t heap_caps_get_free_size(int caps){(void)caps;return low_memory?1024*1024:8*1024*1024;}
static void *heap_caps_malloc(size_t n,int caps){(void)caps;++original_allocs;return malloc(n);}
static bool lock_clock_draw(uint8_t *fb){++clock_draws;memset(fb,(uint8_t)(0x30+clock_draws),FRAME_BYTES);return true;}
static void lock_clock_presented(bool success){assert(success);++clock_presented;}
static void app_lock_wait_key_idle(int ms){(void)ms;}
static int app_lock_sleep_wait(EpdiyHighlevelState *hl,void *acc){assert(hl);(void)acc;
 if(rotate_art){++art_revision;assert(framebuffer[0]==0x37+waits);memset(framebuffer,0x38+waits,FRAME_BYTES);}
 ++waits;return waits%2?APP_WAKE_KEY:APP_WAKE_PICKUP;}
static int64_t esp_timer_get_time(void){return now*1000;}
static int device_power_poll(void){return 0;}
static int device_power_take_key_action(void *releases){(void)releases;int action=power_pending;power_pending=0;return action;}
static void device_power_drain_events(void){}
static int ble_pt_stop_for_sleep(int ms){assert(ms==2000);++stops;return 0;}
static bool ble_pt_pop_key(ble_pt_event_t *e){(void)e;return false;}
static bool ble_pt_pop_raw(ble_pt_raw_t *e){(void)e;return false;}
static void pico_boot_ready(void){++ready;}
static void pico_boot_hold_resume(void){++held;}
int cst836u_read(void *tp,cst836u_touch_t *t){(void)tp;if(idx>=sample_count){*t=(cst836u_touch_t){0};return 0;}typeof(samples[0]) s=samples[idx++];*t=(cst836u_touch_t){.touched=s.count!=0,.count=s.count,.x=s.x,.y=s.y};if(s.error<-1){power_pending=-s.error;return ESP_OK;}return s.error;}
static void vTaskDelay(int ms){now+=ms;assert(now<35000||!valid_storage);}
static void ui_pinpad_begin(ui_pinpad_t *p,const uint8_t *fb,const char *title){(void)fb;ui_pinpad_end(p);ui_pinpad_reset(p,title,"");if(selected_style==5){++pad_backgrounds;assert(fb[0]==(uint8_t)(0x30+clock_draws));}if(!low_memory)p->background=malloc(1);}
static void ui_pinpad_paint_input(uint8_t *f,const ui_pinpad_t *p){(void)p;f[0]=0xaa;}
static void ui_pinpad_paint(uint8_t *fb,const ui_pinpad_t *p,EpdRect area){(void)p;if(area.y==470)++settles;if(area.y==0&&area.height==1216)++entries;fb[0]=0xaa;}

enum EpdDrawError {EPD_GOOD=0,EPD_BAD=1};
static enum EpdDrawError update_display_area_diff_with(void *h,const int *w,int m,EpdRect a){(void)h;(void)w;(void)a;assert(m==MODE_GL16||m==MODE_DU);++pushes;return display_failure?EPD_BAD:EPD_GOOD;}
static enum EpdDrawError update_display_full(void *h){(void)h;++fulls;return EPD_GOOD;}
static void guard_draw_result(void *h,enum EpdDrawError result){(void)h;(void)result;}
#include "display_refresh.h"
enum EpdDrawError display_refresh_area(EpdiyHighlevelState *h, display_refresh_intent_t intent, EpdRect a, unsigned flags) {
    assert(flags==DISPLAY_REFRESH_DEFAULT);
    assert(intent==DISPLAY_REFRESH_DETAIL||intent==DISPLAY_REFRESH_FEEDBACK);
    return update_display_area_diff_with(h, intent==DISPLAY_REFRESH_DETAIL?&E0470_WAVEFORM:&E0470_FOLLOW_WAVEFORM,
                                         intent==DISPLAY_REFRESH_DETAIL?MODE_GL16:MODE_DU,a);
}
'''.replace('FOLDER',str(p))
 # Declarations precede the backdrop stub; state/hit logic comes from the production pad.
 unit=unit.replace('static void ui_pinpad_paint_input(', 'void ui_pinpad_paint_input(').replace('static void ui_pinpad_begin(', 'void ui_pinpad_begin(').replace('static void ui_pinpad_paint(', 'void ui_pinpad_paint(')
 for n in ('ui_pinpad_full','ui_pinpad_entry_area','ui_pinpad_end','ui_pinpad_reset','key_rect','joined','hit_test','ui_pinpad_handle'):
  unit+=function(n,ROOT/'main/ui/ui_pinpad.c')+'\n'
 for n in ('checksum','wallpaper_key','lock_screen_restore','lock_screen_save','restore_art','present','present_input','lock_screen_authenticate'):
  unit+=function(n,ROOT/'main/lock/lock_screen.c')+'\n'
 unit+=r'''
static void start(void){clock_draws=clock_presented=pad_backgrounds=original_allocs=0;idx=sample_count=waits=verified=ready=held=pushes=fulls=entries=settles=0;now=0;power_pending=0;memset(framebuffer,0x37,sizeof(framebuffer));add(0,0,0,0);}
int main(void){
 EpdiyHighlevelState hl={0};
 // 未开启和读取失败均不绘制密码、等待触摸或停蓝牙；读取恢复后已设密码正常验证。
 // Disabled/unreadable settings neither paint a PIN nor wait/stop BLE; a recovered enabled PIN requires verification.
 start();enabled_storage=false;
 lock_screen_authenticate(&hl,(void*)1,(void*)2,true);assert(!verified&&!entries&&!pushes&&!waits&&!ready&&!held);
 start();enabled_storage=true;valid_storage=false;
 lock_screen_authenticate(&hl,(void*)1,(void*)2,true);assert(!verified&&!entries&&!pushes&&!waits&&!ready&&!held);
 start();valid_storage=true;correct();lock_screen_authenticate(&hl,(void*)1,(void*)2,true);assert(verified==1&&entries==1);
 // Wrong PIN, cancel, pickup, physical touch buttons, multitouch and read errors, then valid PIN.
 start();for(int i=0;i<4;++i)tap(342,1021);tap(144,1132);add(0,0,0,0);
 tap(342,1350);add(158,544,1,0);add(158,544,2,0);add(158,544,0,0);
 add(158,544,1,0);add(158,544,0,-1);add(0,0,0,0);correct();
 lock_screen_authenticate(&hl,(void*)1,(void*)2,false);assert(verified==2&&waits==2&&!ready&&!held&&wiped>2&&entries==2&&!settles);
 // Cold boot authenticates immediately and marks startup ready while retaining resume.
 start();correct();lock_screen_authenticate(&hl,(void*)1,(void*)2,true);assert(verified==1&&!waits&&ready==1&&held==1&&entries==1&&!settles);
 // PMU short/long actions only return to the locked art, then demand authentication again.
 for(int action=2;action<=3;++action){start();add(0,0,0,-action);for(int i=0;i<10;++i)add(0,0,0,0);correct();lock_screen_authenticate(&hl,(void*)1,(void*)2,true);assert(verified==1&&waits==1);}
 // Low-memory/cache fallback and display errors still demand the correct credential.
 start();low_memory=display_failure=true;correct();lock_screen_authenticate(&hl,(void*)1,(void*)2,true);assert(verified==1&&fulls>0);low_memory=display_failure=false;
 start();low_memory=true;correct();lock_screen_authenticate(&hl,(void*)1,(void*)2,false);assert(verified==1&&waits==1&&entries==1&&!settles);low_memory=false;
 // 单次密码入场失败重建同一画面；不能绕过验证。
 // A failed single entry rebuilds the protected PIN screen; verification remains mandatory.
 start();display_failure=true;correct();lock_screen_authenticate(&hl,(void*)1,(void*)2,false);assert(verified==1&&entries==1&&!settles&&fulls>0);display_failure=false;
 // 取消不返回主循环：回到待机画面等再次输入，只有正确密码才放行；空样本让重入的排水阶段先结束。
 // Cancel returns to the waiting pad instead of the app loop; only the correct PIN releases. The blank sample ends the re-entry drain first.
 start();tap(144,1132);add(0,0,0,0);correct();lock_screen_authenticate(&hl,(void*)1,(void*)2,true);assert(verified==1&&waits==1);
 // 按用户选择，持续不可读状态直接返回，不显示虚假的四位密码。
 // User-selected unreadable storage returns immediately without a spurious four-digit prompt.
 start();correct();valid_storage=false;lock_screen_authenticate(&hl,(void*)1,(void*)2,true);assert(!verified&&!entries&&!waits&&!pushes);valid_storage=true; uint8_t *f=malloc(FRAME_BYTES);assert(lock_screen_restore(f));
 // 旧拼贴缓存不能跨样式进入票根或壁纸。/ Collage art must not cross into ticket or wallpaper mode.
 for(unsigned saved=0;saved<5;++saved){
  selected_style=saved;lock_screen_save(framebuffer);
  for(unsigned current=0;current<5;++current){selected_style=current;memset(f,0xee,FRAME_BYTES);assert(lock_screen_restore(f)==(current==saved));if(current!=saved)assert(f[0]==0xee);}
 }
 selected_style=4;lock_screen_save(framebuffer);assert(lock_screen_restore(f));
 ++calendar_key;memset(f,0xee,FRAME_BYTES);assert(!lock_screen_restore(f)&&f[0]==0xee);
 ++calendar_key;assert(!lock_screen_restore(f));
 lock_screen_save(framebuffer);assert(lock_screen_restore(f));
 selected_style=2;lock_screen_save(framebuffer);assert(lock_screen_restore(f));
 selected_style=0;memset(f,0xee,FRAME_BYTES);assert(!lock_screen_restore(f)&&f[0]==0xee);
 // 旧票根缓存的身份为零，升级后重画透明票根，不读取旧封面像素。
 // Legacy tickets have a zero art identity; redraw the transparent ticket without reading the old cover pixels.
 lock_screen_save(framebuffer);assert(lock_screen_restore(f));
 FILE *opaque=fopen(LOCK_ART_PATH,"r+b");assert(opaque);art_header_t opaque_header;
 assert(fread(&opaque_header,1,sizeof(opaque_header),opaque)==sizeof(opaque_header));
 opaque_header.wallpaper=0;rewind(opaque);
 assert(fwrite(&opaque_header,1,sizeof(opaque_header),opaque)==sizeof(opaque_header)&&fclose(opaque)==0);
 memset(f,0xee,FRAME_BYTES);assert(!lock_screen_restore(f));
 for(unsigned at=0;at<FRAME_BYTES;++at)assert(f[at]==0xee);
 lock_screen_save(framebuffer);assert(lock_screen_restore(f));
 for(unsigned background=0;background<2;++background){
  selected_style=0;ticket_background=background;lock_screen_save(framebuffer);assert(lock_screen_restore(f));
  ticket_background=1-background;memset(f,0xee,FRAME_BYTES);assert(!lock_screen_restore(f));
  for(unsigned at=0;at<FRAME_BYTES;++at)assert(f[at]==0xee);
  ticket_background=background;assert(lock_screen_restore(f));
 }
 ticket_background=0;
 selected_style=1;assert(!lock_screen_restore(f));
 wallpaper=LOCK_SCREEN_CACHE_PARENT "/a.jpg";lock_screen_save(framebuffer);assert(lock_screen_restore(f));
 // 壁纸初版色调的PIN背景不能被复用。 / Reject the first-tone PIN background for the same wallpaper.
 uint64_t old_key=UINT64_C(14695981039346656037);
 for(const char *p=wallpaper;*p;++p)old_key=(old_key^(uint8_t)*p)*UINT64_C(1099511628211);
 old_key=(old_key^app_settings_wallpaper_mode())*UINT64_C(1099511628211);
 old_key=(old_key^UINT64_C(0x57414c4c544f4e45))*UINT64_C(1099511628211);
 FILE *pre_tone=fopen(LOCK_ART_PATH,"r+b");assert(pre_tone);
 art_header_t old_art;assert(fread(&old_art,1,sizeof(old_art),pre_tone)==sizeof(old_art));old_art.wallpaper=old_key;
 assert(!fseek(pre_tone,0,SEEK_SET)&&fwrite(&old_art,1,sizeof(old_art),pre_tone)==sizeof(old_art)&&!fclose(pre_tone));
 memset(f,0xee,FRAME_BYTES);assert(!lock_screen_restore(f)&&f[0]==0xee);
 lock_screen_save(framebuffer);assert(lock_screen_restore(f));
 // 透明书封调色前的PIN背景不能被复用。 / Reject pre-tone PIN backgrounds for transparent covers.
 selected_style=3;lock_screen_save(framebuffer);assert(lock_screen_restore(f));
 uint64_t old_cover_key=UINT64_C(14695981039346656037);
 for(const char *p=app_settings_bookmark_path();*p;++p)old_cover_key=(old_cover_key^(uint8_t)*p)*UINT64_C(1099511628211);
 FILE *pre_cover=fopen(LOCK_ART_PATH,"r+b");assert(pre_cover);
 art_header_t old_cover_art;assert(fread(&old_cover_art,1,sizeof(old_cover_art),pre_cover)==sizeof(old_cover_art));old_cover_art.wallpaper=old_cover_key;
 assert(!fseek(pre_cover,0,SEEK_SET)&&fwrite(&old_cover_art,1,sizeof(old_cover_art),pre_cover)==sizeof(old_cover_art)&&!fclose(pre_cover));
 memset(f,0xee,FRAME_BYTES);assert(!lock_screen_restore(f)&&f[0]==0xee);
 lock_screen_save(framebuffer);assert(lock_screen_restore(f));
 selected_style=1;
 wallpaper=LOCK_SCREEN_CACHE_PARENT "/b.jpg";memset(f,0xee,FRAME_BYTES);assert(!lock_screen_restore(f)&&f[0]==0xee);
 lock_screen_save(framebuffer);assert(lock_screen_restore(f));
 FILE *image=fopen(wallpaper,"wb");assert(image);assert(fputs("new image",image)>=0&&fclose(image)==0);
 assert(!lock_screen_restore(f));lock_screen_save(framebuffer);assert(lock_screen_restore(f));
 image=fopen(wallpaper,"ab");assert(image);assert(fputc(1,image)!=EOF&&fclose(image)==0);assert(!lock_screen_restore(f));
 assert(remove(wallpaper)==0);lock_screen_save(framebuffer);assert(lock_screen_restore(f));
 assert(!lock_screen_restore(NULL));
 // 旧版缓存必须重绘当前样式，旋转不符也不能复用。/ Old cache versions and mismatched rotations require current-style redraw.
 FILE *old=fopen(LOCK_ART_PATH,"wb");assert(old);uint32_t legacy[3]={UINT32_C(0x50414431),1,checksum(framebuffer)};
 assert(fwrite(legacy,1,sizeof(legacy),old)==sizeof(legacy)&&fwrite(framebuffer,1,FRAME_BYTES,old)==FRAME_BYTES&&fclose(old)==0);
 assert(!lock_screen_restore(f));
 selected_style=0;lock_screen_save(framebuffer);FILE *rotated=fopen(LOCK_ART_PATH,"r+b");assert(rotated);
 uint32_t rotation=2;assert(fseek(rotated,4,SEEK_SET)==0&&fwrite(&rotation,1,sizeof(rotation),rotated)==sizeof(rotation)&&fclose(rotated)==0);assert(!lock_screen_restore(f));
 selected_style=0;lock_screen_save(framebuffer);assert(lock_screen_restore(f));FILE *bad=fopen(LOCK_ART_PATH,"r+b");assert(bad);fputc(0,bad);fclose(bad);assert(!lock_screen_restore(f));free(f);
 // Clock never writes/loads stale disk frames and needs no extra original-frame allocation.
 selected_style=5;assert(!lock_screen_restore(framebuffer)&&!lock_screen_save(framebuffer));
 for(unsigned boot=0;boot<2;++boot)for(unsigned oom=0;oom<2;++oom){
  start();low_memory=oom;lock_clock_draw(framebuffer);tap(144,1132);add(0,0,0,0);correct();
  lock_screen_authenticate(&hl,(void*)1,(void*)2,boot);
  assert(verified==1&&waits==(boot?1u:2u)&&!original_allocs);
  assert(clock_presented==waits&&pad_backgrounds==1+waits&&clock_draws==1+2*waits);
 }
 selected_style=1;rotate_art=true;
 for(int oom=0;oom<2;++oom){
  low_memory=oom;start();tap(144,1132);add(0,0,0,0);correct();
  lock_screen_authenticate(&hl,(void*)1,(void*)2,false);
  assert(verified==1&&waits==2&&lock_screen_restore(framebuffer)&&framebuffer[0]==0x39);
 }
 rotate_art=false;low_memory=false;selected_style=0;
 assert(stops>=5);puts("PASS: actual exclusive auth loop blocks wrong/cancel/touch keys/pickup/multitouch/read faults; cold boot holds resume; OOM/display errors fail closed; cancel waits again and only the correct PIN releases; read faults follow the nonblocking policy; normal PIN and cached-art validation retained");
}
'''
 (p/'test.c').write_text(unit)
 subprocess.run(['cc','-std=gnu11','-Wall','-Wextra','-Werror','-Wno-unused-variable','-fsanitize=address,undefined','-I'+str(p),'-I'+str(ROOT/'main/ui'),'-I'+str(ROOT/'main/font'),'-I'+str(ROOT/'main'), "-I" + str(ROOT / "main/boot"), "-I" + str(ROOT / "main/display"), "-I" + str(ROOT / "main/lock"), "-I" + str(ROOT / "main/power"), "-I" + str(ROOT / "main/settings"),str(p/'test.c'),str(ROOT/'main/ui/ui_gesture.c'),str(ROOT/'main/platform/s31_input.c'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
