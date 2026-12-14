/*
 * 中文：阅读会话对单实例排版引擎的串行访问；不修改分页算法和页面参数。
 * English: Session-owned serial access to the singleton layout engine; no pagination or page-policy changes.
 */
#pragma once
#include "reader_session.h"
#include "../reader_engine/re_footnote.h"
#include "epdiy.h"
#include "../reader_engine/re_xpointer_wire.h"

/// 预绘已交还且持有绘制锁时，为拥有书源的会话构建候选章或当前章布局。
/// After prefetch returns under the draw lock, build a candidate or current chapter for the source owner.
/// 借用正文、段界、样式变化、字体区间及内链；失败清空布局，调用方负责回滚。
/// Borrow chapter text, ranges, style changes, face intervals and links; failure clears layout as before and the caller rolls back.
/// 成功候选通过 adopt_chapter 接收；失败候选仍由调用方释放，恢复完成前不可绘制。
/// Transfer successful candidates with adopt_chapter; callers free failed candidates and must restore before drawing.
bool reader_session_build_layout(reader_session_t *session, const html_text_t *chapter,
                                 EpdRect rect, int px);

#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
struct re_doc;
/// 载入和重排共用同一套纯文本题头设置。/ Use the same plain-text heading settings for load and reflow.
bool reader_session_build_plain(const struct re_doc *doc,size_t fragment,const html_text_t *chapter,
                                EpdRect rect,int px,size_t offset,bool last,size_t *page);
/// 仅在当前会话持有书源时借用文档。/ Borrow the document only while this session owns the source.
const struct re_doc *reader_session_document(const reader_session_t *session);
/// 从兼容命中索引借用一条角标，不向弹层暴露旧正文。/ Borrow one marker by compatibility hit index without exposing the old chapter to note UI.
bool reader_session_note_marker(const reader_session_t *session,int link,re_note_marker_t *out);
/// 指定已推屏的旧字节范围，内部只借用摘句窗口。/ Observe the presented legacy range via bounded excerpt windows only.
void reader_session_observe_legacy_excerpt(const reader_session_t *session,uint32_t start,uint32_t end,bool forward);
/// 统一书源的候选载入；候选章号不从旧会话位置推断。/ Build the document candidate using its explicit fragment, not the previous position.
bool reader_session_build_layout_at(reader_session_t *session, const html_text_t *chapter,
                                    size_t fragment, EpdRect rect, int px);
/// 同步准备整章候选布局，不改变活动切片、旧坐标凭证或已提交位置。
/// Prepare a flat candidate synchronously without changing the active slice, history receipt or committed position.
bool reader_session_build_flat_candidate(reader_session_t *session, const html_text_t *chapter,
                                         size_t fragment, EpdRect rect, int px);
/// 候选目标页成功物化后再退役切片状态。/ Retire old slice state only after preparing the candidate destination.
void reader_session_finish_flat_layout(reader_session_t *session);
/// 保持原片和旧坐标凭证，在发布前准备片内目标；失败保持原布局。/ Reflow within the active slice, retaining its history receipt and leaving the old layout on failure.
bool reader_session_reflow_slice(reader_session_t *session,EpdRect rect,int px,size_t offset,size_t *page);
/// 成功消耗候选并释放其整章字节，失败保留候选、原借用和布局。
/// Consume the candidate and free its full text on success. Preserve it, active borrows and layout on failure.
esp_err_t reader_session_load_slice(reader_session_t *session,size_t fragment,uint32_t slice,const re_xpointer_t *target,
    size_t old_target,html_text_t *shadow,EpdRect rect,int px,size_t *page);
#endif
