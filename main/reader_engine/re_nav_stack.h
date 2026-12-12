/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：同一本书的有界跳转历史；不持有 DOM 或文件句柄。
 * English: Bounded in-book jump history; no DOM borrows or file handles.
 */
#pragma once
#include "re_xpointer.h"

#define RE_NAV_HISTORY 16u
typedef struct {
    re_xpointer_t positions[RE_NAV_HISTORY]; ///< 最旧记录先被挤出 / Oldest entries are evicted first
    uint8_t next, count; ///< 环索引及有效条数 / Ring cursor and live count
} re_nav_stack_t;

/// 开/关书或换卡时清空；顶项相同的连续跳转不重复占位。
/// Clear on book or media changes. Identical consecutive origins occupy one slot.
void re_nav_clear(re_nav_stack_t *history);
bool re_nav_push(re_nav_stack_t *history, const re_xpointer_t *origin);
/// 先读顶项，跳转成功后才消费；落点加载失败仍保留返回入口。
/// Peek first, and consume only after landing successfully; keep the origin on a failed load.
bool re_nav_peek(const re_nav_stack_t *history, re_xpointer_t *origin);
bool re_nav_consume(re_nav_stack_t *history, const re_xpointer_t *origin);
