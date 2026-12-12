/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：MOBI6 书源接口适配，不改变存量坐标。
 * English: MOBI6 document adapter; preserves existing coordinates.
 */
#include "re_fmt.h"
#include "book_mobi.h"

BOOK_FMT_MARKUP(book_mobi)
static uint64_t asset_key(const void *b,const char *uri) { return book_mobi_asset_key(b,uri); }
static bool target(const void *b,const char *uri,size_t *fragment,uint32_t *offset) {
    return book_mobi_link_target(b,uri,fragment,offset);
}

static int image_record(const void *b,const char *value,size_t len) { return book_mobi_record_image(b,value,len); }
static esp_err_t verify_image_record(void *b,unsigned index,size_t *used) { return book_mobi_verify_image(b,index,used); }

#if CONFIG_READER_PERF && CONFIG_READER_MEMORY
static void memory_stats(const void *b, reader_source_memory_stats_t *s) { book_mobi_memory_stats(b, s); }
#endif

const book_fmt_t re_fmt_mobi = {
    .doc = { .open=open_format,.close=close_format,.count=count,.offset=offset,.total=total,.kind=kind,.stream=stream,
        .target=target,.asset_key=asset_key,.image_record=image_record,.verify_image_record=verify_image_record },
    BOOK_FMT_MARKUP_OPS,
#if CONFIG_READER_PERF && CONFIG_READER_MEMORY
    .memory_stats = memory_stats,
#endif
};
