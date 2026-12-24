#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 chopper1026
# SPDX-License-Identifier: GPL-3.0-only
"""中文：真实异步工作任务的复制、取消、替换与释放回归。
English: Exercise the actual worker's copy, cancellation, replacement and cleanup.
"""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
HEADER = r'''
#pragma once
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
typedef struct host_sem *SemaphoreHandle_t;
#define pdTRUE 1
#define pdPASS 1
#define portMAX_DELAY UINT32_MAX
SemaphoreHandle_t xSemaphoreCreateBinary(void);
int xSemaphoreGive(SemaphoreHandle_t sem);
int xSemaphoreTake(SemaphoreHandle_t sem, uint32_t timeout);
void vSemaphoreDelete(SemaphoreHandle_t sem);
int xTaskCreate(void (*fn)(void *), const char *name, unsigned stack, void *arg, int priority, void *handle);
void vTaskDelete(void *handle);
'''
UNIT = r'''
#include "freertos/FreeRTOS.h"
#include "reader_dictionary.h"
#include <assert.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
struct host_sem { pthread_mutex_t lock; pthread_cond_t ready; bool signalled; };
static atomic_int tasks, semaphores, mode, entered;
static atomic_bool extra_en_candidate;
static bool fail_sem, fail_task;
bool book_dictionary_candidate_path(const char *root, book_dictionary_kind_t kind, size_t index,
    char *path, size_t capacity) {
    assert(!strcmp(root, "/sdcard/dictionaries"));
    const char *name = kind == BOOK_DICTIONARY_EN_EN ? "english-en.mgdict" :
                       kind == BOOK_DICTIONARY_EN_ZH ? "english-zh.mgdict" : "chinese.mgdict";
    if (index == 0) { snprintf(path, capacity, "%s/%s", root, name); return true; }
    if (index == 1 && kind == BOOK_DICTIONARY_CHINESE) {
        snprintf(path, capacity, "%s/backup.mgdict", root); return true;
    }
    if (index == 1 && kind == BOOK_DICTIONARY_EN_ZH && atomic_load(&extra_en_candidate)) {
        snprintf(path, capacity, "%s/stardict-oxford-gb-2.4.2/oxford-gb.ifo", root); return true;
    }
    return false;
}
bool book_dictionary_catalog_candidate(book_dictionary_kind_t kind, size_t index,
    char *path, size_t capacity) {
    return book_dictionary_candidate_path("/sdcard/dictionaries", kind, index, path, capacity);
}
SemaphoreHandle_t xSemaphoreCreateBinary(void) {
    if (fail_sem) return NULL;
    struct host_sem *s = calloc(1, sizeof(*s)); assert(s);
    pthread_mutex_init(&s->lock, NULL); pthread_cond_init(&s->ready, NULL);
    atomic_fetch_add(&semaphores, 1); return s;
}
int xSemaphoreGive(SemaphoreHandle_t s) {
    pthread_mutex_lock(&s->lock); s->signalled = true;
    pthread_cond_signal(&s->ready); pthread_mutex_unlock(&s->lock); return pdTRUE;
}
int xSemaphoreTake(SemaphoreHandle_t s, uint32_t timeout) {
    pthread_mutex_lock(&s->lock);
    while (!s->signalled && timeout) pthread_cond_wait(&s->ready, &s->lock);
    bool ready = s->signalled; s->signalled = false;
    pthread_mutex_unlock(&s->lock); return ready;
}
void vSemaphoreDelete(SemaphoreHandle_t s) {
    pthread_cond_destroy(&s->ready); pthread_mutex_destroy(&s->lock); free(s);
    atomic_fetch_sub(&semaphores, 1);
}
struct start { void (*fn)(void *); void *arg; };
static void *run(void *context) {
    struct start value = *(struct start *)context; free(context); value.fn(value.arg); abort();
}
int xTaskCreate(void (*fn)(void *), const char *name, unsigned stack, void *arg, int priority, void *handle) {
    (void)name; (void)priority; (void)handle; assert(stack == 10240);
    if (fail_task) return 0;
    struct start *value = malloc(sizeof(*value)); assert(value);
    *value = (struct start){fn, arg}; pthread_t thread;
    atomic_fetch_add(&tasks, 1);
    assert(!pthread_create(&thread, NULL, run, value)); pthread_detach(thread); return pdPASS;
}
void vTaskDelete(void *handle) { assert(!handle); atomic_fetch_sub(&tasks, 1); pthread_exit(NULL); }
book_dictionary_status_t book_dictionary_lookup(const char *path, const char *query,
    book_dictionary_result_t *result, book_dictionary_cancel_fn cancelled, void *context) {
    const char *name = strrchr(path, '/') + 1;
    if (!strcmp(query, "fallback") || !strcmp(query, "allunsupported")) {
        atomic_fetch_add(&entered, 1);
        snprintf(result->query, sizeof(result->query), "%s", query);
        snprintf(result->source, sizeof(result->source), "%s", name);
        if (!strcmp(query, "allunsupported") || !strcmp(name, "english-zh.mgdict")) {
            result->status = BOOK_DICTIONARY_UNSUPPORTED; return result->status;
        }
        result->status = BOOK_DICTIONARY_OK;
        snprintf(result->definition, sizeof(result->definition), "fallback:%s", query);
        return result->status;
    }
    // 模拟第一个词库未收录、第二个词库命中的回退，以及全部词库均未收录。
    // Simulate a miss in the first dictionary then a hit in the second, plus an all-miss lookup.
    if (!strcmp(query, "顺次词典") || !strcmp(query, "都未收录")) {
        atomic_fetch_add(&entered, 1);
        snprintf(result->query, sizeof(result->query), "%s", query);
        snprintf(result->source, sizeof(result->source), "%s", name);
        if (!strcmp(name, "chinese.mgdict")) {
            result->status = BOOK_DICTIONARY_NOT_FOUND; return result->status;
        }
        result->status = !strcmp(query, "都未收录") ? BOOK_DICTIONARY_NOT_FOUND : BOOK_DICTIONARY_OK;
        snprintf(result->definition, sizeof(result->definition), "%s:%s", name, query);
        return result->status;
    }
    // 一本词库明确报错、其余仅未收录时，必须显示明确错误而不是“未收录”。
    // A concrete error must outrank plain misses in the remaining dictionaries.
    if (!strcmp(query, "错误优先")) {
        atomic_fetch_add(&entered, 1);
        snprintf(result->query, sizeof(result->query), "%s", query);
        snprintf(result->source, sizeof(result->source), "%s", name);
        result->status = !strcmp(name, "chinese.mgdict")
            ? BOOK_DICTIONARY_UNSUPPORTED : BOOK_DICTIONARY_NOT_FOUND;
        return result->status;
    }
    if (strcmp(name, "chinese.mgdict")) assert(!strcmp(query, "don't"));
    atomic_fetch_add(&entered, 1);
    while (atomic_load(&mode) && !cancelled(context)) usleep(100);
    usleep(1000);
    result->status = cancelled(context) ? BOOK_DICTIONARY_CANCELLED : BOOK_DICTIONARY_OK;
    snprintf(result->query, sizeof(result->query), "%s", query);
    snprintf(result->definition, sizeof(result->definition), "%s:%s", name, query);
    return result->status;
}
static void wait_entered(int target) {
    for (unsigned i = 0; atomic_load(&entered) < target; ++i) { assert(i < 10000); usleep(100); }
}
static void wait_idle(void) {
    for (unsigned i = 0; atomic_load(&tasks); ++i) { assert(i < 10000); usleep(100); }
    assert(!atomic_load(&semaphores));
}
int main(void) {
    book_dictionary_result_t result;
    assert(!reader_dictionary_start(BOOK_DICTIONARY_CHINESE, NULL)); assert(!reader_dictionary_start(BOOK_DICTIONARY_CHINESE, ""));
    char too_long[130]; memset(too_long, 'a', sizeof(too_long)); too_long[129] = 0;
    assert(!reader_dictionary_start(BOOK_DICTIONARY_CHINESE, too_long));
    fail_sem = true; assert(!reader_dictionary_start(BOOK_DICTIONARY_CHINESE, "踽")); fail_sem = false;
    fail_task = true; assert(!reader_dictionary_start(BOOK_DICTIONARY_CHINESE, "踽")); fail_task = false; wait_idle();
    char borrowed[] = "踽踽独行";
    assert(reader_dictionary_start(BOOK_DICTIONARY_CHINESE, borrowed)); memset(borrowed, 'x', sizeof(borrowed) - 1);
    for (unsigned i = 0; !reader_dictionary_poll(&result); ++i) { assert(i < 10000); usleep(100); }
    assert(result.status == BOOK_DICTIONARY_OK && !strcmp(result.query, "踽踽独行"));
    assert(!reader_dictionary_poll(&result)); wait_idle();
    assert(reader_dictionary_start(BOOK_DICTIONARY_CHINESE, "顺次词典"));
    while (!reader_dictionary_poll(&result)) usleep(100);
    assert(result.status == BOOK_DICTIONARY_OK && !strcmp(result.source, "backup.mgdict"));
    assert(!strcmp(result.definition, "backup.mgdict:顺次词典")); wait_idle();
    assert(reader_dictionary_start(BOOK_DICTIONARY_CHINESE, "都未收录"));
    while (!reader_dictionary_poll(&result)) usleep(100);
    assert(result.status == BOOK_DICTIONARY_NOT_FOUND && !result.source[0]); wait_idle();
    assert(reader_dictionary_start(BOOK_DICTIONARY_CHINESE, "错误优先"));
    while (!reader_dictionary_poll(&result)) usleep(100);
    assert(result.status == BOOK_DICTIONARY_UNSUPPORTED); wait_idle();
    atomic_store(&extra_en_candidate, true);
    assert(reader_dictionary_start(BOOK_DICTIONARY_EN_ZH, "fallback"));
    while (!reader_dictionary_poll(&result)) usleep(100);
    assert(result.status == BOOK_DICTIONARY_OK && !strcmp(result.source, "oxford-gb.ifo"));
    assert(!strcmp(result.definition, "fallback:fallback") && reader_dictionary_matched_index() == 1);
    wait_idle();
    assert(reader_dictionary_start(BOOK_DICTIONARY_EN_ZH, "allunsupported"));
    while (!reader_dictionary_poll(&result)) usleep(100);
    assert(result.status == BOOK_DICTIONARY_UNSUPPORTED);
    wait_idle();
    atomic_store(&extra_en_candidate, false);
    for (unsigned i = 0; i < 100; ++i) {
        atomic_store(&mode, 1); int next = atomic_load(&entered) + 1;
        assert(reader_dictionary_start(BOOK_DICTIONARY_CHINESE, "旧查询")); wait_entered(next);
        // 新任务先回收旧任务；旧结果不允许流入新查询。/ Replacement drains the old task and drops its result.
        assert(reader_dictionary_start(BOOK_DICTIONARY_CHINESE, "𠮷")); atomic_store(&mode, 0);
        while (!reader_dictionary_poll(&result)) usleep(100);
        assert(result.status == BOOK_DICTIONARY_OK && !strcmp(result.query, "𠮷")); wait_idle();
        atomic_store(&mode, 1); next = atomic_load(&entered) + 1;
        assert(reader_dictionary_start(BOOK_DICTIONARY_CHINESE, "拔卡或离页")); wait_entered(next);
        reader_dictionary_cancel(); assert(!reader_dictionary_poll(&result)); wait_idle();
    }
    atomic_store(&mode, 1); int next = atomic_load(&entered) + 1;
    assert(reader_dictionary_start(BOOK_DICTIONARY_EN_ZH, "Don’t!")); wait_entered(next);
    assert(reader_dictionary_start(BOOK_DICTIONARY_EN_EN, "Don’t!")); atomic_store(&mode, 0);
    while (!reader_dictionary_poll(&result)) usleep(100);
    assert(result.status == BOOK_DICTIONARY_OK && result.kind == BOOK_DICTIONARY_EN_EN);
    assert(!strcmp(result.query, "Don’t!") && !strcmp(result.definition, "english-en.mgdict:don't"));
    wait_idle();
    reader_dictionary_cancel();
    puts("PASS: actual worker, copied query, task/semaphore failures, dictionary fallback, 100 replacement/cancel cycles, no stale results or live handles");
}
'''
with tempfile.TemporaryDirectory(dir=ROOT / "build") as folder:
    work = Path(folder)
    (work / "freertos").mkdir()
    (work / "freertos/FreeRTOS.h").write_text(HEADER)
    for name in ("task.h", "semphr.h"):
        (work / "freertos" / name).write_text('#include "FreeRTOS.h"\n')
    (work / "test.c").write_text(UNIT)
    subprocess.run(["cc", "-std=c11", "-D_DEFAULT_SOURCE", "-Wall", "-Wextra", "-Werror", "-pthread",
                    "-fsanitize=address,undefined", "-I" + str(work), "-I" + str(ROOT / "main/book"),
                    "-I" + str(ROOT / "tools/book_layout_stubs"), "-I" + str(ROOT / "tools/book_source_host_stubs"),
                    str(work / "test.c"), str(ROOT / "main/book/reader_dictionary.c"),
                    str(ROOT / "main/book/reader_selection.c"),
                    "-o", str(work / "test")], check=True)
    subprocess.run([str(work / "test")], check=True, timeout=30)
