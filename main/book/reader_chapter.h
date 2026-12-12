/*
 * 中文：同步章节候选与布局交接事务；不持有页面、字体、绘制锁或导航状态。
 * English: Synchronous chapter candidates and layout handoff transactions; no page, font, draw-lock or navigation ownership.
 */
#pragma once
#include "reader_session_layout.h"

typedef struct {
    html_text_t content; ///< 候选章独占资源；成功交接或失败布局后清空。/ Candidate-owned resources, cleared after adoption or failed layout.
    char toc_title[128]; ///< 章节原始导航标题 / Raw chapter navigation title
    char display_title[128]; ///< 页眉页脚的简短章名，不改正文 / Short chapter title for chrome; leaves the body intact
    char display_label[32]; ///< 样式预览中的卷章号 / Volume or chapter number for the style preview
    size_t fragment; ///< 候选片段号 / Candidate fragment index
    size_t anchor_offset; ///< 书源返回的锚点或源偏移映射 / Source-resolved anchor or source offset
    size_t landing; ///< 交接前准备的正文偏移 / Body offset to prepare before adoption
    bool last_page; ///< 反向跨章时改为准备尾页 / Prepare the last page on a backward chapter crossing
} reader_chapter_t;

typedef enum {
    READER_CHAPTER_APPLIED, ///< 新章已交接给会话 / New chapter adopted by the session
    READER_CHAPTER_RESTORED, ///< 候选失败，旧布局已恢复 / Candidate failed and old layout restored
    READER_CHAPTER_LOST_LAYOUT, ///< 新旧布局均不可用 / Both layouts unavailable
} reader_chapter_result_t;

typedef struct {
    void *ctx; ///< 仅本次同步调用借用的旧布局适配状态 / Old layout adapter state borrowed for this synchronous call only
    void (*restore_images)(void *ctx); ///< 释放候选前还原尺寸回调上下文 / Restore image-dimension context before candidate release
} reader_chapter_rollback_t;

/// out 必须零初始化且未持有候选；读取失败沿用书源的清理契约，不修改会话或布局。
/// out must be zero-initialized with no candidate; failed reads retain source cleanup semantics and never change session/layout.
/// 调用方保持书源和字体稳定；读取解析仍发生在获取绘制锁与交还预绘之前。
/// Callers keep source/fonts stable; reading/parsing still precedes draw locking and prefetch handoff.
esp_err_t reader_chapter_read_source(reader_chapter_t *out,size_t chapter,const char *anchor,size_t source_offset);

/// 调用方已持锁、交还预绘，并应用候选图片上下文；rollback 回调必须有效。
/// Caller holds the draw lock, has joined prefetch and applied candidate image context; the rollback hook is required.
/// 失败按图片上下文、候选释放、旧布局的顺序恢复；无旧正文时返回 LOST_LAYOUT。
/// Failure restores image context, frees the candidate, then rebuilds old layout; no old text returns LOST_LAYOUT.
/// 目标页准备成功才一起提交位置和章节；调用方再刷新图片缓存与借用视图、解锁。
/// Commit chapter and position together only after target preparation; the caller refreshes image/borrowed views and unlocks.
reader_chapter_result_t reader_chapter_apply_locked(reader_session_t *session,
                                                   reader_chapter_t *candidate,
                                                   EpdRect rect, int px,
                                                   const reader_chapter_rollback_t *rollback);
