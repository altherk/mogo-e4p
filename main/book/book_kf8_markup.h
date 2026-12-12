/* SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：KF8 有界标记适配：base32 URI、外部 CSS 流提取、SVG 位图解包与同章脚注映射。
 * English: Bounded KF8 markup adapter: base32 URIs, CSS flow extraction, SVG raster unpacking and same-chapter notes.
 */
#pragma once
#include "book_mobi_markup.h"

#define KF8_CSS_FLOW_MAX 16u
#define KF8_CSS_FILE_MAX (128u * 1024u)
#define KF8_CSS_TOTAL_MAX (256u * 1024u)
#define KF8_SVG_FLOW_MAX (16u * 1024u)

typedef struct {
    uint32_t frag_id;       ///< 全局 FRAG 下标 / Global FRAG index
    uint32_t assembled_off; ///< 在当前组装章节 HTML 内的字节起点 / Byte start inside assembled chapter HTML
    uint32_t len;           ///< 该 FRAG 的字节数 / Byte length of this FRAG
} kf8_chapter_frag_t;

/// 按 FDST 流号读取辅助流（如 SVG 包装）；超过 max_bytes 返回错误。
/// Read an auxiliary FDST flow (such as an SVG wrapper), rejecting flows larger than max_bytes.
typedef esp_err_t (*kf8_read_flow_fn)(void *ctx, uint32_t flow_index,
                                      char **out_data, size_t *out_len, size_t max_bytes);

/// 解析 Kindle 的片段定位 URI。/ Parse a Kindle fragment-position URI.
bool book_kf8_parse_pos_uri(const char *uri, size_t len, uint32_t *fid, uint32_t *offset);

/// 解析 KF8 使用的 base32（0-9、A-V，不区分大小写）。
/// Decode KF8 base32 (0-9, A-V, case-insensitive).
bool book_kf8_parse_base32(const char *s, size_t len, uint32_t *out);
/// 将 Kindle 嵌图引用限定在包内的有效 PDB 记录。/ Resolve a Kindle embed URI to a valid in-package PDB record.
bool book_kf8_resolve_embed_uri(const char *uri,size_t len,uint32_t first_image,
    uint32_t records,uint32_t boundary,uint32_t *out_rec);

/// 解析非正文 FDST 流引用。/ Parse a non-body FDST flow reference.
bool book_kf8_parse_flow_uri(const char *uri, size_t len, uint32_t *out_flow);
/// 将样式表中的 url(kindle:embed:XXXX...) 改写为 url('kf8-<rec>')；不触碰外部 URL。
/// Rewrite url(kindle:embed:XXXX...) inside CSS to url('kf8-<rec>'); leave external URLs alone.
esp_err_t book_kf8_rewrite_css(const char *css, size_t len, uint32_t first_image,
                               uint32_t records, uint32_t boundary,
                               char **out, size_t *out_len);

/// 按已收集的顺序加载章节样式流。/ Load chapter CSS flows in their collected order.
typedef const char *(*kf8_chapter_css_fn)(void *ctx,const uint16_t *links,size_t count,bool overflow,
                                         size_t *css_len,bool *borrowed);
/// 分块重放 KF8 骨架与片段，仅重写当前标签。/ Replay KF8 skeleton and fragments in chunks, rewriting only the current tag.
esp_err_t book_kf8_project(html_read_fn read,void *source,size_t len,uint32_t encoding,book_palm_art_t art,
    const kf8_chapter_frag_t *frags,size_t frag_count,kf8_read_flow_fn read_flow,void *flow_ctx,
    kf8_chapter_css_fn read_css,const char *anchor,size_t source_offset,size_t *text_offset,html_text_t *out,html_body_output_t output);
#ifndef ESP_PLATFORM
esp_err_t book_kf8_markup(const char *raw, size_t len, uint32_t encoding,
                          uint32_t first_image, uint32_t records, uint32_t boundary,
                          const kf8_chapter_frag_t *frags, size_t frag_count,
                          kf8_read_flow_fn read_flow, void *flow_ctx,
                          const char *css, size_t css_len,
                          const char *anchor, size_t source_offset,
                          size_t *text_offset, html_text_t *out);
#endif
