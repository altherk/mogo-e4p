/* SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：无 DRM MOBI6 与纯文本 PalmDOC 书源；双格式文件的旧 MOBI6 路径由适配层选用。
 * English: DRM-free MOBI6 and plain PalmDOC source; the adapter selects the legacy rendition for hybrids.
 * 冻结：v1 分段与规范化坐标用于持久化进度；改变前必须迁移进度与书签。
 * Frozen: v1 segment/normalization coordinates persist; migrate progress/bookmarks before changing them.
 */
#pragma once
#include "html_text.h"
#include "../reader_engine/re_doc.h"

typedef struct book_mobi book_mobi_t;
esp_err_t book_mobi_open(const char *path, book_mobi_t **out);
void book_mobi_close(book_mobi_t *book);
size_t book_mobi_chapter_count(const book_mobi_t *book);
size_t book_mobi_navigation_count(const book_mobi_t *book);
/// 返回目录深度。/ Return the TOC level.
uint8_t book_mobi_navigation_level(const book_mobi_t *book, size_t position);
size_t book_mobi_navigation_chapter(const book_mobi_t *book, size_t position);
size_t book_mobi_navigation_source_offset(const book_mobi_t *book, size_t position);
esp_err_t book_mobi_navigation_title(const book_mobi_t *book, size_t position, char *buf, size_t cap);
esp_err_t book_mobi_chapter_title(const book_mobi_t *book, size_t index, char *buf, size_t cap);
esp_err_t book_mobi_chapter_name(const book_mobi_t *book, size_t index, char *buf, size_t cap);
esp_err_t book_mobi_load_target(book_mobi_t *book, size_t index, const char *anchor,
                                size_t source_offset, size_t *text_offset, html_text_t *out);
/// 按需生成 MOBI6 正文流或精简定位证据。/ Produce MOBI6 flow or compact position evidence as requested.
esp_err_t book_mobi_load_projection(book_mobi_t *book,size_t i,const char *anchor,size_t source_offset,
                                    size_t *text_offset,html_text_t *out,html_body_output_t output);
/// 解码完整 PalmDOC 章，不解析标记；成功时交出 UTF-8 所有权。/ Decode a complete PalmDOC chapter without markup and transfer its UTF-8 on success.
esp_err_t book_mobi_load_plain(book_mobi_t *book,size_t index,char **utf8,size_t *len);
uint32_t book_mobi_total_bytes(const book_mobi_t *book);
uint32_t book_mobi_chapter_byte_offset(const book_mobi_t *book, size_t index);
/// 只查询本 PDB 内的绝对记录区间；无效 URI 返回 0，不探读图片。
/// Query the exact record range in this PDB without I/O; zero means the URI is invalid.
uint64_t book_mobi_asset_key(const book_mobi_t *book,const char *src);
/// 只从记录表解析原图号，不移动文件游标。/ Resolve the raw image number from the record table without changing the file position.
int book_mobi_record_image(const book_mobi_t *book,const char *value,size_t len);
/// 有界读取完整栅格记录；PDB 不含资源 CRC。/ Read a complete bounded raster record; PDB has no resource CRC.
esp_err_t book_mobi_verify_image(book_mobi_t *book,unsigned record,size_t *used);
esp_err_t book_mobi_image(book_mobi_t *book, size_t chapter, const char *src,
                          uint8_t **data, size_t *size, bool *png);
esp_err_t book_mobi_image_dimensions(book_mobi_t *book, size_t chapter, const char *src,
                                     unsigned *width, unsigned *height);
esp_err_t book_mobi_cover_bounded(const char *path, uint8_t **data, size_t *size, bool *png, size_t budget);
esp_err_t book_mobi_metadata(const char *path, char *title, size_t title_cap, char *author, size_t author_cap);
esp_err_t book_mobi_metadata_cached(const char *path, char *title, size_t title_cap, char *author, size_t author_cap);

/// 片段的标记/原编码。/ Fragment markup and source encoding.
re_fragment_kind_t book_mobi_fragment_kind(const book_mobi_t *book);
/// 顺序读取片段原文，不经旧排版规范化。/ Stream the fragment without legacy layout normalization.
esp_err_t book_mobi_stream(book_mobi_t *book, size_t i, re_doc_sink_fn sink, void *ctx);

/// 解析格式原生链接为片段和未转码源字节。/ Resolve a native link to its fragment and undecoded source-byte coordinate.
bool book_mobi_link_target(const book_mobi_t *book,const char *uri,size_t *fragment,uint32_t *offset);
