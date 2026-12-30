"""书架差分反馈与状态栏实际函数回归。/ Actual shelf feedback and status-bar regression.
SPDX-License-Identifier: Apache-2.0
"""
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from reader_progress_test_code import CONTROLLER, checkpoint_types

root = Path(__file__).resolve().parents[1]


def function(path, name):
    from home_cover_cache_host_test import function as extract_function
    return extract_function(name, root / path)


shelf = r'''
static int reader_width = 684, reader_height = 1216;
#define READER_WIDTH reader_width
#define READER_HEIGHT reader_height
#include <assert.h>
#include <stdbool.h>
static bool reader_orientation_sync(void){return false;}
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stddef.h>
typedef struct {int x,y,width,height;} EpdRect;
typedef struct {void *hl;uint8_t *fb;int64_t now_ms;unsigned leaf;void *request_app;bool user_activity,request_menu;} app_ctx_t;
typedef enum {APP_REDRAW_NONE,APP_REDRAW_DONE,APP_REDRAW_AREA,APP_REDRAW_PAGE,APP_REDRAW_FULL} app_redraw_t;
enum {SHELF,MANAGE,READING,READER_PANEL_NONE,TOC,EDIT,SEARCH,CATEGORIES,HIGHLIGHT_NOTE,READER_PANEL_FONT_PICKER,READER_PANEL_BACKGROUND,PRESET_RENAME,READER_PANEL_TYPOGRAPHY_PRESETS,BULK,DICT_EDIT,UI_HL_MENU_NONE=0};
#define BOOK_BULK_ROWS 7
static void ui_reader_bg_sheet_close(void){}
enum EpdDrawMode {MODE_GL16,MODE_DU,MODE_GC16};
enum EpdDrawError {EPD_DRAW_SUCCESS,EPD_DRAW_ERROR,EPD_DRAW_INVALID_CROP,EPD_DRAW_NO_PHASES_AVAILABLE};
#define APP_PAGE_REFRESH_MODE MODE_GL16
#define SHELF_BOOK_LIFT_PX 16
#define portMAX_DELAY 0
static const int normalize_wave=5,normalize_gray_wave=6,comic_wave=7;
static const int E0470_WAVEFORM=0,E0470_FULL_WAVEFORM=1,E0470_FOLLOW_WAVEFORM=2,E0470_TEXTTURN_WAVEFORM=3,E0470_SOFT_TEXTTURN_WAVEFORM=4;
static const int* display_reader_text_waveform(void){return &E0470_SOFT_TEXTTURN_WAVEFORM;}
static const char *TAG="test";
static int s_view,s_presented_view,s_reader_panel,s_pressed_control,s_reader_slider;
static bool s_shelf_page_pending,s_shelf_feedback_pending,s_reader_cleanup,s_reader_entry_full,s_reader_image_refresh_pending,s_toolbar,s_clear_confirm;
static bool s_chrome_visible[2]={true,true},s_reader_progress_bar=true;
static int s_turn_cached = -1;
static const char *s_turn_op;
static unsigned s_turn_paint_ms;
static const char *logged_op;
static bool logging_reader;
static void system_log_reader_begin(const char *op,unsigned chapter,unsigned page,unsigned pages,int cached,bool prep){
 assert(!logging_reader); logging_reader=true;logged_op=op;
 (void)chapter;(void)page;(void)pages;(void)cached;(void)prep;
}
static void system_log_reader_end(void){assert(logging_reader);logging_reader=false;}
static bool s_reader_turn_backward,s_water_turn_pending,s_reader_footer_pending,s_reader_turn_pending,s_reader_text_frame;
static void reader_auto_turn_reset(void){}
static bool s_excerpt_forward;
static char s_reader_notice[64];
static bool s_landscape_notice_open;
static int64_t s_dictionary_notice_until;
static reader_checkpoint_t s_checkpoint;
// 书摘由专用回归验证；此处只保留真实呈现和翻页调用的状态边界。
// Dedicated excerpt tests cover selection; retain its state boundary for actual present/turn calls here.
static void reader_excerpt_presented(bool body_ok,bool body_updated){(void)body_ok;(void)body_updated;s_excerpt_forward=false;}
static void reader_excerpt_reposition(void){s_excerpt_forward=false;}
static bool s_shelf_key_paint_pending;
static app_redraw_t shelf_key_paint(app_ctx_t *ctx){(void)ctx;return APP_REDRAW_NONE;}
static bool reader_indent_present(app_ctx_t *ctx,app_redraw_t redraw){(void)ctx;(void)redraw;return false;}
// 正文反馈测试不打开目录或章内进度条。/ Body feedback cases keep TOC and chapter scrubbers closed.
static bool s_toc_partial_pending,s_chapter_scrubber_open,s_chapter_scrubber_presented;
static void reader_chapter_scrubber_reset(void){s_chapter_scrubber_open=s_chapter_scrubber_presented=false;}
static bool reader_chapter_scrubber_present(app_ctx_t *ctx,app_redraw_t redraw){(void)ctx;(void)redraw;return false;}
static bool toc_jump_present(app_ctx_t *ctx,app_redraw_t redraw){(void)ctx;(void)redraw;return false;}
static bool reader_slider_present(app_ctx_t *ctx,app_redraw_t redraw){(void)ctx;(void)redraw;return false;}
static bool reader_presets_present(app_ctx_t *ctx,app_redraw_t redraw){(void)ctx;(void)redraw;return false;}
static bool s_font_picker_page_pending, picker_scale;
static unsigned picker_prepares, picker_paints, draw_lock_depth;
static int picker_scale_percent=100;
static int app_settings_system_font_size(void){return picker_scale_percent;}
static void ui_text_set_system_scale(bool enabled){assert(draw_lock_depth==1);picker_scale=enabled;}
typedef int app_panel_font_t;
static app_panel_font_t app_font_begin_reader_panel(void){ui_text_set_system_scale(true);return 1;}
static void app_font_end_reader_panel(app_panel_font_t saved){assert(saved==1);ui_text_set_system_scale(false);}

static void app_font_prepare_reader_panel(void){assert(draw_lock_depth==1);}
static void app_font_release_reader_panel(void){assert(draw_lock_depth==1);}
static void prepare_font_picker_previews(void){
 assert(draw_lock_depth==1&&!picker_scale&&s_reader_panel==READER_PANEL_FONT_PICKER);++picker_prepares;
}
static void draw_font_picker(uint8_t *fb){assert(fb&&draw_lock_depth==1&&picker_scale);++picker_paints;}
enum {UI_PAGER_FIRST,UI_PAGER_PREVIOUS,UI_PAGER_NEXT,UI_PAGER_LAST};
#define SHELF_PAGER_Y 1040
static EpdRect shelf_page_arrow_rect(int direction){return direction<0?(EpdRect){36,SHELF_PAGER_Y,120,50}:(EpdRect){528,SHELF_PAGER_Y,120,50};}
#define UI_LOCK_WIDTH 684
#define UI_LOCK_HEIGHT 1216
static enum EpdDrawMode s_mode;
static EpdRect s_area,s_du_area;
static unsigned s_du_count;
static int64_t s_du_ms;
static int s_water_turn_dir;
static void *s_prep_done;
static int s_prep_page=-1;
static struct {bool started;unsigned generation;} s_prep_cursor;
static unsigned shelf_paging_marks;
static void display_main_transition_shelf_page(void){++shelf_paging_marks;}
static unsigned pushes;
static int route;
static enum EpdDrawMode pushed_mode;
static EpdRect pushed_area;
static int trace_route[256], trace_mode[256], trace_wave[256];
static EpdRect trace_area[256];
static unsigned trace_count;
enum {DIFF=1,AREA,FULL,WHOLE,FAST,WATER,READER,LOCAL_FULL,READER_IMAGE_GRAY};
static int test_style;static bool test_fast;
static int app_settings_shelf_style(void){return test_style;}
static bool app_settings_main_fast_refresh(void){return test_fast;}
#define APP_SHELF_STYLE_NOTEPAD 6
#define UI_NOTEPAD_ROWS 10
static int shelf_rows(void){return test_style==APP_SHELF_STYLE_NOTEPAD?UI_NOTEPAD_ROWS:test_style==5?4:9;}
typedef struct {char name[20],author[20],path[32];bool removed,selected,has_progress,author_checked,author_pending;unsigned pct;} shelf_entry_t;
static shelf_entry_t s_shelf[10];
static int s_visible_count;
static unsigned s_shelf_author_rows;
static int64_t s_shelf_author_retry_ms;
static unsigned test_notepad_draws;
static void ui_notepad_line(uint8_t *fb,int r,bool selecting,bool selected,bool pressed,bool fast,const char *title,const char *author,unsigned pct){
    (void)fb;(void)selecting;(void)selected;(void)pressed;(void)fast;(void)title;
    assert(r==9&&!strcmp(author,"Test")&&pct==100);++test_notepad_draws;
}
static bool s_cover_batch_present_pending,s_reader_tools_toggle,s_reader_footer_strong,s_reader_stable_frame;
static bool s_shelf_selecting, test_header_background;
static unsigned test_header_applies;
static EpdRect test_header_area;
static bool ui_header_bg_active(void){return test_header_background;}
static void ui_header_bg_apply(uint8_t *fb,EpdRect area,const void *protect){
 assert(fb && !protect);test_header_area=area;++test_header_applies;
}
static EpdRect shelf_header_action_rect(int);
static EpdRect shelf_manage_rect(void){return shelf_header_action_rect(0);}
static EpdRect shelf_import_rect(void){return shelf_header_action_rect(1);}
static bool display_present_begin(void){return true;}
static void display_present_end(bool held){assert(held);}
static app_redraw_t dictionary_dismiss(void);
static int s_presented_panel;
static bool s_dictionary_presented,s_dictionary_feedback_pending;
static bool s_reader_notice_presented;
static struct {bool active;} s_dictionary_selection;
typedef struct{bool active;}reader_sweep_t;
static reader_sweep_t s_sweep;
static struct{bool active;} s_sweep_selection;
static bool s_sweep_confirm;
static void __attribute__((unused)) reader_selection_cancel(void *sel){(void)sel;}
static void __attribute__((unused)) reader_sweep_reset(reader_sweep_t *sw){(void)sw;}
static void __attribute__((unused)) draw_sweep_confirm(uint8_t *fb){(void)fb;}
static struct {bool open;int top;} s_dictionary_view;
static struct {int mode;} s_highlight_menu;
static app_redraw_t dictionary_dismiss(void){s_dictionary_selection.active=false;s_dictionary_view.open=false;return APP_REDRAW_PAGE;}
static unsigned s_reader_chrome_fp;static bool s_reader_chrome_fp_valid;
static unsigned reader_chrome_fingerprint(void){return 0;}
static int s_category_covers;
static struct {int screen;}s_category_ui;
#define CATEGORY_BOOKS 1
static bool book_shelf_covers_pending(int *cover){(void)cover;return false;}
static int s_reader_power;
static int64_t s_reader_clock_minute;
static int reader_status_power(void){return 0;}
static bool reader_status_visible(void){return false;}
static EpdRect reader_status_area(void){return (EpdRect){24,18,156,44};}
/* F4 诊断埋点宏（touch_diag.h 默认关）；提取的函数引用它们，桩按关闭态展开。/ The F4 diag
   macros (touch_diag.h, off by default) are referenced by extracted functions; stub them disabled. */
#define TD_LOGI(...) do { } while (0)
#define TD_TIME(src, ...) do { __VA_ARGS__; } while (0)
static int64_t ui_nav_clock_minute(void){return 100;}
static void reader_status_paint(uint8_t *fb){(void)fb;}
static bool shelf_cover_frame_ready(void){return true;}
#define READER_PANEL_BACKGROUND_PREVIEW 98
static const char *app_settings_book_background_path(void){return "";}
static void ui_reader_background_prepare(const char *path){(void)path;}
static unsigned test_list_draws,test_prepares;
static EpdRect paint_list_cover_feedback(app_ctx_t *ctx,int row){(void)ctx;++test_list_draws;return (EpdRect){71,228+row*197,120,164};}
static EpdRect row_rect(int row){return (EpdRect){42+(row%3)*210,220+(row/3)*272,176,240};}
static const char *s_text;
static void prepare_inline_image(void){}
static bool test_check_cached;
static unsigned test_button_draws,test_body_draws;
static void draw_shelf_header_button(uint8_t *fb,EpdRect r,int action){
 (void)fb;EpdRect expected=action==0?shelf_manage_rect():action==1?shelf_import_rect():shelf_header_action_rect(action);
 assert(!memcmp(&r,&expected,sizeof(r)));++test_button_draws;
}
static unsigned test_prepare_order,test_render_order,test_step;
static void render(app_ctx_t *ctx,uint8_t *fb){(void)ctx;(void)fb;++test_body_draws;if(test_check_cached){assert(test_prepare_order);test_render_order=++test_step;}}
static void prepare_covers(app_ctx_t *ctx){(void)ctx;++test_prepares;if(test_check_cached)test_prepare_order=++test_step;}
static bool kick_prep(void){return false;}
static void gather_cover_entry(app_ctx_t *ctx){(void)ctx;}
static unsigned joined_after_push;
static void reader_prefetch_end(bool started){joined_after_push=pushes;(void)started;s_prep_page=-1;s_prep_cursor.started=false;s_prep_cursor.generation=0;}
static bool reader_prefetch_resume(size_t page){(void)page;return false;}
static int64_t esp_timer_get_time(void){return 1000000;}
static void test_log(const char *tag,const char *format,...){(void)tag;(void)format;}
#define ESP_LOGI test_log
static void xSemaphoreTake(void *done,int timeout){(void)done;(void)timeout;}
// 合并后的 present 走 preparer 信号量；本测试不验证它，用 lock_draw 消费符号避免 -Wunused。
// The merged present drives the preparer semaphore; this test never asserts it, so lock_draw
// consumes the symbols against -Wunused.
static void consume_prep_symbols(void){xSemaphoreTake(s_prep_done,0);}
static uint32_t test_full_refresh_count;
static bool test_guard_recovers;
static uint32_t display_full_refresh_count(void){return test_full_refresh_count;}
static void guard_draw_result(void *hl,int error){(void)hl;assert(error==EPD_DRAW_SUCCESS||error==EPD_DRAW_ERROR);if(error!=EPD_DRAW_SUCCESS&&test_guard_recovers)++test_full_refresh_count;}
static EpdRect reader_area(void){return (EpdRect){36,176,612,856};}
enum {MARGIN_TOP,DISPLAY_ART_REGIONS_PER_PAGE=6};
static int s_margin[1];
static int test_rotation;
static int epd_get_rotation(void){return test_rotation;}
static bool test_large_art;
static unsigned reader_view_art_regions(size_t page,EpdRect body,int top,bool bg,int min_pixels,EpdRect *out,unsigned cap){
 (void)top;(void)bg;assert(cap==6&&min_pixels==(body.width*body.height*15+99)/100);if(!test_large_art)return 0;
 *out=(EpdRect){55,page?216:584,550,310};return 1;
}
static EpdRect progress_rect(void){return s_chrome_visible[1]?(EpdRect){36,1040,612,42}:(EpdRect){36,READER_HEIGHT-12,612,12};}
static unsigned percent(unsigned page){return page;}
static bool test_hide_images,test_load_failed,s_input_settle;
static int test_types[2][2],test_push_error,test_effect;
static uint8_t test_full_pages;
static unsigned s_turns,s_stats_pending_turns,s_session_turns;
static size_t s_jump_offset;
static int64_t s_last_turn_ms,s_stats_activity_ms;
static const uint8_t *reader_prefetch_frame(size_t page){(void)page;return NULL;}

static struct {uint8_t *gray;bool comic;} test_image={.gray=(uint8_t*)"gray"},*s_page_images=&test_image;
#define reader_art_has_buffers() (s_page_images != NULL)
#define reader_art_first_comic() (s_page_images && s_page_images[0].comic)
#define BOOK_TOC_ROWS 12
#define E0470_TURN_RTL 1
#define E0470_TURN_LTR -1
#define E0470_TURN_FAST_TICK_US 14000
static int test_tick_us=12000,test_tick_sets;
static int e0470_page_turn_tick_us(void){return test_tick_us;}
static void e0470_page_turn_set_tick_us(int us){test_tick_us=us;++test_tick_sets;}
static int book_layout_page_image_count(unsigned page){return !test_hide_images&&test_types[s_chapter][page]?1:0;}
static size_t book_layout_page_count(void){return 2;}
static unsigned book_chapter_count(void){return 2;}
static bool app_settings_reader_hide_images(void){return test_hide_images;}
static uint8_t app_settings_reader_full_pages(void){return test_full_pages;}
static int app_settings_reader_turn_effect(void){return test_effect;}
typedef enum {BOOK_KIND_TXT,BOOK_KIND_EPUB,BOOK_KIND_MOBI} book_kind_t;
static int test_kind=BOOK_KIND_EPUB;
static int book_kind(void){return test_kind;}
static unsigned saved_after_push,save_calls;
static void save_progress(void){if(test_kind!=BOOK_KIND_MOBI)assert(joined_after_push==pushes);saved_after_push=pushes;++save_calls;}
static void reader_presets_reset_state(bool clear_cache){assert(!clear_cache);}
static void track_ticket_stats_at(app_ctx_t *ctx,bool flush,unsigned chapter,int pct){(void)ctx;(void)flush;(void)chapter;(void)pct;}
static void app_reading_journal_record(const char *path,const char *title,uint32_t size,unsigned chapter,uint32_t ms,uint32_t turns,int pct){
    (void)path;(void)title;(void)size;(void)chapter;(void)ms;(void)turns;(void)pct;
}
static size_t s_jump_page,s_selected_toc;
static size_t reader_page_offset(size_t page){return page;}
static bool book_layout_page_is_hidden_image(size_t page){(void)page;return false;}
static uint32_t book_layout_generation(void){return 1;}
static bool load_chapter(app_ctx_t *ctx,unsigned chapter,int off,bool last){(void)ctx;(void)off;if(test_load_failed)return false;s_chapter=chapter;s_page=last?1:0;return true;}
static void set_reader_view(int view){s_view=view;}
static void lock_draw(void){consume_prep_symbols();++draw_lock_depth;}
static void unlock_draw(void){assert(draw_lock_depth);--draw_lock_depth;}
static void invalidate_prep(void){}
static void draw_reader_frame(uint8_t *fb,size_t page,const uint8_t *prepared){*fb=prepared?*prepared:(uint8_t)page;}

static EpdRect ui_rect_union(EpdRect a,EpdRect b){(void)b;return a;}
static enum EpdDrawError record(int kind,enum EpdDrawMode mode,EpdRect area){assert(trace_count<256);trace_route[trace_count]=kind;trace_mode[trace_count]=mode;trace_area[trace_count++]=area;++pushes;route=kind;pushed_mode=mode;pushed_area=area;return (enum EpdDrawError)test_push_error;}
static enum EpdDrawError update_display_area_diff_with(void *hl,const int *wave,enum EpdDrawMode mode,EpdRect area){(void)hl;trace_wave[trace_count]=*wave;return record(DIFF,mode,area);}
static enum EpdDrawError update_display_area_stable_diff(void *hl,const int *wave,enum EpdDrawMode mode,EpdRect area){return update_display_area_diff_with(hl,wave,mode,area);}
static enum EpdDrawError update_display_area_reader_turn(void *hl,const int *wave,enum EpdDrawMode mode,EpdRect area,bool full_body){(void)hl;trace_wave[trace_count]=*wave;return record(full_body?AREA:DIFF,mode,area);}
static enum EpdDrawError update_display_area_with(void *hl,const int *wave,enum EpdDrawMode mode,EpdRect area){(void)hl;trace_wave[trace_count]=*wave;return record(AREA,mode,area);}
static enum EpdDrawError update_display_area_full_with(void *hl,const int *wave,enum EpdDrawMode mode,EpdRect area){(void)hl;trace_wave[trace_count]=*wave;return record(LOCAL_FULL,mode,area);}
static unsigned art_count;
static enum EpdDrawError update_display_reader_art(void *hl,const EpdRect *areas,unsigned n){
 assert(n==1||(n==2&&areas[0].y!=areas[1].y));art_count=n;
 return update_display_area_full_with(hl,&comic_wave,MODE_GC16,areas[0]);
}
static enum EpdDrawError update_display_reader_comic(void *hl,const int *wave,EpdRect body){return update_display_area_full_with(hl,wave,MODE_GC16,body);}
static enum EpdDrawError update_display_with(void *hl,const int *wave,enum EpdDrawMode mode){(void)hl;(void)wave;return record(WHOLE,mode,(EpdRect){0});}
static void display_request_full_refresh(void){}
static enum EpdDrawError update_display_full(void *hl){(void)hl;enum EpdDrawError err=record(FULL,MODE_GC16,(EpdRect){0});if(err==EPD_DRAW_SUCCESS)++test_full_refresh_count;return err;}
static enum EpdDrawError update_display_reader_image_gray(void *hl){(void)hl;enum EpdDrawError err=record(READER_IMAGE_GRAY,MODE_GC16,(EpdRect){0});if(err==EPD_DRAW_SUCCESS)++test_full_refresh_count;return err;}
static enum EpdDrawError update_display_fast_page(void *hl){(void)hl;return record(FAST,MODE_GL16,(EpdRect){0});}
static enum EpdDrawError update_display_mode_diff(void *hl,enum EpdDrawMode mode){(void)hl;return record(READER,mode,(EpdRect){0});}
static bool update_display_reader_joined(void *hl,EpdRect body,EpdRect top,EpdRect footer,bool water,int dir,enum EpdDrawError *result){(void)hl;(void)body;(void)top;(void)footer;(void)water;(void)dir;(void)result;return false;}
static enum EpdDrawError update_display_water_turn(void *hl,EpdRect area,int dir){(void)hl;(void)dir;assert(test_tick_us==E0470_TURN_FAST_TICK_US);return record(WATER,MODE_GL16,area);}
'''
shelf += f'\n#include "{root / "main/book/reader_turn.c"}"\n'
shelf += function("main/apps/app_book.c", "reader_turn_load") + "\n"
from reader_reflow_test_code import turn_transaction_code
shelf += turn_transaction_code()
shelf += function("main/apps/app_book.c", "shelf_header_action_rect") + "\n"
shelf += function("main/apps/app_book.c", "draw_notepad_row") + "\n"
shelf += function("main/apps/app_book.c", "paint_control") + "\n"
shelf += function("main/apps/app_book.c", "press_control") + "\n"
# 页面状态机使用真实呈现和策略，只替换物理显示边界。/ Keep real presenter/policy and replace physical display only.
shelf+='typedef int EpdWaveform;\n'
for rel in ('main/display/display_refresh.h','main/display/display_waveform_catalog.h','main/display/display_refresh_policy.h','main/book/reader_present.h'):
    declarations=(root/rel).read_text()
    shelf+=re.sub(r'^#(?:include|pragma)[^\n]*', '', declarations, flags=re.M)+'\n' if rel!='main/book/reader_present.h' else 'typedef int e0470_turn_dir_t;\n'+re.sub(r'^#(?:include|pragma)[^\n]*', '', declarations, flags=re.M)+'\n'
shelf+=r'''
#define APP_DYNAMIC_REFRESH_MODE MODE_DU
static EpdRect reader_tools_area(void){return (EpdRect){0,920,684,296};}
static bool test_hold_gray;
static bool normalize_hold_gray(app_ctx_t *ctx){(void)ctx;return test_hold_gray;}
static int reader_image_slots(unsigned page){return book_layout_page_image_count(page);}
static int s_shelf_covers;
static void book_shelf_covers_ack(int *state,bool ok,bool full,bool batch){(void)state;(void)ok;(void)full;(void)batch;}
display_refresh_context_t display_refresh_context(void){return (display_refresh_context_t){0};}
const EpdWaveform *display_waveform_get(display_waveform_id_t id){
 switch(id){
 case DISPLAY_WAVE_DEFAULT: return &E0470_WAVEFORM;
 case DISPLAY_WAVE_FOLLOW: return &E0470_FOLLOW_WAVEFORM;
 case DISPLAY_WAVE_READER_TEXT: return display_reader_text_waveform();
 case DISPLAY_WAVE_READER_INK: return &E0470_WAVEFORM;
 case DISPLAY_WAVE_READER_COMIC: return &comic_wave;
 case DISPLAY_WAVE_READER_IMAGE: return &E0470_WAVEFORM;
 case DISPLAY_WAVE_READER_BACKGROUND: return &E0470_WAVEFORM;
 case DISPLAY_WAVE_FULL: return &E0470_FULL_WAVEFORM;
 case DISPLAY_WAVE_NORMALIZE: return &normalize_wave;
 case DISPLAY_WAVE_NORMALIZE_GRAY: return &normalize_gray_wave;
 default: assert(false);return NULL;
 }
}
static enum EpdDrawError update_display_area_diff_padded(EpdiyHighlevelState *h,const int*w,enum EpdDrawMode m,EpdRect a,int x,int y){(void)h;(void)w;(void)m;(void)a;(void)x;(void)y;assert(false);return EPD_DRAW_ERROR;}
static enum EpdDrawError update_display_mode_diff_with(EpdiyHighlevelState *h,const int*w,enum EpdDrawMode m){(void)w;return update_display_mode_diff(h,m);}
'''
for rel in ('main/display/display_refresh_policy.c','main/display/display_refresh.c','main/book/reader_present.c'):
    shelf+=re.sub(r'^#include[^\n]*','',(root/rel).read_text(),flags=re.M)+'\n'
shelf+='static bool reader_text_body(void){return book_layout_page_image_count(s_page)==0;}\n'
shelf+='#define READER_PANEL_TOOLS 99\n'
shelf += function("main/apps/reader_typography_ui.c", "reader_font_picker_top") + "\n"
shelf += function("main/apps/reader_font_picker.c", "reader_font_picker_take_refresh") + "\n"
shelf += function("main/apps/app_book.c", "reader_font_picker_present") + "\n"
for name in ("reader_controller_progress_turn", "reader_controller_progress_frame"):
    shelf += function(CONTROLLER.relative_to(root), name) + "\n"
for name in ("reader_night_active", "reader_background_path", "reader_images_hidden", "app_book_reader_body_visible", "reader_checkpoint_visible", "reader_progress_note_turn", "reader_progress_note_frame",
             "reader_status_prepare", "shelf_author_present", "reader_save_after_entry", "present", "paint_reading", "reader_turn_chrome", "turn_page"):
    shelf += function("main/apps/app_book.c", name) + "\n"
shelf += function("main/apps/app_book.c", "normalize_hold_gray").replace("normalize_hold_gray(", "actual_normalize_hold_gray(") + "\n"
shelf += r'''
int main(void){
 uint8_t fb=0;app_ctx_t ctx={.fb=&fb};
 s_view=s_presented_view=READING;s_reader_panel=READER_PANEL_FONT_PICKER;
 for(int i=0;i<2;++i){
   picker_scale_percent=i?150:100;
   int top=i?270:584;
   s_font_picker_page_pending=true;
   assert(present(&ctx,APP_REDRAW_AREA)&&!s_font_picker_page_pending);
   assert(picker_prepares==(unsigned)i+1&&picker_paints==picker_prepares&&!picker_scale&&!draw_lock_depth);
   assert(pushes==(unsigned)i+1&&trace_count==pushes&&route==DIFF&&pushed_mode==MODE_GL16);
   assert(trace_wave[i]==E0470_WAVEFORM&&pushed_area.x==0&&pushed_area.y==top);
   assert(pushed_area.width==684&&pushed_area.height==1216-top&&test_body_draws==0);
 }
 assert(!reader_font_picker_present(&ctx,APP_REDRAW_AREA));
 s_font_picker_page_pending=true;ctx.request_app=&ctx;
 assert(present(&ctx,APP_REDRAW_AREA)&&!s_font_picker_page_pending);
 ctx.request_app=NULL;
 assert(!reader_font_picker_present(&ctx,APP_REDRAW_AREA)&&pushes==2&&picker_prepares==2&&picker_paints==2);
 puts("PASS: picker refresh consumes one request, paints under lock and touches only the sheet at both scales");
 pushes=trace_count=0;s_reader_panel=READER_PANEL_NONE;s_view=s_presented_view=SHELF;
 test_style=APP_SHELF_STYLE_NOTEPAD;
 s_area=(EpdRect){0,176,684,912};s_mode=MODE_GL16;
 for (int fast=0;fast<2;++fast){
   test_fast=fast;s_shelf_page_pending=true;
   assert(present(&ctx,APP_REDRAW_AREA)&&!s_shelf_page_pending);
   assert(pushes==1&&trace_count==1&&shelf_paging_marks==(unsigned)fast+1);
   assert(route==AREA&&pushed_mode==MODE_GL16&&trace_wave[0]==E0470_WAVEFORM);
   assert(pushed_area.x==0&&pushed_area.y==176&&pushed_area.width==684&&pushed_area.height==912);
   pushes=trace_count=0;
 }
 puts("PASS: notepad pagination uses the ordinary shelf presenter with one target output");
 test_fast=false;
 s_visible_count=1;strcpy(s_shelf[0].path,"/sdcard/Test.TxT");
 for(int style=0;style<=5;style+=5){
   test_style=style;EpdRect row=row_rect(0);
   assert(press_control(&ctx,0,row)==APP_REDRAW_AREA&&s_pressed_control==0&&s_shelf_feedback_pending);
   if(style==5)assert(test_list_draws==1&&s_area.height==164);
   else assert(s_area.y==row.y-16&&s_area.height==row.height+16);
   s_shelf_selecting=true;assert(press_control(&ctx,0,row)==APP_REDRAW_AREA);s_shelf_selecting=false;
   s_shelf[0].removed=true;assert(press_control(&ctx,0,row)==APP_REDRAW_AREA);s_shelf[0].removed=false;
   strcpy(s_shelf[0].path,"x.epub");assert(press_control(&ctx,0,row)==APP_REDRAW_AREA);
   strcpy(s_shelf[0].path,"x.txt");
 }
 s_shelf_feedback_pending=false;s_pressed_control=-1;test_style=0;s_visible_count=0;test_list_draws=0;
 puts("PASS: TXT presses lift covers in both grid and list views");

 // 缓存封面在合成前就绪；进入书架只有一次输出，不再等待框架先显示。
 // Cached covers are ready before composition; shelf entry uses one output without waiting for a furniture-first frame.
 test_check_cached=true;s_presented_view=-1;
 assert(present(&ctx,APP_REDRAW_PAGE));
 assert(test_prepare_order==1&&test_render_order==2&&pushes==1&&trace_count==1&&route==FAST);
 test_check_cached=false;pushes=trace_count=0;
 unsigned body_before=test_body_draws;
 assert(paint_control(&ctx,shelf_manage_rect())==APP_REDRAW_AREA);
 assert(paint_control(&ctx,shelf_import_rect())==APP_REDRAW_AREA);
 assert(test_button_draws==2&&test_body_draws==body_before);
 test_style=APP_SHELF_STYLE_NOTEPAD;
 const int header_controls[]={114,115,120};
 for(int action=0;action<3;++action){
   EpdRect button=shelf_header_action_rect(action);
   unsigned before=pushes;
   assert(press_control(&ctx,header_controls[action],button)==APP_REDRAW_AREA);
   assert(present(&ctx,APP_REDRAW_AREA)&&pushes==before+1&&route==DIFF&&pushed_mode==MODE_DU);
   assert(trace_wave[trace_count-1]==E0470_FOLLOW_WAVEFORM&&!memcmp(&pushed_area,&button,sizeof(button)));
   assert(!s_shelf_feedback_pending&&!s_du_count&&test_body_draws==body_before);
 }
 test_header_background=true;
 for(int selecting=0;selecting<2;++selecting){
   s_shelf_selecting=selecting;EpdRect button=shelf_import_rect();
   assert(paint_control(&ctx,button)==APP_REDRAW_AREA);
   assert(present(&ctx,APP_REDRAW_AREA)&&route==DIFF&&pushed_mode==(selecting?MODE_DU:MODE_GL16));
   assert(test_header_applies==1&&!memcmp(&test_header_area,&button,sizeof(button)));
 }
 test_header_background=s_shelf_selecting=false;
 test_style=0;
 for(int repeat=0;repeat<80;++repeat){
   int row=repeat%9;EpdRect original=row_rect(row);s_pressed_control=repeat%2?row:-1;
   assert(paint_control(&ctx,original)==APP_REDRAW_AREA&&s_shelf_feedback_pending);
   assert(s_area.x==original.x&&s_area.y==original.y-16&&s_area.width==original.width&&s_area.height==original.height+16);
   unsigned before=pushes;assert(present(&ctx,APP_REDRAW_AREA));
   assert(pushes==before+1&&route==DIFF&&pushed_mode==MODE_GL16&&!s_shelf_feedback_pending);
   assert(pushed_area.y==original.y-16&&pushed_area.height==original.height+16);
 }
 // 列表仅绘制封面；三模式差分局部输出，缓存不重读，不累计整页清理。
 // List repaint is cover-only; all modes use local differentials without rereading covers or accruing whole-page cleanup.
 body_before=test_body_draws;unsigned prepares_before=test_prepares;
 for(int fast=0;fast<2;++fast)for(int repeat=0;repeat<80;++repeat){
   test_style=5;test_fast=fast;s_pressed_control=repeat%2?repeat%4:-1;
   s_view=s_presented_view=SHELF;s_du_count=5;
   EpdRect original=row_rect(repeat%4);
   assert(paint_control(&ctx,original)==APP_REDRAW_AREA&&s_shelf_feedback_pending);
   unsigned before=pushes;assert(present(&ctx,APP_REDRAW_AREA));
   assert(pushes==before+1&&route==DIFF&&pushed_mode==(fast?MODE_DU:MODE_GL16));
   assert(trace_wave[trace_count-1]==(fast?E0470_FOLLOW_WAVEFORM:E0470_WAVEFORM));
   assert(pushed_area.x==71&&pushed_area.width==120&&pushed_area.height==164&&!s_du_count);
   if(trace_count>240)trace_count=0;
 }
 assert(test_body_draws==body_before&&test_prepares==prepares_before&&test_list_draws==160);
 test_style=APP_SHELF_STYLE_NOTEPAD;s_visible_count=10;
 s_shelf[9]=(shelf_entry_t){.author="Test",.author_checked=true,.has_progress=true,.pct=100};
 EpdRect note=row_rect(9);
 for(int fast=0;fast<2;++fast){
   test_fast=fast;s_shelf_selecting=false;
   unsigned before=pushes;
   assert(press_control(&ctx,9,note)==APP_REDRAW_NONE&&s_pressed_control==-1);
   assert(paint_control(&ctx,note)==APP_REDRAW_NONE&&!s_shelf_feedback_pending&&pushes==before);
   s_shelf_selecting=true;
   assert(press_control(&ctx,9,note)==APP_REDRAW_AREA&&s_shelf_feedback_pending);
   assert(present(&ctx,APP_REDRAW_AREA)&&route==DIFF&&pushed_mode==(fast?MODE_DU:MODE_GL16));
   assert(pushed_area.x==note.x&&pushed_area.height==note.height&&test_body_draws==body_before);
 }
 assert(test_notepad_draws==2);s_shelf_selecting=false;
 puts("PASS: normal notepad press has no pre-tap repaint; selection feedback keeps the tenth row local");
 test_style=0;test_fast=false;s_visible_count=9;
 puts("PASS: 160 list bounces/settles use cover-only differentials and reuse caches; gray/fast modes retain their waveforms and navigation");
 assert(paint_control(&ctx,(EpdRect){500,90,90,54})==APP_REDRAW_AREA&&!s_shelf_feedback_pending);
 assert(present(&ctx,APP_REDRAW_AREA)&&route==AREA&&pushed_mode==MODE_DU);
 assert(paint_control(&ctx,row_rect(0))==APP_REDRAW_AREA);s_view=READING;
 assert(present(&ctx,APP_REDRAW_AREA)&&route==READER&&!s_shelf_feedback_pending);
 s_view=s_presented_view=SHELF;paint_control(&ctx,row_rect(0));
 assert(present(&ctx,APP_REDRAW_FULL)&&route==FULL&&pushed_mode==MODE_GC16&&!s_shelf_feedback_pending);
 puts("PASS: 80 cover lift/cancel feedbacks use one grayscale differential, preserve the union and never force cleanup; buttons, view transitions and manual refresh retain their paths");
 // 阅读翻页只有一次正文灰阶推屏；页脚、图片、水波纹与设置面板保持原路由；清残影改走整屏 GC16。
 // One grayscale body commit per text turn; footer, images, water and settings keep their routes, while cleanup uses whole-screen GC16.
 s_view=s_presented_view=READING;s_text="text";s_reader_panel=READER_PANEL_NONE;
 // TXT/EPUB 首帧后仅写一次，即使推屏报错也不能漏存。/ Save once after TXT/EPUB entry, including failed output.
 for(int epub=0;epub<2;++epub)for(int failed=0;failed<2;++failed){
   test_kind=epub?BOOK_KIND_EPUB:BOOK_KIND_TXT;s_reader_entry_full=true;test_push_error=failed;
   unsigned before=pushes,writes=save_calls;
   assert(present(&ctx,APP_REDRAW_PAGE)&&saved_after_push==pushes&&pushes>before&&save_calls==writes+1);
   test_push_error=0;assert(present(&ctx,APP_REDRAW_PAGE)&&save_calls==writes+1);
   test_kind=BOOK_KIND_MOBI;s_reader_entry_full=true;
   assert(present(&ctx,APP_REDRAW_PAGE)&&save_calls==writes+1);
 }
 s_area=reader_area();s_mode=MODE_GL16;s_reader_turn_pending=s_reader_footer_pending=true;
 trace_count=0;assert(present(&ctx,APP_REDRAW_AREA));
 assert(trace_count==2&&trace_route[0]==DIFF&&trace_mode[0]==MODE_GL16&&trace_wave[0]==E0470_SOFT_TEXTTURN_WAVEFORM);
 assert(trace_area[0].y==reader_area().y&&trace_area[0].height==reader_area().height);
 assert(trace_route[1]==AREA&&trace_mode[1]==MODE_DU&&trace_wave[1]==E0470_FOLLOW_WAVEFORM);
 assert(trace_area[1].y==progress_rect().y&&!s_reader_turn_pending);
 for(int footer=0;footer<2;++footer){
   s_chrome_visible[1]=footer;s_reader_turn_pending=true;s_reader_cleanup=true;
   s_reader_footer_pending=true;trace_count=0;
   assert(present(&ctx,APP_REDRAW_AREA)&&trace_count==1&&route==LOCAL_FULL&&pushed_mode==MODE_GC16&&trace_wave[0]==E0470_FULL_WAVEFORM);
   s_reader_turn_pending=true;trace_count=0;
   assert(present(&ctx,APP_REDRAW_FULL)&&trace_count==1&&route==FULL);
 }
 s_chrome_visible[1]=true;s_reader_turn_pending=true;s_reader_image_refresh_pending=true;
 trace_count=0;assert(present(&ctx,APP_REDRAW_AREA));
 assert(trace_count==1&&route==AREA&&pushed_mode==MODE_GC16&&trace_wave[0]==E0470_FULL_WAVEFORM);
 s_reader_image_refresh_pending=true;trace_count=0;
 assert(present(&ctx,APP_REDRAW_FULL)&&trace_count==1&&route==READER_IMAGE_GRAY&&pushed_mode==MODE_GC16);
 s_reader_turn_pending=s_water_turn_pending=true;trace_count=0;
 assert(present(&ctx,APP_REDRAW_AREA)&&trace_count==1&&route==WATER);
 // 翻页标志已消费，下一次设置绘制不能误走翻页差分。
 // The consumed turn flag must not affect the next settings repaint.
 s_reader_panel=99;trace_count=0;
 assert(present(&ctx,APP_REDRAW_AREA)&&trace_count==1&&route==AREA&&pushed_mode==MODE_GL16&&trace_wave[0]==E0470_WAVEFORM);
 assert(!logging_reader && !strcmp(logged_op,"tools_open"));
 s_reader_panel=READER_PANEL_NONE;s_chrome_visible[1]=false;s_reader_turn_pending=true;trace_count=0;
 assert(present(&ctx,APP_REDRAW_AREA)&&trace_count==1&&trace_route[0]==DIFF&&trace_wave[0]==E0470_SOFT_TEXTTURN_WAVEFORM);
 // 快水波仅接管实际动画输出；页脚显隐与推屏失败均恢复主页节拍，优先级分支不改节拍。
 // Fast ripple restores main pacing with either footer visibility and on failure; priority branches never change it.
 for(int footer=0;footer<2;++footer)for(int error=0;error<2;++error){
   s_chrome_visible[1]=footer;s_reader_footer_pending=true;s_water_turn_pending=true;
   test_push_error=error;test_tick_us=footer?19000:12000;int prior=test_tick_us,sets=test_tick_sets;
   trace_count=0;assert(present(&ctx,APP_REDRAW_AREA));
   assert(trace_route[0]==WATER&&test_tick_sets==sets+2);
   assert(trace_count==(!error?2u:1u));
   if(!error)assert(trace_route[1]==AREA&&trace_mode[1]==MODE_DU&&trace_wave[1]==E0470_FOLLOW_WAVEFORM&&trace_area[1].y==progress_rect().y);
   assert(test_tick_us==prior&&!s_water_turn_pending);
 }
 test_push_error=0;test_tick_us=12000;s_chrome_visible[1]=true;
 for(int priority=0;priority<3;++priority){
   s_water_turn_pending=true;s_reader_cleanup=priority==1;s_reader_image_refresh_pending=priority==2;
   int sets=test_tick_sets;trace_count=0;
   assert(present(&ctx,priority==0?APP_REDRAW_FULL:APP_REDRAW_AREA));
   assert(trace_route[0]!=(int)WATER&&test_tick_sets==sets&&test_tick_us==12000&&!s_water_turn_pending);
 }
 puts("PASS: text turn/body/footer, periodic/manual cleanup, grayscale image, water effect, settings and hidden-footer routes");
 for(int input_view=EDIT;input_view<=SEARCH;input_view++)for(int repeat=0;repeat<80;repeat++){
   s_view=input_view;s_chrome_visible[1]=false;s_reader_footer_pending=true;
   s_area=(EpdRect){36,243,612,82};s_mode=repeat==0?MODE_GL16:MODE_DU;s_du_count=10;
   trace_count=0;assert(present(&ctx,APP_REDRAW_AREA));
   assert(trace_count==1&&route==DIFF&&trace_wave[0]==(repeat==0?E0470_WAVEFORM:E0470_FOLLOW_WAVEFORM));
   assert(pushed_area.y==243&&pushed_area.height==82&&!s_du_count);
 }
 for(int input_view=EDIT;input_view<=SEARCH;input_view++){
   s_view=input_view;s_reader_footer_pending=true;s_input_settle=true;
   s_area=(EpdRect){24,612,636,114};s_mode=MODE_DU;s_du_count=10;
   trace_count=0;assert(present(&ctx,APP_REDRAW_AREA));
   assert(trace_count==1&&route==LOCAL_FULL&&pushed_mode==MODE_GL16&&trace_wave[0]==E0470_WAVEFORM);
   assert(pushed_area.x==24&&pushed_area.y==612&&pushed_area.width==636&&pushed_area.height==114);
   assert(!s_input_settle&&!s_du_count);
 }
 s_view=s_presented_view=READING;s_chrome_visible[1]=true;s_reader_footer_pending=false;
 puts("PASS: 160 search/title updates keep a single local push; idle settles drive only the candidate strip with full-pixel GL16 and never refresh the footer or whole page");

 // 实际翻页、绘制和推屏函数共用页类型；混排与跨章不靠纯图标志判定。
 // Actual turn/paint/present functions share page types; mixed and cross-chapter guards do not rely on the pure-image flag.
 for(int footer=0;footer<2;++footer)for(int hidden=0;hidden<2;++hidden)
 for(int from=0;from<3;++from)for(int to=0;to<3;++to){
   s_chrome_visible[1]=footer;test_hide_images=hidden;test_types[0][0]=from;test_types[0][1]=to;
   s_view=s_presented_view=READING;s_reader_panel=READER_PANEL_NONE;s_reader_slider=-1;s_chapter=s_page=0;
   trace_count=0;present(&ctx,paint_reading(&ctx,MODE_GL16));
   assert(s_reader_text_frame==(hidden||from==0));
   app_redraw_t redraw=turn_page(&ctx,1);
   bool eligible=hidden||(from==0&&to==0);
   assert(s_chrome_visible[1]==footer && s_reader_panel==READER_PANEL_NONE);
   assert(redraw==APP_REDRAW_AREA&&s_reader_turn_pending==eligible);
   trace_count=0;present(&ctx,redraw);
   assert(!logging_reader && !strcmp(logged_op,"next"));
   if(eligible)assert(trace_route[0]==DIFF&&trace_wave[0]==E0470_SOFT_TEXTTURN_WAVEFORM);
   else if(to)assert(trace_mode[0]==MODE_GC16&&trace_wave[0]==E0470_FULL_WAVEFORM);
   else assert(trace_wave[0]==E0470_WAVEFORM&&trace_route[0]==AREA);
   assert(!s_reader_turn_pending&&s_reader_text_frame==(hidden||to==0));
   // 页脚或屏底细线随正文输出；插图保留 GL16，普通文字用短 DU。
   // Refresh the footer or bottom line after the body; illustrations retain GL16 and text uses short DU.
   assert(trace_count==2&&trace_area[1].y==progress_rect().y&&trace_area[1].height==progress_rect().height);
   assert(trace_route[1]==(to&&!hidden?DIFF:AREA));
   assert(trace_mode[1]==(to&&!hidden?MODE_GL16:MODE_DU));
   assert(trace_wave[1]==(to&&!hidden?E0470_WAVEFORM:E0470_FOLLOW_WAVEFORM));
 }
 test_hide_images=false;
 for(int cleanup=0;cleanup<2;++cleanup)for(int dir=-1;dir<=1;dir+=2)for(int effect=0;effect<2;++effect)for(int footer=0;footer<2;++footer){
   test_full_pages=cleanup;s_turns=0;test_image.comic=true;test_effect=effect;s_chrome_visible[1]=footer;
   s_view=s_presented_view=READING;s_reader_panel=READER_PANEL_NONE;s_reader_slider=-1;
   test_types[0][1]=test_types[1][0]=1;s_chapter=dir>0?0:1;s_page=dir>0?1:0;
   app_redraw_t redraw=turn_page(&ctx,dir);trace_count=0;present(&ctx,redraw);
   assert(!logging_reader && !strcmp(logged_op,dir>0?"next_ch":"prev_ch"));
   assert(trace_count==1&&route==LOCAL_FULL&&pushed_mode==MODE_GC16);
   assert(trace_wave[0]==(cleanup?E0470_FULL_WAVEFORM:comic_wave));
   EpdRect expected=cleanup?(EpdRect){0,0,READER_WIDTH,READER_HEIGHT}:reader_area();
   assert(memcmp(&pushed_area,&expected,sizeof(expected))==0);
 }
 trace_count=0;present(&ctx,paint_reading(&ctx,MODE_GL16));
 assert(trace_count==1&&route==LOCAL_FULL&&trace_wave[0]==E0470_FULL_WAVEFORM);
 test_image.comic=false;test_effect=test_full_pages=0;
 for(int footer=0;footer<2;++footer)for(int from=0;from<3;++from)
 for(int to=0;to<3;++to)for(int dir=-1;dir<=1;dir+=2){
   s_chrome_visible[1]=footer;
   int old=dir>0?0:1,new=1-old;
   test_types[old][dir>0?1:0]=from;test_types[new][dir>0?0:1]=to;
   s_chapter=old;s_page=dir>0?1:0;trace_count=0;
   present(&ctx,paint_reading(&ctx,MODE_GL16));
   app_redraw_t redraw=turn_page(&ctx,dir);
   assert(s_chapter==(unsigned)new&&s_reader_turn_pending==(from==0&&to==0));
   trace_count=0;present(&ctx,redraw);
   assert((trace_wave[0]!=E0470_TEXTTURN_WAVEFORM&&trace_wave[0]!=E0470_SOFT_TEXTTURN_WAVEFORM)||(from==0&&to==0));
   assert(trace_count==2&&trace_area[1].y==progress_rect().y);
   assert(trace_route[1]==DIFF&&trace_mode[1]==MODE_GL16&&trace_wave[1]==E0470_WAVEFORM);
 }
 s_chrome_visible[1]=false;
 // 失败推屏、面板及离开阅读会失效旧基准；下一次正常绘制后恢复。
 // Failed presents, panels and leaving reading invalidate history; a successful body restores it.
 memset(test_types,0,sizeof(test_types));s_chapter=s_page=0;
 test_push_error=EPD_DRAW_ERROR;trace_count=0;present(&ctx,paint_reading(&ctx,MODE_GL16));
 assert(!s_reader_text_frame&&!s_checkpoint.frame_ms);test_push_error=0;
 assert(turn_page(&ctx,1)==APP_REDRAW_AREA&&!s_reader_turn_pending&&!s_checkpoint.frame_ms);
 trace_count=0;present(&ctx,APP_REDRAW_AREA);assert(s_reader_text_frame&&s_checkpoint.frame_ms);
 s_reader_panel=99;trace_count=0;present(&ctx,APP_REDRAW_PAGE);assert(!s_reader_text_frame&&!s_checkpoint.frame_ms);
 s_reader_panel=READER_PANEL_NONE;s_page=0;
 assert(turn_page(&ctx,1)==APP_REDRAW_AREA&&!s_reader_turn_pending&&!s_checkpoint.frame_ms);
 trace_count=0;present(&ctx,APP_REDRAW_AREA);assert(s_reader_text_frame&&s_checkpoint.frame_ms);
 s_view=SHELF;trace_count=0;present(&ctx,APP_REDRAW_PAGE);assert(!s_reader_text_frame&&!s_checkpoint.frame_ms);
 s_view=s_presented_view=READING;s_chapter=0;s_page=1;test_load_failed=true;
 assert(turn_page(&ctx,1)==APP_REDRAW_PAGE&&!s_reader_turn_pending&&s_view==TOC);
 test_load_failed=false;s_view=s_presented_view=READING;s_page=0;
 for(int policy=0;policy<2;++policy){
   s_page=0;trace_count=0;present(&ctx,paint_reading(&ctx,MODE_GL16));
   test_full_pages=policy?1:0;test_effect=policy?0:1;s_turns=0;
   app_redraw_t redraw=turn_page(&ctx,1);trace_count=0;present(&ctx,redraw);
   assert(trace_route[0]==(policy?LOCAL_FULL:WATER));
 }
 // 同一水波纹设置下，左右横屏都只生成普通翻页，回竖屏立即恢复动画。
 // A single saved ripple setting produces ordinary turns in either landscape and restores portrait ripple.
 test_full_pages=0;test_effect=1;
 for(int orientation=0;orientation<4;++orientation){
   bool landscape=orientation%2!=0;
   reader_width=landscape?1216:684;reader_height=landscape?684:1216;
   const int dir=orientation<2?1:-1;
   s_page=dir>0?0:1;trace_count=0;present(&ctx,paint_reading(&ctx,MODE_GL16));
   app_redraw_t redraw=turn_page(&ctx,dir);
   assert(redraw==APP_REDRAW_AREA&&s_reader_turn_pending&&s_water_turn_pending==!landscape);
   int sets=test_tick_sets;trace_count=0;
   assert(present(&ctx,redraw)&&test_tick_sets==sets+(landscape?0:2));
   if(landscape)assert(trace_route[0]==DIFF&&trace_wave[0]==E0470_SOFT_TEXTTURN_WAVEFORM);
   else assert(trace_route[0]==WATER);
   assert(test_effect==1);
 }
 reader_width=684;reader_height=1216;
 test_full_pages=0;test_effect=0;s_page=0;test_types[0][0]=1;test_image.gray=NULL;
 trace_count=0;present(&ctx,paint_reading(&ctx,MODE_GL16));assert(!s_reader_text_frame);
 assert(turn_page(&ctx,1)==APP_REDRAW_AREA&&!s_reader_turn_pending);

 // 跨章进出大图与图到图；下一张纯文字不再推旧图。/ Cross-chapter art and art-to-art turns; retire old regions after one exit.
 test_image.gray=(uint8_t*)"gray";test_large_art=true;s_chapter=s_page=0;memset(test_types,0,sizeof(test_types));
 test_types[0][1]=test_types[1][0]=1;trace_count=0;present(&ctx,paint_reading(&ctx,MODE_GL16));
 for(int dir=1;dir>=-1;dir-=2)for(int step=0;step<3;++step){
   art_count=trace_count=0;present(&ctx,turn_page(&ctx,dir));
   assert(trace_count==1&&route==LOCAL_FULL&&trace_wave[0]==comic_wave&&art_count==(step==1?2u:1u));
 }
 art_count=trace_count=0;present(&ctx,paint_reading(&ctx,MODE_GL16));assert(!art_count);
 // 失败、换向和隐藏插图不能复用旧图框；手刷后则保留离页保护。
 // Failed frames, rotation and hidden art drop stale regions; a manual full still protects the next exit.
 for(int mode=0;mode<4;++mode){
   s_page=1;test_push_error=mode==0?EPD_DRAW_ERROR:0;trace_count=0;
   present(&ctx,mode==3?APP_REDRAW_FULL:paint_reading(&ctx,MODE_GL16));
   test_push_error=0;test_rotation=mode==1;test_hide_images=mode==2;
   art_count=trace_count=0;s_page=0;present(&ctx,paint_reading(&ctx,MODE_GL16));
   assert(art_count==(mode==3?1u:0u));test_rotation=0;test_hide_images=false;
 }
 test_large_art=false;memset(test_types,0,sizeof(test_types));
 // 实际页面 present：上下半屏词典关闭共用全屏归一，失败保留重试状态。
 // Actual page present: either sheet position closes with whole-screen normalization and retains failures.
 s_view=s_presented_view=READING;s_reader_panel=s_presented_panel=READER_PANEL_NONE;
 test_image.gray=(uint8_t*)"gray";test_hide_images=false;test_types[0][0]=0;s_page=s_chapter=0;
 s_reader_tools_toggle=s_reader_cleanup=false;
 for(int gray=0;gray<2;++gray)for(int top=0;top<2;++top){
  test_hold_gray=gray;s_dictionary_view.top=top?632:0;s_dictionary_view.open=s_dictionary_selection.active=true;
  trace_count=0;present(&ctx,APP_REDRAW_PAGE);
  assert(s_dictionary_presented&&!s_reader_text_frame&&!s_reader_stable_frame);
  s_dictionary_view.open=s_dictionary_selection.active=false;
  test_push_error=EPD_DRAW_ERROR;trace_count=0;present(&ctx,APP_REDRAW_PAGE);assert(s_dictionary_presented);
  test_push_error=0;trace_count=0;present(&ctx,APP_REDRAW_PAGE);
  assert(!s_dictionary_presented&&trace_count==1&&trace_route[0]==LOCAL_FULL);
  assert(trace_wave[0]==(gray?normalize_gray_wave:normalize_wave));
  assert(trace_area[0].x==0&&trace_area[0].y==0&&trace_area[0].width==684&&trace_area[0].height==1216);
 }
 // 插图页保留图片刷新，避免文字归一波形改动图片灰阶。
 // Illustration pages retain picture output to avoid changing image grays with text normalization.
 s_dictionary_view.open=s_dictionary_selection.active=true;present(&ctx,APP_REDRAW_PAGE);
 s_dictionary_view.open=s_dictionary_selection.active=false;test_types[0][0]=1;
 trace_count=0;present(&ctx,APP_REDRAW_PAGE);assert(!s_dictionary_presented&&trace_route[0]!=LOCAL_FULL);
 // 提示到期后只归一一次，失败保留重试标记；后续普通绘制不再归一。
 // A dismissed notice normalizes once, retaining retries after errors and leaving later paints ordinary.
 test_types[0][0]=0;s_reader_panel=s_presented_panel=READER_PANEL_NONE;
 for(int gray=0;gray<2;++gray)for(int image=0;image<2;++image)for(int panel=0;panel<2;++panel)for(int pending=0;pending<2;++pending){
  test_hold_gray=gray;test_types[0][0]=image;s_reader_panel=s_presented_panel=panel?READER_PANEL_TOOLS:READER_PANEL_NONE;
  strcpy(s_reader_notice,"notice");trace_count=0;present(&ctx,APP_REDRAW_PAGE);assert(s_reader_notice_presented);
  s_reader_notice[0]=0;s_reader_image_refresh_pending=pending;test_push_error=EPD_DRAW_ERROR;trace_count=0;present(&ctx,APP_REDRAW_PAGE);
  assert(s_reader_notice_presented&&trace_count==1&&trace_route[0]==LOCAL_FULL);
  test_push_error=0;trace_count=0;present(&ctx,APP_REDRAW_PAGE);
  assert(!s_reader_notice_presented&&trace_count==1&&trace_route[0]==LOCAL_FULL);
  assert(trace_wave[0]==(gray||image?normalize_gray_wave:normalize_wave));
  assert(trace_area[0].x==0&&trace_area[0].y==0&&trace_area[0].width==684&&trace_area[0].height==1216);
  trace_count=0;present(&ctx,APP_REDRAW_PAGE);assert(trace_route[0]!=LOCAL_FULL);
 }
 // 横屏确认弹层关闭同样触发一次整屏归一，失败保留重试状态。
 // Dismissing the interactive landscape notice uses the same one-shot whole-screen normalization.
 test_types[0][0]=0;test_hold_gray=false;s_reader_panel=s_presented_panel=READER_PANEL_NONE;
 s_landscape_notice_open=true;trace_count=0;present(&ctx,APP_REDRAW_PAGE);assert(s_reader_notice_presented&&!s_reader_text_frame);
 s_landscape_notice_open=false;test_push_error=EPD_DRAW_ERROR;trace_count=0;present(&ctx,APP_REDRAW_PAGE);
 assert(s_reader_notice_presented&&trace_count==1&&trace_route[0]==LOCAL_FULL);
 test_push_error=0;trace_count=0;present(&ctx,APP_REDRAW_PAGE);
 assert(!s_reader_notice_presented&&trace_count==1&&trace_route[0]==LOCAL_FULL&&trace_wave[0]==normalize_wave);
 trace_count=0;present(&ctx,APP_REDRAW_PAGE);assert(trace_route[0]!=LOCAL_FULL);
 // 真实 normalize_hold_gray：阅读背景正文走完整归一（false），仅插图页保护灰阶（true）。
 // Actual normalize_hold_gray: background text pages run full normalization (false); only image pages hold gray (true).
 s_view=READING;s_text="text";s_dictionary_view.open=false;test_types[0][0]=0;
 assert(!actual_normalize_hold_gray(&ctx));
 s_reader_panel=READER_PANEL_NONE;s_presented_panel=READER_PANEL_BACKGROUND;
 test_hold_gray=actual_normalize_hold_gray(&ctx);trace_count=0;present(&ctx,APP_REDRAW_PAGE);
 assert(trace_count==1&&trace_route[0]==LOCAL_FULL&&trace_wave[0]==normalize_wave);
 test_types[0][0]=1;assert(actual_normalize_hold_gray(&ctx));
 s_dictionary_view.open=true;assert(!actual_normalize_hold_gray(&ctx));
 s_dictionary_view.open=false;s_view=SHELF;assert(!actual_normalize_hold_gray(&ctx));
 s_view=READING;test_types[0][0]=0;
 // 底层整屏全刷（如欠载恢复或整屏 FULL）成功后同步归零周期计数 s_turns，避免下一翻紧接着再撞周期全刷；未发生全刷的失败不误清计数。
 // Sync periodic cleanup counter s_turns to zero whenever a presentation completes a whole-screen full refresh (recovery or full), without clearing on unrecovered failures.
 test_full_pages=5;s_reader_panel=READER_PANEL_NONE;s_presented_panel=READER_PANEL_NONE;s_toolbar=false;s_page=0;s_chapter=0;
 s_turns=4;test_push_error=EPD_DRAW_ERROR;test_guard_recovers=false;trace_count=0;
 present(&ctx,paint_reading(&ctx,MODE_GL16));assert(s_turns==4);
 test_guard_recovers=true;trace_count=0;
 present(&ctx,paint_reading(&ctx,MODE_GL16));assert(s_turns==0);
 test_guard_recovers=false;test_push_error=0;
 assert(turn_page(&ctx,1)==APP_REDRAW_AREA&&!s_reader_cleanup&&s_turns==1);
 s_turns=4;trace_count=0;present(&ctx,APP_REDRAW_FULL);assert(s_turns==0);
 test_full_pages=0;
 puts("PASS: notice dismissal normalizes the complete screen once, protects image/background gray, retries display failures and does not repeat");
 puts("PASS: text/mixed/image/hidden-image combinations with both footer visibility states, bidirectional chapter transitions, failed image/display/load guards and actual cleanup/water turns");
}
'''

nav = (root / "main/ui/ui_nav.c").read_text()
nav_header = (root / "main/ui/ui_nav.h").read_text()
# UI_STATUS_TIME_PX 已提升到 ui_nav.h 与阅读页眉共用，宏提取要扫两个文件。
# UI_STATUS_TIME_PX moved to ui_nav.h for the reader header; extract defines from both files.
defines = "\n".join(re.findall(r"^#define (?:UI_NAV_(?:NETWORK|BOLT)_ICON_PX|UI_STATUS_\w+_PX) .+$", nav + nav_header, re.M))
status = r'''
static int screen_width=684;
#define epd_rotated_display_width() screen_width
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
typedef struct {int x,y,width,height;} EpdRect;
enum EpdFontFlags {EPD_DRAW_ALIGN_LEFT,EPD_DRAW_ALIGN_CENTER,EPD_DRAW_ALIGN_RIGHT};
enum {UI_ICON_WIFI,UI_ICON_BLUETOOTH,UI_ICON_ZAP,UI_ICON_MOGO_CELLULAR_SIGNAL};
#define UI_LOCK_WIDTH 684
#define UI_GRAY_BLACK 0
#define UI_GRAY_WHITE 255
#define UI_INK_BLACK 0
#define UI_INK_WHITE 15
#define WIFI_TRANSFER_MODE_STA 1
typedef struct {bool time_synced;time_t unix_sec;} pmu_snapshot_t;
typedef struct {bool network_ready;int mode;} wifi_transfer_status_t;
typedef struct {
 bool cellular_capability_known,cellular_capable,cellular_enabled,cellular_ready;
 int cellular_signal; unsigned char cellular_state; char cellular_detail[96];
 bool wifi_enabled,wifi_ready; int route,auto_priority,active_bearer;
} network_status_t;
static pmu_snapshot_t pmu;
static int pct;
static bool wifi,cellular,bluetooth,s_system_ttf,charging;
#define TTF_FONT_PATH_MAX 160
static bool chosen_system,reading_context;
static const char *app_settings_system_font_path(void){return chosen_system?"system.ttf":"";}
static const char *ttf_font_path(void){return reading_context?"reader.ttf":chosen_system?"system.ttf":"builtin";}
static bool s_reader_panel_ttf;
static bool ttf_font_has_text(const char *s){(void)s;return true;}
static bool ttf_font_is_builtin(void){return false;}
static char signature[96];
static const pmu_snapshot_t *device_power_get(void){return &pmu;}
static int pmu_battery_percent(const pmu_snapshot_t *snapshot){(void)snapshot;return pct;}
static bool pmu_battery_charging(const pmu_snapshot_t *snapshot){(void)snapshot;return charging;}
static void __attribute__((unused)) wifi_transfer_get_status(wifi_transfer_status_t *status){*status=(wifi_transfer_status_t){wifi,WIFI_TRANSFER_MODE_STA};}
static void network_service_get_status(network_status_t *status){memset(status,0,sizeof(*status));status->wifi_ready=wifi;status->cellular_ready=cellular;}
static bool app_settings_ble_turner(void){return bluetooth;}
static const char *app_settings_status_signature(void){return signature;}
static int letters(const char *s){int n=0;for(;*s;++s)if(((unsigned char)*s&0xc0)!=0x80)++n;return n;}
static bool ui_font_has_text(const char *s){(void)s;return true;}
static int ui_font_text_width_px(int px,const char *s){return letters(s)*px/2;}
static int ttf_text_width_px(int px,const char *s){return letters(s)*px*3/4;}
static void ui_font_measure_line_px(int px,const char *s,int *above,int *below){(void)s;*above=px*3/4;*below=1;}
static void ttf_measure_line_px(int px,const char *s,int *above,int *below){(void)s;*above=px*2/3;*below=px/5;}
typedef struct {int left,right,center,px,align;char text[96];} text_t;
static text_t texts[3];static int text_count,network_left;
static void draw_text(uint8_t *fb,int x,int baseline,int px,const char *s,enum EpdFontFlags align,int fg,int bg){
 (void)fb;(void)fg;(void)bg;assert(text_count<3);
 int above,below,width=s_system_ttf?ttf_text_width_px(px,s):ui_font_text_width_px(px,s);
 if(s_system_ttf)ttf_measure_line_px(px,s,&above,&below);else ui_font_measure_line_px(px,s,&above,&below);
 text_t *t=&texts[text_count++];t->left=x-(align==EPD_DRAW_ALIGN_RIGHT?width:align==EPD_DRAW_ALIGN_CENTER?width/2:0);
 t->right=t->left+width;t->center=baseline+(below-above)/2;t->px=px;t->align=align;snprintf(t->text,sizeof(t->text),"%s",s);
}
static void ui_font_draw_text_px(uint8_t *f,int x,int y,int px,const char *s,enum EpdFontFlags a,int fg,int bg,bool bw){(void)bw;draw_text(f,x,y,px,s,a,fg,bg);}
static void ttf_draw_text_px(uint8_t *f,int x,int y,int px,const char *s,enum EpdFontFlags a,int fg,int bg){draw_text(f,x,y,px,s,a,fg,bg);}
static void ui_draw_icon(uint8_t *fb,int x,int y,int px,int icon,int gray){(void)fb;(void)gray;assert(y==40);if(icon==UI_ICON_ZAP)return;if(x-px/2<network_left)network_left=x-px/2;}
static void ui_nav_wifi_icon(uint8_t *fb,int x,int y,int px,int gray){ui_draw_icon(fb,x,y,px,UI_ICON_WIFI,gray);}
static void ui_draw_round_rect(uint8_t *fb,EpdRect box,int radius,int gray){(void)fb;(void)radius;(void)gray;assert(box.y+box.height/2==40);}
static void ui_fill_round_rect(uint8_t *fb,EpdRect box,int radius,int gray){(void)fb;(void)box;(void)radius;(void)gray;}
'''
status += defines + "\n"
for path, name in (("main/ui/ui_kit.c", "ui_text_use_builtin"),
                   ("main/ui/ui_kit.c", "ui_text_fixed_context_width_px"),
                   ("main/ui/ui_kit.c", "ui_text_fixed_width_px"),
                   ("main/ui/ui_kit.c", "ui_text_fixed_context_vc"),
                   ("main/ui/ui_kit.c", "ui_text_fixed_vc"), ("main/ui/ui_nav.c", "ui_nav_battery_draw")):
    status += function(path, name) + "\n"
status += nav[nav.index('static bool s_status_reading;'):nav.index('void ui_nav_back(')]
# ui_nav_clock_text 只是 clock_text 的包装，必须等时区格式化函数定义后再提取。
# ui_nav_clock_text only wraps clock_text, so extract it after the time-formatting function.
for name in ('status_time','clock_text','ui_nav_clock_text','ui_nav_status'):
    status += function('main/ui/ui_nav.c',name) + '\n'
status += r'''
int main(void){
 uint8_t fb=0;const int percentages[]={0,9,78,100,-1};
 for(screen_width=684;screen_width<=1216;screen_width+=532){
 for(int font=0;font<2;++font)for(int mask=0;mask<8;++mask)for(unsigned p=0;p<5;++p){
   reading_context=false;chosen_system=s_system_ttf=font;wifi=mask&1;bluetooth=mask&2;cellular=mask&4;pct=percentages[p];text_count=0;network_left=1000;
   snprintf(signature,sizeof(signature),"时间统一 · 正在阅读我的收藏书籍，保持热爱 ABCabc");
   ui_nav_status_font_context(false,true);
   ui_nav_status(&fb);assert(text_count==3&&texts[0].px==28&&texts[1].px==26&&texts[2].px==28);
   for(int i=0;i<3;++i)assert(texts[i].center>=39&&texts[i].center<=41);
   assert(texts[0].right+12<=texts[1].left);
   assert(texts[1].right+12<=(mask?network_left:texts[2].left));
   assert(texts[2].right==screen_width-89&&texts[1].align==EPD_DRAW_ALIGN_CENTER);
   assert(texts[1].left+texts[1].right>=screen_width-1&&texts[1].left+texts[1].right<=screen_width+1);
   size_t length=strlen(texts[1].text);assert(length&&((unsigned char)texts[1].text[length-1]&0xc0)!=0xc0);
   char system_prefix[96];snprintf(system_prefix,sizeof(system_prefix),"%s",texts[1].text);
   int system_network_left=network_left;
   // 阅读字体变化不重算系统签名宽度；不同字体仍显示同一UTF8前缀并保持图标间距。
   // Reader face changes do not recompute system signature widths: retain the same UTF8 prefix and icon spacing.
   reading_context=true;s_system_ttf=false;ui_nav_status_font_context(true,true);text_count=0;network_left=1000;
   ui_nav_status(&fb);assert(text_count==3&&!strcmp(texts[1].text,system_prefix)&&network_left==system_network_left);
   assert(texts[0].right+12<=texts[1].left&&texts[1].right+12<=(mask?network_left:texts[2].left));
 }
 }
 reading_context=false;ui_nav_status_font_context(false,false);
 signature[0]=0;text_count=0;ui_nav_status(&fb);assert(text_count==2);
 // 未知到有效、插线、拔线及百分比变更均可检测；画完立即消除变化标记。
 // Detect unknown-to-valid, plug, unplug and percentage changes, clearing the flag after painting.
 assert(!ui_nav_status_power_changed());
 pct=50;assert(ui_nav_status_power_changed());text_count=0;ui_nav_status(&fb);assert(!ui_nav_status_power_changed());
 charging=true;assert(ui_nav_status_power_changed());text_count=0;ui_nav_status(&fb);assert(!ui_nav_status_power_changed());
 charging=false;assert(ui_nav_status_power_changed());text_count=0;ui_nav_status(&fb);assert(!ui_nav_status_power_changed());
 pct=49;assert(ui_nav_status_power_changed());text_count=0;ui_nav_status(&fb);assert(!ui_nav_status_power_changed());
 // 网络就绪边沿也必须独立于电量变化触发状态栏重绘；快捷栏的“开启”不参与这里的已连接判断。
 // Network-ready edges must trigger status repaint independently of power changes; quick-bar "enabled" is not the connected state here.
 wifi=cellular=bluetooth=false;text_count=0;ui_nav_status(&fb);assert(!ui_nav_status_changed());
 cellular=true;assert(ui_nav_status_changed());text_count=0;ui_nav_status(&fb);assert(!ui_nav_status_changed());
 cellular=false;wifi=true;assert(ui_nav_status_changed());text_count=0;ui_nav_status(&fb);assert(!ui_nav_status_changed());
 wifi=false;assert(ui_nav_status_changed());text_count=0;ui_nav_status(&fb);assert(!ui_nav_status_changed());
 puts("PASS: larger status text shares the icon centerline with builtin/custom metrics; simultaneous radios, network-ready edges, 100% and long UTF-8 signatures do not overlap");
}
'''

navigation = r'''
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "main/assets/ui_icons.h"
#include "main/ui/ui_nav_layout.h"
typedef struct {int x,y,width,height;} EpdRect;
#define UI_LOCK_WIDTH 684
#define UI_LOCK_HEIGHT 1216
#define UI_GRAY_BLACK 0
#define UI_GRAY_WHITE 255
#define UI_GRAY_LIGHT 144
#define EPD_DRAW_ALIGN_CENTER 1
#define UI_NAV_TAB_ICON_PX 44
// 与 ui_nav.c 中选中圆角框参数保持一致（源码切片不含宏定义）。
#define UI_NAV_BOX_W 108
#define UI_NAV_BOX_H 76
#define UI_NAV_BOX_RADIUS 22
#define UI_NAV_BOX_STROKE 3
enum {APP_MAIN_REFRESH_NORMAL,APP_MAIN_REFRESH_FAST,APP_MAIN_REFRESH_WATER};
static int first_ink, last_ink, tracks, guards, dividers, frames_outer, frames_core, zone_min[4];
static uint8_t ui_read_pixel(const uint8_t *fb,int x,int y){(void)fb;(void)x;(void)y;return 14;}
static uint8_t ui_control_gray(uint8_t value){return value;}
static void epd_draw_pixel(int x,int y,uint8_t value,uint8_t *fb){(void)fb;assert(y<UI_LOCK_HEIGHT);if(y<first_ink)first_ink=y;if(y>last_ink)last_ink=y;
 if(y>=UI_NAV_TOP&&x>=0&&x<UI_LOCK_WIDTH){int z=x/171;if(z<4&&value<zone_min[z])zone_min[z]=value;}}
static void epd_fill_rect(EpdRect area,int gray,uint8_t *fb){
 (void)fb;
 assert(area.y!=UI_NAV_TOP+3||area.height!=5);
 if(area.y==UI_NAV_TOP&&area.height==UI_NAV_DIVIDER_H){assert(gray==UI_GRAY_LIGHT&&area.width==UI_LOCK_WIDTH&&area.height==2);++dividers;}
 else if(area.y==UI_NAV_TOP&&area.height==UI_LOCK_HEIGHT-UI_NAV_TOP){assert(gray==UI_GRAY_WHITE&&area.width==UI_LOCK_WIDTH&&area.x==0);++tracks;}
 if(area.y<UI_NAV_TOP){++guards;}
}
static void ui_fill_round_rect_raw(uint8_t *fb,EpdRect r,int radius,uint8_t gray){
 (void)fb;
 if(r.width==108&&r.height==76){assert(radius==22&&gray==UI_GRAY_LIGHT&&r.y==UI_NAV_TOP+14);++frames_outer;}
 else if(r.width==102&&r.height==70){assert(radius==19&&gray==UI_GRAY_WHITE&&r.y==UI_NAV_TOP+17);++frames_core;}
 else assert(0);
}

'''
navigation += 'static void ui_fill_rect_fast(EpdRect r,uint8_t gray,uint8_t *fb){epd_fill_rect(r,gray,fb);}'
for path, name in (("main/ui/ui_kit.c", "icon_row_decode"), ("main/ui/ui_kit.c", "icon_nibble"), ("main/ui/ui_kit.c", "ui_draw_icon"),
                   ("main/ui/ui_nav.c", "icon"), ("main/ui/ui_nav.c", "ui_nav_draw"), ("main/ui/ui_nav.c", "ui_nav_hit")):
    navigation += function(path, name) + "\n"
navigation += r'''
int main(void){
 uint8_t fb=0;
 for(int x=0;x<684;++x){
   assert(ui_nav_hit(x,UI_NAV_TOUCH_TOP-1)==-1);
   for(int y=UI_NAV_TOUCH_TOP;y<1216;++y)assert(ui_nav_hit(x,y)==x/171);
   assert(ui_nav_hit(x,1216)==-1);
 }
 assert(ui_nav_hit(684,1141)==-1&&ui_nav_hit(UINT16_MAX,1141)==-1);
 assert(UI_NAV_TOUCH_TOP==1096&&UI_NAV_TOP==1112&&UI_NAV_REFRESH_END==UI_NAV_TOP&&UI_NAV_CLEAN_END==1088);
 assert(UI_LOCK_HEIGHT-UI_NAV_TOP==104);
 for(int active=0;active<4;++active){
   first_ink=2000;last_ink=0;tracks=guards=dividers=frames_outer=frames_core=0;
   for(int z=0;z<4;++z)zone_min[z]=255;
   ui_nav_draw(&fb,active);
   // 底栏不再有居中的短横条标记；选中项改为浅灰圆角框加白芯，未选中图标退为灰色。
   assert(tracks==1&&frames_outer==1&&frames_core==1&&guards==0&&dividers==1);
   for(int z=0;z<4;++z){
     if(z==active)assert(zone_min[z]<144);
     else assert(zone_min[z]>=140);
   }
   assert(abs((first_ink+last_ink)-(UI_NAV_TOP+UI_LOCK_HEIGHT))<=2);
   // 验证真实图标掩模的第一笔，单次刷新32列对齐后不能触碰图标。
   // Check actual mask ink: the 32-column-expanded single update must not reach an icon.
   assert(first_ink>=UI_NAV_MARKER_SCAN_END);
   assert(UI_NAV_CLEAN_END%32==0&&UI_NAV_REFRESH_END==UI_NAV_TOP);
 }
 puts("PASS: aligned content refresh stops above actual navigation masks; rounded active frame and gray inactive icons; fixed region starts at actual footer, no extra cleared rows");
}
'''

image_bw = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "main/ui/ui_image_dither.h"
typedef struct {int x,y,width,height;} EpdRect;
enum {EPD_ROT_LANDSCAPE,EPD_ROT_PORTRAIT,EPD_ROT_INVERTED_LANDSCAPE,EPD_ROT_INVERTED_PORTRAIT};
static int rotation;
static int epd_width(void){return 16;}
static int epd_height(void){return 12;}
static int epd_get_rotation(void){return rotation;}
static int epd_rotated_display_width(void){return rotation%2?12:16;}
static int epd_rotated_display_height(void){return rotation%2?16:12;}
static uint8_t epd_get_pixel(int x,int y,int w,int h,const uint8_t* fb){
 assert(w==16&&h==12&&x>=0&&x<w&&y>=0&&y<h);
 int index=y*w+x;return ((fb[index/2]>>((index&1)*4))&15)<<4;
}
static void epd_draw_pixel(int x,int y,uint8_t gray,uint8_t* fb){
 int px=x,py=y;
 if(rotation==EPD_ROT_PORTRAIT){px=15-y;py=x;}
 if(rotation==EPD_ROT_INVERTED_LANDSCAPE){px=15-x;py=11-y;}
 if(rotation==EPD_ROT_INVERTED_PORTRAIT){px=y;py=11-x;}
 assert(px>=0&&px<16&&py>=0&&py<12);
 int index=py*16+px,shift=(index&1)*4;
 fb[index/2]=(fb[index/2]&~(15<<shift))|((gray>>4)<<shift);
}
'''
for name in ("ui_read_pixel", "ui_image_bw_rect"):
    image_bw += function("main/ui/ui_kit.c", name) + "\n"
image_bw += r'''
int main(void){
 uint8_t fb[96],original[96];
 for(rotation=0;rotation<4;++rotation){
   memset(fb,0x77,sizeof(fb));memcpy(original,fb,sizeof(fb));
   ui_image_bw_rect(fb,(EpdRect){-1,-1,6,6});
   for(int y=0;y<epd_rotated_display_height();++y)for(int x=0;x<epd_rotated_display_width();++x){
     int value=ui_read_pixel(fb,x,y);
     if(x<5&&y<5)assert(value==0||value==15);else assert(value==7);
   }
   memcpy(original,fb,sizeof(fb));ui_image_bw_rect(fb,(EpdRect){-1,-1,6,6});
   assert(!memcmp(fb,original,sizeof(fb)));
   ui_image_bw_rect(fb,(EpdRect){50,50,82,82});assert(!memcmp(fb,original,sizeof(fb)));
   ui_image_bw_rect(NULL,(EpdRect){0,0,82,82});
 }
 puts("PASS: avatar BW dots stay bounded and stable across four framebuffer rotations, including clipped and rounded white edges");
}
'''

from reader_session_test_state import position_state
from run_reader_baseline import toolchain
shelf = position_state(page=0) + checkpoint_types() + shelf
with tempfile.TemporaryDirectory() as folder:
    env, _ = toolchain(Path(folder))
    if "--reader-only" in sys.argv:
        units = (("shelf", shelf),)
    elif "--status-only" in sys.argv:
        units = (("status", status),)
    elif "--nav-only" in sys.argv:
        units = (("nav-modes", navigation),)
    else:
        units = (("shelf", shelf), ("status", status), ("nav-modes", navigation), ("image-bw", image_bw))
    for name, unit in units:
        source, binary = Path(folder) / (name + ".c"), Path(folder) / name
        source.write_text(unit)
        extras = [str(root / "main/ui/ui_image_dither.c")] if name == "image-bw" else []
        if name == "status": extras = ["-include", str(root / "main/time/device_zone.h"), str(root / "main/time/device_zone.c")]
        subprocess.run(["cc", "-std=gnu11", "-Wall", "-Wextra", "-Werror",
                        "-fsanitize=address,undefined", "-g",
                        "-I" + str(root),
                        str(source), *extras, "-o", str(binary)], check=True, env=env)
        subprocess.run([str(binary)], check=True, env=env)
