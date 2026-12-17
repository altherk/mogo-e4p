/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：协调阅读会话的验证、定位和无借用的返回历史，不绘制、不推屏。
 * English: Coordinate verified reader-session navigation and borrow-free history; never paint or present.
 */
#pragma once
#include "reader_engine/re_nav_stack.h"
#include "reader_engine/re_doc.h"

#include "book/reader_chapter.h"
#include "book/reader_turn.h"
#include "display/display_orientation.h"

typedef struct {
    reader_hidden_cursor_t hidden; ///< 同代原页上的隐藏扫描续点 / Hidden-scan continuation tied to the origin generation
    re_nav_stack_t links; ///< 只保存可重新解析的文档坐标 / Retains only independently resolvable document coordinates
} reader_controller_t;

/* ---- 阅读进度状态 / Reading checkpoint state ---- */

enum { READER_PROGRESS_SAVE_TURNS = 8, READER_PROGRESS_IDLE_MS = 2500, READER_PROGRESS_RETRY_MS = 15000 };
typedef struct {
    int64_t frame_ms,attempt_ms; ///< 成功推屏与最近一次落盘尝试时间 / Visible frame and last write attempt
    unsigned unsaved; ///< 饱和的待保存翻页数 / Saturating count of unsaved turns
    bool manual_jump; ///< 手动跳章落点允许在工具栏下出屏 / A manual landing can be presented beneath the toolbar
    bool failed; ///< 未落盘或位置暂无法核实 / Pending or currently unverifiable checkpoint
} reader_checkpoint_t;

typedef enum {
    READER_CHECKPOINT_WAIT, ///< 未满足空闲、可见或重试条件 / Idle, visibility or retry conditions not yet met
    READER_CHECKPOINT_SAVE, ///< 取最新可见位置并写入 / Sample and write the latest visible location
    READER_CHECKPOINT_RETRY, ///< 重试已排队的写入 / Retry queued writes
} reader_checkpoint_action_t;

typedef struct {
    uint32_t byte_off; ///< 可见页的布局字节坐标 / Layout-byte coordinate of the visible page
    uint8_t pct; ///< 同一位置的书内百分比 / Book percentage at the same location
} reader_checkpoint_measure_t;
typedef reader_checkpoint_measure_t (*reader_checkpoint_measure_fn)(size_t page);

/* ---- 阅读进度事务 / Checkpoint transactions ---- */

/// 只对已呈现/可保存正文准备书位；测量回调在监视有效后才取页偏移与进度。
/// Commit only an eligible body; measure its page after validating the storage watch.
/// stage 暂存 TXT/EPUB 开书位置或手动跳章书位，不确认落盘。/ Stage TXT/EPUB entry or a manual jump without acknowledging persistence.
/// 返回是否需要使预绘无效；不绘制、不推屏。/ Report prefetch invalidation without painting or presenting.
bool reader_controller_save_progress(reader_checkpoint_t *state,const reader_session_t *session,
    bool eligible,uint8_t px,reader_checkpoint_measure_fn measure,bool stage);
/// 较早记录先重试；活跃正文从最新页面重取位置，不重放过时书位。
/// Retry older records first; remeasure the active body rather than replaying its stale position.
void reader_controller_retry_progress(reader_checkpoint_t *state,const char *path,bool has_body,void (*save)(void));
/// 新页未推屏，仅登记待保存次数。/ Arm a turn without treating it as presented.
void reader_controller_progress_turn(reader_checkpoint_t *state,bool chapter_changed);
/// 启动后第一帧时间为零的约定不变；失败或遮盖帧传零。/ Zero means no valid presented frame, including covered or failed frames.
void reader_controller_progress_frame(reader_checkpoint_t *state,int64_t visible_ms);
/// 输入、可见性和存储忙由调用方采样；只有决定尝试时才更新节流时间。
/// Caller samples input, visibility and storage; update throttling only when selecting an attempt.
reader_checkpoint_action_t reader_controller_progress_due(reader_checkpoint_t *state,int64_t now_ms,int64_t last_input_ms,
    bool reading,bool blocked,bool frame_visible);

/// 关书：调用方先关闭借用正文的弹层、提交进度并交还绘制任务。
/// Close: the caller first closes body-borrowing sheets, commits progress and joins drawing work.
/// 失效预绘和布局后才清图并关闭书源；只丢弃干净的进度监视。
/// Invalidate prefetch and layout before clearing art and closing the source; discard only clean watches.
void reader_controller_close_document(reader_session_t *session,reader_checkpoint_t *checkpoint);

typedef enum {
    READER_STEP_MOVED, ///< 已验证可绘制的可见页 / Verified drawable, visible page
    READER_STEP_STAY, ///< 书界或隐藏扫描后保留原页 / Book edge or origin restored after hidden scan
    READER_STEP_REFUSED, ///< 切片或候选页失败，未推进 / Slice or page preparation failed without movement
    READER_STEP_CHAPTER_FAILED, ///< 初次跨章加载失败 / Initial chapter load failed
    READER_STEP_ORIGIN_LOST, ///< 扫描后不能恢复原布局 / Could not restore the original layout after scanning
    READER_STEP_NO_BODY, ///< 正文借用已失效 / Body borrow is no longer live
} reader_step_result_t;

typedef struct {
    reader_turn_ops_t turn; ///< 本次同步页/章度量及加载；控制器不调用保存回调 / Synchronous page/chapter preparation and loading; the controller does not call save
    bool (*active)(void); ///< 页面仍可借用正文 / The page still has a valid body borrow
    esp_err_t (*slice)(void *context,size_t chapter,uint32_t range,bool last); ///< 可选的已验证范围加载 / Optional verified range load
    bool (*restore)(void *context,const void *origin); ///< 还原原布局及显示坐标，不保存、不推屏 / Restore origin layout and display anchors without saving or presenting
    const void *origin; ///< 此次调用借用的原页坐标 / Origin snapshot borrowed for this call
} reader_step_ops_t;

/// 翻页事务验证相邻片与可见页；隐藏扫描不提交位置，继续游标只对同代原布局有效。
/// Verify adjacent slices and visible pages before turning; a hidden scan does not commit, and its cursor is generation-bound to the origin.
reader_step_result_t reader_controller_turn(reader_controller_t *controller,reader_position_t *position,int direction,
    const reader_step_ops_t *ops);

typedef enum {
    READER_JUMP_DIRECT, ///< 直达，不改变内链返回历史 / Direct, does not change link history
    READER_JUMP_FOLLOW, ///< 验证落地后记录来源 / Push origin only on verified landing
    READER_JUMP_RETURN, ///< 验证落地后取下栈顶 / Consume top only on verified landing
} reader_jump_mode_t;

typedef struct {
    size_t page, offset; ///< 当前正文的页与字节 / Page and byte in the loaded body
} reader_landing_t;

typedef struct {
    void *context; ///< 同步事务借用，不跨调用保存 / Borrowed for the synchronous transaction only
    bool (*sliced)(size_t fragment); ///< 此章需要按目标加载切片 / Whether this fragment requires a target slice
    bool (*probe)(const re_xpointer_t *target,reader_landing_t *out); ///< 当前排版中的精确可见落点 / Exact visible landing in loaded layout
    bool (*load)(void *context,const re_xpointer_t *target,bool sliced); ///< 验证后切换章节或切片 / Load a chapter or targeted slice
    void (*restore)(void *context); ///< 目标切换后未能落地，恢复原页面 / Restore origin after an invalid loaded destination
} reader_jump_ops_t;

/// 精确导航只返回已验证的可见落点；不写进度、不推屏。/ Exact navigation returns only a verified visible landing; never save or present.
bool reader_controller_jump(reader_controller_t *controller,reader_jump_mode_t mode,size_t current,size_t count,
    const re_xpointer_t *target,const re_xpointer_t *origin,const reader_jump_ops_t *ops,reader_landing_t *out);

/// 按精确原书锚点或标签偏移验证结构落点。/ Verify a structural landing at an exact authored anchor or tag offset.
esp_err_t reader_controller_find_exact_target(const re_doc_t *doc,size_t fragment,const char *anchor,size_t source,re_xpointer_t *target);
/// 精确目标的布尔简写。/ Boolean shorthand for an exact structural landing.
bool reader_controller_exact_target(const re_doc_t *doc,size_t fragment,const char *anchor,size_t source,re_xpointer_t *target);
/// 百分比滑块专用：选择最接近指定章内源字节的可见文本或图，不能用于精确原书链接。
/// Progress scrubber only: locate the closest visible text or art by source byte, not an exact authored link.
bool reader_controller_near_target(const re_doc_t *doc,size_t fragment,uint32_t source,bool images,re_xpointer_t *target);
/// 在实测章内源区间内插值，不为字节长度不同的切片分配相同百分比。
/// Interpolate within the verified raw range instead of assigning equal weight to unequal slices.
unsigned reader_controller_slice_percent(uint32_t total,uint32_t chapter_begin,uint32_t chapter_end,
    uint32_t slice_begin,uint32_t slice_end,size_t page,size_t count,bool last);
typedef struct {
    uint32_t start, end, target; ///< 源章首尾及比例跳转坐标 / Source chapter bounds and proportional target
} reader_proportional_seek_t;

typedef struct {
    size_t chapter, offset; ///< 要载入的章与旧正文偏移 / Chapter to load and legacy body offset
    const char *anchor; ///< 精确原书锚点，可空 / Exact authored anchor, optional
    size_t source_offset; ///< 精确标签原字节位置，SIZE_MAX 表示无 / Exact authored byte position, SIZE_MAX if absent
    const reader_proportional_seek_t *seek; ///< 仅百分比导航，不能替代原书锚点 / Scrubber only, never a substitute for an authored target
    const re_xpointer_t *saved; ///< 恢复的结构点，可空 / Saved structural target, optional
    bool last; ///< 向后时按尾页准备 / Prepare the final page for backward jumps
} reader_chapter_request_t;

typedef enum {
    READER_LOAD_READY, ///< 已提交可绘制的候选章 / A drawable candidate was committed
    READER_LOAD_READY_CLEAR_TOC, ///< 原生比例跳转后清除目录选中 / Clear TOC selection after a native proportional seek
    READER_LOAD_READ_FAILED, ///< 读取正文失败，旧布局未动 / Body read failed, old layout untouched
    READER_LOAD_TARGET_FAILED, ///< 切片验证失败，不准用可疑旧坐标 / Slice verification failed; no ambiguous legacy fallback
    READER_LOAD_RESTORED, ///< 排版失败，旧布局已恢复 / Layout failed and origin was rebuilt
    READER_LOAD_LOST, ///< 新旧布局均不可用 / Neither layout is drawable
} reader_load_state_t;

typedef struct {
    reader_load_state_t state; ///< 事务结果 / Transaction outcome
    esp_err_t error; ///< 书源或切片诊断 / Source or slice diagnostic
} reader_load_result_t;

typedef esp_err_t (*reader_apply_slice_fn)(void *ctx,size_t chapter,uint32_t slice,const re_xpointer_t *target,
    size_t old_target,html_text_t *legacy,bool last);

typedef struct {
    void *context; ///< 同步借用页面适配器，不留存 / Borrow UI adapters synchronously without retaining them
    EpdRect rect; ///< 本次正文版心 / Body rectangle for this transaction
    int px; ///< 当前文字字号 / Current body size
    void (*begin_flat)(void *ctx,reader_chapter_t *candidate); ///< 持锁并绑定候选几何 / Lock and bind candidate geometry
    void (*end_flat)(void *ctx,reader_chapter_result_t result,const reader_chapter_t *candidate,
                     size_t jump_offset,bool clear_toc); ///< 刷新页面借用并解锁 / Refresh page borrows and unlock
    reader_chapter_rollback_t rollback; ///< 持锁恢复题头与图片绑定 / Restore heading and image bindings under lock
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
    bool proportional_images; ///< 比例定位的当前插图可见性 / Current illustration visibility for proportional targeting
    reader_apply_slice_fn load_slice; ///< 页面的切片绘制资源适配 / Page adapter for slice drawing resources
#endif
} reader_chapter_load_ops_t;

/// 决定精确、比例或切片路径；读取在锁外，排版验证后才提交会话。/ Choose exact, proportional or sliced loading; read unlocked and commit only after layout validation.
reader_load_result_t reader_controller_load_chapter(reader_session_t *session,const reader_chapter_request_t *request,
                                                   const reader_chapter_load_ops_t *ops);
/// 准备偏移所在页；失败不改输出，page 可空。/ Prepare the page at the offset; leave optional output unchanged on failure.
bool reader_controller_prepare_offset(size_t offset,size_t *page);
/// 构建活动章并准备锚点页，不推进书位；调用方持有绘制锁。/ Rebuild the active chapter and prepare the anchor without committing position; caller holds the draw lock.
bool reader_controller_reflow_at(reader_session_t *session,EpdRect body,int px,size_t offset,size_t *page);

typedef enum {
    READER_ROTATED, ///< 新方向及（若有）锚点页已提交 / New orientation and optional anchor page committed
    READER_ROTATION_RESTORED, ///< 失败但已在原方向重新准备锚点 / Failed, but restored the anchor in the original orientation
    READER_ROTATION_LOST_LAYOUT, ///< 方向已复原，原页也不可绘制 / Orientation restored but neither layout is drawable
} reader_rotation_result_t;

typedef struct {
    void (*set)(display_orientation_t orientation); ///< 更新方向和相关几何 / Set orientation and dependent geometry
    bool (*build)(size_t offset,size_t *page); ///< 排版并准备该页 / Rebuild and prepare the anchor page
} reader_rotation_ops_t;

/// 持锁切换，只有物化完成才更新书位；书位为空时只改方向。/ Rotate under the draw lock; commit only a ready page, or rotate without layout if position is null.
reader_rotation_result_t reader_controller_rotate_locked(reader_position_t *position,size_t offset,
    display_orientation_t before,display_orientation_t next,const reader_rotation_ops_t *ops);
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
#include "book/reader_session_layout.h"
#include "book/html_text.h"
/// 检查文本片段是否超出本格式旧解析预算，不改变漫画策略。/ Check the format’s flat-parser budget for text fragments; do not change comic policy.
bool reader_controller_requires_slices(size_t fragment);
#ifdef READER_NATIVE_TEXT_HOST
/// 旧解析可打开，但需要尝试验证切片；失败仍可用旧布局。/ Legacy-readable fragment worth trying as verified slices; failure retains compatibility layout.
bool reader_controller_legacy_slice_candidate(size_t fragment);
#endif
/// 已落地跳转后重置摘句窗口；未切片时传 UINT32_MAX。/ Reset the excerpt window after a landing; pass UINT32_MAX for a whole fragment.
void reader_controller_excerpt_reposition(size_t chapter,uint32_t slice,size_t page,size_t anchor,bool has_shadow);
/// 只接收已推屏正文。/ Observe body text only after a successful presentation.
void reader_controller_excerpt_observe(const reader_session_t *session,uint32_t slice,size_t page,size_t anchor,bool forward);
/// 候选切片验证成功后才提交章号和页号；调用者须先完成绘制借用交还。
/// Commit fragment and page only after verifying the candidate; caller must quiesce draw borrowers first.
esp_err_t reader_controller_load_slice(reader_session_t *session,size_t fragment,uint32_t slice,
    const re_xpointer_t *target,size_t old_target,html_text_t *shadow,EpdRect body,int px,bool last);
/// 重载已捕获切片；离开该章后仅为兼容片重新取得凭证，候选仍须完整验证。
/// Reload a captured slice; reacquire a receipt only for a compatible origin after leaving its chapter.
esp_err_t reader_controller_restore_slice(const reader_session_t *session,const reader_turn_origin_t *origin,
    reader_apply_slice_fn apply,void *ctx);
#endif
