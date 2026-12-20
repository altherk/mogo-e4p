#!/usr/bin/env python3
"""中文：执行真实开书适配、进度队列及会话，验证交还顺序和恢复失败边界。
English: Run actual open adapters, pending progress and sessions to verify handoff order and resume failure boundaries.
"""
import argparse
from pathlib import Path
from reader_progress_test_code import CONTROLLER, checkpoint_types, queue_code
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def extract(source, name):
    match = re.search(r'^(?:static )?[^\n]+\b' + name + r'\([^;{}]*\)\s*\{', source, re.M)
    assert match, name
    cleaned = re.sub(r'/\*.*?\*/|//[^\n]*', lambda m: ' ' * len(m[0]), source, flags=re.S)
    at, depth, quote, escaped = match.end(), 1, None, False
    while depth:
        char = cleaned[at]
        if quote:
            if escaped:
                escaped = False
            elif char == '\\':
                escaped = True
            elif char == quote:
                quote = None
        elif char in ('"', "'"):
            quote = char
        elif char == '{':
            depth += 1
        elif char == '}':
            depth -= 1
        at += 1
    return source[match.start():at] + '\n'


HARNESS = r'''
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "reader_session.h"
#include "reader_session_layout.h"
#include "reader_turn.h"
#include "memory_peak.h"
#include "book_source.h"
#include "re_doc.h"
#include "book_layout.h"
#include "book_progress.h"
#include "book_font_size.h"
#include "reader_orientation.h"
#define CONFIG_READER_PERF 0
#define CONFIG_READER_MEMORY 0
#define TAG "test"
#define BOOK_PX_MIN BOOK_READER_PX_MIN
#define BOOK_PX_MAX BOOK_READER_PX_MAX
#define BOOK_STORE_FLASH_FILE_MAX 1048576

// 每书独立排版的宿主替身：不落盘，只记录调用顺序供开书流程断言。
// Host stand-ins for per-book layout: no disk, just record calls for the open-flow assertions.
typedef struct {
    bool used;
    char font_path[160];
    char background_path[288];
    uint8_t book_px, weight_fine, antialias, book_fonts, margin_left, margin_right;
} reader_preset_t;
static reader_preset_t s_book_layout_baseline;
static bool s_book_layout_baseline_valid;
static unsigned s_layout_saves, s_layout_loads, s_layout_applies;
static bool reader_preset_matches_current(const reader_preset_t *p) { (void)p; return true; }
static void reader_preset_capture_current(reader_preset_t *out, const char *name) { (void)name; if (out) *out = (reader_preset_t){0}; }
static void reader_preset_sanitize(reader_preset_t *p) { (void)p; }
static void reader_preset_factory_default(reader_preset_t *out) { if (out) *out = (reader_preset_t){0}; }
static void reader_preset_preview_settings(const reader_preset_t *p) { (void)p; }
static int reader_preset_commit_settings(const reader_preset_t *p, bool night) { (void)p; (void)night; ++s_layout_applies; return 0; }
static int book_layout_profile_load(const char *path, reader_preset_t *out) { (void)path; (void)out; ++s_layout_loads; return -1; }
static int book_layout_profile_save(const char *path, const reader_preset_t *snap) { (void)path; (void)snap; ++s_layout_saves; return 0; }
static bool __attribute__((unused)) book_layout_profile_has(const char *path) { (void)path; return false; }
// 开书快照应用后同步引擎的替身：load 恒失败时先固化默认再回退应用，仍会调用同步与字体激活。
// Engine sync stand-in after applying the open snapshot; even when load fails the default is frozen and applied.
static void reader_sync_layout_engine(void) { ++s_layout_applies; }
#define BOOK_LAYOUT_DEFAULT_KEY "/__default__"
#ifndef ui_tr
#define ui_tr(s) (s)
#endif
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
#define MALLOC_CAP_INTERNAL 4
#define UI_LOCK_WIDTH 684
typedef struct {unsigned now_ms; int leaf;} app_ctx_t;
typedef enum {APP_REDRAW_NONE, APP_REDRAW_PAGE} app_redraw_t;
typedef struct {bool present,mounted;} board_sd_info_t;
struct book_progress_watch {int unused;};
typedef struct {int unused;} reader_dims_ctx_t;
enum {SHELF,READING,OPENING,READER_PANEL_NONE=0};
static reader_session_t s_reader_session;
static reader_orientation_t s_orientation;
static display_orientation_t s_reader_locked_orientation;
static int64_t s_orientation_retry_ms;
static reader_checkpoint_t s_checkpoint;
static display_orientation_t display_orientation = DISPLAY_ORIENTATION_PORTRAIT;
static unsigned image_bleed_width;
static bool bookmark_snapshot;
static void reader_bookmarks_close(void){bookmark_snapshot=false;}
static void bookmark_snapshot_load(void){assert(!bookmark_snapshot&&s_reader_session.book.path[0]);bookmark_snapshot=true;}
static void highlights_snapshot_clear(void){}
static void highlights_snapshot_load(void){}

static const char *background_path = "";
void display_orientation_set(display_orientation_t value){display_orientation=value;}
void book_layout_set_image_bleed_width(int width){assert(width>=0);image_bleed_width=(unsigned)width;}
static const char *app_settings_book_background_path(void){return background_path;}
static char s_open_error[128];
static char s_message[256],s_reader_notice[128];
static char s_chapter_heading_title[128],s_chapter_heading_label[32];
static bool s_reader_return_home,s_book_fonts_applied,s_scan_pending;
static bool s_shelf_key_mode,s_shelf_key_paint_pending;
static bool s_water_turn_pending,s_reader_turn_pending,s_reader_text_frame,s_reader_stable_frame,s_excerpt_forward;
static int s_turn_cached = -1;
static const char *s_turn_op;
static bool s_reader_entry_full,s_reader_image_refresh_pending,s_clear_confirm,s_batch_confirm;
static bool s_landscape_notice_open,s_landscape_notice_mute;
static int s_shelf_key_delta,s_shelf_key_pressed,s_px,s_view,s_reader_panel;
static unsigned s_stats_last_ms,s_stats_activity_ms,s_session_read_ms,s_session_turns,s_turns;
static size_t s_selected_toc,s_jump_offset;
static size_t s_toc_current;
static enum {BOOK_TOC_TAB_CHAPTERS,BOOK_TOC_TAB_BOOKMARKS} s_toc_tab;
static bool s_toc_partial_pending,chapter_scrubber_open;
static void reader_chapter_scrubber_reset(void){chapter_scrubber_open=false;}
static void book_toc_clear(void){}
static reader_dims_ctx_t s_reader_dims_ctx;
static const char *s_text;
static void *s_page_images;
static bool supported=true,sd_present=true,sd_mounted=true,deleted,unreadable,regular=true;
static bool embedded=true,hide_images,hidden,save_fails,load_fails,skip_loses;
static bool fail_alloc,fail_watch,locked,prefetch_borrowed;
static int global_px=59,fail_reserve,source_error;
static off_t file_size=2000;
static unsigned reserve_calls,persist_calls,source_opens,source_closes,watch_count;
static size_t chapters=12,loaded_chapter,loaded_offset;
static book_progress_t persisted;
static bool has_persisted;
static bool trace_close;
static char events[2048];
static void event(char c){size_t n=strlen(events);assert(n+1<sizeof(events));events[n]=c;events[n+1]=0;}
static void log_event(const char *tag,const char *format,...){(void)tag;(void)format;}
#define ESP_LOGI(...) log_event(__VA_ARGS__)
#define ESP_LOGW(...) log_event(__VA_ARGS__)
static const char *esp_err_to_name(int err){(void)err;return "test";}
static bool book_file_path_supported(const char *path){(void)path;return supported;}
static void board_sd_get_info(board_sd_info_t *sd){*sd=(board_sd_info_t){sd_present,sd_mounted};}
static bool delete_retry_find(const char *path){(void)path;return deleted;}
static int test_stat(const char *path,struct stat *st){(void)path;memset(st,0,sizeof(*st));st->st_mode=regular?S_IFREG:S_IFDIR;st->st_size=file_size;return unreadable?-1:0;}
#define stat(path,st) test_stat(path,st)
static const memory_peak_heap_t ample={1000000,1000000,1000000,1000000};
static memory_peak_heap_t peak_heap, after_covers, after_prefetch, after_glyphs;
static bool peak_busy, cover_busy, draw_busy, peak_live, boot_live;
static unsigned peak_finishes;
static unsigned checkpoints, checkpoint_closes, checkpoint_successes, cover_quiesces, cover_cancels;
static int s_shelf_covers;
static void book_shelf_covers_cancel(int *state){assert(state==&s_shelf_covers);++cover_cancels;}
static void invalidate_covers(void){book_shelf_covers_cancel(&s_shelf_covers);peak_heap=after_covers;event('c');}
static void lock_draw(void){assert(!locked);locked=true;event('[');}
static void unlock_draw(void){assert(locked);locked=false;event(']');}
static void reader_prefetch_discard(void){assert(!prefetch_borrowed);if(trace_close)event('D');}
bool reader_prefetch_trim(void){if(draw_busy)return false;lock_draw();peak_heap=after_prefetch;event('p');unlock_draw();return true;}
bool reader_prefetch_try_lock(void){if(draw_busy)return false;lock_draw();return true;}
void reader_prefetch_unlock(void){unlock_draw();}
static bool book_category_pending(const char *root){(void)root;return false;}
static const char *app_settings_books_dir(void){return "/sdcard";}
bool book_cover_jobs_quiesce(unsigned ms){assert(ms==2000);++cover_quiesces;return !cover_busy;}
#ifndef ESP_ERR_NVS_NOT_ENOUGH_SPACE
#define ESP_ERR_NVS_NOT_ENOUGH_SPACE 0x1105
#endif
static bool usb_active, weather_evict_result;
static size_t bookmark_migrated;
static unsigned bookmark_migrate_calls, weather_evict_calls;
static esp_err_t checkpoint_errors[4];
static unsigned checkpoint_error_count, checkpoint_attempt;
static bool usb_storage_active(void){return usb_active;}
static size_t book_bookmark_migrate_card_nvs(void){++bookmark_migrate_calls;return bookmark_migrated;}
static bool app_weather_evict_cache(void){++weather_evict_calls;return weather_evict_result;}
static esp_err_t pico_boot_book_begin(const char *path){
    assert(path&&peak_live&&!boot_live);++checkpoints;
    const esp_err_t result=checkpoint_attempt<checkpoint_error_count?checkpoint_errors[checkpoint_attempt++]:ESP_OK;
    boot_live=result==ESP_OK;
    return result;
}
static void pico_boot_book_end(bool ok){assert(boot_live&&peak_live);boot_live=false;++checkpoint_closes;checkpoint_successes+=ok;}
size_t book_open_min_psram_block(const char *path){return strstr(path,".txt")?50000:0;}
static char s_requested_open[288];
static bool s_requested_open_home, s_requested_resume;
static int64_t s_resume_next_ms, s_resume_deadline_ms;
esp_err_t memory_peak_try_begin(memory_peak_kind_t kind,memory_peak_token_t *token){
    assert(kind==MEMORY_PEAK_READER&&!peak_live&&!boot_live);peak_live=!peak_busy;*token=peak_live?1:0;
    return peak_live?ESP_OK:MEMORY_PEAK_BUSY;
}
memory_peak_heap_t memory_peak_snapshot(void){return peak_heap;}
void memory_peak_finish(memory_peak_token_t token){assert(token==1&&peak_live&&!boot_live);peak_live=false;++peak_finishes;}
esp_err_t memory_peak_check_at(memory_peak_heap_t now,memory_peak_heap_t need){
    if(now.internal_free<need.internal_free||now.psram_free<need.psram_free)return MEMORY_PEAK_CAPACITY;
    if(now.internal_block<need.internal_block||now.psram_block<need.psram_block)return MEMORY_PEAK_FRAGMENT;
    return ESP_OK;
}
const char *memory_peak_hint(esp_err_t error){
    return memory_peak_is_busy(error)?"busy":error==MEMORY_PEAK_CAPACITY||error==MEMORY_PEAK_FRAGMENT?"memory":NULL;
}
static size_t ttf_font_cache_clear_all(void){assert(locked&&!prefetch_borrowed);event('g');peak_heap=after_glyphs;return 4096;}
static size_t ttf_font_preview_cache_clear(void){assert(locked&&!prefetch_borrowed);event('v');return 0;}
static size_t heap_caps_get_free_size(int caps){(void)caps;return 10000;}
static size_t heap_caps_get_largest_free_block(int caps){(void)caps;return 8000;}
static void *test_malloc(size_t n){return fail_alloc?NULL:malloc(n);}
static void *heap_caps_malloc(size_t n,int caps){(void)caps;return test_malloc(n);}
book_progress_watch_t *book_progress_watch_create(const char *path){(void)path;if(fail_watch)return NULL;++watch_count;return calloc(1,sizeof(book_progress_watch_t));}
void book_progress_watch_destroy(book_progress_watch_t *w){assert(w&&watch_count);--watch_count;free(w);}
static void app_font_activate_system(void){event('Y');}
static void app_font_activate_reading(void){event('A');}
typedef enum { APP_BOOK_AA_OFF, APP_BOOK_AA_STANDARD, APP_BOOK_AA_WEAK } app_book_antialias_t;
static app_book_antialias_t app_settings_book_antialias(void){return APP_BOOK_AA_WEAK;}
static bool app_settings_book_fonts(void){return embedded;}
void book_layout_set_weak_antialias(bool weak){assert(!prefetch_borrowed&&weak);}
int app_settings_book_px(void){event('X');return global_px;}
static bool app_settings_reader_hide_images(void){return hide_images;}
#if MOGO_READER_NIGHT_27
static bool s_night_enabled,comic,aa_suppressed,monochrome_guides;
bool book_is_epub_comic(void){return comic;}
static void app_font_suppress_reading_antialias(bool suppress){assert(!prefetch_borrowed);aa_suppressed=suppress;}
void book_layout_set_reading_line_monochrome(bool enabled){assert(!prefetch_borrowed);monochrome_guides=enabled;}
#endif
void book_set_embedded_fonts(bool on){assert(reader_session_has_source(&s_reader_session)&&on==embedded);event('E');}
static bool book_title_from_path(const char *path,char *out,size_t cap){(void)path;event('T');snprintf(out,cap,"indexed title");return false;}
esp_err_t book_open(const char *path){(void)path;assert(!prefetch_borrowed);++source_opens;event('O');return source_error;}
void book_close(void){++source_closes;event('C');}
static book_kind_t test_kind=BOOK_KIND_MOBI;
book_kind_t book_kind(void){return test_kind;}
static void reader_stage_jump_position(void){assert((test_kind==BOOK_KIND_TXT || test_kind==BOOK_KIND_EPUB) && s_reader_entry_full);event('Q');}
size_t book_chapter_count(void){return chapters;}
size_t book_layout_page_count(void){return 9;}
int book_layout_page_image_count(size_t page){(void)page;return 1;}
#define reader_image_slots book_layout_page_image_count
void book_layout_set_image_dims(book_layout_image_dims_fn fn,void *ctx){(void)fn;(void)ctx;}
void book_layout_free(void){assert(!prefetch_borrowed);if(trace_close)event('L');}
static bool images_visible;
void book_layout_set_images_visible(bool visible){images_visible=visible;}
void book_layout_set_runs(const html_run_t *r,size_t n){(void)r;(void)n;}
void book_layout_set_links(const html_link_t *r,size_t n){(void)r;(void)n;}
bool book_layout_build_doc(const struct re_doc *doc, uint16_t fragment, const html_text_t *chapter, EpdRect r, int px) {(void)doc;(void)fragment;(void)chapter;(void)r;(void)px;return true;}
void html_text_free(html_text_t *t){free(t->utf8);*t=(html_text_t){0};}
static void book_ticket_set_live(const void *live){(void)live;}
static void flush_ticket_stats(void){event('F');}
static bool app_reading_journal_flush(void){return true;}
static unsigned percent(size_t page){return (unsigned)page;}
static unsigned journal_records;
static void app_reading_journal_record(const char *path,const char *title,uint32_t size,unsigned chapter,uint32_t ms,uint32_t turns,int pct){
    assert(path[0]&&title[0]&&size==(uint32_t)file_size&&chapter==s_reader_session.position.chapter&&!ms&&!turns);
    assert(pct==(int)percent(s_reader_session.position.page));
    assert(!strcmp(path,s_reader_session.book.path)&&!strcmp(title,s_reader_session.book.title));++journal_records;
}
static void e0470_page_turn_release(void){}
static void reader_prefetch_invalidate(void){assert(!prefetch_borrowed);}
static void dictionary_cancel(void){}
typedef struct{bool active;}reader_sweep_t;
static reader_sweep_t s_sweep;
static struct{bool active;} s_sweep_selection;
static bool s_sweep_confirm;
static uint32_t s_sweep_sel_start,s_sweep_sel_end;
static void reader_selection_cancel(void *sel){(void)sel;}
static void reader_sweep_reset(reader_sweep_t *sw){(void)sw;}
static void ui_reader_bg_sheet_close(void){}
static unsigned excerpt_begins;
static void book_excerpt_begin(const char *path){assert(!prefetch_borrowed&&s_reader_session.content.utf8&&!strcmp(path,s_reader_session.book.path));++excerpt_begins;}
static bool book_excerpt_flush(const char *path){(void)path;return true;}
static void book_excerpt_reset(void){}
static bool auto_turn_active;
static void reader_auto_turn_stop(void){auto_turn_active=false;}
static void reader_bind_chapter(void){s_text=s_reader_session.content.utf8;}
static void release_page_images(void){s_page_images=NULL;if(trace_close)event('A');}
#define reader_art_clear() release_page_images()
#define reader_art_has_buffers() (s_page_images != NULL)
bool book_progress_load(const char *path,uint32_t size,book_progress_t *out){(void)path;++persist_calls;event('P');if(!has_persisted||persisted.file_size!=size)return false;*out=persisted;return true;}
static size_t hide_before, hide_from, hide_until_page;
static bool fail_page_prepare;
static unsigned page_prepares;
static size_t prepared_page;
static unsigned chapter_loads;
static int64_t clock_us, chapter_cost;
static int64_t esp_timer_get_time(void){return clock_us;}
bool book_layout_page_is_hidden_image(size_t page){
    size_t chapter=s_reader_session.position.chapter;
    return chapter<hide_before || chapter>=hide_from || page<hide_until_page;
}
bool book_layout_prepare_page(size_t page){
    ++page_prepares;prepared_page=page;assert(!book_layout_page_is_hidden_image(page));
    return !fail_page_prepare;
}
static size_t reader_page_offset(size_t page){return page*40;}
static bool load_chapter(app_ctx_t *ctx,size_t chapter,size_t offset,bool end){
    (void)ctx;event('L');++chapter_loads;clock_us+=chapter_cost;loaded_chapter=chapter;loaded_offset=offset;
    if(load_fails || (skip_loses&&chapter_loads>1)) return false;
    reader_session_release_chapter(&s_reader_session);
    s_reader_session.content.utf8=malloc(8);strcpy(s_reader_session.content.utf8,"text");reader_bind_chapter();
    s_reader_session.position=(reader_position_t){chapter,end?book_layout_page_count()-1:2};s_page_images=(void*)1;
    return true;
}
static void prepare_inline_image(void){}
static bool shelf_hidden_load(const char *path){assert(!strcmp(path,s_reader_session.book.path));event('B');return hidden;}
static esp_err_t shelf_hidden_save(const char *path,bool hide){(void)path;assert(!hide);hidden=false;event('b');return ESP_OK;}
static void copy_text(char *dst,size_t cap,const char *src);
static void pending_discard(const char *path);
static bool traced_reserve(const char *path);
/* reader_progress_module */
static void free_book(void);
static void save_progress(void){event('S');if(!*s_reader_session.book.path)return;pending_progress_t *p=pending_find(s_reader_session.book.path);assert(p);if(save_fails){p->dirty=true;p->value=(book_progress_t){.file_size=s_reader_session.book.file_size,.chapter=4,.byte_off=321,.px=20};}else p->dirty=false;}
'''

CASES = r'''
static bool open_checked(app_ctx_t *ctx,const char *path){
    unsigned before=journal_records, excerpts=excerpt_begins;bool opened=open_book(ctx,path);
    assert(journal_records-before==(unsigned)opened&&excerpt_begins-excerpts==(unsigned)opened);
    if (!opened) assert(s_open_error[0] && !s_message[0]);
    return opened;
}
static bool traced_reserve(const char *path){++reserve_calls;event('R');fail_alloc=fail_reserve==(int)reserve_calls;bool ok=reader_progress_reserve(path);fail_alloc=false;return ok;}
static void reset(void){
    prefetch_borrowed=false;free_book();while(s_pending)pending_discard(s_pending->path);
    assert(!watch_count&&!reader_session_has_source(&s_reader_session));
    s_reader_session=(reader_session_t){0};s_text=NULL;s_open_error[0]=s_message[0]=0;reader_progress_set_latest("");
    assert(!s_open_pending.peak&&!peak_live&&!boot_live);
    chapter_loads=page_prepares=0;hide_before=hide_until_page=0;hide_from=SIZE_MAX;clock_us=chapter_cost=0;
    fail_page_prepare=false;prepared_page=SIZE_MAX;
    supported=sd_present=sd_mounted=regular=true;deleted=unreadable=false;
    embedded=true;hide_images=hidden=save_fails=load_fails=skip_loses=fail_watch=false;
    global_px=59;fail_reserve=source_error=0;file_size=2000;chapters=12;
    reserve_calls=persist_calls=source_opens=source_closes=0;has_persisted=false;
    s_view=SHELF;s_reader_return_home=true;
    events[0]=0;
    checkpoints=checkpoint_closes=checkpoint_successes=cover_quiesces=cover_cancels=peak_finishes=0;
    usb_active=weather_evict_result=false;
    bookmark_migrated=0;bookmark_migrate_calls=weather_evict_calls=0;
    checkpoint_error_count=checkpoint_attempt=0;
    cover_busy=draw_busy=false;
    peak_heap=after_covers=after_prefetch=after_glyphs=ample;
}
static void report(const char *name){printf("%s:%s:%u/%u/%u:%zu/%zu:%d:%s\n",name,events,reserve_calls,persist_calls,watch_count,loaded_chapter,loaded_offset,s_px,s_open_error);}
static void seed(const char *path,bool dirty,uint32_t size){
    assert(traced_reserve(path));pending_progress_t *p=pending_find(path);p->dirty=dirty;
    p->value=(book_progress_t){.file_size=size,.chapter=4,.byte_off=321,.px=20};
    reserve_calls=0;events[0]=0;
}
static bool structured_initial_load(void *ctx,size_t chapter,size_t offset,const re_xpointer_t *position){
    (void)ctx;
    assert(chapter==persisted.chapter && offset==persisted.byte_off);
    assert(position && position->fragment==persisted.chapter && position->text_off_hint==430000);
    event('X');
    return false;
}
int main(void){
    app_ctx_t ctx={.now_ms=12345};const char *a="/sdcard/  测试书 \t.epub",*b="/flash/other.txt";
    // 只有结构坐标的迟片失败时，不再尝试加载字节影子 0。/ A late slice failure must not retry the byte-zero shadow.
    reset();has_persisted=true;
    persisted=(book_progress_t){.file_size=2000,.chapter=4,.has_position=true,
        .position={.fragment=4,.text_off_hint=430000}};
    reader_open_t structured={.session=&s_reader_session,.px=&s_px,.reserve=traced_reserve,
        .replace=reader_open_replace,.describe=reader_open_describe,.pending_restore=reader_progress_restore,
        .load=structured_initial_load,.close=free_book,.load_ctx=&ctx};
    esp_err_t open_error=ESP_OK;
    assert(reader_open_run(&structured,a,2000,&open_error)==READER_OPEN_CONTENT_FAILED);
    assert(strchr(events,'X')&&!strchr(strchr(events,'X'),'S')&&source_opens==1&&source_closes==1&&!chapter_loads&&!s_reader_session.book.path[0]);
    // 每批交回页面，最后只提交真实正文；同一次扫描中可取消且不写位置。
    // Return to the page between slices; only visible content commits, and cancel never checkpoints a candidate.
    reset();hide_before=130;chapters=131;ctx.leaf=5;
    unsigned journal_before=journal_records, excerpt_before=excerpt_begins;
    assert(open_book(&ctx,a) && s_view==OPENING && chapter_loads==1 && !peak_finishes && !checkpoint_closes && peak_live && boot_live);
    for(unsigned tick=0;tick<32;++tick){
        assert(reader_open_tick(&ctx)==APP_REDRAW_NONE && s_view==OPENING && chapter_loads==1+4*(tick+1));
        assert(journal_records==journal_before && excerpt_begins==excerpt_before && peak_live && boot_live);
    }
    assert(reader_open_tick(&ctx)==APP_REDRAW_PAGE && s_view==READING && loaded_chapter==130 && chapter_loads==131);
    assert(journal_records==journal_before+1 && excerpt_begins==excerpt_before+1 && peak_finishes==1 && checkpoint_successes==1);
    // 同章跨多个隐藏页：不能把未物化的候选页标记为成功开书。
    // A visible page found within the same chapter must be prepared before opening is committed.
    for(unsigned fail=0;fail<2;++fail){
        reset();hide_until_page=5;fail_page_prepare=fail;ctx.leaf=3;
        journal_before=journal_records;excerpt_before=excerpt_begins;
        assert(open_book(&ctx,a)&&s_view==OPENING&&chapter_loads==1&&!page_prepares);
        assert(reader_open_tick(&ctx)==APP_REDRAW_PAGE&&chapter_loads==1&&page_prepares==1&&prepared_page==5);
        assert(peak_finishes==1&&checkpoint_closes==1&&checkpoint_successes==!fail);
        assert(journal_records==journal_before+!fail&&excerpt_begins==excerpt_before+!fail);
        assert(fail?(s_view==SHELF&&ctx.leaf==3&&!s_text&&s_open_error[0]):(s_view==READING&&s_reader_session.position.page==5));
    }
    reset();hide_before=7;chapter_cost=30000;ctx.leaf=5;assert(open_book(&ctx,a) && s_view==OPENING);
    assert(reader_open_tick(&ctx)==APP_REDRAW_NONE && chapter_loads==2);
    unsigned records=journal_records, excerpts=excerpt_begins;
    events[0]=0;
    assert(reader_open_cancel(&ctx)==APP_REDRAW_PAGE && s_view==SHELF && ctx.leaf==5);
    assert(!strchr(events,'S') && journal_records==records && excerpt_begins==excerpts);
    assert(checkpoint_closes==1 && !checkpoint_successes && peak_finishes==1 && source_closes==1 && !watch_count);
    reader_open_finish_pending(&ctx,false);
    assert(peak_finishes==1 && checkpoint_closes==1 && source_closes==1);
    // 旧续读点在隐藏书末时向回找可见页。/ Recover a legacy resume point at a hidden tail.
    reset();hide_from=5;has_persisted=true;
    persisted=(book_progress_t){.file_size=2000,.chapter=6,.byte_off=80};
    assert(app_book_request_resume(a)&&open_requested_book(&ctx)&&s_view==OPENING);
    while (s_view==OPENING) {assert(chapter_loads<16);(void)reader_open_tick(&ctx);}
    assert(s_view==READING && s_reader_return_home && loaded_chapter==4 && loaded_offset==0);
    reset();hide_before=12;assert(open_book(&ctx,a) && s_view==OPENING);
    while (s_view==OPENING) (void)reader_open_tick(&ctx);
    assert(s_view==SHELF && s_open_error[0] && !checkpoint_successes && !watch_count);
    for(int preflight=0;preflight<9;++preflight){
        reset();switch(preflight){case 0:supported=false;break;case 1:sd_present=false;break;case 2:sd_mounted=false;break;case 3:deleted=true;break;case 4:unreadable=true;break;case 5:regular=false;break;case 6:file_size=-1;break;case 7:file_size=(off_t)UINT32_MAX+1;break;case 8:file_size=BOOK_STORE_FLASH_FILE_MAX+1;break;}
        assert(!open_checked(&ctx,preflight==8?b:a));assert(!reserve_calls&&!source_opens&&!*events);
        assert(s_reader_return_home);report("preflight");
    }
    reset();peak_busy=true;assert(!open_checked(&ctx,a) && !source_opens && !*events);peak_busy=false;
    reset();
    peak_busy=true;
    assert(app_book_request_resume(a));
    assert(!open_requested_book(&ctx) && s_requested_resume && !source_opens && !*events);
    assert(!s_open_error[0] && !s_message[0]);
    peak_busy=false;
    ctx.now_ms += 499;
    assert(!open_requested_book(&ctx) && !source_opens && !*events);
    ++ctx.now_ms;
    assert(open_requested_book(&ctx) && s_reader_return_home && source_opens==1);
    assert(!open_requested_book(&ctx) && source_opens==1);
    reset();
    peak_busy=true;
    assert(app_book_request_resume(a) && !open_requested_book(&ctx));
    shelf_deferred_press();
    peak_busy=false;
    ctx.now_ms += 500;
    assert(!open_requested_book(&ctx) && !source_opens && !*events);
    peak_busy=true;
    assert(app_book_request_resume(a) && !open_requested_book(&ctx));
    peak_busy=false;
    ctx.now_ms += 90000;
    assert(!open_requested_book(&ctx) && !s_requested_resume && !source_opens);
    deleted=true;
    assert(app_book_request_resume(a) && !open_requested_book(&ctx) && !s_requested_resume);
    assert(s_open_error[0] && !s_message[0]);
    // 回收分级：每次只回收至够用，并在写检查点前验证硬需求。
    // Reclaim only until sufficient, checking hard needs before writing the checkpoint.
    reset(); source_error=RE_ERR_DRM_PROTECTED; assert(!open_checked(&ctx,b));
    assert(!strcmp(s_open_error,"此书受 DRM 保护，无法打开") && source_opens == 1 && !chapter_loads);
    reset(); cover_busy=true; assert(!open_checked(&ctx,b));
    assert(cover_quiesces==1&&!checkpoints&&!cover_cancels&&!*events&&peak_finishes==1);
    reset(); peak_heap.psram_block=40000; assert(open_checked(&ctx,b));
    assert(cover_quiesces==1&&cover_cancels==1&&checkpoints==1&&events[0]=='c'&&!strstr(events,"["));
    reset(); peak_heap.psram_block=after_covers.psram_block=40000; assert(open_checked(&ctx,b));
    assert(!strncmp(events,"c[p]",4)&&!strchr(events,'g'));
    reset(); peak_heap.psram_block=after_covers.psram_block=after_prefetch.psram_block=40000;
    assert(open_checked(&ctx,b)); assert(!strncmp(events,"c[p][gv]",8)&&source_opens==1);
    for(int fragmented=0;fragmented<2;++fragmented){
        reset(); peak_heap.psram_free=fragmented?1000000:40000; peak_heap.psram_block=40000;
        after_covers=after_prefetch=after_glyphs=peak_heap; assert(!open_checked(&ctx,b));
        assert(peak_finishes==1);
        assert(!strcmp(events,"c[p][gv]")&&!checkpoints&&!reserve_calls&&!source_opens);
    }
    reset(); peak_heap.psram_block=after_covers.psram_block=60000; draw_busy=true;
    assert(open_checked(&ctx,b)); assert(events[0]=='c'&&!strchr(events,'[')&&checkpoints==1);
    reset(); peak_heap.psram_block=after_covers.psram_block=40000; draw_busy=true;
    assert(!open_checked(&ctx,b)); assert(!strcmp(events,"c")&&!checkpoints&&peak_finishes==1);
    for(int epub=0;epub<2;++epub){
        reset();test_kind=epub?BOOK_KIND_EPUB:BOOK_KIND_TXT;assert(open_checked(&ctx,b));
        assert(strchr(events,'Q') && !strchr(strchr(events,'Q'),'S') && s_view==READING);
    }
    test_kind=BOOK_KIND_MOBI;
    reset();assert(open_checked(&ctx,a));assert(!strcmp(s_reader_session.book.title,"测试书"));
    assert(loaded_chapter==0&&loaded_offset==0&&s_px==59&&s_view==READING);
    assert(s_reader_entry_full&&s_reader_image_refresh_pending&&s_stats_last_ms==ctx.now_ms);
    // 换书不在 replace 阶段预载阅读字体：'A' 只在 describe 应用本书快照后出现一次。
    // The replace step no longer preloads the reading face: 'A' appears exactly once after describe applies the book snapshot.
    assert(!strcmp(events,"RSFYROAETPXLSB"));
    assert(cover_quiesces==1&&cover_cancels==1&&checkpoints==1);report("first");
    // 同书重开会交还干净预留；第二次预留不能合并。/ Reopening drops a clean reservation, so the second reserve cannot be merged.
    reserve_calls=0;fail_reserve=2;events[0]=0;assert(!open_checked(&ctx,a));
    assert(!reader_session_has_source(&s_reader_session)&&!pending_find(a)&&reserve_calls==2);
    assert(strstr(s_open_error,"无法打开图书"));report("second-reserve");
    reset();assert(open_checked(&ctx,a));reserve_calls=0;source_opens=0;fail_reserve=1;events[0]=0;
    assert(!open_checked(&ctx,b));assert(reader_session_has_source(&s_reader_session)&&!strcmp(s_reader_session.book.path,a));
    assert(!source_opens&&strstr(s_open_error,"保留待保存进度"));report("first-reserve");
    reset();fail_watch=true;assert(!open_checked(&ctx,a));assert(!watch_count&&!source_opens);report("watch-oom");
    for(int error=0;error<4;++error)for(int dirty=0;dirty<2;++dirty){
        reset();seed(a,dirty,2000);source_error=(int[]){ESP_ERR_NOT_SUPPORTED,ESP_ERR_NO_MEM,ESP_ERR_INVALID_SIZE,ESP_FAIL}[error];
        assert(!open_checked(&ctx,a));assert(!reader_session_has_source(&s_reader_session));
        if (source_error == ESP_ERR_INVALID_SIZE) assert(strstr(s_open_error, "文件结构异常"));
        assert((pending_find(a)!=NULL)==(bool)dirty&&watch_count==(unsigned)dirty);
        assert(!strchr(events,'E')&&!strchr(events,'T')&&!strchr(events,'L')&&events[strlen(events)-1]=='Y');report("source-error");
    }
    for(int resume=0;resume<7;++resume){
        reset();has_persisted=true;persisted=(book_progress_t){.file_size=2000,.chapter=6,.byte_off=777,.px=90};
        if(resume==0)seed(a,true,2000);
        if(resume==1)seed(a,false,2000);
        if(resume==2)seed(a,true,1999);
        if(resume==3)persisted.file_size=1999;
        if(resume==4)persisted.chapter=12;
        if(resume==5)persisted.chapter=0;
        if(resume==6){persisted.chapter=0;chapters=0;}
        assert(open_checked(&ctx,a));assert(s_px==59);
        assert(persist_calls==(resume==0?0u:1u));
        assert(loaded_chapter==(resume==0?4u:resume==3||resume>=4?0u:6u));
        assert(loaded_offset==(resume==0?321u:resume==3||resume==4?0u:777u));report("resume");
    }
    for(int px=0;px<5;++px){reset();global_px=(int[]){17,18,90,91,48}[px];assert(open_checked(&ctx,a));assert(s_px==(px==0||px==3?48:global_px));report("size");}
    reset();assert(open_checked(&ctx,a));save_fails=true;embedded=false;hidden=true;
    reserve_calls=0;events[0]=0;assert(open_checked(&ctx,b));
    assert(pending_find(a)&&pending_find(a)->dirty&&pending_find(b)->dirty&&!hidden&&!s_book_fonts_applied);
    assert(!strcmp(s_reader_session.book.path,b)&&source_closes==1&&!strncmp(events,"RSF",3));report("switch-dirty");
    for(int failure=0;failure<2;++failure){reset();load_fails=failure==0;skip_loses=failure==1;
        if (failure) {hide_before=1;assert(open_book(&ctx,a) && s_view==OPENING);assert(reader_open_tick(&ctx)==APP_REDRAW_PAGE);}
        else assert(!open_checked(&ctx,a));assert(!reader_session_has_source(&s_reader_session)&&!s_text&&!watch_count);
        assert(source_closes==1&&s_view==SHELF);report("chapter-error");free_book();free_book();assert(source_closes==1);
    }
    for(int cycle=0;cycle<100;++cycle){reset();hide_images=true;assert(open_checked(&ctx,a));assert(!s_reader_image_refresh_pending&&bookmark_snapshot);free_book();free_book();assert(!bookmark_snapshot);assert(!s_text&&!watch_count&&!reader_session_has_source(&s_reader_session));}
    for(int background=0;background<2;++background){
        reset();assert(open_checked(&ctx,a));background_path=background?"/sdcard/paper.png":"";
        display_orientation=DISPLAY_ORIENTATION_RIGHT;
        s_orientation=(reader_orientation_t){.automatic=true,.locked=DISPLAY_ORIENTATION_RIGHT,.candidate=2,.since_ms=500};
        auto_turn_active=true;
        s_toc_tab=BOOK_TOC_TAB_BOOKMARKS;s_toc_partial_pending=chapter_scrubber_open=true;
        s_orientation_retry_ms=900;s_checkpoint.frame_ms=900;free_book();
        assert(s_toc_tab==BOOK_TOC_TAB_CHAPTERS&&!s_toc_partial_pending&&!chapter_scrubber_open);
        assert(!auto_turn_active);
        assert(display_orientation==DISPLAY_ORIENTATION_PORTRAIT&&!s_orientation.automatic);
        assert(s_orientation.locked==DISPLAY_ORIENTATION_PORTRAIT&&!s_orientation.candidate&&!s_orientation.since_ms&&!s_orientation_retry_ms);
        assert(!s_checkpoint.frame_ms);
        assert(image_bleed_width==(background?0u:UI_LOCK_WIDTH));
    }
    reset(); assert(open_checked(&ctx,a));
    assert(reader_session_build_layout(&s_reader_session,&s_reader_session.content,(EpdRect){0,0,684,1216},48));
    trace_close=true;
    events[0]=0; free_book(); assert(source_closes==1&&!strcmp(events,"FDLACY"));
    events[0]=0; free_book(); assert(source_closes==1&&!strcmp(events,"FAY"));
    trace_close=false;
    // 启动记录遇 NVS 空间不足：先迁卡书签、再清天气缓存，USB 模式不写卡，非空间错误不触发回收。
    // Under NVS pressure during boot checkpoint: migrate card bookmarks first, then evict weather cache;
    // skip card writes while USB storage is active, and leave non-space errors alone.
    reset(); checkpoint_errors[0]=ESP_ERR_NVS_NOT_ENOUGH_SPACE; checkpoint_error_count=1; bookmark_migrated=2;
    assert(open_checked(&ctx,a));
    assert(checkpoints==2&&bookmark_migrate_calls==1&&!weather_evict_calls);
    reset(); checkpoint_errors[0]=ESP_ERR_NVS_NOT_ENOUGH_SPACE; checkpoint_error_count=1; weather_evict_result=true;
    assert(open_checked(&ctx,a));
    assert(checkpoints==2&&bookmark_migrate_calls==1&&weather_evict_calls==1);
    reset(); usb_active=true; checkpoint_errors[0]=ESP_ERR_NVS_NOT_ENOUGH_SPACE; checkpoint_error_count=1;
    bookmark_migrated=3; weather_evict_result=true;
    assert(open_checked(&ctx,a));
    assert(checkpoints==2&&!bookmark_migrate_calls&&weather_evict_calls==1);
    reset(); checkpoint_errors[0]=checkpoint_errors[1]=checkpoint_errors[2]=ESP_ERR_NVS_NOT_ENOUGH_SPACE;
    checkpoint_error_count=3; bookmark_migrated=1; weather_evict_result=true;
    assert(!open_checked(&ctx,a));
    assert(checkpoints==3&&bookmark_migrate_calls==1&&weather_evict_calls==1&&peak_finishes==1&&!source_opens);
    assert(!strcmp(s_open_error,"启动记录保存失败，请重试"));
    reset(); checkpoint_errors[0]=ESP_FAIL; checkpoint_error_count=1; bookmark_migrated=2; weather_evict_result=true;
    assert(!open_checked(&ctx,a));
    assert(checkpoints==1&&!bookmark_migrate_calls&&!weather_evict_calls&&peak_finishes==1&&!source_opens);
#if MOGO_READER_NIGHT_27
    reset();s_night_enabled=true;
    assert(open_checked(&ctx,a)&&aa_suppressed&&monochrome_guides&&!images_visible&&!hide_images);
    reset();assert(!aa_suppressed);comic=true;
    assert(open_checked(&ctx,a)&&!aa_suppressed&&!monochrome_guides&&images_visible&&!hide_images);
    s_night_enabled=comic=false;
#endif
    reset();puts("PASS: on-demand ordered reclaim, capacity/fragmentation, resource release and system-font restore, open ordering, preflight, both reservations, source failures, pending priority, size/chapter/offset recovery, font size, failed load/skip, orientation reset, NVS checkpoint reclaim and 100 repeated exits");
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path, default=ROOT / 'main/apps/app_book.c')
    parser.add_argument('--controller', type=Path, default=ROOT / 'main/book/reader_open.c')
    args = parser.parse_args()
    source = args.source.read_text()
    functions = [name for name in ('reader_night_active', 'reader_images_hidden')
                 if re.search(r'^static [^\n]+\b' + name + r'\(', source, re.M)]
    functions += ['copy_text', 'clean_filename', 'pending_discard', 'free_book', 'reader_apply_book_layout']
    functions.extend(['reader_open_replace', 'reader_open_describe', 'reader_open_load', 'reader_turn_load',
                      'cancel_auto_resume', 'app_book_request_open', 'app_book_request_open_from_home',
                      'app_book_request_resume', 'open_book_preflight', 'reader_save_after_entry', 'reader_open_commit', 'open_book_impl',
                      'reader_open_keep_covers', 'reader_open_trim_glyphs', 'reader_open_boot_begin',
                      'open_book_attempt', 'show_open_error', 'reader_open_finish_pending', 'reader_open_cancel',
                      'reader_jump_has_text', 'reader_open_reload_anchor', 'reader_open_tick', 'open_book', 'open_requested_book'])
    storage_fake = """
bool book_progress_watch_invalidated(const book_progress_watch_t *w){(void)w;return false;}
uint32_t book_progress_revision(void){return 0;}
esp_err_t book_progress_save(const char *path,const book_progress_t *p){(void)path;(void)p;abort();}
esp_err_t book_progress_save_reopen(const char *path,const book_progress_t *p){(void)path;(void)p;abort();}
esp_err_t book_progress_set_last_path(const char *path){(void)path;abort();}
"""
    code = checkpoint_types() + HARNESS.replace('/* reader_progress_module */', storage_fake +
                           '#define malloc test_malloc\n' + queue_code() + '#undef malloc\n')
    if '#include "reader_open.h"' in source:
        code += '\n#include "reader_open.h"\n'
    start = source.index("typedef enum { BOOK_OPEN_FAILED")
    end = source.index("static reader_open_pending_t s_open_pending;")
    code += source[start:end] + "static reader_open_pending_t s_open_pending;\n"
    for name in ('reader_controller_progress_frame', 'reader_controller_close_document'):
        code += extract(CONTROLLER.read_text(), name)
    for name in functions:
        body = extract(source, name)
        if name == 'open_book_impl':
            body = body.replace('.reserve = reader_progress_reserve', '.reserve = traced_reserve')
        code += body
    # 走书架实际登记的回调，而不是直接调用取消函数。/ Exercise the registered shelf callback rather than calling the helper directly.
    descriptor = source.split('const app_desc_t app_book = {', 1)[1]
    deferred_press = re.search(r'\.on_deferred_press\s*=\s*(\w+)', descriptor)
    assert deferred_press, 'Missing early cancellation for shelf edge contact'
    code += f'static void (*const shelf_deferred_press)(void) = {deferred_press[1]};\n'
    code += CASES
    with tempfile.TemporaryDirectory() as directory:
        folder = Path(directory)
        test, binary = folder / 'open.c', folder / 'open'
        test.write_text(code)
        (folder / 'settings.h').write_text('#pragma once\nint app_settings_book_px(void);\n')
        flags = ['cc', '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                 '-I' + str(folder), '-I' + str(ROOT / 'main/book'), '-I' + str(ROOT / 'main/reader_engine'),
                 '-I' + str(ROOT / 'components/memory_peak/include'),
                 '-I' + str(ROOT / 'main/image'),
                 '-I' + str(ROOT / 'tools/book_source_host_stubs'),
                 '-I' + str(ROOT / 'tools/book_layout_stubs')]
        if 'app_font_suppress_reading_antialias' in source:
            flags += ['-DMOGO_READER_NIGHT_27=1']
        sources = [str(ROOT / 'main/book/reader_session.c'), str(ROOT / 'main/book/reader_turn.c'), str(test)]
        if '#include "reader_open.h"' in source:
            sources.append(str(args.controller))
        subprocess.run(flags + sources + ['-o', str(binary)], check=True)
        subprocess.run([str(binary)], check=True)


if __name__ == '__main__':
    main()
