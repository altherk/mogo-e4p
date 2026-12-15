/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：共用的标记词法和兼容字符规则，保留旧书位与 Kindle 目录文字的精确字节。
 * English: Shared markup lexing and compatibility character rules, preserving legacy offsets and exact Kindle label bytes.
 * 冻结：不能采用 HTML5 的宽实体集合或 C1 映射；这些差异会改变已保存的 UTF-8 偏移。
 * Frozen: Do not adopt the wider HTML5 entity set or C1 mapping; those differences change stored UTF-8 offsets.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "re_utf8_scalar.h"

static inline bool re_legacy_ascii_space(unsigned char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
}

static inline unsigned re_legacy_hex(unsigned char c) {
    if (c >= '0' && c <= '9') return c - '0';
    c |= 32u;
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : 255u;
}

/// 按既有 URI 规则做一次百分号解码；目录可保留空锚点，正文跳转拒绝空值及控制字符。
/// Decode percent escapes once. TOC may retain empty anchors; body jumps reject empty IDs and controls.
bool re_legacy_fragment_id(const char *src,char *out,size_t cap,bool body);
/// 解码旧 Kindle 路径的一层 &amp; 或 %XX；不能生成嵌入式 NUL。
/// Decode one layer of &amp; or %XX in legacy Kindle paths, rejecting embedded NULs.
bool re_legacy_link_path(const char *src,size_t length,char *out,size_t cap);

typedef enum { RE_MARKUP_XHTML, RE_MARKUP_PALM, RE_MARKUP_HTML, RE_MARKUP_XML } re_markup_profile_t;
typedef enum { RE_MARKUP_END, RE_MARKUP_ATTR, RE_MARKUP_SELF_CLOSE, RE_MARKUP_INVALID } re_markup_result_t;
typedef struct {
    const char *name,*value; ///< 借用源字符串的非 NUL 结尾范围 / Borrowed spans, not NUL-terminated
    size_t name_len,value_len; ///< 属性名和属性值的字节数 / Attribute name and value lengths in bytes
} re_markup_attr_t;

static inline unsigned char re_legacy_lower(unsigned char c) {
    return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
}

static inline bool re_legacy_ascii_name(unsigned char c) {
    c = re_legacy_lower(c);
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == ':' || c == '-' || c == '_';
}

typedef struct { uint8_t quote; bool value_expected,unquoted; } re_markup_tag_scan_t;
typedef enum { RE_MARKUP_TAG_BODY, RE_MARKUP_TAG_END, RE_MARKUP_TAG_RESTART } re_markup_tag_event_t;

/// HTML 仅在值开头接受引号，并在裸 `<` 处重启；兼容/XML 输入保留任意引号配对规则。
/// HTML quotes only at the start of a value and restarts on bare `<`; byte profiles retain unconditional quote pairing.
static inline re_markup_tag_event_t re_markup_tag_feed(re_markup_tag_scan_t *s,uint32_t c,bool html) {
    if (s->quote) {
        if (c==s->quote) s->quote=0;
        return RE_MARKUP_TAG_BODY;
    }
    if (c=='>') return RE_MARKUP_TAG_END;
    if (html && c=='<') return RE_MARKUP_TAG_RESTART;
    bool quote=c=='\'' || c=='"';
    if (!html) {
        if (quote) s->quote=(uint8_t)c;
    } else {
        bool space=c<=UINT8_MAX && re_legacy_ascii_space((uint8_t)c);
        if (s->value_expected && !space) {
            s->value_expected=false;
            if (quote) s->quote=(uint8_t)c;
            else s->unquoted=true;
        } else if (s->unquoted && space) s->unquoted=false;
        else if (!s->unquoted && c=='=') s->value_expected=true;
    }
    return RE_MARKUP_TAG_BODY;
}

/// HTML 还接受 `--!>`，字节兼容及 XML 配置只接受 `-->`。
/// HTML also accepts `--!>`; the legacy byte and XML profiles accept only `-->`.
static inline bool re_markup_comment_feed(unsigned *tail,uint32_t c,bool html) {
    if (c=='>' && *tail>=2u) return true;
    if (c=='-') *tail=*tail<2u?*tail+1u:2u;
    else if (html && c=='!' && *tail==2u) *tail=3u;
    else *tail=0;
    return false;
}

/// 返回标签或注释的 `>`，未闭合返回 end。注释从调用者指定的接受范围内找 `-->`。
/// Return the closing `>` or end if truncated. For a comment, search for `-->` inside the caller's accepted interval.
const char *re_markup_find_end(const char *start, const char *end, bool comment);
typedef struct {
    const char *bytes; ///< 借用输入中的标签或正文起点 / Borrowed start of a tag or text span
    size_t len; ///< 包含终止符的原始长度 / Raw length, including the closing delimiter
    char name[32]; ///< 小写标签名；两种配置各自保留截断规则 / Lowercase tag name with profile-specific truncation
    bool tag,closing,comment; ///< 标签、闭标签和被忽略的注释/截断标记 / Tag, close tag and ignored comment/truncation flags
} re_markup_token_t;

typedef enum {
    RE_MARKUP_BUFFER_END, RE_MARKUP_BUFFER_TEXT, RE_MARKUP_BUFFER_TAG, RE_MARKUP_BUFFER_TRUNCATED,
    RE_MARKUP_BUFFER_SITE, RE_MARKUP_BUFFER_FILEPOS,
} re_markup_buffer_result_t;

typedef struct {
    uint32_t raw,effective; ///< 原始标识和词法位置 / Raw identity and lexical position
} re_legacy_site_t;
typedef int (*re_legacy_map_image_fn)(void *ctx,const char *attrs,const char *end,char *path);
typedef struct re_legacy_sites {
    re_legacy_map_image_fn image; ///< 原始记录图映射 / Raw record art mapping
    void *art; ///< 格式有界图记录上下文 / Format-bounded art record context
    const re_legacy_site_t *next,*end; ///< 按位置排序的原位事件 / Position-ordered lexical sites
    uint32_t (*icon_note)(const void *ctx,uint32_t image); ///< 按 UTF-8 原字节查唯一回链 / Unique backlink lookup by original UTF-8 byte
    const void *icon_ctx; ///< 借用书源索引 / Borrowed source index
    uint32_t image_source; ///< 当前无链接记录图的原始位置，零为无 / Current unlinked record image position, zero if absent
    size_t palm; ///< 下一个 Palm 记号的绝对词法偏移 / Absolute lexical offset of the next Palm token
    const char *family; ///< 历史 ID 的格式前缀 / Format prefix of the historical ID
    uint32_t origin,extent; ///< MOBI6 原始起点及跨度；KF8 跨度置零 / Raw MOBI6 start and extent; zero extent for KF8
} re_legacy_sites_t;

typedef struct {
    const char *cursor,*end; ///< 借用 UTF-8 输入；初始化时由调用方处理 BOM / Borrowed UTF-8 input; caller handles any BOM
    unsigned raw,comment; ///< 原始区域与注释尾，初始化为零 / Raw-region and comment tail; initialize to zero
} re_markup_xhtml_t;

/// 供正文投影使用的可见词法事件；跳过旧规则规定的 head/style/script，正文与属性仍借用原区间。
/// Visible lexical events for compatibility projection; skip legacy raw regions and borrow text/attribute spans.
re_markup_buffer_result_t re_markup_xhtml_next(re_markup_xhtml_t *input,re_markup_token_t *out,const char **attrs);
/// Palm 流逐记号消费；未完标签可等待下个记录，或在最终记录标作忽略。
/// Palm consumes raw tokens; an incomplete tag can wait for the next record or be ignored at final EOF.
size_t re_markup_palm_next(const char *bytes,size_t len,bool final,re_markup_token_t *out);
/// 按 Palm 词法读原始键值；保留旧编解码器的属性边界。/ Borrow a Palm attribute with the original adapter bounds.
bool re_markup_palm_attr(const re_markup_token_t *token,const char *name,const char **value,size_t *len);

/// 读取下一个属性，前移 cursor；仅 ATTR 返回借用的范围。HTML 接受布尔属性，严格 XML 拒绝缺失值及值内 `<`。
/// Consume one attribute; only ATTR returns borrowed spans. HTML accepts booleans; strict XML rejects missing values and `<` inside values.
re_markup_result_t re_markup_attr_next(const char **cursor,const char *end,re_markup_profile_t profile,re_markup_attr_t *out);
/// 借用原属性值；end 是该解析配置的历史边界，失败不改输出。/ Borrow an attribute value with the profile's legacy end boundary; preserve outputs on failure.
bool re_legacy_markup_attr(const char *start, const char *end, re_markup_profile_t profile, const char *wanted,
                           const char **value, size_t *length);

/// 旧 CSS／语义标记的 ASCII 词界与大小写规则。/ Legacy CSS and semantic-token whitespace and case rules.
bool re_legacy_class_has(const char *classes, size_t len, const char *wanted);
/// 判断标签是否属于旧的目录、封面或前置区域。/ Identify labels belonging to legacy contents, cover or front matter.
bool re_legacy_auxiliary_label(const char *value, size_t length);
/// 解码从 & 起始的旧版实体，返回消耗字节数；未知实体返回零。/ Decode a legacy entity beginning at &; return bytes consumed or zero for unknown.
size_t re_legacy_entity(const char *s, size_t len, uint32_t *cp);
/// 共享实体与字符解码；返回 0 表示非法，SIZE_MAX 表示还有未读字节。单字节源返回原字节，由调用者映射码页。
/// Shared entity/scalar decoder: 0 for invalid, SIZE_MAX if more input is needed. Single-byte sources return the raw byte for caller codepage mapping.
size_t re_legacy_scalar_next(const char *s,size_t len,bool partial,bool single_byte,uint32_t *cp);

#define RE_LEGACY_BODY_BYTES (4u * 1024u * 1024u)
#define RE_LEGACY_BLOCK_MAX 16384u
#define RE_LEGACY_IMAGE_MAX 256u
#define RE_LEGACY_IMAGE_PATH_MAX 511u
#define RE_LEGACY_HREF_MAX 192u
/// 分类影响旧文本换行或标签栈，不适用于原生 DOM 布局。/ Classify legacy separators and voids, not native DOM layout.
bool re_legacy_block_tag(const char *name);
bool re_legacy_void_tag(const char *name);
/// 只接受有语义且指向书内的图标脚注。/ Accept only declared in-book icon references.
bool re_legacy_image_noteref(const char *attrs,const char *end,const char *href,size_t len);
/// 解码并验证历史插图属性与单张 CSS 背景。/ Decode and validate historical image attributes and a single CSS background.
bool re_legacy_image_path(const char *at,const char *end,bool object,char path[RE_LEGACY_IMAGE_PATH_MAX+1]);
bool re_legacy_background_path(const char *at,size_t len,char path[RE_LEGACY_IMAGE_PATH_MAX+1]);

typedef struct { bool active,pending; } re_legacy_fold_t;
/// 发出兼容 UTF-8 标量及可选前缀；不用输出整章也可累加相同坐标。/ Fold a scalar plus optional prefix; count the same coordinates without materializing a chapter.
size_t re_legacy_fold_scalar(re_legacy_fold_t *state,bool has_blocks,uint32_t cp,char bytes[5],size_t *prefix);
/// 兼容角标为 [N] 或 [*]；返回非 NUL 结尾的字节数。/ Format a legacy [N] or [*] marker; return its byte length without a terminator.
size_t re_legacy_note_label(const char *href,size_t len,char label[6]);

#define RE_LEGACY_MOBI_LINK_CAP 20u
/// 延续旧索引或位置凭证的 FNV-1a 摘要。/ Extend the original FNV-1a index or position seal.
uint32_t re_legacy_hash(uint32_t hash,const void *data,size_t len);
/// 原始 Palm 十进制坐标，不解码实体，不接受溢出。/ Raw decimal Palm coordinate: no entities or overflow.
bool re_legacy_palm_number(const char *s,size_t len,uint32_t *number);
#define RE_MOBI_NOTE_PREFIX 64u
/// 可独立承载一条回链注释的块。/ Blocks that can carry a single backlink-only note.
bool re_legacy_mobi_note_block(const char *name);
/// 无链接上标图的回链证据：只对源标记解码实体，原生 DOM 已解码。
/// Backlink evidence for unlinked superscript art. Decode entities only in source markup, never twice in DOM text.
bool re_legacy_mobi_note_marker(const char *text,size_t len,bool raw);
/// 忽略排版空白，判断段首或回链后是否有正文。/ Ignore layout spaces when checking for text before or after a backlink.
bool re_legacy_mobi_note_content(const char *text,size_t len,bool raw);
/// 生成历史内部链接，返回不含 NUL 的长度。/ Format the historical internal link and return its length excluding NUL.
size_t re_legacy_mobi_link_uri(char *uri,uint32_t offset,bool local);
#define RE_LEGACY_RECORD_URI_CAP 16u
/// 保留 MOBI 的历史记录 URI，缓冲至少 RE_LEGACY_RECORD_URI_CAP。/ Preserve the historical MOBI record URI; destination needs RE_LEGACY_RECORD_URI_CAP bytes.
void re_legacy_mobi_image_uri(char *uri,unsigned record);

#define RE_LEGACY_TAG_DEPTH 64u
typedef struct {
    char tag[16]; ///< 旧词法标签名 / Legacy lexer name
    const char *attrs,*end; ///< 借用属性范围 / Borrowed attributes
} re_legacy_tag_frame_t;
typedef struct {
    const char *name,*attrs,*end; ///< 仅在同步回调内借用 / Borrowed for the synchronous callback only
    size_t source,depth,closed_depth; ///< 标签源字节、活动深度、关闭的层次 / Raw tag byte, active depth and closed level
    bool closing,empty,block,line_break; ///< 历史标签语义 / Historical tag semantics
} re_legacy_tag_event_t;
typedef struct {
    void *context; ///< 写入者上下文 / Sink context
    re_legacy_tag_frame_t *frames; ///< 可选祖先栈，容量 RE_LEGACY_TAG_DEPTH / Optional ancestry storage with RE_LEGACY_TAG_DEPTH frames
    bool borrow_ancestor_attrs; ///< 仅原文地址稳定时借用祖先属性 / Borrow ancestor attributes only from stable source storage
    size_t (*position)(void *ctx,bool next_block); ///< 求旧字节游标，可计入尚未发出的段间分隔符 / Read the old cursor, optionally including a pending block separator
    int (*scalar)(void *ctx,uint32_t cp); ///< 消费已解码字符；非零停止扫描 / Consume a decoded scalar; nonzero stops scanning
    int (*enter)(void *ctx,const re_legacy_tag_event_t *tag); ///< 新元素压栈前通知 / Notify before recording a new ancestor
    void (*leave)(void *ctx,size_t depth); ///< 旧链接完成后退栈 / Notify after finishing a legacy link while popping ancestors
    void (*open_link)(void *ctx,size_t depth); ///< 普通正文可记录链接内覆盖 / Body sinks may record linked provenance
    int (*close_link)(void *ctx,size_t start,size_t end,const char *href,size_t len,bool icon); ///< 最终标签及原链接；非零停止 / Final label and raw href; nonzero stops scanning
    int (*image)(void *ctx,const char *path,bool decorative); ///< 已核对的资源标记，尚无 I/O / Verified markup asset, with no I/O yet
    re_legacy_sites_t *sites; ///< 随窗口回放的有界原位事件 / Bounded lexical sites carried across replay windows
    int (*site)(void *ctx,const char *family,uint32_t raw); ///< 零宽旧锚点 / Zero-width historical anchor
    int (*tag)(void *ctx,const re_legacy_tag_event_t *tag); ///< 非图片标签，应用段落、CSS 或位置元数据 / Non-image tag for paragraph, CSS or location metadata
} re_legacy_scan_ops_t;
typedef struct {
    char href[RE_LEGACY_HREF_MAX]; ///< 跨窗口复制的链接属性 / Link attribute copied across windows
    size_t depth,from,len; ///< 活动链接层次及历史正文范围 / Active link depth and historical text range
    bool note,icon; ///< 兼容脚注语义 / Historical footnote semantics
} re_legacy_scan_link_t;
typedef struct {
    size_t consumed,depth,paragraph; ///< 已读绝对字节和开标签状态 / Consumed absolute bytes and open-tag state
    re_legacy_scan_link_t link; ///< 跨窗口保留的链接 / Active link retained across windows
    unsigned raw,comment; ///< 词法保留状态，不借用窗口指针 / Lexical state borrowing no window pointer
    bool malformed; ///< 非法输入；不应继续推送 / Malformed input; do not push more bytes
} re_legacy_scan_t;
/// 从零状态开始；每次传入未消费的尾部和新字节。成功时 consumed 的增量是可丢弃的前缀。
/// 回调借用当前窗口；滚动读取时保留祖先名，但不要借用祖先属性。
/// Start with zero state; pass the unconsumed suffix followed by new bytes. On success discard the delta of consumed.
/// Callbacks borrow the current window; keep ancestor names but disable attribute borrowing on a recycled window.
int re_legacy_scan_push(re_legacy_scan_t *scan,const char *data,size_t len,bool final,const re_legacy_scan_ops_t *ops);
/// 兼容词法、深度及角标统一走此扫描；输出只由消费者决定。错误由非法输入指示或消费者的非零返回值区分。
/// Shared compatibility lexing, depth and markers; the sink owns output, and malformed input is separate from a nonzero sink error.
int re_legacy_scan(const char *html,size_t len,const re_legacy_scan_ops_t *ops,bool *malformed);
