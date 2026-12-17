"""离线时区换算、触摸与真实页面栅格。/ Offline zone conversion, taps and native raster checks."""
from english_layout_host_test import with_english
from pathlib import Path
import re
import file_ui_host_test as native
from reader_title_style_preview import enum_block, function
from ticket_background_ui_host_test import branch

ROOT = Path(__file__).resolve().parents[1]
PAGE = ROOT / 'main/apps/app_device_settings.c'


def unit():
    src = PAGE.read_text()
    code = native.unit().split('typedef struct {char path[288];', 1)[0]
    code = code.replace('"08:30"', '"01:20"')
    code += enum_block(PAGE, 'SETTINGS_MAIN', 'settings_page_t')
    code += '\n'.join(re.findall(r'^#define SETTINGS_IOS_.*', src, re.M)) + '\n'
    code += re.search(r'#define UI_TITLE_BOLD_STEPS \d+', native.KIT.read_text()).group() + '\n'
    for name in ('ui_text_title_background_vc', 'ui_text_title_vc', 'ui_text_title_bold_vc',
                 'ui_text_title_ink_vc', 'ui_text_value_box'):
        code += function(name, native.KIT) + '\n'
    for name in ('settings_pair', 'ios_card', 'ios_divider', 'back_header', 'ios_toggle_track',
                 'ios_section_label', 'ios_pill_button'):
        code += function(name, PAGE) + '\n'
    code += r'''
static settings_page_t s_page;
static char s_notice[96];
static bool write_fail, s_sync_pending, s_sync_waiting;
static bool app_settings_set_zone(uint8_t id) {
    assert(device_zone_valid(id));
    if (write_fail) return false;
    device_zone_apply(id); return true;
}
static bool app_settings_auto_time_sync(void) {return true;}
static time_t now_utc = 1797441600;
static uint32_t app_settings_time_sync_last(void) {return now_utc-300;}
#include <sys/time.h>
static int s_year, s_month, s_day, s_hour, s_minute;
static time_t chosen;
static unsigned writes;
typedef struct { bool time_synced; uint32_t unix_sec; } pmu_snapshot_t;
static const pmu_snapshot_t *device_power_get(void){static pmu_snapshot_t pmu={true,0};return &pmu;}
enum {PMU_CMD_TIME_SYNC,PMU_CMD_TIME_GET};
static int set_clock(const struct timeval *tv) {chosen=tv->tv_sec; ++writes; return 0;}
static int device_power_cmd(int cmd,const uint8_t *p,size_t n) {
    if(cmd==PMU_CMD_TIME_SYNC) {
        assert(n==4 && (p[0]|p[1]<<8|p[2]<<16|(uint32_t)p[3]<<24)==chosen);
        ++writes;
    }
    return ESP_OK;
}
#define time(p) now_utc
#define settimeofday(tv,tz) set_clock(tv)
'''
    for name in ('civil_days', 'settings_now', 'time_open', 'editor_civil', 'time_save'):
        code += function(name, PAGE) + '\n'
    code += src[src.index('enum {\n    TIME_ROW_HIT_H'):src.index('static void back_header(')]
    code += src[src.index('static const struct { const char *city, *country; } zone_places'):src.index('static void settings_draw_segmented_bar(')]
    code += 'static void draw(uint8_t *fb){ui_clear_page(fb);ui_nav_status(fb);\n'
    code += branch(src, 'if (s_page == SETTINGS_TIME) {\n        back_header')
    code += branch(src, 'if (s_page == SETTINGS_ZONE || s_page == SETTINGS_ZONE_CUSTOM) {')
    code += r'''}
int main(int argc,char **argv) {
    assert(argc==2 && ttf_font_open_builtin()==ESP_OK);
    int64_t instant;
    for(int id=0;id<256;++id) assert(device_zone_valid(id)==(id<32 || (id>=128 && id<=232)));
    for(int id=128;id<=232;++id) {
        assert(device_zone_minutes(id,now_utc)==(id-128)*15-720);
        assert(device_zone_to_utc(id,now_utc,&instant) && instant==now_utc-((id-128)*15-720)*60);
    }
    // 纽约春季缺口及秋季重叠；悉尼夏令时跨年。/ New York gap and fold, Sydney southern summer.
    assert(device_zone_minutes(16,1772953199)==-300 && device_zone_minutes(16,1772953200)==-240);
    assert(!device_zone_to_utc(16,1772937000,&instant));
    assert(device_zone_to_utc(16,1793496600,&instant) && instant==1793511000);
    assert(device_zone_minutes(24,1767225600)==660 && device_zone_minutes(24,1782864000)==600);
    assert(device_zone_minutes(7,now_utc)==330 && device_zone_minutes(31,now_utc)==0);
    assert(device_zone_minutes(8,4102444799LL)==0 && device_zone_minutes(8,4086547200LL)==60);
    device_zone_apply(99);assert(device_zone_current()==0);
    uint8_t *fb=malloc(684*1216/2); assert(fb); char path[1024];
    for(int scale=100;scale<=200;scale+=20) {
        font_percent=scale;
        for(int i=0;i<6;++i) {
            s_page=i==0?SETTINGS_TIME:i==5?SETTINGS_ZONE_CUSTOM:SETTINGS_ZONE;
            s_region=i>0 && i<5 ? i-1 : 0;s_west=false;s_zone_magnitude=345;
            draw(fb);
            if(scale==100 || scale==200) {
                snprintf(path,sizeof(path),"%s/zone-%d-%d.raw",argv[1],scale,i);save(path,fb);
            }
        }
    }
    for(int id=0;id<32;++id) {
        s_page=SETTINGS_ZONE;
        zone_tap(110+153*(id/8),240);
        zone_tap(400,340+80*(id%8));
        assert(device_zone_current()==id && s_page==SETTINGS_TIME);
    }
    s_page=SETTINGS_ZONE;zone_tap(300,1017);assert(s_page==SETTINGS_ZONE_CUSTOM);
    zone_tap(560,558);zone_tap(560,666);assert(custom_offset()==105);
    zone_tap(120,880);assert(s_page==SETTINGS_ZONE && device_zone_current()==31);
    zone_tap(300,1017);for(int i=0;i<16;i++)zone_tap(560,558);
    zone_tap(550,666);assert(custom_offset()==840);zone_tap(550,450);assert(custom_offset()==-720);
    zone_tap(260,558);zone_tap(540,666);assert(custom_offset()==-705);
    write_fail=true;zone_tap(510,880);assert(s_page==SETTINGS_ZONE_CUSTOM && s_notice[0]);
    write_fail=false;zone_tap(510,880);assert(s_page==SETTINGS_TIME && device_zone_current()==129);
    s_page=SETTINGS_ZONE; zone_tap(300,1017);assert(custom_offset()==-705);
    zone_tap(50,100);assert(s_page==SETTINGS_ZONE);zone_tap(50,100);assert(s_page==SETTINGS_TIME);
    assert(!writes);
    device_zone_apply(ZONE_FIXED+71);time_open();
    assert(s_year==2026 && s_month==12 && s_day==16 && s_hour==23 && s_minute==5);
    assert(time_save() && chosen==now_utc && writes==2);
    device_zone_apply(16);s_month=3;s_day=8;s_hour=2;s_minute=30;
    assert(!time_save() && writes==2 && s_notice[0]);
    s_month=11;s_day=1;s_hour=1;
    assert(time_save() && writes==4 && chosen==1793511000);
    free(fb);ttf_font_unload();return 0;
}
'''
    return code


if __name__ == '__main__':
    out = ROOT / 'build/timezone/preview'
    native.run(out, unit())
    translated = with_english(unit()).replace('    int64_t instant;', '    bound_catalog(); int64_t instant;')
    native.run(out / 'en', translated)
    native.run(out / 'tw', translated.replace('return UI_LANG_EN;', 'return UI_LANG_TW;'))
