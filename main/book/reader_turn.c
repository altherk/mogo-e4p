/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：从阅读页面提取目标页选择和刷新许可，保留跨章可选保存及加载顺序。
 * English: Target selection and refresh eligibility extracted from the book page, retaining optional cross-chapter save/load order.
 */
#include "reader_turn.h"

reader_turn_result_t reader_turn_move(reader_position_t *position, int direction,
                                      size_t pages, size_t chapters,
                                      const reader_turn_ops_t *ops) {
    if (direction > 0 && position->page + 1 < pages) ++position->page;
    else if (direction < 0 && position->page) --position->page;
    else if (direction > 0 && position->chapter + 1 < chapters) {
        if (ops->save) ops->save(ops->context);
        return ops->load(ops->context, position->chapter + 1, false)
            ? READER_TURN_MOVED : READER_TURN_LOAD_FAILED;
    } else if (direction < 0 && position->chapter) {
        if (ops->save) ops->save(ops->context);
        return ops->load(ops->context, position->chapter - 1, true)
            ? READER_TURN_MOVED : READER_TURN_LOAD_FAILED;
    } else return READER_TURN_EDGE;
    return READER_TURN_MOVED;
}

reader_hidden_result_t reader_turn_scan_hidden(reader_position_t *position, int direction, size_t chapters,
                                              size_t (*pages)(void), bool (*hidden)(size_t),
                                              const reader_turn_ops_t *ops, unsigned budget,
                                              bool (*pause)(void *), void *pause_ctx) {
    unsigned loads = 0;
    while (hidden(position->page)) {
        if (direction > 0 && position->page + 1 < pages()) {
            ++position->page;
        } else if (direction < 0 && position->page) {
            --position->page;
        } else {
            size_t chapter;
            if (direction > 0 && position->chapter + 1 < chapters) chapter = position->chapter + 1;
            else if (direction < 0 && position->chapter) chapter = position->chapter - 1;
            else return (reader_hidden_result_t){.status = READER_HIDDEN_EDGE};
            if (loads == budget || (pause && pause(pause_ctx)))
                return (reader_hidden_result_t){.status = READER_HIDDEN_MORE, .next_chapter = chapter};
            ++loads;
            if (!ops->load(ops->context, chapter, direction < 0))
                return (reader_hidden_result_t){.status = READER_HIDDEN_FAILED};
        }
    }
    return (reader_hidden_result_t){.status = READER_HIDDEN_VISIBLE};
}

reader_hidden_result_t reader_turn_skip_hidden(reader_position_t *position, int direction, size_t chapters,
                                              size_t (*pages)(void), bool (*hidden)(size_t),
                                              const reader_turn_ops_t *ops) {
    enum { CHAPTER_SCAN_BUDGET = 128 };
    return reader_turn_scan_hidden(position, direction, chapters, pages, hidden, ops,
                                   CHAPTER_SCAN_BUDGET, NULL, NULL);
}

reader_turn_effects_t reader_turn_effects(const reader_turn_frame_t *frame) {
    return (reader_turn_effects_t){
        .text = !frame->chrome_changed && frame->area_redraw && !frame->images &&
                (frame->background ? frame->from_stable : frame->from_text),
        .water = !frame->chrome_changed && frame->area_redraw && !frame->cleanup &&
                 frame->water_effect && frame->from_stable && !frame->images,
        .footer_strong = !frame->chrome_changed && !frame->cleanup && frame->chapter_changed,
    };
}
