/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：按块分配、整池释放；大数组可使用独立块且不会舍弃当前常规块。
 * English: Block allocation and bulk release; large arrays get dedicated blocks without abandoning the active regular block.
 * 冻结：只向阅读方 PSRAM 账本申请，分配失败不回退片内内存；先交还借用再清空。
 * Frozen: Use only reader-owned PSRAM ledger allocations, never fall back to internal memory, and return borrows before reset.
 */
#include "re_arena.h"
#include "../services/memory_manager.h"

#include <stdint.h>
#include <string.h>

struct re_arena_block {
    re_arena_block_t *next;
    size_t used, capacity;
    max_align_t data[];
};

enum { SLOT_BYTES=8192, SLOT_COUNT=RE_ARENA_REPLAY_BANK_BYTES/SLOT_BYTES };
_Static_assert(SLOT_COUNT==32 && SLOT_BYTES%_Alignof(max_align_t)==0,"replay bank slots");

bool re_arena_bank_prepare(re_arena_bank_t *bank) {
    if (!bank->base) bank->base=mm_alloc(MM_OWNER_READER,MM_POOL_PSRAM,RE_ARENA_REPLAY_BANK_BYTES,
                                        _Alignof(max_align_t),RE_ARENA_READER_RESERVE);
    return bank->base!=NULL;
}

void re_arena_bank_release(re_arena_bank_t *bank) {
    if (!bank->used && bank->base && mm_free(bank->base)) bank->base=NULL;
}

static uint32_t bank_mask(unsigned first,unsigned count) {
    return (UINT32_MAX>>(SLOT_COUNT-count))<<first;
}

static void *bank_lend(re_arena_bank_t *bank,size_t *preferred,size_t minimum,size_t remaining) {
    if (!bank->base || minimum>RE_ARENA_REPLAY_BANK_BYTES) return NULL;
    const unsigned need=(unsigned)((minimum+SLOT_BYTES-1u)/SLOT_BYTES);
    size_t want=(*preferred+SLOT_BYTES-1u)/SLOT_BYTES;
    if (want>remaining/SLOT_BYTES) want=remaining/SLOT_BYTES;
    if (want>SLOT_COUNT) want=SLOT_COUNT;
    for (unsigned n=(unsigned)want;n>=need;--n) {
        for (unsigned i=0;i+n<=SLOT_COUNT;++i) {
            uint32_t mask=bank_mask(i,n);
            if (bank->used&mask) continue;
            bank->used|=mask;
            *preferred=(size_t)n*SLOT_BYTES;
            return bank->base+(size_t)i*SLOT_BYTES;
        }
    }
    return NULL;
}

static void return_block(const re_arena_t *arena,re_arena_block_t *block) {
    re_arena_bank_t *bank=arena->bank;
    if (!bank) { (void)mm_free(block); return; }
    const unsigned first=(unsigned)(((unsigned char *)block-bank->base)/SLOT_BYTES);
    const unsigned count=(unsigned)((block->capacity+sizeof(*block))/SLOT_BYTES);
    bank->used &= ~bank_mask(first,count);
}

void re_arena_init(re_arena_t *arena, size_t block_bytes, size_t budget, size_t reserve) {
    *arena = (re_arena_t){.budget = budget, .reserve = reserve,
        .block_bytes = block_bytes == RE_ARENA_BLOCK_LARGE ? RE_ARENA_BLOCK_LARGE : RE_ARENA_BLOCK_SMALL};
}

void *re_arena_alloc(re_arena_t *arena, size_t bytes) {
    const size_t align = _Alignof(max_align_t), header = sizeof(re_arena_block_t);
    if (!arena || !arena->block_bytes || !bytes || bytes > SIZE_MAX - header - (align - 1)) return NULL;
    re_arena_block_t *block = arena->current;
    if (block) {
        size_t at = (block->used + align - 1) & ~(align - 1);
        if (at <= block->capacity && bytes <= block->capacity - at) {
            block->used = at + bytes;
            return (unsigned char *)block->data + at;
        }
    }
    size_t minimum = header + bytes;
    size_t remaining = arena->budget - arena->committed;
    if (minimum > remaining) return NULL;
    bool dedicated = minimum > arena->block_bytes;
    size_t block_bytes = dedicated ? minimum : (arena->block_bytes < remaining ? arena->block_bytes : remaining);
    // 普通块可借用较小连续空间；专用块不切分单对象，预算与 PSRAM 保留量仍受账本约束。
    // Regular blocks may use smaller spans; dedicated objects stay contiguous and the ledger still enforces the PSRAM reserve.
    const size_t floor = 8u * 1024u;
    if (minimum < floor) minimum = floor < block_bytes ? floor : block_bytes;
    block = arena->bank ? bank_lend(arena->bank,&block_bytes,minimum,remaining) :
        mm_alloc_reader_block(block_bytes,minimum,align,arena->reserve,&block_bytes);
    if (!block) return NULL;
    block->next = arena->blocks;
    block->used = bytes;
    block->capacity = block_bytes - header;
    arena->blocks = block;
    arena->committed += block_bytes;
    if (!dedicated) arena->current = block;
    return block->data;
}

void *re_arena_calloc(re_arena_t *arena, size_t count, size_t size) {
    if (!size || count > SIZE_MAX / size) return NULL;
    size_t bytes = count * size;
    void *out = re_arena_alloc(arena, bytes);
    if (out) memset(out, 0, bytes);
    return out;
}

re_arena_mark_t re_arena_mark(const re_arena_t *arena) {
    return arena ? (re_arena_mark_t){.owner = arena, .head = arena->blocks, .current = arena->current,
        .committed = arena->committed, .used = arena->current ? arena->current->used : 0} : (re_arena_mark_t){0};
}
void re_arena_rewind(re_arena_t *arena, re_arena_mark_t mark) {
    if (!arena || mark.owner != arena || mark.committed > arena->committed) return;
    re_arena_block_t *at = arena->blocks;
    while (at && at != mark.head) at = at->next;
    if (at != mark.head) return;
    while (arena->blocks != mark.head) {
        re_arena_block_t *b = arena->blocks;
        arena->blocks = b->next;
        return_block(arena,b);
    }
    arena->current = mark.current;
    arena->committed = mark.committed;
    if (arena->current) arena->current->used = mark.used;
}

void re_arena_reset(re_arena_t *arena) {
    if (!arena) return;
    while (arena->blocks) {
        re_arena_block_t *block = arena->blocks;
        arena->blocks = block->next;
        return_block(arena,block);
    }
    arena->current = NULL;
    arena->committed = 0;
}
