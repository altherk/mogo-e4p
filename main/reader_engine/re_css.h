/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：默认样式、作者规则与用户排版覆盖；引擎只计算样式，不接触 UI。
 * English: UA defaults, authored rules and user typography overrides, with no UI or painting dependency.
 */
#pragma once
#include "re_dom.h"
#include "re_doc.h"

#define RE_CSS_SHEET_LIMIT (256u * 1024u)
#define RE_CSS_RULE_LIMIT 4095u

typedef int32_t re_css_len_t;
typedef enum { RE_CSS_AUTO, RE_CSS_PX, RE_CSS_EM, RE_CSS_REM, RE_CSS_PERCENT, RE_CSS_FACTOR } re_css_unit_t;
/// 长度：1/64 单位；低三位编码单位。0 是 auto，不是 0px。
/// Length: 1/64 units with the unit in the low three bits. Zero is auto, not 0px.
#define RE_CSS_LENGTH(n, unit) ((re_css_len_t)(n) * 512 + (unit))
#define RE_CSS_FRACTION(n, unit) ((re_css_len_t)(n) * 8 + (unit))
re_css_unit_t re_css_unit(re_css_len_t value);
/// 返回舍入后的像素；百分比基准由调用方提供，auto 返回 auto_px。
/// Resolve rounded pixels with a caller-defined percentage basis and auto fallback.
int re_css_pixels(re_css_len_t value, int em_px, int rem_px, int basis_px, int auto_px);

typedef enum { RE_CSS_INLINE, RE_CSS_BLOCK, RE_CSS_NONE, RE_CSS_LIST_ITEM, RE_CSS_TABLE,
               RE_CSS_TABLE_ROW, RE_CSS_TABLE_CELL, RE_CSS_TABLE_GROUP, RE_CSS_INLINE_BLOCK, RE_CSS_FLEX } re_css_display_t;
enum { RE_FLEX_START, RE_FLEX_BETWEEN, RE_FLEX_AROUND, RE_FLEX_CENTER, RE_FLEX_END };
enum { RE_FLEX_STRETCH, RE_FLEX_MIDDLE, RE_FLEX_TOP, RE_FLEX_BOTTOM };
typedef enum { RE_CSS_START, RE_CSS_END, RE_CSS_CENTER, RE_CSS_JUSTIFY } re_css_align_t;
typedef enum { RE_CSS_BASELINE, RE_CSS_MIDDLE, RE_CSS_TEXT_BOTTOM, RE_CSS_SUPER, RE_CSS_SUB, RE_CSS_TOP } re_css_valign_t;
typedef enum { RE_CSS_WS_NORMAL, RE_CSS_WS_PRE, RE_CSS_WS_PRE_WRAP, RE_CSS_WS_NOWRAP, RE_CSS_WS_PRE_LINE } re_css_ws_t;
typedef enum { RE_CSS_BORDER_NONE, RE_CSS_SOLID, RE_CSS_DASHED, RE_CSS_DOTTED } re_css_border_t;
typedef enum { RE_CSS_LIST_NONE, RE_CSS_DISC, RE_CSS_DECIMAL, RE_CSS_CIRCLE, RE_CSS_SQUARE,
               RE_CSS_LOWER_ALPHA, RE_CSS_UPPER_ALPHA, RE_CSS_LOWER_ROMAN, RE_CSS_UPPER_ROMAN } re_css_marker_t;
typedef enum { RE_CSS_BREAK_AUTO, RE_CSS_BREAK_ALWAYS, RE_CSS_BREAK_AVOID } re_css_break_t;
typedef enum { RE_CSS_NO_FLOAT, RE_CSS_FLOAT_LEFT, RE_CSS_FLOAT_RIGHT } re_css_float_t;
enum { RE_CSS_GRAY_TRANSPARENT = 16, RE_CSS_GRAY_CURRENT = 17 };
enum { RE_CSS_UNDERLINE = 1, RE_CSS_STRIKE = 2 };

typedef enum {
    RE_CSS_FONT_SIZE, RE_CSS_FONT_FAMILY, RE_CSS_FONT_WEIGHT, RE_CSS_FONT_ITALIC, RE_CSS_LINE_HEIGHT,
    RE_CSS_TEXT_ALIGN, RE_CSS_TEXT_INDENT, RE_CSS_WHITE_SPACE, RE_CSS_TEXT_DECORATION, RE_CSS_COLOR,
    RE_CSS_LIST_STYLE, RE_CSS_DISPLAY, RE_CSS_VERTICAL_ALIGN,
    RE_CSS_WIDTH, RE_CSS_HEIGHT, RE_CSS_MAX_WIDTH, RE_CSS_MAX_HEIGHT,
    RE_CSS_MARGIN_T, RE_CSS_MARGIN_R, RE_CSS_MARGIN_B, RE_CSS_MARGIN_L,
    RE_CSS_PADDING_T, RE_CSS_PADDING_R, RE_CSS_PADDING_B, RE_CSS_PADDING_L,
    RE_CSS_BORDER_WIDTH_T, RE_CSS_BORDER_WIDTH_R, RE_CSS_BORDER_WIDTH_B, RE_CSS_BORDER_WIDTH_L,
    RE_CSS_BORDER_STYLE_T, RE_CSS_BORDER_STYLE_R, RE_CSS_BORDER_STYLE_B, RE_CSS_BORDER_STYLE_L,
    RE_CSS_BORDER_COLOR_T, RE_CSS_BORDER_COLOR_R, RE_CSS_BORDER_COLOR_B, RE_CSS_BORDER_COLOR_L,
    RE_CSS_BACKGROUND, RE_CSS_BREAK_BEFORE, RE_CSS_BREAK_AFTER, RE_CSS_BREAK_INSIDE, RE_CSS_FLOAT, RE_CSS_CLEAR,
    RE_CSS_GAP, RE_CSS_JUSTIFY_CONTENT, RE_CSS_ALIGN_ITEMS, RE_CSS_FLEX_GROW, RE_CSS_FLEX_DIRECTION, RE_CSS_FLEX_WRAP,
    RE_CSS_PROP_COUNT
} re_css_property_t;

typedef struct {
    int32_t value[RE_CSS_PROP_COUNT]; ///< 可共享的固定宽度计算样式，尺寸尚未依赖页面几何 / Internable computed style before page-dependent geometry
} re_style_t;
typedef struct re_css re_css_t;
typedef struct re_css_styles re_css_styles_t;
enum {
    RE_HEADING_BOOK, ///< 跟随原书 / Follow the book
    RE_HEADING_EMBLEM, RE_HEADING_FRAME, RE_HEADING_MARK, RE_HEADING_PLAIN,
    RE_HEADING_DIAMOND ///< 菱形与短线 / Diamond and short rules
};
typedef struct {
    uint32_t font_family; ///< 0 为用户默认字体；其它值是名字哈希 / Zero for the default face, or a family-name key
    uint16_t font_px; ///< 用户基础字号；0 使用 16px / User base size; zero means 16px
    uint16_t heading_px; ///< 显式装饰题头的字号；0 保留已算字号 / Explicit decorated heading size; zero keeps the computed size
    uint16_t line_percent; ///< 用户行高倍率；0 保留默认/原书行高 / User line-height percentage; zero preserves normal/author values
    re_css_len_t paragraph_space, paragraph_indent; ///< 显式段距与首行缩进 / Explicit paragraph spacing and first-line indent
    uint16_t body_em, body_ascent; ///< 横排正文实际字身与基线；0 不启用 / Horizontal body em and baseline; zero em opts out
    uint16_t vertical_indent_em; ///< 竖排仅按实际字身换算缩进，0 沿用默认度量 / Vertical em for indents only; zero uses default metrics
    uint16_t plain_line_px; ///< 纯文本固定行高；0 保留普通度量 / Fixed plain-text line pitch; zero uses normal metrics
    uint16_t margin_left, margin_right, margin_top, margin_bottom; ///< 版心边距（像素）/ Page content margins in pixels
    uint8_t heading_theme; ///< 0 跟随原书；1–5 为装饰题头 / 0 follows book, 1–5 request decorated headings
    uint8_t paragraph_align; ///< 对齐覆盖，使用 re_css_align_t / Alignment override, re_css_align_t
    bool plain_text; ///< 纯文本保留原空白与分段，不读作者 CSS / Plain text preserves whitespace and breaks without author CSS
    bool reader_margins; ///< 阅读版心已扣除用户边距，不再叠加书页和普通正文的留白 / Reader geometry already accounts for page and prose insets
    bool book_style, force_family;
    bool force_size; ///< 统一为基础字号，覆盖标签默认字号与作者字号 / Use the base size instead of tag and author sizes
    bool force_space, force_indent, force_align, night, antialias;
} re_css_prefs_t;

/// 作者规则与计算样式可分配到不同 Arena；各自 reset 前对象/借用有效。
/// Stylesheet and computed styles may live in different arenas; borrows live until their arena resets.
re_css_t *re_css_create(re_arena_t *arena);
/// 按文档顺序追加单张样式表；坏规则跳过；OOM 不发布部分新增规则。
/// Append a sheet in document order, ignoring malformed rules. OOM never publishes a partial sheet.
esp_err_t re_css_add_sheet(re_css_t *css, const char *src, size_t len);
/// 按 DOM 顺序加载已验证的 <style> 和包内 <link>；忽略缺失、禁用或损坏的样式表。
/// Collect verified <style> and in-book <link> rules in DOM order, ignoring missing, disabled and damaged sheets.
esp_err_t re_css_add_dom(re_css_t *css, const re_doc_t *doc, size_t fragment, const re_dom_t *dom);
uint32_t re_css_rule_count(const re_css_t *css);
/// 提取首选字体族的 ASCII 折叠稳定哈希；字体绑定由书源/字体层处理。
/// Stable ASCII-folded key for the first family; binding is owned by the source/font layer.
uint32_t re_css_family_key(const char *name, size_t len);
/// 生成一条紧凑节点索引；关闭作者层时不读取内联样式或规则。资源和语义节点不变。
/// Compute an interned per-node index. With author styles off, skip both sheets and inline styles, without altering resources or semantics.
esp_err_t re_css_compute(re_arena_t *arena, const re_css_t *css, const re_dom_t *dom,
                         const re_css_prefs_t *prefs, re_css_styles_t **out);
const re_style_t *re_css_style(const re_css_styles_t *styles, uint32_t node);
/// 仅普通正文的起始段使用阅读器缩进替代段首空白；零缩进也有效。
/// Only fresh prose paragraphs replace leading blanks with reader indentation, including zero.
bool re_css_reader_indent(const re_css_styles_t *styles, const re_dom_t *dom, uint32_t node);
/// 判断文本节点是否沿用普通正文段落的墨色，不改变计算样式。/ Identify text sharing plain prose ink without changing computed styles.
bool re_css_prose_text(const re_css_styles_t *styles, const re_dom_t *dom, uint32_t node);
uint32_t re_css_unique_styles(const re_css_styles_t *styles);
const re_css_prefs_t *re_css_prefs(const re_css_styles_t *styles);
/// 用户装饰应用到的唯一语义标题，找不到则为 0。/ The sole semantic heading selected for decoration, or zero.
uint32_t re_css_heading(const re_css_styles_t *styles);
/// 判定行内注释引用链接（显式语义、上下标或常见角标文字）；不执行目标 I/O。
/// Classify an inline note-reference link by semantics, script markup or marker label without target I/O.
bool re_css_note_ref_link(const re_dom_t *dom, uint32_t node);
