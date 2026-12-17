/*
 * 中文：阅读会话的待写书位；只接收已验证的书位，不依赖显示或页面。
 * English: Pending reader checkpoints; accepts verified positions and never depends on display or pages.
 */
#pragma once
#include "book_progress.h"

typedef struct {
    bool background_failed; ///< 非页面写入重试后仍有失败 / Writes retried outside the page still failed
    bool had_dirty; ///< 重试开始时有未保存项 / At least one entry was dirty before retry
    bool cleared_active; ///< 无正文时成功落盘当前书的未保存项 / Persisted the dirty active entry without a visible body
} reader_progress_retry_t;

/// 传书服务未启动时预先登记；失败不替换现有阅读会话。/ Reserve before transfer starts; failure leaves the old session intact.
bool reader_progress_reserve(const char *path);
/// 只恢复监视有效、同路径同文件大小的待写进度。/ Restore only a valid watched, pending position for the same path and file size.
bool reader_progress_restore(const char *path, uint32_t size, book_progress_t *out);
/// 丢弃指定路径的监视和未写进度。/ Drop the specified watch and any pending position.
void reader_progress_discard(const char *path);
/// 仅释放已干净的记录；返回是否释放。/ Release only a clean entry and report whether it was released.
bool reader_progress_discard_clean(const char *path);
/// 新开的书排入队尾，保存顺序由旧到新。/ Put a newly opened book at the tail, preserving oldest-first writes.
void reader_progress_mark_latest(const char *path);
/// 只同步书架已知的最近路径，不改队列次序。/ Update the last path known to the shelf without reordering the queue.
void reader_progress_set_latest(const char *path);
/// 移除已失效的监视；返回是否移除了任何记录。/ Remove invalidated watches and report whether any were removed.
bool reader_progress_drop_invalidated(void);
/// 是否曾丢弃失效的待写记录。/ Whether an invalidated dirty entry was discarded.
bool reader_progress_had_invalidation(void);
/// 当前是否仍有待写进度。/ Whether any position is still pending.
bool reader_progress_dirty(void);
/// 当前路径是否有仍有效的写入监视。/ Whether this path has a valid write watch.
bool reader_progress_watch_ready(const char *path);
/// 沿用两阶段写入：先保存书位，再保存最近路径。/ Retain two-stage writes: checkpoint first, then last path.
/// TXT/EPUB 开书暂存至首帧推屏返回。/ Stage TXT/EPUB entry until first presentation returns.
/// 跳章起点可只暂存在队列，落点覆盖或失败时同步提交。/ A jump origin may wait for replacement or synchronous failure recovery.
bool reader_progress_write(const char *path, const book_progress_t *position, bool stage);
/// 同步提交跳章前暂存的书位；关书后只释放已提交的记录。/ Flush a staged origin; release only a committed entry after close.
bool reader_progress_flush_origin(bool closed);
/// 先丢弃失效书位再按顺序重试；当前有正文的书留给页面。/ Discard invalid entries then retry in order, leaving a visible active book to the page.
reader_progress_retry_t reader_progress_retry(const char *active_path, bool active_visible);
/// 锁屏同步最近路径成功后重用其存储代号。/ Retain the storage revision after updating the last path before lock.
void reader_progress_set_last_before_lock(const char *path);
