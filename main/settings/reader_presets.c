/*
 * SPDX-FileCopyrightText: 2026 mogo
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * 中文：阅读排版样式（5 槽位预设）数据模型、参数归一化、当前配置比对与 TF 卡原子持久化实现。
 * English: Reader typography preset model, normalization, live-setting matching and atomic TF-card storage.
 */
#include "reader_presets.h"
#include "book/book_font_size.h"
#include "settings.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef READER_PRESETS_PARENT
#define READER_PRESETS_PARENT "/sdcard/.readpico"
#endif
#ifndef READER_PRESETS_PATH
#define READER_PRESETS_PATH READER_PRESETS_PARENT "/reader-presets.bin"
#endif

#define READER_PRESETS_MAGIC UINT32_C(0x4D475031) /* "MGP1" */
#define READER_PRESETS_VERSION UINT32_C(2)
#define READER_PRESETS_MAX_FILE_BYTES (32u * 1024u)

#define READER_PRESET_PX_MIN 18
#define READER_PRESET_PX_MAX 90
#define READER_PRESET_PX_DEFAULT 48
#define READER_PRESET_MARGIN_MAX 96
#define READER_PRESET_MARGIN_V_MAX 138

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint32_t version;
    uint32_t slot_count;
    uint32_t payload_bytes;
    uint32_t payload_crc;
} preset_file_header_t;

typedef struct __attribute__((packed)) {
    uint8_t used;
    uint8_t book_px;
    int8_t weight_fine;
    uint8_t antialias;
    uint8_t book_fonts;
    uint8_t margin_left;
    uint8_t margin_right;
    uint8_t margin_top;
    uint8_t margin_bottom;
    uint8_t line_spacing;
    uint8_t paragraph_spacing;
    uint8_t tracking;
    uint8_t indent;
    int8_t indent_adjust;
    uint8_t vertical_text;
    uint8_t book_styles;
    uint8_t title_style;
    uint8_t title_size;
    uint8_t reading_line;
    uint8_t reading_line_follow;
    int8_t reading_line_offset;
    uint8_t hide_images;
    uint8_t statusbar;
    uint8_t chrome_visible[2];
    uint8_t chrome_height[2];
    uint8_t chrome_items[2][3];
    uint8_t progress_bar;
    // 复用 v1 的零值保留位，旧样式默认优化。/ Reuse the zeroed v1 byte so old presets default to darker text.
    uint8_t text_ink_off;
    uint16_t name_len;
    uint16_t font_len;
    uint16_t bg_len;
    book_guide_t guide;
} preset_disk_slot_t;

/* ---- 工具函数 / Internal helpers ---- */

static uint32_t crc32_update(uint32_t crc, const void *data, size_t len) {
    const unsigned char *p = (const unsigned char *)data;
    crc = ~crc;
    for (size_t i = 0; i < len; ++i) {
        crc ^= p[i];
        for (int b = 0; b < 8; ++b) crc = (crc >> 1) ^ (0xEDB88320u & -(crc & 1u));
    }
    return ~crc;
}

static size_t copy_utf8_bounded(char *dst, size_t cap, const char *src, size_t src_len) {
    if (!dst || !cap) return 0;
    if (!src || !src_len) { dst[0] = 0; return 0; }
    size_t max_bytes = cap - 1;
    size_t limit = src_len < max_bytes ? src_len : max_bytes;
    while (limit > 0 && limit < src_len && ((unsigned char)src[limit] & 0xC0) == 0x80) --limit;
    if (limit > 0) {
        size_t pos = limit;
        while (pos > 0 && ((unsigned char)src[pos - 1] & 0xC0) == 0x80) --pos;
        if (pos > 0) {
            unsigned char lead = (unsigned char)src[pos - 1];
            size_t need = lead < 0x80 ? 1 : (lead & 0xE0) == 0xC0 ? 2 :
                          (lead & 0xF0) == 0xE0 ? 3 : (lead & 0xF8) == 0xF0 ? 4 : 1;
            if (limit - (pos - 1) < need) limit = pos - 1;
        }
    }
    memcpy(dst, src, limit);
    dst[limit] = 0;
    return limit;
}

static void trim_and_copy_name(char *dst, size_t cap, const char *src) {
    if (!dst || !cap) return;
    dst[0] = 0;
    if (!src) return;
    while (*src == ' ' || *src == '\t' || *src == '\r' || *src == '\n') ++src;
    size_t len = strlen(src);
    while (len > 0 && (src[len - 1] == ' ' || src[len - 1] == '\t' ||
                       src[len - 1] == '\r' || src[len - 1] == '\n')) {
        --len;
    }
    if (!len) return;
    copy_utf8_bounded(dst, cap, src, len);
}

static uint8_t clamp_margin(uint8_t value, uint8_t max) {
    return value > max ? max : value;
}

static uint8_t clamp_title_size(uint8_t px) {
    if (!px) return APP_BOOK_TITLE_SIZE_DEFAULT;
    if (px < APP_BOOK_TITLE_SIZE_MIN) return APP_BOOK_TITLE_SIZE_MIN;
    if (px > APP_BOOK_TITLE_SIZE_MAX) return APP_BOOK_TITLE_SIZE_MAX;
    unsigned offset = (unsigned)(px - APP_BOOK_TITLE_SIZE_MIN);
    unsigned snapped = ((offset + APP_BOOK_TITLE_SIZE_STEP / 2u) / APP_BOOK_TITLE_SIZE_STEP) * APP_BOOK_TITLE_SIZE_STEP;
    unsigned result = APP_BOOK_TITLE_SIZE_MIN + snapped;
    if (result > APP_BOOK_TITLE_SIZE_MAX) result = APP_BOOK_TITLE_SIZE_MAX;
    return (uint8_t)result;
}

static uint8_t clamp_chrome_height(unsigned bar, uint8_t height) {
    const uint8_t min = bar ? APP_READER_FOOTER_HEIGHT_MIN : APP_READER_HEADER_HEIGHT_MIN;
    const uint8_t max = bar ? APP_READER_FOOTER_HEIGHT_MAX : APP_READER_HEADER_HEIGHT_MAX;
    const uint8_t def = bar ? APP_READER_FOOTER_HEIGHT_DEFAULT : APP_READER_HEADER_HEIGHT_DEFAULT;
    if (height < min || height > max) return def;
    unsigned offset = (unsigned)(height - min);
    unsigned snapped = ((offset + APP_READER_CHROME_HEIGHT_STEP / 2u) / APP_READER_CHROME_HEIGHT_STEP) *
                       APP_READER_CHROME_HEIGHT_STEP;
    unsigned result = min + snapped;
    if (result > max) result = max;
    return (uint8_t)result;
}

static int8_t clamp_reading_line_offset(int8_t offset) {
    if (offset < -8) offset = -8;
    if (offset > 8) offset = 8;
    if (offset % 2 != 0) offset = (int8_t)(offset > 0 ? offset - 1 : offset + 1);
    return offset;
}

static void remove_if_present(const char *path) {
    if (!path || !path[0]) return;
    (void)remove(path);
}

static esp_err_t ensure_parent_dir(void) {
    struct stat st;
    if (stat(READER_PRESETS_PARENT, &st) == 0) {
        return S_ISDIR(st.st_mode) ? ESP_OK : ESP_FAIL;
    }
    if (mkdir(READER_PRESETS_PARENT, 0755) == 0 || errno == EEXIST) {
        return ESP_OK;
    }
    return ESP_FAIL;
}

/* ---- 内存模型接口 / In-memory model APIs ---- */

void reader_preset_store_init(reader_preset_store_t *store) {
    if (!store) return;
    memset(store, 0, sizeof(*store));
}

void reader_preset_sanitize(reader_preset_t *preset) {
    if (!preset) return;
    if (!preset->used) {
        memset(preset, 0, sizeof(*preset));
        return;
    }
    preset->name[sizeof(preset->name) - 1] = 0;
    preset->font_path[sizeof(preset->font_path) - 1] = 0;
    preset->background_path[sizeof(preset->background_path) - 1] = 0;

    char clean_name[READER_PRESET_NAME_MAX];
    trim_and_copy_name(clean_name, sizeof(clean_name), preset->name);
    memcpy(preset->name, clean_name, sizeof(preset->name));

    char clean_font[READER_PRESET_FONT_PATH_MAX];
    copy_utf8_bounded(clean_font, sizeof(clean_font), preset->font_path, strlen(preset->font_path));
    memcpy(preset->font_path, clean_font, sizeof(preset->font_path));

    char clean_bg[READER_PRESET_BG_PATH_MAX];
    copy_utf8_bounded(clean_bg, sizeof(clean_bg), preset->background_path, strlen(preset->background_path));
    memcpy(preset->background_path, clean_bg, sizeof(preset->background_path));

    if (preset->book_px < READER_PRESET_PX_MIN || preset->book_px > READER_PRESET_PX_MAX) {
        preset->book_px = READER_PRESET_PX_DEFAULT;
    }
    if (preset->weight_fine < -APP_BOOK_WEIGHT_FINE_MAX) preset->weight_fine = -APP_BOOK_WEIGHT_FINE_MAX;
    if (preset->weight_fine > APP_BOOK_WEIGHT_FINE_MAX) preset->weight_fine = APP_BOOK_WEIGHT_FINE_MAX;
    if (preset->antialias > APP_BOOK_AA_WEAK) preset->antialias = APP_BOOK_AA_STANDARD;
    preset->book_fonts = preset->book_fonts ? 1 : 0;

    preset->margin_left = clamp_margin(preset->margin_left, READER_PRESET_MARGIN_MAX);
    preset->margin_right = clamp_margin(preset->margin_right, READER_PRESET_MARGIN_MAX);
    preset->margin_top = clamp_margin(preset->margin_top, READER_PRESET_MARGIN_V_MAX);
    preset->margin_bottom = clamp_margin(preset->margin_bottom, READER_PRESET_MARGIN_V_MAX);

    if (preset->line_spacing < BOOK_READER_LINE_MIN || preset->line_spacing > BOOK_READER_LINE_MAX) {
        preset->line_spacing = BOOK_READER_LINE_DEFAULT;
    }
    preset->paragraph_spacing = app_settings_book_paragraph_value(
        app_settings_book_paragraph_level(preset->paragraph_spacing));
    if (preset->tracking >= APP_BOOK_TRACK_COUNT) {
        preset->tracking = (uint8_t)(-APP_BOOK_TRACK_MIN);
    }
    if (preset->indent > 3) preset->indent = 2;
    if (preset->indent_adjust < -100) preset->indent_adjust = -100;
    if (preset->indent_adjust > 100) preset->indent_adjust = 100;

    preset->vertical_text = preset->vertical_text ? 1 : 0;
    preset->text_ink = preset->text_ink ? 1 : 0;
    preset->book_styles = preset->book_styles ? 1 : 0;
    if (preset->title_style >= APP_BOOK_TITLE_STYLE_COUNT) preset->title_style = APP_BOOK_TITLE_STYLE_DEFAULT;
    preset->title_size = clamp_title_size(preset->title_size);

    if (preset->reading_line > 3) preset->reading_line = 0;
    preset->reading_line_follow = preset->reading_line_follow ? 1 : 0;
    preset->guide = book_guide_normalize(preset->guide);
    preset->reading_line_offset = clamp_reading_line_offset(preset->reading_line_offset);

    preset->hide_images = preset->hide_images ? 1 : 0;
    preset->statusbar = preset->statusbar ? 1 : 0;
    for (unsigned bar = 0; bar < 2; ++bar) {
        preset->chrome_visible[bar] = preset->chrome_visible[bar] ? 1 : 0;
        preset->chrome_height[bar] = clamp_chrome_height(bar, preset->chrome_height[bar]);
        for (unsigned slot = 0; slot < 3; ++slot) {
            if (preset->chrome_items[bar][slot] >= APP_READER_SLOT_COUNT) {
                preset->chrome_items[bar][slot] = APP_READER_SLOT_BLANK;
            }
        }
    }
    preset->progress_bar = preset->progress_bar ? 1 : 0;
}

// 出厂默认排版：与全新设备首次开机的阅读设置一致，不读取 NVS、预置或任何旧存档。
// Factory default layout: identical to a fresh device's initial reader settings; reads no NVS, preset or legacy data.
void reader_preset_factory_default(reader_preset_t *out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    out->used = true;
    out->book_px = READER_PRESET_PX_DEFAULT;
    out->weight_fine = 0;
    out->antialias = APP_BOOK_AA_STANDARD;
    out->book_fonts = 1;
    out->margin_left = 24;
    out->margin_right = 24;
    out->margin_top = 0;
    out->margin_bottom = 0;
    out->line_spacing = BOOK_READER_LINE_DEFAULT;
    out->paragraph_spacing = 50;
    out->tracking = (uint8_t)(-APP_BOOK_TRACK_MIN);
    out->indent = 2;
    out->indent_adjust = 0;
    out->vertical_text = 0;
    out->text_ink = 1;
    out->book_styles = 1;
    out->title_style = APP_BOOK_TITLE_STYLE_DEFAULT;
    out->title_size = APP_BOOK_TITLE_SIZE_DEFAULT;
    out->reading_line = 0;
    out->reading_line_follow = 0;
    const book_guide_t guide_default = BOOK_GUIDE_DEFAULT;
    out->guide = guide_default;
    out->reading_line_offset = 0;
    out->hide_images = 0;
    out->statusbar = 1;
    out->chrome_visible[0] = 0;
    out->chrome_visible[1] = 0;
    out->chrome_height[0] = APP_READER_HEADER_HEIGHT_DEFAULT;
    out->chrome_height[1] = APP_READER_FOOTER_HEIGHT_DEFAULT;
    out->chrome_items[0][0] = APP_READER_SLOT_TITLE;
    out->chrome_items[0][1] = APP_READER_SLOT_CLOCK;
    out->chrome_items[0][2] = APP_READER_SLOT_ICON_BATTERY;
    out->chrome_items[1][0] = APP_READER_SLOT_CHAPTER;
    out->chrome_items[1][1] = APP_READER_SLOT_BLANK;
    out->chrome_items[1][2] = APP_READER_SLOT_PAGE_PROGRESS;
    out->progress_bar = 1;
    reader_preset_sanitize(out);
}

void reader_preset_capture_current(reader_preset_t *out, const char *name) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    out->used = true;
    if (name && name[0]) {
        trim_and_copy_name(out->name, sizeof(out->name), name);
    }
    const char *font = app_settings_font_path();
    if (font && font[0]) copy_utf8_bounded(out->font_path, sizeof(out->font_path), font, strlen(font));
    const char *bg = app_settings_book_background_path();
    if (bg && bg[0]) copy_utf8_bounded(out->background_path, sizeof(out->background_path), bg, strlen(bg));

    out->book_px = app_settings_book_px();
    out->weight_fine = app_settings_book_weight_fine();
    out->antialias = (uint8_t)app_settings_book_antialias();
    out->book_fonts = app_settings_book_fonts() ? 1 : 0;

    out->margin_left = app_settings_book_margin_left();
    out->margin_right = app_settings_book_margin_right();
    out->margin_top = app_settings_book_margin_top();
    out->margin_bottom = app_settings_book_margin_bottom();
    out->line_spacing = app_settings_book_line_spacing();
    out->paragraph_spacing = app_settings_book_paragraph_spacing();
    out->tracking = app_settings_book_tracking();
    out->indent = app_settings_book_indent();
    out->indent_adjust = app_settings_book_indent_adjust();
    out->vertical_text = app_settings_book_vertical() ? 1 : 0;
    out->text_ink = app_settings_book_text_ink();
    out->book_styles = app_settings_book_styles() ? 1 : 0;

    out->title_style = app_settings_book_title_style();
    out->title_size = app_settings_book_title_size();
    out->reading_line = app_settings_book_reading_line();
    out->reading_line_follow = app_settings_book_reading_line_follow_text() ? 1 : 0;
    out->guide = app_settings_guide_levels();
    out->reading_line_offset = app_settings_book_reading_line_offset();
    out->hide_images = app_settings_reader_hide_images() ? 1 : 0;
    out->statusbar = app_settings_reader_statusbar() ? 1 : 0;
    for (unsigned bar = 0; bar < 2; ++bar) {
        out->chrome_visible[bar] = app_settings_reader_chrome_visible(bar) ? 1 : 0;
        out->chrome_height[bar] = app_settings_reader_chrome_height(bar);
        for (unsigned slot = 0; slot < 3; ++slot) {
            out->chrome_items[bar][slot] = (uint8_t)app_settings_reader_chrome_item(bar, slot);
        }
    }
    out->progress_bar = app_settings_reader_progress_bar() ? 1 : 0;
    reader_preset_sanitize(out);
}

bool reader_preset_matches_current(const reader_preset_t *preset) {
    if (!preset || !preset->used) return false;
    reader_preset_t current;
    reader_preset_capture_current(&current, NULL);

    if (strcmp(preset->font_path, current.font_path) != 0) return false;
    if (strcmp(preset->background_path, current.background_path) != 0) return false;
    if (preset->book_px != current.book_px) return false;
    if (preset->weight_fine != current.weight_fine) return false;
    if (preset->antialias != current.antialias) return false;
    if (preset->book_fonts != current.book_fonts) return false;
    if (preset->margin_left != current.margin_left) return false;
    if (preset->margin_right != current.margin_right) return false;
    if (preset->margin_top != current.margin_top) return false;
    if (preset->margin_bottom != current.margin_bottom) return false;
    if (preset->line_spacing != current.line_spacing) return false;
    if (preset->paragraph_spacing != current.paragraph_spacing) return false;
    if (preset->tracking != current.tracking) return false;
    if (preset->indent != current.indent) return false;
    if (preset->indent_adjust != current.indent_adjust) return false;
    if (preset->vertical_text != current.vertical_text) return false;
    if (preset->text_ink != current.text_ink) return false;
    if (preset->book_styles != current.book_styles) return false;
    if (preset->title_style != current.title_style) return false;
    if (preset->title_size != current.title_size) return false;
    if (preset->reading_line != current.reading_line) return false;
    if (preset->reading_line_follow != current.reading_line_follow) return false;
    if (memcmp(preset->guide.level, current.guide.level, sizeof(current.guide.level))) return false;
    if (preset->reading_line_offset != current.reading_line_offset) return false;
    if (preset->hide_images != current.hide_images) return false;
    if (preset->statusbar != current.statusbar) return false;
    if (preset->progress_bar != current.progress_bar) return false;
    for (unsigned bar = 0; bar < 2; ++bar) {
        if (preset->chrome_visible[bar] != current.chrome_visible[bar]) return false;
        if (preset->chrome_height[bar] != current.chrome_height[bar]) return false;
        for (unsigned slot = 0; slot < 3; ++slot) {
            if (preset->chrome_items[bar][slot] != current.chrome_items[bar][slot]) return false;
        }
    }
    return true;
}

int reader_preset_find_matching_current(const reader_preset_store_t *store) {
    if (!store) return -1;
    for (int i = 0; i < READER_PRESET_SLOTS; ++i) {
        if (reader_preset_matches_current(&store->slots[i])) return i;
    }
    return -1;
}

unsigned reader_preset_used_count(const reader_preset_store_t *store) {
    if (!store) return 0;
    unsigned count = 0;
    for (int i = 0; i < READER_PRESET_SLOTS; ++i) {
        if (store->slots[i].used) ++count;
    }
    return count;
}

bool reader_preset_set_name(reader_preset_store_t *store, unsigned slot, const char *name) {
    if (!store || slot >= READER_PRESET_SLOTS || !store->slots[slot].used) return false;
    trim_and_copy_name(store->slots[slot].name, sizeof(store->slots[slot].name), name);
    return true;
}

bool reader_preset_clear_slot(reader_preset_store_t *store, unsigned slot) {
    if (!store || slot >= READER_PRESET_SLOTS) return false;
    memset(&store->slots[slot], 0, sizeof(store->slots[slot]));
    return true;
}

/* ---- TF 卡原子持久化 / Atomic TF-card persistence ---- */

static esp_err_t read_file_into(const char *path, reader_preset_store_t *out) {
    struct stat st;
    if (stat(path, &st) != 0) return errno == ENOENT ? ESP_ERR_NOT_FOUND : ESP_FAIL;
    if (!S_ISREG(st.st_mode) || st.st_size < (off_t)sizeof(preset_file_header_t) ||
        (uint64_t)st.st_size > READER_PRESETS_MAX_FILE_BYTES) {
        return ESP_ERR_INVALID_STATE;
    }

    FILE *f = fopen(path, "rb");
    if (!f) return ESP_FAIL;

    preset_file_header_t hdr;
    esp_err_t err = ESP_OK;
    if (fread(&hdr, 1, sizeof(hdr), f) != sizeof(hdr)) {
        err = ESP_ERR_INVALID_STATE;
    } else if (hdr.magic != READER_PRESETS_MAGIC) {
        err = ESP_ERR_INVALID_STATE;
    } else if (hdr.version != 1 && hdr.version != READER_PRESETS_VERSION) {
        err = ESP_ERR_NOT_SUPPORTED;
    } else if (hdr.slot_count != READER_PRESET_SLOTS ||
               (uint64_t)sizeof(hdr) + (uint64_t)hdr.payload_bytes != (uint64_t)st.st_size) {
        err = ESP_ERR_INVALID_STATE;
    }

    reader_preset_store_t loaded;
    reader_preset_store_init(&loaded);
    uint32_t crc = 0;
    size_t consumed = 0;

    for (unsigned i = 0; err == ESP_OK && i < READER_PRESET_SLOTS; ++i) {
        // v1 字符串紧跟旧定长头；仅对实际读取的字节验算 CRC。/ V1 strings follow the shorter header; checksum only bytes on disk.
        preset_disk_slot_t d = {.guide = BOOK_GUIDE_DEFAULT};
        const size_t bytes = hdr.version == 1 ? offsetof(preset_disk_slot_t, guide) : sizeof(d);
        if (fread(&d, 1, bytes, f) != bytes) { err = ESP_ERR_INVALID_STATE; break; }
        crc = crc32_update(crc, &d, bytes);
        consumed += bytes;
        if (d.name_len >= READER_PRESET_NAME_MAX ||
            d.font_len >= READER_PRESET_FONT_PATH_MAX ||
            d.bg_len >= READER_PRESET_BG_PATH_MAX) {
            err = ESP_ERR_INVALID_STATE;
            break;
        }
        reader_preset_t *p = &loaded.slots[i];
        p->used = d.used != 0;
        p->book_px = d.book_px;
        p->weight_fine = d.weight_fine;
        p->antialias = d.antialias;
        p->book_fonts = d.book_fonts;
        p->margin_left = d.margin_left;
        p->margin_right = d.margin_right;
        p->margin_top = d.margin_top;
        p->margin_bottom = d.margin_bottom;
        p->line_spacing = d.line_spacing;
        p->paragraph_spacing = d.paragraph_spacing;
        p->tracking = d.tracking;
        p->indent = d.indent;
        p->indent_adjust = d.indent_adjust;
        p->vertical_text = d.vertical_text;
        p->text_ink = !d.text_ink_off;
        p->book_styles = d.book_styles;
        p->title_style = d.title_style;
        p->title_size = d.title_size;
        p->guide = d.guide;
        p->reading_line = d.reading_line;
        p->reading_line_follow = d.reading_line_follow;
        p->reading_line_offset = d.reading_line_offset;
        p->hide_images = d.hide_images;
        p->statusbar = d.statusbar;
        memcpy(p->chrome_visible, d.chrome_visible, sizeof(p->chrome_visible));
        memcpy(p->chrome_height, d.chrome_height, sizeof(p->chrome_height));
        memcpy(p->chrome_items, d.chrome_items, sizeof(p->chrome_items));
        p->progress_bar = d.progress_bar;

        if (d.name_len) {
            if (fread(p->name, 1, d.name_len, f) != d.name_len) { err = ESP_ERR_INVALID_STATE; break; }
            p->name[d.name_len] = 0;
            crc = crc32_update(crc, p->name, d.name_len);
            consumed += d.name_len;
        }
        if (d.font_len) {
            if (fread(p->font_path, 1, d.font_len, f) != d.font_len) { err = ESP_ERR_INVALID_STATE; break; }
            p->font_path[d.font_len] = 0;
            crc = crc32_update(crc, p->font_path, d.font_len);
            consumed += d.font_len;
        }
        if (d.bg_len) {
            if (fread(p->background_path, 1, d.bg_len, f) != d.bg_len) { err = ESP_ERR_INVALID_STATE; break; }
            p->background_path[d.bg_len] = 0;
            crc = crc32_update(crc, p->background_path, d.bg_len);
            consumed += d.bg_len;
        }
        reader_preset_sanitize(p);
    }

    if (err == ESP_OK) {
        if (consumed != hdr.payload_bytes || crc != hdr.payload_crc || fgetc(f) != EOF) {
            err = ESP_ERR_INVALID_STATE;
        }
    }
    if (ferror(f)) err = ESP_FAIL;
    if (fclose(f) != 0) err = ESP_FAIL;
    if (err == ESP_OK && out) *out = loaded;
    return err;
}

static esp_err_t write_binary_file(const char *path, const reader_preset_store_t *store) {
    reader_preset_store_t clean = *store;
    uint32_t payload_bytes = 0;
    uint32_t crc = 0;
    preset_disk_slot_t disk[READER_PRESET_SLOTS];

    for (unsigned i = 0; i < READER_PRESET_SLOTS; ++i) {
        reader_preset_sanitize(&clean.slots[i]);
        const reader_preset_t *p = &clean.slots[i];
        preset_disk_slot_t *d = &disk[i];
        memset(d, 0, sizeof(*d));
        if (p->used) {
            d->used = 1;
            d->book_px = p->book_px;
            d->weight_fine = p->weight_fine;
            d->antialias = p->antialias;
            d->book_fonts = p->book_fonts;
            d->margin_left = p->margin_left;
            d->margin_right = p->margin_right;
            d->margin_top = p->margin_top;
            d->margin_bottom = p->margin_bottom;
            d->line_spacing = p->line_spacing;
            d->paragraph_spacing = p->paragraph_spacing;
            d->tracking = p->tracking;
            d->indent = p->indent;
            d->indent_adjust = p->indent_adjust;
            d->vertical_text = p->vertical_text;
            d->text_ink_off = !p->text_ink;
            d->book_styles = p->book_styles;
            d->title_style = p->title_style;
            d->title_size = p->title_size;
            d->guide = p->guide;
            d->reading_line = p->reading_line;
            d->reading_line_follow = p->reading_line_follow;
            d->reading_line_offset = p->reading_line_offset;
            d->hide_images = p->hide_images;
            d->statusbar = p->statusbar;
            memcpy(d->chrome_visible, p->chrome_visible, sizeof(d->chrome_visible));
            memcpy(d->chrome_height, p->chrome_height, sizeof(d->chrome_height));
            memcpy(d->chrome_items, p->chrome_items, sizeof(d->chrome_items));
            d->progress_bar = p->progress_bar;
            d->name_len = (uint16_t)strlen(p->name);
            d->font_len = (uint16_t)strlen(p->font_path);
            d->bg_len = (uint16_t)strlen(p->background_path);
        }
        crc = crc32_update(crc, d, sizeof(*d));
        payload_bytes += (uint32_t)sizeof(*d);
        if (d->name_len) {
            crc = crc32_update(crc, p->name, d->name_len);
            payload_bytes += d->name_len;
        }
        if (d->font_len) {
            crc = crc32_update(crc, p->font_path, d->font_len);
            payload_bytes += d->font_len;
        }
        if (d->bg_len) {
            crc = crc32_update(crc, p->background_path, d->bg_len);
            payload_bytes += d->bg_len;
        }
    }

    preset_file_header_t hdr = {
        .magic = READER_PRESETS_MAGIC,
        .version = READER_PRESETS_VERSION,
        .slot_count = READER_PRESET_SLOTS,
        .payload_bytes = payload_bytes,
        .payload_crc = crc,
    };

    FILE *f = fopen(path, "wb");
    if (!f) return ESP_FAIL;

    bool ok = fwrite(&hdr, 1, sizeof(hdr), f) == sizeof(hdr);
    for (unsigned i = 0; ok && i < READER_PRESET_SLOTS; ++i) {
        const reader_preset_t *p = &clean.slots[i];
        const preset_disk_slot_t *d = &disk[i];
        ok = fwrite(d, 1, sizeof(*d), f) == sizeof(*d);
        if (ok && d->name_len) ok = fwrite(p->name, 1, d->name_len, f) == d->name_len;
        if (ok && d->font_len) ok = fwrite(p->font_path, 1, d->font_len, f) == d->font_len;
        if (ok && d->bg_len) ok = fwrite(p->background_path, 1, d->bg_len, f) == d->bg_len;
    }
    if (ok && fflush(f) != 0) ok = false;
    if (ok && fsync(fileno(f)) != 0) ok = false;
    if (fclose(f) != 0) ok = false;
    if (!ok) {
        remove_if_present(path);
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t reader_preset_store_load(reader_preset_store_t *store) {
    if (!store) return ESP_ERR_INVALID_ARG;
    const char *primary = READER_PRESETS_PATH;
    const char *bak = READER_PRESETS_PATH ".bak";

    esp_err_t err = read_file_into(primary, store);
    if (err == ESP_OK) return ESP_OK;
    if (err == ESP_ERR_NOT_FOUND || err == ESP_ERR_INVALID_STATE) {
        esp_err_t bak_err = read_file_into(bak, store);
        if (bak_err == ESP_OK) return ESP_OK;
        if (err == ESP_ERR_NOT_FOUND && bak_err == ESP_ERR_NOT_FOUND) {
            reader_preset_store_init(store);
            return ESP_OK;
        }
        return bak_err == ESP_ERR_NOT_FOUND ? err : bak_err;
    }
    return err;
}

esp_err_t reader_preset_store_save(const reader_preset_store_t *store) {
    if (!store) return ESP_ERR_INVALID_ARG;
    if (ensure_parent_dir() != ESP_OK) return ESP_FAIL;

    const char *primary = READER_PRESETS_PATH;
    const char *bak = READER_PRESETS_PATH ".bak";
    const char *tmp = READER_PRESETS_PATH ".tmp";

    // 按可读性而非文件存在性选择回滚副本；不覆盖无法确认状态的文件。
    // Pick the rollback copy by validity, not presence; don't overwrite ambiguous files.
    const esp_err_t primary_err = read_file_into(primary, NULL);
    if (primary_err != ESP_OK) {
        if (primary_err != ESP_ERR_NOT_FOUND && primary_err != ESP_ERR_INVALID_STATE) return primary_err;
        const esp_err_t bak_err = read_file_into(bak, NULL);
        if (bak_err != ESP_OK && !(primary_err == ESP_ERR_NOT_FOUND && bak_err == ESP_ERR_NOT_FOUND))
            return bak_err;
    }

    if (write_binary_file(tmp, store) != ESP_OK) return ESP_FAIL;
    if (primary_err == ESP_OK) {
        if ((remove(bak) != 0 && errno != ENOENT) || rename(primary, bak) != 0) goto fail;
    } else if (primary_err == ESP_ERR_INVALID_STATE) {
        // 已验证的 .bak 仍是当前有效版本。/ The verified .bak is still the committed version.
        if (unlink(primary) != 0) goto fail;
    }
    if (rename(tmp, primary) != 0) goto fail;
    remove_if_present(bak);
    return ESP_OK;

fail:
    // 若主文件已移走，加载器直接读 .bak；失败不再搬动唯一可读副本。
    // If the primary was moved, load .bak directly; don't move the only readable copy again on failure.
    remove_if_present(tmp);
    return ESP_FAIL;
}
