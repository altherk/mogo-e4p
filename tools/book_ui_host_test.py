"""Compile actual shelf and reader helpers for deterministic timing and failure regressions.

SPDX-FileCopyrightText: 2026 mindreset
SPDX-License-Identifier: Apache-2.0
中文：抽取真实静态助手，避免宿主链接硬件页面依赖。
English: Extract real static helpers without linking hardware page dependencies.
"""
from pathlib import Path
from shelf_cover_test_support import declarations as cover_declarations, implementation as cover_implementation
from reader_progress_test_code import CONTROLLER, checkpoint_types, queue_code
from reader_font_reflow_test_code import FONT_REFLOW, layout_declaration
import re
import platform
import subprocess
import tempfile

source = Path(__file__).resolve().parents[1] / "main/apps/app_book.c"
layout_source = Path(__file__).resolve().parents[1] / "main/book/book_layout.c"

def function(name, path=source):
    text = path.read_text(encoding="utf-8")
    # 注释中的引号/花括号不是 C 语法，保持位置后再匹配函数边界。
    # Quotes/braces in comments are not C syntax; mask comments while preserving positions.
    tokens = r'//[^\n]*|/\*[\s\S]*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\''
    scan = re.sub(tokens, lambda m: ' ' * len(m[0]) if m[0].startswith(('//', '/*')) else m[0], text)
    found = re.search(r"^[A-Za-z_][^\n{;]*\b" + name + r"\([^;{}]*?\)\s*\{", text, re.M)
    assert found, name
    start, at, depth, quote, escape = found.start(), found.end(), 1, None, False
    while depth:
        c = scan[at]
        if quote:
            if escape: escape = False
            elif c == "\\": escape = True
            elif c == quote: quote = None
        elif c in "\"'": quote = c
        elif c == "{": depth += 1
        elif c == "}": depth -= 1
        at += 1
    return text[start:at]

unit = r'''
#define READER_WIDTH 684
#define READER_HEIGHT 1216
#define READER_BAR_TOP 1096
typedef enum { APP_READER_TAP_HORIZONTAL, APP_READER_TAP_VERTICAL, APP_READER_TAP_GRID, APP_READER_TAP_SWIPE } app_reader_tap_mode_t;
typedef enum {
    E0470_TURN_LTR = 0, E0470_TURN_RTL = 1, E0470_TURN_TTB = 2, E0470_TURN_BTT = 3,
    E0470_TURN_TL_BR = 4, E0470_TURN_TR_BL = 5, E0470_TURN_BL_TR = 6, E0470_TURN_BR_TL = 7,
} e0470_turn_dir_t;
typedef enum { UI_GESTURE_SWIPE_L, UI_GESTURE_SWIPE_R, UI_GESTURE_SWIPE_U, UI_GESTURE_SWIPE_D, UI_GESTURE_TAP, UI_GESTURE_CANCEL } ui_gesture_type_t;
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdatomic.h>
#include "ui_text_edit.h"
#include "book_shelf_category_state.h"
#include "book_shelf_model.h"
#include "book_file_path.h"
#include "book_policy.h"
#include "book_font_size.h"
#include "book_search.h"
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_NVS_NOT_FOUND -2
#define ESP_ERR_NVS_NOT_ENOUGH_SPACE 0x1105
#define ESP_ERR_INVALID_STATE 0x103
#define ESP_ERR_NOT_FINISHED 7
#define ESP_ERR_NO_MEM 0x101
typedef struct {uint8_t usage,mods;} ble_pt_event_t;
typedef struct {uint8_t len;uint8_t bytes[16];} ble_pt_frame_t;
typedef struct {ble_pt_frame_t frame;bool pressed;} ble_pt_raw_t;
typedef enum {BLE_PT_ACTION_NONE,BLE_PT_ACTION_PREV,BLE_PT_ACTION_NEXT,BLE_PT_ACTION_BACK,BLE_PT_ACTION_FRONTLIGHT,BLE_PT_ACTION_LOCK,BLE_PT_ACTION_REFRESH,BLE_PT_ACTION_SCREENSHOT,BLE_PT_ACTION_COUNT} ble_pt_action_t;
static ble_pt_event_t test_remote_keys[4];
static ble_pt_raw_t test_remote_raw[4];
static int test_remote_key_count,test_remote_raw_count;
static bool ble_pt_pop_key(ble_pt_event_t *event){if(!test_remote_key_count)return false;*event=test_remote_keys[--test_remote_key_count];return true;}
static bool ble_pt_pop_raw(ble_pt_raw_t *event){if(!test_remote_raw_count)return false;*event=test_remote_raw[--test_remote_raw_count];return true;}
static ble_pt_action_t ble_pt_action_for_frame(const ble_pt_frame_t *frame){
    if(!frame||!frame->len)return BLE_PT_ACTION_NONE;
    return frame->bytes[0]==1?BLE_PT_ACTION_PREV:frame->bytes[0]==2?BLE_PT_ACTION_NEXT:BLE_PT_ACTION_NONE;
}
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
#define ESP_LOGI(...) ((void)0)
#define TD_TIME(src, ...) do { __VA_ARGS__; } while (0)
typedef int esp_err_t;
typedef struct app_desc {int unused;} app_desc_t;
typedef struct {bool touched;} test_touch_t;
typedef struct {
    int leaf;
    bool request_menu,request_return,consumed,user_activity,pressed,released;
    int64_t now_ms,last_input_ms;
    uint8_t *fb;
    const app_desc_t *request_app;
    test_touch_t *touch;
    void *acc;
} app_ctx_t;
typedef enum {APP_REDRAW_PAGE,APP_REDRAW_AREA,APP_REDRAW_NONE,APP_REDRAW_FULL} app_redraw_t;
typedef struct {app_redraw_t redraw; bool accepted;} app_back_result_t;
static app_back_result_t book_edge_back(app_ctx_t *ctx){(void)ctx;return (app_back_result_t){APP_REDRAW_PAGE,true};}
static int app_screenshot_capture(app_ctx_t *ctx){(void)ctx;return 0;}
typedef struct {ui_gesture_type_t type;int x0,y0;} ui_gesture_event_t;
static struct {bool active;} s_dictionary_selection;
typedef struct{bool active;}reader_sweep_t;
static reader_sweep_t s_sweep;
static struct{bool active;} s_sweep_selection;
static bool s_sweep_confirm,s_sweep_moved;
static uint32_t s_sweep_sel_start,s_sweep_sel_end;
static void reader_selection_cancel(void *sel){(void)sel;}
static void reader_sweep_reset(reader_sweep_t *sw){(void)sw;}
static void sweep_disarm(void){s_sweep.active=false;s_sweep_confirm=false;}
static app_redraw_t sweep_cancel_confirm(app_ctx_t *ctx){(void)ctx;s_sweep_confirm=false;return APP_REDRAW_PAGE;}
static app_redraw_t sweep_set_active(app_ctx_t *ctx,bool on){(void)ctx;s_sweep.active=on;return APP_REDRAW_PAGE;}
static void draw_sweep_confirm(uint8_t *fb){(void)fb;}
typedef enum {APP_ANNOTATION_STYLE_HIGHLIGHT=0,APP_ANNOTATION_STYLE_UNDERLINE=1} app_annotation_style_t;
static app_annotation_style_t app_settings_annotation_style(void){return APP_ANNOTATION_STYLE_UNDERLINE;}
static bool app_settings_set_annotation_style(app_annotation_style_t style){(void)style;return true;}
static struct {bool open;} s_dictionary_view;
static int64_t s_dictionary_notice_until;
static void dictionary_cancel(void){s_dictionary_selection.active=false;}
static app_redraw_t dictionary_dismiss(void){dictionary_cancel();return APP_REDRAW_PAGE;}
static void book_layout_enable_selection(bool enabled){(void)enabled;}
typedef struct {int x,y,width,height;} EpdRect;
static EpdRect ui_bar_rect(int i,int count){int width=(508-(count-1)*12)/count;return(EpdRect){40+i*(width+12),1096,width,96};}
static bool ui_rect_hit(EpdRect r,int x,int y){return x>=r.x&&x<r.x+r.width&&y>=r.y&&y<r.y+r.height;}
typedef book_shelf_entry_t shelf_entry_t;
#define BOOK_ROWS 13
#define BOOK_GRID_ROWS 9
#define APP_SHELF_STYLE_NOTEPAD 6
#define UI_NOTEPAD_ROWS 10
#define BOOK_BULK_ROWS 7
#include "book_bookmark_format.h"
#define UI_BTN_H 84
#define UI_GAP 12
#define SHELF_BOOK_LIFT_PX 16
#define SHELF_FURNITURE_BOTTOM 258
#define SHELF_GRID_TOP 152
#define SHELF_ROW_PITCH 294
#define SHELF_ROW_HEIGHT 282
#define SHELF_COVER_HEIGHT 246
#define SHELF_PAGER_Y 1040
#define SHELF_LIST_ROW_HEIGHT 205
#define SHELF_LIST_TOP 152
#define SHELF_LIST_BOUNCE_PX 8
#define SHELF_FAST_COVER_WIDTH 164
#define SHELF_FAST_COVER_HEIGHT SHELF_COVER_HEIGHT
#define APP_SHELF_STYLE_CLEAN 7
static EpdRect ui_row_rect(int i,int count,int y,int height){EpdRect r=ui_bar_rect(i,count);r.y=y;r.height=height;return r;}
static int ui_text_effective_px(int px){return px;}
static int ui_text_fixed_width_px(int px,const char *s){return s?(int)strlen(s)*(px/2):0;}
static int ui_text_fit_px(int px,int w,int h,const char *s){(void)w;(void)h;(void)s;return px;}
// 左右各一枚宽箭头，只翻一页；方向参数 <0 上一页、>0 下一页。/ One wide arrow per side flips one page; direction <0 previous, >0 next.
static EpdRect book_selection_pager_rect(int direction){return direction<0?(EpdRect){36,1020,120,64}:(EpdRect){528,1020,120,64};}
static int book_selection_pager_hit(uint16_t x,uint16_t y){if(ui_rect_hit(book_selection_pager_rect(-1),x,y))return 1;if(ui_rect_hit(book_selection_pager_rect(1),x,y))return 2;return -1;}
static int ui_pager_target(int action,int page,int pages){if(pages<1)return 0;if(action==0)return 0;if(action==1)return page>0?page-1:0;if(action==2)return page+1<pages?page+1:pages-1;return pages-1;}
static char s_query[65],s_search_draft[65],s_batch_message[128];
static char s_initials[17];
static bool s_initials_open;
static uint32_t s_initials_avail;
enum {
    UI_SHELF_INITIALS_NONE = -1,
    UI_SHELF_INITIALS_OTHER = 26,
    UI_SHELF_INITIALS_CLEAR = 27,
    UI_SHELF_INITIALS_BACKSPACE = 28,
    UI_SHELF_INITIALS_KEYBOARD = 29,
    UI_SHELF_INITIALS_CLOSE = 30,
    UI_SHELF_INITIALS_CONTROL_COUNT = 31,
};
static int s_initials_pressed = UI_SHELF_INITIALS_NONE;
static ui_text_edit_t s_search_input;
static void ui_keyboard_begin(ui_text_edit_t *e,bool ascii){(void)e;(void)ascii;}
static void ui_keyboard_end(void){}
static void refresh_search_matches(void);
typedef enum {BATCH_DELETE,BATCH_CLEAR,BATCH_UNSHELF} batch_kind_t;
static bool s_batch_confirm;
static batch_kind_t s_batch_kind;
static int book_chapter_count(void){return 1;}
static size_t book_navigation_count(void){return (size_t)book_chapter_count();}
#define BOOK_TOC_ROWS 9
static size_t book_toc_visible_count(size_t count){return count;}
static void book_toc_warm_page(int page,size_t count){(void)page;(void)count;}
static int book_toc_pages(size_t chapters){return chapters?1+(int)((chapters-1)/BOOK_TOC_ROWS):1;}
static EpdRect book_toc_jump_modal_rect(void){return (EpdRect){44,344,596,560};}
static app_redraw_t toc_request_partial(EpdRect area){(void)area;return APP_REDRAW_AREA;}
static bool toc_unwind_local(void){return false;}
static bool toc_page_step(app_ctx_t *ctx,int delta){
    int next=ctx->leaf+delta;
    if(next<0||next>=book_toc_pages(book_toc_visible_count(book_navigation_count())))return false;
    ctx->leaf=next;
    return true;
}
static int s_filter;
static uint8_t s_shelf_read_state;
static book_shelf_sort_t s_sort_mode;
static int test_shelf_style;
static int app_settings_shelf_style(void){return test_shelf_style;}
static uint8_t app_settings_shelf_sort_mode(void){return (uint8_t)s_sort_mode;}
static void app_settings_set_shelf_sort_mode(uint8_t value){s_sort_mode=value<BOOK_SHELF_SORT_COUNT?(book_shelf_sort_t)value:BOOK_SHELF_SORT_NAME;}
static bool app_settings_shelf_recent_sort(void){return s_sort_mode==BOOK_SHELF_SORT_RECENT;}
static void app_settings_set_shelf_recent_sort(bool value){s_sort_mode=value?BOOK_SHELF_SORT_RECENT:BOOK_SHELF_SORT_NAME;}
typedef int nvs_handle_t;
#define NVS_READONLY 0
#define NVS_READWRITE 1
#define SHELF_HIDDEN_NS "rp_shelf"
typedef struct {char key[11],path[BOOK_STORE_PATH_MAX];} test_hidden_t;
static test_hidden_t test_hidden[16];
static int test_hidden_count,test_hidden_error,test_hidden_open_error,test_hidden_commit_error;
static bool test_flash_blocked,test_flash_held;
static bool epd_flash_begin(void){assert(!test_flash_held);return test_flash_held=!test_flash_blocked;}
static void epd_flash_end(void){assert(test_flash_held);test_flash_held=false;}
static char test_favorite_key[11];
static int nvs_open(const char* ns,int mode,nvs_handle_t* out){
    *out=!strcmp(ns,SHELF_HIDDEN_NS)?2:1;
    if(*out==2&&mode==NVS_READWRITE){assert(test_flash_held);return test_hidden_open_error;}
    return ESP_OK;
}
static void nvs_close(nvs_handle_t h){(void)h;}
static int nvs_get_u8(nvs_handle_t h,const char* key,uint8_t* out){if(h==1&&!strcmp(key,test_favorite_key)){*out=1;return ESP_OK;}return ESP_ERR_NVS_NOT_FOUND;}
static int test_favorite_set_error;
static int nvs_set_u8(nvs_handle_t h,const char* key,uint8_t value){
    assert(h==1);if(test_favorite_set_error)return test_favorite_set_error;
    if(value==1)test_favorite_key[0]=1;else if(!strcmp(key,test_favorite_key))test_favorite_key[0]=0;
    return ESP_OK;
}
static int nvs_get_str(nvs_handle_t h,const char* key,char* out,size_t* len){
    assert(h==2);
    for(int i=0;i<test_hidden_count;i++)if(!strcmp(key,test_hidden[i].key)){
        assert(*len>strlen(test_hidden[i].path));strcpy(out,test_hidden[i].path);*len=strlen(out)+1;return ESP_OK;
    }
    return ESP_ERR_NVS_NOT_FOUND;
}
static int nvs_set_str(nvs_handle_t h,const char* key,const char* path){
    assert(h==2);if(test_hidden_error)return test_hidden_error;
    int i;for(i=0;i<test_hidden_count;i++)if(!strcmp(key,test_hidden[i].key))break;
    if(i==test_hidden_count){assert(i<16);++test_hidden_count;}
    strcpy(test_hidden[i].key,key);strcpy(test_hidden[i].path,path);return ESP_OK;
}
static int nvs_erase_key(nvs_handle_t h,const char* key){
    assert(h==2);if(test_hidden_error)return test_hidden_error;
    for(int i=0;i<test_hidden_count;i++)if(!strcmp(key,test_hidden[i].key)){
        test_hidden[i]=test_hidden[--test_hidden_count];return ESP_OK;
    }
    return ESP_ERR_NVS_NOT_FOUND;
}
static int nvs_commit(nvs_handle_t h){assert(h==1||h==2);if(h==2){assert(test_flash_held);return test_hidden_commit_error;}return ESP_OK;}
static char test_shelf_stage[32];
static int test_shelf_error;
static void test_shelf_log(const char* tag,const char* fmt,const char* stage,const char* medium,int error){
    assert(!strcmp(tag,"book_shelf")&&strstr(fmt,"[DIAG/SHELF]")&&(!strcmp(medium,"sd")||!strcmp(medium,"flash")));
    snprintf(test_shelf_stage,sizeof(test_shelf_stage),"%s",stage);test_shelf_error=error;
}
#define ESP_LOGW test_shelf_log
static shelf_entry_t* s_shelf;
static size_t s_shelf_capacity;
static int s_count,s_visible_count;
static char s_message[128],s_shelf_warning[128],s_storage[128],s_open_error[128];
static bool test_oom,test_degraded;
static bool pico_boot_asset_allowed(const char *path){(void)path;return true;}
static void ui_header_bg_sync(void){}
static unsigned s_store_revision;
typedef struct {char path[288];bool is_flash;} book_store_root_t;
typedef struct {uint32_t file_size;uint16_t chapter;uint32_t byte_off;uint8_t px,pct;uint32_t last_open_s;bool has_position;uint8_t position[60];} book_progress_t;
typedef bool (*book_progress_visit_fn)(const char*,const book_progress_t*,void*);
typedef struct {char path[BOOK_STORE_PATH_MAX];book_progress_t value;} test_progress_t;
static test_progress_t test_progress[8];
static int test_progress_count, test_progress_list_limit=-1;
static unsigned test_progress_reads, test_history_walks;
static char test_recent_path[BOOK_STORE_PATH_MAX];
static void book_progress_bump(void);
static esp_err_t book_progress_list(book_progress_visit_fn visit,void* ctx){
    ++test_history_walks;
    for(int i=0;i<test_progress_count;i++){
        if(i==test_progress_list_limit)return ESP_FAIL;
        if(!visit(test_progress[i].path,&test_progress[i].value,ctx))break;
    }
    return ESP_OK;
}
typedef struct book_progress_watch {char path[288];atomic_bool invalidated;struct book_progress_watch* next;} book_progress_watch_t;
static book_progress_watch_t* test_watches;
static book_progress_watch_t* book_progress_watch_create(const char* path){book_progress_watch_t* w=calloc(1,sizeof(*w));assert(w);strcpy(w->path,path);atomic_init(&w->invalidated,false);w->next=test_watches;test_watches=w;return w;}
static bool book_progress_watch_invalidated(const book_progress_watch_t* w){return atomic_load(&w->invalidated);}
static void book_progress_watch_destroy(book_progress_watch_t* w){book_progress_watch_t** p=&test_watches;while(*p!=w)p=&(*p)->next;*p=w->next;free(w);}
#define BOOK_STORE_ROOT_MAX 3
static book_store_root_t test_roots[BOOK_STORE_ROOT_MAX];
static const char *app_settings_books_dir(void){return test_roots[0].path;}
static int test_root_count=1;
void* heap_caps_realloc(void* p,size_t n,int caps){(void)caps;return test_oom?NULL:realloc(p,n);}
static void* heap_caps_malloc(size_t n,int caps){(void)caps;return malloc(n);}
void* heap_caps_calloc(size_t count,size_t n,int caps){(void)caps;return test_oom?NULL:calloc(count,n);}
static bool book_store_roots_degraded(void){return test_degraded;}
static uint64_t book_store_free_bytes(const book_store_root_t* root){(void)root;return 1000000;}
static int book_store_roots(book_store_root_t out[BOOK_STORE_ROOT_MAX],int* n){*n=test_root_count;memcpy(out,test_roots,sizeof(test_roots));return 0;}
static bool book_progress_load(const char* p,uint32_t n,book_progress_t* out){
    ++test_progress_reads;
    for(int i=0;i<test_progress_count;i++)if(!strcmp(p,test_progress[i].path)&&n==test_progress[i].value.file_size){*out=test_progress[i].value;return true;}
    *out=(book_progress_t){0};return false;
}
static bool book_progress_load_handle(uintptr_t h,const char* p,uint32_t n,book_progress_t* out){assert(h==1);return book_progress_load(p,n,out);}
static bool book_progress_last_path(char* out,size_t cap){if(!test_recent_path[0])return false;snprintf(out,cap,"%s",test_recent_path);return true;}
static bool book_metadata_supported(const char *path){const char *ext=strrchr(path,'.');return ext&&(!strcasecmp(ext,".epub")||!strcasecmp(ext,".mobi")||!strcasecmp(ext,".azw3"));}
static unsigned author_reads, author_cache_reads;
static int book_metadata_read(const char* path,char* title,size_t tcap,char* author,size_t acap){++author_reads;snprintf(title,tcap,"%s",strstr(path,"placeholder")?"《示例》作者：书名署名":"原书名");snprintf(author,acap,"%s",strstr(path,"placeholder")?" 未知 ":"作者");return ESP_OK;}
static int book_metadata_cached(const char* path,char* title,size_t tcap,char* author,size_t acap){++author_cache_reads;if(strstr(path,"cold"))return ESP_FAIL;return book_metadata_read(path,title,tcap,author,acap);}
static bool book_title_get(const char* path,char* out,size_t cap){(void)path;(void)out;(void)cap;return false;}
static void book_title_clean_import(char* title){(void)title;}
static bool book_title_from_path(const char* path,char* out,size_t cap){const char* name=strrchr(path,'/');name=name?name+1:path;size_t n=strlen(name);const char* dot=strrchr(name,'.');if(dot)n=(size_t)(dot-name);if(n>=cap)n=cap-1;memcpy(out,name,n);out[n]=0;return n>0;}
typedef book_shelf_retry_t delete_retry_t;
static delete_retry_t* s_delete_retries;
static char test_last_path[288];
static reader_checkpoint_t s_checkpoint;
static char s_requested_open[288];
static bool s_requested_open_home,s_requested_resume,s_reader_return_home;
static int64_t s_resume_next_ms,s_resume_deadline_ms;
static int test_open_calls;
static char* s_text;
enum { MARGIN_LEFT, MARGIN_RIGHT, MARGIN_TOP, MARGIN_BOTTOM, MARGIN_COUNT };
static int s_px=48,s_margin[MARGIN_COUNT]={36,36,0,0},s_line_spacing=130;
static bool s_book_fonts_applied,s_fonts_reload_pending;
static bool app_settings_book_fonts(void){return false;}
static void app_settings_set_book_fonts(bool on){(void)on;}
static const char *app_settings_book_background_path(void){return "";}
static void book_set_embedded_fonts(bool enabled){(void)enabled;}
#define BOOK_KIND_EPUB 1
static int book_kind(void){return 0;}
static bool load_chapter(app_ctx_t *ctx,size_t chapter,size_t offset,bool last_page){
    (void)ctx;(void)chapter;(void)offset;(void)last_page;return true;
}
static size_t s_jump_offset=SIZE_MAX,s_jump_page;
static int test_save_error,test_last_error,test_save_calls,test_last_calls;
static book_progress_t test_saved_progress;
static bool test_usb_active;
static bool usb_storage_active(void){return test_usb_active;}
static size_t book_layout_page_count(void){return 3;}
static bool test_hidden_page,test_map_slice,test_can_capture,test_legacy_coordinates;
static bool book_layout_slice_has_legacy_coordinates(void){return test_legacy_coordinates;}
static unsigned native_captures,slice_maps,checkpoint_invalidations;
static bool book_layout_page_is_hidden_image(size_t page){(void)page;return test_hidden_page;}
static bool book_layout_native_position(size_t offset,uint16_t chapter,uint8_t (*out)[60]){
    ++native_captures;
    if(!test_can_capture)return false;
    (*out)[0]=(uint8_t)chapter;(*out)[1]=(uint8_t)(offset/100);return true;
}
static bool book_layout_slice_legacy_offset(size_t offset,uint32_t *out){
    ++slice_maps;
    if(!test_map_slice)return false;
    *out=(uint32_t)offset+45000;return true;
}
static size_t book_layout_page_start_offset(size_t page){return page*100;}
static unsigned percent(size_t page){return (unsigned)page*20;}
static int book_progress_save(const char* p,const book_progress_t* value){
    (void)p;test_save_calls++;book_progress_bump();
    if(!test_save_error)test_saved_progress=*value;
    return test_save_error;
}
static int test_reopen_checks;
static int book_progress_save_reopen(const char* p,const book_progress_t* value){
    ++test_reopen_checks;return book_progress_save(p,value);
}
static int book_progress_set_last_path(const char* p){test_last_calls++;if(!test_last_error)snprintf(test_last_path,sizeof(test_last_path),"%s",p);book_progress_bump();return test_last_error;}
static void save_progress(void);
static void reader_persist_book_layout(void){}
static int test_excerpt_flush_calls;
static bool book_excerpt_flush(const char *path){assert(path&&*path);++test_excerpt_flush_calls;return true;}
static void track_ticket_stats(app_ctx_t *ctx){(void)ctx;}
static void invalidate_prep(void){++checkpoint_invalidations;}
static void invalidate_covers(void){}
static shelf_entry_t s_managed;
static bool s_delete_confirm,s_file_removed,s_clear_confirm;
static char s_manage_message[128];
typedef enum {SHELF,SETTINGS,READING,TOC,MANAGE,BULK,SEARCH,EDIT,CATEGORIES,HIGHLIGHT_NOTE,PRESET_RENAME,DICT_EDIT,OPENING} book_view_t;
static book_view_t s_view,s_search_parent;
static bool s_shelf_selecting;
static char s_cache_library[40]="builtin";
static struct {char query[65];bool review;int page;} s_category_ui;
static unsigned test_category_entries;
static void category_begin(app_ctx_t *ctx,bool picker,bool bulk){(void)ctx;(void)bulk;assert(picker);++test_category_entries;s_view=CATEGORIES;}
static void category_reset(void){}
static app_redraw_t category_back(app_ctx_t *ctx){(void)ctx;s_view=SHELF;return APP_REDRAW_PAGE;}
static int category_extra_state(const char *old,const char *next,uint32_t size){(void)old;(void)next;(void)size;return ESP_OK;}
static bool book_category_pending(const char *root){(void)root;return false;}
static bool category_storage_ready(void){return true;}
static void pending_drop_invalidated(void);
static int book_category_recover(const char *root,int (*extra)(const char*,const char*,uint32_t)){(void)root;(void)extra;return ESP_OK;}
static bool test_draw_locked,test_system_face=true;
static void lock_draw(void){assert(!test_draw_locked);test_draw_locked=true;}
static void unlock_draw(void){assert(test_draw_locked);test_draw_locked=false;}
static bool app_font_activate_system(void){assert(test_draw_locked);test_system_face=true;return true;}
static bool app_font_activate_reading(void){assert(test_draw_locked);test_system_face=false;return true;}
static bool s_toc_jump_open,s_toc_jump_drag;
static int s_toc_jump_percent,s_toc_jump_shown;
enum {TOC_JUMP_REFRESH_DIFF};
static app_redraw_t toc_jump_feedback(app_ctx_t *ctx,uint8_t mode){
    assert(ctx&&mode==TOC_JUMP_REFRESH_DIFF&&s_toc_jump_shown==s_toc_jump_percent);
    return APP_REDRAW_AREA;
}
static void reader_chapter_scrubber_reset(void){}
static void toc_jump_update_preview(void){}
typedef enum {READER_PANEL_NONE,READER_PANEL_TOOLS,READER_PANEL_NOTE,READER_PANEL_BACKGROUND,READER_PANEL_TYPOGRAPHY_PRESETS} reader_panel_t;
static void ui_reader_bg_sheet_close(void){}
static void reader_presets_reset_state(bool clear_cache){(void)clear_cache;}
static reader_panel_t s_reader_panel;
static int s_reader_slider=-1;
static bool s_reader_tools_toggle;
static int s_reader_preview_px,s_reader_preview_margin[MARGIN_COUNT],s_reader_preview_line,s_reader_preview_para,s_reader_preview_tracking;
static bool s_requested_manage;
static int s_presented_view;
static uint8_t* s_editor_cover;
static void editor_start(void){}
static app_redraw_t editor_save(app_ctx_t* ctx){(void)ctx;return APP_REDRAW_PAGE;}
static void editor_backspace(void){}
static app_redraw_t editor_paint(app_ctx_t* ctx,bool field){(void)ctx;(void)field;return APP_REDRAW_AREA;}
static int test_nav_target=-1;
static void ui_nav_request(app_ctx_t* ctx,int tab){(void)ctx;test_nav_target=tab;}
static void app_files_request_folder(int folder){(void)folder;}
#define UI_KEY_1 1
#define UI_KEY_2 2
#define UI_KEY_3 3
static int s_pressed_control;
static bool s_shelf_feedback_pending,s_shelf_page_pending,s_cover_batch_present_pending;
static bool s_scan_pending,s_toolbar;
static int s_mode,test_cover_prepares,test_shelf_renders;
static EpdRect s_area;
#define MODE_GL16 1
static void prepare_covers(app_ctx_t *ctx){(void)ctx;++test_cover_prepares;}
static void render(app_ctx_t *ctx,uint8_t *fb){(void)ctx;(void)fb;++test_shelf_renders;}
static bool s_resume_pending,s_reader_cleanup,s_shake_enabled,s_reader_entry_full;
typedef void *sc7a20h_handle_t;
static bool test_sensor_powered,test_sensor_sleep_fail;
static struct { bool sensor_on,cfg_pending; int64_t touch_ms; book_shake_gate_t gate; } s_motion;
static void board_sensor_sleep(void *acc){assert(acc);if(!test_sensor_sleep_fail)test_sensor_powered=false;}
static bool sc7a20h_powered(void *acc){return acc&&test_sensor_powered;}
static bool test_reader_statusbar=true,test_hold_refresh,test_hide_images,test_power_turn;
static bool s_shelf_key_mode,s_shelf_key_paint_pending,s_shelf_key_pressed;
static int s_shelf_key_delta;
#define UI_PAGER_PREVIOUS 0
#define UI_PAGER_NEXT 1
static EpdRect ui_pager_rect(int which){return (EpdRect){which==UI_PAGER_PREVIOUS?36:548,1000,100,72};}
static bool test_images_visible=true;
static int test_reflow_failures,test_reflows,test_image_preparations;
static EpdRect test_reflow_rect;
static size_t s_text_len=4;
static void release_page_images(void){}
static char s_reader_notice[96];static int64_t s_reader_notice_until;
static bool s_landscape_notice_open, s_landscape_notice_mute;
static app_redraw_t reader_landscape_notice_dismiss(app_ctx_t *ctx, bool confirm){
    (void)ctx; (void)confirm; s_landscape_notice_open = s_landscape_notice_mute = false; return APP_REDRAW_PAGE;
}
static int64_t test_clock_us=1000000;
static int64_t esp_timer_get_time(void){return test_clock_us;}
static void prepare_inline_image(void){test_image_preparations++;}
#undef reader_session_build_layout
#define reader_session_build_layout(session,chapter,rect,px) ((void)(session),test_build_chapter(s_text,s_text_len,rect,px))
static bool test_build_chapter(const char* text,size_t len,EpdRect rect,int px){
    (void)text;(void)len;(void)px;assert(test_draw_locked);test_reflows++;test_reflow_rect=rect;
    if(test_reflow_failures){--test_reflow_failures;return false;}return true;
}
static size_t book_layout_page_for_offset(size_t off){return off/100;}
static bool app_settings_reader_power_turn(void){return test_power_turn;}
static void app_settings_set_reader_power_turn(bool on){test_power_turn=on;}
static bool test_shake_turn;
static bool app_settings_reader_shake_turn(void){return test_shake_turn;}
static void app_settings_set_reader_shake_turn(bool on){test_shake_turn=on;}
static void app_settings_set_reader_statusbar(bool on){test_reader_statusbar=on;}
static void app_settings_set_reader_hold_refresh(bool on){test_hold_refresh=on;}
static void app_settings_set_reader_hide_images(bool on){test_hide_images=on;}
static bool s_reader_footer_pending,s_reader_footer_strong,s_reader_image_refresh_pending,s_water_turn_pending;
static int s_turns;
static bool s_bookmark_edit,s_bookmark_delete_confirm,s_bookmark_delete_error;
static bool fail_selection_alloc;
static void *selection_alloc(size_t n,size_t size){return fail_selection_alloc?NULL:calloc(n,size);}
static uint8_t *s_bookmark_selection_bits;
static size_t s_bookmark_selection_bytes;
static int64_t s_stats_activity_ms;
static int s_du_count;
static int64_t s_size_settle_ms,s_poll_ms;
static void reader_prefetch_release(void){}
static void ensure_prep(void){}
static int app_settings_book_px(void){return 48;}
static int test_saved_margin[MARGIN_COUNT]={36,36,0,0};
static int app_settings_book_margin_left(void){return test_saved_margin[MARGIN_LEFT];}
static int app_settings_book_margin_right(void){return test_saved_margin[MARGIN_RIGHT];}
static int app_settings_book_margin_top(void){return test_saved_margin[MARGIN_TOP];}
static int app_settings_book_margin_bottom(void){return test_saved_margin[MARGIN_BOTTOM];}
static void app_settings_set_book_px(uint8_t px){assert(px==48);}
static void app_settings_set_book_margin_left(uint8_t margin){test_saved_margin[MARGIN_LEFT]=margin;}
static void app_settings_set_book_margin_right(uint8_t margin){test_saved_margin[MARGIN_RIGHT]=margin;}
static void app_settings_set_book_margin_top(uint8_t margin){test_saved_margin[MARGIN_TOP]=margin;}
static void app_settings_set_book_margin_bottom(uint8_t margin){test_saved_margin[MARGIN_BOTTOM]=margin;}
static void app_settings_set_book_line_spacing(uint8_t line){assert(line==130);}
static void app_settings_set_book_paragraph_spacing(uint8_t para){assert(para==50);}
static app_redraw_t apply_reader_typography(app_ctx_t* ctx,int tracking){(void)ctx;(void)tracking;return APP_REDRAW_NONE;}
static int app_settings_book_line_spacing(void){return 130;}
static int app_settings_book_paragraph_spacing(void){return 50;}
static void reader_indent_hold_cancel(void){}
#define APP_BOOK_PARAGRAPH_COUNT 11
#define APP_BOOK_TRACK_MIN (-15)
#define APP_BOOK_TRACK_COUNT 31
static uint8_t app_settings_book_paragraph_value(uint8_t level){static const uint8_t v[APP_BOOK_PARAGRAPH_COUNT]={0,5,10,15,20,25,30,40,50,75,100};return v[level<APP_BOOK_PARAGRAPH_COUNT?level:APP_BOOK_PARAGRAPH_COUNT-1];}
static uint8_t app_settings_book_paragraph_level(uint8_t percent){uint8_t best=0;unsigned distance=255;for(uint8_t i=0;i<APP_BOOK_PARAGRAPH_COUNT;++i){int d=(int)app_settings_book_paragraph_value(i)-(int)percent;unsigned a=(unsigned)(d<0?-d:d);if(a<distance){distance=a;best=i;}}return best;}
static int app_settings_book_tracking(void){return 15;}
static int app_settings_book_indent(void){return 2;}
static int app_settings_book_indent_adjust(void){return 0;}
static int app_settings_book_reading_line(void){return 0;}
#include "book_reading_line.h"
static book_guide_t app_settings_guide_levels(void){return (book_guide_t)BOOK_GUIDE_DEFAULT;}
static void book_layout_set_guide_levels(book_guide_t levels){(void)levels;}
static bool app_settings_book_reading_line_follow_text(void){return false;}
static int app_settings_book_reading_line_offset(void){return 0;}
static bool app_settings_reader_statusbar(void){return test_reader_statusbar;}
static int s_chrome_height[2]={80,57};
static bool s_chrome_visible[2]={true,true};
static bool s_reader_progress_bar=true;
static bool app_settings_reader_progress_bar(void){return true;}
static uint8_t app_settings_reader_chrome_height(unsigned bar){return bar?57:80;}
static bool app_settings_reader_chrome_visible(unsigned bar){return bar < 2 ? s_chrome_visible[bar] : true;}
static bool app_settings_reader_hold_refresh(void){return test_hold_refresh;}
static bool app_settings_reader_hide_images(void){return test_hide_images;}
static bool reader_night_hides_images(void){return false;}
static void book_layout_set_spacing(int line,int para){(void)line;(void)para;}
static void book_layout_set_typography(int tracking){(void)tracking;}
static void book_layout_set_first_line_indent(unsigned em){(void)em;}
static void book_layout_set_first_line_indent_adjust(int px){(void)px;}
static void book_layout_set_reading_line(int style){(void)style;}
static void book_layout_set_reading_line_follow_text(bool on){(void)on;}
static void book_layout_set_reading_line_offset(int offset){(void)offset;}
static void book_layout_set_images_visible(bool visible){test_images_visible=visible;}
static bool test_layout_text_ink;
static bool app_settings_book_text_ink(void){return true;}
static void book_layout_set_text_ink(bool enabled){test_layout_text_ink=enabled;}
static bool test_book_styles=true,test_layout_book_styles=true;
static bool app_settings_book_styles(void){return test_book_styles;}
static bool app_settings_set_book_styles(bool enabled){test_book_styles=enabled;return true;}
static void book_layout_set_book_styles(bool enabled){test_layout_book_styles=enabled;}
static bool test_book_vertical;
static bool app_settings_book_vertical(void){return test_book_vertical;}
static void app_settings_set_book_vertical(bool on){test_book_vertical=on;}
static void book_layout_set_image_bleed_width(int screen_width){(void)screen_width;}
static void book_layout_set_right_slack(int px){(void)px;}
static void book_layout_set_vertical(bool vertical){test_book_vertical=vertical;}
static bool app_settings_book_shake(void){return false;}
static void board_sd_start_probe(void){}
typedef struct {bool present,mounted;char identity[40];} board_sd_info_t;
static int test_sd_err;
static int board_sd_get_info(board_sd_info_t* out){*out=(board_sd_info_t){0};return test_sd_err;}
static bool s_shelf_cache_valid,s_cache_sd_present,s_cache_sd_mounted;
static uint8_t s_cache_shelf_style;
static int test_open_dirs,test_nav_depth;
static bool app_poll_main_navigation(app_ctx_t *ctx){
    if(test_nav_depth && test_open_dirs>=test_nav_depth){ctx->request_app=(const app_desc_t*)1;return true;}
    return false;
}
static void ui_reader_background_release(void){}
static void *s_backgrounds;static int s_background_count;
static void vTaskDelete(void* p){(void)p;}
static void vSemaphoreDelete(void* p){(void)p;}
static int test_turn_direction;
bool app_book_reader_body_visible(void);
static app_redraw_t reader_jump_chapter(app_ctx_t *ctx,int dir){(void)ctx;(void)dir;assert(0);return APP_REDRAW_NONE;}
static void reader_auto_turn_stop(void){}
static app_redraw_t turn_page(app_ctx_t* ctx,int dir){(void)ctx;test_turn_direction=dir;return APP_REDRAW_NONE;}
static app_redraw_t paint_catalog_page(app_ctx_t* ctx){(void)ctx;return APP_REDRAW_AREA;}
static int test_delete_error,test_forget_error,test_notify_count,test_delete_calls;
static bool test_removed,test_mixed;
static int book_store_delete(const char* path,bool* removed){(void)path;test_delete_calls++;*removed=test_removed;return test_mixed ? (strstr(path,"book001") ? -1 : 0) : test_delete_error;}
static int book_progress_forget(const char* path){for(book_progress_watch_t* w=test_watches;w;w=w->next)if(!strcmp(w->path,path))atomic_store(&w->invalidated,true);book_progress_bump();return test_forget_error;}
static void book_store_notify_changed(void){test_notify_count++;}
static unsigned book_store_revision(void){return (unsigned)test_notify_count;}
// 上游 rc93 的 scan_shelf/shelf_hidden_save 引用进度代次与拼贴失效；桩保持纯本地。
// rc93's scan_shelf/shelf_hidden_save use the progress generation and collage invalidation;
// stub them locally.
static uint32_t s_progress_revision=UINT32_MAX;
// 真机由进度写入递增；测试里进度表被直接改写，用条目内容哈希做代次，保持 refresh 的
// 「代次未变就早退」语义可被测到。
// On device the counter advances on progress writes; the test rewrites the table in place,
// so a content hash keeps the "unchanged generation short-circuits refresh" semantics testable.
static uint32_t s_progress_bumps;
static void book_progress_bump(void){++s_progress_bumps;}
static uint32_t book_progress_revision(void){return s_progress_bumps;}
static void book_lock_collage_invalidate(void){}
SHELF_CONTEXT_DECLARATIONS
book_shelf_cache_t *book_shelf_cache_open(const char *identity){(void)identity;return NULL;}
bool book_shelf_cache_lookup(const book_shelf_cache_t *cache,const char *path,uint32_t size,int64_t modified,char *name,size_t name_cap,char *author,size_t author_cap){(void)cache;(void)path;(void)size;(void)modified;(void)name;(void)name_cap;(void)author;(void)author_cap;return false;}
void book_shelf_cache_close(book_shelf_cache_t *cache){(void)cache;}
static void free_book(void){s_text=NULL;s_path[0]=0;}
static void refresh_cached_progress(app_ctx_t* ctx);
static void return_to_cached_shelf(app_ctx_t* ctx){(void)ctx;}
static bool test_open_fail;
enum { BOOK_OPEN_FAILED, BOOK_OPEN_READY };
static void reader_open_finish_pending(app_ctx_t *ctx,bool ready){(void)ctx;(void)ready;}
static app_redraw_t reader_open_cancel(app_ctx_t *ctx){(void)ctx;s_view=SHELF;return APP_REDRAW_PAGE;}
static int open_book_attempt(app_ctx_t* ctx,const char* path,bool return_home,bool *retry){
    *retry=false;(void)ctx;assert(path[0]);test_open_calls++;
    if(test_open_fail){snprintf(s_message,sizeof(s_message),"启动记录保存失败，请重试");return false;}
    s_view=READING;s_reader_return_home=return_home;return BOOK_OPEN_READY;
}
static char test_wrapped[512];
#define UI_PX_CAPTION 28
#define UI_MARGIN 40
#define UI_LOCK_WIDTH 684
#define UI_LOCK_HEIGHT 1216
#define READER_FOOTER_PROGRESS_SPACE 19
#define APP_READER_FOOTER_HEIGHT_DEFAULT 57
#define APP_READER_CHROME_HEIGHT_STEP 8
#define READER_EDGE_PROGRESS_SPACE 12
#define UI_BAR_TOP 1096
#define UI_BAR_H 96
#define UI_BAR_MARGIN 24
#define BOOK_MARGIN_MIN 0
#define BOOK_MARGIN_MAX 96
#define BOOK_MARGIN_V_MAX 138
#define BOOK_MARGIN_STEP 6
#define BOOK_MARGIN_CHOICES 17
#define BOOK_MARGIN_V_CHOICES 24
#define BOOK_PX_MIN 18
#define BOOK_PX_MAX 90
#define EPD_DRAW_ALIGN_LEFT 0
#define EPD_DRAW_ALIGN_CENTER 1
#define UI_GRAY_WHITE 255
#define UI_GRAY_BLACK 0
static unsigned test_modal_labels;
static bool test_modal_inverted;
static void ui_fill_round_rect(uint8_t *fb,EpdRect r,int radius,int gray){(void)fb;(void)r;(void)radius;(void)gray;}
static void ui_draw_control_frame(uint8_t *fb,EpdRect r,int radius,int gray){(void)fb;(void)r;(void)radius;(void)gray;}
static void ui_text_box(uint8_t *fb,EpdRect r,int px,const char *str,int align,bool inverted){
    (void)fb;
    assert(r.x>=0&&r.x+r.width<=UI_LOCK_WIDTH&&r.y>=0&&r.y+r.height<=UI_LOCK_HEIGHT);
    assert(px>=32&&align==EPD_DRAW_ALIGN_CENTER&&str[0]);
    ++test_modal_labels;test_modal_inverted=inverted;
}
static int ui_content_width(void){return 604;}
static int ttf_text_width_px(int px,const char* text){int width=0;for(;*text;text++)if(((unsigned char)*text&0xc0)!=0x80)width+=px;return width;}
static void ui_text(uint8_t* fb,int x,int y,int px,const char* text,int align,bool inv){(void)fb;(void)x;(void)y;(void)px;(void)align;(void)inv;assert(strlen(test_wrapped)+strlen(text)<sizeof(test_wrapped));strcat(test_wrapped,text);}
'''
for header in ("book_shelf_scan.h", "book_shelf_manage.h"):
    declarations = (source.parents[1] / "book" / header).read_text()
    declarations = '\n'.join(line for line in declarations.splitlines()
                             if not line.startswith(("#include", "#pragma")))
    unit = unit.replace("static shelf_entry_t* s_shelf;", declarations + "\nstatic shelf_entry_t* s_shelf;", 1)
settings=(source.parents[1]/'settings/settings.h').read_text()
enum=settings[settings.index('typedef enum {\n    APP_READER_KEY_PREV'):settings.index('} app_reader_key_action_t;')+len('} app_reader_key_action_t;')]
input_header=(source.parents[1]/'book/book_reader_input.h').read_text()
input_header='\n'.join(line for line in input_header.splitlines() if not line.startswith(('#include','#pragma')))
unit+=enum+'\n'+input_header+r'''
static app_reader_key_action_t test_keys[3]={APP_READER_KEY_PREV,APP_READER_KEY_TOOLS,APP_READER_KEY_NEXT};
static app_reader_key_action_t test_hold_action=APP_READER_KEY_REFRESH;
static unsigned touch_toggles;
static app_redraw_t reader_toggle_touch(app_ctx_t *ctx){(void)ctx;++touch_toggles;return APP_REDRAW_PAGE;}
static app_reader_key_action_t app_settings_reader_hold_action(void){return test_hold_action;}
static app_reader_key_action_t app_settings_reader_key_action(unsigned key){return test_keys[key];}
static bool test_frontlight_on,test_frontlight_ready=true;
static int test_frontlight_applies;
static bool frontlight_ready(void){return test_frontlight_ready;}
static bool app_settings_frontlight_on(void){return test_frontlight_on;}
static void app_settings_set_frontlight_on(bool on){test_frontlight_on=on;}
static uint8_t app_settings_frontlight_brightness(void){return 40;}
static uint8_t app_settings_frontlight_cct(void){return 50;}
static esp_err_t frontlight_apply(bool on,uint8_t brightness,uint8_t cct){(void)brightness;(void)cct;test_frontlight_on=on;++test_frontlight_applies;return 0;}
static bool app_settings_main_fast_refresh(void){return false;}
// 题头预留区 stub：提取的排版函数会调用，宿主不验证题头像素。
// Chapter-heading stubs: extracted layout functions call them; the host build
// does not verify heading pixels.
'''
unit += r"""
static book_shelf_categories_t s_shelf_categories;
static book_shelf_categories_t s_scan_categories;
static unsigned s_collection_backup_revision;
static bool shelf_collection_load(bool retry){(void)retry;return true;}
static bool shelf_collection_sync(bool complete){(void)complete;return true;}
static void scan_shelf(app_ctx_t *ctx);
static void rescan_shelf(app_ctx_t *ctx){scan_shelf(ctx);}
static bool legacy_category_recover(void){return true;}
bool book_cover_jobs_quiesce(unsigned timeout_ms){assert(timeout_ms==250||timeout_ms==2000);return true;}
"""
unit += "static bool reader_orientation_portrait(void){return false;}\nstatic bool reader_orientation_sync(void){return false;}\n"
unit += "static bool reader_sync_font_layout(bool force);\n"
assert "if (!keep_dictionary) dictionary_cancel();" in function("set_reader_view_ex")
assert "set_reader_view_ex(DICT_EDIT, true);" in function("dict_edit_begin")
assert "set_reader_view_ex(s_text ? READING : SHELF, true);" in function("dict_edit_action")
unit += function("set_reader_view_ex") + "\n"
unit += function("set_reader_view") + "\n"
unit += function("ble_pt_action_for_usage", source.parents[2] / "components/ble_page_turner/src/ble_page_turner.c") + "\n"
unit += f'\n#include "{source.parents[1] / "book/reader_reflow.h"}"\n'
unit += "static const reader_reflow_t *reader_reflow_context(void);\n"
from book_shelf_test_code import shelf_hooks, sd_dir_fixture, service_hooks, service_unhooks, shelf_checks
unit += shelf_hooks
unit += "\nbool book_shelf_hidden_read(nvs_handle_t, const char *);\n"
notepad = source.parents[1] / "ui/ui_shelf_notepad.c"
unit += f'#include "{source.parents[1] / "assets/shelf_notepad_roll.h"}"\n'
unit += "enum { PAPER_X" + notepad.read_text().split("enum { PAPER_X", 1)[1].split(";", 1)[0] + ";\n"
unit += function("ui_notepad_row", notepad)
unit += queue_code()
# 编译真实设备提交分支；输入页和坐标映射用确定性替身。/ Compile the device save branch with deterministic page/map fakes.
unit += "\n#define ESP_PLATFORM 1\n"
for name in ("commit_progress", "reader_controller_save_progress"):
    unit += function(name, CONTROLLER) + "\n"
unit += "\n#undef ESP_PLATFORM\n"
for name in ("reader_controller_retry_progress", "reader_controller_progress_turn",
             "reader_controller_progress_frame", "reader_controller_progress_due"):
    unit += function(name, CONTROLLER) + "\n"
for name in ("reader_motion_touch", "reader_motion_reset_gate", "reader_motion_after_sleep", "reader_motion_exit"):
    unit += function(name, source.with_name("reader_motion.c")) + "\n"
for name in ("reader_slider_minus_rect", "reader_slider_plus_rect", "reader_slider_track_rect"):
    unit += function(name, source.with_name('reader_typography_ui.c')) + "\n"
# 统一滑条一行一参数后，较大函数体可能在定义前调用这些助手；先给等价原型。
# With unified one-row sliders, earlier helpers may be called before their definitions; declare them first.
unit += r'''
EpdRect reader_slider_rect(int slider);
static int reader_slider_span(EpdRect rect);
static int reader_slider_track_start(EpdRect rect);
static int slider_index(EpdRect rect,int x,int count);
static int reader_line_input_for(EpdRect rect,int x,int current,bool dragging);
static int reader_slider_tap_value(int slider,int current,int x,int y);
static void reader_slider_map(int slider,int x);
static void reader_slider_begin(int slider,int x,int y);
static void reader_slider_move(int x);
static app_redraw_t reader_slider_commit(app_ctx_t* ctx);
static app_redraw_t apply_reader_layout(app_ctx_t* ctx,int next_px,const int next_margin[MARGIN_COUNT],uint8_t next_line,uint8_t next_para);
'''
for name in ("reader_margin_choices", "reader_margin_level_for", "reader_margin_value_for",
             "reader_slider_span", "reader_slider_track_start", "slider_index",
             "reader_slider_step_hit", "reader_slider_adjust", "reader_margin_input_for", "reader_footer_height", "reader_area", "body_rect_for_tracking", "body_rect", "progress_rect", "copy_text", "clean_filename", "reader_footer_strip_number", "favorite_key", "favorite_read_handle", "favorite_save", "shelf_hidden_key", "shelf_hidden_read_handle", "shelf_hidden_load", "shelf_hidden_save", "shelf_layout", "shelf_rows", "bulk_has_substrip", "bulk_list_top", "bulk_row_height", "row_rect", "shelf_category_add", "shelf_category_init", "shelf_query", "shelf_category_remember", "shelf_category_restore", "shelf_categories_recount", "sort_shelf", "delete_retry_find", "shelf_scan_cancel", "shelf_scan_context", "shelf_backfill_read_books", "scan_shelf", "refresh_cached_progress",
             "pending_discard", "pending_drop_invalidated", "reader_page_offset", "measure_progress", "save_progress", "reader_stage_jump_position", "reader_flush_jump_origin", "retry_progress", "layout_name", "manage_panel", "manage_rect", "selected_count", "clear_selection", "toggle_selection", "select_page", "shelf_next_sort_mode", "shelf_sort_label", "manage_back_rect", "bulk_back_rect", "bulk_top_rect", "bulk_filter_rect", "bulk_page_all_selected", "bulk_toggle_is_clear", "bulk_clear_sel_rect", "bulk_select_page_rect", "shelf_filter_active", "shelf_filter_label", "shelf_filter_pill_rect", "shelf_filter_clear_rect", "bulk_search_pill_rect", "bulk_search_clear_rect", "bulk_action_rect", "bulk_confirm_sheet_rect", "bulk_confirm_btn_rect", "leaves", "bookmark_selection_clear", "bookmark_selection_prepare", "bookmark_selected_set", "bookmark_selected_at", "bookmark_compact", "reader_bookmarks_reset_panel", "shelf_initials_close", "search_begin", "refresh_search_matches", "shelf_initials_open", "shelf_initials_clear", "shelf_initials_apply_control", "search_finish", "refresh_capacity", "shelf_management_context", "shelf_managed_removed", "manage_apply", "manage_action", "batch_apply", "batch_action", "bulk_turn_page", "bulk_finish", "bulk_action", "bulk_control_at", "menu_handle_enabled", "reader_manual_refresh", "apply_reader_option", "reader_return", "toggle_reader_tools_panel", "reader_key_action", "cancel_auto_resume", "open_error_button", "dismiss_open_error", "open_error_gesture", "open_error_input_owned", "draw_open_error", "show_open_error", "shelf_back_level", "on_key", "on_key_long", "draw_wrapped_name", "open_requested_book", "reader_apply_book_fonts", "on_enter", "book_on_exit"):
    panel_functions={"bookmark_selection_clear","bookmark_selection_prepare","bookmark_selected_set","bookmark_selected_at","bookmark_compact","reader_bookmarks_reset_panel"}
    fragment = function(name,source.with_name("reader_bookmarks_panel.c")) if name in panel_functions else function(name)
    unit += (fragment.replace("calloc(", "selection_alloc(") if name == "bookmark_selection_prepare" else fragment) + "\n"
for name in ("app_book_reader_body_visible", "reader_progress_note_turn", "reader_queue_jump_landing", "reader_checkpoint_visible", "reader_progress_note_frame", "reader_progress_tick"):
    unit += function(name) + "\n"
turn_src = function("turn_page")
controller_turn = function("reader_controller_turn", source.with_name("reader_controller.c"))
assert "turn.save=NULL" in controller_turn and "reader_progress_note_turn(chapter_changed);" in turn_src
unit += layout_declaration()
unit += r"""
static reader_font_layout_t s_font_layout;
static uint64_t test_reader_layout_key = 10;
static const char *ttf_font_path(void){return test_system_face ? "system.ttf" : "reader.ttf";}
static uint64_t ttf_font_layout_key(void){return test_system_face ? 99 : test_reader_layout_key;}
static bool reader_reflow_build(size_t offset,size_t *page);
static void reader_excerpt_reposition(void){}
"""
for name in ("reader_font_layout_capture", "reader_font_layout_matches"):
    unit += function(name, FONT_REFLOW) + "\n"
unit += function("reader_font_layout_failed") + "\n"
unit += function("reader_sync_font_layout") + "\n"
unit += function("on_font_changed") + "\n"
assert turn_src.count("save_progress(") == 1
assert "READER_STEP_CHAPTER_FAILED && s_text) save_progress(" in turn_src
assert controller_turn.index("return READER_STEP_CHAPTER_FAILED") < controller_turn.index("reader_turn_skip_hidden(")
present = function("present")
assert 0 <= present.index("reader_present_output(") < present.index("reader_progress_note_frame(")
assert "reader_progress_tick(ctx)" in function("on_tick")
for name in ("book_on_exit", "lock_persist", "book_on_media_lost"):
    assert "save_progress();" in function(name), name
assert "save_progress();" not in function("before_lock")
assert ".on_lock_persist = lock_persist" in source.read_text()
unit += function("reader_controller_remote_allowed", source.with_name('reader_controller.c')) + "\n"
for name in ("shelf_turn_page", "app_book_remote_action", "shelf_page_arrow_rect", "reader_swipe_turn_for_dir"):
    unit += function(name) + "\n"
unit += "static unsigned app_settings_system_font_size(void){return 100;}\n"
from reader_reflow_test_code import reflow_code
unit += reflow_code("layout", "option_locked")
for name in ("apply_reader_layout", "reader_ui_extra", "reader_slider_rect", "reader_line_input_for", "reader_slider_tap_value", "reader_slider_map", "reader_slider_begin", "reader_slider_move", "reader_slider_commit"):
    unit += function(name, source.with_name('reader_typography_ui.c') if name in ('reader_ui_extra','reader_slider_rect') else source) + "\n"
scan_source = source.parents[1] / "book/book_shelf_scan.c"
manage_source = source.parents[1] / "book/book_shelf_manage.c"
board_sd_header = scan_source.parents[2] / "components/board_support/include/board_sd.h"
unit += re.search(r"typedef struct board_sd_dir board_sd_dir_t;\ntypedef struct \{[^{}]+\} board_sd_dir_entry_t;", board_sd_header.read_text()).group(0) + "\n"
unit += sd_dir_fixture + service_hooks + "#define ESP_PLATFORM 1\n"
unit += re.search(r"#define BOOK_SCAN_DEPTH_LIMIT [^\n]+\ntypedef struct \{[^{}]+\} shelf_scan_frame_t;", scan_source.read_text()).group(0) + "\n"
unit += "#define copy_text shelf_service_copy_text\n#define clean_filename shelf_service_clean_filename\n"
unit += re.search(r"typedef struct \{[^{}]+\} shelf_backfill_t;", scan_source.read_text()).group(0) + "\n"
for name in ("book_shelf_hidden_read", "copy_text", "clean_filename", "clean_author", "title_byline", "book_shelf_resolve_author", "book_shelf_catalog_reserve", "shelf_scan_open", "shelf_scan_close", "book_shelf_scan_dir", "shelf_backfill_visit",
             "book_shelf_scan_backfill", "book_shelf_scan_retries"):
    unit += function(name, scan_source) + "\n"
unit += "#undef ESP_PLATFORM\n#undef copy_text\n#undef clean_filename\n"
for name in ("book_shelf_retry_find", "delete_retry_reserve", "delete_retry_discard",
             "book_shelf_manage_one", "book_shelf_manage_batch"):
    unit += function(name, manage_source) + "\n"
unit += service_unhooks + shelf_checks
unit += r'''
static int compare_books(const shelf_entry_t *a, const shelf_entry_t *b) {
    book_shelf_query_t query = shelf_query();
    return book_shelf_compare(&query, a, b);
}
static void test_idle_progress(void) {
    test_touch_t touch={0};
    app_ctx_t ctx={.touch=&touch};
    s_view=READING;s_reader_panel=READER_PANEL_NONE;s_clear_confirm=false;
    s_text="text";s_chapter=7;s_checkpoint.unsaved=0;s_reader_notice[0]=0;s_checkpoint.attempt_ms=0;
    strcpy(s_path,"/flash/books/idle.txt");
    assert(reader_progress_reserve(s_path));reader_progress_mark_latest(s_path);
    int calls=test_save_calls, last_calls=test_last_calls;

    // 连续三倍阈值的翻页不中断；只有最新出屏位置在空闲时落盘。
    // Three thresholds of consecutive turns stay uninterrupted; idle saves only the latest shown position.
    for (int i=0;i<3*READER_PROGRESS_SAVE_TURNS;++i) {
        s_page=(size_t)i%3;
        ctx.now_ms=ctx.last_input_ms=1000+1050*i;
        reader_progress_note_turn(false);
        assert(!s_checkpoint.frame_ms&&reader_progress_tick(&ctx)==APP_REDRAW_NONE&&test_save_calls==calls);
        test_clock_us=(ctx.now_ms+820)*1000;
        reader_progress_note_frame(true);
        ctx.now_ms+=1049;
        assert(reader_progress_tick(&ctx)==APP_REDRAW_NONE&&test_save_calls==calls);
    }
    assert(s_checkpoint.unsaved==READER_PROGRESS_SAVE_TURNS);
    ctx.now_ms=s_checkpoint.frame_ms+READER_PROGRESS_IDLE_MS-1;
    assert(reader_progress_tick(&ctx)==APP_REDRAW_NONE&&test_save_calls==calls);

    reader_progress_note_frame(false);
    ctx.now_ms+=READER_PROGRESS_IDLE_MS;
    assert(reader_progress_tick(&ctx)==APP_REDRAW_NONE&&test_save_calls==calls);
    test_clock_us=ctx.now_ms*1000;
    reader_progress_note_frame(true);
    ctx.now_ms+=READER_PROGRESS_IDLE_MS;
    touch.touched=true;assert(reader_progress_tick(&ctx)==APP_REDRAW_NONE);touch.touched=false;
    ctx.released=true;assert(reader_progress_tick(&ctx)==APP_REDRAW_NONE);ctx.released=false;
    ctx.request_return=true;assert(reader_progress_tick(&ctx)==APP_REDRAW_NONE);ctx.request_return=false;
    ctx.pressed=true;assert(reader_progress_tick(&ctx)==APP_REDRAW_NONE);ctx.pressed=false;
    test_usb_active=true;assert(reader_progress_tick(&ctx)==APP_REDRAW_NONE);test_usb_active=false;
    s_reader_panel=READER_PANEL_TOOLS;assert(reader_progress_tick(&ctx)==APP_REDRAW_NONE);s_reader_panel=READER_PANEL_NONE;
    s_dictionary_view.open=true;assert(reader_progress_tick(&ctx)==APP_REDRAW_NONE);s_dictionary_view.open=false;
    ctx.last_input_ms=ctx.now_ms-READER_PROGRESS_IDLE_MS+1;
    assert(reader_progress_tick(&ctx)==APP_REDRAW_NONE&&test_save_calls==calls);
    ++ctx.now_ms;
    assert(reader_progress_tick(&ctx)==APP_REDRAW_NONE&&test_save_calls==++calls&&test_last_calls==last_calls+1);
    assert(!s_checkpoint.unsaved&&!s_checkpoint.failed&&test_saved_progress.chapter==7&&test_saved_progress.byte_off==200);
    ctx.now_ms+=READER_PROGRESS_IDLE_MS;
    assert(reader_progress_tick(&ctx)==APP_REDRAW_NONE&&test_save_calls==calls);

    // 单次跨章翻页立刻标满待保存，不立即写盘，停翻满空闲窗口后一次落盘新章位置。
    // A single cross-chapter turn arms the idle checkpoint immediately and commits the new chapter after quiet idle.
    s_chapter=8;s_page=2;ctx.last_input_ms=ctx.now_ms;
    reader_progress_note_turn(true);
    assert(s_checkpoint.unsaved==READER_PROGRESS_SAVE_TURNS&&!s_checkpoint.frame_ms&&test_save_calls==calls);
    test_clock_us=(ctx.now_ms+820)*1000;reader_progress_note_frame(true);
    ctx.now_ms=s_checkpoint.frame_ms+READER_PROGRESS_IDLE_MS-1;
    assert(reader_progress_tick(&ctx)==APP_REDRAW_NONE&&test_save_calls==calls);
    ++ctx.now_ms;
    assert(reader_progress_tick(&ctx)==APP_REDRAW_NONE&&test_save_calls==++calls);
    assert(!s_checkpoint.unsaved&&test_saved_progress.chapter==8&&test_saved_progress.byte_off==200);

    // 失败不紧循环，退避后以新位置重试；显式保存不受帧和空闲门槛限制。
    // Back off on failure and retry at the new position; explicit saves bypass frame and idle gates.
    for (int i=0;i<READER_PROGRESS_SAVE_TURNS;++i) reader_progress_note_turn(false);
    s_page=0;ctx.last_input_ms=ctx.now_ms;
    test_clock_us=(ctx.now_ms+820)*1000;reader_progress_note_frame(true);
    const int64_t fail_at=s_checkpoint.frame_ms+READER_PROGRESS_IDLE_MS;
    ctx.now_ms=fail_at;test_save_error=ESP_FAIL;
    assert(reader_progress_tick(&ctx)==APP_REDRAW_PAGE&&test_save_calls==++calls);
    assert(s_checkpoint.failed&&s_checkpoint.unsaved==READER_PROGRESS_SAVE_TURNS&&pending_find(s_path)->dirty);
    test_save_error=ESP_OK;s_page=1;ctx.last_input_ms=fail_at+1000;
    reader_progress_note_turn(false);test_clock_us=(ctx.last_input_ms+820)*1000;reader_progress_note_frame(true);
    ctx.now_ms=fail_at+READER_PROGRESS_RETRY_MS-1;
    assert(reader_progress_tick(&ctx)==APP_REDRAW_NONE&&test_save_calls==calls);
    ++ctx.now_ms;
    assert(reader_progress_tick(&ctx)==APP_REDRAW_PAGE&&test_save_calls==++calls);
    assert(!s_checkpoint.failed&&!s_checkpoint.unsaved&&test_saved_progress.byte_off==100);
    s_page=2;reader_progress_note_turn(false);
    test_clock_us=ctx.now_ms*1000;reader_progress_note_frame(true);
    ctx.now_ms+=READER_PROGRESS_IDLE_MS;
    assert(reader_progress_tick(&ctx)==APP_REDRAW_NONE&&test_save_calls==calls);
    reader_progress_note_frame(false);
    save_progress();
    assert(test_save_calls==++calls&&!s_checkpoint.unsaved&&test_saved_progress.byte_off==200);

    // 离开正文后，还能在书架空闲时重试已排队的位置。
    // After leaving the body, the idle shelf can still retry the queued position.
    s_page=1;reader_progress_note_turn(false);test_save_error=ESP_FAIL;save_progress();
    assert(test_save_calls==++calls&&s_checkpoint.failed);
    s_text=NULL;s_view=SHELF;test_save_error=ESP_OK;ctx.now_ms+=READER_PROGRESS_RETRY_MS;
    assert(reader_progress_tick(&ctx)==APP_REDRAW_PAGE&&test_save_calls==calls+1);
    assert(!s_checkpoint.failed&&test_saved_progress.byte_off==100);
    pending_discard(s_path);
}
static void test_native_checkpoint(void) {
    s_checkpoint=(reader_checkpoint_t){.unsaved=1};
    s_view=OPENING;s_text="text";s_chapter=19;s_page=2;
    strcpy(s_path,"/flash/books/native-checkpoint.epub");
    const int calls=test_save_calls, excerpts=test_excerpt_flush_calls;
    const unsigned captures=native_captures, mappings=slice_maps, invalidations=checkpoint_invalidations;
    s_reader_session.sliced=true;test_legacy_coordinates=true;
    test_can_capture=true;
    save_progress();
    assert(test_save_calls==calls && test_excerpt_flush_calls==excerpts && native_captures==captures);
    s_view=READING;test_hidden_page=true;
    save_progress();test_hidden_page=false;
    assert(test_save_calls==calls && test_excerpt_flush_calls==excerpts && native_captures==captures);
    save_progress();
    assert(s_checkpoint.failed && s_checkpoint.unsaved==1 && test_excerpt_flush_calls==excerpts+1);
    assert(test_save_calls==calls && native_captures==captures && checkpoint_invalidations==invalidations);

    assert(reader_progress_reserve(s_path));reader_progress_mark_latest(s_path);
    s_checkpoint.failed=false;
    save_progress();
    assert(s_checkpoint.failed && s_checkpoint.unsaved==1 && checkpoint_invalidations==invalidations+1);
    assert(test_save_calls==calls && native_captures==captures+1 && slice_maps==mappings+1);
    test_map_slice=true;
    save_progress();
    assert(!s_checkpoint.failed && !s_checkpoint.unsaved && checkpoint_invalidations==invalidations+2);
    assert(test_save_calls==calls+1 && test_saved_progress.has_position && test_saved_progress.byte_off==45200);
    assert(test_saved_progress.chapter==19 && test_saved_progress.position[0]==19 && test_saved_progress.position[1]==2);
    test_legacy_coordinates=false;test_map_slice=false;s_page=1;
    save_progress();
    assert(test_save_calls==calls+2 && test_saved_progress.has_position && test_saved_progress.byte_off==0);
    assert(test_saved_progress.position[1]==1 && slice_maps==mappings+3);
    s_reader_session.sliced=false;test_can_capture=false;
    pending_discard(s_path);
}
static void test_txt_reopen_progress(void) {
    const char *path="/flash/books/reopen.txt";
    s_px=48;s_view=READING;s_text="text";s_chapter=2;s_page=1;s_checkpoint=(reader_checkpoint_t){0};
    strcpy(s_path,path);assert(reader_progress_reserve(path));reader_progress_mark_latest(path);
    int checks=test_reopen_checks,writes=test_save_calls;
    reader_stage_jump_position();assert(test_save_calls==writes);
    save_progress();assert(test_reopen_checks==checks+1 && test_save_calls==writes+1 && !reader_progress_dirty());
    save_progress();assert(test_save_calls==writes+1);
    ++s_page;reader_stage_jump_position();save_progress();
    assert(test_reopen_checks==checks+1 && test_save_calls==writes+2 && test_saved_progress.byte_off==200);
    assert(reader_progress_discard_clean(path));
    assert(reader_progress_reserve(path));reader_progress_mark_latest(path);
    reader_stage_jump_position();test_save_error=ESP_FAIL;save_progress();
    assert(test_reopen_checks==checks+2 && reader_progress_dirty() && s_checkpoint.failed);
    test_save_error=0;retry_progress();
    assert(test_reopen_checks==checks+2 && test_save_calls==writes+4 && !reader_progress_dirty());
    assert(reader_progress_discard_clean(path));
}
static void test_jump_progress(void) {
    const char *path="/flash/books/jump.txt";
    s_px=48;s_view=READING;s_text="text";s_chapter=3;s_page=1;s_checkpoint=(reader_checkpoint_t){.unsaved=1};
    strcpy(s_path,path);assert(reader_progress_reserve(path));reader_progress_mark_latest(path);
    int writes=test_save_calls, last_writes=test_last_calls, excerpts=test_excerpt_flush_calls;
    // 真实队列先保留起点，成功只写落点；书摘也只随最终位置刷新一次。
    // The real queue holds the origin, then writes only the landing and flushes excerpts once.
    reader_stage_jump_position();
    book_progress_t origin;
    assert(reader_progress_restore(path,s_file_size,&origin)&&origin.chapter==3&&origin.byte_off==100);
    assert(test_save_calls==writes&&test_last_calls==last_writes&&test_excerpt_flush_calls==excerpts&&s_checkpoint.unsaved==1);
    s_chapter=4;s_page=0;s_reader_panel=READER_PANEL_TOOLS;reader_queue_jump_landing();
    assert(reader_progress_restore(path,s_file_size,&origin)&&origin.chapter==4&&!origin.byte_off);
    app_ctx_t ctx={.now_ms=9000,.last_input_ms=4000};
    assert(reader_progress_tick(&ctx)==APP_REDRAW_NONE&&test_save_calls==writes);
    test_clock_us=6501000;reader_progress_note_frame(reader_checkpoint_visible());
    assert(reader_progress_tick(&ctx)==APP_REDRAW_NONE&&test_save_calls==writes);
    ++ctx.now_ms;assert(reader_progress_tick(&ctx)==APP_REDRAW_NONE && !s_checkpoint.manual_jump);
    s_reader_panel=READER_PANEL_NONE;
    assert(test_save_calls==++writes&&test_last_calls==++last_writes&&test_excerpt_flush_calls==++excerpts);
    assert(test_saved_progress.chapter==4&&!reader_progress_dirty()&&!s_checkpoint.unsaved);
    // 失败时即使页表已换，也不能保存试探页。已确认且位置未变时不重写。
    // Never save a probe page on failure. A confirmed unchanged origin needs no new write.
    reader_stage_jump_position();reader_flush_jump_origin();assert(test_save_calls==writes);
    s_page=2;reader_stage_jump_position();s_chapter=5;s_page=0;reader_flush_jump_origin();
    assert(test_save_calls==++writes&&test_saved_progress.chapter==4&&test_saved_progress.byte_off==200);
    // 落点写入失败只能重试落点，不可把临时起点当作成功提交。
    // A failed landing write retries the landing, never the temporary origin.
    s_chapter=4;s_page=1;reader_stage_jump_position();s_chapter=5;s_page=2;test_save_error=ESP_FAIL;save_progress();
    assert(test_save_calls==++writes&&s_checkpoint.failed&&reader_progress_restore(path,s_file_size,&origin));
    assert(origin.chapter==5&&origin.byte_off==200&&!pending_find(path)->staged);
    test_save_error=0;retry_progress();
    assert(test_save_calls==++writes&&!s_checkpoint.failed&&test_saved_progress.chapter==5);
    // 丢失正文时脏记录不能随会话释放，写失败后仍能重试原书位。
    // Closing on layout loss must retain the dirty record for retry after failed storage.
    s_chapter=6;s_page=1;reader_stage_jump_position();s_text=NULL;s_path[0]=0;
    assert(!reader_progress_discard_clean(path));test_save_error=ESP_FAIL;reader_flush_jump_origin();
    assert(s_checkpoint.failed&&test_save_calls==++writes&&reader_progress_restore(path,s_file_size,&origin)&&origin.chapter==6);
    test_save_error=0;retry_progress();
    assert(test_save_calls==++writes&&!pending_find(path)&&!s_checkpoint.failed&&test_saved_progress.chapter==6);
    strcpy(s_path,path);s_text="text";assert(reader_progress_reserve(path));reader_progress_mark_latest(path);
    reader_stage_jump_position();s_text=NULL;reader_flush_jump_origin();
    assert(test_save_calls==++writes&&!pending_find(path)&&!reader_progress_dirty());
}
static void test_close_progress(void) {
    const char *path="/flash/books/close.txt", *older="/flash/books/older.txt";
    app_ctx_t ctx={0};
    s_px=48;s_checkpoint.unsaved=0;s_view=READING;s_reader_panel=READER_PANEL_NONE;
    s_text="text";s_chapter=0;s_page=0;
    strcpy(s_path,path);assert(reader_progress_reserve(path));reader_progress_mark_latest(path);
    int writes=test_save_calls, last_writes=test_last_calls, excerpts=test_excerpt_flush_calls;
    save_progress();
    assert(test_save_calls==++writes&&test_last_calls==++last_writes&&test_saved_progress.byte_off==0);
    s_checkpoint.unsaved=READER_PROGRESS_SAVE_TURNS;
    save_progress();
    assert(test_save_calls==writes&&test_last_calls==last_writes&&!s_checkpoint.unsaved);
    assert(test_excerpt_flush_calls==excerpts+2);

    // 先补写旧书后，当前书即使没翻页也必须恢复最近顺序。
    // After retrying an older book, restore the active book's recency even if its position matches.
    assert(reader_progress_reserve(older));
    pending_find(older)->dirty=true;pending_find(older)->value.byte_off=999;
    retry_progress();writes+=2;++last_writes;
    assert(test_save_calls==writes&&test_last_calls==last_writes&&!pending_find(older));
    assert(!strcmp(test_last_path,path)&&test_saved_progress.byte_off==0&&!s_checkpoint.failed);

    s_page=1;s_checkpoint.unsaved=1;test_last_error=ESP_FAIL;
    save_progress();
    assert(test_save_calls==++writes&&test_last_calls==++last_writes&&s_checkpoint.failed);
    assert(pending_find(path)->dirty&&pending_find(path)->progress_saved);
    test_last_error=ESP_OK;
    save_progress();
    assert(test_save_calls==writes&&test_last_calls==++last_writes&&!s_checkpoint.failed&&!s_checkpoint.unsaved);
    pending_discard(path);

    for (int home=0;home<2;++home) for (int changed=0;changed<2;++changed) {
        s_view=READING;s_text="text";s_page=1;s_reader_return_home=home;
        strcpy(s_path,path);assert(reader_progress_reserve(path));reader_progress_mark_latest(path);
        save_progress();
        assert(test_save_calls==++writes&&test_last_calls==++last_writes);
        if (changed) { s_page=2;s_checkpoint.unsaved=1; }
        test_nav_target=-1;
        if (home) {
            assert(reader_return(&ctx)==APP_REDRAW_NONE&&test_nav_target==0&&s_text);
            assert(test_save_calls==writes&&test_last_calls==last_writes);
            book_on_exit(&ctx);
        } else {
            assert(reader_return(&ctx)==APP_REDRAW_PAGE&&test_nav_target==-1&&s_view==SHELF);
        }
        writes+=changed;last_writes+=changed;
        assert(test_save_calls==writes&&test_last_calls==last_writes&&!s_text&&!s_checkpoint.unsaved);
        assert(!s_checkpoint.failed&&test_saved_progress.byte_off==(changed?200u:100u));
        pending_discard(path);
    }

    s_text="text";strcpy(s_path,path);assert(reader_progress_reserve(path));reader_progress_mark_latest(path);
    save_progress();
    assert(test_save_calls==++writes&&test_last_calls==++last_writes);
    assert(book_progress_forget(path)==ESP_OK);
    save_progress();
    assert(test_save_calls==writes&&test_last_calls==last_writes&&s_checkpoint.failed);
    pending_drop_invalidated();
    assert(!pending_find(path)&&!s_checkpoint.failed);

    // 同路径同大小的替换也不得恢复未保存旧页，定时重试不能复活该记录。
    // Even a same-path, same-size replacement must not restore or retry the old pending page.
    assert(reader_progress_reserve(path));reader_progress_mark_latest(path);
    s_page=1;s_checkpoint.unsaved=1;test_save_error=ESP_FAIL;
    save_progress();assert(test_save_calls==++writes&&s_checkpoint.failed);
    book_progress_t restored={0};
    assert(reader_progress_restore(path,s_file_size,&restored)&&restored.byte_off==100);
    assert(book_progress_forget(path)==ESP_OK);
    assert(!reader_progress_restore(path,s_file_size,&restored));
    s_view=SHELF;s_text=NULL;s_path[0]=0;test_save_error=ESP_OK;
    retry_progress();
    assert(!pending_find(path)&&reader_progress_had_invalidation()&&!s_checkpoint.failed);
    assert(test_save_calls==writes&&test_last_calls==last_writes);
    s_checkpoint.unsaved=0;
}
int main(void) {
    for(unsigned placeholder=0;placeholder<2;++placeholder){
        book_shelf_entry_t entry={0};strcpy(entry.path,placeholder?"/cold-placeholder.epub":"/cold.mobi");
        strcpy(entry.author,"作者未知");unsigned before=author_reads;
        book_shelf_resolve_author(&entry,true);assert(!entry.author_checked&&!entry.author[0]&&author_reads==before);
        book_shelf_resolve_author(&entry,false);assert(entry.author_checked&&!strcmp(entry.author,placeholder?"书名署名":"作者"));
        book_shelf_resolve_author(&entry,false);assert(author_reads==before+1);
    }
    book_shelf_entry_t txt={.path="/普通 - 书名.txt"};book_shelf_resolve_author(&txt,true);assert(txt.author_checked&&!txt.author[0]);
    txt=(book_shelf_entry_t){.path="/《书》 作者: 未知子.txt"};book_shelf_resolve_author(&txt,true);assert(!strcmp(txt.author,"未知子"));
    test_shelf_sd_scan();
    test_shelf_services();
    test_shelf_fast_catalog();
    for(int i=0;i<4;++i){
        EpdRect r=bulk_action_rect(i);
        assert(r.x==36+i*153&&r.width==153&&r.y==1094&&r.height==104);
    }
    assert(shelf_next_sort_mode(BOOK_SHELF_SORT_RECENT)==BOOK_SHELF_SORT_ADDED);
    assert(shelf_next_sort_mode(BOOK_SHELF_SORT_ADDED)==BOOK_SHELF_SORT_NAME);
    assert(shelf_next_sort_mode(BOOK_SHELF_SORT_NAME)==BOOK_SHELF_SORT_RECENT);
    for(int mode=0;mode<4;++mode){
        app_reader_tap_mode_t m=(app_reader_tap_mode_t)mode;
        assert(reader_swipe_turn_for_dir(E0470_TURN_RTL,m)==1);
        assert(reader_swipe_turn_for_dir(E0470_TURN_LTR,m)==-1);
        assert(reader_swipe_turn_for_dir(E0470_TURN_BTT,m)==1);
        assert(reader_swipe_turn_for_dir(E0470_TURN_TTB,m)==-1);
        assert(reader_swipe_turn_for_dir(E0470_TURN_BR_TL,m)==1);
        assert(reader_swipe_turn_for_dir(E0470_TURN_TR_BL,m)==1);
        assert(reader_swipe_turn_for_dir(E0470_TURN_BL_TR,m)==-1);
        assert(reader_swipe_turn_for_dir(E0470_TURN_TL_BR,m)==-1);
    }
    // 竖排从右到左：非滑动翻页模式下横向和斜向反转，上下滑动不受影响；滑动翻页模式不反转。
    // Right-to-left vertical text: horizontal/diagonal swipes mirror outside swipe-only mode; vertical swipes stay fixed.
    test_book_vertical=true;
    for(int mode=0;mode<4;++mode){
        app_reader_tap_mode_t m=(app_reader_tap_mode_t)mode;
        int h=m==APP_READER_TAP_SWIPE?1:-1;
        assert(reader_swipe_turn_for_dir(E0470_TURN_RTL,m)==h);
        assert(reader_swipe_turn_for_dir(E0470_TURN_LTR,m)==-h);
        assert(reader_swipe_turn_for_dir(E0470_TURN_BR_TL,m)==h);
        assert(reader_swipe_turn_for_dir(E0470_TURN_TR_BL,m)==h);
        assert(reader_swipe_turn_for_dir(E0470_TURN_BL_TR,m)==-h);
        assert(reader_swipe_turn_for_dir(E0470_TURN_TL_BR,m)==-h);
        assert(reader_swipe_turn_for_dir(E0470_TURN_BTT,m)==1);
        assert(reader_swipe_turn_for_dir(E0470_TURN_TTB,m)==-1);
    }
    test_book_vertical=false;
    // 普通/沉浸正文采用半屏或1/3+2/3；单击即翻页，中央双击已取消。
    // Normal/immersive tap regions use halves or 1/3+2/3; every tap turns at once.
    const EpdRect bodies[]={{36,180,612,900},{24,24,636,1182}};
    for (unsigned i=0;i<2;++i) {
        EpdRect body=bodies[i];
        for (int y=body.y;y<body.y+body.height;++y)
            assert(book_reader_tap_direction(body,342,y,true,false)==(y<body.y+body.height/3?-1:1));
        assert(book_reader_tap_direction(body,body.x,body.y,false,false)==-1);
        assert(book_reader_tap_direction(body,body.x+body.width/2,body.y,false,false)==1);
        // rtl 翻转左右分区：右半边是上一页，左半边是下一页。
        assert(book_reader_tap_direction(body,body.x,body.y,false,true)==1);
        assert(book_reader_tap_direction(body,body.x+body.width-1,body.y,false,true)==-1);
    }
    app_ctx_t remote_ctx={0};s_view=SHELF;test_shelf_style=2;s_visible_count=27;
    assert(shelf_turn_page(&remote_ctx,-1)==APP_REDRAW_NONE&&remote_ctx.leaf==0);
    assert(shelf_turn_page(&remote_ctx,1)==APP_REDRAW_AREA&&remote_ctx.leaf==1);
    assert(test_cover_prepares==1&&test_shelf_renders==1&&s_area.y==176&&s_area.height==912);
    remote_ctx.leaf=2;
    assert(shelf_turn_page(&remote_ctx,1)==APP_REDRAW_NONE&&remote_ctx.leaf==2);
    assert(shelf_turn_page(&remote_ctx,-1)==APP_REDRAW_AREA&&remote_ctx.leaf==1);
    s_scan_pending=true;
    assert(shelf_turn_page(&remote_ctx,1)==APP_REDRAW_NONE&&remote_ctx.leaf==1);
    s_scan_pending=false;s_view=MANAGE;
    assert(shelf_turn_page(&remote_ctx,1)==APP_REDRAW_NONE);
    EpdRect left=shelf_page_arrow_rect(-1),right=shelf_page_arrow_rect(1);
    assert(left.y==right.y&&left.y+left.height<=UI_BAR_TOP);
    test_shelf_style=5;s_view=SHELF;s_visible_count=15;assert(shelf_rows()==4&&leaves()==4);
    for(int i=0;i<4;++i){EpdRect r=row_rect(i);assert(r.y==SHELF_LIST_TOP+i*SHELF_LIST_ROW_HEIGHT&&r.height==SHELF_LIST_ROW_HEIGHT&&r.y+r.height<=SHELF_PAGER_Y);}
    test_shelf_style=APP_SHELF_STYLE_NOTEPAD;s_visible_count=21;
    assert(shelf_rows()==10&&leaves()==3);
    for(int i=0;i<10;++i){EpdRect r=row_rect(i);assert(r.y==306+i*68&&r.y+r.height<=986);}
    s_view=MANAGE;assert(shelf_rows()==9);s_view=SHELF;
    s_visible_count=0;s_view=SHELF;test_shelf_style=0;
    EpdRect margin_slider=reader_slider_rect(1);
    EpdRect margin_track=reader_slider_track_rect(margin_slider);
    int narrow=reader_margin_input_for(MARGIN_LEFT,margin_slider,margin_track.x,36);
    int wide=reader_margin_input_for(MARGIN_LEFT,margin_slider,margin_track.x+margin_track.width-1,36);
    // 端点点按按一档推进：36 的下一档是 42，而不是直接跳到 48。
    // An endpoint tap advances one stop: 36 goes to 42, not straight to 48.
    assert(narrow==30&&wide==42);
    for(int margin=0;margin<=96;margin+=6)
        assert(reader_margin_value_for(MARGIN_LEFT,reader_margin_level_for(MARGIN_LEFT,margin))==margin);
    assert(reader_margin_level_for(MARGIN_LEFT,22)==4&&reader_margin_value_for(MARGIN_LEFT,4)==24);
    for(int margin=0;margin<=138;margin+=6)
        assert(reader_margin_value_for(MARGIN_TOP,reader_margin_level_for(MARGIN_TOP,margin))==margin);
    assert(reader_margin_input_for(MARGIN_TOP,margin_slider,margin_track.x+margin_track.width-1,96)==102);
    // 每次提交都要真正重排并保存四向边距，而不是只挪滑块。
    // Actual slider commit must reflow and persist all four insets, not just move the thumb.
    app_ctx_t margin_ctx={0};
    for(int margin=0;margin<=96;margin+=6){
        s_margin[MARGIN_LEFT]=s_margin[MARGIN_RIGHT]=margin==0?48:0;
        s_margin[MARGIN_TOP]=s_margin[MARGIN_BOTTOM]=0;
        memcpy(test_saved_margin,s_margin,sizeof(test_saved_margin));
        s_px=48;s_page=2;
        int before=test_reflows;
        int next[MARGIN_COUNT]={margin,margin,0,0};
        assert(apply_reader_layout(&margin_ctx,48,next,130,50)==APP_REDRAW_PAGE);
        assert(s_margin[MARGIN_LEFT]==margin&&s_margin[MARGIN_RIGHT]==margin&&
               test_saved_margin[MARGIN_LEFT]==margin&&test_saved_margin[MARGIN_RIGHT]==margin&&
               test_reflows==before+1&&s_page==2);
        assert(test_reflow_rect.width==UI_LOCK_WIDTH-2*margin);
    }
    int bad_margin[MARGIN_COUNT]={-1,0,0,0};
    assert(apply_reader_layout(&margin_ctx,48,bad_margin,130,50)==APP_REDRAW_NONE);
    int wide_margin[MARGIN_COUNT]={97,0,0,0};
    assert(apply_reader_layout(&margin_ctx,48,wide_margin,130,50)==APP_REDRAW_NONE);
    s_margin[MARGIN_LEFT]=s_margin[MARGIN_RIGHT]=24;
    memcpy(test_saved_margin,s_margin,sizeof(test_saved_margin));
    EpdRect minus=reader_slider_minus_rect(margin_slider);
    reader_slider_begin(1,minus.x+10,minus.y+10);assert(s_reader_preview_margin[MARGIN_LEFT]==18);
    assert(reader_slider_commit(&margin_ctx)==APP_REDRAW_PAGE&&s_margin[MARGIN_LEFT]==18&&test_saved_margin[MARGIN_LEFT]==18);
    s_margin[MARGIN_LEFT]=s_margin[MARGIN_RIGHT]=24;
    memcpy(test_saved_margin,s_margin,sizeof(test_saved_margin));
    reader_slider_begin(1,margin_track.x,margin_track.y+10);
    reader_slider_move(100);
    assert(reader_slider_commit(&margin_ctx)==APP_REDRAW_PAGE&&s_margin[MARGIN_LEFT]==0&&test_saved_margin[MARGIN_LEFT]==0);
    // 左边距归零时右边距仍保留，正文栏不再对称收窄。
    // The right inset survives the left one reaching zero, so the column is no longer symmetric.
    assert(body_rect().width==UI_LOCK_WIDTH-24);
    s_margin[MARGIN_LEFT]=s_margin[MARGIN_RIGHT]=24;
    memcpy(test_saved_margin,s_margin,sizeof(test_saved_margin));
    test_reflow_failures=1;
    int zero_margin[MARGIN_COUNT]={0,0,0,0};
    assert(apply_reader_layout(&margin_ctx,48,zero_margin,130,50)==APP_REDRAW_NONE);
    assert(s_margin[MARGIN_LEFT]==24&&s_margin[MARGIN_RIGHT]==24&&test_saved_margin[MARGIN_LEFT]==24&&!test_draw_locked);
    s_margin[MARGIN_LEFT]=s_margin[MARGIN_RIGHT]=36;
    memcpy(test_saved_margin,s_margin,sizeof(test_saved_margin));
    s_page=0;test_reflows=0;
    size_t mark_bytes=0; assert(reader_bookmarks_unbounded_size(73,&mark_bytes));
    reader_bookmarks_unbounded_t *marks=calloc(1,mark_bytes); assert(marks); marks->count=73;
    for(unsigned i=0;i<marks->count;++i) marks->entries[i].byte_off=i;
    assert(bookmark_selection_prepare(marks->count));
    bookmark_selected_set(0,true);bookmark_selected_set(32,true);bookmark_selected_set(72,true);
    fail_selection_alloc=true;assert(!bookmark_selection_prepare(900) && bookmark_selected_at(72));fail_selection_alloc=false;
    bookmark_compact(marks); assert(marks->count==70 && marks->entries[0].byte_off==1 &&
        marks->entries[31].byte_off==33 && marks->entries[69].byte_off==71);
    bookmark_selection_clear();free(marks);
    EpdRect reading_body=reader_area(), text_body=body_rect(), reading_footer=progress_rect();
    assert(reading_body.y>=160&&reading_body.y%32==0);
    assert(text_body.y==160&&text_body.y==reading_body.y);
    assert(reading_body.y+reading_body.height==UI_BAR_TOP+39);
    assert(text_body.y+text_body.height+9==reading_body.y+reading_body.height);
    assert(reading_body.y+reading_body.height<=reading_footer.y+16);
    assert(reading_footer.y==UI_BAR_TOP+39&&reading_footer.height==UI_BAR_H-39);
    assert(reading_footer.x==36&&reading_footer.width==612);
    // All height/status/visibility combinations share body and refresh bounds.
    for(int h=40;h<=144;h+=8)for(int f=41;f<=121;f+=8)
      for(int visible=0;visible<4;++visible)for(int status=0;status<2;++status){
        s_chrome_height[0]=h;s_chrome_height[1]=f;test_reader_statusbar=status;
        s_chrome_visible[0]=visible&1;s_chrome_visible[1]=visible&2;
        EpdRect area=reader_area(),body=body_rect(),footer=progress_rect();
        int bottom=UI_LOCK_HEIGHT-(s_chrome_visible[1]?24+f:12);
        assert(area.y==(status?80:0)+(s_chrome_visible[0]?h:0));
        assert(body.height>600&&body.y==area.y+(s_chrome_visible[0]?0:9));
        assert(area.y+area.height==bottom&&body.y+body.height+9==bottom);
        assert(footer.height==(s_chrome_visible[1]?(f==41?51:f==49?54:f):12));
      }
    s_chrome_visible[0]=s_chrome_visible[1]=true;
    s_chrome_height[0]=80;s_chrome_height[1]=57;test_reader_statusbar=true;
    char footer_name[72];
    const char *const chapter_names[][2]={
        {"第一章：海边的信","海边的信"}, {"第 3 章·雨后的港口","雨后的港口"},
        {"第七百三十一章 东海","东海"}, {"扉页","扉页"},
        {"第一章","第一章"}, {"第1章","第1章"}, {"  第 3 章 · \t","第 3 章"},
        {"第六百九十九章：","第六百九十九章"}, {"第9章 章节","第9章"},
        {"本章","未命名章节"}, {"", "未命名章节"}, {NULL,"未命名章节"},
    };
    for(size_t i=0;i<sizeof(chapter_names)/sizeof(*chapter_names);++i){
        reader_footer_strip_number(footer_name,sizeof(footer_name),chapter_names[i][0]);
        assert(!strcmp(footer_name,chapter_names[i][1]));
    }
    s_jump_page=1;s_jump_offset=145;
    assert(reader_page_offset(1)==145&&reader_page_offset(2)==200);
    s_jump_offset=SIZE_MAX;
    shelf_entry_t a={.search_match=true,.name="Same.txt",.path="/sdcard/books/A/Same.txt"};
    shelf_entry_t b={.search_match=true,.name="Same.txt",.path="/sdcard/books/B/Same.txt"};
    assert(compare_books(&a,&b)<0);
    b.recent=10;b.modified=200;a.modified=100;s_sort_mode=BOOK_SHELF_SORT_RECENT;
    // 全局默认不能覆盖已访问分类的排序；用户切换通过分类接口更新。
    // The global default cannot override a visited category; user changes update its state.
    assert(compare_books(&a,&b)<0);
    book_shelf_categories_set_sort(&s_shelf_categories,true);assert(compare_books(&a,&b)>0);
    book_shelf_categories_set_sort_mode(&s_shelf_categories,BOOK_SHELF_SORT_ADDED);
    assert(compare_books(&a,&b)>0);
    a.modified=300;assert(compare_books(&a,&b)<0);
    s_sort_mode=BOOK_SHELF_SORT_NAME;book_shelf_categories_set_sort(&s_shelf_categories,false);a.favorite=true;
    for(int style=1;style<=4;style++){test_shelf_style=style;assert(compare_books(&a,&b)<0);}
    s_sort_mode=BOOK_SHELF_SORT_RECENT;book_shelf_categories_set_sort(&s_shelf_categories,true);assert(compare_books(&a,&b)<0);
    book_shelf_categories_set_sort_mode(&s_shelf_categories,BOOK_SHELF_SORT_ADDED);b.modified=999;assert(compare_books(&a,&b)<0);
    s_sort_mode=BOOK_SHELF_SORT_NAME;book_shelf_categories_set_sort(&s_shelf_categories,false);test_shelf_style=0;
    b.is_flash=true;s_filter=1;assert(compare_books(&a,&b)<0);
    s_filter=2;assert(compare_books(&a,&b)>0);
    s_filter=0;s_sort_mode=BOOK_SHELF_SORT_NAME;
    snprintf(test_roots[0].path,sizeof(test_roots[0].path),"/tmp/book-ui-%d",(int)getpid());
    assert(mkdir(test_roots[0].path,0700)==0);
    for(int i=0;i<65;i++){char path[340];snprintf(path,sizeof(path),"%s/book%03d.txt",test_roots[0].path,i);FILE* f=fopen(path,"w");assert(f);fputs("x",f);fclose(f);}
    app_ctx_t ctx={0};scan_shelf(&ctx);
    assert(s_count==65&&s_visible_count==65&&s_shelf_capacity>=65);
    char nested[340],nested_book[380];snprintf(nested,sizeof(nested),"%s/nested",test_roots[0].path);
    assert(mkdir(nested,0700)==0);snprintf(nested_book,sizeof(nested_book),"%s/inside.epub",nested);
    FILE* nested_file=fopen(nested_book,"w");assert(nested_file);fputs("x",nested_file);fclose(nested_file);
    scan_shelf(&ctx);assert(s_count==66);assert(unlink(nested_book)==0);assert(rmdir(nested)==0);scan_shelf(&ctx);
    char deep[14][340];snprintf(deep[0],sizeof(deep[0]),"%s",test_roots[0].path);
    for(int level=1;level<=13;level++){
        snprintf(deep[level],sizeof(deep[level]),"%s/d%02d",deep[level-1],level);
        assert(mkdir(deep[level],0700)==0);
    }
    char deep_book[380],ignored_book[380];
    snprintf(deep_book,sizeof(deep_book),"%s/deep.epub",deep[12]);
    snprintf(ignored_book,sizeof(ignored_book),"%s/ignored.epub",deep[13]);
    FILE* deep_file=fopen(deep_book,"w");assert(deep_file);fputs("x",deep_file);fclose(deep_file);
    deep_file=fopen(ignored_book,"w");assert(deep_file);fputs("x",deep_file);fclose(deep_file);
    scan_shelf(&ctx);assert(s_count==66&&s_shelf_warning[0]);
    assert(unlink(deep_book)==0&&unlink(ignored_book)==0);
    for(int level=13;level>=1;level--)assert(rmdir(deep[level])==0);
    scan_shelf(&ctx);assert(s_count==65);
    // 缓存路径也补入卡上其他目录的已读书，跳过重复、缺失和大小已变的记录。
    // Cached refresh backfills outside-root reads and skips duplicate, missing and resized files.
    char outside_dir[96],outside[BOOK_STORE_PATH_MAX],changed[BOOK_STORE_PATH_MAX];
    snprintf(outside_dir,sizeof(outside_dir),"/tmp/book-ui-outside-%d",(int)getpid());
    assert(mkdir(outside_dir,0700)==0);
    snprintf(outside,sizeof(outside),"%s/读过.epub",outside_dir);
    snprintf(changed,sizeof(changed),"%s/changed.txt",outside_dir);
    FILE* outside_file=fopen(outside,"w");assert(outside_file);fputs("x",outside_file);fclose(outside_file);
    outside_file=fopen(changed,"w");assert(outside_file);fputs("xx",outside_file);fclose(outside_file);
    test_progress_count=4;
    strcpy(test_progress[0].path,outside);
    test_progress[0].value=(book_progress_t){.file_size=1,.chapter=3,.byte_off=17,.px=48,.pct=42,.last_open_s=19};
    snprintf(test_progress[1].path,BOOK_STORE_PATH_MAX,"%s/missing.txt",outside_dir);
    strcpy(test_progress[2].path,changed);
    snprintf(test_progress[3].path,BOOK_STORE_PATH_MAX,"%s/book005.txt",test_roots[0].path);
    for(int i=1;i<4;i++)test_progress[i].value=(book_progress_t){.file_size=1,.px=48,.pct=7};
    book_progress_bump();
    favorite_key(outside,test_favorite_key);
    strcpy(test_recent_path,outside);
    refresh_cached_progress(&ctx);assert(s_count==66&&s_visible_count==66);
    assert(!strcmp(s_shelf[0].path,outside)&&!strcmp(s_shelf[0].name,"读过")&&
           !s_shelf[0].author_checked&&!s_shelf[0].author[0]&&s_shelf[0].favorite&&s_shelf[0].has_progress&&
           s_shelf[0].pct==42&&s_shelf[0].chapter==3&&s_shelf[0].recent==19);
    book_shelf_resolve_author(&s_shelf[0],false);
    assert(s_shelf[0].author_checked&&!strcmp(s_shelf[0].author,"作者"));
    refresh_cached_progress(&ctx);assert(s_count==66);
    // 底部四项按钮可命中；取消或点外部关闭不写入，失败可重试，移出不删除文件或修改进度。
    // Bottom 4-action dock responds; cancel/outside dismiss is safe and failed removal retries without data loss.
    s_view=BULK;clear_selection();toggle_selection(0);
    EpdRect unshelf=bulk_action_rect(2);int removal_delete_calls=test_delete_calls;
    batch_action(&ctx,unshelf.x+10,unshelf.y+10);
    assert(s_batch_confirm&&s_batch_kind==BATCH_UNSHELF&&!shelf_hidden_load(outside));
    EpdRect dismiss=bulk_confirm_btn_rect(0);
    batch_action(&ctx,dismiss.x+10,dismiss.y+10);
    assert(!s_batch_confirm&&!shelf_hidden_load(outside)&&selected_count()==1);
    batch_action(&ctx,unshelf.x+10,unshelf.y+10);
    assert(s_batch_confirm);
    batch_action(&ctx,100,200); // 点确认面板外部收起。/ Tap outside sheet dismisses confirmation.
    assert(!s_batch_confirm&&!shelf_hidden_load(outside)&&selected_count()==1);
    unsigned hide_revision=book_store_revision();
    test_flash_blocked=true;batch_apply(&ctx);test_flash_blocked=false;
    assert(s_count==66&&selected_count()==1&&test_shelf_error==ESP_ERR_NOT_FINISHED&&!test_flash_held);
    test_hidden_open_error=ESP_FAIL;batch_apply(&ctx);test_hidden_open_error=ESP_OK;
    assert(selected_count()==1&&test_shelf_error==ESP_FAIL&&!test_flash_held);
    test_hidden_error=ESP_ERR_NVS_NOT_ENOUGH_SPACE;batch_apply(&ctx);
    assert(s_count==66&&selected_count()==1&&!shelf_hidden_load(outside)&&!test_flash_held);
    assert(test_shelf_error==ESP_ERR_NVS_NOT_ENOUGH_SPACE&&!strcmp(test_shelf_stage,"hide_record"));
    assert(!strcmp(s_batch_message,"移出 0 · 隐藏失败 1，可重试")&&book_store_revision()==hide_revision);
    test_hidden_error=ESP_OK;test_hidden_commit_error=ESP_FAIL;batch_apply(&ctx);test_hidden_commit_error=ESP_OK;
    assert(selected_count()==1&&test_shelf_error==ESP_FAIL&&!test_flash_held&&book_store_revision()==hide_revision);
    test_hidden_error=ESP_OK;batch_apply(&ctx);
    assert(s_count==65&&!selected_count()&&shelf_hidden_load(outside)&&test_delete_calls==removal_delete_calls);
    struct stat outside_stat;assert(stat(outside,&outside_stat)==0&&outside_stat.st_size==1);
    book_progress_t retained;
    assert(book_progress_load(outside,1,&retained)&&retained.pct==42&&retained.byte_off==17);
    scan_shelf(&ctx);refresh_cached_progress(&ctx);assert(s_count==65&&shelf_hidden_load(outside));
    assert(shelf_hidden_save(outside,false)==ESP_OK);book_progress_bump();refresh_cached_progress(&ctx);
    assert(s_count==66&&!shelf_hidden_load(outside));
    assert(shelf_hidden_save(test_progress[3].path,true)==ESP_OK);scan_shelf(&ctx);assert(s_count==65);
    assert(shelf_hidden_save(test_progress[3].path,false)==ESP_OK);book_progress_bump();
    char hidden_key[11];shelf_hidden_key(outside,hidden_key);
    assert(nvs_set_str(2,hidden_key,changed)==ESP_OK);
    assert(shelf_hidden_save(outside,true)==ESP_ERR_INVALID_STATE&&!shelf_hidden_load(outside));
    assert(shelf_hidden_save(outside,false)==ESP_ERR_INVALID_STATE&&!test_flash_held);
    assert(nvs_erase_key(2,hidden_key)==ESP_OK);
    test_progress_count=0;test_recent_path[0]=test_favorite_key[0]=0;
    assert(unlink(outside)==0&&unlink(changed)==0&&rmdir(outside_dir)==0);
    scan_shelf(&ctx);assert(s_count==65);
    // 新版批量管理：顶栏搜索/重扫、三档排序保留勾选、来源清空勾选、7行四向分页、底部四项动作与底部确认面板。
    // Redesigned bulk management: top search/rescan, 3-way sort keeping selection, source clearing selection, 7-row 4-way pager, bottom 4-action dock and bottom confirm sheet.
    s_view=BULK;ctx.leaf=0;ctx.request_menu=false;clear_selection();s_batch_confirm=false;
    assert(!menu_handle_enabled(&ctx));
    EpdRect entry=row_rect(0),hit,classify=bulk_action_rect(0);
    assert(bulk_control_at(&ctx,classify.x+10,classify.y+10,&hit)==-1);
    assert(bulk_action(&ctx,classify.x+10,classify.y+10)==APP_REDRAW_NONE&&s_view==BULK&&!test_category_entries);
    assert(bulk_control_at(&ctx,entry.x+10,entry.y+10,&hit)==0);
    assert(bulk_action(&ctx,entry.x+10,entry.y+10)==APP_REDRAW_PAGE&&selected_count()==1);
    assert(bulk_control_at(&ctx,classify.x+10,classify.y+10,&hit)==610);
    assert(bulk_action(&ctx,classify.x+10,classify.y+10)==APP_REDRAW_PAGE&&s_view==CATEGORIES&&test_category_entries==1);
    s_view=BULK;
    // 切换排序应保留勾选并按 最近阅读 -> 最近添加 -> 按名称 循环。
    // Switching sort keeps selection and cycles Recent Read -> Recent Added -> Name.
    EpdRect sort_btn=bulk_filter_rect(1);
    assert(bulk_action(&ctx,sort_btn.x+10,sort_btn.y+10)==APP_REDRAW_PAGE&&s_sort_mode==BOOK_SHELF_SORT_RECENT&&selected_count()==1);
    assert(bulk_action(&ctx,sort_btn.x+10,sort_btn.y+10)==APP_REDRAW_PAGE&&s_sort_mode==BOOK_SHELF_SORT_ADDED&&selected_count()==1);
    assert(bulk_action(&ctx,sort_btn.x+10,sort_btn.y+10)==APP_REDRAW_PAGE&&s_sort_mode==BOOK_SHELF_SORT_NAME&&selected_count()==1);
    EpdRect next_btn=book_selection_pager_rect(1);
    for(int page=1;page<=9;++page){
        assert(bulk_control_at(&ctx,next_btn.x+10,next_btn.y+10,&hit)==122);
        assert(bulk_action(&ctx,next_btn.x+10,next_btn.y+10)==APP_REDRAW_PAGE&&ctx.leaf==page);
        assert(s_view==BULK&&!ctx.request_menu&&selected_count()==1);
    }
    assert(bulk_action(&ctx,next_btn.x+10,next_btn.y+10)==APP_REDRAW_NONE&&ctx.leaf==9);
    assert(bulk_control_at(&ctx,entry.x+10,entry.y+10,&hit)==0);
    assert(bulk_action(&ctx,entry.x+10,entry.y+10)==APP_REDRAW_PAGE&&selected_count()==2);
    assert(s_shelf[0].selected&&s_shelf[63].selected);
    s_batch_confirm=true;
    assert(bulk_control_at(&ctx,100,200,&hit)==602);
    assert(bulk_control_at(&ctx,342,900,&hit)==-1);
    EpdRect confirm_cancel=bulk_confirm_btn_rect(0);
    assert(bulk_control_at(&ctx,confirm_cancel.x+10,confirm_cancel.y+10,&hit)==600);
    EpdRect back_btn=bulk_back_rect();
    assert(bulk_action(&ctx,back_btn.x+10,back_btn.y+10)==APP_REDRAW_PAGE);
    assert(!s_batch_confirm&&s_view==BULK&&selected_count()==2);
    assert(bulk_action(&ctx,back_btn.x+10,back_btn.y+10)==APP_REDRAW_PAGE);
    assert(s_view==SHELF&&!selected_count()&&!ctx.request_menu&&ctx.leaf==7);
    for(int view=SHELF;view<=EDIT;++view){s_view=view;assert(!menu_handle_enabled(&ctx));}
    s_view=BULK;ctx.leaf=0;
    assert(bulk_turn_page(&ctx,-1)==APP_REDRAW_NONE);
    s_scan_pending=true;assert(bulk_turn_page(&ctx,1)==APP_REDRAW_NONE);s_scan_pending=false;
    // 搜索胶囊 × 一键清空搜索与勾选；来源切换清空勾选；快捷首字母抽屉动态亮灰与全键盘衔接。
    // Search pill × clears query and selection; source filter clears selection; initials drawer dynamic mask and QWERTY handoff.
    strcpy(s_query,"book00");refresh_search_matches();sort_shelf(&ctx);assert(s_visible_count==10);
    toggle_selection(0);assert(selected_count()==1);
    EpdRect clear_q=bulk_search_clear_rect();
    assert(clear_q.width>0&&bulk_control_at(&ctx,clear_q.x+10,clear_q.y+10,&hit)==114);
    assert(bulk_action(&ctx,clear_q.x+10,clear_q.y+10)==APP_REDRAW_PAGE&&!s_query[0]&&!selected_count()&&s_visible_count==65);
    EpdRect top_search=bulk_top_rect(0);
    assert(bulk_action(&ctx,top_search.x+10,top_search.y+10)==APP_REDRAW_PAGE&&s_initials_open);
    assert(s_initials_avail==(UINT32_C(1)<<('b'-'a')));
    assert(shelf_initials_apply_control(&ctx,'a'-'a')==APP_REDRAW_NONE);
    assert(shelf_initials_apply_control(&ctx,'b'-'a')==APP_REDRAW_PAGE&&!strcmp(s_initials,"B")&&s_visible_count==65);
    assert(s_initials_avail==BOOK_SEARCH_INITIAL_OTHER);
    assert(shelf_initials_apply_control(&ctx,UI_SHELF_INITIALS_OTHER)==APP_REDRAW_PAGE&&!strcmp(s_initials,"B#")&&s_visible_count==65);
    assert(shelf_initials_apply_control(&ctx,UI_SHELF_INITIALS_BACKSPACE)==APP_REDRAW_PAGE&&!strcmp(s_initials,"B"));
    assert(shelf_initials_apply_control(&ctx,UI_SHELF_INITIALS_CLOSE)==APP_REDRAW_PAGE&&!s_initials_open&&!strcmp(s_initials,"B"));
    assert(shelf_filter_pill_rect().width>=160&&shelf_filter_clear_rect().width>0);
    assert(bulk_search_pill_rect().width>=160);
    assert(bulk_action(&ctx,bulk_search_pill_rect().x+10,bulk_search_pill_rect().y+10)==APP_REDRAW_PAGE&&s_initials_open);
    assert(on_key(&ctx,UI_KEY_1)==APP_REDRAW_PAGE&&!s_initials_open);
    assert(shelf_initials_apply_control(&ctx,UI_SHELF_INITIALS_KEYBOARD)==APP_REDRAW_PAGE&&s_view==SEARCH&&!strcmp(s_search_draft,"B"));
    search_finish(&ctx,false);assert(s_view==BULK&&!strcmp(s_initials,"B"));
    assert(bulk_action(&ctx,bulk_search_clear_rect().x+10,bulk_search_clear_rect().y+10)==APP_REDRAW_PAGE&&!s_initials[0]&&!s_query[0]);
    toggle_selection(0);assert(selected_count()==1);
    EpdRect src_btn=bulk_filter_rect(0);
    assert(bulk_action(&ctx,src_btn.x+10,src_btn.y+10)==APP_REDRAW_PAGE&&s_filter==1&&!selected_count());
    s_filter=0;refresh_search_matches();sort_shelf(&ctx);
    ctx.leaf=3;s_view=MANAGE;s_clear_confirm=false;s_file_removed=false;
    EpdRect move=manage_panel();
    assert(manage_action(&ctx,UI_MARGIN+10,move.y+move.height-230)==APP_REDRAW_PAGE&&s_view==CATEGORIES&&test_category_entries==2);
    s_view=MANAGE;
    EpdRect back=manage_rect(0,4);manage_action(&ctx,back.x+1,back.y+1);
    assert(s_view==SHELF&&ctx.leaf==3);
    EpdRect circle=manage_back_rect();assert(circle.y==92&&circle.height==44);
    EpdRect filter=bulk_filter_rect(1);assert(filter.y==154&&filter.height==58);
    s_view=MANAGE;manage_action(&ctx,circle.x+20,circle.y+20);assert(s_view==SHELF);
    assert(!strcmp(s_shelf[0].name,"book000")&&!strcmp(s_shelf[64].name,"book064"));
    test_degraded=true;scan_shelf(&ctx);assert(s_count==65&&s_shelf_warning[0]);test_degraded=false;
    test_root_count=2;strcpy(test_roots[1].path,"/nonexistent-book-root");scan_shelf(&ctx);assert(s_count==65&&s_shelf_warning[0]);test_root_count=1;
    free(s_shelf);s_shelf=NULL;s_shelf_capacity=0;s_count=0;test_oom=true;scan_shelf(&ctx);assert(s_count==0&&s_shelf_warning[0]);test_oom=false;
    strcpy(s_path,"/sdcard/books/a.txt");s_text="text";s_page=1;s_checkpoint.unsaved=8;
    assert(reader_progress_reserve(s_path));reader_progress_mark_latest(s_path);test_save_error=-1;save_progress();
    assert(s_checkpoint.unsaved==8&&s_checkpoint.failed&&pending_find(s_path)->dirty);
    book_progress_t restored={0};assert(reader_progress_reserve("/sdcard/books/b.txt"));reader_progress_mark_latest("/sdcard/books/b.txt");
    assert(reader_progress_restore(s_path,s_file_size,&restored)&&restored.byte_off==100);
    assert(!reader_progress_restore(s_path,s_file_size+1,&restored));reader_progress_mark_latest(s_path);
    test_save_error=0;test_last_error=-1;save_progress();assert(s_checkpoint.unsaved==8&&pending_find(s_path)->progress_saved);
    int calls=test_save_calls;save_progress();assert(test_save_calls==calls&&s_checkpoint.unsaved==8);
    test_last_error=0;retry_progress();assert(!s_checkpoint.unsaved&&!s_checkpoint.failed);
    s_checkpoint.unsaved=7;retry_progress();assert(!s_checkpoint.unsaved);
    pending_progress_t* earlier=pending_find(s_path);earlier->dirty=true;earlier->progress_saved=false;
    assert(reader_progress_reserve("/sdcard/books/b.txt"));pending_progress_t* newer=pending_find("/sdcard/books/b.txt");newer->dirty=true;
    reader_progress_mark_latest("/sdcard/books/b.txt");reader_progress_mark_latest(s_path);
    s_text=NULL;retry_progress();assert(!strcmp(test_last_path,s_path)&&!s_checkpoint.failed);
    strcpy(s_managed.path,s_path);s_view=MANAGE;s_delete_confirm=true;s_clear_confirm=true;
    EpdRect cancel=manage_rect(0,2);manage_action(&ctx,cancel.x+1,cancel.y+1);assert(!s_clear_confirm&&test_delete_calls==0);
    EpdRect del=manage_rect(3,4);manage_action(&ctx,del.x+1,del.y+1);assert(s_clear_confirm&&s_delete_confirm&&test_delete_calls==0);
    test_removed=false;test_delete_error=-1;manage_apply(&ctx);assert(s_view==MANAGE&&!s_file_removed&&s_manage_message[0]);
    int notifications_before_delete=test_notify_count;
    test_removed=true;manage_apply(&ctx);assert(s_view==MANAGE&&s_file_removed&&test_notify_count==notifications_before_delete+1&&!pending_find(s_managed.path));assert(s_store_revision==book_store_revision());
    test_forget_error=-1;manage_apply(&ctx);assert(s_view==MANAGE&&test_notify_count==notifications_before_delete+1);
    test_forget_error=0;manage_apply(&ctx);assert(s_view==SHELF&&test_notify_count==notifications_before_delete+1);
    strcpy(s_managed.name,"Short.txt");assert(manage_panel().height<700);
    ctx.request_app=NULL;
    char long_name[256];memset(long_name,'W',255);long_name[255]=0;test_wrapped[0]=0;
    assert(draw_wrapped_name(NULL,long_name,176)+104<870);assert(!strcmp(test_wrapped,long_name));
    for(int i=0;i<80;i++){memcpy(long_name+i*3,"书",3);}long_name[240]=0;test_wrapped[0]=0;
    assert(draw_wrapped_name(NULL,long_name,176)+104<870);assert(!strcmp(test_wrapped,long_name));
    scan_shelf(&ctx);s_view=BULK;toggle_selection(0);toggle_selection(14);assert(selected_count()==2);
    s_sort_mode=BOOK_SHELF_SORT_RECENT;book_shelf_categories_set_sort(&s_shelf_categories,true);sort_shelf(&ctx);
    assert(shelf_query().recent_sort&&selected_count()==2);select_page(1);assert(selected_count()==9);
    ctx.leaf=2;strcpy(s_query,"book");search_begin();strcpy(s_search_draft,"bad");search_finish(&ctx,false);
    assert(ctx.leaf==2&&!strcmp(s_query,"book")&&selected_count()==9);
    search_begin();assert(on_key(&ctx,UI_KEY_3)==APP_REDRAW_PAGE&&ctx.leaf==2&&s_view==BULK);
    search_begin();assert(on_key(&ctx,UI_KEY_1)==APP_REDRAW_PAGE&&ctx.leaf==2&&s_view==BULK);
    s_batch_confirm=true;assert(on_key(&ctx,UI_KEY_3)==APP_REDRAW_PAGE&&!s_batch_confirm&&ctx.leaf==2);
    s_batch_confirm=true;assert(on_key(&ctx,UI_KEY_1)==APP_REDRAW_PAGE&&!s_batch_confirm&&ctx.leaf==2);
    search_begin();strcpy(s_search_draft,"book001");search_finish(&ctx,true);assert(!selected_count()&&s_visible_count==1);
    search_begin();memset(s_search_draft,'x',64);s_search_draft[64]=0;ui_text_edit_place(&s_search_input,64);
    assert(!ui_text_edit_insert(&s_search_input,"a"));assert(ui_text_edit_backspace(&s_search_input));
    assert(strlen(s_search_draft)==63);s_search_draft[0]=0;search_finish(&ctx,false);
    // 分类选择跨搜索保留；旧文件批量管理仍按原契约清选择。/ Classification selections survive search; legacy file batches still clear them.
    s_view=SHELF;s_shelf_selecting=true;toggle_selection(0);unsigned classified_count=selected_count();
    search_begin();strcpy(s_search_draft,"no-matching-title");search_finish(&ctx,true);
    assert(selected_count()==classified_count&&!s_visible_count&&s_view==SHELF);
    s_shelf_selecting=false;s_view=CATEGORIES;strcpy(s_category_ui.query,"原搜索");s_category_ui.review=true;s_category_ui.page=2;
    search_begin();strcpy(s_search_draft,"新搜索");search_finish(&ctx,false);
    assert(s_view==CATEGORIES&&!strcmp(s_category_ui.query,"原搜索")&&s_category_ui.review&&s_category_ui.page==2);
    search_begin();strcpy(s_search_draft,"新搜索");search_finish(&ctx,true);
    assert(s_view==CATEGORIES&&!strcmp(s_category_ui.query,"新搜索")&&!s_category_ui.review&&!s_category_ui.page&&selected_count()==classified_count);
    strcpy(s_query,"");refresh_search_matches();sort_shelf(&ctx);clear_selection();s_view=BULK;toggle_selection(0);toggle_selection(1);
    s_batch_confirm=true;calls=test_delete_calls;EpdRect bc=bulk_confirm_btn_rect(0);batch_action(&ctx,bc.x+10,bc.y+10);assert(!s_batch_confirm&&test_delete_calls==calls);
    s_batch_kind=BATCH_DELETE;test_removed=false;test_delete_error=ESP_FAIL;batch_apply(&ctx);assert(selected_count()==2);
    assert(!strcmp(s_batch_message,"完成 0 · 未删 2 · 待清进度 0")&&!strcmp(test_shelf_stage,"remove_file"));
    test_removed=true;batch_apply(&ctx);assert(selected_count()==2);
    assert(!strcmp(s_batch_message,"完成 0 · 未删 0 · 待清进度 2")&&!strcmp(test_shelf_stage,"forget_progress"));
    calls=test_delete_calls;hide_revision=book_store_revision();
    s_batch_kind=BATCH_UNSHELF;batch_apply(&ctx);
    assert(!strcmp(s_batch_message,"移出 0 · 隐藏失败 0 · 待清进度 2")&&selected_count()==2&&s_delete_retries);
    assert(calls==test_delete_calls&&hide_revision==book_store_revision());
    s_batch_kind=BATCH_DELETE;
    calls=test_delete_calls;test_forget_error=0;batch_apply(&ctx);assert(!selected_count()&&test_delete_calls==calls&&s_count==63);
    scan_shelf(&ctx);clear_selection();toggle_selection(0);toggle_selection(1);test_mixed=true;
    batch_apply(&ctx);assert(s_count==64&&selected_count()==1&&s_shelf[0].removed);
    calls=test_delete_calls;batch_apply(&ctx);assert(s_count==63&&!selected_count()&&test_delete_calls==calls);
    // 保存失败的 A 不应因无关 B 变动而丢失。/ An unrelated B change must retain A's failed save.
    strcpy(s_path,"/sdcard/books/a.txt");s_text="text";s_page=2;s_checkpoint.unsaved=8;
    assert(reader_progress_reserve(s_path));reader_progress_mark_latest(s_path);test_save_error=-1;save_progress();
    book_on_exit(&ctx);assert(book_progress_forget("/sdcard/books/b.txt")==ESP_OK);book_store_notify_changed();on_enter(&ctx);
    assert(test_layout_text_ink);
    assert(reader_progress_restore("/sdcard/books/a.txt",s_file_size,&restored)&&restored.byte_off==200);
    test_save_error=0;calls=test_save_calls;retry_progress();assert(test_save_calls==calls+1&&!s_checkpoint.failed);
    // 同路径替换即使 NVS 清理失败，也不能回写旧进度。/ Replacing A must not restore stale progress even when cleanup fails.
    strcpy(s_path,"/sdcard/books/a.txt");s_text="text";s_checkpoint.unsaved=8;assert(reader_progress_reserve(s_path));
    reader_progress_mark_latest(s_path);test_save_error=-1;save_progress();book_on_exit(&ctx);
    test_forget_error=-1;assert(book_progress_forget("/sdcard/books/a.txt")!=ESP_OK);book_store_notify_changed();
    on_enter(&ctx);assert(!pending_find("/sdcard/books/a.txt"));test_save_error=0;
    calls=test_save_calls;retry_progress();assert(test_save_calls==calls);test_forget_error=0;
    // 文件删除后清理失败，切页回来仍可重试。/ Cleanup after deletion remains retryable across page exits.
    scan_shelf(&ctx);s_managed=s_shelf[0];s_view=MANAGE;s_delete_confirm=true;s_file_removed=false;
    test_mixed=false;test_removed=true;test_delete_error=-1;manage_apply(&ctx);
    assert(s_file_removed);assert(unlink(s_managed.path)==0);
    book_on_exit(&ctx);on_enter(&ctx);scan_shelf(&ctx);
    bool found_retry=false;
    for(int i=0;i<s_count;i++)if(!strcmp(s_shelf[i].path,s_managed.path)){found_retry=s_shelf[i].removed;}
    assert(found_retry);
    s_view=MANAGE;calls=test_delete_calls;test_forget_error=0;manage_apply(&ctx);
    assert(s_view==SHELF&&test_delete_calls==calls);
    // 批量失败记录同样跨页存活，重试仅清元数据。/ Batch cleanup retries also survive exits without repeating unlink.
    scan_shelf(&ctx);clear_selection();toggle_selection(0);toggle_selection(1);s_batch_kind=BATCH_DELETE;
    batch_apply(&ctx);assert(selected_count()==2&&s_delete_retries);
    for(int i=0;i<s_count;i++)if(s_shelf[i].removed)assert(unlink(s_shelf[i].path)==0);
    book_on_exit(&ctx);on_enter(&ctx);scan_shelf(&ctx);
    int retry_count=0;
    for(int i=0;i<s_count;i++)if(s_shelf[i].removed){s_shelf[i].selected=true;++retry_count;}
    assert(retry_count==2);calls=test_delete_calls;batch_apply(&ctx);
    assert(!s_delete_retries&&test_delete_calls==calls&&!selected_count());
    // 首页指定的书籍无需先扫描或绘制书架。/ Home's requested book opens before a shelf scan.
    snprintf(s_requested_open,sizeof(s_requested_open),"%s/book010.txt",test_roots[0].path);
    s_requested_open_home=true;s_shelf_cache_valid=false;calls=test_open_calls;
    on_enter(&ctx);
    assert(test_open_calls==calls+1&&s_view==READING&&!s_scan_pending&&s_reader_return_home);
    // 直开失败停留在书架时，若介质已就绪应立即扫描，不让弹窗盖在 0 本书背景上。
    // When a direct open fails on the shelf and media is ready, populate the shelf immediately behind the modal.
    snprintf(s_requested_open,sizeof(s_requested_open),"%s/book010.txt",test_roots[0].path);
    s_requested_open_home=true;s_shelf_cache_valid=false;test_open_fail=true;test_sd_err=ESP_OK;
    on_enter(&ctx);
    assert(s_view==SHELF&&s_open_error[0]&&!s_scan_pending&&s_visible_count>0);
    s_open_error[0]=0;
    snprintf(s_requested_open,sizeof(s_requested_open),"%s/book010.txt",test_roots[0].path);
    s_requested_open_home=true;s_shelf_cache_valid=false;test_sd_err=ESP_ERR_NOT_FINISHED;
    on_enter(&ctx);
    assert(s_view==SHELF&&s_open_error[0]&&s_scan_pending&&s_visible_count==0);
    s_open_error[0]=0;test_open_fail=false;test_sd_err=ESP_OK;
    snprintf(s_requested_open,sizeof(s_requested_open),"%s/book010.txt",test_roots[0].path);
    s_requested_open_home=true;s_shelf_cache_valid=false;on_enter(&ctx);
    assert(s_view==READING&&!s_scan_pending&&s_reader_return_home);
    test_nav_target=-1;s_text="body";
    assert(on_key_long(&ctx,UI_KEY_2)==APP_REDRAW_FULL&&test_nav_target==-1&&s_view==READING);
    ctx.acc=&ctx;s_motion.sensor_on=test_sensor_powered=test_sensor_sleep_fail=true;
    s_motion.touch_ms=123;s_motion.gate.ready=true;
    book_on_exit(&ctx);assert(!s_reader_return_home&&s_motion.sensor_on&&s_motion.cfg_pending&&!s_motion.gate.ready&&!s_motion.touch_ms);
    test_sensor_sleep_fail=false;book_on_exit(&ctx);assert(!s_motion.sensor_on&&!test_sensor_powered);
    ctx.acc=NULL;
    s_view=READING;test_nav_target=-1;s_text="body";
    assert(on_key_long(&ctx,UI_KEY_2)==APP_REDRAW_FULL&&test_nav_target==-1&&s_view==READING);
    // 屏幕返回仍回来源，中键长按始终全刷。/ Screen back returns to source; middle holds always refresh.
    assert(reader_return(&ctx)==APP_REDRAW_PAGE&&s_view==SHELF);
    s_view=READING;s_text="text";test_hold_refresh=true;test_nav_target=-1;
    s_reader_return_home=true;s_reader_panel=READER_PANEL_TOOLS;s_reader_slider=0;
    s_reader_footer_pending=s_reader_image_refresh_pending=s_water_turn_pending=s_reader_cleanup=true;
    s_turns=4;s_du_count=2;
    assert(on_key_long(&ctx,UI_KEY_2)==APP_REDRAW_FULL&&test_nav_target==-1&&s_view==READING);
    assert(s_reader_panel==READER_PANEL_NONE&&s_reader_slider==-1);
    assert(!s_reader_footer_pending&&!s_reader_image_refresh_pending&&!s_water_turn_pending&&!s_reader_cleanup&&!s_turns&&!s_du_count);
    test_hold_refresh=false;s_reader_return_home=false;
    s_reader_panel=READER_PANEL_TOOLS;s_page=1;
    // 阅读设置移除了电源键翻页行，开关序号改为 0 状态栏、1 关闭书内图片、2 竖排。
    // The reading sheet dropped its power-turn row: option 0 is the status bar, 1 in-book images
    // and 2 vertical text.
    assert(apply_reader_option(&ctx,0)==APP_REDRAW_PAGE&&!test_reader_statusbar&&s_page==1);
    assert(on_key_long(&ctx,UI_KEY_2)==APP_REDRAW_FULL);
    assert(apply_reader_option(&ctx,1)==APP_REDRAW_PAGE&&test_hide_images&&!test_images_visible&&s_page==1);
    assert(test_image_preparations==2&&test_reflows==2);
    test_reflow_failures=1;
    assert(apply_reader_option(&ctx,1)==APP_REDRAW_PAGE&&test_hide_images&&!test_images_visible&&s_page==1);
    assert(test_reflows==4&&test_image_preparations==2);
    assert(apply_reader_option(&ctx,1)==APP_REDRAW_PAGE&&!test_hide_images&&test_images_visible&&s_page==1);
    // 上游此断言与其单动作语义矛盾（标志为假仍期待回首页）；按真实语义：标志为假回书架。
    // Upstream's assert contradicts its single-action semantics (a false flag cannot go home);
    // the true behavior: a false flag returns to the shelf, a true one to home.
    test_hold_action=APP_READER_KEY_HOME;test_nav_target=-1;
    assert(on_key_long(&ctx,UI_KEY_2)==APP_REDRAW_PAGE&&test_nav_target==-1&&s_view==SHELF);
    s_view=READING;
    s_reader_return_home=true;
    assert(on_key_long(&ctx,UI_KEY_2)==APP_REDRAW_NONE && test_nav_target==0);
    s_reader_return_home=false;
    test_hold_action=APP_READER_KEY_REFRESH;
    test_hold_refresh=test_power_turn=false;test_reader_statusbar=true;
    s_view=TOC;s_toc_jump_open=true;s_toc_jump_percent=50;
    assert(on_key(&ctx,UI_KEY_1)==APP_REDRAW_AREA&&s_toc_jump_percent==45);
    assert(on_key(&ctx,UI_KEY_3)==APP_REDRAW_AREA&&s_toc_jump_percent==50);
    assert(on_key(&ctx,UI_KEY_2)==APP_REDRAW_AREA&&!s_toc_jump_open);
    // 目录统一切系统字形；返回正文与长按返回都恢复阅读字形。
    // TOC switches to the system face; both return paths restore the reader face.
    const int font_reflows_before=test_reflows;
    s_text="body";s_font_layout=(reader_font_layout_t){.path="reader.ttf",.key=test_reader_layout_key};
    set_reader_view(TOC);assert(test_system_face&&!test_draw_locked);
    assert(on_key(&ctx,UI_KEY_2)==APP_REDRAW_PAGE&&s_view==READING&&!test_system_face&&test_reflows==font_reflows_before);
    set_reader_view(TOC);
    assert(on_key_long(&ctx,UI_KEY_2)==APP_REDRAW_PAGE&&s_view==READING&&!test_system_face&&test_reflows==font_reflows_before);
    // 目录期间真正换了字体布局，返回时在推屏前根据文本锚点重排一次。
    // A real layout change during TOC reflows around the byte anchor before returning to presentation.
    s_page=1;s_jump_page=1;s_jump_offset=145;
    set_reader_view(TOC);++test_reader_layout_key;
    assert(on_key(&ctx,UI_KEY_2)==APP_REDRAW_PAGE&&s_view==READING&&test_reflows==font_reflows_before+1);
    assert(!reader_sync_font_layout(false)&&reader_page_offset(s_page)==145);
    on_font_changed(&ctx);
    assert(test_reflows==font_reflows_before+2&&!reader_sync_font_layout(false)&&reader_page_offset(s_page)==145);
    s_jump_offset=SIZE_MAX;
    s_text=NULL;set_reader_view(TOC);
    assert(on_key(&ctx,UI_KEY_2)==APP_REDRAW_PAGE&&s_view==SHELF&&test_system_face);
    s_view=READING;s_text="body";
    test_keys[0]=APP_READER_KEY_PREV;test_keys[1]=APP_READER_KEY_TOOLS;test_keys[2]=APP_READER_KEY_NEXT;
    assert(on_key(&ctx,UI_KEY_1)==APP_REDRAW_NONE && test_turn_direction==-1);
    assert(on_key(&ctx,UI_KEY_3)==APP_REDRAW_NONE && test_turn_direction==1);
    s_reader_panel=READER_PANEL_NONE;assert(on_key(&ctx,UI_KEY_2)==APP_REDRAW_PAGE && s_reader_panel==READER_PANEL_TOOLS);
    assert(on_key(&ctx,UI_KEY_2)==APP_REDRAW_PAGE && s_reader_panel==READER_PANEL_NONE);
    test_keys[0]=APP_READER_KEY_HOME;test_keys[1]=APP_READER_KEY_TOOLS;test_keys[2]=APP_READER_KEY_TOOLS;
    assert(on_key(&ctx,UI_KEY_2)==APP_REDRAW_PAGE && s_reader_panel==READER_PANEL_TOOLS);
    s_reader_panel=READER_PANEL_NONE;
    assert(on_key(&ctx,UI_KEY_3)==APP_REDRAW_PAGE && s_reader_panel==READER_PANEL_TOOLS);
    assert(on_key_long(&ctx,UI_KEY_2)==APP_REDRAW_FULL && s_reader_panel==READER_PANEL_NONE);
    // 时间判定由 loop 套件覆盖；页面接收已经判定的动作。/ The loop suite checks timing; the page receives resolved actions.
    // 单动作语义：HOME 跟随来路标志。这里验证按键映射生效，置位标志再回首页。
    // Single-action semantics: HOME follows the origin flag. Set it so the mapping goes home.
    s_reader_return_home=true;test_nav_target=-1;
    assert(on_key(&ctx,UI_KEY_1)==APP_REDRAW_NONE && test_nav_target==0);
    s_reader_return_home=false;
    s_view=READING;assert(reader_key_action(&ctx,APP_READER_KEY_NONE)==APP_REDRAW_NONE);
    assert(reader_key_action(&ctx,APP_READER_KEY_REFRESH)==APP_REDRAW_FULL);
    // 蓝牙翻页、词典优先级及横屏提示拦截通过真实页面入口验证。
    // Exercise turns, selection precedence and landscape gating through the actual BLE page entry.
    test_turn_direction=0;
    assert(app_book_remote_action(&ctx,APP_READER_KEY_PREV)==APP_REDRAW_NONE&&test_turn_direction==-1);
    s_dictionary_selection.active=true;test_turn_direction=0;
    assert(app_book_remote_action(&ctx,APP_READER_KEY_NEXT)==APP_REDRAW_PAGE&&!test_turn_direction&&!s_dictionary_selection.active);
    assert(app_book_remote_action(&ctx,APP_READER_KEY_REFRESH)==APP_REDRAW_FULL);
    s_landscape_notice_open=true;
    assert(app_book_remote_action(&ctx,APP_READER_KEY_REFRESH)==APP_REDRAW_NONE);
    assert(app_book_remote_action(&ctx,APP_READER_KEY_NEXT)==APP_REDRAW_NONE&&!test_turn_direction);
    const int before_ble_light=test_frontlight_applies;
    assert(app_book_remote_action(&ctx,APP_READER_KEY_FRONTLIGHT)==APP_REDRAW_NONE&&test_frontlight_applies==before_ble_light+1);
    s_landscape_notice_open=false;
    // 触摸开关沿真实三键短按、长按和双击入口分发，恢复逻辑由专项回归覆盖。
    // Route touch toggles through real short/hold/double callbacks; dedicated tests cover recovery.
    s_reader_panel=READER_PANEL_NONE;
    for(int key=UI_KEY_1;key<=UI_KEY_3;++key){
        test_keys[key-UI_KEY_1]=APP_READER_KEY_TOUCH;
        assert(on_key(&ctx,key)==APP_REDRAW_PAGE);
    }
    test_hold_action=APP_READER_KEY_TOUCH;assert(on_key_long(&ctx,UI_KEY_2)==APP_REDRAW_PAGE);
    assert(reader_key_action(&ctx,APP_READER_KEY_TOUCH)==APP_REDRAW_PAGE&&touch_toggles==5);
    free(s_shelf);book_shelf_categories_dispose(&s_shelf_categories);book_shelf_categories_dispose(&s_scan_categories);
    while(s_pending)pending_discard(s_pending->path);
    for(int i=0;i<65;i++){char path[340];snprintf(path,sizeof(path),"%s/book%03d.txt",test_roots[0].path,i);unlink(path);}rmdir(test_roots[0].path);
    s_view=SHELF;
    strcpy(s_message,"文件结构异常，或资源超出上限");
    show_open_error();
    assert(!s_message[0]&&open_error_input_owned(&ctx));
    uint8_t modal_fb=0;
    draw_open_error(&modal_fb);
    assert(test_modal_labels==3&&test_modal_inverted);
    EpdRect confirm=open_error_button();
    assert(open_error_gesture(&(ui_gesture_event_t){UI_GESTURE_TAP,12,12})==APP_REDRAW_NONE);
    assert(open_error_gesture(&(ui_gesture_event_t){UI_GESTURE_SWIPE_L,confirm.x,confirm.y})==APP_REDRAW_NONE);
    assert(on_key(&ctx,UI_KEY_3)==APP_REDRAW_NONE&&on_key_long(&ctx,UI_KEY_2)==APP_REDRAW_NONE);
    assert(open_error_input_owned(&ctx));
    assert(open_error_gesture(&(ui_gesture_event_t){UI_GESTURE_TAP,confirm.x,confirm.y})==APP_REDRAW_PAGE);
    assert(!open_error_input_owned(&ctx));
    show_open_error();
    assert(on_key(&ctx,UI_KEY_2)==APP_REDRAW_PAGE&&!open_error_input_owned(&ctx));
    test_idle_progress();
    test_txt_reopen_progress();
    test_jump_progress();
    test_close_progress();
    test_native_checkpoint();
    puts("book_ui_host_test: PASS");
}
'''
from reader_session_test_state import position_state
unit = position_state(page=0, file_size=1000, native_checkpoint=True) + checkpoint_types() + unit
with tempfile.TemporaryDirectory() as tmp:
    c = Path(tmp) / "test.c"
    exe = Path(tmp) / "test"
    c.write_text(unit.replace("SHELF_CONTEXT_DECLARATIONS",cover_declarations())+cover_implementation(), encoding="utf-8")
    if platform.system() == "Windows": exe = exe.with_suffix(".exe")
    subprocess.run(["gcc", "-std=c11", "-D_POSIX_C_SOURCE=200809L", "-Wall", "-Wextra", "-Werror", "-Wno-unused-variable",
                    "-Wno-unused-function", "-fsanitize=address,undefined", "-I", str(source.parents[2] / "tools/shelf_categories_host_stubs"), "-I", str(source.parents[2] / "tools/book_source_host_stubs"), "-I", str(source.parents[2] / "components/book_search/include"), "-I", str(source.parents[1] / "ui"), "-I", str(source.parents[1] / "book"),
                    str(c), str(source.parents[2] / "components/book_search/book_search.c"), str(source.parents[1] / "book/book_shelf_category_state.c"), str(source.parents[1] / "book/book_collection.c"), str(source.parents[1] / "book/book_shelf_model.c"), str(source.parents[1] / "ui/ui_text_edit.c"), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
