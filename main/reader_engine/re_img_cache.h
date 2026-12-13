/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：阅读小图的有界 4bpp 缓存；绘制阶段只读。
 * English: Bounded 4bpp reader art cache; painting only borrows immutable pixels.
 */
#pragma once
#include <stdbool.h>

#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#define RE_IMG_CACHE_COUNT 16u
#define RE_IMG_CACHE_BYTES (256u * 1024u)
#define RE_IMG_CACHE_EDGE 256u

typedef struct {
    uint64_t resource; ///< 适配器已规范化的书内资源键，0 无效 / Canonical in-book resource key; zero is invalid
    uint16_t width, height; ///< 已缩放像素尺寸 / Scaled pixel dimensions
    uint32_t variant; ///< 裁剪/抖动等影响像素的变体 / Pixel-affecting crop/dither variant
} re_img_key_t;
typedef struct {
    const uint8_t *data; ///< 借用 4bpp，低半字节为左像素；每行独立边界 / Borrowed 4bpp, low nibble left, independently padded rows
    uint16_t width, height, stride; ///< 尺寸与行步长 / Dimensions and row stride in bytes
} re_img_view_t;
typedef struct { re_img_key_t key; uint8_t *data; uint32_t age; } re_img_entry_t;
typedef struct {
    re_img_entry_t item[RE_IMG_CACHE_COUNT]; ///< 缓存持有的像素块 / Owned cache allocations
    uint32_t counter; ///< LRU 时序 / LRU sequence
    size_t used, reserve; ///< 阅读 PSRAM 使用与保留 / Reader PSRAM usage and reserve
    size_t limit_bytes; ///< 可选容量上限，0 表示沿用 RE_IMG_CACHE_BYTES / Optional byte ceiling; 0 uses RE_IMG_CACHE_BYTES
    uint16_t limit_edge; ///< 可选单边上限，0 表示沿用 RE_IMG_CACHE_EDGE / Optional edge ceiling; 0 uses RE_IMG_CACHE_EDGE
} re_img_cache_t;
typedef esp_err_t (*re_img_small_load_fn)(void *ctx, re_img_key_t key, uint8_t *dest, size_t bytes, uint16_t stride);

/// 首次清零；关书、失卡或资源身份变更时清空。/ Zero before first use; clear on book close, media loss or asset identity change.
void re_img_cache_reset(re_img_cache_t *cache);
/// 只查，不触发解码、分配或 LRU 写入；借用持续到下一次准备/清空。/ Read-only lookup; no decode, allocation or LRU write. Valid until mutation or reset.
bool re_img_cache_find(const re_img_cache_t *cache, re_img_key_t key, re_img_view_t *out);
/// 非绘制阶段调用。命中更新 LRU，不重复解码；失败不发布像素。
/// Prepare outside painting. Hits are promoted without decoding, and failed loads do not publish pixels.
esp_err_t re_img_cache_prepare(re_img_cache_t *cache, re_img_key_t key, re_img_small_load_fn load, void *ctx);
