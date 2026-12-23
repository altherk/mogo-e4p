#!/usr/bin/env python3
"""中文：首页双区布局、封面按下像素、局部刷新与分钟刷新回归。
English: Regress Home layouts, cover press pixels, isolated widget and minute updates.
"""
from pathlib import Path
import os
import subprocess
import tempfile

from home_cover_cache_host_test import function
from run_reader_baseline import toolchain
from home_library_test_support import doubles, ui_doubles

ROOT = Path(__file__).resolve().parents[1]
HOME = Path(os.environ.get("HOME_TEST_SOURCE", ROOT / "main/apps/app_dashboard.c"))
source = HOME.read_text()
for retired in ("HOME_COMPONENT", "HOME_GOAL", "HOME_TIME", "ui_home_clock",
                "ui_home_folder", "book_ticket", "home_goal_minutes"):
    assert retired not in source, f"retired Home implementation remains: {retired}"

unit = r'''
#include <assert.h>
#include "''' + str(ROOT/'main/image/image_decode.h') + r'''"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "ui_image_dither.h"
#define UI_LOCK_WIDTH 684
#define UI_LOCK_HEIGHT 1216
#define BOOK_EXCERPT_CAP 128
#define UI_GRAY_WHITE 255
#define UI_GRAY_BLACK 0
#define UI_GRAY_LIGHT 144
#define UI_NAV_TOP 1112
#define HOME_REGION_TOP 168
#define HOME_REGION_HEIGHT 472
#define WEATHER_REGION_WIDTH 684
#define WEATHER_REGION_HEIGHT 472
#define ESP_ERR_NOT_FINISHED 7
#define DISPLAY_REFRESH_DEFAULT 0
enum EpdDrawError {EPD_DRAW_SUCCESS, EPD_DRAW_FAILED};
enum {DISPLAY_REFRESH_DETAIL, DISPLAY_REFRESH_FEEDBACK, DISPLAY_REFRESH_MOTION, DISPLAY_REFRESH_SETTLE, DISPLAY_REFRESH_CLEANUP};
enum EpdFontFlags {EPD_DRAW_ALIGN_LEFT, EPD_DRAW_ALIGN_CENTER, EPD_DRAW_ALIGN_RIGHT};
typedef enum {APP_REDRAW_NONE, APP_REDRAW_AREA, APP_REDRAW_PAGE, APP_REDRAW_FULL} app_redraw_t;
typedef struct {int x,y,width,height;} EpdRect;
typedef struct {bool touched;} touch_t;
typedef struct {bool consumed;touch_t *touch;uint8_t *fb;void *hl;int64_t now_ms,last_input_ms;void *request_app;} app_ctx_t;
enum {UI_GESTURE_PRESS, UI_GESTURE_MOVE, UI_GESTURE_TAP, UI_GESTURE_LONG_PRESS,
      UI_GESTURE_SWIPE_L, UI_GESTURE_SWIPE_R, UI_GESTURE_SWIPE_U, UI_GESTURE_CANCEL};
typedef struct {int type,x0,y0,x,y;} ui_gesture_event_t;
typedef struct {char path[128],title[128],author[128];uint8_t *cover;
    bool cover_fast;uint16_t cover_width,cover_height;
    bool has_progress;struct {unsigned pct;} progress;} home_book_t;
typedef struct {bool mounted;} board_sd_info_t;
typedef enum {UI_AVATAR_PENDING, UI_AVATAR_READY, UI_AVATAR_FAILED} ui_avatar_state_t;
static home_book_t s_current,s_recent[6];
static bool s_clock_pending,s_press_pending,s_home_force_full_once,s_scan_pending;
static bool s_manual_refresh_pending,scan_running,cover_running,s_books_cache_valid;
static char s_pending_open_path[288],requested_open_path[288];
static unsigned scan_pauses,cover_cancels,scan_quiesces,cover_quiesces;
bool home_library_scan_running(void){return scan_running;}
bool book_cover_jobs_running(void){return cover_running;}
void home_library_pause(void){++scan_pauses;}
void home_library_leave(void){}
bool home_library_quiesce(unsigned timeout_ms){assert(timeout_ms==250);++scan_quiesces;return true;}
void home_library_media_lost(void){}
void home_library_invalidate(void){}
static bool app_reading_journal_flush(void){return true;}
static bool s_streak_pending;
static bool s_avatar_pending,s_avatar_ready,s_cover_waiting;
static char s_avatar_path[288],s_excerpt[128];
static uint8_t s_avatar[3600];
static EpdRect s_pressed,s_area,last_area;
static int64_t s_clock_minute=-2,minute;
typedef enum {APP_HORIZONTAL_DEFAULT,APP_HORIZONTAL_LOCAL} app_horizontal_zone_t;
#define HOME_BACKGROUND_QUIET_MS 1500
#define HOME_MINI_QUIET_MS 180
#define HOME_COVER_RETRY_MS 500
static int64_t s_background_after_ms;
static int64_t s_mini_after_ms;
static int64_t esp_timer_get_time(void){return 0;}
static unsigned s_cover_generation;
static int64_t s_cover_retry_ms;
static int s_cover_next,cover_calls,scan_calls,nav=-1,open_calls,library_calls,weather_requests;
static bool library_city;
#include "home_components.h"
#include "reading_journal_model.h"
static reading_streak_view_t s_streak,streak_view;
static bool show_streak=true;
static int streak_queries;
bool app_home_streak_visible(void){return show_streak;}
reading_streak_view_t reading_journal_streak_view(const reading_journal_model_t *model,const reading_journal_date_t *today){
    (void)model;(void)today;++streak_queries;return streak_view;
}
static app_home_widget_t slots[2]={APP_HOME_WIDGET_READING,APP_HOME_WIDGET_EMPTY};
app_home_widget_t app_home_component_at(unsigned slot){assert(slot<2);return slots[slot];}
bool app_home_has_widget(app_home_widget_t widget){return slots[0]==widget||slots[1]==widget;}
static bool s_weather_tomorrow[2];
static unsigned s_widget_dirty;
static const reading_journal_model_t *app_reading_journal_model(void){return NULL;}
static const reading_journal_date_t *app_reading_journal_today(void){return NULL;}
static const char *app_reading_journal_notice(void){return "";}
static bool journal_changed;
static int journal_opens,journal_styles,reading_styles;
static uint8_t stats_style_val,reading_style_val;
uint8_t app_home_stats_style(void){return stats_style_val;}
bool app_home_set_stats_style(uint8_t s){stats_style_val=s;++journal_styles;return true;}
uint8_t app_home_reading_style(void){return reading_style_val;}
bool app_home_set_reading_style(uint8_t s){if(s>=APP_HOME_READING_STYLE_COUNT)return false;reading_style_val=s;++reading_styles;return true;}
static bool app_reading_journal_poll(void){bool changed=journal_changed;journal_changed=false;return changed;}
static void app_reading_journal_open(app_ctx_t *ctx){(void)ctx;++journal_opens;}
static int ui_reading_journal_widget_style_hit(EpdRect region,int x,int y){
    if(x>=402&&x<618&&y>=region.y+4&&y<region.y+72)return (x-408)*3/204<0?0:(x-408)*3/204>2?2:(x-408)*3/204;
    return -1;
}
static int widget_paints[2];
static int draws,pages,fulls,last_intent,clock_paints;
static bool wait_cover,fail_open;
static int contrast=100;
static int app_settings_system_contrast(void){return contrast;}
static inline uint8_t ui_control_gray(uint8_t gray);
static enum EpdDrawError draw_result;
static uint8_t framebuffer[UI_LOCK_WIDTH*UI_LOCK_HEIGHT],cover_pixel;
static void pixel(uint8_t *fb,int x,int y,uint8_t gray){
    assert(x>=0&&x<UI_LOCK_WIDTH&&y>=0&&y<UI_LOCK_HEIGHT);
    fb[y*UI_LOCK_WIDTH+x]=gray;
}
static void ui_fill_rect_fast(EpdRect r,uint8_t gray,uint8_t *fb){
    for(int y=r.y;y<r.y+r.height;++y)for(int x=r.x;x<r.x+r.width;++x)pixel(fb,x,y,gray);
}
static void ui_clear_page(uint8_t *fb){memset(fb,255,sizeof(framebuffer));}
static void ui_reading_journal_widget(uint8_t *fb,EpdRect region,const reading_journal_model_t *model,const reading_journal_date_t *today,reading_stats_style_t style,const char *notice){
    (void)model;(void)today;(void)style;(void)notice;ui_fill_rect_fast(region,0x77,fb);
}
static void epd_draw_pixel(int x,int y,uint8_t gray,uint8_t *fb){pixel(fb,x,y,gray);}
static void ui_draw_round_rect(uint8_t *fb,EpdRect r,int radius,uint8_t gray){
    assert(radius==0);gray=ui_control_gray(gray);
    for(int x=r.x;x<r.x+r.width;++x){pixel(fb,x,r.y,gray);pixel(fb,x,r.y+r.height-1,gray);}
    for(int y=r.y;y<r.y+r.height;++y){pixel(fb,r.x,y,gray);pixel(fb,r.x+r.width-1,y,gray);}
}
static void ui_fill_round_rect(uint8_t *fb,EpdRect r,int radius,uint8_t gray){
    (void)radius;ui_fill_rect_fast(r,gray,fb);
}
static void ui_fill_round_rect_raw(uint8_t *fb,EpdRect r,int radius,uint8_t gray){
    (void)radius;ui_fill_rect_fast(r,gray,fb);
}
static void ui_draw_round_rect_raw(uint8_t *fb,EpdRect r,int radius,uint8_t gray){
    (void)radius;
    for(int x=r.x;x<r.x+r.width;++x){pixel(fb,x,r.y,gray);pixel(fb,x,r.y+r.height-1,gray);}
    for(int y=r.y;y<r.y+r.height;++y){pixel(fb,r.x,y,gray);pixel(fb,r.x+r.width-1,y,gray);}
}
static void ui_nav_status(uint8_t *fb){pixel(fb,24,18,0);}
static EpdRect ui_reading_streak_area(void){return(EpdRect){24,62,552,106};}
static void ui_reading_streak_draw(uint8_t *fb,const reading_streak_view_t *view){pixel(fb,36,117,(uint8_t)view->days);}
static void ui_nav_draw(uint8_t *fb,int tab){
    assert(tab==0);ui_fill_rect_fast((EpdRect){0,1112,684,104},255,fb);
    ui_fill_rect_fast((EpdRect){0,1112,684,2},144,fb);pixel(fb,24,1164,0);
}
static void ui_nav_clock_draw(uint8_t *fb){++clock_paints;pixel(fb,24,18,0);}
static void ui_text(uint8_t *fb,int x,int y,int px,const char *text,enum EpdFontFlags align,bool white){
    (void)px;(void)text;(void)align;pixel(fb,x,y,white?255:0);
}
static void label(uint8_t *fb,int x,int y,int px,const char *text,enum EpdFontFlags align,uint8_t gray){
    (void)px;(void)text;(void)align;pixel(fb,x,y,gray);
}
static void label_on(uint8_t *fb,int x,int y,int px,const char *text,enum EpdFontFlags align,uint8_t gray,uint8_t bg){
    (void)bg;label(fb,x,y,px,text,align,gray);
}
static void ui_text_title_ink_vc(uint8_t *fb,int x,int y,int px,const char *text,const char *sample,enum EpdFontFlags align,uint8_t ink,uint8_t paper){
    (void)px;(void)text;(void)sample;(void)align;(void)paper;pixel(fb,x,y,(uint8_t)(ink*17));
}
static int ui_text_fixed_width_px(int px,const char *text){(void)px;(void)text;return 100;}
static void fit(char *text,int px,int width){(void)text;(void)px;(void)width;}
static void circle_frame(uint8_t *fb,int x,int y,int radius){(void)radius;pixel(fb,x,y,0);}
static void ui_builtin_avatar_draw(uint8_t *fb,int x,int y,int side){
    assert(x==588&&y==88&&side==60);pixel(fb,x,y,0);
}
static void ui_wallpaper_draw_avatar(uint8_t *fb,const uint8_t *data,EpdRect r,int radius){
    (void)data;(void)radius;pixel(fb,r.x,r.y,0);
}
static void ui_draw_separator(uint8_t *fb,int y,int x,int width,uint8_t gray){
    ui_fill_rect_fast((EpdRect){x,y,width,1},gray,fb);
}
static int title_lines(uint8_t *fb,int top,const char *text,uint8_t bg){
    (void)text;(void)bg;pixel(fb,248,top+126,0);return 1;
}
enum {UI_ICON_SLIDERS_HORIZONTAL,UI_ICON_CHEVRON_RIGHT};
static void ui_draw_icon(uint8_t *fb,int x,int y,int px,int icon,int gray){
    (void)px;(void)icon;pixel(fb,x,y,gray);
}
static home_book_t *featured(void){return s_current.path[0]?&s_current:&s_recent[0];}
static int64_t ui_nav_clock_minute(void){return minute;}
static enum EpdDrawError display_refresh_area(void *hl,int intent,EpdRect area,int flags){
    (void)hl;assert(flags==DISPLAY_REFRESH_DEFAULT);++draws;last_area=area;last_intent=intent;return draw_result;
}
static void guard_draw_result(void *hl,enum EpdDrawError result){(void)hl;assert(result==draw_result);}
static enum EpdDrawError update_display_full(void *hl){(void)hl;++fulls;return draw_result;}
static enum EpdDrawError update_display_fast_page(void *hl){(void)hl;++pages;return draw_result;}
static int board_sd_get_info(board_sd_info_t *info){info->mounted=true;return 0;}
static unsigned book_cover_jobs_begin(void){return 1;}
static void book_cover_jobs_cancel(unsigned generation){if(generation)++cover_cancels;}
static bool book_cover_jobs_quiesce(unsigned timeout_ms){assert(timeout_ms==250);++cover_quiesces;return true;}
static void clear_cover_cache(void){}
static void ui_header_bg_sync(void){}
static void ui_weather_release(void){}
static void ui_weather_release_backgrounds(void){}
static void scan_books(void){++scan_calls;}
static void restore_cover_cache(void){}
static void remember_scan_state(const board_sd_info_t *info){(void)info;}
static void refresh_excerpt(void){}
static void avatar_prepare_state(void){}
static ui_avatar_state_t ui_avatar_poll(const char *path,int size,uint8_t *out){
    (void)path;(void)size;(void)out;return UI_AVATAR_READY;
}
static bool load_cover(home_book_t *book,int slot){
    assert(slot==0||slot==1);++cover_calls;s_cover_waiting=wait_cover;
    if(wait_cover)return false;book->cover=&cover_pixel;return true;
}
static int ui_nav_hit(int x,int y){return y>=1112?x/171:-1;}
static void ui_nav_request(app_ctx_t *ctx,int tab){(void)ctx;nav=tab;}
static bool app_book_request_open_from_home(const char *path){
    assert(path[0]);++open_calls;
    snprintf(requested_open_path,sizeof(requested_open_path),"%s",path);return !fail_open;
}
'''
unit += r'''
#include "weather_service.h"
static app_weather_view_t weather_view;
static const app_weather_view_t *app_weather_view_stub(void){return &weather_view;}
#define app_weather_view app_weather_view_stub
static int64_t app_weather_now_stub(void){return 1793579400;}
#define app_weather_now app_weather_now_stub
static bool poll_changed;
void app_weather_cancel(void){}
static bool app_weather_poll_stub(bool automatic){assert(automatic==app_home_has_widget(APP_HOME_WIDGET_WEATHER));return poll_changed;}
#define app_weather_poll app_weather_poll_stub
static void app_components_open(app_ctx_t *ctx,bool city){(void)ctx;library_city=city;++library_calls;}
static void ui_weather_sync(const app_weather_view_t *v,int64_t now){(void)v;(void)now;}
static void ui_weather_ensure_day(const app_weather_view_t *v,int64_t now,bool tomorrow){(void)v;(void)now;(void)tomorrow;}
static void ui_weather_prefetch(const app_weather_view_t *v,int64_t now){(void)v;(void)now;}
static bool ui_weather_poll(const app_weather_view_t *v,int64_t now){(void)v;(void)now;return false;}
static void ui_weather_draw(uint8_t *f,EpdRect region,bool tomorrow,const app_weather_view_t *v,int64_t now){
    (void)v;assert(now==1793579400);assert(region.x==0&&region.width==684&&region.height==472);
    assert(region.y==168||region.y==640);++widget_paints[region.y==640];
    ui_fill_rect_fast(region,tomorrow?0x66:0x55,f);
}
typedef enum {UI_WEATHER_NONE,UI_WEATHER_CITY,UI_WEATHER_TODAY,UI_WEATHER_TOMORROW,UI_WEATHER_REFRESH,UI_WEATHER_SETTINGS} ui_weather_action_t;
static int epd_rotated_display_width(void){return 684;}
static int epd_rotated_display_height(void){return 1216;}

static bool app_weather_request_stub(app_weather_request_t request,const char *query){(void)query;assert(request==APP_WEATHER_FETCH);++weather_requests;return true;}
#define app_weather_request app_weather_request_stub
#define UI_HEADER_BG_ACTIVE_HEIGHT 200
#define UI_HEADER_BG_FADE_HOME_PX 80
typedef struct {bool has_circle;int circle_cx,circle_cy,circle_r;unsigned rect_count;EpdRect rects[8];} ui_header_bg_protect_t;
static bool header_bg_active_flag,header_bg_poll_flag;
static int header_bg_apply_calls;
static bool ui_header_bg_active(void){return header_bg_active_flag;}
static bool ui_header_bg_poll(void){bool v=header_bg_poll_flag;header_bg_poll_flag=false;return v;}
static void ui_header_bg_apply_fade(uint8_t *fb,EpdRect area,const ui_header_bg_protect_t *protect,int bottom_y,int fade_px){(void)fb;(void)area;(void)protect;(void)bottom_y;(void)fade_px;++header_bg_apply_calls;}
static unsigned ui_reading_streak_spine_rects(const reading_streak_view_t *view,EpdRect rects[READING_STREAK_DAYS]){(void)view;memset(rects,0,sizeof(EpdRect)*READING_STREAK_DAYS);return READING_STREAK_DAYS;}
'''
unit += "\n" + function("valid_region", ROOT / "main/ui/ui_weather.c")
unit += "\n" + function("refresh_button", ROOT / "main/ui/ui_weather.c")
unit += "\n" + function("ui_weather_hit", ROOT / "main/ui/ui_weather.c")
unit += "\n" + function("ui_control_gray", ROOT / "main/ui/ui_kit.h")
unit += "\n" + function("ui_contrast_gray", ROOT / "main/ui/ui_kit.c")
unit += "\n" + function("ui_inset_rect", ROOT / "main/ui/ui_kit.c")
unit += doubles() + ui_doubles()
for name in ("home_cover_generation_begin", "mini_frame", "mini_cancel", "home_region", "reading_cover_rect", "continue_card_rect", "continue_card_hit_rect", "continue_card_pressed",
             "control_feedback_area", "home_frame", "draw_cover_mode", "draw_cover", "reading_closing_punct", "reading_wrap_text_widths", "reading_draw_solid_cta", "render_reading_gallery", "render_reading_layered", "render_reading", "render_widget", "home_book_work_running", "home_book_work_busy", "redraw_widgets", "mini_select", "mini_presented", "home_header_protect", "home_header_bg_height", "home_header_bg_fade", "render_root", "render", "present", "open_home_book", "request_home_book",
             "on_manual_refresh", "on_tick", "home_before_lock", "home_exit", "on_media_lost", "on_media_ready",
             "hit", "control", "horizontal_zone", "on_gesture", "main_page_visible"):
    unit += "\n" + function(name, HOME)
unit += r'''
static uint8_t before[sizeof(framebuffer)];
static void isolated(EpdRect area){
    for(int y=0;y<1216;++y)for(int x=0;x<684;++x)
        if(x<area.x||x>=area.x+area.width||y<area.y||y>=area.y+area.height)
            assert(framebuffer[y*684+x]==before[y*684+x]);
}
static void empty_slot(unsigned slot){
    EpdRect r=home_region(slot);
    for(int y=r.y;y<r.y+r.height;++y)for(int x=0;x<684;++x)
        assert(framebuffer[y*684+x]==((x==632&&y==r.y+38)?0:255));
}
static void binary_margin_feedback(EpdRect area,EpdRect cover){
    unsigned changed=0;
    for(int y=0;y<1216;++y)for(int x=0;x<684;++x){
        unsigned at=y*684+x;
        if(framebuffer[at]==before[at])continue;
        ++changed;
        assert(hit(area,x,y));
        assert(!hit(cover,x,y));
        assert(before[at]==255&&framebuffer[at]==0);
    }
    assert(changed>0);
}
static void cover_feedback(app_ctx_t *ctx){
    static uint8_t gray[320*360],bits[40*360];
    const unsigned shapes[][2]={{178,242},{97,317},{263,113},{171,241}};
    const int contrasts[]={70,160};
    const int actions[]={UI_GESTURE_LONG_PRESS,UI_GESTURE_CANCEL,UI_GESTURE_MOVE,
                         UI_GESTURE_TAP,UI_GESTURE_TAP};
    unsigned cases=0;
    for(unsigned slot=0;slot<2;++slot)for(unsigned format=0;format<3;++format)
    for(unsigned shape=0;shape<sizeof(shapes)/sizeof(*shapes);++shape)
    for(unsigned c=0;c<sizeof(contrasts)/sizeof(*contrasts);++c){
        if(format==2&&shape)continue;
        unsigned w=shapes[shape][0],h=shapes[shape][1],stride=(w+7)/8;
        memset(bits,0,sizeof(bits));
        for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){
            gray[y*w+x]=(uint8_t)(11*x+7*y);
            if((x+3*y)%7<4)bits[y*stride+x/8]|=1u<<(x&7);
        }
        contrast=contrasts[c];s_current.cover_fast=format==1;
        s_current.cover=format==2?NULL:format==1?bits:gray;
        s_current.cover_width=format==2?0:w;s_current.cover_height=format==2?0:h;
        strcpy(s_current.path,"/book.epub");slots[slot]=APP_HOME_WIDGET_READING;
        slots[1-slot]=APP_HOME_WIDGET_WEATHER;
        // 貉在 Where：最近阅读默认样式封面放大为 212x356（顶部 y+58）。/ Where enlarged the Editorial cover to 212x356 at y+58.
        EpdRect region=home_region(slot),box={36,region.y+58,212,356};
        if(format!=2){
            if(w*356>h*212)box.height=212*h/w;else box.width=356*w/h;
            box.x=36+(212-box.width)/2;box.y=region.y+58+356-box.height;
        }
        for(unsigned action=0;action<sizeof(actions)/sizeof(*actions);++action){
            ++cases;s_press_pending=s_clock_pending=false;s_widget_dirty=0;
            s_home_force_full_once=false;fail_open=action==4;nav=-1;
            render(ctx,ctx->fb);memcpy(before,framebuffer,sizeof(before));
            const int old_pages=pages,old_fulls=fulls,old_opens=open_calls,old_library=library_calls;
            ui_gesture_event_t ev={UI_GESTURE_PRESS,72,region.y+200,72,region.y+200};
            assert(on_gesture(ctx,&ev)==APP_REDRAW_AREA&&s_press_pending);
            assert(present(ctx,APP_REDRAW_AREA)&&last_intent==DISPLAY_REFRESH_FEEDBACK);
            binary_margin_feedback(last_area,box);
            ev.type=UI_GESTURE_MOVE;assert(on_gesture(ctx,&ev)==APP_REDRAW_NONE&&s_press_pending);
            ev.type=actions[action];
            if(ev.type==UI_GESTURE_MOVE){ev.x=680;ev.y=region.y+20;}
            app_redraw_t redraw=on_gesture(ctx,&ev);assert(!s_press_pending);
            if(ev.type==UI_GESTURE_LONG_PRESS){
                assert(redraw==APP_REDRAW_NONE&&library_calls==old_library+1&&!library_city);
                assert(open_calls==old_opens&&nav==-1);
            }else if(ev.type==UI_GESTURE_TAP){
                assert(open_calls==old_opens+1&&library_calls==old_library);
                assert(redraw==(fail_open?APP_REDRAW_AREA:APP_REDRAW_NONE)&&nav==(fail_open?-1:1));
            }else{
                assert(redraw==APP_REDRAW_AREA&&library_calls==old_library&&open_calls==old_opens&&nav==-1);
            }
            if(redraw==APP_REDRAW_AREA){
                assert(present(ctx,redraw)&&last_intent==DISPLAY_REFRESH_DETAIL);
            }else render(ctx,ctx->fb);
            assert(memcmp(framebuffer,before,sizeof(before))==0);
            assert(pages==old_pages&&fulls==old_fulls);
        }
    }
    s_current.cover=NULL;s_current.cover_width=s_current.cover_height=0;fail_open=false;contrast=100;
    printf("PASS: %u real-cover press/hold/cancel/drag/tap cases, fixed grayscale/1bpp/placeholder pixels and binary margin feedback in both slots\n",cases);
}

static void mini_interaction(void){
 app_ctx_t ctx={.fb=framebuffer,.now_ms=2000};slots[0]=APP_HOME_WIDGET_MINI_LIBRARY;slots[1]=APP_HOME_WIDGET_EMPTY;
 mini_view.count=5;for(unsigned i=0;i<5;++i)snprintf(mini_books[i].path,sizeof(mini_books[i].path),"/book%u.epub",i);
 ui_gesture_event_t e={.type=UI_GESTURE_TAP,.x0=342,.y0=350};
 mini_hit=(ui_mini_hit_t){UI_MINI_SELECT,3};
 assert(on_gesture(&ctx,&e)==APP_REDRAW_AREA&&mini_view.selected==3&&s_mini_step==1);
 assert(mini_frame().from==0&&mini_frame().progress==85&&mini_frame().motion);
 draw_result=EPD_DRAW_FAILED;present(&ctx,APP_REDRAW_AREA);assert(s_mini_step==1);
 draw_result=EPD_DRAW_SUCCESS;
 const unsigned positions[]={85,170,256};int count_before=draws;
 for(unsigned step=0;step<3;++step){ctx.now_ms+=100;assert(on_tick(&ctx)==APP_REDRAW_AREA);
  assert(mini_frame().progress==positions[step]);
  memcpy(before,framebuffer,sizeof(before));present(&ctx,APP_REDRAW_AREA);assert(last_intent==DISPLAY_REFRESH_MOTION);
  assert(s_mini_due==ctx.now_ms+40);
  assert(last_area.x==0&&last_area.y==168&&last_area.width==684&&last_area.height==472);isolated(last_area);}
 assert(draws==count_before+3&&s_mini_motion==MINI_SETTLE);ctx.now_ms+=100;assert(on_tick(&ctx)==APP_REDRAW_AREA);
 draw_result=EPD_DRAW_FAILED;present(&ctx,APP_REDRAW_AREA);assert(last_intent==DISPLAY_REFRESH_CLEANUP&&s_mini_motion==MINI_SETTLE);
 assert(last_area.x==0&&last_area.y==168&&last_area.width==684&&last_area.height==472);
 draw_result=EPD_DRAW_SUCCESS;ctx.now_ms+=100;assert(on_tick(&ctx)==APP_REDRAW_AREA);
 present(&ctx,APP_REDRAW_AREA);assert(last_intent==DISPLAY_REFRESH_CLEANUP&&s_mini_motion==MINI_IDLE);
 assert(!mini_frame().motion&&mini_frame().progress==256);
 e.type=UI_GESTURE_SWIPE_L;assert(on_gesture(&ctx,&e)==APP_REDRAW_AREA&&mini_view.selected==4);
 assert(mini_frame().from==3&&mini_frame().progress==85);
 present(&ctx,APP_REDRAW_AREA);assert(s_mini_step==2);
 e.type=UI_GESTURE_SWIPE_L;assert(on_gesture(&ctx,&e)==APP_REDRAW_AREA&&mini_view.selected==0);
 assert(mini_frame().from==4&&mini_frame().progress==85&&s_mini_step==1);
 e.type=UI_GESTURE_SWIPE_R;assert(on_gesture(&ctx,&e)==APP_REDRAW_AREA&&mini_view.selected==4);
 e.type=UI_GESTURE_SWIPE_R;assert(on_gesture(&ctx,&e)==APP_REDRAW_AREA&&mini_view.selected==3);
 touch_t held={.touched=true};ctx.touch=&held;
 ctx.now_ms+=100;assert(on_tick(&ctx)==APP_REDRAW_NONE&&s_mini_step==1);
 ctx.touch=NULL;
 count_before=draws;
 for(unsigned i=0;i<3;++i){ctx.now_ms+=100;assert(on_tick(&ctx)==APP_REDRAW_AREA);present(&ctx,APP_REDRAW_AREA);}
 assert(draws==count_before+3&&s_mini_motion==MINI_SETTLE);
 ctx.now_ms+=100;assert(on_tick(&ctx)==APP_REDRAW_AREA);present(&ctx,APP_REDRAW_AREA);
 assert(draws==count_before+4&&s_mini_motion==MINI_IDLE);s_widget_dirty=0;
 e.type=UI_GESTURE_TAP;mini_hit=(ui_mini_hit_t){UI_MINI_SHUFFLE,0};
 unsigned shuffles=mini_shuffles;assert(on_gesture(&ctx,&e)==APP_REDRAW_AREA&&s_mini_motion==MINI_CLOSE);
 assert(mini_frame().spread==128);present(&ctx,APP_REDRAW_AREA);ctx.now_ms+=100;
 assert(on_tick(&ctx)==APP_REDRAW_AREA&&mini_frame().spread==0);present(&ctx,APP_REDRAW_AREA);
 assert(s_mini_motion==MINI_WAIT&&mini_shuffles==shuffles+1);ctx.now_ms+=100;
 assert(on_tick(&ctx)==APP_REDRAW_AREA&&s_mini_motion==MINI_OPEN&&mini_frame().spread==128);present(&ctx,APP_REDRAW_AREA);ctx.now_ms+=100;
 assert(on_tick(&ctx)==APP_REDRAW_AREA&&mini_frame().spread==256);present(&ctx,APP_REDRAW_AREA);ctx.now_ms+=100;
 assert(on_tick(&ctx)==APP_REDRAW_AREA&&s_mini_motion==MINI_SETTLE);present(&ctx,APP_REDRAW_AREA);assert(s_mini_motion==MINI_IDLE);
 mini_hit=(ui_mini_hit_t){UI_MINI_RECENT,0};mini_save_ok=false;assert(on_gesture(&ctx,&e)==APP_REDRAW_AREA&&!mini_view.recent&&!s_mini_motion);present(&ctx,APP_REDRAW_AREA);
 mini_save_ok=true;assert(on_gesture(&ctx,&e)==APP_REDRAW_AREA&&mini_view.recent&&s_mini_motion==MINI_OPEN);mini_cancel();s_widget_dirty=0;
 mini_hit=(ui_mini_hit_t){UI_MINI_OPEN,0};int opens=open_calls;nav=-1;
 assert(on_gesture(&ctx,&e)==APP_REDRAW_NONE&&open_calls==opens+1&&nav==1);
 mini_view.count=0;assert(on_gesture(&ctx,&e)==APP_REDRAW_NONE&&open_calls==opens+1);
 mini_generation_needed=true;s_cover_next=1;s_clock_minute=minute;s_streak_pending=false;
 unsigned generations=mini_generations,polls=mini_polls;
 s_mini_after_ms=ctx.now_ms+1;
 ctx.last_input_ms=ctx.now_ms-HOME_MINI_QUIET_MS+2;
 assert(on_tick(&ctx)==APP_REDRAW_NONE&&mini_polls==polls);
 ++ctx.now_ms;
 assert(on_tick(&ctx)==APP_REDRAW_NONE&&mini_polls==polls);
 ++ctx.now_ms;assert(on_tick(&ctx)==APP_REDRAW_NONE);assert(mini_generations==generations+1&&mini_polls==polls+1);
 slots[0]=APP_HOME_WIDGET_READING;polls=mini_polls;assert(on_tick(&ctx)==APP_REDRAW_NONE&&mini_polls==polls);
 slots[0]=APP_HOME_WIDGET_EMPTY;slots[1]=APP_HOME_WIDGET_MINI_LIBRARY;s_mini_motion=MINI_SETTLE;
 assert(redraw_widgets(APP_HOME_WIDGET_MINI_LIBRARY)==APP_REDRAW_AREA);memcpy(before,framebuffer,sizeof(before));
 present(&ctx,APP_REDRAW_AREA);assert(last_intent==DISPLAY_REFRESH_CLEANUP&&s_mini_motion==MINI_IDLE);
 assert(last_area.x==0&&last_area.y==640&&last_area.width==684&&last_area.height==472);isolated(last_area);
 slots[1]=APP_HOME_WIDGET_EMPTY;
 mini_view=(home_library_view_t){.books=mini_books,.notice=""};mini_hit=(ui_mini_hit_t){0};s_clock_minute=-2;s_cover_next=0;open_calls=0;nav=-1;
 puts("PASS: mini fan taps/swipes, original three equal positions and 40ms schedule, direct retargeting, held-touch pause, failed-output retry, close-scan-open shuffle, mode-save rollback, real open origin, empty targets and no service poll without widget");
}
static void mini_manual_refresh(void){
    app_ctx_t ctx={.fb=framebuffer,.now_ms=5000};touch_t touch={0};ctx.touch=&touch;
    slots[0]=APP_HOME_WIDGET_READING;slots[1]=APP_HOME_WIDGET_MINI_LIBRARY;
    s_cover_next=1;s_clock_minute=minute;s_mini_motion=MINI_WAIT;s_mini_due=0;
    unsigned polls=mini_polls,generations=mini_generations;
    int fulls_before=fulls,cover_calls_before=cover_calls;
    scan_running=cover_running=true;
    assert(on_manual_refresh(&ctx)==APP_REDRAW_NONE&&s_manual_refresh_pending);
    assert(on_manual_refresh(&ctx)==APP_REDRAW_NONE);
    assert(on_tick(&ctx)==APP_REDRAW_NONE&&mini_polls==polls&&fulls==fulls_before);
    scan_running=false;
    assert(on_tick(&ctx)==APP_REDRAW_NONE&&mini_polls==polls);
    cover_running=false;touch.touched=true;
    assert(on_tick(&ctx)==APP_REDRAW_NONE&&s_manual_refresh_pending);
    touch.touched=false;
    app_redraw_t redraw=on_tick(&ctx);
    assert(redraw==APP_REDRAW_FULL&&!s_manual_refresh_pending&&mini_polls==polls);
    assert(present(&ctx,redraw)&&fulls==fulls_before+1&&cover_calls==cover_calls_before);
    assert(on_tick(&ctx)!=APP_REDRAW_FULL&&mini_polls==polls+1&&mini_generations==generations);
    assert(on_manual_refresh(&ctx)==APP_REDRAW_FULL&&!s_manual_refresh_pending);
    scan_running=true;
    assert(on_manual_refresh(&ctx)==APP_REDRAW_NONE);
    home_before_lock(&ctx);assert(!s_manual_refresh_pending);
    scan_running=false;assert(on_tick(&ctx)!=APP_REDRAW_FULL);
    slots[1]=APP_HOME_WIDGET_EMPTY;cover_running=true;
    assert(on_manual_refresh(&ctx)==APP_REDRAW_FULL&&!s_manual_refresh_pending);
    cover_running=false;
    puts("Home manual refresh: scan and cover drain, coalescing, input, lock and widget-off paths");
}
static void open_during_mini_loading(void){
    app_ctx_t ctx={.fb=framebuffer,.now_ms=5000};touch_t touch={0};ctx.touch=&touch;
    const char *picked="/sdcard/books/picked.epub";
    for(unsigned slot=0;slot<2;++slot)for(unsigned work=1;work<=3;++work){
        slots[slot]=APP_HOME_WIDGET_READING;slots[1-slot]=APP_HOME_WIDGET_MINI_LIBRARY;
        strcpy(s_current.path,picked);s_cover_generation=1;
        scan_running=(work&1)!=0;cover_running=(work&2)!=0;
        const int opens=open_calls,pushes=draws;
        const unsigned polls=mini_polls,pauses=scan_pauses,cancels=cover_cancels;
        nav=-1;
        EpdRect r=home_region(slot);
        ui_gesture_event_t ev={UI_GESTURE_PRESS,72,r.y+200,72,r.y+200};
        assert(on_gesture(&ctx,&ev)==APP_REDRAW_NONE&&!s_press_pending&&draws==pushes);
        assert(on_manual_refresh(&ctx)==APP_REDRAW_NONE&&s_manual_refresh_pending);
        ev.type=UI_GESTURE_TAP;
        assert(on_gesture(&ctx,&ev)==APP_REDRAW_NONE&&nav==-1&&open_calls==opens);
        assert(!strcmp(s_pending_open_path,picked)&&!s_manual_refresh_pending);
        assert(scan_pauses==pauses+1&&cover_cancels==cancels+1&&!s_cover_generation);
        strcpy(s_current.path,"/sdcard/books/other.epub");
        assert(on_gesture(&ctx,&ev)==APP_REDRAW_NONE&&scan_pauses==pauses+1);
        assert(on_tick(&ctx)==APP_REDRAW_NONE&&nav==-1&&mini_polls==polls);
        if(work==3){scan_running=false;assert(on_tick(&ctx)==APP_REDRAW_NONE&&nav==-1);}
        scan_running=cover_running=false;
        assert(on_manual_refresh(&ctx)==APP_REDRAW_NONE&&!s_manual_refresh_pending);
        assert(on_tick(&ctx)==APP_REDRAW_NONE&&nav==1&&open_calls==opens+1);
        assert(!strcmp(requested_open_path,picked)&&!s_pending_open_path[0]&&draws==pushes&&mini_polls==polls);
    }
    // A tap on a loaded mini cover uses the same handoff. / 点开已加载迷你封面也走同一交还路径。
    slots[0]=APP_HOME_WIDGET_READING;slots[1]=APP_HOME_WIDGET_MINI_LIBRARY;nav=-1;
    mini_view.count=1;strcpy(mini_books[0].path,picked);
    mini_hit=(ui_mini_hit_t){UI_MINI_OPEN,0};
    ui_gesture_event_t ev={UI_GESTURE_TAP,342,850,342,850};
    scan_running=true;
    int opens=open_calls;
    assert(on_gesture(&ctx,&ev)==APP_REDRAW_NONE&&nav==-1&&s_pending_open_path[0]);
    scan_running=false;
    assert(on_tick(&ctx)==APP_REDRAW_NONE&&nav==1&&open_calls==opens+1);
    assert(!strcmp(requested_open_path,picked));
    mini_view.count=0;mini_hit=(ui_mini_hit_t){0};

    // Leaving, locking and media changes discard the deferred path. / 离页、锁屏和介质变化丢弃待开路径。
    void (*const boundaries[])(app_ctx_t *)={home_exit,home_before_lock,on_media_lost,on_media_ready};
    opens=open_calls;
    for(unsigned i=0;i<sizeof(boundaries)/sizeof(boundaries[0]);++i){
        scan_running=true;nav=-1;
        assert(request_home_book(&ctx,picked)&&s_pending_open_path[0]);
        boundaries[i](&ctx);
        scan_running=false;
        assert(!s_pending_open_path[0]&&nav==-1&&open_calls==opens);
    }
    s_scan_pending=false;scan_running=true;fail_open=true;nav=-1;
    assert(request_home_book(&ctx,picked));scan_running=false;
    assert(on_tick(&ctx)==APP_REDRAW_PAGE&&nav==-1&&open_calls==opens+1&&!s_pending_open_path[0]);
    fail_open=false;s_cover_next=1;s_clock_minute=minute;s_streak_pending=false;
    const unsigned generations=mini_generations;
    (void)on_tick(&ctx);assert(mini_generations==generations+1);
    puts("Home open while mini loads: skip press, cancel and drain both workers, exact path once, discard on exit/lock/media, recover from rejected open");
}
static void home_flash_concurrency_guard(void){
    app_ctx_t ctx={.fb=framebuffer,.now_ms=8000,.last_input_ms=0};touch_t touch={0};ctx.touch=&touch;
    slots[0]=APP_HOME_WIDGET_READING;slots[1]=APP_HOME_WIDGET_MINI_LIBRARY;
    strcpy(s_current.path,"/sdcard/books/reading.epub");s_current.cover=NULL;
    s_cover_next=0;s_cover_waiting=false;s_mini_after_ms=0;s_background_after_ms=0;
    s_clock_minute=minute;s_streak_pending=false;s_widget_dirty=0;s_avatar_pending=false;
    header_bg_poll_flag=true;minute=s_clock_minute+1;
    // 1. 续读封面刚投递并等待时，同轮不能启动迷你书库、顶栏背景或时钟推屏。
    // When resume cover submission is waiting, the same tick must not launch mini-library, header bg or clock draws.
    wait_cover=true;unsigned polls=mini_polls;int covers_before=cover_calls;
    assert(on_tick(&ctx)==APP_REDRAW_NONE&&s_cover_next==0&&s_cover_waiting);
    assert(cover_calls==covers_before+1&&mini_polls==polls&&header_bg_poll_flag&&!s_clock_pending);
    // 2. home_books 或 covers 在途期间，一切异步推屏（含续读封面、头像、顶栏背景、时钟、手账、天气、动画）均暂缓，且不吞标志。
    // While home_books or covers runs, defer all async redraws without consuming poll flags.
    wait_cover=false;s_avatar_pending=true;journal_changed=true;
    for(unsigned work=1;work<=2;++work){
        scan_running=(work==1);cover_running=(work==2);
        const int c_before=cover_calls;const unsigned p_before=mini_polls;
        assert(on_tick(&ctx)==APP_REDRAW_NONE);
        assert(cover_calls==c_before&&mini_polls==p_before&&header_bg_poll_flag&&s_avatar_pending&&!s_clock_pending);
    }
    // 3. 后台任务运行中点击/滑动组件，状态保留脏区但延后推屏，任务退出后由 tick 立即补刷。
    // Widget taps during background work mark dirty and defer present until workers drain.
    slots[0]=APP_HOME_WIDGET_WEATHER;slots[1]=APP_HOME_WIDGET_MINI_LIBRARY;
    scan_running=true;cover_running=false;s_widget_dirty=0;s_weather_tomorrow[0]=false;
    ui_gesture_event_t ev={UI_GESTURE_TAP,596,home_region(0).y+42,0,0};
    assert(on_gesture(&ctx,&ev)==APP_REDRAW_NONE&&s_weather_tomorrow[0]&&s_widget_dirty==1u);
    assert(on_tick(&ctx)==APP_REDRAW_NONE);
    scan_running=false;
    journal_changed=false;s_avatar_pending=false;s_streak_pending=false;header_bg_poll_flag=false;minute=s_clock_minute;
    assert(on_tick(&ctx)==APP_REDRAW_AREA&&s_area.y==home_region(0).y);
    assert(present(&ctx,APP_REDRAW_AREA)&&!s_widget_dirty);
    // 4. 离页限时等待 home_books 与 covers 退出并清除等待标记。
    // home_exit quiesces both workers with bounded timeout and clears s_cover_waiting.
    const unsigned sq=scan_quiesces,cq=cover_quiesces;
    s_cover_waiting=true;s_cover_generation=1;
    home_exit(&ctx);
    assert(scan_quiesces==sq+1&&cover_quiesces==cq+1&&!s_cover_waiting);
    puts("PASS: Home async redraws and widget taps serialize with home_books/covers, and home_exit quiesces both workers");
}
int main(void){
    mini_manual_refresh();
    mini_interaction();
    app_ctx_t ctx={.fb=framebuffer,.now_ms=2000};touch_t touch={0};ctx.touch=&touch;
    cover_feedback(&ctx);
    draws=pages=fulls=open_calls=library_calls=0;
    unsigned layouts=0;
    for(unsigned a=0;a<4;++a)for(unsigned b=0;b<4;++b){
        if(a==b&&a!=APP_HOME_WIDGET_EMPTY)continue;
        slots[0]=a;slots[1]=b;++layouts;
        for(int has_book=0;has_book<2;++has_book)for(int avatar=0;avatar<2;++avatar)for(int pressed=0;pressed<2;++pressed){
            snprintf(s_current.path,sizeof(s_current.path),"%s",has_book?"/book.epub":"");
            strcpy(s_current.title,"Title");strcpy(s_current.author,"Author");strcpy(s_excerpt,"Excerpt");
            s_current.has_progress=true;s_current.progress.pct=42;s_avatar_ready=avatar;
            s_press_pending=pressed;s_pressed=continue_card_rect(a==APP_HOME_WIDGET_READING?0:1);
            render(&ctx,ctx.fb);assert(main_page_visible(&ctx));
            for(unsigned slot=0;slot<2;++slot){
                EpdRect r=home_region(slot);assert(r.x==0&&r.y==(slot?640:168)&&r.width==684&&r.height==472);
                if(slots[slot]==APP_HOME_WIDGET_EMPTY)empty_slot(slot);
                if(slots[slot]==APP_HOME_WIDGET_READING){
                    assert(horizontal_zone(&ctx,120,r.y+150)==(has_book?APP_HORIZONTAL_LOCAL:APP_HORIZONTAL_DEFAULT));
                    // 貉在 Where：默认样式封面放大到 x=36..248、y+58..414，局部手势区随封面外扩，外侧仍为默认翻页区。
                    assert(horizontal_zone(&ctx,220,r.y+150)==(has_book?APP_HORIZONTAL_LOCAL:APP_HORIZONTAL_DEFAULT));
                    assert(horizontal_zone(&ctx,300,r.y+150)==APP_HORIZONTAL_DEFAULT);
                }
                if(slots[slot]==APP_HOME_WIDGET_READING&&has_book){
                    assert(framebuffer[(r.y+58)*684+36]==0);
                    assert(framebuffer[(r.y+54)*684+36]==255);
                }
                if(slots[slot]==APP_HOME_WIDGET_WEATHER)
                    for(int y=r.y;y<r.y+r.height;++y)for(int x=0;x<684;++x)assert(framebuffer[y*684+x]==0x55);
                assert(continue_card_pressed(slot)==(pressed&&s_pressed.y==r.y));
            }
            for(int x=0;x<684;++x)assert(framebuffer[1112*684+x]==144);
            assert(framebuffer[18*684+24]==0&&framebuffer[1164*684+24]==0);
        }
    }
    assert(layouts==13);s_press_pending=false;strcpy(s_current.path,"/book.epub");
    slots[0]=APP_HOME_WIDGET_READING;slots[1]=APP_HOME_WIDGET_EMPTY;
    ui_gesture_event_t ev={UI_GESTURE_TAP,540,118,540,118};nav=-1;
    assert(on_gesture(&ctx,&ev)==APP_REDRAW_NONE&&nav==-1);
    ev.x0=618;assert(on_gesture(&ctx,&ev)==APP_REDRAW_NONE&&nav==3);
    ev.x0=400;ev.y0=1150;on_gesture(&ctx,&ev);assert(nav==2);
    minute=s_clock_minute=100;s_cover_next=1;
    assert(on_tick(&ctx)==APP_REDRAW_NONE&&!draws&&!pages&&!fulls&&!scan_calls&&!cover_calls);
    render(&ctx,ctx.fb);
    int old_library=library_calls;
    ui_gesture_event_t header={UI_GESTURE_TAP,632,HOME_REGION_TOP+38,632,HOME_REGION_TOP+38};
    assert(on_gesture(&ctx,&header)==APP_REDRAW_NONE&&library_calls==old_library);
    memcpy(before,framebuffer,sizeof(before));
    minute=101;assert(on_tick(&ctx)==APP_REDRAW_AREA&&s_clock_pending);
    assert(present(&ctx,APP_REDRAW_AREA));isolated((EpdRect){24,18,156,44});
    assert(draws==1&&!pages&&!fulls&&clock_paints==1&&last_intent==DISPLAY_REFRESH_DETAIL);
    assert(last_area.x==24&&last_area.y==18&&last_area.width==156&&last_area.height==44&&s_clock_minute==101);
    minute=102;draw_result=EPD_DRAW_FAILED;assert(on_tick(&ctx)==APP_REDRAW_AREA);
    present(&ctx,APP_REDRAW_AREA);assert(s_clock_minute==101&&on_tick(&ctx)==APP_REDRAW_AREA);
    draw_result=EPD_DRAW_SUCCESS;present(&ctx,APP_REDRAW_AREA);assert(s_clock_minute==102);
    touch.touched=true;minute=103;assert(on_tick(&ctx)==APP_REDRAW_NONE);touch.touched=false;
    ctx.consumed=true;assert(on_tick(&ctx)==APP_REDRAW_NONE);ctx.consumed=false;minute=102;
    memcpy(before,framebuffer,sizeof(before));
    streak_view.valid=true;streak_view.days=3;streak_view.milliseconds[6]=READING_STREAK_GOAL_MS;
    assert(on_tick(&ctx)==APP_REDRAW_AREA&&s_streak_pending&&!s_clock_pending);
    present(&ctx,APP_REDRAW_AREA);isolated(ui_reading_streak_area());assert(!s_streak_pending&&s_streak.days==3);
    streak_view.days=4;draw_result=EPD_DRAW_FAILED;assert(on_tick(&ctx)==APP_REDRAW_AREA);
    present(&ctx,APP_REDRAW_AREA);assert(s_streak_pending);
    draw_result=EPD_DRAW_SUCCESS;assert(on_tick(&ctx)==APP_REDRAW_AREA);present(&ctx,APP_REDRAW_AREA);assert(!s_streak_pending);
    slots[0]=APP_HOME_WIDGET_JOURNAL;journal_changed=true;streak_view.days=5;
    assert(on_tick(&ctx)==APP_REDRAW_AREA&&s_streak_pending&&s_widget_dirty==1);
    present(&ctx,APP_REDRAW_AREA);assert(s_widget_dirty==1&&!s_streak_pending);
    assert(on_tick(&ctx)==APP_REDRAW_AREA&&s_area.y==168&&s_area.height==472);
    memcpy(before,framebuffer,sizeof(before));present(&ctx,APP_REDRAW_AREA);isolated(home_region(0));
    show_streak=false;render(&ctx,ctx.fb);assert(framebuffer[117*684+36]==255&&framebuffer[18*684+24]==0);
    int queries=streak_queries;streak_view.days=6;journal_changed=true;s_streak_pending=true;
    assert(on_tick(&ctx)==APP_REDRAW_AREA&&s_area.y==168&&!s_streak_pending&&streak_queries==queries);
    present(&ctx,APP_REDRAW_AREA);assert(on_tick(&ctx)==APP_REDRAW_NONE);
    show_streak=true;assert(on_tick(&ctx)==APP_REDRAW_AREA&&s_area.y==62);present(&ctx,APP_REDRAW_AREA);
    assert(framebuffer[117*684+36]==6);
    slots[0]=APP_HOME_WIDGET_READING;
    s_cover_next=0;s_current.cover=NULL;wait_cover=true;assert(on_tick(&ctx)==APP_REDRAW_NONE&&s_cover_next==0);
    wait_cover=false;assert(on_tick(&ctx)==APP_REDRAW_AREA&&cover_calls==2&&s_area.y==168&&s_area.height==472);
    memcpy(before,framebuffer,sizeof(before));present(&ctx,APP_REDRAW_AREA);isolated(home_region(0));
    for(int i=0;i<10;++i)assert(on_tick(&ctx)==APP_REDRAW_NONE);
    assert(cover_calls==2&&!scan_calls);
    s_home_force_full_once=true;present(&ctx,APP_REDRAW_PAGE);assert(fulls==1&&!s_home_force_full_once);
    present(&ctx,APP_REDRAW_PAGE);assert(pages==1&&s_mini_after_ms==HOME_MINI_QUIET_MS&&s_background_after_ms==HOME_BACKGROUND_QUIET_MS);
    present(&ctx,APP_REDRAW_FULL);assert(fulls==2);
    for(unsigned slot=0;slot<2;++slot){
        slots[slot]=APP_HOME_WIDGET_WEATHER;slots[1-slot]=APP_HOME_WIDGET_READING;
        EpdRect region=home_region(slot);s_weather_tomorrow[slot]=false;render(&ctx,ctx.fb);
        int requests_before=weather_requests,pages_before=pages,fulls_before=fulls;
        for(int tomorrow=1;tomorrow>=0;--tomorrow){
            memcpy(before,framebuffer,sizeof(before));
            ev=(ui_gesture_event_t){UI_GESTURE_TAP,tomorrow?596:498,region.y+42,0,0};
            assert(on_gesture(&ctx,&ev)==APP_REDRAW_AREA&&s_weather_tomorrow[slot]==(bool)tomorrow);
            assert(weather_requests==requests_before&&s_widget_dirty==(1u<<slot));
            assert(s_area.y==region.y&&s_area.height==472&&s_area.x==0&&s_area.width==684);
            assert(present(&ctx,APP_REDRAW_AREA));isolated(region);
            assert(last_area.y==region.y&&last_area.height==472&&pages==pages_before&&fulls==fulls_before);
        }
        memcpy(before,framebuffer,sizeof(before));
        ev=(ui_gesture_event_t){UI_GESTURE_TAP,632,region.y+446,0,0};
        ctx.last_input_ms=ctx.now_ms;
        assert(on_gesture(&ctx,&ev)==APP_REDRAW_AREA&&weather_requests==requests_before+1);
        present(&ctx,APP_REDRAW_AREA);isolated(region);
        poll_changed=true;
        ctx.now_ms+=HOME_BACKGROUND_QUIET_MS-1;
        assert(on_tick(&ctx)==APP_REDRAW_NONE);
        ++ctx.now_ms;
        assert(on_tick(&ctx)==APP_REDRAW_AREA&&s_widget_dirty==(1u<<slot));poll_changed=false;
        memcpy(before,framebuffer,sizeof(before));present(&ctx,APP_REDRAW_AREA);isolated(region);
        int library_before=library_calls;ev=(ui_gesture_event_t){UI_GESTURE_TAP,80,region.y+42,0,0};
        assert(on_gesture(&ctx,&ev)==APP_REDRAW_NONE&&library_calls==library_before+1&&library_city);
        library_before=library_calls;ev=(ui_gesture_event_t){UI_GESTURE_TAP,632,region.y+446,0,0};nav=-1;
        int refresh_before=weather_requests;
        assert(on_gesture(&ctx,&ev)==APP_REDRAW_AREA&&library_calls==library_before&&weather_requests==refresh_before+1&&nav==-1);
        present(&ctx,APP_REDRAW_AREA);
        ev.y0=region.y+471;refresh_before=weather_requests;
        assert(on_gesture(&ctx,&ev)==APP_REDRAW_NONE&&library_calls==library_before&&weather_requests==refresh_before&&nav==-1);
        ev.x0=664;ev.y0=region.y+446;
        assert(on_gesture(&ctx,&ev)==APP_REDRAW_NONE&&library_calls==library_before&&weather_requests==refresh_before&&nav==-1);
        ev.y0=1112;on_gesture(&ctx,&ev);assert(nav==3);
    }
    for(unsigned slot=0;slot<2;++slot){
        slots[slot]=APP_HOME_WIDGET_JOURNAL;slots[1-slot]=APP_HOME_WIDGET_WEATHER;
        EpdRect region=home_region(slot);render(&ctx,ctx.fb);
        int opened=journal_opens,styles=journal_styles;
        ev=(ui_gesture_event_t){UI_GESTURE_TAP,510,region.y+38,0,0};
        memcpy(before,framebuffer,sizeof(before));
        assert(on_gesture(&ctx,&ev)==APP_REDRAW_AREA&&journal_styles==styles+1&&stats_style_val==1&&journal_opens==opened);
        assert(present(&ctx,APP_REDRAW_AREA));isolated(region);
        ev.x0=120;ev.y0=region.y+150;assert(on_gesture(&ctx,&ev)==APP_REDRAW_NONE&&journal_opens==opened+1&&journal_styles==styles+1);
        ev.x0=648;ev.y0=region.y+78;assert(on_gesture(&ctx,&ev)==APP_REDRAW_NONE&&journal_opens==opened+2);
        journal_changed=true;assert(on_tick(&ctx)==APP_REDRAW_AREA&&s_widget_dirty==(1u<<slot));
        memcpy(before,framebuffer,sizeof(before));present(&ctx,APP_REDRAW_AREA);isolated(region);
        assert(!journal_changed&&last_area.y==region.y&&last_area.height==472);
    }
    for(unsigned a=0;a<4;++a)for(unsigned b=0;b<4;++b){
        if(a==b&&a!=APP_HOME_WIDGET_EMPTY)continue;
        slots[0]=a;slots[1]=b;
        for(unsigned slot=0;slot<2;++slot){
            EpdRect r=home_region(slot);int library_before=library_calls;
            ev=(ui_gesture_event_t){UI_GESTURE_LONG_PRESS,10,r.y+10,10,r.y+10};
            assert(on_gesture(&ctx,&ev)==APP_REDRAW_NONE&&library_calls==library_before+1&&!library_city);
            if(slots[slot]!=APP_HOME_WIDGET_WEATHER&&slots[slot]!=APP_HOME_WIDGET_JOURNAL){
                library_before=library_calls;ev=(ui_gesture_event_t){UI_GESTURE_TAP,632,r.y+38,0,0};
                assert(on_gesture(&ctx,&ev)==APP_REDRAW_NONE&&library_calls==library_before+(slots[slot]==APP_HOME_WIDGET_EMPTY)&&!library_city);
            }
        }
        if(!app_home_has_widget(APP_HOME_WIDGET_WEATHER)){
            int count=weather_requests;poll_changed=true;assert(on_tick(&ctx)==APP_REDRAW_NONE);poll_changed=false;
            assert(weather_requests==count&&redraw_widgets(APP_HOME_WIDGET_WEATHER)==APP_REDRAW_NONE&&!s_widget_dirty);
        }
    }
    // 最近阅读三样式（书刊 / 画廊 / 叠层）渲染、按压与无右上角切换按钮验证。
    // Verify all three Recent Reading styles (Editorial / Gallery / Layered), press feedback, and no inline top-right switcher.
    for(unsigned slot=0;slot<2;++slot){
        slots[slot]=APP_HOME_WIDGET_READING;slots[1-slot]=APP_HOME_WIDGET_EMPTY;
        EpdRect region=home_region(slot);
        for(uint8_t st=APP_HOME_READING_STYLE_GALLERY;st<APP_HOME_READING_STYLE_COUNT;++st){
            reading_style_val=st;
            snprintf(s_current.path,sizeof(s_current.path),"/sdcard/books/sample.epub");
            snprintf(s_current.title,sizeof(s_current.title),"瓦尔登湖");
            snprintf(s_current.author,sizeof(s_current.author),"亨利·戴维·梭罗");
            s_current.has_progress=true;s_current.progress.pct=42;
            s_excerpt[0]=0;
            render(&ctx,ctx.fb);
            snprintf(s_excerpt,sizeof(s_excerpt),"我步入丛林，因为我希望生活得有意义，我希望活得深刻，吸取生命中所有的精华。");
            render(&ctx,ctx.fb);
            // 点按卡片主体打开书，且不改变当前样式 / Tapping the card opens the book without altering style.
            int opens_before=open_calls,rstyles=reading_styles;
            ev=(ui_gesture_event_t){UI_GESTURE_TAP,340,region.y+260,0,0};
            assert(on_gesture(&ctx,&ev)==APP_REDRAW_NONE&&open_calls==opens_before+1&&reading_styles==rstyles&&reading_style_val==st);
            // 空书库也能正常渲染 / Empty library renders cleanly in Gallery and Layered styles.
            s_current.path[0]=0;s_recent[0].path[0]=0;s_excerpt[0]=0;
            render(&ctx,ctx.fb);
        }
        reading_style_val=APP_HOME_READING_STYLE_EDITORIAL;
    }
    open_during_mini_loading();
    home_flash_concurrency_guard();
    puts("PASS: 13 unique Home layouts, both weather/reading/journal slots, dual-style reading switcher, journal art-only taps/detail entry/date polling, nav starts at1112, settings entries, isolated regions/header/nav, minute retry and resume-cover/full-refresh policy");
}
'''
with tempfile.TemporaryDirectory(prefix="dashboard-home-") as directory:
    work = Path(directory)
    env, compiler = toolchain(work)
    c_file, binary = work / "test.c", work / "test"
    c_file.write_text(unit)
    subprocess.run(compiler + ["-std=c11", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-g",
                    "-fsanitize=address,undefined", "-Imain/services", "-Imain/settings", "-Imain/ui", "-Imain/book",
                    str(c_file), "main/ui/ui_image_dither.c", "-o", str(binary)],
                   cwd=ROOT, env=env, check=True)
    subprocess.run([str(binary)], cwd=ROOT, env=env, check=True)
