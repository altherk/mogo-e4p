/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：只读指令到阅读字库与 4bpp 帧缓冲的适配。
 * English: Bridge from sealed paint commands to reader fonts and the 4bpp framebuffer.
 */
#pragma once
#include "reader_engine/re_layout_h.h"
#include "reader_engine/re_img_cache.h"
#include "ttf_font.h"

typedef struct {
    uint32_t family[TTF_FONT_SLOTS]; ///< 对应已装载槽；0 不绑定字体族 / Family keys for loaded slots; zero is unbound
    int8_t tracking, stroke; ///< 阅读字距与额外笔画微调 / Reader tracking and extra stroke adjustment
    bool antialias; ///< 从当前阅读模式快照取得 / Snapshotted from the current reading mode
    bool txt_bounds; ///< TXT 长文本叶可整批预读字框 / Allow whole-leaf bounds hints for long TXT spans
} reader_native_fonts_t;

typedef struct {
    uint8_t *fb; ///< 不清屏、不推屏，帧由页面所有 / Frame is owned by the page, neither cleared nor presented here
    int x, y; ///< 指令视口在屏幕上的原点 / Command viewport origin on the screen
    bool text_ink; ///< 加深浅底上的书内文字 / Darken authored text on light backgrounds
    bool night_ink; ///< 合成反色前使用黑字，不叠作者底色 / Black ink without author backgrounds before compositor inversion
    const reader_native_fonts_t *fonts; ///< 分页和预绘共用的设置快照 / Settings snapshot shared with pagination and prepaint
    void *ctx;
    bool (*image)(void *ctx, const re_page_t *page, const re_paint_cmd_t *cmd, re_img_view_t *view); ///< 只借用已准备的位图 / Borrow only prepared pixels
    void (*glyph)(void *ctx, uint32_t node, const ttf_glyph_position_t *position); ///< 可选 UTF-8 字格观察 / Optional observation of source byte cells
} reader_native_draw_t;

/// 分页时使用当前字库测量真实字身；调用方串行化字体访问。/ Measure with real faces; caller serializes access to fonts.
re_glyph_metrics_t reader_native_glyph(void *fonts, const re_style_t *style, uint32_t cp);
/// 收紧行末标点前查询真实左右墨迹。/ Query actual horizontal ink bounds before trimming terminal punctuation.
bool reader_native_horizontal_ink(void *fonts, const re_style_t *style, uint32_t cp, int edges[2]);
/// 横排仅为当前样式对应的字体槽预读一小批字框。/ Warm a bounded batch for the current horizontal style's face only.
size_t reader_native_warm_bounds(void *fonts, const re_style_t *style, const char *text, size_t bytes);
uint16_t reader_native_vertical_advance(void *fonts, const re_style_t *style, uint32_t cp);
uint16_t reader_native_vertical_ink(void *fonts,const re_style_t *style,uint32_t cp);
/// 供直接绘制与预算式预绘共用；不会解码图片或修改分页数据。/ Shared direct and budgeted paint callback; no image decoding or mutation of pagination.
esp_err_t reader_native_emit(void *ctx, const re_page_t *page, const re_paint_cmd_t *cmd);
