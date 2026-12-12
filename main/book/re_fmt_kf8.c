/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：KF8 书源接口适配，不改变存量坐标。
 * English: KF8 document adapter; preserves existing coordinates.
 */
#include "re_fmt.h"
#include "book_kf8.h"

BOOK_FMT_MARKUP(book_kf8)
static uint64_t asset_key(const void *b,const char *uri) { return book_kf8_asset_key(b,uri); }
static bool target(const void *b,const char *uri,size_t *fragment,uint32_t *offset) {
    return book_kf8_link_target(b,uri,fragment,offset);
}
static esp_err_t resource(void *b, size_t i, const char *href, size_t limit, re_doc_sink_fn sink, void *ctx) {
    return book_kf8_resource(b, i, href, limit, sink, ctx);
}

#if CONFIG_READER_PERF && CONFIG_READER_MEMORY
static void memory_stats(const void *b, reader_source_memory_stats_t *s) { book_kf8_memory_stats(b, s); }
#endif

const book_fmt_t re_fmt_kf8 = {
    BOOK_FMT_CORE_RES_PATH_LINK_ASSET(resource,NULL,target,asset_key), BOOK_FMT_MARKUP_OPS,
#if CONFIG_READER_PERF && CONFIG_READER_MEMORY
    .memory_stats = memory_stats,
#endif
};
