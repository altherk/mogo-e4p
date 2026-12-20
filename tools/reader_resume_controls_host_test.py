"""真实翻页、重排与恢复回归，确保不跨过未读文字。/ Actual turns/reflow must not skip unread text.
SPDX-License-Identifier: Apache-2.0
"""
from pathlib import Path
import subprocess
import tempfile
from home_cover_cache_host_test import function
from reader_progress_test_code import CONTROLLER, checkpoint_types

ROOT = Path(__file__).resolve().parents[1]
BOOK = ROOT / 'main/apps/app_book.c'
unit = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
typedef struct {int x,y,width,height;} EpdRect;
typedef struct {int64_t now_ms;int leaf;bool user_activity;} app_ctx_t;
typedef enum {APP_REDRAW_NONE,APP_REDRAW_AREA,APP_REDRAW_PAGE} app_redraw_t;
enum {READING,TOC,SHELF,READER_PANEL_NONE,READER_PANEL_TOOLS,READER_PANEL_BACKGROUND,READER_PANEL_TYPOGRAPHY_PRESETS};
static void ui_reader_bg_sheet_close(void){}
#define READER_WIDTH 684
#define READER_HEIGHT 1216
#define BOOK_TOC_ROWS 7
#define BOOK_MARGIN_MIN 0
#define BOOK_MARGIN_MAX 96
#define BOOK_MARGIN_V_MAX 138
enum { MARGIN_LEFT, MARGIN_RIGHT, MARGIN_TOP, MARGIN_BOTTOM, MARGIN_COUNT };
static int s_margin[MARGIN_COUNT], s_line_spacing;
#define MODE_GL16 1
#define E0470_TURN_RTL 1
#define E0470_TURN_LTR -1
#define ESP_LOGI(...) ((void)0)
/* F4 触摸诊断埋点与题头重算：本测试不验证其行为，桩保持调用面即可。
   F4 touch-diag logging and the heading refresh are stubbed; this test never asserts them. */
#define TD_LOGI(...) ((void)0)
#define TD_TIME(tag, expr) ((void)(tag), (expr))
static char s_requested_open[288];
static bool s_requested_open_home;
static bool s_requested_resume;
static int64_t s_resume_next_ms,s_resume_deadline_ms;
static bool s_chrome_visible[2]={true,true};
static const char *s_text="text";
static size_t s_text_len=900,s_block_count,s_jump_offset;
static void *s_blocks;
static struct {bool active;} s_dictionary_selection;
typedef struct{bool active;}reader_sweep_t;
static reader_sweep_t s_sweep;
static struct{bool active;} s_sweep_selection;
static bool s_sweep_confirm;
static void reader_selection_cancel(void *sel){(void)sel;}
static app_redraw_t dictionary_dismiss(void){s_dictionary_selection.active=false;return APP_REDRAW_PAGE;}
static int s_px=48,s_reader_panel=READER_PANEL_NONE,s_reader_slider=-1,s_view=READING;
#define s_toolbar (s_reader_panel!=READER_PANEL_NONE)
static bool s_clear_confirm,s_landscape_notice_open,s_reader_text_frame,s_reader_turn_pending;
static bool s_reader_stable_frame,s_reader_footer_strong,s_excerpt_forward;
static const char *s_turn_op;
static bool s_reader_turn_backward,s_water_turn_pending,s_reader_cleanup,draw_locked,load_failed;
static bool s_chapter_scrubber_open,s_chapter_scrubber_dragging,s_chapter_scrubber_preview_painted,s_chapter_scrubber_feedback_pending;
static int64_t s_chapter_scrubber_next_preview_ms;
static void reader_chapter_scrubber_reset(void){s_chapter_scrubber_open=s_chapter_scrubber_dragging=s_chapter_scrubber_preview_painted=s_chapter_scrubber_feedback_pending=false;s_chapter_scrubber_next_preview_ms=0;}
static int s_water_turn_dir;
static unsigned percent(size_t page){return (unsigned)page;}
static void reader_presets_reset_state(bool clear_cache){assert(!clear_cache);}
static void track_ticket_stats_at(app_ctx_t *ctx,bool flush,unsigned chapter,int pct){(void)ctx;(void)chapter;(void)pct;assert(!flush);}
static unsigned s_stats_pending_turns,s_session_turns,s_turns,journal_turns;
static void app_reading_journal_record(const char *path,const char *title,uint32_t size,unsigned chapter,uint32_t ms,uint32_t turns,int pct){
 assert(!strcmp(path,"/book.epub")&&!strcmp(title,"Book")&&size==500&&chapter==s_chapter&&!ms&&turns==1&&pct==(int)percent(s_page));journal_turns+=turns;
}
static int64_t s_last_turn_ms,s_stats_activity_ms;
static reader_checkpoint_t s_checkpoint;
static unsigned layout_span=100,reflows,paints,saves,failed_reflows;
static uint8_t full_pages;
static const char *app_settings_book_background_path(void){return "";}
static void copy_text(char *to,size_t cap,const char *from){snprintf(to,cap,"%s",from);}
static void lock_draw(void){assert(!draw_locked);draw_locked=true;}
static void unlock_draw(void){assert(draw_locked);draw_locked=false;}
static void invalidate_prep(void){}
static void prepare_inline_image(void){}
static uint32_t layout_generation;
static uint32_t book_layout_generation(void){return layout_generation;}
static bool book_file_path_supported(const char *path){return path&&*path;}
// 合并后的 toggle/turn 正文会调题头重算；本测试不验证它，桩为空并把依赖的全局补齐。
// The merged toggle/turn bodies call the heading refresh; this test never asserts it, so stub
// it out and provide the globals the body touches.
static EpdRect body_rect(void){return(EpdRect){0,0,684,s_chrome_visible[0]?100:150};}
static size_t book_layout_page_start_offset(size_t page){return page*layout_span;}
static size_t book_layout_page_for_offset(size_t off){return off/layout_span;}
static size_t book_layout_page_count(void){return (s_text_len+layout_span-1)/layout_span;}
static bool test_build_chapter(const char *text,size_t len,const void *blocks,size_t count,EpdRect r,int px){
 (void)text;(void)len;(void)blocks;(void)count;(void)px;assert(draw_locked);++reflows;
 if(failed_reflows){--failed_reflows;return false;}layout_span=r.height;return true;
}
static void save_progress(void){++saves;}
static void reader_auto_turn_reset(void){}
static unsigned excerpt_repositions;
static void reader_excerpt_reposition(void){++excerpt_repositions;}
static size_t test_chapters,load_error_at;
static unsigned loads;
static size_t book_chapter_count(void){return test_chapters;}
static bool load_chapter(app_ctx_t *ctx,size_t chapter,size_t off,bool last){
 (void)ctx;assert(chapter<test_chapters);++loads;
 if(load_failed||chapter==load_error_at)return false;
 ++layout_generation;s_chapter=chapter;s_page=last?book_layout_page_count()-1:book_layout_page_for_offset(off);return true;
}
static void set_reader_view(int view){s_view=view;}
static size_t s_selected_toc,s_jump_page;
static bool hidden_chapter[131];
static size_t hidden_page=SIZE_MAX;
static bool mock_sliced,hide_mock_slice;
static uint32_t mock_slice,mock_slices;
static unsigned slice_attempts,restores,prepare_attempts;
static uint32_t last_range;
static bool wrong_restore;
static size_t rejected_page=SIZE_MAX;
static int slice_result;
static bool book_layout_slice_info(uint32_t *index,uint32_t *count,uint32_t *text){
 if (!mock_sliced) return false;
 if(index)*index=mock_slice;
 if(count)*count=mock_slices;
 if(text)*text=0;
 return true;
}
static size_t reader_page_offset(size_t page){return book_layout_page_start_offset(page);}
static bool book_layout_page_is_hidden_image(size_t page){return hidden_chapter[s_chapter]||page==hidden_page||(mock_sliced&&mock_slice==1&&hide_mock_slice);}
static uint8_t app_settings_reader_full_pages(void){return full_pages;}
static int effect=1;
static int app_settings_reader_turn_effect(void){return effect;}
static int test_images;
static bool s_reader_image_refresh_pending;
static struct { bool comic; } test_image, *s_page_images;
#define reader_art_has_buffers() (s_page_images != NULL)
#define reader_art_first_comic() (s_page_images && s_page_images[0].comic)
static int book_layout_page_image_count(size_t page){(void)page;return test_images;}
static app_redraw_t paint_reading(app_ctx_t *ctx,int mode){(void)ctx;assert(mode==MODE_GL16);++paints;return APP_REDRAW_AREA;}
'''
unit += r"""
static int indent=2,adjustment,layout_indent=2,layout_adjustment;
static int app_settings_book_indent(void){return indent;}
static int app_settings_book_indent_adjust(void){return adjustment;}
static void app_settings_set_book_indent(uint8_t em){indent=em;}
static void app_settings_set_book_indent_adjust(int8_t px){adjustment=px;}
static void book_layout_set_first_line_indent(unsigned em){assert(draw_locked);layout_indent=em;}
static void book_layout_set_first_line_indent_adjust(int px){assert(draw_locked);layout_adjustment=px;}
"""
unit += f'\n#include "{ROOT / "main/book/reader_turn.c"}"\n'
unit += function('reader_turn_load', BOOK) + '\n'
from reader_reflow_test_code import reflow_code, turn_transaction_code
unit += turn_transaction_code(mock_slices=True)
unit += function("reader_jump_origin", BOOK) + "\n"
unit += reflow_code("indent")
unit += function('apply_reader_indent', BOOK) + '\n'
unit += function("reader_controller_progress_turn", CONTROLLER) + "\n"
for name in ('app_book_request_open', 'app_book_request_open_from_home', 'app_book_request_resume',
             'reader_night_active', 'reader_background_path', 'reader_progress_note_turn', 'reader_turn_chrome', 'turn_page'):
    if name == 'turn_page':
        unit += '#define turn_page actual_turn_page\n' + function(name, BOOK) + '\n#undef turn_page\n'
        unit += 'static app_redraw_t turn_page(app_ctx_t *ctx,int dir){app_redraw_t result=actual_turn_page(ctx,dir);assert(journal_turns==s_stats_pending_turns);return result;}\n'
    else:
        unit += function(name, BOOK) + '\n'
unit += r'''
static void reset(bool full,bool tools,size_t page,size_t chapter){
 s_text="text";s_view=READING;s_chrome_visible[0]=s_chrome_visible[1]=!full;layout_span=full?150:100;s_page=page;s_chapter=chapter;
 strcpy(s_reader_session.book.path,"/book.epub");strcpy(s_reader_session.book.title,"Book");s_reader_session.book.file_size=500;journal_turns=0;
 s_reader_panel=tools?READER_PANEL_TOOLS:READER_PANEL_NONE;s_reader_slider=2;
 reflows=paints=saves=s_stats_pending_turns=s_session_turns=s_turns=s_checkpoint.unsaved=excerpt_repositions=0;
 s_checkpoint.frame_ms=1;
 failed_reflows=0;load_failed=false;full_pages=0;
 memset(hidden_chapter,0,sizeof(hidden_chapter));s_reader_controller.hidden.direction=0;test_chapters=2;
 mock_sliced=hide_mock_slice=wrong_restore=false;rejected_page=SIZE_MAX;mock_slice=0;mock_slices=2;
 slice_attempts=restores=prepare_attempts=0;last_range=0;slice_result=ESP_OK;hidden_page=SIZE_MAX;load_error_at=SIZE_MAX;loads=0;s_reader_text_frame=s_reader_stable_frame=true;
 s_reader_turn_pending=s_water_turn_pending=s_reader_cleanup=false;s_jump_offset=0;
 s_reader_image_refresh_pending=false;s_page_images=NULL;
}
static esp_err_t step_slice(void *context,size_t chapter,uint32_t range,bool last){
 (void)context;assert(mock_sliced&&chapter==s_chapter);
 ++slice_attempts;last_range=range;
 if(slice_result!=ESP_OK)return slice_result;
 ++layout_generation;mock_slice=last?0:1;s_page=last?book_layout_page_count()-1:0;
 return ESP_OK;
}
static bool step_prepare(size_t page){
 assert(page<book_layout_page_count());++prepare_attempts;
 return page!=rejected_page;
}
static bool step_restore(void *context,const void *p){
 ++restores;
 if(mock_sliced&&!wrong_restore){++layout_generation;mock_slice=0;}
 return reader_turn_restore(context,p);
}
static reader_step_result_t step_controller(app_ctx_t *ctx,int dir){
 const reader_jump_origin_t origin=reader_jump_origin();
 const reader_step_ops_t ops={.turn={.context=ctx,.load=reader_turn_load,.prepare=step_prepare},
   .active=reader_jump_has_text,.restore=step_restore,.origin=&origin,.slice=step_slice};
 return reader_controller_turn(&s_reader_controller,&s_reader_session.position,dir,&ops);
}
static void controller_boundaries(void){
 app_ctx_t ctx={0};
 reset(false,false,8,0);mock_sliced=true;
 assert(step_controller(&ctx,1)==READER_STEP_MOVED&&s_chapter==0&&s_page==0&&mock_slice==1);
 assert(last_range==RE_CHAPTER_FROM(1)&&slice_attempts==1&&!loads&&!saves);
 assert(step_controller(&ctx,-1)==READER_STEP_MOVED&&s_page==8&&mock_slice==0);
 assert(last_range==RE_CHAPTER_THROUGH(0)&&slice_attempts==2&&prepare_attempts==2&&!loads&&!saves);
 reset(false,false,8,0);mock_sliced=true;rejected_page=0;
 assert(step_controller(&ctx,1)==READER_STEP_STAY&&s_chapter==0&&s_page==8&&mock_slice==0);
 assert(slice_attempts==1&&prepare_attempts==1&&restores==1&&!loads&&!saves);
 reset(false,false,8,0);mock_sliced=true;slice_result=ESP_ERR_INVALID_RESPONSE;
 assert(step_controller(&ctx,1)==READER_STEP_REFUSED&&s_chapter==0&&s_page==8&&mock_slice==0);
 assert(slice_attempts==1&&!loads&&!restores&&!saves);
 slice_result=ESP_ERR_NOT_FOUND;
 assert(step_controller(&ctx,1)==READER_STEP_MOVED&&s_chapter==1&&s_page==0);
 assert(slice_attempts==2&&loads==1&&!restores&&!saves);

 reset(false,false,2,0);hidden_page=3;rejected_page=4;
 assert(step_controller(&ctx,1)==READER_STEP_STAY&&s_chapter==0&&s_page==2);
 assert(prepare_attempts==2&&restores==1&&!paints&&!saves&&!journal_turns);
 reset(false,false,3,0);rejected_page=4;
 assert(step_controller(&ctx,1)==READER_STEP_REFUSED&&s_chapter==0&&s_page==3);
 assert(prepare_attempts==1&&!restores&&!saves);

 // 回滚必须恢复真实切片，而不仅是同章的旧页号。
 // A rollback must restore the real slice, not merely the old page number within the chapter.
 reset(false,false,8,0);test_chapters=1;mock_sliced=hide_mock_slice=true;
 assert(step_controller(&ctx,1)==READER_STEP_STAY&&s_chapter==0&&s_page==8&&mock_slice==0);
 assert(restores==1&&slice_attempts==1&&!loads&&!s_reader_controller.hidden.direction);
 wrong_restore=true;
 assert(step_controller(&ctx,1)==READER_STEP_ORIGIN_LOST&&mock_slice==1);
 assert(restores==2&&slice_attempts==2&&!loads&&!saves&&!paints&&!s_reader_controller.hidden.direction);
 puts("PASS: atomic slice and flat turns; empty vs failed ranges, final prepare rejection, precise slice rollback");
}

int main(void){
 controller_boundaries();
 app_ctx_t ctx={.now_ms=1000};
 reset(true,false,2,0);size_t anchor=book_layout_page_start_offset(s_page);
 assert(apply_reader_indent(&ctx,2,-7)==APP_REDRAW_PAGE&&adjustment==-7&&layout_adjustment==-7&&indent==2);
 assert(book_layout_page_start_offset(s_page)==anchor&&saves==1);
 assert(apply_reader_indent(&ctx,2,-7)==APP_REDRAW_NONE&&saves==1);
 failed_reflows=1;
 assert(apply_reader_indent(&ctx,3,12)==APP_REDRAW_NONE&&indent==2&&adjustment==-7&&layout_indent==2&&layout_adjustment==-7&&saves==1);
 assert(book_layout_page_start_offset(s_page)==anchor&&!draw_locked);
 assert(apply_reader_indent(&ctx,2,101)==APP_REDRAW_NONE&&saves==1);

 // Reopen/resume preserve their return origin; bar preferences are global and unchanged.
 for(int hidden=0;hidden<2;++hidden){
  s_chrome_visible[0]=!hidden;s_chrome_visible[1]=hidden;
  assert(app_book_request_open("/sdcard/book.epub")&&!s_requested_open_home);
  assert(app_book_request_resume("/sdcard/book.epub")&&s_requested_open_home);
  assert(app_book_request_open_from_home("/sdcard/other.epub")&&s_requested_open_home);
  assert(s_chrome_visible[0]==!hidden&&s_chrome_visible[1]==!!hidden);
 }
 assert(!app_book_request_open(NULL)&&!app_book_request_open(""));
 for(int full=0;full<2;++full)for(int tools=0;tools<2;++tools)for(int dir=-1;dir<=1;dir+=2){
  reset(full,tools,2,0);size_t destination=book_layout_page_start_offset(s_page+dir);
  app_redraw_t r=turn_page(&ctx,dir);
  assert(s_chrome_visible[0]==!full&&s_chrome_visible[1]==!full&&s_reader_panel==READER_PANEL_NONE&&s_reader_slider==-1);
  assert(s_stats_pending_turns==1&&s_session_turns==1&&paints==1&&!s_checkpoint.frame_ms&&!saves&&s_checkpoint.unsaved==1);
  assert(s_excerpt_forward==(dir>0));
  assert(excerpt_repositions==(unsigned)(dir<0));
  assert(book_layout_page_start_offset(s_page)==destination);
  assert(!reflows&&r==APP_REDRAW_PAGE&&!s_water_turn_pending&&!s_reader_turn_pending);
 }
 // 普通文字恢复正式版的翻页与周期清屏标志。/ Restore release text-turn and periodic-cleanup state.
 effect=0;
 for(int tools=0;tools<2;++tools)for(int full=0;full<2;++full)for(int prior=0;prior<2;++prior){
  reset(full,tools,2,0);s_reader_text_frame=prior;full_pages=5;s_turns=4;
  assert(turn_page(&ctx,1)!=APP_REDRAW_NONE&&!s_water_turn_pending&&s_reader_cleanup);
 }
 reset(true,false,2,0);test_images=1;s_reader_slider=-1;assert(turn_page(&ctx,1)==APP_REDRAW_AREA);
 for(int comic=0;comic<=1;++comic){
  reset(true,false,2,0);s_reader_slider=-1;s_reader_image_refresh_pending=true;
  test_image.comic=comic;s_page_images=&test_image;
  assert(turn_page(&ctx,1)==APP_REDRAW_AREA&&s_reader_turn_pending==test_image.comic&&!s_water_turn_pending);
 }
 test_images=0;effect=1;
 // Mixed/image targets and leaving an image never run the text ripple waveform.
 reset(true,false,2,0);test_images=2;s_reader_slider=-1;assert(turn_page(&ctx,1)==APP_REDRAW_AREA&&!s_water_turn_pending&&!s_reader_turn_pending);
 reset(true,false,2,0);test_images=0;s_reader_text_frame=s_reader_stable_frame=false;s_reader_slider=-1;
 assert(turn_page(&ctx,1)==APP_REDRAW_AREA&&!s_water_turn_pending&&!s_reader_turn_pending);
 // 走到隐藏章所在的两端时保持原页，不记页数或续读，也不重画空页。
 // A hidden chapter at either edge does not change the position, turn count, checkpoint or frame.
 for(int dir=-1;dir<=1;dir+=2){
  size_t chapter=dir==1?0:1,page=dir==1?8:0;
  reset(false,false,page,chapter);s_reader_slider=-1;hidden_chapter[1-chapter]=true;
  s_selected_toc=3;s_jump_page=page;s_jump_offset=page*layout_span+1;
  strcpy(s_reader_session.book.chapter_title,"TOC section");
  assert(turn_page(&ctx,dir)==APP_REDRAW_NONE);
  assert(s_chapter==chapter&&s_page==page&&s_selected_toc==3&&s_jump_page==page);
  assert(s_jump_offset==page*layout_span+1&&!strcmp(s_reader_session.book.chapter_title,"TOC section"));
  assert(!s_checkpoint.unsaved&&!paints&&!journal_turns);
  hidden_chapter[1-chapter]=false;
 }
 // 一次处理不完的隐藏章不得使翻页卡死；下一次同向按键从未扫描章继续。
 // A long hidden run cannot trap a turn; the next same-direction input resumes at the unscanned chapter.
 for(int dir=-1;dir<=1;dir+=2){
  size_t from=dir==1?0:130,to=130-from,page=dir==1?8:0,landing=8-page;
  reset(false,false,page,from);s_reader_slider=-1;test_chapters=131;
  for(size_t i=1;i<130;++i)hidden_chapter[i]=true;
  s_selected_toc=3;s_jump_page=page;s_jump_offset=page*layout_span+1;
  strcpy(s_reader_session.book.chapter_title,"TOC section");
  assert(turn_page(&ctx,dir)==APP_REDRAW_NONE);
  assert(s_chapter==from&&s_page==page&&s_selected_toc==3&&s_jump_page==page);
  assert(s_jump_offset==page*layout_span+1&&!strcmp(s_reader_session.book.chapter_title,"TOC section"));
  assert(s_reader_controller.hidden.next_chapter==to&&s_reader_controller.hidden.direction==dir&&loads==130);
  assert(!paints&&!journal_turns&&!s_checkpoint.unsaved&&!saves);
  assert(turn_page(&ctx,dir)==APP_REDRAW_AREA&&s_chapter==to&&s_page==landing);
  assert(paints==1&&journal_turns==1&&!s_reader_controller.hidden.direction&&loads==131);
 }
 // 重新排版或反向操作会取消旧游标；扫描失败不保存隐藏章。
 // Reflow or reversal discards an old cursor; scan failures never save a hidden chapter.
 for(int cancel=0;cancel<2;++cancel){
  reset(false,false,8,0);s_reader_slider=-1;test_chapters=131;
  for(size_t i=1;i<130;++i)hidden_chapter[i]=true;
  assert(turn_page(&ctx,1)==APP_REDRAW_NONE&&s_reader_controller.hidden.direction==1);
  if(cancel){
   ++layout_generation;
   assert(turn_page(&ctx,1)==APP_REDRAW_NONE&&s_chapter==0&&s_page==8&&loads==260);
   assert(s_reader_controller.hidden.direction==1&&s_reader_controller.hidden.generation==layout_generation);
  }else{
   assert(turn_page(&ctx,-1)==APP_REDRAW_AREA&&s_page==7&&!s_reader_controller.hidden.direction);
  }
 }
 reset(false,false,8,0);s_reader_slider=-1;test_chapters=4;hidden_chapter[1]=true;load_error_at=2;
 assert(turn_page(&ctx,1)==APP_REDRAW_NONE&&s_chapter==0&&s_page==8&&loads==3);
 assert(!s_reader_controller.hidden.direction&&!paints&&!journal_turns&&!saves);
 test_images=0;
 reset(false,true,0,0);assert(turn_page(&ctx,-1)==APP_REDRAW_PAGE);
 assert(s_chrome_visible[0]&&!s_toolbar&&s_page==0&&!paints&&!s_stats_pending_turns&&!excerpt_repositions);
 reset(false,true,8,1);assert(turn_page(&ctx,1)==APP_REDRAW_PAGE);
 assert(s_chrome_visible[0]&&!s_toolbar&&s_page==8&&!s_stats_pending_turns);
 reset(true,true,5,1);assert(turn_page(&ctx,1)==APP_REDRAW_PAGE&&!s_toolbar&&!reflows);
 reset(false,true,8,0);assert(turn_page(&ctx,1)==APP_REDRAW_PAGE&&s_chapter==1&&s_page==0&&s_chrome_visible[0]&&!s_toolbar);
 assert(!saves&&s_checkpoint.unsaved==READER_PROGRESS_SAVE_TURNS&&!s_checkpoint.frame_ms);
 reset(false,true,0,1);assert(turn_page(&ctx,-1)==APP_REDRAW_PAGE&&s_chapter==0&&s_page==8&&s_chrome_visible[0]&&!s_toolbar);
 assert(excerpt_repositions==1&&!saves&&s_checkpoint.unsaved==READER_PROGRESS_SAVE_TURNS&&!s_checkpoint.frame_ms);
 reset(false,true,8,0);load_failed=true;assert(turn_page(&ctx,1)==APP_REDRAW_PAGE&&s_view==TOC&&!paints&&!s_stats_pending_turns&&saves==1);
 assert(!excerpt_repositions);
 reset(false,true,0,1);load_failed=true;assert(turn_page(&ctx,-1)==APP_REDRAW_PAGE&&s_view==TOC&&!paints&&!excerpt_repositions&&saves==1);
 reset(false,true,2,0);failed_reflows=1;assert(turn_page(&ctx,1)==APP_REDRAW_PAGE);
 assert(s_text&&s_chrome_visible[0]&&!s_toolbar&&layout_span==100&&s_page==3&&reflows==0);
 reset(false,true,2,0);failed_reflows=2;assert(turn_page(&ctx,1)==APP_REDRAW_PAGE);
 assert(s_text&&s_view==READING&&s_page==3&&reflows==0&&paints==1&&s_stats_pending_turns==1);
 reset(false,false,2,0);s_landscape_notice_open=true;
 assert(turn_page(&ctx,1)==APP_REDRAW_NONE&&s_page==2&&!paints);
 s_landscape_notice_open=false;
 puts("PASS: open/resume origin and independent visibility; anchored indentation; turns retain bar state, dismiss tools and preserve chapter/boundary positions");
}
'''
from reader_session_test_state import position_state
unit = position_state(page=0) + checkpoint_types() + unit
with tempfile.TemporaryDirectory(dir=ROOT / 'build') as folder:
    c, exe = Path(folder) / 'test.c', Path(folder) / 'test'
    c.write_text(unit)
    subprocess.run(['cc', '-std=gnu11', '-Wall', '-Wextra', '-Werror',
                    '-fsanitize=address,undefined',str(c), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
