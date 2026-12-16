// 中文：验证同步输入边界、真实手势事件与取消时的导航保护。
// English: Check synchronous input boundaries, real gesture events and navigation protection during cancellation.
#include "app_input.h"
#include "app_edge_feedback.h"
#include "ui_menu.h"
#include "display_orientation.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static ui_gesture_t gesture;
static app_touch_t latest;
static app_ctx_t ctx;
static bool was_touched;
static int64_t last_input;
static unsigned callbacks, presents, public_presents, beeps;
static ui_gesture_event_t event;
static app_redraw_t answer;
static bool redirect_cancel, reactivate_present;
static const app_desc_t destination = {0}, unwanted = {0};
static uint64_t trace = UINT64_C(1469598103934665603);

int ui_key_hit_test(uint16_t x, uint16_t y) {
    return y >= UI_KEY_AREA_TOP && x < UI_KEY_PITCH * UI_KEY_COUNT ? x / UI_KEY_PITCH : -1;
}

static void touch_filter_cases(void) {
    app_input_touch_filter_t f = {0};
    app_touch_t t;
    // 全屏任一点、多点都被屏蔽，连底边上滑和屏幕滑入三键也不能变成按键。
    // Block every screen point and multitouch, including bottom swipes and drags into the key strip.
    for (unsigned x = 0; x < 684; x += 13) for (unsigned y = 0; y < UI_KEY_AREA_TOP; y += 17) {
        f = (app_input_touch_filter_t){0};
        t = (app_touch_t){.touched=true,.count=1,.x=x,.y=y};
        assert(app_input_filter_screen_touch(&f, &t, ESP_OK, true) && !t.touched && !t.count);
        t = (app_touch_t){.touched=true,.count=1,.x=80,.y=UI_KEY_AREA_TOP};
        assert(app_input_filter_screen_touch(&f, &t, ESP_OK, true) && !t.touched);
        t = (app_touch_t){0};
        assert(!app_input_filter_screen_touch(&f, &t, ESP_OK, true));
        t = (app_touch_t){.touched=true,.count=1,.x=80,.y=UI_KEY_AREA_TOP};
        assert(!app_input_filter_screen_touch(&f, &t, ESP_OK, true) && t.touched);
    }
    for (unsigned key = 0; key < 3; ++key) {
        f = (app_input_touch_filter_t){0};
        t = (app_touch_t){.touched=true,.count=1,.x=key*UI_KEY_PITCH+80,.y=UI_KEY_AREA_TOP};
        assert(!app_input_filter_screen_touch(&f, &t, ESP_OK, true) && t.touched);
        t.y = 900;
        assert(app_input_filter_screen_touch(&f, &t, ESP_OK, true) && !t.touched);
        t = (app_touch_t){.touched=true,.count=1,.x=key*UI_KEY_PITCH+80,.y=UI_KEY_AREA_TOP};
        assert(app_input_filter_screen_touch(&f, &t, ESP_OK, true));
    }
    // 开关切换和读错期间的旧接触保持隔离，必须抬手才恢复。
    // Quarantine contacts across policy changes and read failures until they lift.
    f = (app_input_touch_filter_t){0};
    t = (app_touch_t){.touched=true,.count=1,.x=50,.y=80};
    assert(!app_input_filter_screen_touch(&f, &t, ESP_OK, false) && t.touched);
    assert(app_input_filter_screen_touch(&f, &t, ESP_OK, true) && !t.touched);
    t = (app_touch_t){.touched=true,.count=1,.x=50,.y=80};
    assert(app_input_filter_screen_touch(&f, &t, ESP_OK, false));
    t = (app_touch_t){0};
    assert(!app_input_filter_screen_touch(&f, &t, ESP_OK, false));
    t = (app_touch_t){.touched=true,.count=1,.x=50,.y=80};
    assert(!app_input_filter_screen_touch(&f, &t, ESP_OK, false) && t.touched);
    assert(app_input_filter_screen_touch(&f, &t, ESP_ERR_INVALID_STATE, false) && !t.touched);
    t = (app_touch_t){.touched=true,.count=1,.x=50,.y=80};
    assert(app_input_filter_screen_touch(&f, &t, ESP_OK, false));
    t = (app_touch_t){0};
    app_input_filter_screen_touch(&f, &t, ESP_OK, true);
    t = (app_touch_t){.touched=true,.count=2,.x=80,.y=UI_KEY_AREA_TOP};
    assert(app_input_filter_screen_touch(&f, &t, ESP_OK, true) && !t.touched);

}

static void record(uint64_t value) {
    trace = (trace ^ value) * UINT64_C(1099511628211);
}

void touch_diag_beep(void) { ++beeps; }

static app_redraw_t on_gesture(app_ctx_t *c, const ui_gesture_event_t *e) {
    assert(c == &ctx);
    ++callbacks;
    event = *e;
    record(100 + e->type); record(e->x0); record(e->y0);
    record(e->x); record(e->y); record(e->hold_ms); record(c->consumed);
    if (e->type == UI_GESTURE_CANCEL && redirect_cancel) {
        assert(gesture.active);
        c->request_app = &unwanted;
        c->request_menu = !c->request_menu;
        c->request_return = !c->request_return;
    }
    return answer;
}

static uint16_t tap_slop;
static uint16_t short_tap_slop(const app_ctx_t *c) { assert(c->pressed); return tap_slop; }
static const app_desc_t page = { .on_gesture = on_gesture, .gesture_short_tap_slop = short_tap_slop };
static const app_desc_t no_gesture_page = {0};

void app_present(app_ctx_t *c, const app_desc_t *app, app_redraw_t redraw) {
    assert(c == &ctx && app == &page && !gesture.active);
    ++public_presents;
    record(200 + redraw); record(c->consumed);
    if (redirect_cancel) {
        assert(c->request_app == &destination);
        assert(c->request_menu && !c->request_return);
    }
    if (reactivate_present) gesture.active = true;
}

static void present(app_ctx_t *c, const app_desc_t *app,
                    ui_gesture_t *g, app_redraw_t redraw) {
    assert(c == &ctx && app == &page && g == &gesture);
    ++presents;
    record(300 + redraw); record(c->consumed); record(g->active);
}

static void reset(void) {
    memset(&ctx, 0, sizeof(ctx));
    memset(&latest, 0, sizeof(latest));
    ui_gesture_reset(&gesture);
    ctx.touch = &latest;
    was_touched = false; last_input = 17;
    answer = APP_REDRAW_NONE;
    redirect_cancel = reactivate_present = false;
}

static void ingest(app_touch_t touch, int64_t time, esp_err_t err) {
    bool pressed, released;
    bool previous = was_touched;
    ctx.consumed = true;
    app_input_ingest_touch_frame(&ctx, &latest, &touch, err, &was_touched,
        time, &last_input, &pressed, &released);
    assert(was_touched == previous);
    assert(pressed == ctx.pressed && released == ctx.released && !ctx.consumed);
    record(ctx.now_ms); record(last_input); record(ctx.pressed); record(ctx.released);
    record(latest.touched); record(latest.count); record(latest.x); record(latest.y);
    for (unsigned i = 0; i < APP_TOUCH_MAX_POINTS; ++i) {
        record(latest.points[i].active); record(latest.points[i].x); record(latest.points[i].y);
    }
    for (unsigned i = 0; i < sizeof(latest.raw); ++i) record(latest.raw[i]);
}

static void feed(bool down, unsigned x, unsigned y, unsigned count, int64_t time) {
    ingest((app_touch_t){.touched=down, .x=x, .y=y, .count=count}, time, ESP_OK);
    app_input_dispatch_gesture_frame(&ctx, &page, &gesture, ESP_OK, false, present);
    was_touched = latest.touched;
}

static void snapshots(void) {
    reset();
    touch_frame_t frame = {.t_ms=INT64_C(4294967310), .touched=1, .count=2, .x=37, .y=91};
    app_touch_t raw;
    memset(&raw, 0xff, sizeof(raw));
    app_input_frame_to_touch(&frame, &raw);
    assert(raw.touched && raw.count == 2 && raw.x == 37 && raw.y == 91);
    app_touch_t expected = {.touched=true, .count=2, .x=37, .y=91};
    assert(!memcmp(&raw, &expected, sizeof(raw)));
    raw.points[0].active = true; raw.points[0].x = 5; raw.points[0].y = 9;
    raw.points[1].x = 999; raw.points[1].y = 888;
    memset(raw.raw, 0x71, sizeof(raw.raw));
    ingest(raw, frame.t_ms, ESP_OK);
    assert(ctx.pressed && !ctx.released && last_input == frame.t_ms);
    assert(latest.points[0].x == 5 && latest.points[0].active);
    assert(!latest.points[1].active && !latest.points[1].x && !latest.points[1].y);
    was_touched = latest.touched;
    raw = (app_touch_t){.x=800, .y=900};
    memset(raw.raw, 0x42, sizeof(raw.raw));
    ingest(raw, frame.t_ms + 30, ESP_OK);
    assert(ctx.released && !latest.touched && !latest.count);
    assert(latest.x == 37 && latest.y == 91 && latest.points[0].x == 5);
    assert(!latest.points[0].active && latest.raw[14] == 0x42);
    was_touched = latest.touched;
    ingest((app_touch_t){.x=1, .y=2}, frame.t_ms + 40, ESP_OK);
    assert(!ctx.pressed && !ctx.released && latest.x == 37 && last_input == frame.t_ms + 30);
    ingest((app_touch_t){.touched=true, .count=1, .x=3}, 200, ESP_ERR_INVALID_STATE);
    assert(ctx.pressed && latest.x == 3 && ctx.now_ms == 200);
    assert(last_input == frame.t_ms + 30);
}

static void gestures(void) {
    reset();
    unsigned start = callbacks;
    feed(true, 50, 70, 1, 1000);
    assert(event.type == UI_GESTURE_PRESS && gesture.active);
    feed(false, 0, 0, 0, 1030);
    assert(callbacks == start + 2 && event.type == UI_GESTURE_TAP);
    assert(event.x == 50 && event.y == 70 && event.hold_ms == 30 && !gesture.active);
    assert(!ctx.consumed);
    answer = APP_REDRAW_AREA;
    feed(true, 200, 200, 1, 2000);
    assert(ctx.consumed);
    answer = APP_REDRAW_NONE;
    feed(true, 80, 200, 1, 2010);
    assert(event.type == UI_GESTURE_MOVE);
    feed(false, 0, 0, 0, 2020);
    assert(event.type == UI_GESTURE_SWIPE_L && !gesture.active);
    feed(true, 20, 30, 1, 3000);
    feed(true, 20, 30, 1, 4000);
    assert(event.type == UI_GESTURE_LONG_PRESS && gesture.long_fired);
    start = callbacks;
    feed(true, 20, 30, 1, 4100);
    assert(callbacks == start);
    feed(false, 0, 0, 0, 4200);
    assert(event.type == UI_GESTURE_CANCEL);
    feed(true, 50, 70, 1, 5000);
    feed(true, 51, 71, 2, 5010);
    assert(event.type == UI_GESTURE_CANCEL && !gesture.active);
    feed(false, 0, 0, 0, 5020);
    feed(true, 50, 70, 1, 6000);
    feed(true, 50, 70, 1, 5999);
    assert(event.type == UI_GESTURE_CANCEL && !gesture.active);
}

static void short_taps(void) {
    reset();
    // 两次漏翻的起点、末点和抬手时刻；容差只在起手时采样。
    // Replay both missed taps' origins, final samples and release times. Latch slop at press only.
    const int samples[][6] = {{136,778,160,786,132,146}, {99,914,72,899,118,125}};
    for (unsigned i = 0; i < 2; ++i) {
        const int *p = samples[i];
        for (int wide = 0; wide <= 1; ++wide) {
            tap_slop = wide ? 40 : 0;
            feed(true,p[0],p[1],1,0);
            tap_slop = 0;
            feed(true,p[2],p[3],1,p[4]);
            feed(false,0,0,0,p[5]);
            assert(event.type == (wide ? UI_GESTURE_TAP : UI_GESTURE_CANCEL));
            assert(event.x0 == p[0] && event.y0 == p[1]);
        }
    }
    tap_slop = 40;
    feed(true,100,200,1,0); feed(true,132,224,1,100); feed(false,0,0,0,499);
    assert(event.type == UI_GESTURE_TAP);
    feed(true,100,200,1,0); feed(true,132,225,1,100); feed(true,100,200,1,110); feed(false,0,0,0,120);
    assert(event.type == UI_GESTURE_CANCEL);
    feed(true,100,200,1,0); feed(true,130,200,1,100); feed(false,0,0,0,500);
    assert(event.type == UI_GESTURE_CANCEL);
    feed(true,100,200,1,0); feed(true,130,200,1,100); feed(true,130,200,1,500);
    assert(event.type == UI_GESTURE_MOVE);
    feed(false,0,0,0,520); assert(event.type == UI_GESTURE_CANCEL);
    feed(true,100,200,1,0); feed(true,124,200,1,500); assert(event.type == UI_GESTURE_LONG_PRESS);
    feed(false,0,0,0,520); assert(event.type == UI_GESTURE_CANCEL);
    feed(true,100,200,1,0); feed(true,220,200,1,100); feed(false,0,0,0,120);
    assert(event.type == UI_GESTURE_SWIPE_R);
    feed(true,100,200,1,0); feed(true,130,200,2,100); assert(event.type == UI_GESTURE_CANCEL);
    tap_slop = 0;
}

static void ownership_and_cancel(void) {
    reset();
    feed(true, 50, 70, 1, 1000);
    unsigned start = callbacks, before = presents;
    ui_gesture_t saved = gesture;
    app_input_dispatch_gesture_frame(&ctx, &page, &gesture, ESP_OK, true, present);
    app_input_dispatch_gesture_frame(&ctx, &page, &gesture, ESP_ERR_INVALID_STATE, false, present);
    app_input_dispatch_gesture_frame(&ctx, &no_gesture_page, &gesture, ESP_OK, false, present);
    assert(callbacks == start && presents == before && !memcmp(&saved, &gesture, sizeof(saved)));
    ctx.request_app = &destination; ctx.request_menu = true;
    redirect_cancel = reactivate_present = true;
    answer = APP_REDRAW_PAGE;
    before = public_presents;
    app_input_cancel_gesture(&ctx, &page, &gesture);
    assert(callbacks == start + 1 && event.type == UI_GESTURE_CANCEL);
    assert(public_presents == before + 1 && !gesture.active);
    assert(ctx.request_app == &destination && ctx.request_menu && !ctx.request_return);
    app_input_cancel_gesture(&ctx, &page, &gesture);
    assert(callbacks == start + 1 && public_presents == before + 1);
    gesture.active = true;
    app_input_cancel_gesture(&ctx, &no_gesture_page, &gesture);
    assert(!gesture.active && callbacks == start + 1);
}

static uint32_t rng = UINT32_C(0xa315ce71);
static uint32_t random_value(void) {
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return rng;
}

static void event_trace(void) {
    reset();
    int64_t time = INT64_C(4294967310);
    for (unsigned i = 0; i < 100000; ++i) {
        unsigned choice = random_value();
        bool down = choice % 5 != 0;
        app_touch_t touch = {.touched=down, .count=down ? 1 + (choice % 23 == 0) : 0,
            .x=random_value()%540, .y=random_value()%960};
        time += choice % 1000;
        esp_err_t err = choice % 31 == 0 ? ESP_ERR_INVALID_STATE : ESP_OK;
        ingest(touch, time - (choice % 97 == 0 ? 2000 : 0), err);
        answer = (app_redraw_t)(choice % 5);
        app_input_dispatch_gesture_frame(&ctx, &page, &gesture, err, choice % 29 == 0, present);
        if (choice % 17 == 0) app_input_cancel_gesture(&ctx, &page, &gesture);
        was_touched = latest.touched;
        record(ctx.consumed); record(gesture.active); record(gesture.x0); record(gesture.y0);
        record(gesture.x); record(gesture.y); record(gesture.t0_ms); record(gesture.last_ms);
        record(gesture.moved); record(gesture.long_fired);
    }
}

static bool nav_enabled, is_root;
static int width_preset, root_index, root_target, backs, tab, local_swipes, nav_presses, nav_taps, nav_longs, nav_vertical;
static display_orientation_t rotation;
static app_horizontal_zone_t zone;
bool app_settings_gestures(void) { return nav_enabled; }
unsigned app_settings_gesture_width(void) { return width_preset; }
int app_settings_gesture_edge_px(void) { return (int[]){24,36,52}[app_settings_gesture_width()]; }
int app_index_of(const app_desc_t *app) { (void)app; return root_index; }
bool app_navigation_main_page_ready(app_ctx_t *c, const app_desc_t *app) { (void)c; (void)app; return is_root; }
int ui_nav_hit(uint16_t x, uint16_t y) { (void)x; return y >= 1096 ? 0 : -1; }
void ui_nav_request(app_ctx_t *c, int index) { (void)c; root_target = index; }
int epd_rotated_display_width(void) { return rotation & 1 ? 1216 : 684; }
int epd_rotated_display_height(void) { return rotation & 1 ? 684 : 1216; }
display_orientation_t display_orientation_get(void) { return rotation; }
static app_horizontal_zone_t nav_zone(app_ctx_t *c, int x, int y) { (void)c; (void)x; (void)y; return zone; }
static unsigned edge_pulses[2];
static bool back_requests_return, back_save_failed, resume_pending;
static int nav_moves, nav_releases, nav_redraws;
static void cancel_resume(void) { resume_pending = false; }
static bool allow_drag(app_ctx_t *c) { (void)c; return true; }
static uint16_t root_drag_slop(const app_ctx_t *c, int x, int y) {
    (void)c; (void)x;
    return is_root && y>=600 && y<900 ? 12 : 0;
}
static bool capture_rail(const app_ctx_t *c, int x, int y) {
    (void)c;
    return y == 420 && x >= 36 && x < 648;
}
void app_edge_feedback_show(app_ctx_t *c, bool right, int y) {
    assert(c->released && !is_root && y == 340);
    ++edge_pulses[right];
}
static app_back_result_t nav_back(app_ctx_t *c) {
    if (is_root) return (app_back_result_t){APP_REDRAW_NONE, false};
    if (back_save_failed) return (app_back_result_t){APP_REDRAW_PAGE, false};
    ++backs;
    if (back_requests_return) { c->request_return = true; return (app_back_result_t){APP_REDRAW_NONE, true}; }
    return (app_back_result_t){APP_REDRAW_PAGE, true};
}
static app_redraw_t nav_step(app_ctx_t *c, int d) { (void)c; if (tab+d >= 0 && tab+d < 3) tab+=d; return APP_REDRAW_NONE; }
static app_redraw_t nav_event(app_ctx_t *c, const ui_gesture_event_t *e) {
    (void)c;
    if (e->type == UI_GESTURE_SWIPE_L || e->type == UI_GESTURE_SWIPE_R) ++local_swipes;
    if (e->type == UI_GESTURE_PRESS) {
        assert(c->pressed && !c->released && c->touch->touched && c->touch->x == e->x0 && c->touch->y == e->y0);
        ++nav_presses;
    }
    if (e->type == UI_GESTURE_MOVE) ++nav_moves;
    if (e->type == UI_GESTURE_RELEASE) ++nav_releases;
    if (e->type == UI_GESTURE_TAP) ++nav_taps;
    if (e->type == UI_GESTURE_LONG_PRESS) ++nav_longs;
    if (e->type == UI_GESTURE_SWIPE_D) ++nav_vertical;
    return APP_REDRAW_NONE;
}
static const app_desc_t nav_page = {.on_gesture=nav_event, .on_deferred_press=cancel_resume, .gesture_long_drag=allow_drag,
    .gesture_capture_drag=capture_rail, .gesture_vertical_slop=root_drag_slop, .edge_back=nav_back, .step_tab=nav_step, .horizontal_zone=nav_zone};
static void nav_present(app_ctx_t *c, const app_desc_t *p, ui_gesture_t *g, app_redraw_t redraw) {
    (void)c; (void)p; (void)g; assert(redraw == APP_REDRAW_NONE || redraw == APP_REDRAW_PAGE);
    if (redraw == APP_REDRAW_PAGE) ++nav_redraws;
}
static void nav_feed(int n, int x, int y, int t) {
    ingest((app_touch_t){.touched=n!=0,.count=n,.x=x,.y=y}, t, ESP_OK);
    app_input_dispatch_gesture_frame(&ctx,&nav_page,&gesture,ESP_OK,false,nav_present);
    was_touched = latest.touched;
}
static void swipe(int start, int end) {
    nav_feed(1,start,340,0); nav_feed(1,end,340,100); nav_feed(0,0,0,130);
}
static void full_screen_gestures(void) {
    reset(); nav_enabled = true;
    for (rotation=0; rotation<=DISPLAY_ORIENTATION_LEFT; ++rotation) {
        int w=epd_rotated_display_width();
        for (width_preset=0;width_preset<3;++width_preset) {
            int edge=(int[]){24,36,52}[width_preset];
            int old=backs, local=local_swipes;
            unsigned n = edge_pulses[0]; assert(n == edge_pulses[1]);
            swipe(edge-1,edge+119); assert(edge_pulses[0] == n+1 && edge_pulses[1] == n);
            swipe(w-edge,w-edge-120); assert(edge_pulses[0] == n+1 && edge_pulses[1] == n+1);
            swipe(edge,edge+120); swipe(w-edge-1,w-edge-121);
            assert(backs==old+2 && local_swipes==local+2);
        }
    }
    rotation=DISPLAY_ORIENTATION_PORTRAIT; width_preset=1;
    back_requests_return = true;
    swipe(5,180); assert(ctx.request_return); ctx.request_return = back_requests_return = false;
    assert(edge_pulses[0] == 13 && edge_pulses[1] == 12);
    is_root=true;
    for (root_index=0;root_index<4;++root_index) {
        root_target=-1; swipe(420,240); assert(root_target==(root_index+1)%4);
        swipe(200,640); assert(root_target==(root_index+3)%4);
        root_target=-1; swipe(5,180); assert(root_target==-1);
    }
    root_index=0; zone=APP_HORIZONTAL_LOCAL;
    int old=local_swipes; swipe(340,140); assert(local_swipes==old+1 && root_target==-1);
    zone=APP_HORIZONTAL_TABS; tab=0; swipe(350,100); swipe(350,100); swipe(350,100);
    assert(tab==2 && root_target==-1); swipe(100,350); assert(tab==1);
    zone=APP_HORIZONTAL_BLOCK; root_target=-1; old=local_swipes; swipe(350,100);
    assert(tab==1 && local_swipes==old && root_target==-1);
    zone=APP_HORIZONTAL_DEFAULT; is_root=false; old=backs;
    int presses=nav_presses;
    swipe(5,124); assert(backs==old && nav_presses==presses);
    nav_feed(1,5,340,0);nav_feed(0,0,0,70); assert(nav_taps==1 && nav_presses==presses+1);
    resume_pending = true; presses=nav_presses;
    nav_feed(1,5,340,0); assert(!resume_pending && nav_presses==presses);
    nav_feed(1,5,340,510); assert(nav_longs==1 && nav_presses==presses+1);
    int moves=nav_moves, releases=nav_releases;
    nav_feed(1,180,340,720);nav_feed(1,250,340,900);nav_feed(0,0,0,1000);
    assert(nav_moves==moves+2 && nav_releases==releases+1 && backs==old);
    int redraws=nav_redraws; back_save_failed=true; swipe(5,180); back_save_failed=false;
    assert(nav_redraws==redraws+1 && backs==old);
    nav_feed(1,5,340,0);nav_feed(1,10,540,90);nav_feed(0,0,0,100);assert(nav_vertical==1);
    nav_feed(1,5,340,0);nav_feed(1,8,405,40);nav_feed(1,185,400,80);nav_feed(0,0,0,120);assert(backs==old);
    nav_feed(1,5,340,0);nav_feed(2,9,340,50);nav_feed(1,160,340,80);nav_feed(0,0,0,120);
    nav_feed(1,5,340,0);rotation=DISPLAY_ORIENTATION_INVERTED;nav_feed(1,150,340,80);nav_feed(0,0,0,120);
    assert(backs==old); rotation=DISPLAY_ORIENTATION_PORTRAIT;
    nav_enabled=false; int prev=local_swipes; swipe(5,160); assert(backs==old && local_swipes==prev+1);
    assert(edge_pulses[0] == 13 && edge_pulses[1] == 12);
    puts("PASS full-screen gesture ownership, presets, rotation, roots, tabs, taps and cancellation");
}
static void captured_drag(void) {
    reset(); nav_enabled = true; width_preset = 2;
    int old_backs = backs, presses = nav_presses, releases = nav_releases;
    int old_longs = nav_longs, old_moves = nav_moves;
    nav_feed(1,40,420,10);
    assert(gesture.captured_drag && !gesture.deferred_press && nav_presses == presses+1);
    nav_feed(1,40,420,520);
    nav_feed(1,44,440,530);
    nav_feed(1,240,340,540); nav_feed(0,0,0,550);
    assert(nav_releases == releases+1 && nav_moves == old_moves+2 && backs == old_backs && nav_longs == old_longs);
    assert(ctx.consumed && !gesture.active && latest.x == 240 && latest.y == 340);
    nav_feed(1,644,420,600); nav_feed(1,200,340,620); nav_feed(0,0,0,630);
    assert(nav_releases == releases+2 && backs == old_backs);
    swipe(40,200); assert(backs == old_backs+1 && nav_releases == releases+2);
    nav_feed(1,40,420,710); nav_feed(2,80,420,720); nav_feed(1,90,420,730); nav_feed(0,0,0,740);
    assert(!gesture.active && nav_releases == releases+2);
    puts("PASS captured rail owns both overlapping edges and only releases a normal single-finger contact");
}
static void early_root_drag(void) {
    reset(); nav_enabled=true; width_preset=1; is_root=true; root_target=-1;
    int presses=nav_presses,moves=nav_moves,releases=nav_releases,taps=nav_taps;
    nav_feed(1,10,700,10); nav_feed(1,10,712,20);
    assert(gesture.deferred_press && nav_presses==presses && nav_moves==moves);
    nav_feed(1,10,713,30);
    assert(!gesture.deferred_press && gesture.vertical_claim && nav_presses==presses+1 && nav_moves==moves+1);
    nav_feed(1,200,714,40); nav_feed(0,0,0,50);
    assert(nav_releases==releases+1 && nav_taps==taps && root_target==-1);
    nav_feed(1,300,700,60); nav_feed(1,300,712,70); nav_feed(0,0,0,80);
    assert(nav_taps==taps+1 && nav_releases==releases+1);
    nav_feed(1,300,700,90); nav_feed(1,480,710,100); nav_feed(0,0,0,110);
    assert(root_target!=-1 && nav_releases==releases+1);
    root_target=-1;
    nav_feed(1,300,550,120); nav_feed(1,300,568,130); nav_feed(0,0,0,140);
    assert(nav_taps==taps+2 && nav_releases==releases+1 && root_target==-1);
    is_root=false;
}
int main(void) {
    full_screen_gestures();
    early_root_drag();
    captured_drag();
    touch_filter_cases();
    snapshots(); gestures(); short_taps(); ownership_and_cancel(); event_trace();
#if CONFIG_TOUCH_DIAG
    app_input_diag_counts_t counts = app_input_diag_counts();
    app_input_diag_counts_t again = app_input_diag_counts();
    assert(counts.press > 0 && counts.tap > 0 && counts.swipe > 0);
    assert(counts.longp > 0 && counts.cancel == beeps && counts.multi > 0);
    assert(!memcmp(&counts, &again, sizeof(counts)));
    record(counts.press); record(counts.tap); record(counts.swipe);
    record(counts.longp); record(counts.cancel); record(counts.multi);
#else
    assert(!beeps);
#endif
    printf("INPUT_TRACE diag=%d %016" PRIx64 " callbacks=%u presents=%u public=%u\n",
        CONFIG_TOUCH_DIAG, trace, callbacks, presents, public_presents);
    return 0;
}

void display_orientation_touch(uint16_t *x, uint16_t *y) { (void)x; (void)y; }
