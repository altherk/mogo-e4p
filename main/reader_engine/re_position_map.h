/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：在旧正文与规范 DOM 字节间建立经过验证的双向坐标。
 * English: Verify a bidirectional coordinate bridge between legacy text and the normalized DOM.
 */
#pragma once
#include "re_xpointer.h"

typedef struct re_position_span re_position_span_t;
typedef struct {
    re_position_span_t *const *pages; ///< Arena 借用的跨页索引；不拥有正文或 DOM / Arena-paged index; owns neither text nor DOM
    uint32_t count, old_end, dom_end, dom_start;
    uint32_t old_start; ///< 真正的旧正文区间起点 / Start of the verified legacy body range
} re_position_map_t;

/// 在旧正文 at 处返回已知占位块的结尾；非占位返回 at。/ Return the end of a known legacy placeholder beginning at at, or at itself.
typedef uint32_t (*re_position_skip_fn)(void *ctx, uint32_t at);

/// 返回坐标证明认可的 UTF-8 空白宽度；非空白返回零。/ Return the UTF-8 whitespace width used by coordinate proofs, or zero.
size_t re_position_space_bytes(const char *s,size_t left);
/// 只接受完整同序的非空白正文；其他差异不得通过近似映射写回。输入、输出均不修改原正文。
/// Require all non-space content to agree in sequence. Do not persist approximate maps after other differences.
esp_err_t re_position_map_build(re_position_map_t *out, re_arena_t *arena, const re_dom_t *dom,
                                const char *old, uint32_t old_len, re_position_skip_fn skip, void *ctx);
/// 只核对整段文字和词界，不分配坐标表；只用于预筛选，不能证明资源或内链。/ Verify text and word boundaries without allocating coordinates. A prefilter, not proof of media or links.
bool re_position_equivalent(const re_dom_t *dom,const char *old,uint32_t len,re_position_skip_fn skip,void *ctx);
/// 另一个容器分支必须连词界一致；只归并同一位置的空白长度及块换行。
/// An alternate container branch must also preserve every word boundary; only fold the length of a matching whitespace run.
/// skip 仅用于仍需调用方核对位置的已配对插图。/ skip is only for paired images whose order relative to text the caller also validates.
esp_err_t re_position_map_build_equivalent(re_position_map_t *out,re_arena_t *arena,const re_dom_t *dom,
    const char *old,uint32_t old_len,re_position_skip_fn skip,void *ctx);
/// 完整物理片段匹配旧章的段首窗口；只有旧正文段分隔或 EOF 可以结束匹配。
/// Match a whole physical fragment to a legacy chapter window starting at a paragraph. Require a paragraph seam or EOF.
/// out 和 arena 均可为空以只做证明；媒体及链接仍须独立验证。失败不写输出。
/// Pass neither out nor arena to check only. Media and links still need separate proof; failure leaves outputs intact.
/// 匹配从指定直属块（0 表示正文开头）起的一个旧章；只能在另一直属块前结束。
/// Match one whole legacy chapter from a direct body block (0 starts at the body); end only before a different block.
esp_err_t re_position_map_match_window(re_position_map_t *out, re_arena_t *arena, const re_dom_t *dom,
    const char *old, uint32_t len, uint32_t first, re_dom_window_t *window);
esp_err_t re_position_map_match_part(re_position_map_t *out,re_arena_t *arena,const re_dom_t *dom,
    const char *old,uint32_t len,uint32_t start,uint32_t *end);
/// 本地投影专用：DOM 端仍使用绝对章坐标；严禁拿这个映射伪造旧版整章坐标。
/// Local projection only: DOM coordinates remain chapter-absolute; never use this to fabricate legacy whole-chapter positions.
esp_err_t re_position_map_build_slice(re_position_map_t *out,re_arena_t *arena,const re_dom_t *dom,
    const char *local,uint32_t len,re_position_skip_fn skip,void *ctx);
/// 传入 UTF-8 边界；空白处向下一正文字符收拢。/ Pass a UTF-8 boundary; collapsed spaces map forward to the next text character.
bool re_position_to_dom(const re_position_map_t *map, uint32_t old, uint32_t *logical);
bool re_position_to_old(const re_position_map_t *map, uint32_t logical, uint32_t *old);
/// 映射已验证的半开字符区间；不把相邻空白或占位并入字格。/ Map a verified half-open character span without including unrelated spaces or placeholders.
bool re_position_old_span(const re_position_map_t *map, uint32_t start, uint32_t end,
                          uint32_t *old_start, uint32_t *old_end);

/// 将已验证 DOM 的一个切片投影成局部选择/词典文本：行内连续，块边界或 br 补换行。
/// Project one verified DOM slice to local selection/dictionary text, preserving inline continuity and adding block/BR newlines.
/// 先传 NULL 计算所需正文长度，写入时容量包含末尾零；小缓冲不写。/ Query with NULL first; capacity includes the NUL; short buffers are not modified.
esp_err_t re_position_slice_text(const re_dom_t *dom,char *buffer,size_t cap,size_t *bytes);

/// 可选插入已验证 DOM 插图节点的 U+FFFC 格；回调只在写入足量缓冲后得到本地起点。
/// Optionally insert U+FFFC image cells. Observe local offsets only when writing a sufficiently sized buffer.
/// legacy_space 只改变旧坐标中的 NBSP 字节，不修改 DOM。/ legacy_space only folds NBSP in legacy coordinates, never in the DOM.
typedef void (*re_position_asset_fn)(void *ctx,uint32_t node,uint32_t local);
esp_err_t re_position_slice_project(const re_dom_t *dom,bool assets,bool legacy_space,char *buffer,size_t cap,size_t *bytes,
    re_position_asset_fn observe,void *ctx);

/// 在有限正文窗口精确匹配旧引文，归并换行及空白；同距多解、缺失、越界不改输出。
/// clip 非空时仅在已证明的 DOM 字节范围内查找。/ When clip is set, search only its proven DOM byte range.
/// Match a legacy quote exactly within a bounded text window, folding whitespace. Misses, ties and errors leave endpoints untouched.
esp_err_t re_position_find_quote(re_arena_t *scratch, const re_dom_t *dom, uint16_t fragment,
                                 uint32_t hint, uint32_t radius, const re_position_map_t *clip, const char *quote, size_t len,
                                 re_xpointer_t *start, re_xpointer_t *end);

/// 从全零开始，按经过 HTML 原文流校验的顺序提交切片。只存坐标与状态，不借用切片。
/// Zero-init, then feed slices in order from a verified HTML stream. Retains coordinates/state, not DOM borrows.
typedef struct {
    uint32_t old_at,logical,index,block_source;
    uint16_t block_tag;
    bool seen_node,seen_text,boundary,had_block;
} re_position_slice_proof_t;

/// 可选输出带绝对旧章坐标的分片映射；单片成功只是临时证明。
/// Optionally build a slice map with absolute legacy coordinates. A successful slice is provisional.
/// 原始流必须校验成功，且 re_position_slice_complete 为真，才能提交任何映射；不用于图片配对。
/// Publish only after source validation and re_position_slice_complete. This API does not pair images.
/// 回调按预序见含非空白字符的可见文本及请求核对的图片，范围是确切旧字节；false 拒绝分片。
/// Visit nonspace visible text and requested image cells in preorder, with exact legacy ranges. False rejects the slice.
/// 图片模式仅消费 IMG/IMAGE 的 U+FFFC，调用方须逐项核对资源；回调和映射在整章验证前不可提交。
/// Image mode consumes only IMG/IMAGE U+FFFC cells; callers must verify each resource. Publish nothing before full validation.
typedef bool (*re_position_slice_event_fn)(void *ctx,const re_dom_t *dom,uint32_t node,uint32_t begin,uint32_t end);
/// 旧字节只读窗口。返回至少 needed 个连续字节；借用仅有效到下次回调。窗口不能跨过已证明的 end。
/// Read-only old-byte window. Return at least needed contiguous bytes, borrowed until the next callback, without passing the proven end.
/// 实现可从内存借用或用有界检查点重放，不必留整章正文。读取错误原样返回，EOF 不能冒充空白。
/// Implementations may borrow memory or replay bounded checkpoints instead of retaining flat chapter text. Preserve read errors; EOF is never whitespace.
typedef esp_err_t (*re_position_source_fn)(void *ctx,uint32_t at,size_t needed,const char **bytes,size_t *available);
typedef struct {
    re_position_source_fn window; ///< 至少返回所请求的前缀 / Returns at least the requested prefix
    void *context; ///< 非拥有的同步读取上下文 / Borrowed synchronous read context
    uint32_t end; ///< 绝对旧字节上界 / Exclusive absolute legacy byte bound
} re_position_source_t;
/// 从可再定位的窗口验证一片；两遍映射都必须成功，失败不提交 proof 或 map。
/// Prove a slice using seekable windows; both map passes must succeed. Failure preserves proof and map.
esp_err_t re_position_slice_match_source(re_position_slice_proof_t *proof,uint32_t index,const re_dom_t *dom,
    const re_position_source_t *source,re_position_map_t *map,re_arena_t *arena,bool images,re_position_slice_event_fn event,void *ctx);
/// 验证窗口剩余部分全为空白。/ Prove that the rest of the source is whitespace.
esp_err_t re_position_slice_end(const re_position_slice_proof_t *proof,const re_position_source_t *source);
