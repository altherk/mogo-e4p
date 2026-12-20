/* SPDX-License-Identifier: GPL-3.0-only */
#include "reader_sweep.h"
#include "reader_selection.h"
#include <string.h>

void reader_sweep_reset(reader_sweep_t *s) {
    if (s) memset(s, 0, sizeof(*s));
}

bool reader_sweep_toggle(reader_sweep_t *s) {
    if (!s) return false;
    s->active = !s->active;
    s->dragging = false;
    return s->active;
}

void reader_sweep_begin(reader_sweep_t *s, uint16_t chapter, uint32_t start, uint32_t end) {
    if (!s || !s->active || end <= start) return;
    s->dragging = true;
    s->chapter = chapter;
    s->anchor_start = start;
    s->anchor_end = end;
    s->start = start;
    s->end = end;
}

void reader_sweep_update(reader_sweep_t *s, uint16_t chapter, uint32_t start, uint32_t end) {
    if (!s || !s->dragging || end <= start) return;
    // 只在同章内累积：章节字节偏移在不同章节不连续，跨章时忽略新章的坐标，
    // 保留起点章的区间，避免生成跨章的错误 range。
    // Accumulate only within the same chapter; chapter byte offsets are not continuous across chapters.
    if (chapter != s->chapter) return;
    // 落点在起笔字格之前则反向选取，在之后则正向选取，重叠时取并集。
    // The focus before the anchor selects backwards, after it forwards, and overlap takes the union.
    if (end <= s->anchor_start) {
        s->start = start;
        s->end = s->anchor_end;
    } else if (start >= s->anchor_end) {
        s->start = s->anchor_start;
        s->end = end;
    } else {
        s->start = start < s->anchor_start ? start : s->anchor_start;
        s->end = end > s->anchor_end ? end : s->anchor_end;
    }
}

void reader_sweep_end(reader_sweep_t *s) {
    if (s) s->dragging = false;
}

bool reader_sweep_resolved(const reader_sweep_t *s, const char *text, size_t len, bool paragraph,
                           uint32_t *out_start, uint32_t *out_end) {
    if (!s || !text || !out_start || !out_end || s->end <= s->start) return false;
    uint32_t lo = s->start, hi = s->end;
    if (hi > len) hi = (uint32_t)len;
    if (lo >= hi) return false;
    if (reader_selection_expand_clause(text, len, lo, hi, paragraph, out_start, out_end))
        return true;
    // 扩句失败（例如区间只有空白/断行）：退化为去掉首尾空白的原始区间。
    // Expansion failed (e.g. whitespace only): fall back to the raw range trimmed of edge whitespace.
    while (lo < hi && (unsigned int)(unsigned char)text[lo] <= 0x20) ++lo;
    while (hi > lo && (unsigned int)(unsigned char)text[hi - 1] <= 0x20) --hi;
    *out_start = lo;
    *out_end = hi;
    return hi > lo;
}
