/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：验证章节 HTML 解析、边界和分配失败。
 * English: Verify chapter HTML parsing, bounds and allocation failures.
 * 冻结：仅供宿主测试。/ Frozen: Host tests only.
 */
#include <assert.h>
#include "reader_flow_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "html_text.h"
#include "../main/reader_engine/re_legacy_text.h"
int html_test_fail_after = -1;
// 宿主替身字体表：A 映射到槽 1、B 映射到槽 2，其余名字当作书里没有。
// Host stand-in face table: A maps to slot 1, B to slot 2, every other name is absent.
static uint8_t resolve_faces(void* ctx, const char* family, size_t len) {
    (void)ctx;
    if (len == 1 && family[0] == 'A') return 1;
    if (len == 1 && family[0] == 'B') return 2;
    return 0;
}
typedef struct {
    unsigned resolves,observed,binds;
    bool all_unavailable;
} binding_fixture_t;
static uint8_t collect_faces(void *ctx,const char *family,size_t len) {
    binding_fixture_t *state=ctx;
    assert(!state->binds);
    ++state->resolves;
    return resolve_faces(NULL,family,len);
}
static void observe_faces(void *ctx,uint32_t candidates) {
    binding_fixture_t *state=ctx;
    assert(!state->binds && candidates);
    ++state->observed;
}
static void bind_faces(void *ctx,uint8_t slots[HTML_FONT_CANDIDATE_MASK+1u]) {
    binding_fixture_t *state=ctx;
    assert(!state->binds++ && state->resolves && state->observed);
    if (!state->all_unavailable) slots[2]=2;
}
static uint8_t resident_faces(void *ctx,const char *family,size_t len) {
    (void)ctx;
    return len==1 && family[0]=='B' ? 2 : 0;
}
static html_text_t parse_faces(const char* html, const char* css, const char* expected) {
    html_text_t out = {0};
    html_font_map_t fonts = { .resolve = resolve_faces, .ctx = NULL };
    assert(html_to_flow_with_css_target(html, strlen(html), css, strlen(css), &fonts,
                                           NULL, SIZE_MAX, NULL, &out) == ESP_OK);
    assert(out.utf8 != NULL && out.len == strlen(expected));
    assert(strcmp(out.utf8, expected) == 0);
    return out;
}
// 每个块的 run 必须从块首起、首尾相接、正好铺满整块；否则排版会漏字或把上一段的
// 字体串到下一段。零 run 表示整块走系统字体，不参与覆盖检查。
// A block's runs must start at its first byte, abut, and exactly cover it, or layout would
// skip text or bleed one span's face into the next. Zero runs means the block is entirely on
// the system face and has nothing to cover.
static void assert_runs_cover(const html_text_t* t) {
    size_t next=0;
    for (size_t i=0;i<t->count;++i) {
        size_t at=t->slice_blocks[i].start;
        const size_t end=html_span_end(&t->slice_blocks[i]);
        if (next==t->run_count || t->runs[next].offset>=end) continue;
        while (next<t->run_count && t->runs[next].offset<end) {
            const html_run_t *run=&t->runs[next++];
            assert(run->offset==at && run->len);
            at+=run->len;
        }
        assert(at==end);
    }
    assert(next==t->run_count);
}
static html_text_t parse(const char* html, const char* expected) {
    html_text_t out = {0};
    assert(html_to_flow(html, strlen(html), &out) == ESP_OK);
    assert(out.utf8 != NULL && out.len == strlen(expected));
    assert(strcmp(out.utf8, expected) == 0);
    for (size_t i = 0; i < out.count; ++i) {
        assert(html_span_end(&out.slice_blocks[i])>out.slice_blocks[i].start);
        assert(html_span_end(&out.slice_blocks[i])<=out.len);
        if (i) assert(out.slice_blocks[i].start==html_span_end(&out.slice_blocks[i-1])+1);
    }
    return out;
}
int main(void) {
    html_text_t invalid={0};
    assert(html_to_flow("<p>A\0B</p>",10,&invalid)==ESP_ERR_INVALID_RESPONSE);
    assert(!invalid.utf8);
    assert(html_to_flow("<p>A\xed\xa0\x80",7,&invalid)==ESP_ERR_INVALID_RESPONSE);
    assert(!invalid.utf8);
    html_text_t t = parse("<HEAD><title>隐</title><style>x</style></HEAD><div><div></div><H1>标题 <i>甲</i></H1><p>A  B\n C</p><div></div><p>乙<br/>丙</p></div>", "标题 甲\nA B C\n乙\n丙");
    assert(t.count == 4 && (t.slice_blocks[0].end_flags&HTML_FLOW_HEADING) && !(t.slice_blocks[1].end_flags&HTML_FLOW_HEADING));
    html_text_free(&t);
    // XHTML 兼容习惯：注释从完整起始符后扫描，空键后的下一个属性沿用旧跳字节规则。
    // XHTML compatibility: search comments past the whole opener and preserve the old step after a bare key.
    t = parse("<body>A<!-->hidden -->B<a flag href='discard'>C</a>"
              "<p id='x>y'>D<img src='q&#x1F30A;&amp;.png'/></p>", "ABC\nD\n￼");
    size_t legacy_offset = SIZE_MAX;
    assert(!t.link_count && html_text_find_anchor(&t, "x>y", 3, &legacy_offset) && legacy_offset == 4);
    assert(t.image_count == 1 && !strcmp(t.images[0], "q🌊&.png"));
    html_text_free(&t);
    t = parse("<body><nav><p><a href='#one'>第一章 起点</a></p></nav>"
              "<div role='doc-toc'><h2>第二章 继续</h2></div>"
              "<section epub:type='copyright'><h1>作者资料</h1></section>"
              "<h1 id='one'><a id='anchor'/><span>第一章 起点</span></h1><p>真正正文</p></body>",
              "第一章 起点\n第二章 继续\n作者资料\n第一章 起点\n真正正文");
    assert(t.count == 5 && (t.slice_blocks[0].end_flags&HTML_SLICE_LINKED) && (t.slice_blocks[0].end_flags&HTML_SLICE_AUX));
    assert(html_span_level(&t.slice_blocks[1]) == 2 && (t.slice_blocks[1].end_flags&HTML_SLICE_AUX));
    assert((t.slice_blocks[2].end_flags&HTML_SLICE_AUX) && html_span_level(&t.slice_blocks[2]) == 1);
    assert(!(t.slice_blocks[3].end_flags&HTML_SLICE_LINKED) && !(t.slice_blocks[3].end_flags&HTML_SLICE_AUX) && html_span_level(&t.slice_blocks[3]) == 1);
    assert(!html_span_level(&t.slice_blocks[4]) && !(t.slice_blocks[4].end_flags&HTML_SLICE_AUX));
    html_text_free(&t);
    t = parse("<h1>第一章 <a href='#note'>注</a> 起点</h1><p>正文<a href='#note'>注</a>继续</p>",
              "第一章 注 起点\n正文注继续");
    assert(!(t.slice_blocks[0].end_flags&HTML_SLICE_LINKED) && !(t.slice_blocks[1].end_flags&HTML_SLICE_LINKED));
    html_text_free(&t);
    t = parse("a<script>if(a < b){x='<p>fake</p>'}</script><style>p{content:'<x>'}</style><!-- hidden > -->b", "ab");
    html_text_free(&t);
    t = parse("<head><script>var x='</head>';</script><title>hidden</title></head><p>visible</p>", "visible");
    html_text_free(&t);
    t = parse("a<script><!-- raw JS without a comment close </script>b", "ab");
    html_text_free(&t);
    t = parse("<script>const s = '<!--';</script><p>ok</p>", "ok");
    html_text_free(&t);
    t = parse("<head><style>p:before{content:'<!-- </head>'}</style><title>hidden</title></head><p>ok</p>", "ok");
    html_text_free(&t);
    t = parse("a<3 and 2 > 1", "a<3 and 2 > 1");
    html_text_free(&t);
    t = parse("<p title='x > y'> &amp; &lt; &gt; &quot; &apos; &nbsp; &#20013; &#x1F600; </p>", "& < > \" ' 中 😀");
    html_text_free(&t);
    t = parse("<h2>two</h2><h3>three</h3><h4>four</h4><li>x</li><tr>y</tr><hr><blockquote>z</blockquote>", "two\nthree\nfour\nx\ny\nz");
    assert(t.count == 6 && (t.slice_blocks[0].end_flags&HTML_FLOW_HEADING) && (t.slice_blocks[1].end_flags&HTML_FLOW_HEADING) && !(t.slice_blocks[2].end_flags&HTML_FLOW_HEADING));
    html_text_free(&t);
    t = parse("<style>body{margin-bottom: .5em} p{ text-indent:2em; margin-top:8px } .center{text-align:center}</style>"
              "<p class='center'>甲</p><p style='text-align:right; margin-bottom:25%'>乙</p>", "甲\n乙");
    assert(t.count == 2);
    assert(fixture_style(&t,0).align == 1 && fixture_style(&t,0).indent == 200);
    assert(fixture_style(&t,0).before == 50 && fixture_style(&t,0).after == 50);
    assert(fixture_style(&t,1).align == 2 && fixture_style(&t,1).indent == 200);
    assert(fixture_style(&t,1).after == 25);
    html_text_free(&t);
    t = parse("<p>前</p><img src='data:image/png;base64,x' data-src='../图&amp;文.png'/>"
              "<svg:image xlink:href='../svg.png'/><object data='../obj.png'/>",
              "前\n￼\n￼\n￼");
    assert(t.image_count == 3 && !strcmp(t.images[0], "../图&文.png") &&
           !strcmp(t.images[1], "../svg.png") && !strcmp(t.images[2], "../obj.png"));
    html_text_free(&t);
    // 后代、子元素、优先级和不支持的选择器不能扩散到普通正文。
    // Descendants, children, specificity and unsupported selectors never broaden to ordinary prose.
    t = parse("<style>body{background-image:url('base.png')}"
              "body.plate{background-position:top;/* placement */background-image:url('art.webp')}"
              "div{background-image:url('decoration.png')}</style>"
              "<body class='plate'><p>Caption</p><div>Text</div></body>", "￼\nCaption\nText");
    assert(t.image_count == 1 && !strcmp(t.images[0], "art.webp") && (fixture_style(&t,0).art-1) == 0);
    html_text_free(&t);
    t = parse("<style>body{background-image:url('base.png')}</style>"
              "<body style='background-image:none'><p>Text</p></body>", "Text");
    assert(!t.image_count); html_text_free(&t);
    t = parse("<body style=\"background-image:url('inline.webp')\"><p>Text</p></body>", "￼\nText");
    assert(t.image_count == 1 && !strcmp(t.images[0], "inline.webp")); html_text_free(&t);
    t = parse("<style>.js p{text-align:right}.js > p{text-align:center} p{text-align:left}"
              " .x:before p{text-align:right}.s + p{text-align:right}</style>"
              "<p>normal</p><div class='js'><p>direct</p><section><p>deep</p></section></div><p>tail</p>",
              "normal\ndirect\ndeep\ntail");
    assert(t.count==4&&fixture_style(&t,0).align==0&&fixture_style(&t,1).align==1&&fixture_style(&t,2).align==2&&fixture_style(&t,3).align==0);
    html_text_free(&t);
    t = parse("<style>#one p.x{text-align:right}.x{text-align:center}</style>"
              "<div id='one'><p class='x' style='text-align:left'>inline</p><p class='x'>scoped</p></div><p class='x'>outside</p>",
              "inline\nscoped\noutside");
    assert(fixture_style(&t,0).align==0&&fixture_style(&t,1).align==2&&fixture_style(&t,2).align==1);html_text_free(&t);
    // 最近的 section 条件未通过，回溯到更外层；兼容类不区分大小写，ID 严格区分。
    // Backtrack past the nearest section; legacy classes fold case while IDs remain exact.
    t = parse("<style>.OUTER > section p.BoDy{text-align:right}"
              ".OUTER > section > p.Body{margin-top:1em} #id p.Body{margin-bottom:1em}</style>"
              "<div class='outer' id='ID'><section><p class='body'>direct</p>"
              "<div><section><p class='BODY'>deep</p></section></div></section></div>", "direct\ndeep");
    assert(t.count==2&&fixture_style(&t,0).align==2&&fixture_style(&t,1).align==2);
    assert(fixture_style(&t,0).before==100&&!fixture_style(&t,1).before);
    assert(!fixture_style(&t,0).after&&!fixture_style(&t,1).after);
    html_text_free(&t);
    const char *scoped_oom="<style>.js p{text-align:right}</style><p>body</p>";
    html_test_fail_after=0;assert(html_to_flow(scoped_oom,strlen(scoped_oom),&t)==ESP_ERR_NO_MEM);
    assert(!t.utf8&&!t.count&&!t.slice_blocks);html_test_fail_after=-1;
    const char* external = ".center{text-align:center}";
    assert(html_to_flow_with_css("<p class='center'>甲</p>", strlen("<p class='center'>甲</p>"),
                                    external, strlen(external), &t) == ESP_OK);
    assert(t.count == 1 && fixture_style(&t,0).align == 1);
    html_text_free(&t);
    // 同一题头用 br 分开章号和章名时，两行保持居中与各自字体，正文仍左对齐。
    // A br splits the chapter label and name without losing centering or faces; prose stays left aligned.
    t = parse_faces("<div><img src='logo.png'/></div><h2 class='chapter-title'>"
                    "<span class='num'>第一章</span><br/> 山边小村</h2><p>正文</p>",
                    "h2.chapter-title{text-align:center;font-family:B;margin-top:0.5em;margin-bottom:1.8em}"
                    "h2.chapter-title .num{font-family:A}",
                    "￼\n第一章\n山边小村\n正文");
    assert(t.count == 4 && t.image_count == 1);
    assert((t.slice_blocks[1].end_flags&HTML_FLOW_HEADING) && (t.slice_blocks[2].end_flags&HTML_FLOW_HEADING));
    assert(html_span_level(&t.slice_blocks[1]) == 2 && html_span_level(&t.slice_blocks[2]) == 2);
    assert(fixture_style(&t,1).align == 1 && fixture_style(&t,2).align == 1);
    assert((t.slice_blocks[1].end_flags&HTML_FLOW_BREAK) && !(t.slice_blocks[2].end_flags&HTML_FLOW_BREAK));
    assert(fixture_style(&t,1).before == 50 && fixture_style(&t,1).after == 0);
    assert(fixture_style(&t,2).before == 0 && fixture_style(&t,2).after == 180);
    assert(!(t.slice_blocks[0].end_flags&HTML_FLOW_BREAK) && !(t.slice_blocks[3].end_flags&HTML_FLOW_BREAK));
    assert(t.runs[fixture_run_first(&t,1)].slot == 1);
    assert(t.runs[fixture_run_first(&t,2)].slot == 2);
    assert(!(t.slice_blocks[3].end_flags&HTML_FLOW_HEADING) && fixture_style(&t,3).align == 0);
    assert_runs_cover(&t);
    html_text_free(&t);
    t = parse("<p style='text-align:right;margin-top:1em;margin-bottom:1em'>"
              "甲<br>乙<BR />丙<br/>丁</p><p>正文</p>", "甲\n乙\n丙\n丁\n正文");
    assert(t.count == 5 && fixture_style(&t,4).align == 0);
    for (size_t i = 0; i < 4; ++i) assert(fixture_style(&t,i).align == 2);
    // 换行不加段后距；末行保留一次整段的段后距。/ Defer the paragraph margin until its final line.
    for (size_t i = 0; i < 3; ++i)
        assert((t.slice_blocks[i].end_flags&HTML_FLOW_BREAK) && fixture_style(&t,i).after == 0);
    for (size_t i = 1; i < 4; ++i) assert(fixture_style(&t,i).before == 0);
    assert(!(t.slice_blocks[3].end_flags&HTML_FLOW_BREAK) && fixture_style(&t,3).after == 100);
    assert(!(t.slice_blocks[4].end_flags&HTML_FLOW_BREAK));
    html_text_free(&t);
    t = parse("<p style='margin-bottom:1em'>甲<br/><br/></p><p>乙</p>", "甲\n乙");
    assert(t.count == 2 && !(t.slice_blocks[0].end_flags&HTML_FLOW_BREAK) && fixture_style(&t,0).after == 100);
    html_text_free(&t);
    t = parse("<p style='margin-bottom:1em'>甲<br/><img src='a.png'/>乙</p>", "甲\n￼\n乙");
    assert(t.count == 3 && !(t.slice_blocks[0].end_flags&HTML_FLOW_BREAK) && !(t.slice_blocks[1].end_flags&HTML_FLOW_BREAK));
    assert(fixture_style(&t,0).after == 100 && (fixture_style(&t,1).art-1) == 0);
    html_text_free(&t);
    t = parse("  <div><div> </div></div><br><hr> ", "");
    assert(t.count == 0);
    html_text_free(&t);
    t = parse("a &unknown; &amp b < 3", "a &unknown; &amp b < 3");
    html_text_free(&t);
    t = parse("&#0; &#xD800; &#x110000;", "� � �");
    html_text_free(&t);
    assert(html_to_flow(NULL, 0, &t) == ESP_OK && t.count == 0);
    html_text_free(&t);
    assert(html_to_flow(NULL, 1, &t) == ESP_ERR_INVALID_ARG);
    assert(html_to_flow("x", HTML_TEXT_MAX_BYTES + 1, &t) == ESP_ERR_INVALID_SIZE);
    assert(html_to_flow("\xe7\x94", 2, &t) != ESP_OK && !t.utf8 && !t.slice_blocks);
    assert(html_to_flow("<p title='unterminated", 22, &t) == ESP_ERR_INVALID_RESPONSE);
    char* large = malloc(HTML_TEXT_MAX_BYTES);
    memset(large, 'x', HTML_TEXT_MAX_BYTES);
    assert(html_to_flow(large, HTML_TEXT_MAX_BYTES, &t) == ESP_OK);
    assert(t.len == HTML_TEXT_MAX_BYTES && t.count == 1 && t.utf8[t.len] == 0);
    html_text_free(&t);
    free(large);
    size_t n = HTML_TEXT_MAX_BLOCKS + 1;
    char* many = malloc(n * 8 + 1);
    for (size_t i = 0; i < n; ++i) memcpy(many + i * 8, "<p>x</p>", 8);
    assert(html_to_flow(many, (n - 1) * 8, &t) == ESP_OK && t.count == HTML_TEXT_MAX_BLOCKS);
    html_text_free(&t);
    assert(html_to_flow(many, n * 8, &t) == ESP_ERR_INVALID_SIZE);
    assert(!t.utf8 && !t.slice_blocks && t.count == 0);
    free(many);
    for (int i = 0; i < 2; ++i) {
        html_test_fail_after = i;
        assert(html_to_flow("<p>test</p>", 11, &t) == ESP_ERR_NO_MEM);
        assert(!t.utf8 && !t.slice_blocks);
    }
    html_test_fail_after = -1;
    html_text_free(&t);

    // ---- 书内字体的 run 表 / Embedded-face runs ----
    // 没有字体映射时完全不记 run：没有内嵌字体的书不该多花这份内存。
    // No face map means no runs at all: a book without embedded faces pays nothing.
    t = parse("<p>甲<span class='num'>12</span>乙</p>", "甲12乙");
    assert(t.run_count == 0 && fixture_run_count(&t,0) == 0 && t.runs == NULL);
    html_text_free(&t);

    // 类选择器换字体：三段槽位 0/1/0，字节区间正好铺满整块。
    // A class switches the face: three spans on slots 0/1/0 covering the block exactly.
    t = parse_faces("<p>甲<span class='num'>12</span>乙</p>", ".num{font-family:\"A\"}", "甲12乙");
    assert(t.count == 1 && fixture_run_count(&t,0) == 3);
    assert(t.runs[0].slot == 0 && t.runs[0].offset == 0 && t.runs[0].len == 3);
    assert(t.runs[1].slot == 1 && t.runs[1].offset == 3 && t.runs[1].len == 2);
    assert(t.runs[2].slot == 0 && t.runs[2].offset == 5 && t.runs[2].len == 3);
    assert_runs_cover(&t);
    html_text_free(&t);

    // 行内 style 属性同样生效，family 列表取第一个认得出来的名字。
    // An inline style attribute counts too, and a family list takes the first known name.
    t = parse_faces("<p>甲<span style='font-family:Missing, \"B\", serif'>1</span>乙</p>", "", "甲1乙");
    assert(fixture_run_count(&t,0) == 3 && t.runs[1].slot == 2);
    assert_runs_cover(&t);
    html_text_free(&t);

    // 嵌套继承：内层没声明就沿用外层，闭标签回退到外层。
    // Nesting inherits: an inner level without a declaration keeps its parent's, and a close
    // tag restores it.
    t = parse_faces("<p><span class='a'>甲<span class='b'>乙</span>丙</span>丁</p>",
                    ".a{font-family:A}.b{font-family:B}", "甲乙丙丁");
    assert(fixture_run_count(&t,0) == 4);
    assert(t.runs[0].slot == 1 && t.runs[1].slot == 2 &&
           t.runs[2].slot == 1 && t.runs[3].slot == 0);
    assert_runs_cover(&t);
    html_text_free(&t);

    // body 字体是继承的默认值，不能覆盖内层容器；之后的普通段落仍继承 body。
    // The body face is inherited, not reapplied over a nested container; the next paragraph still inherits body.
    t = parse_faces("<body><div class='verse'><p>甲<span>乙</span></p></div><p>丙</p></body>",
                    "body{font-family:A;text-align:center}.verse{font-family:B}", "甲乙\n丙");
    assert(t.count == 2 && fixture_style(&t,0).align == 1 && fixture_style(&t,1).align == 1);
    assert(fixture_run_count(&t,0) == 1 && t.runs[fixture_run_first(&t,0)].slot == 2);
    assert(fixture_run_count(&t,1) == 1 && t.runs[fixture_run_first(&t,1)].slot == 1);
    assert_runs_cover(&t);
    html_text_free(&t);

    // 每块的 run 从自己的块首重新开始，上一段的字体不跨段。
    // Each block restarts its runs at its own first byte; a face never spans blocks.
    t = parse_faces("<p><span class='a'>甲</span></p><p>乙<span class='a'>丙</span></p>",
                    ".a{font-family:A}", "甲\n乙丙");
    assert(t.count == 2);
    assert(fixture_run_count(&t,0) == 1 && t.runs[0].slot == 1 && t.runs[0].len == 3);
    assert(fixture_run_count(&t,1) == 2 && t.runs[1].slot == 0 && t.runs[2].slot == 1);
    assert_runs_cover(&t);
    html_text_free(&t);

    // A 缺失时 A,B 与 B 必须合并；链接、行断点和图片的旧坐标不可变化。
    // Without A, A,B and B must merge; keep the original coordinates for links, breaks and art.
    const char* once_html="<body><p id='start'>甲<a href='#fn1' epub:type='noteref'>"
        "<img src='icon.png'/></a><span style='font-family:B'>乙</span>"
        "<span style='font-family:A'>丙</span>丁<br/>戊</p><img src='real.png'/></body>";
    const char* once_css="body{font-family:A,B}";
    const html_font_map_t ready={.resolve=resident_faces};
    html_text_t expected={0};size_t old_at=SIZE_MAX;
    assert(html_to_flow_with_css_target(once_html,strlen(once_html),once_css,strlen(once_css),&ready,
                                          "start",SIZE_MAX,&old_at,&expected)==ESP_OK);
    assert(expected.count==3 && expected.image_count==1 && expected.link_count==1 && expected.anchor_count==1);
    assert(fixture_run_count(&expected,0)==3 && fixture_run_count(&expected,1)==1 && !fixture_run_count(&expected,2));
    for(unsigned mode=0;mode<4;++mode){
        binding_fixture_t state={.all_unavailable=mode==1};
        const html_font_map_t map={.resolve=collect_faces,.observe=observe_faces,.bind=bind_faces,.ctx=&state};
        if(mode==2)html_test_fail_after=-96;
        if(mode==3)html_test_fail_after=-(int)(64*sizeof(html_run_t));
        size_t at=SIZE_MAX;
        assert(html_to_flow_with_css_target(once_html,strlen(once_html),once_css,strlen(once_css),&map,
                                              "start",SIZE_MAX,&at,&t)==ESP_OK);
        html_test_fail_after=-1;
        assert(state.observed && state.resolves && state.binds==(mode!=2));
        assert(at==old_at && t.len==expected.len && !strcmp(t.utf8,expected.utf8));
        assert(t.count==expected.count && t.anchor_count==1 && t.link_count==1 && t.image_count==1);
        assert(!memcmp(t.slice_blocks,expected.slice_blocks,t.count*sizeof(*t.slice_blocks)));
        assert(t.links[0].offset==expected.links[0].offset && t.links[0].len==expected.links[0].len && t.links[0].image_noteref);
        assert(!strcmp(t.images[0],expected.images[0]));
        if (mode==0) {
            assert(t.run_count==expected.run_count);
            for (size_t j=0;j<t.run_count;++j)
                assert(t.runs[j].offset==expected.runs[j].offset && t.runs[j].len==expected.runs[j].len && t.runs[j].slot==expected.runs[j].slot);
            assert_runs_cover(&t);
        } else assert(!t.runs && !t.run_count);
        html_text_free(&t);
    }
    html_text_free(&expected);

    // 绝对字体坐标不能挤占候选缓冲：每段两个字形区间，刚好覆盖整章区间上限。
    // Absolute face offsets must not shrink the candidate budget. Two runs per paragraph fill the chapter limit.
    static const char dense_row[]="<p>"
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
        "<span class='b'>b</span></p>";
    const size_t dense_len=(sizeof(dense_row)-1)*HTML_TEXT_MAX_BLOCKS;
    char *dense_html=malloc(dense_len);
    assert(dense_html);
    for (size_t i=0;i<HTML_TEXT_MAX_BLOCKS;++i)
        memcpy(dense_html+i*(sizeof(dense_row)-1),dense_row,sizeof(dense_row)-1);
    binding_fixture_t dense={0};
    const html_font_map_t dense_map={.resolve=collect_faces,.observe=observe_faces,.bind=bind_faces,.ctx=&dense};
    const char *dense_css=".b{font-family:B}";
    assert(html_to_flow_with_css_target(dense_html,dense_len,dense_css,strlen(dense_css),&dense_map,NULL,SIZE_MAX,NULL,&t)==ESP_OK);
    assert(t.count==HTML_TEXT_MAX_BLOCKS && t.run_count==HTML_RUN_MAX && dense.binds==1);
    assert(t.runs[t.run_count-1].slot==2 && t.runs[t.run_count-1].offset==t.len-1);
    assert_runs_cover(&t);
    html_text_free(&t);
    free(dense_html);
    puts("PASS: absolute font intervals keep the 32768-run budget across 16384 paragraphs");

    // 让一个中途扩容失败，验证前面已记录的候选也不进入公开槽表。
    // Fail a later growth allocation and verify earlier candidate IDs cannot escape as published slots.
    char spans[4096]="<p>";
    for (unsigned i=0;i<66;++i) strcat(spans,"<span style='font-family:A'>a</span>b");
    strcat(spans,"</p>");
    binding_fixture_t pressure={0};
    const html_font_map_t pressure_map={.resolve=collect_faces,.observe=observe_faces,.bind=bind_faces,.ctx=&pressure};
    html_test_fail_after=-192;
    assert(html_to_flow_with_css_target(spans,strlen(spans),NULL,0,&pressure_map,NULL,SIZE_MAX,NULL,&t)==ESP_OK);
    html_test_fail_after=-1;
    assert(pressure.observed==66 && !pressure.binds && t.count==1 && t.len==132 && !t.runs && !fixture_run_count(&t,0));
    html_text_free(&t);

    // @font-face 里的 font-family 在给字体本身命名，不是给正文选字体；认不出的名字同理。
    // 两者都不该白建 run 表，否则每个块都要多记一段。
    // A font-family inside @font-face names the face rather than selecting one for body text,
    // and an unknown name selects nothing. Neither should build a run table, or every block
    // would carry a useless span.
    t = parse_faces("<p>甲</p>", "@font-face{font-family:\"A\";src:url(a.ttf)}", "甲");
    assert(t.run_count == 0 && t.runs == NULL);
    html_text_free(&t);
    t = parse_faces("<p>甲</p>", ".z{font-family:Missing}", "甲");
    assert(t.run_count == 0 && t.runs == NULL);
    html_text_free(&t);

    // 正文锚点保留精确字节；URI 解码仍有界。
    // Keep exact body-anchor bytes and bounded URI decoding.
    char uri_out[64];
    assert(re_legacy_link_path("part%301.html&amp;a%20b",23,uri_out,sizeof(uri_out)) && !strcmp(uri_out,"part01.html&a b"));
    assert(!re_legacy_link_path("abcdef",6,uri_out,4) && !re_legacy_link_path("a%00b",5,uri_out,sizeof(uri_out)));
    assert(re_legacy_fragment_id("",uri_out,sizeof(uri_out),false) && !*uri_out);
    assert(!re_legacy_fragment_id("",uri_out,sizeof(uri_out),true));
    assert(re_legacy_fragment_id("a%0Ab",uri_out,sizeof(uri_out),false) && !strcmp(uri_out,"a\nb"));
    assert(!re_legacy_fragment_id("a%0Ab",uri_out,sizeof(uri_out),true));
    assert(re_legacy_fragment_id("%25t",uri_out,sizeof(uri_out),true) && !strcmp(uri_out,"%t"));
    t = parse("<p>Body <a id='back'>[1]</a> prose.</p><p><a id='fn1'>[1]</a> 中文脚注正文。</p>",
              "Body [1] prose.\n[1] 中文脚注正文。");
    size_t off = SIZE_MAX;
    assert(html_text_find_anchor(&t,"back",4,&off) && off>t.slice_blocks[0].start && off<(html_span_end(&t.slice_blocks[0])-t.slice_blocks[0].start));
    assert(html_text_find_anchor(&t,"fn1",3,&off) && off==t.slice_blocks[1].start);
    html_text_free(&t);

    // 图名无关：同一张图仅在书内脚注链接里才是行内标记，显式文字优先。
    // The same icon becomes inline only inside a local note reference; authored text wins.
    t = parse("<p>A <a class='tag duokan-footnote' href='#fo12'><span><img src='n.png'></span></a>B"
              "<a epub:type='noteref' href='notes.xhtml#detail'><img src='n.png'></a>"
              "<a role='doc-noteref' href='#fo3'><img src='n.png'>注三</a></p>"
              "<a href='#figure'><img src='n.png'></a><img src='n.png'>"
              "<a class='not-duokan-footnote' href='#fo4'><img src='n.png'></a>"
              "<a class='duokan-footnote' href='https://example.org/#fo5'><img src='n.png'></a>",
              "A [12]B[*]注三\n\ufffc\n\ufffc\n\ufffc\n\ufffc");
    assert(t.image_count == 4 && t.count == 5 && t.link_count == 6);
    assert(t.links[0].offset == 2 && t.links[0].len == 4 && t.links[0].image_noteref);
    assert(t.links[1].image_noteref && t.links[2].image_noteref);
    for (size_t i = 3; i < t.link_count; ++i) assert(!t.links[i].image_noteref);
    html_text_free(&t);

    puts("html_text_host_test: PASS");
}
