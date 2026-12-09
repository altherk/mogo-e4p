/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：用伪字体验证布局完整性、偏移和测宽复杂度。
 * English: Verify layout completeness, offsets and measurement complexity using a fake font.
 * 冻结：只用于宿主测试。/ Frozen: Host testing only.
 */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "book_layout.h"
#include "book_hyphen_en.h"
#include "reader_session_layout.h"
#include "ttf_font.h"
esp_err_t book_open(const char *path) { assert(path && path[0]); return ESP_OK; }
void book_close(void) {}
int test_heap_fail_after = -1;
size_t test_heap_largest;
static bool test_zero_width;
static char drawn[20000];
static bool capture_lines;
static char captured[128][512];
static unsigned captured_count;
static size_t measured_codepoints;
static size_t measure_calls;
static int first_draw_px, last_draw_px, first_draw_x, last_draw_x;
static int first_draw_y, last_draw_y, captured_y[128];
static int last_tracking_px;
static int fitted_target;
static int test_cjk_advance;
static int test_opener_bearing;
static int test_em_percent;
static int test_em_ascender;
static int image_probe_count;
static int rotated_draws;
static int last_rotated_x, last_rotated_y;
static int vertical_draws, first_vertical_x, last_vertical_x, first_vertical_y, last_vertical_y;
// PR9 尺寸由调用方提供；测试用图片表模拟真实解码回调。/ PR9 asks its caller for dimensions; simulate the decoded image table.
static bool fixture_image(void *ctx, int image, int *width, int *height) {
    const html_text_t *chapter = ctx;
    for (size_t i=0; i<chapter->count; ++i) if (chapter->blocks[i].image == image) {
        *width=chapter->blocks[i].image_width; *height=chapter->blocks[i].image_height;
        return *width>0 && *height>0;
    }
    return false;
}
static bool probe_image(void *ctx, int image, int *width, int *height) {
    assert(ctx == &image_probe_count && image >= 0);
    ++image_probe_count;
    *width = 80; *height = 20;
    return true;
}
int test_guide_segments;
int test_guide_first_x;
int test_guide_first_y;
int test_guide_second_y;
int test_guide_last_y;
int test_guide_height;
uint8_t test_guide_gray;
EpdRect test_guide_rects[4096];
// 宿主假字体：一个可配置就绪位的槽表 + 一个可配置的当前槽，用来验证按 run 换字体。
// Host stand-in font: a slot table with configurable readiness plus a current slot, enough to
// check that measuring follows the runs.
static unsigned test_slot_ready_mask = 1u;
static int test_slot;
static bool weak_curve;
static uint32_t test_draw_failures;
bool ttf_swap_weak_antialias(bool weak) {
    bool prior = weak_curve;
    weak_curve = weak;
    return prior;
}
uint32_t ttf_font_draw_failures(void) {
    return test_draw_failures;
}
// 每个槽每字额外加宽，用来把“量宽到底走了哪个槽”变成看得见的折行差异。
// Extra per-glyph width per slot, so which slot measured a glyph shows up as a wrap change.
static int test_slot_advance[TTF_FONT_SLOTS];
void ttf_draw_set_runs(const ttf_run_t* runs, size_t count) {
    if (runs != NULL && count > 0) ttf_font_select(runs[0].slot);
}
int ttf_font_select(int slot) {
    int previous = test_slot;
    if (slot >= 0 && slot < TTF_FONT_SLOTS) test_slot = slot;
    return previous;
}
int ttf_font_selected(void) { return test_slot; }
bool ttf_font_slot_ready(int slot) {
    return slot >= 0 && slot < TTF_FONT_SLOTS && (test_slot_ready_mask & (1u << slot)) != 0;
}
int ttf_text_width_px(int px, const char* text) {
    int n = 0, width = 0;
    for (; *text; text++) if (((unsigned char)*text & 0xc0) != 0x80) {
        n++;
        width += test_zero_width&&*text=='~'?0:(unsigned char)*text >= 0x80 && test_cjk_advance ? test_cjk_advance :
                 *text == 'i' ? px / 2 : *text == 'W' ? px + px / 2 : px;
    }
    measured_codepoints += (size_t)n;
    measure_calls++;
    return width + n * test_slot_advance[test_slot];
}
int ttf_ascender_px(int px) { return px; }
int ttf_em_px(int px) {
    if (test_em_percent <= 0 || test_em_percent >= 100) return px;
    int em = px * test_em_percent / 100;
    return em > 0 ? em : 1;
}
int ttf_em_ascender_px(int px) {
    if (test_em_ascender > 0) return test_em_ascender;
    return ttf_em_px(px);
}
int ttf_text_left_bearing_px(int px, const char* text) {
    (void)px; (void)text; return test_opener_bearing;
}
void ttf_draw_text_px(uint8_t* fb, int x, int y, int px, const char* text,
                      enum EpdFontFlags align, uint8_t fg, uint8_t bg) {
    (void)fb; (void)align;
    assert(fg <= 15 && bg <= 15);
    if (!drawn[0]) { first_draw_px = px; first_draw_x = x; first_draw_y = y; }
    last_draw_px = px;
    last_draw_x = x;
    last_draw_y = y;
    assert(strlen(drawn) + strlen(text) < sizeof(drawn));
    strcat(drawn, text);
    if(capture_lines){assert(captured_count<128&&strlen(text)<512);captured_y[captured_count]=y;strcpy(captured[captured_count++],text);}
}
void ttf_draw_text_px_spaced(uint8_t* fb, int x, int y, int px, const char* text,
                             int tracking_px, uint8_t fg, uint8_t bg) {
    last_tracking_px = tracking_px;
    ttf_draw_text_px(fb, x, y, px, text, EPD_DRAW_ALIGN_LEFT, fg, bg);
}
void ttf_draw_text_px_fitted(uint8_t* fb, int x, int y, int px, const char* text,
                             int tracking_px, int target_width, uint8_t fg, uint8_t bg) {
    fitted_target = target_width;
    ttf_draw_text_px_spaced(fb, x, y, px, text, tracking_px, fg, bg);
}
// 竖排的旋转绘制：宿主替身只记录调用与落点，用来验证拉丁文走了旋转路径。
// Rotated drawing for vertical setting: the host stand-in only records the call and where it
// landed, enough to check that Latin takes the rotated path.
int ttf_draw_text_px_rotated(uint8_t* fb, int x, int y, int px, const char* text,
                             uint8_t fg, uint8_t bg) {
    (void)fb; (void)fg; (void)bg;
    ++rotated_draws;
    last_rotated_x = x;
    last_rotated_y = y;
    if (!drawn[0]) { first_draw_px = px; first_draw_x = x; first_draw_y = y; }
    last_draw_px = px;
    last_draw_x = x;
    last_draw_y = y;
    assert(strlen(drawn) + strlen(text) < sizeof(drawn));
    strcat(drawn, text);
    return ttf_text_width_px(px, text);
}
// 竖排整列绘制：排版把一整列交给字体引擎，替身只记录起点与内容。
// Whole-column vertical drawing: layout hands a column to the font engine, so the stand-in only
// records where it started and what it carried.
int ttf_draw_text_px_vertical(uint8_t* fb, int x, int y, int px, const char* text,
                              int tracking_px, uint8_t fg, uint8_t bg) {
    (void)fb; (void)fg; (void)bg;
    ++vertical_draws;
    if (vertical_draws == 1) { first_vertical_x = x; first_vertical_y = y; }
    last_vertical_x = x;
    last_vertical_y = y;
    last_tracking_px = tracking_px;
    if (!drawn[0]) { first_draw_px = px; first_draw_x = x; first_draw_y = y; }
    last_draw_px = px;
    last_draw_x = x;
    last_draw_y = y;
    assert(strlen(drawn) + strlen(text) < sizeof(drawn));
    strcat(drawn, text);
    return ttf_text_width_px(px, text);
}
static int test_rotated_ink_width;
int ttf_vertical_rotated_ink_width_px(int px, const char *text) {
    (void)px;
    return strchr(text, '|') ? test_rotated_ink_width : 0;
}
int ttf_vertical_text_height_px(int px, const char* text, int tracking_px) {
    int total = ttf_text_width_px(px, text);
    if (tracking_px > 0) {
        int glyphs = 0;
        for (const char* c = text; *c; ++c) if (((unsigned char)*c & 0xc0) != 0x80) ++glyphs;
        if (glyphs > 1) total += tracking_px * (glyphs - 1);
    }
    return total;
}
static void observe_test(const char *text, int x, int y, int px, int tracking, bool vertical, const ttf_glyph_observer_t *observer) {
    if (!observer || !observer->record) return;
    for (size_t at = 0; text[at];) {
        size_t n = 1; while (text[at+n] && ((unsigned char)text[at+n]&0xc0)==0x80) ++n;
        char one[5]={0}; assert(n<=4); memcpy(one,text+at,n);
        int advance=0;
        for(size_t j=0;j<n;++j) if(((unsigned char)one[j]&0xc0)!=0x80)
            advance += test_zero_width&&one[j]=='~'?0:(unsigned char)one[j]>=0x80&&test_cjk_advance?test_cjk_advance:one[j]=='i'?px/2:one[j]=='W'?px+px/2:px;
        advance += test_slot_advance[test_slot];
        uint32_t cp=(unsigned char)one[0];
        if(n>1){cp&=n==2?0x1f:n==3?0x0f:0x07;for(size_t j=1;j<n;++j)cp=(cp<<6)|((unsigned char)one[j]&0x3f);}
        ttf_glyph_position_t position={at,at+n,cp,x,vertical?y:y-px,vertical?px:advance,vertical?advance:px};
        observer->record(observer->context,&position);
        if(vertical)y+=advance+tracking;else x+=advance+tracking;
        at+=n;
    }
}
void ttf_draw_text_px_observed(uint8_t *fb,int x,int y,int px,const char *text,enum EpdFontFlags align,uint8_t fg,uint8_t bg,const ttf_glyph_observer_t *o){
    ttf_draw_text_px(fb,x,y,px,text,align,fg,bg);observe_test(text,x,y,px,0,false,o);
}
void ttf_draw_text_px_spaced_observed(uint8_t *fb,int x,int y,int px,const char *text,int tracking,uint8_t fg,uint8_t bg,const ttf_glyph_observer_t *o){
    ttf_draw_text_px_spaced(fb,x,y,px,text,tracking,fg,bg);observe_test(text,x,y,px,tracking,false,o);
}
void ttf_draw_text_px_fitted_observed(uint8_t *fb,int x,int y,int px,const char *text,int tracking,int width,uint8_t fg,uint8_t bg,const ttf_glyph_observer_t *o){
    ttf_draw_text_px_fitted(fb,x,y,px,text,tracking,width,fg,bg);observe_test(text,x,y,px,tracking,false,o);
}
int ttf_draw_text_px_vertical_observed(uint8_t *fb,int x,int y,int px,const char *text,int tracking,uint8_t fg,uint8_t bg,const ttf_glyph_observer_t *o){
    int result=ttf_draw_text_px_vertical(fb,x,y,px,text,tracking,fg,bg);observe_test(text,x,y,px,tracking,true,o);return result;
}

static void session_layout_lifecycle(void) {
    const char *html = "<p id='a'>甲乙<a href='#a'>丙丁</a>戊己庚辛壬癸</p>";
    EpdRect rect = {0, 0, 80, 40};
    reader_session_t session = {0}, other = {0};
    for (unsigned cycle = 0; cycle < 100; ++cycle) {
        assert(reader_session_open(&session, "fixture.epub") == ESP_OK);
        html_text_t next = {0};
        assert(html_to_blocks(html, strlen(html), &next) == ESP_OK);
        book_layout_set_runs(next.runs, next.run_count);
        book_layout_set_links(next.links, next.link_count);
        assert(book_layout_build_blocks(next.utf8, next.len, next.blocks, next.count, rect, 10));
        size_t count = book_layout_page_count(), offsets[16];
        assert(count && count <= 16);
        for (size_t page = 0; page < count; ++page) offsets[page] = book_layout_page_start_offset(page);
        uint8_t fb = 0;
        drawn[0] = 0;
        book_layout_draw_page(&fb, 0, rect, 10);
        char expected[sizeof(drawn)]; strcpy(expected, drawn);
        assert(reader_session_build_layout(&session, &next, rect, 10));
        reader_session_adopt_chapter(&session, &next);
        assert(!next.utf8 && session.layout_owned && count == book_layout_page_count());
        for (size_t page = 0; page < count; ++page) assert(offsets[page] == book_layout_page_start_offset(page));
        drawn[0] = 0;
        book_layout_draw_page(&fb, 0, rect, 10);
        assert(!strcmp(expected, drawn));
        uint32_t generation = book_layout_generation();
        assert(!reader_session_build_layout(&other, &session.content, rect, 10));
        reader_session_close(&other);
        assert(generation == book_layout_generation() && count == book_layout_page_count());
        html_text_t failed = {0};
        assert(html_to_blocks("<p>candidate</p>", 16, &failed) == ESP_OK);
        test_heap_fail_after = 0;
        assert(!reader_session_build_layout(&session, &failed, rect, 10));
        assert(session.layout_owned && !book_layout_page_count());
        html_text_free(&failed);
        test_heap_fail_after = -1;
        assert(reader_session_build_layout(&session, &session.content, rect, 10));
        assert(count == book_layout_page_count());
        html_text_t replacement = {0};
        assert(html_to_blocks(html, strlen(html), &replacement) == ESP_OK);
        char *replacement_text = replacement.utf8;
        assert(reader_session_build_layout(&session, &replacement, rect, 10));
        reader_session_adopt_chapter(&session, &replacement);
        assert(!replacement.utf8 && session.content.utf8 == replacement_text);
        drawn[0] = 0;
        book_layout_draw_page(&fb, 0, rect, 10);
        assert(!strcmp(expected, drawn));
        if (cycle & 1) {
            reader_session_release_chapter(&session);
            assert(reader_session_has_source(&session) && !book_layout_page_count());
            uint32_t detached = book_layout_generation();
            reader_session_release_chapter(&session);
            assert(detached == book_layout_generation());
        }
        reader_session_close(&session);
        assert(!session.layout_owned && !session.content.utf8 && !book_layout_page_count());
        assert(book_layout_link_at(0, 25, 5) == -1);
        generation = book_layout_generation();
        reader_session_close(&session);
        assert(generation == book_layout_generation());
    }
    drawn[0] = 0;
    puts("session layout: 100 cycles retain page offsets/text, reject other sessions, restore failed candidates and detach before chapter cleanup");
}
// 每页只铺一行，同时检查绘制结果和分页保留的原文字节锚点。
// Use one line per page to check rendered text as well as each original byte anchor.
static void expect_wrap(const char *text, int width, const char *const *lines, size_t count) {
    EpdRect rect = book_layout_vertical() ? (EpdRect){0, 0, 15, width} : (EpdRect){0, 0, width, 15};
    uint8_t fb = 0;
    assert(book_layout_build(text, strlen(text), rect, 10));
    assert(book_layout_page_count() == count);
    const char *source = text;
    for (size_t page = 0; page < count; ++page) {
        assert(book_layout_page_start_offset(page) == (size_t)(source - text));
        drawn[0] = 0;
        book_layout_draw_page(&fb, page, rect, 10);
        assert(!strcmp(drawn, lines[page]));
        assert(!strncmp(source, drawn, strlen(drawn)));
        source += strlen(drawn);
        source += strspn(source, " \t\r\n");
    }
    assert(!*source);
}

static uint8_t wrap_fixture_font(void *ctx, const char *family, size_t len) {
    (void)ctx;
    return len == 1 && family[0] == 'A' ? 1 : 0;
}

static void word_and_punctuation_wrap(void) {
    book_layout_set_spacing(150, 50);
    book_layout_set_typography(0);
    book_layout_set_first_line_indent(0);
    book_layout_set_right_slack(40);
    expect_wrap("Read chapter next", 80, (const char *[]) {"Read", "chapter", "next"}, 3);
    expect_wrap("Read    \r\nchapter", 70, (const char *[]) {"Read", "chapter"}, 2);
    expect_wrap("A can't we’re", 60, (const char *[]) {"A", "can't", "we’re"}, 3);
    expect_wrap("A well-known", 100, (const char *[]) {"A", "well-known"}, 2);
    expect_wrap("alpha-beta", 70, (const char *[]) {"alpha-", "beta"}, 2);
    expect_wrap("A éclair", 55, (const char *[]) {"A", "éclair"}, 2);
    expect_wrap("Say \"Hello,\"", 80, (const char *[]) {"Say", "\"Hello,\""}, 2);
    expect_wrap("甲乙chapter丙", 70, (const char *[]) {"甲乙", "chapter", "丙"}, 3);
    expect_wrap("abcdefghij", 40, (const char *[]) {"abcd", "efgh", "ij"}, 3);
    // 一个标点能悬挂，但两个不行时，须把末字和整串一起挪到下一页。
    // If one mark fits but the whole suffix does not, move the last glyph with all of the marks.
    expect_wrap("甲乙丙丁。”", 40, (const char *[]) {"甲乙丙", "丁。”"}, 2);
    expect_wrap("甲乙丙丁。’”", 40, (const char *[]) {"甲乙丙", "丁。’”"}, 2);
    expect_wrap("甲乙丙丁。\"", 40, (const char *[]) {"甲乙丙", "丁。\""}, 2);
    expect_wrap("甲乙丙丁。” 戊", 49, (const char *[]) {"甲乙丙丁。”", "戊"}, 2);
    book_layout_set_right_slack(0);
    expect_wrap("甲乙丙丁。”", 50, (const char *[]) {"甲乙丙丁。”"}, 1);
    assert(fitted_target == 50);
    book_layout_set_vertical(true);
    expect_wrap("甲乙丁。”", 30, (const char *[]) {"甲乙", "丁。”"}, 2);
    book_layout_set_vertical(false);

    // 内联标签不提供额外断点，分页和前台绘制使用同一原文偏移。
    // Inline styling is not a word boundary; pagination and drawing use the same source offset.
    const char html[] = "<p>Read cha<span style='font-family:A'>pter</span></p>";
    html_font_map_t fonts = {.resolve = wrap_fixture_font};
    html_text_t chapter = {0};
    EpdRect rect = {0, 0, 80, 15};
    uint8_t fb = 0;
    assert(html_to_blocks_with_css_target(html, strlen(html), NULL, 0, &fonts, NULL, 0, NULL,
                                          &chapter) == ESP_OK && chapter.run_count > 0);
    test_slot_ready_mask |= 2u;
    test_slot_advance[1] = 1;
    book_layout_set_runs(chapter.runs, chapter.run_count);
    assert(book_layout_build_blocks(chapter.utf8, chapter.len, chapter.blocks, chapter.count, rect, 10));
    assert(book_layout_page_count() == 2 && book_layout_page_start_offset(1) == strlen("Read "));
    drawn[0] = 0;
    book_layout_draw_page(&fb, 1, rect, 10);
    assert(!strcmp(drawn, "chapter"));
    book_layout_free();
    book_layout_set_runs(NULL, 0);
    html_text_free(&chapter);
    puts("PASS: word boundaries, UTF-8 anchors, styled words, overlong fallback and grouped punctuation");
}

static void english_hyphenation(void) {
    assert(book_hyphen_en_breaks("brilliance", 10) & (UINT64_C(1) << 4));
    assert(book_hyphen_en_breaks("Table", 5) == (UINT64_C(1) << 2));
    assert(!book_hyphen_en_breaks("project", 7));
    assert(!book_hyphen_en_breaks("BRILLIANCE", 10));
    assert(!book_hyphen_en_breaks("brilli4nce", 10));
    expect_wrap("Read BRILLIANCE", 90, (const char *[]) {"Read", "BRILLIANC", "E"}, 3);
    expect_wrap("A project", 80, (const char *[]) {"A", "project"}, 2);
    expect_wrap("甲乙丙丁？”", 40, (const char *[]) {"甲乙丙", "丁？”"}, 2);

    const char text[] = "into brilliance";
    EpdRect rect = {0, 0, 90, 15};
    uint8_t fb = 0;
    book_layout_enable_selection(true);
    assert(book_layout_build(text, strlen(text), rect, 10));
    size_t split = strlen("into bril");
    assert(book_layout_page_count() == 2 && book_layout_page_start_offset(1) == split);
    drawn[0] = 0;
    book_layout_draw_page(&fb, 0, rect, 10);
    assert(!strcmp(drawn, "into bril-"));
    size_t count = 0;
    const book_layout_glyph_t *glyphs = book_layout_glyphs(0, &count);
    assert(glyphs && count == split && glyphs[count - 1].start == split - 1);
    assert(book_layout_page_for_offset(split) == 1);
    drawn[0] = 0;
    book_layout_draw_cursor_t cursor = {0};
    int result;
    do { result = book_layout_draw_slice(&fb, 1, rect, 10, &cursor); } while (result == 0);
    assert(result == 1 && !strcmp(drawn, "liance"));
    book_layout_adopt_page(1);
    glyphs = book_layout_glyphs(1, &count);
    assert(glyphs && count == strlen("liance") && glyphs[0].start == split);
    book_layout_free();
    book_layout_enable_selection(false);
    puts("PASS: English pattern breaks, physical hyphen width, original anchors and selection offsets");
}

static void uniform_book_styles(void) {
    const char *plain = "alpha\nbeta\ngamma";
    const char *spaced = " \r\n\t\n\xE3\x80\x80\r\nalpha\r\n\r\n \t\r\nbeta\n\xC2\xA0\n\ngamma\r\n \n";
    EpdRect rect = {20, 30, 100, 40};
    uint8_t fb = 0;
    book_layout_set_spacing(130, 25);
    book_layout_set_first_line_indent(0);
    book_layout_set_first_line_indent_adjust(0);
    book_layout_set_typography(0);
    book_layout_set_chapter_lead(0, 0);
    book_layout_set_chapter_lead_width(0);
    book_layout_set_images_visible(true);
    book_layout_set_book_styles(false);
    for (int vertical = 0; vertical < 2; ++vertical) {
        book_layout_set_vertical(vertical != 0);
        assert(book_layout_build(plain, strlen(plain), rect, 10));
        size_t pages = book_layout_page_count();
        char expected[128][512];
        size_t expected_count = 0;
        for (size_t page = 0; page < pages; ++page) {
            drawn[0] = 0;
            book_layout_draw_page(&fb, page, rect, 10);
            strcpy(expected[expected_count++], drawn);
        }
        assert(book_layout_build(spaced, strlen(spaced), rect, 10));
        assert(book_layout_page_count() == pages);
        assert(book_layout_page_start_offset(0) == (size_t)(strstr(spaced, "alpha") - spaced));
        for (size_t page = 0; page < pages; ++page) {
            drawn[0] = 0;
            book_layout_draw_page(&fb, page, rect, 10);
            assert(!strcmp(drawn, expected[page]));
            drawn[0] = 0;
            book_layout_draw_cursor_t cursor = {0};
            int result;
            do { result = book_layout_draw_slice(&fb, page, rect, 10, &cursor); } while (!result);
            assert(result == 1 && !strcmp(drawn, expected[page]));
        }
        book_layout_set_book_styles(true);
        assert(book_layout_build(spaced, strlen(spaced), rect, 10));
        assert(book_layout_page_count() > pages);
        book_layout_set_book_styles(false);
        // 空白章节仍有可绘制页；长段落的软折行不能被当作空白吞掉。
        // Blank chapters keep a drawable page; soft wrapping must never consume paragraph text.
        const char *empty = " \r\n\t\n　\n";
        assert(book_layout_build(empty, strlen(empty), rect, 10));
        assert(book_layout_page_count() == 1);
        drawn[0] = 0; book_layout_draw_page(&fb, 0, rect, 10); assert(!drawn[0]);
        const char *long_line = "alpha beta gamma delta epsilon zeta eta theta iota kappa";
        assert(book_layout_build(long_line, strlen(long_line), rect, 10));
        drawn[0] = 0;
        for (size_t page = 0; page < book_layout_page_count(); ++page)
            book_layout_draw_page(&fb, page, rect, 10);
        // 软折行可省略分隔空格或显示连字符，原文字母必须完整。
        // Wrapping may omit separators or add a visible hyphen, but must keep every source letter.
        const char *original = long_line;
        for (const char *out = drawn; *out; ++out) {
            if (*out == ' ' || *out == '-') continue;
            original += strspn(original, " ");
            assert(*out == *original++);
        }
        assert(!*original);
    }
    book_layout_set_vertical(false);
    const char *markup = "<h2>Title</h2><p style='text-align:right;margin-top:2em;margin-bottom:3em'>alpha</p>"
                         "<p>&#160;</p><p><a href='#tail'>beta</a></p><p id='tail'>gamma</p>";
    html_text_t chapter = {0};
    assert(html_to_blocks(markup, strlen(markup), &chapter) == ESP_OK);
    assert(chapter.count == 4 && chapter.blocks[1].align == 2);
    size_t original_len = chapter.len;
    blk_t original_block = chapter.blocks[1];
    rect = (EpdRect){20, 30, 300, 400};
    capture_lines = true; captured_count = 0; drawn[0] = 0;
    assert(book_layout_build_blocks(chapter.utf8, chapter.len, chapter.blocks, chapter.count, rect, 10));
    book_layout_set_links(chapter.links, chapter.link_count);
    book_layout_draw_page(&fb, 0, rect, 10);
    assert(captured_count == 4 && first_draw_px == 18 && last_draw_px == 10);
    assert(!strcmp(captured[0], "Title") && !strcmp(captured[1], "alpha") && !strcmp(captured[2], "beta"));
    assert(captured_y[2] - captured_y[1] == 16 && captured_y[3] - captured_y[2] == 16);
    assert(last_draw_x == rect.x && book_layout_link_at(0, rect.x + 5, captured_y[2] - 5) == 0);
    assert(chapter.len == original_len && !memcmp(&original_block, &chapter.blocks[1], sizeof(original_block)));
    book_layout_set_spacing(200, 100);
    assert(book_layout_build_blocks(chapter.utf8, chapter.len, chapter.blocks, chapter.count, rect, 10));
    captured_count = 0; drawn[0] = 0; book_layout_draw_page(&fb, 0, rect, 10);
    assert(captured_y[2] - captured_y[1] == 40 && captured_y[3] - captured_y[2] == 40);
    book_layout_set_spacing(130, 25);
    book_layout_free(); book_layout_set_links(NULL, 0); html_text_free(&chapter);
    // 统一模式保留手动换行、图片及原位置；独立的隐藏图片偏好仍有效。
    // Uniform mode retains explicit breaks, images and offsets; hiding images remains independent.
    const char *illustrated = "<p>alpha<br/>beta</p><p>　</p><img src='picture.png'/><p>gamma</p>";
    assert(html_to_blocks(illustrated, strlen(illustrated), &chapter) == ESP_OK);
    assert(chapter.image_count == 1 && chapter.blocks[0].line_break_after);
    for (size_t i = 0; i < chapter.count; ++i) if (chapter.blocks[i].image >= 0) {
        chapter.blocks[i].image_width = 60; chapter.blocks[i].image_height = 15;
    }
    book_layout_set_image_dims(fixture_image, &chapter);
    for (int vertical = 0; vertical < 2; ++vertical) for (int hidden = 0; hidden < 2; ++hidden) {
        book_layout_set_vertical(vertical != 0);
        book_layout_set_images_visible(!hidden);
        assert(book_layout_build_blocks(chapter.utf8, chapter.len, chapter.blocks, chapter.count, rect, 10));
        drawn[0] = 0; captured_count = 0;
        int images = 0;
        for (size_t page = 0; page < book_layout_page_count(); ++page) {
            images += book_layout_page_image_count(page);
            book_layout_draw_page(&fb, page, rect, 10);
        }
        assert(images == (hidden ? 0 : 1) && !strcmp(drawn, "alphabetagamma"));
        if (!vertical) assert(captured_y[1] - captured_y[0] == 13);
    }
    book_layout_free(); book_layout_set_image_dims(NULL, NULL); html_text_free(&chapter);
    // 关闭书内样式时忽略 CSS body background-image 注入的底图，但保留正文插图；状态查询与设置一致。
    // Turning book styles off skips CSS body background-image backdrops while keeping body illustrations.
    html_text_t bg_chapter = {0};
    const char *bg_css = "body.vol { background-image: url('../Images/vol.jpg'); }";
    const char *bg_html = "<body class='vol'><p>正文</p><img src='../Images/fig.png'/></body>";
    assert(html_to_blocks_with_css(bg_html, strlen(bg_html), bg_css, strlen(bg_css), &bg_chapter) == ESP_OK);
    assert(bg_chapter.count == 3 && bg_chapter.blocks[0].image == 0 && bg_chapter.blocks[0].css_background);
    assert(bg_chapter.blocks[2].image == 1 && !bg_chapter.blocks[2].css_background);
    for (size_t i = 0; i < bg_chapter.count; ++i) if (bg_chapter.blocks[i].image >= 0) {
        bg_chapter.blocks[i].image_width = 60; bg_chapter.blocks[i].image_height = 15;
    }
    book_layout_set_vertical(false);
    book_layout_set_images_visible(true);
    assert(book_layout_images_visible());
    book_layout_set_image_dims(fixture_image, &bg_chapter);
    book_layout_set_book_styles(true);
    assert(book_layout_book_styles());
    assert(book_layout_build_blocks(bg_chapter.utf8, bg_chapter.len, bg_chapter.blocks, bg_chapter.count, (EpdRect){20, 30, 120, 120}, 10));
    int img_index = -1;
    assert(book_layout_page_image_count(0) == 2 && book_layout_page_image_at(0, 0, &img_index, NULL, NULL, NULL) && img_index == 0);
    book_layout_set_book_styles(false);
    assert(!book_layout_book_styles());
    assert(book_layout_build_blocks(bg_chapter.utf8, bg_chapter.len, bg_chapter.blocks, bg_chapter.count, (EpdRect){20, 30, 120, 120}, 10));
    assert(book_layout_page_image_count(0) == 1 && book_layout_page_image_at(0, 0, &img_index, NULL, NULL, NULL) && img_index == 1);
    assert(book_layout_page_start_offset(0) == bg_chapter.blocks[1].offset);
    book_layout_free(); book_layout_set_image_dims(NULL, NULL); html_text_free(&bg_chapter);
    const char *backdrop_only = "<body class='vol'></body>";
    assert(html_to_blocks_with_css(backdrop_only, strlen(backdrop_only), bg_css, strlen(bg_css), &bg_chapter) == ESP_OK);
    assert(bg_chapter.count == 1 && bg_chapter.blocks[0].css_background);
    for (int vertical = 0; vertical < 2; ++vertical) {
        book_layout_set_vertical(vertical);
        for (int styles = 0; styles < 2; ++styles) {
            book_layout_set_book_styles(styles);
            assert(book_layout_build_blocks(bg_chapter.utf8, bg_chapter.len, bg_chapter.blocks,
                                            bg_chapter.count, rect, 10));
            assert(book_layout_page_count() == 1 && book_layout_page_image_count(0) == 0);
            assert(book_layout_page_image(0) == (styles ? 0 : -1));
            assert(book_layout_page_is_hidden_image(0) == !styles);
        }
    }
    book_layout_free(); html_text_free(&bg_chapter);
    // 翻页跳过的页可含底图相邻的空白，但不能跳过正文、可见图或无图的空白页。
    // Navigation may skip whitespace beside hidden art, but not prose, visible art, or text-only blank pages.
    const char *spacer_cases[] = {"<body class='vol'><p>　</p></body>",
        "<body class='vol'><p>　</p><p>正文</p></body>",
        "<body class='vol'><p>　</p><img src='figure.png'/><p>　</p></body>", "<p>　</p>"};
    book_layout_set_book_styles(false);
    for (int vertical = 0; vertical < 2; ++vertical) {
        book_layout_set_vertical(vertical);
        for (size_t i = 0; i < sizeof(spacer_cases) / sizeof(*spacer_cases); ++i) {
            assert(html_to_blocks_with_css(spacer_cases[i], strlen(spacer_cases[i]), bg_css,
                                           strlen(bg_css), &bg_chapter) == ESP_OK);
            assert(book_layout_build_blocks(bg_chapter.utf8, bg_chapter.len, bg_chapter.blocks,
                                            bg_chapter.count, rect, 10));
            assert(book_layout_page_is_hidden_image(0) == (i == 0));
            if (i == 0) assert(book_layout_page_count() == 1 && book_layout_page_image(0) == -1);
            book_layout_free(); html_text_free(&bg_chapter);
        }
    }
    book_layout_set_vertical(false); book_layout_set_images_visible(true);
    // 相同字体段在统一模式下回到阅读字体；重新开启无需重新解析原书。
    // The same font spans use the reader face in uniform mode; re-enabling needs no source reparse.
    const char *text = "alpha";
    blk_t block = {.len = 5, .image = -1, .align = 2, .run_count = 1};
    html_run_t run = {.len = 5, .slot = 1};
    test_slot_ready_mask |= 2u; test_slot_advance[1] = 10;
    size_t original_pages = 0;
    for (int original = 0; original < 2; ++original) {
        book_layout_set_book_styles(original != 0);
        book_layout_set_runs(&run, 1);
        // 排版前发布 run 表。/ Publish runs before measurement.
        assert(book_layout_build_blocks(text, 5, &block, 1, (EpdRect){20,30,60,13}, 10));
        if (!original) { original_pages = book_layout_page_count(); assert(original_pages == 1); }
        else assert(book_layout_page_count() > original_pages);
        book_layout_free();
    }
    book_layout_set_runs(NULL, 0);
    test_slot_advance[1] = 0; test_slot_ready_mask = 1u;
    capture_lines = false;
    book_layout_set_book_styles(true);
    book_layout_set_spacing(150, 50);
    book_layout_set_first_line_indent(2);
    drawn[0] = 0;
}

int main(void) {
    uniform_book_styles();
    session_layout_lifecycle();
    const char *size_text="甲乙丙丁戊己庚辛壬癸。天地玄黄宇宙洪荒。";
    for(int px=18;px<=90;++px){
        assert(book_layout_build(size_text,strlen(size_text),(EpdRect){12,180,660,900},px));
        assert(book_layout_page_count()>0&&book_layout_page_start_offset(0)==0);
        assert(book_layout_page_for_offset(strlen(size_text))<book_layout_page_count());
    }

    EpdRect r = {0, 0, 20, 30};
    const char text[] = "甲乙丙丁戊己庚辛壬癸";
    assert(book_layout_build(text, strlen(text), r, 10));
    assert(book_layout_page_count() == 3);
    assert(book_layout_page_start_offset(1) == 12);
    assert(book_layout_page_for_offset(11) == 0);
    assert(book_layout_page_for_offset(12) == 1);
    assert(book_layout_page_for_offset(999) == 2);
    uint8_t fb = 0;
    for (size_t i = 0; i < book_layout_page_count(); i++) {
        assert(book_layout_page_start_offset(i) % 3 == 0);
        book_layout_draw_page(&fb, i, r, 10);
    }
    assert(strcmp(drawn, text) == 0);
    const char mixed[] = "Wi甲iiW";
    assert(book_layout_build(mixed, strlen(mixed), r, 10));
    assert(book_layout_page_count() == 2);
    assert(book_layout_page_start_offset(1) == strlen("Wi甲"));
    drawn[0] = 0;
    book_layout_draw_page(&fb, 0, r, 10);
    book_layout_draw_page(&fb, 1, r, 10);
    assert(strcmp(drawn, mixed) == 0);
    assert(book_layout_build("", 0, r, 10));
    assert(book_layout_page_count() == 1);
    assert(book_layout_build(NULL, 0, r, 10));
    assert(!book_layout_build(NULL, 1, r, 10));
    assert(book_layout_page_count() == 0);
    assert(!book_layout_build("\xe7\x94", 2, r, 10));
    assert(!book_layout_build("x\0y", 3, r, 10));
    assert(!book_layout_build("x", 1, (EpdRect){0,0,5,30}, 10));
    assert(!book_layout_build("x", 1, (EpdRect){0,0,20,5}, 10));
    char* many = malloc(4097);
    memset(many, 'x', 4097);
    r = (EpdRect){0,0,10,15};
    assert(book_layout_build(many, 4096, r, 10));
    assert(book_layout_page_count() == 4096);
    assert(!book_layout_build(many, 4097, r, 10));
    assert(book_layout_page_count() == 0);
    free(many);
    assert(book_layout_build("a\r\n\r\nb", 6, (EpdRect){0,0,20,100}, 10));
    drawn[0] = 0;
    book_layout_draw_page(&fb, 0, (EpdRect){0,0,20,100}, 10);
    assert(strcmp(drawn, "ab") == 0);
    char long_line[1024];
    memset(long_line, 'z', sizeof(long_line));
    r = (EpdRect){0,0,10000,30};
    measured_codepoints = measure_calls = 0;
    assert(book_layout_build(long_line, sizeof(long_line), r, 10));
    printf("long-line build: %zu calls, %zu measured codepoints\n", measure_calls, measured_codepoints);
    fflush(stdout);
    assert(measured_codepoints <= sizeof(long_line) * 2);
    assert(book_layout_page_count() == 1);
    drawn[0] = 0;
    book_layout_draw_page(&fb, 0, r, 11);
    assert(drawn[0] == 0);
    book_layout_draw_page(&fb, 99, r, 10);
    assert(drawn[0] == 0);
    measured_codepoints = measure_calls = 0;
    book_layout_draw_page(&fb, 0, r, 10);
    assert(measured_codepoints <= sizeof(long_line) * 2);
    assert(strlen(drawn) == sizeof(long_line));
    assert(memcmp(drawn, long_line, sizeof(long_line)) == 0);
    assert(book_layout_page_start_offset(99) == sizeof(long_line));
    assert(!book_layout_build("\xed\xa0\x80", 3, r, 10));
    assert(!book_layout_build("\xf4\x90\x80\x80", 4, r, 10));
    assert(!book_layout_build("\xc0\xaf", 2, r, 10));
    book_layout_free();
    assert(book_layout_page_count() == 0);
    const char styled[] = "Title\nbody";
    blk_t blocks[] = {{.offset = 0, .len = 5, .heading = true, .image = -1},
                      {.offset = 6, .len = 4, .heading = false, .image = -1}};
    r = (EpdRect){0, 0, 100, 45};
    assert(book_layout_build_blocks(styled, strlen(styled), blocks, 2, r, 10));
    // 题头下 9px 段距落在页底时压缩到 8px，正文首行不再被推到下一页。
    // The 9 px gap under the heading squeezes to 8 px at the page bottom, so the body line
    // shares the page instead of starting a new one.
    assert(book_layout_page_count() == 1);
    drawn[0] = 0;
    book_layout_draw_page(&fb, 0, r, 10);
    assert(!strcmp(drawn, "Titlebody") && first_draw_px == 18 && last_draw_px == 10);
    r = (EpdRect){0, 0, 100, 30};
    assert(book_layout_build_blocks(styled, strlen(styled), blocks, 2, r, 10));
    assert(book_layout_page_count() == 2);
    assert(book_layout_page_start_offset(1) == 6);
    drawn[0] = 0;
    book_layout_draw_page(&fb, 0, r, 10);
    book_layout_draw_page(&fb, 1, r, 10);
    assert(!strcmp(drawn, "Titlebody") && first_draw_px == 18 && last_draw_px == 10);
    // 页底只要求字形放得下：行盒尾随行距悬出正文底，基线仍落在版心内。
    // At the page bottom only the glyph has to fit: the box's trailing leading hangs below the
    // body while the baseline stays inside it.
    r = (EpdRect){0, 0, 20, 25};
    assert(book_layout_build("abcdef", 6, r, 10));
    assert(book_layout_page_count() == 2 && book_layout_page_start_offset(1) == 4);
    drawn[0] = 0;
    book_layout_draw_page(&fb, 0, r, 10);
    assert(!strcmp(drawn, "abcd") && first_draw_y == 10 && last_draw_y == 25);
    const char chapters[] = "One\nalpha\nTwo\nbeta";
    blk_t chapter_blocks[] = {
        {.offset = 0, .len = 3, .heading = true, .chapter_start = true, .image = -1},
        {.offset = 4, .len = 5, .image = -1},
        {.offset = 10, .len = 3, .heading = true, .chapter_start = true, .image = -1},
        {.offset = 14, .len = 4, .image = -1},
    };
    EpdRect chapter_rect = {0, 0, 300, 120};
    assert(book_layout_build_blocks(chapters, strlen(chapters), chapter_blocks, 4, chapter_rect, 10));
    // PR9 不包含后来追加的块级 chapter_start 强制分页；这里验证其原始流式行为。
    // PR9 excludes the later block-level forced chapter break; verify its original flow.
    assert(book_layout_page_count() == 1 && book_layout_page_start_offset(0) == 0);
    assert(book_layout_page_for_offset(10) == 0 && book_layout_page_for_offset(14) == 0);
    drawn[0] = 0; book_layout_draw_page(&fb, 0, chapter_rect, 10);
    assert(!strcmp(drawn, "OnealphaTwobeta"));
    book_layout_set_chapter_lead(4, 30);
    assert(book_layout_build_blocks(chapters, strlen(chapters), chapter_blocks, 4, chapter_rect, 10));
    assert(book_layout_page_count() == 1 && book_layout_page_start_offset(0) == 4);
    book_layout_set_chapter_lead(0, 0);
    const char illustrated[] = "IMG\nAA\nIMG\nBB";
    blk_t illustrated_blocks[] = {
        {.offset = 0, .len = 3, .image = 0},
        {.offset = 4, .len = 2, .image = -1},
        {.offset = 7, .len = 3, .image = 1},
        {.offset = 11, .len = 2, .image = -1},
    };
    EpdRect illustrated_rect = {0, 0, 100, 60};
    assert(book_layout_build_blocks(illustrated, strlen(illustrated), illustrated_blocks, 4,
                                    illustrated_rect, 10));
    assert(book_layout_page_count() == 4);
    assert(book_layout_page_image(0) == 0 && book_layout_page_image(2) == 1);
    book_layout_set_images_visible(false);
    assert(book_layout_build_blocks(illustrated, strlen(illustrated), illustrated_blocks, 4,
                                    illustrated_rect, 10));
    assert(book_layout_page_count() == 1 && book_layout_page_start_offset(0) == 4);
    assert(book_layout_page_image(0) == -1);
    drawn[0] = 0;
    book_layout_draw_page(&fb, 0, illustrated_rect, 10);
    assert(!strcmp(drawn, "AABB"));
    assert(book_layout_build_blocks("IMG", 3, illustrated_blocks, 1, illustrated_rect, 10));
    assert(book_layout_page_count() == 1 && book_layout_page_image(0) == -1);
    assert(book_layout_page_is_hidden_image(0));
    book_layout_set_images_visible(true);
    // 真实 HTML 的换行、分页空白、全角及零宽占位不应在插图前后产生额外页面。
    // Real HTML line/page-break whitespace and fullwidth/zero-width spacers must not create image-adjacent pages.
    const char *image_html = "<p>甲</p><p>&#10;&#12;&nbsp;</p><p>　</p>"
        "<br/><img src='image.png'/><br/><p>　&#x200b;&#xfeff;</p><p id='after'>乙<br/>丙</p>";
    html_text_t parsed = {0};size_t image_anchor = 0;
    assert(html_to_blocks_with_css_anchor(image_html, strlen(image_html), NULL, 0,
                                          "after", &image_anchor, &parsed) == ESP_OK);
    assert(parsed.count == 6 && parsed.image_count == 1);
    size_t after_image = parsed.blocks[4].offset;
    assert(image_anchor == after_image);
    assert(book_layout_build_blocks(parsed.utf8, parsed.len, parsed.blocks, parsed.count,
                                    illustrated_rect, 10));
    assert(book_layout_page_count() == 3 && book_layout_page_image(1) == -1);
    assert(book_layout_page_start_offset(2) == after_image && book_layout_page_for_offset(image_anchor) == 2);
    drawn[0] = 0;
    for(size_t p=0;p<3;p++)book_layout_draw_page(&fb,p,illustrated_rect,10);
    assert(!strcmp(drawn,"甲乙丙"));
    book_layout_set_images_visible(false);
    assert(book_layout_build_blocks(parsed.utf8, parsed.len, parsed.blocks, parsed.count,
                                    illustrated_rect, 10));
    assert(book_layout_page_count() == 1 && book_layout_page_image(0) < 0);
    drawn[0]=0;book_layout_draw_page(&fb,0,illustrated_rect,10);assert(!strcmp(drawn,"甲乙丙"));
    book_layout_free();html_text_free(&parsed);
    const char *only_image = "<p>　&#x200b;</p><img src='image.png'/><p>　</p>";
    assert(html_to_blocks(only_image,strlen(only_image),&parsed)==ESP_OK);
    assert(book_layout_build_blocks(parsed.utf8,parsed.len,parsed.blocks,parsed.count,illustrated_rect,10));
    assert(book_layout_page_count()==1&&book_layout_page_image(0)==-1);
    book_layout_set_images_visible(true);
    assert(book_layout_build_blocks(parsed.utf8,parsed.len,parsed.blocks,parsed.count,illustrated_rect,10));
    assert(book_layout_page_count()==1&&book_layout_page_image(0)==-1);
    book_layout_free();html_text_free(&parsed);
    // 通栏：屏宽大于正文栏时插图按整屏缩放且不放大；关闭后仍退回正文栏。
    // Full bleed: on a panel wider than the column an illustration scales to the panel and is
    // never upscaled; turning it off falls back to the body column.
    html_text_t wide = {0};
    blk_t wide_block = {.offset = 0, .len = 3, .image = 0, .image_width = 240, .image_height = 100};
    wide.blocks = &wide_block; wide.count = 1;
    book_layout_set_image_dims(fixture_image, &wide);
    EpdRect column = {50, 0, 100, 200};
    int wide_image = -1, wide_y = -1, wide_w = 0, wide_h = 0;
    book_layout_set_image_bleed_width(0);
    assert(book_layout_build_blocks("IMG", 3, &wide_block, 1, column, 10));
    assert(book_layout_image_rect().x == 50 && book_layout_image_rect().width == 100);
    assert(book_layout_page_image_at(0, 0, &wide_image, &wide_y, &wide_w, &wide_h) && wide_image == 0);
    assert(wide_w == 100 && wide_h == 41);
    book_layout_set_image_bleed_width(200);
    assert(book_layout_build_blocks("IMG", 3, &wide_block, 1, column, 10));
    assert(book_layout_page_count() == 1);
    assert(book_layout_image_rect().x == 0 && book_layout_image_rect().width == 200);
    // 非对称边距：通栏图仍贴面板原点，不能按正文栏居中而整体偏移。
    // Asymmetric margins: a full-bleed image still anchors at the panel origin instead of
    // centering on the body column and shifting off-panel.
    EpdRect asymmetric = {48, 0, 120, 200};
    assert(book_layout_build_blocks("IMG", 3, &wide_block, 1, asymmetric, 10));
    assert(book_layout_image_rect().x == 0 && book_layout_image_rect().width == 200);
    assert(book_layout_build_blocks("IMG", 3, &wide_block, 1, column, 10));
    assert(book_layout_page_image_at(0, 0, &wide_image, &wide_y, &wide_w, &wide_h));
    assert(wide_w == 200 && wide_h == 83);
    book_layout_set_image_dims(probe_image, &image_probe_count);
    assert(book_layout_build_blocks("IMG", 3, &wide_block, 1, column, 10));
    assert(book_layout_page_image_at(0, 0, &wide_image, &wide_y, &wide_w, &wide_h));
    assert(wide_w == 80 && wide_h == 20);
    image_probe_count = 0;
    book_layout_set_image_bleed_width(0);
    book_layout_free();
    const char *text_spacer="<p>甲</p><p>　</p><p>乙</p>";
    assert(html_to_blocks(text_spacer,strlen(text_spacer),&parsed)==ESP_OK);
    assert(book_layout_build_blocks(parsed.utf8,parsed.len,parsed.blocks,parsed.count,(EpdRect){0,0,100,20},10));
    assert(book_layout_page_count()==3);
    book_layout_free();html_text_free(&parsed);
    r = (EpdRect){0, 0, 100, 100};
    for (unsigned em = 0; em <= 3; ++em) {
        book_layout_set_first_line_indent(em);
        assert(book_layout_build("甲乙\n丙丁", strlen("甲乙\n丙丁"), r, 10));
        drawn[0] = 0;
        book_layout_draw_page(&fb, 0, r, 10);
        assert(first_draw_x == (int)em * 10);
        // 原文的段首全角/半角空格不得额外叠加一个缩进档位。
        // Source leading spaces must not add another visual indent stop.
        const char *preindented = "　甲乙\n  丙丁";
        assert(book_layout_build(preindented, strlen(preindented), r, 10));
        drawn[0] = 0;
        book_layout_draw_page(&fb, 0, r, 10);
        assert(first_draw_x == (int)em * 10);
        assert(!strcmp(drawn, "甲乙丙丁"));
    }
    // 模拟字号 48、真实字宽 33 的字体；开引号留白不得额外增加半格。
    // Simulate a 48-high font with 33-wide glyphs; an opener's bearing must not add half an indent cell.
    r = (EpdRect){36, 0, 612, 180};
    test_cjk_advance = 33;
    for (unsigned em = 0; em <= 3; ++em) {
        for (int tracking = -15; tracking <= 15; ++tracking) {
            book_layout_set_first_line_indent(em);
            book_layout_set_typography(tracking);
            const char *cases[] = {"甲乙丙丁", "　甲乙丙丁", "\xef\xbb\xbf\xe2\x80\x8b甲乙丙丁",
                                    "　“甲乙丙丁”", "（甲乙丙丁）", "「甲乙丙丁」"};
            for (unsigned i = 0; i < sizeof(cases)/sizeof(cases[0]); ++i) {
                test_opener_bearing = i >= 3 ? 20 : 0;
                assert(book_layout_build(cases[i], strlen(cases[i]), r, 48));
                drawn[0] = 0;
                book_layout_draw_page(&fb, 0, r, 48);
                int shift = em ? test_opener_bearing : 0;
                int indent=(int)em*(33+tracking);if(shift>indent)shift=indent;
                assert(first_draw_x + shift == r.x + (int)em * (33 + tracking));
                assert(book_layout_page_start_offset(0) == 0);
            }
        }
    }
    book_layout_set_first_line_indent(2);book_layout_set_typography(0);
    test_cjk_advance=33;test_opener_bearing=12;
    for(int delta=-20;delta<=20;++delta){
        book_layout_set_first_line_indent_adjust(delta);
        const char *text="　“甲乙丙丁”";
        assert(book_layout_build(text,strlen(text),r,48));drawn[0]=0;book_layout_draw_page(&fb,0,r,48);
        assert(first_draw_x+12==r.x+66+delta&&book_layout_page_start_offset(0)==0);
    }
    book_layout_set_first_line_indent(0);book_layout_set_first_line_indent_adjust(20);
    assert(book_layout_build("甲乙",strlen("甲乙"),r,48));drawn[0]=0;book_layout_draw_page(&fb,0,r,48);assert(first_draw_x==r.x);
    book_layout_set_first_line_indent(1);test_cjk_advance=10;test_opener_bearing=0;book_layout_set_first_line_indent_adjust(-20);
    assert(book_layout_build("甲乙",strlen("甲乙"),r,10));drawn[0]=0;book_layout_draw_page(&fb,0,r,10);assert(first_draw_x==r.x);
    book_layout_set_first_line_indent_adjust(101); // Invalid values reset safely to zero.
    assert(book_layout_build("甲乙",strlen("甲乙"),r,10));drawn[0]=0;book_layout_draw_page(&fb,0,r,10);assert(first_draw_x==r.x+10);
    book_layout_set_first_line_indent(2);test_cjk_advance=33;
    for(int delta=-100;delta<=100;++delta){
        book_layout_set_first_line_indent_adjust(delta);
        assert(book_layout_build("甲乙",strlen("甲乙"),r,48));drawn[0]=0;book_layout_draw_page(&fb,0,r,48);
        int indent=66+delta;if(indent<0)indent=0;
        assert(first_draw_x==r.x+indent);
    }
    for(int align=0;align<=2;++align){
        blk_t isolated={.offset=0,.len=strlen("甲乙"),.heading=align==0,.align=(uint8_t)align,.image=-1};
        book_layout_set_first_line_indent(2);book_layout_set_first_line_indent_adjust(0);
        assert(book_layout_build_blocks("甲乙",isolated.len,&isolated,1,r,10));drawn[0]=0;book_layout_draw_page(&fb,0,r,10);int original_x=first_draw_x;
        book_layout_set_first_line_indent_adjust(20);
        assert(book_layout_build_blocks("甲乙",isolated.len,&isolated,1,r,10));drawn[0]=0;book_layout_draw_page(&fb,0,r,10);assert(first_draw_x==original_x);
    }
    book_layout_set_first_line_indent_adjust(0);
    test_cjk_advance = test_opener_bearing = 0;
    book_layout_set_typography(0);
    book_layout_set_first_line_indent(2);
    const char punct[] = "甲乙，丙";
    r = (EpdRect){0, 0, 20, 15};
    assert(book_layout_build(punct, strlen(punct), r, 10));
    assert(book_layout_page_count() == 3 && book_layout_page_start_offset(1) == 3);
    book_layout_set_first_line_indent(0);
    r = (EpdRect){0, 0, 40, 15};
    assert(book_layout_build("甲乙丙丁，戊", strlen("甲乙丙丁，戊"), r, 10));
    assert(book_layout_page_start_offset(1) == 9);
    book_layout_set_first_line_indent(2);
    const char opener[] = "甲（乙丙";
    r.width = 20;
    assert(book_layout_build(opener, strlen(opener), r, 10));
    assert(book_layout_page_count() == 3 && book_layout_page_start_offset(1) == 3);
    const char aligned[] = "甲乙";
    blk_t aligned_block = {.offset = 0, .len = strlen(aligned), .image = -1,
                           .align = 1, .indent_percent = 100};
    r = (EpdRect){10, 0, 100, 30};
    assert(book_layout_build_blocks(aligned, strlen(aligned), &aligned_block, 1, r, 10));
    drawn[0] = 0;
    book_layout_draw_page(&fb, 0, r, 10);
    assert(first_draw_x == 50 && last_draw_x == 50);
    // 使用真实解析块验证两行题头的绘制坐标，而非仅检查 CSS 标记。
    // Verify both heading lines' drawing coordinates using parsed blocks, not just CSS metadata.
    const char split_html[] = "<h2 style='text-align:center;margin-bottom:1.8em'>"
                              "<span>第一章</span><br/>山边小村</h2>";
    html_text_t split_title = {0};
    assert(html_to_blocks(split_html, strlen(split_html), &split_title) == ESP_OK);
    r = (EpdRect){10, 0, 300, 84};
    assert(book_layout_build_blocks(split_title.utf8, split_title.len, split_title.blocks,
                                    split_title.count, r, 20));
    assert(book_layout_page_count() == 1);
    drawn[0] = 0;
    book_layout_draw_page(&fb, 0, r, 20);
    assert(!strcmp(drawn, "第一章山边小村"));
    assert(first_draw_px == 28 && last_draw_px == 28);
    assert(first_draw_x == 118 && last_draw_x == 104);
    assert(first_draw_y == 28 && last_draw_y == 70);
    book_layout_free();
    html_text_free(&split_title);
    // 真正分段仍保留段后距；段内 br 仅占一行，两者不能混为一谈。
    // Paragraph boundaries retain their gaps; an in-paragraph br advances just one line.
    const char paragraph_html[] = "<p style='margin-bottom:1em'>甲<br/>乙</p><p>丙</p>";
    assert(html_to_blocks(paragraph_html, strlen(paragraph_html), &split_title) == ESP_OK);
    r = (EpdRect){10, 0, 300, 200};
    assert(book_layout_build_blocks(split_title.utf8, split_title.len, split_title.blocks,
                                    split_title.count, r, 20));
    drawn[0] = 0; capture_lines = true; captured_count = 0;
    book_layout_draw_page(&fb, 0, r, 20);
    capture_lines = false;
    assert(captured_count == 3 && captured_y[0] == 20 && captured_y[1] == 50 && captured_y[2] == 115);
    book_layout_free(); html_text_free(&split_title);
    const char separate_html[] = "<h2 style='margin-bottom:1.8em'>第一章</h2><h2>山边小村</h2>";
    assert(html_to_blocks(separate_html, strlen(separate_html), &split_title) == ESP_OK);
    assert(book_layout_build_blocks(split_title.utf8, split_title.len, split_title.blocks,
                                    split_title.count, r, 20));
    drawn[0] = 0;
    book_layout_draw_page(&fb, 0, r, 20);
    assert(last_draw_y - first_draw_y == 106);
    book_layout_free(); html_text_free(&split_title);
    r = (EpdRect){0, 0, 100, 45};
    book_layout_set_chapter_lead(6, 20);
    assert(book_layout_build_blocks(styled, strlen(styled), blocks, 2, r, 10));
    assert(book_layout_page_count() == 1);
    assert(book_layout_page_start_offset(0) == 6);
    drawn[0] = 0;
    book_layout_draw_page(&fb, 0, r, 10);
    assert(!strcmp(drawn, "body"));
    book_layout_set_chapter_lead(0, 0);
    r.width = 20;
    assert(book_layout_build_blocks(styled, strlen(styled), blocks, 2, r, 10));
    // 页底按字形高度装箱：18px 题头行在 45px 高的栏里也能两行一页，正文从题头末页接上。
    // The page bottom packs by glyph height: two 18 px heading lines fit a 45 px column, and the
    // body starts on the page where the heading ends.
    assert(book_layout_page_count() == 4);
    assert(book_layout_page_start_offset(3) == 8);
    assert(book_layout_page_for_offset(6) == 2);
    drawn[0] = 0;
    for (size_t i = 0; i < book_layout_page_count(); ++i) book_layout_draw_page(&fb, i, r, 10);
    assert(!strcmp(drawn, "Titlebody"));
    assert(!book_layout_build_blocks(styled, strlen(styled), blocks, 2, (EpdRect){0,0,100,20}, 10));
    blocks[1].offset = 5;
    assert(!book_layout_build_blocks(styled, strlen(styled), blocks, 2, r, 10));
    assert(book_layout_page_count() == 0);
    blocks[1].offset = 6;
    blocks[1].len = SIZE_MAX;
    assert(!book_layout_build_blocks(styled, strlen(styled), blocks, 2, r, 10));
    assert(!book_layout_build_blocks(styled, strlen(styled), NULL, 2, r, 10));
    blk_t split_utf8[] = {{.offset = 0, .len = 1, .heading = true, .image = -1},
                          {.offset = 2, .len = 2, .heading = false, .image = -1}};
    assert(!book_layout_build_blocks("甲\nx", 5, split_utf8, 2, r, 10));
    assert(book_layout_build("body", 4, r, 10));
    drawn[0] = 0;
    book_layout_draw_page(&fb, 0, r, 10);
    assert(first_draw_px == 10);
    book_layout_set_typography(0);
    r = (EpdRect){0, 0, 35, 100};
    assert(book_layout_build("abcd", 4, r, 10));
    drawn[0] = 0;
    book_layout_draw_page(&fb, 0, r, 10);
    assert(!strcmp(drawn, "abcd") && first_draw_x == 20 && last_draw_x == 0);
    book_layout_set_first_line_indent(0);
    book_layout_set_typography(2);
    r = (EpdRect){0, 0, 25, 15};
    assert(book_layout_build("abcd", 4, r, 10));
    assert(book_layout_page_count() == 2 && book_layout_page_start_offset(1) == 2);
    drawn[0] = 0; last_tracking_px = 0;
    book_layout_draw_page(&fb, 0, r, 10);
    assert(!strcmp(drawn, "ab") && last_tracking_px == 2);
    book_layout_set_typography(-2);
    r.width = 28;
    assert(book_layout_build("abcd", 4, r, 10));
    assert(book_layout_page_count() == 2 && book_layout_page_start_offset(1) == 3);
    drawn[0] = 0; last_tracking_px = 0;
    book_layout_draw_page(&fb, 0, r, 10);
    assert(!strcmp(drawn, "abc") && last_tracking_px == -2);
    book_layout_set_typography(0);
    book_layout_set_first_line_indent(2);
    r = (EpdRect){10, 20, 400, 120};
    assert(book_layout_build("甲乙丙丁", strlen("甲乙丙丁"), r, 40));
    book_layout_set_reading_line(0);
    test_guide_segments = 0;
    book_layout_draw_page(&fb, 0, r, 40);
    assert(test_guide_segments == 0);
    book_layout_set_reading_line(1);
    book_layout_draw_page(&fb, 0, r, 40);
    int dashed_segments = test_guide_segments;
    assert(dashed_segments > 1);
    assert(test_guide_first_y == 70 && test_guide_height == 2 && test_guide_gray == 0x30);
    assert(test_guide_rects[0].width == 15 && test_guide_rects[1].x - test_guide_first_x == 24);
    book_layout_set_reading_line_offset(-8);
    test_guide_segments = 0;
    book_layout_draw_page(&fb, 0, r, 40);
    assert(test_guide_first_y == 62);
    book_layout_set_reading_line_offset(8);
    test_guide_segments = 0;
    book_layout_draw_page(&fb, 0, r, 40);
    assert(test_guide_first_y == 78);
    book_layout_set_reading_line_offset(0);
    book_layout_set_reading_line(2);
    test_guide_segments = 0;
    book_layout_draw_page(&fb, 0, r, 40);
    assert(test_guide_segments > dashed_segments);
    assert(test_guide_first_y == 70 && test_guide_height == 2 && test_guide_gray == 0x30);
    assert(test_guide_rects[0].width == 2 && test_guide_rects[1].x - test_guide_first_x == 13);
    book_layout_set_spacing(110, 50);
    assert(book_layout_build("甲乙丙丁", strlen("甲乙丙丁"), r, 40));
    test_guide_segments = 0;
    book_layout_draw_page(&fb, 0, r, 40);
    assert(test_guide_first_y == 62);
    book_layout_set_spacing(200, 50);
    assert(book_layout_build("甲乙丙丁", strlen("甲乙丙丁"), r, 40));
    test_guide_segments = 0;
    book_layout_draw_page(&fb, 0, r, 40);
    assert(test_guide_first_y == 80);
    book_layout_set_spacing(150, 50);
    book_layout_set_reading_line(0);
    // 竖排的阅读线走在列的右侧，不再压着字：把整页逆时针转 90° 来读这一列，横排的「字下」正是这里。
    // 原先画在列中线上（字格左缘 + 半个字宽），等于穿字而过。
    // In vertical setting the guide runs down the column's right side instead of through the glyphs:
    // turning the page 90° counter-clockwise puts the horizontal "under the glyphs" here. It used to
    // sit on the column's centre line, half a glyph width into the cell.
    book_layout_set_vertical(true);
    book_layout_set_reading_line(1);
    book_layout_set_first_line_indent(2);
    r = (EpdRect){10, 20, 400, 120};
    assert(book_layout_build("甲乙丙丁", strlen("甲乙丙丁"), r, 40));
    test_guide_segments = 0; test_guide_first_x = -1; vertical_draws = 0;
    book_layout_draw_page(&fb, 0, r, 40);
    assert(test_guide_segments > 1 && vertical_draws > 0);
    assert(test_guide_first_x >= first_vertical_x + 40 && test_guide_height > 2);
    // 与横排对称：虚线从整页上边起算、走整页高度，所以第一段落在页顶，段距正好一个周期，
    // 与列首缩进无关——原先每列从自己的字首起算，缩进一变相位就变，看着疏密不一。
    // Symmetric with the horizontal rule: the dashes count from the page's top edge and span its
    // height, so the first segment sits at the page top and the next is exactly one period later,
    // whatever the column's indent. Counting from each column's own start shifted the phase with it.
    assert(test_guide_first_y == r.y && test_guide_second_y - test_guide_first_y == 24 && test_guide_height == 15);
    assert(test_guide_last_y < r.y + r.height);
    book_layout_set_first_line_indent(0);
    // 上下位置滑杆在竖排里横着移动阅读线；调到最里也必须留在字格右边，不许压字。
    // The offset slider moves the guide sideways in vertical setting; even at its innermost it must
    // stay right of the glyph cell instead of biting into the text.
    book_layout_set_reading_line_offset(-8);
    test_guide_segments = 0; test_guide_first_x = -1;
    book_layout_draw_page(&fb, 0, r, 40);
    assert(test_guide_segments > 0 && test_guide_first_x >= first_vertical_x + 41);
    book_layout_set_reading_line_offset(0);
    book_layout_set_reading_line(0);
    book_layout_set_vertical(false);
    // Text-follow uses actual font pens, including its justification fallback, rather than requested width.
    r=(EpdRect){10,20,400,120};
    book_layout_set_first_line_indent(2);
    book_layout_set_reading_line(3);
    book_layout_set_reading_line_follow_text(false);
    assert(book_layout_build("甲乙丙丁",strlen("甲乙丙丁"),r,40));
    drawn[0]=0;test_guide_segments=0;book_layout_draw_page(&fb,0,r,40);
    assert(test_guide_segments==1 && test_guide_rects[0].x==10 && test_guide_rects[0].width==400);
    book_layout_set_reading_line_follow_text(true);
    for(unsigned style=1;style<=3;++style){
        book_layout_set_reading_line(style);
        drawn[0]=0;test_guide_segments=0;book_layout_draw_page(&fb,0,r,40);
        assert(test_guide_segments>0 && first_draw_x==90);
        for(int i=0;i<test_guide_segments;++i)assert(test_guide_rects[i].x>=90 && test_guide_rects[i].x+test_guide_rects[i].width<=250);
        if(style==3)assert(test_guide_segments==1 && test_guide_rects[0].x==90 && test_guide_rects[0].width==160);
    }
    book_layout_set_reading_line(3);book_layout_set_first_line_indent(0);
    // Center/end alignment and whitespace-only lines keep empty margins unruled.
    const char aligned_text[]="甲乙";
    blk_t guide_block={.offset=0,.len=strlen(aligned_text),.image=-1};
    for(unsigned align=0;align<3;++align){
        guide_block.align=align;
        assert(book_layout_build_blocks(aligned_text,strlen(aligned_text),&guide_block,1,r,40));
        drawn[0]=0;test_guide_segments=0;book_layout_draw_page(&fb,0,r,40);
        int expected=r.x+(align==1?160:align==2?320:0);
        assert(test_guide_segments==1 && test_guide_rects[0].x==expected && test_guide_rects[0].width==80);
    }
    assert(book_layout_build("  \n甲乙  \n\n",strlen("  \n甲乙  \n\n"),r,20));
    drawn[0]=0;test_guide_segments=0;book_layout_draw_page(&fb,0,r,20);
    assert(test_guide_segments==1 && test_guide_rects[0].width==40);
    // The host fitted font deliberately declines justification; the line still stops at the real last glyph.
    r.width=95;
    assert(book_layout_build("abcdefghi",9,r,20));
    drawn[0]=0;test_guide_segments=0;book_layout_draw_page(&fb,0,r,20);
    assert(test_guide_segments>=2 && test_guide_rects[0].width==80);
    for(int i=0;i<test_guide_segments;++i)assert(test_guide_rects[i].y+test_guide_rects[i].height<=r.y+r.height);
    // Sliced prefetch and full rendering must produce the same guide rectangles.
    EpdRect synchronous[4096];int expected_count=test_guide_segments;
    memcpy(synchronous,test_guide_rects,(size_t)expected_count*sizeof(*synchronous));
    book_layout_draw_cursor_t guide_cursor={0};test_guide_segments=0;drawn[0]=0;
    while(book_layout_draw_slice(&fb,0,r,20,&guide_cursor)==0){}
    assert(!guide_cursor.failed && test_guide_segments==expected_count && !memcmp(synchronous,test_guide_rects,(size_t)expected_count*sizeof(*synchronous)));
    book_layout_set_vertical(true);book_layout_set_first_line_indent(2);
    r=(EpdRect){10,20,160,400};
    assert(book_layout_build("甲乙丙丁",strlen("甲乙丙丁"),r,40));
    drawn[0]=0;test_guide_segments=0;book_layout_draw_page(&fb,0,r,40);
    assert(test_guide_segments==1 && test_guide_rects[0].y==100 && test_guide_rects[0].height==160 && test_guide_rects[0].width==2);
    assert(test_guide_rects[0].x>=last_vertical_x+40);
    book_layout_set_reading_line_follow_text(false);test_guide_segments=0;drawn[0]=0;
    book_layout_draw_page(&fb,0,r,40);
    assert(test_guide_segments==1 && test_guide_rects[0].y==r.y && test_guide_rects[0].height==r.height);
    book_layout_set_reading_line_follow_text(true);book_layout_set_reading_line(0);
    test_guide_segments=0;drawn[0]=0;book_layout_draw_page(&fb,0,r,40);assert(!test_guide_segments);
    book_layout_set_reading_line_follow_text(false);book_layout_set_vertical(false);
    puts("PASS: solid/full/text-follow guides, indent/alignment/blank/short rows, actual font pens, prefetch and vertical spans");
    // 右标点可在安全留白内悬挂，下一页必须仍从正文开始。/ Hang a closer safely without starting the next page with punctuation.
    book_layout_set_first_line_indent(0);
    r = (EpdRect){40, 0, 40, 15};
    const char hanging[] = "甲乙丙丁，戊己庚辛";
    assert(book_layout_build(hanging, strlen(hanging), r, 10));
    assert(book_layout_page_start_offset(1) == strlen("甲乙丙丁，"));
    drawn[0] = 0; fitted_target = 0;
    book_layout_draw_page(&fb, 0, r, 10);
    assert(!strcmp(drawn, "甲乙丙丁，") && fitted_target == 43);
    // 右留白为 0 时标点不得越出正文右缘；发布真实右边距后才允许悬挂。
    // With zero right slack a closer may not cross the body edge; the published right margin
    // allows it. Asymmetric margins no longer borrow the left inset for this.
    book_layout_set_right_slack(0);
    assert(book_layout_build(hanging, strlen(hanging), r, 10));
    drawn[0] = 0; fitted_target = 0;
    book_layout_draw_page(&fb, 0, r, 10);
    assert(fitted_target == 40);
    book_layout_set_right_slack(40);
    assert(book_layout_build(hanging, strlen(hanging), r, 10));
    drawn[0] = 0; fitted_target = 0;
    book_layout_draw_page(&fb, 0, r, 10);
    assert(fitted_target == 43);
    book_layout_set_right_slack(-1);
    // 居中块的首行不应带入普通段落缩进。/ A centered block must not inherit first-line body indent.
    blk_t centered = {.offset = 0, .len = strlen("甲乙丙丁戊己"), .align = 1, .indent_percent = 200, .image = -1};
    r = (EpdRect){40, 0, 30, 15};
    assert(book_layout_build_blocks("甲乙丙丁戊己", centered.len, &centered, 1, r, 10));
    drawn[0] = 0;
    book_layout_draw_page(&fb, 0, r, 10);
    int first_center_x = first_draw_x;
    drawn[0] = 0;
    book_layout_draw_page(&fb, 1, r, 10);
    assert(first_center_x == first_draw_x);
    const char *punct_cases[]={"甲乙丙丁：“戊己”庚辛", "甲乙丙丁……戊己庚辛", "甲乙丙丁——戊己庚辛", "甲乙丙丁”，戊己庚辛", "甲乙丙丁：‘戊己’庚辛"};
    book_layout_set_first_line_indent(0);
    for(unsigned c=0;c<5;++c)for(int w=20;w<=80;w+=10)for(int tracking=-4;tracking<=4;tracking+=2){
        EpdRect box={40,0,w,30};
        book_layout_set_typography(tracking);capture_lines=true;captured_count=0;drawn[0]=0;vertical_draws=0;
        assert(book_layout_build(punct_cases[c],strlen(punct_cases[c]),box,10));
        for(size_t page=0;page<book_layout_page_count();++page)book_layout_draw_page(&fb,page,box,10);
        assert(!strcmp(drawn,punct_cases[c]));
        capture_lines=false;
    }
    html_text_t composed={0};
    const char *html="<p>甲乙丙丁</p><img src='small.png'/><p>戊己庚辛</p>";
    assert(html_to_blocks(html,strlen(html),&composed)==ESP_OK);
    for(size_t i=0;i<composed.count;++i)if(composed.blocks[i].image>=0){composed.blocks[i].image_width=60;composed.blocks[i].image_height=15;}
    EpdRect mixed_box={40,20,100,100};
    book_layout_set_image_dims(fixture_image,&composed);
    book_layout_set_typography(0);book_layout_set_spacing(150,25);book_layout_set_chapter_lead(0,0);
    assert(book_layout_build_blocks(composed.utf8,composed.len,composed.blocks,composed.count,mixed_box,10));
    assert(book_layout_page_count()==1&&book_layout_page_image(0)==-1&&book_layout_page_image_count(0)==1);
    int image_y,image_w,image_h;
    assert(book_layout_page_image_at(0,0,NULL,&image_y,&image_w,&image_h));
    assert(image_w==60&&image_h==15&&image_y>0&&image_y+image_h<mixed_box.height);
    drawn[0]=0;book_layout_draw_page(&fb,0,mixed_box,10);assert(!strcmp(drawn,"甲乙丙丁戊己庚辛"));
    book_layout_set_images_visible(false);
    assert(book_layout_build_blocks(composed.utf8,composed.len,composed.blocks,composed.count,mixed_box,10));
    assert(book_layout_page_count()==1&&book_layout_page_image(0)==-1&&!book_layout_page_image_count(0));
    book_layout_set_images_visible(true);html_text_free(&composed);

    // 按 run 换字体：槽 4 的每个字更宽。量宽没跟着 run 走的话，三个字仍然挤在一行里。
    // Per-run faces: slot 4 is wider per glyph. If measuring ignored the runs, all three
    // glyphs would still fit on one line.
    {
        const char* runs_text = "甲甲乙";
        blk_t run_block = {.offset = 0, .len = 9, .image = -1, .run_first = 0, .run_count = 2};
        html_run_t run_spans[] = {{.offset = 0, .len = 3, .slot = 1},
                                  {.offset = 3, .len = 6, .slot = 4}};
        EpdRect run_box = {40, 0, 80, 60};
        const int old_cjk = test_cjk_advance;
        test_cjk_advance = 10;
        test_slot_ready_mask = 1u | (1u << 1) | (1u << 4);
        // 槽 4 单字 75px：一行 80px 只放得下一个，槽 1 的 10px 三个都放得下。
        // Slot 4 is 75 px per glyph: only one fits an 80 px line, whereas all three 10 px
        // glyphs of slot 1 fit easily.
        test_slot_advance[4] = 65;
        book_layout_set_spacing(150, 0);
        book_layout_set_chapter_lead(0, 0);
        book_layout_set_first_line_indent(0);
        book_layout_set_typography(0);
        book_layout_set_runs(NULL, 0);
        capture_lines = true; captured_count = 0;
        assert(book_layout_build_blocks(runs_text, 9, &run_block, 1, run_box, 10));
        for (size_t page = 0; page < book_layout_page_count(); ++page)
            book_layout_draw_page(&fb, page, run_box, 10);
        assert(captured_count == 1 && !strcmp(captured[0], "甲甲乙"));
        captured_count = 0;
        book_layout_set_runs(run_spans, 2);
        assert(book_layout_build_blocks(runs_text, 9, &run_block, 1, run_box, 10));
        for (size_t page = 0; page < book_layout_page_count(); ++page)
            book_layout_draw_page(&fb, page, run_box, 10);
        assert(captured_count == 3 && !strcmp(captured[0], "甲") &&
               !strcmp(captured[1], "甲") && !strcmp(captured[2], "乙"));
        capture_lines = false;
        book_layout_set_runs(NULL, 0);
        test_slot_ready_mask = 1u;
        test_slot_advance[4] = 0;
        test_cjk_advance = old_cjk;
    }

    // 多图同页、比例缩小与未知尺寸回退，正文前后不遗漏。
    // Cover multiple images, aspect-fit and unknown-size fallback without losing adjacent prose.
    const char *multi = "<p>甲</p><img src='a.png'/><img src='b.png'/><p>乙</p>";
    assert(html_to_blocks(multi, strlen(multi), &composed) == ESP_OK);
    for (size_t i=0;i<composed.count;++i) if (composed.blocks[i].image>=0) {
        composed.blocks[i].image_width=60; composed.blocks[i].image_height=15;
    }
    uint32_t before_generation=book_layout_generation();
    assert(book_layout_build_blocks(composed.utf8,composed.len,composed.blocks,composed.count,mixed_box,10));
    assert(book_layout_generation()!=before_generation);
    assert(book_layout_page_count()==1 && book_layout_page_image_count(0)==2 && book_layout_page_image(0)==-1);
    int index,y,w,h,first_y;
    assert(book_layout_page_image_at(0,0,&index,&first_y,&w,&h)&&index==0&&w==60&&h==15);
    assert(book_layout_page_image_at(0,1,&index,&y,&w,&h)&&index==1&&y==first_y+20);
    assert(!book_layout_page_image_at(0,-1,NULL,NULL,NULL,NULL));
    assert(!book_layout_page_image_at(0,2,NULL,NULL,NULL,NULL)&&book_layout_page_image_count(99)==0);
    drawn[0]=0;book_layout_draw_page(&fb,0,mixed_box,10);assert(!strcmp(drawn,"甲乙"));
    // 剩余高度不足时整张图移到下一页。/ Move a whole image when remaining height is insufficient.
    EpdRect short_box={40,20,100,45};
    assert(book_layout_build_blocks(composed.utf8,composed.len,composed.blocks,composed.count,short_box,10));
    assert(book_layout_page_count()==2&&book_layout_page_image_count(0)==1&&book_layout_page_image_count(1)==1);
    assert(book_layout_page_start_offset(1)==composed.blocks[2].offset);
    assert(book_layout_page_image_at(1,0,&index,&y,&w,&h)&&index==1&&y==0);
    drawn[0]=0;for(size_t i=0;i<2;++i)book_layout_draw_page(&fb,i,short_box,10);assert(!strcmp(drawn,"甲乙"));
    book_layout_set_images_visible(false);
    assert(book_layout_build_blocks(composed.utf8,composed.len,composed.blocks,composed.count,mixed_box,10));
    assert(book_layout_page_count()==1&&book_layout_page_image_count(0)==0);
    drawn[0]=0;book_layout_draw_page(&fb,0,mixed_box,10);assert(!strcmp(drawn,"甲乙"));
    book_layout_set_images_visible(true);
    composed.blocks[3].chapter_start=true;
    assert(book_layout_build_blocks(composed.utf8,composed.len,composed.blocks,composed.count,mixed_box,10));
    assert(book_layout_page_count()==1);
    html_text_free(&composed);
    const char *large="<img src='big.png'/>";
    assert(html_to_blocks(large,strlen(large),&composed)==ESP_OK);
    composed.blocks[0].image_width=1000;composed.blocks[0].image_height=2000;
    assert(book_layout_build_blocks(composed.utf8,composed.len,composed.blocks,composed.count,mixed_box,10));
    assert(book_layout_page_image_at(0,0,&index,&y,&w,&h)&&w==50&&h==100&&y==0);
    assert(book_layout_page_image(0)==0);
    composed.blocks[0].image_width=composed.blocks[0].image_height=0;
    assert(book_layout_build_blocks(composed.utf8,composed.len,composed.blocks,composed.count,mixed_box,10));
    assert(book_layout_page_image_count(0)==0&&book_layout_page_image(0)==0);
    book_layout_set_image_dims(probe_image,&image_probe_count);
    assert(book_layout_build_blocks(composed.utf8,composed.len,composed.blocks,composed.count,mixed_box,10));
    assert(image_probe_count==1&&book_layout_page_image_at(0,0,&index,&y,&w,&h)&&w==80&&h==20);
    book_layout_set_image_dims(fixture_image,&composed);html_text_free(&composed);
    char many_images[2000]="<p>甲</p>";
    for(int i=0;i<40;++i)strcat(many_images,"<img src='small.png'/>");
    strcat(many_images,"<p>乙</p>");
    assert(html_to_blocks(many_images,strlen(many_images),&composed)==ESP_OK);
    for(size_t i=0;i<composed.count;++i)if(composed.blocks[i].image>=0){composed.blocks[i].image_width=10;composed.blocks[i].image_height=1;}
    EpdRect many_box={0,0,100,400};
    assert(book_layout_build_blocks(composed.utf8,composed.len,composed.blocks,composed.count,many_box,10));
    assert(book_layout_page_count()==1&&book_layout_page_image_count(0)==40);
    assert(book_layout_page_image_at(0,39,&index,&y,&w,&h)&&index==39);
    // 每一处分配失败后布局清空，可以安全重建。/ Allocation failures clear ownership and permit a clean rebuild.
    for(int fail=0;fail<6;++fail){
        test_heap_fail_after=fail;
        assert(!book_layout_build_blocks(composed.utf8,composed.len,composed.blocks,composed.count,many_box,10));
        assert(!book_layout_page_count()&&!book_layout_page_image_count(0));
    }
    test_heap_fail_after=-1;
    assert(book_layout_build_blocks(composed.utf8,composed.len,composed.blocks,composed.count,many_box,10));
    drawn[0]=0;book_layout_draw_page(&fb,0,many_box,10);assert(!strcmp(drawn,"甲乙"));
    html_text_free(&composed);
    // 竖排：列自上而下、列序自右向左；句号抬到字格右上角、拉丁转 90°；插图独占一页。
    // Vertical setting: columns run downward ordered right to left; the period lifts to the
    // top-right of its cell, Latin turns 90°, and an illustration owns its page.
    book_layout_set_first_line_indent(0);
    book_layout_set_first_line_indent_adjust(0);
    book_layout_set_spacing(150, 50);
    book_layout_set_typography(0);
    book_layout_set_reading_line(0);
    book_layout_set_images_visible(true);
    book_layout_set_chapter_lead(0, 0);
    const char *vertical_text = "甲乙丙丁戊己庚辛";
    EpdRect column_box = {0, 0, 100, 40};
    book_layout_set_vertical(true);
    assert(book_layout_build(vertical_text, strlen(vertical_text), column_box, 10));
    assert(book_layout_page_count() == 1);
    drawn[0] = 0;
    vertical_draws = 0;
    book_layout_draw_page(&fb, 0, column_box, 10);
    // 列高 40、字高 10 → 每列 4 字；列距 15 → 右起第一列字身框 x=87，第二列退到 72。
    // 一整列交给字体引擎一次，正立/抬角/旋转由引擎按竖排规则决定。
    // A 40 px column holds four 10 px glyphs; at a 15 px pitch the first em box sits at x=87 and
    // the second column steps back to 72. Each column goes to the font engine in one call, which
    // decides per glyph whether it stands upright, lifts into the corner or turns 90°.
    assert(!strcmp(drawn, "甲乙丙丁戊己庚辛"));
    assert(vertical_draws == 2);
    assert(first_vertical_x == 87 && last_vertical_x == 72);
    assert(first_vertical_y == 0 && last_vertical_y == 0);
    const char *mark = "甲。";
    assert(book_layout_build(mark, strlen(mark), column_box, 10));
    drawn[0] = 0;
    vertical_draws = 0;
    book_layout_draw_page(&fb, 0, column_box, 10);
    assert(!strcmp(drawn, "甲。") && vertical_draws == 1);
    const char *latin = "AB";
    assert(book_layout_build(latin, strlen(latin), column_box, 10));
    drawn[0] = 0;
    vertical_draws = 0;
    rotated_draws = 0;
    book_layout_draw_page(&fb, 0, column_box, 10);
    // 拉丁整串走同一列调用，引擎内部逐字转 90°；排版这一层不再逐字分派。
    // The Latin run takes the same single column call and the engine turns each glyph 90°
    // inside it; layout no longer dispatches glyph by glyph.
    assert(!strcmp(drawn, "AB") && vertical_draws == 1 && !rotated_draws);
    assert(first_vertical_x == 87);
    // 段首缩进在竖排里是列顶留白。
    // The paragraph indent is blank space at the top of the column.
    book_layout_set_first_line_indent(1);
    assert(book_layout_build("甲乙", strlen("甲乙"), column_box, 10));
    drawn[0] = 0;
    vertical_draws = 0;
    book_layout_draw_page(&fb, 0, column_box, 10);
    assert(first_vertical_x == 87 && first_vertical_y == 10);
    book_layout_set_first_line_indent(0);
    // 竖排题头在首页右起预留列宽，正文列跟着让开同样的宽度。
    // A vertical heading reserves column width at the right of the first page, and body columns
    // step aside by the same width.
    book_layout_set_chapter_lead_width(30);
    assert(book_layout_build(vertical_text, strlen(vertical_text), column_box, 10));
    drawn[0] = 0;
    vertical_draws = 0;
    book_layout_draw_page(&fb, 0, column_box, 10);
    assert(first_vertical_x == 57);
    assert(!strcmp(drawn, "甲乙丙丁戊己庚辛"));
    book_layout_set_chapter_lead_width(0);
    // 一列一页：8 字、每列 2 字 → 4 页，页首偏移按列推进。
    // One column per page: eight glyphs at two per column make four pages, advancing by column.
    EpdRect one_column = {0, 0, 15, 20};
    assert(book_layout_build(vertical_text, strlen(vertical_text), one_column, 10));
    assert(book_layout_page_count() == 4);
    assert(book_layout_page_start_offset(1) == 6 && book_layout_page_start_offset(3) == 18);
    // 插图独占一页，正文从下一页的右边缘重新开始。
    // An illustration owns its page and the body restarts at the right edge of the next one.
    const char *vertical_image = "IMG\n甲乙";
    blk_t vertical_blocks[] = {
        {.offset = 0, .len = 3, .image = 0},
        {.offset = 4, .len = 6, .image = -1},
    };
    book_layout_set_image_dims(probe_image, &image_probe_count);
    image_probe_count = 0;
    assert(book_layout_build_blocks(vertical_image, strlen(vertical_image), vertical_blocks, 2,
                                    column_box, 10));
    assert(book_layout_page_count() == 2 && book_layout_page_image(0) == 0);
    assert(book_layout_page_image_count(0) == 1 && book_layout_page_start_offset(1) == 4);
    book_layout_set_image_dims(fixture_image, &composed);
    // 禁则：右标点不得停在列底，也不得独自落到下一列首，整列回退一个字带它走。
    // Kinsoku: a closing mark may not sit at the bottom of a column or start the next one alone,
    // so the column rolls back a glyph and takes it along.
    const char *kinsoku = "甲乙。丙";
    EpdRect narrow_column = {0, 0, 15, 25};
    assert(book_layout_build(kinsoku, strlen(kinsoku), narrow_column, 10));
    assert(book_layout_page_count() == 3);
    assert(book_layout_page_start_offset(1) == 3 && book_layout_page_start_offset(2) == 9);
    drawn[0] = 0;
    for (size_t p = 0; p < book_layout_page_count(); ++p)
        book_layout_draw_page(&fb, p, narrow_column, 10);
    assert(!strcmp(drawn, "甲乙。丙"));
    // 拉丁串整串走同一列调用，逐字沿列推进。
    // A Latin run takes one column call and advances glyph by glyph down it.
    const char *latin_run = "ABC";
    assert(book_layout_build(latin_run, strlen(latin_run), column_box, 10));
    drawn[0] = 0;
    vertical_draws = 0;
    book_layout_draw_page(&fb, 0, column_box, 10);
    assert(vertical_draws == 1 && !strcmp(drawn, "ABC"));
    // 章节首页题头在竖排里是列顶留白，正文从它下面开始。
    // The chapter heading is blank space at the top of the first column; the body starts below.
    book_layout_set_chapter_lead(0, 20);
    assert(book_layout_build("甲乙", strlen("甲乙"), column_box, 10));
    drawn[0] = 0;
    vertical_draws = 0;
    book_layout_draw_page(&fb, 0, column_box, 10);
    assert(first_vertical_y == 20);
    // 首页有题头时插图让到第二页，不压在题头上。
    // With a heading on the first page the illustration moves to the second one, clear of it.
    book_layout_set_image_dims(probe_image, &image_probe_count);
    image_probe_count = 0;
    assert(book_layout_build_blocks(vertical_image, strlen(vertical_image), vertical_blocks, 2,
                                    column_box, 10));
    assert(book_layout_page_count() == 3 && book_layout_page_image(0) == -1);
    assert(book_layout_page_image(1) == 0 && book_layout_page_start_offset(2) == 4);
    book_layout_set_chapter_lead(0, 0);
    book_layout_set_image_dims(fixture_image, &composed);
    // 题头独占首页时，题头页和图页能独立保存及恢复；折叠文字不能在首页重画。
    // A title-only opener and the image page each round-trip, without repainting folded title text.
    const char *titled_image = "<h2>第一章</h2><img src='plate.jpg'/><p>正文</p>";
    html_text_t titled = {0};
    assert(html_to_blocks(titled_image, strlen(titled_image), &titled) == ESP_OK && titled.count == 3);
    book_layout_set_image_dims(NULL, NULL);
    for (int vertical = 0; vertical < 2; ++vertical) {
        book_layout_set_vertical(vertical);
        for (int known = 0; known < 2; ++known) {
            titled.blocks[1].image_width = known ? 100 : 0;
            titled.blocks[1].image_height = known ? 120 : 0;
            book_layout_set_chapter_lead(titled.blocks[1].offset, vertical ? 0 : 20);
            book_layout_set_chapter_lead_width(vertical ? 30 : 0);
            assert(book_layout_build_blocks(titled.utf8, titled.len, titled.blocks, titled.count,
                                            column_box, 10));
            assert(book_layout_page_count() == 3 && book_layout_page_image(0) == -1);
            assert(book_layout_page_start_offset(0) == 0);
            assert(book_layout_page_text_start_offset(0) == titled.blocks[1].offset);
            assert(!book_layout_page_is_hidden_image(0));
            assert(book_layout_page_start_offset(1) == titled.blocks[1].offset);
            for (size_t page = 0; page < 3; ++page)
                assert(book_layout_page_for_offset(book_layout_page_start_offset(page)) == page);
            assert(book_layout_page_image(1) == 0);
            drawn[0] = 0;
            book_layout_draw_page(&fb, 0, column_box, 10);
            assert(!drawn[0]);
        }
    }
    book_layout_free(); html_text_free(&titled);
    book_layout_set_chapter_lead(0, 0);
    book_layout_set_chapter_lead_width(0);
    book_layout_set_image_dims(fixture_image, &composed);
    // 无角色首图在前，题头从自己的锚点开始，保留正文和已知/未知尺寸插图。
    // Unmarked art comes first; the heading has its own anchor, with prose and images retained.
    const char *opener_heading = "<img src='opening.jpg'/><p>　</p><h2>第一章</h2><p>正文</p>";
    assert(html_to_blocks(opener_heading, strlen(opener_heading), &titled) == ESP_OK);
    book_layout_set_image_dims(fixture_image, &titled);
    for (int vertical = 0; vertical < 2; ++vertical) {
        book_layout_set_vertical(vertical);
        for (int known = 0; known < 2; ++known) {
            size_t title_start = titled.blocks[2].offset, text_start = titled.blocks[3].offset;
            titled.blocks[0].image_width = known ? 55 : 0;
            titled.blocks[0].image_height = known ? 55 : 0;
            book_layout_set_chapter_lead_after(title_start, text_start, vertical ? 0 : 20);
            book_layout_set_chapter_lead_width(vertical ? 30 : 0);
            assert(book_layout_build_blocks(titled.utf8, titled.len, titled.blocks, titled.count, column_box, 10));
            assert(book_layout_page_count() == 2 && book_layout_page_image(0) == 0);
            assert(!book_layout_page_has_chapter_lead(0) && book_layout_page_has_chapter_lead(1));
            assert(book_layout_page_for_offset(title_start) == 1 && book_layout_page_start_offset(1) == title_start);
            assert(book_layout_page_text_start_offset(1) == text_start);
            drawn[0] = 0;
            book_layout_draw_page(&fb, 1, column_box, 10);
            assert(!strcmp(drawn, "正文"));
        }
    }
    // 短幅首图无需额外翻页；题头和正文从图下开始。
    // A short opener needs no page turn: the heading and prose start below it.
    book_layout_set_vertical(false);
    titled.blocks[0].image_width = titled.blocks[0].image_height = 10;
    book_layout_set_chapter_lead_after(titled.blocks[2].offset, titled.blocks[3].offset, 12);
    book_layout_set_chapter_lead_width(0);
    assert(book_layout_build_blocks(titled.utf8, titled.len, titled.blocks, titled.count,
                                    (EpdRect){0, 0, 140, 100}, 10));
    assert(book_layout_page_count() == 1 && book_layout_page_has_chapter_lead(0));
    assert(book_layout_page_image_count(0) == 1 && book_layout_chapter_lead_y(0) == 15);
    drawn[0] = 0;
    book_layout_draw_page(&fb, 0, (EpdRect){0, 0, 140, 100}, 10);
    assert(!strcmp(drawn, "正文"));
    book_layout_free(); html_text_free(&titled);
    book_layout_set_chapter_lead(0, 0);
    book_layout_set_chapter_lead_width(0);
    book_layout_set_image_dims(fixture_image, &composed);
    // 辅助目录流在题头页前，目录链接仍可点击，正文章名的锚点则指向题头页。
    // The auxiliary TOC and its tappable link stay before the heading page; the body anchor lands on the heading.
    const char *toc_prefix = "<nav epub:type='toc'><h4>Dawn</h4><p><a href='#main'>Go</a></p></nav>"
        "<h1 id='main'>Dawn</h1><p>Main text.</p>";
    assert(html_to_blocks(toc_prefix, strlen(toc_prefix), &titled) == ESP_OK);
    assert(titled.count == 4 && titled.link_count == 1);
    const EpdRect toc_rect = {0, 0, 140, 100};
    for (int vertical = 0; vertical < 2; ++vertical) {
        book_layout_set_vertical(vertical);
        book_layout_set_links(titled.links, titled.link_count);
        book_layout_set_chapter_lead_after(titled.blocks[2].offset, titled.blocks[3].offset, vertical ? 0 : 12);
        book_layout_set_chapter_lead_width(vertical ? 30 : 0);
        assert(book_layout_build_blocks(titled.utf8, titled.len, titled.blocks, titled.count, toc_rect, 10));
        assert(book_layout_page_count() == 2 && !book_layout_page_has_chapter_lead(0));
        assert(book_layout_page_has_chapter_lead(1) && book_layout_page_for_offset(titled.blocks[2].offset) == 1);
        assert(book_layout_page_text_start_offset(1) == titled.blocks[3].offset);
        drawn[0] = 0;
        book_layout_draw_page(&fb, 0, toc_rect, 10);
        assert(!strcmp(drawn, "DawnGo"));
        bool hit = false;
        for (int y = 0; !hit && y < toc_rect.height; ++y)
            for (int x = 0; !hit && x < toc_rect.width; ++x)
                hit = book_layout_link_at(0, x, y) == 0;
        assert(hit);
        drawn[0] = 0;
        book_layout_draw_page(&fb, 1, toc_rect, 10);
        assert(!strcmp(drawn, "Main text."));
    }
    book_layout_free(); html_text_free(&titled);
    book_layout_set_links(NULL, 0);
    book_layout_set_chapter_lead(0, 0);
    book_layout_set_chapter_lead_width(0);
    // 两列实际各需 20 像素，页宽 39 时必须分页而不能挤进同一页。
    // At 20 pixels per column, a 39-pixel page must not squeeze both columns together.
    book_layout_set_vertical(true);
    book_layout_set_spacing(110, 0);
    test_rotated_ink_width = 18;
    assert(book_layout_build("|\n|", 3, (EpdRect){0, 0, 39, 60}, 10));
    assert(book_layout_page_count() == 2 && book_layout_page_start_offset(1) == 2);
    test_rotated_ink_width = 0;
    book_layout_set_spacing(150, 50);
    // 关掉竖排回到横排：同一段文字从左边缘排起。
    // Turning it off returns to horizontal setting, where the same text starts at the left edge.
    book_layout_set_vertical(false);
    assert(book_layout_build(vertical_text, strlen(vertical_text), column_box, 10));
    drawn[0] = 0;
    book_layout_draw_page(&fb, 0, column_box, 10);
    assert(first_draw_x == 0);
    // 分行/分列预绘与一次绘制保持文字和位置一致；重排使旧游标失效。
    // Idle slices match complete drawing text/coordinates; reflow invalidates an older cursor.
    book_layout_set_chapter_lead(0,0);book_layout_set_runs(NULL,0);
    const char *idle_text="甲乙丙丁天地玄黄宇宙洪荒。春夏秋冬日月盈昃。\n天地人和甲乙丙丁。";
    for(int vertical=0;vertical<2;++vertical){
        book_layout_set_vertical(vertical);
        EpdRect box={3,7,100,100};
        assert(book_layout_build(idle_text,strlen(idle_text),box,10));
        for(size_t page=0;page<book_layout_page_count();++page){
            capture_lines=true;captured_count=0;drawn[0]=0;
            book_layout_draw_page(&fb,page,box,10);
            char expected[sizeof(drawn)];strcpy(expected,drawn);
            int vx0=first_vertical_x,vy0=first_vertical_y,vx1=last_vertical_x,vy1=last_vertical_y;
            int expected_y[128];memcpy(expected_y,captured_y,sizeof(expected_y));unsigned lines=captured_count;
            captured_count=0;drawn[0]=0;vertical_draws=0;book_layout_draw_cursor_t cursor={0};int result,steps=0;
            do{unsigned before=captured_count;result=book_layout_draw_slice(&fb,page,box,10,&cursor);
               assert(result>=0&&captured_count<=before+1&&++steps<100);}while(!result);
            assert(!strcmp(expected,drawn)&&captured_count==lines);
            if(vertical&&vertical_draws)assert(first_vertical_x==vx0&&first_vertical_y==vy0&&last_vertical_x==vx1&&last_vertical_y==vy1);
            assert(!memcmp(expected_y,captured_y,lines*sizeof(int)));
            assert(book_layout_build(idle_text,strlen(idle_text),box,10));
            assert(book_layout_draw_slice(&fb,page,box,10,&cursor)==-1);
        }
    }
    capture_lines=false;book_layout_set_vertical(false);
    // 大章节的行缓冲不应跟整章等大；沿用同样的分页结果与限制。
    // A large chapter's scratch line must not reserve a whole chapter; pagination rules stay intact.
    char *large_chapter=malloc(240001);assert(large_chapter);memset(large_chapter,'a',240000);large_chapter[240000]=0;
    test_heap_largest=0;
    assert(book_layout_build(large_chapter,240000,(EpdRect){0,0,600,1000},10));
    assert(book_layout_page_count()>1&&test_heap_largest<16384);book_layout_free();free(large_chapter);
    char zero_width[6001];memset(zero_width,'~',6000);zero_width[6000]=0;test_zero_width=true;test_heap_largest=0;
    assert(book_layout_build(zero_width,6000,(EpdRect){0,0,600,1000},10));
    assert(test_heap_largest<=6001);drawn[0]=0;book_layout_draw_page(&fb,0,(EpdRect){0,0,600,1000},10);
    assert(!strcmp(drawn,zero_width));book_layout_free();test_heap_fail_after=3;
    assert(!book_layout_build(zero_width,6000,(EpdRect){0,0,600,1000},10));
    test_heap_fail_after=-1;test_zero_width=false;book_layout_free();
    // 正文内链：绘制时记下的矩形只覆盖标记本身，并按页、按布局代次失效。
    // Body links: the rectangle recorded while drawing covers only the marker and expires with
    // the page and the layout generation.
    const char link_html[] = "<html><body><p>甲乙<a class='duokan-footnote' href='#fo1' id='foref1'>"
                             "<img alt='' src='../images/note.png'/></a>丙<a href='#fo2'>[2]</a>丁</p>"
                             "<ol><li id='fo1'><p><a href='#foref1'>[1]</a> 注释正文</p></li>"
                             "<li id='fo2'><p>[2] 下一条</p></li></ol></body></html>";
    html_text_t linked = {0};
    assert(html_to_blocks(link_html, strlen(link_html), &linked) == ESP_OK);
    assert(linked.count == 3 && !linked.image_count && linked.link_count == 3);
    assert(linked.links[0].image_noteref && !linked.links[1].image_noteref);
    assert(!strcmp(linked.utf8, "甲乙[1]丙[2]丁\n[1] 注释正文\n[2] 下一条"));
    assert(linked.links[0].len == 3 && !memcmp(linked.utf8 + linked.links[0].offset, "[1]", 3));
    const html_link_t *ref = &linked.links[0];
    size_t note_offset; char note_body[64];
    assert(html_text_find_anchor(&linked, linked.strings + ref->href + 1, ref->href_len - 1, &note_offset));
    assert(note_offset == linked.blocks[1].offset);
    assert(html_text_extract_note(linked.utf8, linked.len, linked.blocks, linked.count,
                                  note_offset, note_body, sizeof(note_body)) && !strcmp(note_body, "注释正文"));
    book_layout_set_first_line_indent(2);
    EpdRect link_rect = {0, 0, 200, 200};
    book_layout_set_links(linked.links, linked.link_count);
    assert(book_layout_build_blocks(linked.utf8, linked.len, linked.blocks, linked.count,
                                    link_rect, 10));
    drawn[0] = 0;
    book_layout_draw_page(&fb, 0, link_rect, 10);
    // 首行缩进 2 字 = 20px，链接从第 3 个字起：x = 20 + 2*10 = 40，宽 3*10 = 30。
    // Two-em indent = 20 px and the link starts at the third glyph: x = 40, width = 30.
    assert(book_layout_link_at(0, 45, 5) == 0);
    assert(book_layout_link_at(0, 85, 5) == 1);
    assert(book_layout_link_at(0, 75, 5) == -1);
    assert(book_layout_link_at(0, 5, 5) == -1);
    assert(book_layout_link_at(1, 45, 5) == -1);
    // 预绘路径：分片绘制后命中表同样可用（翻页常常直接用预绘缓冲）。
    // Prefetch path: the hit table works after slice drawing too, since turns often present
    // the prefetch buffer directly.
    book_layout_set_links(linked.links, linked.link_count);
    book_layout_draw_cursor_t link_cursor = {0};
    uint8_t link_fb = 0;
    drawn[0] = 0;
    int link_slice = 0;
    do { link_slice = book_layout_draw_slice(&link_fb, 0, link_rect, 10, &link_cursor); }
    while (link_slice == 0);
    assert(link_slice == 1);
    assert(book_layout_link_at(0, 45, 5) == 0);
    book_layout_adopt_page(0);
    assert(book_layout_link_at(0, 45, 5) == 0);
    book_layout_free();
    book_layout_set_vertical(true);
    assert(book_layout_build_blocks(linked.utf8, linked.len, linked.blocks, linked.count, link_rect, 10));
    book_layout_draw_page(&fb, 0, link_rect, 10);
    assert(book_layout_link_at(0, 192, 45) == 0 && book_layout_link_at(0, 192, 85) == 1);
    assert(book_layout_link_at(0, 192, 75) == -1 && book_layout_link_at(0, 192, 125) == -1);
    book_layout_free();
    book_layout_set_vertical(false);
    book_layout_set_links(NULL, 0);
    html_text_free(&linked);
    // 选字 map：部分预绘不发布，接管后保留当前页，重复接管不失效。
    // Selection maps publish only complete prefetch, survive the next candidate and repeated adoption.
    book_layout_enable_selection(true);book_layout_set_first_line_indent(0);
    const char *selection_text="甲乙丙丁戊己庚辛壬癸子丑寅卯辰巳午未申酉戌亥甲乙丙丁戊己庚辛壬癸子丑寅卯辰巳午未申酉戌亥甲乙丙丁戊己庚辛壬癸子丑寅卯辰巳午未申酉戌亥";
    EpdRect selection_rect={20,30,60,40};
    assert(book_layout_build(selection_text,strlen(selection_text),selection_rect,10));drawn[0]=0;
    book_layout_draw_page(&fb,0,selection_rect,10);size_t glyph_count=0;
    const book_layout_glyph_t *glyph_map=book_layout_glyphs(0,&glyph_count);
    assert(glyph_map&&glyph_count>1&&glyph_map[0].start==0&&glyph_map[0].x==20&&glyph_map[0].y==30);
    book_layout_glyph_t first_glyph=glyph_map[0];book_layout_draw_cursor_t selection_cursor={0};
    int pending=book_layout_draw_slice(&fb,1,selection_rect,10,&selection_cursor);
    assert(pending==0&&book_layout_glyphs(0,&glyph_count)&&!book_layout_glyphs(1,&glyph_count));
    while(pending==0)pending=book_layout_draw_slice(&fb,1,selection_rect,10,&selection_cursor);
    assert(pending==1&&!book_layout_glyphs(1,&glyph_count));book_layout_adopt_page(1);
    glyph_map=book_layout_glyphs(1,&glyph_count);assert(glyph_map&&glyph_map[0].start>first_glyph.start);
    first_glyph=glyph_map[0];book_layout_adopt_page(1);assert(book_layout_glyphs(1,&glyph_count));
    selection_cursor=(book_layout_draw_cursor_t){0};assert(book_layout_draw_slice(&fb,2,selection_rect,10,&selection_cursor)==0);
    glyph_map=book_layout_glyphs(1,&glyph_count);assert(glyph_map&&!memcmp(glyph_map,&first_glyph,sizeof(first_glyph)));
    book_layout_free();assert(!book_layout_glyphs(1,&glyph_count));
    test_zero_width=true;char overflow[2050];memset(overflow,'~',2049);overflow[2049]=0;
    assert(book_layout_build(overflow,2049,(EpdRect){0,0,600,1000},10));drawn[0]=0;
    book_layout_draw_page(&fb,0,(EpdRect){0,0,600,1000},10);assert(!book_layout_glyphs(0,&glyph_count));
    book_layout_free();test_zero_width=false;book_layout_enable_selection(false);
    word_and_punctuation_wrap();
    english_hyphenation();
    // hhea 盒高大于 1em 的字体（如思源系 1.45x / 部分宋体 1.55x）：行高、页底、阅读线、字形选框与竖排列距都按真实 1em 计算。
    // Faces whose hhea box exceeds 1em (e.g. Noto/Source Han 1.45x or serif 1.55x): line height, bottom fit,
    // reading guide, glyph selection boxes and vertical column pitch all follow actual 1em.
    test_em_percent = 69;
    test_em_ascender = 29;
    book_layout_enable_selection(true);
    book_layout_set_first_line_indent(0);
    book_layout_set_spacing(110, 50);
    book_layout_set_reading_line(1);
    book_layout_set_reading_line_offset(0);
    book_layout_set_reading_line_follow_text(false);
    {
        // px=48 -> em=33, 110% -> line_height=36; 高度 108 应放得下 3 行 (used=0,36,72; 72+33=105<=108)。
        EpdRect em_rect = {0, 0, 144, 108};
        const char *em_text = "甲乙丙丁戊己庚辛壬";
        assert(book_layout_build(em_text, strlen(em_text), em_rect, 48));
        assert(book_layout_page_count() == 1);
        capture_lines = true; captured_count = 0; drawn[0] = 0; test_guide_segments = 0;
        book_layout_draw_page(&fb, 0, em_rect, 48);
        capture_lines = false;
        assert(captured_count == 3);
        assert(captured_y[0] == 29 && captured_y[1] == 65 && captured_y[2] == 101);
        assert(test_guide_first_y == 33 + (36 - 33) / 2);
        size_t em_glyphs = 0;
        const book_layout_glyph_t *gm = book_layout_glyphs(0, &em_glyphs);
        assert(gm && em_glyphs == 9);
        assert(gm[0].y == 0 && gm[0].height == 33);
        assert(gm[3].y == 36 && gm[3].height == 33);
        assert(gm[6].y == 72 && gm[6].height == 33);
        // 竖排同样以 1em 为列宽基准：px=48 -> em=33, 110% -> pitch=36。
        book_layout_set_vertical(true);
        EpdRect em_vrect = {10, 20, 120, 144};
        assert(book_layout_build(em_text, strlen(em_text), em_vrect, 48));
        assert(book_layout_page_count() == 1);
        vertical_draws = 0; test_guide_segments = 0; test_guide_first_x = -1;
        book_layout_draw_page(&fb, 0, em_vrect, 48);
        assert(vertical_draws == 3);
        assert(first_vertical_x - last_vertical_x == 72);
        assert(test_guide_first_x >= first_vertical_x + 33);
        book_layout_set_vertical(false);
        book_layout_free();
    }
    book_layout_set_reading_line(0);
    book_layout_enable_selection(false);
    book_layout_set_spacing(150, 50);
    test_em_percent = 0;
    test_em_ascender = 0;
    puts("book_layout_host_test: PASS; idle rows/columns equal full rendering, stale cursor rejected and large chapter supported");
}
