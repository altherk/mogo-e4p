/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：从阅读页移出的正文插图位图管理，不负责布局提交、预绘交还或推屏。
 * English: Reader illustration bitmaps extracted from the page; layout commits, prefetch handoff,
 * and screen presentation remain with the caller.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/// 只借用当前版面代次的页位图；不可跨准备或释放持有。 / Borrow the current generation's bitmap only until prepare or release.
typedef struct {
    const uint8_t *gray; ///< 灰阶像素或原生 4 bpp 数据。 / Grayscale pixels or native packed 4 bpp data.
    int width, height; ///< 针对槽缩放后的尺寸。 / Dimensions after fitting the slot.
    bool comic; ///< 全页漫画。 / Full-page comic.
} reader_art_bitmap_t;

/// 获取版面槽，含未知尺寸的回退整页槽。 / Read layout slots, including an unknown-size fallback page.
int reader_image_slots(size_t page);
/// 读取单个槽的位置与大小。 / Read one slot's position and size.
bool reader_art_slot(size_t page,int slot,int *index,int *y,int *width,int *height);
/// 查询活跃页和布局代次。 / Check active page and layout generation.
bool reader_art_matches(size_t page);
/// 获取当前页槽的只读位图。 / Borrow a read-only active-page bitmap.
const reader_art_bitmap_t *reader_art_bitmap(size_t page,int slot);
/// 查询是否已分配页位图表（不要求有解码成功的槽）。 / Check allocation of the page table, not successful decoding.
bool reader_art_has_buffers(void);
/// 查询首槽是否绘有全页漫画。 / Check whether the first slot holds a full-page comic.
bool reader_art_first_comic(void);
/// 统计页位图和预绘小图缓存；不含脚注位图。 / Count page and small-art cache bytes, excluding footnote art.
size_t reader_art_memory_bytes(size_t (*owned)(const void *));
/// 准备可见页；调用者已交还预绘借用并提供非空失效回调。 / Prepare visible art after the caller's prefetch handoff; invalidate must be non-null.
void reader_art_prepare(size_t chapter,size_t page,char *const *paths,size_t path_count,
                        bool hidden,void (*invalidate)(void));
/// 释放页位图，保留同书小图缓存。 / Release page bitmaps but keep the book's small-art cache.
void reader_art_release(void);
/// 关书或失卡时释放页位图与缓存。 / Release both page and cache on book close or media loss.
void reader_art_clear(void);

#ifdef ESP_PLATFORM
#include "../reader_engine/re_img_cache.h"
/// 只读借用小图缓存，不更新 LRU。 / Borrow cached small art without touching LRU order.
bool reader_art_cached(size_t chapter,size_t page,unsigned index,re_img_view_t *out);
/// 查询预绘是否可完全复用小图。 / Check whether prefetch can supply all art from the cache.
bool reader_art_cached_ready(size_t chapter,size_t page);
/// 为原生绘制只读借用页位图或缓存。 / Borrow page or cache pixels for native paint.
const uint8_t *reader_art_native_pixels(size_t chapter,size_t page,unsigned slot,uint16_t *w,uint16_t *h);
/// 在页面准备阶段解码原生 4 bpp 位图（也供富脚注）。 / Decode native 4 bpp pixels during page preparation (also used by rich notes).
esp_err_t reader_art_decode_at(size_t chapter,const char *path,re_img_key_t key,uint8_t *dest,size_t size,uint16_t stride);
/// 在空闲阶段可取消地预解码一张插图进 4 bpp 缓存；已命中时直接返回 ESP_OK。
/// Cancellably pre-decode one illustration into the 4 bpp cache during idle; returns ESP_OK immediately on hit.
esp_err_t reader_art_predecode_cached(size_t chapter,const char *path,int width,int height,
                                      bool (*cancelled)(void *),void *ctx);
#endif
