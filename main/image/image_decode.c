/* SPDX-License-Identifier: Apache-2.0
 * 中文：通用内存与文件流图像解码、缩放；不持有书籍或页面状态。
 * English: Generic memory/stream image decoding and scaling, without book or page state.
 */
#include "image_decode.h"
#include "image_webp.h"
#include "book_jpeg_hw.h"
#include <errno.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "esp_heap_caps.h"
#include "jpeg_decoder.h"
#include "JPEGDEC.h"
#include "png.h"
#if defined(ESP_PLATFORM) && CONFIG_JD_USE_ROM
#include "rom/tjpgd.h"
typedef unsigned int stream_jpeg_result_t;
typedef unsigned int stream_jpeg_size_t;
#else
#include "tjpgd.h"
typedef int stream_jpeg_result_t;
typedef size_t stream_jpeg_size_t;
#endif
#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif
static void decode_yield(unsigned at) {
#ifdef ESP_PLATFORM
    if ((at & 63u) == 0) vTaskDelay(1);
#else
    (void)at;
#endif
}

static void *cover_alloc(size_t n) {
    return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}
static uint8_t luminance(uint8_t r, uint8_t g, uint8_t b) {
    return (uint8_t)(((unsigned)r * 77 + (unsigned)g * 150 + (unsigned)b * 29) >> 8);
}

// 大幅缩小时将两次取样拉开到目标像素覆盖范围内，降低细线漏采和摩尔纹。
// Spread the two taps across the destination footprint on large reductions to reduce aliasing.
static unsigned scale_gap(unsigned dst_n, unsigned src_n) {
    const unsigned gap = src_n / (2u * dst_n);
    return gap > 1 ? gap : 1;
}

// 目标下标映射回源窗口坐标：中心对齐，Q8 定点，整数部分进 *out_at、小数部分 0..255 进
// *out_frac。原来每个目标像素直接取一个源像素，缩放后细节整块丢掉；中心对齐保证裁出来的
// 窗口正落在目标上，不会差半个像素。
// Map a destination index back to source-window coordinates: centre-aligned, Q8 fixed point, the
// integer part into *out_at and the 0..255 fraction into *out_frac. Sampling a single source pixel
// per destination pixel dropped detail wholesale once scaled down; centre-aligning keeps the crop
// window landing on the destination instead of half a pixel off.
static void scale_axis(unsigned at, unsigned dst_n, unsigned src_n, unsigned gap, int *out_at, int *out_frac) {
    if (src_n < 2) { *out_at = 0; *out_frac = 0; return; }
    // 源坐标 = ((2·at + 1)·src_n − dst_n) / (2·dst_n)。/ Source = ((2*at + 1)*src_n - dst_n) / (2*dst_n).
    int64_t q = (((2 * (int64_t)at + 1) * src_n - (int64_t)dst_n) * 256) / (2 * (int64_t)dst_n);
    if (gap > 1) q -= (int64_t)(gap - 2u) * 128;
    if (q < 0) q = 0;
    const int64_t last = (int64_t)src_n - 1;
    if ((q >> 8) > last) q = last << 8;
    *out_at = (int)(q >> 8);
    *out_frac = gap > 1 ? 128 : (int)(q & 0xFF);
}

typedef struct { uint16_t at; uint8_t frac; } scale_step_t;

// 一根轴的映射表，放在 PSRAM：同一根轴上每个像素的权重都一样，算一次就够。
// One axis's map, kept in PSRAM: the weights repeat along an axis, so they are computed once.
static scale_step_t *scale_map(unsigned dst_n, unsigned src_n, unsigned gap) {
    scale_step_t *map = cover_alloc(sizeof(scale_step_t) * (dst_n ? dst_n : 1));
    if (!map) return NULL;
    for (unsigned i = 0; i < dst_n; ++i) {
        int at = 0, frac = 0;
        scale_axis(i, dst_n, src_n, gap, &at, &frac);
        map[i].at = (uint16_t)at;
        map[i].frac = (uint8_t)frac;
    }
    return map;
}

// 第二个源下标在右侧取样，且不越过裁剪窗口边界。
// The second tap is to the right, clamped to the crop window.
static inline int scale_next(int at, unsigned src_n, unsigned gap) {
    const unsigned next = (unsigned)at + gap;
    return next < src_n ? (int)next : (int)src_n - 1;
}

// 四点双线性：a b 在上、c d 在下，fx 与 fy 是 0..255 的权重。
// Four-point bilinear: a b on top, c d below, fx and fy are 0..255 weights.
static inline uint8_t bilinear4(int a, int b, int c, int d, int fx, int fy) {
    const int top = a + (((b - a) * fx + 128) >> 8);
    const int bot = c + (((d - c) * fx + 128) >> 8);
    return (uint8_t)(top + (((bot - top) * fy + 128) >> 8));
}

// RGB565 一个像素的亮度，双线性要连着取几个点所以单列。
// Luminance of one RGB565 pixel; separate because bilinear reads several per output pixel.
static inline int rgb565_gray(const uint8_t *row, unsigned at) {
    const uint8_t *p = row + (size_t)at * 2;
    const uint16_t color = (uint16_t)p[0] | (uint16_t)p[1] << 8;
    const uint8_t r = (uint8_t)((color >> 11) & 31);
    const uint8_t g = (uint8_t)((color >> 5) & 63);
    const uint8_t b = (uint8_t)(color & 31);
    return luminance((uint8_t)((r << 3) | (r >> 2)), (uint8_t)((g << 2) | (g >> 4)),
                     (uint8_t)((b << 3) | (b >> 2)));
}

book_crop_t book_cover_crop(unsigned src_width, unsigned src_height,
                            unsigned dst_width, unsigned dst_height) {
    book_crop_t crop = {0, 0, src_width, src_height};
    if (!src_width || !src_height || !dst_width || !dst_height) return crop;
    // 比较 dst_w/src_w 与 dst_h/src_h，用交叉相乘避免浮点。
    // Compare dst_w/src_w against dst_h/src_h by cross-multiplying, avoiding floating point.
    if ((uint64_t)dst_width * src_height >= (uint64_t)dst_height * src_width) {
        // 宽边受限：占满整宽，上下居中裁。/ Width-bound: keep the full width, crop top and bottom.
        unsigned height = (unsigned)((uint64_t)dst_height * src_width / dst_width);
        if (height < 1) height = 1;
        if (height > src_height) height = src_height;
        crop.height = height;
        crop.y = (src_height - height) / 2;
    } else {
        // 高边受限：占满整高，左右居中裁。/ Height-bound: keep the full height, crop left and right.
        unsigned width = (unsigned)((uint64_t)dst_width * src_height / dst_height);
        if (width < 1) width = 1;
        if (width > src_width) width = src_width;
        crop.width = width;
        crop.x = (src_width - width) / 2;
    }
    return crop;
}

/* ---- JPEG 帧头 / JPEG frame header ---- */

// 读 SOF 标记与帧尺寸，只走标记段、不解码。
// 0xC0 是基线，0xC2 是渐进式；ROM TJpgDec 只解基线，所以渐进式要交给 JPEGDEC。
// Walk the marker segments and read the SOF marker plus the frame size. 0xC0 is baseline and
// 0xC2 is progressive; the ROM TJpgDec decodes baseline only, so progressive frames go to
// JPEGDEC.


// 把整幅 RGB565 重采样到目标灰阶：长边铺满、居中裁剪，再双线性。
// Resample a full RGB565 frame into the target gray: fill the longer side, centre-crop, then bilinear.
static bool resample_rgb565(const uint8_t *pixels, unsigned stride, unsigned width,
                            unsigned height, unsigned out_width, unsigned out_height,
                            uint8_t *out) {
    if (!pixels || !out || !stride || !width || !height) return false;
    const book_crop_t crop = book_cover_crop(width, height, out_width, out_height);
    if (crop.width == out_width && crop.height == out_height) {
        for (unsigned y = 0; y < out_height; ++y) {
            const uint8_t *row = pixels + (size_t)(crop.y + y) * stride * 2;
            for (unsigned x = 0; x < out_width; ++x)
                out[(size_t)y * out_width + x] = rgb565_gray(row, crop.x + x);
            decode_yield(y);
        }
        return true;
    }
    const unsigned xgap = scale_gap(out_width, crop.width), ygap = scale_gap(out_height, crop.height);
    scale_step_t *xmap = scale_map(out_width, crop.width, xgap);
    scale_step_t *ymap = scale_map(out_height, crop.height, ygap);
    bool ok = false;
    if (xmap && ymap) {
        for (unsigned y = 0; y < out_height; ++y) {
            const int sy = ymap[y].at, fy = ymap[y].frac;
            const int sy1 = scale_next(sy, crop.height, ygap);
            const uint8_t *r0 = pixels + (size_t)(crop.y + (unsigned)sy) * stride * 2;
            const uint8_t *r1 = pixels + (size_t)(crop.y + (unsigned)sy1) * stride * 2;
            for (unsigned x = 0; x < out_width; ++x) {
                const int sx = xmap[x].at, fx = xmap[x].frac;
                const int sx1 = scale_next(sx, crop.width, xgap);
                out[y * out_width + x] = bilinear4(
                    rgb565_gray(r0, crop.x + (unsigned)sx), rgb565_gray(r0, crop.x + (unsigned)sx1),
                    rgb565_gray(r1, crop.x + (unsigned)sx), rgb565_gray(r1, crop.x + (unsigned)sx1),
                    fx, fy);
            }
            decode_yield(y);
        }
        ok = true;
    }
    free(xmap);
    free(ymap);
    return ok;
}

// 单字节灰阶平面同样按长边铺满 + 居中裁剪；硬件灰度 JPEG 与渐进式 1/8 平面共用。
// The same aspect-fill + centre crop for an 8-bit gray plane; shared by hardware gray JPEGs and progressive 1/8 planes.
static bool resample_gray8(const uint8_t *pixels, unsigned stride, unsigned width,
                           unsigned height, unsigned out_width, unsigned out_height,
                           uint8_t *out) {
    if (!pixels || !out || !stride || !width || !height) return false;
    const book_crop_t crop = book_cover_crop(width, height, out_width, out_height);
    if (crop.width == out_width && crop.height == out_height) {
        for (unsigned y = 0; y < out_height; ++y) {
            const uint8_t *row = pixels + (size_t)(crop.y + y) * stride;
            memcpy(out + (size_t)y * out_width, row + crop.x, out_width);
            decode_yield(y);
        }
        return true;
    }
    const unsigned xgap = scale_gap(out_width, crop.width), ygap = scale_gap(out_height, crop.height);
    scale_step_t *xmap = scale_map(out_width, crop.width, xgap);
    scale_step_t *ymap = scale_map(out_height, crop.height, ygap);
    bool ok = false;
    if (xmap && ymap) {
        for (unsigned y = 0; y < out_height; ++y) {
            const int sy = ymap[y].at, fy = ymap[y].frac;
            const int sy1 = scale_next(sy, crop.height, ygap);
            const uint8_t *r0 = pixels + (size_t)(crop.y + (unsigned)sy) * stride;
            const uint8_t *r1 = pixels + (size_t)(crop.y + (unsigned)sy1) * stride;
            for (unsigned x = 0; x < out_width; ++x) {
                const int sx = xmap[x].at, fx = xmap[x].frac;
                const int sx1 = scale_next(sx, crop.width, xgap);
                out[y * out_width + x] = bilinear4(
                    r0[crop.x + (unsigned)sx], r0[crop.x + (unsigned)sx1],
                    r1[crop.x + (unsigned)sx], r1[crop.x + (unsigned)sx1], fx, fy);
            }
            decode_yield(y);
        }
        ok = true;
    }
    free(xmap);
    free(ymap);
    return ok;
}

/* ---- 亮度平面 / JPEG luminance plane ---- */

// EIGHT_BIT_GRAYSCALE 下 pPixels 每像素一个字节。JPEGDEC 按 MCU 块回调：块内 stride 是
// iWidth，只有 iWidthUsed 列有效，坐标落在 JPEGDEC 缩放后的空间里。
// Under EIGHT_BIT_GRAYSCALE pPixels holds one byte per pixel. JPEGDEC calls back per MCU
// block: the stride inside a block is iWidth, only iWidthUsed columns are valid, and the
// coordinates live in JPEGDEC's reduced space.
typedef struct {
    uint8_t *plane;
    unsigned stride, height;
} jpegdec_plane_t;

static int jpegdec_collect(JPEGDRAW *draw) {
    jpegdec_plane_t *plane = draw->pUser;
    if (!plane || !plane->plane || draw->iBpp != 8 || !draw->pPixels || draw->iWidth < 1) return 0;
    const uint8_t *src = (const uint8_t *)draw->pPixels;
    if (draw->x < 0 || (unsigned)draw->x >= plane->stride || draw->y < 0 ||
        draw->iWidthUsed <= 0 || draw->iWidthUsed > draw->iWidth) return 0;
    unsigned columns = (unsigned)draw->iWidthUsed;
    if (columns > plane->stride - draw->x) columns = plane->stride - draw->x;
    for (int row = 0; row < draw->iHeight; ++row) {
        size_t y = (size_t)draw->y + row;
        if (y >= plane->height) break;
        memcpy(plane->plane + y * plane->stride + draw->x, src + (size_t)row * draw->iWidth, columns);
    }
    return 1;
}

// ESP-IDF 下 JPEGDEC 只提供 C++ 类，组件里有一层 extern "C" 包装。
// Under ESP-IDF JPEGDEC only offers the C++ class; the component wraps it with C linkage.
extern int jpegdec_gray_memory(const uint8_t *data, int size, unsigned divisor, JPEG_DRAW_CALLBACK *draw, void *user);

static bool jpegdec_gray(const uint8_t *data, size_t size, unsigned frame_width,
                         unsigned frame_height, unsigned out_width, unsigned out_height,
                         unsigned divisor, size_t budget, uint8_t *out) {
    if (!data || size < 4 || size > INT32_MAX || !frame_width || !frame_height) return false;
    jpegdec_plane_t plane = {
        .stride = (frame_width + divisor - 1) / divisor,
        .height = (frame_height + divisor - 1) / divisor,
    };
    if (plane.stride > 4096 || plane.height > 4096 ||
        (size_t)plane.stride * plane.height > budget) return false;
    plane.plane = cover_alloc((size_t)plane.stride * plane.height);
    if (!plane.plane) return false;
    memset(plane.plane, 0xFF, (size_t)plane.stride * plane.height);
    const bool decoded = jpegdec_gray_memory(data, (int)size, divisor, jpegdec_collect, &plane) != 0;
    bool ok = false;
    if (decoded) {
        ok = resample_gray8(plane.plane, plane.stride, plane.stride, plane.height,
                            out_width, out_height, out);
    }
    free(plane.plane);
    return ok;
}

// 先按目标裁剪比例选最大仍能保留两倍采样的 IDCT 缩放档。
// Pick the largest IDCT reduction that still leaves twice the target's samples after cropping.
static int jpeg_target_scale(unsigned width, unsigned height, unsigned out_width, unsigned out_height) {
    const book_crop_t crop = book_cover_crop(width, height, out_width, out_height);
    int scale = JPEG_IMAGE_SCALE_0;
    while (scale < JPEG_IMAGE_SCALE_1_8 && (crop.width >> (scale + 2)) >= out_width &&
           (crop.height >> (scale + 2)) >= out_height) ++scale;
    return scale;
}

static bool jpeg_gray(const uint8_t *data, size_t size, unsigned out_width,
                      unsigned out_height, uint8_t *out, bool comic) {
    if (size > UINT32_MAX) return false;
    uint8_t sof = 0;
    unsigned frame_width = 0, frame_height = 0;
    const bool framed = book_jpeg_frame(data, size, &sof, &frame_width, &frame_height);
    if (framed && sof == 0xC2)
        return jpegdec_gray(data, size, frame_width, frame_height, out_width, out_height, 8, SIZE_MAX, out);
#if BOOK_JPEG_HW
    // 基线 JPEG 先试 S31 硬件整幅解码；失败或超预算时继续走下面的软件 1/1…1/8 路径。
    // Try the S31 hardware full-frame decode for baseline JPEGs; any failure or budget
    // overrun continues into the software 1/1...1/8 path below.
    if (framed && sof == 0xC0) {
        book_jpeg_hw_image_t image;
        if (book_jpeg_hw_decode(data, size, 8u * 1024u * 1024u, &image)) {
            const bool ok = image.gray
                ? resample_gray8(image.pixels, image.stride, image.width, image.height,
                                 out_width, out_height, out)
                : resample_rgb565(image.pixels, image.stride, image.width, image.height,
                                  out_width, out_height, out);
            book_jpeg_hw_free(&image);
            if (ok) return true;
        }
    }
#endif
    if (comic && framed && sof == 0xC0) {
        // 大漫画超出硬件整幅预算时直接解亮度；缩小后两轴仍覆盖目标，不放大 DC 缩略图。
        // Decode luma when a comic misses the full-frame hardware path. Keep both axes at target resolution.
        unsigned divisor = 1;
        while (divisor < 8 && frame_width / (divisor * 2) >= out_width &&
               frame_height / (divisor * 2) >= out_height) divisor *= 2;
        if (jpegdec_gray(data, size, frame_width, frame_height, out_width, out_height, divisor, 3u * 1024u * 1024u, out)) return true;
    }
    esp_jpeg_image_cfg_t cfg = { .indata = (uint8_t *)data, .indata_size = (uint32_t)size,
                                 .out_format = JPEG_IMAGE_FORMAT_RGB565 };
    esp_jpeg_image_output_t info = {0};
    // 保留原有小图输出的解码预算分界。/ Preserve the existing small-output decode budget threshold.
    size_t limit = out_width <= 176u && out_height <= 240u
        ? 3u * 1024u * 1024u : 6u * 1024u * 1024u;
    // 软件 IDCT 直接输出足够重采样的尺寸，不先解一幅远大于目标的 RGB565。
    // Ask the software IDCT for enough samples to rescale, rather than an oversized RGB565 frame.
    const int first_scale = framed ? jpeg_target_scale(frame_width, frame_height, out_width, out_height)
                                   : JPEG_IMAGE_SCALE_0;
    bool decoded = false;
    for (int scale = first_scale; scale <= JPEG_IMAGE_SCALE_1_8; ++scale) {
        cfg.out_scale = scale;
        if (esp_jpeg_get_image_info(&cfg, &info) != ESP_OK) return false;
        if (!info.width || !info.height || !info.output_len || info.output_len > limit) continue;
        uint8_t *pixels = cover_alloc(info.output_len);
        if (!pixels) continue;
        cfg.outbuf = pixels;
        cfg.outbuf_size = info.output_len;
        // 长边铺满再居中裁剪，长宽比不同也不拉伸。
        // Fill by the longer side and centre-crop, so a different aspect ratio is not stretched.
        if (esp_jpeg_decode(&cfg, &info) == ESP_OK &&
            resample_rgb565(pixels, info.width, info.width, info.height,
                            out_width, out_height, out))
            decoded = true;
        free(pixels);
        if (decoded) break;
    }
    return decoded;
}

typedef struct { const uint8_t *data; size_t size, pos; FILE *file; image_cancel_fn cancelled; void *context; } png_input_t;
static void png_read_mem(png_structp png, png_bytep dst, png_size_t count) {
    png_input_t *input = png_get_io_ptr(png);
    if (input->cancelled && input->cancelled(input->context)) png_error(png, "cancelled PNG");
    if (count > input->size - input->pos) png_error(png, "truncated PNG");
    if (input->file) { if (fread(dst, 1, count, input->file) != count) png_error(png, "truncated PNG file"); }
    else memcpy(dst, input->data + input->pos, count);
    input->pos += count;
}
static bool png_gray_input_cancel(const uint8_t *data, size_t size, FILE *file, unsigned out_width,
                     unsigned out_height, uint8_t *out, uint8_t *alpha, image_cancel_fn cancelled, void *context) {
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if (!png) return false;
    png_infop info = png_create_info_struct(png);
    if (!info) { png_destroy_read_struct(&png, NULL, NULL); return false; }
    uint8_t *volatile row = NULL;
    // 双线性要相邻两行，所以窗口内留两行灰度：行号按奇偶分别落在两个缓冲里。
    // Bilinear needs two adjacent rows, so two window rows of gray are kept, indexed by row parity.
    //
    // 这三个必须使用 volatile 并声明在 setjmp 之前：goto done 会跳过 setjmp 之后的初始化，在那里 free()
    // 未初始化的指针会崩。
    // These must be volatile and declared before setjmp: goto done skips the initialisers that follow it, and
    // freeing an uninitialised pointer there would crash.
    scale_step_t *volatile xmap = NULL, *volatile ymap = NULL;
    uint8_t *volatile rows[2] = {NULL, NULL};
    uint8_t *volatile masks[2] = {NULL, NULL};
    png_input_t input = {data, size, 0, file, cancelled, context};
    bool ok = false;
    if (setjmp(png_jmpbuf(png))) goto done;
    png_set_read_fn(png, &input, png_read_mem);
    png_read_info(png, info);
    png_uint_32 width = png_get_image_width(png, info), height = png_get_image_height(png, info);
    if (!width || !height || width > 8192 || height > 8192 ||
        png_get_interlace_type(png, info) != PNG_INTERLACE_NONE) goto done;
    int color = png_get_color_type(png, info), depth = png_get_bit_depth(png, info);
    if (depth == 16) png_set_strip_16(png);
    if (color == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
    if (color == PNG_COLOR_TYPE_GRAY && depth < 8) png_set_expand_gray_1_2_4_to_8(png);
    const bool transparent = png_get_valid(png, info, PNG_INFO_tRNS) != 0;
    const bool gray_only = color == PNG_COLOR_TYPE_GRAY && !transparent && !alpha;
    if (transparent) png_set_tRNS_to_alpha(png);
    if (!gray_only && (color == PNG_COLOR_TYPE_GRAY || color == PNG_COLOR_TYPE_GRAY_ALPHA)) png_set_gray_to_rgb(png);
    const bool has_alpha = (color & PNG_COLOR_MASK_ALPHA) || transparent;
    if (!gray_only && !has_alpha && alpha) png_set_filler(png, 0xff, PNG_FILLER_AFTER);
    const unsigned channels = gray_only ? 1u : has_alpha || alpha ? 4u : 3u;
    png_read_update_info(png, info);
    png_size_t stride = png_get_rowbytes(png, info);
    if (stride < width * channels || stride > 65536) goto done;
    row = cover_alloc(stride);
    if (!row) goto done;
    unsigned next_y = 0;
    // 流式读取时裁剪窗口同时作用于行与列：窗口外的行直接丢弃，列按窗口取样。
    // The streaming reader applies the crop window to rows and columns alike: rows outside the
    // window are dropped and columns are sampled inside it.
    const book_crop_t crop = book_cover_crop(width, height, out_width, out_height);
    const bool native = crop.width == out_width && crop.height == out_height;
    // 保留文件流壁纸的旧采样，与书内 PNG 的新缩图策略分开。
    // Preserve the existing file-stream wallpaper sampling; use wider taps for in-memory book art.
    const unsigned xgap = file ? 1u : scale_gap(out_width, crop.width);
    const unsigned ygap = file ? 1u : scale_gap(out_height, crop.height);
    if (!native && crop.width && crop.height) {
        xmap = scale_map(out_width, crop.width, xgap);
        ymap = scale_map(out_height, crop.height, ygap);
        rows[0] = cover_alloc(crop.width);
        rows[1] = cover_alloc(crop.width);
        if (alpha) { masks[0] = cover_alloc(crop.width); masks[1] = cover_alloc(crop.width); }
    }
    if (native || (xmap && ymap && rows[0] && rows[1] && (!alpha || (masks[0] && masks[1])))) {
        for (png_uint_32 y = 0; y < height; ++y) {
            if (cancelled && cancelled(context)) goto done;
            png_read_row(png, row, NULL);
            decode_yield((unsigned)y);
            const int wy = (int)y - (int)crop.y;
            if (wy < 0 || wy >= (int)crop.height) continue;
            unsigned row_slot = (unsigned)wy & 1u;
            if (!native) {
                if (next_y == out_height) continue;
                const int sy = ymap[next_y].at, sy1 = scale_next(sy, crop.height, ygap);
                if (wy != sy && wy != sy1) continue;
                // 间隔采样的两行可能同奇偶，但目标行之间不共用源行。
                // Spaced taps may have the same parity, but share no rows with the next output.
                if (ygap > 1) row_slot = wy != sy;
            }
            uint8_t *cur = native ? out + (size_t)wy * out_width : rows[row_slot];
            uint8_t *mask = alpha ? (native ? alpha + (size_t)wy * out_width : masks[row_slot]) : NULL;
            // 无透明度的灰度PNG不用扩成RGBA再转回；原尺寸直接落目标行，不计算缩放权重。
            // Opaque grayscale PNG stays grayscale; native-size rows go straight to output without scaling weights.
            if (gray_only) memcpy(cur, row + crop.x, crop.width);
            else for (unsigned x = 0; x < crop.width; ++x) {
                const uint8_t *p = row + (size_t)(crop.x + x) * channels;
                const uint8_t gray = luminance(p[0], p[1], p[2]);
                // 透明层保留预乘灰度与独立alpha，避免缩放后出现白边。/ Preserve premultiplied gray and alpha for layers, avoiding white scaling fringes.
                const unsigned a = channels == 4 ? p[3] : 255u;
                cur[x] = a == 255 ? gray : (uint8_t)(((unsigned)gray * a + (alpha ? 0 : 255u * (255u - a)) + 127u) / 255u);
                if (mask) mask[x] = (uint8_t)a;
            }
            if (native) { ++next_y; continue; }
            // 两行都齐了的目标行可以一次输出完：同一源行可能对应多个目标行（放大时）。
            // Every destination row whose two source rows are now present can be emitted: one source
            // row may serve several destination rows when scaling up.
            while (next_y < out_height) {
                const int sy = ymap[next_y].at, fy = ymap[next_y].frac;
                const int sy1 = scale_next(sy, crop.height, ygap);
                if (wy < sy1) break;
                const unsigned i0 = ygap > 1 ? 0u : (unsigned)sy & 1u;
                const unsigned i1 = ygap > 1 ? 1u : (unsigned)sy1 & 1u;
                const uint8_t *r0 = rows[i0], *r1 = rows[i1];
                for (unsigned x = 0; x < out_width; ++x) {
                    const int sx = xmap[x].at, fx = xmap[x].frac;
                    const int sx1 = scale_next(sx, crop.width, xgap);
                    out[next_y * out_width + x] = bilinear4(r0[sx], r0[sx1], r1[sx], r1[sx1], fx, fy);
                    if (alpha) alpha[next_y * out_width + x] = bilinear4(masks[i0][sx], masks[i0][sx1],
                        masks[i1][sx], masks[i1][sx1], fx, fy);
                }
                ++next_y;
            }
        }
    }
    ok = next_y == out_height;
done:
    free(xmap);
    free(ymap);
    free(rows[0]);
    free(rows[1]);
    free((void *)masks[0]); free((void *)masks[1]);
    free((void *)row);
    png_destroy_read_struct(&png, &info, NULL);
    return ok;
}

static bool png_gray_input(const uint8_t *data, size_t size, FILE *file, unsigned out_width,
                           unsigned out_height, uint8_t *out, uint8_t *alpha) {
    return png_gray_input_cancel(data,size,file,out_width,out_height,out,alpha,NULL,NULL);
}

static bool image_grayscale(const uint8_t *data, size_t size, bool png,
                            unsigned out_width, unsigned out_height, uint8_t *out, bool comic,
                            image_cancel_fn cancelled, void *context) {
    if (!data || !size || !out || !out_width || !out_height ||
        out_width > 1216 || out_height > 1216 || (size_t)out_width * out_height > 684u * 1216u)
        return false;
    if (cancelled && cancelled(context)) return false;
    if (size >= 12 && !memcmp(data, "RIFF", 4) && !memcmp(data + 8, "WEBP", 4))
        return book_webp_grayscale(data, size, out_width, out_height, out);
    return png ? png_gray_input_cancel(data, size, NULL, out_width, out_height, out, NULL, cancelled, context)
               : jpeg_gray(data, size, out_width, out_height, out, comic);
}

bool book_image_grayscale(const uint8_t *data, size_t size, bool png,
                          unsigned out_width, unsigned out_height, uint8_t *out) {
    return image_grayscale(data, size, png, out_width, out_height, out, false, NULL, NULL);
}

bool book_image_grayscale_cancel(const uint8_t *data, size_t size, bool png,
                                 unsigned out_width, unsigned out_height, uint8_t *out,
                                 image_cancel_fn cancelled, void *context) {
    return image_grayscale(data, size, png, out_width, out_height, out, false, cancelled, context);
}

bool image_comic_grayscale(const uint8_t *data, size_t size, bool png,
                           unsigned out_width, unsigned out_height, uint8_t *out) {
    return image_grayscale(data, size, png, out_width, out_height, out, true, NULL, NULL);
}

void image_enhance_comic(uint8_t *gray, unsigned width, unsigned height, bool downscaled) {
    if (!gray || !width || !height || width > 1216 || height > 1216 ||
        (size_t)width * height > 684u * 1216u) return;

    // 用最暗 1% 定位油墨，纸白充足时才校正；高调页和已经有实黑的页面保留原调。
    // Anchor ink to the darkest percentile on paper-backed pages. Keep high-key and true-black tones.
    const size_t count = (size_t)width * height;
    unsigned histogram[256] = {0};
    for (size_t i = 0; i < count; ++i) ++histogram[gray[i]];
    unsigned ink = 0, below = histogram[0], paper = 0;
    while (below < (count + 99) / 100) below += histogram[++ink];
    for (unsigned g = 224; g < 256; ++g) paper += histogram[g];

    // 暗部保留梯度；到 224 平滑接回原灰度，白纸和最浅网点不受黑位校正影响。
    // Retain shadow gradation and rejoin the original tones at 224 to preserve paper and pale screens.
    unsigned lift = ink - (ink + 2) / 4;
    if (ink > 64) lift = ink >= 96 ? 0 : (lift * (96 - ink) + 16) / 32;
    const unsigned anchor = lift && paper >= (count + 9) / 10 ? ink : 0;
    uint8_t tone[256];
    const unsigned target = anchor ? anchor - lift : 0;
    for (unsigned g = 0; g < 256; ++g) {
        if (anchor && g <= anchor) tone[g] = (g * target + anchor / 2) / anchor;
        else if (anchor && g < 224) tone[g] = target +
            ((g - anchor) * (224 - target) + (224 - anchor) / 2) / (224 - anchor);
        else tone[g] = g;
    }

    // 只补缩图后仍可辨的暗边，最多一档灰阶；保存上一行原样本，避免改写后的邻点沿行扩散。
    // Deepen surviving reduced edges by at most one panel level. Keep the previous source row intact.
    uint8_t *previous = downscaled && width > 1 && height > 1 ? cover_alloc(width) : NULL;
    if (previous) memcpy(previous, gray, width);
    for (unsigned y = 0; y < height; ++y) {
        uint8_t *row = gray + (size_t)y * width;
        const uint8_t *next = y + 1 < height ? row + width : row;
        unsigned left = row[0];
        for (unsigned x = 0; x < width; ++x) {
            const unsigned g = row[x];
            unsigned detail = 0;
            if (previous) {
                unsigned right = x + 1 < width ? row[x + 1] : g;
                unsigned neighbours = left + right + previous[x] + next[x];
                if (neighbours > 4 * g) detail = (neighbours - 4 * g + 4) / 8;
                if (detail > 17) detail = 17;
                previous[x] = g;
                left = g;
            }
            row[x] = tone[g] > detail ? tone[g] - detail : 0;
        }
        decode_yield(y);
    }
    free(previous);
}

static bool file_frame(FILE *file, bool png, uint8_t *sof, unsigned *width, unsigned *height, image_cancel_fn cancelled, void *context) {
    if (fseek(file, 0, SEEK_SET)) return false;
    if (png) {
        uint8_t header[24];
        return fread(header, 1, sizeof(header), file) == sizeof(header) && book_image_dimensions(header, sizeof(header), true, width, height);
    }
    if (fgetc(file) != 0xff || fgetc(file) != 0xd8) return false;
    for (unsigned segment = 0; segment < 4096; ++segment) {
        if(cancelled&&cancelled(context))return false;
        int first = fgetc(file);
        if (first == EOF) return false;
        if (first != 0xff) continue;
        int marker;
        do { if(cancelled&&cancelled(context))return false; marker = fgetc(file); } while (marker == 0xff);
        if (marker == EOF || marker == 0xda || marker == 0xd9) return false;
        if (marker == 0x01 || (marker >= 0xd0 && marker <= 0xd8)) continue;
        int high = fgetc(file), low = fgetc(file);
        if (high < 0 || low < 0) return false;
        unsigned length = (unsigned)high * 256 + (unsigned)low;
        if (length < 2) return false;
        if (marker >= 0xc0 && marker <= 0xcf && marker != 0xc4 && marker != 0xc8 && marker != 0xcc) {
            uint8_t frame[5];
            if (length < 7 || fread(frame, 1, sizeof(frame), file) != sizeof(frame)) return false;
            *height = (unsigned)frame[1] * 256 + frame[2];
            *width = (unsigned)frame[3] * 256 + frame[4];
            if (sof) *sof = (uint8_t)marker;
            return *width && *height && *width <= 8192 && *height <= 8192 && frame[0] == 8;
        }
        if (fseek(file, (long)length - 2, SEEK_CUR)) return false;
    }
    return false;
}
bool book_image_file_dimensions(const char *path, bool png, unsigned *width, unsigned *height) {
    if (!path || !width || !height) return false;
    struct stat st;
    if (stat(path, &st) || !S_ISREG(st.st_mode) || st.st_size <= 0 || (uint64_t)st.st_size > BOOK_IMAGE_FILE_MAX) return false;
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    *width = *height = 0;
    bool ok = file_frame(file, png, NULL, width, height, NULL, NULL);
    fclose(file);
    return ok;
}
typedef struct {
    uint8_t *out;
    unsigned width, height, source_w, source_h;
    size_t pixels;
    unsigned blocks;
    FILE *file;
    image_cancel_fn cancelled;
    void *context;
} jpeg_file_plane_t;
static int jpeg_file_collect(JPEGDRAW *draw) {
    jpeg_file_plane_t *plane = draw->pUser;
    if (plane && plane->cancelled && plane->cancelled(plane->context)) return 0;
    if (!plane || !draw->pPixels || draw->iBpp != 8 || draw->iWidth <= 0 || draw->iHeight <= 0 || draw->x < 0 || draw->y < 0) return 0;
    book_crop_t crop = book_cover_crop(plane->source_w, plane->source_h, plane->width, plane->height);
    const uint8_t *block = (const uint8_t *)draw->pPixels;
    // 只绘制映射到当前 MCU 的目标采样点；输出最多一屏，不创建源图平面。
    // Sample only destination pixels mapped into this MCU, without a source-sized plane.
    decode_yield(++plane->blocks);
    unsigned y0 = (unsigned)draw->y > crop.y ? ((uint64_t)(draw->y - crop.y) * plane->height + crop.height - 1) / crop.height : 0;
    unsigned y1 = (unsigned)(draw->y + draw->iHeight) > crop.y ? ((uint64_t)(draw->y + draw->iHeight - crop.y) * plane->height + crop.height - 1) / crop.height : 0;
    unsigned x0 = (unsigned)draw->x > crop.x ? ((uint64_t)(draw->x - crop.x) * plane->width + crop.width - 1) / crop.width : 0;
    unsigned x1 = (unsigned)(draw->x + draw->iWidthUsed) > crop.x ? ((uint64_t)(draw->x + draw->iWidthUsed - crop.x) * plane->width + crop.width - 1) / crop.width : 0;
    if (y1 > plane->height) y1 = plane->height;
    if (x1 > plane->width) x1 = plane->width;
    for (unsigned y = y0; y < y1; ++y) {
        unsigned sy = crop.y + (uint64_t)y * crop.height / plane->height;
        if (sy < (unsigned)draw->y || sy >= (unsigned)(draw->y + draw->iHeight)) continue;
        for (unsigned x = x0; x < x1; ++x) {
            unsigned sx = crop.x + (uint64_t)x * crop.width / plane->width;
            if (sx < (unsigned)draw->x || sx >= (unsigned)(draw->x + draw->iWidthUsed)) continue;
            plane->out[(size_t)y * plane->width + x] = block[(size_t)(sy - draw->y) * draw->iWidth + sx - draw->x];
            ++plane->pixels;
        }
    }
    return 1;
}
static stream_jpeg_size_t jpeg_stream_read(JDEC *decoder, uint8_t *bytes, stream_jpeg_size_t count) {
    jpeg_file_plane_t *plane = decoder->device;
    if (plane->cancelled && plane->cancelled(plane->context)) return 0;
    if (!plane || !plane->file) return 0;
    if (!bytes) return fseek(plane->file, (long)count, SEEK_CUR) == 0 ? count : 0;
    return (stream_jpeg_size_t)fread(bytes, 1, count, plane->file);
}
static stream_jpeg_result_t jpeg_stream_collect(JDEC *decoder, void *bitmap, JRECT *rect) {
    jpeg_file_plane_t *plane = decoder->device;
    if (plane->cancelled && plane->cancelled(plane->context)) return 0;
    unsigned width = rect->right - rect->left + 1, height = rect->bottom - rect->top + 1;
    if (!width || !height || width * height > 256) return 0;
    uint8_t gray[256];
    const uint8_t *rgb = bitmap;
    for (unsigned i = 0; i < width * height; ++i) gray[i] = luminance(rgb[i * 3], rgb[i * 3 + 1], rgb[i * 3 + 2]);
    JPEGDRAW draw = {.x = rect->left, .y = rect->top, .iWidth = (int)width, .iHeight = (int)height,
        .iWidthUsed = (int)width, .iBpp = 8, .pPixels = (uint16_t *)gray, .pUser = plane};
    return (stream_jpeg_result_t)jpeg_file_collect(&draw);
}
static bool jpeg_baseline_file(FILE *file, unsigned source_w, unsigned source_h,
                               unsigned width, unsigned height, jpeg_file_plane_t *plane) {
    unsigned scale = 0;
    while (scale < 3 && source_w / (2u << scale) >= width && source_h / (2u << scale) >= height) ++scale;
    plane->file = file; plane->source_w = source_w >> scale; plane->source_h = source_h >> scale;
    void *workspace = cover_alloc(4096);
    if (!workspace) return false;
    JDEC decoder;
    bool ok = jd_prepare(&decoder, jpeg_stream_read, workspace, 4096, plane) == JDR_OK &&
              jd_decomp(&decoder, jpeg_stream_collect, (uint8_t)scale) == JDR_OK;
    free(workspace);
    return ok;
}
extern int jpegdec_gray_file_cancel(FILE *, int, unsigned, unsigned, unsigned, unsigned, bool,
                             JPEG_DRAW_CALLBACK *, void *, unsigned *, unsigned *, image_cancel_fn, void *);
bool book_image_file_grayscale_cancel(const char *path, bool png, unsigned width, unsigned height,
                                      uint8_t *out, image_cancel_fn cancelled, void *context) {
    if (!path || !out || !width || !height || width > 1216 || height > 1216 || (uint64_t)width * height > 684u * 1216u) return false;
    struct stat st;
    if (stat(path, &st) || !S_ISREG(st.st_mode) || st.st_size <= 0 || (uint64_t)st.st_size > BOOK_IMAGE_FILE_MAX) return false;
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    bool ok = false;
    if (png) ok = png_gray_input_cancel(NULL, (size_t)st.st_size, file, width, height, out, NULL, cancelled, context);
    else {
        uint8_t sof = 0;
        unsigned source_w = 0, source_h = 0;
        if (file_frame(file, false, &sof, &source_w, &source_h, cancelled, context) && !fseek(file, 0, SEEK_SET)) {
            jpeg_file_plane_t plane = {.out = out, .width = width, .height = height, .cancelled = cancelled, .context = context};
            memset(out, 255, (size_t)width * height);
            if (sof == 0xc2)
                ok = jpegdec_gray_file_cancel(file, (int)st.st_size, source_w, source_h, width, height, true,
                    jpeg_file_collect, &plane, &plane.source_w, &plane.source_h, cancelled, context) != 0;
            else ok = jpeg_baseline_file(file, source_w, source_h, width, height, &plane);
            ok = ok && plane.pixels >= (size_t)width * height;
        }
    }
    fclose(file);
    return ok;
}

bool book_image_file_grayscale(const char *path, bool png, unsigned width, unsigned height, uint8_t *out) {
    return book_image_file_grayscale_cancel(path,png,width,height,out,NULL,NULL);
}

bool book_png_file_layer_cancel(const char *path, unsigned width, unsigned height,
                                 uint8_t *gray, uint8_t *alpha, image_cancel_fn cancelled, void *context) {
    struct stat st;
    if (!path || !gray || !alpha || !width || !height || width > 684 || height > 1216 ||
        stat(path, &st) || st.st_size <= 0 || (uint64_t)st.st_size > BOOK_IMAGE_FILE_MAX) return false;
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    bool ok = png_gray_input_cancel(NULL, (size_t)st.st_size, file, width, height, gray, alpha, cancelled, context);
    fclose(file);
    return ok;
}

bool book_png_file_layer(const char *path, unsigned width, unsigned height, uint8_t *gray, uint8_t *alpha) {
    return book_png_file_layer_cancel(path,width,height,gray,alpha,NULL,NULL);
}
