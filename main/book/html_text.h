/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：把章节 HTML 转为 UTF-8 正文、紧凑段界及稀疏样式流。
 * English: Convert chapter HTML into UTF-8 text, compact ranges and sparse style changes.
 *
 * 冻结：不加载网络资源、不执行脚本；解释有界的阅读排版 CSS 子集；输入只借用。
 * Frozen: Never load network resources or execute scripts; interpret a bounded reading CSS subset; input is borrowed.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#define HTML_TEXT_MAX_BYTES (4u * 1024u * 1024u)
#define HTML_TEXT_MAX_BLOCKS 16384u
// 兼容投影与旧读取器共享链接、锚点及原始引用池上限。/ Projections and the legacy reader share link, anchor and reference-pool limits.
#define HTML_LINK_MAX 512u
#define HTML_LINK_HREF_MAX 192u
#define HTML_ANCHOR_MAX 1024u
#define HTML_STRING_MAX (32u * 1024u)
#define HTML_ANCHOR_ID_MAX 96u
#define HTML_RUN_MAX 32768u
#define HTML_FONT_CANDIDATE_BITS 4u
#define HTML_FONT_CANDIDATE_MASK 0x0fu

/// 正文中同一字体的绝对字节区间。/ An absolute byte interval using one face.
typedef struct {
    size_t offset; ///< 相对正文起点的字节偏移 / Byte offset from the chapter start
    size_t len; ///< 字节数 / Byte count
    uint8_t slot; ///< 字体槽，0 为阅读字体 / Font slot, 0 for the reading face
} html_run_t;

/// 把 CSS font-family 的名字解析成字体槽，或在收集模式下解析成 1–15 的字体编号；0 表示未匹配。
/// Resolve a CSS name to a font slot, or to a face ID (1–15) in collection mode; 0 is a miss.
typedef uint8_t (*html_font_resolver_fn)(void* ctx, const char* family, size_t len);

/// 记录输出文字的候选编号，低半字节优先；无候选时不调用。
/// Observe emitted text candidates, lowest nibble first; not called for an empty list.
typedef void (*html_font_observer_fn)(void* ctx, uint32_t candidates);

/// 解析器退栈后，根据已观察的需求装载字体并填写候选编号到字体槽的映射。槽 0 始终为阅读字体。
/// After the parser unwinds, load observed faces and fill the ID-to-slot table. Slot 0 always denotes the reading face.
typedef void (*html_font_bind_fn)(void* ctx, uint8_t slots[HTML_FONT_CANDIDATE_MASK + 1u]);

typedef struct {
    html_font_resolver_fn resolve; ///< 解析回调；NULL 时全部走系统字体 / NULL keeps every run on the system face
    void* ctx; ///< 回调上下文 / Callback context
    html_font_observer_fn observe; ///< 与 bind 配对；非空时收集正文实际需求 / Paired with bind; collect demand from emitted text
    html_font_bind_fn bind; ///< 解析成功后提交候选字体槽 / Resolve collected faces after a successful parse
} html_font_map_t;

/// 正文里的一条链接：规范化正文区间加原 href（池内偏移）。
/// One body link: a normalized text span plus the original href (offset into the string pool).
typedef struct {
    size_t offset; ///< 链接文字的字节起点 / Byte start of the link text
    size_t len; ///< 链接文字的字节数 / Link text bytes
    size_t href; ///< href 在 strings 池中的起点 / href offset in the strings pool
    size_t href_len; ///< href 字节数 / href bytes
    bool image_noteref; ///< 书内脚注链接含行内图标 / Local note reference with an inline icon
    bool palm_position; ///< 凭证中的原始 filepos，不是同名作者 URI / Proven raw filepos, not an authored URI with the same spelling
    bool inline_tail; ///< 图标后仍是同段文字 / Text after this icon continues its paragraph
    uint32_t icon_source; ///< 反向脚注图标原始字节；零为普通链接 / Backlink-only icon source byte; zero for normal links
} html_link_t;

/// 章节锚点：id/name 到规范化正文偏移。/ An in-chapter anchor: id/name to normalized text offset.
typedef struct {
    size_t offset; ///< 正文偏移 / Text offset
    size_t id; ///< id 在 strings 池中的起点 / id offset in the strings pool
    size_t id_len; ///< id 字节数 / id bytes
} html_anchor_t;

// 4 MiB 正文含半开终点需 23 位。图和文字复用不同的语义位；切片凭证只保留 IMAGE 和 SKIP。
// A 4 MiB body including its exclusive end needs 23 bits. Art and text share tag bits; proofs keep only IMAGE and SKIP.
#define HTML_SLICE_END_MASK UINT32_C(0x007fffff)
#define HTML_FLOW_LEVEL_SHIFT 23u
#define HTML_FLOW_LEVEL_MASK UINT32_C(0x03800000)
#define HTML_FLOW_HEADING UINT32_C(0x04000000)
#define HTML_FLOW_BREAK UINT32_C(0x08000000)
#define HTML_FLOW_BACKGROUND UINT32_C(0x00800000)
#define HTML_FLOW_DECORATIVE UINT32_C(0x01000000)
#define HTML_SLICE_AUX UINT32_C(0x10000000)
#define HTML_SLICE_LINKED UINT32_C(0x20000000)
#define HTML_SLICE_IMAGE UINT32_C(0x40000000)
#define HTML_SLICE_SKIP UINT32_C(0x80000000)
typedef struct {
    uint32_t start; ///< 旧正文起点 / Legacy text start
    uint32_t end_flags; ///< 旧正文半开终点和标志 / Exclusive legacy end and flags
} html_slice_block_t;

/// 只有属性发生变化时写入，持续到下一次变化；默认正文无需分配。/ Emit only changes, lasting until the next change; default prose allocates nothing.
typedef struct {
    uint16_t first; ///< 首个受影响段界 / First affected range
    uint16_t art; ///< 图资源序号加一，文字为零 / One-based asset number, zero for text
    uint8_t align; ///< 默认、居中、靠右 / Default, center or right
    uint8_t indent; ///< 首行缩进百分比 / First-line indent percentage
    uint8_t before, after; ///< 段前、段后距百分比 / Leading and trailing margin percentages
} html_flow_change_t;

/// 读取半开终点，不把用途标志当作字节。/ Read the exclusive end without semantic flags.
static inline uint32_t html_span_end(const html_slice_block_t *span) {
    return span->end_flags&HTML_SLICE_END_MASK;
}

/// 原文标题层级；图片不占用标题。/ Authored heading level; art never contributes a heading.
static inline unsigned html_span_level(const html_slice_block_t *span) {
    return span->end_flags&HTML_SLICE_IMAGE?0:(span->end_flags&HTML_FLOW_LEVEL_MASK)>>HTML_FLOW_LEVEL_SHIFT;
}

typedef enum {
    HTML_BODY_FLOW, ///< 原生排版需要的段界、样式变化和字体区间 / Ranges, style changes and face intervals for native layout
    HTML_BODY_PROOF, ///< 原生切片只需历史字节及紧凑边界 / Native slice needs historical bytes and compact bounds only
    HTML_BODY_COORDINATES, ///< 混排探针只需正文和定位证据 / Hybrid probe needs text and position evidence only
} html_body_output_t;

typedef struct {
    char* utf8; ///< 模块分配且零结尾的文本 / Owned NUL-terminated text
    size_t len; ///< 不含结尾零的字节数 / Bytes excluding terminating NUL
    size_t count; ///< 非空段数 / Nonempty ranges
    html_slice_block_t *slice_blocks; ///< 原生整章和切片共用的段界 / Bounds shared by whole chapters and slices
    html_flow_change_t *changes; ///< 按首段递增的样式变化 / Style changes ordered by first range
    size_t change_count; ///< 样式变化数 / Number of style changes
    size_t heading_first, heading_end; ///< 首个闭合、非辅助 h1–h3 的半开块区间；end 为零表示无 / First closed non-auxiliary h1–h3 block range, end zero if absent
    char** images; ///< 相对图片路径 / Relative image paths
    size_t image_count; ///< 图片数 / Image count
    html_run_t* runs; ///< 按绝对偏移排列的字体区间 / Face intervals in absolute offset order
    size_t run_count; ///< run 总数 / Total run count
    html_link_t* links; ///< 模块分配的内链表 / Owned body link table
    size_t link_count; ///< 内链数 / Body link count
    html_anchor_t* anchors; ///< 模块分配的锚点表 / Owned anchor table
    size_t anchor_count; ///< 锚点数 / Anchor count
    char* strings; ///< 模块分配的 href/id 池 / Owned href and id pool
    size_t strings_len; ///< 池内字节数 / Bytes in the pool
} html_text_t;

/// 向链接表写入借用的 href；动态容量须从零开始，预检模式借用固定容量。
/// Append a borrowed href to the link table; start growth at zero or use fixed preallocated capacity.
typedef struct {
    html_text_t *text; ///< 借用链接表与字符串池的所有者 / Borrow the link and string table owner
    size_t link_cap; ///< 已分配链接条数 / Allocated link slots
    size_t string_cap; ///< 已分配字符串池字节数 / Allocated string-pool bytes
    bool oom; ///< 分配失败区别于正常容量上限 / Distinguish allocation failure from ordinary limits
} html_link_sink_t;
/// 旧语义允许跳过无效或超额条目；要求无损的调用方须核对记录数。/ Legacy semantics allow dropped invalid or excess entries; lossless callers must check the record count.
esp_err_t html_text_append_link(html_link_sink_t *sink,size_t start,size_t end,const char *raw,size_t len,bool icon);
/// 复制未终止的图片路径；调用方已验证路径和图片数上限。/ Copy an unterminated image path after the caller validates the path and count limit.
esp_err_t html_text_append_image(html_text_t *text,const char *path,size_t len);

/// 输出须为空；成功交出所有权，失败清空输出；空输入成功且零块。/ Output must be empty; success transfers ownership, failure clears output; empty input succeeds with zero blocks.
esp_err_t html_to_flow(const char* html, size_t len, html_text_t* out);
/// 先应用书内 CSS，再应用页面内样式；两段输入均只借用。/ Apply in-book CSS before page styles; both inputs are borrowed.
esp_err_t html_to_flow_with_css(const char* html, size_t len,
                                   const char* css, size_t css_len, html_text_t* out);
/// 目录标题没有 id 时，以原 XHTML 标签位置定位，仍在同一次排版解析中换算正文偏移。
/// 字体映射可直接给出实际槽，或在一次解析后绑定候选；候选缓冲耗尽只退回阅读字体。
/// Resolve a source tag position to normalized text during the same parse. The font map can
/// either supply ready slots or bind collected candidates after one parse; pending-buffer exhaustion keeps the reading face.
esp_err_t html_to_flow_with_css_target(const char* html, size_t len,
                                          const char* css, size_t css_len,
                                          const html_font_map_t* fonts,
                                          const char* anchor, size_t source_offset,
                                          size_t* text_offset, html_text_t* out);
/// 回放经校验的正文；接收方在回调结束前消费输入，不持有整份标记。/ Replay verified markup; the sink consumes bytes synchronously without keeping the document.
typedef esp_err_t (*html_read_fn)(void *source,esp_err_t (*sink)(void *,const uint8_t *,size_t),void *sink_ctx);
/// 每个回调报告可丢弃的字节数；只保留未完成的词法尾部。/ Each callback reports consumed bytes; only the unfinished lexical suffix is retained.
typedef struct { char *data; size_t used,cap; } html_window_t;
typedef esp_err_t (*html_consume_fn)(void *ctx,const char *data,size_t len,bool final,size_t *used);
esp_err_t html_window_push(html_window_t *w,const uint8_t *data,size_t len,size_t limit,html_consume_fn consume,void *ctx);
/// 仅保留兼容 CSS 的内嵌样式与不完整的标签尾部。/ Retain only compatibility styles and incomplete markup tails.
typedef struct {
    html_window_t window;
    char *saved;
    size_t len,capacity;
    bool style,palm;
    unsigned comment;
} html_styles_t;

esp_err_t html_styles_feed(html_styles_t *s,const uint8_t *data,size_t len);
/// 有界回放 HTML，按需写入正文流或切片边界。/ Replay bounded HTML into a styled flow or slice bounds as requested.
esp_err_t html_read_flow(html_read_fn read,void *source,const char *sheets,size_t sheet_len,
    const char *css,size_t css_len,const html_font_map_t *fonts,const char *anchor,size_t raw,size_t *landing,html_text_t *out,html_body_output_t output);
struct re_legacy_sites;
/// 通过有界回放消费 Palm 资源与零宽坐标。/ Consume Palm art and zero-width sites on bounded replay.
esp_err_t html_read_palm(html_read_fn read,void *source,const char *sheets,size_t sheet_len,
    const char *css,size_t css_len,const char *anchor,size_t raw,size_t *landing,html_text_t *out,struct re_legacy_sites *sites,html_body_output_t output);
/// 不借用任何正文或排版表的无样式预检计数。/ Unstyled preflight counts borrow no body or layout tables.
typedef struct {
    size_t len,count,link_count,anchor_count,strings_len;
} html_prose_size_t;
/// 在已解析锚点表中查找精确匹配的 fragment，命中时写入正文偏移并返回 true。
/// Look up an exact fragment match in parsed anchors and return its normalized text offset.
bool html_text_find_anchor(const html_text_t* text, const char* fragment, size_t fragment_len, size_t* offset);

/// 保留切片验证需用的旧字节与紧凑边界，释放排版专属表。/ Keep legacy proof bytes and compact bounds; free layout-only records.
void html_text_prepare_slice_proof(html_text_t *text);
/// 释放正文流并清零；可重复调用。/ Free and reset the chapter flow; safe to repeat.
void html_text_free(html_text_t *text);
