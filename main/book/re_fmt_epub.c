/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：EPUB 书源接口适配，不改变存量坐标。
 * English: EPUB document adapter; preserves existing coordinates.
 */
#include "re_fmt.h"
#include "book_epub.h"

BOOK_FMT_MARKUP(book_epub)
static esp_err_t resource(void *b, size_t i, const char *href, size_t limit, re_doc_sink_fn sink, void *ctx) {
    return book_epub_resource(b, i, href, limit, sink, ctx);
}

static size_t resource_size(void *b,size_t i,const char *href) { return book_epub_resource_size(b,i,href); }

static const char *path(const void *b,size_t chapter) { return book_epub_chapter_path(b,chapter); }
static const char *anchor(void *b, size_t i) { return book_epub_navigation_anchor(b, i); }
static esp_err_t nav_cached(void *b, size_t i, char *out, size_t n) { return book_epub_navigation_title_cached(b, i, out, n); }
static esp_err_t title_cached(void *b, size_t i, char *out, size_t n) { return book_epub_chapter_title_cached(b, i, out, n); }
static const char *family(const void *b,unsigned slot) { return book_epub_font_family(b,slot); }
static void fonts(void *b, bool on) { book_epub_set_fonts_enabled(b, on); }
static bool comic(const void *b) { return book_epub_is_comic(b); }
static uint64_t image_key(void *b, size_t i, const char *src) { return book_epub_image_key(b, i, src); }

#if CONFIG_READER_PERF && CONFIG_READER_MEMORY
static void memory_stats(const void *b, reader_source_memory_stats_t *s) { book_epub_memory_stats(b, s); }
#endif

const book_fmt_t re_fmt_epub = {
    BOOK_FMT_CORE_RES_PATH_LINK_ASSET_SIZE(resource,path,NULL,NULL,resource_size), BOOK_FMT_MARKUP_OPS,
    .nav_anchor = anchor, .nav_cached = nav_cached, .title_cached = title_cached, .fonts = fonts, .font_family = family, .comic = comic, .image_key = image_key,
#if CONFIG_READER_PERF && CONFIG_READER_MEMORY
    .memory_stats = memory_stats,
#endif
};
