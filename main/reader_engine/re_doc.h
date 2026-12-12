/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：统一书源的所有权与章节索引；不解析正文或读写进度。
 * English: Unified source ownership and chapter index; does not parse text or read/write progress.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

/// 正文或必要目录受到不支持的 DRM 保护。/ Body or required metadata uses unsupported DRM.
#define RE_ERR_DRM_PROTECTED ((esp_err_t)0xd031)

typedef enum {
    RE_DOC_TXT, ///< 文本 / Plain text
    RE_DOC_EPUB, ///< EPUB ZIP 容器 / EPUB ZIP container
    RE_DOC_MOBI6, ///< 旧 MOBI 分支 / Legacy MOBI branch
    RE_DOC_KF8, ///< KF8 分支 / KF8 branch
    RE_DOC_PALMDOC, ///< PalmDOC 纯文本容器 / Plain-text PalmDOC container
} re_doc_format_t;

typedef struct {
    re_doc_format_t preferred; ///< 内容建议的格式 / Content-preferred format
    re_doc_format_t active; ///< 兼容旧坐标时实际读取的格式 / Active format preserving legacy coordinates
    bool hybrid; ///< 已确认有 KF8 边界与第二头 / Confirmed KF8 boundary and secondary header
} re_doc_probe_t;

/// 同时报告内容建议与当前兼容分支。/ Report both the content preference and the current compatibility route.
esp_err_t re_doc_detect(const char *path, re_doc_probe_t *out);

/// 在现有四种扩展名入口内探测内容；具体解码器仍独立验证格式。
/// Probe content at the four existing extension entry points; the decoder still validates its format.
esp_err_t re_doc_probe(const char *path, re_doc_format_t *out);

typedef enum {
    RE_FRAGMENT_TEXT_UTF8, ///< 已解码的纯文本 / Decoded plain text
    RE_FRAGMENT_TEXT_CP1252, ///< 原始 Windows-1252 纯文本 / Original Windows-1252 plain text
    RE_FRAGMENT_HTML_DETECT, ///< 容器提供的完整标记字节，首块探测 BOM / Container markup, detect BOM in first chunk
    RE_FRAGMENT_HTML_UTF8, ///< 原始 UTF-8 标记 / Original UTF-8 markup
    RE_FRAGMENT_HTML_CP1252, ///< 原始 Windows-1252 标记 / Original Windows-1252 markup
} re_fragment_kind_t;

typedef esp_err_t (*re_doc_sink_fn)(void *ctx, const uint8_t *bytes, size_t len);

typedef struct {
    esp_err_t (*open)(const char *path, void **state); ///< 成功时交付所有权 / Transfers ownership on success
    void (*close)(void *state); ///< 释放实例 / Releases an instance
    size_t (*count)(const void *state); ///< 文档片段数 / Document fragment count
    const char *(*path)(const void *state,size_t fragment); ///< 可选包内规范路径，借用至关书 / Optional canonical package path, borrowed until close
    bool (*target)(const void *state,const char *uri,size_t *fragment,uint32_t *source_offset); ///< 可选原始链接坐标 / Optional native link coordinates
    uint32_t (*offset)(const void *state, size_t fragment); ///< 旧版累计坐标 / Legacy cumulative coordinate
    uint32_t (*total)(const void *state); ///< 旧版总字节数 / Legacy total byte count
    re_fragment_kind_t (*kind)(const void *state); ///< 片段标记和编码 / Fragment markup and encoding
    esp_err_t (*stream)(void *state, size_t i, re_doc_sink_fn sink, void *ctx); ///< 经验证的片段读取 / Validated fragment stream
    esp_err_t (*resource)(void *state, size_t i, const char *href, size_t limit,
                          re_doc_sink_fn sink, void *ctx); ///< 只读本书资源 / Local book resource only
    size_t (*resource_size)(void *state,size_t i,const char *href); ///< 可选目录长度提示，未知则 SIZE_MAX / Optional catalog size hint, or SIZE_MAX
    uint64_t (*asset_key)(const void *state,const char *uri); ///< 包内精确记录区间键；零表示不可证明 / Exact in-package record range key; zero if unproven
    int (*image_record)(const void *state,const char *index,size_t len); ///< 源图号转绝对记录号，不读资源 / Raw image number to absolute record without I/O
    esp_err_t (*verify_image_record)(void *state,unsigned record,size_t *used); ///< 流结束后核验栅格及累计开销 / Verify raster and cumulative cost after source EOF
} re_doc_ops_t;

typedef struct re_doc {
    const re_doc_ops_t *ops; ///< 借用静态适配器 / Borrowed static adapter
    void *state; ///< 适配器拥有的私有实例 / Owned private adapter instance
    re_doc_format_t format; ///< 当前格式 / Current format
    bool hybrid; ///< 已验证混合边界 / Verified hybrid boundary
    const struct re_doc *shadow; ///< 已打开的同包旧分支，仅在串行会话内借用 / Same-package legacy branch, borrowed only within the serialized session
} re_doc_t;

typedef const re_doc_ops_t *(*re_doc_select_fn)(re_doc_format_t format);

/// 先关闭旧书，再按探测结果打开；doc 初次使用须清零，失败后为空。
/// Close the old book, then open the detected format; initialize doc to zero before first use. Failure leaves it empty.
esp_err_t re_doc_open(re_doc_t *doc, const char *path, re_doc_select_fn select);
/// 只打开已通过容器探测的混合书 KF8 分支；不改变原书源的旧坐标。
/// Open only the validated KF8 branch of a hybrid; leave the original source's legacy coordinates unchanged.
esp_err_t re_doc_open_hybrid_kf8(re_doc_t *doc, const char *path, re_doc_select_fn select);
/// 可重复关闭，且可传 NULL。/ Idempotent; accepts NULL.
void re_doc_close(re_doc_t *doc);
/// 返回片段数；关闭状态为零。/ Return fragment count, or zero when closed.
size_t re_doc_count(const re_doc_t *doc);
/// 返回片段的旧版累计坐标；越界为零。/ Return the legacy cumulative coordinate, or zero out of range.
uint32_t re_doc_offset(const re_doc_t *doc, size_t fragment);
/// 返回原阅读进度口径的累计字节数。/ Return the total bytes in existing progress coordinates.
uint32_t re_doc_total(const re_doc_t *doc);

/// 查询文档片段种类与编码；不执行 I/O。/ Query document fragment kind and encoding without I/O.
re_fragment_kind_t re_doc_fragment_kind(const re_doc_t *doc);
/// 顺序送入标记或纯文本。借用只在回调内有效，不能重入活动书源；整体成功前不得提交解析结果。
/// Stream markup or plain text in order. Borrowed bytes last only for the callback. Do not reenter the
/// document; commit parsed results only after the entire stream succeeds.
esp_err_t re_doc_stream_fragment(const re_doc_t *doc, size_t i, re_doc_sink_fn sink, void *ctx);

/// 按本章相对引用流式读取包内资源，禁止网络及文件系统回退。成功前回调数据未提交。
/// Stream a chapter-relative in-book resource, with no network or filesystem fallback. Sink bytes are provisional until success.
esp_err_t re_doc_stream_resource(const re_doc_t *doc, size_t i, const char *href, size_t limit,
                                  re_doc_sink_fn sink, void *ctx);

/// 包内资源的目录大小；不读载荷且不替代流校验，未知返回 SIZE_MAX。/ In-package catalog size without reading or validating the payload; SIZE_MAX if unavailable.
size_t re_doc_resource_size(const re_doc_t *doc,size_t i,const char *href);

/// 只比较同一打开容器内的包内记录；两个不同书源的区间碰巧相同不能通过。
/// Compare records from the same open container only; coincident ranges in unrelated books do not match.
bool re_doc_same_asset(const re_doc_t *doc,const re_doc_t *ref,const char *uri,const char *alias);

/// 解析格式原生的文内位置；不接受外链，不读卡。/ Resolve a format-native in-book position; no external URLs or I/O.
bool re_doc_link_target(const re_doc_t *doc,const char *uri,size_t *fragment,uint32_t *source_offset);
