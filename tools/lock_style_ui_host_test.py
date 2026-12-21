#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 chopper1026
# SPDX-License-Identifier: GPL-3.0-only
"""中文：验证实际壁纸主页和相册、100–200%字号、失败处理和延迟图片结果。
English: Actual wallpaper overview and album, 100–200% fonts, failures and deferred images."""
import argparse
from pathlib import Path
import re,json
import file_ui_host_test as native
import reader_title_style_preview as host
from ticket_background_ui_host_test import branch
from home_cover_cache_host_test import sd_path_test_source
ROOT=Path(__file__).resolve().parents[1]

def unit(assets=None):
    code=native.unit().split('typedef struct {char path[288];',1)[0]
    code+='\n#define HOST_ASSETS '+json.dumps(str(assets.resolve()) if assets else '')+'\n'
    code+='\n'+re.sub(r'^#(?:include|pragma)[^\n]*\n','',(ROOT/'main/services/lock_style_images.h').read_text(),flags=re.M)
    code+='\n#include "book/book_lock_cover.h"\n'
    settings_header=(ROOT/'main/settings/settings.h').read_text()
    code+='\n'+settings_header[settings_header.index('typedef enum {\n    APP_OFF_SYSTEM'):settings_header.index('/// 与浅睡锁屏独立')]
    code+=r'''
static app_shutdown_wallpaper_t off_value={.show_hint=1};
static bool off_job,off_ready,off_result_ok=true,off_commit_failure;
static unsigned off_requests,off_cancels;
static const app_shutdown_wallpaper_t *app_settings_shutdown_wallpaper(void){return &off_value;}
static bool app_settings_set_shutdown_wallpaper(const app_shutdown_wallpaper_t *v){if(off_commit_failure)return false;off_value=*v;return true;}
static bool mm_free(void *p){free(p);return true;}
static void shutdown_wallpaper_cancel(void){++off_cancels;off_job=off_ready=false;}
static app_shutdown_wallpaper_t off_candidate;
static void shutdown_wallpaper_request(const app_shutdown_wallpaper_t *v,bool rebuild){off_candidate=*v;off_candidate.image_id=42;off_job=true;off_ready=false;++off_requests;(void)rebuild;}
static bool shutdown_wallpaper_take(app_shutdown_wallpaper_t *v,bool *ok,uint8_t **thumb){if(!off_job||!off_ready)return false;off_job=false;*v=off_candidate;*ok=off_result_ok;*thumb=*ok?malloc(160*284/2):NULL;if(*thumb)memset(*thumb,0x99,160*284/2);return true;}
static const char *shutdown_wallpaper_error(void){return "TF卡未就绪";}
#define APP_BOOKMARK_MODE_CROP 0
static unsigned bookmark_prepares;static bool bookmark_prepare_crop;
static void book_lock_bookmark_prepare_mode(const char *path,bool crop_to_fill){
 (void)path;++bookmark_prepares;bookmark_prepare_crop=crop_to_fill;
}
static uint8_t selected_style=1;
enum {APP_LOCK_STYLE_BOOK_COVER=6};
static unsigned ticket_choice,calendar_choice,writes,requests,revision,cache_epoch,progress_revision,collage_revision;
static unsigned face_prepares,pauses,scans,cover_prepares;
static unsigned cover_labels,cover_main,cover_framing;
static bool cover_missing;
bool book_lock_cover_preview(uint8_t *pixels,bool crop){
 ++cover_prepares;if(cover_missing)return false;
 if(crop)memset(pixels,0x88,BOOK_LOCK_PREVIEW_BYTES);
 else{memset(pixels,255,BOOK_LOCK_PREVIEW_BYTES);
 for(int y=30;y<240;++y)memset(pixels+y*80+9,0x66,62);}
 return true;
}
static unsigned state_calls,complete_on_state_call,complete_ready_mask;
static unsigned ready_mask=~0u;
static bool catalogue_changed,ticket_preview_failed;
static time_t fake_time=1794355200;
static time_t host_time(time_t *p){if(p)*p=fake_time;return fake_time;}
#define time host_time
static bool failed_save,available=true,images_ready=true,images_fail;
static bool complete_during_state;
static char wallpaper[288]="/sdcard/pictures/wallpapers/00 远山.jpg",bookmark[288]="/sdcard/pictures/covers/10.png";
static uint8_t fixture[342*608/2],small_fixture[2][3][160*284/2];
static bool fixture_read(const char *name,uint8_t *out,unsigned ow,unsigned oh){
 if(!HOST_ASSETS[0])return false;
 char path[2048];snprintf(path,sizeof(path),"%s/%s.gray",HOST_ASSETS,name);
 FILE *f=fopen(path,"rb");if(!f)return false;uint32_t wh[2];assert(fread(wh,4,2,f)==2);
 uint8_t *gray=malloc((size_t)wh[0]*wh[1]);assert(gray&&fread(gray,1,(size_t)wh[0]*wh[1],f)==(size_t)wh[0]*wh[1]);fclose(f);
 for(unsigned y=0;y<oh;++y)for(unsigned x=0;x<ow;x+=2){
  unsigned sy=y*wh[1]/oh,a=gray[sy*wh[0]+x*wh[0]/ow]/17,b=gray[sy*wh[0]+(x+1)*wh[0]/ow]/17;
  out[(y*ow+x)/2]=a|(b<<4);
 }
 free(gray);return true;
}
static void fixture_frame(uint8_t *fb,const char *name,int gray){
 uint8_t *p=malloc(684u*1216u/2);assert(p);
 if(!fixture_read(name,p,684,1216)){memset(fb,gray,684u*1216u/2);free(p);return;}
 for(int y=0;y<1216;++y)for(int x=0;x<684;++x){unsigned at=y*684+x;epd_draw_pixel(x,y,((p[at/2]>>((at&1)*4))&15)*17,fb);}free(p);
}
static int app_settings_ticket_background(void){return ticket_choice;}
static int app_settings_calendar_style(void){return calendar_choice;}
static uint8_t app_settings_lock_style(void){return selected_style;}
static unsigned wallpaper_mode;
static unsigned refresh_masks[2];
static bool app_settings_wallpaper_refresh_selectable(bool off,uint8_t style){
 return off?style!=APP_OFF_COLLAGE&&(style!=APP_OFF_TICKET||off_value.ticket_background):
     style!=2&&style!=3&&(style!=0||ticket_choice);
}
static bool app_settings_wallpaper_fast(bool off,uint8_t style){return (refresh_masks[off]&(1u<<style))!=0;}
static bool app_settings_set_wallpaper_fast(bool off,uint8_t style,bool fast){
 assert(app_settings_wallpaper_refresh_selectable(off,style));
 if(failed_save)return false;
 if(fast)refresh_masks[off]|=1u<<style;else refresh_masks[off]&=~(1u<<style);
 return true;
}
static bool lock_cover_crop,clock_landscape;
static bool app_settings_clock_landscape(void){return clock_landscape;}
static bool app_settings_lock_cover_crop(void){return lock_cover_crop;}
typedef int app_wallpaper_mode_t;
static const char *app_settings_wallpaper_path(void){return wallpaper;}
static int app_settings_wallpaper_mode(void){return (int)wallpaper_mode;}
static bool app_settings_set_wallpaper_mode(int mode){if(mode>1||failed_save)return false;wallpaper_mode=(unsigned)mode;return true;}
static const char *app_settings_bookmark_path(void){return bookmark;}
typedef int app_bookmark_mode_t;
static unsigned bookmark_mode;
static int app_settings_bookmark_mode(void){return (int)bookmark_mode;}
static bool app_settings_set_bookmark_mode(int mode){if(mode>1||failed_save)return false;bookmark_mode=(unsigned)mode;return true;}
static bool app_settings_select_lock(uint8_t style,const char *path,unsigned option){
 ++writes;if(failed_save)return false;selected_style=style;
 if(style==0)ticket_choice=option;if(style==4)calendar_choice=option;
 if(style==5)clock_landscape=option!=0;
 if(style==APP_LOCK_STYLE_BOOK_COVER)lock_cover_crop=option!=0;
 if(style==1){snprintf(wallpaper,sizeof(wallpaper),"%s",path);wallpaper_mode=option;}
 if(style==3){snprintf(bookmark,sizeof(bookmark),"%s",path);bookmark_mode=option;}
 return true;
}
#define APP_LOCK_STYLE_CLOCK 5
static unsigned book_progress_revision(void){return progress_revision;}
static unsigned book_lock_collage_preview_revision(void){return collage_revision;}
static unsigned app_settings_system_contrast(void){return 100;}
static void lock_images_pause(void){++pauses;}
static void lock_images_close(void){++cache_epoch;}
static unsigned lock_images_epoch(void){return cache_epoch;}
static void lock_images_open(void){available=true;++revision;}
static unsigned lock_images_revision(void){return revision;}
static int queued_count,queued_ids[LOCK_IMAGE_REQUESTS];
static void lock_images_request(const lock_image_request_t *r,int n){
 assert(n<=LOCK_IMAGE_REQUESTS);queued_count=n;
 for(int i=0;i<n;++i){assert(r[i].path);queued_ids[i]=atoi(strrchr(r[i].path,'/')+1);}
 ++requests;
}
static lock_image_item_t *lock_images_catalogue(int *count,bool *finished){
 *finished=available;*count=13;if(!available)return NULL;available=false;++scans;
 lock_image_item_t *p=calloc(13,sizeof(*p));assert(p);
 static const char *const first[]={"00 远山.jpg","01 夏荷.jpg","02 冬雪.jpg"};
 for(int i=0;i<7;++i){
  if(i<3)snprintf(p[i].name,sizeof(p[i].name),"%s",first[i]);
  else snprintf(p[i].name,sizeof(p[i].name),"%02d.png",i);
  snprintf(p[i].path,sizeof(p[i].path),"/sdcard/pictures/wallpapers/%s",p[i].name);
  p[i].key=i+(catalogue_changed?100:0);
 }
 for(int i=0;i<4;++i){snprintf(p[7+i].path,sizeof(p[7+i].path),"/sdcard/pictures/covers/%02d.png",10+i);snprintf(p[7+i].name,sizeof(p[7+i].name),"透明书封素材与超长文件名测试%d.png",i);p[7+i].key=20+i+(catalogue_changed?100:0);}
 snprintf(p[11].path,sizeof(p[11].path),"/sdcard/pictures/90.jpg");snprintf(p[11].name,sizeof(p[11].name),"旧壁纸90.jpg");p[11].key=90+(catalogue_changed?100:0);
 snprintf(p[12].path,sizeof(p[12].path),"/sdcard/pictures/91.png");snprintf(p[12].name,sizeof(p[12].name),"旧书封91.png");p[12].key=91+(catalogue_changed?100:0);
 return p;
}
static const uint8_t *lock_images_pixels(const char *p,lock_image_mode_t mode,bool large,lock_image_state_t *state){
 const char *last=strrchr(p,'/');int index=last?atoi(last+1):0;
 *state=images_fail?LOCK_IMAGE_FAILED:images_ready&&(ready_mask&(1u<<(index%32)))?LOCK_IMAGE_READY:LOCK_IMAGE_PENDING;
 if(++state_calls==complete_on_state_call){ready_mask|=complete_ready_mask;++revision;}
 if(complete_during_state){complete_during_state=false;images_ready=true;++revision;}
 if(*state!=LOCK_IMAGE_READY)return NULL;
 int n=index%3;
 return large?fixture:small_fixture[mode==LOCK_IMAGE_BOOKMARK||mode==LOCK_IMAGE_BOOKMARK_CROP][n];
}
static bool book_ticket_preview(uint8_t *fb,bool cover){++face_prepares;if(ticket_preview_failed)return false;fixture_frame(fb,cover?"ticket-cover":"ticket-transparent",cover?0xaa:0xff);return true;}
static bool book_lock_collage_preview(uint8_t *fb){++face_prepares;fixture_frame(fb,"collage-native",0xbb);return true;}
typedef struct {bool time_synced;unsigned unix_sec;}pmu_snapshot_t;
static const pmu_snapshot_t *device_power_get(void){static pmu_snapshot_t p={true,1794355200};return &p;}
typedef struct {int year,month,day;}calendar_date_t;
static bool calendar_from_utc(int64_t ms,calendar_date_t *d){(void)ms;*d=(calendar_date_t){2026,11,11};return true;}
static void ui_calendar_draw(uint8_t *fb,const calendar_date_t *d,bool month){(void)d;++face_prepares;fixture_frame(fb,month?"monthly":"almanac",month?0xcc:0xdd);}
typedef struct {bool valid;int hour,minute,month,day,weekday;}ui_lock_clock_face_t;
static void ui_lock_clock_draw(uint8_t *fb,const ui_lock_clock_face_t *f){(void)f;++face_prepares;fixture_frame(fb,"clock-lockscreen-host",0xee);}
'''
    # 上方原型由测试替身提供，仅移除服务声明并保留类型。 / Prototypes above are test doubles; strip the service declarations, not its types.
    code=re.sub(r'^(?:void lock_images_|bool lock_images_|unsigned lock_images_|lock_image_item_t \*lock_images_|const uint8_t \*lock_images_)[^\n]*;\n','',code,flags=re.M)
    src=re.sub(r'^#include[^\n]*\n','',(ROOT/'main/ui/ui_lock_style.c').read_text(),flags=re.M)
    # 原生绘图前用实际字形度量检查边界。 / Bounds checks use actual font metrics before native drawing.
    marker='    ui_text_fixed_context_aa_vc('
    assert src.count(marker)==1
    src=src.replace(marker,'''    int above=0,below=0;ui_font_measure_line_px(px,fit,&above,&below);
    assert(ui_text_fixed_width_px(px,fit)<=r.width);assert(above+below<=r.height);
    assert(r.x>=0&&r.x+r.width<=684&&r.y>=0&&r.y+r.height<=UI_NAV_TOUCH_TOP);
    if(!strcmp(text,"书籍封面"))++cover_labels;
    if(!strcmp(text,"最近阅读的封面"))++cover_main;
    if(!strcmp(text,"显示方式"))++cover_framing;
'''+marker)
    for source in ['settings/wallpaper_rotation.h','services/wallpaper_order.h','services/wallpaper_order.c']:
        code+='\n'+re.sub(r'^#(?:include|pragma)[^\n]*\n','',(ROOT/'main'/source).read_text(),flags=re.M)
    code+=r'''
static wallpaper_rotation_t rotation = WALL_ROTATION_DEFAULT;
static wallpaper_rotation_t host_rotation(void){return rotation;}
#define app_settings_rotation host_rotation
static uint32_t esp_random(void){return 12345;}
static bool host_save_rotation(wallpaper_rotation_t v,const char *path){
 if(failed_save)return false;
 if(v.mode){assert(!strncmp(path,WALLPAPER_DIR "/",sizeof(WALLPAPER_DIR)));selected_style=1;
 if(path!=wallpaper)snprintf(wallpaper,sizeof(wallpaper),"%s",path);}
 rotation=v;return true;
}
#define app_settings_save_rotation host_save_rotation
'''
    code+=sd_path_test_source()+src
    code+=host.function("draw_shutdown_hint", ROOT/"main/ui/ui_power_dialog.c")+"\n"
    code+=r'''
enum {SETTINGS_MAIN,SETTINGS_LOCK_STYLE};
static int s_page,nav=-1,profile_refresh;
static void ui_nav_request(app_ctx_t *ctx,int tab){(void)ctx;nav=tab;}
static void settings_prepare_profile(void){++profile_refresh;}
'''
    settings=ROOT/'main/apps/app_device_settings.c'
    for name,args,source_name,condition in (
        ('route_gesture','app_ctx_t *ctx,const ui_gesture_event_t *ev','on_gesture','if (s_page == SETTINGS_LOCK_STYLE)'),
        ('route_key','app_ctx_t *ctx,bool home','settings_navigate','if (s_page==SETTINGS_LOCK_STYLE)'),
        ('route_tick','app_ctx_t *ctx','on_tick','if (s_page == SETTINGS_LOCK_STYLE'),
        ('route_before_lock','void','on_before_lock','if(s_page==SETTINGS_LOCK_STYLE)')):
        code+='\nstatic app_redraw_t '+name+'('+args+'){\n'+branch(host.function(source_name,settings),condition)+'\nreturn APP_REDRAW_NONE;\n}\n'
    code+=r'''
static bool tap(int x,int y){ui_gesture_event_t e={.type=UI_GESTURE_TAP,.x0=x,.y0=y};return ui_lock_style_gesture(&e);}
static bool hold(int x,int y){ui_gesture_event_t e={.type=UI_GESTURE_LONG_PRESS,.x0=x,.y0=y};return ui_lock_style_gesture(&e);}
static unsigned pump(void){unsigned paints=0;for(int i=0;i<12;++i)paints+=ui_lock_style_tick(200*(i+1));return paints;}
static bool tap_rect(EpdRect r){return tap(r.x+r.width/2,r.y+r.height/2);}
static bool control(row_kind_t kind,int option){
 setting_row_t rows[4];int count=setting_rows(rows);
 for(int i=0;i<count;++i)if(rows[i].kind==kind){
  EpdRect r=rows[i].area;return tap_rect(option<0?r:segment(r,option));
 }
 return false;
}
static bool album(void){return control(ROW_IMAGE,-1)&&s_album;}
// 按逻辑样式索引点击其可见槽位；已隐藏的样式（待机关闭日历/时钟、关机隐藏日历）返回 false。
// Tap the visible slot for a logical style index; removed entries return false.
static bool style(int i){
 int count=visible_style_count();
 for(int slot=0;slot<count;++slot)if(visible_style_at(slot)==i)return tap_rect(style_rect(slot));
 return false;
}
static bool pick(int i){return tap_rect(image_rect(i));}
static bool swipe(int type,int x,int y){ui_gesture_event_t e={.type=type,.x0=x,.y0=y};return ui_lock_style_gesture(&e);}
static void check_cover_panel(uint8_t *fb,bool shutdown,bool has_cover){
 bool crop=shutdown?off_value.cover_crop:lock_cover_crop;
 unsigned tone=crop?0x80:0x60;
 cover_labels=cover_main=cover_framing=0;
 ui_lock_style_render(fb);
 assert(cover_labels==1&&cover_main==!shutdown&&cover_framing==1);
 assert((pixel_at(fb,132,456)==tone)==has_cover);
 assert(pixel_at(fb,crop?321:495,861)==0);
 assert(!tap_rect(hero)&&!hold(92,450));
}
static void check_shutdown_hint(uint8_t *fb){
 const char *hint="已关机 · 长按电源键开机";
 int above=0,below=0;assert(ui_font_has_text(hint));
 ui_font_measure_line_px(36,hint,&above,&below);
 assert(above+below>0&&above+below<=36);
 const int width=ui_text_fixed_width_px(36,hint)+16, x0=(684-width)/2;
 memset(fb,0x55,684*1216/2);draw_shutdown_hint(fb);
 unsigned ink=0;
 for(int y=0;y<1216;++y)for(int x=0;x<684;++x){
  unsigned tone=pixel_at(fb,x,y);
  if(y<1180||x<x0||x>=x0+width)assert(tone==0x50);
  else if(tone<0xf0)++ink;
 }
 assert(ink>100);
}
int main(int argc,char **argv){
 assert(argc==2&&ttf_font_open_builtin()==ESP_OK);uint8_t *fb=malloc(684*1216/2);assert(fb);check_shutdown_hint(fb);memset(fb,255,684*1216/2);
 for(unsigned i=0;i<sizeof(fixture);++i)fixture[i]=(uint8_t)(i/160);
 for(int b=0;b<2;++b)for(int i=0;i<3;++i){char name[64];snprintf(name,sizeof(name),b?"bookmark-%d":"wall-%d",i);if(!fixture_read(name,small_fixture[b][i],160,284))memset(small_fixture[b][i],(i+4)*17,160*284/2);}
 fixture_read("wall-0",fixture,342,608);
 for(font_percent=100;font_percent<=200;font_percent+=10){
  ui_lock_style_open(fb);pump();assert(s_count==13&&s_catalogue_ready&&!s_album);
  char file[1024];
  // 貉在 Where：壁纸页隐藏日历(4)与简约时钟(5)，只保留 5 个可见样式。
  assert(STANDBY_VISIBLE_COUNT==5&&!style(4)&&!style(5));
  for(int slot=0;slot<STANDBY_VISIBLE_COUNT;++slot){
   int tab=standby_visible[slot];
   assert(style(tab)&&s_tab==tab);pump();
   if(tab==0||tab==3){
    assert(!hold(120,440)&&!tap(480,110));
    assert(tap(50,861)&&s_album);
    assert(ui_lock_style_zone(120,440)==APP_HORIZONTAL_LOCAL);
    assert(ui_lock_style_zone(120,191)==APP_HORIZONTAL_TABS);
    assert(ui_lock_style_zone(120,1112)==APP_HORIZONTAL_BLOCK);
    ui_lock_style_render(fb);snprintf(file,sizeof(file),"%s/album-%d-%u.raw",argv[1],tab,font_percent);save(file,fb);
    assert(pick(0)&&tap(560,295)&&!s_album&&selected_style==values[tab]);
    assert(ui_lock_style_zone(120,440)==APP_HORIZONTAL_TABS);
   }
   if(tab==0){
    rotation=WALL_ROTATION_DEFAULT;
    assert(control(ROW_ROTATION,-1)&&s_rotation_open&&s_rotation_count==7&&queued_count==3);
    assert(!ui_lock_style_step_tab(1)&&ui_lock_style_zone(120,440)==APP_HORIZONTAL_BLOCK);
    ui_lock_style_render(fb);assert(tap(320,200)&&rotation.mode==WALL_ROTATE_COUNT);
    assert(tap(380,980)&&!rotation.shuffle&&tap(342,860)&&rotation.count_idx==2);
    assert(queued_ids[0]==0&&queued_ids[1]==1&&queued_ids[2]==2);
    ui_lock_style_render(fb);snprintf(file,sizeof(file),"%s/rotation-count-%u.raw",argv[1],font_percent);save(file,fb);
    failed_save=true;assert(tap(544,210)&&rotation.mode==WALL_ROTATE_COUNT&&strstr(s_notice,"保存失败"));failed_save=false;
    assert(tap(544,210)&&rotation.mode==WALL_ROTATE_TIME&&rotation.time_idx==2);
    ui_lock_style_render(fb);snprintf(file,sizeof(file),"%s/rotation-time-%u.raw",argv[1],font_percent);save(file,fb);
    assert(tap(610,980)&&rotation.shuffle&&tap(95,210)&&!rotation.mode);
    assert(ui_lock_style_back()&&!s_rotation_open&&!s_album);
   }else assert(!control(ROW_ROTATION,-1));
   if(tab==1||tab==4)assert(control(ROW_VARIANT,0));
   // 简约时钟入口已隐藏：其变体控件不再出现在列表中。/ Minimal-clock entry hidden; its variant control is gone.
   assert(tab!=5);
   if(tab==TAB_BOOK_COVER){
    assert(selected_style==APP_LOCK_STYLE_BOOK_COVER&&!tap(36,762));
    // 切换到可见的拼贴样式，验证保存失败时保留原选择。/ Switch to visible collage style to verify failed saves keep selection.
    assert(style(2)&&selected_style==values[standby_visible[2]]);
    failed_save=true;assert(style(tab)&&selected_style!=APP_LOCK_STYLE_BOOK_COVER);failed_save=false;
    assert(style(tab)&&selected_style==APP_LOCK_STYLE_BOOK_COVER);
    check_cover_panel(fb,false,true);unsigned before_mode=wallpaper_mode;
    assert(tap(392,861)&&lock_cover_crop&&wallpaper_mode==before_mode);
    pump();check_cover_panel(fb,false,true);
    assert(style(2)&&style(tab)&&lock_cover_crop);
    assert(control(ROW_FIT,1)&&!lock_cover_crop);
   }
   pump();ui_lock_style_render(fb);snprintf(file,sizeof(file),"%s/inline-%d-%u.raw",argv[1],tab,font_percent);save(file,fb);
  }
  off_value.fit=0;unsigned lock_before=selected_style,writes_before=writes;
  assert(tap(495,190)&&s_off_tab&&selected_style==lock_before&&writes==writes_before);
  assert(style(0)&&s_off_browse==APP_OFF_CUSTOM&&album());
  assert(tap(480,382)&&page()==2&&tap(630,382)&&page()==0);
  assert(pick(0)&&off_job&&selected_style==lock_before);
  assert(!control(ROW_FIT,1)&&off_job&&s_off_commit);
  off_ready=true;ui_lock_style_tick(12000);pump();
  assert(off_value.style==APP_OFF_CUSTOM&&off_value.image_id==42&&!s_off_loading);
  assert(ui_lock_style_back()&&!s_album&&s_off_thumb);
  ui_lock_style_render(fb);snprintf(file,sizeof(file),"%s/shutdown-custom-%u.raw",argv[1],font_percent);save(file,fb);
  unsigned ticket_before=ticket_choice,calendar_before=calendar_choice;
  // 关机壁纸隐藏日历(3)，保留 5 个可见样式。/ Shutdown wallpaper hides calendar (3): 5 visible styles.
  assert(OFF_VISIBLE_COUNT==5&&!style(3));
  for(int slot=1;slot<OFF_VISIBLE_COUNT;++slot){
   int mode=off_visible[slot];
   assert(style(mode)&&s_off_browse==off_values[mode]);pump();
   if(mode==1||mode==3){
    assert(off_value.style!=off_values[mode]);
    assert(control(ROW_VARIANT,1)&&off_value.style==off_values[mode]);
    assert((mode==1?off_value.ticket_background:off_value.calendar_style)==1);
   }else{
    assert(off_value.style==off_values[mode]);
    if(off_value.style==APP_OFF_BOOK_COVER){
     assert(!tap(36,762));check_cover_panel(fb,true,true);
     off_commit_failure=true;assert(control(ROW_FIT,0)&&!off_value.cover_crop);off_commit_failure=false;
     assert(control(ROW_FIT,0)&&off_value.cover_crop&&!off_value.fit&&!lock_cover_crop&&!off_job);
     pump();check_cover_panel(fb,true,true);assert(control(ROW_FIT,1)&&!off_value.cover_crop);
    }
   }
   assert(ticket_choice==ticket_before&&calendar_choice==calendar_before&&selected_style==lock_before);
   pump();ui_lock_style_render(fb);snprintf(file,sizeof(file),"%s/shutdown-%d-%u.raw",argv[1],mode,font_percent);save(file,fb);
   if(mode==1||mode==3){
    off_commit_failure=true;assert(control(ROW_VARIANT,0));off_commit_failure=false;
    assert((mode==1?off_value.ticket_background:off_value.calendar_style)==1);
   }
  }
  assert(style(0)&&off_value.style==APP_OFF_SYSTEM);
  unsigned hint=off_value.show_hint;assert(tap(601,1054)&&off_value.show_hint!=hint);
  assert(control(ROW_FIT,1)&&off_job);off_commit_failure=true;off_ready=true;ui_lock_style_tick(12500);
  assert(off_value.fit==0&&strstr(s_notice,"设置保存失败")&&strstr(s_notice,"保留原选择"));off_commit_failure=false;
  assert(album()&&pick(0)&&off_job);off_result_ok=false;off_ready=true;ui_lock_style_tick(12600);
  assert(off_value.style==APP_OFF_SYSTEM&&strstr(s_notice,"TF卡未就绪"));off_result_ok=true;
  assert(pick(0)&&off_job&&ui_lock_style_back()&&!off_job&&!s_album&&off_value.style==APP_OFF_SYSTEM);
  assert(album()&&pick(0)&&off_job);assert(tap(166,190)&&!s_off_tab&&!off_job&&!s_album);
  assert(selected_style==lock_before&&writes==writes_before);
  // 日历入口已隐藏：不可选中，也不存在其变体控件。/ Calendar entry hidden: not selectable and no variant controls.
  unsigned before=writes;
  assert(!style(4)&&selected_style==lock_before);
  assert(style(1)&&s_tab==1);assert(control(ROW_VARIANT,1)&&selected_style==0&&ticket_choice==1);
  assert(style(0)&&s_tab==0);assert(tap(590,986)&&wallpaper_mode==1&&image_mode()==LOCK_IMAGE_FIT);
  failed_save=true;assert(control(ROW_FIT,0)&&wallpaper_mode==1&&strstr(s_notice,"保存失败"));failed_save=false;
  assert(album()&&tap(392,946)&&wallpaper_mode==0&&pick(0)&&selected_style==1);
  before=writes;assert(hold(100,502)&&s_preview==0&&writes==before);ui_lock_style_render(fb);
  assert(ui_lock_style_zone(100,502)==APP_HORIZONTAL_BLOCK&&!ui_lock_style_step_tab(1));
  assert(ui_lock_style_back()&&s_album&&page()==0&&writes==before);
  assert(tap(630,382)&&page()==1);assert(tap(480,382)&&page()==0);
  // 末页只剩一张，首图仅预读；双向循环不应用图片。/ Only one last-page cell is active; wrapping prefetches without applying.
  assert(tap(480,382)&&page()==2&&!pick(1));
  assert(queued_count==4&&queued_ids[0]==6&&queued_ids[1]==0&&queued_ids[2]==1&&queued_ids[3]==2);
  assert(tap(630,382)&&page()==0&&writes==before);
  assert(swipe(UI_GESTURE_SWIPE_R,300,500)&&page()==2);
  assert(swipe(UI_GESTURE_SWIPE_L,300,500)&&page()==0);
  // 空目录和单页不换页，也不重新排队。/ Empty and single-page catalogues do not page or requeue.
  int total=s_count;unsigned prior_requests=requests;
  for(s_count=0;s_count<=3;++s_count){
   assert(!tap(480,382)&&!tap(630,382)&&!swipe(UI_GESTURE_SWIPE_L,300,500));
   assert(!swipe(UI_GESTURE_SWIPE_R,300,500)&&page()==0&&requests==prior_requests);
  }
  s_count=total;
  assert(swipe(UI_GESTURE_SWIPE_L,256,610)&&page()==1&&swipe(UI_GESTURE_SWIPE_U,256,610)&&page()==2);
  assert(!pick(1)&&ui_lock_style_zone(300,500)==APP_HORIZONTAL_LOCAL);
  images_ready=false;assert(pick(0)&&s_pending==6);
  assert(swipe(UI_GESTURE_SWIPE_U,300,500)&&page()==0&&s_pending==-1);
  images_ready=true;assert(swipe(UI_GESTURE_SWIPE_D,300,500)&&page()==2&&writes==before);
  assert(swipe(UI_GESTURE_SWIPE_R,300,500)&&page()==1&&swipe(UI_GESTURE_SWIPE_D,300,500)&&page()==0);
  images_ready=false;assert(pick(1)&&s_pending==1&&writes==before);
  assert(tap(630,382)&&s_pending==-1);images_ready=true;ui_lock_style_tick(3000);assert(writes==before);
  // 新点选覆盖排队中的旧选择。/ A new tap supersedes a pending selection.
  images_ready=false;assert(pick(0)&&s_pending==3);images_ready=true;
  assert(pick(1)&&s_pending==-1&&strstr(wallpaper,"04.png"));before=writes;ui_lock_style_tick(3500);assert(writes==before);
  images_fail=true;assert(pick(0)&&strstr(s_notice,"无法加载")&&writes==before);images_fail=false;
  images_ready=false;assert(pick(0)&&s_pending==3);images_ready=true;ui_lock_style_tick(4000);assert(selected_style==1&&strstr(wallpaper,"03.png"));
  before=writes;images_ready=false;assert(pick(1)&&ui_lock_style_back()&&s_pending==-1);images_ready=true;++revision;pump();assert(writes==before);
  assert(style(3)&&s_tab==3&&album()&&image_count()==4);
  assert(tap(480,382)&&page()==1&&tap(630,382)&&page()==0);
  assert(tap(114,382)&&image_count()==13);ui_lock_style_render(fb);assert(tap(114,382)&&image_count()==4);
  unsigned prepared=bookmark_prepares;
  assert(pick(0)&&selected_style==3&&bookmark_prepares==prepared+1);
  assert(control(ROW_FIT,1)&&bookmark_mode==1&&image_mode()==LOCK_IMAGE_BOOKMARK);
  assert(bookmark_prepares==prepared+2&&!bookmark_prepare_crop);
  failed_save=true;assert(control(ROW_FIT,0)&&bookmark_mode==1&&strstr(s_notice,"保存失败"));failed_save=false;
  assert(control(ROW_FIT,0)&&bookmark_mode==0&&bookmark_prepares==prepared+3&&bookmark_prepare_crop);
  pump();++revision;assert(!ui_lock_style_tick(7000));
  assert(ui_lock_style_back()&&style(0)&&album()&&image_count()==7);
  assert(tap(114,382)&&image_count()==13&&tap(114,382)&&image_count()==7);
  images_ready=false;complete_during_state=true;
  request_images();assert(ui_lock_style_tick(7300));
  ui_lock_style_media_lost();assert(!s_items&&!s_count&&s_preview==-1&&s_pending==-1&&!s_off_thumb);ui_lock_style_render(fb);
  ui_lock_style_media_ready();ui_lock_style_tick(6000);assert(s_count==13);ui_lock_style_close();
  strcpy(wallpaper,"/sdcard/pictures/wallpapers/00 远山.jpg");selected_style=1;
 }
 // 模式独立，失败不改值；隐藏行不接受点按。/ Modes are independent, failure retains values and hidden controls are inert.
 ui_lock_style_open(fb);pump();
 assert(tap(390,1041)&&app_settings_wallpaper_fast(false,1)&&selected_style==1);
 assert(!tap(390,1041));
 failed_save=true;assert(tap(560,1041)&&app_settings_wallpaper_fast(false,1));failed_save=false;
 assert(style(3)&&!tap(560,1041));assert(style(2)&&!tap(390,1041));
 assert(style(1)&&control(ROW_VARIANT,0)&&!tap(390,951));
 assert(control(ROW_VARIANT,1)&&tap(390,951)&&app_settings_wallpaper_fast(false,0));
 assert(tap_rect(purpose_rect(1)));
 assert(style(5)&&control(ROW_REFRESH,0)&&app_settings_wallpaper_fast(true,APP_OFF_SYSTEM));
 assert(style(2)&&!control(ROW_REFRESH,0));
 assert(style(0)&&!app_settings_wallpaper_fast(true,APP_OFF_CUSTOM)&&app_settings_wallpaper_fast(false,1));
 ui_lock_style_close();selected_style=1;
 // 真实设置分发覆盖长按、返回、底部导航、按键和锁前清理。 / Exercise actual Settings routes for holds, Back, footer, keys and pre-lock cleanup.
 app_ctx_t ctx={.fb=fb};s_page=SETTINGS_LOCK_STYLE;ui_lock_style_open(fb);ui_lock_style_tick(8000);assert(album());
 ui_gesture_event_t ev={.type=UI_GESTURE_LONG_PRESS,.x0=96,.y0=562};
 assert(route_gesture(&ctx,&ev)==APP_REDRAW_PAGE&&s_preview==0&&ui_lock_style_preview_open()&&ui_lock_style_preview_ready());
 ev=(ui_gesture_event_t){.type=UI_GESTURE_TAP,.x0=57,.y0=115};
 assert(route_gesture(&ctx,&ev)==APP_REDRAW_PAGE&&s_preview==-1&&s_open&&s_album&&s_page==SETTINGS_LOCK_STYLE);
 assert(route_gesture(&ctx,&ev)==APP_REDRAW_PAGE&&!s_album&&s_open);
 assert(route_gesture(&ctx,&ev)==APP_REDRAW_PAGE&&!s_open&&s_page==SETTINGS_MAIN&&profile_refresh);
 s_page=SETTINGS_LOCK_STYLE;ui_lock_style_open(fb);ev.x0=50;ev.y0=1170;
 assert(route_gesture(&ctx,&ev)==APP_REDRAW_PAGE&&!s_open&&nav==0);
 s_page=SETTINGS_LOCK_STYLE;ui_lock_style_open(fb);ui_lock_style_tick(8500);assert(album()&&hold(100,500));
 assert(route_key(&ctx,false)==APP_REDRAW_PAGE&&s_open&&s_preview==-1&&s_album);
 assert(route_key(&ctx,false)==APP_REDRAW_PAGE&&s_open&&!s_album);
 assert(route_key(&ctx,false)==APP_REDRAW_PAGE&&!s_open&&s_page==SETTINGS_MAIN);
 s_page=SETTINGS_LOCK_STYLE;ui_lock_style_open(fb);nav=-1;
 assert(route_key(&ctx,true)==APP_REDRAW_NONE&&!s_open&&nav==0);
 s_page=SETTINGS_LOCK_STYLE;ui_lock_style_open(fb);ui_lock_style_tick(9000);images_ready=false;assert(album()&&pick(0)&&s_pending>=0);
 route_before_lock();assert(!s_open&&s_pending==-1&&s_page==SETTINGS_MAIN&&!ui_lock_style_tick(9500));images_ready=true;
 // 只等待当前三张，最后一张在采样期间完成也只允许一次定稿。 / Only visible images gate the single settle, even across a snapshot race.
 ui_lock_style_media_lost();selected_style=1;strcpy(wallpaper,"/sdcard/pictures/wallpapers/00 远山.jpg");strcpy(bookmark,"/sdcard/pictures/covers/10.png");
 ready_mask=0;ui_lock_style_open(fb);assert(album()&&pump()==0);
 for(int i=0;i<2;++i){ready_mask|=1u<<i;++revision;assert(!ui_lock_style_tick(10000+i*200));}
 s_page=SETTINGS_LOCK_STYLE;complete_on_state_call=state_calls+3;complete_ready_mask=1u<<2;++revision;
 assert(route_tick(&ctx)==APP_REDRAW_NONE&&route_tick(&ctx)==APP_REDRAW_FULL);assert(!pump());
 ready_mask=~0u;++revision;assert(!pump());
 // 按需准备，切回复用，只有可见样式的数据变化才重绘。 / Prepare on demand, reuse on return, repaint only visible dependency changes.
 assert(ui_lock_style_back());unsigned before_faces=face_prepares,before_scans=scans;
 ui_lock_style_close();ui_lock_style_open(fb);ui_lock_style_render(fb);
 assert(!pump()&&face_prepares==before_faces&&scans==before_scans+1);
 // 可见样式（书籍封面）缓存复用，再切到拼贴与票根验证依赖变化只重绘一次。/ Visible cover face reuse, then collage/ticket invalidation.
 assert(style(6)&&pump()==1);uint8_t *retained=s_faces[FACE_BOOK_COVER];assert(retained);
 ui_lock_style_close();ui_lock_style_open(fb);assert(s_faces[FACE_BOOK_COVER]==retained&&s_count==13&&!pump());
 assert(style(2)&&pump()==1);before_faces=face_prepares;
 ui_lock_style_close();++collage_revision;ui_lock_style_open(fb);assert(pump()==1&&face_prepares==before_faces+1);
 assert(style(1)&&control(ROW_VARIANT,0)&&pump()==1);before_faces=face_prepares;
 ui_lock_style_close();++progress_revision;ui_lock_style_open(fb);assert(pump()==1&&face_prepares==before_faces+1);
 ui_lock_style_close();++progress_revision;ticket_preview_failed=true;ui_lock_style_open(fb);assert(style(1)&&pump()==1&&!s_faces[0]);
 assert(control(ROW_VARIANT,1)&&pump()==1&&!s_faces[1]);
 ui_lock_style_close();ticket_preview_failed=false;ui_lock_style_open(fb);assert(pump()==1&&s_faces[1]);
 assert(control(ROW_VARIANT,0)&&pump()==1&&s_faces[0]);
 ui_lock_style_close();++cache_epoch;ui_lock_style_open(fb);assert(!s_items&&!s_faces[2]);assert(pump()==1);
 ui_lock_style_close();selected_style=1;catalogue_changed=true;images_fail=true;ui_lock_style_open(fb);assert(!pump());images_fail=false;
 // 新阅读或无书时不沿用旧封面。 / Do not retain a stale cover when the book changes or disappears.
 unsigned prior_cover=cover_prepares;
 ui_lock_style_close();++progress_revision;cover_missing=true;selected_style=APP_LOCK_STYLE_BOOK_COVER;
 ui_lock_style_open(fb);assert(!s_faces[FACE_BOOK_COVER]);assert(pump()==1&&cover_prepares==prior_cover+1);
 assert(s_face_done[FACE_BOOK_COVER]&&!s_faces[FACE_BOOK_COVER]);check_cover_panel(fb,false,false);
 assert(tap_rect(purpose_rect(1))&&s_off_tab&&style(4));
 check_cover_panel(fb,true,false);assert(!pump()&&cover_prepares==prior_cover+1);
 ui_lock_style_close();cover_missing=false;ui_lock_style_open(fb);
 assert(pump()==1&&cover_prepares==prior_cover+2);check_cover_panel(fb,false,true);
 ui_lock_style_media_lost();assert(!s_faces[FACE_BOOK_COVER]);assert(pump()==1&&cover_prepares==prior_cover+2);
 ui_lock_style_close();ui_lock_style_media_lost();assert(!s_items&&!s_faces[2]);
 free(fb);ttf_font_unload();puts("PASS: overview/album, visible-only styles, paging/hold, cancellation, failures/media, 100–200% font bounds, cached reentry, dependency invalidation and one full settle per visible batch");
}
'''
    return code

def main():
    p=argparse.ArgumentParser();p.add_argument('--assets',type=Path);p.add_argument('--output',type=Path,default=ROOT/'build/lock-style-ui');args=p.parse_args()
    native.run(args.output,unit(args.assets))
if __name__=='__main__':main()
