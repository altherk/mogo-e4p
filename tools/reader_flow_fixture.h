#pragma once
#include "../main/book/html_text.h"
#include <assert.h>

/// 只在断言处按需查询稀疏事件，不为测试复制段表。/ Inspect sparse changes on demand without materializing a test paragraph table.
static inline html_flow_change_t fixture_style(const html_text_t *text,size_t index) {
    assert(index<text->count);
    size_t n=0;
    while (n<text->change_count && text->changes[n].first<=index) ++n;
    return n?text->changes[n-1]:(html_flow_change_t){0};
}

/// 以绝对字节验证嵌字首区间。/ Locate a paragraph's first face interval by absolute byte.
static inline size_t fixture_run_first(const html_text_t *text,size_t index) {
    size_t i=0;
    while (i<text->run_count && text->runs[i].offset<text->slice_blocks[index].start) ++i;
    return i;
}

/// 只计算属于该段的字体区间。/ Count only the face intervals belonging to this range.
static inline size_t fixture_run_count(const html_text_t *text,size_t index) {
    size_t first=fixture_run_first(text,index),i=first;
    while (i<text->run_count && text->runs[i].offset<html_span_end(&text->slice_blocks[index])) ++i;
    return i-first;
}

/// 冻结的 64 位宿主旧块首批分配，用于拒绝旧路径回归。/ Frozen first allocation of the retired 64-bit host table, used for negative tests.
#define RETIRED_TABLE_BYTES (32u*56u)
