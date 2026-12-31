"""Actual settings geometry/navigation and opt-in reading-font synchronization.

SPDX-License-Identifier: Apache-2.0
中文：所有系统字号检查布局/触摸边界，确认弹窗不穿透、不提前修改阅读字体。
English: Check every scale, layout/touch bounds, and modal isolation without eagerly changing the reading face.
"""
from pathlib import Path
import platform, re, subprocess, tempfile

root=Path(__file__).resolve().parents[1]
s=(root/'main/apps/app_device_settings.c').read_text()
tokens=r'//[^\n]*|/\*[\s\S]*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\''
scan=re.sub(tokens,lambda m:' '*len(m[0]) if m[0].startswith(('//','/*')) else m[0],s)
def block(start):
    at=scan.index('{',start)+1;depth=1;quote=None;escape=False
    while depth:
        c=scan[at]
        if quote:
            if escape:escape=False
            elif c=='\\':escape=True
            elif c==quote:quote=None
        elif c in '\"\'':quote=c
        elif c=='{':depth+=1
        elif c=='}':depth-=1
        at+=1
    return s[start:at]
def fn(name):
    m=re.search(r'^static [^\n]+\b'+name+r'\([^;{}]*\)\s*\{',s,re.M)
    assert m,name
    return block(m.start())
start=s.index('static app_redraw_t on_gesture(')
modal=block(s.index('    if (s_page==SETTINGS_SYSTEM_FONT && s_font_sync_confirm)',start))
choose=block(s.index('    if (s_page == SETTINGS_SYSTEM_FONT) {',start))
main=s[s.index('    if (y < SETTINGS_CONTENT_TOP || y >= UI_NAV_TOP)',start):s.index('\nstatic app_redraw_t settings_navigate(',start)].rstrip()
assert main.endswith('}')
main=main[:-1]
enum=s[s.index('typedef enum { SETTINGS_MAIN'):s.index('} settings_page_t;')+len('} settings_page_t;')]
tab_enum=s[s.index('typedef enum {\n    SETTINGS_TAB_CONNECT'):s.index('} settings_main_tab_t;')+len('} settings_main_tab_t;')]
tab_metrics=s[s.index('enum {\n    SETTINGS_CONTENT_TOP'):s.index('static const char *const s_tab_title')]

# 防回归：4 格分段栏必须位于题头白底(0..160)之下，且随切分页一同刷新，
# 否则 paint_main_tab() 画出的按钮会被紧随其后的题头白底擦掉。
# Regression guard: the 4-tab bar must sit below the header white-out and inside the tab refresh band.
main_render=fn('render')
seg_y=int(re.search(r'\bSETTINGS_SEG_Y\s*=\s*(\d+)',tab_metrics).group(1))
assert seg_y>=160,seg_y
header_clear=re.search(r'ui_fill_rect_fast\(\(EpdRect\)\{0,0,UI_LOCK_WIDTH,(\d+)\},UI_GRAY_WHITE,fb\);',main_render)
assert header_clear and int(header_clear.group(1))<=seg_y
refresh_band=re.search(r'const EpdRect content=\{0,(\d+),UI_LOCK_WIDTH,UI_NAV_REFRESH_END-\1\};',main_render)
assert refresh_band and int(refresh_band.group(1))<=seg_y
macros='\n'.join(re.findall(r'^#define SETTINGS_(?:DISP|PERS|SYS)_GROUP\d_ROWS[^\n]*',s,re.M))
layout=s[s.index('typedef struct {\n    EpdRect size, preview;'):s.index('static system_font_layout_t system_font_layout(')]
unit=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "ui_nav_layout.h"
#include <time.h>
static time_t s_time_minute;
static time_t settings_now(void){return 1797441600;}
typedef struct{int x,y,width,height;}EpdRect;
typedef enum{APP_REDRAW_NONE,APP_REDRAW_AREA,APP_REDRAW_PAGE}app_redraw_t;
typedef struct{int type,x0,y0;}ui_gesture_event_t;
enum{UI_GESTURE_TAP,UI_GESTURE_SWIPE_U};
typedef struct{int unused;}app_desc_t;
typedef struct{const app_desc_t*request_app;uint8_t *fb;int64_t now_ms;}app_ctx_t;
const app_desc_t app_transfer={0};
const app_desc_t app_components={0},setup={0};
enum{APP_SETUP_LANGUAGE_ONLY,APP_SETUP_REPLAY,APP_SETUP_FONT_ONLY};
static int setup_mode; static app_ctx_t font_ctx;
static const app_desc_t *app_setup_start(int mode){setup_mode=mode;return &setup;}
static void app_components_open(app_ctx_t *ctx,bool city){assert(!city);ctx->request_app=&app_components;}
typedef struct{const char *path;}ttf_font_item_t;
static ttf_font_item_t fonts[513]={{"/sdcard/fonts/A.ttf"},{"/sdcard/fonts/B.ttf"},{"/sdcard/fonts/C.ttf"}};
static int font_count=3;
static int ttf_font_count(void){return font_count;}
static const ttf_font_item_t*ttf_font_item(int i){return i>=0&&i<font_count?&fonts[i]:NULL;}
static bool ui_rect_hit(EpdRect r,int x,int y){return x>=r.x&&x<r.x+r.width&&y>=r.y&&y<r.y+r.height;}
static uint8_t scale=100;
static bool write_fail,power_double_lock;
static bool app_settings_power_double_lock(void){return power_double_lock;}
static bool app_settings_set_power_double_lock(bool enabled){power_double_lock=enabled;return true;}
static uint8_t app_settings_system_font_size(void){return scale;}
static int ui_text_effective_px(int px){return ((px+2)*(int)scale+50)/100;}
static void app_settings_set_system_font_size(uint8_t n){if(!write_fail)scale=n;}
static char system_path[192]="/sdcard/fonts/Old.ttf",reader_path[192]="/sdcard/fonts/Reader.ttf";
static unsigned reader_writes,system_activations;
static const char*app_settings_system_font_path(void){return system_path;}
static const char*app_settings_font_path(void){return reader_path;}
// 词典独立字体的宿主替身：与阅读字体同构，只保存路径。
// Host stand-in for the dedicated dictionary face: mirrors the reader face and only stores the path.
static char dictionary_path[192]="";
static const char*app_settings_dictionary_font_path(void){return dictionary_path;}
static void app_settings_set_dictionary_font_path(const char*p){if(!write_fail)snprintf(dictionary_path,sizeof(dictionary_path),"%s",p);}
static const char*system_font_label(const char*path){return path&&path[0]?path:"思源黑体（内建）";}
#ifndef ui_tr
#define ui_tr(s) (s)
#endif
static void app_settings_set_system_font_path(const char*p){if(!write_fail)snprintf(system_path,sizeof(system_path),"%s",p);}
static void app_settings_set_font_path(const char*p){++reader_writes;if(!write_fail)snprintf(reader_path,sizeof(reader_path),"%s",p);}
static void app_font_activate_system(void){++system_activations;}
static void ui_text_set_system_scale(bool b){assert(b);}
static int s_font_page,s_main_tab;
static bool s_tab_present_pending,s_tab_switch_water;
typedef enum { E0470_TURN_RTL, E0470_TURN_LTR } e0470_turn_dir_t;
static e0470_turn_dir_t s_tab_turn_dir;
static bool s_font_sync_confirm,s_config_confirm,s_config_save_confirm;
static bool s_batt_calibration_confirm;
static int64_t s_batt_calibration_next_ms;
typedef struct{bool enabled,applied,save_error;uint8_t sampled_bins,trusted_bins,total_bins;}device_power_batt_calibration_status_t;
static device_power_batt_calibration_status_t s_batt_calibration_status;
static void device_power_get_batt_calibration(device_power_batt_calibration_status_t *out){memset(out,0,sizeof(*out));out->total_bins=21;}
static void upload_reset(void){}
static bool s_syslog_clear_confirm;
static int64_t s_syslog_next_ms;
typedef struct{bool enabled,sd_ready;uint32_t current_bytes,backup_bytes,written_lines,dropped_lines,dropped_critical,io_errors;}system_log_status_t;
static system_log_status_t s_syslog_ui;
static void system_log_refresh_sizes(void){}
static void system_log_get_status(system_log_status_t *out){memset(out,0,sizeof(*out));}
enum { ESP_MAC_WIFI_STA, ESP_OK = 0 };
static char s_power_log_mac[18];
static int esp_read_mac(uint8_t *mac,int type){
 assert(type==ESP_MAC_WIFI_STA);
 memcpy(mac,(const uint8_t[]){0x02,0x12,0x34,0x56,0xab,0xcd},6);
 return ESP_OK;
}
static char s_quick_notice[96];
static void ui_reader_bg_settings_open(void){}
static void ui_lock_style_open(const uint8_t *fb){(void)fb;}
static char s_font_sync_path[192],s_notice[96];
static void recovery_check(void){s_notice[0]=0;}
static int font_scans,profile_edits,wifi_requests;
static bool home_full;
static void ttf_font_scan(void){++font_scans;}
static void app_transfer_request_wifi_setup(void){++wifi_requests;}
static void settings_bluetooth_open(void){}
static bool app_settings_home_full_refresh(void){return home_full;}
static void app_settings_set_home_full_refresh(bool v){home_full=v;}
static bool haptics_available(void){return true;}
typedef struct {
 bool cellular_capability_known,cellular_capable,cellular_enabled,cellular_ready;
 int cellular_signal; unsigned char cellular_state; char cellular_detail[96];
 bool wifi_enabled,wifi_ready; int route,auto_priority,active_bearer;
} network_status_t;
static void network_service_get_status(network_status_t *status){memset(status,0,sizeof(*status));}
'''+enum+'\n'+tab_enum+'\n'+tab_metrics+'\nstatic settings_page_t s_page;\nstatic int s_dict_page;\nstatic void dictionary_counts_refresh(void){}\nstatic const char *s_network_notice;\n'+macros+'''
'''
unit += 'static int settings_wireless_rows(void);\n'
unit += fn('settings_wireless_rows') + '\n'
unit += fn('settings_stacked') + '\n'
unit += fn('settings_main_switch_tab') + '\n'
unit += layout+fn('system_font_layout')+'\n'+fn('system_font_item_rect')+'\n'+fn('system_font_sync_button')+'\n'
unit+='static app_redraw_t font_tap(int x,int y){ui_gesture_event_t e={UI_GESTURE_TAP,x,y};const ui_gesture_event_t*ev=&e;'+modal+choose+'return APP_REDRAW_NONE;}\n'
unit+='static app_redraw_t modal_swipe(void){ui_gesture_event_t e={UI_GESTURE_SWIPE_U,400,700};const ui_gesture_event_t*ev=&e;'+modal+'return APP_REDRAW_NONE;}\n'
unit+=fn('power_log_enter')+'\n'
unit+='static app_redraw_t main_tap(app_ctx_t*ctx,int x,int y){ui_gesture_event_t e={UI_GESTURE_TAP,x,y};const ui_gesture_event_t*ev=&e;'+main+'}\n'
unit+=r'''
int main(void){
 app_ctx_t ctx={.now_ms=1234};
 for(int percent=100;percent<=200;percent+=10){
   scale=percent;s_font_sync_confirm=false;
   system_font_layout_t l=system_font_layout();
   assert(l.size.y+l.size.height<l.preview_title&&l.preview.y+l.preview.height<l.font_title);
   assert(l.font_title<l.first&&l.first+l.slots*l.row_height<UI_NAV_TOP);
   for(int i=0;i<l.slots;++i){EpdRect r=system_font_item_rect(i);assert(r.y+r.height<UI_NAV_TOP);if(i)assert(system_font_item_rect(i-1).y+system_font_item_rect(i-1).height<r.y);}
   // All 4 tabs fit strictly above the bottom page-dot strip (zero vertical scrolling).
   assert(SETTINGS_PROFILE_Y >= SETTINGS_SEG_Y + SETTINGS_SEG_H + 16);
   assert(SETTINGS_CONN_CARD_Y + 4 * SETTINGS_CONN_ROW_H < SETTINGS_DOT_HIT_TOP);
   assert(SETTINGS_DISP_CARD2_Y + SETTINGS_DISP_GROUP2_ROWS * SETTINGS_DISP_ROW_H < SETTINGS_DOT_HIT_TOP);
   assert(SETTINGS_PERS_CARD2_Y + SETTINGS_PERS_GROUP2_ROWS * SETTINGS_PERS_ROW_H < SETTINGS_DOT_HIT_TOP);
   assert(SETTINGS_SYS_CARD2_Y + SETTINGS_SYS_GROUP2_ROWS * SETTINGS_SYS_ROW_H < SETTINGS_SYS_VERSION_CY);
   assert(SETTINGS_SYS_VERSION_CY + (ui_text_effective_px(20) + 1) / 2 < SETTINGS_DOT_HIT_TOP);
   // Segmented bar and page-dot taps switch directly to each of the 4 tabs.
   s_page=SETTINGS_MAIN;s_main_tab=0;
   for(int t=1;t<SETTINGS_TAB_COUNT;++t){
     s_tab_present_pending=false;
     assert(main_tap(&ctx,SETTINGS_SEG_X+t*153+70,SETTINGS_SEG_Y+32)==APP_REDRAW_AREA&&s_main_tab==t&&s_tab_present_pending);
   }
   assert(main_tap(&ctx,SETTINGS_DOT_HIT_X+10,SETTINGS_DOT_HIT_TOP+20)==APP_REDRAW_AREA&&s_main_tab==0);
   // Profile card opens profile page on tab 0.
   s_page=SETTINGS_MAIN;assert(main_tap(&ctx,300,SETTINGS_PROFILE_Y+60)==APP_REDRAW_PAGE&&s_page==SETTINGS_PROFILE);
   const struct { int tab, top, row_h, count; int dest[5]; } groups[] = {
     {SETTINGS_TAB_CONNECT, SETTINGS_CONN_CARD_Y, SETTINGS_CONN_ROW_H, 3, {-1, SETTINGS_BLUETOOTH, SETTINGS_TIME, 0, 0}},
     {SETTINGS_TAB_DISPLAY, SETTINGS_DISP_CARD1_Y, SETTINGS_DISP_ROW_H, 4, {SETTINGS_SYSTEM_FONT, SETTINGS_SYSTEM_CONTRAST, SETTINGS_MAIN_REFRESH, -2, 0}},
     {SETTINGS_TAB_DISPLAY, SETTINGS_DISP_CARD2_Y, SETTINGS_DISP_ROW_H, 3, {SETTINGS_AUTO_LOCK, SETTINGS_POWER_SLEEP, -8, 0, 0}},
     {SETTINGS_TAB_PERSONAL, SETTINGS_PERS_CARD1_Y, SETTINGS_PERS_ROW_H, 3, {SETTINGS_SHELF_STYLE, SETTINGS_LOCK_STYLE, -5, 0, 0}},
     {SETTINGS_TAB_PERSONAL, SETTINGS_PERS_CARD2_Y, SETTINGS_PERS_ROW_H, 4, {SETTINGS_HAPTIC, SETTINGS_GESTURES, SETTINGS_READING_BG, SETTINGS_QUICK_BAR, 0}},
     {SETTINGS_TAB_SYSTEM, SETTINGS_SYS_CARD1_Y, SETTINGS_SYS_ROW_H, 4, {-6, -7, SETTINGS_CONFIG, SETTINGS_DICTIONARY, 0}},
     {SETTINGS_TAB_SYSTEM, SETTINGS_SYS_CARD2_Y, SETTINGS_SYS_ROW_H, 3, {SETTINGS_BATT_CALIBRATION, SETTINGS_POWER_LOG, SETTINGS_CHARGE_CURRENT, 0, 0}},
   };
  // 已去除的入口（锁屏密码/状态栏签名/系统升级）所在行不再响应点按；原组件库入口已迁为「首页视图」。
  // Removed entries (lock PIN, status signature, system update) no longer respond; widget library is now "Home view".
  s_page=SETTINGS_MAIN;s_main_tab=SETTINGS_TAB_PERSONAL;ctx.request_app=NULL;
  assert(main_tap(&ctx,300,SETTINGS_PERS_CARD1_Y+2*SETTINGS_PERS_ROW_H+SETTINGS_PERS_ROW_H/2)==APP_REDRAW_NONE&&s_page==SETTINGS_MAIN&&ctx.request_app==&app_components);
  s_main_tab=SETTINGS_TAB_SYSTEM;
  assert(main_tap(&ctx,300,SETTINGS_SYS_CARD1_Y+3*SETTINGS_SYS_ROW_H+SETTINGS_SYS_ROW_H/2)==APP_REDRAW_PAGE&&s_page==SETTINGS_DICTIONARY&&s_dict_page==0);
  s_page=SETTINGS_MAIN;
  assert(main_tap(&ctx,300,SETTINGS_SYS_CARD1_Y+4*SETTINGS_SYS_ROW_H+SETTINGS_SYS_ROW_H/2)==APP_REDRAW_NONE&&s_page==SETTINGS_MAIN);
   for(size_t g=0;g<sizeof(groups)/sizeof(groups[0]);++g)for(int i=0;i<groups[g].count;++i){
     s_page=SETTINGS_MAIN;s_main_tab=groups[g].tab;s_quick_notice[0]='x';ctx.request_app=NULL;
     s_syslog_clear_confirm=true;s_tab_present_pending=false;
     int cy=groups[g].top+i*groups[g].row_h+groups[g].row_h/2;
     app_redraw_t r=main_tap(&ctx,300,cy);
     int d=groups[g].dest[i];
     if(d>=0)assert((int)s_page==d&&r==APP_REDRAW_PAGE);
     else if(d==-1)assert(ctx.request_app==&app_transfer);
     else if(d==-2){assert(s_page==SETTINGS_MAIN&&r==APP_REDRAW_AREA&&s_tab_present_pending);}
     else if(d==-5)assert(ctx.request_app==&app_components);
     else if(d==-8){
       assert(power_double_lock&&s_page==SETTINGS_MAIN&&r==APP_REDRAW_AREA&&s_tab_present_pending&&!ctx.request_app);
       assert(main_tap(&ctx,300,cy)==APP_REDRAW_AREA&&!power_double_lock);
     }
     else if(d==-6||d==-7)
       assert(ctx.request_app==&setup && setup_mode==(d==-6?APP_SETUP_LANGUAGE_ONLY:APP_SETUP_REPLAY));
     else assert(profile_edits>0);
     if(d==SETTINGS_QUICK_BAR)assert(!s_quick_notice[0]);
     if(d==SETTINGS_BATT_CALIBRATION)assert(!s_batt_calibration_confirm&&s_batt_calibration_status.total_bins==21&&s_batt_calibration_next_ms==ctx.now_ms+1000);
     if(d==SETTINGS_POWER_LOG){
       assert(!s_syslog_clear_confirm&&s_syslog_next_ms==ctx.now_ms+2000);
       assert(!strcmp(s_power_log_mac,"02:12:34:56:AB:CD"));
     }
     s_page=SETTINGS_MAIN;assert(main_tap(&ctx,10,cy)==APP_REDRAW_NONE&&s_page==SETTINGS_MAIN);
   }
 }
 scale=100;s_page=SETTINGS_SYSTEM_FONT;s_font_page=0;s_main_tab=0;s_font_sync_confirm=false;
 for(int i=0;i<11;++i){EpdRect r=system_font_layout().size;assert(font_tap(300,r.y+r.height/2)==APP_REDRAW_PAGE);assert(scale==((i+1)%11)*10+100);}
 assert(font_tap(500,system_font_layout().font_title+12)==APP_REDRAW_NONE && !font_ctx.request_app);
 EpdRect r=system_font_item_rect(1);
 assert(font_tap(300,r.y+r.height/2)==APP_REDRAW_PAGE&&s_font_sync_confirm);
 assert(!strcmp(system_path,fonts[0].path)&&!strcmp(reader_path,"/sdcard/fonts/Reader.ttf")&&!reader_writes&&system_activations==1);
 assert(modal_swipe()==APP_REDRAW_NONE&&s_font_sync_confirm);
 assert(font_tap(300,220)==APP_REDRAW_NONE&&s_font_sync_confirm&&scale==100);
 // 「仅系统」：关闭弹窗，不写阅读字体。/ System only: dismiss without touching the reader face.
 assert(font_tap(144,720)==APP_REDRAW_PAGE&&!s_font_sync_confirm&&!reader_writes);
 assert(font_tap(300,r.y+r.height/2)==APP_REDRAW_PAGE&&s_font_sync_confirm);
 // 「同步阅读」保存失败：提示并保持弹窗。/ Sync reader save fails: notice and keep the modal open.
 write_fail=true;assert(font_tap(320,720)==APP_REDRAW_PAGE&&s_font_sync_confirm&&s_notice[0]&&reader_writes==1);
 write_fail=false;assert(font_tap(320,720)==APP_REDRAW_PAGE&&!s_font_sync_confirm&&reader_writes==2&&!strcmp(reader_path,system_path));
 // 再次选同一字体仍会询问用途，保证「词典字体」始终可达。
 // Re-selecting the same face still asks, so "use as dictionary font" stays reachable.
 assert(font_tap(300,r.y+r.height/2)==APP_REDRAW_PAGE&&s_font_sync_confirm);
 assert(font_tap(144,720)==APP_REDRAW_PAGE&&!s_font_sync_confirm&&reader_writes==2);
 // 「词典字体」：只写词典路径，不动阅读字体。/ Dictionary face: writes only the dictionary path.
 assert(font_tap(300,r.y+r.height/2)==APP_REDRAW_PAGE&&s_font_sync_confirm);
 write_fail=true;assert(font_tap(512,720)==APP_REDRAW_PAGE&&s_font_sync_confirm&&s_notice[0]&&!dictionary_path[0]);
 write_fail=false;assert(font_tap(512,720)==APP_REDRAW_PAGE&&!s_font_sync_confirm&&s_notice[0]&&!strcmp(dictionary_path,system_path)&&reader_writes==2);
 write_fail=true;unsigned before=system_activations;r=system_font_item_rect(2);
 assert(font_tap(300,r.y+r.height/2)==APP_REDRAW_PAGE&&!s_font_sync_confirm&&system_activations==before&&!strcmp(system_path,fonts[0].path));
 write_fail=false;assert(font_tap(300,r.y+r.height+7)==APP_REDRAW_NONE);
 static char extra_paths[510][64];
 for(int i=3;i<513;++i){snprintf(extra_paths[i-3],64,"/sdcard/fonts/Font%04d.ttf",i);fonts[i].path=extra_paths[i-3];}
 font_count=513;
 for(int percent=100;percent<=200;percent+=10){
  scale=percent;s_font_sync_confirm=false;
  system_font_layout_t l=system_font_layout();
  for(int index=25;index<=font_count;++index){
   s_font_page=index/l.slots;r=system_font_item_rect(index%l.slots);
   assert(font_tap(300,r.y+r.height/2)==APP_REDRAW_PAGE);
   assert(!strcmp(system_path,fonts[index-1].path));s_font_sync_confirm=false;
  }
 }
 puts("PASS: 11 scales, all grouped destinations including charge profiles, reachable final row and footer, 513-font pagination/selection, modal isolation, opt-in sync and failed-save retry");
}
'''
with tempfile.TemporaryDirectory() as folder:
    c,b=Path(folder)/'test.c',Path(folder)/'test'
    c.write_text(unit)
    subprocess.run(['cc','-std=gnu11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I'+str(root/'main/ui'),str(c),'-o',str(b)],check=True)
    if platform.system() == 'Windows': b = b.with_suffix('.exe')
    subprocess.run([str(b)],check=True)
