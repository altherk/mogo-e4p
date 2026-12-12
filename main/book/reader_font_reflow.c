/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：从读页提取字体布局身份及试排提交事务。
 * English: Layout identity and font trials extracted from the reader page.
 */
#include "reader_font_reflow.h"
#include "settings.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include <stdio.h>
#include <string.h>

static const char *TAG = "book";

void reader_font_layout_capture(reader_font_layout_t *font) {
    snprintf(font->path, sizeof(font->path), "%s", ttf_font_path());
    font->key = ttf_font_layout_key();
}

bool reader_font_layout_matches(const reader_font_layout_t *font) {
    return font->key == ttf_font_layout_key() && !strcmp(font->path, ttf_font_path());
}

reader_reflow_trial_result_t reader_font_reflow_select(const reader_reflow_t *reflow,
                                                       reader_font_layout_t *font, const char *path, size_t offset) {
    if (!path || !strcmp(ttf_font_path(), path)) return READER_REFLOW_TRIAL_RESTORED;
    unsigned embedded_slots = 0;
    for (int slot = TTF_FONT_SLOT_SYSTEM + 1; slot < TTF_FONT_SLOTS; ++slot) {
        if (ttf_font_slot_ready(slot)) ++embedded_slots;
    }
    const size_t original = reflow->position->page;
    size_t page;
    reflow->begin();
    esp_err_t open_err = ttf_font_open(path);
    if (open_err != ESP_OK) {
        const ttf_font_open_diag_t *d = ttf_font_last_open_diag();
        ESP_LOGW(TAG, "[DIAG/FONT_SWITCH] result=open_fail err=%d stage=%s errno=%d tables=%u magic=%08lx "
                 "tag=%s need=%lu psram_max=%lu book_fonts=%d embedded=%u target=%.96s",
                 (int)open_err, d ? ttf_font_open_stage_name(d->stage) : "?",
                 d ? d->err_no : 0, d ? (unsigned)d->num_tables : 0u,
                 d ? (unsigned long)d->magic : 0ul,
                 (d && d->missing_tag[0]) ? d->missing_tag : "none",
                 d ? (unsigned long)d->need_bytes : 0ul,
                 d ? (unsigned long)d->largest_psram : 0ul,
                 (int)app_settings_book_fonts(), embedded_slots, path);
        // 打开失败可由字体层恢复旧槽；此时无需再次重排。/ The font layer may restore the original slot on open failure; no rebuild is needed then.
        if (reader_font_layout_matches(font)) {
            reflow->end();
            return READER_REFLOW_TRIAL_RESTORED;
        }
    } else if (!reflow->build(offset, &page)) {
        ESP_LOGW(TAG, "[DIAG/FONT_SWITCH] result=reflow_fail px=%d psram=%u/%u book_fonts=%d embedded=%u target=%.96s",
                 *reflow->px,
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
                 (int)app_settings_book_fonts(), embedded_slots, path);
    } else {
        app_settings_set_font_path(path);
        if (!strcmp(app_settings_font_path(), path)) {
            reflow->position->page = page;
            reader_font_layout_capture(font);
            reflow->end();
            ESP_LOGI(TAG, "[DIAG/FONT_SWITCH] result=ok px=%d book_fonts=%d embedded=%u target=%.96s",
                 *reflow->px, (int)app_settings_book_fonts(), embedded_slots, path);
            return READER_REFLOW_TRIAL_APPLIED;
        }
        ESP_LOGW(TAG, "[DIAG/FONT_SWITCH] result=nvs_mismatch saved=%.64s target=%.64s",
                 app_settings_font_path(), path);
    }
    // 回退到内置字体或同名但已替换的文件，不等于恢复原页。/ A built-in fallback or same-name replacement is not the original laid-out face.
    bool restored = font->path[0] && ttf_font_open(font->path) == ESP_OK &&
        reader_font_layout_matches(font) && reflow->build(offset, &page) && page == original;
    reflow->end();
    return restored ? READER_REFLOW_TRIAL_RESTORED : READER_REFLOW_TRIAL_LOST;
}
