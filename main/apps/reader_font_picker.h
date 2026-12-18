/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：从阅读页迁出的字体选择面板，管理目录页、预览准备及卡片绘制。
 * English: Reading font sheet extracted from the book page: catalog paging, preview prep and card paint.
 */
#pragma once

#include "font/ttf_font.h"

typedef struct {
    /// 复制本地化文本，保持 UTF-8 字符完整。/ Copy localized text without splitting UTF-8 characters.
    void (*copy)(char *dst, size_t cap, const char *src);
    /// 按已解析的像素字号截断文本。/ Clip text at the already resolved pixel size.
    void (*fit)(char *text, int px, int width);
} reader_font_picker_text_t;

/// 扫描目录并定位到当前字体所在页。/ Scan the catalog and start on the active face's page.
void reader_font_picker_begin(void);
/// 上滑翻到下一页，下滑翻到上一页；只有页码变化才标记重绘。/ Swipe up for next, down for previous; mark changed pages only.
bool reader_font_picker_turn(bool forward);
/// 消费一次局部刷新请求。/ Consume one pending partial refresh.
bool reader_font_picker_take_refresh(void);
/// 返回当前页命中的目录项；仅在下次扫描前有效。/ Borrow the hit item from the visible page until the next scan.
const ttf_font_item_t *reader_font_picker_hit(int x, int y);
/// 在与绘制相同的系统字体和字号下准备当前页；可读字体文件。/ Prepare under the same system face and scale as paint; may read font files.
void reader_font_picker_prepare(const reader_font_picker_text_t *text);
/// 仅绘制摘要和卡片；不访问文件或修改字体设置。/ Paint the summary and cards without file I/O or font-setting changes.
void reader_font_picker_paint(uint8_t *fb, int top, const reader_font_picker_text_t *text);
