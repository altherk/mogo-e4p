/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：从阅读页移出的书位预留、两阶段落盘与重试队列。只由页面线程管理，传书服务退出后才回收监视。
 * English: Reader checkpoint reservation, two-stage persistence and retry, extracted from the page. The page thread owns the queue and reclaims watches only after transfer joins.
 */
#include "../diagnostics/reader_perf.h"
#include "reader_progress_queue.h"
#include "book_path.h"
#include "esp_heap_caps.h"
#include <stdlib.h>
#include <string.h>

typedef struct pending_progress {
    char path[BOOK_STORE_PATH_MAX];
    book_progress_t value;
    uint32_t persisted_revision;
    bool dirty, progress_saved, staged, check_reopen;
    book_progress_watch_t* watch;
    struct pending_progress* next;
} pending_progress_t;
static pending_progress_t* s_pending;
static char s_latest_path[BOOK_STORE_PATH_MAX];
static bool s_pending_invalidated;

static pending_progress_t* pending_find(const char* path) {
    for (pending_progress_t* p = s_pending; p; p = p->next) if (!strcmp(p->path, path)) return p;
    return NULL;
}

bool reader_progress_reserve(const char* path) {
    if (pending_find(path)) return true;
    if (strlen(path) >= BOOK_STORE_PATH_MAX) return false;
    pending_progress_t* p = heap_caps_malloc(sizeof(*p), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) p = malloc(sizeof(*p));
    if (!p) return false;
    memset(p, 0, sizeof(*p));
    memcpy(p->path, path, strlen(path) + 1);
    // 阅读页内注册；传书 HTTP 尚未启动，退出后也不注销失败项。
    // Register in reading before transfer HTTP starts; failed records survive page exit.
    p->watch = book_progress_watch_create(path);
    if (!p->watch) { free(p); return false; }
    pending_progress_t** tail = &s_pending;
    while (*tail) tail = &(*tail)->next;
    *tail = p;
    return true;
}
bool reader_progress_restore(const char* path, uint32_t size, book_progress_t* out) {
    pending_progress_t* pending = pending_find(path);
    if (!pending || !pending->dirty || pending->value.file_size != size ||
        book_progress_watch_invalidated(pending->watch)) return false;
    *out = pending->value;
    return true;
}
void reader_progress_discard(const char* path) {
    pending_progress_t** p = &s_pending;
    while (*p) {
        if (!strcmp((*p)->path, path)) {
            pending_progress_t* old = *p;
            *p = old->next;
            book_progress_watch_destroy(old->watch);
            free(old);
            break;
        }
        p = &(*p)->next;
    }
}
void reader_progress_mark_latest(const char* path) {
    pending_progress_t** item = &s_pending;
    while (*item && strcmp((*item)->path, path)) item = &(*item)->next;
    if (*item) {
        pending_progress_t* current = *item;
        *item = current->next;
        current->next = NULL;
        pending_progress_t** tail = &s_pending;
        while (*tail) tail = &(*tail)->next;
        *tail = current;
    }
    reader_progress_set_latest(path);
}
bool reader_progress_drop_invalidated(void) {
    bool removed = false;
    pending_progress_t* p = s_pending;
    while (p) {
        pending_progress_t* next = p->next;
        if (book_progress_watch_invalidated(p->watch)) {
            if (p->dirty) s_pending_invalidated = true;
            reader_progress_discard(p->path);
            removed = true;
        }
        p = next;
    }
    return removed;
}

static bool pending_flush(pending_progress_t* p) {
    p->staged = false;
    if (!p->dirty) return true;
    if (!p->progress_saved) {
#if CONFIG_READER_PERF && !CONFIG_READER_MEMORY
        READER_PERF_SCOPE(READER_PERF_SAVE_RECORD);
#endif
        const bool reopen = p->check_reopen && !strcmp(p->path, s_latest_path);
        p->check_reopen = false;
        esp_err_t err = reopen ? book_progress_save_reopen(p->path, &p->value) : book_progress_save(p->path, &p->value);
        if (err != ESP_OK) return false;
        p->progress_saved = true;
    }
    if (!strcmp(p->path, s_latest_path)) {
#if CONFIG_READER_PERF && !CONFIG_READER_MEMORY
        READER_PERF_SCOPE(READER_PERF_SAVE_LAST);
#endif
        if (book_progress_set_last_path(p->path) != ESP_OK) return false;
    }
    p->persisted_revision = book_progress_revision();
    p->dirty = false;
    return true;
}

bool reader_progress_discard_clean(const char *path) {
    pending_progress_t *p = pending_find(path);
    if (!p || p->dirty) return false;
    reader_progress_discard(path);
    return true;
}

void reader_progress_set_latest(const char *path) {
    size_t n = strlen(path);
    if (n >= sizeof(s_latest_path)) n = sizeof(s_latest_path) - 1;
    memcpy(s_latest_path, path, n);
    s_latest_path[n] = 0;
}

bool reader_progress_had_invalidation(void) { return s_pending_invalidated; }

bool reader_progress_dirty(void) {
    for (const pending_progress_t *p = s_pending; p; p = p->next) if (p->dirty) return true;
    return false;
}

bool reader_progress_watch_ready(const char *path) {
    const pending_progress_t *p = pending_find(path);
    return p && !book_progress_watch_invalidated(p->watch);
}

bool reader_progress_write(const char *path, const book_progress_t *position, bool stage) {
    pending_progress_t *pending = pending_find(path);
    if (!pending || book_progress_watch_invalidated(pending->watch)) return false;
    const book_progress_t p = *position;
    // 别把新会话当成已保存；存储版本变化后须重写书位，防止重试旧书改变当前书的最近顺序。
    // A fresh session is not saved yet. Reassert recency if the store changed, e.g. while retrying an older book.
    const bool checkpoint_stale = !pending->dirty &&
        (!pending->progress_saved || pending->persisted_revision != book_progress_revision());
    if (checkpoint_stale || pending->value.file_size != p.file_size || pending->value.chapter != p.chapter ||
        pending->value.byte_off != p.byte_off || pending->value.px != p.px || pending->value.pct != p.pct ||
        pending->value.has_position != p.has_position ||
        (p.has_position && memcmp(&pending->value.position,&p.position,sizeof(p.position)))) {
        // 只有全新队列项的首次暂存（TXT/EPUB 首帧）可核对持久化副本；换页、跳章和失败重试照常写。
        // Only a fresh entry staged before its first save (TXT/EPUB opening) may match disk. Changes and retries write normally.
        pending->check_reopen = stage && !pending->dirty && !pending->progress_saved && !strcmp(path, s_latest_path);
        pending->value = p;
        pending->progress_saved = false;
        pending->dirty = true;
    }
    // 只暂存最近打开的书；正常提交或失败回退都可在布局销毁后使用队列里的副本。
    // Only stage the latest book. Its queued copy survives loss of the original layout.
    pending->staged = stage && pending->dirty && !strcmp(path, s_latest_path);
    return pending->staged || pending_flush(pending);
}

bool reader_progress_flush_origin(bool closed) {
    pending_progress_t *p = pending_find(s_latest_path);
    if (!p || !p->staged) return true;
    if (book_progress_watch_invalidated(p->watch) || !pending_flush(p)) return false;
    if (closed) reader_progress_discard(s_latest_path);
    return true;
}

reader_progress_retry_t reader_progress_retry(const char *active_path, bool active_visible) {
    // 忘记或替换后，重试不能重建同路径的旧书位。/ Retrying must not resurrect a checkpoint after forget or replacement.
    (void)reader_progress_drop_invalidated();
    reader_progress_retry_t result = {0};
    pending_progress_t *p = s_pending;
    while (p) {
        pending_progress_t *next = p->next;
        const bool dirty = p->dirty;
        const bool active = !strcmp(p->path, active_path);
        result.had_dirty |= dirty;
        if (!active_visible || !active) {
            if (!pending_flush(p)) result.background_failed = true;
            else if (!active) {
                reader_progress_discard(p->path);
                result.background_failed = reader_progress_dirty();
            } else if (dirty) result.cleared_active = true;
        }
        p = next;
    }
    return result;
}

void reader_progress_set_last_before_lock(const char *path) {
    if (book_progress_set_last_path(path) != ESP_OK) return;
    pending_progress_t *p = pending_find(path);
    if (p && !p->dirty && p->progress_saved) p->persisted_revision = book_progress_revision();
}
