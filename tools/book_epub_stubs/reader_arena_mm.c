/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：宿主 EPUB 夹具的内存管理器替身；不编入固件。
 * English: Memory-manager shim for host EPUB fixtures; never linked into firmware.
 */
#include "../../main/services/memory_manager.h"
#include <assert.h>
#include <stdlib.h>

void *mm_alloc(mm_owner_t owner, mm_pool_t pool, size_t bytes, size_t alignment, size_t reserve_bytes) {
    assert(owner == MM_OWNER_READER && pool == MM_POOL_PSRAM && alignment == _Alignof(max_align_t));
    (void)reserve_bytes;
    return malloc(bytes);
}

void *mm_alloc_reader_block(size_t preferred,size_t minimum,size_t align,size_t reserve,size_t *actual) {
    assert(minimum<=preferred);
    void *p=mm_alloc(MM_OWNER_READER,MM_POOL_PSRAM,preferred,align,reserve);
    if (p) *actual=preferred;
    return p;
}

bool mm_free(void *ptr) {
    free(ptr);
    return true;
}
