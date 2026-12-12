#!/usr/bin/env python3
"""中文：以真实解析、章节事务和会话验证候选隔离、回滚次序及资源回收。
English: Use real parsing, chapter transactions and sessions to verify candidate isolation, rollback order and reclamation.
"""
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
UNIT = r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "reader_chapter.h"
#include "book_source.h"
#include "book_layout.h"
#include "book_excerpt.h"

int html_test_fail_after = -1;
static struct { void *pointer; size_t bytes; } allocations[512];
static size_t live, blocks;
static reader_session_t session;
static bool locked, prefetch_borrowed;
static unsigned builds, excerpts, closes;
static int build_failures;
static esp_err_t read_error, title_error;
static book_kind_t kind = BOOK_KIND_EPUB;
static const char *html, *css_text, *title, *expected_anchor;
static size_t expected_source, expected_chapter;
static reader_position_t expected_origin;
static const html_run_t *layout_runs;
static const html_link_t *layout_links;
static const char *layout_text;
static const html_text_t *image_content;
static reader_chapter_t *active_candidate;
static unsigned rollback_step;
static size_t initial_live, candidate_live;
static uint8_t resolve_font(void *ctx, const char *name, size_t bytes) {
    (void)ctx; (void)name; (void)bytes; return 3;
}

void *tracked_malloc(size_t bytes) {
    void *p = malloc(bytes);
    if (!p) return NULL;
    for (size_t i = 0; i < 512; ++i) if (!allocations[i].pointer) {
        allocations[i].pointer = p; allocations[i].bytes = bytes;
        live += bytes; ++blocks; return p;
    }
    abort();
}
void tracked_free(void *p) {
    if (!p) return;
    for (size_t i = 0; i < 512; ++i) if (allocations[i].pointer == p) {
        live -= allocations[i].bytes; allocations[i].pointer = NULL; --blocks;
        free(p); return;
    }
    abort();
}
void *tracked_realloc(void *p, size_t bytes) {
    if (!p) return tracked_malloc(bytes);
    if (!bytes) { tracked_free(p); return NULL; }
    for (size_t i = 0; i < 512; ++i) if (allocations[i].pointer == p) {
        void *next = realloc(p, bytes);
        if (!next) return NULL;
        live = live - allocations[i].bytes + bytes;
        allocations[i].pointer = next; allocations[i].bytes = bytes; return next;
    }
    abort();
}
esp_err_t book_open(const char *path) { assert(path && *path); return ESP_OK; }
void book_close(void) { ++closes; }
book_kind_t book_kind(void) { return kind; }
esp_err_t book_chapter_title(size_t chapter, char *out, size_t cap) {
    assert(chapter == expected_chapter);
    if (title_error) return title_error;
    snprintf(out, cap, "%s", title); return ESP_OK;
}
esp_err_t book_chapter_load_flow_target(size_t chapter, const char *anchor,
                                         size_t source, size_t *offset, html_text_t *out) {
    assert(!locked && chapter == expected_chapter && anchor == expected_anchor);
    assert(source == expected_source && session.position.chapter == expected_origin.chapter && session.position.page == expected_origin.page);
    if (read_error) return read_error;
    html_font_map_t fonts = {.resolve = resolve_font};
    return html_to_flow_with_css_target(html, strlen(html), css_text,
                                         css_text ? strlen(css_text) : 0, &fonts,
                                         anchor, source, offset, out);
}
void book_layout_set_runs(const html_run_t *runs, size_t count) {
    (void)count; assert(!runs || (locked && !prefetch_borrowed)); layout_runs = runs;
}
void book_layout_set_links(const html_link_t *links, size_t count) {
    (void)count; assert(!links || (locked && !prefetch_borrowed)); layout_links = links;
}
void book_layout_set_image_dims(book_layout_image_dims_fn fn, void *ctx) {
    assert(!fn && !ctx); image_content = NULL;
}
void book_layout_free(void) { layout_text = NULL; }
size_t book_layout_page_count(void) { assert(locked && layout_text); return 4; }
size_t book_layout_page_for_offset(size_t offset) { assert(locked && layout_text); return offset ? 1 : 0; }
bool book_layout_build_doc(const struct re_doc *doc, uint16_t fragment, const html_text_t *chapter, EpdRect rect, int px) {
    assert(!doc && fragment == 0);
    const char *text=chapter->utf8;
    assert(locked && !prefetch_borrowed && rect.height == 900 && px == 59);
    assert(image_content && text == image_content->utf8);
    assert(layout_runs == image_content->runs && layout_links == image_content->links);
    if (rollback_step) {
        assert(rollback_step == 1 && text == session.content.utf8 && live == initial_live);
        assert(!active_candidate->content.utf8 && !active_candidate->content.images);
        rollback_step = 2;
    }
    ++builds; layout_text = text;
    if (build_failures) { --build_failures; layout_text = NULL; return false; }
    return true;
}
void book_excerpt_offer(const char *path, const html_text_t *text) {
    /* 未显示的候选章不能产生书摘。/ An undisplayed candidate must never offer an excerpt. */
    (void)path; (void)text;
    ++excerpts;
}
static void restore_images(void *ctx) {
    assert(ctx == &session && locked && !rollback_step && live == candidate_live);
    assert(active_candidate->content.utf8);
    image_content = &session.content; rollback_step = 1;
}
static reader_chapter_result_t apply(reader_chapter_t *candidate) {
    const reader_position_t origin = session.position;
    const size_t page = candidate->last_page ? 3 : candidate->landing ? 1 : 0;
    active_candidate = candidate; candidate_live = live; rollback_step = 0;
    // 页面先交还预绘，再应用候选布局上下文。/ The page joins prefetch before applying candidate layout context.
    locked = true; prefetch_borrowed = false; image_content = &candidate->content;
    reader_chapter_rollback_t rollback = {&session, restore_images};
    reader_chapter_result_t result = reader_chapter_apply_locked(&session, candidate,
                                                 (EpdRect){0, 0, 684, 900}, 59, &rollback);
    if (result == READER_CHAPTER_APPLIED)
        assert(session.position.chapter == candidate->fragment && session.position.page == page);
    else
        assert(session.position.chapter == origin.chapter && session.position.page == origin.page);
    locked = false; return result;
}
static reader_chapter_t read_candidate(void) {
    expected_origin = session.position;
    reader_chapter_t candidate = {0}; prefetch_borrowed = true;
    assert(reader_chapter_read_source(&candidate, expected_chapter, expected_anchor, expected_source) == ESP_OK);
    return candidate;
}
static void heading_cases(void) {
    html = "<h1>第一章</h1><h2>出发</h2><p id='a'><a href='#a'>正文</a></p>";
    title = "第一章： 出发";
    reader_chapter_t c = read_candidate();
    assert(!strcmp(c.display_title,"出发") && !strcmp(c.display_label,"第一章") && !strcmp(c.toc_title,title));
    assert(!strcmp(c.content.utf8,"第一章\n出发\n正文") && c.content.count==3 && c.content.link_count==1);
    assert(c.content.links[0].offset==c.content.slice_blocks[2].start);
    html_text_free(&c.content);
    title="第001卷、　潮汐";
    c=read_candidate();assert(!strcmp(c.display_title,"潮汐") && !strcmp(c.display_label,"第001卷") && !strcmp(c.toc_title,title));
    assert(!strcmp(c.content.utf8,"第一章\n出发\n正文"));html_text_free(&c.content);
    title="第002章";
    c=read_candidate();assert(!strcmp(c.display_title,title));html_text_free(&c.content);
    title_error=ESP_ERR_NOT_FOUND;
    c=read_candidate();assert(!strcmp(c.display_title,"第 10 节"));html_text_free(&c.content);
    title_error=ESP_OK;kind=BOOK_KIND_TXT;
    c=read_candidate();assert(!*c.display_title && !*c.toc_title);html_text_free(&c.content);
    kind=BOOK_KIND_EPUB;title="第一章： 出发";
}
int main(void) {
    assert(reader_session_open(&session, "test.epub") == ESP_OK);
    strcpy(session.book.path, "test.epub"); session.position = (reader_position_t){7,3};
    expected_chapter = 9; expected_source = SIZE_MAX;
    heading_cases(); assert(!live && !blocks);
    html = "<h1>出发</h1><p id='a' style='font-family:test'><a href='#a'>chapter text</a></p><img src='a.png'>";
    reader_chapter_t initial = read_candidate();
    assert(initial.content.runs && initial.content.links && initial.content.anchors && initial.content.images);
    assert(apply(&initial) == READER_CHAPTER_APPLIED && !initial.content.utf8);
    assert(!excerpts);
    initial_live = live;
    char *old_text = session.content.utf8;
    unsigned old_builds = builds, old_excerpts = excerpts;
    expected_origin = session.position;
    read_error = ESP_FAIL;
    reader_chapter_t failed = {0};
    assert(reader_chapter_read_source(&failed, 9, NULL, SIZE_MAX) == ESP_FAIL);
    assert(session.content.utf8 == old_text && live == initial_live && builds == old_builds);
    read_error = ESP_OK;
    // 逐个击中真实解析分配点，失败输出与原会话都不得泄漏。/ Fail each real parser allocation without leaking output or the old session.
    unsigned oom_cases = 0;
    for (int failure = 0; failure < 80; ++failure) {
        html_test_fail_after = failure; failed = (reader_chapter_t){0};
        esp_err_t error = reader_chapter_read_source(&failed, 9, NULL, SIZE_MAX);
        if (error == ESP_OK) { html_text_free(&failed.content); break; }
        assert(error == ESP_ERR_NO_MEM && !failed.content.utf8); ++oom_cases;
        assert(live == initial_live && session.content.utf8 == old_text);
    }
    html_test_fail_after = -1; assert(oom_cases > 5);
    expected_anchor = "a";
    reader_chapter_t candidate = read_candidate();
    assert(candidate.anchor_offset == candidate.content.slice_blocks[1].start);
    expected_anchor = NULL; expected_source = 35;
    reader_chapter_t source_target = read_candidate(); html_text_free(&source_target.content);
    expected_source = SIZE_MAX;
    build_failures = 1;
    assert(apply(&candidate) == READER_CHAPTER_RESTORED && rollback_step == 2);
    assert(session.content.utf8 == old_text && live == initial_live && excerpts == old_excerpts);
    assert(layout_runs == session.content.runs && layout_links == session.content.links);
    candidate = read_candidate(); build_failures = 2;
    assert(apply(&candidate) == READER_CHAPTER_LOST_LAYOUT && rollback_step == 2);
    assert(live == initial_live && session.content.utf8 == old_text);
    reader_session_close(&session); reader_session_close(&session);
    assert(!live && !blocks && closes == 1);
    // 无旧正文时不凭空重建；失败后允许重复退出。/ Without old text, skip rollback rebuild and allow repeated exit.
    assert(reader_session_open(&session, "test.epub") == ESP_OK);
    strcpy(session.book.path, "test.epub"); initial_live = 0;
    candidate = read_candidate(); build_failures = 1; old_builds = builds;
    assert(apply(&candidate) == READER_CHAPTER_LOST_LAYOUT && builds == old_builds + 1);
    reader_session_close(&session); reader_session_close(&session); assert(!live && !blocks);
    for (int cycle = 0; cycle < 100; ++cycle) {
        assert(reader_session_open(&session, "test.epub") == ESP_OK);
        strcpy(session.book.path, "test.epub");
        candidate = read_candidate(); assert(apply(&candidate) == READER_CHAPTER_APPLIED);
        initial_live = live; candidate = read_candidate();
        assert(apply(&candidate) == READER_CHAPTER_APPLIED && live == initial_live);
        reader_session_close(&session); reader_session_close(&session); assert(!live && !blocks);
    }
    printf("PASS: display-only headings/TXT, anchor/source targets, %u parser OOM paths, rollback order, failed candidate isolation and 100 zero-allocation exits\n", oom_cases);
}
'''

NATIVE = r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "reader_chapter.h"
#include "reader_session_layout.h"
#include "book_layout.h"
#include "book_source_internal.h"
#include "reader_engine/re_css.h"
#include "settings.h"

static reader_session_t session;
static const EpdRect body={0,0,684,900};
static const char *old;
static struct book_slice_history *receipt;
static char *replacement;
static unsigned builds, lookups, restores;
static bool fail_flat, fail_restore, replay_enabled;
static enum { NONE, SLICE, FLAT } layout;

esp_err_t book_open(const char *path) { assert(*path); return ESP_OK; }
void book_close(void) { assert(layout==NONE && !replay_enabled); }
bool book_is_epub_comic(void) { return false; }
const re_doc_t *book_active_doc(void) { return NULL; }
const re_doc_t *book_active_hybrid_doc(void) { return NULL; }
const char *book_active_font_family(unsigned slot) { (void)slot; return NULL; }
uint32_t re_css_family_key(const char *s,size_t n) { (void)s; (void)n; abort(); }
uint8_t app_settings_book_title_style(void) { return APP_BOOK_TITLE_STYLE_ORIGINAL; }
uint8_t app_settings_book_title_size(void) { return 0; }
void book_layout_enable_replay_bank(bool enabled) {
    assert(layout==NONE && enabled!=replay_enabled); replay_enabled=enabled;
}
void book_layout_set_native_heading(uint8_t style,uint8_t px) { assert(!style && !px); }
void book_layout_set_native_face(unsigned slot,uint32_t key) { assert(slot && !key); }
void book_layout_set_runs(const html_run_t *runs,size_t count) { assert(!runs && !count); }
void book_layout_set_links(const html_link_t *links,size_t count) { assert(!links && !count); }
void book_layout_set_image_dims(book_layout_image_dims_fn fn,void *ctx) { assert(!fn && !ctx); }
void book_layout_free(void) { layout=NONE; }
void html_text_free(html_text_t *text) { free(text->utf8); *text=(html_text_t){0}; }
void html_text_prepare_slice_proof(html_text_t *text) { (void)text; abort(); }

static void check_origin(void) {
    assert(replay_enabled && session.sliced && session.slice==2 && session.slice_history==receipt && session.slice_meta.len==25);
    assert(session.position.chapter==7 && session.position.page==3);
}
esp_err_t book_layout_prove_history(const re_doc_t *doc,uint16_t fragment,html_text_t *meta,
    struct book_slice_history **receipt) {
    assert(!doc && fragment==8 && !meta->utf8 && !*receipt);
    check_origin();
    return ESP_ERR_NOT_SUPPORTED;
}
bool book_layout_build_hybrid_doc(const re_doc_t *doc,const re_doc_t *alt,uint16_t fragment,
                                  const html_text_t *text,EpdRect rect,int px) {
    assert(!doc && !alt && fragment==8 && !strcmp(text->utf8,"new fragment") && rect.height==900 && px==59);
    check_origin(); ++builds; layout=FLAT; return true;
}
esp_err_t book_layout_build_slice_history(const re_doc_t *doc,uint16_t fragment,uint32_t slice,const re_xpointer_t *target,
    const html_text_t *legacy,size_t old_offset,EpdRect rect,int px,html_text_t *out,size_t *page,struct book_slice_history **history) {
    assert(history && *history==receipt);
    assert(layout==NONE && restores==1 && !doc && fragment==7 && slice==2 && !target && old_offset==SIZE_MAX);
    assert(rect.height==900 && px==59 && legacy && !legacy->utf8 && legacy->len==25);
    check_origin();
    replacement=strdup(old);
    assert(replacement && replacement!=old);
    *out=(html_text_t){.utf8=replacement,.len=strlen(replacement)};
    *page=0; layout=SLICE; return ESP_OK;
}
bool book_layout_slice_info(uint32_t *slice,uint32_t *count,uint32_t *base) {
    assert(layout==SLICE && slice && !count && !base); *slice=2; return true;
}
size_t book_layout_page_count(void) { assert(layout==FLAT); return 5; }
size_t book_layout_page_for_offset(size_t offset) { assert(layout==FLAT && offset==6); ++lookups; return 2; }
bool book_layout_prepare_page(size_t page) {
    check_origin();
    if (layout==FLAT) { assert(page==2 && !restores && session.content.utf8==old); return !fail_flat; }
    assert(layout==SLICE && page==3 && restores==1 && session.content.utf8==replacement);
    return !fail_restore;
}
static void restore_images(void *ctx) {
    assert(ctx==&session && layout==NONE && restores==0 && session.content.utf8==old);
    check_origin(); ++restores;
}

int main(void) {
    assert(reader_session_open(&session,"sliced.epub")==ESP_OK);
    session.content=(html_text_t){.utf8=strdup("old local body"),.len=14};
    session.slice_meta.len=25;
    old=session.content.utf8; receipt=session.slice_history=malloc(1);
    assert(old && receipt);
    session.position=(reader_position_t){7,3};
    session.layout_owned=session.sliced=true; session.slice=2; layout=SLICE;
    size_t unchanged_page=SIZE_MAX;
    assert(reader_session_load_slice(&session,8,BOOK_LAYOUT_PROVE_FIRST,NULL,0,NULL,body,59,&unchanged_page)==ESP_ERR_NOT_SUPPORTED);
    assert(unchanged_page==SIZE_MAX && layout==SLICE && session.content.utf8==old);
    check_origin();
    const reader_chapter_rollback_t rollback={&session,restore_images};
    for (unsigned i=0;i<3;++i) {
        reader_chapter_t candidate={.fragment=8,.landing=6,.content={.utf8=strdup("new fragment"),.len=12}};
        fail_flat=i<2; fail_restore=i==1; restores=0;
        const reader_chapter_result_t result=reader_chapter_apply_locked(&session,&candidate,body,59,&rollback);
        assert(!candidate.content.utf8 && builds==i+1 && lookups==builds);
        if (fail_flat) {
            assert(result==(fail_restore?READER_CHAPTER_LOST_LAYOUT:READER_CHAPTER_RESTORED));
            assert(restores==1 && session.content.utf8==replacement && !strcmp(replacement,"old local body"));
            check_origin(); old=replacement;
        } else {
            assert(result==READER_CHAPTER_APPLIED && !restores && layout==FLAT);
            assert(!session.sliced && !session.slice && !session.slice_history && !session.slice_meta.len && !strcmp(session.content.utf8,"new fragment"));
            assert(session.position.chapter==8 && session.position.page==2);
        }
    }
    reader_session_close(&session);
    assert(!session.content.utf8 && !session.slice_history && !session.slice_meta.len);
    puts("PASS: flat page materialization rollback preserves exact slice, old coordinates and page; valid target commits once");
}
'''

with tempfile.TemporaryDirectory() as directory:
    folder = Path(directory)
    test, binary = folder / "chapter.c", folder / "chapter"
    test.write_text(UNIT)
    (folder / "esp_err.h").write_text((ROOT / "tools/book_source_host_stubs/esp_err.h").read_text())
    flags = ["cc", "-std=gnu11", "-Wall", "-Wextra", "-Werror",
             "-fsanitize=address,undefined", "-I" + str(folder), "-I" + str(ROOT / "main/book"),
             "-I" + str(ROOT / "tools/html_text_stubs"),
             "-I" + str(ROOT / "tools/book_source_host_stubs"),
             "-I" + str(ROOT / "tools/book_layout_stubs")]
    objects = []
    for source in ["main/book/html_text.c", "main/reader_engine/re_css_lex.c", "main/reader_engine/re_css_match.c", "main/book/reader_session.c", "main/book/reader_chapter.c",
                   "main/reader_engine/re_legacy_text.c", "main/reader_engine/re_utf8_scalar.c"]:
        obj = folder / (Path(source).stem + ".o")
        subprocess.run(flags + ["-Dmalloc=tracked_malloc", "-Drealloc=tracked_realloc",
                                "-Dfree=tracked_free", "-c", str(ROOT / source),
                                "-o", str(obj)], check=True)
        objects.append(str(obj))
    subprocess.run(flags + [str(test), *objects, "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)

    native, native_binary = folder / "native.c", folder / "native"
    native.write_text(NATIVE)
    gc = "-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections"
    subprocess.run(flags + ["-DREADER_NATIVE_TEXT_HOST", "-ffunction-sections", "-fdata-sections", gc,
                            *["-I" + str(ROOT / f"main{suffix}") for suffix in ("", "/font", "/settings")],
                            str(ROOT / "main/book/reader_session.c"), str(ROOT / "main/book/reader_chapter.c"),
                            str(native), "-o", str(native_binary)], check=True)
    subprocess.run([str(native_binary)], check=True)
