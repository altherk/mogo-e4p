#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 chopper1026
# SPDX-License-Identifier: GPL-3.0-only
"""中文：验证 FatFs 粘性读错后由字体所有者完整重载、回滚、失败冷却、缺字占位与预绘作废。
English: Verify owner-side reload, rollback, cooldown, fallback advances and prefetch invalidation after sticky FatFs read errors.
"""
import os
import platform
import struct
import subprocess
import tempfile
from pathlib import Path

from fontTools.ttLib import TTFont
from reader_title_style_preview import ROOT, FONT, write_shims


TEST = r'''
#include "book_layout.h"
#include "ttf_font.h"
#include "esp_heap_caps.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int64_t s_now_us = 1000000;
int64_t esp_timer_get_time(void) { return s_now_us; }

void *heap_caps_malloc(size_t n, int caps) { (void)caps; return malloc(n); }
void *heap_caps_calloc(size_t n, size_t s, int caps) { (void)caps; return calloc(n, s); }
void *heap_caps_realloc(void *p, size_t n, int caps) { (void)caps; return realloc(p, n); }
void heap_caps_free(void *p) { free(p); }
size_t heap_caps_get_free_size(int c) { (void)c; return 8u * 1024u * 1024u; }
size_t heap_caps_get_largest_free_block(int c) { (void)c; return 8u * 1024u * 1024u; }

// 模拟 ESP-IDF FatFs 的粘性 fp->err：某个 fd 一旦出现读错，关闭并重新 open 前所有 lseek/read 一律返回 EIO。
// Emulate ESP-IDF FatFs sticky fp->err: once an fd fails a read, every later lseek/read returns EIO until close + reopen.
#define MAX_TRACKED_FD 256
static bool s_fd_poisoned[MAX_TRACKED_FD];
static int s_fail_next_reads;
static int s_fail_reads_after_offset;
static int s_fail_next_fstats;
static bool s_fail_all_opens;
static bool s_fail_all_reads;
static int64_t s_open_fail_delay_us;
static int64_t s_read_fail_delay_us;
static const char *s_redirect_open_path;
static unsigned s_open_calls;
static unsigned s_close_calls;
static unsigned s_seek_end_calls;

static void reset_io_faults(void) {
    s_fail_next_reads = 0;
    s_fail_reads_after_offset = -1;
    s_fail_next_fstats = 0;
    s_fail_all_opens = false;
    s_fail_all_reads = false;
    s_open_fail_delay_us = 0;
    s_read_fail_delay_us = 0;
    s_redirect_open_path = NULL;
}

int recovery_open(const char *path, int flags, ...) {
    (void)flags;
    ++s_open_calls;
    if (s_fail_all_opens) {
        s_now_us += s_open_fail_delay_us;
        errno = EIO;
        return -1;
    }
    const char *actual = s_redirect_open_path ? s_redirect_open_path : path;
    int fd = open(actual, O_RDONLY);
    if (fd >= 0 && fd < MAX_TRACKED_FD) s_fd_poisoned[fd] = false;
    return fd;
}

int recovery_close(int fd) {
    ++s_close_calls;
    if (fd >= 0 && fd < MAX_TRACKED_FD) s_fd_poisoned[fd] = false;
    return close(fd);
}

int recovery_fstat(int fd, struct stat *st) {
    if (s_fail_next_fstats > 0) {
        --s_fail_next_fstats;
        errno = EIO;
        return -1;
    }
    return fstat(fd, st);
}

off_t recovery_lseek(int fd, off_t offset, int whence) {
    if (whence == SEEK_END) ++s_seek_end_calls;
    if (fd >= 0 && fd < MAX_TRACKED_FD && s_fd_poisoned[fd]) {
        errno = EIO;
        return -1;
    }
    return lseek(fd, offset, whence);
}

ssize_t recovery_read(int fd, void *dst, size_t n) {
    if (fd >= 0 && fd < MAX_TRACKED_FD && s_fd_poisoned[fd]) {
        errno = EIO;
        return -1;
    }
    off_t cur = lseek(fd, 0, SEEK_CUR);
    bool offset_fail = s_fail_reads_after_offset >= 0 && cur >= s_fail_reads_after_offset;
    if (s_fail_all_reads || offset_fail || s_fail_next_reads > 0) {
        if (s_fail_next_reads > 0) --s_fail_next_reads;
        if (fd >= 0 && fd < MAX_TRACKED_FD) s_fd_poisoned[fd] = true;
        s_now_us += s_read_fail_delay_us;
        errno = EIO;
        return -1;
    }
    return read(fd, dst, n);
}

enum { W = 400, H = 360 };
static uint8_t fb[W * H], ref_fb[W * H], expected_tail[W * H];

int epd_rotated_display_width(void) { return W; }
int epd_rotated_display_height(void) { return H; }

void epd_draw_pixel(int x, int y, uint8_t color, uint8_t *pixels) {
    if (x < 0 || x >= W || y < 0 || y >= H) return;
    pixels[y * W + x] = color;
}

void epd_fill_rect(EpdRect area, uint8_t color, uint8_t *pixels) {
    for (int y = area.y; y < area.y + area.height; ++y) {
        for (int x = area.x; x < area.x + area.width; ++x) {
            epd_draw_pixel(x, y, color, pixels);
        }
    }
}

typedef struct {
    size_t count;
    ttf_glyph_position_t items[32];
} observed_t;

static void record_obs(void *ctx, const ttf_glyph_position_t *p) {
    observed_t *o = ctx;
    if (o->count < 32) o->items[o->count++] = *p;
}

static bool has_ink_in_rect(const uint8_t *buf, int x0, int y0, int x1, int y1) {
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            if (buf[y * W + x] != 0xff) return true;
        }
    }
    return false;
}

static void assert_same_rect(const uint8_t *a, const uint8_t *b, int x0, int y0, int x1, int y1) {
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            assert(a[y * W + x] == b[y * W + x]);
        }
    }
}

static void draw_cached_reference(uint8_t *pixels, const char *text) {
    memset(pixels, 0xff, W * H);
    ttf_draw_text_px(pixels, 20, 80, 36, text, EPD_DRAW_ALIGN_LEFT, 0, 15);
}

static void test_open_size_and_stable_layout_key(const char *font_path) {
    reset_io_faults();
    s_fail_next_fstats = 2;
    assert(ttf_font_open_stream(font_path) != ESP_OK);
    assert(ttf_font_is_builtin() && ttf_font_open_io_error() && !ttf_font_needs_reload());
    assert(s_seek_end_calls == 0);
    reset_io_faults();
    assert(ttf_font_open_stream(font_path) == ESP_OK);
    const uint64_t key = ttf_font_layout_key();
    assert(key && !ttf_font_needs_reload());
    assert(ttf_font_open_builtin() == ESP_OK);
    assert(ttf_font_open_stream(font_path) == ESP_OK && ttf_font_layout_key() == key);
    bool stashed = false;
    assert(ttf_font_push_stream(TTF_FONT_BUILTIN, &stashed) == ESP_OK && stashed);
    assert(ttf_font_pop_stashed() && ttf_font_layout_key() == key);
    assert(s_seek_end_calls == 0);
    ttf_font_unload();
}

static void test_changed_resident_metrics(const char *font_path, const char *replacement) {
    reset_io_faults();
    assert(ttf_font_open_stream(font_path) == ESP_OK);
    const uint64_t key = ttf_font_layout_key();
    const int width = ttf_text_width_px(36, "蓝");
    assert(ttf_font_open_builtin() == ESP_OK);
    s_redirect_open_path = replacement;
    assert(ttf_font_open_stream(font_path) == ESP_OK && !strcmp(ttf_font_path(), font_path));
    assert(ttf_font_layout_key() != key && ttf_text_width_px(36, "蓝") != width);
    reset_io_faults();
    ttf_font_unload();
}

static void test_owner_reload_rollback(const char *font_path, int failed_offset) {
    reset_io_faults();
    assert(ttf_font_open_stream(font_path) == ESP_OK);
    const uint64_t key = ttf_font_layout_key();
    draw_cached_reference(ref_fb, "日");
    const unsigned opens = s_open_calls, closes = s_close_calls;
    const uint32_t failures = ttf_font_draw_failures();
    s_fail_reads_after_offset = failed_offset;
    draw_cached_reference(fb, "蓝山水蓝");
    assert(ttf_font_needs_reload() && ttf_font_draw_failures() > failures);
    assert(s_open_calls == opens && s_close_calls == closes);

    // 模拟候选文件的慢 open 失败；读错后的冷却从返回起算，旧字体和位图不动。
    // Simulate a slow candidate open failure; cooldown starts at return and leaves the old face and pixels live.
    s_fail_all_opens = true;
    s_open_fail_delay_us = 900000;
    assert(!ttf_font_retry_source() && s_open_calls == opens + 1);
    assert(ttf_font_ready() && ttf_font_needs_reload() && !strcmp(ttf_font_path(), font_path));
    assert(ttf_font_layout_key() == key && s_close_calls == closes + 1);
    s_fail_all_opens = false;
    assert(!ttf_font_retry_source() && s_open_calls == opens + 1);
    s_now_us += 749999;
    assert(!ttf_font_retry_source() && s_open_calls == opens + 1);
    ++s_now_us;

    // 路径正常而必需表读取 EIO；候选失败不能回退内建，也不能丢待重载或缓存。
    // Candidate reads can fail with EIO after open; no built-in fallback, pending reset or cache loss.
    s_fail_next_reads = 1;
    s_read_fail_delay_us = 900000;
    assert(!ttf_font_retry_source() && ttf_font_open_io_error());
    assert(s_open_calls == opens + 2 && s_close_calls == closes + 2);
    assert(ttf_font_needs_reload() && ttf_font_layout_key() == key && !ttf_font_is_builtin());
    draw_cached_reference(fb, "日");
    assert(memcmp(ref_fb, fb, sizeof(fb)) == 0);
    assert(!ttf_font_retry_source() && s_open_calls == opens + 2);
    s_now_us += 750000;

    // 候选元数据可读但原故障区仍不可读，不得不断换槽整刷。
    // Readable metadata alone must not commit a candidate whose failed glyph range is still unreadable.
    assert(!ttf_font_retry_source() && ttf_font_needs_reload());
    assert(s_open_calls == opens + 3 && s_close_calls == closes + 3);
    reset_io_faults();
    s_now_us += 750000;
    assert(ttf_font_retry_source() && !ttf_font_needs_reload());
    assert(s_open_calls == opens + 4 && s_close_calls == closes + 3);
    assert(ttf_font_layout_key() == key && !strcmp(ttf_font_path(), font_path));
    draw_cached_reference(fb, "蓝");
    assert(has_ink_in_rect(fb, 20, 30, 100, 100));
    assert(s_seek_end_calls == 0);
    ttf_font_unload();
}

static void test_equal_metadata_replacement(const char *font_path, const char *replacement) {
    reset_io_faults();
    assert(ttf_font_open_stream(replacement) == ESP_OK);
    draw_cached_reference(expected_tail, "蓝");
    const uint64_t replacement_key = ttf_font_layout_key();
    assert(ttf_font_open_stream(font_path) == ESP_OK && ttf_font_layout_key() == replacement_key);
    draw_cached_reference(ref_fb, "蓝");
    assert(memcmp(ref_fb, expected_tail, sizeof(ref_fb)) != 0);
    ttf_font_cache_clear();
    s_fail_next_reads = 1;
    s_redirect_open_path = replacement;
    const unsigned opens = s_open_calls;
    const uint32_t failures = ttf_font_draw_failures();
    draw_cached_reference(fb, "蓝");
    assert(s_open_calls == opens && ttf_font_needs_reload() && ttf_font_draw_failures() == failures + 1);
    assert(!has_ink_in_rect(fb, 20, 30, 100, 100));
    assert(ttf_font_retry_source() && s_open_calls == opens + 1 && !ttf_font_needs_reload());
    assert(!strcmp(ttf_font_path(), font_path) && ttf_font_layout_key() == replacement_key);
    draw_cached_reference(fb, "蓝");
    assert(memcmp(expected_tail, fb, sizeof(fb)) == 0);
    reset_io_faults();
    ttf_font_unload();
}

static void test_persistent_error_advance_vertical_and_prefetch(const char *font_path) {
    reset_io_faults();
    assert(ttf_font_open_stream(font_path) == ESP_OK && !ttf_font_is_builtin());
    const int px = 36;
    const char *line = "日蓝天";
    const char *tail_line = "日天蓝";

    // 先取得完整绘制下的像素、横排字形位置、竖排列高和整页预绘参照（全部在故障注入之前采集）。
    // Capture clean reference pixels, horizontal spans, vertical heights and page frame BEFORE injecting any faults.
    observed_t ref_obs = {0};
    ttf_glyph_observer_t obs_cb = {record_obs, &ref_obs};
    memset(ref_fb, 0xff, sizeof(ref_fb));
    ttf_draw_text_px_fitted_observed(ref_fb, 20, 80, px, line, 2, 180, 0, 15, &obs_cb);
    assert(ref_obs.count == 3);
    const int clean_vert_mid = ttf_vertical_text_height_px(px, line, 2);
    const int clean_vert_tail = ttf_vertical_text_height_px(px, tail_line, 2);
    assert(clean_vert_mid > px * 2 && clean_vert_tail > px * 2);

    const char *page_text = "日天\n日蓝天";
    EpdRect rect = {10, 10, 300, 300};
    book_layout_set_reading_line(1);
    book_layout_set_reading_line_follow_text(true);
    size_t page = SIZE_MAX;
    assert(book_layout_build_plain(page_text, strlen(page_text), rect, px, 0, false, &page));
    assert(page == 0 && book_layout_page_count() == 1 && book_layout_page_ready(page));
    static uint8_t clean_page_fb[W * H];
    memset(clean_page_fb, 0xff, sizeof(clean_page_fb));
    book_layout_draw_page(clean_page_fb, 0, rect, px);

    // 仅保留“日”和“天”在字形缓存中，“蓝”未缓存；然后令读取和重开都失败。
    // Keep only the 1st and 3rd glyphs cached, leave the middle glyph uncached, and fail both reads and reopens.
    ttf_font_cache_clear();
    memset(expected_tail, 0xff, sizeof(expected_tail));
    ttf_draw_text_px(expected_tail, 20, 80, px, "日天", EPD_DRAW_ALIGN_LEFT, 0, 15);

    const unsigned opens_before = s_open_calls;
    const uint32_t fails_before = ttf_font_draw_failures();
    s_fail_all_reads = true;
    s_fail_all_opens = true;

    observed_t fail_obs = {0};
    ttf_glyph_observer_t fail_cb = {record_obs, &fail_obs};
    memset(fb, 0xff, sizeof(fb));
    ttf_draw_text_px_fitted_observed(fb, 20, 80, px, line, 2, 180, 0, 15, &fail_cb);

    assert(s_open_calls == opens_before && ttf_font_needs_reload());
    assert(ttf_font_draw_failures() == fails_before + 1);
    assert(fail_obs.count == 3);
    for (size_t i = 0; i < 3; ++i) {
        assert(fail_obs.items[i].x == ref_obs.items[i].x);
        assert(fail_obs.items[i].width == ref_obs.items[i].width);
    }
    assert_same_rect(fb, ref_fb, ref_obs.items[0].x, 30, ref_obs.items[0].x + ref_obs.items[0].width, 100);
    assert(!has_ink_in_rect(fb, ref_obs.items[1].x + 2, 30, ref_obs.items[1].x + ref_obs.items[1].width - 2, 100));
    assert_same_rect(fb, ref_fb, ref_obs.items[2].x, 30, ref_obs.items[2].x + ref_obs.items[2].width, 100);

    const uint32_t f0 = ttf_font_draw_failures();
    observed_t plain_obs = {0};
    ttf_glyph_observer_t plain_cb = {record_obs, &plain_obs};
    ttf_draw_text_px_observed(fb, 20, 150, px, line, EPD_DRAW_ALIGN_LEFT, 0, 15, &plain_cb);
    assert(ttf_font_draw_failures() == f0 + 1 && plain_obs.count == 3);
    assert(plain_obs.items[2].x > plain_obs.items[0].x + plain_obs.items[0].width + 10);

    observed_t spaced_obs = {0};
    ttf_glyph_observer_t spaced_cb = {record_obs, &spaced_obs};
    ttf_draw_text_px_spaced_observed(fb, 20, 210, px, line, 4, 0, 15, &spaced_cb);
    assert(ttf_font_draw_failures() == f0 + 2 && spaced_obs.count == 3);
    assert(spaced_obs.items[2].x == plain_obs.items[2].x + 8);

    ttf_draw_text_px_bw(fb, 20, 270, px, line, EPD_DRAW_ALIGN_LEFT, 0, 15);
    assert(ttf_font_draw_failures() == f0 + 3);

    // F3：竖排测高与绘制在中间缺字、尾字缺字时完全相等，且测高本身不计入绘制失败计数。
    // F3: Vertical height measurement matches draw advance for middle and trailing missing glyphs without bumping draw failure count.
    const uint32_t before_meas = ttf_font_draw_failures();
    const int measured_mid = ttf_vertical_text_height_px(px, line, 2);
    const int measured_tail = ttf_vertical_text_height_px(px, tail_line, 2);
    assert(ttf_font_draw_failures() == before_meas);
    observed_t vert_obs = {0};
    ttf_glyph_observer_t vert_cb = {record_obs, &vert_obs};
    const int drawn_mid = ttf_draw_text_px_vertical_observed(fb, 320, 20, px, line, 2, 0, 15, &vert_cb);
    const int drawn_tail = ttf_draw_text_px_vertical_observed(fb, 350, 20, px, tail_line, 2, 0, 15, NULL);
    assert(ttf_font_draw_failures() == before_meas + 2 && vert_obs.count == 3);
    assert(measured_mid == drawn_mid && measured_mid == clean_vert_mid);
    assert(measured_tail == drawn_tail && measured_tail == clean_vert_tail);
    assert(vert_obs.items[2].y > vert_obs.items[0].y + px);

    assert(s_open_calls == opens_before && ttf_font_needs_reload());

    // 原生预绘按指令而非按行让出；首次缺字必须使整帧失败，且不在绘制内重开字体。
    // Native prefetch yields by paint-command budget, not by row; a missing glyph must cancel the frame without reopening the font.
    book_layout_draw_cursor_t cursor = {0};
    const uint32_t page_generation = book_layout_generation();
    const uint32_t page_failures = ttf_font_draw_failures();
    memset(fb, 0xff, sizeof(fb));
    int failed = 0;
    for (unsigned steps = 0; failed == 0 && steps < 16; ++steps) {
        failed = book_layout_draw_slice(fb, page, rect, px, &cursor);
        assert((failed == -1) == cursor.failed);
    }
    assert(failed == -1 && cursor.failed && ttf_font_draw_failures() == page_failures + 1);
    assert(s_open_calls == opens_before && book_layout_generation() == page_generation);

    // 恢复只在所有者边界发生；恢复后的第一位绘制调用者是预绘切片。
    // Recovery runs only at the owner boundary; the first renderer afterward is the prefetch slice.
    reset_io_faults();
    assert(ttf_font_retry_source() && !ttf_font_needs_reload());
    const unsigned opens_before_slice_recovery = s_open_calls;

    book_layout_draw_cursor_t clean_cursor = {0};
    memset(fb, 0xff, sizeof(fb));
    int steps = 0, done = 0;
    do {
        done = book_layout_draw_slice(fb, 0, rect, px, &clean_cursor);
        assert(done >= 0 && ++steps < 16);
    } while (done == 0);
    assert(done == 1 && !clean_cursor.failed && book_layout_generation() == page_generation);
    assert(s_open_calls == opens_before_slice_recovery);
    assert(memcmp(fb, clean_page_fb, sizeof(fb)) == 0);

    book_layout_free();
    ttf_font_unload();
    assert(ttf_vertical_text_height_px(px, line, 4) == 0);
}

int main(int argc, char **argv) {
    assert(argc == 5);
    test_open_size_and_stable_layout_key(argv[1]);
    test_changed_resident_metrics(argv[1], argv[3]);
    test_owner_reload_rollback(argv[1], atoi(argv[4]));
    test_equal_metadata_replacement(argv[1], argv[2]);
    test_persistent_error_advance_vertical_and_prefetch(argv[1]);
    puts("PASS: owner-side recovery, slow-failure cooldown, rollback, identical metadata replacement, vertical/horizontal advances and prefetch invalidation");
    return 0;
}
'''


def main():
    with tempfile.TemporaryDirectory(prefix="ttf-read-recovery-") as path:
        work = Path(path)
        write_shims(work)
        (work / "esp_err.h").write_bytes((ROOT / "tools/book_epub_stubs/esp_err.h").read_bytes())
        with (work / "esp_heap_caps.h").open("a") as f:
            f.write("void *heap_caps_realloc(void *,size_t,int);\n")
        (work / "esp_timer.h").write_text("#pragma once\n#include <stdint.h>\nint64_t esp_timer_get_time(void);\n")
        (work / "test.c").write_text(TEST)
        # 只改「蓝」的 xMax，不改文件长度、时间戳、SFNT 目录或 head 表。
        # Change only the outline xMax of 蓝, preserving size, mtime, directory and head.
        original = FONT.stat()
        raw = FONT.read_bytes()
        with TTFont(FONT) as fixture:
            glyph = fixture.getBestCmap()[ord("蓝")]
            glyph_id = fixture.getGlyphID(glyph)
            glyph_offset = fixture.reader.tables["glyf"].offset + fixture["loca"].locations[glyph_id]
            head_offset = fixture.reader.tables["head"].offset
            metric_id = min(glyph_id, fixture["hhea"].numberOfHMetrics - 1)
            advance_offset = fixture.reader.tables["hmtx"].offset + 4 * metric_id
        changed = bytearray(raw)
        x_min, x_max = (struct.unpack_from(">h", raw, glyph_offset + n)[0] for n in (2, 6))
        assert x_max > x_min and glyph_offset >= 524
        struct.pack_into(">h", changed, glyph_offset + 6, (x_min + x_max) // 2)
        assert changed[:524] == raw[:524] and changed[head_offset:head_offset + 54] == raw[head_offset:head_offset + 54]
        replacement = work / "same_metadata.ttf"
        replacement.write_bytes(changed)
        os.utime(replacement, ns=(original.st_atime_ns, original.st_mtime_ns))
        assert replacement.stat().st_mtime_ns == original.st_mtime_ns
        # 单独修改常驻度量，验证同路径下分页签名确实变化。
        # Change a resident advance independently and require a different layout key for the same path.
        assert advance_offset >= 524
        metrics = bytearray(raw)
        advance = struct.unpack_from(">H", raw, advance_offset)[0]
        struct.pack_into(">H", metrics, advance_offset, advance // 2)
        metrics_replacement = work / "changed_metrics.ttf"
        metrics_replacement.write_bytes(metrics)

        main_dir = ROOT / "main"
        flags = [
            "cc", "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror",
            "-Wno-unused-function", "-Wno-unused-variable",
            "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
            "-ffunction-sections", "-fdata-sections",
            "-DREADER_NATIVE_TEXT_HOST",
        ]
        flags += [f"-I{p}" for p in (
            work, main_dir,
            *(main_dir / d for d in ("font", "book", "boot", "diagnostics", "display", "settings")),
        )]
        (work / "intercept.h").write_text(
            "#pragma once\n"
            "#include <fcntl.h>\n"
            "#include <sys/stat.h>\n"
            "#include <unistd.h>\n"
            "int recovery_open(const char *path, int flags, ...);\n"
            "int recovery_close(int fd);\n"
            "int recovery_fstat(int fd, struct stat *st);\n"
            "off_t recovery_lseek(int fd, off_t offset, int whence);\n"
            "ssize_t recovery_read(int fd, void *dst, size_t n);\n"
            "#define open(...) recovery_open(__VA_ARGS__)\n"
            "#define close(fd) recovery_close((fd))\n"
            "#define fstat(fd, st) recovery_fstat((fd), (st))\n"
            "#define lseek(fd, off, whence) recovery_lseek((fd), (off), (whence))\n"
            "#define read(fd, dst, n) recovery_read((fd), (dst), (n))\n"
        )
        intercept = ["-include", str(work / "intercept.h")]
        objs = []
        for name in ("ttf_font", "ttf_font_source", "ttf_block_cache"):
            obj = work / f"{name}.o"
            subprocess.run(flags + intercept + ["-c", str(main_dir / "font" / f"{name}.c"), "-o", str(obj)], check=True)
            objs.append(obj)
        gc = "-Wl,-dead_strip" if platform.system() == "Darwin" else "-Wl,--gc-sections"
        exe = work / "test"
        subprocess.run(
            flags + list(map(str, (
                work / "test.c",
                work / "assets.c",
                *objs,
                main_dir / "font/ttf_glyph_cache.c",
                main_dir / "book/book_layout.c",
                main_dir / "book/reader_native_draw.c",
                main_dir / "book/book_hyphen_en.c",
                ROOT / "tools/book_epub_stubs/reader_arena_mm.c",
                *(main_dir / "reader_engine" / f"re_{name}.c" for name in (
                    "arena", "chapter", "css", "css_lex", "css_match", "css_selector", "css_values",
                    "doc", "dom", "footnote", "html", "html_entity", "layout_h", "layout_v", "line_edge",
                    "paint", "position_map", "utf8_scalar", "xpointer", "xpointer_wire",
                )),
            ))) + [gc, "-lm", "-o", str(exe)],
            check=True,
        )
        subprocess.run([str(exe), str(FONT), str(replacement), str(metrics_replacement), str(glyph_offset // 4096 * 4096)], check=True, timeout=30)


if __name__ == "__main__":
    main()
