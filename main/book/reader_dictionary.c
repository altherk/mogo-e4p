/* SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：工作任务不接触字体、画面或阅读位置，主任务接收有界结果。
 * English: The worker never touches fonts, frames or reader position; the UI receives bounded results. */
#include "reader_dictionary.h"
#include "book_dictionary_catalog.h"
#include "reader_selection.h"
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

typedef struct {
    atomic_bool cancelled;
    SemaphoreHandle_t done;
    book_dictionary_kind_t kind;
    char query[BOOK_DICTIONARY_QUERY_MAX + 1];
    bool single;
    size_t index;
    size_t matched_index;
    book_dictionary_result_t result;
} dictionary_job_t;
static dictionary_job_t *s_job;
static size_t s_matched_index;
static bool cancelled(void *context) { return atomic_load(&((dictionary_job_t *)context)->cancelled); }

size_t reader_dictionary_candidate_count(book_dictionary_kind_t kind) {
    char path[192];
    size_t count = 0;
    while (count < BOOK_DICTIONARY_CANDIDATE_MAX &&
           book_dictionary_catalog_candidate(kind, count, path, sizeof(path))) ++count;
    return count;
}

static void query_task(void *context) {
    dictionary_job_t *job = context;
    char path[192];
    char key[BOOK_DICTIONARY_QUERY_MAX + 1];
    book_dictionary_status_t status = BOOK_DICTIONARY_MISSING;
    if (job->kind != BOOK_DICTIONARY_CHINESE && !reader_selection_english_key(job->query, key)) {
        status = BOOK_DICTIONARY_NOT_FOUND;
    } else if (cancelled(job)) {
        status = BOOK_DICTIONARY_CANCELLED;
    } else {
        const char *query = job->kind == BOOK_DICTIONARY_CHINESE ? job->query : key;
        bool looked = false;
        // 按顺序查询各启用候选词库：只有“本词库未收录”才继续下一个，损坏/版本/读卡错误保留原状态。
        // Query enabled candidates in order: only a miss advances to the next; corrupt/unsupported/IO keep their error.
        size_t first = job->single ? job->index : 0;
        size_t last = job->single ? job->index + 1 : reader_dictionary_candidate_count(job->kind);
        for (size_t index = first; index < last && index < BOOK_DICTIONARY_CANDIDATE_MAX; ++index) {
            if (!book_dictionary_catalog_candidate(job->kind, index, path, sizeof(path))) break;
            looked = true;
            status = book_dictionary_lookup(path, query, &job->result, cancelled, job);
            if (status != BOOK_DICTIONARY_NOT_FOUND) {
                job->matched_index = index;
                break;
            }
        }
        if (!looked) {
            // 没有任何启用词库时走默认路径，让卡片给出安装指引。
            // With no enabled dictionary, probe the default path so the card shows the install hint.
            if (book_dictionary_candidate_path("/sdcard/dictionaries", job->kind, 0, path, sizeof(path)))
                status = book_dictionary_lookup(path, query, &job->result, cancelled, job);
        }
        // 全部词库都未收录时不保留最后一个词库的来源，卡片回退到通用离线词典文案。
        // With every dictionary missing the word, drop the last source so the card uses its generic offline label.
        if (status == BOOK_DICTIONARY_NOT_FOUND) job->result.source[0] = 0;
    }
    job->result.status = status;
    job->result.kind = job->kind;
    memcpy(job->result.query, job->query, strlen(job->query) + 1);
    xSemaphoreGive(job->done);
    vTaskDelete(NULL);
}

static bool start_job(book_dictionary_kind_t kind, const char *query, bool single, size_t index) {
    reader_dictionary_cancel();
    if (!query || !*query || strnlen(query, 129) > 128) return false;
    dictionary_job_t *job = calloc(1, sizeof(*job));
    if (!job) return false;
    atomic_init(&job->cancelled, false);
    job->done = xSemaphoreCreateBinary();
    if (!job->done) { free(job); return false; }
    job->kind = kind;
    job->single = single;
    job->index = index;
    memcpy(job->query, query, strlen(query) + 1);
    // 查词任务会走目录扫描、StarDict 解析、dictzip/zlib 解压与压缩词条校验；
    // 6144 字节栈在 gzip 索引/词典路径上会溢出重启，扩到 10240 并配套把大缓冲移到堆上。
    // The lookup worker scans the catalog and may parse StarDict/dictzip/zlib; 6144 bytes overflowed
    // on that path, so give it 10240 bytes and keep the large buffers on the heap.
    if (xTaskCreate(query_task, "dictionary", 10240, job, 3, NULL) != pdPASS) {
        vSemaphoreDelete(job->done); free(job); return false;
    }
    s_job = job; return true;
}

bool reader_dictionary_start(book_dictionary_kind_t kind, const char *query) {
    return start_job(kind, query, false, 0);
}

bool reader_dictionary_start_at(book_dictionary_kind_t kind, const char *query, size_t candidate_index) {
    if (candidate_index >= reader_dictionary_candidate_count(kind)) return false;
    return start_job(kind, query, true, candidate_index);
}

size_t reader_dictionary_matched_index(void) { return s_matched_index; }

void reader_dictionary_cancel(void) {
    dictionary_job_t *job = s_job;
    if (!job) return;
    atomic_store(&job->cancelled, true);
    xSemaphoreTake(job->done, portMAX_DELAY);
    vSemaphoreDelete(job->done); free(job); s_job = NULL;
}

bool reader_dictionary_poll(book_dictionary_result_t *result) {
    dictionary_job_t *job = s_job;
    if (!job || !result || xSemaphoreTake(job->done, 0) != pdTRUE) return false;
    *result = job->result;
    s_matched_index = job->matched_index;
    vSemaphoreDelete(job->done); free(job); s_job = NULL; return true;
}
