/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：阅读预设抽屉的卡片、弹层、重命名和 TF 保存事务；不负责重排或推屏。
 * English: Reader preset cards, modals, rename and TF transactions; no reflow or display push.
 */
#include "reader_presets_panel.h"
#include "board_sd.h"
#include "usb_storage.h"
#include "ui/ui_keyboard.h"
#include "ui/ui_kit.h"
#include "ui/ui_locale.h"
#include "ui/ui_text_input.h"
#include <stdio.h>
#include <string.h>
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#endif
#ifndef EXT_RAM_BSS_ATTR
#define EXT_RAM_BSS_ATTR
#endif

// 阅读排版样式（5 槽位预设）状态：数据缓存在 PSRAM，仅存 TF 卡，零 NVS 占用。
// Reader typography presets (5 slots) state: cached in PSRAM, TF-only storage with zero NVS footprint.
static EXT_RAM_BSS_ATTR reader_preset_store_t s_presets_store;
static bool s_presets_loaded;
static bool s_presets_card_mounted;
static ui_preset_modal_t s_preset_modal;
static int s_preset_modal_slot = -1;
static int s_preset_pressed_more = -1;
static bool s_preset_feedback_pending;
static bool s_preset_sheet_partial_pending;
static char s_preset_notice[96];
static int s_preset_apply_pending = -1;
static int s_preset_rename_slot = -1;
static char s_preset_rename_draft[READER_PRESET_NAME_MAX];
static char s_preset_rename_notice[64];
static ui_text_edit_t s_preset_rename_input;

static void preset_copy_text(char *out, size_t cap, const char *in) {
    if (!cap) return;
    in = ui_tr(in);
    size_t n = strlen(in);
    if (n >= cap) {
        n = cap - 1;
        while (n && ((unsigned char)in[n] & 0xc0u) == 0x80u) --n;
    }
    memcpy(out, in, n);
    out[n] = 0;
}

void reader_presets_reset_state(bool clear_cache) {
    s_preset_modal = UI_PRESET_MODAL_NONE;
    s_preset_modal_slot = -1;
    s_preset_pressed_more = -1;
    s_preset_feedback_pending = false;
    s_preset_sheet_partial_pending = false;
    s_preset_apply_pending = -1;
    s_preset_notice[0] = 0;
    if (clear_cache) {
        s_presets_loaded = false;
        s_presets_card_mounted = false;
        reader_preset_store_init(&s_presets_store);
    }
}

void reader_presets_refresh_from_card(void) {
    board_sd_info_t sd = {0};
    board_sd_get_info(&sd);
    const bool mounted = sd.present && sd.mounted && !usb_storage_active();
    s_presets_card_mounted = mounted;
    if (!mounted) {
        s_presets_loaded = false;
        reader_preset_store_init(&s_presets_store);
        return;
    }
    if (!s_presets_loaded)
        s_presets_loaded = reader_preset_store_load(&s_presets_store) == ESP_OK;
}

ui_reader_presets_view_t reader_presets_build_view(void) {
    ui_reader_presets_view_t view = {
        .store = (s_presets_loaded && s_presets_card_mounted) ? &s_presets_store : NULL,
        .card_mounted = s_presets_card_mounted,
        .active_slot = (s_presets_loaded && s_presets_card_mounted)
            ? reader_preset_find_matching_current(&s_presets_store) : -1,
        .pressed_more_slot = s_preset_pressed_more,
        .modal = s_preset_modal,
        .modal_slot = s_preset_modal_slot,
        .notice = s_preset_notice,
    };
    return view;
}

EpdRect reader_presets_paint_feedback(uint8_t *fb, int slot, bool pressed) {
    if (!fb || slot < 0 || slot >= READER_PRESET_SLOTS) return (EpdRect){0};
    const bool active = s_presets_loaded && s_presets_card_mounted &&
                        reader_preset_find_matching_current(&s_presets_store) == slot;
    ui_reader_presets_draw_more_button(fb, slot, active, pressed);
    s_preset_feedback_pending = true;
    return ui_reader_presets_more_rect(slot);
}

static reader_presets_event_t reader_presets_sheet_redraw(void) {
    s_preset_sheet_partial_pending = true;
    return READER_PRESET_PANEL_PARTIAL;
}

static bool preset_rename_begin(int slot) {
    if (!s_presets_loaded || !s_presets_card_mounted ||
        slot < 0 || slot >= READER_PRESET_SLOTS || !s_presets_store.slots[slot].used) {
        return false;
    }
    s_preset_rename_slot = slot;
    preset_copy_text(s_preset_rename_draft, sizeof(s_preset_rename_draft), s_presets_store.slots[slot].name);
    s_preset_rename_notice[0] = 0;
    s_preset_modal = UI_PRESET_MODAL_NONE;
    s_preset_modal_slot = -1;
    return true;
}

void reader_presets_rename_begin_keyboard(void) {
    ui_text_edit_init(&s_preset_rename_input, s_preset_rename_draft, sizeof(s_preset_rename_draft));
    ui_keyboard_begin(&s_preset_rename_input, false);
}

void reader_presets_draw_rename(uint8_t *fb) {
    const reader_preset_t *p = (s_preset_rename_slot >= 0 && s_preset_rename_slot < READER_PRESET_SLOTS)
        ? &s_presets_store.slots[s_preset_rename_slot] : NULL;
    ui_reader_presets_rename_draw(fb, p, s_preset_rename_slot, &s_preset_rename_input, s_preset_rename_notice);
}

static reader_presets_rename_t preset_rename_save(void) {
    if (ui_keyboard_pending()) {
        preset_copy_text(s_preset_rename_notice, sizeof(s_preset_rename_notice), ui_tr("请先选择候选字"));
        return READER_PRESET_PANEL_RENAME_REDRAW;
    }
    if (!s_presets_loaded || !s_presets_card_mounted ||
        s_preset_rename_slot < 0 || s_preset_rename_slot >= READER_PRESET_SLOTS ||
        !s_presets_store.slots[s_preset_rename_slot].used) {
        ui_keyboard_end();
        return READER_PRESET_PANEL_RENAME_EXIT;
    }
    char prev_name[READER_PRESET_NAME_MAX];
    preset_copy_text(prev_name, sizeof(prev_name), s_presets_store.slots[s_preset_rename_slot].name);
    reader_preset_set_name(&s_presets_store, (unsigned)s_preset_rename_slot, s_preset_rename_draft);
    if (reader_preset_store_save(&s_presets_store) != ESP_OK) {
        preset_copy_text(s_presets_store.slots[s_preset_rename_slot].name,
                  sizeof(s_presets_store.slots[s_preset_rename_slot].name), prev_name);
        preset_copy_text(s_preset_rename_notice, sizeof(s_preset_rename_notice), ui_tr("保存失败，请检查 TF 卡"));
        return READER_PRESET_PANEL_RENAME_REDRAW;
    }
    char shown[READER_PRESET_NAME_MAX];
    ui_reader_presets_display_name(&s_presets_store.slots[s_preset_rename_slot],
                                   s_preset_rename_slot, shown, sizeof(shown));
    snprintf(s_preset_notice, sizeof(s_preset_notice), ui_tr("已重命名为「%s」"), shown);
    ui_keyboard_end();
    return READER_PRESET_PANEL_RENAME_SAVED;
}

reader_presets_rename_t reader_presets_rename_tap(int x, int y, int64_t now_ms) {
    if (ui_rect_hit(ui_reader_presets_rename_back_rect(), x, y) || (y < 146 && x < 160)) {
        ui_keyboard_end();
        return READER_PRESET_PANEL_RENAME_EXIT;
    }
    if (ui_rect_hit(ui_reader_presets_rename_save_rect(), x, y) || (y < 146 && x >= 524)) {
        return preset_rename_save();
    }
    if (s_preset_rename_draft[0] && ui_rect_hit(ui_reader_presets_rename_clear_rect(), x, y)) {
        s_preset_rename_draft[0] = 0;
        s_preset_rename_notice[0] = 0;
        reader_presets_rename_begin_keyboard();
        return READER_PRESET_PANEL_RENAME_REDRAW;
    }
    if (ui_text_input_tap(&s_preset_rename_input, ui_reader_presets_rename_field_rect(),
                          31, false, NULL, x, y)) {
        return READER_PRESET_PANEL_RENAME_FIELD;
    }
    ui_keyboard_result_t result = ui_keyboard_tap(x, y, UI_READER_PRESETS_RENAME_KB_TOP, now_ms);
    if (result == UI_KEYBOARD_DONE) return preset_rename_save();
    return result == UI_KEYBOARD_CHANGED ? READER_PRESET_PANEL_RENAME_KEYS : READER_PRESET_PANEL_RENAME_IDLE;
}

reader_presets_event_t reader_presets_tap(uint16_t x, uint16_t y) {
    const ui_reader_presets_view_t view = reader_presets_build_view();
    const ui_preset_hit_t hit = ui_reader_presets_hit_test(&view, x, y);
    switch (hit.kind) {
        case UI_PRESET_HIT_NONE:
            return READER_PRESET_PANEL_IDLE;
        case UI_PRESET_HIT_OUTSIDE:
            reader_presets_reset_state(false);
            return READER_PRESET_PANEL_DISMISS;
        case UI_PRESET_HIT_BACK:
            reader_presets_reset_state(false);
            return READER_PRESET_PANEL_PARENT;
        case UI_PRESET_HIT_RETRY:
            reader_presets_refresh_from_card();
            return reader_presets_sheet_redraw();
        case UI_PRESET_HIT_CARD: {
            if (!s_presets_loaded || !s_presets_card_mounted ||
                hit.slot < 0 || hit.slot >= READER_PRESET_SLOTS) {
                return READER_PRESET_PANEL_IDLE;
            }
            if (!s_presets_store.slots[hit.slot].used) {
                // 空槽位一键保存当前真实日间排版。/ One-tap save into empty slot.
                reader_preset_t prev = s_presets_store.slots[hit.slot];
                reader_preset_capture_current(&s_presets_store.slots[hit.slot], NULL);
                if (reader_preset_store_save(&s_presets_store) != ESP_OK) {
                    s_presets_store.slots[hit.slot] = prev;
                    preset_copy_text(s_preset_notice, sizeof(s_preset_notice), ui_tr("保存失败，请检查 TF 卡"));
                } else {
                    char shown[READER_PRESET_NAME_MAX];
                    ui_reader_presets_display_name(&s_presets_store.slots[hit.slot], hit.slot, shown, sizeof(shown));
                    snprintf(s_preset_notice, sizeof(s_preset_notice), ui_tr("已保存当前排版到「%s」"), shown);
                }
                return reader_presets_sheet_redraw();
            }
            // 已保存槽位交由 on_tick 浅栈执行单次切换与重排。/ Defer full apply/reflow to shallow on_tick stack.
            s_preset_apply_pending = hit.slot;
            return READER_PRESET_PANEL_IDLE;
        }
        case UI_PRESET_HIT_CARD_MORE:
            s_preset_modal = UI_PRESET_MODAL_ACTIONS;
            s_preset_modal_slot = hit.slot;
            return reader_presets_sheet_redraw();
        case UI_PRESET_HIT_MODAL_REPLACE:
            s_preset_modal = UI_PRESET_MODAL_CONFIRM_REPLACE;
            return reader_presets_sheet_redraw();
        case UI_PRESET_HIT_MODAL_DELETE:
            s_preset_modal = UI_PRESET_MODAL_CONFIRM_DELETE;
            return reader_presets_sheet_redraw();
        case UI_PRESET_HIT_MODAL_RENAME:
            if (preset_rename_begin(s_preset_modal_slot)) return READER_PRESET_PANEL_ENTER_EDITOR;
            s_preset_modal = UI_PRESET_MODAL_NONE;
            s_preset_modal_slot = -1;
            return reader_presets_sheet_redraw();
        case UI_PRESET_HIT_MODAL_CANCEL:
            s_preset_modal = UI_PRESET_MODAL_NONE;
            s_preset_modal_slot = -1;
            return reader_presets_sheet_redraw();
        case UI_PRESET_HIT_MODAL_CONFIRM: {
            const int slot = s_preset_modal_slot;
            const ui_preset_modal_t mode = s_preset_modal;
            s_preset_modal = UI_PRESET_MODAL_NONE;
            s_preset_modal_slot = -1;
            if (!s_presets_loaded || !s_presets_card_mounted ||
                slot < 0 || slot >= READER_PRESET_SLOTS || !s_presets_store.slots[slot].used) {
                return reader_presets_sheet_redraw();
            }
            reader_preset_t prev = s_presets_store.slots[slot];
            char shown[READER_PRESET_NAME_MAX];
            ui_reader_presets_display_name(&prev, slot, shown, sizeof(shown));
            if (mode == UI_PRESET_MODAL_CONFIRM_REPLACE) {
                reader_preset_capture_current(&s_presets_store.slots[slot], prev.name);
            } else if (mode == UI_PRESET_MODAL_CONFIRM_DELETE) {
                reader_preset_clear_slot(&s_presets_store, (unsigned)slot);
            }
            if (reader_preset_store_save(&s_presets_store) != ESP_OK) {
                s_presets_store.slots[slot] = prev;
                preset_copy_text(s_preset_notice, sizeof(s_preset_notice), ui_tr("保存失败，请检查 TF 卡"));
            } else if (mode == UI_PRESET_MODAL_CONFIRM_REPLACE) {
                snprintf(s_preset_notice, sizeof(s_preset_notice), ui_tr("已用当前排版替换「%s」"), shown);
            } else {
                snprintf(s_preset_notice, sizeof(s_preset_notice), ui_tr("已删除「%s」"), shown);
            }
            return reader_presets_sheet_redraw();
        }
    }
    return READER_PRESET_PANEL_IDLE;
}

reader_presets_input_t reader_presets_gesture(const ui_gesture_event_t *ev) {
    if (ev->type == UI_GESTURE_PRESS) {
        if (s_preset_modal == UI_PRESET_MODAL_NONE) {
            const ui_reader_presets_view_t view = reader_presets_build_view();
            const ui_preset_hit_t hit = ui_reader_presets_hit_test(&view, ev->x0, ev->y0);
            if (hit.kind == UI_PRESET_HIT_CARD_MORE) {
                s_preset_pressed_more = hit.slot;
                return (reader_presets_input_t){READER_PRESET_PANEL_FEEDBACK, hit.slot, true};
            }
        }
        return (reader_presets_input_t){0};
    }
    if (ev->type == UI_GESTURE_LONG_PRESS) {
        const int prev_more = s_preset_pressed_more;
        s_preset_pressed_more = -1;
        const ui_reader_presets_view_t view = reader_presets_build_view();
        const int slot = ui_reader_presets_long_press_slot(&view, ev->x0, ev->y0);
        if (slot >= 0) {
            s_preset_modal = UI_PRESET_MODAL_ACTIONS;
            s_preset_modal_slot = slot;
            return (reader_presets_input_t){.event=reader_presets_sheet_redraw()};
        }
        return prev_more >= 0 ? (reader_presets_input_t){READER_PRESET_PANEL_FEEDBACK, prev_more, false} : (reader_presets_input_t){0};
    }
    if (ev->type == UI_GESTURE_TAP) {
        const int prev_more = s_preset_pressed_more;
        s_preset_pressed_more = -1;
        reader_presets_event_t res = reader_presets_tap(ev->x0, ev->y0);
        if (res == READER_PRESET_PANEL_IDLE && prev_more >= 0) {
            return (reader_presets_input_t){READER_PRESET_PANEL_FEEDBACK, prev_more, false};
        }
        return (reader_presets_input_t){.event=res};
    }
    if (ev->type != UI_GESTURE_MOVE && s_preset_pressed_more >= 0) {
        const int prev_more = s_preset_pressed_more;
        s_preset_pressed_more = -1;
        return (reader_presets_input_t){READER_PRESET_PANEL_FEEDBACK, prev_more, false};
    }
    return (reader_presets_input_t){0};
}

reader_presets_event_t reader_presets_take_refresh(void) {
    const bool feedback = s_preset_feedback_pending, partial = s_preset_sheet_partial_pending;
    s_preset_feedback_pending = s_preset_sheet_partial_pending = false;
    return feedback ? READER_PRESET_PANEL_FEEDBACK : partial ? READER_PRESET_PANEL_PARTIAL : READER_PRESET_PANEL_IDLE;
}

bool reader_presets_back(void) {
    if (s_preset_modal == UI_PRESET_MODAL_CONFIRM_REPLACE || s_preset_modal == UI_PRESET_MODAL_CONFIRM_DELETE)
        s_preset_modal = UI_PRESET_MODAL_ACTIONS;
    else if (s_preset_modal == UI_PRESET_MODAL_ACTIONS) {
        s_preset_modal = UI_PRESET_MODAL_NONE;
        s_preset_modal_slot = -1;
    } else {
        reader_presets_reset_state(false);
        return false;
    }
    return true;
}

int reader_presets_take_apply(void) {
    const int slot = s_preset_apply_pending;
    s_preset_apply_pending = -1;
    return slot;
}

bool reader_presets_has_saved(void) {
    return s_presets_loaded && s_presets_card_mounted && reader_preset_used_count(&s_presets_store) > 0;
}

bool reader_presets_get(int slot, reader_preset_t *out) {
    if (!out || !s_presets_loaded || !s_presets_card_mounted || slot < 0 || slot >= READER_PRESET_SLOTS ||
        !s_presets_store.slots[slot].used) return false;
    *out = s_presets_store.slots[slot];
    return true;
}

void reader_presets_notice(const char *message) { preset_copy_text(s_preset_notice, sizeof(s_preset_notice), message); }

void reader_presets_applied(const reader_preset_t *target, int slot, bool font_available, bool bg_available, bool night_locked) {
    char shown[READER_PRESET_NAME_MAX];
    ui_reader_presets_display_name(target, slot, shown, sizeof(shown));
    if (!font_available && !bg_available) {
        preset_copy_text(s_preset_notice, sizeof(s_preset_notice), ui_tr("字体和背景未找到，已回退默认"));
    } else if (!font_available) {
        preset_copy_text(s_preset_notice, sizeof(s_preset_notice), ui_tr("外部字体未找到，已回退内置字体"));
    } else if (!bg_available) {
        preset_copy_text(s_preset_notice, sizeof(s_preset_notice), ui_tr("背景图片未找到，已回退纯白背景"));
    } else if (night_locked) {
        preset_copy_text(s_preset_notice, sizeof(s_preset_notice), ui_tr("已切换，夜间锁定项未更改"));
    } else {
        snprintf(s_preset_notice, sizeof(s_preset_notice), ui_tr("已切换至「%s」"), shown);
    }
}
