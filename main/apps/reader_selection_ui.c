/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: GPL-3.0-only AND Apache-2.0
 * 中文：从 app_book.c 迁入的交互逻辑保留 Apache-2.0；新增模块边界适用 GPL-3.0-only。
 * English: Interaction logic moved from app_book.c retains Apache-2.0; the new module boundary is GPL-3.0-only.
 * 中文：从阅读页迁入的查词、长按选字和划线菜单交互。
 * English: Dictionary, long-press selection and highlight menus moved from the reading page.
 */
#include "reader_selection_ui.h"
#include "book/reader_dictionary.h"
#include "font/ttf_font.h"
#include "settings/settings.h"
#include <stdint.h>
#include <string.h>

void reader_selection_ui_cancel(reader_selection_ui_t *state) {
    reader_dictionary_cancel();
    reader_selection_cancel(state->selection);
    ttf_font_release_panel();
    *state->dictionary = (ui_reader_dictionary_t){0};
    *state->menu = (ui_reader_highlight_menu_t){0};
    *state->highlight_id = 0;
    *state->rehighlight = false;
    state->existing_hold = false;
    *state->feedback = false;
    *state->notice_until = 0;
    state->history_count = 0;
}
static app_redraw_t dictionary_dismiss(reader_selection_ui_t *state,const reader_selection_ui_hooks_t *hooks) {
    reader_selection_ui_cancel(state);
    hooks->invalidate();
    return APP_REDRAW_PAGE;
}
static void dictionary_query_at(reader_selection_ui_t *state,size_t chapter,
    const reader_selection_ui_hooks_t *hooks,const char *query,book_dictionary_kind_t kind,
    bool single, size_t index) {
    char saved[129]; hooks->copy_text(saved, sizeof(saved), query);
    // 词典卡片打开时预载独立字体到面板槽；空设置时释放旧面板字体。
    // Preload the dedicated dictionary face into the panel slot on open; release it when unset.
    const char *dict_font = app_settings_dictionary_font_path();
    if (dict_font[0]) ttf_font_prepare_panel(dict_font);
    else ttf_font_release_panel();
    memset(state->result, 0, sizeof*state->result);
    hooks->copy_text(state->result->query, sizeof(state->result->query), saved);
    state->result->kind = state->dictionary->kind = kind;
    state->dictionary->can_character = false;
    state->dictionary->next_offset = 0;
    state->dictionary->loading = single ? reader_dictionary_start_at(kind, saved, index)
                                        : reader_dictionary_start(kind, saved);
    if (!state->dictionary->loading) state->result->status = BOOK_DICTIONARY_BUSY;
    state->dictionary->open = true; state->dictionary->offset = 0;
    state->history_count = 0;
    state->source_index = single ? index : 0;
    state->chapter = chapter;
}
static void dictionary_query(reader_selection_ui_t *state,size_t chapter,
    const reader_selection_ui_hooks_t *hooks,const char *query,book_dictionary_kind_t kind) {
    dictionary_query_at(state, chapter, hooks, query, kind, false, 0);
}
void reader_selection_ui_set_query(reader_selection_ui_t *state,const reader_selection_ui_hooks_t *hooks,const char *query) {
    if (!state || !hooks || !query || !*query) return;
    char english[READER_SELECTION_BYTES + 1];
    book_dictionary_kind_t kind = reader_selection_english_key(query, english)
        ? BOOK_DICTIONARY_EN_ZH : BOOK_DICTIONARY_CHINESE;
    if (state->dictionary->kind == BOOK_DICTIONARY_EN_EN && kind == BOOK_DICTIONARY_EN_ZH)
        kind = BOOK_DICTIONARY_EN_EN;
    dictionary_query(state, state->chapter, hooks, query, kind);
}
static EpdRect dictionary_union(EpdRect a, EpdRect b) {
    int right = a.x + a.width > b.x + b.width ? a.x + a.width : b.x + b.width;
    int bottom = a.y + a.height > b.y + b.height ? a.y + a.height : b.y + b.height;
    if (b.x < a.x) a.x = b.x;
    if (b.y < a.y) a.y = b.y;
    a.width = right - a.x; a.height = bottom - a.y; return a;
}
static bool dictionary_handle(reader_selection_ui_t *state,const book_layout_glyph_t *g,
    size_t count,int x,int y,bool *first) {
    return reader_view_selection_handle(state->selection,g,count,x,y,first);
}
static void highlight_open_menu(reader_selection_ui_t *state,const reader_selection_ui_frame_t *frame,
    const reader_selection_ui_hooks_t *hooks,ui_hl_menu_mode_t mode,const book_layout_glyph_t *g,size_t count) {
    const bool has_note = *state->highlight_id && hooks->has_note(*state->highlight_id);
    EpdRect bounds = reader_view_selection_bounds(state->selection,g,count,frame->width,frame->height);
    (void)ui_reader_highlight_menu_layout(state->menu, mode, hooks->card_book(),
                                          state->selection->dict_eligible, has_note,
                                          bounds, frame->width, frame->height, 48);
}
static void highlight_open_dictionary(reader_selection_ui_t *state,const reader_selection_ui_frame_t *frame,
    const reader_selection_ui_hooks_t *hooks,const book_layout_glyph_t *g,size_t count) {
    uint32_t start, end; int max_y = 0;
    if (reader_selection_range(state->selection, g, count, &start, &end))
        for (size_t i = 0; i < count; ++i)
            if (g[i].start >= start && g[i].start < end && g[i].y + g[i].height > max_y) max_y = g[i].y + g[i].height;
    state->dictionary->top = max_y >= frame->height / 2 ? 0 : frame->height - 584;
    char english[READER_SELECTION_BYTES + 1];
    book_dictionary_kind_t kind = reader_selection_english_key(state->selection->query, english)
        ? BOOK_DICTIONARY_EN_ZH : BOOK_DICTIONARY_CHINESE;
    state->character = 0;
    dictionary_query(state,frame->chapter,hooks,state->selection->query, kind);
}
// 再次点击/长按划线区域时的宽松命中半径：覆盖字格间隙、行距与行首行尾附近，不必精准按在字上。
// Generous hit radius for re-tapping/holding a highlighted area: covers glyph gaps, line spacing and line edges.
#define READER_HIGHLIGHT_HIT_RADIUS 40
static uint32_t highlight_hit_at(const reader_selection_ui_hooks_t *hooks, uint16_t chapter,
    const reader_selection_ui_frame_t *frame, const book_layout_glyph_t *g, size_t count, int x, int y,
    uint32_t *from, uint32_t *to) {
    uint32_t best_id = 0;
    int64_t best = INT64_MAX;
    for (size_t i = 0; i < count; ++i) {
        if (g[i].start >= frame->len) continue;
        int dx = x < g[i].x ? g[i].x - x : x >= g[i].x + g[i].width ? x - (g[i].x + g[i].width - 1) : 0;
        int dy = y < g[i].y ? g[i].y - y : y >= g[i].y + g[i].height ? y - (g[i].y + g[i].height - 1) : 0;
        if (dx > READER_HIGHLIGHT_HIT_RADIUS || dy > READER_HIGHLIGHT_HIT_RADIUS) continue;
        const int64_t d = (int64_t)dx * dx + (int64_t)dy * dy;
        if (d >= best) continue;
        uint32_t f = 0, t = 0;
        const uint32_t id = hooks->hit(chapter, g[i].start, &f, &t);
        if (!id) continue;
        best = d;
        best_id = id;
        if (from) *from = f;
        if (to) *to = t;
    }
    return best_id;
}
app_redraw_t reader_selection_ui_gesture(reader_selection_ui_t *state,const reader_selection_ui_frame_t *frame,
    const reader_selection_ui_hooks_t *hooks,app_ctx_t *ctx,const ui_gesture_event_t *ev,bool *handled,EpdRect *area) {
    if (!frame->reading || !frame->text) return APP_REDRAW_NONE;
    bool active = state->selection->active;
    // 未进入选区时再次轻点已划线区域：直接弹出已有划线操作框（注释/重新划线/删除）。
    // Tapping an existing highlight while no selection is open pops the existing-highlight menu.
    if (!active && ev->type == UI_GESTURE_TAP && !frame->blocked) {
        size_t tap_count = 0;
        const book_layout_glyph_t *tap_g = book_layout_glyphs(frame->page, &tap_count);
        if (tap_g && tap_count && hooks->card_book() && hooks->highlights_loaded()) {
            uint32_t from = 0, to = 0;
            const uint32_t id = highlight_hit_at(hooks, (uint16_t)frame->chapter, frame, tap_g, tap_count,
                                                 ev->x0, ev->y0, &from, &to);
            if (id && reader_selection_select_range(state->selection, frame->text, frame->len, tap_g, tap_count,
                    frame->page, book_layout_generation(), from, to)) {
                state->chapter = frame->chapter;
                *state->highlight_id = id;
                state->existing_hold = false;
                *state->rehighlight = false;
                highlight_open_menu(state, frame, hooks, UI_HL_MENU_EXISTING, tap_g, tap_count);
                *handled = true;
                hooks->invalidate();
                return APP_REDRAW_PAGE;
            }
        }
    }
    if (!active && (ev->type != UI_GESTURE_LONG_PRESS || frame->blocked)) return APP_REDRAW_NONE;
    *handled = true;
    size_t count = 0;
    const book_layout_glyph_t *g = book_layout_glyphs(frame->page, &count);
    if (active && (state->selection->generation != book_layout_generation() ||
        state->selection->page != frame->page || !g)) return dictionary_dismiss(state,hooks);
    const bool vertical = book_layout_vertical();
    if (ev->type == UI_GESTURE_CANCEL) {
        if (state->existing_hold) {
            state->existing_hold = false;
            return dictionary_dismiss(state,hooks);
        }
        if (!state->selection->dragging) return APP_REDRAW_NONE;
        EpdRect old = ui_reader_dictionary_selection_ex(ctx->fb, state->selection, g, count, vertical);
        reader_selection_ui_cancel(state); *area = old; *state->feedback = true;
        return APP_REDRAW_AREA;
    }
    if (active && (state->dictionary->open || state->menu->mode != UI_HL_MENU_NONE || *state->rehighlight) &&
        !state->selection->dragging &&
        (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R ||
         ev->type == UI_GESTURE_SWIPE_U || ev->type == UI_GESTURE_SWIPE_D)) return dictionary_dismiss(state,hooks);
    if (ev->type == UI_GESTURE_PRESS && active && *state->rehighlight && !state->selection->dragging) {
        bool first = false;
        if (dictionary_handle(state,g, count, ev->x0, ev->y0, &first)) {
            if (first) { size_t at = state->selection->anchor; state->selection->anchor = state->selection->focus; state->selection->focus = at; }
            state->selection->dragging = true;
            state->selection->extend_word = false;
            state->feedback_ms = ctx->now_ms;
        }
        return APP_REDRAW_NONE;
    }
    if (ev->type == UI_GESTURE_LONG_PRESS) {
        if (active && (state->dictionary->open || state->menu->mode != UI_HL_MENU_NONE || *state->rehighlight)) {
            bool first = false;
            if (!dictionary_handle(state,g, count, ev->x0, ev->y0, &first)) return APP_REDRAW_NONE;
            if (first) { size_t at = state->selection->anchor; state->selection->anchor = state->selection->focus; state->selection->focus = at; }
            reader_dictionary_cancel();
            state->dictionary->open = false;
            *state->menu = (ui_reader_highlight_menu_t){0};
            state->selection->dragging = true;
            state->selection->extend_word = false;
            state->feedback_ms = ctx->now_ms;
            // 当前接触只能区域绘制；先重绘原页，再恢复选区。/ Active contacts use area output; restore the base page and then its selection.
            hooks->render(ctx, ctx->fb); *area = (EpdRect){0,0,frame->width,frame->height};
            *state->feedback = true; return APP_REDRAW_AREA;
        }
        hooks->invalidate_locked();
        if (!g) {
            *state->notice_until = ctx->now_ms + 2400;
            hooks->render(ctx, ctx->fb); *area = (EpdRect){208,150,268,68};
            *state->feedback = true; return APP_REDRAW_AREA;
        }
        *state->notice_until = 0;
        // 长按命中已划线内容时，自动框选整条划线供重划、写注释或删除。
        // Holding an existing highlight selects the whole highlight for re-highlighting, notes or deletion.
        if (hooks->card_book() && hooks->highlights_loaded()) {
            uint32_t from = 0, to = 0;
            const uint32_t id = highlight_hit_at(hooks, (uint16_t)frame->chapter, frame, g, count,
                                                 ev->x0, ev->y0, &from, &to);
            if (id && reader_selection_select_range(state->selection,frame->text,frame->len,g,count,
                    frame->page,book_layout_generation(),from,to)) {
                state->chapter = frame->chapter;
                *state->highlight_id = id;
                state->existing_hold = true;
                *state->rehighlight = false;
                *state->menu = (ui_reader_highlight_menu_t){0};
                hooks->render(ctx, ctx->fb);
                *area = (EpdRect){0, 0, frame->width, frame->height};
                *state->feedback = true;
                return APP_REDRAW_AREA;
            }
        }
        if (!reader_selection_begin(state->selection, frame->text, frame->len, g, count,
            frame->page, book_layout_generation(), ev->x0, ev->y0)) return APP_REDRAW_NONE;
        state->chapter = frame->chapter;
        *state->highlight_id = 0;
        *state->rehighlight = false;
        state->existing_hold = false;
        *state->menu = (ui_reader_highlight_menu_t){0};
        state->feedback_ms = ctx->now_ms;
        *area = ui_reader_dictionary_selection_ex(ctx->fb, state->selection, g, count, vertical);
        *state->feedback = true; return APP_REDRAW_AREA;
    }
    if (ev->type == UI_GESTURE_MOVE && state->selection->dragging && ctx->now_ms - state->feedback_ms >= 120) {
        reader_selection_t previous = *state->selection;
        if (!reader_selection_move(state->selection, frame->text, frame->len, g, count, ev->x, ev->y)) return APP_REDRAW_NONE;
        EpdRect old = ui_reader_dictionary_selection_ex(ctx->fb, &previous, g, count, vertical);
        EpdRect next = ui_reader_dictionary_selection_ex(ctx->fb, state->selection, g, count, vertical);
        *area = dictionary_union(old, next); *state->feedback = true;
        state->feedback_ms = ctx->now_ms; return APP_REDRAW_AREA;
    }
    if (ev->type == UI_GESTURE_RELEASE && state->existing_hold) {
        state->existing_hold = false;
        highlight_open_menu(state,frame,hooks,UI_HL_MENU_EXISTING, g, count);
        return APP_REDRAW_PAGE;
    }
    if (ev->type == UI_GESTURE_RELEASE && state->selection->dragging) {
        (void)reader_selection_move(state->selection, frame->text, frame->len, g, count, ev->x, ev->y);
        state->selection->dragging = false;
        if (*state->highlight_id && hooks->card_book() && hooks->highlights_loaded()) {
            uint32_t start = 0, end = 0, updated_id = 0;
            if (reader_selection_range(state->selection, g, count, &start, &end) &&
                hooks->change(*state->highlight_id,start,end,&updated_id)) {
                *state->highlight_id = updated_id;
                if (hooks->range(updated_id,&start,&end)) {
                    (void)reader_selection_select_range(state->selection, frame->text, frame->len, g, count,
                        frame->page, book_layout_generation(), start,end);
                }
                *state->rehighlight = false;
                highlight_open_menu(state,frame,hooks,UI_HL_MENU_EXISTING, g, count);
                return APP_REDRAW_PAGE;
            }
            hooks->notice("更新划线失败，请检查 TF 卡",ctx->now_ms + 2200);
            return dictionary_dismiss(state,hooks);
        }
        if (hooks->card_book()) {
            highlight_open_menu(state,frame,hooks,UI_HL_MENU_SELECT, g, count);
            return APP_REDRAW_PAGE;
        }
        if (state->selection->dict_eligible) {
            highlight_open_dictionary(state,frame,hooks,g, count);
            return APP_REDRAW_PAGE;
        }
        hooks->notice("选区超过查词长度上限",ctx->now_ms + 2200);
        return dictionary_dismiss(state,hooks);
    }
    if (ev->type == UI_GESTURE_TAP && state->menu->mode != UI_HL_MENU_NONE) {
        ui_hl_action_t action = ui_reader_highlight_menu_hit(state->menu, ev->x0, ev->y0);
        if (action == UI_HL_ACTION_NONE) return dictionary_dismiss(state,hooks);
        if (action == UI_HL_ACTION_HIGHLIGHT) {
            if (!hooks->card_book()) return dictionary_dismiss(state,hooks);
            if (!hooks->highlights_loaded()) hooks->highlights_load();
            uint32_t start = 0, end = 0, new_id = 0;
            if (reader_selection_range(state->selection, g, count, &start, &end) &&
                hooks->change(0,start,end,&new_id)) {
                *state->highlight_id = new_id;
                if (hooks->range(new_id,&start,&end)) {
                    (void)reader_selection_select_range(state->selection, frame->text, frame->len, g, count,
                        frame->page, book_layout_generation(), start,end);
                }
                highlight_open_menu(state,frame,hooks,UI_HL_MENU_JUST_SAVED, g, count);
                return APP_REDRAW_PAGE;
            }
            hooks->notice("保存划线失败，请检查 TF 卡",ctx->now_ms + 2200);
            return dictionary_dismiss(state,hooks);
        }
        if (action == UI_HL_ACTION_DICTIONARY) {
            if (!state->selection->dict_eligible) return APP_REDRAW_NONE;
            *state->menu = (ui_reader_highlight_menu_t){0};
            highlight_open_dictionary(state,frame,hooks,g, count);
            return APP_REDRAW_PAGE;
        }
        if (action == UI_HL_ACTION_NOTE) {
            uint32_t target_id = *state->highlight_id;
            if (target_id && hooks->note(target_id)) return APP_REDRAW_PAGE;
            return dictionary_dismiss(state,hooks);
        }
        if (action == UI_HL_ACTION_REHIGHLIGHT) {
            *state->menu = (ui_reader_highlight_menu_t){0};
            *state->rehighlight = true;
            return APP_REDRAW_PAGE;
        }
        if (action == UI_HL_ACTION_DELETE) {
            if (*state->highlight_id && hooks->remove_failed(*state->highlight_id))
                hooks->notice("删除保存失败，请检查 TF 卡",ctx->now_ms + 2200);
            return dictionary_dismiss(state,hooks);
        }
        return APP_REDRAW_NONE;
    }
    if (ev->type == UI_GESTURE_TAP && *state->rehighlight && !state->selection->dragging) {
        return dictionary_dismiss(state,hooks);
    }
    if (ev->type == UI_GESTURE_TAP && state->dictionary->open) {
        ui_dictionary_action_t action = ui_reader_dictionary_action(state->dictionary, ev->x0, ev->y0);
        if (action == UI_DICTIONARY_CLOSE) return dictionary_dismiss(state,hooks);
        if (action == UI_DICTIONARY_SOURCE) {
            size_t count = reader_dictionary_candidate_count(state->dictionary->kind);
            if (count < 2) {
                hooks->notice("仅启用一部词典，可在设置→系统→词典中启用更多", ctx->now_ms + 2200);
                return APP_REDRAW_PAGE;
            }
            size_t current = state->source_index < count ? state->source_index : 0;
            const char *current_query = state->result->query[0] ? state->result->query : state->selection->query;
            char saved[129]; hooks->copy_text(saved, sizeof(saved), current_query);
            // 依次尝试后续候选：单个候选启动失败时继续向后，避免点「来源」没有反应。
            // Try subsequent candidates in turn so one failed start does not swallow the tap.
            for (size_t step = 1; step <= count; ++step) {
                size_t next = (current + step) % count;
                dictionary_query_at(state, frame->chapter, hooks, saved, state->dictionary->kind, true, next);
                if (state->dictionary->loading) break;
            }
            return APP_REDRAW_PAGE;
        }
        if (action == UI_DICTIONARY_EDIT) {
            if (!hooks->edit_query) return APP_REDRAW_NONE;
            const char *current_query = state->result->query[0] ? state->result->query : state->selection->query;
            return hooks->edit_query(current_query);
        }
        if (action == UI_DICTIONARY_EN_ZH || action == UI_DICTIONARY_EN_EN) {
            book_dictionary_kind_t kind = action == UI_DICTIONARY_EN_ZH ? BOOK_DICTIONARY_EN_ZH : BOOK_DICTIONARY_EN_EN;
            if (kind == state->dictionary->kind) return APP_REDRAW_NONE;
            const char *current_query = state->result->query[0] ? state->result->query : state->selection->query;
            dictionary_query(state,frame->chapter,hooks,current_query, kind);
        } else if (action == UI_DICTIONARY_PREV || action == UI_DICTIONARY_NEXT) {
            if (!reader_view_dictionary_step(state->dictionary,state->result,state->history,
                                             &state->history_count,action)) return APP_REDRAW_NONE;
        } else if (action == UI_DICTIONARY_CHARACTER) {
            char one[READER_SELECTION_BYTES + 1];
            state->character = reader_selection_character(state->selection->query, state->character, one);
            if (!one[0]) return APP_REDRAW_NONE;
            dictionary_query(state,frame->chapter,hooks,one, BOOK_DICTIONARY_CHINESE);
        } else return APP_REDRAW_NONE;
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}
app_redraw_t reader_selection_ui_tick(reader_selection_ui_t *state,const reader_selection_ui_frame_t *frame,
    const reader_selection_ui_hooks_t *hooks,app_ctx_t *ctx) {
    // 调整端点时只做跟手输出；取消并抬手后再归一，不把整页刷新塞进拖动中。
    // Endpoint drags use live output; normalize a cancelled drag after release, outside the active contact.
    if (frame->reading && frame->presented && !state->dictionary->open &&
        state->menu->mode == UI_HL_MENU_NONE && !state->selection->dragging &&
        !state->existing_hold && !*state->rehighlight &&
        (!ctx->touch || !ctx->touch->touched))
        return APP_REDRAW_PAGE;
    if (*state->notice_until && ctx->now_ms >= *state->notice_until &&
        (!ctx->touch || !ctx->touch->touched)) {
        *state->notice_until = 0;
        return APP_REDRAW_PAGE;
    }
    if (!state->selection->active) return APP_REDRAW_NONE;
    if (!frame->reading || !frame->text || state->chapter != frame->chapter ||
        state->selection->generation != book_layout_generation() ||
        state->selection->page != frame->page || frame->stale()) return dictionary_dismiss(state,hooks);
    if (state->dictionary->loading && (!ctx->touch || !ctx->touch->touched) &&
        reader_dictionary_poll(state->result)) {
        state->source_index = reader_dictionary_matched_index();
        reader_view_dictionary_ready(state->dictionary,state->result,state->history_count);
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}
