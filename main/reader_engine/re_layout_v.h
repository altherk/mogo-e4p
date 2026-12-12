/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：复用结构化坐标的精简竖排；保留正立图片与可点击文字注标。
 * English: Compact vertical flow reusing structured locations, upright illustrations and clickable note labels.
 */
#pragma once
#include "re_layout_h.h"

/// 输出右到左列序；含 RE_PAINT_VERTICAL 的文本交给现行竖排字形绘制，不改变字形方向表。
/// Emit right-to-left columns. Send RE_PAINT_VERTICAL text to the established vertical glyph painter.
esp_err_t re_layout_v(const re_dom_t *dom, const re_css_styles_t *styles, uint16_t fragment,
                       const re_layout_geometry_t *geometry, const re_layout_metrics_t *metrics,
                       re_layout_page_fn visit, void *ctx);
