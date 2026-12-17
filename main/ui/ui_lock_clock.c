/* SPDX-License-Identifier: Apache-2.0
 * 中文：确认稿的数字位图与固件电量，不读时间、不切字体。/ Approved digit masks and firmware battery; no clock IO or font switching.
 */
#include "../ui/ui_locale.h"
#include "ui_lock_clock.h"
#include "ui_kit.h"
#include "display_orientation.h"
#include "settings.h"
#include "ui_nav.h"
#include "ttf_font.h"
#include "assets/clock_digits.h"
#include <stdio.h>

EpdRect ui_lock_clock_area(void) {
    // 清底和推屏均用竖屏坐标；横屏内容在 x=128..1087、y=156..555 以内。
    // Clear and present in portrait coordinates; landscape ink fits x=128..1087, y=156..555.
    return app_settings_clock_landscape() ? (EpdRect){128,128,400,960} : (EpdRect){160,288,384,672};
}
static void mask_draw(uint8_t *fb, const clock_digit_t *glyph, int x, int top) {
    unsigned pixel = 0;
    for (unsigned i = 0; i < glyph->length; ++i) {
        const uint8_t run = clock_digit_runs[glyph->offset + i];
        for (unsigned j = 0; j < (unsigned)(run >> 4) + 1; ++j, ++pixel)
            epd_draw_pixel(x + (int)(pixel % glyph->width), top + (int)(pixel / glyph->width),
                           (uint8_t)((run & 15) << 4), fb);
    }
}
static void digit_draw(uint8_t *fb, unsigned digit, int column, int baseline) {
    const clock_digit_t *glyph = &clock_digits[digit];
    const int left = (684 - (CLOCK_DIGIT_CELL * 2 + CLOCK_DIGIT_TRACKING)) / 2;
    const int x = left + column * (CLOCK_DIGIT_CELL + CLOCK_DIGIT_TRACKING) +
                  (CLOCK_DIGIT_CELL - glyph->width) / 2;
    mask_draw(fb, glyph, x, baseline + glyph->top);
}
static int text_width(int px, const char *text, int tracking) {
    unsigned count = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p)
        if ((*p & 0xc0) != 0x80) ++count;
    return ttf_text_width_px(px, text) + ((int)count - 1) * tracking;
}
static void centered(uint8_t *fb, int baseline, int em, const char *text, int tracking) {
    int px = ttf_em_height_px(em), width;
    do {
        width = text_width(px, text, tracking);
        if (width <= 360) break;
    } while (--px > 0);
    if (px <= 0) return;
    ttf_draw_text_px_spaced(fb,(684-width)/2,baseline,px,text,tracking,0,15);
}
static void landscape_draw(uint8_t *fb, const ui_lock_clock_face_t *face, const char *date, const char *day) {
    const int centers[] = {253, 457, 759, 963};
    const int digits[] = {face->hour / 10, face->hour % 10, face->minute / 10, face->minute % 10};
    for (int i = 0; i < 4; ++i) {
        if (face->valid) {
            const clock_digit_t *g = &clock_digits[CLOCK_LANDSCAPE_BASE + digits[i]];
            mask_draw(fb, g, centers[i] - g->width / 2, 296 - g->height / 2);
        } else {
            ui_fill_rect_fast((EpdRect){centers[i] - 63, 282, 126, 28}, UI_GRAY_BLACK, fb);
        }
    }
    const clock_digit_t *colon = &clock_digits[CLOCK_COLON];
    mask_draw(fb, colon, 608 - colon->width / 2, 296 - colon->height / 2);

    // 同行排版，按实际字宽居中，给充电图标留出固定空间。
    // Center the row by measured advances, reserving space for the charging icon.
    int px = ttf_em_height_px(32), width, date_width;
    do {
        date_width = text_width(px, date, 2);
        width = date_width + (day ? 40 + text_width(px, day, 3) : 0) + 40 + 44;
        if (width <= 920) break;
    } while (--px > 0);
    int x = (1216 - width) / 2;
    if (px > 0) {
        ttf_draw_text_px_spaced(fb, x, 504, px, date, 2, 0, 15);
        if (day) ttf_draw_text_px_spaced(fb, x + date_width + 40, 504, px, day, 3, 0, 15);
    }
    ui_nav_battery_draw(fb, x + width - 44, 493);
}
void ui_lock_clock_draw(uint8_t *fb, const ui_lock_clock_face_t *face) {
    if (!fb || !face) return;
    ui_fill_rect_fast(ui_lock_clock_area(),UI_GRAY_WHITE,fb);
    static const char *const weekdays[] = {"星期日","星期一","星期二","星期三","星期四","星期五","星期六"};
    char date[32];
    if (face->valid) snprintf(date, sizeof(date), ui_tr("%02d 月 %02d 日"), face->month, face->day);
    const char *day = face->valid ? ui_tr(weekdays[face->weekday % 7]) : NULL;
    if (app_settings_clock_landscape()) {
        // 只旋转本次绘制，缩图、密码页与局刷仍使用原方向。/ Rotate only the paint pass, not previews, PIN or presentation.
        display_orientation_t saved = display_orientation_get();
        display_orientation_set((display_orientation_t)((saved + 1) & 3));
        landscape_draw(fb, face, face->valid ? date : ui_tr("请先校准时间"), day);
        display_orientation_set(saved);
        return;
    }
    if (face->valid) {
        digit_draw(fb,(unsigned)face->hour/10,0,480);
        digit_draw(fb,(unsigned)face->hour%10,1,480);
        digit_draw(fb,(unsigned)face->minute/10,0,688);
        digit_draw(fb,(unsigned)face->minute%10,1,688);
        centered(fb,800,30,date,3);
        centered(fb,857,26,day,4);
    } else {
        for (int row = 0; row < 2; ++row) for (int column = 0; column < 2; ++column)
            ui_fill_rect_fast((EpdRect){222+column*151,392+row*208,88,20},UI_GRAY_BLACK,fb);
        centered(fb,800,26,ui_tr("请先校准时间"),2);
    }
    ui_nav_battery_draw(fb,322,914);
}
