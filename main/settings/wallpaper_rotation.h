// 本机待机轮换偏好与已显示进度。/ Local standby rotation preferences and presented progress.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    WALL_ROTATE_OFF,   ///< 固定图片 / Fixed image
    WALL_ROTATE_COUNT, ///< 按锁屏次数 / By lock count
    WALL_ROTATE_TIME,  ///< 按连续锁屏时长 / By uninterrupted lock time
} wallpaper_rotation_mode_t;

typedef struct {
    uint8_t mode;       ///< 轮换方式 / Rotation mode
    uint8_t count_idx;  ///< 次数档 / Count preset
    uint8_t time_idx;   ///< 时长档 / Duration preset
    uint8_t shuffle;    ///< 打乱顺序 / Shuffled order
    uint8_t used;       ///< 本图已成功锁屏次数 / Successful locks on this image
    uint32_t seed;      ///< 本轮洗牌种子 / Shuffle seed for this cycle
    uint32_t position;  ///< 本轮已前进张数 / Steps taken in this cycle
} wallpaper_rotation_t;

#define WALL_ROTATION_DEFAULT ((wallpaper_rotation_t){.time_idx = 2, .shuffle = 1})
#define WALLPAPER_DIR "/sdcard/pictures/wallpapers"

/// 两种档位分别记忆。/ Preserve the two presets independently.
static inline unsigned wallpaper_locks(unsigned index) {
    static const uint8_t counts[] = {1, 2, 3, 5, 10};
    return counts[index];
}
static inline unsigned wallpaper_minutes(unsigned index) {
    static const uint8_t minutes[] = {5, 15, 30, 60, 120};
    return minutes[index];
}

/// 仅由主线程读取；不会触发存储访问。/ Main-thread snapshot without storage I/O.
wallpaper_rotation_t app_settings_rotation(void);
/// 开启时同时选中待机自定义图片；关闭时允许保留当前样式。/ Enabling selects custom standby art; disabling preserves the style.
bool app_settings_save_rotation(wallpaper_rotation_t value, const char *path);
