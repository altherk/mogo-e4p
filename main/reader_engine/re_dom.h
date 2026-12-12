/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：章级紧凑 DOM；下标、属性和锚点归 Arena，兼容文本可借用会话字节。
 * English: Compact chapter DOM with arena-owned indices, attributes and anchors; compatibility text may borrow session bytes.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "re_arena.h"

#define RE_DOM_MAX_DEPTH 64u
#define RE_DOM_NODE_LIMIT (1u << 17u)
#define RE_DOM_STRING_MAX 8191u
#define RE_DOM_NO_OFFSET UINT32_MAX

#define RE_DOM_TAGS(X) \
    X(HTML, "html") X(HEAD, "head") X(BODY, "body") X(TITLE, "title") X(META, "meta") \
    X(LINK, "link") X(BASE, "base") X(STYLE, "style") X(SCRIPT, "script") X(TEMPLATE, "template") \
    X(P, "p") X(DIV, "div") X(SPAN, "span") X(A, "a") X(BR, "br") X(HR, "hr") \
    X(H1, "h1") X(H2, "h2") X(H3, "h3") X(H4, "h4") X(H5, "h5") X(H6, "h6") \
    X(SECTION, "section") X(ARTICLE, "article") X(NAV, "nav") X(ASIDE, "aside") X(MAIN, "main") \
    X(HEADER, "header") X(FOOTER, "footer") X(ADDRESS, "address") X(FIGURE, "figure") X(FIGCAPTION, "figcaption") \
    X(BLOCKQUOTE, "blockquote") X(PRE, "pre") X(CODE, "code") X(B, "b") X(STRONG, "strong") \
    X(I, "i") X(EM, "em") X(U, "u") X(S, "s") X(SMALL, "small") X(SUB, "sub") X(SUP, "sup") \
    X(UL, "ul") X(OL, "ol") X(LI, "li") X(DL, "dl") X(DT, "dt") X(DD, "dd") \
    X(TABLE, "table") X(CAPTION, "caption") X(COLGROUP, "colgroup") X(COL, "col") \
    X(THEAD, "thead") X(TBODY, "tbody") X(TFOOT, "tfoot") X(TR, "tr") X(TH, "th") X(TD, "td") \
    X(RUBY, "ruby") X(RT, "rt") X(RP, "rp") X(IMG, "img") X(SVG, "svg") X(IMAGE, "image") \
    X(AREA, "area") X(INPUT, "input") X(EMBED, "embed") X(PARAM, "param") X(SOURCE, "source") \
    X(TRACK, "track") X(WBR, "wbr") X(TEXTAREA, "textarea") X(SELECT, "select") X(OPTION, "option") \
    X(OPTGROUP, "optgroup") X(FONT, "font") X(CENTER, "center") X(PAGEBREAK, "mbp:pagebreak")

typedef enum {
    RE_TAG_ROOT, ///< 不可见文档根 / Invisible document root
    RE_TAG_TEXT, ///< UTF-8 文本节点 / UTF-8 text node
    RE_TAG_OTHER, ///< 保留原名的未知元素 / Unknown element retaining its name
#define RE_TAG_ENUM(ID, NAME) RE_TAG_##ID,
    RE_DOM_TAGS(RE_TAG_ENUM)
#undef RE_TAG_ENUM
    RE_TAG_COUNT
} re_tag_t;

typedef enum {
    RE_NODE_HIDDEN = 1u, ///< 非正文树（头部、脚本等）/ Not body content (head, script, etc.)
    RE_NODE_HAS_ID = 2u, ///< 有 ID 或旧锚点名称 / Has ID or legacy anchor name
    RE_NODE_NOTEREF = 4u, ///< 显式脚注引用 / Explicit note reference
    RE_NODE_SYNTHETIC = 8u, ///< 隐式补齐的结构元素 / Implied structure element
    RE_NODE_CONTINUED = 16u, ///< 从上一切片延续的祖先 / Ancestor carried over from a prior slice
    RE_NODE_FIRST_ELEMENT = 32u, ///< 全章中的首个元素子项 / First element child in the fragment
    RE_NODE_SAW_ELEMENT = 64u, ///< 已见元素子项（可能在先前切片）/ Has an element child, possibly in a previous slice
    RE_NODE_TAIL_OPEN = 128u, ///< 该节点在切片右沿仍未闭合 / Right edge crosses this open node
    RE_NODE_FLOW_MARK = 256u, ///< 兼容字节留在文本流、不占版面 / Legacy text bytes retained for positions but not laid out
    RE_NODE_PROJECTED_PARAGRAPH = 512u, ///< 已验证的旧段式 / Paragraph with verified legacy block style
    RE_NODE_PROJECTED_IMAGE = 1024u, ///< 按旧版心放置的栅格图 / Raster placed in the legacy illustration band
    RE_NODE_PROJECTED_AUX = 2048u, ///< 保留版面但不阻挡章首语义题头识别的前置目录 / Visible auxiliary front matter that does not block the opening heading
    RE_NODE_PALM_POSITION = 8192u, ///< 原始 MOBI6 filepos，不是作者给出的同名片段 URI / Original MOBI6 filepos, not an authored fragment URI
    RE_NODE_BORROWED_TEXT = 4096u, ///< 文本指向只读源区间，无 NUL 保证 / Text is a read-only span without a guaranteed NUL
} re_node_flags_t;

typedef struct {
    uint32_t parent, first_child, next_sibling, prev_sibling; ///< 节点下标；0 为根或空链接 / Node indices; 0 is root or null link
    uint32_t text_off; ///< 文本字符串引用、借用偏移或首属性 / Text handle, borrowed offset, or first attribute
    uint32_t text_len; ///< 文本字节数或元素属性数量 / Text bytes or element attribute count
    uint16_t tag, flags; ///< re_tag_t 与 re_node_flags_t / re_tag_t and re_node_flags_t
} re_node_t;

typedef struct re_dom re_dom_t;
typedef struct {
    uint32_t first, next; ///< 正文直属节点范围；next 为 0 表示到末尾 / Body sibling window; zero next extends to the end
} re_dom_window_t;

/// 仅接受已封存的整章正文窗口。/ Accept body windows only on sealed, whole fragments.
bool re_dom_window_valid(const re_dom_t *dom, re_dom_window_t window);
/// 判断指定节点是否属于窗口正文，不包含祖先。/ Test window membership without its ancestors.
static inline bool re_dom_window_contains(re_dom_window_t w, uint32_t node) {
    return !w.first || (node>=w.first && (!w.next || node<w.next));
}
typedef struct { const char *name, *value; } re_dom_attr_t;

/// 在给定 Arena 建树；仅整体完成后调用 seal，丢弃时重置 Arena。
/// Create in the supplied arena; seal only a complete tree and reset the arena to discard.
re_dom_t *re_dom_create(re_arena_t *arena);
esp_err_t re_dom_add_element(re_dom_t *dom, uint32_t parent, re_tag_t tag, const char *name,
                             size_t name_len, uint16_t flags, uint32_t source, uint32_t *out);
esp_err_t re_dom_add_text(re_dom_t *dom, uint32_t parent, const char *text, size_t len,
                          uint32_t source, uint32_t *out);
/// 绑定一个已校验、不含 NUL、不可变的 UTF-8 缓冲，必须活到整棵树及其页被丢弃；不转移所有权。
/// Bind one validated, NUL-free, immutable UTF-8 buffer, which must outlive the tree and its pages; no ownership transfer.
esp_err_t re_dom_bind_text(re_dom_t *dom,const char *bytes,size_t len);
/// 仅引用绑定源中的非空完整字节区间；区间不要求以 NUL 结尾。/ Reference a nonempty scalar-aligned span; no NUL required.
esp_err_t re_dom_add_text_span(re_dom_t *dom,uint32_t parent,uint32_t offset,size_t len,uint32_t *out);
/// 重复属性保留第一个；解析期间名称应已转为小写。/ First duplicate wins; names are folded by the parser.
esp_err_t re_dom_set_attr(re_dom_t *dom, uint32_t node, const char *name, size_t name_len,
                          const char *value, size_t value_len);
esp_err_t re_dom_add_flags(re_dom_t *dom, uint32_t node, uint16_t flags);
/// 已保留逻辑偏移的文本叶只作定位，不参与行排。/ Keep a visible text leaf in logical offsets but out of visual flow.
esp_err_t re_dom_mark_flow_text(re_dom_t *dom,uint32_t node);
esp_err_t re_dom_seal(re_dom_t *dom);

re_tag_t re_dom_tag(const char *name, size_t len);
/// 片段节点含根，节点、文本与属性的借用寿命等同 Arena。/ Count includes root; node, text and attribute borrows last as long as the arena.
uint32_t re_dom_count(const re_dom_t *dom);
const re_node_t *re_dom_node(const re_dom_t *dom, uint32_t id);
uint32_t re_dom_body(const re_dom_t *dom);
const char *re_dom_name(const re_dom_t *dom, uint32_t id);
/// 始终按节点 text_len 访问；只有非借用文本保证 NUL 结尾。/ Always use the node's text_len; only owned text is NUL terminated.
const char *re_dom_text(const re_dom_t *dom, uint32_t id);
const char *re_dom_attr(const re_dom_t *dom, uint32_t id, const char *name);
/// 从元素的 text_off 开始遍历属性，更新游标；0 表示结束。/ Iterate attributes from the element's text_off; updates cursor, 0 ends.
bool re_dom_attr_next(const re_dom_t *dom, uint32_t *cursor, re_dom_attr_t *out);
uint32_t re_dom_find_id(const re_dom_t *dom, const char *name, size_t len);
/// 节点起始源字节和可见节点文本流起点；若不适用返回 RE_DOM_NO_OFFSET。
/// Source start and visible text-flow start; return RE_DOM_NO_OFFSET when not applicable.
uint32_t re_dom_source(const re_dom_t *dom, uint32_t node);
/// 仅接受实际元素起始字节，不能把元素内文字或切片续容器当成目标。/ Match an authored element start, not its text or a continued container.
uint32_t re_dom_find_source_element(const re_dom_t *dom,uint32_t offset);
uint32_t re_dom_text_offset(const re_dom_t *dom, uint32_t node);
/// 规范文本的绝对末偏移；整章即总字节数。/ Absolute end of normalized text; equals its size for a whole fragment.
uint32_t re_dom_text_bytes(const re_dom_t *dom);
/// 已封装树中按规范文本流定位；超过末尾时返回最后一个可见文本的末端。0 表示没有可见文本。
/// Find a visible text node in a sealed tree; clamp to the last visible text end. Zero means no visible text.
uint32_t re_dom_text_seek(const re_dom_t *dom, uint32_t logical, uint32_t *offset);
/// 首个下标不小于 from 的可见文本节点；0 表示没有。/ First visible text node with index >= from, or zero.
uint32_t re_dom_next_text(const re_dom_t *dom, uint32_t from);

/// 一起计数的绝对子项序号及上游已见子项数，用于跨切片重建。/ One-based absolute child ordinal and child count for slice continuation.
uint32_t re_dom_ordinal(const re_dom_t *dom, uint32_t node);
uint32_t re_dom_children_seen(const re_dom_t *dom, uint32_t node);
bool re_dom_set_children_seen(re_dom_t *dom, uint32_t node, uint32_t count, bool saw_element);
/// 在非末尾切片封装前标明未闭合的祖先。/ Mark ancestors still open before sealing a non-final slice.
bool re_dom_mark_open_tail(re_dom_t *dom, uint32_t node);
/// 标明该树是部分切片，设定其规范文本绝对起点。/ Mark a partial tree and set its absolute normalized-text start.
bool re_dom_set_slice(re_dom_t *dom, uint32_t start);
bool re_dom_is_slice(const re_dom_t *dom);
uint32_t re_dom_text_start(const re_dom_t *dom);

typedef struct {
    const char *src, *width, *height, *view_box; ///< 借用属性值 / Borrowed attribute values
} re_dom_image_t;
/// 提取 HTML 图片或 SVG raster wrapper 的资源引用与作者尺寸，不执行加载。
/// Extract authored dimensions and the resource reference from HTML images or SVG raster wrappers, without I/O.
bool re_dom_image(const re_dom_t *dom, uint32_t node, re_dom_image_t *out);
