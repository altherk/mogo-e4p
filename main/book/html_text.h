/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：把章节 HTML 转为 PSRAM UTF-8 文本与非空块表。
 * English: Convert chapter HTML into PSRAM UTF-8 text and nonempty blocks.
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
#define HTML_RUN_MAX 32768u
#define HTML_FONT_CANDIDATE_BITS 4u
#define HTML_FONT_CANDIDATE_MASK 0x0fu

/// 块内一段同字体的字节区间。/ A same-face byte span inside one block.
typedef struct {
    size_t offset; ///< 相对块起点的字节偏移 / Byte offset from the block start
    size_t len; ///< 字节数 / Byte count
    uint8_t slot; ///< 字体槽，0 为阅读字体 / Font slot, 0 for the reading face
} html_run_t;

/// 把 CSS font-family 的名字解析成字体槽，或在收集模式下解析成 1–15 的字体编号；0 表示未匹配。
/// Resolve a CSS name to a font slot, or to a face ID (1–15) in collection mode; 0 is a miss.
typedef uint8_t (*html_font_resolver_fn)(void* ctx, const char* family, size_t len);

/// 记录输出文字的候选编号，低半字节优先；无候选时不调用。
/// Observe emitted text candidates, lowest nibble first; not called for an empty list.
typedef void (*html_font_observer_fn)(void* ctx, uint32_t candidates);

typedef struct {
    html_font_resolver_fn resolve; ///< 解析回调；NULL 时全部走系统字体 / NULL keeps every run on the system face
    void* ctx; ///< 回调上下文 / Callback context
    html_font_observer_fn observe; ///< 非空时仅收集需求，不写 run 表 / If set, collect demand without writing runs
} html_font_map_t;

typedef struct {
    size_t offset; ///< UTF-8 字节起点 / UTF-8 byte start
    size_t len; ///< 不含段间换行的字节数 / Bytes excluding the block separator
    bool heading; ///< h1–h3 标题块 / h1-h3 heading block
    bool chapter_start; ///< 已核实的正文章首，另起一页 / Verified body chapter start, begins a new page
    bool linked; ///< 全段为链接文字，不能仅凭书名当正文题头 / Entire block is linked text, not a body heading by label alone
    bool auxiliary; ///< 目录及书前信息容器内的文字 / Text inside navigation or front-matter containers
    bool decorative_image; ///< 文档显式标注为展示用图片 / Image explicitly marked presentational
    bool css_background; ///< 来自 body CSS 背景图，关闭书内样式时忽略 / From body CSS background-image, ignored when book styles are off
    int image; ///< 图片序号，文字为 -1 / Image index, -1 for text
    uint32_t image_width, image_height; ///< 有界头部探测，未知为零 / Probed dimensions, zero when unknown
    uint8_t align; ///< 0 左/两端，1 居中，2 右 / 0 left/justify, 1 center, 2 right
    uint8_t indent_percent; ///< 首行缩进，相对字号百分比 / First-line indent as a percentage of font size
    uint8_t margin_before_percent; ///< 段前距，相对字号百分比 / Leading margin as a percentage of font size
    uint8_t margin_after_percent; ///< 段后距，相对字号百分比 / Trailing margin as a percentage of font size
    uint8_t heading_level; ///< 原文 h1–h6 层级，普通文字为零 / Original h1-h6 level, zero for ordinary text
    bool line_break_after; ///< 段内换行，下一块前不加段后距 / In-paragraph break, without a paragraph gap before the next block
    size_t run_first; ///< 本块第一个 run 的下标 / Index of this block's first run
    size_t run_count; ///< 本块的 run 数；零表示整块用系统字体 / Runs owned by this block; zero means the system face throughout
} blk_t;

/// 正文里的一条链接：规范化正文区间加原 href（池内偏移）。
/// One body link: a normalized text span plus the original href (offset into the string pool).
typedef struct {
    size_t offset; ///< 链接文字的字节起点 / Byte start of the link text
    size_t len; ///< 链接文字的字节数 / Link text bytes
    size_t href; ///< href 在 strings 池中的起点 / href offset in the strings pool
    size_t href_len; ///< href 字节数 / href bytes
    bool image_noteref; ///< 书内脚注链接含行内图标 / Local note reference with an inline icon
} html_link_t;

/// 章节锚点：id/name 到规范化正文偏移。/ An in-chapter anchor: id/name to normalized text offset.
typedef struct {
    size_t offset; ///< 正文偏移 / Text offset
    size_t id; ///< id 在 strings 池中的起点 / id offset in the strings pool
    size_t id_len; ///< id 字节数 / id bytes
} html_anchor_t;

typedef struct {
    char* utf8; ///< 模块分配且零结尾的文本 / Owned NUL-terminated text
    size_t len; ///< 不含结尾零的字节数 / Bytes excluding terminating NUL
    blk_t* blocks; ///< 模块分配的非空块表 / Owned nonempty block table
    size_t count; ///< 块数 / Block count
    size_t heading_first, heading_end; ///< 首个闭合、非辅助 h1–h3 的半开块区间；end 为零表示无 / First closed non-auxiliary h1–h3 block range, end zero if absent
    char** images; ///< 相对图片路径 / Relative image paths
    size_t image_count; ///< 图片数 / Image count
    html_run_t* runs; ///< 模块分配的 run 表，被块表借用 / Owned run table, borrowed by the blocks
    size_t run_count; ///< run 总数 / Total run count
    html_link_t* links; ///< 模块分配的内链表 / Owned body link table
    size_t link_count; ///< 内链数 / Body link count
    html_anchor_t* anchors; ///< 模块分配的锚点表 / Owned anchor table
    size_t anchor_count; ///< 锚点数 / Anchor count
    char* strings; ///< 模块分配的 href/id 池 / Owned href and id pool
    size_t strings_len; ///< 池内字节数 / Bytes in the pool
} html_text_t;

/// 输出须为空；成功交出所有权，失败清空输出；空输入成功且零块。/ Output must be empty; success transfers ownership, failure clears output; empty input succeeds with zero blocks.
esp_err_t html_to_blocks(const char* html, size_t len, html_text_t* out);
/// 只探测前缀；找到首个闭合正文题头后不再解析后续标记。输出只用于读取题头。
/// Probe a prefix, stopping at the first closed body heading. Use the output only for that heading.
esp_err_t html_to_heading_prefix(const char* html, size_t len, html_text_t* out);
/// 先应用书内 CSS，再应用页面内样式；两段输入均只借用。/ Apply in-book CSS before page styles; both inputs are borrowed.
esp_err_t html_to_blocks_with_css(const char* html, size_t len,
                                   const char* css, size_t css_len, html_text_t* out);
/// 同一次解析记录 EPUB #fragment 在规范化正文中的字节位置；找不到时为零。
/// Record a fragment's normalized text offset during parsing; missing anchors map to zero.
esp_err_t html_to_blocks_with_css_anchor(const char* html, size_t len,
                                          const char* css, size_t css_len,
                                          const char* anchor, size_t* anchor_offset,
                                          html_text_t* out);
/// 目录标题没有 id 时，以原 XHTML 标签位置定位，仍在同一次排版解析中换算正文偏移。
/// 字体映射可生成实际槽的 run 表，或仅观察文字使用的候选。
/// Resolve a source tag position to normalized text during the same parse. The font map can
/// either emit runs with ready slots or observe the candidates used by text.
esp_err_t html_to_blocks_with_css_target(const char* html, size_t len,
                                          const char* css, size_t css_len,
                                          const html_font_map_t* fonts,
                                          const char* anchor, size_t source_offset,
                                          size_t* text_offset, html_text_t* out);
/// 用相同的 HTML/CSS 重放字体选择，只给无 run 表的原输出添加实际字体槽；失败仍可用原正文。
/// Replay face selection with the same HTML/CSS and add only resolved runs to the original runless output;
/// on failure the original text remains usable.
esp_err_t html_text_resolve_fonts(const char* html, size_t len, const char* css, size_t css_len,
                                 const html_font_map_t* fonts, html_text_t* text);
/// 解码链接中的 &amp; 与 %XX；无法解码的字节保持原样，容量不足返回 false。
/// Decode &amp; and %XX escapes inside a link path or fragment; invalid escapes pass through unchanged.
bool html_text_decode_uri(const char* src, size_t len, char* dst, size_t cap, size_t* out);
/// 在已解析锚点表中查找精确匹配的 fragment，命中时写入正文偏移并返回 true。
/// Look up an exact fragment match in parsed anchors and return its normalized text offset.
bool html_text_find_anchor(const html_text_t* text, const char* fragment, size_t fragment_len, size_t* offset);

/// 判定阅读页可打开的数字脚注文字。/ Recognize numeric note labels accepted by the reader.
bool html_text_note_is_marker(const char *text, size_t len);
/// 从已解析的正文块表中提取位于 offset 的脚注段落纯文本到 out（NUL 结尾）；
/// 拒绝段中返回锚点，剥离段首 "[N]" 标记并按 UTF-8 字符边界截断追加省略号。
/// Extract one plain-text footnote paragraph at offset into NUL-terminated out, rejecting
/// mid-paragraph backlink targets, stripping leading "[N]" markers and truncating safely with "…".
bool html_text_extract_note(const char* utf8, size_t text_len, const blk_t* blocks, size_t block_count,
                            size_t offset, char* out, size_t cap);
/// 释放文本与块表并清零；可重复调用。/ Free text and blocks and reset; safe to repeat.
void html_text_free(html_text_t* text);
