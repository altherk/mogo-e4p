/*
 * 中文：单 UI 会话的书籍信息、书源、章节内容、布局归属与当前位置；页面决定排版参数和预绘许可。
 * English: Book metadata, source, chapter, layout ownership and position for one UI session; the page selects layout parameters and prefetch eligibility.
 */
#pragma once
#include <stdbool.h>
#include "html_text.h"
#include "reader_position.h"
#include "reader_book.h"

#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
/// 切片只持有坐标和资源；历史正文只能从活动布局的有界窗口借用。
/// Own coordinates and resources only; borrow historical bytes from the bounded active layout window.
typedef struct {
    size_t len, count; ///< 历史字节长度与段数 / Historical length and range count
    html_slice_block_t *slice_blocks; ///< 段界与图片标志 / Range bounds and image flags
    char **images; ///< 原书图片路径 / Authored image paths
    size_t image_count; ///< 图片数 / Image count
    html_link_t *links; ///< 内链及引用区间 / Link and marker ranges
    size_t link_count; ///< 内链数 / Link count
    char *strings; ///< 链接目标池 / Link target pool
    size_t strings_len; ///< 目标池长度 / Target pool length
} reader_slice_meta_t;
#endif

typedef struct {
    reader_book_t book; ///< UI 在书源打开后填写，关闭后路径与书名失效。/ UI fills metadata after source open; close invalidates path and book title.
    html_text_t content; ///< 会话独占的章节；仅通过下面的接口替换。/ Session-owned chapter; replace only through this API.
    reader_position_t position; ///< UI 在加载或重排成功后提交；章节交接不隐式修改。/ Committed by the UI after load or reflow succeeds; chapter transfer never changes it implicitly.
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
    bool identity; ///< 原生整章字节与旧坐标恒等 / Whole native chapter uses identical legacy bytes
    bool sliced; ///< 当前内容是切片的局部投影 / Session content is a local slice projection
    uint32_t slice; ///< 续排使用已提交切片号 / Committed slice index used for reflow and rollback
    reader_slice_meta_t slice_meta; ///< 切片的历史坐标与资源 / Historical coordinates and resources for slices
    struct book_slice_history *slice_history; ///< 重放差异或书源复验凭证 / Replay deltas or source revalidation receipt
#endif
    bool layout_owned; ///< 仅布局接口修改；包括失败构建后需要解除的借用。/ Only layout APIs modify this, including borrows left by a failed build.
} reader_session_t;

/// 静态或栈上会话用零初始化；单实例书源同时只允许一个会话拥有。
/// Zero-initialize static or stack sessions; only one may own the singleton source at a time.
/// 已有书源时返回 INVALID_STATE，保持旧会话；不会隐式释放旧章节。
/// An existing source returns INVALID_STATE, preserving its session and chapter.
esp_err_t reader_session_open(reader_session_t *session, const char *path);
/// 当前会话是否拥有书源。/ Whether this session owns the source.
bool reader_session_has_source(const reader_session_t *session);
/// 借用章节视图，不转移所有权；替换或释放后失效。
/// Borrow a chapter view without ownership; replacement or release invalidates it.
const html_text_t *reader_session_content(const reader_session_t *session);
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
/// 判断当前切片是否持有独立验证过的旧坐标。/ Whether this slice owns independent, verified legacy coordinates.
bool reader_session_has_legacy_slice(const reader_session_t *session);
/// 返回可复验的历史字节总数；未建立凭证则返回零。/ Return verifiable historical length, or zero without a committed receipt.
size_t reader_session_replay_bytes(const reader_session_t *session);

/// 验证已提交旧字节区间，只借用指定长度的前缀；归还会话前有效。
/// Validate the committed legacy range and borrow only its requested prefix until session handoff.
const char *reader_session_legacy_window(const void *ctx,uint16_t chapter,uint32_t start,uint32_t end,size_t bytes);
#endif
/// 新布局已成功绑定 next 且旧预绘已交还时，释放旧章并接收 next，随后清空 next。
/// After the new layout binds next and old prefetch returns, free the old chapter, take next and clear next.
/// 不执行解析、排版、加锁或推屏；失败候选章仍由调用方释放，不能传入这里。
/// No parsing, layout, locking or presentation; callers free failed candidates instead of adopting them.
void reader_session_adopt_chapter(reader_session_t *session, html_text_t *next);
/// 预绘已交还且无其他绘制者时，解除本会话的布局借用；不会释放其他会话的布局。
/// After prefetch returns with no other drawing borrower, detach this session's layout, never another session's layout.
void reader_session_release_layout(reader_session_t *session);
/// 预绘已交还且无其他绘制者时，先解除布局借用再释放章节；不关闭书源，可重复调用。
/// After prefetch returns with no other drawing borrower, detach layout before freeing the chapter; retain the source and allow repeated calls.
void reader_session_release_chapter(reader_session_t *session);
/// 以同样的交还前提释放章节并关闭本会话的书源；不会关闭其他会话的书源。
/// With the same handoff preconditions, release the chapter and this session's source, never another session's source.
/// 最后清空本会话的路径与书名；位置和章节缓冲字段沿用原页面的覆盖时机。
/// Finally clear this session's path/title; position and chapter scratch fields retain the page's overwrite timing.
void reader_session_close(reader_session_t *session);
