/*
 * 中文：跟踪真实书源自有分配，只接受活跃基址；不把文件库内部或调用方章节计入书源。
 * English: Track real source-owned allocations, accepting live bases only and excluding libc file internals and caller chapters.
 */
#include "reader_memory.h"
#include "book_source.h"
#include "re_fmt.h"
#include "book_source_internal.h"
#include "../main/reader_engine/re_css.h"
#include "../main/reader_engine/re_html.h"
#include <assert.h>
#include "reader_flow_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

reader_perf_scope_t reader_perf_scope_begin(reader_perf_stage_t stage) {
    return (reader_perf_scope_t){.stage=stage};
}
void reader_perf_scope_end(reader_perf_scope_t *scope) { (void)scope; }

static struct { void *pointer; size_t bytes; } allocations[8192];
static size_t live, queries, calls;
static long fail_at = -1;
static size_t deny_from=SIZE_MAX,deny_resize;
static bool should_fail(void) { return (long)calls++ == fail_at; }
static unsigned slot_of(void *pointer) {
    for (unsigned i=0;i<8192;++i) if (allocations[i].pointer==pointer) return i;
    abort();
}
void *tracked_malloc(size_t bytes) {
    if (should_fail() || bytes>=deny_from) return NULL;
    void *p=malloc(bytes); if (!p) return NULL;
    unsigned i=slot_of(NULL); allocations[i].pointer=p;
    allocations[i].bytes=bytes+31; live+=bytes+31; return p;
}
void *tracked_calloc(size_t count,size_t bytes) {
    assert(!bytes || count<=SIZE_MAX/bytes);
    void *p=tracked_malloc(count*bytes); if(p) memset(p,0,count*bytes); return p;
}
void tracked_free(void *pointer) {
    if (!pointer) return;
    unsigned i=slot_of(pointer); live-=allocations[i].bytes;
    allocations[i].pointer=NULL; free(pointer);
}
void *tracked_realloc(void *pointer,size_t bytes) {
    if (deny_resize && bytes==deny_resize) return NULL;
    if (!pointer) return tracked_malloc(bytes);
    if (!bytes) { tracked_free(pointer); return NULL; }
    if (should_fail() || bytes>=deny_from) return NULL;
    unsigned i=slot_of(pointer); void *p=realloc(pointer,bytes); if(!p) return NULL;
    live-=allocations[i].bytes; allocations[i].pointer=p; allocations[i].bytes=bytes+31;
    live+=bytes+31; return p;
}
size_t heap_caps_get_allocated_size(void *pointer) {
    assert(pointer); ++queries; return allocations[slot_of(pointer)].bytes;
}
int ttf_font_open_mem(uint8_t *data,size_t size,const char *label) {
    (void)size;(void)label;tracked_free(data);return -1;
}
void ttf_font_close_embedded(void) {}
static size_t capacity(reader_source_memory_stats_t s) {
    return s.txt_index+s.mobi_state+s.mobi_index+s.azw3_state+s.azw3_index+s.azw3_text+
        s.epub_state+s.epub_index+s.epub_text+s.epub_faces+
        s.zip_state+s.zip_index+s.zip_names+s.zip_directory;
}
static reader_source_memory_stats_t snapshot(void) {
    reader_source_memory_stats_t a,b; memset(&a,0xa5,sizeof(a));memset(&b,0x5a,sizeof(b));
    book_source_memory_stats(&a);book_source_memory_stats(&b);assert(!memcmp(&a,&b,sizeof(a)));
    return a;
}
static void closed(void) {
    book_close();book_close();reader_source_memory_stats_t s=snapshot();
    assert(!capacity(s)&&!s.open_files&&!live);
}
typedef struct { uint8_t data[2048]; size_t total, calls; bool cancel; } raw_test_t;
static esp_err_t collect_raw(void *ctx, const uint8_t *bytes, size_t n) {
    raw_test_t *r = ctx;
    assert(bytes && n && n <= 65536);
    if (r->total < sizeof(r->data)) {
        size_t available = sizeof(r->data) - r->total;
        memcpy(r->data + r->total, bytes, n < available ? n : available);
    }
    r->total += n; ++r->calls;
    return r->cancel ? ESP_ERR_NOT_SUPPORTED : ESP_OK;
}
static const re_doc_ops_t *select_test(re_doc_format_t f) {
    if (f == RE_DOC_TXT) return &re_fmt_txt.doc;
    if (f == RE_DOC_PALMDOC) return &re_fmt_mobi.doc;
    return NULL;
}

static size_t check_epub_stream_allocations(const char *path) {
    assert(book_open(path) == ESP_OK);
    html_text_t chapter = {0};
    size_t landing;
    const size_t raw=book_chapter_byte_offset(1)-book_chapter_byte_offset(0);
    assert(raw>96u*1024u);
    deny_from=raw;
    calls = 0;
    assert(book_chapter_load_flow_target(0, "target", SIZE_MAX, &landing, &chapter) == ESP_OK);
    const size_t attempts = calls;
    deny_from=SIZE_MAX;
    assert(chapter.link_count == 1 && chapter.anchor_count == 1);
    assert(!strcmp(chapter.utf8 + landing, "投影正文"));
    assert(chapter.count==3 && chapter.slice_blocks[2].start==landing && fixture_style(&chapter,2).align==2u);
    html_text_free(&chapter);
    for (size_t fail = 0; fail < attempts; ++fail) {
        calls = 0;
        fail_at = (long)fail;
        const esp_err_t err = book_chapter_load_flow_target(0, "target", SIZE_MAX, &landing, &chapter);
        fail_at = -1;
        if (err == ESP_OK) {
            assert(chapter.link_count == 1 && chapter.anchor_count == 1 && !strcmp(chapter.utf8 + landing, "投影正文"));
        } else assert(err == ESP_ERR_NO_MEM && !chapter.utf8 && !chapter.slice_blocks && !chapter.links && !chapter.anchors);
        html_text_free(&chapter);
        assert(capacity(snapshot()) == live);
    }
    closed();
    return attempts;
}

static void check_palm_stream_allocations(const char *path,book_kind_t kind) {
    assert(book_open(path)==ESP_OK && book_kind()==kind);
    raw_test_t raw={0};
    assert(re_doc_stream_fragment(book_active_doc(),0,collect_raw,&raw)==ESP_OK && raw.total>96u*1024u);
    deny_from=80u*1024u;
    html_text_t chapter={0};
    assert(book_chapter_load_flow(0,&chapter)==ESP_OK && chapter.link_count==1);
    if (strcmp(chapter.utf8,"Open\n& Café €") || chapter.count!=2 || fixture_style(&chapter,1).align!=2u)
        fprintf(stderr,"%s: %zu blocks, text: [%s]\n",path,chapter.count,chapter.utf8);
    assert(!strcmp(chapter.utf8,"Open\n& Café €") && chapter.count==2 && fixture_style(&chapter,1).align==2u);
    const html_link_t *link=&chapter.links[0];
    char anchor[32];
    assert(chapter.strings[link->href]=='#' && link->href_len>1 && link->href_len<=sizeof(anchor));
    memcpy(anchor,chapter.strings+link->href+1,link->href_len-1);
    anchor[link->href_len-1]=0;
    size_t offset;
    assert(html_text_find_anchor(&chapter,anchor,link->href_len-1,&offset) && offset==5);
    html_text_t replay={0};
    size_t landing;
    assert(book_chapter_load_flow_target(0,anchor,SIZE_MAX,&landing,&replay)==ESP_OK && landing==offset);
    html_text_free(&replay); html_text_free(&chapter);
    deny_from=SIZE_MAX;
    assert(capacity(snapshot())==live);
    closed();
}

static void check_direct_slice_proof(const char *path,size_t chapter) {
    assert(book_open(path)==ESP_OK);
    html_text_t blocks={0},proof={0};
    deny_resize=RETIRED_TABLE_BYTES;
    assert(book_chapter_load_flow(chapter,&blocks)==ESP_OK && blocks.slice_blocks);
    html_text_prepare_slice_proof(&blocks);
    assert(blocks.count && blocks.slice_blocks && !blocks.changes);
    assert(book_chapter_load_slice_proof(chapter,&proof)==ESP_OK);
    deny_resize=0;
    assert(!proof.changes && !proof.runs && !proof.anchors && !proof.heading_end);
    assert(proof.count==blocks.count && proof.len==blocks.len && !memcmp(proof.utf8,blocks.utf8,proof.len+1));
    assert(!memcmp(proof.slice_blocks,blocks.slice_blocks,proof.count*sizeof(*proof.slice_blocks)));
    assert(proof.image_count==blocks.image_count && proof.link_count==blocks.link_count);
    for (size_t i=0;i<proof.image_count;++i) assert(!strcmp(proof.images[i],blocks.images[i]));
    for (size_t i=0;i<proof.link_count;++i) {
        const html_link_t *a=&proof.links[i],*b=&blocks.links[i];
        assert(a->offset==b->offset && a->len==b->len && a->href_len==b->href_len &&
               a->palm_position==b->palm_position && a->image_noteref==b->image_noteref &&
               !memcmp(proof.strings+a->href,blocks.strings+b->href,a->href_len));
    }
    html_text_free(&proof); html_text_free(&blocks);
    assert(capacity(snapshot())==live);
    closed();
}

static void check_sparse_flow(void) {
    // 默认段落只占段界，重复样式只记一次；相同风格跨换行后仍须恢复段后距。
    // Default paragraphs use only bounds. Repeated styles share an event, including closing margins after breaks.
    static const char row[]="<p>a</p>";
    char *source=malloc(HTML_TEXT_MAX_BLOCKS*(sizeof(row)-1));
    assert(source);
    for (size_t i=0;i<HTML_TEXT_MAX_BLOCKS;++i) memcpy(source+i*(sizeof(row)-1),row,sizeof(row)-1);
    html_text_t text={0};
    assert(html_to_flow(source,HTML_TEXT_MAX_BLOCKS*(sizeof(row)-1),&text)==ESP_OK);
    assert(text.count==HTML_TEXT_MAX_BLOCKS && !text.changes && !text.change_count && !text.runs);
    assert(allocations[slot_of(text.slice_blocks)].bytes==8u*text.count+31u);
    html_text_free(&text);
    free(source);
    const char *body="<p>a</p><p class='x'>b</p><p class='x'>c<br/></p><p>d</p><p>e</p>";
    const char *css=".x{text-align:right;margin-bottom:1em}";
    assert(html_to_flow_with_css(body,strlen(body),css,strlen(css),&text)==ESP_OK);
    assert(text.count==5 && text.change_count==2 && text.changes[0].first==1 && text.changes[0].align==2 &&
           text.changes[0].after==100 && !(text.slice_blocks[2].end_flags&HTML_FLOW_BREAK) &&
           text.changes[1].first==3 && !text.changes[1].align && !text.changes[1].after);
    html_text_free(&text);
    assert(!live);
    puts("PASS: 16384 default paragraphs use only eight-byte bounds; equal style events coalesce across a trailing break");
}

static void check_slice_compaction(void) {
    static const char source[]="<p>正文。</p><h2>标题</h2><p><a href='#a'>链接。</a></p>"
        "<p><img src='a.png'/></p><p id='a'><img role='none' src='b.png'/></p><p>末尾。</p>";
    for (unsigned alloc_denied=0;alloc_denied<2;++alloc_denied) {
        html_text_t text={0};
        assert(html_to_flow(source,sizeof(source)-1,&text)==ESP_OK && text.count==6 && text.image_count==2);
        html_slice_block_t expected[6];
        for (unsigned i=0;i<6;++i)
            expected[i]=(html_slice_block_t){text.slice_blocks[i].start,html_span_end(&text.slice_blocks[i])};
        expected[1].end_flags|=HTML_SLICE_SKIP;
        expected[2].end_flags|=HTML_SLICE_SKIP;
        expected[3].end_flags|=HTML_SLICE_IMAGE;
        expected[4].end_flags|=HTML_SLICE_IMAGE|HTML_SLICE_SKIP;
        assert(text.anchors && text.links && !text.runs);
        const size_t held=live,previous=allocations[slot_of(text.changes)].bytes;
        const size_t retired=allocations[slot_of(text.anchors)].bytes;
        const html_slice_block_t *original=text.slice_blocks;
        assert(previous && calls<INT32_MAX);
        if (alloc_denied) fail_at=(long)calls;
        html_text_prepare_slice_proof(&text);
        fail_at=-1;
        assert(text.slice_blocks==original && !text.changes && !text.anchors && !text.anchor_count && text.links && text.count==6 &&
            !memcmp(text.slice_blocks,expected,sizeof(expected)));
        assert(live==held-previous-retired);
        const size_t compact=live;
        html_text_prepare_slice_proof(&text);
        assert(live==compact && !memcmp(text.slice_blocks,expected,sizeof(expected)));
        html_text_free(&text);
        assert(!live);
    }
    puts("PASS: native flow discards only style and anchor storage without reallocating excerpt and art bounds");
}

int main(int argc,char **argv) {
    assert(argc==18);closed();assert(!queries);check_sparse_flow();check_slice_compaction();
    check_direct_slice_proof(argv[2],0);
    check_direct_slice_proof(argv[4],1);
    check_direct_slice_proof(argv[5],1);
    puts("PASS: real EPUB/MOBI6/KF8 produce identical slice proof with legacy block allocation denied");
    check_palm_stream_allocations(argv[16],BOOK_KIND_MOBI);
    check_palm_stream_allocations(argv[17],BOOK_KIND_AZW3);
    puts("PASS: real MOBI6/KF8 chapters replay with CSS and entity anchors under an 80 KiB allocation cap");
    for(unsigned round=0;round<20;++round)for(int book=1;book<=5;++book) {
        assert(book_open(argv[book])==ESP_OK);
        reader_source_memory_stats_t before=snapshot();
        assert(capacity(before)==live&&before.open_files==1);
        if(book==1) assert(before.txt_index&&!before.epub_state&&!before.zip_state);
        else if(book==4) assert(book_kind()==BOOK_KIND_MOBI&&before.mobi_state&&before.mobi_index&&
                               !before.txt_index&&!before.epub_state&&!before.zip_state&&!before.azw3_state);
        else if(book==5) assert(book_kind()==BOOK_KIND_AZW3&&before.azw3_state&&before.azw3_index&&
                               !before.txt_index&&!before.epub_state&&!before.zip_state&&!before.mobi_state);
        else assert(!before.txt_index&&before.epub_state&&before.epub_index&&before.epub_text&&
                    before.zip_state&&before.zip_index&&before.zip_names&&!before.zip_directory);
        size_t last=book_chapter_count()-1;
        for(size_t chapter=0;chapter<=last;chapter+=last?last:1) {
            html_text_t content={0};assert(book_chapter_load_flow(chapter,&content)==ESP_OK);
            reader_source_memory_stats_t during=snapshot();assert(capacity(during)<live);
            if(book==2)assert(during.epub_faces);
            html_text_free(&content);assert(capacity(snapshot())==live);
            if(chapter==last)break;
        }
        (void)book_navigation_count();assert(capacity(snapshot())==live);
        if (book==2 && round==0) {
            // 注释容器走产品原始资源流；检查所有源分配失败均不改变书源状态。
            // Exercise the note container on the product resource stream; source faults must leave the book unchanged.
            const re_doc_t *doc=book_active_doc();
            raw_test_t raw={0};
            const char *href="../notes.xhtml";
            const size_t before=live;
            calls=0;
            assert(re_doc_stream_resource(doc,0,href,sizeof(raw.data),collect_raw,&raw)==ESP_OK);
            const size_t grants=calls;
            assert(raw.total<sizeof(raw.data) && strstr((const char *)raw.data,"Cross-chapter EPUB footnote."));
            assert(grants && live==before && capacity(snapshot())==before);
            for (size_t fail=0;fail<grants;++fail) {
                raw=(raw_test_t){0};
                calls=0; fail_at=(long)fail;
                esp_err_t err=re_doc_stream_resource(doc,0,href,sizeof(raw.data),collect_raw,&raw);
                fail_at=-1;
                assert(err==ESP_ERR_NO_MEM && live==before && capacity(snapshot())==before);
            }
            raw=(raw_test_t){.cancel=true};
            assert(re_doc_stream_resource(doc,0,href,sizeof(raw.data),collect_raw,&raw)==ESP_ERR_NOT_SUPPORTED);
            assert(raw.calls==1 && live==before && capacity(snapshot())==before);
        }
        closed();
    }
    size_t failures=check_epub_stream_allocations(argv[3]);
    const int fault_books[]={2,4,5,9,11};
    for(size_t fi=0;fi<sizeof(fault_books)/sizeof(fault_books[0]);++fi) {
    int book=fault_books[fi];
    calls=0;assert(book_open(argv[book])==ESP_OK);size_t open_calls=calls;closed();
    failures+=open_calls;
    for(size_t i=0;i<open_calls;++i) {
        calls=0;fail_at=(long)i;esp_err_t error=book_open(argv[book]);fail_at=-1;
        reader_source_memory_stats_t s=snapshot();
        if(error==ESP_OK)assert(capacity(s)==live&&s.open_files==1);
        else assert(!capacity(s)&&!s.open_files&&!live);
        closed();
    }
    }
    // 目录分配失败必须丢弃不完整的索引，原分段仍能读。/ A failed TOC allocation drops the partial index and keeps Parts readable.
    calls=0;assert(book_open(argv[6])==ESP_OK && book_navigation_count()==80);
    size_t txt_open_calls=calls;assert(capacity(snapshot())==live);closed();
    size_t optional_failures=0;
    for(size_t i=0;i<txt_open_calls;++i) {
        calls=0;fail_at=(long)i;esp_err_t error=book_open(argv[6]);fail_at=-1;
        if(error==ESP_OK) {
            ++optional_failures;
            assert(book_navigation_count()==book_chapter_count() && book_chapter_count()==1);
            assert(capacity(snapshot())==live);
            html_text_t part={0};assert(book_chapter_load_flow(0,&part)==ESP_OK);
            assert(part.len>0);html_text_free(&part);
        } else assert(error==ESP_ERR_NO_MEM);
        closed();
    }
    assert(optional_failures>=2);failures+=txt_open_calls;
    for(int book=4;book<=5;++book) {
    assert(book_open(argv[book])==ESP_OK);
    calls=0;html_text_t text={0};assert(book_chapter_load_flow(1,&text)==ESP_OK);
    size_t load_calls=calls;html_text_free(&text);
    failures+=load_calls;
    for(size_t i=0;i<load_calls;++i) {
        calls=0;fail_at=(long)i;esp_err_t error=book_chapter_load_flow(1,&text);fail_at=-1;
        if(error!=ESP_OK)assert(!text.utf8&&!text.slice_blocks&&!text.links);
        html_text_free(&text);assert(capacity(snapshot())==live);
    }
    closed();
    }
    // 保留正常 TXT 的硬准入；存为 .txt 的 EPUB 不按 TXT 误拒绝。
    // Keep TXT admission, without incorrectly applying it to an EPUB named .txt.
    assert(book_open_min_psram_block(argv[1]) > 0 && !book_open_min_psram_block(argv[8]));
    for (int book = 7; book <= 8; ++book) {
        assert(book_open(argv[book]) == ESP_OK);
        assert(book_kind() == (book == 7 ? BOOK_KIND_AZW3 : BOOK_KIND_EPUB));
        assert(book_chapter_count() && book_navigation_count());
        assert(capacity(snapshot()) == live);
        html_text_t chapter = {0};
        assert(book_chapter_load_flow(0, &chapter) == ESP_OK && chapter.len);
        html_text_free(&chapter);
        closed();
    }
    // 内容类型与历史活动分支独立，坏边界不触发已有 AZW3 的换轨。
    // Distinguish the content format from the active legacy branch; a broken boundary must not switch an existing AZW3.
    re_doc_probe_t info;
    assert(re_doc_detect(argv[12], &info) == ESP_OK && !info.hybrid && info.active == RE_DOC_MOBI6);
    assert(book_open(argv[12]) == ESP_OK && book_kind() == BOOK_KIND_MOBI); closed();
    assert(re_doc_detect(argv[13], &info) == ESP_OK && info.hybrid && info.preferred == RE_DOC_KF8 && info.active == RE_DOC_MOBI6);
    assert(book_open(argv[13]) == ESP_OK && book_kind() == BOOK_KIND_MOBI); closed();
    assert(re_doc_detect(argv[5], &info) == ESP_OK && info.hybrid && info.active == RE_DOC_KF8);
    assert(re_doc_detect(argv[14], &info) == ESP_OK && !info.hybrid && info.active == RE_DOC_KF8);
    assert(book_open(argv[14]) != ESP_OK); closed();
    assert(book_open(argv[15]) != ESP_OK); closed();
    for (int i = 10; i <= 11; ++i) {
        assert(re_doc_detect(argv[i], &info) == ESP_OK && info.active == RE_DOC_PALMDOC);
        assert(!book_open_min_psram_block(argv[i]));
        assert(book_open(argv[i]) == ESP_OK && book_kind() == BOOK_KIND_PALMDOC && !book_has_chapter_headings());
        assert(book_chapter_count() == 2 && book_chapter_byte_offset(1) == 96 * 1024);
        assert(book_total_bytes() == 26 * 4096 + 13);
        for (size_t c = 0; c < book_chapter_count(); ++c) {
            html_text_t text = {0};
            calls = 0;
            assert(book_chapter_load_flow(c, &text) == ESP_OK && text.utf8 && !text.slice_blocks);
            const size_t load_calls = calls, expected_len = text.len;
            if (!c) assert(!strncmp(text.utf8, "Literal <tag> &amp; Café €\n", strlen("Literal <tag> &amp; Café €\n")));
            else assert(text.len >= 13 && !strcmp(text.utf8 + text.len - 13, "Last record.\n"));
            html_text_t attempt = {0};
            // 每个记录或转码分配失败：保留原样输出或不交付；下次独立读取仍成功。
            // Fault each record or decode allocation: either preserve exact output or publish none; a fresh read must still succeed.
            const size_t owned = live;
            failures += load_calls;
            for (size_t f = 0; f < load_calls; ++f) {
                calls = 0; fail_at = (long)f;
                const esp_err_t error = book_chapter_load_flow(c, &attempt);
                fail_at = -1;
                if (error == ESP_OK) assert(attempt.len == expected_len && !memcmp(attempt.utf8, text.utf8, expected_len + 1));
                else assert(error == ESP_ERR_NO_MEM && !attempt.utf8 && !attempt.len && !attempt.slice_blocks);
                html_text_free(&attempt);
                assert(live == owned);
            }
            assert(book_chapter_load_flow(c, &attempt) == ESP_OK && attempt.len == expected_len &&
                !memcmp(attempt.utf8, text.utf8, expected_len + 1));
            html_text_free(&attempt);
            html_text_free(&text);
        }
        assert(capacity(snapshot()) == live);
        closed();
    }
    // 原文流共享所有权与章节索引，不提前做旧 HTML 规范化，也不额外保留缓冲。
    // Raw streams share the owned index; they neither normalize legacy HTML nor retain scratch.
    const int streams[] = {1, 2, 4, 5, 10, 11};
    const re_fragment_kind_t kinds[] = {RE_FRAGMENT_TEXT_UTF8, RE_FRAGMENT_HTML_DETECT,
        RE_FRAGMENT_HTML_UTF8, RE_FRAGMENT_HTML_UTF8, RE_FRAGMENT_TEXT_CP1252, RE_FRAGMENT_TEXT_CP1252};
    for (size_t i = 0; i < sizeof(streams) / sizeof(streams[0]); ++i) {
        assert(book_open(argv[streams[i]]) == ESP_OK);
        const re_doc_t *active = book_active_doc();
        assert(re_doc_fragment_kind(active) == kinds[i]);
        raw_test_t raw = {0};
        size_t chapter_alloc_calls;
        calls = 0;
        assert(re_doc_stream_fragment(active, 0, collect_raw, &raw) == ESP_OK && raw.total);
        chapter_alloc_calls = calls;
        if (streams[i] == 1) assert(raw.total == strlen("第一章 开始\n正文\n") && !memcmp(raw.data, "第一章", strlen("第一章")));
        else if (streams[i] >= 10) {
            assert(raw.total == 96 * 1024 && raw.calls == 24);
            assert(!memcmp(raw.data, "Literal <tag> &amp; Caf\xe9 \x80\n", sizeof("Literal <tag> &amp; Caf\xe9 \x80\n") - 1));
        } else assert(raw.data[0] == '<');
        assert(capacity(snapshot()) == live);
        raw = (raw_test_t){.cancel = true};
        assert(re_doc_stream_fragment(active, 0, collect_raw, &raw) == ESP_ERR_NOT_SUPPORTED && raw.calls == 1);
        assert(re_doc_stream_fragment(active, book_chapter_count(), collect_raw, &raw) == ESP_ERR_INVALID_ARG);
        for (size_t f = 0; f < chapter_alloc_calls; ++f) {
            raw = (raw_test_t){0}; calls = 0; fail_at = (long)f;
            assert(re_doc_stream_fragment(active, 0, collect_raw, &raw) == ESP_ERR_NO_MEM);
            fail_at = -1;
            assert(!raw.calls && capacity(snapshot()) == live);
        }
        failures += chapter_alloc_calls;
        re_arena_t dom_arena;
        re_arena_init(&dom_arena, RE_ARENA_BLOCK_SMALL, RE_ARENA_CHAPTER_BUDGET, 0);
        re_dom_t *dom = NULL;
        bool found_text = false;
        for (uint32_t frag = 0; frag < re_doc_count(active); ++frag) {
            esp_err_t parsed = re_html_load(&dom_arena, active, frag, &dom);
            if (parsed != ESP_OK) fprintf(stderr, "DOM: %s fragment %u error %d\n", argv[streams[i]], (unsigned)frag, (int)parsed);
            assert(parsed == ESP_OK && re_dom_count(dom));
            if (re_dom_text_bytes(dom)) { found_text = true; break; }
            re_arena_reset(&dom_arena);
        }
        if (!found_text) fprintf(stderr, "DOM: no visible text in %s\n", argv[streams[i]]);
        assert(found_text);
        if (streams[i] == 2 || streams[i] == 5) {
            bool is_epub = streams[i] == 2;
            const char *href = is_epub ? "../styles/example.css" : "kindle:flow:0001?mime=text/css";
            raw = (raw_test_t){0};
            assert(re_doc_stream_resource(active, 0, href, 1, collect_raw, &raw) == ESP_ERR_INVALID_SIZE && !raw.calls);
            assert(re_doc_stream_resource(active, 0, "https://invalid.example/bad.css", 2048, collect_raw, &raw)
                == ESP_ERR_NOT_FOUND && !raw.calls);
            assert(re_doc_stream_resource(active, 0, href, 2048, collect_raw, &raw) == ESP_OK && raw.total < sizeof(raw.data));
            assert(strstr((const char *)raw.data, is_epub ? "font-family:Example" : "text-align: center"));
            re_css_t *css = re_css_create(&dom_arena);
            re_css_styles_t *styles = NULL;
            assert(css && re_css_add_dom(css, active, 0, dom) == ESP_OK);
            assert(re_css_compute(&dom_arena, css, dom, NULL, &styles) == ESP_OK);
            if (is_epub) assert(re_css_style(styles, re_dom_body(dom))->value[RE_CSS_FONT_FAMILY] == (int32_t)re_css_family_key("Example", 7));
        }
        if (streams[i] >= 10) {
            assert(re_dom_node(dom, 1)->tag == RE_TAG_TEXT);
            const char *literal = re_dom_text(dom, 1);
            assert(literal && !memcmp(literal, "Literal <tag> &amp; Café €", strlen("Literal <tag> &amp; Café €")));
        }
        re_arena_reset(&dom_arena);
        assert(capacity(snapshot()) == live);
        closed();
    }
    re_doc_t one = {0}, two = {0};
    assert(re_doc_open(&one, argv[1], select_test) == ESP_OK);
    assert(re_doc_open(&two, argv[10], select_test) == ESP_OK);
    assert(one.state != two.state && re_doc_count(&one) == 2 && re_doc_count(&two) == 2);
    assert(re_doc_open(&one, argv[15], select_test) == ESP_ERR_NOT_SUPPORTED);
    assert(!one.state && !re_doc_count(&one) && re_doc_offset(&two, 1) == 96 * 1024);
    re_doc_close(&one); re_doc_close(&two); assert(!live);
    assert(book_open("/tmp/source-memory-missing.unknown")==ESP_ERR_NOT_SUPPORTED);closed();
    printf("PASS: 100 real TXT/EPUB/MOBI/AZW3 open/parse/navigation/close cycles, %zu allocation-failure points, allocation capacities, live-base-only queries and repeated zero exit\n",failures);
}
