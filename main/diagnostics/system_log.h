/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：系统日志运行时服务：按开关捕获全量 ESP_LOG、开机崩溃/重启黑匣子与专项异常，
 * 经 PSRAM 双环缓冲异步落盘到 TF 卡 /sdcard/logs/sys.log（+ .1 轮转）。
 * 关闭时零 PSRAM 占用、零写卡、不增加睡眠唤醒。
 *
 * English: Runtime system-log service: opt-in ESP_LOG tee, boot crash/restart forensics and
 * structured fault probes buffered in PSRAM and flushed asynchronously to /sdcard/logs/sys.log(.1).
 * Zero PSRAM/card overhead when disabled, and no extra sleep wakeups.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool enabled;
    bool sd_ready;
    uint32_t current_bytes;
    uint32_t backup_bytes;
    uint32_t written_lines;
    uint32_t dropped_lines;
    uint32_t dropped_critical;
    uint32_t io_errors;
} system_log_status_t;

/// 开机早期调用（app_settings_init + mm_init 之后）：登记 SD 存储回调和关闭钩子，按开关启动。
/// Call early at boot (after app_settings_init + mm_init): register SD/shutdown hooks and start if enabled.
void system_log_init(bool enabled);

/// 实时切换系统日志开关：关闭释放 PSRAM 缓冲，开启立即记录设备与本轮开机快照。
/// Toggle logging live: disabling frees PSRAM buffers; enabling emits a fresh session snapshot.
void system_log_set_enabled(bool enabled);
bool system_log_enabled(void);

/// 写入高优先级结构化异常记录（进入独立关键环并立即唤醒落盘）；关闭时无开销短路。
/// Record a critical structured diagnostic line into the protected ring and wake the writer.
void system_log_critical(const char *category, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));

/// 开机硬件装配完毕后追加一次硬件/电源/VCOM/SD/设置摘要（仅在已开启时记录）。
/// Emit a post-hardware boot snapshot (I2C census, VCOM, battery, SD clock, key settings).
void system_log_log_boot_hardware(int vcom_mv, bool vcom_calibrated);

/// 记录显示欠载、高压供电失败或低内存回退，并附带唤醒间隔、CACHE_L1、电量、内存与通信状态。
/// Log display underrun, HV power fault or low-memory fallback with wake delta, CACHE_L1, battery, heap and radio state.
void system_log_display_event(const char *category, const char *site, int err,
                              int pclk_before, int pclk_after, int recovered,
                              int64_t rec_ms, bool bulk_io, bool power_fault,
                              bool main_fault, const char *extra);

/// 阅读推屏范围；op 为静态字面量，页码从 1 起，cached=-1 表示未记录，prep 表示已派发预绘。
/// Scope a reader presentation; static label, 1-based page, cached=-1 if unknown, prep means dispatched.
void system_log_reader_begin(const char *op, unsigned chapter, unsigned page, unsigned pages,
                             int cached, bool prep);
void system_log_reader_end(void);

/// 更新当前页面与操作上下文（同时写入 crash_note DRAM 上下文供崩溃归因）。
/// Update the active page and operation label (also forwarded to crash_note DRAM context).
void system_log_set_context(const char *page, const char *op);

/// 记录浅睡唤醒时间与原因，供后续欠载/刷屏异常计算距唤醒耗时。
/// Record light-sleep wake time and cause so later underrun/display logs report time since wake.
void system_log_note_wake(int wake_source, int64_t sleep_ms);
/// 返回距离上次浅睡唤醒的毫秒数；本次开机未睡过返回 -1。
/// Return milliseconds since the last light-sleep wake, or -1 if no wake occurred in this boot.
int64_t system_log_ms_since_wake(void);

/// 主循环清醒态周期心跳（每 60 秒记一行电池/内存/pclk/页面快照；关闭时零开销）。
/// Awake-only periodic heartbeat from app_loop (every 60s when enabled; zero wakeups).
void system_log_heartbeat_tick(int64_t now_ms, const char *page);

/// 阻塞等待当前内存日志落盘完成（用于锁屏、关机、重启、USB 读卡和 Wi-Fi 网页下载前）。
/// Flush buffered records to TF within timeout_ms (before lock, power-off, restart, USB or download).
bool system_log_flush(uint32_t timeout_ms);

/// 清空 TF 卡 /sdcard/logs/sys.log(.1) 并重置缓存计数；非 render 上下文调用。
/// Clear TF log files and reset counters; never call from render().
bool system_log_clear(void);

/// 仅在上传任务中调用；锁住轮转生成临时副本。/ Upload worker only; serialize snapshot creation with rotation.
bool system_log_snapshot(bool (*cancelled)(void), unsigned char *buffer, size_t capacity,
                         size_t *written, unsigned char digest[32]);

/// 主动刷新一次 TF 日志文件大小缓存（仅在设置页 on_enter/on_touch/on_tick 或 HTTP 请求时调用）。
/// Refresh cached TF log sizes via stat (call outside render()).
void system_log_refresh_sizes(void);

/// 读取线程安全状态快照（纯内存读，可在 render() 中安全使用）。
/// Thread-safe in-memory status snapshot (safe to read in render()).
void system_log_get_status(system_log_status_t *out);

/// 向 memory_inventory 汇报本服务持有的 PSRAM 分配基址（归入 MM_OWNER_SYSTEM）。
/// Report live PSRAM buffer bases to memory_inventory under MM_OWNER_SYSTEM.
void system_log_visit_allocations(void (*visit)(void *context, const void *allocation), void *context);

#ifdef __cplusplus
}
#endif
