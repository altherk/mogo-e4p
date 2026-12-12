#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "settings/reader_presets.h"

typedef struct {
    void *context;
    bool (*has_body)(void);
    void (*preview)(const reader_preset_t *preset);
    bool (*rebuild)(void *context,size_t anchor,bool reload_chapter);
    void (*finish)(void);
    void (*checkpoint)(void);
    void (*release_images)(void);
} reader_preset_apply_ops_t;

typedef enum {
    READER_PRESET_APPLIED,
    READER_PRESET_LAYOUT_FAILED,
    READER_PRESET_SAVE_FAILED,
    READER_PRESET_SAVE_UNCERTAIN,
} reader_preset_apply_status_t;

typedef struct {
    reader_preset_apply_status_t status;
    bool restored;
    bool font_available;
    bool background_available;
    bool night_locked;
} reader_preset_apply_result_t;

/// 试排并提交日间偏好。失败时恢复原设置；原页也无法重建时由页面关闭会话。
/// Trial then commit daytime preferences. Restore the old settings on failure; the page closes if its old layout cannot be rebuilt.
reader_preset_apply_result_t reader_preset_apply(reader_preset_t *target,size_t anchor,bool night,
                                                bool can_reload_embedded,bool embedded_active,
                                                const reader_preset_apply_ops_t *ops);
