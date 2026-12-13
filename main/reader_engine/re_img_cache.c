/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：16 张、256 KiB 上限的阅读 PSRAM 小图 LRU。
 * English: Reader-owned PSRAM LRU with sixteen entries and a 256 KiB ceiling.
 */
#include "re_img_cache.h"
#include "re_arena.h"
#include "../services/memory_manager.h"

static uint16_t stride(re_img_key_t k) { return (uint16_t)((k.width+1u)/2u); }
static size_t bytes(re_img_key_t k) { return (size_t)stride(k) * k.height; }
static uint16_t cache_edge(const re_img_cache_t *c) { return c && c->limit_edge ? c->limit_edge : RE_IMG_CACHE_EDGE; }
static size_t cache_bytes(const re_img_cache_t *c) { return c && c->limit_bytes ? c->limit_bytes : RE_IMG_CACHE_BYTES; }
static bool valid(const re_img_cache_t *c, re_img_key_t k) {
    const uint16_t edge = cache_edge(c);
    return k.resource && k.width && k.height && k.width <= edge && k.height <= edge;
}
static bool equal(re_img_key_t a, re_img_key_t b) {
    return a.resource == b.resource && a.variant == b.variant && a.width == b.width && a.height == b.height;
}
static unsigned lookup(const re_img_cache_t *c, re_img_key_t k) {
    for (unsigned i = 0; i < RE_IMG_CACHE_COUNT; ++i) if (c->item[i].data && equal(c->item[i].key, k)) return i;
    return RE_IMG_CACHE_COUNT;
}
static void drop(re_img_cache_t *c, unsigned i) {
    re_img_entry_t *e = &c->item[i];
    if (!e->data) return;
    c->used -= bytes(e->key);
    (void)mm_free(e->data);
    *e = (re_img_entry_t){0};
}
static unsigned oldest(const re_img_cache_t *c) {
    unsigned oldest = RE_IMG_CACHE_COUNT;
    for (unsigned i = 0; i < RE_IMG_CACHE_COUNT; ++i) if (c->item[i].data &&
        (oldest == RE_IMG_CACHE_COUNT || c->item[i].age < c->item[oldest].age)) oldest = i;
    return oldest;
}
static unsigned vacant(const re_img_cache_t *c) {
    for (unsigned i = 0; i < RE_IMG_CACHE_COUNT; ++i) if (!c->item[i].data) return i;
    return RE_IMG_CACHE_COUNT;
}
static uint32_t next_age(re_img_cache_t *c) {
    if (c->counter == UINT32_MAX) {
        // 极端长期复用时重新编号，保持真实的 LRU 顺序。
        // Renumber on wrap without losing relative LRU order.
        unsigned order[RE_IMG_CACHE_COUNT], n = 0;
        for (unsigned i = 0; i < RE_IMG_CACHE_COUNT; ++i) if (c->item[i].data) {
            unsigned j = n++;
            while (j && c->item[order[j-1]].age > c->item[i].age) { order[j] = order[j-1]; --j; }
            order[j] = i;
        }
        for (unsigned j = 0; j < n; ++j) c->item[order[j]].age = j+1;
        c->counter = n;
    }
    return ++c->counter;
}
void re_img_cache_reset(re_img_cache_t *c) {
    if (!c) return;
    for (unsigned i = 0; i < RE_IMG_CACHE_COUNT; ++i) drop(c,i);
    c->counter = 0;
}
bool re_img_cache_find(const re_img_cache_t *c, re_img_key_t k, re_img_view_t *view) {
    if (!c || !view || !valid(c, k)) return false;
    unsigned i = lookup(c,k);
    if (i == RE_IMG_CACHE_COUNT) return false;
    *view = (re_img_view_t){.data = c->item[i].data, .width = k.width, .height = k.height, .stride = stride(k)};
    return true;
}
esp_err_t re_img_cache_prepare(re_img_cache_t *c, re_img_key_t k, re_img_small_load_fn load, void *ctx) {
    if (!c || !load || !valid(c, k)) return ESP_ERR_INVALID_ARG;
    unsigned i = lookup(c,k);
    if (i != RE_IMG_CACHE_COUNT) { c->item[i].age = next_age(c); return ESP_OK; }
    size_t n = bytes(k);
    size_t limit = cache_bytes(c);
    if (n > limit) return ESP_ERR_INVALID_SIZE;
    while (c->used > limit - n) drop(c, oldest(c));
    i = vacant(c);
    if (i == RE_IMG_CACHE_COUNT) { i = oldest(c); drop(c,i); }
    uint8_t *data = mm_alloc(MM_OWNER_READER, MM_POOL_PSRAM, n, _Alignof(max_align_t),
                             c->reserve ? c->reserve : RE_ARENA_READER_RESERVE);
    if (!data) return ESP_ERR_NO_MEM;
    esp_err_t err = load(ctx, k, data, n, stride(k));
    if (err != ESP_OK) { (void)mm_free(data); return err; }
    uint32_t age = next_age(c);
    c->item[i] = (re_img_entry_t){.key = k, .data = data, .age = age}; c->used += n;
    return ESP_OK;
}
