// 阅读线的五档参数；索引顺序也是备份与预设的存储顺序。/ Five-level guide controls in backup and preset wire order.
#pragma once
#include <stdint.h>

typedef enum {
    BOOK_GUIDE_INK,          ///< 日间深浅 / Daytime ink
    BOOK_GUIDE_DASH_LENGTH,  ///< 短横长度 / Dash length
    BOOK_GUIDE_DASH_DENSITY, ///< 虚线密度 / Dash density
    BOOK_GUIDE_DOT_SIZE,     ///< 圆点直径 / Dot diameter
    BOOK_GUIDE_DOT_DENSITY,  ///< 点线密度 / Dot density
    BOOK_GUIDE_FIELDS
} book_guide_field_t;

typedef struct {
    uint8_t level[BOOK_GUIDE_FIELDS]; ///< 从浅到深、从小到大、从疏到密，0..4。/ Light to dark, small to large, sparse to dense, 0..4.
} book_guide_t;

/// 旧版为深灰、15+9 像素虚线和 2+11 像素点线。/ Legacy dark gray, 15+9 px dashes and 2+11 px dots.
#define BOOK_GUIDE_DEFAULT {{3, 2, 2, 0, 2}}
#define BOOK_GUIDE_LEVELS 5

/// 非法档位回退至对应旧值。/ Fall back to legacy values for invalid levels.
static inline book_guide_t book_guide_normalize(book_guide_t guide) {
    const book_guide_t defaults = BOOK_GUIDE_DEFAULT;
    for (int i = 0; i < BOOK_GUIDE_FIELDS; ++i)
        if (guide.level[i] >= BOOK_GUIDE_LEVELS) guide.level[i] = defaults.level[i];
    return guide;
}

/// 归一化档位对应的墨色、长度或净间距（像素）。/ Ink, size or clear gap in pixels for a normalized level.
static inline uint8_t book_guide_value(book_guide_field_t field, unsigned level) {
    static const uint8_t values[BOOK_GUIDE_FIELDS][BOOK_GUIDE_LEVELS] = {
        [BOOK_GUIDE_INK] = {0xc0, 0x90, 0x60, 0x30, 0x00},
        [BOOK_GUIDE_DASH_LENGTH] = {5, 10, 15, 20, 25},
        [BOOK_GUIDE_DASH_DENSITY] = {25, 16, 9, 6, 3},
        [BOOK_GUIDE_DOT_SIZE] = {2, 3, 4, 5, 6},
        [BOOK_GUIDE_DOT_DENSITY] = {23, 16, 11, 7, 4},
    };
    return values[field][level];
}
