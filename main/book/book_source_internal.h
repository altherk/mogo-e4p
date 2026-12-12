/* SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：书源编码和章节解析，不依赖界面。
 * English: Source encoding and chapter parsing without UI dependencies.
 * 冻结：保留原文件偏移，无效编码替换，不写文件。
 * Frozen: Preserve original byte offsets, replace invalid encoding, never write files.
 */
#pragma once
#include "book_source.h"
#include "book_epub.h"
#include "book_txt_codec.h"
#include "../reader_engine/re_html.h"
#include <stdbool.h>
#include <stdio.h>
#define BOOK_CHAPTER_MAX 2048
#define BOOK_TXT_NAV_MAX 4096
#define BOOK_CHAPTER_BYTES_MAX (96 * 1024)
typedef struct {
    uint32_t offset; ///< 原文件偏移 / Original file offset
    char title[128]; ///< UTF-8 标题，长标题按字符边界截断 / UTF-8 title, truncated at a character boundary
} book_entry_t;
typedef struct {
    uint32_t part; ///< 存量排版分段 / Existing layout segment
    uint32_t text_offset; ///< 分段内的 UTF-8 字节偏移 / UTF-8 byte offset within the segment
    uint8_t level; ///< 相对父卷的深度 / Depth relative to the parent volume
    uint8_t reserved[3]; ///< 缓存保留字节 / Reserved cache bytes
    char title[128]; ///< 目录标题 / TOC title
} book_txt_nav_t;
typedef struct {
    FILE *file; ///< 文件句柄 / File handle
    book_entry_t *entries; ///< PSRAM 目录 / PSRAM index
    size_t count; ///< 排版分段数 / Layout segment count
    book_txt_nav_t *nav; ///< 与排版分段独立的逻辑目录 / Logical TOC independent of layout segments
    size_t nav_count, nav_capacity; ///< 逻辑目录条数及容量 / Logical TOC count and capacity
    uint32_t total; ///< 文件长度 / File length
    book_txt_encoding_t encoding; ///< 原文件编码 / Original source encoding
    uint32_t bom; ///< BOM 字节数 / BOM size
} book_txt_t;
/// 建立 TXT 目录。/ Build the TXT index.
esp_err_t book_txt_open(book_txt_t *book, const char *path);
/// 加载一章并转为 UTF-8。/ Load a chapter as UTF-8.
esp_err_t book_txt_load(book_txt_t *book, size_t i, char **utf8, size_t *len);

/// 解码 TXT / PalmDOC 正文和 UTF-8 目录坐标。/ Decode TXT / PalmDOC body and UTF-8 TOC coordinates.
esp_err_t book_source_load_plain(size_t i,size_t src,size_t *offset,html_text_t *out);
/// 借用当前书源以加载片段，仅供既有串行访问边界使用。/ Borrow the active document for fragment loads at the existing serialized access boundary.
const re_doc_t *book_active_doc(void);
/// 验证当前标记章投影与旧整章字节恒等。/ Verify identity with the active markup chapter's complete legacy byte stream.
esp_err_t book_source_verify_projection(const re_doc_t *doc,size_t fragment,const char *text,size_t len,
                                        book_epub_prose_site_fn site,void *ctx);
typedef struct {
    bool (*append)(void *ctx,const char *bytes,size_t len); ///< 仅借用本次历史折叠输出 / Borrow only this folded output
    bool (*block)(void *ctx,uint32_t begin,uint32_t end_flags); ///< 旧正文块，不含分隔符，采用 HTML_SLICE_* 标志 / Legacy block without separators, using HTML_SLICE_* flags
    re_html_slice_fn visit; ///< 同流的原生切片，数据尚未提交 / Native slice from the same stream, still provisional
    book_epub_prose_site_fn site; ///< 尚未提交的原始标记及旧坐标 / Provisional raw markup and legacy coordinates
    const book_prose_headings_t *headings; ///< 仅 Palm 需要，验证后备正文不改变历史题头 / Palm only; preserve historical headings on fallback
    void *ctx; ///< 同步借用 / Synchronously borrowed state
} book_prose_windows_t;
/// 从活动书的内存目录收集旧题头，不读取正在扫描的片段。/ Seal headings from the active in-memory TOC without reading a fragment in progress.
bool book_source_prose_headings(size_t fragment,book_prose_headings_t *out);
/// 并行验证原始片段和历史窗口，不产生旧整章正文或排版块。/ Verify raw slices and historical windows without materializing a flat body or styled blocks.
esp_err_t book_walk_prose(const re_doc_t *doc,size_t fragment,const book_prose_windows_t *windows);
/// 串行惰性打开混合书的候选 KF8 版；失败不改旧书源，借用仅保留至关闭。
/// Lazily open the hybrid KF8 candidate within the serialized boundary; failure leaves the legacy source intact. Borrow until close.
const re_doc_t *book_active_hybrid_doc(void);
typedef struct {
    char *utf8; ///< 符合候选条件的历史文字；不符合时为空 / Eligible historical text, null for an ineligible candidate
    size_t len; ///< 全长，用于累计限额 / Full length, including ineligible candidates, for the aggregate budget
    size_t landing; ///< 已确认的旧目标位置 / Verified historical landing
} book_hybrid_probe_t;
/// 核对混合书旧坐标；调用者释放 utf8，不接管排版表。/ Verify hybrid coordinates; the caller frees utf8 and receives no layout tables.
esp_err_t book_hybrid_probe(const re_doc_t *doc,size_t chapter,size_t source,book_hybrid_probe_t *out);
/// 借用当前书的已装载字体族 / Borrow the active book's loaded family.
const char *book_active_font_family(unsigned slot);
/// 分块转码，不加载完整 TXT 片段。/ Transcode in blocks without loading the whole TXT fragment.
esp_err_t book_txt_stream(book_txt_t *book, size_t i, re_doc_sink_fn sink, void *ctx);
