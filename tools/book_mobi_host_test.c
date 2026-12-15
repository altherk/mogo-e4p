/* SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：包含后端以核对原始记录，不向固件暴露测试接口。
 * English: Include the backend for raw-record checks without exposing firmware test APIs.
 */
#include "../main/book/book_mobi.c"
#include "../main/book/book_kf8_markup.h"
#include <assert.h>
#include "reader_flow_fixture.h"
#include <unistd.h>
#include <sys/stat.h>

static int cache_mkdir(const char *path, mode_t mode) {
    if (!strcmp(path, "/sdcard/.readpico") || !strcmp(path, "/sdcard/.readpico/index")) return 0;
    return mkdir(path, mode);
}
#define mkdir cache_mkdir
#include "../main/book/book_index_cache.c"
#undef mkdir

static void codec_test(void) {
    uint8_t out[32]; size_t n;
    const uint8_t bad[][2] = {{0x80,0}, {0x80,8}, {3,'x'}};
    for (size_t i = 0; i < sizeof(bad)/sizeof(*bad); ++i) {
        n = sizeof(out); assert(!mobi_codec_palmdoc(out, &n, bad[i], 2));
    }
    const uint8_t overlap[] = {'a',0x80,0x0a,0xc1};
    n = sizeof(out); assert(mobi_codec_palmdoc(out, &n, overlap, sizeof(overlap)));
    assert(n == 8 && !memcmp(out, "aaaaaa A", 8));
    n = 2; assert(!mobi_codec_palmdoc(out, &n, overlap, sizeof(overlap)));
    puts("PASS: bounded PalmDOC literals, overlap, invalid distance, truncated input and output cap");
}

static void lexer_test(void) {
    // Palm 容许裸属性后正常取值，`<!-->` 封闭短注释；保留原始标签长度。
    // Palm reads past bare keys, accepts the short comment, and preserves raw token lengths.
    const char raw[] = "<!--><   A flag href='a>b' filepos=>Body";
    const char *value = NULL;
    size_t len = 0;
    mobi_token_t t;
    assert(book_mobi_token(raw, sizeof(raw)-1, false, &t) == 5 && t.tag && t.comment);
    const char *tag = raw + 5;
    const size_t span = (size_t)(strstr(tag,"Body") - tag);
    assert(book_mobi_token(tag, sizeof(raw)-6, false, &t) == span && !strcmp(t.name,"a"));
    assert(book_mobi_attr(&t,"href",&value,&len) && len == 3 && !memcmp(value,"a>b",len));
    assert(book_mobi_attr(&t,"FILEPOS",&value,&len) && !len && value == tag + span - 1);
    assert(!book_mobi_token(tag, span-1, false, &t));
    assert(book_mobi_token(tag, span-1, true, &t) == span-1 && t.comment);
}

size_t book_palm_test_heap_calls, book_palm_test_heap_fail_at = SIZE_MAX, book_palm_test_heap_max = SIZE_MAX;

static void normalization_allocation_test(void) {
    char *const raw = malloc(4096 * 64);
    assert(raw);
    for (unsigned cp1252=0; cp1252<2; ++cp1252) {
        const char *row=cp1252?"<p>Caf\xe9 \x80 <i>x</i><br/> Tail</p>":"<p>Café € <i>x</i><br/> Tail</p>";
        const size_t span=strlen(row), rows=4096, len=span*rows;
        assert(span<=64);
        const uint32_t enc=cp1252?1252:65001;
        for (size_t i=0; i<rows; ++i) memcpy(raw+span*i,row,span);
        html_text_t t={0}, baseline={0};
        size_t direct_calls=0;
        if (!cp1252) {
            book_palm_test_heap_calls=0;
            assert(html_to_flow(raw,len,&baseline)==ESP_OK);
            direct_calls=book_palm_test_heap_calls;
        }
        book_palm_test_heap_calls=0;
        assert(book_mobi_project_validated(raw,len,0,enc,8,32,NULL,SIZE_MAX,NULL,&t,false)==ESP_OK);
        assert(book_palm_test_heap_calls<96 && t.count==rows*2 && !memcmp(t.utf8,"Café € x\nTail",strlen("Café € x\nTail")));
        if (!cp1252) {
            assert(book_palm_test_heap_calls<=direct_calls+6 && t.len==baseline.len && t.count==baseline.count);
            assert(!memcmp(t.utf8,baseline.utf8,baseline.len+1));
        }
        html_text_free(&t);
        book_palm_test_heap_calls=0;
        assert(book_kf8_markup(raw,len,enc,8,32,UINT32_MAX,NULL,0,NULL,NULL,NULL,0,NULL,SIZE_MAX,NULL,&t)==ESP_OK);
        assert(book_palm_test_heap_calls<96 && t.count==rows*2 && !memcmp(t.utf8,"Café € x\nTail",strlen("Café € x\nTail")));
        if (!cp1252) {
            assert(book_palm_test_heap_calls<=direct_calls+6 && t.len==baseline.len && t.count==baseline.count);
            assert(!memcmp(t.utf8,baseline.utf8,baseline.len+1));
        }
        html_text_free(&t);
        html_text_free(&baseline);
    }
    free(raw);
    puts("PASS: MOBI6/KF8 UTF-8 and CP1252 replay use bounded scratch and preserve projected text");
}

static void borrowed_markup_test(void) {
    const char html[]="\xef\xbb\xbf<p class=lead id=landing>First &amp; second</p><p><a href='#landing'>Goto</a></p>";
    const char css[]=".lead{text-align:right;margin-bottom:2em}";
    const char plain_art[]="<p>Caption</p><img src='local.png'/><p>Body</p>";
    const char invalid[]="<p>visible</p><!--\xc0\x80 ignored -->";
    const char nul[]="<p>text</p><span id='before\0after'>x</span>";
    const char *bad[]={invalid,nul};
    const size_t sizes[]={sizeof(invalid)-1,sizeof(nul)-1};
    html_text_t baseline={0}, out={0};
    size_t direct=SIZE_MAX,offset=SIZE_MAX;
    assert(html_to_flow_with_css_target(html,sizeof(html)-1,css,sizeof(css)-1,NULL,"landing",SIZE_MAX,&direct,&baseline)==ESP_OK);
    assert(book_kf8_markup(html,sizeof(html)-1,65001,8,32,UINT32_MAX,NULL,0,NULL,NULL,css,sizeof(css)-1,
                           "landing",SIZE_MAX,&offset,&out)==ESP_OK);
    assert(offset==direct && !strcmp(out.utf8,baseline.utf8) && out.count==2 && fixture_style(&out,0).align==fixture_style(&baseline,0).align);
    assert(out.link_count==baseline.link_count && out.anchor_count==baseline.anchor_count);
    html_text_free(&out);
    html_text_free(&baseline);
    book_palm_test_heap_calls=0;
    assert(html_to_flow(plain_art,sizeof(plain_art)-1,&baseline)==ESP_OK);
    const size_t direct_calls=book_palm_test_heap_calls;
    for (unsigned kf8=0;kf8<2;++kf8) {
        book_palm_test_heap_calls=0;
        const esp_err_t res=kf8?
            book_kf8_markup(plain_art,sizeof(plain_art)-1,65001,8,32,UINT32_MAX,NULL,0,NULL,NULL,NULL,0,NULL,SIZE_MAX,NULL,&out):
            book_mobi_project_validated(plain_art,sizeof(plain_art)-1,0,65001,8,32,NULL,SIZE_MAX,NULL,&out,false);
        assert(res==ESP_OK && book_palm_test_heap_calls<=direct_calls+6 && out.image_count==1);
        assert(!strcmp(out.images[0],baseline.images[0]) && !strcmp(out.utf8,baseline.utf8));
        html_text_free(&out);
    }
    html_text_free(&baseline);
    for (unsigned i=0;i<2;++i) {
        // 不得因跳过缓冲而接受 XML 投影会忽略的无效属性或注释。/ Skipping the copy must not accept invalid attributes or comments ignored by the projection.
        // MOBI6 的非法记录在主机真实 PDB 回放用例验证；已校验投影不接无效源。
        // Real PDB replay tests MOBI6 corruption; the validated projector does not accept unchecked input.
        assert(book_kf8_markup(bad[i],sizes[i],65001,8,32,UINT32_MAX,NULL,0,NULL,NULL,NULL,0,NULL,SIZE_MAX,
                               &offset,&out)==ESP_ERR_INVALID_RESPONSE);
        assert(!out.utf8 && offset==0);
    }
    puts("PASS: borrowed UTF-8 preserves BOM, CSS, explicit element anchors and strict validation outside visible text");
}

static void normalization_buffer_test(void) {
    book_palm_markup_buf_t b = {0};
    assert(book_palm_markup_append(&b,"<p>",3,HTML_TEXT_MAX_BYTES));
    const char legacy[]="\xe9\x80\xa0";
    assert(book_palm_markup_decode(&b,legacy,sizeof(legacy)-1,1252)==ESP_OK);
    assert(book_palm_markup_decode(&b,"中文",strlen("中文"),65001)==ESP_OK);
    assert(book_palm_markup_append(&b,"</p>",4,HTML_TEXT_MAX_BYTES));
    assert(!strcmp(b.s,"<p>é€ 中文</p>"));
    const size_t len=b.len, cap=b.cap;
    char *const chars=b.s;
    // 无效编码、截断标量或容量门槛都不能留下半个标签或字符。
    // An invalid codepage, truncated scalar or hard cap must not leave a partial tag or character.
    assert(book_palm_markup_decode(&b,"A\0B",3,1252)==ESP_ERR_INVALID_RESPONSE);
    assert(book_palm_markup_decode(&b,"\xe4\xb8",2,65001)==ESP_ERR_INVALID_RESPONSE);
    assert(book_palm_markup_decode(&b,"A",1,932)==ESP_ERR_NOT_SUPPORTED);
    assert(!book_palm_markup_append(&b,"X",1,len));
    char growth[4096]; memset(growth,'Z',sizeof(growth));
    book_palm_test_heap_fail_at=book_palm_test_heap_calls;
    assert(book_palm_markup_decode(&b,growth,sizeof(growth),1252)==ESP_ERR_NO_MEM);
    book_palm_test_heap_fail_at=SIZE_MAX;
    assert(b.s==chars && b.cap==cap && b.len==len && !strcmp(b.s,"<p>é€ 中文</p>"));
    // 碎片化宿主夹具仅容实际长度，不容倍增预留。/ The pressure fixture admits the exact size but not speculative slack.
    book_palm_test_heap_max=len+sizeof(growth)+1;
    assert(book_palm_markup_decode(&b,growth,sizeof(growth),1252)==ESP_OK);
    assert(b.cap==book_palm_test_heap_max && b.len+1==b.cap && b.s[b.len-1]=='Z' && b.s[b.len]==0);
    book_palm_test_heap_max=SIZE_MAX;
    free(b.s);
}

static void mapping_test(void) {
    const char *sources[] = {"<p>abc\xc3\xa9 &amp; tail</p>", "<p>abc\xe9 &amp; tail</p>"};
    for (size_t encoding = 0; encoding < 2; ++encoding) {
        const char *raw = sources[encoding];
        size_t entity = (size_t)(strstr(raw, "&amp;") - raw);
        size_t positions[] = {4, 6, 7, entity + 2, entity + 4, entity + 6};
        for (size_t j = 0; j < sizeof(positions)/sizeof(*positions); ++j) {
            html_text_t text = {0}; size_t offset = SIZE_MAX;
            assert(book_mobi_project_validated(raw, strlen(raw), 100, encoding ? 1252 : 65001,
                                     UINT32_MAX, 5, NULL, positions[j], &offset, &text,false) == ESP_OK);
            assert(!strcmp(text.utf8, "abc\xc3\xa9 & tail"));
            assert(offset < text.len && book_mobi_utf8(text.utf8 + offset, text.len - offset));
            if (positions[j] >= entity && positions[j] < entity + 5) {
                const char *landed = text.utf8 + offset;
                while (isspace((unsigned char)*landed)) ++landed;
                assert(*landed == '&');
            }
            html_text_free(&text);
        }
    }
    const char *raw = "<p>abcdef</p><a filepos=4>x</a><a filepos=5>y</a><a filepos=6>z</a>";
    html_text_t text = {0};
    assert(book_mobi_project_validated(raw, strlen(raw), 0, 65001, UINT32_MAX, 5, NULL, SIZE_MAX, NULL, &text,false) == ESP_OK);
    assert(text.anchor_count == 3);
    for (size_t i = 0; i < 3; ++i) assert(text.utf8[text.anchors[i].offset] == 'b' + (int)i);
    html_text_free(&text);
    puts("PASS: original-byte targets preserve UTF-8, CP1252, entities and adjacent anchors");
}

static void compare_palm_projection(const html_text_t *body,const html_text_t *reference) {
    assert(body->len==reference->len && !memcmp(body->utf8,reference->utf8,body->len+1));
    assert(body->count==reference->count && body->link_count==reference->link_count &&
        body->anchor_count==reference->anchor_count && body->image_count==reference->image_count);
    assert(body->change_count==reference->change_count);
    if (body->count) assert(!memcmp(body->slice_blocks,reference->slice_blocks,body->count*sizeof(*body->slice_blocks)));
    if (body->change_count) assert(!memcmp(body->changes,reference->changes,body->change_count*sizeof(*body->changes)));
    for (size_t i=0;i<body->link_count;++i) {
        const html_link_t *a=&body->links[i],*b=&reference->links[i];
        assert(a->offset==b->offset && a->len==b->len && a->href_len==b->href_len && a->image_noteref==b->image_noteref &&
            !memcmp(body->strings+a->href,reference->strings+b->href,a->href_len));
    }
    for (size_t i=0;i<body->anchor_count;++i) {
        const html_anchor_t *a=&body->anchors[i],*b=&reference->anchors[i];
        assert(a->offset==b->offset && a->id_len==b->id_len &&
            !memcmp(body->strings+a->id,reference->strings+b->id,a->id_len));
    }
    for (size_t i=0;i<body->image_count;++i) assert(!strcmp(body->images[i],reference->images[i]));
}

typedef struct { const char *raw; size_t len,chunk; } chunked_palm_t;

static esp_err_t read_chunked_palm(void *ctx,esp_err_t (*sink)(void *,const uint8_t *,size_t),void *sink_ctx) {
    const chunked_palm_t *in=ctx;
    for (size_t at=0;at<in->len;) {
        const size_t n=in->len-at<in->chunk?in->len-at:in->chunk;
        const esp_err_t err=sink(sink_ctx,(const uint8_t *)in->raw+at,n);
        if (err!=ESP_OK) return err;
        at+=n;
    }
    return ESP_OK;
}

static void chunked_projection_test(void) {
    static const char raw[]="\xef\xbb\xbf<head><!--x--><style>.x{text-align:right}</style></head>"
        "<p class=x><a filepos='0000000010'>Go</a> | 🫖 Café &amp; Tail</p><mbp:pagebreak/>"
        "<!-- <a filepos=1> --><p id=target>End<img recindex='2'/></p>";
    const size_t site=(size_t)(strstr(raw,"&amp;")-raw)+2;
    char text[sizeof(raw)];
    memcpy(text,raw,sizeof(raw));
    char pos[11];
    snprintf(pos,sizeof(pos),"%010u",(unsigned)site);
    memcpy(strstr(text,"0000000010"),pos,10);
    const size_t input_len=sizeof(raw)-1;
    html_text_t reference={0};
    size_t expected;
    assert(book_mobi_project_validated(text,input_len,0,65001,8,32,NULL,site,&expected,&reference,false)==ESP_OK);
    assert(reference.link_count==1 && reference.anchor_count==3 && reference.image_count==1);
    for (size_t n=1;n<=32;++n) {
        chunked_palm_t fixture={text,input_len,n};
        const book_palm_projection_t p={.read=read_chunked_palm,.source=&fixture,.len=input_len,.encoding=65001,
            .art={8,32,UINT32_MAX,false}};
        html_text_t result={0};
        size_t got;
        assert(book_palm_project(&p,NULL,site,&got,&result)==ESP_OK && got==expected);
        compare_palm_projection(&result,&reference);
        html_text_free(&result);
    }
    html_text_free(&reference);
    puts("PASS: one-byte through 32-byte Palm replay preserves BOM, styles, original sites, entities and art");
}

static void coordinate_projection_test(void) {
    const char *input[]={
        "<head><style>body {background-image:url(raster.png)}</style></head><body><h2>Café</h2>"
        "<p>Before &amp; after<br/> tail <a href='#foo'>label</a></p><img recindex='2'/><p name='foo'>The end</p></body>",
        "<head><style>body {background-image:url(raster.png)}</style></head><body><h2>Caf\xe9</h2>"
        "<p>Before &amp; after<br/> tail <a href='#foo'>label</a></p><img recindex='2'/><p name='foo'>The end</p></body>",
    };
    for (unsigned i=0;i<2;++i) {
        const char *raw=input[i];
        const size_t source=(size_t)(strstr(raw,"&amp;")-raw)+2;
        html_text_t legacy={0},projected={0};
        size_t before=0,after=0;
        const uint32_t encoding=i?1252:65001;
        assert(book_mobi_project_validated(raw,strlen(raw),42,encoding,8,32,NULL,source,&before,&legacy,false)==ESP_OK);
        assert(book_mobi_project_validated(raw,strlen(raw),42,encoding,8,32,NULL,source,&after,&projected,true)==ESP_OK);
        assert(legacy.count && legacy.heading_end && legacy.image_count==2 && legacy.link_count==1 && legacy.anchor_count==2);
        assert(!projected.count && !projected.slice_blocks && !projected.run_count && !projected.heading_end);
        assert(projected.len==legacy.len && !memcmp(projected.utf8,legacy.utf8,legacy.len+1));
        assert(projected.image_count==legacy.image_count && projected.link_count==legacy.link_count &&
            projected.anchor_count==legacy.anchor_count && before==after && after<projected.len);
        assert(projected.strings_len==legacy.strings_len && !memcmp(projected.strings,legacy.strings,legacy.strings_len));
        assert(projected.anchors[0].offset==legacy.anchors[0].offset && projected.anchors[1].offset==legacy.anchors[1].offset);
        html_text_free(&projected); html_text_free(&legacy);
    }
    puts("PASS: MOBI6 hybrid coordinate projection retains historical markers and appearance exclusions without allocating layout blocks");
}

static void palm_lexical_sites_test(void) {
    // 固定旧输入的等价标记只出现在宿主断言，不进入产品流。/ Only the host assertion carries expected legacy markup.
    const char begin[]="<head><style>a{font-style:italic}</style></head><body><p>Start ";
    const char between[]="&amp; rest</p><p id='present'>";
    const unsigned base=2048,amp=base+sizeof(begin)-1u+2u,near=amp+1u;
    const unsigned block=base+sizeof(begin)-1u+(unsigned)(strstr(between," id=")-between)+2u;
    char raw[1400],expected[1400],target[32];
    const int n=snprintf(raw,sizeof(raw),"%s%s"
        "< A class='toc' id='discarded' title='<style>p{text-align:right}</style>' href='wrong' filepos='%010u'>One <b>label</b></A> "
        "<a filepos=%u>Other</a> <a filepos=%u>Block</a> <a filepos=4294967295>Far</a> "
        "<a filepos=4294967296 href='wrong'>Bad</a> <a filepos=12/>Not a link</a>"
        "</p><mbp:pagebreak/><p>Ending</p></body>",begin,between,amp,near,block);
    const int m=snprintf(expected,sizeof(expected),"%s<a id='mobi-%u'></a><a id='mobi-%u'></a><a id='mobi-%u'></a>"
        "&amp; rest</p><a id='mobi-%u'></a><p id='present'>"
        "<a href='#mobi-%u'>One <b>label</b></a> <a href='#mobi-%u'>Other</a> <a href='#mobi-%u'>Block</a> "
        "<a href='mobi-pos:4294967295'>Far</a> <a>Bad</a> <a>Not a link</a></p><br/><p>Ending</p></body>",
        begin,amp,amp,near,block,amp,near,block);
    assert(n>0 && (size_t)n<sizeof(raw) && m>0 && (size_t)m<sizeof(expected));
    snprintf(target,sizeof(target),"mobi-%u",amp);
    html_text_t body={0},reference={0};size_t got=SIZE_MAX,old=SIZE_MAX;
    assert(html_to_flow_with_css_target(expected,(size_t)m,NULL,0,NULL,target,SIZE_MAX,&old,&reference)==ESP_OK);
    assert(book_mobi_project_validated(raw,(size_t)n,base,65001,8,32,NULL,amp-base,&got,&body,false)==ESP_OK);
    compare_palm_projection(&body,&reference);
    assert(got==old && body.link_count==4 && body.utf8[got]==' ' && body.utf8[got+1]=='&');
    html_text_free(&body);html_text_free(&reference);

    const char authored[]="<p>Before<IMG recindex='2'/>after</p><img recindex='1'/><img recindex='99'/>"
        "<a href='#note'><img recindex='3' role='none'/>Label</a><img src='other.png' recindex='2'/><p id='note'>Note</p>";
    const char rasters[]="<p>Before<img src='kf8-9'/>after</p>  "
        "<a href='#note'><img src='kf8-10'/>Label</a><img src='other.png' recindex='2'/><p id='note'>Note</p>";
    assert(html_to_flow(rasters,sizeof(rasters)-1,&reference)==ESP_OK);
    assert(book_kf8_markup(authored,sizeof(authored)-1,65001,8,12,8,NULL,0,NULL,NULL,NULL,0,
                           NULL,SIZE_MAX,NULL,&body)==ESP_OK);
    compare_palm_projection(&body,&reference);
    assert(body.image_count==3 && body.link_count==1);
    html_text_free(&body);html_text_free(&reference);
    puts("PASS: typed Palm sites preserve shared entity boundaries, malformed links, page breaks and KF8 raster aliases");
}

static void palm_no_rewritten_chapter_test(void) {
    const char opener[]="<p><a filepos='0000000000'>Open</a></p>";
    const char tail[]="<p>Landing</p><mbp:pagebreak/>";
    const size_t comments=18,span=5007,landing=sizeof(opener)-1+comments*span;
    char *raw=malloc(landing+sizeof(tail));
    assert(raw);
    memcpy(raw,opener,sizeof(opener));
    char pos[11];snprintf(pos,sizeof(pos),"%010u",(unsigned)landing);
    memcpy(strstr(raw,"0000000000"),pos,10);
    for (size_t i=0;i<comments;++i) {
        char *comment=raw+sizeof(opener)-1+i*span;
        memcpy(comment,"<!--",4);memset(comment+4,' ',span-7);memcpy(comment+span-3,"-->",3);
    }
    memcpy(raw+landing,tail,sizeof(tail));
    html_text_t body={0};size_t at=SIZE_MAX;
    // 原文超过 88 KiB，但最大成功分配限制在 32 KiB；不能另造整章标记。
    // Over 88 KiB of source with a 32 KiB allocation cap: do not build another markup chapter.
    book_palm_test_heap_max=32u*1024u;
    assert(book_mobi_project_validated(raw,landing+sizeof(tail)-1,0,65001,8,32,NULL,landing,&at,&body,false)==ESP_OK);
    assert(at==5 && body.link_count==1 && body.anchor_count==2 && !strcmp(body.utf8,"Open\nLanding"));
    book_palm_test_heap_max=SIZE_MAX;
    html_text_free(&body);free(raw);
    puts("PASS: MOBI6 filepos and raw landing need no rewritten chapter under an allocation cap");
}

static void label_test(void) {
    const struct { const char *label, *expected; bool complex; } cases[] = {
        {"  \t目\xc2\xa0录 &amp; \r\n Tail  ", "目 录 & Tail",false},
        {"&#x80; &#128; &NotEqualTilde; &#xD800; &#x110000; &#0;", "\xc2\x80 \xc2\x80 &NotEqualTilde; � � �",false},
        {"&#65 &#xG0; &AMP; &amp &apos; &lt;&gt;&quot;", "&#65 &#xG0; &AMP; &amp ' <>\"",false},
        {"&amp;nbsp; \xe3\x80\x80 &#32;&#xA0;End", "&nbsp; \xe3\x80\x80 End",false},
        {"&#000000000000000000000000000065;", "A",false},
        {"&#0000000000000000000000000000065;", "&#0000000000000000000000000000065;",false},
        {"  &#160;\r\n", "",false},
        {" <b>One</b><br>Two<script>Hidden</script> &amp; Three", "One\nTwo & Three",true},
        {"Title &lt;b&gt; \xf0\x9f\x8c\x8a", "Title <b> 🌊",false},
        {" <b>Book</b>&nbsp; <i>A</i>", "Book A",false},
        {"&am<b></b>p; &<span>amp;</span>", "&amp; &amp;",false},
        {"<span style=\"display:none\">W</span> X", "W X",true},
        {"\xef\xbb\xbf<p>Visible <br> After</p>", "Visible\nAfter",true},
        {"<html><style>body{background-image:none} html>body.x{background-image:url(cover)}"
         "body.x{background-image:none}</style><body class=x><p>Title</p></body></html>", "\xef\xbf\xbc\nTitle",true},
        {"<html><style>html>body.x{background-image:url(cover)}</style>"
         "<body class=x style='background-image:none'><p>Title</p></body></html>", "Title",true},
        {"<p><a href='#note19' role='doc-noteref'><img src=a><div>After</div>", "[19]\nAfter",true},
        {"<a href='#note12345' epub:type=noteref><img src=a></a> <object data=map></object> Tail", "[*]\n\xef\xbf\xbc\nTail",true},
        {"<a href='#note' epub:type=noteref><img src=a> Authored </a>", "Authored",true},
        {"<style>html>body{background-image:none}</style><html><body> one <!-- > --> two </body></html>", "one two",true},
    };
    for (size_t i=0; i<sizeof(cases)/sizeof(*cases); ++i) {
        const char *raw = cases[i].label;
        size_t n = strlen(raw);
        char *label = malloc(n+1);
        assert(label);
        memcpy(label,raw,n+1);
        const uintptr_t input = (uintptr_t)label;
        html_text_t old = {0};
        assert(html_to_flow(raw,n,&old)==ESP_OK);
        assert(book_palm_toc_label(&label,&n)==ESP_OK);
        assert(((uintptr_t)label==input)==!cases[i].complex);
        if (strcmp(label,cases[i].expected) || n!=old.len || memcmp(label,old.utf8,n+1))
            fprintf(stderr,"Palm label %zu: <%s>, legacy <%s>, expected <%s>\n", i, label, old.utf8, cases[i].expected);
        assert(!strcmp(label,cases[i].expected) && n==old.len && !memcmp(label,old.utf8,n+1));
        free(label);
        html_text_free(&old);
    }
    char *label = NULL;
    size_t n;
    const char legacy[] = " \xe9\x80\xa0 &amp; \tZ";
    assert(book_mobi_decode(legacy,sizeof(legacy)-1,1252,&label,&n)==ESP_OK);
    assert(book_palm_toc_label(&label,&n)==ESP_OK && !strcmp(label,"é€ & Z"));
    free(label);
#ifdef BOOK_PALM_MARKUP_ALLOC_TEST
    // 目录输出不应该分配块、图片路径、链接、ID 或字符串池。/ A label does not allocate body blocks, art paths, links, IDs or a string pool.
    const char marked[]="<style>body{background-image:url('cover.png')}</style><body>"
        "<h1 id='t'> Title <br/> again </h1><p><a href='#note19' epub:type='noteref'><img src='sup.png'/></a>"
        " <img src='a.png'/> Tail </p></body>";
    n=sizeof(marked)-1;
    html_text_t old={0};
    assert(html_to_flow(marked,n,&old)==ESP_OK && old.count>=4 && old.image_count==2 && old.anchor_count==1 && old.link_count==1);
    label=strdup(marked); assert(label);
    book_palm_test_heap_calls=0;
    book_palm_test_heap_fail_at=2;
    assert(book_palm_toc_label(&label,&n)==ESP_OK&&book_palm_test_heap_calls==2);
    assert(n==old.len && !memcmp(label,old.utf8,n+1) && strstr(label,"[19]"));
    free(label);
    html_text_free(&old);
    n=sizeof(marked)-1;
    label=strdup(marked); assert(label);
    char *origin=label;
    book_palm_test_heap_calls=0;
    book_palm_test_heap_fail_at=1;
    assert(book_palm_toc_label(&label,&n)==ESP_ERR_NO_MEM && label==origin && n==sizeof(marked)-1 && !strcmp(label,marked));
    book_palm_test_heap_fail_at=SIZE_MAX;
    free(label);
    const char scoped[]="<style>html>body{background-image:url(a)}</style><html><body>Title</body></html>";
    for (size_t fail=0;fail<3;++fail) {
        label=strdup(scoped); assert(label);
        origin=label; n=sizeof(scoped)-1;
        book_palm_test_heap_calls=0;
        book_palm_test_heap_fail_at=fail;
        assert(book_palm_toc_label(&label,&n)==ESP_ERR_NO_MEM && label==origin && n==sizeof(scoped)-1 && !strcmp(label,scoped));
        free(label);
    }
    book_palm_test_heap_fail_at=SIZE_MAX;
#endif
    // 混合非标标签和有效标记，比较只取文字与完整旧投影的错误码和结果。
    // Mix broken and valid markup; compare status and bytes of the text-only and complete projections.
    const char *pieces[]={"T &amp; &#xA0; 中 ","<p id=x>","</p>","<h1>","</h1>","<!-- gap -->",
        "<body style='background-image: url(file.png)'>","</body>","<img data-src='a&amp;b'/>","<br/>",
        "<a href='#ref123' epub:type='noteref'>","</a>","<object data=art>","</object>","<ul><li>","</ul>",
        "<style>html body{background:url(another.png)}</style>","<div>","</div>","<p broken='", "</script>","<script>skip"};
    uint32_t rng=UINT32_C(0x7dec1234);
    for (unsigned i=0;i<4096;++i) {
        char markup[1536];
        size_t len=0;
        for (unsigned j=0;j<=i%24;++j) {
            rng^=rng<<13; rng^=rng>>17; rng^=rng<<5;
            const char *piece=pieces[rng%(sizeof(pieces)/sizeof(*pieces))];
            const size_t bytes=strlen(piece);
            assert(len+bytes<sizeof(markup));
            memcpy(markup+len,piece,bytes);
            len+=bytes;
        }
        html_text_t legacy={0};
        char *projected=malloc(len+1);
        assert(projected);
        memcpy(projected,markup,len); projected[len]=0;
        const uintptr_t input=(uintptr_t)projected;
        size_t bytes=len;
        const esp_err_t expected=html_to_flow(markup,len,&legacy);
        assert(book_palm_toc_label(&projected,&bytes)==expected);
        if (expected==ESP_OK) assert(bytes==legacy.len&&!memcmp(projected,legacy.utf8,bytes+1));
        else assert((uintptr_t)projected==input && bytes==len && !memcmp(projected,markup,len));
        free(projected);
        html_text_free(&legacy);
    }
    const char art[]="<img src=art>";
    char many[sizeof(art)*257];
    for (size_t i=0;i<257;++i) memcpy(many+i*(sizeof(art)-1),art,sizeof(art)-1);
    html_text_t full={0};
    assert(html_to_flow(many,257*(sizeof(art)-1),&full)==ESP_OK&&full.image_count==256);
    n=257*(sizeof(art)-1); label=malloc(n+1); assert(label);
    memcpy(label,many,n); label[n]=0;
    assert(book_palm_toc_label(&label,&n)==ESP_OK&&n==full.len&&!memcmp(label,full.utf8,n+1));
    free(label);
    html_text_free(&full);
    puts("PASS: 4096 Palm labels preserve legacy status/bytes; complex labels allocate no body records");
}

static void cache_test(book_mobi_t *cold) {
    char path[PATH_CAP];
    assert(snprintf(path, sizeof(path), "%s.index", cold->path) < (int)sizeof(path));
    book_index_cache_header_t key = {.magic = 12345, .version = CACHE_VERSION, .source_size = cold->size, .modified = 1, .path_hash = 42};
    for (unsigned corruption = 0; corruption < 4; ++corruption) {
        cache_write(cold, path, &key);
        if (corruption == 1 || corruption == 2) {
            FILE *file = fopen(path, "r+b"); assert(file);
            if (corruption == 1) {
                assert(!fseek(file, -1, SEEK_END)); int c = fgetc(file); assert(c != EOF);
                assert(!fseek(file, -1, SEEK_END) && fputc(c ^ 1, file) != EOF);
            } else assert(!ftruncate(fileno(file), sizeof(key) + sizeof(cache_t) + 1));
            assert(!fclose(file));
        }
        book_mobi_t *hot = NULL; assert(headers(cold->path, &hot) == ESP_OK);
        if (corruption == 3) ++hot->fingerprint;
        assert(cache_read(hot, path, &key) == !corruption);
        if (corruption) assert(build_index(hot) == ESP_OK);
        assert(cold->count == hot->count && cold->nav_count == hot->nav_count && index_checksum(cold) == index_checksum(hot));
        for (size_t i = 0; i < cold->nav_count; ++i) {
            assert(book_mobi_navigation_chapter(cold, i) == book_mobi_navigation_chapter(hot, i));
            assert(book_mobi_navigation_source_offset(cold, i) == book_mobi_navigation_source_offset(hot, i));
        }
        for (size_t i = 0; i < cold->count; ++i) {
            html_text_t a = {0}, b = {0}; size_t x, y;
            assert(book_mobi_load_target(cold, i, NULL, 0, &x, &a) == ESP_OK);
            assert(book_mobi_load_target(hot, i, NULL, 0, &y, &b) == ESP_OK);
            assert(x == y && a.len == b.len && !memcmp(a.utf8, b.utf8, a.len));
            assert(a.link_count==b.link_count);
            for (size_t j=0;j<a.link_count;++j) {
                const html_link_t *l=&a.links[j],*r=&b.links[j];
                assert(l->icon_source==r->icon_source && l->inline_tail==r->inline_tail && l->href_len==r->href_len &&
                       !memcmp(a.strings+l->href,b.strings+r->href,l->href_len));
            }
            html_text_free(&a); html_text_free(&b);
        }
        book_mobi_close(hot);
    }
    assert(!remove(path));
    cache_write(cold, "/nonexistent/mobi-index", &key);
    puts("PASS: cold/hot cache positions and content match; corrupt, truncated, stale and unavailable cache recover");
}

int main(int argc, char **argv) {
    assert(argc >= 2);
    if (!strcmp(argv[1], "codec")) { codec_test(); lexer_test(); normalization_buffer_test(); normalization_allocation_test(); borrowed_markup_test(); mapping_test(); palm_lexical_sites_test(); chunked_projection_test(); coordinate_projection_test(); palm_no_rewritten_chapter_test(); label_test(); return 0; }
    assert(argc == 3);
    book_mobi_t *b = NULL;
    esp_err_t err = book_mobi_open(argv[2], &b);
    if (!strcmp(argv[1], "unsupported")) { assert(err == ESP_ERR_NOT_SUPPORTED && !b); return 0; }
    if (!strcmp(argv[1], "invalid")) { assert(err != ESP_OK && !b); return 0; }
    if (err != ESP_OK) fprintf(stderr, "MOBI open error %x\n", err);
    assert(err == ESP_OK && b);
    if (!strcmp(argv[1], "icon-notes")) {
        html_text_t body={0},prior={0},ordinary={0};
        assert(b->count==4 && book_mobi_load_target(b,1,NULL,SIZE_MAX,NULL,&body)==ESP_OK);
        assert(body.image_count==2 && body.link_count==3 && body.links[0].inline_tail && !body.links[1].inline_tail);
        for (size_t i=0;i<2;++i) {
            const html_link_t *link=&body.links[i];
            assert(link->icon_source && link->image_noteref && link->len==3 &&
                !memcmp(body.utf8+link->offset,"\xef\xbf\xbc",3));
        }
        // 两条注释，外加普通图和已带链接的图；仅前两条变成角标。/ Only two of four backlinks reference unlinked raised art.
        assert(b->icon_count==4);
        const size_t count=b->icon_count;
        b->icon_count=0;
        assert(book_mobi_load_target(b,1,NULL,SIZE_MAX,NULL,&prior)==ESP_OK && prior.link_count==1 &&
            body.len==prior.len && !memcmp(body.utf8,prior.utf8,body.len) && body.count==prior.count &&
            !memcmp(body.slice_blocks,prior.slice_blocks,body.count*sizeof(*body.slice_blocks)));
        b->icon_count=count;
        assert(book_mobi_load_target(b,3,NULL,SIZE_MAX,NULL,&ordinary)==ESP_OK && ordinary.image_count==15 && ordinary.link_count>=15);
        for (size_t i=0;i<ordinary.link_count;++i) assert(!ordinary.links[i].icon_source);
        html_text_free(&body); html_text_free(&prior); html_text_free(&ordinary);
        cache_test(b); book_mobi_close(b);
        puts("PASS: unique reverse icons, duplicate rejection and unchanged MOBI bytes");
        return 0;
    }
    if (!strcmp(argv[1], "raw")) {
        uint8_t *in = malloc(RECORD_BYTES), *raw = malloc(RECORD_BYTES);
        assert(in && raw);
        for (size_t i = 1; i <= b->text_records; ++i) {
            size_t n;
            assert(decode_record(b, i, in, raw, &n) == ESP_OK && n >= b->record[i].len);
            assert(fwrite(raw, 1, b->record[i].len, stdout) == b->record[i].len);
        }
        free(in); free(raw); book_mobi_close(b); return 0;
    }
    if (!strcmp(argv[1], "tree-html") || !strcmp(argv[1], "tree-index")) {
        const char *labels[] = {"Preface", !strcmp(argv[1], "tree-html") ? "Volume A" : "Volume B",
                                "Chapter 1", "Nested", "Afterword"};
        const uint8_t levels[] = {0, 0, 1, 2, 0};
        size_t ch1 = SIZE_MAX;
        assert(book_mobi_navigation_count(b) == sizeof(levels) && b->count == 4);
        for (size_t i = 0; i < sizeof(levels); ++i) {
            char title[128];
            size_t ch = book_mobi_navigation_chapter(b, i), off = book_mobi_navigation_source_offset(b, i);
            assert(book_mobi_navigation_title(b, i, title, sizeof(title)) == ESP_OK && !strcmp(title, labels[i]));
            assert(book_mobi_navigation_level(b, i) == levels[i]);
            if (i == 1) { assert(ch == SIZE_MAX && off == SIZE_MAX); continue; }
            if (i == 2) ch1 = ch;
            if (i == 3) assert(ch == ch1 && off > 0);
            html_text_t text = {0}; size_t target;
            assert(book_mobi_load_target(b, ch, NULL, off, &target, &text) == ESP_OK);
            assert(target < text.len && !strncmp(text.utf8 + target, title, strlen(title)));
            html_text_free(&text);
        }
        cache_test(b);
        printf("PASS: %s strict precedence, groups, front/back, shared chapter positions and hot cache\n", argv[1]);
    }
    bool fixture = !strcmp(argv[1], "fixture"), sample = !strcmp(argv[1], "sample");
    size_t paragraphs = 0, images = 0;
    for (size_t i = 0; i < book_mobi_chapter_count(b); ++i) {
        html_text_t text = {0};
        assert(book_mobi_load_target(b, i, NULL, SIZE_MAX, NULL, &text) == ESP_OK);
        assert(book_mobi_utf8(text.utf8, text.len));
        assert(!strstr(text.utf8, "KF8 TEXT MUST NOT APPEAR"));
        if (fixture && strstr(text.utf8, "Caf")) {
            assert(strstr(text.utf8, "Caf\xc3\xa9 \xe2\x82\xac & words"));
            assert(text.image_count == 1 && text.link_count >= 2 && text.anchor_count >= 1);
            char id[64];
            assert(text.links[0].href_len > 1 && text.links[0].href_len < sizeof(id));
            assert(text.strings[text.links[0].href] == '#');
            memcpy(id, text.strings + text.links[0].href + 1, text.links[0].href_len - 1);
            id[text.links[0].href_len - 1] = 0;
            size_t target = 0; html_text_t again = {0};
            assert(book_mobi_load_target(b, i, id, SIZE_MAX, &target, &again) == ESP_OK);
            assert(!strncmp(again.utf8 + target, "A readable footnote.", strlen("A readable footnote.")));
            char href[HTML_LINK_HREF_MAX+1];
            size_t href_len=text.links[1].href_len, part;
            uint32_t raw;
            assert(href_len<sizeof(href));
            memcpy(href,text.strings+text.links[1].href,href_len);
            href[href_len]=0;
            assert(book_mobi_link_target(b,href,&part,&raw) && part!=i);
            html_text_t other={0};
            assert(book_mobi_load_target(b,part,NULL,raw,&target,&other)==ESP_OK);
            assert(strstr(other.utf8+target,"Cross-segment MOBI footnote."));
            html_text_free(&other);
            assert(!book_mobi_link_target(b,"mobi-pos:999999",&part,&raw));
            uint8_t *data = NULL; size_t size = 0; bool png = false; unsigned w,h;
            assert(book_mobi_image(b, i, text.images[0], &data, &size, &png) == ESP_OK && png && size);
            free(data);
            assert(book_mobi_image_dimensions(b, i, text.images[0], &w, &h) == ESP_OK && w == 17 && h == 23);
            char late_src[32];
            snprintf(late_src, sizeof(late_src), "mobi-%u", (unsigned)(b->first_image + 2));
            assert(book_mobi_image_dimensions(b, i, late_src, &w, &h) == ESP_OK && w == 64 && h == 32);
            html_text_free(&again);
        }
        if (sample) for (size_t image = 0; image < text.image_count; ++image) {
            uint8_t *data; size_t size; bool png;
            assert(book_mobi_image(b, i, text.images[image], &data, &size, &png) == ESP_OK && !png && size == 13744);
            free(data); ++images;
        }
        for (const char *p = text.utf8; (p = strstr(p, "Repeated paragraph")); ++p) ++paragraphs;
        html_text_free(&text); html_text_free(&text);
    }
    if (!strcmp(argv[1], "navigation-cap")) assert(book_mobi_navigation_count(b) == MOBI_NAV_MAX);
    if (!strcmp(argv[1], "long")) assert(paragraphs == 9000 && b->count > 1);
    if (sample) assert(images == 1);
    if (fixture) cache_test(b);
    if (fixture || sample) {
        size_t expected = fixture ? 2 : 8;
        assert(book_mobi_navigation_count(b) == expected);
        for (size_t i = 0; i < expected; ++i) {
            char title[128]; size_t target = SIZE_MAX; html_text_t text = {0};
            assert(book_mobi_navigation_title(b, i, title, sizeof(title)) == ESP_OK);
            size_t chapter = book_mobi_navigation_chapter(b, i);
            size_t source = book_mobi_navigation_source_offset(b, i);
            assert(chapter < b->count && source != SIZE_MAX);
            assert(book_mobi_load_target(b, chapter, NULL, source, &target, &text) == ESP_OK);
            assert(target <= text.len && !strncmp(text.utf8 + target, title, strlen(title)));
            bool heading = false;
            for (size_t j = 0; j < text.count; ++j)
                if ((text.slice_blocks[j].end_flags&HTML_FLOW_HEADING) && html_span_level(&text.slice_blocks[j])==1 && !strncmp(text.utf8 + text.slice_blocks[j].start, title, strlen(title))) heading = true;
            assert(heading);
            printf("NAV %zu: chapter=%zu source=%zu text=%zu %s\n", i+1, chapter, source, target, title);
            html_text_free(&text);
        }
        uint8_t *data = NULL; size_t size; bool png;
        assert(book_mobi_cover_bounded(argv[2], &data, &size, &png, 1) == ESP_ERR_NO_MEM && !data);
        assert(book_mobi_cover_bounded(argv[2], &data, &size, &png, 4*1024*1024) == ESP_OK);
        if (fixture) { unsigned w,h; assert(book_image_dimensions(data,size,png,&w,&h) && w==53 && h==71); }
        if (sample) assert(!png && size == 122380);
        free(data);
        char title[256], author[160];
        assert(book_mobi_metadata(argv[2], title,sizeof(title),author,sizeof(author)) == ESP_OK && *title && *author);
        if (fixture) assert(!strcmp(author,"Original Author"));
    }
    printf("PASS: %s records=%u segments=%zu navigation=%zu raw=%u\n", argv[1], b->records, b->count, b->nav_count, b->total);
    book_mobi_close(b); book_mobi_close(NULL);
    return 0;
}
