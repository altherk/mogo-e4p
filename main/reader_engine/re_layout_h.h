/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：横排块/行内布局，只产出分页命令，不直接绘制。
 * English: Horizontal block and inline layout; emits page commands without painting.
 */
#pragma once
#include "re_footnote.h"
#include "re_paint.h"
#include "re_utf8_scalar.h"

typedef struct {
    uint16_t width, height; ///< 目标视口，页面或脚注弹层 / Target viewport for full pages or a popup
    uint16_t left, top, right, bottom; ///< 视口版心内缩 / Content inset within the viewport
    bool hide_images; ///< 按产品模式隐藏插图但保留结构 / Hide illustrations but retain structure
    bool reading_guides; ///< 留下可选导读线几何，不把用户的线型写入页表 / Seal guide geometry without capturing the user’s line style
    bool english_hyphen; ///< 允许由语言适配器提供英文断词 / Enable injected English hyphenation
    bool uniform_plain; ///< 纯文本段首去空白，空段不占行或列 / Omit plain-text indentation and blank paragraphs
    bool bounded_recovery; ///< 已验证借用正文的低水位重放 / Low-water replay of validated borrowed text
    uint16_t art_width; ///< 独立无声明大图的通栏宽度；0 表示不通栏 / Full-bleed width for unstyled standalone art, or zero
    re_dom_window_t window; ///< 可选正文窗口；保留祖先盒与选择器语义 / Optional body window, retaining ancestor boxes and selectors
    re_arena_bank_t *replay_bank; ///< 只供有界重放借用 / Admitted bank for bounded replay only
    int16_t art_x; ///< 相对正文原点的插图带左沿 / Art-band left edge, relative to the body origin
} re_layout_geometry_t;
/// 原生正文和兼容段共用的印刷空白，不含换行。/ Printed indentation shared by native and projected prose, excluding line breaks.
static inline bool re_indent_blank(uint32_t cp) {
    return cp==' ' || cp=='\t' || cp==0xa0 || cp==0x1680 || (cp>=0x2000 && cp<=0x200b) ||
           cp==0x202f || cp==0x205f || cp==0x2060 || cp==0x3000 || cp==0xfeff;
}
/// 仅跳过可折叠段首的空白，保留文本叶及其字节坐标。/ Skip collapsible paragraph prefixes without rewriting leaves or byte offsets.
static inline uint32_t re_indent_start(const char *text,uint32_t len,int ws) {
    if (ws!=RE_CSS_WS_NORMAL && ws!=RE_CSS_WS_NOWRAP) return 0;
    uint32_t off=0;
    while (off<len) {
        uint32_t cp;
        size_t size=re_utf8_read_nonzero(text+off,len-off,&cp);
        if (!size || !(re_indent_blank(cp) || cp=='\r' || cp=='\n' || cp=='\f')) break;
        off+=(uint32_t)size;
    }
    return off;
}
/// 只在物理段首跳过空白，不吞掉自动折行后的空格；状态跨文本叶保留。
/// Skip blanks only at physical paragraph starts, never after soft wraps; carry state across leaves.
static inline bool re_plain_skip(uint32_t cp, bool *in_line) {
    if (cp == '\n' || cp == '\r') {
        bool blank = !*in_line;
        *in_line = false;
        return blank;
    }
    if (!*in_line && (cp == ' ' || cp == '\t' || cp == 0xa0 || cp == 0x3000 || cp == 0xfeff)) return true;
    *in_line = true;
    return false;
}
typedef struct { uint16_t advance, ascent, descent; } re_glyph_metrics_t;
typedef struct {
    void *ctx; ///< 调用者提供的字体、图片头或语言适配 / Caller-owned metrics and language adapter
    re_glyph_metrics_t (*glyph)(void *ctx, const re_style_t *style, uint32_t codepoint); ///< 字形度量 / Glyph metrics
    bool (*horizontal_ink)(void *ctx, const re_style_t *style, uint32_t cp, int edges[2]); ///< 可选字形墨迹左右界 / Optional horizontal ink bounds
    uint16_t (*vertical_advance)(void *ctx, const re_style_t *style, uint32_t codepoint); ///< 可选竖排推进 / Optional vertical advance
    uint16_t (*vertical_ink)(void *ctx, const re_style_t *style, uint32_t codepoint); ///< 可选旋转字形横向墨迹 / Optional cross-column ink of rotated glyphs
    bool (*image)(void *ctx, uint32_t node, const re_dom_image_t *source, uint16_t *w, uint16_t *h); ///< 固有尺寸 / Intrinsic dimensions
    uint64_t (*hyphen)(const char *word, size_t len); ///< 可选英文单词断点位图 / Optional English break mask
    bool (*plain_no_paragraph_gap)(void *ctx, uint32_t offset); ///< 可选纯文本换行分类，借用到分页结束 / Optional plain-text newline classifier, borrowed only during layout
    /// 可选字框预读：同步借用非 NUL 结尾的文本，返回本次覆盖字节数；逐字度量仍为准。
    /// Optional bounds hint. Borrow a span without requiring NUL; return bytes covered. Scalar metrics stay authoritative.
    size_t (*warm_bounds)(void *ctx, const re_style_t *style, const char *text, size_t bytes);
} re_layout_metrics_t;
/// 已封页借用在回调结束时归还；可在回调中重放或复制命令。/ Page borrows end on callback return; replay or copy commands within the callback.
typedef esp_err_t (*re_layout_page_fn)(void *ctx, uint32_t index, const re_page_t *page);

/// 计算一个验证过的 DOM（可为切片或脚注视图）。任一回调要求停止时释放临时 Arena。
/// Lay out one verified DOM, slice or borrowed note view. Reclaim temporary arenas on all callback exits.
esp_err_t re_layout_h(const re_dom_t *dom, const re_css_styles_t *styles, uint16_t fragment,
                       const re_note_view_t *view, const re_layout_geometry_t *geo,
                       const re_layout_metrics_t *metrics, re_layout_page_fn visit, void *ctx);
