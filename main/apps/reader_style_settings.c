/*
 * 中文：集中管理题头和页眉页脚面板；用同一滚动和 hit 几何处理绘制、触摸和原位恢复。
 * English: Own heading/chrome sheets; share whole-row geometry between paint, touch and in-place recovery.
 */
#include "reader_style_settings.h"
#include "ui_kit.h"
#include "ui_locale.h"

static struct {
    unsigned bar,slot;
    int scroll,pick_scroll;
    bool drag,pick_drag;
    const char *error;
} s_chrome;

static struct { int scroll; bool drag; } s_heading;

/* ---- 整行滚动 / Whole-row scrolling ---- */

// MOVE 只接管视口内的明显纵向拖动。接管后闩住同一次手势，包括已经到边界时。
// A MOVE must be clearly vertical and start inside the viewport. Latch it once, even at an edge.
static bool style_scroll(const ui_gesture_event_t *event,int top,int height,int pitch,int max_scroll,
                         bool double_step,int *scroll,bool *drag,EpdRect *dirty) {
    if (event->y0<top || event->y0>=top+height) return false;
    if (*drag) {
        if (event->type!=UI_GESTURE_MOVE) *drag=false;
        return false;
    }
    const int dy=(int)event->y-event->y0,dx=(int)event->x-event->x0;
    const int distance=dy<0?-dy:dy;
    if (event->type==UI_GESTURE_MOVE && (distance<108 || distance<=(dx<0?-dx:dx))) return false;
    const int steps=double_step && distance>=320?2:1;
    const bool up=event->type==UI_GESTURE_SWIPE_U || (event->type==UI_GESTURE_MOVE && dy<0);
    int next=*scroll+(up?steps:-steps)*pitch;
    if (next<0) next=0;
    if (next>max_scroll) next=max_scroll;
    if (event->type==UI_GESTURE_MOVE) *drag=true;
    if (next==*scroll) return false;
    *scroll=next;
    *dirty=(EpdRect){0,top,UI_LOCK_WIDTH,height};
    return true;
}

void reader_style_chrome_begin(void) { s_chrome.scroll=0; s_chrome.drag=false; s_chrome.error=NULL; }
void reader_style_chrome_release(void) { s_chrome.drag=s_chrome.pick_drag=false; }

bool reader_style_chrome_scroll(bool picker,const ui_gesture_event_t *event,EpdRect *dirty) {
    return picker?style_scroll(event,CHROME_PICK_TOP,CHROME_PICK_VIEW_HEIGHT,CHROME_PICK_PITCH,CHROME_PICK_MAX_SCROLL,
                              false,&s_chrome.pick_scroll,&s_chrome.pick_drag,dirty):
                  style_scroll(event,CHROME_ROW_TOP,CHROME_ROW_VIEW_HEIGHT,CHROME_ROW_PITCH,CHROME_ROW_MAX_SCROLL,
                              false,&s_chrome.scroll,&s_chrome.drag,dirty);
}

void reader_style_heading_begin(void) { s_heading.scroll=0; s_heading.drag=false; }
void reader_style_heading_release(void) { s_heading.drag=false; }

bool reader_style_heading_scroll(const ui_gesture_event_t *event,EpdRect *dirty) {
    const int max_scroll=(APP_BOOK_TITLE_STYLE_COUNT+1)*TITLE_STYLE_CARD_PITCH-TITLE_STYLE_VIEW_HEIGHT;
    return style_scroll(event,TITLE_STYLE_VIEW_TOP,TITLE_STYLE_VIEW_HEIGHT,TITLE_STYLE_CARD_PITCH,max_scroll,
                        true,&s_heading.scroll,&s_heading.drag,dirty);
}

/* ---- 页眉页脚 / Header and footer ---- */

static reader_controls_chrome_t chrome_snapshot(const reader_style_chrome_geometry_t *geometry) {
    reader_controls_chrome_t values={
        .height={geometry->heights[0],geometry->heights[1]}, .visible={geometry->visible[0],geometry->visible[1]},
        .progress=geometry->progress,.error=s_chrome.error,
    };
    for (unsigned bar=0;bar<2;++bar) for (unsigned slot=0;slot<3;++slot)
        values.item[bar][slot]=app_settings_reader_chrome_item(bar,slot);
    return values;
}

const char *reader_style_chrome_picker_title(void) {
    return reader_controls_chrome_pick_title(s_chrome.bar,s_chrome.slot);
}

void reader_style_chrome_paint(uint8_t *fb,bool picker,const reader_style_chrome_geometry_t *geometry) {
    if (picker) {
        reader_controls_chrome_pick_paint(fb,app_settings_reader_chrome_item(s_chrome.bar,s_chrome.slot),s_chrome.error,s_chrome.pick_scroll);
        return;
    }
    const reader_controls_chrome_t values=chrome_snapshot(geometry);
    reader_controls_chrome_paint(fb,&values,s_chrome.scroll);
}

reader_style_chrome_event_t reader_style_chrome_tap(bool picker,int x,int y,const reader_style_chrome_geometry_t *geometry,
                                                    reader_controls_chrome_action_t *intent) {
    const reader_controls_chrome_action_t selected=reader_controls_chrome_hit(picker,picker?s_chrome.pick_scroll:s_chrome.scroll,x,y);
    switch (selected.kind) {
    case READER_CHROME_ACTION_SELECT_ITEM:
        if (!app_settings_set_reader_chrome_item(s_chrome.bar,s_chrome.slot,selected.item)) {
            s_chrome.error=ui_tr("保存失败，请重试");
            return READER_STYLE_REDRAW;
        }
        s_chrome.error=NULL;
        return READER_STYLE_SAVED;
    case READER_CHROME_ACTION_PICK_SLOT:
        s_chrome.bar=selected.bar;
        s_chrome.slot=selected.slot;
        s_chrome.error=NULL;
        s_chrome.pick_scroll=0;
        s_chrome.pick_drag=false;
        return READER_STYLE_PICK;
    case READER_CHROME_ACTION_HEIGHT: {
        const bool footer=selected.bar!=0;
        const int height=geometry->heights[footer]+selected.delta*APP_READER_CHROME_HEIGHT_STEP;
        const int min=footer?APP_READER_FOOTER_HEIGHT_MIN:APP_READER_HEADER_HEIGHT_MIN;
        const int max=footer?APP_READER_FOOTER_HEIGHT_MAX:APP_READER_HEADER_HEIGHT_MAX;
        if (height<min || height>max) return READER_STYLE_MISS;
        break;
    }
    case READER_CHROME_ACTION_RESET: case READER_CHROME_ACTION_VISIBILITY: case READER_CHROME_ACTION_PROGRESS: break;
    default: return READER_STYLE_MISS;
    }
    *intent=selected;
    return READER_STYLE_TRIAL;
}

typedef struct {
    reader_style_chrome_geometry_t *live,before,next;
    reader_controls_chrome_kind_t kind;
} chrome_trial_t;

static void chrome_stage(void *context,bool next) {
    const chrome_trial_t *trial=context;
    *trial->live=next?trial->next:trial->before;
}

static bool chrome_persist(void *context) {
    const chrome_trial_t *trial=context;
    const reader_style_chrome_geometry_t *next=&trial->next;
    switch (trial->kind) {
    case READER_CHROME_ACTION_RESET: return app_settings_set_reader_chrome_default();
    case READER_CHROME_ACTION_VISIBILITY: return app_settings_set_reader_chrome_visibility(next->visible[0],next->visible[1]);
    case READER_CHROME_ACTION_PROGRESS: return app_settings_set_reader_progress_bar(next->progress);
    default: return app_settings_set_reader_chrome_heights((uint8_t)next->heights[0],(uint8_t)next->heights[1]);
    }
}

reader_reflow_trial_result_t reader_style_chrome_apply_locked(const reader_controls_chrome_action_t *intent,
                                                             const reader_style_chrome_trial_t *request,bool *needs_layout) {
    chrome_trial_t trial={.live=request->geometry,.before=*request->geometry,.next=*request->geometry,.kind=intent->kind};
    bool reflow=true;
    switch (intent->kind) {
    case READER_CHROME_ACTION_RESET:
        trial.next=(reader_style_chrome_geometry_t){.heights={APP_READER_HEADER_HEIGHT_DEFAULT,APP_READER_FOOTER_HEIGHT_DEFAULT},
                                                   .visible={true,true},.progress=true};
        reflow=!trial.before.progress || !trial.before.visible[0] || !trial.before.visible[1] ||
               trial.before.heights[0]!=trial.next.heights[0] || trial.before.heights[1]!=trial.next.heights[1];
        break;
    case READER_CHROME_ACTION_VISIBILITY: trial.next.visible[intent->bar]=!trial.before.visible[intent->bar]; break;
    case READER_CHROME_ACTION_PROGRESS: trial.next.progress=!trial.before.progress; break;
    case READER_CHROME_ACTION_HEIGHT:
        trial.next.heights[intent->bar]+=intent->delta*APP_READER_CHROME_HEIGHT_STEP;
        reflow=trial.before.visible[intent->bar];
        break;
    default: *needs_layout=false; return READER_REFLOW_TRIAL_RESTORED;
    }
    const reader_reflow_trial_ops_t ops={.ctx=&trial,.stage=chrome_stage,.persist=chrome_persist,.build=request->build};
    const reader_reflow_trial_result_t result=reader_reflow_trial_locked(request->position,request->offset,reflow,&ops);
    if (result!=READER_REFLOW_TRIAL_LOST)
        s_chrome.error=result==READER_REFLOW_TRIAL_RESTORED?ui_tr("调整失败，请重试"):NULL;
    *needs_layout=reflow;
    return result;
}

/* ---- 题头样式 / Heading style ---- */

void reader_style_heading_paint(uint8_t *fb,const reader_controls_heading_t *view) {
    reader_controls_heading_t local=*view;
    local.scroll=s_heading.scroll;
    reader_controls_heading_paint(fb,&local);
}

reader_style_heading_action_t reader_style_heading_tap(int x,int y,uint8_t *value) {
    if (y<TITLE_STYLE_VIEW_TOP || y>=TITLE_STYLE_VIEW_BOTTOM) return READER_STYLE_HEADING_MISS;
    for (int i=0;i<3;++i) {
        if (!ui_rect_hit(reader_controls_heading_size_rect(s_heading.scroll,i),x,y)) continue;
        int next=i==1?APP_BOOK_TITLE_SIZE_DEFAULT:app_settings_book_title_size()+(i==0?-APP_BOOK_TITLE_SIZE_STEP:APP_BOOK_TITLE_SIZE_STEP);
        if (next<APP_BOOK_TITLE_SIZE_MIN) next=APP_BOOK_TITLE_SIZE_MIN;
        if (next>APP_BOOK_TITLE_SIZE_MAX) next=APP_BOOK_TITLE_SIZE_MAX;
        *value=(uint8_t)next;
        return READER_STYLE_HEADING_SIZE;
    }
    for (int i=0;i<APP_BOOK_TITLE_STYLE_COUNT;++i) {
        if (!ui_rect_hit(reader_controls_heading_card_rect(s_heading.scroll,i),x,y)) continue;
        *value=(uint8_t)i;
        return READER_STYLE_HEADING_THEME;
    }
    return READER_STYLE_HEADING_MISS;
}
