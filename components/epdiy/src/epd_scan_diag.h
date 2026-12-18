#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// 扫描触发阈值与首次供数失败现场。/ Scan trigger and first feed failure.
typedef struct {
    int64_t at_us; ///< 启动后微秒 / Uptime in microseconds
    int prefill; ///< 夹限后的触发行 / Clamped scan trigger
    int line; ///< 零基消费行 / Zero-based consumer row
    int producer; ///< 供数线程或 -1 / Feeder index or -1
    enum {
        EPD_FEED_OK, ///< 无异常 / No failure
        EPD_FEED_UNASSIGNED, ///< 供数线程编号无效 / Invalid feeder index
        EPD_FEED_EMPTY, ///< 队列读空 / Queue empty
        EPD_FEED_SHORT, ///< 帧提前结束 / Early frame end
    } cause;
} epd_feed_fault_t;

/// 仅在初始化时注册；DMA 与两个供数任务结束后由调用任务报告。
/// Register once during initialization; runs in the caller after DMA and both feeders finish.
typedef void (*epd_feed_observer_t)(const epd_feed_fault_t *fault, int frame);
void epd_set_feed_observer(epd_feed_observer_t observer);
/// 非阻塞提示，不持有供电锁。/ Advisory only; never takes the power lock.
bool epd_scan_busy(void);

#ifdef __cplusplus
}
#endif
