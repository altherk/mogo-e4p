/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：正文和设置预览共用的题头几何与纯绘制入口。
 * English: Shared heading geometry and paint-only entry for body pages and settings previews.
 */
#pragma once
#include "epdiy.h"

// 四款经典横排题头的参考带高；原书与菱形章徽按内容排版，切换样式后重新分页。
// Reference band for the four classic previews. Book and diamond heights are dynamic; changing styles reflows.
#define READER_HEADING_BAND_HEIGHT 294
// 基准档的题头块：纵向坐标都写在块内（[4, 180]，高 176），块在带内垂直居中，字号缩放以块为基准。
// The heading block at the reference level: every vertical coordinate is written inside it
// ([4, 180], 176 tall), the block is centred in the band, and the size scale measures from it.
#define READER_HEADING_BLOCK_TOP 4
#define READER_HEADING_BLOCK_HEIGHT 176
// 章名合成加粗：覆盖率膨胀让墨迹向四周各多出约一像素，所以排版截短时先让出这一像素的宽度。
// The title is synthetically bolded with a coverage dilation that grows the ink by about one pixel
// on every side, so fitting yields that pixel of width before truncating.
#define READER_HEADING_BOLD_PX 1

#define READER_HEADING_TITLE_BYTES 128
#define READER_HEADING_LABEL_BYTES 32

/// 整页预览与横排引擎按同一规则预留题头带。/ Full-page previews reserve the same band as horizontal layout.
EpdRect reader_heading_band(int top, int scale_px);
/// 只绘图，不推屏、不修改设置；保留既有样式与缓冲上限。/ Paint only; no presentation or settings writes, retaining styles and buffer bounds.
void draw_reader_title_style(uint8_t *fb, EpdRect band, int style, int scale_px,
                              const char *label_sample, const char *title_sample);
