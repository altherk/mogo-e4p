/* 中文：仅为用户确认的直传生成脱敏副本，不改写原始日志。
 * English: Produce a redacted copy only for a confirmed upload; never edit local records. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#define LOG_UPLOAD_DIR "/sdcard/.mogo-diagnostics"
#define LOG_UPLOAD_TMP LOG_UPLOAD_DIR "/snapshot.tmp"

/// 分块接收脱敏数据；回调不得联网。/ Consume redacted chunks without networking.
typedef bool (*log_snapshot_sink_t)(void *ctx, const unsigned char *data, size_t size);

/// 逐行处理两份滚动文件；调用方协调轮转。/ Process both files by line; caller coordinates rotation.
bool log_snapshot_write(const char *backup, const char *current, unsigned char *buffer, size_t capacity,
                        log_snapshot_sink_t sink, void *ctx,
                        bool (*cancelled)(void), size_t *written);
