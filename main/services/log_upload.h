/* 中文：用户逐次确认的系统日志上传，不做后台补传。
 * English: One explicitly confirmed diagnostic upload; no background retries. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    LOG_UPLOAD_IDLE,        ///< 空闲 / Idle
    LOG_UPLOAD_PREPARING,   ///< 准备快照 / Preparing snapshot
    LOG_UPLOAD_CONNECTING,  ///< 连接网络 / Connecting
    LOG_UPLOAD_ASK_4G,      ///< 等待移动流量确认 / Waiting for cellular consent
    LOG_UPLOAD_SENDING,     ///< 正在上传 / Sending
    LOG_UPLOAD_DONE,        ///< 已收到回执 / Accepted
    LOG_UPLOAD_CANCELLED,   ///< 已取消 / Cancelled
    LOG_UPLOAD_NO_CARD,     ///< 存储不可用 / Storage unavailable
    LOG_UPLOAD_NO_SPACE,    ///< 空间不足 / Insufficient space
    LOG_UPLOAD_BUSY,        ///< 资源占用 / Resource conflict
    LOG_UPLOAD_USB,         ///< USB 读卡 / USB mass storage
    LOG_UPLOAD_TRANSFER,    ///< 传书会话 / File transfer session
    LOG_UPLOAD_OTA,         ///< 在线更新 / Online update
    LOG_UPLOAD_BLUETOOTH,   ///< 翻页器独占 / Bluetooth exclusion
    LOG_UPLOAD_NO_MEMORY,   ///< 任务或缓冲分配失败 / Task or buffer allocation failed
    LOG_UPLOAD_WIFI,        ///< 未配网 / Needs Wi-Fi
    LOG_UPLOAD_NETWORK,     ///< 网络失败 / Network error
    LOG_UPLOAD_SERVER,      ///< 服务不可用 / Unavailable
    LOG_UPLOAD_LIMIT,       ///< 限流 / Rate limited
    LOG_UPLOAD_INVALID,     ///< 校验失败 / Validation failed
} log_upload_state_t;

typedef struct {
    log_upload_state_t state; ///< 阶段或结果 / Phase or result
    uint32_t size; ///< 快照字节数 / Snapshot length
    uint32_t sent; ///< 已发送字节数 / Bytes sent
    char code[10]; ///< 成功编号 / Receipt code
} log_upload_view_t;

/// 确认后返回准备中或具体拒绝原因。/ Return preparing or a specific rejection after consent.
log_upload_state_t log_upload_start(void);
/// 本次允许使用移动流量。/ Allow cellular for this job only.
void log_upload_allow_cellular(void);
/// 纯内存状态。/ In-memory status.
log_upload_view_t log_upload_view(void);
/// 是否占用资源。/ Whether a worker holds resources.
bool log_upload_busy(void);
/// 发出取消并有界等待资源交还。/ Cancel and wait for bounded handoff.
bool log_upload_quiesce(unsigned timeout_ms);
/// 读取未过期的本机回执，禁止在绘制时调用。/ Read unexpired local receipt outside render.
bool log_upload_last(char code[10]);
