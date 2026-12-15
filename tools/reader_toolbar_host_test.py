#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""中文：验证实际底栏分发、更多入口与横竖屏命中。/ English: Exercise actual toolbar routing, More entries and orientation bounds."""
from pathlib import Path
import re
import subprocess
import tempfile

from home_cover_cache_host_test import function

ROOT = Path(__file__).resolve().parents[1]
BOOK = ROOT / 'main/apps/app_book.c'
source = BOOK.read_text()
unit = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef struct {int x,y,width,height;} EpdRect;
typedef struct {int leaf;} app_ctx_t;
typedef enum {APP_REDRAW_NONE,APP_REDRAW_PAGE,APP_REDRAW_FULL} app_redraw_t;
enum {READING,TOC};
enum {UI_READER_SETTINGS_INPUT,UI_READER_SETTINGS_PAGE,UI_READER_SETTINGS_REFRESH};
static int width=684,height=1216;
#define READER_WIDTH width
#define READER_HEIGHT height
#define READER_BAR_TOP (height-120)
#define READER_CHAPTER_BAR_HEIGHT 84
#define READER_CHAPTER_SCRUBBER_HEIGHT 152
#define READER_CHAPTER_BAR_GAP 18
#define READER_CHAPTER_BAR_SHADOW 4
#define READER_CHAPTER_BAR_TOP (READER_BAR_TOP-READER_CHAPTER_BAR_GAP-READER_CHAPTER_BAR_HEIGHT)
#define READER_CHAPTER_SCRUBBER_TOP (READER_BAR_TOP-READER_CHAPTER_BAR_GAP-READER_CHAPTER_SCRUBBER_HEIGHT)
#define BOOK_TOC_ROWS 9
typedef enum { BOOK_TOC_TAB_CHAPTERS = 0, BOOK_TOC_TAB_BOOKMARKS = 1, BOOK_TOC_TAB_HIGHLIGHTS = 2 } book_toc_tab_t;
typedef enum {
    READER_SCRUBBER_HIT_NONE, READER_SCRUBBER_HIT_BACK, READER_SCRUBBER_HIT_UNDO,
    READER_SCRUBBER_HIT_MINUS, READER_SCRUBBER_HIT_PLUS, READER_SCRUBBER_HIT_TRACK, READER_SCRUBBER_HIT_BODY,
} reader_controls_scrubber_hit_t;
'''
unit += re.search(r'^#define BOOK_TOOL_COUNT .*', (ROOT/'main/apps/reader_controls_ui.h').read_text(), re.M)[0] + '\n'
a = source.index('typedef enum {\n    READER_PANEL_NONE')
b = source.index('} reader_panel_t;', a) + len('} reader_panel_t;')
unit += source[a:b] + '\n'
unit += r'''
static reader_panel_t s_reader_panel;
static book_toc_tab_t s_toc_tab;
static int s_reader_settings_group,s_line_spacing,s_reader_slider,s_bookmark_page;
static bool s_reader_tools_toggle,s_toc_jump_open,s_toc_jump_drag,s_toc_partial_pending;
static bool s_chapter_scrubber_open,s_chapter_scrubber_dragging,s_chapter_scrubber_preview_painted,s_chapter_scrubber_feedback_pending,s_chapter_scrubber_feedback_settle;
static int64_t s_chapter_scrubber_next_preview_ms;
static bool scrubber_can_open;
static unsigned scrubber_opens,scrubber_closes,scrubber_undos,scrubber_steps;
static int last_scrubber_delta;
static bool s_bookmark_edit,s_bookmark_delete_confirm,s_bookmark_delete_error;
static unsigned annotation_opens;
static void reader_annotations_list_open(const void *session){(void)session;++annotation_opens;}
static bool selection_present;
#define ESP_OK 0
#define ESP_ERR_NOT_FOUND 1
typedef int reader_bookmarks_unbounded_t;
typedef int reader_session_t;
static reader_session_t s_reader_session;
static unsigned bookmark_reads,bookmark_prepares;
static int s_bookmark_read_status;
static int bookmark_load(const reader_session_t *session,reader_bookmarks_unbounded_t **out){assert(session==&s_reader_session);++bookmark_reads;*out=NULL;return ESP_ERR_NOT_FOUND;}
static void bookmark_snapshot_replace(reader_bookmarks_unbounded_t *marks){assert(!marks);}
static void bookmark_sheet_refresh(const reader_session_t *session,bool titles){assert(session==&s_reader_session && titles);++bookmark_prepares;}
static void bookmark_selection_clear(void){selection_present=false;}
static char s_message[64];
static size_t toc_position;
static unsigned saved,bookmarked,invalidated,chapter_jumps,bg_sheet_opened,presets_refreshed;
static int last_jump_dir;
static bool can_prev_chapter=true,can_next_chapter=true;
static int view;
static bool ui_rect_hit(EpdRect r,int x,int y){return x>=r.x&&x<r.x+r.width&&y>=r.y&&y<r.y+r.height;}
static void invalidate_prep(void){++invalidated;}
static void save_progress(void){++saved;}
static void ui_reader_bg_sheet_open(void){++bg_sheet_opened;}
static void reader_presets_refresh_from_card(void){++presets_refreshed;}
static void set_reader_view(int next){view=next;}
static size_t current_toc_position(void){return toc_position;}
static size_t s_toc_current;
static size_t book_navigation_count(void){return 32;}
static int book_toc_prepare(size_t count,size_t i){assert(count==32);return i==SIZE_MAX ? 0 : (int)(i/BOOK_TOC_ROWS);}
static void book_toc_warm_page(int page,size_t count){assert(page>=0&&count==32);}
static bool bookmark_toggle_current(void){++bookmarked;return true;}
static int app_settings_book_line_spacing(void){return 135;}
static bool reader_chapter_jump_available(int index){return index?can_next_chapter:can_prev_chapter;}
static bool reader_chapter_scrubber_available(void){return scrubber_can_open;}
static app_redraw_t reader_chapter_scrubber_open_now(void){
 if(!scrubber_can_open)return APP_REDRAW_NONE;
 s_chapter_scrubber_open=true;s_reader_tools_toggle=true;++scrubber_opens;++invalidated;return APP_REDRAW_PAGE;
}
static app_redraw_t reader_chapter_scrubber_close_to_bar(void){
 if(!s_chapter_scrubber_open)return APP_REDRAW_NONE;
 s_chapter_scrubber_open=false;s_reader_tools_toggle=true;++scrubber_closes;++invalidated;return APP_REDRAW_PAGE;
}
static app_redraw_t reader_chapter_scrubber_undo(app_ctx_t *ctx){(void)ctx;++scrubber_undos;return APP_REDRAW_PAGE;}
static app_redraw_t reader_chapter_scrubber_step(app_ctx_t *ctx,int delta){(void)ctx;++scrubber_steps;last_scrubber_delta=delta;return APP_REDRAW_PAGE;}
static app_redraw_t reader_jump_chapter(app_ctx_t *ctx,int dir){
 (void)ctx;if((dir<0&&!can_prev_chapter)||(dir>0&&!can_next_chapter))return APP_REDRAW_NONE;
 ++chapter_jumps;last_jump_dir=dir;return APP_REDRAW_PAGE;
}
'''
unit += function('reader_controls_chapter_scrubber_track_rect', BOOK.with_name('reader_controls_ui.c')) + '\n'
unit += function('reader_controls_chapter_scrubber_control_rect', BOOK.with_name('reader_controls_ui.c')) + '\n'
unit += function('reader_controls_chapter_scrubber_hit', BOOK.with_name('reader_controls_ui.c')) + '\n'
unit += function('reader_bookmarks_open', BOOK.with_name('reader_bookmarks_panel.c')) + '\n'
for name in ('reader_night_active', 'tool_rect', 'reader_chapter_bar_rect', 'reader_chapter_jump_rect', 'reader_chapter_scrubber_rect', 'reader_chapter_scrubber_reset', 'reader_more_rows', 'reader_more_top', 'reader_more_rect', 'reader_sheet_back_rect', 'reader_open_toc_tab', 'reader_open_toc'):
    unit += function(name, BOOK) + '\n'
action = function('reader_panel_action', BOOK)
a = action.index('    if (s_reader_panel == READER_PANEL_TOOLS) {')
b = action.index('    if (s_reader_panel == READER_PANEL_STATS_RECENT) {', a)
unit += '#define READER_STATS_SHEET_TOP 768\nstatic uint32_t s_recent_days[30];static bool s_recent_days_valid;\nstatic void flush_ticket_stats(void){}\nstatic bool book_ticket_recent_days(uint32_t d[30]){(void)d;return true;}\n'
unit += 'static app_redraw_t tap(app_ctx_t *ctx,uint16_t x,uint16_t y){\n' + action[a:b]
unit += 'return APP_REDRAW_NONE;}\n'
control = function('control_at', BOOK)
a = control.index('    if (s_view == READING) {')
b = control.index('    if (s_view != SHELF)', a)
unit += 'static int s_view=READING;\nstatic int feedback_at(int x,int y,EpdRect *rect){\n' + control[a:b]
unit += 'return -1;}\n'
unit += r'''
static void reset(void){
 s_reader_panel=READER_PANEL_TOOLS;s_reader_settings_group=UI_READER_SETTINGS_PAGE;
 s_line_spacing=99;s_reader_slider=5;s_reader_tools_toggle=false;
 s_toc_jump_open=s_toc_jump_drag=s_toc_partial_pending=true;strcpy(s_message,"old message");
 s_toc_tab=BOOK_TOC_TAB_HIGHLIGHTS;
 s_bookmark_edit=s_bookmark_delete_confirm=s_bookmark_delete_error=true;
 s_bookmark_page=3;annotation_opens=0;selection_present=true;
 s_chapter_scrubber_open=s_chapter_scrubber_dragging=s_chapter_scrubber_preview_painted=s_chapter_scrubber_feedback_pending=false;
 scrubber_can_open=false;scrubber_opens=scrubber_closes=scrubber_undos=scrubber_steps=0;last_scrubber_delta=0;
 saved=bookmarked=invalidated=chapter_jumps=bg_sheet_opened=presets_refreshed=bookmark_reads=bookmark_prepares=0;last_jump_dir=0;can_prev_chapter=can_next_chapter=true;view=READING;toc_position=19;
}
static void check_tool(app_ctx_t *ctx,int index){
 assert(invalidated==1&&!s_reader_tools_toggle);
 assert(saved==(unsigned)(index==0)&&bookmarked==(unsigned)(index==1));
 assert(presets_refreshed==(unsigned)(index==2));
 if(index==0){assert(view==TOC&&s_toc_tab==BOOK_TOC_TAB_CHAPTERS&&ctx->leaf==2&&!s_message[0]&&!s_toc_jump_open&&!s_toc_jump_drag);assert(s_reader_panel==READER_PANEL_NONE);}
 else {
  assert(view==READING);
  const reader_panel_t panels[]={READER_PANEL_NONE,READER_PANEL_TOOLS,READER_PANEL_FONT_SETTINGS,READER_PANEL_REFRESH_SETTINGS,READER_PANEL_MORE};
  assert(s_reader_panel==panels[index]);
  if(index==2)assert(s_reader_slider==-1&&s_line_spacing==135);
  if(index==3)assert(s_reader_settings_group==UI_READER_SETTINGS_INPUT);
 }
}
int main(void){
 app_ctx_t ctx={0};
 assert(BOOK_TOOL_COUNT==5&&!tool_rect(-1).width&&!tool_rect(5).width);
 assert(!reader_chapter_jump_rect(-1).width&&!reader_chapter_jump_rect(2).width);
 assert(!reader_more_rect(-1).width&&!reader_more_rect(2).width);
 for(int landscape=0;landscape<2;++landscape){
  width=landscape?1216:684;height=landscape?684:1216;
  for(int x=0;x<width;++x)for(int y=READER_BAR_TOP;y<height;++y){
   reset();int expected=-1;
   for(int i=0;i<BOOK_TOOL_COUNT;++i)if(ui_rect_hit(tool_rect(i),x,y)){assert(expected==-1);expected=i;}
   EpdRect feedback={0};assert(feedback_at(x,y,&feedback)==(expected<0?-1:200+expected));
   if(expected>=0){EpdRect paint=tool_rect(expected);assert(!memcmp(&paint,&feedback,sizeof(paint)));}
   app_redraw_t redraw=tap(&ctx,x,y);
   if(expected>=0){assert(redraw==APP_REDRAW_PAGE);check_tool(&ctx,expected);}
   else assert(redraw==APP_REDRAW_NONE&&!invalidated&&s_reader_panel==READER_PANEL_TOOLS);
  }
  // 悬浮章节跳转栏：上一章/下一章、禁用态、中间标题不关闭工具栏、间隙与上方正文收起工具栏。
  // Floating chapter bar: prev/next jumps, disabled boundaries, inert center, and gap/body dismiss.
  EpdRect bar=reader_chapter_bar_rect(), prev=reader_chapter_jump_rect(0), next=reader_chapter_jump_rect(1);
  assert(bar.x>=36&&bar.x+bar.width<=width-36&&bar.y>=0&&bar.y+bar.height+READER_CHAPTER_BAR_GAP==READER_BAR_TOP);
  assert(prev.x==bar.x&&next.x+next.width==bar.x+bar.width&&prev.x+prev.width<next.x);
  reset();EpdRect fb_rect={0};
  assert(feedback_at(prev.x+10,prev.y+10,&fb_rect)==210&&!memcmp(&fb_rect,&prev,sizeof(prev)));
  assert(tap(&ctx,prev.x+10,prev.y+10)==APP_REDRAW_PAGE&&chapter_jumps==1&&last_jump_dir==-1&&s_reader_panel==READER_PANEL_TOOLS);
  reset();assert(feedback_at(next.x+10,next.y+10,&fb_rect)==211&&!memcmp(&fb_rect,&next,sizeof(next)));
  assert(tap(&ctx,next.x+10,next.y+10)==APP_REDRAW_PAGE&&chapter_jumps==1&&last_jump_dir==1&&s_reader_panel==READER_PANEL_TOOLS);
  reset();can_prev_chapter=false;assert(feedback_at(prev.x+10,prev.y+10,&fb_rect)==-1);
  assert(tap(&ctx,prev.x+10,prev.y+10)==APP_REDRAW_NONE&&!chapter_jumps&&s_reader_panel==READER_PANEL_TOOLS);
  reset();can_next_chapter=false;assert(feedback_at(next.x+10,next.y+10,&fb_rect)==-1);
  assert(tap(&ctx,next.x+10,next.y+10)==APP_REDRAW_NONE&&!chapter_jumps&&s_reader_panel==READER_PANEL_TOOLS);
  reset();assert(tap(&ctx,bar.x+bar.width/2,bar.y+bar.height/2)==APP_REDRAW_NONE&&!chapter_jumps&&s_reader_panel==READER_PANEL_TOOLS);
  // 可章内跳转时：点中间区原地展开 132px 进度条，返回/回原页/−/+/书签保活/其他工具复位/点正文收起。
  // When intra-chapter jump is available: center tap expands the 132 px scrubber; back/undo/step/bookmark/dismiss all route cleanly.
  reset();scrubber_can_open=true;
  assert(tap(&ctx,bar.x+bar.width/2,bar.y+bar.height/2)==APP_REDRAW_PAGE&&s_chapter_scrubber_open&&s_reader_tools_toggle&&scrubber_opens==1&&s_reader_panel==READER_PANEL_TOOLS);
  EpdRect scrub=reader_chapter_scrubber_rect();
  assert(scrub.x==bar.x&&scrub.width==bar.width&&scrub.height==READER_CHAPTER_SCRUBBER_HEIGHT&&scrub.y+scrub.height+READER_CHAPTER_BAR_GAP==READER_BAR_TOP);
  assert(feedback_at(prev.x+10,prev.y+10,&fb_rect)==-1);
  EpdRect r_minus=reader_controls_chapter_scrubber_control_rect(scrub,READER_SCRUBBER_HIT_MINUS);
  EpdRect r_plus=reader_controls_chapter_scrubber_control_rect(scrub,READER_SCRUBBER_HIT_PLUS);
  EpdRect r_undo=reader_controls_chapter_scrubber_control_rect(scrub,READER_SCRUBBER_HIT_UNDO);
  EpdRect r_back=reader_controls_chapter_scrubber_control_rect(scrub,READER_SCRUBBER_HIT_BACK);
  assert(tap(&ctx,r_minus.x+10,r_minus.y+10)==APP_REDRAW_PAGE&&scrubber_steps==1&&last_scrubber_delta==-1&&s_chapter_scrubber_open);
  assert(tap(&ctx,r_plus.x+10,r_plus.y+10)==APP_REDRAW_PAGE&&scrubber_steps==2&&last_scrubber_delta==1&&s_chapter_scrubber_open);
  assert(tap(&ctx,r_undo.x+10,r_undo.y+10)==APP_REDRAW_PAGE&&scrubber_undos==1&&s_chapter_scrubber_open);
  EpdRect bm=tool_rect(1);
  assert(tap(&ctx,bm.x+10,bm.y+10)==APP_REDRAW_PAGE&&bookmarked==1&&s_chapter_scrubber_open&&s_reader_panel==READER_PANEL_TOOLS);
  assert(tap(&ctx,scrub.x+scrub.width/2,scrub.y+20)==APP_REDRAW_NONE&&s_chapter_scrubber_open&&s_reader_panel==READER_PANEL_TOOLS);
  assert(tap(&ctx,r_back.x+10,r_back.y+10)==APP_REDRAW_PAGE&&!s_chapter_scrubber_open&&scrubber_closes==1&&s_reader_tools_toggle&&s_reader_panel==READER_PANEL_TOOLS);
  s_chapter_scrubber_open=true;
  assert(tap(&ctx,width/2,scrub.y-1)==APP_REDRAW_PAGE&&!s_chapter_scrubber_open&&s_reader_panel==READER_PANEL_NONE&&s_reader_tools_toggle);
  reset();assert(tap(&ctx,width/2,bar.y-1)==APP_REDRAW_PAGE&&s_reader_panel==READER_PANEL_NONE&&s_reader_tools_toggle);
  reset();toc_position=SIZE_MAX;EpdRect toc=tool_rect(0);tap(&ctx,toc.x,toc.y);assert(ctx.leaf==0);
  reset();assert(tap(&ctx,width/2,READER_BAR_TOP-1)==APP_REDRAW_PAGE);
  assert(s_reader_panel==READER_PANEL_NONE&&s_reader_tools_toggle&&invalidated==1&&!saved&&!bookmarked);
 }
 width=684;height=1216;
 for(int i=0;i<2;++i){
  EpdRect r=reader_more_rect(i);
  for(int corner=0;corner<4;++corner){
   reset();s_reader_panel=READER_PANEL_MORE;
   app_redraw_t redraw=tap(&ctx,r.x+((corner&1)?r.width-1:0),r.y+((corner&2)?r.height-1:0));
   assert(!saved&&!bookmarked);
   if(i==0)assert(redraw==APP_REDRAW_PAGE&&s_reader_panel==READER_PANEL_STATS);
   if(i==1)assert(redraw==APP_REDRAW_PAGE&&s_reader_panel==READER_PANEL_BACKGROUND&&bg_sheet_opened==1);
  }
  const int gaps[][2]={{35,r.y},{648,r.y},{36,r.y-1},{36,r.y+r.height}};
  for(unsigned point=0;point<sizeof(gaps)/sizeof(gaps[0]);++point){
   reset();s_reader_panel=READER_PANEL_MORE;
   assert(tap(&ctx,gaps[point][0],gaps[point][1])==APP_REDRAW_NONE&&s_reader_panel==READER_PANEL_MORE&&!invalidated);
  }
 }
 // 阅读统计里的「查看书签」改为直达目录页的书签 Tab。/ Stats "View bookmarks" opens TOC on the Bookmarks tab.
 reset();s_reader_panel=READER_PANEL_STATS;
 assert(tap(&ctx,100,READER_STATS_SHEET_TOP+340)==APP_REDRAW_PAGE&&view==TOC&&s_toc_tab==BOOK_TOC_TAB_BOOKMARKS&&s_reader_panel==READER_PANEL_NONE&&bookmark_reads==1&&bookmark_prepares==1);
 reset();s_reader_panel=READER_PANEL_MORE;tap(&ctx,64,reader_more_top()+57);assert(s_reader_panel==READER_PANEL_TOOLS&&invalidated==1);
 reset();s_reader_panel=READER_PANEL_MORE;assert(tap(&ctx,342,1200)==APP_REDRAW_NONE&&s_reader_panel==READER_PANEL_MORE&&!invalidated);
 reset();s_reader_panel=READER_PANEL_MORE;tap(&ctx,342,reader_more_top()-1);assert(s_reader_panel==READER_PANEL_NONE&&invalidated==1);
 puts("PASS: five actual toolbar actions, every portrait/landscape bar pixel, feedback geometry, TOC anchor, typography initialization, More destinations/reset, inert gutters and dismiss without turning");
}
'''
with tempfile.TemporaryDirectory(dir=ROOT / 'build') as folder:
    path = Path(folder)
    (path / 'test.c').write_text(unit)
    subprocess.run(['cc', '-std=gnu11', '-Wall', '-Wextra', '-Werror',
                    '-fsanitize=address,undefined', str(path / 'test.c'), '-o', str(path / 'test')], check=True)
    subprocess.run([str(path / 'test')], check=True)

# 真实章节快捷跳转回归：覆盖目录项（含 TXT 偏移/EPUB 锚点）、无目录回退物理章、首末边界与加载失败恢复。
# Exercise real chapter jump resolution, title normalization, boundary disabling, and load-failure handling.
jump_unit = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "reader_turn.h"
typedef struct {bool user_activity;int64_t now_ms; int leaf;} app_ctx_t;
typedef enum {APP_REDRAW_NONE,APP_REDRAW_PAGE} app_redraw_t;
enum {SHELF,READING,READER_PANEL_NONE,READER_PANEL_TOOLS};
#define ESP_OK 0
#define ESP_FAIL -1
typedef int esp_err_t;
static int s_view=READING,s_reader_panel=READER_PANEL_TOOLS;
static const char *s_text="body";
static bool s_clear_confirm,s_reader_chrome_fp_valid,s_reader_footer_pending,s_reader_image_refresh_pending;
static bool s_reader_footer_strong,s_water_turn_pending,s_reader_turn_pending,s_reader_text_frame;
static bool s_reader_stable_frame,s_reader_tools_toggle;
static void reader_chapter_scrubber_reset(void){}
#define MOGO_READER_NIGHT_27 1
static bool s_night_enabled,s_night_turn_pending,comic;
static bool book_is_epub_comic(void){return comic;}
static int64_t s_stats_activity_ms,s_reader_notice_until;
static size_t s_selected_toc, s_jump_offset, s_jump_page;
static char s_reader_notice[128],s_message[128],s_chapter_heading_title[128];
static struct {
 reader_position_t position;
 struct {char chapter_title[128];} book;
} s_reader_session;
typedef struct {size_t chapter,source_offset;const char *anchor;const char *title;} nav_entry_t;
static nav_entry_t nav_items[8];
static size_t nav_count,ch_count,cur_toc;
static char raw_ch_titles[8][64];
static unsigned saves,invalidates,repositions,loads,skips;
static int last_skip_dir;
static size_t loaded_chapter,loaded_source;
static const char *loaded_anchor;
static bool fail_load,drop_text_on_load,drop_text_on_skip;
static bool nav_uncached,txt_nav;
static bool toc_current_anchor_offset(const char *a,size_t *off){
 if(!strcmp(a,"one")){*off=3;return true;}
 if(!strcmp(a,"two")){*off=7;return true;}
 if(!strcmp(a,"a")){*off=0;return true;}
 return false;
}
static unsigned toc_lookups;
static size_t book_chapter_count(void){return ch_count;}
static size_t book_navigation_count(void){++toc_lookups;return nav_count;}
static size_t actual_current_toc_position(void);
static bool use_actual_toc;
static size_t current_toc_position(void){++toc_lookups;return use_actual_toc?actual_current_toc_position():cur_toc;}
static size_t reader_page_offset(size_t page){return page;}
static bool book_navigation_txt_position(size_t chapter,size_t off,size_t *pos){
 (void)chapter;(void)off;if(!txt_nav)return false;*pos=cur_toc;return true;
}
static size_t book_navigation_chapter(size_t i){assert(i<nav_count);return nav_items[i].chapter;}
static const char *book_navigation_anchor(size_t i){assert(i<nav_count);return nav_items[i].anchor;}
static size_t book_navigation_source_offset(size_t i){assert(i<nav_count);return nav_items[i].source_offset;}
static esp_err_t book_navigation_title(size_t i,char *out,size_t cap){
 if(i>=nav_count||!nav_items[i].title)return ESP_FAIL;
 snprintf(out,cap,"%s",nav_items[i].title);return ESP_OK;
}
static esp_err_t book_chapter_title(size_t i,char *out,size_t cap){
 if(i>=ch_count||!raw_ch_titles[i][0])return ESP_FAIL;
 snprintf(out,cap,"%s",raw_ch_titles[i]);return ESP_OK;
}
static esp_err_t book_navigation_title_cached(size_t i,char *out,size_t cap){
 return nav_uncached?ESP_FAIL:book_navigation_title(i,out,cap);
}
static esp_err_t book_chapter_title_cached(size_t i,char *out,size_t cap){return book_chapter_title(i,out,cap);}
static void copy_text(char *dst,size_t cap,const char *src){snprintf(dst,cap,"%s",src);}
static void reader_footer_strip_number(char *dst,size_t cap,const char *src){copy_text(dst,cap,src);}
static size_t saved_chapter;
static size_t staged_chapter;
static void reader_stage_jump_position(void){staged_chapter=s_reader_session.position.chapter;}
static void reader_flush_jump_origin(void){++saves;saved_chapter=staged_chapter;}
static void reader_queue_jump_landing(void){staged_chapter=s_reader_session.position.chapter;}
static void invalidate_prep(void){++invalidates;}
static void reader_excerpt_reposition(void){++repositions;}
static bool load_chapter_at(app_ctx_t *ctx,size_t chapter,size_t off,bool end,const char *anchor,size_t source){
 (void)ctx;assert(off==0&&!end);++loads;
 if(fail_load){if(drop_text_on_load)s_text=NULL;return false;}
 s_reader_session.position.chapter=chapter;s_reader_session.position.page=0;
 loaded_chapter=chapter;loaded_anchor=anchor;loaded_source=source;
 return true;
}
static size_t hidden_chapter=SIZE_MAX, hidden_first=SIZE_MAX, page_count=1;
static size_t book_layout_page_count(void){return page_count;}
static bool book_layout_page_is_hidden_image(size_t page){
 return s_reader_session.position.chapter==hidden_chapter || (!page && s_reader_session.position.chapter==hidden_first);
}
static void free_book(void){s_text=NULL;}
static void prepare_inline_image(void){}
static bool load_chapter(app_ctx_t *ctx,size_t chapter,size_t offset,bool last){
 if(!load_chapter_at(ctx,chapter,offset,false,NULL,SIZE_MAX))return false;
 if(last)s_reader_session.position.page=page_count-1;
 return true;
}
static void count_skip(int dir){++skips;last_skip_dir=dir;if(drop_text_on_skip)s_text=NULL;}
'''
from reader_reflow_test_code import jump_origin_code
jump_unit += jump_origin_code(exact_ui=True)
jump_unit += function('current_toc_position', BOOK).replace('current_toc_position', 'actual_current_toc_position') + '\n'
jump_unit += function('reader_turn_load', BOOK) + '\n'
jump_unit += function('reader_scan_hidden_to', BOOK).replace('const reader_turn_ops_t ops', 'count_skip(direction); const reader_turn_ops_t ops') + '\n'
for name in ('reader_night_active' , 'reader_footer_chapter_name', 'reader_chapter_jump_target', 'reader_chapter_jump_available',
             'reader_chapter_bar_title', 'reader_jump_chapter'):
    jump_unit += function(name, BOOK) + '\n'
jump_unit += r'''
static void reset_jump(void){
 s_view=READING;s_reader_panel=READER_PANEL_TOOLS;s_text="body";s_clear_confirm=false;
 s_reader_chrome_fp_valid=true;s_reader_footer_pending=true;s_reader_image_refresh_pending=true;
 s_reader_footer_strong=s_water_turn_pending=s_reader_turn_pending=s_reader_text_frame=s_reader_stable_frame=true;
 s_night_enabled=s_night_turn_pending=comic=false;
 s_reader_tools_toggle=true;s_stats_activity_ms=0;s_reader_notice_until=0;s_selected_toc=0;
 s_reader_notice[0]=s_message[0]=s_chapter_heading_title[0]=0;
 memset(&s_reader_session,0,sizeof(s_reader_session));
 staged_chapter=saved_chapter=SIZE_MAX;saves=invalidates=repositions=loads=skips=0;last_skip_dir=0;
 loaded_chapter=SIZE_MAX;loaded_source=SIZE_MAX;loaded_anchor=NULL;
 fail_load=drop_text_on_load=drop_text_on_skip=nav_uncached=txt_nav=false;toc_lookups=0;
}
int main(void){
 app_ctx_t ctx={.now_ms=1000};
 // 1. 目录模式：含坏目录项跳过、EPUB 锚点、TXT 源偏移、扉页(SIZE_MAX)与首末边界。
 // 1. TOC mode: skip invalid targets, preserve EPUB anchors & TXT offsets, SIZE_MAX cover, boundaries.
 ch_count=4;nav_count=4;
 nav_items[0]=(nav_entry_t){0,120,NULL,"  第一章\n\t开端  "};
 nav_items[1]=(nav_entry_t){99,SIZE_MAX,NULL,"坏目录项"};
 nav_items[2]=(nav_entry_t){1,SIZE_MAX,"sec2","第二章 旅途"};
 nav_items[3]=(nav_entry_t){3,840,NULL,"第三章 尾声"};
 reset_jump();cur_toc=SIZE_MAX;
 assert(!reader_chapter_jump_available(0)&&reader_chapter_jump_available(1));
 assert(reader_jump_chapter(&ctx,-1)==APP_REDRAW_NONE&&!loads);
 assert(reader_jump_chapter(&ctx,1)==APP_REDRAW_PAGE&&loads==1&&loaded_chapter==0&&loaded_source==120&&loaded_anchor==NULL);
 assert(s_selected_toc==0&&!strcmp(s_reader_session.book.chapter_title,"  第一章\n\t开端  "));
 assert(skips==1&&last_skip_dir==1&&!saves&&staged_chapter==0&&repositions==1&&!s_reader_tools_toggle&&s_reader_panel==READER_PANEL_TOOLS);
 cur_toc=0;
 char title[64];reader_chapter_bar_title(title,sizeof(title));
 assert(!strcmp(title,"第一章 开端"));
 assert(!reader_chapter_jump_available(0)&&reader_chapter_jump_available(1));
 // 跳过坏目录项 index 1，直接命中 index 2（EPUB 锚点）。/ Skip invalid entry 1 and hit entry 2 with EPUB anchor.
 assert(reader_jump_chapter(&ctx,1)==APP_REDRAW_PAGE&&loaded_chapter==1&&loaded_source==SIZE_MAX&&loaded_anchor&&!strcmp(loaded_anchor,"sec2")&&s_selected_toc==2);
 cur_toc=2;
 assert(reader_chapter_jump_available(0)&&reader_chapter_jump_available(1));
 // 上一章略过无效目录项，先在选中章内找可见页。
 // Previous chapter also skips invalid entry 1 back to index 0, with forward hidden-image skip.
 assert(reader_jump_chapter(&ctx,-1)==APP_REDRAW_PAGE&&loaded_chapter==0&&loaded_source==120&&last_skip_dir==1&&s_selected_toc==0);
 cur_toc=3;
 assert(reader_chapter_jump_available(0)&&!reader_chapter_jump_available(1));
 assert(reader_jump_chapter(&ctx,1)==APP_REDRAW_NONE);

 // 2. 无目录时退回物理章节（含单章禁止两端跳转）。
 // 2. Fallback to raw chapter indices when TOC is absent, including single-chapter disabling.
 nav_count=0;ch_count=1;reset_jump();
 assert(!reader_chapter_jump_available(0)&&!reader_chapter_jump_available(1));
 ch_count=3;strcpy(raw_ch_titles[1],"物理第二章");
 reset_jump();s_reader_session.position.chapter=1;
 reader_chapter_bar_title(title,sizeof(title));assert(!strcmp(title,"物理第二章"));
 assert(reader_chapter_jump_available(0)&&reader_chapter_jump_available(1));
 assert(reader_jump_chapter(&ctx,1)==APP_REDRAW_PAGE&&loaded_chapter==2&&loaded_source==SIZE_MAX&&!loaded_anchor);
 assert(reader_jump_chapter(&ctx,-1)==APP_REDRAW_PAGE&&loaded_chapter==1&&last_skip_dir==1);

 // 夜间正文跳章才请求夜间翻页；不覆盖工具栏、日间、漫画或失败反馈。
 // Only successful bare night-reader jumps request night output, not tools, day, comics, or failure feedback.
 reset_jump();s_reader_panel=READER_PANEL_NONE;s_night_enabled=true;s_reader_session.position.chapter=1;
 assert(reader_night_active());
 assert(reader_jump_chapter(&ctx,1)==APP_REDRAW_PAGE&&s_night_turn_pending);
 s_night_turn_pending=false;
 assert(reader_jump_chapter(&ctx,1)==APP_REDRAW_NONE&&!s_night_turn_pending);
 assert(reader_jump_chapter(&ctx,-1)==APP_REDRAW_PAGE&&s_night_turn_pending);
 assert(!s_reader_turn_pending&&!s_water_turn_pending);
 s_night_turn_pending=false;fail_load=true;
 assert(reader_jump_chapter(&ctx,1)==APP_REDRAW_PAGE&&s_reader_notice[0]&&!s_night_turn_pending);
 fail_load=false;s_night_enabled=false;
 assert(reader_jump_chapter(&ctx,1)==APP_REDRAW_PAGE&&!s_night_turn_pending);
 s_night_enabled=comic=true;
 assert(reader_jump_chapter(&ctx,-1)==APP_REDRAW_PAGE&&!s_night_turn_pending);
 comic=false;s_reader_panel=READER_PANEL_TOOLS;
 assert(reader_jump_chapter(&ctx,1)==APP_REDRAW_PAGE&&!s_night_turn_pending);

 // 正文首屏不为冷目录查询触发扫描；TXT 仍使用当前位置的导航标题。
 // First paint never prepares a cold TOC; TXT retains position-based labels.
 reset_jump();s_reader_session.position.chapter=1;s_selected_toc=SIZE_MAX;
 nav_uncached=true;
 reader_footer_chapter_name(title,sizeof(title));assert(!strcmp(title,"物理第二章")&&!toc_lookups);
 s_selected_toc=0;reader_footer_chapter_name(title,sizeof(title));assert(!strcmp(title,"物理第二章")&&!toc_lookups);
 nav_uncached=false;nav_count=1;cur_toc=0;txt_nav=true;
 nav_items[0]=(nav_entry_t){0,42,NULL,"TXT 当前标题"};
 reader_footer_chapter_name(title,sizeof(title));assert(!strcmp(title,"TXT 当前标题")&&!toc_lookups);
 txt_nav=false;nav_items[0].chapter=1;reader_footer_chapter_name(title,sizeof(title));
 assert(!strcmp(title,"TXT 当前标题")&&!toc_lookups);
 nav_count=0;

 // 3. 加载失败：保留正文时提示错误，正文丢失时回书架并关面板。
 // 3. Load failure: toast error when body remains, return to shelf if body was lost.
 reset_jump();s_reader_session.position.chapter=1;fail_load=true;ctx.now_ms=3000;
 assert(reader_jump_chapter(&ctx,1)==APP_REDRAW_PAGE&&s_view==READING&&s_reader_panel==READER_PANEL_TOOLS);
 assert(saves==1 && saved_chapter==1);
 assert(strstr(s_reader_notice,"章节加载失败")&&s_reader_notice_until==5000&&!s_reader_tools_toggle);
 reset_jump();s_reader_session.position.chapter=1;fail_load=true;drop_text_on_load=true;
 assert(reader_jump_chapter(&ctx,1)==APP_REDRAW_PAGE&&s_view==SHELF&&s_reader_panel==READER_PANEL_NONE);
 assert(saves==1 && saved_chapter==1);
 reset_jump();s_reader_session.position.chapter=1;drop_text_on_skip=true;
 assert(reader_jump_chapter(&ctx,1)==APP_REDRAW_PAGE&&s_view==SHELF&&s_reader_panel==READER_PANEL_NONE);
 assert(saves==1 && saved_chapter==1);
 // 正文 C 按上一章会越过纯隐藏的 B，落到正文 A，目录和进度都改为 A。
 // Previous from prose C crosses hidden-only B and commits prose A and its own TOC metadata.
 reset_jump();nav_count=3;ch_count=3;s_reader_session.position.chapter=2;s_selected_toc=2;use_actual_toc=true;
 nav_items[0]=(nav_entry_t){0,SIZE_MAX,NULL,"Earlier prose"};
 nav_items[1]=(nav_entry_t){1,SIZE_MAX,NULL,"Hidden CSS-only"};
 nav_items[2]=(nav_entry_t){2,SIZE_MAX,NULL,"Current prose"};
 hidden_chapter=1;hidden_first=0;page_count=3;
 assert(reader_jump_chapter(&ctx,-1)==APP_REDRAW_PAGE);
 assert(s_reader_session.position.chapter==0 && staged_chapter==0 && s_selected_toc==0 && actual_current_toc_position()==0);
 assert(!strcmp(s_reader_session.book.chapter_title,"Earlier prose"));
 assert(s_reader_session.position.page==1 && loads==3 && skips==3 && !saves && staged_chapter==0);
 // 替代章至少两页可见；先命中章末，再从章首找第一页，不能直接提交章末。
 // The reverse scan found the tail, but a chapter shortcut must commit the first visible page instead.
 hidden_chapter=hidden_first=SIZE_MAX;page_count=1;
 // 原书章节允许乱序；纯分组不参与当前位置，页内选择最近且不超前的锚点。/ Authored entries may be out of spine order; ignore groups, choosing the nearest nonfuture page anchor.
 nav_count=6;ch_count=3;s_reader_session.position.chapter=1;s_reader_session.position.page=8;s_selected_toc=3;
 nav_items[0]=(nav_entry_t){SIZE_MAX,SIZE_MAX,NULL,"Volume"};
 nav_items[1]=(nav_entry_t){2,SIZE_MAX,NULL,"Afterword"};
 nav_items[2]=(nav_entry_t){1,SIZE_MAX,"missing","Invalid anchor"};
 nav_items[3]=(nav_entry_t){1,SIZE_MAX,"one","Earlier anchor"};
 nav_items[4]=(nav_entry_t){1,SIZE_MAX,"two","Later anchor"};
 nav_items[5]=(nav_entry_t){0,SIZE_MAX,NULL,"Preface"};
 assert(actual_current_toc_position()==4);
 s_reader_session.position.page=5;assert(actual_current_toc_position()==3);
 s_reader_session.position.page=0;assert(actual_current_toc_position()==5);
 puts("PASS: floating chapter jump resolves TOC/anchors/offsets/raw chapters, trims title whitespace, honors boundaries, recovers from load failures and marks bare night jumps");
}
'''
with tempfile.TemporaryDirectory(dir=ROOT / 'build') as folder:
    path = Path(folder)
    (path / 'jump_test.c').write_text(jump_unit)
    subprocess.run(['cc', '-std=gnu11', '-Wall', '-Wextra', '-Werror',
                    '-fsanitize=address,undefined', '-I', str(ROOT / 'main/book'), str(path / 'jump_test.c'), str(ROOT / 'main/book/reader_turn.c'), '-o', str(path / 'jump_test')], check=True)
    subprocess.run([str(path / 'jump_test')], check=True)
