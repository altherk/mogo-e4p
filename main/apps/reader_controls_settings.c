/*
 * 中文：翻页模式、九宫格草稿与按键绑定。输入阶段可写设置；绘制阶段只读。
 * English: Turn mode, tap-grid drafts and key bindings. Input may save preferences; painting is read-only.
 */
#include "reader_controls_settings.h"
#include "reader_controls_ui.h"
#include "book/book_reader_input.h"
#include "ui/ui_kit.h"
#include "ui/ui_reader_settings.h"
#include "ui/ui_reader_tap_grid.h"

static struct {
    uint8_t actions[APP_READER_TAP_CELLS];
    int selected;
    bool picker,failed;
} s_grid={.selected=-1};

static const app_reader_key_action_t s_tap_order[UI_READER_TAP_ACTION_COUNT]={
    APP_READER_KEY_PREV, APP_READER_KEY_NEXT, APP_READER_KEY_TOOLS,
    APP_READER_KEY_OPEN_TOC, APP_READER_KEY_TOGGLE_BOOKMARK,
    APP_READER_KEY_HOME, APP_READER_KEY_REFRESH, APP_READER_KEY_FRONTLIGHT,
    APP_READER_KEY_SCREENSHOT, APP_READER_KEY_NONE,
};

static void current_actions(uint8_t *actions) {
    for (unsigned i=0;i<APP_READER_TAP_CELLS;++i) actions[i]=(uint8_t)app_settings_reader_tap_action(i);
}

reader_tap_control_t reader_controls_turn_tap(EpdRect back,uint16_t x,uint16_t y) {
    if (y<UI_READER_TURN_SHEET_TOP) return READER_TAP_CONTROL_CLOSE;
    if (ui_rect_hit(back,x,y)) return READER_TAP_CONTROL_PARENT;
    if (ui_rect_hit(ui_reader_turn_shake_rect(),x,y)) {
        app_settings_set_reader_shake_turn(!app_settings_reader_shake_turn());
        return READER_TAP_CONTROL_REDRAW;
    }
    for (unsigned mode=0;mode<UI_READER_TURN_MODE_COUNT;++mode) {
        if (!ui_rect_hit(ui_reader_turn_mode_rect(mode),x,y)) continue;
        if (mode==APP_READER_TAP_GRID) {
            current_actions(s_grid.actions);
            s_grid.selected=-1;
            s_grid.picker=s_grid.failed=false;
            return READER_TAP_CONTROL_EDIT;
        }
        uint8_t actions[APP_READER_TAP_CELLS];
        current_actions(actions);
        return app_settings_set_reader_tap_config((app_reader_tap_mode_t)mode,actions)?
            READER_TAP_CONTROL_REDRAW:READER_TAP_CONTROL_SAVE_ERROR;
    }
    return READER_TAP_CONTROL_MISS;
}

reader_tap_control_t reader_controls_grid_tap(EpdRect body,EpdRect tappable,int screen_width,uint16_t x,uint16_t y) {
    if (ui_rect_hit(ui_reader_tap_cancel_rect(),x,y)) {
        s_grid.picker=false;
        return READER_TAP_CONTROL_PARENT;
    }
    if (ui_rect_hit(ui_reader_tap_save_rect(),x,y)) {
        s_grid.picker=false;
        s_grid.failed=!app_settings_set_reader_tap_config(APP_READER_TAP_GRID,s_grid.actions);
        return s_grid.failed?READER_TAP_CONTROL_REDRAW:READER_TAP_CONTROL_PARENT;
    }
    if (s_grid.picker) {
        if (y<494 || ui_rect_hit(ui_reader_tap_picker_back_rect(),x,y)) {
            s_grid.picker=false;
            return READER_TAP_CONTROL_REDRAW;
        }
        for (unsigned i=0;i<UI_READER_TAP_ACTION_COUNT;++i) {
            if (!ui_rect_hit(ui_reader_tap_option_rect(i),x,y)) continue;
            s_grid.actions[s_grid.selected]=(uint8_t)s_tap_order[i];
            s_grid.picker=s_grid.failed=false;
            return READER_TAP_CONTROL_REDRAW;
        }
        return READER_TAP_CONTROL_MISS;
    }
    if (y<106) return READER_TAP_CONTROL_MISS;
    const int tap_y=book_reader_grid_tap_y_in_area(body,tappable,y);
    const int tap_x=book_reader_tap_x(body,screen_width,x,tap_y);
    if (tap_x<0 || tap_y<0) return READER_TAP_CONTROL_MISS;
    const int cell=book_reader_grid_hit(body,tap_x,tap_y);
    if (cell<0) return READER_TAP_CONTROL_MISS;
    s_grid.selected=cell;
    s_grid.picker=true;
    return READER_TAP_CONTROL_REDRAW;
}

bool reader_controls_grid_back(void) {
    const bool picker=s_grid.picker;
    s_grid.picker=false;
    return picker;
}

static const char *reader_tap_label(app_reader_key_action_t action) {
    return action==APP_READER_KEY_TOOLS?"工具栏":reader_controls_key_label(action);
}

void reader_controls_grid_paint(uint8_t *fb,EpdRect body) {
    EpdRect cells[APP_READER_TAP_CELLS];
    const char *labels[APP_READER_TAP_CELLS];
    for (unsigned i=0;i<APP_READER_TAP_CELLS;++i) {
        cells[i]=book_reader_grid_cell(body,i);
        labels[i]=reader_tap_label((app_reader_key_action_t)s_grid.actions[i]);
    }
    ui_reader_tap_grid_draw(fb,cells,labels,s_grid.selected,s_grid.failed?"保存失败，请重试":"");
    if (s_grid.picker) {
        const char *options[UI_READER_TAP_ACTION_COUNT];
        int selected=-1;
        for (unsigned i=0;i<UI_READER_TAP_ACTION_COUNT;++i) {
            options[i]=reader_tap_label(s_tap_order[i]);
            if (s_tap_order[i]==(app_reader_key_action_t)s_grid.actions[s_grid.selected]) selected=(int)i;
        }
        ui_reader_tap_picker_draw(fb,(unsigned)s_grid.selected,options,selected);
    }
}

/* ---- 按键动作选择 / Key action picker ---- */

static struct {
    unsigned tab;
    app_key_gesture_t gesture;
    const char *error;
} s_keys;

void reader_controls_key_begin(void) { s_keys.tab=0; }

int reader_controls_key_sheet_top(bool picker) {
    return picker?reader_controls_key_picker_top(s_keys.tab):READER_KEY_SETTINGS_TOP;
}

void reader_controls_key_sheet_title(char *out,size_t cap) {
    reader_controls_key_title(out,cap,s_keys.tab,s_keys.gesture);
}

void reader_controls_key_sheet_paint(uint8_t *fb,bool picker) {
    const unsigned key=reader_controls_key_slot(s_keys.tab);
    if (picker) {
        reader_controls_key_picker_paint(fb,s_keys.tab,app_settings_key_binding(key,s_keys.gesture),s_keys.error);
        return;
    }
    reader_controls_keys_t keys={.tab=s_keys.tab,.volume=app_settings_reader_volume_turn(),
        .reverse=app_settings_reader_volume_reverse()};
    for (app_key_gesture_t i=0;i<APP_KEY_GESTURES;++i) keys.binding[i]=app_settings_key_binding(key,i);
    reader_controls_keys_paint(fb,&keys);
}

reader_key_sheet_t reader_controls_key_sheet_tap(bool picker,uint16_t x,uint16_t y) {
    const reader_controls_key_action_t hit=reader_controls_key_hit(picker,s_keys.tab,x,y);
    switch (hit.kind) {
    case READER_KEY_SELECT: {
        const app_reader_key_action_t action=(app_reader_key_action_t)hit.value;
        const unsigned key=reader_controls_key_slot(s_keys.tab);
        if (!app_settings_set_key_binding(key,s_keys.gesture,action)) {
            s_keys.error=!app_settings_key_binding_allowed(key,s_keys.gesture,action)?
                "请保留至少一个触摸开关快捷键":"保存失败，请重试";
            return READER_KEY_SHEET_REDRAW;
        }
        return READER_KEY_SHEET_SAVED;
    }
    case READER_KEY_TAB:
        if ((unsigned)hit.value==s_keys.tab) return READER_KEY_SHEET_MISS;
        s_keys.tab=(unsigned)hit.value;
        return READER_KEY_SHEET_REDRAW;
    case READER_KEY_VOLUME:
        app_settings_set_reader_volume_turn(!app_settings_reader_volume_turn());
        return READER_KEY_SHEET_REDRAW;
    case READER_KEY_REVERSE:
        return app_settings_set_reader_volume_reverse(!app_settings_reader_volume_reverse())?
            READER_KEY_SHEET_REDRAW:READER_KEY_SHEET_REVERSE_ERROR;
    case READER_KEY_EDIT:
        s_keys.gesture=(app_key_gesture_t)hit.value;
        s_keys.error=NULL;
        return READER_KEY_SHEET_EDIT;
    default: return READER_KEY_SHEET_MISS;
    }
}
