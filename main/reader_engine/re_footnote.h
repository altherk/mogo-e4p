/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：跨来源的链接分类与只读脚注视图，不解析 URL 外的网络资源，不绘制。
 * English: Format-neutral link classification and borrowed footnote views; no network access or painting.
 */
#pragma once
#include "re_xpointer.h"
#include "re_doc.h"

#define RE_NOTE_ID_BYTES 257u
#define RE_NOTE_HIDE_MAX 24u

typedef enum {
    RE_LINK_MISSING, ///< 内链无法定位 / Internal target unavailable
    RE_LINK_EXTERNAL, ///< 网络、外部文件或不认识的协议，不执行访问 / External or unknown scheme; never dereferenced
    RE_LINK_JUMP, ///< 正常文内交叉引用 / Ordinary in-book jump
    RE_LINK_NOTE, ///< 已验证的脚注 / Verified footnote
} re_link_kind_t;

typedef enum {
    RE_NOTE_NONE, RE_NOTE_SEMANTIC, RE_NOTE_SHAPE, RE_NOTE_TARGET
} re_note_tier_t;

typedef struct {
    const re_dom_t *dom; ///< 借用，含已校验的目标 DOM / Borrowed, verified destination DOM
    const char *path; ///< 可选包内规范路径；用于辨识独立注释文件 / Optional canonical book path, for dedicated-note detection
    uint16_t fragment; ///< 目标对应的章节 ID / Destination fragment ID
    bool (*points_to_origin)(void *ctx,const char *uri,uint32_t source_offset); ///< 可选原生定位反向验证 / Optional native backlink verifier
    void *position_ctx;
    bool legacy_marker; ///< 来自旧版已验角标；仅在目标块首接受 / Proven legacy marker; only accepted at the start of a destination block
    bool reverse_icon; ///< 反向索引须在目标处复核原图位置 / Revalidate a reverse index against the original icon at the destination
    bool resource_only; ///< 非书脊资源只预览，无持久化坐标 / Non-spine resource is preview-only without a persistent position
    uint32_t node; ///< 适配器直接返回定位时覆盖 #id，0 表示默认 / Optional explicit target (e.g. Kindle position), zero uses #id
} re_note_destination_t;
/// 仅在当前树内无法解析时调用，必须只解析本书内容，返回的 DOM 在视图使用期间保持有效。
/// Called only if the current tree cannot resolve the link. Resolve only inside this book and retain the DOM through view use.
typedef esp_err_t (*re_note_load_fn)(void *ctx, uint16_t origin, const char *href,
                                     re_note_destination_t *out);

typedef struct {
    const re_dom_t *dom; ///< 借用目标树；不复制子树及文字 / Borrowed target DOM; not a copy of its subtree or text
    uint32_t first, last; ///< 同一父级下包含两端的注释块范围 / Inclusive sibling range of note blocks
    uint32_t hide[RE_NOTE_HIDE_MAX]; ///< 已验证回跳/重复锚点的根子项 / Subtree roots for backlinks and redundant anchors
    uint8_t hide_count; ///< 实际隐藏数量 / Number of exclusions
} re_note_view_t;
typedef struct {
    re_link_kind_t kind; ///< 链接分类 / Classification
    re_note_tier_t tier; ///< 首个证据来源 / First evidence tier
    re_xpointer_t landing; ///< 书脊中的准确落点（has_landing 时有效） / Exact spine landing when has_landing
    bool has_landing;
    bool preview_marker; ///< 仅书脊外的旧式数字注释，不提供跳转 / Legacy numeric resource preview without a jump
    re_note_view_t view; ///< 注释只读视图；只在 kind == NOTE 时有效 / Borrowed view only for NOTE
} re_note_result_t;

typedef struct {
    const char *href,*label; ///< 同步借用的属性和角标，不要求零结尾 / Synchronously borrowed attribute and marker; not NUL-terminated
    size_t href_bytes,label_bytes; ///< 各自可读字节数 / Readable bytes in each view
    uint32_t icon_source; ///< MOBI6 反向脚注原图的全书位置，其他为零 / Absolute MOBI6 reverse icon position, otherwise zero
    bool icon; ///< 已验证的图标注释标记 / Validated noteref icon marker
} re_note_marker_t;

/// 方括号数字前缀，是旧注释热区原有的正文规则。/ Bracketed number prefix used by legacy note hit zones.
bool re_footnote_numeric_label(const char *text,size_t len);
/// 取得规范的链接井号标识，最多 256 字节，不接受控制字符。/ Decode a URI fragment into at most 256 bytes, rejecting controls.
bool re_footnote_anchor(const char *href,char out[RE_NOTE_ID_BYTES]);
/// 仅在已封装当前章内解析原生记录引用；不打开文件。/ Resolve a native record reference in the sealed current fragment only, without I/O.
uint32_t re_footnote_local_native(const re_doc_t *doc,const re_dom_t *dom,uint16_t fragment,const char *href);
/// 允许传链接后代（如图片）；source_path 可空。无判定时不改变文档。/ Accept a link or descendant; optional source path. Never mutate a DOM.
esp_err_t re_footnote_resolve(const re_dom_t *source, uint16_t fragment, const char *source_path,
                              uint32_t hit, re_note_load_fn load, void *ctx, re_note_result_t *out);
bool re_footnote_excluded(const re_note_view_t *view, uint32_t node);
