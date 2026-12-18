/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：从阅读页移出的正文插图位图管理，不负责布局提交、预绘交还或推屏。
 * English: Reader illustration bitmaps extracted from the page; layout commits, prefetch handoff,
 * and screen presentation remain with the caller.
 */
#include "reader_art.h"
#include "book_layout.h"
#include "book_source.h"
#include "image_decode.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#ifdef ESP_PLATFORM
#include "ui_image_dither.h"
#endif
#include <stdlib.h>
#include <string.h>

static const char *TAG = "book";

// PR #7 的当前页图片集合：只保留显示页的灰阶，不限制为八张。
// PR #7's current-page image set retains visible grayscale only, without an eight-image limit.
static reader_art_bitmap_t *s_page_images;
static int s_page_image_count;
static size_t s_page_images_for = SIZE_MAX;
static uint32_t s_page_images_generation;
#ifdef ESP_PLATFORM
#define READER_ART_CACHE_BYTES (1024u * 1024u)
#define READER_ART_CACHE_EDGE 1216u
static re_img_cache_t s_inline_image_cache = {
    .limit_bytes = READER_ART_CACHE_BYTES,
    .limit_edge = READER_ART_CACHE_EDGE,
};
#endif

// PR9 未知尺寸整页图没有混排槽；在调用侧适配原有位图缓存。/ PR9's unknown-size page has no inline slot; adapt the bitmap cache here.
int reader_image_slots(size_t page) {
    int count = book_layout_page_image_count(page);
    return count ? count : book_layout_page_image(page) >= 0 ? 1 : 0;
}
bool reader_art_slot(size_t page, int slot, int *index, int *y, int *width, int *height) {
    if (book_layout_page_image_count(page))
        return book_layout_page_image_at(page, slot, index, y, width, height);
    int image = book_layout_page_image(page);
    if (slot != 0 || image < 0) return false;
    // 未知尺寸的整页图同样通栏，不能拿正文栏宽当上限。
    // An unknown-size whole-page image bleeds as well, so the body column is not its ceiling.
    EpdRect band = book_layout_image_rect();
    if (index) *index = image;
    if (y) *y = 0;
    if (width) *width = band.width;
    if (height) *height = band.height;
    return true;
}

bool reader_art_matches(size_t page) {
    return s_page_images_for == page && s_page_images_generation == book_layout_generation();
}

const reader_art_bitmap_t *reader_art_bitmap(size_t page,int slot) {
    return reader_art_matches(page) && slot >= 0 && slot < s_page_image_count
        ? &s_page_images[slot] : NULL;
}

bool reader_art_has_buffers(void) {
    return s_page_images != NULL;
}

bool reader_art_first_comic(void) {
    return s_page_image_count > 0 && s_page_images[0].comic;
}

size_t reader_art_memory_bytes(size_t (*owned)(const void *)) {
    size_t bytes = owned(s_page_images);
    for (int i = 0; i < s_page_image_count; ++i) bytes += owned(s_page_images[i].gray);
#ifdef ESP_PLATFORM
    bytes += s_inline_image_cache.used;
#endif
    return bytes;
}

void reader_art_clear(void) {
    reader_art_release();
#ifdef ESP_PLATFORM
    re_img_cache_reset(&s_inline_image_cache);
#endif
}

// 通栏之后一页位图更大：装不下就按最大空闲块等比缩一档——图小一圈也胜过整页消失。
// A full-bleed page bitmap is larger: when it does not fit, step the aspect-preserving size down
// into the largest free block. A slightly smaller illustration still beats a missing one.
static uint8_t *alloc_page_bitmap(int *width, int *height, size_t *pixels) {
    uint8_t *gray = heap_caps_malloc(*pixels, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (gray) return gray;
    size_t room = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (room == 0) return NULL;
    for (int guard = 0; guard < 24 && *pixels > room; ++guard) {
        *width = *width > 1 ? *width * 7 / 8 : 1;
        *height = *height > 1 ? *height * 7 / 8 : 1;
        *pixels = (size_t)*width * (size_t)*height;
    }
    if (*pixels > room) return NULL;
    gray = heap_caps_malloc(*pixels, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (gray)
        ESP_LOGW(TAG, "inline illustration shrunk to %dx%d, free block %u KB",
                 *width, *height, (unsigned)(room / 1024));
    return gray;
}
void reader_art_release(void) {
    for (int i = 0; i < s_page_image_count; ++i) free((void *)s_page_images[i].gray);
    free(s_page_images); s_page_images = NULL; s_page_image_count = 0;
    s_page_images_for = SIZE_MAX;
}

#ifdef ESP_PLATFORM
static uint64_t reader_native_image_key(const char *path,size_t chapter);

bool reader_art_cached(size_t chapter,size_t page,unsigned index,re_img_view_t *out) {
    int w=0,h=0;
    const char *path=book_layout_native_image_path(page,index);
    if (!path || !reader_art_slot(page,(int)index,NULL,NULL,&w,&h) || w<=0 || h<=0 ||
        w>(int)READER_ART_CACHE_EDGE || h>(int)READER_ART_CACHE_EDGE) return false;
    re_img_key_t key={.resource=reader_native_image_key(path,chapter),
        .width=(uint16_t)w,.height=(uint16_t)h};
    return re_img_cache_find(&s_inline_image_cache,key,out);
}
bool reader_art_cached_ready(size_t chapter,size_t page) {
    const int slots=reader_image_slots(page);
    if (slots && !book_layout_native_images(page)) return false;
    re_img_view_t view;
    for (int i=0;i<slots;++i) if (!reader_art_cached(chapter,page,(unsigned)i,&view)) return false;
    return true;
}
// 同步绘制借当前页；预绘可只读借 LRU，解码和回收只在 worker 交还后执行。
// A foreground paint borrows its page; prefetch may read the LRU. Decode or evict only after worker handoff.
const uint8_t *reader_art_native_pixels(size_t chapter,size_t page,unsigned slot,uint16_t *w,uint16_t *h) {
    const reader_art_bitmap_t *image=reader_art_bitmap(page,(int)slot);
    if (image && image->comic) return NULL;
    if (image && image->gray) {
        *w=(uint16_t)image->width; *h=(uint16_t)image->height;
        return image->gray;
    }
    re_img_view_t view;
    if (!reader_art_cached(chapter,page,slot,&view)) return NULL;
    *w=view.width; *h=view.height;
    return view.data;
}

static esp_err_t reader_art_decode_impl(size_t chapter,const char *path,re_img_key_t key,uint8_t *dest,size_t size,
                                        uint16_t stride,bool (*cancelled)(void *),void *cancel_ctx) {
    if (size!=(size_t)stride*key.height || stride!=(key.width+1u)/2u) return ESP_ERR_INVALID_ARG;
    if (cancelled && cancelled(cancel_ctx)) return ESP_ERR_NOT_FINISHED;
    uint8_t *encoded=NULL;
    size_t encoded_size=0;
    bool png=false;
    esp_err_t err=book_chapter_image(chapter,path,&encoded,&encoded_size,&png);
    if (err!=ESP_OK) { free(encoded); return err; }
    if (cancelled && cancelled(cancel_ctx)) { free(encoded); return ESP_ERR_NOT_FINISHED; }
    size_t pixels=(size_t)key.width*key.height;
    uint8_t *gray=heap_caps_malloc(pixels,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if (!gray) { free(encoded); return ESP_ERR_NO_MEM; }
    bool ok=book_image_grayscale_cancel(encoded,encoded_size,png,key.width,key.height,gray,cancelled,cancel_ctx);
    free(encoded);
    if (!ok && cancelled && cancelled(cancel_ctx)) { free(gray); return ESP_ERR_NOT_FINISHED; }
    if (ok) for (unsigned y=0;y<key.height;++y) {
        if (cancelled && (y & 31u) == 0 && cancelled(cancel_ctx)) { free(gray); return ESP_ERR_NOT_FINISHED; }
        const uint8_t *row=gray+(size_t)y*key.width;
        uint8_t *packed=dest+(size_t)y*stride;
        for (unsigned x=0;x<key.width;x+=2) {
            uint8_t low=ui_image_dither_gray(row[x],(int)x,(int)y)>>4;
            uint8_t high=x+1u<key.width?ui_image_dither_gray(row[x+1],(int)x+1,(int)y)>>4:15u;
            packed[x/2u]=(uint8_t)(low|(high<<4));
        }
    }
    free(gray);
    return ok?ESP_OK:ESP_FAIL;
}

esp_err_t reader_art_decode_at(size_t chapter,const char *path,re_img_key_t key,uint8_t *dest,size_t size,uint16_t stride) {
    return reader_art_decode_impl(chapter,path,key,dest,size,stride,NULL,NULL);
}

typedef struct { size_t chapter; const char *path; bool (*cancelled)(void *); void *cancel_ctx; } art_decode_t;

static esp_err_t reader_native_image_decode(void *ctx,re_img_key_t key,uint8_t *dest,size_t size,uint16_t stride) {
    const art_decode_t *request=ctx;
    return reader_art_decode_impl(request->chapter,request->path,key,dest,size,stride,request->cancelled,request->cancel_ctx);
}

static uint64_t reader_native_image_key(const char *path,size_t chapter) {
    // 优先使用同包跨章规范化的书内资源键；缺失时回退为章内路径哈希，关书或失卡时清空。
    // Prefer canonical cross-chapter in-book asset keys; fall back to chapter-relative hash. Cleared on close or media loss.
    const uint64_t canonical=book_chapter_image_key(chapter,path);
    if (canonical) return canonical;
    uint64_t hash=UINT64_C(14695981039346656037)^(uint64_t)chapter;
    for (const unsigned char *at=(const unsigned char *)path;*at;++at)
        hash=(hash^*at)*UINT64_C(1099511628211);
    return hash?hash:1;
}

esp_err_t reader_art_predecode_cached(size_t chapter,const char *path,int width,int height,
                                      bool (*cancelled)(void *),void *ctx) {
    if (!path || width<=0 || height<=0 || width>(int)READER_ART_CACHE_EDGE || height>(int)READER_ART_CACHE_EDGE)
        return ESP_ERR_INVALID_ARG;
    const uint16_t stride=(uint16_t)((width+1)/2);
    const size_t bytes=(size_t)stride*(size_t)height;
    if (bytes>READER_ART_CACHE_BYTES) return ESP_ERR_INVALID_SIZE;
    re_img_key_t key={.resource=reader_native_image_key(path,chapter),
        .width=(uint16_t)width,.height=(uint16_t)height};
    re_img_view_t existing;
    if (re_img_cache_find(&s_inline_image_cache,key,&existing)) return ESP_OK;
    if (heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)<3u*1024u*1024u) return ESP_ERR_NO_MEM;
    art_decode_t request={chapter,path,cancelled,ctx};
    return re_img_cache_prepare(&s_inline_image_cache,key,reader_native_image_decode,&request);
}

static void prepare_native_page_images(size_t chapter,size_t page,int count,size_t psram_before) {
    const EpdRect band=book_layout_image_rect();
    size_t bytes_left=(size_t)((band.width+1)/2)*band.height;
    int decoded=0;
    for (int i=0;i<count;++i) {
        int w=0,h=0;
        const char *path=book_layout_native_image_path(page,(unsigned)i);
        if (!path || !reader_art_slot(page,i,NULL,NULL,&w,&h) || w<=0 || h<=0 || w>UINT16_MAX || h>UINT16_MAX) continue;
        re_img_key_t key={.resource=reader_native_image_key(path,chapter),
            .width=(uint16_t)w,.height=(uint16_t)h};
        uint16_t stride=(uint16_t)((w+1)/2);
        size_t bytes=(size_t)stride*h;
        if (bytes>bytes_left) continue;
        const bool cacheable=w<=(int)READER_ART_CACHE_EDGE && h<=(int)READER_ART_CACHE_EDGE && bytes<=READER_ART_CACHE_BYTES;
        re_img_view_t view;
        bool hit=cacheable && re_img_cache_find(&s_inline_image_cache,key,&view);
        art_decode_t request={chapter,path,NULL,NULL};
        if (cacheable && !hit) {
            // 缓存内存不足时仍允许直接解码到页位图，避免压力下插图消失。
            // Fall back to direct page decode if the LRU cannot admit under pressure.
            esp_err_t cerr=re_img_cache_prepare(&s_inline_image_cache,key,reader_native_image_decode,&request);
            if (cerr!=ESP_OK && cerr!=ESP_ERR_NO_MEM) continue;
        }
        uint8_t *pixels=heap_caps_malloc(bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        if (!pixels) continue;
        if (cacheable && re_img_cache_find(&s_inline_image_cache,key,&view)) {
            // 当前页须在 LRU 回收后仍有效：拷贝缓存像素，位图预算仍按整页算。
            // Keep this page stable through later LRU eviction; copies stay within the page bitmap budget.
            memcpy(pixels,view.data,bytes);
        } else if (reader_art_decode_at(chapter,path,key,pixels,bytes,stride)!=ESP_OK) {
            free(pixels); continue;
        }
        s_page_images[i]=(reader_art_bitmap_t){pixels,w,h,false};
        bytes_left-=bytes;
        ++decoded;
        if (!hit && (w>(int)RE_IMG_CACHE_EDGE || h>(int)RE_IMG_CACHE_EDGE)) vTaskDelay(1);
    }
    if (decoded<count) ESP_LOGW(TAG,"inline page %u: %d/%d decoded, psram %u->%u KB",
        (unsigned)page,decoded,count,(unsigned)(psram_before/1024),
        (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)/1024));
}
#endif

void reader_art_prepare(size_t chapter,size_t page,char *const *paths,size_t path_count,
                        bool hidden,void (*invalidate)(void)) {
    if (hidden) {
        reader_art_release();
        return;
    }
    uint32_t generation = book_layout_generation();
    if (s_page_images_for == page && s_page_images_generation == generation) return;
    // 保留同代次的文字或全命中小图页；旧图册和缺图页仍同步准备。
    // Keep same-generation text and cache-complete art pages; comics and cold art remain foreground-only.
    const bool changed_layout=s_page_images_generation!=generation;
#ifndef ESP_PLATFORM
    const bool previous_image=s_page_image_count>0;
#endif
    reader_art_release();
    s_page_images_for = page; s_page_images_generation = generation;
    // 插图不显示没有别的症状，每条失败路径以前都是静默 continue；这里把结局记下来，
    // 免得继续靠猜。
    // A missing illustration has no other symptom and every failure path used to be a silent
    // continue; record the outcome instead of guessing.
    int count = reader_image_slots(page);
#ifdef ESP_PLATFORM
    if (changed_layout || !reader_art_cached_ready(chapter,page)) invalidate();
#else
    if (changed_layout || previous_image || count>0) invalidate();
#endif
    if (!count) return;
    if (count > (int)HTML_TEXT_MAX_BLOCKS) {
        ESP_LOGI(TAG, "inline page %u: %d image slots", (unsigned)page, count);
        return;
    }
    size_t psram_before = heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_page_images = heap_caps_calloc((size_t)count, sizeof(*s_page_images), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_page_images) {
        // 分配失败时计数必须跟着归零：reader_art_release 会按计数遍历这张表。
        // The count has to follow the table to zero: reader_art_release walks it by count.
        s_page_image_count = 0;
        ESP_LOGW(TAG, "inline page %u: no PSRAM for %d slots", (unsigned)page, count);
        return;
    }
    s_page_image_count = count;
#ifdef ESP_PLATFORM
    if (book_layout_native_images(page)) {
        prepare_native_page_images(chapter,page,count,psram_before);
        return;
    }
#endif
    // 逐张解码并立即释放压缩数据；全页灰阶位图的总面积不超过插图区域。
    // Decode serially and release each encoded buffer; the page's bitmap area stays within its
    // illustration region.
    EpdRect band = book_layout_image_rect();
    size_t pixels_left = (size_t)band.width * band.height;
    int decoded = 0;
    for (int i = 0; i < count; ++i) {
        int index = -1, width = 0, height = 0;
        const char *path=book_layout_native_image_path(page,(unsigned)i);
        const bool standalone=path!=NULL;
        if (!reader_art_slot(page, i, &index, NULL, &width, &height) ||
            (!path && (index<0 || (size_t)index>=path_count)) || width<=0 || height<=0) {
            ESP_LOGW(TAG, "inline %d: slot i=%d width=%d height=%d", i, index, width, height);
            continue;
        }
        if (!path) path=paths[index];
        uint8_t *encoded = NULL; size_t size = 0; bool png = false;
        esp_err_t err = book_chapter_image(chapter, path, &encoded, &size, &png);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "inline %d %s: read %s", i, path, esp_err_to_name(err));
            free(encoded);
            continue;
        }
        unsigned source_w = 0, source_h = 0;
        if (book_image_dimensions(encoded, size, png, &source_w, &source_h) && source_w && source_h) {
            // 回退槽也使用真实宽高等比缩小，避免尺寸探测失败时拉伸图片。
            // Aspect-fit even fallback slots from decoded dimensions, avoiding stretched unknown-size images.
            uint64_t w = source_w, h = source_h;
            if (w > (unsigned)width) { h = h * width / w; w = width; }
            if (h > (unsigned)height) { w = w * height / h; h = height; }
            width = w ? (int)w : 1; height = h ? (int)h : 1;
            size_t pixels = (size_t)width * height;
            if (pixels > pixels_left) {
                ESP_LOGW(TAG, "inline %d: %ux%u over %u px budget",
                         i, (unsigned)width, (unsigned)height, (unsigned)pixels_left);
                free(encoded);
                continue;
            }
            uint8_t *gray = alloc_page_bitmap(&width, &height, &pixels);
            if (gray == NULL) {
                ESP_LOGW(TAG, "inline %d: no PSRAM for %u px (free %u)",
                         i, (unsigned)pixels,
                         (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
                free(encoded);
                continue;
            }
            const bool comic = book_is_epub_comic() && (standalone || book_layout_page_image(page)==index);
            bool ok = comic ? image_comic_grayscale(encoded, size, png, width, height, gray)
                            : book_image_grayscale(encoded, size, png, width, height, gray);
            if (ok) {
                if (comic)
                    image_enhance_comic(gray, width, height, source_w > (unsigned)width || source_h > (unsigned)height);
                s_page_images[i] = (reader_art_bitmap_t){gray, width, height, comic};
                pixels_left -= pixels;
                ++decoded;
            } else {
                ESP_LOGW(TAG, "inline %d: grayscale decode failed", i);
                free(gray);
            }
        } else {
            ESP_LOGW(TAG, "inline %d: unknown dimensions (%u bytes, png=%d)", i, (unsigned)size, (int)png);
        }
        free(encoded);
        vTaskDelay(1);
    }
    // 只在有图没画出来时汇总：插图缺失没有别的症状，而每次都打会把日志淹掉。
    // Summary only when something did not make it: a missing illustration has no other symptom,
    // and logging every page would drown the console.
    if (decoded < count) {
        ESP_LOGW(TAG, "inline page %u: %d/%d decoded, psram %u->%u KB", (unsigned)page, decoded, count,
                 (unsigned)(psram_before / 1024),
                 (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) / 1024));
    }
}
