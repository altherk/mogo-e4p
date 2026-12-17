#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# 中文：实际锁屏入口按当前样式绘图；自动/手动、立即断电与密码缓存回退不改选择。
# English: Actual sleep entries honor the selected artwork for auto/manual locks, immediate power-off and PIN cache fallback.
from pathlib import Path
import subprocess
import tempfile
from home_cover_cache_host_test import function
ROOT = Path(__file__).resolve().parents[1]
unit = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#define UI_LOCK_WIDTH 684
#define UI_LOCK_HEIGHT 1216
#define FRAME_BYTES (684u*1216u/2u)
enum EpdDrawError {EPD_DRAW_SUCCESS=0,EPD_DRAW_FAULT=1};
#define APP_WAKE_KEY 1
#define APP_LOCK_STYLE_CLOCK 5
#define APP_SLEEP_DEEP 1
#define APP_SLEEP_OFF 2
#define APP_LOCK_IGNORE_BOOT_MS 2000
#define ESP_ERR_NOT_FINISHED 1
#define ESP_OK 0
// 日志桩必须消费参数，否则被测函数里的计时变量会被判成只写不用。
// The log stub must consume its arguments or the timing locals inside the tested function read as set-but-unused.
static const char *TAG = "sleep";
static void log_sink(const char *fmt, ...) { (void)fmt; }
#define ESP_LOGI(...) log_sink(__VA_ARGS__)
#define ESP_LOGW(...) log_sink(__VA_ARGS__)
#define pdMS_TO_TICKS(x) (x)
typedef struct {int x,y,width,height;} EpdRect;
typedef struct {int unused;} EpdiyHighlevelState;
typedef struct {bool mounted;} board_sd_info_t;
typedef struct {bool active;} app_lock_font_t;
typedef void *sc7a20h_handle_t;typedef void *cst836u_handle_t;
typedef int app_wake_source_t;
typedef int esp_err_t;
#define UI_BUILTIN_IMAGE_LOCK 0
static uint8_t pixels[FRAME_BYTES],panel[FRAME_BYTES],style,current_background=0x32;
static bool off_attempted;static unsigned off_presents;
static bool frame_ready, s_lock_feedback_visible, feedback_seen, final_ok=true;
static unsigned full_presents, entry_clears, wake_clears;
enum { LOCK_STYLES=7, APP_LOCK_STYLE_BOOK_COVER=6 };
static unsigned draws[LOCK_STYLES],fallback,presents,auths,font_begin,font_end,pause,resume,clear_resume;
static unsigned lock_commits,lock_cancels,live_clears;
static bool panel_off;
static unsigned cellular_pause,cellular_resume;
static bool cellular_ok=true;
static bool pin,draw_ok=true,transfer_ok=true,reader,boot_cache,cache_ok,deep_fail;
static bool key_sampling=true;
static unsigned key_consumes;
static bool device_power_key_sampler_enable(bool enabled){bool previous=key_sampling;key_sampling=enabled;return previous;}
static unsigned cached_style;
static jmp_buf deep;
static const char *app_settings_wallpaper_path(void){return "/sdcard/wallpaper.jpg";}
static unsigned app_settings_wallpaper_mode(void){return 0;}
#define APP_WALLPAPER_MODE_FIT 1
#define UI_WALLPAPER_MODE_CROP 0
#define UI_WALLPAPER_MODE_FIT 1
static uint8_t app_settings_lock_style(void){return style;}
static bool cover_crop, cover_draw_crop;
static bool app_settings_lock_cover_crop(void){return cover_crop;}
enum {APP_TICKET_BACKGROUND_TRANSPARENT,APP_TICKET_BACKGROUND_COVER};
static unsigned ticket_background;
static unsigned app_settings_ticket_background(void){return ticket_background;}
static bool overlay(void){return (style==0&&!ticket_background)||style==3;}
static bool lock_pin_enabled(void){return pin;}
static bool draw(unsigned chosen,uint8_t *fb){assert((boot_cache||!key_sampling)&&chosen==style&&panel[0]==(feedback_seen?0xff:current_background));if(overlay())assert(fb[0]==(boot_cache||off_attempted?0xff:current_background));else if(!boot_cache||chosen==0)assert(fb[0]==0xff);++draws[chosen];uint8_t page=fb[1];memset(fb,0x10+chosen,FRAME_BYTES);if(overlay())fb[1]=page;frame_ready=draw_ok;return draw_ok;}
static bool ui_wallpaper_prepare_lock_mode(uint8_t *fb,const char *path,int mode){assert(!strcmp(path,app_settings_wallpaper_path()));assert(mode==UI_WALLPAPER_MODE_CROP);return draw(1,fb);}
typedef struct {int mode;} host_rotation_t;
static host_rotation_t rotation;
static unsigned prepared_rotation, committed_rotation;
static host_rotation_t app_settings_rotation(void){return rotation;}
static bool lock_wallpaper_prepare(uint8_t *fb){++prepared_rotation;return draw(1,fb);}
static void lock_wallpaper_presented(void){assert(panel_off&&presents==1);++committed_rotation;}
static unsigned wallpaper_cache_commits;
static void ui_wallpaper_cache_commit(const uint8_t *fb){assert(style==1&&draw_ok&&presents==1&&fb==pixels&&!memcmp(panel,pixels,FRAME_BYTES));++wallpaper_cache_commits;}
static bool book_ticket_draw(uint8_t *fb,bool background){assert(background==reader);return draw(0,fb);}
static const char *app_settings_bookmark_path(void){return "/sdcard/overlay.png";}
#define APP_BOOKMARK_MODE_CROP 0
#define APP_BOOKMARK_MODE_FIT 1
static unsigned bookmark_mode;
static unsigned app_settings_bookmark_mode(void){return bookmark_mode;}
static bool book_lock_bookmark_draw_mode(uint8_t *fb,const char *p,bool crop_to_fill){
 assert(!strcmp(p,app_settings_bookmark_path()));assert(crop_to_fill==(bookmark_mode==APP_BOOKMARK_MODE_CROP));return draw(3,fb);
}
static bool lock_calendar_draw(uint8_t *fb){return draw(4,fb);}
static bool lock_clock_draw(uint8_t *fb){return draw(5,fb);}
static bool book_lock_cover_draw(uint8_t *fb,bool crop){cover_draw_crop=crop;return draw(APP_LOCK_STYLE_BOOK_COVER,fb);}
static void lock_clock_presented(bool success){assert(style==5&&success);}
static bool book_lock_collage_draw(uint8_t *fb){return draw(2,fb);}
static bool book_lock_collage_prepare(uint8_t *fb){return draw(2,fb);}
static unsigned single_clear_presents, standard_presents;
static bool prefer_fast, history_valid;
static bool app_settings_wallpaper_fast(bool shutdown,uint8_t id){
 assert(!shutdown&&id==style);
 return prefer_fast||id==2||id==3||(id==0&&!ticket_background);
}
static enum EpdDrawError update_display_full_clean_once_if_needed(EpdiyHighlevelState *h){
 (void)h;++full_presents;
 assert(style==2&&feedback_seen&&!s_lock_feedback_visible&&panel[0]==255&&panel[1]==0);
 if(!history_valid)++entry_clears;
 if(!final_ok){panel[0]=0x77;return EPD_DRAW_FAULT;}
 memcpy(panel,pixels,FRAME_BYTES);++presents;return EPD_DRAW_SUCCESS;
}
static void book_lock_collage_cache_commit(const uint8_t *fb){assert(style==2&&draw_ok&&presents==1&&fb==pixels&&!memcmp(panel,pixels,FRAME_BYTES));}
static bool ui_builtin_image_draw(uint8_t *fb,int art){assert(art==UI_BUILTIN_IMAGE_LOCK&&panel[0]==(feedback_seen?255:0x32));++fallback;memset(fb,0xfe,FRAME_BYTES);frame_ready=true;return true;}
static uint8_t *epd_hl_get_framebuffer(EpdiyHighlevelState *h){(void)h;return pixels;}
static void epd_poweron(void){panel_off=false;}
static void epd_poweroff(void){panel_off=true;}
static void book_ticket_set_live(const void *live){assert(!live);++live_clears;}
static void app_lifecycle_commit_lock(void){assert(panel_off&&(presents==1||off_presents==1||(!final_ok&&full_presents==1))&&!wake_clears);++lock_commits;}
static void app_lifecycle_cancel_lock(void){assert(!presents&&!off_presents);++lock_cancels;}
// 唤醒清白只处理未能落屏的锁屏帧，不能算成锁屏出图。
// A wake clear handles only a failed lock draw and is not part of presenting lock art.
static void epd_clear(void){assert(frame_ready&&lock_commits==1&&!final_ok);++wake_clears;memset(panel,255,FRAME_BYTES);}
static void epd_hl_set_all_white(void *h){(void)h;memset(pixels,255,FRAME_BYTES);}
static enum EpdDrawError draw_cleared(EpdiyHighlevelState *h,unsigned cycles){
 assert(h&&frame_ready&&panel[0]==current_background&&!entry_clears&&!single_clear_presents&&!full_presents);
 // 清的是面板，不是已完成的前缓冲；读图失败也不得换回三轮清屏。
 // Clear the panel, not the prepared front buffer; an image load failure must not restore three clears.
 const uint8_t first=draw_ok?0x10+style:0xfe;
 const uint8_t second=draw_ok&&overlay()?(off_attempted?255:current_background):first;
 assert(pixels[0]==first&&pixels[1]==second);
 if(cycles==1)++single_clear_presents;else ++standard_presents;
 entry_clears+=cycles;memset(panel,255,FRAME_BYTES);
 assert(pixels[0]==first&&pixels[1]==second);
 memcpy(panel,pixels,FRAME_BYTES);++presents;return EPD_DRAW_SUCCESS;
}
static enum EpdDrawError update_display_full_clean_once(EpdiyHighlevelState *h){return draw_cleared(h,1);}
static enum EpdDrawError update_display_full_clean(EpdiyHighlevelState *h){return draw_cleared(h,3);}
static void app_font_begin_lock(app_lock_font_t *s){assert(panel[0]==(feedback_seen?0xff:current_background));s->active=true;++font_begin;}
static void app_font_end_lock(app_lock_font_t *s){assert(s->active);++font_end;}
static bool theme_idle = true, weather_idle = true;
static bool theme_bg_quiesce(unsigned timeout_ms){assert(timeout_ms==2000);return theme_idle;}
static bool weather_bg_quiesce(unsigned timeout_ms){assert(timeout_ms==2000&&theme_idle);return weather_idle;}
static bool network_service_pause_for_sleep(void){
    ++pause;
    if (!transfer_ok) return false;
    assert(!resume && !presents); ++cellular_pause;
    if (!cellular_ok) ++resume;
    return cellular_ok;
}
static void network_service_resume_after_sleep(void){assert(cellular_pause==1&&!resume);++resume;++cellular_resume;}
static void pico_boot_clear_resume(void){++clear_resume;}
static bool calibration_locked;
static void device_power_batt_calibration_lock(bool locked){assert(locked!=calibration_locked);calibration_locked=locked;}
static void app_lock_wait_key_idle(int ms){assert(ms==800);}
static app_wake_source_t app_light_sleep_wait(void *acc){(void)acc;assert(!key_sampling&&calibration_locked&&panel_off&&lock_commits>=1);return APP_WAKE_KEY;}
static app_wake_source_t app_lock_sleep_wait(EpdiyHighlevelState *hl,void *acc){assert(hl);return app_light_sleep_wait(acc);}
static bool app_shutdown_present(EpdiyHighlevelState *hl){assert(hl);off_attempted=true;++off_presents;return true;}
static int app_enter_host_sleep(int mode){assert(mode==APP_SLEEP_OFF&&off_presents==1&&panel_off&&lock_commits==1);if(deep_fail)return -1;longjmp(deep,1);}
static void device_power_drain_events(void){}
static void device_power_consume_key_press(void){assert(!key_sampling);++key_consumes;}
// 后台对时取消只验证被调用，本测试不桥接对时状态机。/ Cancelling background sync is only counted as called; this test does not bridge its state machine.
static unsigned time_cancels;
static void pico_ota_auto_cancel(void){}
static void app_weather_cancel_join(void){}
static void app_time_service_cancel(void){++time_cancels;}
static int64_t esp_timer_get_time(void){return 2000000;}
static bool lock_screen_restore(uint8_t *fb){if(style==APP_LOCK_STYLE_CLOCK||!cache_ok||cached_style!=style)return false;memset(fb,0x10+style,FRAME_BYTES);return true;}
static void lock_screen_authenticate(void *h,void *tp,void *acc,bool boot){assert(calibration_locked&&(boot||lock_commits>=1));(void)h;assert(tp==(void*)2&&acc==(void*)1);assert(pin);assert(boot==boot_cache);assert(pixels[0]==(draw_ok?0x10+style:0xfe));++auths;}
static int board_sd_get_info(board_sd_info_t *i){i->mounted=true;return 0;}
static void vTaskDelay(int ms){(void)ms;}
static int epd_width(void){return 684;}
static int epd_height(void){return 1216;}
'''
unit += function('app_lifecycle_pause_for_lock', ROOT/'main/app/app_lifecycle.c') + '\n'
for name in ('draw_wallpaper', 'enter_lock_and_sleep', 'app_lock_boot_gate'):
    unit += function(name, ROOT/'main/power/sleep.c') + '\n'
unit += r'''
static void reset(void){
 calibration_locked=false;off_attempted=false;off_presents=0;key_sampling=true;key_consumes=0;current_background=0x32;bookmark_mode=APP_BOOKMARK_MODE_FIT;memset(draws,0,sizeof(draws));fallback=presents=auths=font_begin=font_end=pause=resume=clear_resume=0;lock_commits=lock_cancels=live_clears=0;panel_off=false;cellular_pause=cellular_resume=0;cellular_ok=true;memset(pixels,0x32,FRAME_BYTES);memset(panel,0x32,FRAME_BYTES);frame_ready=s_lock_feedback_visible=feedback_seen=false;history_valid=prefer_fast=true;wallpaper_cache_commits=single_clear_presents=standard_presents=full_presents=entry_clears=wake_clears=0;final_ok=true;draw_ok=transfer_ok=true;deep_fail=false;reader=boot_cache=cache_ok=false;}
int main(void){
 EpdiyHighlevelState hl={0};int64_t ignore=0;
 rotation.mode=1;
 reset();style=1;pin=true;enter_lock_and_sleep(&hl,NULL,(void*)1,(void*)2,false,true);
 assert(auths==1&&prepared_rotation==1&&committed_rotation==1);
 reset();style=1;pin=false;draw_ok=false;enter_lock_and_sleep(&hl,NULL,(void*)1,(void*)2,false,true);
 assert(fallback==1&&prepared_rotation==2&&committed_rotation==1);
 rotation.mode=0;
 // 两种来源的阅读背景只影响票根内容，不决定样式。/ Reader provenance affects ticket content, never the style.
 for(ticket_background=0;ticket_background<2;++ticket_background)for(unsigned s=0;s<LOCK_STYLES;++s)for(unsigned password=0;password<2;++password)for(unsigned body=0;body<2;++body)for(unsigned fast=0;fast<2;++fast){
  reset();style=s;pin=password;reader=body;cover_crop=body;prefer_fast=fast;
  enter_lock_and_sleep(&hl,&ignore,(void*)1,(void*)2,reader,true);
  assert(draws[s]==1&&draws[(s+1)%LOCK_STYLES]==0&&draws[(s+2)%LOCK_STYLES]==0&&!fallback&&presents==1);
  // 未显示圆锁时，拼贴和两种透明叠加都固定清屏一次，封面票根遵循用户选择。
  // Without a badge, collages and both overlays always clear once; cover tickets honor the preference.
  const bool quick=fast||s==2||overlay();
  assert(entry_clears==(quick?1u:3u)&&single_clear_presents==quick);
  assert(standard_presents==!quick&&!full_presents&&!wake_clears);
  assert(wallpaper_cache_commits==(s==1));
  if(s==APP_LOCK_STYLE_BOOK_COVER)assert(cover_draw_crop==cover_crop);
  assert(auths==password&&pause==1&&resume==1&&clear_resume==1&&lock_commits==1&&!lock_cancels&&ignore==4000&&!calibration_locked);
  assert(cellular_pause==1&&cellular_resume==1);
  assert(key_sampling&&key_consumes==1);
  assert(font_begin==(s==0||s==2||s==4||s==5||s==APP_LOCK_STYLE_BOOK_COVER||password)&&font_end==font_begin&&app_settings_lock_style()==s);
 }
 ticket_background=0;
 // 票根和透明书封都保留首页/书架/设置/阅读当前帧，不重排正文。
 // Tickets and transparent covers preserve the actual Home/shelf/settings/reader frame without reflow.
 for(unsigned s=0;s<=3;s+=3)for(unsigned screen=0;screen<4;++screen)for(unsigned crop=0;crop<2;++crop){
  reset();style=s;pin=false;current_background=0x21+screen*17;
  bookmark_mode=crop?APP_BOOKMARK_MODE_CROP:APP_BOOKMARK_MODE_FIT;
  memset(pixels,current_background,FRAME_BYTES);memset(panel,current_background,FRAME_BYTES);
  enter_lock_and_sleep(&hl,&ignore,(void*)1,(void*)2,false,true);
  assert(draws[s]==1&&presents==1&&!fallback&&entry_clears==1);
  assert(single_clear_presents==1&&!full_presents);
  assert(panel[0]==0x10+s&&panel[1]==current_background);
 }
 reset();style=0;pin=false;history_valid=false;
 enter_lock_and_sleep(&hl,&ignore,(void*)1,(void*)2,false,true);
 assert(single_clear_presents==1&&!full_presents&&entry_clears==1&&presents==1&&!fallback);
 // 圆锁历史成功才提交拼贴缓存；失败时等待正常唤醒恢复，不在出图中重试。/ Cache only after a successful badge-based draw; on error wait for wake recovery without an inline retry.
 for(unsigned success=0;success<2;++success)for(unsigned password=0;password<2;++password){reset();style=2;pin=password;final_ok=success;s_lock_feedback_visible=feedback_seen=true;memset(panel,255,FRAME_BYTES);panel[1]=0;enter_lock_and_sleep(&hl,NULL,(void*)1,(void*)2,false,true);assert(full_presents==1&&presents==success&&!entry_clears&&!single_clear_presents&&wake_clears==!success&&auths==password&&!s_lock_feedback_visible);}
 reset();style=2;pin=false;transfer_ok=false;s_lock_feedback_visible=feedback_seen=true;enter_lock_and_sleep(&hl,NULL,(void*)1,(void*)2,false,false);assert(!full_presents&&!s_lock_feedback_visible&&!presents);
 // 失败只用内建回退，绝不改成其他样式；传输忙时不绘锁屏。/ Draw failure falls back only to built-in art; active uploads defer lock.
 for(ticket_background=0;ticket_background<2;++ticket_background)for(unsigned s=0;s<LOCK_STYLES;++s){reset();style=s;pin=false;draw_ok=false;enter_lock_and_sleep(&hl,NULL,(void*)1,(void*)2,false,true);assert(draws[s]==1&&fallback==1&&style==s&&entry_clears==1&&single_clear_presents==1&&!wallpaper_cache_commits);}
 ticket_background=0;
 reset();theme_idle=false;enter_lock_and_sleep(&hl,NULL,(void*)1,(void*)2,false,false);
 assert(!pause&&!presents&&!lock_commits&&lock_cancels==1&&key_sampling);theme_idle=true;
 reset();weather_idle=false;enter_lock_and_sleep(&hl,NULL,(void*)1,(void*)2,false,false);
 assert(!pause&&!presents&&!lock_commits&&lock_cancels==1&&key_sampling);weather_idle=true;
 reset();transfer_ok=false;enter_lock_and_sleep(&hl,NULL,(void*)1,(void*)2,false,false);assert(!presents&&!auths&&!font_begin&&clear_resume==1&&!lock_commits&&lock_cancels==1&&live_clears==1&&!resume);
 assert(key_sampling&&!key_consumes);
 assert(!cellular_pause&&!cellular_resume);
 reset();cellular_ok=false;enter_lock_and_sleep(&hl,NULL,(void*)1,(void*)2,false,false);
 assert(pause==1&&cellular_pause==1&&resume==1&&!cellular_resume);
 assert(!presents&&!auths&&!font_begin&&!entry_clears&&clear_resume==1&&!lock_commits&&lock_cancels==1&&live_clears==1&&key_sampling&&!key_consumes);
 reset();key_sampling=false;enter_lock_and_sleep(&hl,&ignore,(void*)1,(void*)2,false,true);assert(!key_sampling&&key_consumes==1&&ignore==4000);
 // 立即关机只输出独立关机画面，不绘制待机锁屏。
 // Immediate power-off presents independent shutdown art without drawing any lock style.
 for(ticket_background=0;ticket_background<2;++ticket_background)for(unsigned s=0;s<LOCK_STYLES;++s){reset();style=s;pin=false;if(!setjmp(deep)){enter_lock_and_sleep(&hl,NULL,(void*)1,(void*)2,false,false);assert(0);}assert(off_presents==1&&!presents&&!draws[s]&&style==s&&!resume&&!entry_clears);}
 ticket_background=0;
 // 断电交接彻底失败（脉冲打满/EN 未掉）：保持锁屏继续无期限浅睡，按键唤醒才解锁。
 // An exhausted power-down handoff (pulses spent / EN never dropped) stays locked in deadline-free light sleep; only a key wake unlocks.
 for(unsigned s=0;s<LOCK_STYLES;++s){reset();style=s;pin=false;deep_fail=true;enter_lock_and_sleep(&hl,&ignore,(void*)1,(void*)2,false,false);assert(presents==1&&draws[s]==1&&style==s&&pause==1&&resume==1&&clear_resume==1&&ignore==4000&&off_presents==1&&entry_clears==1&&single_clear_presents==1);}
 // 待机方式「仅浅睡」：无期限浅睡永不下电，正常解锁恢复。/ Standby "light-only": deadline-free sleep never powers down and unlocks normally.
 reset();style=1;pin=false;enter_lock_and_sleep(&hl,&ignore,(void*)1,(void*)2,false,true);assert(presents==1&&draws[1]==1&&pause==1&&resume==1&&clear_resume==1);
 reset();style=0;pin=true;enter_lock_and_sleep(&hl,&ignore,(void*)1,(void*)2,false,true);assert(presents==1&&draws[0]==1&&auths==1&&resume==1&&clear_resume==1&&!calibration_locked); // 密码冷启动：同样式缓存才命中，跨样式/损坏时重画当前选择。/ Cold PIN gate redraws the current choice for stale/corrupt cache.
 for(ticket_background=0;ticket_background<2;++ticket_background)for(unsigned s=0;s<LOCK_STYLES;++s)for(unsigned previous=0;previous<LOCK_STYLES;++previous){
  reset();style=s;pin=boot_cache=cache_ok=true;cached_style=previous;
  app_lock_boot_gate(&hl,(void*)2,(void*)1);
  assert(auths==1&&font_begin==1&&font_end==1&&!presents&&!fallback&&style==s&&!calibration_locked);
  assert(draws[s]==(previous!=s||s==APP_LOCK_STYLE_CLOCK||s==APP_LOCK_STYLE_BOOK_COVER)&&draws[(s+1)%LOCK_STYLES]==0&&draws[(s+2)%LOCK_STYLES]==0);
 }
 for(unsigned s=0;s<LOCK_STYLES;++s){reset();style=s;pin=boot_cache=true;draw_ok=false;app_lock_boot_gate(&hl,(void*)2,(void*)1);assert(auths==1&&draws[s]==1&&fallback==1&&style==s&&!calibration_locked);}
 reset();style=APP_LOCK_STYLE_BOOK_COVER;pin=false;enter_lock_and_sleep(&hl,&ignore,(void*)1,(void*)2,false,true);assert(draws[style]==1&&presents==1);
 reset();pin=false;app_lock_boot_gate(&hl,(void*)2,(void*)1);assert(!auths&&!font_begin);
 puts("PASS: transparent tickets and covers preserve the page and clear once; only valid collage badges skip the clear; failed badge-based draw defers recovery to wake; auto/manual lock entry chooses ticket/wallpaper/collage with/without PIN and reader background; upload deferral; full-off powers down at once and a failed handoff stays locked; light-only never hands off with or without PIN; cold gate cache/fault fallback keeps selected style");
}
'''
with tempfile.TemporaryDirectory(dir=ROOT/'build') as folder:
    c, exe = Path(folder)/'test.c', Path(folder)/'test'
    c.write_text(unit)
    subprocess.run(['cc','-std=gnu11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',str(c),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
