/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：系统日志纯核心：字节环形缓冲、关键异常保留环、ANSI 剥离、脱敏与 4 MiB 双文件轮转。
 * English: Pure system-log core: byte ring buffer, critical-event ring, ANSI stripping, redaction and 4 MiB dual-file rotation.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SYSLOG_DIR "/sdcard/logs"
#define SYSLOG_PATH "/sdcard/logs/sys.log"
#define SYSLOG_BACKUP_PATH "/sdcard/logs/sys.log.1"
#define SYSLOG_FILE_LIMIT (4L * 1024L * 1024L)
#define SYSLOG_RING_DEFAULT_BYTES (128u * 1024u)
#define SYSLOG_CRIT_SLOTS 16u
#define SYSLOG_CRIT_LINE_MAX 512u
// 最长时间前缀含 NUL 不超过 41 字节。/ Longest timestamp prefix including NUL fits in 41 bytes.
#define SYSLOG_PREFIX_ROOM 48u
#define SYSLOG_FLUSH_CHUNK_BYTES 4096u

/// 常规日志字节环形缓冲（满时按整行边界淘汰最旧行）。
/// Byte ring buffer for ordinary log lines (evicts oldest complete lines on wrap).
typedef struct {
    uint8_t *buf;
    size_t cap;
    size_t head;
    size_t len;
    uint32_t pushed_lines;
    uint32_t dropped_lines;
    uint32_t dropped_bytes;
} syslog_ring_t;

/// 关键异常独立保留环（避免被常规 INFO 冲刷）。
/// Separate critical-event ring so routine INFO never evicts crash/fault records.
typedef struct {
    char (*slots)[SYSLOG_CRIT_LINE_MAX];
    unsigned cap;
    unsigned head;
    unsigned count;
    uint32_t pushed;
    uint32_t dropped;
} syslog_crit_ring_t;

/// 单写入者文件会话状态。/ Single-writer file session state.
typedef struct {
    uint32_t session;
    bool header_needed;
    bool retry_safe; ///< 尚未接受正文，允许重试 / No payload accepted; retry is safe
    uint32_t current_bytes;
    uint32_t backup_bytes;
} syslog_file_t;

/// 错误和显式诊断在并发回退时也要保留。/ Preserve errors and diagnostics even on formatting contention.
bool syslog_is_critical(const char *raw);

void syslog_ring_init(syslog_ring_t *r, uint8_t *buf, size_t cap);
void syslog_ring_reset(syslog_ring_t *r);
/// 追加一行（期望已含换行符）；返回是否发生旧行淘汰。/ Append one line; returns whether older lines were dropped.
bool syslog_ring_push(syslog_ring_t *r, const char *data, size_t n);
/// 弹出最多 max_len 字节，优先落在换行边界。/ Pop up to max_len bytes, preferring a newline boundary.
size_t syslog_ring_pop(syslog_ring_t *r, char *out, size_t max_len);

void syslog_crit_init(syslog_crit_ring_t *c, char (*slots)[SYSLOG_CRIT_LINE_MAX], unsigned cap);
void syslog_crit_reset(syslog_crit_ring_t *c);
bool syslog_crit_push(syslog_crit_ring_t *c, const char *data, size_t n);
size_t syslog_crit_pop(syslog_crit_ring_t *c, char *out, size_t cap);

/// 统一时间戳（北京时间 UTC+8）、去 ANSI 色码、敏感字段脱敏并补齐换行；返回写入长度（不含 NUL）。
/// 原地格式化时 raw 必须从 out + SYSLOG_PREFIX_ROOM 开始。/ In-place input must start at out + SYSLOG_PREFIX_ROOM.
/// Prefix with Beijing time (UTC+8) + uptime, strip ANSI codes, redact secrets and terminate with '\n'.
size_t syslog_format_line(char *out, size_t cap, int64_t up_us, int64_t wall_sec,
                          const char *raw, size_t raw_len);

/// 刷新缓存文件大小（只读 stat，不在 render 中调用）。/ Refresh cached file sizes via read-only stat.
void syslog_file_stat(const char *path, const char *backup,
                      uint32_t *current_bytes, uint32_t *backup_bytes);

/// 单写入者批量追加并落盘（open -> fwrite -> fflush -> fsync -> close），超限自动轮转。
/// Single-writer bounded append with rotation, flush, fsync and close (0 idle FDs).
bool syslog_file_append(syslog_file_t *file, const char *dir, const char *path, const char *backup,
                        long limit, uint32_t session, const char *metadata,
                        const char *data, size_t data_len);

/// 删除主文件与轮转副本并标记下次重写会话头。/ Remove both active and rotated log files.
bool syslog_file_clear(syslog_file_t *file, const char *path, const char *backup);

#ifdef __cplusplus
}
#endif
