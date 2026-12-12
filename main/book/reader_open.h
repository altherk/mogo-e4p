/*
 * 中文：单 UI 会话的同步开书与恢复控制；只借用进度队列及页面资源适配，不绘制或导航。
 * English: Synchronous opening and resume control for one UI session; borrow progress and page resource adapters without drawing or navigation.
 */
#pragma once
#include "reader_session.h"
#include "reader_turn.h"
#include "book_progress.h"
#include "memory_peak.h"

typedef struct {
    reader_session_t *session; ///< 同步借用书源与书籍信息 / Synchronously borrowed source and book metadata
    int *px; ///< 页面正文字号，在选好进度后按全局设置更新 / Page body size, updated from global settings after progress selection
    bool (*reserve)(const char *path); ///< 幂等预留待保存进度；旧书交还前后各一次 / Idempotent pending-progress reservation, once before and once after old-book handoff
    void (*replace)(void); ///< 保存旧进度、释放旧书，再激活阅读字体，显隐沿用当前设置 / Save old progress, release the old book, then activate reading fonts using current bar settings
    void (*describe)(const char *path); ///< 仅书源成功后应用书内字体并填写路径和书名 / Apply embedded fonts and fill path/title only after source success
    bool (*pending_restore)(const char *path, uint32_t size, book_progress_t *out); ///< 优先恢复匹配尺寸的脏进度 / Prefer dirty progress with a matching file size
    /// 只调用一次；有结构坐标且无可靠旧影子时，定位失败必须返回 false，不能提交章首。
    /// Called once; if a saved pointer is authoritative, return false on failure rather than committing chapter start.
    bool (*load)(void *ctx, size_t chapter, size_t offset, const re_xpointer_t *position);
    void (*close)(void); ///< 正文恢复失败后交还书源、布局、图片和字体；允许重复退出 / Release source, layout, images and fonts after content restore failure; allow repeated exit
    void *load_ctx; ///< 仅在同步正文加载期间借用 / Borrowed only during synchronous content loading
} reader_open_t;

typedef enum {
    READER_OPEN_READY, ///< 初始排版成功，调用方可校验可见落点 / Initial layout ready; caller can check for a visible landing
    READER_OPEN_RESERVE_OLD, ///< 首次预留失败，保留旧书 / First reservation failed; retain the old book
    READER_OPEN_RESERVE_NEW, ///< 旧书已交还，再次预留失败 / Old book handed back; second reservation failed
    READER_OPEN_SOURCE_FAILED, ///< 书源失败，调用方清理干净预留、提示并恢复系统字体 / Source failed; caller discards a clean reservation, reports and restores system fonts
    READER_OPEN_CONTENT_FAILED, ///< 正文恢复失败，已调用 close / Content restore failed; close has run
} reader_open_result_t;

/// 调用方已校验路径与文件尺寸并交还可重建缓存；所有指针和回调必须有效，仅同步借用。
/// Caller has validated path/size and handed back rebuildable caches; all pointers/hooks must be valid and are borrowed synchronously.
/// 两次预留不可合并：同书重开时 replace 可能移除干净预留；失败不会回滚到旧书。
/// Never merge the two reservations: replace may remove a clean reservation during same-book reopen; failure never reopens the old book.
/// source_error 仅在 SOURCE_FAILED 时有效；提示、导航及成功后的进度保存仍归调用方。
/// source_error is valid only for SOURCE_FAILED; caller retains notices, navigation and post-success progress saving.
reader_open_result_t reader_open_run(const reader_open_t *open, const char *path,
                                     uint32_t file_size, esp_err_t *source_error);

/* ---- 开书资源准入 / Open admission ---- */

typedef struct {
    void (*drop_covers)(void); ///< 回收书架封面 / Reclaim shelf covers
    void (*keep_covers)(void); ///< 保留已取封面，结束旧工作代次 / Preserve collected covers and end the old job generation
    void (*drop_glyphs)(void); ///< 绘制锁内回收字形与预览缓存 / Reclaim glyph and preview caches under the draw lock
    esp_err_t (*boot_begin)(const char *path); ///< 记录待验证的启动书位 / Begin the boot checkpoint for the candidate
} reader_open_admission_ops_t;

typedef enum {
    READER_OPEN_ADMITTED, ///< 调用方持有准入令牌 / Caller owns the admission lease
    READER_OPEN_PEAK_DENIED, ///< 高峰互斥未准入 / Peak operation denied
    READER_OPEN_COVERS_BUSY, ///< 封面任务未交还 / Cover jobs did not return
    READER_OPEN_CAPACITY, ///< 回收后仍不满足确定的内存需求 / Known memory requirement remains unmet
    READER_OPEN_BOOT_FAILED, ///< 启动检查点未能建立 / Boot checkpoint could not be started
} reader_open_admission_state_t;

typedef struct {
    reader_open_admission_state_t state; ///< 准入阶段结果 / Admission outcome
    esp_err_t error; ///< 高峰、内存或启动检查点错误 / Peak, heap or boot checkpoint error
    memory_peak_token_t token; ///< 仅准入成功时有效，之后只交还一次 / Valid only on admission; release exactly once
} reader_open_admission_t;

/// 先互斥、交还封面任务，再按压力只回收所需缓存，最终才建立启动检查点。
/// Acquire peak admission, join cover jobs, reclaim in order only under pressure, then start the boot checkpoint.
reader_open_admission_t reader_open_admit(const char *path,bool replacing,const reader_open_admission_ops_t *ops);
/// 启动记录先收尾，令牌后交还。/ Finish the boot checkpoint before releasing the peak lease.
void reader_open_release(memory_peak_token_t token,bool ready,void (*boot_end)(bool));

/* ---- 开书候选可见页 / Visible landing for an open candidate ---- */

typedef struct {
    reader_position_t origin; ///< 向后重扫时的起点 / Origin for a backward scan
    size_t offset; ///< 起始章内的恢复偏移 / Restore offset within the original chapter
    int direction; ///< 正扫到尾只可反向一次；零表示已结束 / Reverse at most once; zero means stopped
    bool rewind; ///< 单独一轮恢复起点，不在同轮继续 I/O / Restore the origin in a separate tick, without further I/O that tick
} reader_open_scan_t;

typedef struct {
    reader_turn_ops_t turn; ///< 同步载章及最终页准备；不可提交进度 / Synchronous chapter loading and final page preparation; no checkpoint writes
    bool (*reload)(void *ctx,size_t chapter,size_t offset); ///< 按原锚点重载 / Reload by the original anchor
    bool (*active)(void); ///< 正文候选仍有效 / Whether the body candidate is still live
    int64_t (*clock_us)(void); ///< 单调时钟 / Monotonic time source
} reader_open_scan_ops_t;

/// 捕获隐藏首落点；没有页面或章的借用随游标保留。/ Capture the hidden landing; the cursor retains no page or chapter borrow.
reader_open_scan_t reader_open_scan_begin(reader_position_t origin,size_t offset);
/// 每轮最多开始四次载章、预算 25 ms；只返回 MORE、VISIBLE 或 FAILED。
/// Start at most four chapter loads per tick with a 25 ms budget; return only MORE, VISIBLE or FAILED.
/// VISIBLE 意味着目标页已准备可绘。取消只需清空游标并由调用方释放候选。
/// VISIBLE means the candidate page is drawable. To cancel, zero the cursor and release the candidate in the caller.
reader_hidden_status_t reader_open_scan_step(reader_open_scan_t *scan,reader_position_t *position,const reader_open_scan_ops_t *ops);
