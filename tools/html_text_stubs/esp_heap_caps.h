/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：HTML 宿主测试分配器。/ English: Allocator for HTML host tests.
 * 冻结：仅供测试。/ Frozen: Tests only.
 */
#pragma once
#include <stdlib.h>
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
extern int html_test_fail_after;
static inline void* heap_caps_malloc(size_t n, int caps) {
    (void)caps;
    if (html_test_fail_after == 0) return NULL;
    if (html_test_fail_after > 0) html_test_fail_after--;
    return malloc(n);
}
static inline void* heap_caps_realloc(void* p, size_t n, int caps) {
    (void)caps;
    if (html_test_fail_after == 0) return NULL;
    // 小于 -1 时仅拒绝该大小的扩容，保留其他正文分配。/ Values below -1 fail only reallocations of that size.
    if (html_test_fail_after < -1 && n == (size_t)-(long long)html_test_fail_after) return NULL;
    if (html_test_fail_after > 0) html_test_fail_after--;
    return realloc(p, n);
}
