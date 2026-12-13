/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：在书源层适配正文流、目录和资源，不向引擎泄漏格式状态。
 * English: Adapt chapter flow, navigation and resources without exposing format state to the engine.
 */
#pragma once
#include "../reader_engine/re_doc.h"
#include "../diagnostics/reader_memory.h"
#include "html_text.h"

typedef struct {
    re_doc_ops_t doc; ///< 必须为首成员，供 re_doc 分派 / First member for re_doc dispatch
    size_t (*nav_count)(void *state); ///< 目录条数 / TOC count
    size_t (*nav_chapter)(void *state, size_t item); ///< 目标片段或 SIZE_MAX / Target fragment or SIZE_MAX
    uint8_t (*nav_level)(void *state, size_t item); ///< 零起深度 / Zero-based depth
    size_t (*nav_offset)(void *state, size_t item); ///< 旧目标偏移或 SIZE_MAX / Legacy offset or SIZE_MAX
    const char *(*nav_anchor)(void *state, size_t item); ///< 借用锚点 / Borrowed anchor
    esp_err_t (*nav_title)(void *state, size_t item, char *buf, size_t cap); ///< 目录标题 / TOC title
    esp_err_t (*nav_cached)(void *state, size_t item, char *buf, size_t cap); ///< 无 I/O 目录标题 / I/O-free TOC title
    bool (*nav_txt_pos)(void *state, size_t fragment, size_t offset, size_t *out); ///< TXT 逻辑目录位置 / Logical TXT TOC position
    esp_err_t (*title)(void *state, size_t i, char *buf, size_t cap); ///< 章节标题 / Chapter title
    esp_err_t (*title_cached)(void *state, size_t i, char *buf, size_t cap); ///< 无 I/O 章节标题 / I/O-free chapter title
    esp_err_t (*name)(void *state, size_t i, char *buf, size_t cap); ///< 片段源名称 / Fragment source name
    esp_err_t (*load)(void *state, size_t i, const char *anchor, size_t offset,
                     size_t *text_offset, html_text_t *out, html_body_output_t output); ///< 正文与定位 / Body data and target
    esp_err_t (*image)(void *state, size_t i, const char *src, uint8_t **data, size_t *size, bool *png); ///< 图像数据 / Image bytes
    esp_err_t (*dimensions)(void *state, size_t i, const char *src, unsigned *w, unsigned *h); ///< 图像尺寸 / Image size
    uint64_t (*image_key)(void *state, size_t i, const char *src); ///< 规范包内插图资源键，0 表示无跨章键 / Canonical in-book image resource key, or 0
    const char *(*font_family)(const void *state,unsigned slot); ///< 借用已装载槽的字体族 / Borrow resident slot family
    void (*fonts)(void *state, bool on); ///< 书内字体开关 / Embedded font toggle
    bool (*comic)(const void *state); ///< 漫画模式 / Comic mode
#if CONFIG_READER_PERF && CONFIG_READER_MEMORY
    void (*memory_stats)(const void *state, reader_source_memory_stats_t *stats); ///< 内存诊断 / Memory diagnostics
#endif
} book_fmt_t;

extern const book_fmt_t re_fmt_epub, re_fmt_kf8, re_fmt_mobi, re_fmt_txt;

// 用精确签名的短适配函数跨越不透明实例边界，不转换函数指针。
// Cross the opaque-state boundary with correctly typed wrappers, never function-pointer casts.
#define BOOK_FMT_MARKUP(P) \
    static esp_err_t open_format(const char *path, void **state) { \
        P##_t *b = NULL; esp_err_t err = P##_open(path, &b); *state = b; return err; \
    } \
    static void close_format(void *b) { P##_close(b); } \
    static size_t count(const void *b) { return P##_chapter_count(b); } \
    static uint32_t offset(const void *b, size_t i) { return P##_chapter_byte_offset(b, i); } \
    static uint32_t total(const void *b) { return P##_total_bytes(b); } \
    static re_fragment_kind_t kind(const void *b) { return P##_fragment_kind(b); } \
    static esp_err_t stream(void *b, size_t i, re_doc_sink_fn sink, void *ctx) { return P##_stream(b, i, sink, ctx); } \
    static size_t nav_count(void *b) { return P##_navigation_count(b); } \
    static size_t nav_chapter(void *b, size_t i) { return P##_navigation_chapter(b, i); } \
    static uint8_t nav_level(void *b, size_t i) { return P##_navigation_level(b, i); } \
    static size_t nav_offset(void *b, size_t i) { return P##_navigation_source_offset(b, i); } \
    static esp_err_t nav_title(void *b, size_t i, char *out, size_t n) { return P##_navigation_title(b, i, out, n); } \
    static esp_err_t title(void *b, size_t i, char *out, size_t n) { return P##_chapter_title(b, i, out, n); } \
    static esp_err_t name(void *b, size_t i, char *out, size_t n) { return P##_chapter_name(b, i, out, n); } \
    static esp_err_t load(void *b, size_t i, const char *a, size_t s, size_t *to, html_text_t *out, html_body_output_t output) { \
        return P##_load_projection(b, i, a, s, to, out, output); \
    } \
    static esp_err_t image(void *b, size_t i, const char *src, uint8_t **data, size_t *n, bool *png) { \
        return P##_image(b, i, src, data, n, png); \
    } \
    static esp_err_t dimensions(void *b, size_t i, const char *src, unsigned *w, unsigned *h) { \
        return P##_image_dimensions(b, i, src, w, h); \
    }

#define BOOK_FMT_CORE_RES_PATH_LINK_ASSET_SIZE(R, P, T, K, S) .doc = {.open = open_format, .close = close_format, .count = count, \
    .offset = offset, .total = total, .kind = kind, .stream = stream, .resource = R, .resource_size = S, .path = P, .target = T, .asset_key = K}
#define BOOK_FMT_CORE_RES_PATH_LINK_ASSET(R, P, T, K) BOOK_FMT_CORE_RES_PATH_LINK_ASSET_SIZE(R,P,T,K,NULL)
#define BOOK_FMT_CORE_RES_PATH_LINK(R, P, T) BOOK_FMT_CORE_RES_PATH_LINK_ASSET(R,P,T,NULL)
#define BOOK_FMT_CORE_RES_PATH(R,P) BOOK_FMT_CORE_RES_PATH_LINK(R,P,NULL)
#define BOOK_FMT_CORE_RES(R) BOOK_FMT_CORE_RES_PATH(R, NULL)
#define BOOK_FMT_CORE BOOK_FMT_CORE_RES(NULL)
#define BOOK_FMT_NAV .nav_count = nav_count, .nav_chapter = nav_chapter, .nav_level = nav_level, \
                     .nav_offset = nav_offset, .nav_title = nav_title, .title = title
#define BOOK_FMT_MARKUP_OPS BOOK_FMT_NAV, .load = load, .name = name, .image = image, .dimensions = dimensions
#define BOOK_FMT_HTML_RES_PATH_LINK(R,P,T) BOOK_FMT_CORE_RES_PATH_LINK(R,P,T), BOOK_FMT_MARKUP_OPS
#define BOOK_FMT_HTML_RES_PATH(R,P) BOOK_FMT_HTML_RES_PATH_LINK(R,P,NULL)
#define BOOK_FMT_HTML_RES(R) BOOK_FMT_HTML_RES_PATH(R, NULL)
#define BOOK_FMT_HTML BOOK_FMT_HTML_RES(NULL)
