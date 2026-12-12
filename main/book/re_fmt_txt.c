/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：TXT 书源适配；原文件字节与 UTF-8 目录落点分开。
 * English: TXT document adapter; keeps file bytes and UTF-8 TOC targets separate.
 */
#include "re_fmt.h"
#include "book_source_internal.h"
#include "esp_heap_caps.h"
#include <stdlib.h>
#include <string.h>

static void close_format(void *state) {
    book_txt_t *b = state;
    if (b->file) fclose(b->file);
    free(b->entries);
    free(b->nav);
    free(b);
}

static esp_err_t open_format(const char *path, void **state) {
    book_txt_t *b = heap_caps_calloc(1, sizeof(*b), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!b) return ESP_ERR_NO_MEM;
    esp_err_t err = book_txt_open(b, path);
    if (err == ESP_OK) *state = b;
    else close_format(b);
    return err;
}

static size_t count(const void *state) { return ((const book_txt_t *)state)->count; }
static uint32_t total(const void *state) { return ((const book_txt_t *)state)->total; }
static uint32_t offset(const void *state, size_t i) { return ((const book_txt_t *)state)->entries[i].offset; }

static re_fragment_kind_t kind(const void *b) { (void)b; return RE_FRAGMENT_TEXT_UTF8; }
static esp_err_t stream(void *b, size_t i, re_doc_sink_fn sink, void *ctx) { return book_txt_stream(b, i, sink, ctx); }

static size_t nav_count(void *state) {
    const book_txt_t *b = state;
    return b->nav_count ? b->nav_count : b->count;
}
static size_t nav_chapter(void *state, size_t i) {
    const book_txt_t *b = state;
    return i < nav_count(state) ? (b->nav_count ? b->nav[i].part : i) : SIZE_MAX;
}
static uint8_t nav_level(void *state, size_t i) {
    const book_txt_t *b = state;
    return i < b->nav_count ? b->nav[i].level : 0;
}
static size_t nav_offset(void *state, size_t i) {
    const book_txt_t *b = state;
    return i < b->nav_count ? b->nav[i].text_offset : SIZE_MAX;
}
static bool nav_txt_pos(void *state, size_t i, size_t off, size_t *out) {
    const book_txt_t *b = state;
    if (!b->nav_count || !out) return false;
    size_t lo = 0, hi = b->nav_count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        const book_txt_nav_t *e = &b->nav[mid];
        if (e->part < i || (e->part == i && e->text_offset <= off)) lo = mid + 1;
        else hi = mid;
    }
    *out = lo ? lo - 1 : SIZE_MAX;
    return true;
}
static esp_err_t copy_title(const char *src, char *buf, size_t cap) {
    if (!buf || !cap) return ESP_ERR_INVALID_ARG;
    size_t n = strlen(src);
    if (n >= cap) { buf[0] = 0; return ESP_ERR_INVALID_SIZE; }
    memcpy(buf, src, n + 1);
    return ESP_OK;
}
static esp_err_t title(void *state, size_t i, char *buf, size_t cap) {
    const book_txt_t *b = state;
    return i < b->count ? copy_title(b->entries[i].title, buf, cap) : ESP_ERR_INVALID_ARG;
}
static esp_err_t nav_title(void *state, size_t i, char *buf, size_t cap) {
    const book_txt_t *b = state;
    if (!b->nav_count) return title(state, i, buf, cap);
    return i < b->nav_count ? copy_title(b->nav[i].title, buf, cap) : ESP_ERR_INVALID_ARG;
}
#if CONFIG_READER_PERF && CONFIG_READER_MEMORY
static void memory_stats(const void *state, reader_source_memory_stats_t *stats) {
    const book_txt_t *b = state;
    stats->txt_index = reader_memory_owned(b) + reader_memory_owned(b->entries) + reader_memory_owned(b->nav);
    stats->open_files = b->file != NULL;
}
#endif

const book_fmt_t re_fmt_txt = {
    BOOK_FMT_CORE, BOOK_FMT_NAV, .nav_txt_pos = nav_txt_pos,
#if CONFIG_READER_PERF && CONFIG_READER_MEMORY
    .memory_stats = memory_stats,
#endif
};
