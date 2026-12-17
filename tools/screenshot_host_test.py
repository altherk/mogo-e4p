#!/usr/bin/env python3
"""中文：验证流式 4-bit 灰度 PNG 编码、pictures/screenshot 自动建目录与防撞命名、
异常门控以及顶部非阻塞提示条底图恢复与连续截屏防污染。
English: Verify streaming 4-bit grayscale PNG encoding, pictures/screenshot directory/naming,
error gates, and non-blocking top toast save/restore without polluting consecutive captures.
"""
from pathlib import Path
import subprocess
import tempfile
from PIL import Image
from run_reader_baseline import toolchain

ROOT = Path(__file__).resolve().parents[1]

STUB_SOURCE = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app_screenshot.h"
#include "board_sd.h"
#include "display.h"
#include "display_orientation.h"
#include "display_refresh.h"
#include "haptics.h"
#include "ui_kit.h"
#include "usb_storage.h"

/* ---- 可控硬件/显示替身 / Controllable hardware & display stubs ---- */
static bool s_usb_active;
static bool s_sd_mounted = true;
static unsigned s_haptic_pulses;
static unsigned s_refresh_calls;
static display_refresh_intent_t s_last_intent;
static EpdRect s_last_area;
static unsigned s_full_refresh_requests;
static display_orientation_t s_orientation = DISPLAY_ORIENTATION_PORTRAIT;
static char s_last_toast_text[128];

bool usb_storage_active(void) { return s_usb_active; }
void board_sd_get_info(board_sd_info_t *info) {
    memset(info, 0, sizeof(*info));
    info->present = s_sd_mounted;
    info->mounted = s_sd_mounted;
}
void haptics_pulse(void) { ++s_haptic_pulses; }
display_orientation_t display_orientation_get(void) { return s_orientation; }
void display_orientation_set(display_orientation_t o) { s_orientation = o; }
int epd_rotated_display_width(void) {
    return (s_orientation == DISPLAY_ORIENTATION_RIGHT || s_orientation == DISPLAY_ORIENTATION_LEFT) ? 1216 : 684;
}
int epd_rotated_display_height(void) {
    return (s_orientation == DISPLAY_ORIENTATION_RIGHT || s_orientation == DISPLAY_ORIENTATION_LEFT) ? 684 : 1216;
}
void epd_draw_pixel(int x, int y, uint8_t color, uint8_t *fb) {
    int w = epd_rotated_display_width(), h = epd_rotated_display_height();
    if (x < 0 || y < 0 || x >= w || y >= h) return;
    size_t idx = ((size_t)y * (size_t)w + (size_t)x) / 2u;
    uint8_t nib = (uint8_t)(color >> 4);
    if (x & 1) fb[idx] = (uint8_t)((fb[idx] & 0x0fu) | (nib << 4));
    else fb[idx] = (uint8_t)((fb[idx] & 0xf0u) | nib);
}
uint8_t ui_read_pixel(const uint8_t *fb, int x, int y) {
    int w = epd_rotated_display_width(), h = epd_rotated_display_height();
    if (x < 0 || y < 0 || x >= w || y >= h) return 15;
    size_t idx = ((size_t)y * (size_t)w + (size_t)x) / 2u;
    return (x & 1) ? (uint8_t)(fb[idx] >> 4) : (uint8_t)(fb[idx] & 0x0fu);
}
EpdRect ui_inset_rect(EpdRect r, int inset) {
    return (EpdRect){r.x + inset, r.y + inset, r.width - 2 * inset, r.height - 2 * inset};
}
void ui_fill_round_rect(uint8_t *fb, EpdRect r, int radius, uint8_t gray) {
    (void)radius;
    for (int y = r.y; y < r.y + r.height; ++y)
        for (int x = r.x; x < r.x + r.width; ++x)
            epd_draw_pixel(x, y, gray, fb);
}
void ui_draw_round_rect(uint8_t *fb, EpdRect r, int radius, uint8_t gray) {
    (void)radius;
    for (int x = r.x; x < r.x + r.width; ++x) {
        epd_draw_pixel(x, r.y, gray, fb);
        epd_draw_pixel(x, r.y + r.height - 1, gray, fb);
    }
    for (int y = r.y; y < r.y + r.height; ++y) {
        epd_draw_pixel(r.x, y, gray, fb);
        epd_draw_pixel(r.x + r.width - 1, y, gray, fb);
    }
}
void ui_text_fixed_vc(uint8_t *fb, int x, int y, int px, const char *text,
                      enum EpdDrawFlags align, bool bold) {
    (void)fb; (void)x; (void)y; (void)px; (void)align; (void)bold;
    snprintf(s_last_toast_text, sizeof(s_last_toast_text), "%s", text ? text : "");
}
enum EpdDrawError display_refresh_area(EpdiyHighlevelState *hl, display_refresh_intent_t intent,
                                       EpdRect area, unsigned flags) {
    (void)hl; (void)flags;
    ++s_refresh_calls;
    s_last_intent = intent;
    s_last_area = area;
    return EPD_DRAW_SUCCESS;
}
void guard_draw_result(EpdiyHighlevelState *hl, enum EpdDrawError err) { (void)hl; (void)err; }
void display_request_full_refresh(void) { ++s_full_refresh_requests; }

static uint8_t pattern_nibble(unsigned x, unsigned y) {
    return (uint8_t)(((x * 7u) + (y * 13u) + ((x >> 4) ^ (y >> 3))) & 0x0fu);
}

static bool pattern_row(void *ctx, unsigned y, uint8_t *row) {
    unsigned width = *(const unsigned *)ctx;
    for (unsigned x = 0; x < width; x += 2) {
        uint8_t left = pattern_nibble(x, y);
        uint8_t right = x + 1 < width ? pattern_nibble(x + 1, y) : 0u;
        row[x / 2] = (uint8_t)((left << 4) | right);
    }
    return true;
}

static void fill_fb_pattern(uint8_t *fb) {
    int w = epd_rotated_display_width(), h = epd_rotated_display_height();
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            epd_draw_pixel(x, y, (uint8_t)(pattern_nibble((unsigned)x, (unsigned)y) << 4), fb);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    const char *root = argv[1];
    char shot_dir[256];
    snprintf(shot_dir, sizeof(shot_dir), "%s/pictures/screenshot", root);

    // 1. 竖屏、横屏、奇数宽度编码与同秒防撞。/ Portrait, landscape, odd-width encoding and collision handling.
    char p1[288] = {0}, p2[288] = {0}, p3[288] = {0};
    unsigned w1 = 684;
    assert(app_screenshot_save_to_dir(shot_dir, w1, 1216, pattern_row, &w1, p1, sizeof(p1)) == APP_SCREENSHOT_OK);
    unsigned w2 = 1216;
    assert(app_screenshot_save_to_dir(shot_dir, w2, 684, pattern_row, &w2, p2, sizeof(p2)) == APP_SCREENSHOT_OK);
    unsigned w3 = 33;
    assert(app_screenshot_save_to_dir(shot_dir, w3, 19, pattern_row, &w3, p3, sizeof(p3)) == APP_SCREENSHOT_OK);
    assert(strcmp(p1, p2) != 0 && strcmp(p2, p3) != 0 && strcmp(p1, p3) != 0);
    printf("FILES|%s|%s|%s\n", p1, p2, p3);

    // 2. 完整 capture 流程：USB / 无卡门控、震动、顶部提示条与 1.2s 底图恢复、连拍防污染。
    const size_t fb_bytes = (size_t)684u * 1216u / 2u;
    uint8_t *fb = malloc(fb_bytes);
    uint8_t *clean = malloc(fb_bytes);
    assert(fb && clean);
    EpdiyHighlevelState hl = {0};
    app_ctx_t ctx = {.hl = &hl, .fb = fb, .now_ms = 5000};

    s_orientation = DISPLAY_ORIENTATION_PORTRAIT;
    fill_fb_pattern(fb);
    memcpy(clean, fb, fb_bytes);

    // USB 占用门控 / USB active gate
    s_usb_active = true;
    assert(app_screenshot_capture(&ctx) == APP_SCREENSHOT_ERR_USB_ACTIVE);
    assert(s_haptic_pulses == 1 && app_screenshot_toast_active());
    assert(strcmp(s_last_toast_text, "截屏失败：USB 传输中") == 0);
    assert(memcmp(fb, clean, fb_bytes) != 0); // toast drawn into fb
    ctx.now_ms = 6199;
    app_screenshot_toast_tick(&ctx, NULL);
    assert(app_screenshot_toast_active());
    ctx.now_ms = 6200;
    app_screenshot_toast_tick(&ctx, NULL);
    assert(!app_screenshot_toast_active());
    assert(memcmp(fb, clean, fb_bytes) == 0); // exact underlay restored!

    // 无 TF 卡门控 / Unmounted TF gate
    s_usb_active = false;
    s_sd_mounted = false;
    assert(app_screenshot_capture(&ctx) == APP_SCREENSHOT_ERR_NO_CARD);
    assert(s_haptic_pulses == 2 && app_screenshot_toast_active());
    assert(strcmp(s_last_toast_text, "截屏失败：未插入 TF 卡") == 0);
    app_screenshot_toast_dismiss(&ctx, true, true);
    assert(!app_screenshot_toast_active() && memcmp(fb, clean, fb_bytes) == 0);

    // 正常截屏 + 提示条尚未消失时连拍（验证不把提示条截进第二张图）
    // Normal capture + back-to-back capture while toast is active (second PNG must stay toast-free)
    s_sd_mounted = true;
    char live_dir[256];
    snprintf(live_dir, sizeof(live_dir), "%s/live", root);
    // 直接通过宏重定向的 SCREENSHOT_DIR 验证 app_screenshot_capture 真实落盘与连续防污染
    ctx.now_ms = 10000;
    assert(app_screenshot_capture(&ctx) == APP_SCREENSHOT_OK);
    assert(app_screenshot_toast_active() && strcmp(s_last_toast_text, "已截屏") == 0);
    assert(memcmp(fb, clean, fb_bytes) != 0); // toast is on screen now
    // 立刻连拍第二张：内部须先恢复底图再编码！
    ctx.now_ms = 10100;
    assert(app_screenshot_capture(&ctx) == APP_SCREENSHOT_OK);
    assert(app_screenshot_toast_active());
    ctx.now_ms = 11300;
    app_screenshot_toast_tick(&ctx, NULL);
    assert(!app_screenshot_toast_active() && memcmp(fb, clean, fb_bytes) == 0);

    // 横屏下截屏与提示条恢复 / Landscape capture & toast restore
    s_orientation = DISPLAY_ORIENTATION_RIGHT;
    fill_fb_pattern(fb);
    memcpy(clean, fb, fb_bytes);
    ctx.now_ms = 20000;
    assert(app_screenshot_capture(&ctx) == APP_SCREENSHOT_OK);
    assert(app_screenshot_toast_active());
    assert(s_last_area.x >= 0 && s_last_area.x + s_last_area.width <= 1216);
    assert(s_last_area.y >= 0 && s_last_area.y + s_last_area.height <= 684);
    ctx.now_ms = 21200;
    app_screenshot_toast_tick(&ctx, NULL);
    assert(!app_screenshot_toast_active() && memcmp(fb, clean, fb_bytes) == 0);

    free(fb);
    free(clean);
    puts("C_TESTS_OK");
    return 0;
}
'''


def pattern_gray8(x: int, y: int) -> int:
    nib = ((x * 7) + (y * 13) + ((x >> 4) ^ (y >> 3))) & 0x0F
    return nib * 17


def verify_png(path: Path, expected_w: int, expected_h: int) -> None:
    with Image.open(path) as img:
        assert img.format == "PNG", f"expected PNG, got {img.format}"
        assert img.size == (expected_w, expected_h), f"expected {(expected_w, expected_h)}, got {img.size}"
        gray = img.convert("L")
        pixels = gray.load()
        for y in range(expected_h):
            for x in range(expected_w):
                got = pixels[x, y]
                want = pattern_gray8(x, y)
                if got != want:
                    raise AssertionError(f"{path.name} pixel ({x},{y}): got {got}, want {want}")


def main() -> None:
    with tempfile.TemporaryDirectory(prefix="screenshot-host-") as directory:
        work = Path(directory)
        live_dir = work / "live_sd" / "pictures" / "screenshot"
        # Minimal stub headers for ESP-IDF & display/haptics types
        (work / "esp_log.h").write_text("#pragma once\n#define ESP_LOGI(...) ((void)0)\n#define ESP_LOGW(...) ((void)0)\n")
        (work / "esp_err.h").write_text("#pragma once\ntypedef int esp_err_t;\n#define ESP_OK 0\n")
        (work / "epdiy.h").write_text(
            "#pragma once\n#include <stdint.h>\n"
            "typedef struct { int x, y, width, height; } EpdRect;\n"
            "enum EpdDrawFlags { EPD_DRAW_ALIGN_LEFT = 0, EPD_DRAW_ALIGN_CENTER = 1, EPD_DRAW_ALIGN_RIGHT = 2 };\n"
            "enum EpdDrawError { EPD_DRAW_SUCCESS = 0, EPD_DRAW_FAILED = 1 };\n"
            "int epd_rotated_display_width(void);\nint epd_rotated_display_height(void);\n"
            "void epd_draw_pixel(int x, int y, uint8_t color, uint8_t *fb);\n"
        )
        (work / "epd_highlevel.h").write_text("#pragma once\ntypedef struct EpdiyHighlevelState { int unused; } EpdiyHighlevelState;\n")
        (work / "app.h").write_text(
            "#pragma once\n#include <stdbool.h>\n#include <stdint.h>\n#include \"epdiy.h\"\n#include \"epd_highlevel.h\"\n"
            "typedef EpdiyHighlevelState display_state_t;\n"
            "typedef struct { display_state_t *hl; uint8_t *fb; int64_t now_ms; } app_ctx_t;\n"
            "typedef struct { const char *title; } app_desc_t;\n"
        )
        (work / "board_sd.h").write_text(
            "#pragma once\n#include <stdbool.h>\ntypedef struct { bool present, mounted; } board_sd_info_t;\n"
            "void board_sd_get_info(board_sd_info_t *info);\n"
        )
        (work / "usb_storage.h").write_text("#pragma once\n#include <stdbool.h>\nbool usb_storage_active(void);\n")
        (work / "haptics.h").write_text("#pragma once\nvoid haptics_pulse(void);\n")
        (work / "display_orientation.h").write_text(
            "#pragma once\ntypedef enum { DISPLAY_ORIENTATION_PORTRAIT, DISPLAY_ORIENTATION_RIGHT, "
            "DISPLAY_ORIENTATION_INVERTED, DISPLAY_ORIENTATION_LEFT } display_orientation_t;\n"
            "display_orientation_t display_orientation_get(void);\nvoid display_orientation_set(display_orientation_t o);\n"
        )
        (work / "display.h").write_text(
            "#pragma once\n#include \"epdiy.h\"\n#include \"epd_highlevel.h\"\n"
            "void guard_draw_result(EpdiyHighlevelState *hl, enum EpdDrawError err);\n"
            "void display_request_full_refresh(void);\n"
        )
        (work / "display_refresh.h").write_text(
            "#pragma once\n#include \"epdiy.h\"\n#include \"epd_highlevel.h\"\n"
            "typedef enum { DISPLAY_REFRESH_OVERLAY, DISPLAY_REFRESH_DETAIL } display_refresh_intent_t;\n"
            "#define DISPLAY_REFRESH_DEFAULT 0u\n"
            "enum EpdDrawError display_refresh_area(EpdiyHighlevelState *hl, display_refresh_intent_t intent, EpdRect area, unsigned flags);\n"
        )
        (work / "ui_kit.h").write_text(
            "#pragma once\n#include <stdbool.h>\n#include <stdint.h>\n#include \"epdiy.h\"\n"
            "#define UI_GRAY_BLACK 0x00\n#define UI_GRAY_WHITE 0xf0\n"
            "uint8_t ui_read_pixel(const uint8_t *fb, int x, int y);\n"
            "EpdRect ui_inset_rect(EpdRect r, int inset);\n"
            "void ui_fill_round_rect(uint8_t *fb, EpdRect r, int radius, uint8_t gray);\n"
            "void ui_draw_round_rect(uint8_t *fb, EpdRect r, int radius, uint8_t gray);\n"
            "void ui_text_fixed_vc(uint8_t *fb, int x, int y, int px, const char *text, enum EpdDrawFlags align, bool bold);\n"
        )

        # Redirect SCREENSHOT_DIR in a local copy of app_screenshot.c to temp directory for capture() tests
        app_shot_src = (ROOT / "main/app/app_screenshot.c").read_text(encoding="utf-8")
        app_shot_src = app_shot_src.replace(
            '#define SCREENSHOT_DIR "/sdcard/pictures/screenshot"',
            f'#define SCREENSHOT_DIR "{live_dir.as_posix()}"',
        )
        shot_c = work / "app_screenshot_test_copy.c"
        shot_c.write_text(app_shot_src, encoding="utf-8")
        harness_c = work / "harness.c"
        harness_c.write_text(STUB_SOURCE, encoding="utf-8")

        env, compiler = toolchain(work)
        binary = work / "screenshot_test"
        subprocess.run(
            compiler + [
                "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-g",
                "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                f"-I{work}", f"-I{ROOT / 'main/app'}", f"-I{ROOT / 'main/image'}",
                str(ROOT / "main/time/device_zone.c"), str(harness_c), str(shot_c), str(ROOT / "main/image/image_png_encode.c"),
                "-lz", "-o", str(binary),
            ],
            env=env, check=True,
        )
        result = subprocess.run([str(binary), str(work)], env=env, capture_output=True, text=True, check=True)
        assert "C_TESTS_OK" in result.stdout, result.stdout
        files_line = next(line for line in result.stdout.splitlines() if line.startswith("FILES|"))
        _, p1, p2, p3 = files_line.split("|")
        verify_png(Path(p1), 684, 1216)
        verify_png(Path(p2), 1216, 684)
        verify_png(Path(p3), 33, 19)

        # Verify live captures (2 portrait including consecutive while toast active + 1 landscape) and no temp files!
        live_pngs = sorted(live_dir.glob("*.png"))
        assert len(live_pngs) == 3, f"expected 3 live PNGs, got {live_pngs}"
        assert not list(live_dir.glob(".*tmp*")), "temporary file leaked"
        verify_png(live_pngs[0], 684, 1216)
        verify_png(live_pngs[1], 684, 1216)  # consecutive capture while toast active: MUST be 100% clean!
        verify_png(live_pngs[2], 1216, 684)  # landscape capture

    print("PASS: 4-bit grayscale PNG encode/decode pixel-exact across portrait/landscape/odd widths, directory/collision naming, USB/SD error gates, toast restore and consecutive capture isolation")


if __name__ == "__main__":
    main()
