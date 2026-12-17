// 预览和实际出图共用的目录游标。/ Shared catalogue cursor for previews and lock frames.
#pragma once
#include "lock_style_images.h"
#include "../settings/wallpaper_rotation.h"

typedef struct {
    const lock_image_item_t *items; ///< 借用有序目录 / Borrowed sorted catalogue
    int total;                      ///< 原始目录大小 / Unfiltered count
    int *indices;                   ///< 调用方提供的工作区 / Caller-owned scratch space
    int count;                      ///< 壁纸数量 / Eligible wallpapers
    int at;                         ///< 当前顺序下标 / Index into this permutation
    wallpaper_rotation_t state;     ///< 仅出图成功后持久化 / Commit only after presentation
} wallpaper_order_t;

/// 工作区至少有 total 个整数；不修改相册。/ Supply at least total integers; the album stays unmodified.
void wallpaper_order_begin(wallpaper_order_t *order, const lock_image_item_t *items, int total,
                           int *indices, wallpaper_rotation_t state, const char *current);
/// 非空目录前进一步。/ Advance a nonempty catalogue by one image.
void wallpaper_order_next(wallpaper_order_t *order);
