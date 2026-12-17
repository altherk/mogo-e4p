#!/usr/bin/env python3
"""真实轮换顺序、锁屏计次与定时推屏故障。/ Exercise production order, counting and timed display failures."""
from pathlib import Path
import re
import subprocess
import tempfile
from run_reader_baseline import toolchain

ROOT = Path(__file__).resolve().parents[1]
unit = r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "wallpaper_order.h"
#define ESP_OK 0
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
#define UI_LOCK_WIDTH 16
#define UI_LOCK_HEIGHT 8
#define APP_WALLPAPER_MODE_FIT 1
typedef enum {UI_WALLPAPER_MODE_CROP, UI_WALLPAPER_MODE_FIT} ui_wallpaper_mode_t;
typedef struct {int x,y,width,height;} EpdRect;
typedef struct {uint8_t fb[64];} EpdiyHighlevelState;
enum EpdDrawError {EPD_DRAW_SUCCESS, FAULT};
static int files, bad, scans, saves, decodes;
static bool fast, power, parked=true, io_fail, draw_fail, oom;
static int64_t now;
static wallpaper_rotation_t config;
static char current_path[288];
static const char *app_settings_wallpaper_path(void){return current_path;}
static int app_settings_wallpaper_mode(void){return 1;}
static int app_settings_lock_style(void){return 1;}
wallpaper_rotation_t app_settings_rotation(void){return config;}
bool app_settings_save_rotation(wallpaper_rotation_t value,const char *path){
    assert(!power);++saves;config=value;strcpy(current_path,path);return true;
}
static bool app_settings_wallpaper_fast(bool off,int style){assert(!off&&style==1);return fast;}
static int64_t esp_timer_get_time(void){return now;}
static int epd_width(void){return UI_LOCK_WIDTH;}
static int epd_height(void){return UI_LOCK_HEIGHT;}
static int board_ioe_wake(void){assert(parked);parked=false;return io_fail;}
static int board_ioe_sleep(bool off){assert(!off&&!power&&!parked);parked=true;return 0;}
static void epd_poweron(void){assert(!parked);power=true;}
static void epd_poweroff(void){assert(power);power=false;}
static uint8_t *epd_hl_get_framebuffer(EpdiyHighlevelState *hl){return hl->fb;}
static enum EpdDrawError update_display_full_clean_once(EpdiyHighlevelState *hl){
    assert(power&&hl&&fast);++scans;return draw_fail?FAULT:EPD_DRAW_SUCCESS;
}
static enum EpdDrawError update_display_full_clean(EpdiyHighlevelState *hl){
    assert(power&&hl&&!fast);++scans;return draw_fail?FAULT:EPD_DRAW_SUCCESS;
}
static void *heap_caps_malloc(size_t bytes,int caps){assert(caps==3);return oom?NULL:malloc(bytes);}
#define strlcpy(dst,src,n) snprintf(dst,n,"%s",src)
lock_image_item_t *lock_images_wallpapers(int *count){
    *count=files;lock_image_item_t *list=calloc(files,sizeof(*list));
    for(int i=0;i<files;++i){
        snprintf(list[i].name,96,"%d.png",i);
        snprintf(list[i].path,288,WALLPAPER_DIR "/%d.png",i);
    }
    return list;
}
static bool ui_wallpaper_prepare_lock_mode(uint8_t *fb,const char *path,ui_wallpaper_mode_t fit){
    assert(fit==UI_WALLPAPER_MODE_FIT&&!strncmp(path,WALLPAPER_DIR "/",sizeof(WALLPAPER_DIR)));
    int id=atoi(strrchr(path,'/')+1);assert(id>=0&&id<files);
    ++decodes;now+=100;memset(fb,id,64);return !(bad&(1<<id));
}
static bool ui_wallpaper_draw_mode(uint8_t *fb,const char *path,EpdRect area,ui_wallpaper_mode_t fit){
    assert(!parked&&area.width==16&&area.height==8);
    return ui_wallpaper_prepare_lock_mode(fb,path,fit);
}
'''
unit += re.sub(r'^#include[^\n]*\n', '', (ROOT/'main/lock/lock_wallpaper.c').read_text(), flags=re.M)
unit += r'''
int main(void){
    EpdiyHighlevelState hl={0};
    config=(wallpaper_rotation_t){.mode=WALL_ROTATE_COUNT,.count_idx=2,.seed=95};
    assert(!lock_wallpaper_prepare(hl.fb)&&!saves);
    files=5;strcpy(current_path,WALLPAPER_DIR "/3.png");
    assert(lock_wallpaper_prepare(hl.fb)&&!saves&&!config.used);
    for(int i=0;i<21;++i){
        assert(lock_wallpaper_prepare(hl.fb)&&hl.fb[0]==(3+i/3)%5);
        lock_wallpaper_presented();assert(config.used==i%3+1&&!lock_wallpaper_interval_us());
    }
    bad=3;assert(lock_wallpaper_prepare(hl.fb)&&hl.fb[0]==2);lock_wallpaper_presented();
    bad=31;config.used=0;decodes=0;assert(!lock_wallpaper_prepare(hl.fb)&&decodes==files);
    // 每次重新建立顺序模拟重启，跨轮不得重复。/ Rebuild after each frame as on reboot, including cycle boundaries.
    bad=0;config.used=0;config.shuffle=1;config.count_idx=0;
    for(files=2;files<=12;++files){
        int last=-1;config.used=config.position=0;
        for(int round=0;round<12;++round){
            int seen=0;
            for(int i=0;i<files;++i){
                assert(lock_wallpaper_prepare(hl.fb));lock_wallpaper_presented();
                int id=hl.fb[0];assert(id!=last&&!(seen&(1<<id)));seen|=1<<id;last=id;
            }
            assert(seen==(1<<files)-1);
        }
    }
    config=(wallpaper_rotation_t){.mode=WALL_ROTATE_TIME,.time_idx=2,.seed=1};
    files=1;assert(lock_wallpaper_prepare(hl.fb));lock_wallpaper_presented();assert(!lock_wallpaper_interval_us());
    files=4;assert(lock_wallpaper_prepare(hl.fb));lock_wallpaper_presented();assert(lock_wallpaper_interval_us()==1800000000);
    bad=2;int before=saves;lock_wallpaper_tick(&hl,0);
    assert(hl.fb[0]==2&&scans==1&&saves==before+1&&parked);
    assert(lock_wallpaper_revision()==1);
    fast=true;draw_fail=true;lock_wallpaper_tick(&hl,0);draw_fail=false;
    assert(hl.fb[0]==2&&scans==2&&saves==before+1&&parked);
    io_fail=true;lock_wallpaper_tick(&hl,0);io_fail=false;
    oom=true;lock_wallpaper_tick(&hl,0);oom=false;
    lock_wallpaper_tick(&hl,now+50);
    assert(hl.fb[0]==2&&scans==2&&saves==before+1&&parked);
    lock_wallpaper_tick(&hl,0);assert(scans==3&&hl.fb[0]==3&&parked);
    bad=7;lock_wallpaper_tick(&hl,0);assert(scans==3&&hl.fb[0]==3&&parked&&!lock_wallpaper_interval_us());
    assert(lock_wallpaper_revision()==2);
    puts("PASS: lock counts, shuffle cycles, failed/corrupt art, deadline, rails and timed frame rollback");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    folder = Path(tmp)
    env, _ = toolchain(folder)
    (folder/'test.c').write_text(unit)
    subprocess.run(['cc','-std=gnu11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',
                    '-I'+str(ROOT/'main/services'),str(folder/'test.c'),str(ROOT/'main/services/wallpaper_order.c'),
                    '-o',str(folder/'test')],env=env,check=True)
    subprocess.run([str(folder/'test')],env=env,check=True)
