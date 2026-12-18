/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：系统日志运行时服务实现：PSRAM 双环缓冲、vprintf 透明分流、RTC 黑匣子转储与单任务安全落盘。
 * English: Runtime system-log service: PSRAM dual rings, transparent vprintf tee, RTC black-box dump and single-task safe TF writer.
 */
#include "system_log.h"
#include "log_snapshot.h"
#include "psa/crypto.h"
#include <sys/stat.h>
#include <errno.h>
#include "system_log_core.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "ble_page_turner.h"
#include "board_crashlog.h"
#include "board_epd_timing.h"
#include "board_hardware.h"
#include "board_sd.h"
#include "boot_state.h"
#include "cache_wake_restore.h"
#include "crash_note.h"
#include "device_power.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "epd_scan_diag.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "frontlight.h"
#include "nvs.h"
#include "ota_online.h"
#include "settings.h"
#include "ttf_font.h"
#include "wifi_transfer.h"

#define SYSLOG_BATCH_INTERVAL_US (5LL * 1000000LL)
#define SYSLOG_BATCH_THRESHOLD_BYTES 8192u
#define SYSLOG_RETRY_BACKOFF_US (30LL * 1000000LL)
#define SYSLOG_HEARTBEAT_MS 60000LL
#define SYSLOG_TASK_STACK 4096u
#define SYSLOG_TASK_PRIO 1u
#define SYSLOG_LINE_CAP 512u

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static StaticSemaphore_t s_io_mutex_buf;
static SemaphoreHandle_t s_io_mutex;
static StaticSemaphore_t s_fmt_mutex_buf;
static SemaphoreHandle_t s_fmt_mutex;

static bool s_inited;
static bool s_enabled;
static bool s_io_available;
static bool s_writer_busy;
static bool s_boot_dumped;
static bool s_hw_logged;
static uint32_t s_session;
static uint32_t s_flush_req;
static uint32_t s_written_lines;
static uint32_t s_io_errors;
static size_t s_retry_len;
static uint32_t s_uncertain_lines, s_max_write_ms, s_short_lines;
static int64_t s_write_start_us, s_write_end_us;
static uint64_t s_boot_id;
static int64_t s_last_wake_us = -1;
static int64_t s_last_heartbeat_ms = -SYSLOG_HEARTBEAT_MS;

static TaskHandle_t s_writer_task;
static vprintf_like_t s_orig_vprintf;

// 全部大缓冲位于 PSRAM，关闭时立即释放；s_fmt_scratch 避免在小栈任务中分配大栈帧。
// All large buffers live in PSRAM and are freed when disabled; s_fmt_scratch keeps small-stack callers safe.
static uint8_t *s_ring_mem;
static char (*s_crit_mem)[SYSLOG_CRIT_LINE_MAX];
static char *s_flush_mem;
static char s_fmt_raw[SYSLOG_LINE_CAP];
static char s_fmt_out[SYSLOG_LINE_CAP];
static char s_metadata[256];

static syslog_ring_t s_ring;
static syslog_crit_ring_t s_crit;
static syslog_file_t s_file = {.header_needed = true};
static size_t s_cached_cur_bytes;
static size_t s_cached_bak_bytes;
static volatile uint32_t s_hook_depth[2];

static void publish_file_sizes_locked_io(void) {
    portENTER_CRITICAL(&s_mux);
    s_cached_cur_bytes = s_file.current_bytes;
    s_cached_bak_bytes = s_file.backup_bytes;
    portEXIT_CRITICAL(&s_mux);
}

static const char *reset_reason_name(esp_reset_reason_t reason) {
    switch (reason) {
        case ESP_RST_POWERON: return "poweron";
        case ESP_RST_EXT: return "ext";
        case ESP_RST_SW: return "sw";
        case ESP_RST_PANIC: return "panic";
        case ESP_RST_INT_WDT: return "int_wdt";
        case ESP_RST_TASK_WDT: return "task_wdt";
        case ESP_RST_WDT: return "wdt";
        case ESP_RST_DEEPSLEEP: return "deepsleep";
        case ESP_RST_BROWNOUT: return "brownout";
        case ESP_RST_SDIO: return "sdio";
        case ESP_RST_USB: return "usb";
        case ESP_RST_JTAG: return "jtag";
        case ESP_RST_EFUSE: return "efuse";
        case ESP_RST_PWR_GLITCH: return "pwr_glitch";
        case ESP_RST_CPU_LOCKUP: return "cpu_lockup";
        default: return "unknown";
    }
}

static int64_t wall_now_sec(void) {
    const time_t t = time(NULL);
    return t >= 1704067200 ? (int64_t)t : -1;
}

static void notify_writer(void) {
    TaskHandle_t task = NULL;
    portENTER_CRITICAL(&s_mux);
    task = s_writer_task;
    portEXIT_CRITICAL(&s_mux);
    if (task != NULL) xTaskNotifyGive(task);
}

static void build_metadata(void) {
    if (!s_boot_id) s_boot_id = ((uint64_t)esp_random() << 32) | esp_random();
    const esp_app_desc_t *app = esp_app_get_description();
    char sha[65];
    char built[40];
    snprintf(built, sizeof(built), "%.15sT%.15s", app->date, app->time);
    for (char *p = built; *p; ++p) if (*p == ' ') *p = '_';
    for (size_t i = 0; i < sizeof(app->app_elf_sha256); ++i) {
        snprintf(sha + i * 2, 3, "%02x", app->app_elf_sha256[i]);
    }
    const esp_reset_reason_t rst = esp_reset_reason();
    snprintf(s_metadata, sizeof(s_metadata),
             "fw=%.31s elf=%s built=%s boot=%016llx seq=%lu reset=%d(%s)",
             app->version, sha, built, (unsigned long long)s_boot_id,
             (unsigned long)rp_boot_seq(), (int)rst, reset_reason_name(rst));
}

static void enqueue_formatted(const char *formatted, size_t len, bool critical) {
    if (!formatted || len == 0) return;
    bool wake = false;
    portENTER_CRITICAL(&s_mux);
    if (s_enabled) {
        if (critical && s_crit.slots != NULL) {
            (void)syslog_crit_push(&s_crit, formatted, len);
            wake = true;
        } else if (s_ring.buf != NULL) {
            const bool below = s_ring.len < SYSLOG_BATCH_THRESHOLD_BYTES;
            (void)syslog_ring_push(&s_ring, formatted, len);
            wake = below && s_ring.len >= SYSLOG_BATCH_THRESHOLD_BYTES;
        }
    }
    portEXIT_CRITICAL(&s_mux);
    if (wake) notify_writer();
}

static void note_short_line(void) {
    portENTER_CRITICAL(&s_mux);
    ++s_short_lines;
    portEXIT_CRITICAL(&s_mux);
}

static void enqueue_raw(const char *raw, size_t raw_len) {
    if (!raw || raw_len == 0) return;
    const int64_t up_us = esp_timer_get_time();
    const int64_t wall = wall_now_sec();
    if (s_fmt_mutex != NULL && xSemaphoreTake(s_fmt_mutex, 0) == pdTRUE) {
        const size_t n = syslog_format_line(s_fmt_out, sizeof(s_fmt_out), up_us, wall, raw, raw_len);
        if (n == sizeof(s_fmt_out) - 1) note_short_line();
        if (n > 0) enqueue_formatted(s_fmt_out, n, false);
        xSemaphoreGive(s_fmt_mutex);
        return;
    }
    // 并发争用时回退紧凑栈缓冲，保证不阻塞调用方也不爆小任务栈。
    // Fall back to a compact stack buffer under contention without blocking or overflowing small stacks.
    char small[160];
    const size_t n = syslog_format_line(small, sizeof(small), up_us, wall, raw, raw_len);
    if (n == sizeof(small) - 1) note_short_line();
    if (n > 0) enqueue_formatted(small, n, false);
}

static int syslog_vprintf(const char *fmt, va_list args) {
    vprintf_like_t orig = s_orig_vprintf;
    int ret = 0;
    if (orig != NULL) {
        va_list copy;
        va_copy(copy, args);
        ret = orig(fmt, copy);
        va_end(copy);
    }
    if (!s_enabled || xPortInIsrContext()) return ret;
    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED &&
        s_writer_task != NULL && xTaskGetCurrentTaskHandle() == s_writer_task) {
        return ret;
    }
    const unsigned core = (unsigned)xPortGetCoreID() & 1u;
    if (s_hook_depth[core] > 0) return ret;
    ++s_hook_depth[core];

    if (s_fmt_mutex != NULL && xSemaphoreTake(s_fmt_mutex, 0) == pdTRUE) {
        const int n = vsnprintf(s_fmt_raw, sizeof(s_fmt_raw), fmt, args);
        if (n > 0) {
            const size_t len = (size_t)n >= sizeof(s_fmt_raw) ? sizeof(s_fmt_raw) - 1 : (size_t)n;
            const bool is_err = syslog_is_critical(s_fmt_raw);
            const size_t out_n = syslog_format_line(s_fmt_out, sizeof(s_fmt_out),
                                                    esp_timer_get_time(), wall_now_sec(),
                                                    s_fmt_raw, len);
            if (out_n == sizeof(s_fmt_out) - 1) note_short_line();
            if (out_n > 0) enqueue_formatted(s_fmt_out, out_n, is_err);
        }
        xSemaphoreGive(s_fmt_mutex);
    } else {
        char small_raw[144];
        char small_out[176];
        const int n = vsnprintf(small_raw, sizeof(small_raw), fmt, args);
        if (n > 0) {
            const size_t len = (size_t)n >= sizeof(small_raw) ? sizeof(small_raw) - 1 : (size_t)n;
            const size_t out_n = syslog_format_line(small_out, sizeof(small_out),
                                                    esp_timer_get_time(), wall_now_sec(),
                                                    small_raw, len);
            if ((size_t)n >= sizeof(small_raw) || out_n == sizeof(small_out) - 1) note_short_line();
            if (out_n > 0) enqueue_formatted(small_out, out_n, syslog_is_critical(small_raw));
        }
    }

    --s_hook_depth[core];
    return ret;
}

static bool has_pending_locked(void) {
    return s_retry_len || s_crit.count > 0 || s_ring.len > 0;
}

static size_t pop_batch_locked(char *dst, size_t cap) {
    size_t used = 0;
    // 关键异常优先；剩余空间不足一条完整普通行时，留给下一批，避免截断。
    // Drain critical records first. Don't split the next ordinary line across batches.
    while (s_crit.count && cap - used >= SYSLOG_CRIT_LINE_MAX) {
        const size_t n = syslog_crit_pop(&s_crit, dst + used, cap - used);
        if (!n) break;
        used += n;
    }
    if (s_ring.len && cap - used >= SYSLOG_LINE_CAP)
        used += syslog_ring_pop(&s_ring, dst + used, cap - used);
    return used;
}

static void syslog_writer_task(void *arg) {
    (void)arg;
    int64_t last_flush_us = 0, retry_after_us = 0;
    uint32_t seen_flush_req = 0;
    for (;;) {
        portENTER_CRITICAL(&s_mux);
        const bool enabled = s_enabled;
        portEXIT_CRITICAL(&s_mux);
        (void)ulTaskNotifyTake(pdTRUE, enabled ? pdMS_TO_TICKS(1000) : portMAX_DELAY);
        for (;;) {
            const int64_t now = esp_timer_get_time();
            portENTER_CRITICAL(&s_mux);
            const uint32_t req = s_flush_req;
            const bool force = req != seen_flush_req;
            const bool pending = has_pending_locked();
            // 排空或写失败才消费请求，不能让不足阈值的尾批再等五秒。
            // Acknowledge only when drained or failed, never strand the final sub-threshold batch.
            if (!pending) seen_flush_req = req;
            const bool urgent = force || s_crit.count;
            const bool active = s_enabled && pending && (force || now >= retry_after_us) &&
                (urgent || s_retry_len || s_ring.len >= SYSLOG_BATCH_THRESHOLD_BYTES ||
                 now - last_flush_us >= SYSLOG_BATCH_INTERVAL_US);
            portEXIT_CRITICAL(&s_mux);
            if (!active) break;

            (void)xSemaphoreTake(s_io_mutex, portMAX_DELAY);
            // 扫描不等日志；普通批次只在启动前避让，不中断已经开始的写入。
            // Never block a scan: defer ordinary starts only, without cancelling in-flight writes.
            if (!s_io_available || (!urgent && epd_scan_busy())) {
                if (!s_io_available) {
                    seen_flush_req = req;
                    retry_after_us = now + SYSLOG_RETRY_BACKOFF_US;
                }
                xSemaphoreGive(s_io_mutex);
                break;
            }
            portENTER_CRITICAL(&s_mux);
            const uint32_t session = s_session;
            if (s_flush_mem && !s_retry_len) {
                s_retry_len = pop_batch_locked(s_flush_mem, SYSLOG_FLUSH_CHUNK_BYTES);
            }
            const size_t len = s_retry_len;
            s_writer_busy = len != 0;
            if (len) s_write_start_us = esp_timer_get_time();
            portEXIT_CRITICAL(&s_mux);
            if (!len) {
                xSemaphoreGive(s_io_mutex);
                break;
            }
            const bool ok = syslog_file_append(&s_file, SYSLOG_DIR, SYSLOG_PATH, SYSLOG_BACKUP_PATH,
                                               SYSLOG_FILE_LIMIT, session, s_metadata, s_flush_mem, len);
            const int64_t end = esp_timer_get_time();
            // 写缓冲由 I/O 互斥保护，不在关中断区扫描整批 PSRAM。
            // The I/O mutex owns this buffer; count outside the interrupt-masked region.
            uint32_t lines = 0;
            for (size_t i = 0; i < len; ++i) lines += s_flush_mem[i] == '\n';
            publish_file_sizes_locked_io();
            portENTER_CRITICAL(&s_mux);
            s_write_end_us = end;
            const uint32_t elapsed = (uint32_t)((end - s_write_start_us) / 1000);
            if (elapsed > s_max_write_ms) s_max_write_ms = elapsed;
            s_writer_busy = false;
            if (ok) {
                last_flush_us = end;
                retry_after_us = 0;
                s_written_lines += lines;
                s_retry_len = 0;
            } else {
                // 原批次留在已有写缓冲。部分写入或同步结果不明时不重放，以免复制故障记录。
                // Retry from the same slot only before any payload was accepted; never replay uncertain writes.
                if (!s_file.retry_safe) {
                    s_uncertain_lines += lines;
                    s_retry_len = 0;
                }
                ++s_io_errors;
                seen_flush_req = req;
                retry_after_us = end + SYSLOG_RETRY_BACKOFF_US;
            }
            portEXIT_CRITICAL(&s_mux);
            xSemaphoreGive(s_io_mutex);
            if (!ok) break;
        }
    }
}

static bool syslog_storage_callback(bool available, uint32_t timeout_ms) {
    if (!s_io_mutex) return true;
    // 卸载/USB/格式化前先尽力把积压刷盘，再锁死存储门控。
    // Best-effort drain before unmount/USB/format, then gate off storage under the I/O mutex.
    if (!available && s_enabled) (void)system_log_flush(timeout_ms > 500 ? 500 : timeout_ms);
    if (xSemaphoreTake(s_io_mutex, pdMS_TO_TICKS(timeout_ms)) != pdTRUE) return false;
    s_io_available = available;
    if (available) {
        (void)remove(LOG_UPLOAD_TMP);
        s_file.header_needed = true;
        syslog_file_stat(SYSLOG_PATH, SYSLOG_BACKUP_PATH, &s_file.current_bytes, &s_file.backup_bytes);
    } else {
        s_file.current_bytes = 0;
        s_file.backup_bytes = 0;
    }
    publish_file_sizes_locked_io();
    xSemaphoreGive(s_io_mutex);
    if (available) {
        portENTER_CRITICAL(&s_mux);
        ++s_flush_req;
        portEXIT_CRITICAL(&s_mux);
        notify_writer();
    }
    return true;
}

static void syslog_shutdown_handler(void) {
    rp_restart_note_record(RP_RESTART_SHUTDOWN_HOOK, 0, 0, 0, 0, "esp_restart");
}

static void dump_boot_forensics(const char *trigger) {
    if (s_boot_dumped) return;
    s_boot_dumped = true;

    const esp_reset_reason_t rst = esp_reset_reason();
    char interrupted[PICO_BOOT_PATH_MAX] = {0};
    const bool has_interrupted = pico_boot_interrupted_book(interrupted, sizeof(interrupted));
    nvs_stats_t nvs = {0};
    const bool has_nvs = nvs_get_stats(NULL, &nvs) == ESP_OK;

    system_log_critical("BOOT",
        "trigger=%s seq=%lu reset=%d(%s) recovery=%d interrupted=%s nvs=%u/%u/%u "
        "int=%u/%u psram=%u/%u",
        trigger ? trigger : "boot", (unsigned long)rp_boot_seq(),
        (int)rst, reset_reason_name(rst), (int)pico_boot_recovery(),
        has_interrupted ? interrupted : "none",
        has_nvs ? (unsigned)nvs.used_entries : 0u,
        has_nvs ? (unsigned)nvs.free_entries : 0u,
        has_nvs ? (unsigned)nvs.total_entries : 0u,
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
        (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
        (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));

    crash_note_report_t crash;
    if (crash_note_take_report(&crash)) {
        system_log_critical("PREV_PANIC",
            "boot_seq=%lu up_ms=%lu core=%lu exc=%lu pseudo=%lu mepc=0x%08lx ra=0x%08lx "
            "sp=0x%08lx s0=0x%08lx a0=0x%08lx a1=0x%08lx mcause=0x%08lx mtval=0x%08lx "
            "mstatus=0x%08lx task=%s page=%s op=%s reason=%s desc=%s abort=%s",
            (unsigned long)crash.boot_seq, (unsigned long)crash.uptime_ms,
            (unsigned long)crash.core, (unsigned long)crash.exception,
            (unsigned long)crash.pseudo_excause,
            (unsigned long)crash.mepc, (unsigned long)crash.ra,
            (unsigned long)crash.sp, (unsigned long)crash.s0,
            (unsigned long)crash.a0, (unsigned long)crash.a1,
            (unsigned long)crash.mcause, (unsigned long)crash.mtval,
            (unsigned long)crash.mstatus,
            crash.task_name[0] ? crash.task_name : "?",
            crash.page[0] ? crash.page : "?",
            crash.op[0] ? crash.op : "?",
            crash.reason[0] ? crash.reason : "?",
            crash.description[0] ? crash.description : "?",
            crash.abort_detail[0] ? crash.abort_detail : "none");
        if (crash.stack_count > 0) {
            char stack_line[320];
            size_t pos = 0;
            for (uint32_t i = 0; i < crash.stack_count && pos + 12 < sizeof(stack_line); ++i) {
                const int w = snprintf(stack_line + pos, sizeof(stack_line) - pos,
                                       "%s0x%08lx", i ? " " : "", (unsigned long)crash.stack[i]);
                if (w <= 0) break;
                pos += (size_t)w;
            }
            system_log_critical("PREV_PANIC_STACK", "n=%lu words=[%s]",
                                (unsigned long)crash.stack_count, stack_line);
        }
    }

    rp_restart_note_t rnote;
    if (rp_restart_note_take(&rnote)) {
        system_log_critical("PREV_RESTART",
            "boot_seq=%lu up_ms=%lu cause=%lu(%s) a0=0x%lx a1=0x%lx a2=0x%lx a3=0x%lx detail=%s",
            (unsigned long)rnote.boot_seq, (unsigned long)rnote.uptime_ms,
            (unsigned long)rnote.cause, rp_restart_cause_name((rp_restart_cause_t)rnote.cause),
            (unsigned long)rnote.arg0, (unsigned long)rnote.arg1,
            (unsigned long)rnote.arg2, (unsigned long)rnote.arg3,
            rnote.detail[0] ? rnote.detail : "none");
    }

    rp_sleep_trace_t strace;
    int sleep_boot_reset = 0;
    if (rp_sleep_trace_previous(&strace, &sleep_boot_reset)) {
        system_log_critical("PREV_SLEEP",
            "boot_reset=%d first_reset=%lu phase=%lu detail=%ld sleeps=%lu ticks=%lu seq=%lu",
            sleep_boot_reset, (unsigned long)strace.reset_reason,
            (unsigned long)strace.phase, (long)strace.detail,
            (unsigned long)strace.sleeps, (unsigned long)strace.ticks,
            (unsigned long)strace.sequence);
    }

    const uint8_t n = rp_crash_log_count();
    if (n > 0) {
        // 按时间正序导出 RTC 面包屑，便于还原重启前轨迹。
        // Dump RTC breadcrumbs oldest-first to reconstruct the pre-reset timeline.
        for (int i = (int)n - 1; i >= 0; --i) {
            const char *line = rp_crash_log_line((uint8_t)i);
            if (line && line[0]) {
                char msg[80];
                snprintf(msg, sizeof(msg), "[RTC_TRAIL] %s", line);
                enqueue_raw(msg, strlen(msg));
            }
        }
    }
}

/* ---- 有界操作轨迹 / Bounded operation trace ---- */

typedef struct {
    const char *op;
    uint32_t ms;
} trace_step_t;

enum { TRACE_COUNT = 16 };
static trace_step_t s_steps[TRACE_COUNT];
static unsigned s_step_next;
static const char *s_reader_op;
static int64_t s_fault_us;
static char s_last_page[40];
static uint32_t s_chapter, s_page, s_pages;
static int s_cached;
static bool s_prep;

// 操作名只借用静态字面量；正常操作不格式化、不分配、不写卡。
// Borrow static labels only; routine steps never format, allocate or write to storage.
static void trace_locked(const char *op) {
    s_steps[s_step_next] = (trace_step_t){op, (uint32_t)(esp_timer_get_time() / 1000)};
    s_step_next = (s_step_next + 1) % TRACE_COUNT;
}

static void reset_trace_locked(void) {
    memset(s_steps, 0, sizeof(s_steps));
    s_step_next = 0;
    s_fault_us = 0;
    s_last_page[0] = 0;
    s_reader_op = NULL;
}

void system_log_reader_begin(const char *op, unsigned chapter, unsigned page, unsigned pages,
                             int cached, bool prep) {
    if (!s_enabled) return;
    crash_note_set_context(NULL, op);
    portENTER_CRITICAL(&s_mux);
    s_reader_op = op;
    s_chapter = chapter;
    s_page = page;
    s_pages = pages;
    s_cached = cached;
    s_prep = prep;
    trace_locked(op);
    portEXIT_CRITICAL(&s_mux);
}

void system_log_reader_end(void) {
    if (!s_enabled) return;
    crash_note_set_context(NULL, "loop");
    portENTER_CRITICAL(&s_mux);
    s_reader_op = NULL;
    portEXIT_CRITICAL(&s_mux);
}

static void report_feed_fault(const epd_feed_fault_t *fault, int frame) {
    if (!s_enabled) return;
    trace_step_t steps[TRACE_COUNT];
    char last_page[sizeof(s_last_page)];
    portENTER_CRITICAL(&s_mux);
    s_fault_us = fault->at_us;
    memcpy(steps, s_steps, sizeof(steps));
    memcpy(last_page, s_last_page, sizeof(last_page));
    const unsigned next = s_step_next;
    const char *op = s_reader_op;
    const unsigned chapter = s_chapter, page = s_page, pages = s_pages;
    const int cached = s_cached, prep = s_prep;
    const int64_t start = s_write_start_us, end = s_write_end_us;
    const bool busy = s_writer_busy;
    portEXIT_CRITICAL(&s_mux);
    // 仅对最后一次日志写入区间作判断；新批次已覆盖现场时报告未知。
    // Test only the last log append interval; report unknown if a newer batch displaced it.
    const int log_io = start > fault->at_us ? -1 : (start && (busy || end >= fault->at_us));
    const char *cause = fault->cause == EPD_FEED_EMPTY ? "QUEUE_EMPTY" :
                        fault->cause == EPD_FEED_UNASSIGNED ? "UNASSIGNED" : "FRAME_SHORT";
    const long long ms = fault->at_us / 1000;
    system_log_critical("EPD_SCAN", "fault_ms=%lld cause=%s row=%d phase=%d producer=%d prefill=%d "
                        "log_io=%d op=%s chapter=%u page=%u/%u cached=%d prep=%d last_view=%s",
                        ms, cause, fault->line, frame, fault->producer, fault->prefill,
                        log_io, op ? op : "other", op ? chapter : 0, op ? page : 0, op ? pages : 0,
                        op ? cached : -1, op ? prep : -1, last_page[0] ? last_page : "none");
    char path[368];
    size_t used = 0;
    for (unsigned i = 0; i < TRACE_COUNT; ++i) {
        trace_step_t step = steps[(next + i) % TRACE_COUNT];
        if (!step.op) continue;
        const int n = snprintf(path + used, sizeof(path) - used, "%s%s@%u", used ? "," : "",
                               step.op, (unsigned)((uint32_t)ms - step.ms));
        if (n < 0 || (size_t)n >= sizeof(path) - used) { path[used] = 0; break; }
        used += (size_t)n;
    }
    if (used) system_log_critical("TRACE", "fault_ms=%lld prior_ms=%s", ms, path);
}

static bool start_runtime(void) {
    uint8_t *ring_mem = heap_caps_malloc(SYSLOG_RING_DEFAULT_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    char (*crit_mem)[SYSLOG_CRIT_LINE_MAX] = heap_caps_calloc(SYSLOG_CRIT_SLOTS, SYSLOG_CRIT_LINE_MAX,
                                                             MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    char *flush_mem = heap_caps_malloc(SYSLOG_FLUSH_CHUNK_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!ring_mem || !crit_mem || !flush_mem) {
        heap_caps_free(ring_mem);
        heap_caps_free(crit_mem);
        heap_caps_free(flush_mem);
        return false;
    }

    if (s_writer_task == NULL) {
        if (xTaskCreate(syslog_writer_task, "syslog", SYSLOG_TASK_STACK, NULL,
                        SYSLOG_TASK_PRIO, &s_writer_task) != pdPASS) {
            s_writer_task = NULL;
            heap_caps_free(ring_mem);
            heap_caps_free(crit_mem);
            heap_caps_free(flush_mem);
            return false;
        }
    }

    (void)xSemaphoreTake(s_io_mutex, portMAX_DELAY);
    portENTER_CRITICAL(&s_mux);
    s_ring_mem = ring_mem;
    s_crit_mem = crit_mem;
    s_flush_mem = flush_mem;
    syslog_ring_init(&s_ring, s_ring_mem, SYSLOG_RING_DEFAULT_BYTES);
    syslog_crit_init(&s_crit, s_crit_mem, SYSLOG_CRIT_SLOTS);
    reset_trace_locked();
    ++s_session;
    s_file.header_needed = true;
    s_enabled = true;
    portEXIT_CRITICAL(&s_mux);
    xSemaphoreGive(s_io_mutex);

    if (s_orig_vprintf == NULL) {
        s_orig_vprintf = esp_log_set_vprintf(syslog_vprintf);
    }
    return true;
}

static void stop_runtime(void) {
    uint32_t written = 0, dropped = 0, crit_dropped = 0, io_err = 0;
    portENTER_CRITICAL(&s_mux);
    written = s_written_lines;
    dropped = s_ring.dropped_lines;
    crit_dropped = s_crit.dropped;
    io_err = s_io_errors;
    portEXIT_CRITICAL(&s_mux);
    system_log_critical("SESSION", "event=stop written=%lu dropped=%lu crit_dropped=%lu io_err=%lu",
                        (unsigned long)written, (unsigned long)dropped,
                        (unsigned long)crit_dropped, (unsigned long)io_err);
    (void)system_log_flush(500);

    if (s_orig_vprintf != NULL) {
        (void)esp_log_set_vprintf(s_orig_vprintf);
        s_orig_vprintf = NULL;
    }

    (void)xSemaphoreTake(s_io_mutex, portMAX_DELAY);
    uint8_t *ring_mem = NULL;
    char (*crit_mem)[SYSLOG_CRIT_LINE_MAX] = NULL;
    char *flush_mem = NULL;
    portENTER_CRITICAL(&s_mux);
    s_enabled = false;
    reset_trace_locked();
    ring_mem = s_ring_mem;
    crit_mem = s_crit_mem;
    flush_mem = s_flush_mem;
    s_ring_mem = NULL;
    s_crit_mem = NULL;
    s_flush_mem = NULL;
    s_retry_len = 0;
    syslog_ring_init(&s_ring, NULL, 0);
    syslog_crit_init(&s_crit, NULL, 0);
    portEXIT_CRITICAL(&s_mux);
    xSemaphoreGive(s_io_mutex);

    notify_writer();
    heap_caps_free(ring_mem);
    heap_caps_free(crit_mem);
    heap_caps_free(flush_mem);
}

void system_log_init(bool enabled) {
    if (s_inited) return;
    s_inited = true;
    s_io_mutex = xSemaphoreCreateMutexStatic(&s_io_mutex_buf);
    s_fmt_mutex = xSemaphoreCreateMutexStatic(&s_fmt_mutex_buf);
    (void)rp_boot_seq_next();
    rp_sleep_trace_boot((int)esp_reset_reason());
    build_metadata();
    epd_set_feed_observer(report_feed_fault);
    (void)esp_register_shutdown_handler(syslog_shutdown_handler);
    board_sd_set_sys_log_storage_cb(syslog_storage_callback);
    s_io_available = board_sd_is_mounted();
    if (s_io_available) {
        (void)remove(LOG_UPLOAD_TMP);
        syslog_file_stat(SYSLOG_PATH, SYSLOG_BACKUP_PATH, &s_file.current_bytes, &s_file.backup_bytes);
        publish_file_sizes_locked_io();
    }
    if (enabled && start_runtime()) {
        dump_boot_forensics("boot");
        notify_writer();
    }
}

void system_log_set_enabled(bool enabled) {
    if (!s_inited) return;
    if (enabled == s_enabled) return;
    if (!enabled) {
        stop_runtime();
        return;
    }
    if (!start_runtime()) return;
    if (!s_boot_dumped) {
        dump_boot_forensics("enable");
    } else {
        system_log_critical("SESSION", "event=start session=%lu int=%u/%u psram=%u/%u",
                            (unsigned long)s_session,
                            (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                            (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                            (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
                            (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    }
    if (!s_hw_logged) {
        int vcom = 0;
        const bool vcom_ok = device_power_vcom_get(&vcom) == ESP_OK;
        system_log_log_boot_hardware(vcom, vcom_ok);
    }
    notify_writer();
}

bool system_log_enabled(void) { return s_enabled; }

void system_log_critical(const char *category, const char *fmt, ...) {
    if (!s_enabled || !fmt) return;
    // 预留前缀后向前归一化；并发时也不依赖共享格式锁或短缓冲。
    // Normalize forward into reserved headroom, avoiding shared scratch and short fallbacks under contention.
    char line[SYSLOG_PREFIX_ROOM + SYSLOG_CRIT_LINE_MAX];
    char *body = line + SYSLOG_PREFIX_ROOM;
    const int used = snprintf(body, SYSLOG_CRIT_LINE_MAX, "[DIAG/%s] ", category ? category : "SYS");
    if (used < 0 || (size_t)used >= SYSLOG_CRIT_LINE_MAX) return;
    va_list args;
    va_start(args, fmt);
    const int len = vsnprintf(body + used, SYSLOG_CRIT_LINE_MAX - (size_t)used, fmt, args);
    va_end(args);
    if (len < 0) return;
    const size_t n = syslog_format_line(line, SYSLOG_CRIT_LINE_MAX, esp_timer_get_time(),
                                        wall_now_sec(), body, strlen(body));
    if (n == SYSLOG_CRIT_LINE_MAX - 1 || (size_t)len >= SYSLOG_CRIT_LINE_MAX - (size_t)used)
        note_short_line();
    if (n) enqueue_formatted(line, n, true);
}

void system_log_log_boot_hardware(int vcom_mv, bool vcom_calibrated) {
    if (!s_enabled) return;
    s_hw_logged = true;
    const board_i2c_census_t *c = board_i2c_census();
    unsigned mask = 0;
    if (c) {
        for (int i = 0; i < BOARD_I2C_DEV_N; ++i) {
            if (c->dev[i].online) mask |= (1u << i);
        }
    }
    board_sd_info_t sd = {0};
    (void)board_sd_get_info(&sd);
    const pmu_snapshot_t *pmu = device_power_ready() ? device_power_get() : NULL;
    system_log_critical("BOOT_HW",
        "i2c_mask=0x%02x offline=%d vcom=%dmV(cal=%d) pclk=%dMHz fl=%d/%u/%u "
        "batt=%dmV/%d%% chg=%d sd=%d(freq=%lukHz,att=%u,free=%lluMB) "
        "refresh=%d sleep=%d book_fonts=%d read_font=%s sys_font=%s",
        mask, c ? c->offline_n : -1, vcom_mv, (int)vcom_calibrated, board_epd_pclk_mhz(),
        (int)app_settings_frontlight_on(), (unsigned)app_settings_frontlight_brightness(),
        (unsigned)app_settings_frontlight_cct(),
        pmu ? (int)pmu->battery_raw : -1, pmu ? pmu_battery_percent(pmu) : -1,
        pmu ? (int)pmu_battery_charging(pmu) : -1,
        (int)sd.mounted, (unsigned long)sd.freq_khz, (unsigned)sd.probe_attempts,
        (unsigned long long)(sd.free_bytes / (1024ULL * 1024ULL)),
        (int)app_settings_main_refresh_mode(), (int)app_settings_shutdown_style(),
        (int)app_settings_book_fonts(),
        app_settings_font_path()[0] ? app_settings_font_path() : "builtin",
        app_settings_system_font_path()[0] ? app_settings_system_font_path() : "default");
}

void system_log_display_event(const char *category, const char *site, int err,
                              int pclk_before, int pclk_after, int recovered,
                              int64_t rec_ms, bool bulk_io, bool power_fault,
                              bool main_fault, const char *extra) {
    if (!s_enabled) return;
    // 仅绑定紧邻恢复开始前的故障。恢复期间再次欠载时宁缺勿错配。
    // Bind only the immediately preceding scan. Never attribute a nested recovery failure to the first scan.
    char ref[36] = {0};
    if (category && !strcmp(category, "EPD_UNDERRUN")) {
        const int64_t recovery_start = esp_timer_get_time() - rec_ms * 1000;
        portENTER_CRITICAL(&s_mux);
        const int64_t fault = s_fault_us;
        s_fault_us = 0;
        portEXIT_CRITICAL(&s_mux);
        if (fault && recovery_start >= fault && recovery_start - fault < 500000)
            snprintf(ref, sizeof(ref), "fault_ms=%lld ", (long long)(fault / 1000));
    }
    uint32_t ic_now = 0, dc_now = 0, ic_snap = 0, dc_snap = 0;
    const bool has_cache = cache_wake_restore_diag(&ic_now, &dc_now, &ic_snap, &dc_snap);
    int vcom_mv = 0;
    const bool vcom_ok = device_power_vcom_get(&vcom_mv) == ESP_OK;
    const pmu_snapshot_t *pmu = device_power_ready() ? device_power_get() : NULL;
    wifi_transfer_status_t wifi = {0};
    wifi_transfer_get_status(&wifi);
    system_log_critical(category ? category : "EPD_FAULT",
        "site=%s err=%d pclk=%d->%d rec=%d rec_ms=%lld %swake_ms=%lld bulk=%d pf=%d mf=%d "
        "rails=%d vcom=%d(ok=%d) cache=%d(%08lx/%08lx snap=%08lx/%08lx) batt=%dmV "
        "int=%u/%u psram=%u/%u wifi=%d ble=%d ota=%d sd=%d extra=%s",
        site ? site : "?", err, pclk_before, pclk_after, recovered,
        (long long)rec_ms, ref, (long long)system_log_ms_since_wake(),
        (int)bulk_io, (int)power_fault, (int)main_fault,
        (int)board_rails_on(), vcom_mv, (int)vcom_ok, (int)has_cache,
        (unsigned long)ic_now, (unsigned long)dc_now,
        (unsigned long)ic_snap, (unsigned long)dc_snap,
        pmu ? (int)pmu->battery_raw : -1,
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
        (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
        (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
        (int)wifi.state, (int)ble_pt_connected(), (int)pico_online_busy(),
        (int)s_io_available, extra ? extra : "none");
}

void system_log_set_context(const char *page, const char *op) {
    crash_note_set_context(page, op);
    if (s_enabled) {
        portENTER_CRITICAL(&s_mux);
        size_t n = 0;
        while (page && page[n] && page[n] != ' ' && n + 1 < sizeof(s_last_page)) {
            s_last_page[n] = page[n];
            ++n;
        }
        s_last_page[n] = 0;
        trace_locked("page");
        portEXIT_CRITICAL(&s_mux);
    }
}

void system_log_note_wake(int wake_source, int64_t sleep_ms) {
    s_last_wake_us = esp_timer_get_time();
    if (s_enabled) {
        portENTER_CRITICAL(&s_mux);
        trace_locked("wake");
        portEXIT_CRITICAL(&s_mux);
        system_log_critical("WAKE", "source=%d sleep_ms=%lld", wake_source, (long long)sleep_ms);
    }
}

int64_t system_log_ms_since_wake(void) {
    if (s_last_wake_us < 0) return -1;
    const int64_t now = esp_timer_get_time();
    return now >= s_last_wake_us ? (now - s_last_wake_us) / 1000 : -1;
}

void system_log_heartbeat_tick(int64_t now_ms, const char *page) {
    if (!s_enabled) return;
    if (now_ms - s_last_heartbeat_ms < SYSLOG_HEARTBEAT_MS) return;
    s_last_heartbeat_ms = now_ms;
    const pmu_snapshot_t *pmu = device_power_ready() ? device_power_get() : NULL;
    portENTER_CRITICAL(&s_mux);
    const uint32_t dropped = s_ring.dropped_lines, critical = s_crit.dropped, errors = s_io_errors;
    const uint32_t uncertain = s_uncertain_lines, peak = s_max_write_ms, shortened = s_short_lines;
    portEXIT_CRITICAL(&s_mux);
    char msg[320];
    snprintf(msg, sizeof(msg),
             "[DIAG/HEARTBEAT] page=%s pclk=%dMHz batt=%dmV/%d%% chg=%d fl=%d/%u "
             "int=%u/%u psram=%u/%u sd=%d drop=%u/%u io_err=%u uncertain=%u short=%u write_max_ms=%u font=%s",
             page ? page : "?", board_epd_pclk_mhz(),
             pmu ? (int)pmu->battery_raw : -1, pmu ? pmu_battery_percent(pmu) : -1,
             pmu ? (int)pmu_battery_charging(pmu) : -1,
             (int)app_settings_frontlight_on(), (unsigned)app_settings_frontlight_brightness(),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
             (int)s_io_available, (unsigned)dropped, (unsigned)critical, (unsigned)errors,
             (unsigned)uncertain, (unsigned)shortened, (unsigned)peak,
             ttf_font_path()[0] ? ttf_font_path() : "none");
    enqueue_raw(msg, strlen(msg));
}

bool system_log_flush(uint32_t timeout_ms) {
    if (!s_inited || !s_enabled || s_writer_task == NULL) return true;
    const int64_t deadline = esp_timer_get_time() + (int64_t)timeout_ms * 1000LL;
    portENTER_CRITICAL(&s_mux);
    const uint32_t errors = s_io_errors;
    ++s_flush_req;
    portEXIT_CRITICAL(&s_mux);
    notify_writer();
    for (;;) {
        portENTER_CRITICAL(&s_mux);
        const bool failed = errors != s_io_errors;
        const bool drained = !has_pending_locked() && !s_writer_busy;
        portEXIT_CRITICAL(&s_mux);
        if (failed) return false;
        if (drained) return true;
        if (!s_io_available || esp_timer_get_time() >= deadline) return false;
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

typedef struct {
    FILE *file;
    psa_hash_operation_t hash;
} snapshot_writer_t;

// 每批写卡字节直接参与摘要，不再回读整份快照。/ Hash each written batch without a second read pass.
static bool snapshot_append(void *ctx, const unsigned char *data, size_t size) {
    snapshot_writer_t *writer = ctx;
    return fwrite(data, 1, size, writer->file) == size &&
           psa_hash_update(&writer->hash, data, size) == PSA_SUCCESS;
}

bool system_log_snapshot(bool (*cancelled)(void), unsigned char *buffer, size_t capacity,
                         size_t *written, unsigned char digest[32]) {
    if (!s_io_mutex || psa_crypto_init() != PSA_SUCCESS || !system_log_flush(1500) || cancelled() ||
        xSemaphoreTake(s_io_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) return false;
    snapshot_writer_t writer = {.hash = PSA_HASH_OPERATION_INIT};
    bool ok = false;
    if (s_io_available && !cancelled() && (mkdir(LOG_UPLOAD_DIR, 0755) == 0 || errno == EEXIST) &&
        psa_hash_setup(&writer.hash, PSA_ALG_SHA_256) == PSA_SUCCESS) {
        writer.file = fopen(LOG_UPLOAD_TMP, "wb");
        if (writer.file) {
            ok = log_snapshot_write(SYSLOG_BACKUP_PATH, SYSLOG_PATH, buffer, capacity, snapshot_append,
                                    &writer, cancelled, written);
            if (fclose(writer.file) != 0) ok = false;
        }
    }
    xSemaphoreGive(s_io_mutex);
    size_t length = 0;
    ok = ok && psa_hash_finish(&writer.hash, digest, 32, &length) == PSA_SUCCESS && length == 32;
    psa_hash_abort(&writer.hash);
    return ok;
}

bool system_log_clear(void) {
    if (!s_inited || !s_io_mutex) return false;
    (void)xSemaphoreTake(s_io_mutex, portMAX_DELAY);
    const bool ready = s_io_available;
    bool ok = false;
    if (ready) {
        ok = syslog_file_clear(&s_file, SYSLOG_PATH, SYSLOG_BACKUP_PATH);
        portENTER_CRITICAL(&s_mux);
        s_cached_cur_bytes = s_file.current_bytes;
        s_cached_bak_bytes = s_file.backup_bytes;
        syslog_ring_reset(&s_ring);
        syslog_crit_reset(&s_crit);
        reset_trace_locked();
        s_ring.dropped_lines = 0;
        s_ring.dropped_bytes = 0;
        s_crit.dropped = 0;
        s_written_lines = 0;
        s_io_errors = 0;
        s_retry_len = 0;
        s_uncertain_lines = s_max_write_ms = s_short_lines = 0;
        portEXIT_CRITICAL(&s_mux);
    }
    xSemaphoreGive(s_io_mutex);
    if (ok && s_enabled) {
        system_log_critical("SESSION", "event=cleared session=%lu", (unsigned long)s_session);
        notify_writer();
    }
    return ok;
}

void system_log_refresh_sizes(void) {
    if (!s_inited || !s_io_mutex) return;
    if (xSemaphoreTake(s_io_mutex, pdMS_TO_TICKS(200)) != pdTRUE) return;
    if (s_io_available) {
        syslog_file_stat(SYSLOG_PATH, SYSLOG_BACKUP_PATH, &s_file.current_bytes, &s_file.backup_bytes);
    } else {
        s_file.current_bytes = 0;
        s_file.backup_bytes = 0;
    }
    publish_file_sizes_locked_io();
    xSemaphoreGive(s_io_mutex);
}

void system_log_get_status(system_log_status_t *out) {
    if (!out) return;
    portENTER_CRITICAL(&s_mux);
    out->enabled = s_enabled;
    out->sd_ready = s_io_available;
    out->current_bytes = s_cached_cur_bytes;
    out->backup_bytes = s_cached_bak_bytes;
    out->written_lines = s_written_lines;
    out->dropped_lines = s_ring.dropped_lines;
    out->dropped_critical = s_crit.dropped;
    out->io_errors = s_io_errors;
    portEXIT_CRITICAL(&s_mux);
}

void system_log_visit_allocations(void (*visit)(void *context, const void *allocation), void *context) {
    if (!visit) return;
    portENTER_CRITICAL(&s_mux);
    if (s_ring_mem) visit(context, s_ring_mem);
    if (s_crit_mem) visit(context, s_crit_mem);
    if (s_flush_mem) visit(context, s_flush_mem);
    portEXIT_CRITICAL(&s_mux);
}
