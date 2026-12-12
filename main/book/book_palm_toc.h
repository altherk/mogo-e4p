/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：传统 MOBI 与 KF8 共用的有界 HTML 目录扫描。
 * English: Bounded HTML contents scanner shared by legacy MOBI and KF8.
 */
#pragma once
#include "book_mobi_markup.h"

#define BOOK_PALM_TOC_STACK 16u
#define BOOK_PALM_TOC_LABEL 1024u

typedef struct {
    uint32_t section; ///< 适配器的章节号；UINT32_MAX 为分组 / Adapter section; UINT32_MAX indicates a group
    uint32_t byte; ///< 适配器的源字节坐标 / Adapter source-byte coordinate
} book_palm_toc_target_t;

typedef struct {
    book_palm_toc_target_t target;
    size_t used;
    uint16_t lists;
    uint8_t capture;
    bool any;
    struct { uint8_t level; bool emitted; } stack[BOOK_PALM_TOC_STACK];
    char label[BOOK_PALM_TOC_LABEL];
} book_palm_toc_t;

/// 验证内链且填入原格式坐标，不读正文。/ Validate an internal link and fill source coordinates without reading body content.
typedef bool (*book_palm_toc_resolve_fn)(void *ctx, const mobi_token_t *link, book_palm_toc_target_t *target);
/// 接收一条带原编码标题的目录项；实际添加后置 published。/ Receive a row with a source-encoded label; set published once added.
typedef esp_err_t (*book_palm_toc_emit_fn)(void *ctx, book_palm_toc_target_t target, uint8_t level,
                                         const char *title, size_t len, bool *published);
/// 识别作者标注的目录 nav。/ Identify an explicitly marked contents nav.
bool book_palm_toc_marker(const mobi_token_t *token);
/// 扫描调用方已限定范围的目录标记；结构只更新目录，不切分正文。/ Scan caller-bounded contents markup without changing body segmentation.
esp_err_t book_palm_toc_consume(book_palm_toc_t *toc, const mobi_token_t *token,
                                book_palm_toc_resolve_fn resolve, book_palm_toc_emit_fn emit, void *ctx);

/// 就地规范化已解码的目录标签。普通文本和无属性内联标记不分配；复杂标记仍遵守历史标签语义。
/// Normalize an owned, decoded label. Plain text and attribute-free inline wrappers allocate nothing; complex markup keeps historic label semantics.
/// 输入缓冲有至少 *len+1 字节；带标记时成功可替换 *label，失败原缓冲仍归调用方。
/// Supply at least *len+1 input bytes. Success can replace a marked-up label; failure leaves the input caller-owned.
esp_err_t book_palm_toc_label(char **label, size_t *len);
