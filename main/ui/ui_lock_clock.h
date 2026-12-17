/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "epdiy.h"
typedef struct {
    bool valid;
    int hour, minute, month, day, weekday;
} ui_lock_clock_face_t;
/// 当前版式的竖屏局刷区域。/ Portrait-coordinate refresh bounds for the selected layout.
EpdRect ui_lock_clock_area(void);
/// 绘制竖屏双行或横屏单行时钟，返回时恢复绘制方向。/ Paint stacked or horizontal time and restore the drawing orientation.
void ui_lock_clock_draw(uint8_t *fb, const ui_lock_clock_face_t *face);
