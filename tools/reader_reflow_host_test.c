/*
 * 中文：运行真实阅读重排事务，注入构建及回滚失败，核对资源交还和持久化边界。
 * English: Exercise real reflow transactions with build/rollback failures and verify handoff and persistence boundaries.
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "reader_reflow.h"
#include "reader_font_reflow.h"
#include "book_layout.h"
#include "settings.h"

static reader_position_t position;
static int px, margins[4], line_spacing;
static uint8_t stored_px, stored_margins[4], stored_line, stored_paragraph, stored_tracking, stored_indent;
static int8_t stored_adjustment;
static int layout_line, layout_paragraph, layout_slack, layout_tracking, layout_indent, layout_adjustment;
static size_t span;
static bool locked, handed_back;
static unsigned begins, ends, builds, maps, writes, saves, failures;
static bool statusbar, hide_images, vertical, images_visible, layout_vertical, mode_test;
static bool book_styles, layout_styles, style_write_fails;

static void require_layout_access(void) { assert(locked && handed_back); }
static void begin(void) { assert(!locked && !handed_back); locked = handed_back = true; ++begins; }
static void end(void) { require_layout_access(); locked = handed_back = false; ++ends; }
static void persist(void) { assert(!locked && !handed_back && ends == 1 && writes); ++saves; }
static void write_setting(void) { assert(!locked && !handed_back && ends == 1 && builds); ++writes; }
static bool build(size_t offset,size_t *page) {
    require_layout_access();
    assert(layout_slack==margins[1]); assert(offset==200); ++builds;
    if (failures) { --failures; span = 0; return false; }
    span = (size_t)(px * 2 + layout_tracking + layout_indent * 10 + layout_adjustment);
    if (mode_test) span += statusbar * 10 + hide_images * 20 + vertical * 30 + layout_styles * 50;
    const size_t prepared = book_layout_page_for_offset(offset);
    if (page) *page = prepared;
    return true;
}
static const reader_reflow_t reflow = {
    .position = &position, .px = &px, .margins = margins, .line_spacing = &line_spacing,
    .begin = begin, .end = end, .build = build, .save = persist,
};

size_t book_layout_page_start_offset(size_t page) { assert(!locked && !begins); return page * span; }
size_t book_layout_page_for_offset(size_t offset) { require_layout_access(); assert(span); ++maps; return offset / span; }
void book_layout_set_spacing(unsigned line, unsigned paragraph) { require_layout_access(); layout_line = line; layout_paragraph = paragraph; }
void book_layout_set_right_slack(int slack) { require_layout_access(); layout_slack = slack; }
void book_layout_set_typography(int tracking) { require_layout_access(); layout_tracking = tracking; }
void book_layout_set_first_line_indent(unsigned em) { require_layout_access(); layout_indent = em; }
void book_layout_set_first_line_indent_adjust(int adjustment) { require_layout_access(); layout_adjustment = adjustment; }
uint8_t app_settings_book_line_spacing(void) { return stored_line; }
uint8_t app_settings_book_paragraph_spacing(void) { return stored_paragraph; }
uint8_t app_settings_book_tracking(void) { return stored_tracking; }
uint8_t app_settings_book_indent(void) { return stored_indent; }
int8_t app_settings_book_indent_adjust(void) { return stored_adjustment; }
static const uint8_t paragraph_stops[] = {0, 5, 10, 15, 20, 25, 30, 40, 50, 75, 100};
uint8_t app_settings_book_paragraph_value(uint8_t level) { return paragraph_stops[level]; }
uint8_t app_settings_book_paragraph_level(uint8_t percent) {
    for (uint8_t i = 0; i < sizeof(paragraph_stops); ++i) if (paragraph_stops[i] == percent) return i;
    return 0;
}
void app_settings_set_book_px(uint8_t value) { write_setting(); stored_px = value; }
void app_settings_set_book_margin_left(uint8_t value) { write_setting(); stored_margins[0] = value; }
void app_settings_set_book_margin_right(uint8_t value) { write_setting(); stored_margins[1] = value; }
void app_settings_set_book_margin_top(uint8_t value) { write_setting(); stored_margins[2] = value; }
void app_settings_set_book_margin_bottom(uint8_t value) { write_setting(); stored_margins[3] = value; }
void app_settings_set_book_line_spacing(uint8_t value) { write_setting(); stored_line = value; }
void app_settings_set_book_paragraph_spacing(uint8_t value) { write_setting(); stored_paragraph = value; }
void app_settings_set_book_tracking(uint8_t value) { write_setting(); stored_tracking = value; }
void app_settings_set_book_indent(uint8_t value) { write_setting(); stored_indent = value; }
void app_settings_set_book_indent_adjust(int8_t value) { write_setting(); stored_adjustment = value; }
void app_settings_set_reader_statusbar(bool value) { require_layout_access(); ++writes; statusbar = value; }
void app_settings_set_reader_hide_images(bool value) { require_layout_access(); ++writes; hide_images = value; }
void app_settings_set_book_vertical(bool value) { require_layout_access(); ++writes; vertical = value; }
void book_layout_set_images_visible(bool value) { require_layout_access(); assert(value == !hide_images); images_visible = value; }
void book_layout_set_vertical(bool value) { require_layout_access(); assert(value == vertical); layout_vertical = value; }
void book_layout_set_book_styles(bool value) { require_layout_access(); layout_styles = value; }
bool app_settings_set_book_styles(bool value) {
    require_layout_access(); assert(builds == 1); ++writes;
    if (style_write_fails) return false;
    book_styles = value;
    return true;
}

static void reset(void) {
    position = (reader_position_t){7, 2};
    px = stored_px = 48; line_spacing = stored_line = layout_line = 130;
    margins[0] = margins[1] = stored_margins[0] = stored_margins[1] = layout_slack = 24;
    margins[2] = margins[3] = stored_margins[2] = stored_margins[3] = 0;
    stored_paragraph = layout_paragraph = 25; stored_tracking = 15; stored_indent = layout_indent = 2;
    stored_adjustment = layout_tracking = layout_adjustment = 0;
    span = 100; locked = handed_back = false;
    begins = ends = builds = maps = writes = saves = failures = 0;
    statusbar = images_visible = true;
    hide_images = vertical = layout_vertical = mode_test = false;
    book_styles = layout_styles = true; style_write_fails = false;
}

// 字体、设置和构建边界由测试注入；事务实现独立链接。/ Inject font/settings/build boundaries and separately link the production transaction.
static reader_font_layout_t laid_out_font;
static const char *live_face, *stored_face;
static uint64_t live_key;
static int open_fault, restore_fault;
static bool font_write_fails, wrong_restore_page;
static unsigned opens;
static size_t expected_font_anchor;
static const char *last_font_log;

const char *ttf_font_path(void) { return live_face; }
uint64_t ttf_font_layout_key(void) { return live_key; }
bool ttf_font_slot_ready(int slot) { return slot == 2; }
esp_err_t ttf_font_open(const char *path) {
    require_layout_access();
    ++opens;
    if (!strcmp(path, "new.ttf")) {
        if (open_fault == 1) return ESP_ERR_NOT_FOUND;
        live_face = open_fault ? "builtin" : "new.ttf";
        live_key = 22;
        return open_fault ? ESP_ERR_NO_MEM : ESP_OK;
    }
    assert(!strcmp(path, "old.ttf"));
    if (restore_fault == 1) return ESP_ERR_NOT_FOUND;
    live_face = "old.ttf";
    live_key = restore_fault ? 33 : 11;
    return ESP_OK;
}
const ttf_font_open_diag_t *ttf_font_last_open_diag(void) { return NULL; }
const char *ttf_font_open_stage_name(ttf_font_open_stage_t stage) { (void)stage; return "test"; }
bool app_settings_book_fonts(void) { return false; }
const char *app_settings_font_path(void) { return stored_face; }
void app_settings_set_font_path(const char *path) {
    require_layout_access();
    assert(builds == 1 && maps == 1 && position.page == 2 && laid_out_font.key == 11);
    assert(!strcmp(path, live_face) && !strcmp(path, "new.ttf"));
    ++writes;
    if (!font_write_fails) stored_face = live_face;
}
size_t heap_caps_get_free_size(unsigned caps) { (void)caps; return 1024; }
size_t heap_caps_get_largest_free_block(unsigned caps) { (void)caps; return 512; }
void reflow_test_log(const char *tag, const char *fmt, ...) {
    assert(!strcmp(tag, "book"));
    last_font_log = fmt;
}
static bool font_build(size_t offset, size_t *page) {
    require_layout_access();
    assert(offset == expected_font_anchor && position.page == 2 && page);
    ++builds;
    if (failures) { --failures; return false; }
    span = live_key == 22 ? 65 : wrong_restore_page ? 110 : 100;
    *page = book_layout_page_for_offset(offset);
    return true;
}
static void font_reset(void) {
    reset();
    live_face = stored_face = "old.ttf";
    live_key = 11;
    open_fault = restore_fault = 0;
    font_write_fails = wrong_restore_page = false;
    opens = 0;
    expected_font_anchor = 208;
    last_font_log = NULL;
    reader_font_layout_capture(&laid_out_font);
    assert(reader_font_layout_matches(&laid_out_font));
}
static void test_font_reflow(void) {
    reader_reflow_t font_reflow = reflow;
    font_reflow.build = font_build;
    font_reset();
    assert(reader_font_reflow_select(&font_reflow, &laid_out_font, NULL, expected_font_anchor) == READER_REFLOW_TRIAL_RESTORED);
    assert(reader_font_reflow_select(&font_reflow, &laid_out_font, "old.ttf", expected_font_anchor) == READER_REFLOW_TRIAL_RESTORED);
    assert(!begins && !opens && !writes && !saves);
    assert(reader_font_reflow_select(&font_reflow, &laid_out_font, "new.ttf", expected_font_anchor) == READER_REFLOW_TRIAL_APPLIED);
    assert(opens == 1 && begins == 1 && ends == 1 && builds == 1 && writes == 1 && !saves);
    assert(position.chapter == 7 && position.page == 3 && laid_out_font.key == 22);
    assert(!strcmp(stored_face, "new.ttf") && reader_font_layout_matches(&laid_out_font));
    assert(strstr(last_font_log, "result=ok"));
    for (int fault = 0; fault < 8; ++fault) {
        font_reset();
        if (fault <= 1) open_fault = fault + 1;
        if (fault == 2) failures = 1;
        if (fault == 3) font_write_fails = true;
        if (fault == 4) { failures = 1; restore_fault = 1; }
        if (fault == 5) { failures = 1; restore_fault = 2; }
        if (fault == 6) failures = 2;
        if (fault == 7) { font_write_fails = true; wrong_restore_page = true; }
        const bool recoverable = fault <= 3;
        assert(reader_font_reflow_select(&font_reflow, &laid_out_font, "new.ttf", expected_font_anchor) ==
               (recoverable ? READER_REFLOW_TRIAL_RESTORED : READER_REFLOW_TRIAL_LOST));
        assert(!locked && !handed_back && begins == 1 && ends == 1 && !saves);
        assert(position.chapter == 7 && position.page == 2 && laid_out_font.key == 11);
        assert(writes == (unsigned)font_write_fails && !strcmp(stored_face, "old.ttf"));
        assert(opens == (fault ? 2u : 1u) && (fault || !builds));
        if (recoverable) assert(reader_font_layout_matches(&laid_out_font) && span == 100);
        assert(strstr(last_font_log, fault < 2 ? "result=open_fail" :
                     font_write_fails ? "result=nvs_mismatch" : "result=reflow_fail"));
    }
}

// 以真实读页适配复核试排成功后的精确书位及双失败退回书架。
// Exercise the real page adapter for precise checkpointing and a double-failure return to the shelf.
typedef struct { int unused; } app_ctx_t;
typedef enum { APP_REDRAW_NONE, APP_REDRAW_PAGE } app_redraw_t;
enum { SHELF, READING };
static int s_view;
static size_t s_jump_offset, s_jump_page;
static char s_message[96];
static unsigned exits, excerpt_resets;
static reader_reflow_t font_page_reflow;
static const reader_reflow_t *reader_reflow_context(void) { return &font_page_reflow; }
static void free_book(void) { assert(!locked); ++exits; }
static void copy_text(char *dst, size_t cap, const char *src) { snprintf(dst, cap, "%s", src); }
static void reader_excerpt_reposition(void) { assert(!locked); ++excerpt_resets; }
static void save_progress(void) {
    assert(!locked && excerpt_resets == 1 && s_jump_page == 3 && s_jump_offset == 208);
    persist();
}
#define s_font_layout laid_out_font
#include "font_reflow_adapter.inc"
#undef s_font_layout

static void test_font_page_adapter(void) {
    const ttf_font_item_t target = { .path = "new.ttf" };
    for (int mode = 0; mode < 3; ++mode) {
        font_reset();
        font_page_reflow = reflow;
        font_page_reflow.build = font_build;
        s_view = READING;
        s_jump_page = 2;
        s_jump_offset = 208;
        exits = excerpt_resets = 0;
        s_message[0] = 0;
        if (mode) font_write_fails = true;
        if (mode == 2) wrong_restore_page = true;
        assert(select_reading_font_item(NULL, &target) == (mode == 1 ? APP_REDRAW_NONE : APP_REDRAW_PAGE));
        assert(s_view == (mode == 2 ? SHELF : READING) && exits == (unsigned)(mode == 2));
        assert(saves == (unsigned)!mode && excerpt_resets == saves);
        assert(s_jump_offset == 208 && s_jump_page == (mode ? 2 : 3));
        assert((s_message[0] != 0) == (mode == 2));
    }
}

int main(void) {
    const int next[] = {18, 36, 6, 12};
    reset();
    assert(reader_reflow_layout(&reflow, 59, next, 135, 50));
    assert(px == 59 && stored_px == 59 && !memcmp(margins, next, sizeof(next)));
    for (int i = 0; i < 4; ++i) assert(stored_margins[i] == next[i]);
    assert(position.chapter == 7 && position.page == 200 / span && maps == 1);
    assert(begins == 1 && ends == 1 && builds == 1 && writes == 7 && saves == 1);
    assert(layout_line == 135 && layout_paragraph == 50 && layout_slack == 36);

    for (unsigned fail = 1; fail <= 2; ++fail) {
        reset(); failures = fail;
        assert(!reader_reflow_layout(&reflow, 59, next, 135, 50));
        assert(px == 48 && stored_px == 48 && margins[0] == 24 && margins[1] == 24 && !margins[2] && !margins[3]);
        assert(line_spacing == 130 && layout_line == 130 && layout_paragraph == 25 && layout_slack == 24);
        assert(position.chapter == 7 && position.page == 2 && maps == (fail == 1) && !writes && !saves);
        assert(builds == 2 && begins == 1 && ends == 1 && !locked && !handed_back);
        assert((span == 0) == (fail == 2));
    }
    reset(); assert(!reader_reflow_layout(&reflow, 48, margins, 130, 25) && !begins);
    assert(!reader_reflow_layout(&reflow, 17, next, 130, 25));
    assert(!reader_reflow_layout(&reflow, 91, next, 130, 25));
    assert(!reader_reflow_layout(&reflow, 48, next, 99, 25));
    assert(!reader_reflow_layout(&reflow, 48, next, 201, 25));
    assert(!reader_reflow_layout(&reflow, 48, next, 130, 1));
    for (int i = 0; i < 4; ++i) {
        int bad[4] = {0}; bad[i] = -1;
        assert(!reader_reflow_layout(&reflow, 48, bad, 130, 25));
        bad[i] = (i == 2 || i == 3) ? 139 : 97;
        assert(!reader_reflow_layout(&reflow, 48, bad, 130, 25));
    }
    assert(!begins && !writes && !saves);
    {
        const int tall[] = {24, 24, 138, 138};
        reset(); assert(reader_reflow_layout(&reflow, 48, tall, 130, 25));
        assert(margins[2] == 138 && margins[3] == 138 && stored_margins[2] == 138 && stored_margins[3] == 138);
    }
    for (unsigned line=100; line<=200; ++line) {
        if (line == 130) continue;
        reset(); assert(reader_reflow_layout(&reflow, 48, margins, line, 25));
        assert(stored_line==line && layout_line==(int)line && line_spacing==(int)line);
    }
    reset(); assert(reader_reflow_layout(&reflow, 48, margins, 135, 50));
    assert(margins[0] == 24 && margins[1] == 24 && writes == 7 && saves == 1);

    reset(); assert(reader_reflow_typography(&reflow, 30));
    assert(stored_tracking == 30 && layout_tracking == 15 && position.page == 200 / span);
    assert(builds == 1 && maps == 1 && writes == 1 && saves == 1 && !locked);
    reset(); assert(reader_reflow_indent(&reflow, 3, 10));
    assert(stored_indent == 3 && stored_adjustment == 10 && layout_indent == 3 && layout_adjustment == 10);
    assert(position.page == 200 / span && builds == 1 && maps == 1 && writes == 2 && saves == 1);
    for (unsigned fail = 1; fail <= 2; ++fail) {
        reset(); failures = fail;
        assert(!reader_reflow_typography(&reflow, 30));
        assert(stored_tracking == 15 && !layout_tracking && !writes && !saves && maps == (fail == 1));
        assert(builds == 2 && ends == 1 && position.page == 2 && !locked);
        reset(); failures = fail;
        assert(!reader_reflow_indent(&reflow, 3, 10));
        assert(stored_indent == 2 && !stored_adjustment && layout_indent == 2 && !layout_adjustment);
        assert(builds == 2 && ends == 1 && position.page == 2 && !writes && !saves && maps == (fail == 1) && !locked);
    }
    reset();
    assert(!reader_reflow_typography(&reflow, -1) && !reader_reflow_typography(&reflow, 31));
    assert(!reader_reflow_typography(&reflow, 15));
    assert(!reader_reflow_indent(&reflow, -1, 0) && !reader_reflow_indent(&reflow, 4, 0));
    assert(!reader_reflow_indent(&reflow, 2, -101) && !reader_reflow_indent(&reflow, 2, 101));
    assert(!reader_reflow_indent(&reflow, 2, 0) && !begins && !writes && !saves);
    for (int kind = 0; kind < 3; ++kind) for (int previous = 0; previous < 2; ++previous)
        for (unsigned fail = 0; fail <= 2; ++fail) {
            reset(); mode_test = true; failures = fail;
            statusbar = hide_images = vertical = layout_vertical = previous;
            images_visible = !hide_images;
            size_t offset = book_layout_page_start_offset(position.page);
            begin();
            assert(reader_reflow_option_locked(&reflow, kind, previous, offset) == (fail == 0));
            assert(locked && handed_back && !ends && !saves);
            assert(writes == (fail ? 2u : 1u) && builds == writes);
            bool value = kind == 0 ? statusbar : kind == 1 ? hide_images : vertical;
            assert(value == (fail ? previous : !previous));
            assert(images_visible == !hide_images && layout_vertical == vertical);
            assert(position.chapter == 7 && position.page == (fail ? 2 : offset / span));
            assert(maps == (fail != 2) && (span == 0) == (fail == 2));
            end();
        }
    for (int previous = 0; previous < 2; ++previous) for (unsigned fail = 0; fail <= 2; ++fail) {
        reset(); mode_test = true;
        book_styles = layout_styles = previous;
        failures = fail;
        size_t offset = book_layout_page_start_offset(position.page);
        begin();
        assert(reader_reflow_option_locked(&reflow, 3, previous, offset) == !fail);
        assert(book_styles == (fail ? previous : !previous) && layout_styles == book_styles);
        assert(writes == (fail ? 0u : 1u) && builds == (fail ? 2u : 1u));
        assert(position.page == (fail ? 2u : offset / span));
        assert((span == 0) == (fail == 2));
        end();
        reset(); mode_test = style_write_fails = true;
        book_styles = layout_styles = previous;
        offset = book_layout_page_start_offset(position.page);
        begin();
        assert(!reader_reflow_option_locked(&reflow, 3, previous, offset));
        assert(book_styles == previous && layout_styles == previous && builds == 2 && writes == 1);
        assert(position.page == 2 && maps == 2);
        end();
    }
    test_font_reflow();
    test_font_page_adapter();
    puts("PASS: settings and font reflow, lock handoff, anchored commit, and open/build/NVS/rollback faults");
}
