/*
 * SPDX-License-Identifier: Apache-2.0
 * 中文：宿主书源测试的字体契约替身，只为让 book_epub.c 编过。
 * English: Font contract shim so book_epub.c compiles in the host book-source test.
 * 冻结：仅供测试，不做任何字体工作。/ Frozen: tests only; no font work happens here.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define TTF_FONT_SLOTS 5

void ttf_font_close_embedded(void);
/// 宿主替身：由各测试模拟装载或拒绝。/ Host shim: each test simulates loading or rejection.
int ttf_font_open_mem(uint8_t* data, size_t len, const char* label);
/// 书源替身不具备分块字库，真实装载由原生图集覆盖。/ No chunk backend here; the native gallery exercises real font loading.
typedef struct ttf_font_chunks ttf_font_chunks_t;
static inline ttf_font_chunks_t *ttf_font_chunks_begin(size_t bytes,size_t reserve) {
    (void)bytes;(void)reserve;return NULL;
}
static inline bool ttf_font_chunks_push(ttf_font_chunks_t *c,const uint8_t *data,size_t bytes) {
    (void)c;(void)data;(void)bytes;return false;
}
static inline int ttf_font_chunks_finish(ttf_font_chunks_t *c,const char *label) {
    (void)c;(void)label;return -1;
}
