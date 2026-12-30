#!/usr/bin/env python3
"""中文：首页双区域偏好的真实NVS模块回归，不访问设备。
English: Regress the real two-region preference module against transactional NVS doubles.
"""
from pathlib import Path
import subprocess
import tempfile

from run_reader_baseline import toolchain

ROOT = Path(__file__).resolve().parents[1]
UNIT = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "nvs.h"
static uint8_t disk,pending,disk_style,disk_reading_style;
static bool disk_present,style_present,reading_style_present,staged_style,staged_reading_style,staged,flash_allowed=true,open_allowed=true,get_allowed=true,set_allowed=true,commit_allowed=true;
static int reads,writes,commits,opens,closes,begins,ends,mode;
bool epd_flash_begin(void){++begins;return flash_allowed;}
void epd_flash_end(void){++ends;}
esp_err_t nvs_open(const char *name,int access,nvs_handle_t *handle){
    assert(!strcmp(name,"read_pico"));++opens;
    if(!open_allowed)return 1;
    *handle=42;mode=access;staged=false;return ESP_OK;
}
esp_err_t nvs_get_u8(nvs_handle_t handle,const char *key,uint8_t *value){
    assert(handle==42&&mode==NVS_READONLY);
    if(!strcmp(key,"stats_style")){
        if(!style_present||!get_allowed)return 1;
        *value=disk_style;return ESP_OK;
    }
    if(!strcmp(key,"reading_style")){
        if(!reading_style_present||!get_allowed)return 1;
        *value=disk_reading_style;return ESP_OK;
    }
    assert(!strcmp(key,"home_regions"));++reads;
    if(!disk_present||!get_allowed)return 1;
    *value=disk;return ESP_OK;
}
esp_err_t nvs_set_u8(nvs_handle_t handle,const char *key,uint8_t value){
    assert(handle==42&&mode==NVS_READWRITE);
    staged_style=!strcmp(key,"stats_style");
    staged_reading_style=!strcmp(key,"reading_style");
    if(!staged_style&&!staged_reading_style){assert(!strcmp(key,"home_regions"));++writes;}
    if(!set_allowed)return 1;
    pending=value;staged=true;return ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t handle){
    assert(handle==42&&mode==NVS_READWRITE&&staged);++commits;
    if(!commit_allowed)return 1;
    if(staged_style){disk_style=pending;style_present=true;}
    else if(staged_reading_style){disk_reading_style=pending;reading_style_present=true;}
    else {disk=pending;disk_present=true;}
    return ESP_OK;
}
void nvs_close(nvs_handle_t handle){assert(handle==42);staged=false;++closes;}
'''
UNIT += '\n#include "' + str(ROOT / "main/settings/home_components.c") + '"\n'
UNIT += r'''
static void reboot(bool legacy){
    s_loaded=false;s_slots[0]=s_slots[1]=APP_HOME_WIDGET_EMPTY;
    app_home_components_init(legacy);
}
static app_home_widget_t shown(app_home_widget_t w){
    return w==APP_HOME_WIDGET_WEATHER?APP_HOME_WIDGET_EMPTY:w;
}
static void choice(app_home_widget_t top,app_home_widget_t bottom){
    top=shown(top);bottom=shown(bottom);
    assert(app_home_component_at(APP_HOME_SLOT_TOP)==top);
    assert(app_home_component_at(APP_HOME_SLOT_BOTTOM)==bottom);
    assert(app_home_components_value_valid(app_home_components_value()));
}
static void select_once(unsigned slot,app_home_widget_t widget,app_home_widget_t top,app_home_widget_t bottom){
    int old_writes=writes,old_commits=commits;
    assert(app_home_component_set(slot,widget));choice(top,bottom);
    assert(writes==old_writes+1&&commits==old_commits+1);
    reboot(false);choice(top,bottom);
}
int main(void){
    reboot(false);choice(APP_HOME_WIDGET_READING,APP_HOME_WIDGET_EMPTY);
    assert(app_home_streak_visible()&&reads==1&&!writes&&!begins&&!ends);
    app_home_components_init(true);choice(APP_HOME_WIDGET_READING,APP_HOME_WIDGET_EMPTY);assert(reads==1);
    assert(app_home_has_widget(APP_HOME_WIDGET_READING)&&app_home_has_widget(APP_HOME_WIDGET_EMPTY));
    assert(!app_home_has_widget(APP_HOME_WIDGET_WEATHER));
    assert(app_home_component_at(2)==APP_HOME_WIDGET_EMPTY&&app_home_component_at(UINT32_MAX)==APP_HOME_WIDGET_EMPTY);
    assert(!app_home_component_set(2,APP_HOME_WIDGET_READING));
    assert(!app_home_component_set(0,APP_HOME_WIDGET_WEATHER));
    assert(!app_home_component_set(0,(app_home_widget_t)-1));
    assert(!app_home_component_set(0,(app_home_widget_t)5));assert(!writes&&!begins);
    assert(!app_home_components_save_pair(APP_HOME_WIDGET_WEATHER,APP_HOME_WIDGET_EMPTY));
    assert(app_home_component_set(0,APP_HOME_WIDGET_READING)&&!writes);
    reboot(true);choice(APP_HOME_WIDGET_READING,APP_HOME_WIDGET_EMPTY);assert(!writes&&!begins);
    // 旧编码中的天气组件按留白显示，但在下一次保存前保留原字节。
    // A legacy stored weather widget renders as Empty while keeping its byte until the next save.
    disk=0x19;disk_present=true;reboot(false);
    choice(APP_HOME_WIDGET_EMPTY,APP_HOME_WIDGET_EMPTY);
    assert(app_home_components_value()==0x19&&!writes&&!app_home_has_widget(APP_HOME_WIDGET_WEATHER));
    select_once(0,APP_HOME_WIDGET_READING,APP_HOME_WIDGET_READING,APP_HOME_WIDGET_EMPTY);
    assert(disk==0x18);
    select_once(1,APP_HOME_WIDGET_JOURNAL,APP_HOME_WIDGET_READING,APP_HOME_WIDGET_JOURNAL);
    select_once(0,APP_HOME_WIDGET_EMPTY,APP_HOME_WIDGET_EMPTY,APP_HOME_WIDGET_JOURNAL);
    select_once(0,APP_HOME_WIDGET_JOURNAL,APP_HOME_WIDGET_JOURNAL,APP_HOME_WIDGET_EMPTY);
    select_once(1,APP_HOME_WIDGET_READING,APP_HOME_WIDGET_JOURNAL,APP_HOME_WIDGET_READING);
    uint8_t saved=disk;
    int old_writes=writes,old_commits=commits,old_begins=begins,old_ends=ends,old_opens=opens;
    flash_allowed=false;assert(!app_home_component_set(0,APP_HOME_WIDGET_EMPTY));flash_allowed=true;
    choice(APP_HOME_WIDGET_JOURNAL,APP_HOME_WIDGET_READING);
    assert(writes==old_writes&&commits==old_commits&&opens==old_opens&&begins==old_begins+1&&ends==old_ends);
    open_allowed=false;assert(!app_home_component_set(0,APP_HOME_WIDGET_EMPTY));open_allowed=true;
    assert(writes==old_writes&&commits==old_commits&&begins==old_begins+2&&ends==old_ends+1);
    set_allowed=false;assert(!app_home_component_set(0,APP_HOME_WIDGET_EMPTY));set_allowed=true;
    assert(writes==old_writes+1&&commits==old_commits);
    commit_allowed=false;assert(!app_home_component_set(0,APP_HOME_WIDGET_EMPTY));commit_allowed=true;
    choice(APP_HOME_WIDGET_JOURNAL,APP_HOME_WIDGET_READING);assert(disk==saved);
    reboot(false);choice(APP_HOME_WIDGET_JOURNAL,APP_HOME_WIDGET_READING);
    select_once(0,APP_HOME_WIDGET_EMPTY,APP_HOME_WIDGET_EMPTY,APP_HOME_WIDGET_READING);
    select_once(1,APP_HOME_WIDGET_EMPTY,APP_HOME_WIDGET_EMPTY,APP_HOME_WIDGET_EMPTY);
    assert(!app_home_has_widget(APP_HOME_WIDGET_WEATHER));
    select_once(0,APP_HOME_WIDGET_READING,APP_HOME_WIDGET_READING,APP_HOME_WIDGET_EMPTY);
    select_once(1,APP_HOME_WIDGET_READING,APP_HOME_WIDGET_EMPTY,APP_HOME_WIDGET_READING);
    int before=writes,valid_count=0;
    for(unsigned value=0;value<256;++value){
        disk=(uint8_t)value;
        unsigned top=value&((value&128)?7:3), bottom=(value>>((value&128)?3:2))&((value&128)?7:3);
        bool valid=(value&128)?(top<=4&&bottom<=4&&((value&64)||top==4||bottom==4)):(value>=0x10&&value<=0x1f);
        bool hidden=value>=0x40&&value<0x40+50;
        if(hidden){unsigned index=value-0x40;top=index%5;bottom=index%25/5;valid=true;}
        valid=valid&&(top!=bottom||top==2);
        assert(app_home_components_value_valid((uint8_t)value)==valid);
        reboot(true);
        if(valid){++valid_count;choice((app_home_widget_t)top,(app_home_widget_t)bottom);
            assert(app_home_components_value()==value&&app_home_streak_visible()==!hidden);
            assert(app_home_library_recent()==(hidden?value>=0x40+25:(value&0xc0)==0xc0));}
        else choice(APP_HOME_WIDGET_READING,APP_HOME_WIDGET_EMPTY);
        assert(writes==before);
    }
    assert(valid_count==84);
    app_home_components_apply(0x18);
    select_once(0,APP_HOME_WIDGET_JOURNAL,APP_HOME_WIDGET_JOURNAL,APP_HOME_WIDGET_EMPTY);
    select_once(1,APP_HOME_WIDGET_JOURNAL,APP_HOME_WIDGET_EMPTY,APP_HOME_WIDGET_JOURNAL);
    open_allowed=false;reboot(false);open_allowed=true;choice(APP_HOME_WIDGET_READING,APP_HOME_WIDGET_EMPTY);
    get_allowed=false;reboot(true);get_allowed=true;choice(APP_HOME_WIDGET_READING,APP_HOME_WIDGET_EMPTY);
    select_once(1,APP_HOME_WIDGET_MINI_LIBRARY,APP_HOME_WIDGET_READING,APP_HOME_WIDGET_MINI_LIBRARY);
    assert(!app_home_library_recent());
    assert(app_home_library_set_recent(true));assert(app_home_library_recent());
    uint8_t mode_byte=disk;reboot(false);assert(app_home_library_recent()&&disk==mode_byte);
    select_once(0,APP_HOME_WIDGET_MINI_LIBRARY,APP_HOME_WIDGET_MINI_LIBRARY,APP_HOME_WIDGET_READING);
    assert(app_home_library_recent());
    commit_allowed=false;assert(!app_home_library_set_recent(false));commit_allowed=true;
    assert(app_home_library_recent());reboot(false);assert(app_home_library_recent());
    assert(app_home_library_set_recent(false));reboot(false);assert(!app_home_library_recent());
    uint8_t visible_byte=disk;
    assert(app_home_set_streak_visible(true));int mark=writes;
    commit_allowed=false;assert(!app_home_set_streak_visible(false));commit_allowed=true;
    assert(disk==visible_byte&&app_home_streak_visible());
    assert(app_home_set_streak_visible(false));reboot(false);
    assert(!app_home_streak_visible()&&app_home_component_at(0)==APP_HOME_WIDGET_MINI_LIBRARY);
    assert(app_home_set_streak_visible(false)&&writes==mark+2);
    assert(app_home_library_set_recent(true));assert(app_home_components_save_pair(APP_HOME_WIDGET_READING,APP_HOME_WIDGET_MINI_LIBRARY));
    assert(app_home_component_set(0,APP_HOME_WIDGET_MINI_LIBRARY));reboot(true);
    choice(APP_HOME_WIDGET_MINI_LIBRARY,APP_HOME_WIDGET_READING);assert(!app_home_streak_visible()&&app_home_library_recent());
    assert(app_home_set_streak_visible(true));reboot(true);assert(app_home_streak_visible()&&app_home_library_recent());
    int before_apply=writes;
    app_home_components_apply(0x18);choice(APP_HOME_WIDGET_READING,APP_HOME_WIDGET_EMPTY);assert(writes==before_apply);
    app_home_components_apply(0x10);choice(APP_HOME_WIDGET_READING,APP_HOME_WIDGET_EMPTY);assert(writes==before_apply);
    // 统计样式独立保存；无效值和提交失败不得覆盖已保存的样式或槽位。
    // Persist the stats style separately; invalid values and failed commits keep the saved style and slots.
    saved=disk;
    assert(app_home_stats_style()==0);
    assert(!app_home_set_stats_style(3));
    assert(app_home_set_stats_style(2));reboot(false);
    assert(app_home_stats_style()==2&&disk==saved&&disk_style==2);
    commit_allowed=false;assert(!app_home_set_stats_style(1));commit_allowed=true;
    assert(app_home_stats_style()==2&&disk_style==2);
    disk_style=3;reboot(false);assert(app_home_stats_style()==0&&disk==saved);
    // 最近阅读样式独立保存；无效值和提交失败不得覆盖已保存的样式或槽位。
    // Persist the recent-reading style separately; invalid values and failed commits preserve saved state.
    assert(app_home_reading_style()==APP_HOME_READING_STYLE_SIMPLE);
    assert(!app_home_set_reading_style(APP_HOME_READING_STYLE_COUNT));
    assert(app_home_set_reading_style(APP_HOME_READING_STYLE_GALLERY));reboot(false);
    assert(app_home_reading_style()==APP_HOME_READING_STYLE_GALLERY&&disk==saved&&disk_reading_style==1);
    assert(app_home_set_reading_style(APP_HOME_READING_STYLE_LAYERED));reboot(false);
    assert(app_home_reading_style()==APP_HOME_READING_STYLE_LAYERED&&disk==saved&&disk_reading_style==2);
    commit_allowed=false;assert(!app_home_set_reading_style(APP_HOME_READING_STYLE_SIMPLE));commit_allowed=true;
    assert(app_home_reading_style()==APP_HOME_READING_STYLE_LAYERED&&disk_reading_style==2);
    disk_reading_style=9;reboot(false);assert(app_home_reading_style()==APP_HOME_READING_STYLE_SIMPLE&&disk==saved);
    puts("PASS: home slot legacy migration, atomic unique-widget swaps, double Empty, reboot, all 256 encoded values, independent stats/reading styles and failed-commit rollback");
}
'''
with tempfile.TemporaryDirectory(prefix="home-components-") as directory:
    work = Path(directory)
    env, compiler = toolchain(work)
    (work / "nvs.h").write_text("""#pragma once
#include <stdint.h>
typedef int nvs_handle_t;
typedef int esp_err_t;
#define ESP_OK 0
#define NVS_READONLY 0
#define NVS_READWRITE 1
esp_err_t nvs_open(const char *,int,nvs_handle_t *);
esp_err_t nvs_get_u8(nvs_handle_t,const char *,uint8_t *);
esp_err_t nvs_set_u8(nvs_handle_t,const char *,uint8_t);
esp_err_t nvs_commit(nvs_handle_t);
void nvs_close(nvs_handle_t);
""")
    (work / "epdiy.h").write_text("#pragma once\n#include <stdbool.h>\nbool epd_flash_begin(void);\nvoid epd_flash_end(void);\n")
    source, binary = work / "test.c", work / "test"
    source.write_text(UNIT)
    subprocess.run(compiler + ["-std=c11", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined",
                              "-I" + str(work), str(source), "-o", str(binary)], env=env, check=True)
    subprocess.run([str(binary)], env=env, check=True)
