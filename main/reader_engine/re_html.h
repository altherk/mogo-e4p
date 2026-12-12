/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：容错电子书 HTML/XML 片段解析；输入可在字符或标记中任意切块。
 * English: Tolerant ebook HTML/XML fragment parser accepting arbitrary byte chunk boundaries.
 */
#pragma once
#include "re_doc.h"
#include "re_dom.h"

typedef struct re_html re_html_t;

/// 原样解析 Palm 空图属性，不访问记录；有效时返回绝对记录号及 RE_LEGACY_RECORD_URI_CAP 内的 URI。/ Parse raw Palm void-art attributes without I/O; return the record and URI within RE_LEGACY_RECORD_URI_CAP bytes.
int re_html_image_record(const re_doc_t *doc,const char *attrs,size_t len,char *uri);

/// 只确认唯一的原始十进制 filepos。/ Prove a sole raw decimal filepos.
bool re_html_filepos(const char *attrs,size_t len,uint32_t *offset);

// 兼容 TXT 借用与流式解析必须保持同一叶子边界，避免改写既有 XPointer 路径。
// Borrowed TXT and streaming parsing share leaf boundaries to preserve existing XPointer paths.
#define RE_HTML_TEXT_CHUNK 2048u
#define RE_HTML_HEADING_PREFIX_MAX (64u * 1024u)
/// 从原始 HTML 前缀提取首个显式闭合的正文 H1–H3；无匹配或失败时输出空串。
/// Extract the first explicitly closed body H1–H3 from a raw prefix. No match or an error clears the output.
/// 只做词法探测，不验证原始流，不加载作者 CSS；校验和持久化由调用方决定。
/// Lexical probe only; does not verify the source or load author CSS. The caller owns integrity checks and publication.
esp_err_t re_html_heading_prefix(const uint8_t *bytes, size_t n, char *out, size_t cap);


/// 解析器和候选 DOM 都在调用方 Arena；失败后必须丢弃候选，重置可一键回收。
/// Both parser and candidate DOM live in the caller arena. Discard on failure; reset returns all storage.
re_html_t *re_html_begin(re_arena_t *arena, re_fragment_kind_t kind);
esp_err_t re_html_feed(re_html_t *parser, const uint8_t *bytes, size_t n);
/// 结束后交付已封装 DOM；失败将 *out 清零。/ Publish a sealed DOM on finish; clears *out on failure.
esp_err_t re_html_finish(re_html_t *parser, re_dom_t **out);
/// 打开原文流并构建候选 DOM；仅在原文流校验成功后交付。/ Stream into a candidate DOM and publish only after source verification.
esp_err_t re_html_load(re_arena_t *arena, const re_doc_t *doc, size_t fragment, re_dom_t **out);

typedef struct {
    const re_dom_t *dom; ///< 封装后的借用树，仅在回调期间有效 / Sealed borrowed tree, valid only during callback
    uint32_t count; ///< 已验证片段的切片总数；临时回调内为零 / Total verified slices; zero inside provisional callbacks
    uint32_t index, source_start, source_end; ///< 切片序号及章内源字节半开区间 / Slice index and half-open fragment-input byte range
} re_html_slice_t;
typedef esp_err_t (*re_html_slice_fn)(void *ctx, const re_html_slice_t *slice);

/// 大章按约 256 KiB 源字节或内存软线切分，保留祖先和绝对子项；不得保存借用指针。
/// Callbacks receive provisional slices at roughly 256 KiB source bytes or at the memory soft limit,
/// retaining ancestor context and absolute child ordinals. Do not retain borrowed pointers.
/// 仅返回 ESP_OK 后可提交任何派生输出；回调失败即取消。/ Commit derived output only on ESP_OK; callback errors cancel.
esp_err_t re_html_walk_slices(const re_doc_t *doc, size_t fragment, re_html_slice_fn visit, void *ctx);

/// 原始输入前置观察；所有副作用均为候选，观察者不得重入书源。finish 仅在源校验通过后、最终切片发布前执行。
/// Observe raw input before native parsing. Effects are provisional, without source reentry. Finish runs after source validation and before the final slice.
typedef struct {
    re_doc_sink_fn feed; ///< 小块原始输入 / Bounded raw input chunks
    esp_err_t (*finish)(void *ctx); ///< 校验后的流结束 / Validated stream end
    void *ctx; ///< 同步借用 / Synchronously borrowed state
} re_html_slice_input_t;
esp_err_t re_html_walk_observed(const re_doc_t *doc,size_t fragment,const re_html_slice_input_t *input,
    re_html_slice_fn visit,void *ctx);

/// 验证整个片段后只交付指定切片；成功替换 storage，失败保持原树。storage 必须已初始化或清零。
/// Verify the entire fragment and keep only the requested slice. Success replaces storage; failure preserves
/// the previous tree. Initialize or zero storage before use; release it with re_arena_reset.
esp_err_t re_html_read_slice(const re_doc_t *doc, size_t fragment, uint32_t index,
                             re_arena_t *storage, re_html_slice_t *out);

/// 给切片打分，验证后保留首个最高分候选。0 为不匹配；不得重入书源或保留回调借用。
/// Rank slices and keep the first highest-scoring candidate after validation. Zero rejects; never reenter the source or retain borrows.
typedef unsigned (*re_html_choose_fn)(void *ctx, const re_html_slice_t *slice);
esp_err_t re_html_choose_slice(const re_doc_t *doc, size_t fragment, re_html_choose_fn choose, void *ctx,
                               re_arena_t *storage, re_html_slice_t *out);

/// 单次校验原始流，可额外保留首片用于作者样式；choose 为空时选择 index。选中首片则 head 返回 NULL。
/// Validate one source pass, optionally retaining the first slice for styles. NULL choose selects index; head is NULL when the first slice is selected.
/// head 和 head_storage 必须同时为空或有效；失败不替换任何输出。/ Supply both head outputs or neither; failure leaves all outputs untouched.
esp_err_t re_html_select_slice(const re_doc_t *doc,size_t fragment,uint32_t index,re_html_choose_fn choose,void *ctx,
    re_arena_t *storage,re_html_slice_t *out,re_arena_t *head_storage,const re_dom_t **head);

/// 查找确切锚点或标签源偏移（anchor 优先）。成功前不改输出；不接受猜测落点。
/// Find an exact anchor or tag source offset (anchor wins). Publish only after verification, never an approximate target.
esp_err_t re_html_find_slice(const re_doc_t *doc,size_t fragment,const char *anchor,uint32_t source_offset,
    re_arena_t *storage,re_html_slice_t *out,uint32_t *node);
