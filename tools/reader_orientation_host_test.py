#!/usr/bin/env python3
"""中文：四向重力、触点、真实分页及方向事务的宿主回归。
English: Host regressions for four-way gravity, touch, real pagination and orientation transactions.
"""
from pathlib import Path
import platform
import subprocess
import re
import tempfile
from home_cover_cache_host_test import function
from run_reader_baseline import toolchain

ROOT = Path(__file__).resolve().parents[1]
BOOK = ROOT / "main/apps/app_book.c"

policy = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "reader_orientation.h"
#include "epdiy.h"
static enum EpdRotation rotation = EPD_ROT_INVERTED_PORTRAIT;
int epd_width(void){return 1216;}
int epd_height(void){return 684;}
enum EpdRotation epd_get_rotation(void){return rotation;}
void epd_set_rotation(enum EpdRotation value){rotation=value;}
#define APP_TOUCH_MAX_POINTS 2
typedef struct {bool active;uint16_t x,y;} point_t;
typedef struct {bool touched;uint8_t count;uint16_t x,y;point_t points[2];uint8_t raw[16];} app_touch_t;
typedef int esp_err_t;
#define ESP_OK 0
'''
policy += re.search(r'typedef struct \{[^{}]*\} app_input_touch_filter_t;',
                    (ROOT / "main/app/app_input.h").read_text(), re.S).group(0) + "\n"
policy += "\n".join(re.findall(r'^#define UI_KEY[^\n]*',
                               (ROOT / "main/ui/ui_menu.h").read_text(), re.M)) + "\n"
policy += function("ui_key_hit_test", ROOT / "main/ui/ui_menu.c") + "\n"
policy += function("app_input_rotate_touch", ROOT / "main/app/app_input.c") + "\n"
policy += function("app_input_filter_screen_touch", ROOT / "main/app/app_input.c")
policy += r'''
static void physical(int x,int y,int *px,int *py){
 switch(rotation){case 0:*px=x;*py=y;break;case 1:*px=1215-y;*py=x;break;
 case 2:*px=1215-x;*py=683-y;break;default:*px=y;*py=683-x;break;}
}
static bool stable(reader_orientation_t *s,int x,int y,int z,int64_t t,display_orientation_t *next){
 for(int dt=0;dt<500;dt+=50)assert(!reader_orientation_feed(s,x,y,z,false,t+dt,next));
 return reader_orientation_feed(s,x,y,z,false,t+500,next);
}
int main(void){
 for(int d=0;d<4;++d){
  display_orientation_set(d);assert(display_orientation_get()==(display_orientation_t)d);
  // 每个屏内像素都必须落到原竖屏触点对应的同一物理像素。
  // Every on-panel coordinate must hit the same physical pixel as the native portrait contact.
  for(int y=0;y<1216;++y)for(int x=0;x<684;++x){
   uint16_t xx=x,yy=y;display_orientation_touch(&xx,&yy);int px,py;physical(xx,yy,&px,&py);
   assert(px==y&&py==683-x);
   app_input_touch_filter_t filter={0};
   app_touch_t blocked={.touched=true,.count=1,.x=x,.y=y};
   assert(app_input_filter_screen_touch(&filter,&blocked,ESP_OK,true));
   assert(!blocked.touched&&!blocked.count);
  }
  app_touch_t touch={.touched=true,.x=15,.y=34,.points={{true,15,34},{true,650,1100}}};
  memset(touch.raw,0xa6,sizeof(touch.raw));uint16_t x=650,y=1100;display_orientation_touch(&x,&y);
  app_input_rotate_touch(&touch);assert(touch.x==touch.points[0].x&&touch.y==touch.points[0].y);
  assert(touch.points[1].x==x&&touch.points[1].y==y);
  for(unsigned i=0;i<sizeof(touch.raw);++i)assert(touch.raw[i]==0xa6);
  touch=(app_touch_t){.touched=true,.x=240,.y=1500,.points={{true,240,1500},{false,12,13}}};
  app_input_rotate_touch(&touch);assert(touch.x==240&&touch.y==1500&&touch.points[0].y==1500);
  assert(touch.points[1].x==12&&touch.points[1].y==13);
  for(int key=0;key<UI_KEY_COUNT;++key){
   app_input_touch_filter_t filter={0};
   touch=(app_touch_t){.touched=true,.count=1,.x=key*UI_KEY_PITCH+80,.y=1500};
   assert(!app_input_filter_screen_touch(&filter,&touch,ESP_OK,true));
   assert(touch.touched&&touch.x==key*UI_KEY_PITCH+80&&touch.y==1500);
  }
 }
 reader_orientation_t state={0};display_orientation_t next=DISPLAY_ORIENTATION_PORTRAIT;
 assert(!stable(&state,-1000,0,0,1000,&next));
 state.automatic=true;
 assert(stable(&state,-1000,0,0,2000,&next)&&next==DISPLAY_ORIENTATION_RIGHT);state.locked=next;
 assert(!stable(&state,-1000,0,0,3000,&next));
 assert(stable(&state,0,1000,0,4000,&next)&&next==DISPLAY_ORIENTATION_INVERTED);state.locked=next;
 assert(stable(&state,1000,0,0,5000,&next)&&next==DISPLAY_ORIENTATION_LEFT);state.locked=next;
 assert(stable(&state,0,-1000,0,6000,&next)&&next==DISPLAY_ORIENTATION_PORTRAIT);state.locked=next;
 const int bad[][3]={{0,0,1000},{700,700,0},{500,0,0},{1400,0,0},{1000,0,900},{0,0,-1000}};
 for(unsigned i=0;i<sizeof(bad)/sizeof(bad[0]);++i)assert(!stable(&state,bad[i][0],bad[i][1],bad[i][2],7000+i*1000,&next));
 for(int dt=0;dt<=1000;dt+=50)assert(!reader_orientation_feed(&state,dt%100?-1100:-800,0,0,false,14000+dt,&next));
 assert(!reader_orientation_feed(&state,-1000,0,0,false,16000,&next));
 assert(!reader_orientation_feed(&state,-1000,0,0,true,16400,&next)&&!state.candidate);
 assert(!reader_orientation_feed(&state,-1000,0,0,false,17000,&next));
 assert(!reader_orientation_feed(&state,-1000,0,0,false,17600,&next));
 assert(!reader_orientation_feed(&state,-1000,0,0,false,17500,&next));
 reader_orientation_cancel(&state);assert(stable(&state,-1000,0,0,18000,&next));
 state.automatic=false;assert(!stable(&state,1000,0,0,19000,&next));
 puts("PASS: exhaustive four-way touch/pixel agreement, multipoint/raw/cover keys, stable gravity, flat/diagonal/motion/touch/gap/clock rejection and lock");
}
'''

# 保留原字体度量替身，方向事务现在驱动产品原生纯文本分页。
# Keep the font metrics fixture; the orientation transaction now drives production native text pagination.
layout = (ROOT / "tools/book_layout_font_fixture.inc").read_text()
layout += r'''
#include "apps/reader_controller.h"

#include "memory_peak.h"
#include "reader_orientation.h"
#define UI_BAR_H 96
#define UI_BAR_MARGIN 24
#define UI_LOCK_WIDTH 684
#define READER_WIDTH (display_orientation_get()%2?1216:684)
#define READER_HEIGHT (display_orientation_get()%2?684:1216)
#define READER_BAR_TOP (READER_HEIGHT-UI_BAR_MARGIN-UI_BAR_H)
#define READER_CHAPTER_BAR_HEIGHT 84
#define READER_CHAPTER_SCRUBBER_HEIGHT 152
#define READER_CHAPTER_BAR_GAP 18
#define READER_CHAPTER_BAR_SHADOW 4
#define READER_CHAPTER_BAR_TOP (READER_BAR_TOP-READER_CHAPTER_BAR_GAP-READER_CHAPTER_BAR_HEIGHT)
#define READER_CHAPTER_SCRUBBER_TOP (READER_BAR_TOP-READER_CHAPTER_BAR_GAP-READER_CHAPTER_SCRUBBER_HEIGHT)
static bool s_chapter_scrubber_open,s_chapter_scrubber_presented,s_chapter_scrubber_dragging,s_chapter_scrubber_preview_painted,s_chapter_scrubber_feedback_pending,s_chapter_scrubber_feedback_settle;
static int64_t s_chapter_scrubber_next_preview_ms;
#define READER_FOOTER_PROGRESS_SPACE 19
#define APP_READER_FOOTER_HEIGHT_DEFAULT 57
#define APP_READER_CHROME_HEIGHT_STEP 8
#define READER_EDGE_PROGRESS_SPACE 12
enum {MARGIN_LEFT,MARGIN_RIGHT,MARGIN_TOP,MARGIN_BOTTOM,MARGIN_COUNT};
enum {READING,SHELF,TOC,OPENING};
enum {READER_PANEL_NONE,READER_PANEL_TOOLS,READER_PANEL_SETTINGS};
typedef struct {int unused;} book_shake_gate_t;
typedef struct {void *acc;uint8_t *fb;int64_t now_ms;bool user_activity;} app_ctx_t;
typedef enum {APP_REDRAW_NONE, APP_REDRAW_PAGE} app_redraw_t;
typedef enum {UI_GESTURE_TAP, UI_GESTURE_SWIPE_L} ui_gesture_type_t;
typedef struct {ui_gesture_type_t type; uint16_t x0, y0, x, y;} ui_gesture_event_t;
typedef struct {EpdRect area, checkbox, confirm;} ui_reader_notice_confirm_layout_t;
static char s_reader_notice[128];
static void reader_bookmarks_close(void){}
static void highlights_snapshot_clear(void){}
static int64_t s_reader_notice_until, s_stats_activity_ms;
static bool s_landscape_notice_open, s_landscape_notice_mute;
static bool landscape_notice_muted, landscape_notice_save_fail;
static bool app_settings_reader_landscape_notice_muted(void){return landscape_notice_muted;}
static bool app_settings_set_reader_landscape_notice_muted(bool muted){
    if(landscape_notice_save_fail)return false;
    landscape_notice_muted=muted;return true;
}
static unsigned app_settings_system_font_size(void){return 120;}
static bool ui_rect_hit(EpdRect r,int x,int y){return x>=r.x&&x<r.x+r.width&&y>=r.y&&y<r.y+r.height;}
static ui_reader_notice_confirm_layout_t ui_reader_notice_confirm_layout(const char *msg,unsigned scale){
    (void)msg;(void)scale;
    return (ui_reader_notice_confirm_layout_t){
        .area={310,120,596,420}, .checkbox={346,360,524,60}, .confirm={346,434,524,76},
    };
}
static void copy_text(char *out, size_t size, const char *text){snprintf(out,size,"%s",text);}
static reader_session_t s_reader_session;
static reader_orientation_t s_orientation;
static display_orientation_t s_reader_locked_orientation;
static display_orientation_t direction;
#define MOGO_READER_NIGHT_27 1
static bool s_night_enabled;
static bool book_is_epub_comic(void){return false;}
static void app_font_suppress_reading_antialias(bool suppress){(void)suppress;}
display_orientation_t display_orientation_get(void){return direction;}
void display_orientation_set(display_orientation_t next){direction=next;}
static int64_t s_orientation_retry_ms;
static reader_checkpoint_t s_checkpoint;
static void reader_motion_reset_gate(void) {}
static const char *s_text;
static size_t s_jump_offset=SIZE_MAX,s_jump_page,s_selected_toc,s_toc_current;
typedef enum { BOOK_TOC_TAB_CHAPTERS = 0 } book_toc_tab_t;
static book_toc_tab_t s_toc_tab;
static bool s_toc_partial_pending;
static void book_toc_clear(void){}
static bool s_reader_progress_bar=true,s_clear_confirm;
static int s_turn_cached = -1;
static const char *s_turn_op;
static bool s_reader_chrome_fp_valid,s_reader_footer_pending,s_reader_image_refresh_pending;
static bool s_reader_footer_strong,s_water_turn_pending,s_reader_turn_pending;
static bool s_reader_text_frame,s_reader_stable_frame,s_excerpt_forward;
static int s_chrome_height[2]={80,57},s_margin[4]={36,36,0,0},s_px=36;
static bool s_chrome_visible[2]={true,true};
static int s_view=READING,s_reader_panel=READER_PANEL_NONE;
static char s_chapter_heading_title[128],s_chapter_heading_label[32];
static bool statusbar=true,background;
static int locks,invalidates,saves,releases,prepared,rendered,build_attempt,fail_mask;
static bool app_settings_reader_statusbar(void){return statusbar;}
static int app_settings_book_tracking(void){return 0;}
static const char *app_settings_book_background_path(void){return background?"image":"";}
static bool ui_reader_background_prepare(const char *path){assert(path);return background;}
static int64_t esp_timer_get_time(void){return 123000000;}
static void lock_draw(void){assert(!locks);++locks;}
static void unlock_draw(void){assert(locks==1);--locks;test_zero_width=false;}
static void invalidate_prep(void){++invalidates;}
#define reader_prefetch_invalidate invalidate_prep
static void reader_prefetch_discard(void){assert(!locks);invalidate_prep();}
static void release_page_images(void){++releases;}
#define reader_art_clear() release_page_images()
static void prepare_inline_image(void){++prepared;}
static void save_progress(void){++saves;}
#include "reader_native_draw.h"
#include "reader_engine/re_html_entity.h"
int ttf_get_stroke_adjust_fine(void){return 0;}
bool ttf_get_antialias(void){return true;}
size_t reader_native_warm_bounds(void *ctx,const re_style_t *style,const char *text,size_t bytes){
 (void)ctx;(void)style;(void)text;return bytes;
}
re_glyph_metrics_t reader_native_glyph(void *ctx,const re_style_t *style,uint32_t cp){
 const reader_native_fonts_t *fonts=ctx;
 const int px=re_css_pixels(style->value[RE_CSS_FONT_SIZE],16,16,0,16);
 char text[5]={0};re_utf8_encode_scalar(cp,text);
 return (re_glyph_metrics_t){.advance=ttf_text_width_px(px,text)+(fonts?fonts->tracking:0),.ascent=px};
}
bool reader_native_horizontal_ink(void *ctx,const re_style_t *style,uint32_t cp,int edges[2]){
 (void)ctx;(void)style;(void)cp;(void)edges;return false;
}
uint16_t reader_native_vertical_advance(void *ctx,const re_style_t *style,uint32_t cp){return reader_native_glyph(ctx,style,cp).advance;}
uint16_t reader_native_vertical_ink(void *ctx,const re_style_t *style,uint32_t cp){return reader_native_glyph(ctx,style,cp).advance;}
static bool orientation_attempt_plain(const re_doc_t *doc,size_t part,const html_text_t *text,EpdRect rect,int px,size_t offset,bool last,size_t *page){
 assert(doc && doc->format==RE_DOC_TXT);(void)part;
 bool fail=build_attempt<2&&(fail_mask&(1u<<build_attempt));++build_attempt;
 if(fail)rect.height=1;
 return book_layout_build_plain(text->utf8,text->len,rect,px,offset,last,page);
}
static const re_doc_t *book_active_doc(void){static const re_doc_t txt={.format=RE_DOC_TXT};return &txt;}
#define reader_session_document(session) (assert(reader_session_has_source(session)),book_active_doc())
static bool orientation_no_slice(reader_session_t *session,EpdRect rect,int px,size_t offset,size_t *page){
 (void)session;(void)rect;(void)px;(void)offset;(void)page;assert(!"This fixture owns a native plain chapter");return false;
}
static bool orientation_no_flat(reader_session_t *session,const html_text_t *content,EpdRect rect,int px){
 (void)session;(void)content;(void)rect;(void)px;assert(!"TXT must not use the flat fallback");return false;
}

static void render(app_ctx_t *ctx,uint8_t *fb){assert(ctx->fb==fb);++rendered;}
static void dictionary_cancel(void){}
typedef struct{bool active;}reader_sweep_t;
static reader_sweep_t s_sweep;
static struct{bool active;} s_sweep_selection;
static bool s_sweep_confirm;
static uint32_t s_sweep_sel_start,s_sweep_sel_end;
static void reader_selection_cancel(void *sel){(void)sel;}
static void reader_sweep_reset(reader_sweep_t *sw){(void)sw;}
static void ui_reader_bg_sheet_close(void){}
static int book_excerpt_flush(const char *path){(void)path;return 0;}
static void book_excerpt_reset(void){}
static bool auto_turn_active;
static void reader_auto_turn_stop(void){auto_turn_active=false;}
static void flush_ticket_stats(void){}
static bool app_reading_journal_flush(void){return true;}
static void e0470_page_turn_release(void){}
static bool reader_progress_discard_clean(const char *path){(void)path;return false;}
static bool reader_progress_dirty(void){return false;}
typedef struct {int unused;}reader_dims_ctx_t;
static reader_dims_ctx_t s_reader_dims_ctx;
static void reader_bind_chapter(void){s_text=s_reader_session.content.utf8;}
static void book_ticket_set_live(const void *live){(void)live;}
static void app_font_activate_system(void){}
static void app_font_activate_reading(void){}
'''
for name in ("plain_document", "reader_controller_progress_frame", "reader_controller_close_document",
             "reader_controller_prepare_offset", "reader_controller_reflow_at", "reader_controller_rotate_locked"):
    if name == "reader_controller_reflow_at":
        layout += ("#define reader_session_build_layout orientation_no_flat\n"
                   "#define reader_session_reflow_slice orientation_no_slice\n"
                   "#define reader_session_build_plain orientation_attempt_plain\n")
    layout += function(name, ROOT / "main/apps/reader_controller.c") + "\n"
    if name == "reader_controller_reflow_at":
        layout += ("#undef reader_session_build_layout\n#undef reader_session_reflow_slice\n"
                   "#undef reader_session_build_plain\n")
layout += re.search(r'^static const char s_landscape_turn_notice\[\] = .+;$', BOOK.read_text(), re.M).group(0) + "\n"
layout += r'''
// 每书独立排版的宿主替身：free_book 现在会在关书时按需写快照，这里只记录调用。
// Host stand-ins for per-book layout: free_book may persist a snapshot on close; only record the calls.
typedef struct {
    bool used;
    char font_path[160];
    char background_path[288];
    uint8_t book_px, weight_fine, antialias, book_fonts, margin_left, margin_right;
} reader_preset_t;
static reader_preset_t s_book_layout_baseline;
static bool s_book_layout_baseline_valid;
unsigned s_orientation_layout_saves;
static bool reader_preset_matches_current(const reader_preset_t *p) { (void)p; return true; }
static void reader_preset_capture_current(reader_preset_t *out, const char *name) { (void)name; if (out) *out = (reader_preset_t){0}; }
static int book_layout_profile_save(const char *path, const reader_preset_t *snap) {
    (void)path; (void)snap; ++s_orientation_layout_saves; return 0;
}
'''
for name in ("reader_night_active", "reader_night_portrait", "reader_night_switch_visible",
             "reader_background_path", "reader_footer_height", "reader_area", "body_rect_for_tracking", "body_rect",
             "reader_status_area", "progress_rect", "reader_tools_area", "reader_chapter_scrubber_reset", "reader_page_offset",
             "free_book", "reader_open_replace", "reader_reflow_build", "reader_set_orientation_locked", "reader_orientation_apply_opts", "reader_orientation_apply",
             "reader_landscape_notice_dismiss", "reader_landscape_notice_gesture",
             "reader_orientation_portrait_opts", "reader_orientation_portrait",
             "reader_orientation_sync", "reader_notice_tick", "rotation_available", "rotation_enabled",
             "on_rotation_toggle", "on_system_overlay_opts", "on_system_overlay"):
    layout += function(name, BOOK) + "\n"
layout += r'''
static char text[24001];
static void open_book_path(const char *path){
 reader_open_replace();
 assert(reader_session_open(&s_reader_session,path)==ESP_OK);
 html_text_t chapter={.utf8=strdup(text),.len=strlen(text)};
 assert(book_layout_build_plain(chapter.utf8,chapter.len,body_rect(),s_px,0,false,NULL));
 assert(book_layout_uses_native(0));s_reader_session.layout_owned=true;
 reader_session_adopt_chapter(&s_reader_session,&chapter);reader_bind_chapter();s_view=READING;s_reader_panel=READER_PANEL_NONE;
 s_reader_session.position.page=2;s_jump_offset=SIZE_MAX;fail_mask=build_attempt=0;
}
static void open_book(void){open_book_path("orientation.txt");}
static void in_screen(EpdRect r){assert(r.x>=0&&r.y>=0&&r.width>0&&r.height>0&&r.x+r.width<=READER_WIDTH&&r.y+r.height<=READER_HEIGHT);}
int main(void){
 memset(text,'a',sizeof(text)-1);uint8_t fb=0;app_ctx_t ctx={.acc=&fb,.fb=&fb};open_book();
 assert(rotation_available(&ctx)&&!rotation_enabled(&ctx));on_rotation_toggle(&ctx);assert(rotation_enabled(&ctx));
 size_t anchor=reader_page_offset(s_reader_session.position.page)+11;s_jump_offset=anchor;s_jump_page=s_reader_session.position.page;
 // 多次换向及临时系统竖屏往返不漂移字节锚点，覆盖横排/竖排、全屏/窗口及状态栏。
 // Repeated rotation and temporary system portrait preserve the byte anchor across writing modes, fullscreen and status-bar modes.
 for(int compact=1;compact>=0;--compact)for(int vertical=0;vertical<2;++vertical)for(int full=0;full<2;++full)for(int status=0;status<2;++status)for(int progress=0;progress<2;++progress){
  s_chrome_height[0]=compact?40:80;s_chrome_height[1]=compact?41:57;
  book_layout_set_vertical(vertical);s_chrome_visible[0]=s_chrome_visible[1]=!full;statusbar=status;
  s_reader_progress_bar=progress;
  for(int d=1;d<=4;++d){
   display_orientation_t next=(display_orientation_t)(d%4);assert(reader_orientation_apply(next));s_orientation.locked=next;
   bool landscape=next==DISPLAY_ORIENTATION_LEFT||next==DISPLAY_ORIENTATION_RIGHT;
   assert(landscape?(s_landscape_notice_open&&!s_landscape_notice_mute&&!s_reader_notice[0]):(!s_landscape_notice_open&&!s_reader_notice[0]));
   assert(!locks&&book_layout_uses_native(s_reader_session.position.page)&&reader_page_offset(s_reader_session.position.page)==anchor);
   size_t page=s_reader_session.position.page;assert(book_layout_page_start_offset(page)<=anchor&&book_layout_page_start_offset(page+1)>anchor);
   in_screen(body_rect());in_screen(reader_area());if(status||!full)in_screen(reader_status_area());
   if(!full||progress)in_screen(progress_rect());
   if(full){
    const int height=progress?12:0;
    assert(progress_rect().y==READER_HEIGHT-height&&progress_rect().height==height);
    EpdRect area=reader_area();assert(area.y+area.height==READER_HEIGHT-height);
   }
   in_screen(reader_tools_area());
   if(next){int before=rendered,saves_before=saves;on_system_overlay_opts(&ctx,false);assert(direction==0&&rendered==before+1&&saves==saves_before&&s_orientation.locked==next&&s_orientation.automatic&&!s_landscape_notice_open);
    assert(reader_orientation_sync()&&direction==next&&reader_page_offset(s_reader_session.position.page)==anchor);
    assert(!s_landscape_notice_open&&!s_reader_notice[0]);}
  }
 }
 s_chrome_visible[0]=s_chrome_visible[1]=true;statusbar=true;book_layout_set_vertical(false);
 // 确认提示默认不勾选：直接确认后，下次再切横屏仍会提示。
 // Confirmation defaults unchecked: confirming without ticking keeps prompting on later landscape entries.
 assert(reader_orientation_apply(DISPLAY_ORIENTATION_RIGHT));s_orientation.locked=DISPLAY_ORIENTATION_RIGHT;
 assert(s_landscape_notice_open&&!s_landscape_notice_mute&&!rotation_available(&ctx));
 ui_reader_notice_confirm_layout_t box=ui_reader_notice_confirm_layout(s_landscape_turn_notice,120);
 ui_gesture_event_t outside={.type=UI_GESTURE_TAP,.x0=50,.y0=50,.x=50,.y=50};
 assert(reader_landscape_notice_gesture(&ctx,&outside)==APP_REDRAW_NONE&&s_landscape_notice_open);
 ui_gesture_event_t ok_tap={.type=UI_GESTURE_TAP,.x0=box.confirm.x+20,.y0=box.confirm.y+20,.x=box.confirm.x+20,.y=box.confirm.y+20};
 ctx.now_ms=1000;assert(reader_landscape_notice_gesture(&ctx,&ok_tap)==APP_REDRAW_PAGE);
 assert(!s_landscape_notice_open&&!landscape_notice_muted&&!s_reader_notice[0]&&rotation_available(&ctx));
 assert(reader_orientation_apply(DISPLAY_ORIENTATION_PORTRAIT));s_orientation.locked=DISPLAY_ORIENTATION_PORTRAIT;
 assert(reader_orientation_apply(DISPLAY_ORIENTATION_LEFT));s_orientation.locked=DISPLAY_ORIENTATION_LEFT;
 assert(s_landscape_notice_open&&!s_landscape_notice_mute);
 // 勾选「今后不再提示」后保存失败：给出错误提示且不静音，下次仍会提示。
 // Ticking "don't show again" with a failed save reports an error and keeps prompting.
 ui_gesture_event_t chk_tap={.type=UI_GESTURE_TAP,.x0=box.checkbox.x+20,.y0=box.checkbox.y+20,.x=box.checkbox.x+20,.y=box.checkbox.y+20};
 assert(reader_landscape_notice_gesture(&ctx,&chk_tap)==APP_REDRAW_PAGE&&s_landscape_notice_mute);
 landscape_notice_save_fail=true;ctx.now_ms=2000;
 assert(reader_landscape_notice_gesture(&ctx,&ok_tap)==APP_REDRAW_PAGE);
 assert(!s_landscape_notice_open&&!landscape_notice_muted&&strstr(s_reader_notice,"未保存")&&s_reader_notice_until==4000);
 ctx.now_ms=4000;assert(reader_notice_tick(&ctx)==APP_REDRAW_PAGE&&!s_reader_notice[0]);
 landscape_notice_save_fail=false;
 // 保存成功后，后续切入横屏不再弹出提示。
 // After a successful muted confirmation, future portrait-to-landscape entries stay quiet.
 assert(reader_orientation_apply(DISPLAY_ORIENTATION_PORTRAIT));s_orientation.locked=DISPLAY_ORIENTATION_PORTRAIT;
 assert(reader_orientation_apply(DISPLAY_ORIENTATION_RIGHT));s_orientation.locked=DISPLAY_ORIENTATION_RIGHT;
 assert(s_landscape_notice_open&&!s_landscape_notice_mute);
 assert(reader_landscape_notice_gesture(&ctx,&chk_tap)==APP_REDRAW_PAGE&&s_landscape_notice_mute);
 assert(reader_landscape_notice_gesture(&ctx,&ok_tap)==APP_REDRAW_PAGE&&!s_landscape_notice_open&&landscape_notice_muted&&!s_reader_notice[0]);
 assert(reader_orientation_apply(DISPLAY_ORIENTATION_PORTRAIT));s_orientation.locked=DISPLAY_ORIENTATION_PORTRAIT;
 assert(reader_orientation_apply(DISPLAY_ORIENTATION_RIGHT));s_orientation.locked=DISPLAY_ORIENTATION_RIGHT;
 assert(!s_landscape_notice_open&&!s_reader_notice[0]);
 landscape_notice_muted=false;
 on_rotation_toggle(&ctx);assert(!s_orientation.automatic&&s_orientation.locked==DISPLAY_ORIENTATION_RIGHT);
 s_reader_panel=READER_PANEL_SETTINGS;assert(!rotation_available(&ctx)&&reader_orientation_sync()&&direction==0);
 assert(!reader_night_switch_visible());
 s_reader_panel=READER_PANEL_NONE;assert(reader_orientation_sync()&&direction==1);
 assert(reader_orientation_apply(DISPLAY_ORIENTATION_PORTRAIT));s_orientation.locked=DISPLAY_ORIENTATION_PORTRAIT;
 assert(reader_night_switch_visible());
 on_rotation_toggle(&ctx);assert(rotation_enabled(&ctx));s_night_enabled=true;
 landscape_notice_muted=true;
 const display_orientation_t night_directions[]={DISPLAY_ORIENTATION_LEFT,DISPLAY_ORIENTATION_INVERTED,DISPLAY_ORIENTATION_RIGHT};
 for (size_t i=0;i<sizeof(night_directions)/sizeof(*night_directions);++i){
  display_orientation_t next=night_directions[i];
  assert(reader_orientation_apply(next));s_orientation.locked=next;
  assert(direction==next&&reader_night_active()&&reader_night_switch_visible()&&rotation_enabled(&ctx));
  assert(reader_page_offset(s_reader_session.position.page)==anchor);
 }
 s_reader_panel=READER_PANEL_SETTINGS;
 assert(reader_orientation_sync()&&direction==DISPLAY_ORIENTATION_PORTRAIT);
 assert(reader_night_active()&&reader_night_switch_visible()&&s_orientation.locked==DISPLAY_ORIENTATION_RIGHT);
 s_reader_panel=READER_PANEL_NONE;
 assert(reader_orientation_sync()&&direction==DISPLAY_ORIENTATION_RIGHT&&reader_night_active()&&rotation_enabled(&ctx));
 assert(reader_page_offset(s_reader_session.position.page)==anchor);
 s_night_enabled=false;
 assert(!reader_night_switch_visible());
 on_rotation_toggle(&ctx);assert(!rotation_enabled(&ctx));
 landscape_notice_muted=false;
 int before=saves;fail_mask=1;build_attempt=0;
 assert(!reader_orientation_apply(DISPLAY_ORIENTATION_LEFT));assert(direction==1&&saves==before&&!locks&&!s_reader_notice[0]);
 assert(reader_page_offset(s_reader_session.position.page)==anchor&&s_orientation_retry_ms==125000);
 // 竖屏目标失败但原布局恢复：系统入口仍必须清理到竖屏；双失败也不能留下无效借用。
 // If portrait fails but the old layout restores, the system boundary still closes in portrait; double failures must also release invalid borrows.
 s_view=OPENING;int opens_saves=saves, opens_renders=rendered, opens_builds=build_attempt;
 assert(!on_system_overlay(&ctx)&&saves==opens_saves&&rendered==opens_renders&&build_attempt==opens_builds);
 s_view=READING;
 fail_mask=1;build_attempt=0;on_system_overlay(&ctx);assert(direction==0&&s_view==SHELF&&!s_text&&!s_orientation.automatic);
 open_book();s_orientation.automatic=true;fail_mask=3;build_attempt=0;
 assert(reader_orientation_apply(DISPLAY_ORIENTATION_RIGHT));assert(direction==0&&s_view==SHELF&&!s_text&&!s_reader_session.layout_owned&&!s_orientation.automatic);
 fail_mask=0;open_book();s_orientation.automatic=true;
 assert(reader_orientation_apply(DISPLAY_ORIENTATION_LEFT));s_orientation.locked=DISPLAY_ORIENTATION_LEFT;
 auto_turn_active=true;
 free_book();assert(direction==0&&!s_text&&!s_reader_session.layout_owned&&!s_orientation.automatic&&!s_orientation_retry_ms&&!locks&&!s_reader_notice[0]&&!s_landscape_notice_open);
 assert(!auto_turn_active);
 // 关闭后仍记住上次手动锁定的方向，而非退出前未锁定的自动方向。/ Remember the last explicit lock, not the last automatic direction before exit.
 s_view=SHELF;assert(!reader_orientation_sync()&&direction==DISPLAY_ORIENTATION_PORTRAIT);
 open_book();
 size_t reopen_anchor=reader_page_offset(s_reader_session.position.page);
 assert(reader_orientation_sync()&&direction==DISPLAY_ORIENTATION_RIGHT&&!rotation_enabled(&ctx)&&!s_landscape_notice_open);
 assert(reader_page_offset(s_reader_session.position.page)==reopen_anchor);
 // 新的手动锁定也用于下一本书；锁回正常竖屏会覆盖之前的方向。/ A new lock also applies to another book; locking portrait replaces the previous direction.
 const display_orientation_t locks_to_try[]={DISPLAY_ORIENTATION_INVERTED,DISPLAY_ORIENTATION_LEFT,DISPLAY_ORIENTATION_PORTRAIT};
 for (size_t i=0;i<sizeof(locks_to_try)/sizeof(*locks_to_try);++i){
  on_rotation_toggle(&ctx);assert(rotation_enabled(&ctx));
  display_orientation_t next=locks_to_try[i];
  assert(reader_orientation_apply(next));s_orientation.locked=next;
  if (s_landscape_notice_open) assert(reader_landscape_notice_gesture(&ctx,&ok_tap)==APP_REDRAW_PAGE);
  on_rotation_toggle(&ctx);assert(!rotation_enabled(&ctx));
  free_book();s_view=SHELF;assert(!reader_orientation_sync()&&direction==DISPLAY_ORIENTATION_PORTRAIT);
  open_book_path("other.txt");
  assert(reader_orientation_sync()==(next!=DISPLAY_ORIENTATION_PORTRAIT));
  assert(direction==next&&!rotation_enabled(&ctx)&&!s_landscape_notice_open);
 }
 free_book();
 assert(invalidates>10&&releases>10&&prepared>10&&saves>10);
 puts("PASS: real reader/session/native paginator preserve text anchors through four orientations, chrome bounds, system round trips, manual lock across book sessions, Night rotation and portrait sheet round trip, interactive landscape notice/mute, rollback, double failure and close cleanup");
}
'''

with tempfile.TemporaryDirectory(prefix="reader-orientation-") as directory:
    work = Path(directory)
    env, compiler = toolchain(work)
    stub = work / "display"
    stub.mkdir()
    (stub / "epdiy.h").write_text("#pragma once\nenum EpdRotation {EPD_ROT_LANDSCAPE,EPD_ROT_PORTRAIT,EPD_ROT_INVERTED_LANDSCAPE,EPD_ROT_INVERTED_PORTRAIT};\nint epd_width(void);\nint epd_height(void);\nenum EpdRotation epd_get_rotation(void);\nvoid epd_set_rotation(enum EpdRotation);\n")
    flags = ["-std=gnu11", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-Wno-unused-variable",
             "-g", "-fsanitize=address,undefined", "-Imain/book", "-Imain/display"]
    compat = work / "native_font_fixture.h"
    compat.write_text("#pragma once\n#include <stdbool.h>\n#include <stdlib.h>\n"
                      "int ttf_get_stroke_adjust_fine(void);\nbool ttf_get_antialias(void);\n"
                      "static inline void *heap_caps_calloc(size_t n,size_t item,int caps){(void)caps;return calloc(n,item);}\n")
    gc = "-Wl,-dead_strip" if platform.system() == "Darwin" else "-Wl,--gc-sections"
    native = [f"main/reader_engine/re_{name}.c" for name in ("arena", "chapter", "css", "css_lex", "css_match", "css_selector", "css_values",
        "doc", "dom", "footnote", "html", "html_entity", "layout_h", "layout_v", "line_edge", "paint", "position_map", "utf8_scalar", "xpointer", "xpointer_wire")]
    for name, source, extra in (
        ("policy", policy, ["-I" + str(stub), "main/display/display_orientation.c", "-Icomponents/epdiy/src", "main/book/reader_orientation.c"]),
        ("layout", layout, ["-DREADER_NATIVE_TEXT_HOST", "-ffunction-sections", "-fdata-sections", gc, "-include", str(compat),
                            "-Itools/book_layout_stubs", "-Itools/book_epub_stubs", "-Itools/book_source_host_stubs", "-Imain", "-Imain/settings",
                            "main/book/reader_session.c", "main/book/book_layout.c", "main/book/book_hyphen_en.c", "main/book/html_text.c",
                            "main/reader_engine/re_legacy_text.c", "main/book/reader_orientation.c", "tools/book_epub_stubs/reader_arena_mm.c", *native]),
    ):
        path, binary = work / f"{name}.c", work / name
        path.write_text(source)
        subprocess.run(compiler + flags + [str(path)] + extra + ["-o", str(binary)], cwd=ROOT, env=env, check=True)
        subprocess.run([str(binary)], cwd=ROOT, env=env, check=True)
