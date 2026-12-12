/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：阅读引擎有界 PSRAM Arena，生命周期由调用方持有。
 * English: Bounded reader-engine PSRAM arena with caller-owned lifetime.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RE_ARENA_BLOCK_SMALL (32u * 1024u)
#define RE_ARENA_BLOCK_LARGE (64u * 1024u)
#define RE_ARENA_CHAPTER_BUDGET (4u * 1024u * 1024u)
#define RE_ARENA_READER_RESERVE (768u * 1024u)
// 仅已验证旧字节投影可在普通准入失败后进入限额重放；不使用片内 RAM。
// Only verified byte projections may enter bounded replay after normal admission fails; no internal heap.
#define RE_ARENA_REPLAY_RESERVE (512u * 1024u)
#define RE_ARENA_REPLAY_CHAPTER_BUDGET (192u * 1024u)
#define RE_ARENA_REPLAY_PAGE_BUDGET (96u * 1024u)

#define RE_ARENA_REPLAY_BANK_BYTES (256u * 1024u)

typedef struct {
    unsigned char *base; ///< 单笔阅读方 PSRAM 分配 / Single reader-owned PSRAM allocation
    uint32_t used; ///< 已借出的 8 KiB 槽 / Borrowed 8 KiB slots
} re_arena_bank_t;
/// 健康时登记储备；归还须晚于全部 Arena 借用。/ Admit while healthy; release after all arena loans return.
bool re_arena_bank_prepare(re_arena_bank_t *bank);
void re_arena_bank_release(re_arena_bank_t *bank);

typedef struct re_arena_block re_arena_block_t;
typedef struct {
    re_arena_block_t *blocks; ///< 块链及其所有权 / Owned block chain
    re_arena_block_t *current; ///< 当前常规块 / Active regular block
    size_t committed; ///< 已准入字节（含块头） / Admitted bytes including headers
    size_t budget; ///< 已准入的硬上限 / Hard limit on admission
    size_t block_bytes; ///< 首选常规块大小 / Preferred regular block size
    size_t reserve; ///< 内存管理器保留量 / Memory-manager reserve
    re_arena_bank_t *bank; ///< 可选已登记储备；只在空 Arena 上绑定 / Optional admitted bank; attach before allocating
} re_arena_t;

/// 初始化空 Arena。block_bytes 为 32 或 64 KiB，其他值使用 32 KiB。不重新初始化活跃对象。
/// Initialize an empty arena. Use 32 or 64 KiB blocks; other values select 32 KiB. Do not reinitialize a live arena.
void re_arena_init(re_arena_t *arena, size_t block_bytes, size_t budget, size_t reserve);
/// 分配支持 max_align_t 的非零空间；地址在 reset 前稳定，失败不消耗 Arena 配额。
/// Allocate nonzero max_align_t-aligned storage with a stable address until reset; failure consumes no arena quota.
void *re_arena_alloc(re_arena_t *arena, size_t bytes);
/// 清零数组；拒绝乘法溢出。/ Allocate a zeroed array, rejecting multiplication overflow.
void *re_arena_calloc(re_arena_t *arena, size_t count, size_t size);
typedef struct {
    const re_arena_t *owner; ///< 标记绑定的 Arena / Arena this mark belongs to
    re_arena_block_t *head, *current; ///< 标记时的块链和常规块 / Block chain and regular block at mark time
    size_t committed, used; ///< 已准入及常规块已用量 / Committed bytes and regular-block cursor
} re_arena_mark_t;
/// 记录未发布的数据边界；rewind 使该标记之后的所有借用失效，失效标记不可复用。
/// Mark a private allocation boundary. Rewind invalidates post-mark borrows and marks; do not publish them first.
re_arena_mark_t re_arena_mark(const re_arena_t *arena);
void re_arena_rewind(re_arena_t *arena, re_arena_mark_t mark);

/// 归还所有块，保留配额；调用方须先收回全部借用。/ Free all blocks, keeping policy; all borrows must have returned.
void re_arena_reset(re_arena_t *arena);
