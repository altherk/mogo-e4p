#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# 提取真实相位调度函数，模拟 DMA 结束和任务汇合边界。/ Exercise production phase scheduling with mocked DMA and task joins.
from pathlib import Path
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
source_path = Path(sys.argv[1]) if len(sys.argv) > 1 else root / 'components/epdiy/src/output_lcd/render_lcd.c'
source = source_path.read_text()
start = source.index('static void IRAM_ATTR note_feed_fault(')
end = source.index('__attribute__', source.index('static void IRAM_ATTR handle_lcd_frame_done('))
fixed_start = source.index('enum EpdDrawError epd_push_pixels_lcd(')
fixed_end = source.index('#define int_min', fixed_start)
render_api = (root / 'components/epdiy/src/render.c').read_text()
clear_start = render_api.index('static enum EpdDrawError clear_area_cycles(')
clear_end = render_api.index('void epd_renderer_init(', clear_start)
production = source[start:end].replace('__attribute__((optimize("O3")))', '') + source[fixed_start:fixed_end] + render_api[clear_start:clear_end]
harness = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "epd_scan_diag.h"
#include <string.h>
#define IRAM_ATTR
#define NUM_RENDER_THREADS 2
#define EPD_DRAW_EMPTY_LINE_QUEUE 0x400
#define MODE_DIRECT_MODE_PINS 0x1000
#define pdFALSE 0
#define portMAX_DELAY -1
#define portYIELD_FROM_ISR() ((void)0)
typedef int BaseType_t;
typedef void (*frame_done_func_t)(void*);
typedef bool (*line_cb_func_t)(void*,uint8_t*);
typedef struct {int x,y,width,height;} EpdRect;
enum EpdDrawError {EPD_DRAW_SUCCESS, EPD_DRAW_INCOMPLETE_FRAME = 0x1000};
typedef struct { int current, last; } LineQueue_t;
typedef struct {
 epd_feed_fault_t feed_fault;
 int line_threads[2];
 bool frame_ended;
 int display_width,display_height;
 uint8_t *static_line_buffer;
 int mode;
 int lines_consumed, lines_total, error, current_frame, cycle_frames;
 int frame_done, feed_done_smphr[2], feed_tasks[2];
 LineQueue_t line_queues[2];
} RenderContext_t;
static int64_t timer;
static int64_t esp_timer_get_time(void) {return ++timer;}
static int lq_read(LineQueue_t *q, uint8_t *buf) {(void)buf;return q->current==q->last;}
static RenderContext_t *active;
static frame_done_func_t done_cb;
static int notifications, joins, phases, warnings, mode, failure;
static bool fixed_scan, fixed_warning;
static int clear_phases, failed_phase;
static enum EpdDrawError push_pixels_checked(EpdRect area, short time, int color) {
 assert(area.width==1216 && area.height==684 && time==15);
 int phase=clear_phases++%26;
 assert(color==(phase<10 ? 0 : phase<23 ? 1 : 2));
 return clear_phases==failed_phase ? EPD_DRAW_INCOMPLETE_FRAME : EPD_DRAW_SUCCESS;
}
static void push_pixels_populate_line(RenderContext_t *ctx, int color) {(void)ctx;(void)color;}
static bool push_pixels_isr(RenderContext_t *ctx, uint8_t *buf) {(void)ctx;(void)buf;return false;}
static void epd_set_mode(int active) {assert(fixed_scan && mode!=active);mode=active;}
static void epd_lcd_start_frame(void) {assert(fixed_scan && mode && done_cb);}
static void epd_lcd_frame_done_cb(frame_done_func_t cb, void *ctx) {
 done_cb=cb; if (ctx) active=ctx;
}
static void epd_lcd_line_source_cb(line_cb_func_t cb, void *ctx) {(void)cb; (void)ctx;}
static void xSemaphoreGiveFromISR(int sem, int *awoken) {(void)sem; (void)awoken;}
static int direct_edges, normal_edges;
static void epd_set_scan_mode(bool m, bool direct) {
 assert(mode != m);
 if (direct) ++direct_edges; else ++normal_edges;
 mode=m;
}
static int xPortGetCoreID(void) {return 0;}
static void prepare_context_for_next_frame(RenderContext_t *ctx) {
 phases++; joins=0; ctx->lines_consumed=0;
}
static void xTaskNotifyGive(int task) {(void)task; notifications++;}
static void xSemaphoreTake(int sem, int timeout) {
 (void)timeout;
 if (sem == 10) {
  active->lines_consumed = failure == 1 ? 676 : 688;
  if (failure == 2) active->error = EPD_DRAW_EMPTY_LINE_QUEUE;
  active->line_queues[0]=(LineQueue_t){11,12};
  active->line_queues[1]=(LineQueue_t){39,40};
  if (!failure) active->line_queues[0]=active->line_queues[1]=(LineQueue_t){5,5};
  assert(done_cb); done_cb(active);
 } else { joins++; }
}
// 必须在 DMA 完成回调和两个供数任务均退出后报告告警。
// Report warnings only after DMA completion and both feeder tasks have joined.
static bool epd_lcd_report_frame_warning(void) {
 if (fixed_scan) {
  assert(!mode && active->frame_ended && !done_cb);
  return fixed_warning;
 }
 assert(mode && active->frame_ended && !done_cb && joins==NUM_RENDER_THREADS);
 assert(warnings+1==phases);
 warnings++;
 return false;
}
static void lq_reset(LineQueue_t *q) {
 assert(joins==NUM_RENDER_THREADS && warnings==phases); q->current=q->last=0;
}
static void vTaskDelay(int ticks) {(void)ticks;}
'''
tests = r'''
int main(void) {
 uint8_t row[4];
 RenderContext_t feed={.display_width=16,.lines_total=2,.line_threads={2,0}};
 retrieve_line_isr(&feed,row);
 retrieve_line_isr(&feed,row);
 assert(feed.feed_fault.cause==EPD_FEED_UNASSIGNED && feed.feed_fault.line==0 && timer==1);
 feed=(RenderContext_t){.display_width=16,.lines_total=2,.line_threads={0,1}};
 feed.line_queues[0].last=1;
 retrieve_line_isr(&feed,row);
 assert(!feed.error && timer==1);
 retrieve_line_isr(&feed,row);
 assert(feed.feed_fault.cause==EPD_FEED_EMPTY && feed.feed_fault.line==1 && feed.feed_fault.producer==1 && timer==2);
 for (failure=0; failure<3; failure++) {
  RenderContext_t ctx={.lines_total=688,.cycle_frames=36,.frame_done=10,
   .feed_done_smphr={11,12},.feed_tasks={0,1}};
  notifications=joins=phases=warnings=0;
  lcd_do_update(&ctx);
  assert(mode==0 && !done_cb && warnings==phases);
  if (failure) {
   assert(ctx.error & EPD_DRAW_EMPTY_LINE_QUEUE);
   if (failure==1) assert(ctx.feed_fault.cause==EPD_FEED_SHORT && ctx.feed_fault.line==676);
   assert(phases==1 && notifications==2 && joins==2);
   assert(ctx.line_queues[0].current==ctx.line_queues[0].last);
   assert(ctx.line_queues[1].current==ctx.line_queues[1].last);
  } else assert(!ctx.error && phases==36 && ctx.current_frame==36);
 }
 // 标记不可泄漏到多帧、失败后的下次扫描或未标记单帧。
 // The per-draw hint must not leak to multi-frame draws, subsequent recovery or unmarked single frames.
 direct_edges=normal_edges=0;
 RenderContext_t tick={.mode=MODE_DIRECT_MODE_PINS,.cycle_frames=1,.lines_total=688,.frame_done=10,.feed_done_smphr={11,12}};
 for(failure=0;failure<=1;++failure) { tick.error=0; lcd_do_update(&tick); assert(!mode); }
 failure=0; tick.error=0; tick.mode=0; lcd_do_update(&tick);
 tick.mode=MODE_DIRECT_MODE_PINS; tick.cycle_frames=2; lcd_do_update(&tick);
 assert(!mode && direct_edges==4 && normal_edges==4 && warnings==phases);
 // 即使所有行已供给，缺 VSYNC 等帧告警也必须拒绝作为白底依据。
 // Even after feeding all lines, reject a frame warning (e.g. missing VSYNC) as a white-baseline reference.
 fixed_scan=true;
 RenderContext_t fixed={.display_width=1216,.display_height=688,.frame_done=10};
 for (int i=0;i<3;++i) {
  failure=(i==1);fixed_warning=(i==2);
  assert(epd_push_pixels_lcd(&fixed,15,1)==(i ? EPD_DRAW_INCOMPLETE_FRAME : EPD_DRAW_SUCCESS));
  assert(!fixed.static_line_buffer && !mode && !done_cb);
 }
 EpdRect screen={0,0,1216,684};
 for (int i=1;i<=26;++i) {
  clear_phases=0;failed_phase=i;
  assert(epd_clear_area_cycles_checked(screen,1,15)==EPD_DRAW_INCOMPLETE_FRAME && clear_phases==i);
  clear_phases=0;
  epd_clear_area_cycles(screen,2,15);
  assert(clear_phases==52);
 }
 clear_phases=failed_phase=0;
 assert(epd_clear_area_cycles_checked(screen,1,15)==EPD_DRAW_SUCCESS && clear_phases==26);
 puts("LCD lifecycle PASS: join-before-reset, normal phases, fixed-scan errors and checked clear abort");
}
'''
out = root / 'build/book-tests'
out.mkdir(parents=True, exist_ok=True)
cfile = out / 'lcd_frame_lifecycle.c'
cfile.write_text(harness + production + tests)
binary = out / 'lcd_frame_lifecycle'
subprocess.run(['cc', '-I', str(root/'components/epdiy/src'), '-std=c11', '-Wall', '-Wextra', '-Wno-unused-function',
                '-fsanitize=address,undefined', '-g', str(cfile), '-o', str(binary)], check=True)
subprocess.run([str(binary)], check=True)
