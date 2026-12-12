/* SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：无 DRM KF8（AZW3）书源；双格式文件固定使用 KF8 分支，不改原书。
 * English: DRM-free KF8 (AZW3) source; hybrids always select the KF8 rendition, never modifying originals.
 * 冻结：v1 进度以组装章节 HTML 字节坐标为基础；改变分支选择、切分或规范化坐标前必须迁移进度与书签。
 * Frozen: v1 progress uses assembled chapter HTML byte coordinates; migrate progress/bookmarks before changing selection, splitting or normalization.
 */
#pragma once
#include "html_text.h"
#include "../reader_engine/re_doc.h"

typedef struct book_kf8 book_kf8_t;

/// 原整章解析预算；更长的组装正文只走流式切片。/ Legacy full-chapter budget; longer assembled bodies use streamed slices only.
#define BOOK_KF8_FLAT_CHAPTER_LIMIT (1024u * 1024u)

esp_err_t book_kf8_open(const char *path, book_kf8_t **out);
void book_kf8_close(book_kf8_t *book);
size_t book_kf8_chapter_count(const book_kf8_t *book);
size_t book_kf8_navigation_count(const book_kf8_t *book);
/// 纯目录分组返回 SIZE_MAX。/ Pure TOC groups return SIZE_MAX.
size_t book_kf8_navigation_chapter(const book_kf8_t *book, size_t position);
/// 返回自零起的目录深度。/ Return zero-based TOC depth.
uint8_t book_kf8_navigation_level(const book_kf8_t *book, size_t position);
size_t book_kf8_navigation_source_offset(const book_kf8_t *book, size_t position);
esp_err_t book_kf8_navigation_title(const book_kf8_t *book, size_t position, char *buf, size_t cap);
esp_err_t book_kf8_chapter_title(const book_kf8_t *book, size_t index, char *buf, size_t cap);
esp_err_t book_kf8_chapter_name(const book_kf8_t *book, size_t index, char *buf, size_t cap);
/// 按需生成 KF8 正文流或精简定位证据。/ Produce KF8 flow or compact position evidence as requested.
esp_err_t book_kf8_load_projection(book_kf8_t *b, size_t i, const char *anchor, size_t source_offset,
                               size_t *text_offset, html_text_t *out,html_body_output_t output);
esp_err_t book_kf8_load_target(book_kf8_t *book, size_t index, const char *anchor,
                               size_t source_offset, size_t *text_offset, html_text_t *out);
uint32_t book_kf8_total_bytes(const book_kf8_t *book);
uint32_t book_kf8_chapter_byte_offset(const book_kf8_t *book, size_t index);
/// 只查询本 PDB 内的绝对记录区间；无效 URI 返回 0，不探读图片。
/// Query the exact record range in this PDB without I/O; zero means the URI is invalid.
uint64_t book_kf8_asset_key(const book_kf8_t *book,const char *src);
esp_err_t book_kf8_image(book_kf8_t *book, size_t chapter, const char *src,
                         uint8_t **data, size_t *size, bool *png);
esp_err_t book_kf8_image_dimensions(book_kf8_t *book, size_t chapter, const char *src,
                                    unsigned *width, unsigned *height);
esp_err_t book_kf8_cover_bounded(const char *path, uint8_t **data, size_t *size,
                                 bool *png, size_t budget);
esp_err_t book_kf8_metadata(const char *path, char *title, size_t title_cap,
                            char *author, size_t author_cap);
esp_err_t book_kf8_metadata_cached(const char *path, char *title, size_t title_cap,
                                   char *author, size_t author_cap);

/// 片段的标记/原编码。/ Fragment markup and source encoding.
re_fragment_kind_t book_kf8_fragment_kind(const book_kf8_t *book);
/// 顺序读取片段原文，不经旧排版规范化。/ Stream the fragment without legacy layout normalization.
esp_err_t book_kf8_stream(book_kf8_t *book, size_t i, re_doc_sink_fn sink, void *ctx);

/// 流式读取章节本地资源，不接受网络地址或外部文件。/ Stream a local chapter resource, never a network URL or external file.
esp_err_t book_kf8_resource(book_kf8_t *book, size_t i, const char *href, size_t limit,
                              re_doc_sink_fn sink, void *ctx);

/// 解析格式原生链接为片段和未转码源字节。/ Resolve a native link to its fragment and undecoded source-byte coordinate.
/// 校验并读取旧 partNNNN.html 别名。/ Validate the legacy partNNNN.html spelling and return its fragment.
bool book_kf8_compat_part(const char *path,size_t *chapter);
bool book_kf8_link_target(const book_kf8_t *book,const char *uri,size_t *fragment,uint32_t *offset);
