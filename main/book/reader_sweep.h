/* SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：划线模式的无绘图状态机：持有章节字节区间，可跨页累积，抬手后扩到句/段边界。
 * English: Draw-free state machine for sweep highlighting: holds a chapter byte range,
 * accumulates across pages, and expands to sentence/paragraph boundaries on release. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    bool active;      ///< 划线模式已激活（绑定「划线模式」的按键触发）/ Sweep mode armed by the Highlight binding
    bool dragging;    ///< 正在滑动划线 / A sweep stroke is in progress
    uint16_t chapter; ///< 划线所属章节 / Owning chapter of the range
    uint32_t start;   ///< 区间起点（含，章节字节偏移）/ Range start (inclusive chapter byte offset)
    uint32_t end;     ///< 区间终点（不含，章节字节偏移）/ Range end (exclusive chapter byte offset)
    uint32_t anchor_start; ///< 起笔字格区间 / Pressed glyph span
    uint32_t anchor_end;
} reader_sweep_t;

void reader_sweep_reset(reader_sweep_t *s);
/// 切换划线模式：进入/退出。返回切换后的激活态。/ Toggle sweep mode; returns the new armed state.
bool reader_sweep_toggle(reader_sweep_t *s);
/// 开始一次划线，起笔字格区间为 [start,end)。/ Begin a stroke anchored on the glyph span [start,end).
void reader_sweep_begin(reader_sweep_t *s, uint16_t chapter, uint32_t start, uint32_t end);
/// 更新当前落点字格区间 [start,end)（跟手）；跨页但同章时继续累积，跨章忽略。
/// Update the moving glyph span [start,end); same-chapter cross-page keeps accumulating, other chapters are ignored.
void reader_sweep_update(reader_sweep_t *s, uint16_t chapter, uint32_t start, uint32_t end);
/// 抬手结束划线。/ End the current stroke.
void reader_sweep_end(reader_sweep_t *s);
/// 取出扩到句/段边界后的区间；paragraph=true 扩到整段，否则扩到整句。
/// Resolve the range expanded to sentence/paragraph boundaries for highlighting.
bool reader_sweep_resolved(const reader_sweep_t *s, const char *text, size_t len, bool paragraph,
                           uint32_t *out_start, uint32_t *out_end);
