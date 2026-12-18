#include <stdint.h>
#include <string.h>

#include "../output_common/render_method.h"

#ifdef RENDER_METHOD_LCD

#include <esp_idf_version.h>
#include <esp_log.h>
#include <esp_timer.h>
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6, 0, 0)
#if __has_include(<rom/cache.h>)
#include <rom/cache.h>
#elif __has_include(<esp32s3/rom/cache.h>)
#include <esp32s3/rom/cache.h>
#endif
#else
#include <rom/cache.h>
#endif

#include "../epd_internals.h"
#include "../output_common/line_queue.h"
#include "../output_common/lut.h"
#include "../output_common/render_context.h"
#include "epd_board.h"
#include "epdiy.h"
#include "lcd_driver.h"
#include "render_lcd.h"

// declare vector optimized line mask application.
void epd_apply_line_mask_VE(uint8_t* line, const uint8_t* mask, int mask_len);

// 只在既有失败分支保存首次现场；不打印、不分配、不访问外部存储。
// Latch only the first failure on existing error paths; no logging, allocation or external storage.
static void IRAM_ATTR note_feed_fault(RenderContext_t *ctx, int cause, int producer) {
    if (!ctx->feed_fault.cause) {
        ctx->feed_fault.cause = cause;
        ctx->feed_fault.line = ctx->lines_consumed;
        ctx->feed_fault.producer = producer;
        ctx->feed_fault.at_us = esp_timer_get_time();
    }
    ctx->error |= EPD_DRAW_EMPTY_LINE_QUEUE;
}

__attribute__((optimize("O3"))) static bool IRAM_ATTR
retrieve_line_isr(RenderContext_t* ctx, uint8_t* buf) {
    if (ctx->lines_consumed >= ctx->lines_total) {
        return false;
    }
    int thread = ctx->line_threads[ctx->lines_consumed];
    if (thread >= NUM_RENDER_THREADS) {
        note_feed_fault(ctx, EPD_FEED_UNASSIGNED, -1);
        memset(buf, 0x00, ctx->display_width / 4);
        ctx->lines_consumed += 1;
        return pdFALSE;
    }

    LineQueue_t* lq = &ctx->line_queues[thread];

    BaseType_t awoken = pdFALSE;

    if (lq_read(lq, buf) != 0) {
        note_feed_fault(ctx, EPD_FEED_EMPTY, thread);
        memset(buf, 0x00, ctx->display_width / 4);
    }

    if (ctx->lines_consumed >= ctx->display_height) {
        memset(buf, 0x00, ctx->display_width / 4);
    }
    ctx->lines_consumed += 1;
    return awoken;
}

/// start the next frame in the current update cycle
static void IRAM_ATTR handle_lcd_frame_done(RenderContext_t* ctx) {
    epd_lcd_frame_done_cb(NULL, NULL);
    epd_lcd_line_source_cb(NULL, NULL);

    // 扫描先于供数结束时解除生产者等待，禁止残留行进入下一相位。
    // Release producers if scan ends before consumption; never carry stale lines into the next phase.
    if (ctx->lines_consumed < ctx->lines_total) {
        note_feed_fault(ctx, EPD_FEED_SHORT, -1);
    }
    ctx->frame_ended = true;

    BaseType_t task_awoken = pdFALSE;
    xSemaphoreGiveFromISR(ctx->frame_done, &task_awoken);

    portYIELD_FROM_ISR();
}

void lcd_do_update(RenderContext_t* ctx) {
    const bool direct_pins = ctx->cycle_frames == 1 && (ctx->mode & MODE_DIRECT_MODE_PINS);
    epd_set_scan_mode(true, direct_pins);

    for (uint8_t k = 0; k < ctx->cycle_frames; k++) {
        epd_lcd_frame_done_cb((frame_done_func_t)handle_lcd_frame_done, ctx);
        prepare_context_for_next_frame(ctx);
        ctx->frame_ended = false;

        // start both feeder tasks
        xTaskNotifyGive(ctx->feed_tasks[!xPortGetCoreID()]);
        xTaskNotifyGive(ctx->feed_tasks[xPortGetCoreID()]);

        // transmission is started in renderer threads, now wait util it's done
        xSemaphoreTake(ctx->frame_done, portMAX_DELAY);

        for (int i = 0; i < NUM_RENDER_THREADS; i++) {
            xSemaphoreTake(ctx->feed_done_smphr[i], portMAX_DELAY);
        }
        epd_lcd_report_frame_warning();

        // DMA 回调和生产者均已停止后再清队列，由调用方执行欠载恢复。
        // Reset only after DMA callbacks and producers stop; let the caller recover from underrun.
        if (ctx->error) {
            for (int i = 0; i < NUM_RENDER_THREADS; i++) {
                lq_reset(&ctx->line_queues[i]);
            }
            break;
        }

        ctx->current_frame++;

        // make the watchdog happy.
        vTaskDelay(0);
    }

    epd_lcd_line_source_cb(NULL, NULL);
    epd_lcd_frame_done_cb(NULL, NULL);

    epd_set_scan_mode(false, direct_pins);
}

__attribute__((optimize("O3"))) static bool IRAM_ATTR
push_pixels_isr(RenderContext_t* ctx, uint8_t* buf) {
    // Output no-op outside of drawn area
    if (ctx->lines_consumed < ctx->area.y) {
        memset(buf, 0, ctx->display_width / 4);
    } else if (ctx->lines_consumed >= ctx->area.y + ctx->area.height) {
        memset(buf, 0, ctx->display_width / 4);
    } else {
        memcpy(buf, ctx->static_line_buffer, ctx->display_width / 4);
    }
    ctx->lines_consumed += 1;
    return pdFALSE;
}

/**
 * Populate the line mask for use in epd_push_pixels.
 */
static void push_pixels_populate_line(RenderContext_t* ctx, int color) {
    // Select fill pattern by draw color
    int fill_byte = 0;
    switch (color) {
        case 0:
            fill_byte = DARK_BYTE;
            break;
        case 1:
            fill_byte = CLEAR_BYTE;
            break;
        default:
            fill_byte = 0x00;
    }

    // Compute a line mask based on the drawn area
    uint8_t* dirtyness = malloc(ctx->display_width / 2);
    assert(dirtyness != NULL);

    memset(dirtyness, 0, ctx->display_width / 2);

    for (int i = 0; i < ctx->display_width; i++) {
        if ((i >= ctx->area.x) && (i < ctx->area.x + ctx->area.width)) {
            dirtyness[i / 2] |= i % 2 ? 0xF0 : 0x0F;
        }
    }
    // 盲刷直接使用面板位序，与上次 LUT 选择无关。/ Blind scans use panel order independently of the last LUT.
#if defined(CONFIG_IDF_TARGET_ESP32S31)
    const bool msb_first = true;
#else
    const bool msb_first = false;
#endif
    epd_populate_line_mask(ctx->line_mask, dirtyness, ctx->display_width / 4, msb_first);

    // mask the line pattern with the populated mask
    memset(ctx->static_line_buffer, fill_byte, ctx->display_width / 4);
    epd_apply_line_mask(ctx->static_line_buffer, ctx->line_mask, ctx->display_width / 4);

    free(dirtyness);
}

enum EpdDrawError epd_push_pixels_lcd(RenderContext_t* ctx, short time, int color) {
    ctx->current_frame = 0;
    ctx->lines_total = ctx->display_height;
    ctx->lines_consumed = 0;
    ctx->static_line_buffer = malloc(ctx->display_width / 4);
    assert(ctx->static_line_buffer != NULL);

    push_pixels_populate_line(ctx, color);
    epd_lcd_frame_done_cb((frame_done_func_t)handle_lcd_frame_done, ctx);
    epd_lcd_line_source_cb((line_cb_func_t)&push_pixels_isr, ctx);

    epd_set_mode(1);
    epd_lcd_start_frame();
    xSemaphoreTake(ctx->frame_done, portMAX_DELAY);
    epd_set_mode(0);
    const bool incomplete = epd_lcd_report_frame_warning() || ctx->lines_consumed < ctx->lines_total;

    free(ctx->static_line_buffer);
    ctx->static_line_buffer = NULL;
    return incomplete ? EPD_DRAW_INCOMPLETE_FRAME : EPD_DRAW_SUCCESS;
}

#define int_min(a, b) (((a) < (b)) ? (a) : (b))

// 每帧开扫之前先算好多少行。这段预填是帧与帧之间的空档：行队列只要跑在 DMA 前面
// 就行，一行 16us 才消费一条，喂线程几微秒就算完一条，所以预填不需要很多；太少了
// 会在 ISR 延迟抖动时欠载（EPD_DRAW_EMPTY_LINE_QUEUE）。
static int s_prefill_lines = 127;

void epd_lcd_set_prefill_lines(int lines) {
    if (lines < 4) lines = 4;
    s_prefill_lines = lines;
}

int epd_lcd_prefill_lines(void) {
    return s_prefill_lines;
}
// 直查 256B 内部 SRAM 压缩表写入 [x0, x1)（S31 高位优先）：强制内联、零栈溢写，并跳过全白字。
// Write [x0, x1) from a 256B internal SRAM LUT (MSB-first): force-inlined, low register pressure, fast white-word skip.
__attribute__((always_inline, optimize("O3"))) static inline void IRAM_ATTR lookup_span_256_msb(
    const uint8_t* restrict src, uint8_t* restrict dst,
    const uint8_t* restrict lut, int x0, int x1
) {
    if (x0 >= x1) return;
    const int head = x0 & 3;
    if (head) {
        const int end = (x0 + (4 - head)) < x1 ? (x0 + (4 - head)) : x1;
        uint8_t v = dst[x0 >> 2];
        for (int x = x0; x < end; ++x) {
            const unsigned shift = 2u * (unsigned)(3 - (x & 3));
            v = (uint8_t)((v & ~(3u << shift)) | ((unsigned)lut[src[x]] << shift));
        }
        dst[x0 >> 2] = v;
        x0 = end;
        if (x0 >= x1) return;
    }
    const int tail_start = x1 & ~3;
    uint8_t* out = dst + (x0 >> 2);
    const uint32_t* in32 = (const uint32_t*)(src + x0);
    const int n = (tail_start - x0) >> 2;
    const uint8_t ff_byte = (uint8_t)(lut[0xFFu] * 0x55u);
    for (int j = 0; j < n; ++j) {
        const uint32_t w = in32[j];
        out[j] = (w == 0xFFFFFFFFu) ? ff_byte
            : (uint8_t)((lut[w & 0xFFu] << 6) | (lut[(w >> 8) & 0xFFu] << 4)
                      | (lut[(w >> 16) & 0xFFu] << 2) | lut[w >> 24]);
    }
    if (tail_start < x1) {
        uint8_t v = dst[tail_start >> 2];
        for (int x = tail_start; x < x1; ++x) {
            const unsigned shift = 2u * (unsigned)(3 - (x & 3));
            v = (uint8_t)((v & ~(3u << shift)) | ((unsigned)lut[src[x]] << shift));
        }
        dst[tail_start >> 2] = v;
    }
}

// 低位优先变体（保留与 S3 / 宿主双向打包测试兼容）。/ LSB-first variant for compatibility and host tests.
__attribute__((optimize("O3"))) static void IRAM_ATTR lookup_span_256_lsb(
    const uint8_t* restrict src, uint8_t* restrict dst,
    const uint8_t* restrict lut, int x0, int x1
) {
    if (x0 >= x1) return;
    const int head = x0 & 3;
    if (head) {
        const int end = (x0 + (4 - head)) < x1 ? (x0 + (4 - head)) : x1;
        uint8_t v = dst[x0 >> 2];
        for (int x = x0; x < end; ++x) {
            const unsigned shift = 2u * (unsigned)(x & 3);
            v = (uint8_t)((v & ~(3u << shift)) | ((unsigned)lut[src[x]] << shift));
        }
        dst[x0 >> 2] = v;
        x0 = end;
        if (x0 >= x1) return;
    }
    const int tail_start = x1 & ~3;
    uint8_t* out = dst + (x0 >> 2);
    const uint32_t* in32 = (const uint32_t*)(src + x0);
    const int n = (tail_start - x0) >> 2;
    const uint8_t ff_byte = (uint8_t)(lut[0xFFu] * 0x55u);
    for (int j = 0; j < n; ++j) {
        const uint32_t w = in32[j];
        out[j] = (w == 0xFFFFFFFFu) ? ff_byte
            : (uint8_t)((lut[w >> 24] << 6) | (lut[(w >> 16) & 0xFFu] << 4)
                      | (lut[(w >> 8) & 0xFFu] << 2) | lut[w & 0xFFu]);
    }
    if (tail_start < x1) {
        uint8_t v = dst[tail_start >> 2];
        for (int x = tail_start; x < x1; ++x) {
            const unsigned shift = 2u * (unsigned)(x & 3);
            v = (uint8_t)((v & ~(3u << shift)) | ((unsigned)lut[src[x]] << shift));
        }
        dst[tail_start >> 2] = v;
    }
}

// 补齐 16 像素块内落在 [x0, x1) 的像素位，保持块内其他像素的已有 LUT 结果。
// Patch only the pixels in [x0, x1) within a 16-pixel block without disturbing neighboring pixels.
__attribute__((optimize("O3"))) static void IRAM_ATTR patch_span_block(const RenderContext_t* ctx, const uint8_t* src,
    uint8_t* dst, const uint8_t* lut, int start, int x0, int x1) {
    _Alignas(16) uint8_t patch[4];
    ctx->lut_lookup_func((const uint32_t*)(src + start), patch, lut, 16);
    for (int i = 0; i < 4; ++i) {
        unsigned mask = 0;
        for (int j = 0; j < 4; ++j) {
            const int x = start + i * 4 + j;
            if (x >= x0 && x < x1) mask |= 3u << (2 * (ctx->lut_msb_first ? 3 - j : j));
        }
        if (mask) {
            uint8_t* cell = dst + start / 4 + i;
            *cell = (uint8_t)((*cell & ~mask) | (patch[i] & mask));
        }
    }
}

// 查表写入任意半开区间 [x0, x1)，中间按 16 像素整块输出，两端精确拼位。
// Look up an arbitrary half-open span [x0, x1), using 16-pixel bulk runs in the interior and masked edges.
__attribute__((optimize("O3"))) static void IRAM_ATTR lookup_span(const RenderContext_t* ctx, const uint8_t* src,
    uint8_t* dst, const uint8_t* lut, int x0, int x1) {
    if (x0 < 0) x0 = 0;
    if (x1 > ctx->display_width) x1 = ctx->display_width;
    if (x0 >= x1 || (ctx->display_width & 15)) return;
    const int a0 = (x0 + 15) & ~15;
    const int a1 = x1 & ~15;
    if (a0 < a1) {
        ctx->lut_lookup_func((const uint32_t*)(src + a0), dst + a0 / 4, lut, (uint32_t)(a1 - a0));
    }
    if (x0 < a0) {
        const int s = x0 & ~15;
        patch_span_block(ctx, src, dst, lut, s, x0, x1 < s + 16 ? x1 : s + 16);
    }
    if (x1 > a1 && a1 >= a0) {
        patch_span_block(ctx, src, dst, lut, a1, a1, x1);
    }
}

// 列段按 16 像素查表；未对齐的正文边界只合并交界组，保持每个像素的 LUT 归属。
// Use 16-pixel lookup runs; merge only boundary groups to select the proper LUT for each pixel.
static void IRAM_ATTR lookup_line_with_outer(const RenderContext_t* ctx, const uint8_t* src,
    uint8_t* dst, const uint8_t* inner) {
    const int x0 = ctx->line_inner_x0, x1 = ctx->line_inner_x1;
    const int first = x0 & ~15, end = (x1 + 15) & ~15;
    const uint8_t* outer = ctx->line_outer_lut;
    if (inner) ctx->lut_lookup_func((const uint32_t*)(src + first), dst + first / 4, inner, end - first);
    else memset(dst + first / 4, 0, (size_t)(end - first) / 4);
    if (first) ctx->lut_lookup_func((const uint32_t*)src, dst, outer, first);
    if (end < ctx->display_width)
        ctx->lut_lookup_func((const uint32_t*)(src + end), dst + end / 4, outer, ctx->display_width - end);
    const int edges[] = {first, end - 16};
    for (int edge = 0; edge < 2; ++edge) {
        if (edge && edges[0] == edges[1]) break;
        const int start = edges[edge];
        if (start >= x0 && start + 16 <= x1) continue;
        _Alignas(16) uint8_t patch[4];
        ctx->lut_lookup_func((const uint32_t*)(src + start), patch, outer, 16);
        for (int i = 0; i < 4; ++i) {
            unsigned mask = 0;
            for (int j = 0; j < 4; ++j) {
                const int x = start + i * 4 + j;
                if (x < x0 || x >= x1) mask |= 3u << (2 * (ctx->lut_msb_first ? 3 - j : j));
            }
            uint8_t* cell = dst + start / 4 + i;
            *cell = (uint8_t)((*cell & ~mask) | (patch[i] & mask));
        }
    }
}

__attribute__((optimize("O3"))) void IRAM_ATTR
lcd_calculate_frame(RenderContext_t* ctx, int thread_id) {
    assert(ctx->lut_lookup_func != NULL);
    uint8_t* input_line = ctx->feed_line_buffers[thread_id];

    LineQueue_t* lq = &ctx->line_queues[thread_id];
    int l = 0;

    // 另一生产者可能已启动并报告欠载；不得再次启动同一帧。
    // The other producer may have started and underrun already; never start the frame twice.
    if (ctx->error) return;

    // line must be able to hold 2-pixel-per-byte or 1-pixel-per-byte data
    memset(input_line, 0x00, ctx->display_width);

    EpdRect area = ctx->area;
    int min_y, max_y, bytes_per_line, _ppB;
    const uint8_t* ptr_start;
    get_buffer_params(ctx, &bytes_per_line, &ptr_start, &min_y, &max_y, &_ppB);

    assert(area.width == ctx->display_width && area.x == 0 && !ctx->error);

    // index of the line that triggers the frame output when processed
    int trigger_line = int_min(s_prefill_lines, max_y - min_y);
    // 预填不能超过两线程行队列的实际可用槽位，否则扫描尚未启动、
    // 生产者已把队列塞满，双方互相等待。
    // Prefill must fit the two line queues; otherwise producers fill them
    // before the scan starts and both sides wait forever.
    const int queue_capacity
        = (int)(ctx->line_queues[0].size - 1) * NUM_RENDER_THREADS;
    if (trigger_line > queue_capacity) {
        trigger_line = queue_capacity;
    }

    while (l = atomic_fetch_add(&ctx->lines_prepared, 1), l < ctx->lines_total) {
        ctx->line_threads[l] = thread_id;

        // queue is sufficiently filled to fill both bounce buffers, frame
        // can begin
        if (l - min_y == trigger_line) {
            ctx->feed_fault.prefill = trigger_line;
            epd_lcd_line_source_cb((line_cb_func_t)&retrieve_line_isr, ctx);
            epd_lcd_start_frame();
        }

        if (l >= ctx->display_height || l < min_y || l >= max_y
            || (ctx->drawn_lines != NULL && !ctx->drawn_lines[l - area.y])) {
            uint8_t* buf = NULL;
            while (buf == NULL) {
                // break in case of errors or if the scan already finished
                if ((ctx->error & EPD_DRAW_EMPTY_LINE_QUEUE) || ctx->frame_ended) {
                    lq_reset(lq);
                    return;
                };

                buf = lq_current(lq);
            }
            memset(buf, 0x00, lq->element_size);
            lq_commit(lq);
            continue;
        }

        uint32_t* lp = (uint32_t*)input_line;
        const uint8_t* ptr = ptr_start + bytes_per_line * (l - min_y);

#if defined(CONFIG_IDF_TARGET_ESP32S31)
        Cache_Start_L1_DCache_Preload((uint32_t)ptr, ctx->display_width, 0);
#else
        Cache_Start_DCache_Preload((uint32_t)ptr, ctx->display_width, 0);
#endif

        lp = (uint32_t*)ptr;

        uint8_t* buf = NULL;
        while (buf == NULL) {
            // break in case of errors or if the scan already finished
            if ((ctx->error & EPD_DRAW_EMPTY_LINE_QUEUE) || ctx->frame_ended) {
                lq_reset(lq);
                return;
            };

            buf = lq_current(lq);
        }

        if (ctx->col_band_n > 0 && ctx->phase_luts && ctx->col_band_x0 &&
            ctx->col_band_x1 && ctx->col_band_phase) {
            // 始终按物理 X 从小到大顺序遍历（左栏位 → 正文带 → 右栏位），顺着硬件 L1 DCache 预取流读取 PSRAM。
            // Always traverse physical X monotonically (left chrome -> body bands -> right chrome) to ride L1 DCache preload.
            memset(buf, 0x00, ctx->display_width / 4);
            const int shift = ctx->col_band_step * l;
            const int clip0 = ctx->col_band_clip_x0 < 0 ? 0 : ctx->col_band_clip_x0;
            const int clip1 = ctx->col_band_clip_x1 > ctx->display_width
                ? ctx->display_width : ctx->col_band_clip_x1;
            const int nbands = ctx->col_band_n;
            const bool rev = nbands >= 2 && ctx->col_band_x0[0] > ctx->col_band_x0[1];
            if (ctx->col_band_lut256) {
                if (ctx->lut_msb_first) {
                    if (ctx->line_outer_lut256 && ctx->line_inner_x0 > 0) {
                        lookup_span_256_msb(ptr, buf, ctx->line_outer_lut256, 0, ctx->line_inner_x0);
                    }
                    for (int i = 0; i < nbands; ++i) {
                        const int band = rev ? nbands - 1 - i : i;
                        const uint8_t* lut256 = ctx->col_band_lut256[band];
                        if (!lut256) continue;
                        int x0 = ctx->col_band_x0[band] + shift;
                        int x1 = ctx->col_band_x1[band] + shift;
                        if (x0 < clip0) x0 = clip0;
                        if (x1 > clip1) x1 = clip1;
                        if (x0 >= x1) continue;
                        lookup_span_256_msb(ptr, buf, lut256, x0, x1);
                    }
                    if (ctx->line_outer_lut256 && ctx->line_inner_x1 < ctx->display_width) {
                        lookup_span_256_msb(ptr, buf, ctx->line_outer_lut256, ctx->line_inner_x1, ctx->display_width);
                    }
                } else {
                    if (ctx->line_outer_lut256 && ctx->line_inner_x0 > 0) {
                        lookup_span_256_lsb(ptr, buf, ctx->line_outer_lut256, 0, ctx->line_inner_x0);
                    }
                    for (int i = 0; i < nbands; ++i) {
                        const int band = rev ? nbands - 1 - i : i;
                        const uint8_t* lut256 = ctx->col_band_lut256[band];
                        if (!lut256) continue;
                        int x0 = ctx->col_band_x0[band] + shift;
                        int x1 = ctx->col_band_x1[band] + shift;
                        if (x0 < clip0) x0 = clip0;
                        if (x1 > clip1) x1 = clip1;
                        if (x0 >= x1) continue;
                        lookup_span_256_lsb(ptr, buf, lut256, x0, x1);
                    }
                    if (ctx->line_outer_lut256 && ctx->line_inner_x1 < ctx->display_width) {
                        lookup_span_256_lsb(ptr, buf, ctx->line_outer_lut256, ctx->line_inner_x1, ctx->display_width);
                    }
                }
            } else {
                if (ctx->line_outer_lut && ctx->line_inner_x0 > 0) {
                    lookup_span(ctx, ptr, buf, ctx->line_outer_lut, 0, ctx->line_inner_x0);
                }
                for (int i = 0; i < nbands; ++i) {
                    const int band = rev ? nbands - 1 - i : i;
                    int8_t phase = ctx->col_band_phase[band];
                    if (phase < 0) continue;
                    int x0 = ctx->col_band_x0[band] + shift;
                    int x1 = ctx->col_band_x1[band] + shift;
                    if (x0 < clip0) x0 = clip0;
                    if (x1 > clip1) x1 = clip1;
                    if (x0 >= x1) continue;
                    lookup_span(ctx, ptr, buf, ctx->phase_luts[phase], x0, x1);
                }
                if (ctx->line_outer_lut && ctx->line_inner_x1 < ctx->display_width) {
                    lookup_span(ctx, ptr, buf, ctx->line_outer_lut, ctx->line_inner_x1, ctx->display_width);
                }
            }
        } else {
            const uint8_t* lut = ctx->conversion_lut;
            if (ctx->line_phase && ctx->phase_luts && l < ctx->display_height) {
                int8_t phase = ctx->line_phase[l];
                if (phase >= 0) lut = ctx->phase_luts[phase];
                else if (ctx->line_outer_lut) lut = NULL;
            }
            if (ctx->line_outer_lut) lookup_line_with_outer(ctx, ptr, buf, lut);
            else ctx->lut_lookup_func(lp, buf, lut, ctx->display_width);
        }

        // apply the line mask
        epd_apply_line_mask_VE(buf, ctx->line_mask, ctx->display_width / 4);

        lq_commit(lq);
    }
}

#endif
