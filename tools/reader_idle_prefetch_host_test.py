#!/usr/bin/env python3
"""中文：真实线程验证推屏重叠预绘、逐行交还与连续翻页复用。/ English: Real-thread checks of overlapped prefetch, row handoff and rapid-turn reuse.
SPDX-License-Identifier: Apache-2.0
"""
from pathlib import Path
import subprocess,tempfile
from home_cover_cache_host_test import function
root=Path(__file__).resolve().parents[1];book=root/'main/apps/app_book.c'
unit=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdatomic.h>
#include <pthread.h>
#include <time.h>
#include "memory_manager.h"
typedef struct{int x,y,width,height;}EpdRect;
typedef struct{bool touched;}touch_t;
typedef struct{bool consumed,request_app,request_menu,request_return;touch_t *touch;int64_t now_ms;bool (*input_pending)(void);}app_ctx_t;
typedef struct{uint32_t generation;size_t page,offset;bool started;}book_layout_draw_cursor_t;
enum{READING,SHELF,READER_PANEL_NONE,READER_PANEL_FONT};
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
#define portMAX_DELAY 999999
#define pdTRUE 1
#define pdPASS 1
typedef struct{pthread_mutex_t lock;pthread_cond_t cond;unsigned value;}sem_t;
typedef sem_t* SemaphoreHandle_t;
typedef struct{pthread_t thread;sem_t notify;void(*run)(void*);bool quit;}task_t;
typedef task_t* TaskHandle_t;
static _Thread_local task_t *current_task;
static bool fail_task,fail_sem;
static void sem_init(sem_t *s,unsigned value){pthread_mutex_init(&s->lock,NULL);pthread_cond_init(&s->cond,NULL);s->value=value;}
static SemaphoreHandle_t semaphore(unsigned value){if(fail_sem)return NULL;sem_t *s=malloc(sizeof(*s));assert(s);sem_init(s,value);return s;}
static SemaphoreHandle_t xSemaphoreCreateMutex(void){return semaphore(1);}
static SemaphoreHandle_t xSemaphoreCreateBinary(void){return semaphore(0);}
static int xSemaphoreTake(sem_t *s,int timeout){pthread_mutex_lock(&s->lock);while(!s->value&&timeout)pthread_cond_wait(&s->cond,&s->lock);bool ok=s->value!=0;if(ok)--s->value;pthread_mutex_unlock(&s->lock);return ok;}
static void xSemaphoreGive(sem_t *s){pthread_mutex_lock(&s->lock);++s->value;pthread_cond_signal(&s->cond);pthread_mutex_unlock(&s->lock);}
static void vSemaphoreDelete(sem_t *s){pthread_cond_destroy(&s->cond);pthread_mutex_destroy(&s->lock);free(s);}
static unsigned ulTaskNotifyTake(int clear,int timeout){assert(clear==1&&timeout==portMAX_DELAY);task_t *t=current_task;pthread_mutex_lock(&t->notify.lock);while(!t->notify.value&&!t->quit)pthread_cond_wait(&t->notify.cond,&t->notify.lock);if(t->quit){pthread_mutex_unlock(&t->notify.lock);pthread_exit(NULL);}unsigned n=t->notify.value;t->notify.value=0;pthread_mutex_unlock(&t->notify.lock);return n;}
static void *task_start(void *p){current_task=p;current_task->run(NULL);return NULL;}
static int xTaskCreatePinnedToCore(void(*run)(void*),const char *name,int stack,void *arg,int priority,task_t **out,int core){assert(!strcmp(name,"book_prep")&&stack==20480&&!arg&&priority==3&&core==1);if(fail_task)return 0;task_t *t=calloc(1,sizeof(*t));assert(t);sem_init(&t->notify,0);t->run=run;*out=t;assert(!pthread_create(&t->thread,NULL,task_start,t));return pdPASS;}
static void xTaskNotifyGive(task_t *task){xSemaphoreGive(&task->notify);}
static void vTaskDelete(task_t *task){pthread_mutex_lock(&task->notify.lock);task->quit=true;pthread_cond_signal(&task->notify.cond);pthread_mutex_unlock(&task->notify.lock);pthread_join(task->thread,NULL);pthread_mutex_destroy(&task->notify.lock);pthread_cond_destroy(&task->notify.cond);free(task);}
static struct {bool active;} s_dictionary_selection;
typedef struct{bool active;}reader_sweep_t;
static reader_sweep_t s_sweep;
static int s_view=READING,s_reader_panel=READER_PANEL_NONE;static const char *s_text="text";
static bool s_toolbar,s_clear_confirm,s_landscape_notice_open;
static uint32_t generation=1;
static unsigned face,requested_face,work,allocs;static bool fail_alloc,fail_draw,wallpaper,images;
static size_t free_space=4u*1024u*1024u;
static size_t heap_caps_get_free_size(int caps){assert(caps==3);return free_space;}
enum {RE_DOC_EPUB=1,READER_PANEL_TOOLS=12,E0470_TURN_LTR=0,UI_HL_MENU_NONE=0};
typedef struct re_doc {int format;} re_doc_t;
static re_doc_t neighbor={0};
static struct {bool open;} s_dictionary_view;
static struct {int mode;} s_highlight_menu;
static char s_reader_notice[2];
static bool s_reader_turn_pending,s_reader_turn_backward,comic;
static bool s_prefetch_reverse_edge;
static int64_t s_last_turn_ms;
static unsigned slice_index,slices;
static const re_doc_t *reader_session_document(const reader_session_t *s){assert(s==&s_reader_session);return &neighbor;}
static bool book_is_epub_comic(void){return comic;}
static size_t book_chapter_count(void){return 10;}
static bool reader_chapter_jump_target(int dir,size_t *nav,size_t *target){assert(!nav&&dir==1);*target=7;return true;}
static bool book_layout_slice_info(uint32_t *index,uint32_t *count,uint32_t *base){assert(!base);*index=slice_index;*count=slices;return slices!=0;}
static uint16_t expected_fragment;
static bool expected_last;
static size_t page_count=500;
static bool book_layout_can_prefetch_page(size_t page){return page<500;}
static bool reader_art_cached_ready(size_t chapter,size_t page){assert(chapter==s_chapter&&page<page_count);return !images;}
static unsigned edge_warms;
static unsigned tools_warms;
static bool pending, s_chapter_scrubber_open;
static int64_t s_tools_neighbor_due_ms;
static bool input_pending(void){return pending;}
static bool book_layout_warm_neighbor(const struct re_doc *doc,uint16_t fragment,bool last,EpdRect rect,int px,
                                      uint8_t *scratch,bool (*stop)(void *),void *ctx){
 assert(!current_task && ctx && !scratch && !stop(ctx));
 assert(doc==&neighbor&&fragment==expected_fragment&&last==expected_last&&rect.width==3&&px==48);
 if(s_reader_panel==READER_PANEL_TOOLS){
  ++tools_warms;pending=true;assert(stop(ctx));pending=false;return false;
 }
 ++edge_warms;return true;
}
static bool book_layout_neighbor_ready(const re_doc_t *doc,uint16_t fragment,EpdRect body,int px){
 assert(doc==&neighbor&&fragment==expected_fragment&&body.width==3&&px==48);return false;
}
static bool reader_images_hidden(void){return false;}
typedef struct{const char *src;int width,height;}book_layout_neighbor_art_t;
static size_t book_layout_neighbor_page_images(const re_doc_t *doc,uint16_t fragment,bool last,
                                               book_layout_neighbor_art_t *out,size_t cap){
 assert(doc==&neighbor&&fragment==expected_fragment&&!last&&out&&cap==4);return 0;
}
static int reader_art_predecode_cached(size_t chapter,const char *src,int w,int h,bool (*stop)(void *),void *ctx){
 (void)chapter;(void)src;(void)w;(void)h;(void)stop;(void)ctx;assert(0);return -1;
}
static void book_layout_discard_neighbor(void){}
static size_t fb_bytes(void){return 128;}
static size_t book_layout_page_count(void){return page_count;}
static uint32_t book_layout_generation(void){return generation;}
static const char *app_settings_book_background_path(void){return wallpaper?"wallpaper":"";}
static EpdRect body_rect(void){return(EpdRect){1,2,3,4};}
static void *heap_caps_aligned_alloc(size_t align,size_t n,int caps){assert(align==16&&caps==3);++allocs;return fail_alloc?NULL:malloc(n);}
void *mm_alloc(mm_owner_t owner,mm_pool_t pool,size_t bytes,size_t alignment,size_t reserve){assert(owner==MM_OWNER_READER&&pool==MM_POOL_PSRAM);return free_space>=bytes&&free_space-bytes>=reserve?heap_caps_aligned_alloc(alignment,bytes,3):NULL;}
bool mm_free(void *p){free(p);return true;}
static atomic_llong fake_us;
static int64_t esp_timer_get_time(void){return atomic_fetch_add(&fake_us,1000);}
static pthread_mutex_t row_lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t row_cond=PTHREAD_COND_INITIALIZER;
static bool gate_rows,fail_stage;
static unsigned remaining_stage;
static int book_layout_prefetch_step(size_t page){(void)page;if(fail_stage)return -1;if(!remaining_stage)return 1;--remaining_stage;return 0;}
static unsigned row_entries,row_permits;
static int book_layout_draw_slice(uint8_t *fb,size_t page,EpdRect area,int px,book_layout_draw_cursor_t *cursor){
 (void)area;assert(px==48&&(page==s_page+1||page==s_page||page+1==s_page));if(fail_draw)return -1;
 if(cursor->generation&&cursor->generation!=generation)return -1;
 if(cursor->offset==36)return 1;
 pthread_mutex_lock(&row_lock);++row_entries;pthread_cond_broadcast(&row_cond);
 while(gate_rows&&!row_permits)pthread_cond_wait(&row_cond,&row_lock);
 if(gate_rows)--row_permits;
 pthread_mutex_unlock(&row_lock);
 cursor->generation=generation;cursor->page=page;cursor->started=true;
 assert(cursor->offset<36);fb[cursor->offset]=(uint8_t)(page+cursor->offset+face);++cursor->offset;++work;
 return cursor->offset==36;
}
static int s_px=48;
static int s_night_prep_dir=1;
static bool night;
static bool reader_night_active(void){return night;}
'''
unit += (root/'main/book/reader_prefetch.c').read_text() + '\n'
unit+=r'''
typedef struct { bool mounted; } board_sd_info_t;
enum { ESP_ERR_NOT_FINISHED=1, ESP_ERR_INVALID_STATE=2 };
static esp_err_t board_sd_get_info(board_sd_info_t *info){info->mounted=true;return 0;}
static void board_sd_start_probe(void){assert(0);}
static bool app_font_retry_active(void){bool changed=face!=requested_face;face=requested_face;return changed;}
'''
unit+=function('app_media_retry_font',root/'main/app/app_media.c')+'\n'
for name in ['lock_draw','unlock_draw','invalidate_prep','reader_prefetch_target','reader_neighbor_allowed','reader_reverse_edge','kick_prep',
             'idle_input_pending','reader_prefetch_tools_presented','reader_prefetch_tools_idle','reader_prefetch_neighbor_idle','reader_prefetch_idle']:
 if name=='reader_prefetch_target': unit+='#define ESP_PLATFORM 1\n'
 if name=='idle_input_pending':
  src=book.read_text();end=src.index('} s_idle_neighbor;')+len('} s_idle_neighbor;')
  unit+=src[src.rindex('static struct {',0,end):end]+'\n'
 unit+=function(name,book)+'\n'
 if name=='reader_prefetch_idle': unit+='#undef ESP_PLATFORM\n'
present=function('present',book)
assert present.index('reader_prefetch_end(prep);') < present.index('reader_prefetch_tools_presented(err == EPD_DRAW_SUCCESS);')
assert 'reader_prefetch_resume(s_reader_session.position.page)' in function('paint_reading',book)
unit+=r'''
static void finish_scan(void){
 assert(kick_prep());
 assert(xSemaphoreTake(s_prep_done,portMAX_DELAY));xSemaphoreGive(s_prep_done);
 reader_prefetch_end(true);s_reader_turn_pending=false;
}
static void check_edge_frame(size_t page){
 const uint8_t *frame=reader_prefetch_frame(page);assert(frame);
 for(unsigned row=0;row<36;++row)assert(frame[row]==(uint8_t)(page+row+face));
}
static void destroy_worker(void){if(s_prep_task){vTaskDelete(s_prep_task);s_prep_task=NULL;}if(s_prep_done){vSemaphoreDelete(s_prep_done);s_prep_done=NULL;}if(s_draw_lock){vSemaphoreDelete(s_draw_lock);s_draw_lock=NULL;}}
static void wait_row(unsigned count){pthread_mutex_lock(&row_lock);while(row_entries<count)pthread_cond_wait(&row_cond,&row_lock);pthread_mutex_unlock(&row_lock);}
static void *end_presentation(void *unused){(void)unused;reader_prefetch_end(true);return NULL;}
// 用每行像素区分当前字体；分别从半成品和完整帧触发真实的介质重试入口。
// Mark each row with its face and exercise media retry on both partial and completed frames.
static void check_face_retry(bool complete){
 const size_t page=s_page+1;
 fail_task=true; wallpaper=true;
 assert(!kick_prep()); reader_prefetch_work_idle(page);
 assert(s_prep_cursor.started&&!reader_prefetch_frame(page));
 if(complete)assert(reader_prefetch_resume(page));
 unsigned rows=work; uint8_t *buffer=s_next_fb;
 assert(!app_media_retry_font(false));
 assert(complete ? reader_prefetch_frame(page)==buffer : s_prep_cursor.offset>0);
 requested_face+=40;
 assert(app_media_retry_font(false));
 assert(!reader_prefetch_frame(page)&&!reader_prefetch_resume(page));
 reader_prefetch_work_idle(page);assert(work==rows);
 assert(!kick_prep()); reader_prefetch_work_idle(page);assert(reader_prefetch_resume(page));
 assert(work==rows+36&&reader_prefetch_frame(page)==buffer);
 for(unsigned row=0;row<36;++row)assert(buffer[row]==(uint8_t)(page+row+face));
 assert(!app_media_retry_font(false)&&reader_prefetch_frame(page)==buffer);
 invalidate_prep();fail_task=false;wallpaper=false;
}
int main(void){touch_t touch={0};app_ctx_t ctx={.touch=&touch};
 free_space=BOOK_PREP_RESERVE;assert(!kick_prep()&&!s_next_fb&&!s_prep_task);
 free_space=4u*1024u*1024u;fail_alloc=true;assert(!kick_prep()&&!s_next_fb);fail_alloc=false;
 fail_sem=true;assert(!kick_prep()&&!s_prep_done&&!s_draw_lock&&!s_prep_task);fail_sem=false;
 fail_task=true;assert(!kick_prep()&&s_next_fb&&!s_prep_task);fail_task=false;
 // 确定性地阻塞第二行，推屏结束只交还该行，不能等待整页。
 // Gate the second row: output completion hands back that row, never the rest of the page.
 pthread_mutex_lock(&row_lock);gate_rows=true;row_permits=1;pthread_mutex_unlock(&row_lock);
 assert(kick_prep());wait_row(2);assert(work==1&&s_next_page==-1);
 assert(!reader_prefetch_trim()&&s_next_fb);
 pthread_t end;assert(!pthread_create(&end,NULL,end_presentation,NULL));
 while(!atomic_load(&s_prep_stop)){}
 pthread_mutex_lock(&row_lock);row_permits=1;pthread_cond_broadcast(&row_cond);pthread_mutex_unlock(&row_lock);
 pthread_join(end,NULL);assert(work==2&&s_next_page==-1&&s_prep_cursor.offset==2);
 pthread_mutex_lock(&row_lock);gate_rows=false;pthread_mutex_unlock(&row_lock);
 // 连按命中部分预绘时只画余下34行，不能丢弃已有两行。
 // A rapid turn completes only 34 remaining rows, preserving the two rows already prepared.
 ++s_page;lock_draw();assert(reader_prefetch_resume(s_page));unlock_draw();assert(work==36&&s_next_page==1);
 for(unsigned row=0;row<36;++row)assert(s_next_fb[row]==(uint8_t)(1+row));
 // 40次连续翻页：模拟每次同步推屏时让预绘完成，下一次无需绘制任何正文行。
 // Forty rapid turns: work overlaps each synchronous scan; the next turn draws no body rows.
 for(unsigned turn=0;turn<40;++turn){
  unsigned old=work;assert(kick_prep());assert(xSemaphoreTake(s_prep_done,portMAX_DELAY));xSemaphoreGive(s_prep_done);
  reader_prefetch_end(true);assert(work==old+36&&s_next_page==(int)s_page+1);
  ++s_page;old=work;assert(reader_prefetch_resume(s_page)&&work==old);
 }
 assert(kick_prep());reader_prefetch_end(true);
 unsigned old=work;ctx.consumed=true;reader_prefetch_idle(&ctx);assert(work==old);ctx.consumed=false;
 touch.touched=true;reader_prefetch_idle(&ctx);assert(work==old);touch.touched=false;
 ctx.request_app=true;reader_prefetch_idle(&ctx);assert(work==old);ctx.request_app=false;
 destroy_worker();invalidate_prep();
 check_face_retry(false);check_face_retry(true);
 fail_task=true;assert(!kick_prep());fail_task=false;
 old=work;reader_prefetch_idle(&ctx);assert(work>old&&work<=old+8&&s_next_page==-1);
 ++generation;assert(!reader_prefetch_resume(s_prep_page));invalidate_prep();
 fail_task=true;assert(!kick_prep());fail_task=false;fail_draw=true;reader_prefetch_idle(&ctx);assert(s_prep_page==-1&&s_next_page==-1);fail_draw=false;
 // 布局候选未封页时不清屏、不画正文，也不可发布预绘帧。
 // While a layout candidate is incomplete, do not clear the frame, draw body text or publish a frame.
 fail_task=true;assert(!kick_prep());fail_task=false;
 memset(s_next_fb,0x5a,s_prep_bytes);old=work;remaining_stage=2;
 assert(reader_prefetch_step()==0&&reader_prefetch_step()==0&&work==old&&s_next_fb[0]==0x5a);
 assert(!reader_prefetch_resume(s_prep_page)&&!reader_prefetch_frame(s_prep_page));
 assert(reader_prefetch_step()==0&&work==old+1&&s_next_fb[1]==0xff);
 invalidate_prep();fail_task=true;assert(!kick_prep());fail_task=false;fail_stage=true;
 assert(reader_prefetch_step()==-1&&s_prep_page==-1&&s_next_page==-1);fail_stage=false;
 invalidate_prep();images=true;assert(!kick_prep());
 night=true;assert(s_page>0&&s_page<499);
 size_t target=0;assert(reader_prefetch_target(&target)&&target==s_page+1);
 s_night_prep_dir=-1;assert(reader_prefetch_target(&target)&&target==s_page-1);
 s_page=0;assert(!reader_prefetch_target(&target));
 s_page=7;assert(kick_prep());reader_prefetch_end(true);assert(s_prep_page==6);
 invalidate_prep();night=false;images=false;
 // 阅读背景沿用逐行预绘，仍在推屏结束前交还资源。/ Backgrounds retain row prefetch and return resources before output completes.
 wallpaper=true;assert(app_settings_book_background_path()[0]&&kick_prep());reader_prefetch_end(true);wallpaper=false;
 s_toolbar=true;assert(!kick_prep());s_toolbar=false;s_reader_panel=READER_PANEL_FONT;assert(!kick_prep());s_reader_panel=READER_PANEL_NONE;
 s_landscape_notice_open=true;assert(!kick_prep());s_landscape_notice_open=false;
 s_page=499;assert(!kick_prep());
 neighbor.format=RE_DOC_EPUB;s_chapter=5;slices=2;ctx.now_ms=1000;ctx.input_pending=input_pending;
 expected_fragment=6;expected_last=false;
 assert(!kick_prep());reader_prefetch_idle(&ctx);assert(!edge_warms);
 slice_index=1;comic=true;reader_prefetch_idle(&ctx);assert(!edge_warms);comic=false;
 free_space=BOOK_PREP_RESERVE;reader_prefetch_idle(&ctx);assert(!edge_warms);free_space=4u*1024u*1024u;
 reader_prefetch_idle(&ctx);assert(edge_warms==1);
 // 工具栏即使处于章界也不并发预热。成功后空闲才按目录目标试排，输入中断后不反复重试。
 // Never overlap toolbar output, even at a chapter boundary. Defer TOC layout to idle and do not retry cancelled work.
 s_reader_panel=READER_PANEL_TOOLS;s_toolbar=true;expected_fragment=7;expected_last=false;
 assert(!kick_prep());s_page=499;slice_index=1;assert(!kick_prep());s_page=12;
 ctx.input_pending=input_pending;ctx.now_ms=esp_timer_get_time()/1000+1000;
 reader_prefetch_tools_presented(false);reader_prefetch_idle(&ctx);assert(!tools_warms);
 const int64_t presented_ms=atomic_load(&fake_us)/1000;
 reader_prefetch_tools_presented(true);ctx.now_ms=presented_ms+199;
 reader_prefetch_idle(&ctx);assert(!tools_warms);
 ++ctx.now_ms;pending=true;reader_prefetch_idle(&ctx);assert(!tools_warms);pending=false;
 touch.touched=true;reader_prefetch_idle(&ctx);assert(!tools_warms);touch.touched=false;
 reader_prefetch_idle(&ctx);assert(tools_warms==1);reader_prefetch_idle(&ctx);assert(tools_warms==1);
 s_chapter_scrubber_open=true;reader_prefetch_tools_presented(true);ctx.now_ms+=1000;
 s_chapter_scrubber_open=false;reader_prefetch_idle(&ctx);assert(tools_warms==1);
 reader_prefetch_tools_presented(true);free_space=BOOK_PREP_RESERVE;
 reader_prefetch_idle(&ctx);assert(tools_warms==1);free_space=4u*1024u*1024u;
 reader_prefetch_tools_presented(true);s_reader_panel=READER_PANEL_FONT;reader_prefetch_tools_presented(true);
 s_reader_panel=READER_PANEL_TOOLS;reader_prefetch_idle(&ctx);assert(tools_warms==1);
 s_reader_panel=READER_PANEL_NONE;s_toolbar=false;
 // 复现 32→33/34：后台即使有充足时间，也只能完成本章第 34 页；试排只能从空闲入口启动。
 // Reproduce 32→33/34. Even with unlimited scan time the worker only paints page 34; idle owns layout.
 page_count=34;s_page=32;++generation;slice_index=1;expected_fragment=6;expected_last=false;
 images=true;assert(!kick_prep());reader_prefetch_idle(&ctx);assert(edge_warms==1);images=false;
 fail_draw=true;finish_scan();fail_draw=false;assert(!reader_prefetch_frame(33));
 reader_prefetch_idle(&ctx);assert(edge_warms==1);
 old=work;finish_scan();assert(work==old+36&&edge_warms==1);check_edge_frame(33);
 pending=true;reader_prefetch_idle(&ctx);assert(edge_warms==1);pending=false;
 reader_prefetch_idle(&ctx);assert(edge_warms==2);check_edge_frame(33);
 assert(!kick_prep());reader_prefetch_idle(&ctx);assert(work==old+36&&edge_warms==2);
 s_page=33;assert(!kick_prep());reader_prefetch_idle(&ctx);assert(edge_warms==2);
 // 反向翻到第二页保留首页帧，不能在推屏期间试排上章，切片内也不能跨章。
 // Preserve the first page on a reverse turn. Do not paginate during output or cross an internal slice.
 s_page=1;s_reader_turn_pending=true;s_reader_turn_backward=true;assert(!reader_reverse_edge());
 slice_index=0;expected_fragment=4;expected_last=true;finish_scan();check_edge_frame(0);assert(edge_warms==2);
 reader_prefetch_idle(&ctx);assert(edge_warms==3);check_edge_frame(0);
 s_page=0;s_reader_turn_pending=true;assert(!kick_prep());reader_prefetch_idle(&ctx);assert(edge_warms==3);
 s_reader_turn_pending=false;s_reader_turn_backward=false;neighbor.format=0;
 assert(reader_prefetch_trim()&&!s_next_fb);
 assert(reader_prefetch_trim());
 reader_prefetch_release();reader_prefetch_release();
 assert(!s_next_fb&&!s_prep_task&&!s_prep_done&&!s_draw_lock&&!reader_prefetch_frame(s_page));
 s_page=0;assert(kick_prep());reader_prefetch_end(true);reader_prefetch_release();
 assert(!s_next_fb&&!s_prep_task&&!s_prep_done&&!s_draw_lock);
 puts("PASS: real-thread scan overlap, row-boundary stop instead of whole-page join, partial-page continuation, 40 rapid cache hits, input/navigation priority and generation/OOM/image/background/panel guards");
}
'''
from reader_session_test_state import position_state
unit = position_state(page=0) + unit
with tempfile.TemporaryDirectory() as d:
 folder=Path(d)
 (folder/'esp_err.h').write_text('#pragma once\ntypedef int esp_err_t;\n')
 for header in ['epdiy.h','book_layout.h','reader_perf.h','esp_heap_caps.h','esp_timer.h',
                'freertos/FreeRTOS.h','freertos/semphr.h','freertos/task.h']:
  path=folder/header;path.parent.mkdir(parents=True,exist_ok=True);path.write_text('#pragma once\n')
 c=folder/'test.c';exe=folder/'test';c.write_text(unit)
 subprocess.run(['cc','-DMOGO_READER_NIGHT_27=1','-std=c11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-pthread','-I'+str(folder),'-I'+str(root/'main/book'),'-I'+str(root/'main/services'),str(c),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True,timeout=30)
