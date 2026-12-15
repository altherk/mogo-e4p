/* SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：传统 MOBI 的有界标记与字节坐标适配。
 * English: Bounded legacy MOBI markup and byte-coordinate adaptation.
 */
#pragma once
#include "../reader_engine/re_legacy_text.h"
#include "html_text.h"

#define MOBI_TAG_MAX 8192u
#define MOBI_SEGMENT_MAX (256u * 1024u)
#define MOBI_NAV_MAX 2048u
#define PALM_TARGET_MAX (2048u+1u)
#define MOBI_TITLE_CAP 128u

typedef re_markup_token_t mobi_token_t;

/* 中文：末尾不完整标签返回零，不消耗任何字节。
 * English: Return zero for an incomplete trailing tag without consuming it. */
static inline size_t book_mobi_token(const char *data,size_t len,bool final,mobi_token_t *token) {
    return re_markup_palm_next(data,len,final,token);
}
static inline bool book_mobi_attr(const mobi_token_t *token,const char *name,const char **value,size_t *len) {
    return re_markup_palm_attr(token,name,value,len);
}
static inline bool book_mobi_number(const char *value,size_t len,uint32_t *number) {
    return re_legacy_palm_number(value,len,number);
}
/// `recindex` 是相对首图的 1 基号码；无效时返回 -1。/ recindex is one-based relative to first art; -1 if invalid.
int book_mobi_image_index(const char *value,size_t len,uint32_t first,uint32_t records);
typedef struct {
    uint32_t first,records,boundary; ///< 首图、记录总数、须排除的混合边界 / First art, record count, and excluded hybrid boundary
    bool kf8; ///< KF8 优先使用作者提供的 URI / KF8 gives authored URIs precedence
} book_palm_art_t;
/// 旧投影保留原始图号并直接发出记录资源。/ Emit a compatibility raster from its original record number.
int book_palm_record_art(void *ctx,const char *attrs,const char *end,char *path);
esp_err_t book_mobi_decode(const char *data, size_t len, uint32_t encoding, char **out, size_t *size);
bool book_mobi_utf8(const char *data, size_t len);
/// 解码标头标题并仅在 UTF-8 字符边界截断。/ Decode header metadata and truncate only at a UTF-8 boundary.
esp_err_t book_palm_metadata_text(const uint8_t *s,size_t len,uint32_t encoding,char *out,size_t cap);
/// 将已核准区间拷贝到流接收方的缓冲光标。/ Copy a previously bounded range to the sink's buffer cursor.
esp_err_t book_palm_copy_span(void *ctx,const uint8_t *bytes,size_t len);
/// 复制目录标题；缓冲不足时返回错误，不截断标题。/ Copy a TOC title; report a short buffer without truncating.
esp_err_t book_palm_copy_title(const char *title,char *out,size_t cap);
/// 把第一个匹配的正文块标记为目录章题。/ Mark the first matching body block as a TOC heading.
void book_palm_mark_heading(html_text_t *body,const char *title);
typedef struct {
    char *s; ///< 唯一拥有的 UTF-8 缓冲，调用者释放 / Sole owned UTF-8 buffer, freed by the caller
    size_t len, cap; ///< 文字字节数和分配容量 / Text length and allocation capacity
    size_t limit; ///< 非零时限制缓冲有效载荷 / Optional tighter payload bound
} book_palm_markup_buf_t;

/// 追加已验证的 UTF-8 或生成的标记；超过上限或分配失败时不改缓冲。
/// Append validated UTF-8 or generated markup; preserve the buffer on bound or allocation failure.
bool book_palm_markup_append(book_palm_markup_buf_t *out, const char *s, size_t len, size_t max_bytes);
/// 校验源区间并直接写入正规化缓冲；不分配单词或单标签的临时字符串。
/// Validate a source span and write directly into the normalization buffer without per-token allocations.
esp_err_t book_palm_markup_decode(book_palm_markup_buf_t *out, const char *s, size_t len, uint32_t encoding);
typedef struct {
    re_legacy_site_t *items; ///< 惰性分配的坐标表；由调用方释放 / Lazily allocated coordinates, freed by caller
    size_t count; ///< 当前累计目标个数 / Number of accumulated targets
} book_palm_targets_t;
/// 第一个真实定位才分配；所有调用使用同一格式上限。/ Allocate only for the first real landing; callers keep one format-specific cap.
esp_err_t book_palm_target_add(book_palm_targets_t *targets,uint32_t raw,size_t max);
/// 同一原始字节流可反复回放；格式钩子只接收当前标签。/ Replay the same raw bytes; format hooks see only the current tag.
typedef struct {
    html_read_fn read; ///< 重放完全相同的原始字节 / Replay the same raw bytes on each call
    void *source; ///< 可回放源的上下文 / Replayable source context
    size_t len; ///< 原始章长 / Raw chapter length
    uint32_t encoding,origin; ///< 原始编码与全书字节基址 / Source code page and book-relative byte base
    book_palm_art_t art; ///< 书内记录索引的参数 / Parameters for in-book asset indexes
    html_body_output_t output; ///< 正文、切片证据或混排坐标 / Body, slice evidence or hybrid coordinates
    uint32_t (*icon_note)(const void *,uint32_t); ///< 可选反向图标定位，仅限未转码 MOBI6 / Optional reverse icon lookup, untranslated MOBI6 only
    void *format; ///< 格式钩子的上下文 / Format hook context
    esp_err_t (*collect)(void *,const mobi_token_t *,book_palm_targets_t *); ///< 收集原始目标和资源元数据 / Collect raw targets and resource metadata
    esp_err_t (*rewrite)(void *,const mobi_token_t *,book_palm_markup_buf_t *); ///< 只替换当前标签；空输出保留原标签 / Replace a single tag; empty output keeps it
    const char *(*css)(void *,size_t *,bool *); ///< 返回外部样式及其借用状态 / Return external styles and whether they are borrowed
} book_palm_projection_t;

/// 分块回放兼容正文；成功后才发布正文和历史落点。/ Replay compatibility prose in chunks and publish prose and historical landing only on success.
esp_err_t book_palm_project(const book_palm_projection_t *p,const char *anchor,size_t source_offset,
                            size_t *text_offset,html_text_t *out);
#ifndef ESP_PLATFORM
/// 宿主夹具使用的只读视图。/ Read-only view for host fixtures.
typedef struct { const char *raw; size_t len; } book_palm_fixture_t;
esp_err_t book_palm_fixture_read(void *ctx,esp_err_t (*sink)(void *,const uint8_t *,size_t),void *sink_ctx);
esp_err_t book_mobi_project_validated(const char *raw, size_t len, uint32_t start, uint32_t encoding,
                           uint32_t first_image, uint32_t record_count, const char *anchor,
                           size_t source_offset, size_t *text_offset, html_text_t *out,bool coordinates_only);
#endif
