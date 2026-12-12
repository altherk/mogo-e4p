/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：XPointer 的结构定位协议内部共用的 ULEB128 读取。
 * English: XPointer private ULEB128 path reader.
 */
#pragma once
#include "re_xpointer_wire.h"

static inline bool re_xp_read_index(const uint8_t *s, size_t n, size_t *at, uint32_t *index) {
    uint32_t v = 0;
    for (unsigned shift = 0; shift <= 28 && *at < n; shift += 7) {
        uint8_t b = s[(*at)++];
        if (shift == 28 && b > 15u) return false;
        v |= (uint32_t)(b & 127u) << shift;
        if (!(b & 128u)) {
            if (!v || (shift && !b)) return false;
            *index = v;
            return true;
        }
    }
    return false;
}
