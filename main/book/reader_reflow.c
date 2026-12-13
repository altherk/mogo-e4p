/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：从阅读页面提取设置重排事务；保留校验、回滚和持久化顺序。
 * English: Setting reflow transactions extracted from the reader page, preserving validation, rollback and persistence order.
 */
#include "reader_reflow.h"
#include <string.h>
#include "book_layout.h"
#include "settings.h"

bool reader_reflow_layout(const reader_reflow_t *reflow, int next_px,
                          const int next_margins[READER_REFLOW_MARGINS],
                          uint8_t next_line, uint8_t next_paragraph) {
    if (next_px < BOOK_READER_PX_MIN || next_px > BOOK_READER_PX_MAX ||
        next_line < BOOK_READER_LINE_MIN || next_line > BOOK_READER_LINE_MAX ||
        app_settings_book_paragraph_value(app_settings_book_paragraph_level(next_paragraph)) != next_paragraph)
        return false;
    bool margins_changed = false;
    for (int i = 0; i < READER_REFLOW_MARGINS; ++i) {
        const int max = (i == READER_REFLOW_TOP || i == READER_REFLOW_BOTTOM)
            ? READER_REFLOW_MARGIN_V_MAX : READER_REFLOW_MARGIN_MAX;
        if (next_margins[i] < READER_REFLOW_MARGIN_MIN || next_margins[i] > max)
            return false;
        if (next_margins[i] != reflow->margins[i]) margins_changed = true;
    }
    if (next_px == *reflow->px && !margins_changed && next_line == app_settings_book_line_spacing() &&
        next_paragraph == app_settings_book_paragraph_spacing()) return false;
    size_t offset = book_layout_page_start_offset(reflow->position->page);
    int old_px = *reflow->px, old_margins[READER_REFLOW_MARGINS];
    memcpy(old_margins, reflow->margins, sizeof(old_margins));
    uint8_t old_line = app_settings_book_line_spacing();
    uint8_t old_paragraph = app_settings_book_paragraph_spacing();
    reflow->begin();
    *reflow->px = next_px;
    memcpy(reflow->margins, next_margins, sizeof(old_margins));
    *reflow->line_spacing = next_line;
    book_layout_set_spacing(next_line, next_paragraph);
    // 正文带变动后，题头预留和悬挂标点余量跟随当前边距重算。
    // After the body band changes, recompute heading reservation and hanging slack from current margins.
    book_layout_set_right_slack(reflow->margins[READER_REFLOW_RIGHT]);
    size_t page;
    bool ok = reflow->build(offset, &page);
    if (ok) reflow->position->page = page;
    else {
        *reflow->px = old_px;
        memcpy(reflow->margins, old_margins, sizeof(old_margins));
        *reflow->line_spacing = old_line;
        book_layout_set_spacing(old_line, old_paragraph);
        book_layout_set_right_slack(reflow->margins[READER_REFLOW_RIGHT]);
        (void)reflow->build(offset, NULL);
    }
    reflow->end();
    if (!ok) return false;
    app_settings_set_book_px((uint8_t)*reflow->px);
    app_settings_set_book_margin_left((uint8_t)reflow->margins[READER_REFLOW_LEFT]);
    app_settings_set_book_margin_right((uint8_t)reflow->margins[READER_REFLOW_RIGHT]);
    app_settings_set_book_margin_top((uint8_t)reflow->margins[READER_REFLOW_TOP]);
    app_settings_set_book_margin_bottom((uint8_t)reflow->margins[READER_REFLOW_BOTTOM]);
    app_settings_set_book_line_spacing(next_line);
    app_settings_set_book_paragraph_spacing(next_paragraph);
    reflow->save();
    return true;
}

bool reader_reflow_typography(const reader_reflow_t *reflow, int tracking_index) {
    if (tracking_index < 0 || tracking_index >= APP_BOOK_TRACK_COUNT) return false;
    int old_index = app_settings_book_tracking();
    if (tracking_index == old_index) return false;
    size_t offset = book_layout_page_start_offset(reflow->position->page);
    reflow->begin();
    book_layout_set_typography(tracking_index + APP_BOOK_TRACK_MIN);
    size_t page;
    bool ok = reflow->build(offset, &page);
    if (ok) reflow->position->page = page;
    else {
        book_layout_set_typography(old_index + APP_BOOK_TRACK_MIN);
        (void)reflow->build(offset, NULL);
    }
    reflow->end();
    if (!ok) return false;
    app_settings_set_book_tracking((uint8_t)tracking_index);
    reflow->save();
    return true;
}

bool reader_reflow_indent(const reader_reflow_t *reflow, int em, int adjustment) {
    if (em < 0 || em > 3 || adjustment < -100 || adjustment > 100 ||
        (em == app_settings_book_indent() && adjustment == app_settings_book_indent_adjust()))
        return false;
    size_t offset = book_layout_page_start_offset(reflow->position->page);
    uint8_t old_em = app_settings_book_indent();
    int old_adjustment = app_settings_book_indent_adjust();
    reflow->begin();
    book_layout_set_first_line_indent((unsigned)em);
    book_layout_set_first_line_indent_adjust(adjustment);
    size_t page;
    bool ok = reflow->build(offset, &page);
    if (ok) reflow->position->page = page;
    else {
        book_layout_set_first_line_indent(old_em);
        book_layout_set_first_line_indent_adjust(old_adjustment);
        (void)reflow->build(offset, NULL);
    }
    reflow->end();
    if (!ok) return false;
    app_settings_set_book_indent((uint8_t)em);
    app_settings_set_book_indent_adjust((int8_t)adjustment);
    reflow->save();
    return true;
}

static void reader_reflow_set_option(int kind, bool value) {
    if (kind == 0) app_settings_set_reader_statusbar(value);
    else if (kind == 1) {
        app_settings_set_reader_hide_images(value);
        book_layout_set_images_visible(!value);
    } else {
        app_settings_set_book_vertical(value);
        book_layout_set_vertical(value);
    }
}

bool reader_reflow_option_locked(const reader_reflow_t *reflow, int kind, bool previous, size_t offset) {
    if (kind < 0 || kind > 3) return false;
    if (kind == 3) book_layout_set_book_styles(!previous);
    else reader_reflow_set_option(kind, !previous);
    size_t page;
    bool ok = reflow->build(offset, &page);
    if (ok && kind == 3) ok = app_settings_set_book_styles(!previous);
    if (ok) reflow->position->page = page;
    else {
        if (kind == 3) book_layout_set_book_styles(previous);
        else reader_reflow_set_option(kind, previous);
        (void)reflow->build(offset, NULL);
    }
    return ok;
}


reader_reflow_trial_result_t reader_reflow_trial_locked(reader_position_t *position,size_t offset,bool needs_layout,
                                                         const reader_reflow_trial_ops_t *ops) {
    ops->stage(ops->ctx,true);
    size_t page=position->page;
    bool ready=true;
    if (needs_layout) {
        ready=ops->build(offset,&page);
    }
    if (ready && ops->persist(ops->ctx)) {
        position->page=page;
        return READER_REFLOW_TRIAL_APPLIED;
    }
    ops->stage(ops->ctx,false);
    if (needs_layout) {
        if (!ops->build(offset,NULL)) return READER_REFLOW_TRIAL_LOST;
    }
    return READER_REFLOW_TRIAL_RESTORED;
}
