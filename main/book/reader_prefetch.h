/*
 * 中文：单 UI 阅读预绘的有界任务、逐行交还与帧缓存；不决定页面或刷新策略。
 * English: Bounded reader worker, row handoff and frame cache for one UI; no page or refresh policy.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "epdiy.h"

/// 串行化借用布局和字体的绘制；首次启动预绘前无需锁。
/// Serialize drawing that borrows layout and fonts; no lock is needed before the first worker start.
void reader_prefetch_lock(void);
/// UI 任务无等待地借用字体/布局锁；成功后必须 unlock。
/// Try to borrow the font/layout lock on the UI task without waiting; success must pair with unlock.
bool reader_prefetch_try_lock(void);
/// 交还绘制锁。/ Return the draw lock.
void reader_prefetch_unlock(void);
/// UI 确认允许预绘后启动目标页；true 必须与同次同步推屏后的 end 配对。
/// Start a UI-approved target; true must pair with end after that synchronous presentation.
/// 布局、字体、几何、章节和准备好的图片在 end 返回前不可替换。
/// Keep layout, fonts, geometry, chapter and any prepared art alive until end returns.
/// 帧容量在 discard/release 前保持不变，来自 S31 的固定帧尺寸。
/// Keep frame capacity unchanged until discard/release, using the fixed S31 frame dimensions.
bool reader_prefetch_start(size_t page, EpdRect body, int px, size_t frame_bytes);
struct re_doc;
/// 复用预绘帧和任务试排邻章；书源也须独占到 end 返回。/ Reuse the frame and worker for a neighbor; also keep the source exclusive through end.
/// priority_page 非 SIZE_MAX 时须先预绘并保留该帧，之后只试排，不占用帧预热字形。
/// Unless priority_page is SIZE_MAX, render and preserve that frame first, then paginate without painting glyphs.
bool reader_prefetch_start_neighbor(const struct re_doc *doc,uint16_t fragment,bool last,size_t priority_page,
                                    EpdRect body,int px,size_t frame_bytes);
/// 请求停止并等待当前行、源读取或分页步骤交还；false 不执行操作。
/// Request cancellation and await the active row, source read or pagination step; false does nothing.
void reader_prefetch_end(bool started);
/// 无后台借用时续画部分目标页；代次不匹配时不接管。
/// Finish a partial target without a background borrower; reject a different layout generation.
bool reader_prefetch_resume(size_t page);
/// 借用同代次完整帧；失效、重用或释放后指针失效。
/// Borrow a complete frame of the current generation; invalidation, reuse or release ends the borrow.
const uint8_t *reader_prefetch_frame(size_t page);
/// UI 空闲且后台已交还时，最多补画八行或四毫秒；只续画已准备的目标。
/// With the UI idle and worker returned, draw up to eight rows or four milliseconds of the prepared target.
void reader_prefetch_work_idle(size_t page);
/// 后台已交还时清空目标和代次；调用方仍须保护布局与字体变更。
/// Clear target and generation after worker handoff; callers still protect layout and font changes.
void reader_prefetch_invalidate(void);
/// 同样前提下释放帧缓存，保留任务和锁。/ Under the same precondition, free the frame but retain worker and locks.
void reader_prefetch_discard(void);
/// UI 安全边界尝试释放预绘帧；后台持锁时立即返回 false，不唤醒任务或等待。
/// Try to evict the frame at a UI safety boundary; return false immediately while the worker owns the lock, without waking or waiting.
bool reader_prefetch_trim(void);
/// 离开阅读应用且后台已交还后回收全部资源；可重复调用。
/// Reclaim everything after leaving the reader and worker handoff; repeated calls are safe.
void reader_prefetch_release(void);
