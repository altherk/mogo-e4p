/* SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：主机堆平台接口替身。/ English: Host heap platform shim.
 * 冻结：仅用于测试。/ Frozen: Tests only.
 */
#pragma once
#include <stdlib.h>
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
#ifdef BOOK_PALM_MARKUP_ALLOC_TEST
extern size_t book_palm_test_heap_calls, book_palm_test_heap_fail_at, book_palm_test_heap_max;
static inline int book_palm_test_heap_allowed(size_t size) {
    return book_palm_test_heap_calls++ < book_palm_test_heap_fail_at && size <= book_palm_test_heap_max;
}
#else
static inline int book_palm_test_heap_allowed(size_t size) { (void)size; return 1; }
#endif
static inline void *heap_caps_malloc(size_t n, int caps) { (void)caps; return book_palm_test_heap_allowed(n) ? malloc(n) : NULL; }
static inline void *heap_caps_calloc(size_t n, size_t s, int caps) { (void)caps; return book_palm_test_heap_allowed(n * s) ? calloc(n,s) : NULL; }
static inline void *heap_caps_realloc(void *p, size_t n, int caps) { (void)caps; return book_palm_test_heap_allowed(n) ? realloc(p,n) : NULL; }
static inline void heap_caps_free(void *p) { free(p); }
/// 主机上没有 PSRAM 预算这回事：报一个宽裕的固定值，好让“剩余空间够不够”的判断照常走。
/// There is no PSRAM budget on the host: report a comfortable constant so the "is there room
/// left" checks still take their normal path.
#ifdef MOGO_EPUB_TEST_HEAP_BUDGET
extern size_t book_epub_test_free_bytes;
extern size_t book_epub_test_largest;
static inline size_t heap_caps_get_free_size(int caps) { (void)caps; return book_epub_test_free_bytes; }
static inline size_t heap_caps_get_largest_free_block(int caps) { (void)caps; return book_epub_test_largest; }
#else
static inline size_t heap_caps_get_free_size(int caps) { (void)caps; return (size_t)16 * 1024 * 1024; }
static inline size_t heap_caps_get_largest_free_block(int caps) { (void)caps; return (size_t)16 * 1024 * 1024; }
#endif
