/*
 * 中文：同步翻页控制；页面提供章节加载与保存，保留资源交还和绘制责任。
 * English: Synchronous turn control; the page supplies chapter loading/saving and retains resource handoff and painting.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "reader_position.h"
#include "../reader_engine/re_xpointer_wire.h"

typedef enum {
    READER_TURN_MOVED, ///< 已切到目标页 / Moved to the target page
    READER_TURN_EDGE, ///< 到达整书边界 / Reached a book boundary
    READER_TURN_LOAD_FAILED, ///< 跨章失败，页面决定回退 / Chapter load failed; page chooses fallback
    READER_TURN_PREPARE_FAILED, ///< 同章目标页未准备，保留原页 / Local target unavailable; keep the origin
} reader_turn_result_t;

typedef struct {
    void *context; ///< 仅本次同步调用借用 / Borrowed only during this synchronous call
    void (*save)(void *context); ///< 跨章前可选保存；为空时由调用方延后合并保存 / Optional save before crossing; NULL lets the caller coalesce saves later
    bool (*load)(void *context, size_t chapter, bool last); ///< 沿用原章节交还、布局和位置提交 / Retain original chapter handoff, layout and position commit
    bool (*prepare)(size_t page); ///< 可选：先准备同章候选再提交 / Optional; prepare local destination before committing it
} reader_turn_ops_t;

/// 调用方保证正文有效、计数属于当前布局；同章只改页码，跨章按需先保存再同步加载。
/// Callers provide valid content and current counts; same-chapter turns change only page, crossings optionally save then load synchronously.
/// 不代替加载器提交章节位置，也不在失败后回滚位置或释放资源。
/// Never commit chapter position for the loader, roll position back on failure, or free resources.
reader_turn_result_t reader_turn_move(reader_position_t *position, int direction,
                                      size_t pages, size_t chapters,
                                      const reader_turn_ops_t *ops);

typedef enum {
    READER_HIDDEN_VISIBLE, ///< 找到可见页 / Found a visible page
    READER_HIDDEN_EDGE, ///< 隐藏区到达书界 / Hidden run reaches the book boundary
    READER_HIDDEN_FAILED, ///< 下一章未能加载 / The next chapter could not be loaded
    READER_HIDDEN_MORE, ///< 跨章预算已用尽，保留下一章 / Chapter load budget spent; retain the next chapter
} reader_hidden_status_t;

typedef struct {
    reader_hidden_status_t status; ///< 扫描结果 / Scan outcome
    size_t next_chapter; ///< 仅 MORE 时可用，从该章顺向或逆向继续 / Only valid on MORE; resume from this chapter
} reader_hidden_result_t;

typedef struct {
    reader_position_t origin; ///< 等待继续时仍显示的页 / Page still on screen while waiting to continue
    size_t next_chapter; ///< 继续扫描的首个未读章 / First unscanned chapter to visit next
    int direction; ///< 0 表示无待续扫描 / Zero when no scan is pending
    uint32_t generation; ///< 仅在同一次原页布局中可续扫 / Resume only on the same origin layout
} reader_hidden_cursor_t;

/// 同章页在内存扫描；只限制跨章 I/O 次数。调用方决定隐藏落点是否回滚。
/// Scan pages within a chapter in RAM and bound only chapter I/O. The caller decides whether to roll back a hidden landing.
reader_hidden_result_t reader_turn_skip_hidden(reader_position_t *position, int direction, size_t chapters,
                                              size_t (*pages)(void), bool (*hidden)(size_t),
                                              const reader_turn_ops_t *ops);

/// 限制本次跨章 I/O 次数，并在每次 I/O 前检查是否应交还调用者；pause 可为空。
/// Limit chapter I/O per slice and consult an optional pause callback before each load.
reader_hidden_result_t reader_turn_scan_hidden(reader_position_t *position, int direction, size_t chapters,
                                              size_t (*pages)(void), bool (*hidden)(size_t),
                                              const reader_turn_ops_t *ops, unsigned budget,
                                              bool (*pause)(void *), void *pause_ctx);

typedef struct {
    reader_position_t position; ///< 待恢复的物理章和页 / Physical chapter and page to restore
    size_t offset; ///< 章内或切片内字节，取决于 slice / Chapter or slice byte offset, as identified by slice
    uint32_t slice; ///< UINT32_MAX 表示整章 / UINT32_MAX for a whole chapter
    uint32_t legacy; ///< 已证明与结构坐标对应的旧整章字节 / Proven legacy chapter byte paired with the structural anchor
    bool compatible; ///< 原切片持有历史坐标凭证 / The original slice had verified historical coordinates
    bool identity; ///< 是原生恒等整章 / Native whole chapter with identical legacy bytes
    bool has_legacy; ///< 有完整的旧字节与结构坐标证据 / A complete legacy byte and structural pair exists
    re_xpointer_t structured; ///< 兼容切片恢复时与旧字节同时使用 / Used together with the legacy byte when restoring a compatible slice
} reader_turn_origin_t;

typedef struct {
    void *context; ///< 仅本次同步重载借用 / Borrowed for synchronous reload only
    bool (*active)(void); ///< 正文仍有效 / Live body is still owned
    uint32_t (*slice)(void); ///< 当前切片，空回调表示整章 / Current slice; omit for whole chapters only
    bool (*compatible)(void); ///< 原布局可能位于旧字节命名空间 / Whether the active slice has a history receipt
    bool (*identity)(void); ///< 原生恒等整章是否已提交 / Whether a native identity chapter is active
    bool (*load)(void *ctx,size_t chapter,size_t offset); ///< 按旧整章锚点载入 / Load a whole chapter at its legacy anchor
    bool (*load_slice)(void *ctx,const reader_turn_origin_t *origin); ///< 重建原片及其坐标命名空间 / Rebuild the original slice and coordinate namespace
    size_t (*pages)(void); ///< 当前版面页数 / Pages in the active layout
    bool (*prepare)(size_t page); ///< 可选的绘制准备 / Optional paint preparation
    bool (*hidden)(size_t page); ///< 当前页是否仅有隐藏图 / Whether the page contains only hidden art
} reader_turn_restore_ops_t;

/// 恢复前核对正文、章和切片；不把片内字节当整章字节，不用相邻可用布局顶替原页。
/// Verify live content and exact chapter/slice identity; never use a slice byte as a chapter byte or substitute a nearby layout.
/// 仅恢复成功时提交原页；加载侧失败后的会话清理归调用者。
/// Commit the original page only on success; caller handles any session cleanup after a failed reload.
bool reader_turn_restore_origin(reader_position_t *position,const reader_turn_origin_t *origin,bool visible,
                               const reader_turn_restore_ops_t *ops);

typedef struct {
    size_t chapter; ///< 物理章索引 / Physical chapter index
    uint32_t byte, begin, end; ///< 源文件目标字节与章界 / Target file byte and chapter boundaries
    bool first, last; ///< 0% 和 100% 的书界语义 / Book-edge semantics at 0% and 100%
} reader_progress_target_t;

/// 从同一份内存章索引规划预览与实际跳转；无有效目标时不改输出。
/// Plan the preview and eventual jump from the same in-memory chapter index; preserve output on failure.
bool reader_turn_progress_target(size_t chapters, uint32_t total, int percent,
    uint32_t (*offset)(size_t), reader_progress_target_t *out);
/// 仅用缓存的目录坐标确定进度预览条目，不查标题、不加载正文。/ Locate a preview entry using cached navigation coordinates only.
size_t reader_turn_progress_navigation(const reader_progress_target_t *target, size_t count,
    size_t (*chapter)(size_t), size_t (*source)(size_t));

typedef struct {
    void *context; ///< 同步借用 UI 的事务环境 / Borrow the UI adapter for this synchronous transaction only
    bool (*select)(size_t page); ///< 在绘制锁内准备并提交同章页 / Prepare and commit a page under the drawing lock
    bool (*load)(void *ctx, const reader_progress_target_t *target); ///< 读目标字节所属章 / Load the chapter for the target byte
    void (*capture)(reader_turn_origin_t *out); ///< 捕获候选章、切片及页，供书尾隐藏时逆扫 / Capture candidate chapter, slice and page for a reverse scan at a hidden tail
    const reader_turn_restore_ops_t *restore; ///< 同一恢复事务，逆扫允许从隐藏图页开始 / Same restore transaction; allow reversal from hidden art
    reader_hidden_status_t (*scan)(void *ctx, int direction); ///< 找可见页，遵守每轮 I/O 上限 / Find visible content subject to the per-pass I/O budget
    bool (*has_text)(void); ///< 当前正文仍被持有 / Whether live content is still owned
    size_t (*page_for_offset)(size_t offset); ///< 当前版面定位 / Resolve an offset in the current layout
} reader_progress_landing_ops_t;

/// 先落到候选，再跳过隐藏页；书尾隐藏时只回扫一次。调用方负责在失败后恢复进入目录时的书位。
/// Land a candidate, then skip hidden pages with one reversal at a hidden tail. The caller restores the pre-jump origin on failure.
reader_turn_result_t reader_turn_land_progress(reader_position_t *position, const reader_progress_target_t *target,
    const char *local_text, size_t text_len, size_t local_pages, const reader_progress_landing_ops_t *ops);

/// 快捷键优先沿原目录顺序跳过无地址分组；仅没有目录时用物理章。/ Follow authored TOC order, skipping unaddressed groups; use raw chapters only without a TOC.
bool reader_turn_chapter_target(int direction, size_t chapters, size_t current_chapter, size_t entries,
    size_t current_entry, size_t (*chapter_for_entry)(size_t), size_t *entry, size_t *chapter);

/// 校验已载的准确目录落点；向后选到替代章时改从该章首可见页落下。/ Verify a loaded exact target; a backward shortcut lands at the replacement chapter's first visible page.
bool reader_turn_chapter_visible(const reader_position_t *position, int direction, size_t target, size_t chapters,
    const reader_turn_ops_t *ops, reader_hidden_status_t (*scan)(void *, int, size_t), bool (*has_text)(void));

typedef struct {
    bool chrome_changed; ///< 本次收起了覆盖层 / This turn dismissed an overlay
    bool area_redraw; ///< 绘制返回局部更新 / Paint returned an area update
    bool from_text; ///< 实际前帧是纯文字 / Displayed prior frame was text
    bool from_stable; ///< 实际前帧可以差分 / Displayed prior frame allows a differential
    bool images; ///< 目标页有图片槽 / Target page contains image slots
    bool background; ///< 当前启用阅读背景 / Reading background is enabled
    bool cleanup; ///< 本次需要周期全刷 / This turn requires periodic full refresh
    bool water_effect; ///< 用户选择水波纹 / User selected the water effect
    bool chapter_changed; ///< 加载后章节发生变化 / Chapter changed after loading
} reader_turn_frame_t;

typedef struct {
    bool text; ///< 稳定正文翻页许可（可含背景） / Stable text-turn eligibility, including backgrounds
    bool water; ///< 水波纹翻页许可 / Water-turn eligibility
    bool footer_strong; ///< 换章页脚使用 GL16 / Chapter footer uses GL16
} reader_turn_effects_t;

/// 绘制后判定原有翻页许可；不改帧、不推屏、不读取全局设置。
/// Decide existing turn eligibility after painting; never change frames, present, or read global settings.
reader_turn_effects_t reader_turn_effects(const reader_turn_frame_t *frame);
