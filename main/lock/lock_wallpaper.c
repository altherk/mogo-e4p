// 仅在主线程使用，锁屏出图与相册预览使用相同的顺序。/ Main-thread lock art follows the album preview order.
#include "lock_wallpaper.h"
#include "wallpaper_order.h"
#include "settings.h"
#include "ui_wallpaper.h"
#include "ui_kit.h"
#include "board_hardware.h"
#include "display.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static wallpaper_rotation_t s_pending;
static char s_path[288];
static bool s_multiple = true;
static unsigned s_revision;

unsigned lock_wallpaper_revision(void) { return s_revision; }

static bool prepare(uint8_t *fb, bool tick, int64_t shutdown_us) {
    s_path[0] = 0;
    wallpaper_rotation_t state = app_settings_rotation();
    const char *current = app_settings_wallpaper_path();
    ui_wallpaper_mode_t fit = app_settings_wallpaper_mode() == APP_WALLPAPER_MODE_FIT
        ? UI_WALLPAPER_MODE_FIT : UI_WALLPAPER_MODE_CROP;
    // 次数未满时直接复用当前缓存，不重复枚举整张卡上的壁纸。
    // Before the next count boundary, reuse the current frame without a catalogue scan.
    if (!tick && state.mode == WALL_ROTATE_COUNT && state.used && state.used < wallpaper_locks(state.count_idx) &&
        !strncasecmp(current, WALLPAPER_DIR "/", sizeof(WALLPAPER_DIR)) && ui_wallpaper_prepare_lock_mode(fb, current, fit)) {
        s_pending = state;
        ++s_pending.used;
        strlcpy(s_path, current, sizeof(s_path));
        return true;
    }
    int total = 0;
    lock_image_item_t *items = lock_images_wallpapers(&total);
    s_multiple = total > 1;
    int *indices = total ? heap_caps_malloc(sizeof(int) * total, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) : NULL;
    if (indices) {
        wallpaper_order_t order;
        wallpaper_order_begin(&order, items, total, indices, state, current);
        bool due = state.mode == WALL_ROTATE_COUNT && order.state.used >= wallpaper_locks(state.count_idx);
        bool advance = order.count && (due || (tick && !strcasecmp(items[indices[order.at]].path, current)));
        if (advance) wallpaper_order_next(&order);
        // 跨轮时排列会变，至少遍历一次完整排列；同一坏图不重复解码。
        // Cover one complete permutation across shuffle boundaries, without decoding a bad file twice.
        int limit = order.count;
        if (state.shuffle && order.state.position) limit += order.count - (int)order.state.position;
        for (int i = 0; i < limit; ++i) {
            if (shutdown_us && esp_timer_get_time() >= shutdown_us) break;
            lock_image_item_t *item = &items[indices[order.at]];
            bool same = !strcasecmp(item->path, current);
            if (item->name[0] && !(same && (tick || advance))) {
                // 定时换图不反复写入单图缓存。/ Do not churn the single-image cache on timed scans.
                bool ok = tick ? ui_wallpaper_draw_mode(fb, item->path,
                    (EpdRect){0, 0, UI_LOCK_WIDTH, UI_LOCK_HEIGHT}, fit)
                    : ui_wallpaper_prepare_lock_mode(fb, item->path, fit);
                if (ok) {
                    s_pending = order.state;
                    if (state.mode == WALL_ROTATE_COUNT) ++s_pending.used;
                    strlcpy(s_path, item->path, sizeof(s_path));
                    break;
                }
                item->name[0] = 0;
            }
            wallpaper_order_next(&order);
        }
        // 只有当前图可用时固定显示，不再安排定时扫描。/ Keep the sole working image without scheduling more scans.
        if (!s_path[0]) {
            s_multiple = false;
            if (advance && !tick && ui_wallpaper_prepare_lock_mode(fb, current, fit)) {
                s_pending = state;
                strlcpy(s_path, current, sizeof(s_path));
            }
        }
    }
    free(indices);
    free(items);
    return s_path[0] != 0;
}
bool lock_wallpaper_prepare(uint8_t *fb) {
    return prepare(fb, false, 0);
}
void lock_wallpaper_presented(void) {
    if (!s_path[0]) return;
    (void)app_settings_save_rotation(s_pending, s_path);
    s_path[0] = 0;
}
int64_t lock_wallpaper_interval_us(void) {
    wallpaper_rotation_t state = app_settings_rotation();
    return s_multiple && app_settings_lock_style() == 1 && state.mode == WALL_ROTATE_TIME
        ? INT64_C(60000000) * wallpaper_minutes(state.time_idx) : 0;
}
void lock_wallpaper_tick(EpdiyHighlevelState *hl, int64_t shutdown_us) {
    // 推屏成功前保留原图，失败时仍能恢复密码背景。/ Preserve the PIN backdrop until the scan succeeds.
    uint8_t *fb = epd_hl_get_framebuffer(hl);
    const size_t bytes = (size_t)epd_width() * epd_height() / 2;
    uint8_t *previous = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!previous) return;
    memcpy(previous, fb, bytes);
    bool painted = false;
    if (board_ioe_wake() == ESP_OK && prepare(fb, true, shutdown_us) &&
        (!shutdown_us || esp_timer_get_time() < shutdown_us)) {
        epd_poweron();
        enum EpdDrawError result = app_settings_wallpaper_fast(false, 1)
            ? update_display_full_clean_once(hl) : update_display_full_clean(hl);
        epd_poweroff();
        painted = result == EPD_DRAW_SUCCESS;
    }
    (void)board_ioe_sleep(false);
    if (painted) {
        ++s_revision;
        lock_wallpaper_presented();
    } else {
        s_path[0] = 0;
        memcpy(fb, previous, bytes);
    }
    free(previous);
}
