/*
 * 中文：截屏编码落盘、目录与文件名生成，以及顶部非阻塞提示条底图备份与恢复。
 * English: Screenshot PNG encoding, directory/filename allocation, and non-blocking top toast underlay save/restore.
 */
#include "app_screenshot.h"
#include "../time/device_zone.h"
#include "image_png_encode.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "board_sd.h"
#include "display.h"
#include "display_orientation.h"
#include "display_refresh.h"
#include "esp_log.h"
#include "haptics.h"
#include "ui_kit.h"
#include "ui_locale.h"
#include "usb_storage.h"

#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

#define TAG "app_screenshot"
#define SCREENSHOT_DIR "/sdcard/pictures/screenshot"
#define SCREENSHOT_TMP_NAME ".screenshot.tmp"
#define SCREENSHOT_TOAST_MS 1200
#define SCREENSHOT_TOAST_W 424
#define SCREENSHOT_TOAST_H 64
#define SCREENSHOT_TOAST_RADIUS 20

typedef struct {
    bool active;
    EpdRect area;
    display_orientation_t orientation;
    int64_t until_ms;
    uint8_t *saved;
    size_t saved_bytes;
} screenshot_toast_t;

static screenshot_toast_t s_toast;

static void *toast_alloc(size_t bytes) {
    if (!bytes) return NULL;
#ifdef ESP_PLATFORM
    void *ptr = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!ptr) ptr = malloc(bytes);
    return ptr;
#else
    return malloc(bytes);
#endif
}

static void toast_free(void) {
    free(s_toast.saved);
    s_toast = (screenshot_toast_t){0};
}

static void toast_restore_fb(uint8_t *fb) {
    if (!s_toast.active || !s_toast.saved || !fb) return;
    const EpdRect area = s_toast.area;
    const int width = epd_rotated_display_width();
    const int height = epd_rotated_display_height();
    if (s_toast.orientation != display_orientation_get() ||
        area.x < 0 || area.y < 0 || area.x + area.width > width || area.y + area.height > height)
        return;
    size_t index = 0;
    for (int row = 0; row < area.height; ++row) {
        for (int col = 0; col < area.width; col += 2) {
            const uint8_t pair = s_toast.saved[index++];
            epd_draw_pixel(area.x + col, area.y + row, (uint8_t)(pair & 0xf0u), fb);
            if (col + 1 < area.width)
                epd_draw_pixel(area.x + col + 1, area.y + row, (uint8_t)(pair << 4), fb);
        }
    }
}

static bool toast_save_fb(const uint8_t *fb, EpdRect area) {
    const size_t row_bytes = ((size_t)area.width + 1u) / 2u;
    const size_t bytes = row_bytes * (size_t)area.height;
    uint8_t *saved = toast_alloc(bytes);
    if (!saved) return false;
    size_t index = 0;
    for (int row = 0; row < area.height; ++row) {
        for (int col = 0; col < area.width; col += 2) {
            const uint8_t left = ui_read_pixel(fb, area.x + col, area.y + row) & 0x0fu;
            const uint8_t right = col + 1 < area.width
                ? (ui_read_pixel(fb, area.x + col + 1, area.y + row) & 0x0fu) : 0u;
            saved[index++] = (uint8_t)((left << 4) | right);
        }
    }
    free(s_toast.saved);
    s_toast.saved = saved;
    s_toast.saved_bytes = bytes;
    return true;
}

static EpdRect toast_rect(void) {
    const int width = epd_rotated_display_width();
    const int height = epd_rotated_display_height();
    int w = SCREENSHOT_TOAST_W;
    if (w > width - 32) w = (width - 32) & ~7;
    if (w < 64) w = width & ~7;
    const int h = SCREENSHOT_TOAST_H;
    int x = ((width - w) / 2) & ~7;
    if (x < 0) x = 0;
    int y = width > height ? 16 : 24;
    if (y + h > height) y = height > h ? height - h : 0;
    return (EpdRect){x, y, w, h};
}

static const char *result_message(app_screenshot_result_t result) {
    switch (result) {
        case APP_SCREENSHOT_OK: return "已截屏";
        case APP_SCREENSHOT_ERR_USB_ACTIVE: return "截屏失败：USB 传输中";
        case APP_SCREENSHOT_ERR_NO_CARD: return "截屏失败：未插入 TF 卡";
        default: return "截屏失败：写入失败";
    }
}

static void toast_show(app_ctx_t *ctx, const char *message) {
    if (!ctx || !ctx->fb || !ctx->hl || !message) return;
    const EpdRect area = toast_rect();
    if (area.width <= 0 || area.height <= 0) return;
    if (!toast_save_fb(ctx->fb, area)) return;

    ui_fill_round_rect(ctx->fb, area, SCREENSHOT_TOAST_RADIUS, UI_GRAY_WHITE);
    ui_draw_round_rect(ctx->fb, area, SCREENSHOT_TOAST_RADIUS, UI_GRAY_BLACK);
    ui_draw_round_rect(ctx->fb, ui_inset_rect(area, 1), SCREENSHOT_TOAST_RADIUS - 1, UI_GRAY_BLACK);
    ui_text_fixed_vc(ctx->fb, area.x + area.width / 2, area.y + area.height / 2, 22,
                     message, EPD_DRAW_ALIGN_CENTER, false);

    enum EpdDrawError err = display_refresh_area(ctx->hl, DISPLAY_REFRESH_OVERLAY, area, DISPLAY_REFRESH_DEFAULT);
    guard_draw_result(ctx->hl, err);
    if (err != EPD_DRAW_SUCCESS) {
        toast_restore_fb(ctx->fb);
        toast_free();
        display_request_full_refresh();
        return;
    }
    s_toast.active = true;
    s_toast.area = area;
    s_toast.orientation = display_orientation_get();
    s_toast.until_ms = ctx->now_ms + SCREENSHOT_TOAST_MS;
}

/* ---- 目录与命名 / Directory and filename allocation ---- */

static bool ensure_single_dir(const char *path) {
    struct stat st;
    if (stat(path, &st) == 0) return S_ISDIR(st.st_mode);
    if (mkdir(path, 0775) == 0) return true;
    return errno == EEXIST && stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static bool ensure_dir_recursive(const char *path) {
    if (!path || !path[0]) return false;
    struct stat st;
    if (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) return true;

    char buf[288];
    const size_t len = strlen(path);
    if (len >= sizeof(buf)) return false;
    memcpy(buf, path, len + 1);

    // ESP-IDF VFS 挂载点（如 /sdcard）不能直接 mkdir/stat，跳过挂载点前缀再逐级创建子目录。
    // ESP-IDF VFS mount points (e.g. /sdcard) reject bare mkdir/stat; skip past the mount prefix.
    size_t start = 1;
    if (strncmp(buf, "/sdcard/", 8) == 0) start = 8;

    for (size_t i = start; i < len; ++i) {
        if (buf[i] != '/') continue;
        buf[i] = '\0';
        if (!ensure_single_dir(buf)) {
            ESP_LOGW(TAG, "mkdir parent failed: %s (errno=%d)", buf, errno);
            return false;
        }
        buf[i] = '/';
    }
    if (!ensure_single_dir(buf)) {
        ESP_LOGW(TAG, "mkdir target failed: %s (errno=%d)", buf, errno);
        return false;
    }
    return true;
}

static bool file_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
}

static unsigned highest_sequential_number(const char *dir) {
    DIR *handle = opendir(dir);
    if (!handle) return 0;
    unsigned best = 0;
    struct dirent *entry;
    while ((entry = readdir(handle)) != NULL) {
        const char *name = entry->d_name;
        if (strncmp(name, "screenshot_", 11) != 0) continue;
        const char *digits = name + 11;
        if (!isdigit((unsigned char)digits[0])) continue;
        unsigned value = 0;
        unsigned count = 0;
        while (isdigit((unsigned char)digits[count]) && count < 7) {
            value = value * 10u + (unsigned)(digits[count] - '0');
            ++count;
        }
        // 只匹配纯序号文件名（4..7 位数字），跳过 8 位日期时间戳格式。
        // Match sequential 4..7-digit names only, skipping 8-digit date timestamps.
        if (count >= 4 && count <= 7 && strcmp(digits + count, ".png") == 0 && value > best)
            best = value;
    }
    closedir(handle);
    return best;
}

static bool pick_output_path(const char *dir, char *out, size_t cap) {
    time_t now = time(NULL);
    time_t civil = device_local_seconds(now);
    struct tm local;
    bool clock_valid = now >= 1704067200 && gmtime_r(&civil, &local) != NULL && (local.tm_year + 1900) >= 2024;
    if (clock_valid) {
        char base[48];
        snprintf(base, sizeof(base), "screenshot_%04d%02d%02d_%02d%02d%02d",
                 local.tm_year + 1900, local.tm_mon + 1, local.tm_mday,
                 local.tm_hour, local.tm_min, local.tm_sec);
        int written = snprintf(out, cap, "%s/%s.png", dir, base);
        if (written < 0 || (size_t)written >= cap) return false;
        if (!file_exists(out)) return true;
        for (unsigned suffix = 1; suffix <= 99; ++suffix) {
            written = snprintf(out, cap, "%s/%s_%u.png", dir, base, suffix);
            if (written < 0 || (size_t)written >= cap) return false;
            if (!file_exists(out)) return true;
        }
        return false;
    }
    const unsigned start = highest_sequential_number(dir) + 1u;
    for (unsigned offset = 0; offset < 100; ++offset) {
        const unsigned number = start + offset;
        int written = snprintf(out, cap, "%s/screenshot_%04u.png", dir, number);
        if (written < 0 || (size_t)written >= cap) return false;
        if (!file_exists(out)) return true;
    }
    return false;
}

/* ---- 帧缓冲读取与保存 / Framebuffer read and save ---- */

typedef struct {
    const uint8_t *fb;
    unsigned width;
} fb_reader_t;

static bool read_fb_row(void *context, unsigned y, uint8_t *packed_4bpp_row) {
    const fb_reader_t *reader = (const fb_reader_t *)context;
    const unsigned width = reader->width;
    for (unsigned x = 0; x < width; x += 2) {
        const uint8_t left = ui_read_pixel(reader->fb, (int)x, (int)y) & 0x0fu;
        const uint8_t right = x + 1 < width
            ? (ui_read_pixel(reader->fb, (int)(x + 1), (int)y) & 0x0fu) : 0u;
        packed_4bpp_row[x / 2] = (uint8_t)((left << 4) | right);
    }
    return true;
}

app_screenshot_result_t app_screenshot_save_to_dir(const char *dir, unsigned width, unsigned height,
                                                   app_screenshot_read_row_fn read_row, void *context,
                                                   char *out_path, size_t out_cap) {
    if (!dir || !dir[0] || !width || !height || !read_row) return APP_SCREENSHOT_ERR_IO;
    if (!ensure_dir_recursive(dir)) return APP_SCREENSHOT_ERR_IO;

    char final_path[288];
    char tmp_path[288];
    if (!pick_output_path(dir, final_path, sizeof(final_path))) {
        ESP_LOGW(TAG, "pick output path failed: %s", dir);
        return APP_SCREENSHOT_ERR_IO;
    }
    int tmp_len = snprintf(tmp_path, sizeof(tmp_path), "%s/%s", dir, SCREENSHOT_TMP_NAME);
    if (tmp_len < 0 || (size_t)tmp_len >= sizeof(tmp_path)) return APP_SCREENSHOT_ERR_IO;

    FILE *file = fopen(tmp_path, "wb");
    if (!file) {
        ESP_LOGW(TAG, "fopen failed: %s (errno=%d)", tmp_path, errno);
        return APP_SCREENSHOT_ERR_IO;
    }

    bool ok = image_png_encode_4bpp(file, width, height, read_row, context);
    if (!ok) {
        ESP_LOGW(TAG, "png encode failed: %ux%u", width, height);
    }
    if (ok && (fflush(file) != 0 || fsync(fileno(file)) != 0)) {
        ESP_LOGW(TAG, "flush/fsync failed: %s (errno=%d)", tmp_path, errno);
        ok = false;
    }
    if (fclose(file) != 0) {
        ESP_LOGW(TAG, "fclose failed: %s (errno=%d)", tmp_path, errno);
        ok = false;
    }
    if (ok && rename(tmp_path, final_path) != 0) {
        ESP_LOGW(TAG, "rename failed: %s -> %s (errno=%d)", tmp_path, final_path, errno);
        ok = false;
    }
    if (!ok) {
        (void)remove(tmp_path);
        return APP_SCREENSHOT_ERR_IO;
    }
    if (out_path && out_cap) {
        snprintf(out_path, out_cap, "%s", final_path);
    }
    return APP_SCREENSHOT_OK;
}

app_screenshot_result_t app_screenshot_capture(app_ctx_t *ctx) {
    if (!ctx || !ctx->fb) return APP_SCREENSHOT_ERR_NO_FB;

    // 连续截屏前先将上一条提示条的底图还原回帧缓冲，确保不把提示条截进新图。
    // Restore any active toast underlay into fb before capturing so consecutive screenshots stay clean.
    if (s_toast.active) {
        toast_restore_fb(ctx->fb);
        toast_free();
    }

    app_screenshot_result_t result = APP_SCREENSHOT_OK;
    char saved_path[288] = {0};

    if (usb_storage_active()) {
        result = APP_SCREENSHOT_ERR_USB_ACTIVE;
    } else {
        board_sd_info_t sd = {0};
        board_sd_get_info(&sd);
        if (!sd.mounted) {
            result = APP_SCREENSHOT_ERR_NO_CARD;
        } else {
            const int width = epd_rotated_display_width();
            const int height = epd_rotated_display_height();
            if (width <= 0 || height <= 0) {
                result = APP_SCREENSHOT_ERR_NO_FB;
            } else {
                fb_reader_t reader = {.fb = ctx->fb, .width = (unsigned)width};
                result = app_screenshot_save_to_dir(SCREENSHOT_DIR, (unsigned)width, (unsigned)height,
                                                    read_fb_row, &reader, saved_path, sizeof(saved_path));
            }
        }
    }

    if (result == APP_SCREENSHOT_OK) {
        ESP_LOGI(TAG, "saved %s", saved_path);
    } else {
        ESP_LOGW(TAG, "capture failed: %d", (int)result);
    }

    haptics_pulse();
    toast_show(ctx, result_message(result));
    return result;
}

void app_screenshot_toast_dismiss(app_ctx_t *ctx, bool restore_fb, bool refresh) {
    if (!s_toast.active) return;
    const EpdRect area = s_toast.area;
    const bool same_orientation = s_toast.orientation == display_orientation_get();
    if (restore_fb && ctx && ctx->fb && same_orientation) {
        toast_restore_fb(ctx->fb);
    }
    toast_free();
    if (refresh && same_orientation && ctx && ctx->hl) {
        enum EpdDrawError err = display_refresh_area(ctx->hl, DISPLAY_REFRESH_DETAIL, area, DISPLAY_REFRESH_DEFAULT);
        guard_draw_result(ctx->hl, err);
        if (err != EPD_DRAW_SUCCESS) display_request_full_refresh();
    }
}

void app_screenshot_toast_tick(app_ctx_t *ctx, const app_desc_t *current) {
    (void)current;
    if (!s_toast.active || !ctx) return;
    if (s_toast.orientation != display_orientation_get()) {
        toast_free();
        return;
    }
    if (ctx->now_ms >= s_toast.until_ms) {
        app_screenshot_toast_dismiss(ctx, true, true);
    }
}

bool app_screenshot_toast_active(void) {
    return s_toast.active;
}
