/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：生成使用实际 TTF 与 4bpp 描画适配的阅读图集，不借用固件页面状态。
 * English: Render reader gallery pages using the actual TTF and 4bpp paint bridge, without firmware view state.
 */
#include "book/reader_native_draw.h"
#include "book/book_layout.h"
#include "book/book_epub.h"
#include "book/book_font_size.h"
#include "book/book_mobi_markup.h"
#include "book/reader_chapter.h"
#include "book/reader_session_layout.h"
#include "book/reader_turn.h"
#include "book/re_fmt.h"
#include "book/book_source_internal.h"
#include "apps/reader_footnote_ui.h"
#include "apps/reader_controller.h"
#include "reader_engine/re_chapter.h"
#include "reader_engine/re_html.h"
#include "reader_engine/re_xpointer.h"
#include "services/memory_manager.h"
#include "esp_heap_caps.h"
#include "settings/settings.h"
#include <assert.h>
#include "reader_flow_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define W 684
#define H 1216
#define FRAME (W*H/2)
static uint8_t frames[2][FRAME], photo[180*58], note_icon[10*20], portrait[37*48];
static size_t psram,arena_peak,arena_limit=SIZE_MAX,arena_calls,arena_fault=SIZE_MAX;
static size_t arena_single_limit=SIZE_MAX, arena_free_capacity=SIZE_MAX, recovery_grants;
static bool arena_denied;
void *mm_alloc(mm_owner_t owner, mm_pool_t pool, size_t size, size_t align, size_t reserve){
    assert(owner==MM_OWNER_READER&&pool==MM_POOL_PSRAM&&align<=_Alignof(max_align_t));
    assert(reserve<=RE_ARENA_READER_RESERVE);
    if (arena_calls++==arena_fault || arena_denied || size>arena_single_limit || size>arena_limit-psram ||
        psram>arena_free_capacity || reserve>arena_free_capacity-psram || size>arena_free_capacity-psram-reserve) return NULL;
    void *p=heap_caps_malloc(size+sizeof(max_align_t),MALLOC_CAP_SPIRAM);
    if(!p)return NULL;
    if (reserve==RE_ARENA_REPLAY_RESERVE) ++recovery_grants;
    *(size_t *)p=size;psram+=size;if(psram>arena_peak)arena_peak=psram;return (max_align_t *)p+1;
}
void *mm_alloc_reader_block(size_t preferred,size_t minimum,size_t align,size_t reserve,size_t *actual) {
    assert(minimum<=preferred);
    if (arena_single_limit<preferred && arena_single_limit>=minimum) preferred=arena_single_limit;
    void *p=mm_alloc(MM_OWNER_READER,MM_POOL_PSRAM,preferred,align,reserve);
    if (p) *actual=preferred;
    return p;
}

bool mm_free(void *p){
    if(!p)return true;
    max_align_t *start=(max_align_t *)p-1;
    psram-=*(size_t *)start;heap_caps_free(start);return true;
}

int epd_rotated_display_width(void){return W;}
int epd_rotated_display_height(void){return H;}
void epd_draw_pixel(int x,int y,uint8_t color,uint8_t *fb){
    if(x<0||y<0||x>=W||y>=H)return;
    uint8_t *byte=fb+(size_t)y*(W/2)+x/2;
    unsigned n=(x%2)*4;
    *byte=(uint8_t)((*byte&~(15u<<n))|((color>>4)<<n));
}
void epd_fill_rect(EpdRect r,uint8_t gray,uint8_t *fb){
    assert(r.x>=0&&r.y>=0&&r.x+r.width<=W&&r.y+r.height<=H);
    for(int y=r.y;y<r.y+r.height;++y)for(int x=r.x;x<r.x+r.width;++x)epd_draw_pixel(x,y,gray,fb);
}

static const char sample[]=
    "<!DOCTYPE html><html><head><style>body{color:#222} h1{font-size:54px;color:#111} "
    ".lead{background:#eee;border-left:5px solid #555;padding:14px 18px;margin:14px 0 28px} "
    "td,th{padding:7px 10px;border:1px solid #777} th{background:#ddd} "
    ".initial{float:left;font-size:48px;border:1px solid #444;padding:6px 12px;margin-right:10px} "
    "i{font-style:italic} .note-icon{vertical-align:middle}</style></head><body>"
    "<img src='cover.png' style='display:block' width=540 height=170><h1>远方来信</h1>"
    "<div class=lead>远方的信在雨后送到。A letter arrived after the rain, <i>folded twice</i>. "
    "<a id=ref epub:type=noteref href='#note'><img src='note.png' width=24 height=24 class=note-icon></a> "
    "The paper was still dry.</div>"
    "<p><span class=initial>A</span> short line with a floating initial. It stays alongside the opening lines instead of displacing the whole paragraph. "
    "A long word such as <em>international</em> should fit or break normally.</p>"
    "<p><ruby>山<rt>shan</rt></ruby> 与 <ruby>海<rt>hai</rt></ruby>。"
    "A painted inline symbol <img src='mark.png' width=20 height=26> stays with this line.</p>"
    "<table><tr><th>Record</th><th>Location</th><th>Weather</th></tr>"
    "<tr><td>01</td><td>North pier</td><td>Rain</td></tr><tr><td>02</td><td>Old bridge</td><td>Clear</td></tr>"
    "<tr><td>03</td><td>West hill</td><td>Fog in the morning</td></tr></table>"
    "<ol style='list-style-type:lower-alpha'><li>Read the enclosed note.</li><li>Keep the receipt.</li></ol>"
    "<aside id=note epub:type=footnote hidden><p>Paper swollen by water can dry into its original shape.</p>"
    "<p><a href='#ref'>↑</a> This is a separate paragraph with <b>bold text</b> and an "
    "<img src='note.png' width=20 height=20> inline illustration.</p></aside></body></html>";
static const char vertical[]=
    "<html><body><h1>远方来信</h1><p>远方的信在雨后送到。「山与海」，是信上的名字。"
    "<a id=ref href='#note' epub:type=noteref><img src='note.png' width=22 height=22></a>。"
    "我没有打开信，只把它放在窗边。远方的灯亮起来的时候，雨已经停了。"
    "The letter says: Meet at 8.</p><p>静静看雨，风从远方来。山高海深，海风吹过了灯。"
    "他望着远山，轻轻把灯放下。这是书中的第二段。</p>"
    "<aside id=note hidden epub:type=footnote><p>正文之外的注。</p></aside></body></html>";
static size_t count(const void *s){return s?1:0;}
static re_fragment_kind_t kind(const void *s){assert(s);return RE_FRAGMENT_HTML_UTF8;}
static esp_err_t stream(void *s,size_t i,re_doc_sink_fn sink,void *ctx){
    assert(!i);return sink(ctx,s,strlen(s));
}
static const re_doc_ops_t ops={.count=count,.kind=kind,.stream=stream};
static uint8_t pattern(unsigned x,unsigned y,unsigned salt){
    if (salt==2) return x==1||y==1||x==18||y==18||((x/4+y/4)%3==0)?0:15;
    unsigned level=(x*3+y*2+x*y/19u)%64u;
    return (uint8_t)(level/5u+2u);
}
static void pixels(uint8_t *data,unsigned w,unsigned h,unsigned salt){
    unsigned stride=(w+1u)/2u;
    for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;x+=2){
        unsigned a=pattern(x,y,salt),b=x+1<w?pattern(x+1,y,salt):15;
        data[y*stride+x/2]=(uint8_t)(a|(b<<4));
    }
}
typedef struct {unsigned images,glyphs;bool emphasis;} gallery_state_t;
static bool art(void *ctx,const re_page_t *page,const re_paint_cmd_t *c,re_img_view_t *view){
    gallery_state_t *state=ctx;
    re_dom_image_t img;
    assert(re_dom_image(re_page_dom(page),c->node,&img));
    ++state->images;
    if(!strcmp(img.src,"cover.png"))*view=(re_img_view_t){photo,360,58,180};
    else if(!strcmp(img.src,"note.png"))*view=(re_img_view_t){note_icon,20,20,10};
    else *view=(re_img_view_t){portrait,73,48,37};
    return true;
}
static void glyph(void *ctx,uint32_t node,const ttf_glyph_position_t *c){
    gallery_state_t *state=ctx;
    assert(node&&c->end>c->start&&c->width>=0&&c->height>0);
    assert(c->x>=0&&c->x<W&&c->y>=0&&c->y<H);
    state->emphasis|=ttf_get_stroke_adjust_fine()>0;
    ++state->glyphs;
}
static void save(const char *dir,const char *name,const uint8_t *frame){
    char path[1024];int len=snprintf(path,sizeof(path),"%s/%s.4bpp",dir,name);
    assert(len>0&&(unsigned)len<sizeof(path));
    FILE *fp=fopen(path,"wb");assert(fp&&fwrite(frame,1,FRAME,fp)==FRAME&&!fclose(fp));
}
static void paint(const re_page_t *p,reader_native_fonts_t fonts,gallery_state_t *state,uint32_t budget,unsigned passes,int y){
    for(unsigned pass=0;pass<passes;++pass){
        memset(frames[pass],0xff,FRAME);
        reader_native_draw_t d={.fb=frames[pass],.y=y,.fonts=&fonts,.ctx=state,.image=art,.glyph=glyph};
        re_paint_cursor_t cursor;re_paint_begin(p,&cursor);
        bool done=false;
        while(!done)assert(re_paint_replay(&cursor,pass==0?budget:1,reader_native_emit,&d,&done)==ESP_OK);
        assert(ttf_font_selected()==0&&ttf_get_stroke_adjust_fine()==0&&ttf_get_antialias());
    }
    if(passes>1)assert(!memcmp(frames[0],frames[1],FRAME));
}
typedef struct {const char *dir;reader_native_fonts_t fonts;gallery_state_t *state;} note_ctx_t;
static esp_err_t note_page(void *ctx,uint32_t n,const re_page_t *p){
    note_ctx_t *note=ctx;assert(n==0);
    paint(p,note->fonts,note->state,9,1,320);
    save(note->dir,"note",frames[0]);return ESP_OK;
}
// 用相同字体和版心复现全角连标、半角混排和页尾。/ Reproduce paired closers, mixed widths and page ends with real glyphs.
static void body_spacing(const char *dir){
    static const char sentence[]="我不会被杀人灭口吧？！";
    static const char sample_html[]="<p>我不会被杀人灭口吧？！</p><p>莫非是长官不为人知的爱好？</p>"
        "<p>黄誉急忙往后退了一步，眼观鼻鼻观心，一副若无其事假装什么也没有看到的神态。</p>";
    reader_native_fonts_t fonts={.antialias=true};
    re_chapter_t ch={0};re_doc_t doc={.ops=&ops,.state=(void *)sample_html,.format=RE_DOC_EPUB};
    const int px=76,em=ttf_em_px(px);
    re_chapter_options_t opts={.style={.font_px=px,.body_em=em,.body_ascent=ttf_em_ascender_px(px),.line_percent=110,
        .force_indent=true,.force_space=true,.paragraph_indent=RE_CSS_LENGTH(2*em,RE_CSS_PX),
        .paragraph_space=RE_CSS_LENGTH(12,RE_CSS_PX),.antialias=true},
        .geometry={.width=W,.left=24,.right=24,.height=H,.top=48,.bottom=48},
        .metrics={.ctx=&fonts,.glyph=reader_native_glyph,.horizontal_ink=reader_native_horizontal_ink}};
    gallery_state_t result={0};
    for(int percent=100;percent<=130;percent+=10){
        if(percent==120)continue;
        opts.style.line_percent=percent;
        assert(re_chapter_load(&ch,&doc,0,RE_CHAPTER_WHOLE,&opts)==ESP_OK);
        assert(re_chapter_page_count(&ch)==1);
        const re_page_t *page=re_chapter_page(&ch,0);
        paint(page,fonts,&result,16,2,0);
        char label[24];snprintf(label,sizeof(label),"leading-%d",percent-100);save(dir,label,frames[0]);
    }
    re_chapter_reset(&ch);
    book_layout_set_first_line_indent(2);book_layout_enable_selection(true);
    book_layout_set_vertical(false);book_layout_set_spacing(100,0);
    for(int width=636;width>=580;width-=4){
        EpdRect r={(W-width)/2,0,width,320};
        book_layout_set_right_slack(width==636?0:r.x);
        assert(book_layout_build_plain(sentence,strlen(sentence),r,px,0,false,NULL));
        memset(frames[0],0xff,FRAME);book_layout_draw_page(frames[0],0,r,px);
        size_t n=0;const book_layout_glyph_t *g=book_layout_glyphs(0,&n);
        assert(g && n==11 && g[0].x==r.x+em*2);
        for(unsigned i=0;i<n;++i){
            assert(g[i].start==3*i && g[i].length==3 && g[i].x+g[i].width<=W);
            if(i && g[i-1].x<g[i].x)assert(g[i-1].x+g[i-1].width<=g[i].x);
        }
        assert(g[8].y==g[9].y && g[9].y==g[10].y);
        if(width==636)assert(g[0].y==g[10].y && g[10].x+g[10].width==r.x+width && g[9].width<em && g[10].width<em);
        if(width==580)assert(g[0].y<g[8].y && g[8].x==r.x && g[9].width==em && g[10].width==em);
    }
    book_layout_set_right_slack(0);
    static const char mixed[]="我不会被杀人灭口吧?！";
    EpdRect r={24,0,636,320};
    assert(book_layout_build_plain(mixed,strlen(mixed),r,px,0,false,NULL));
    memset(frames[0],0xff,FRAME);book_layout_draw_page(frames[0],0,r,px);
    size_t count=0;const book_layout_glyph_t *glyphs=book_layout_glyphs(0,&count);
    assert(glyphs && count==11 && glyphs[0].y==glyphs[10].y && glyphs[9].length==1 && glyphs[10].start==28);
    book_layout_set_spacing(150,50);book_layout_free();
}
static void product_plain(const char *dir){
    static const char row[]="Far hills and the north pier, after the rain. 远方来信。 Tabs\tstay.\r\n\r\n";
    static char text[8192];
    size_t used=0;
    for(unsigned i=0;i<70;++i){memcpy(text+used,row,sizeof(row)-1);used+=sizeof(row)-1;}
    EpdRect rect={56,64,572,1060};
    book_layout_set_vertical(false);book_layout_set_spacing(140,30);
    book_layout_set_first_line_indent(2);book_layout_enable_selection(true);
    assert(book_layout_build_plain(text,used,rect,36,0,false,NULL));
    const size_t pages=book_layout_page_count();assert(pages>=3);
    for(size_t p=0;p<pages;++p){
        size_t off=book_layout_page_start_offset(p);re_xpointer_t xp;
        assert(book_layout_native_position(off,7,&xp)&&xp.fragment==7&&xp.text_off_hint==off);
        assert(book_layout_page_for_offset(off)==p);
    }
    memset(frames,0xff,sizeof(frames));
    book_layout_draw_page(frames[0],1,rect,36);
    size_t count=0;const book_layout_glyph_t *glyphs=book_layout_glyphs(1,&count);
    assert(glyphs&&count>100&&glyphs[0].start==book_layout_page_start_offset(1));
    for(size_t i=0;i<count;++i){
        size_t start=glyphs[i].start;
        assert(start+glyphs[i].length<=used&&((unsigned char)text[start]&0xc0u)!=0x80u);
        if(i)assert(start>glyphs[i-1].start);
    }
    book_layout_draw_cursor_t c={0};int err,steps=0;
    do{err=book_layout_draw_slice(frames[1],1,rect,36,&c);++steps;}while(!err);
    assert(err==1&&steps>1&&!memcmp(frames[0],frames[1],FRAME));
    book_layout_adopt_page(1);assert(book_layout_glyphs(1,&count)&&count>100);
    save(dir,"product-plain",frames[1]);
    size_t anchor=book_layout_page_start_offset(1);
    assert(book_layout_build_plain(text,used,rect,44,0,false,NULL));
    assert(book_layout_draw_slice(frames[1],1,rect,44,&c)==-1);
    re_xpointer_t resume;
    size_t recovered=SIZE_MAX;
    assert(book_layout_native_position(anchor,7,&resume)&&resume.text_off_hint==anchor);
    assert(book_layout_native_resolve(&resume,7,&recovered)&&recovered==anchor);
    assert(!book_layout_native_resolve(&resume,8,&recovered)&&recovered==anchor);
    size_t page=book_layout_page_for_offset(anchor);
    assert(book_layout_page_start_offset(page)<=anchor&&anchor<book_layout_page_start_offset(page+1));
    const uint32_t generation=book_layout_generation();
    memset(frames,0xff,sizeof(frames));
    book_layout_draw_page(frames[0],page,rect,44);
    book_layout_set_reading_line(2);
    book_layout_set_reading_line_follow_text(true);
    book_layout_set_reading_line_offset(-2);
    book_layout_draw_page(frames[1],page,rect,44);
    assert(book_layout_generation()==generation && memcmp(frames[0],frames[1],FRAME));
    memcpy(frames[0],frames[1],FRAME);
    memset(frames[1],0xff,FRAME);
    c=(book_layout_draw_cursor_t){0};
    do {err=book_layout_draw_slice(frames[1],page,rect,44,&c);} while(!err);
    assert(err==1 && !memcmp(frames[0],frames[1],FRAME));
    assert(book_layout_build_plain(text,used,rect,44,0,false,NULL)&&book_layout_native_position(anchor,7,&resume));
    book_layout_set_reading_line(0);
    book_layout_set_reading_line_follow_text(false);
    book_layout_set_reading_line_offset(0);
    book_layout_set_vertical(true);
    assert(book_layout_build_plain(text,used,rect,36,0,false,NULL) && book_layout_uses_native(0));
    assert(book_layout_native_resolve(&resume,7,&recovered) && recovered==anchor);
    memset(frames[0],0xff,FRAME);
    size_t vpage=book_layout_page_for_offset(anchor);
    book_layout_draw_page(frames[0],vpage,rect,36);
    const book_layout_glyph_t *column=book_layout_glyphs(vpage,&count);
    assert(column && count>30 && column[1].x==column[0].x && column[1].y>column[0].y);
    book_layout_set_vertical(false);
    book_layout_free();assert(!psram);
    puts("PASS: production plain-text layout, selection byte offsets, prefetch handoff, native reading guides and anchored reflow");
}

static void reject_unneeded_rollback(void *ctx) { (void)ctx;assert(false); }
typedef struct { reader_session_t *session; size_t expected_page; unsigned stage; } load_check_t;
static void checked_flat_begin(void *ctx,reader_chapter_t *candidate) {
    load_check_t *c=ctx;
    assert(c->stage==0 && candidate->fragment==0 && candidate->content.utf8);
    c->stage=1;
}
static void checked_flat_end(void *ctx,reader_chapter_result_t result,const reader_chapter_t *candidate,
                             size_t offset,bool clear_toc) {
    load_check_t *c=ctx;
    assert(c->stage==1 && result==READER_CHAPTER_APPLIED && !candidate->content.utf8 && offset==SIZE_MAX && clear_toc);
    assert(c->session->position.chapter==0 && c->session->position.page==c->expected_page);
    assert(book_layout_page_ready(c->expected_page));
    c->stage=2;
}


// 宿主链接计数真实整章读取，区分切片、单次整章与重复读取。
// Count whole-flow reads to distinguish slicing, a single load and retries.
static unsigned flat_source_reads;
esp_err_t gallery_read_chapter_source(reader_chapter_t *out,size_t chapter,const char *anchor,size_t source_offset);
esp_err_t reader_chapter_read_source(reader_chapter_t *out,size_t chapter,const char *anchor,size_t source_offset) {
    ++flat_source_reads;
    return gallery_read_chapter_source(out,chapter,anchor,source_offset);
}

static void product_palmdoc_pressure(const char *path) {
    static const char raw_row[]="Literal <tag> &amp; Caf\xe9 \x80; the harbor receives the letter.\r\n";
    static const char utf8_row[]="Literal <tag> &amp; Café €; the harbor receives the letter.\r\n";
    reader_session_t session={0};
    html_text_t input={0};
    assert(reader_session_open(&session,path)==ESP_OK && book_kind()==BOOK_KIND_PALMDOC && book_chapter_count()==1);
    const size_t raw=book_total_bytes();
    const size_t rows=raw/(sizeof(raw_row)-1), tail=raw%(sizeof(raw_row)-1);
    extern size_t gallery_heap_reject_malloc_size[2];
    // 只拒绝旧整章原始缓冲的尺寸；记录缓冲和 UTF-8 分配仍然可用。
    // Block the former full raw chapter allocation, not the record buffers or UTF-8 allocation.
    gallery_heap_reject_malloc_size[0]=raw;
    assert(book_chapter_load_flow(0,&input)==ESP_OK && !input.count);
    for (size_t i=0;i<rows;++i) assert(!memcmp(input.utf8+i*(sizeof(utf8_row)-1),utf8_row,sizeof(utf8_row)-1));
    assert(tail<strlen("Literal <tag> &amp; Caf") && input.len==rows*(sizeof(utf8_row)-1)+tail &&
        !memcmp(input.utf8+rows*(sizeof(utf8_row)-1),utf8_row,tail) && !input.utf8[input.len]);

    const EpdRect rect={56,64,572,1060};
    const size_t old_offset=strlen("Literal <tag> &amp; Caf");
    for (unsigned vertical=0;vertical<2;++vertical) {
        const size_t pressure_cap=(vertical?192u:512u)*1024u;
        book_layout_set_vertical(vertical!=0);
        arena_peak=0;
        assert(book_layout_build_plain(input.utf8,input.len,rect,36,0,false,NULL) && book_layout_uses_native(0));
        const size_t retained_peak=arena_peak, total=book_layout_page_count(), page=total-2;
        printf("PalmDOC %s retained: %zu pages; Arena peak %zu B\n",vertical?"vertical":"horizontal",total,retained_peak);
        assert(total>20 && total<RE_CHAPTER_PAGE_LIMIT && retained_peak>pressure_cap && book_layout_page_ready(page));
        size_t starts[RE_CHAPTER_PAGE_LIMIT];
        for (size_t j=0;j<total;++j) starts[j]=book_layout_page_start_offset(j);
        re_xpointer_t accent, previous;
        assert(book_layout_native_position(old_offset,0,&accent) && book_layout_native_position(starts[page],0,&previous));
        memset(frames[1],0xff,FRAME);
        book_layout_draw_page(frames[1],page,rect,36);
        book_layout_free();assert(!psram);

        load_check_t check={.session=&session,.expected_page=page};
        const reader_chapter_load_ops_t load_ops={.context=&check,.rect=rect,.px=36,
            .begin_flat=checked_flat_begin,.end_flat=checked_flat_end,
            .rollback={.restore_images=reject_unneeded_rollback}};
        const reader_chapter_request_t request={.offset=starts[page],.source_offset=SIZE_MAX};
        arena_limit=pressure_cap;
        arena_peak=0;
        const unsigned reads=flat_source_reads;
        assert(reader_controller_load_chapter(&session,&request,&load_ops).state==READER_LOAD_READY &&
            check.stage==2 && flat_source_reads==reads);
        assert(book_layout_uses_native(page) && book_layout_page_ready(page) && !book_layout_page_ready(page-1));
        assert(book_layout_page_count()==total && arena_peak<=pressure_cap);
        for (size_t j=0;j<total;++j) assert(book_layout_page_start_offset(j)==starts[j]);
        size_t at=SIZE_MAX;
        assert(book_layout_native_resolve(&accent,0,&at) && at==old_offset);
        assert(book_layout_native_resolve(&previous,0,&at) && at==starts[page]);
        memset(frames[0],0xff,FRAME);
        book_layout_draw_page(frames[0],page,rect,36);
        assert(!memcmp(frames[0],frames[1],FRAME));
        printf("PASS: PalmDOC %s indexed pagination keeps %zu page starts and pixels; Arena peak %zu B at cap %zu B\n",
            vertical?"vertical":"horizontal",total,arena_peak,pressure_cap);
        arena_limit=SIZE_MAX;
        reader_session_release_layout(&session);assert(!psram);
    }
    gallery_heap_reject_malloc_size[0]=0;
    book_layout_set_vertical(false);
    html_text_free(&input);
    reader_session_close(&session);assert(!psram);
}

static void product_palmdoc_nul(const char *path) {
    reader_session_t session={0};
    assert(reader_session_open(&session,path)==ESP_OK && book_kind()==BOOK_KIND_PALMDOC && book_chapter_count()==2);
    const EpdRect rect={56,64,572,1060};
    load_check_t check={.session=&session};
    const reader_chapter_load_ops_t ops={.context=&check,.rect=rect,.px=36,
        .begin_flat=checked_flat_begin,.end_flat=checked_flat_end,
        .rollback={.restore_images=reject_unneeded_rollback}};
    reader_chapter_request_t request={.source_offset=SIZE_MAX};
    assert(reader_controller_load_chapter(&session,&request,&ops).state==READER_LOAD_READY && check.stage==2);
    const char *origin=session.content.utf8;
    const uint32_t generation=book_layout_generation();
    // 建立索引后模拟末条记录读到损坏字节；前面几条记录已经送达候选。/ Corrupt the final record after indexing, after earlier records can reach the candidate.
    FILE *mutate=fopen(path,"r+b");
    assert(mutate && fseek(mutate,-1,SEEK_END)==0 && fputc(0,mutate)==0 && fclose(mutate)==0);
    html_text_t invalid={0};
    assert(book_chapter_load_flow(1,&invalid)==ESP_ERR_INVALID_RESPONSE && !invalid.utf8 && !invalid.len);
    request.chapter=1;
    const reader_load_result_t result=reader_controller_load_chapter(&session,&request,&ops);
    assert(result.state==READER_LOAD_READ_FAILED && result.error==ESP_ERR_INVALID_RESPONSE &&
        session.content.utf8==origin && session.position.chapter==0 && !session.position.page &&
        book_layout_generation()==generation && book_layout_page_ready(0));
    reader_session_close(&session);assert(!psram);
    puts("PASS: NUL in a late PalmDOC record rejects the entire candidate with the current page unchanged");
}

typedef struct { load_check_t load; size_t anchor; unsigned rollbacks; } plain_toc_check_t;

static void plain_toc_end(void *ctx,reader_chapter_result_t result,const reader_chapter_t *candidate,
    size_t offset,bool clear_toc) {
    plain_toc_check_t *c=ctx;
    assert(c->load.stage==1 && !candidate->content.utf8 && offset==c->anchor && !clear_toc);
    assert(result==(c->rollbacks?READER_CHAPTER_RESTORED:READER_CHAPTER_APPLIED));
    const size_t page=c->load.session->position.page;
    if (!c->rollbacks) assert(page==book_layout_page_for_offset(offset));
    assert(book_layout_page_ready(page));
    c->load.stage=2;
}

static void plain_toc_rollback(void *ctx) { ++((plain_toc_check_t *)ctx)->rollbacks; }

// 两种行尾、跨叶缩进和相邻重复题头应绘出同一正文，原字节仍可定位。
// Mixed line endings, cross-leaf indentation and repeated headings must yield the same ink with original anchors.
static void product_txt_uniform(void) {
    const EpdRect rect={56,64,572,1060};
    const char clean[]="第1章 来信\n山河入梦。\n南山  来信。";
    char padded[2600];
    snprintf(padded,sizeof(padded),"------------\r\n\r\n 第1章 来信 \r\n　　第1章 来信\r\n\r\n%2100s\t山河入梦。\r\n　\r\n　　南山  来信。\r\n\r\n","");
    const size_t body=strstr(padded,"山河")-padded,duplicate=strstr(padded,"　　第1章")-padded+6;
    book_txt_nav_t row={.title="第1章 来信"};
    book_entry_t entry={.title="Part 1"};
    book_txt_t txt={.count=1,.entries=&entry,.nav_count=1,.nav=&row};
    const re_doc_t doc={.format=RE_DOC_TXT,.state=&txt};
    book_layout_enable_selection(true);
    book_layout_set_first_line_indent(2);
    for (int vertical=0;vertical<2;++vertical) {
        book_layout_set_vertical(vertical!=0);
        row.text_offset=(uint32_t)(strstr(padded," 第1章")-padded);
        book_layout_set_book_styles(true);
        assert(book_layout_build_plain_doc(&doc,0,padded,strlen(padded),rect,36,body,false,NULL));
        re_xpointer_t old,hidden,normalized;
        assert(book_layout_native_position(body,0,&old) && book_layout_native_position(duplicate,0,&hidden));
        book_layout_set_book_styles(false);
        for (int pass=0;pass<2;++pass) {
            const char *s=pass?padded:clean;
            row.text_offset=pass?(uint32_t)(strstr(padded," 第1章")-padded):0;
            assert(book_layout_build_plain_doc(&doc,0,s,strlen(s),rect,36,0,false,NULL));
            assert(book_layout_page_count()==1 && book_layout_page_start_offset(0)==0);
            memset(frames[pass],0xff,FRAME);
            book_layout_draw_page(frames[pass],0,rect,36);
            size_t n=0;
            const book_layout_glyph_t *glyph=book_layout_glyphs(0,&n);
            bool found=false;
            for (size_t j=0;j<n;++j) {
                if (glyph[j].start==(size_t)(strstr(s,"山河")-s)) found=true;
                assert(!pass || glyph[j].start!=duplicate);
            }
            assert(found);
        }
        size_t at;
        assert(!memcmp(frames[0],frames[1],FRAME));
        assert(book_layout_native_resolve(&old,0,&at) && at==body);
        assert(book_layout_native_resolve(&hidden,0,&at) && at==duplicate);
        assert(book_layout_native_position(body,0,&normalized));
        book_layout_set_book_styles(true);
        assert(book_layout_build_plain_doc(&doc,0,padded,strlen(padded),rect,36,0,false,NULL));
        assert(book_layout_page_count()>1 && book_layout_native_resolve(&normalized,0,&at) && at==body);
    }
    // 即使保留原文样式，段尾也不能只为 CRLF 再排一页。/ Neither mode should paginate a CRLF-only tail.
    char tail[512]="正文";
    for (int i=0;i<100;++i) strcat(tail,"\r\n \t");
    txt.nav_count=0;
    for (int original=0;original<2;++original) {
        book_layout_set_book_styles(original!=0);
        for (int vertical=0;vertical<2;++vertical) {
            book_layout_set_vertical(vertical!=0);
            assert(book_layout_build_plain_doc(&doc,0,tail,strlen(tail),rect,36,0,true,NULL));
            assert(book_layout_page_count()==1 && book_layout_page_start_offset(0)==0);
        }
    }
    book_layout_set_vertical(false);
    book_layout_free();assert(!psram);
}

static void product_txt_toc(const char *path) {
    product_txt_uniform();
    reader_session_t session={0};
    assert(reader_session_open(&session,path)==ESP_OK && book_kind()==BOOK_KIND_TXT &&
        book_chapter_count()==1 && book_navigation_count()==2 && book_navigation_chapter(1)==0);
    const size_t target=book_navigation_source_offset(1);
    assert(target>1000);
    book_layout_enable_replay_bank(false);
    plain_toc_check_t check={.load={.session=&session},.anchor=target};
    const EpdRect rect={56,64,572,1060};
    const reader_chapter_load_ops_t ops={.context=&check,.rect=rect,.px=36,
        .begin_flat=checked_flat_begin,.end_flat=plain_toc_end,
        .rollback={.ctx=&check,.restore_images=plain_toc_rollback}};
    const unsigned reads=flat_source_reads;
    reader_chapter_request_t request={.source_offset=target};
    assert(reader_controller_load_chapter(&session,&request,&ops).state==READER_LOAD_READY &&
        check.load.stage==2 && !check.rollbacks && flat_source_reads==reads);
    assert(!strncmp(session.content.utf8+target,"9.第2章",strlen("9.第2章")) && session.position.page>0);
    const uint32_t generation=book_layout_generation();
    const char *text=session.content.utf8;
    const size_t page=session.position.page,resident=psram;
    request.source_offset=target+3;
    assert(reader_controller_load_chapter(&session,&request,&ops).error==ESP_ERR_INVALID_SIZE &&
        check.load.stage==2 && !check.rollbacks && flat_source_reads==reads);
    request.source_offset=target;
    check.load.stage=0;
    arena_denied=true;
    assert(reader_controller_load_chapter(&session,&request,&ops).state==READER_LOAD_RESTORED &&
        check.load.stage==2 && check.rollbacks==1 && flat_source_reads==reads);
    arena_denied=false;
    assert(book_layout_generation()==generation && psram==resident && session.content.utf8==text &&
        session.position.page==page && book_layout_page_ready(page));
    reader_session_close(&session);assert(!psram);
    size_t landing=SIZE_MAX;
    assert(book_layout_build_plain(NULL,0,rect,36,0,true,&landing) && !landing && book_layout_page_count()==1 &&
        book_layout_page_start_offset(0)==0 && book_layout_page_ready(0));
    assert(book_layout_build_plain(" 　\r\n\t",7,rect,36,0,true,&landing) && !landing && book_layout_page_count()==1 &&
        book_layout_page_start_offset(0)==0 && book_layout_page_ready(0));
    book_layout_free();assert(!psram);
    puts("PASS: native TXT decodes GBK TOC bytes, rejects continuation offsets and preserves the page on denied admission");
}

static void product_txt_borrow(const char *dir) {
    static const char row[]="The harbor receives a second letter today. ";
    const size_t len=92u*1024u;
    char *bytes=malloc(len);assert(bytes);
    for (size_t i=0;i<len;++i) bytes[i]=row[i%(sizeof(row)-1)];
    memcpy(bytes+2047,"章",3);memcpy(bytes+4094,"\r\n",2);
    char path[1024];int n=snprintf(path,sizeof(path),"%s/borrow-source.txt",dir);
    assert(n>0 && (size_t)n<sizeof(path));
    FILE *f=fopen(path,"wb");assert(f && fwrite(bytes,1,len,f)==len && fclose(f)==0);
    reader_session_t session={0};html_text_t input={0};
    assert(reader_session_open(&session,path)==ESP_OK && book_chapter_count()==1);
    assert(book_chapter_load_flow(0,&input)==ESP_OK && input.len==len && !input.count && !memcmp(input.utf8,bytes,len));
    free(bytes);
    re_arena_t owned;
    re_arena_init(&owned,RE_ARENA_BLOCK_SMALL,RE_ARENA_CHAPTER_BUDGET,RE_ARENA_READER_RESERVE);
    re_dom_t *ref=NULL;
    assert(re_html_load(&owned,reader_session_document(&session),0,&ref)==ESP_OK);
    const uint32_t anchors[]={0,2047,2050,4094,4095,4096,60000,(uint32_t)len};
    re_xpointer_t previous[sizeof(anchors)/sizeof(*anchors)];
    for(unsigned j=0;j<sizeof(anchors)/sizeof(*anchors);++j) assert(re_xpointer_from_text(ref,0,anchors[j],&previous[j]));
    re_arena_reset(&owned);assert(!psram);
    arena_peak=0;
    const EpdRect rect={56,64,572,1060};
    const size_t budget=2560u*1024u;
    arena_limit=budget;
    assert(book_layout_build_plain(input.utf8,input.len,rect,36,0,false,NULL) && book_layout_uses_native(0));
    const size_t peak=arena_peak;
    assert(peak && peak<=budget);
    arena_limit=SIZE_MAX;
    assert(book_layout_page_count()>20);
    reader_session_adopt_chapter(&session,&input);assert(!input.utf8);
    for(unsigned j=0;j<sizeof(anchors)/sizeof(*anchors);++j) {
        size_t at=SIZE_MAX;
        re_xpointer_t actual;
        uint8_t a[RE_XP_WIRE_BYTES],b[RE_XP_WIRE_BYTES];
        assert(book_layout_native_position(anchors[j],0,&actual) && re_xpointer_encode(&actual,a) &&
            re_xpointer_encode(&previous[j],b) && !memcmp(a,b,sizeof(a)));
        assert(book_layout_native_resolve(&previous[j],0,&at) && at==anchors[j]);
    }
    printf("TXT native compatibility arena peak: %zu B\n",peak);
    const size_t product_pages=book_layout_page_count(),product_page=product_pages-2;
    const size_t product_offset=book_layout_page_start_offset(product_page);
    memset(frames[1],0xff,FRAME);book_layout_draw_page(frames[1],product_page,rect,36);
    book_layout_free();assert(!psram);
    const size_t pressure_cap=512u*1024u;
    load_check_t check={.session=&session,.expected_page=product_page};
    const reader_chapter_load_ops_t load_ops={.context=&check,.rect=rect,.px=36,
        .begin_flat=checked_flat_begin,.end_flat=checked_flat_end,
        .rollback={.restore_images=reject_unneeded_rollback}};
    const reader_chapter_request_t request={.offset=product_offset,.source_offset=SIZE_MAX};
    arena_limit=pressure_cap;
    arena_peak=0;
    const unsigned reads=flat_source_reads;
    assert(reader_controller_load_chapter(&session,&request,&load_ops).state==READER_LOAD_READY &&
        check.stage==2 && flat_source_reads==reads);
    assert(book_layout_page_count()==product_pages &&
        book_layout_page_for_offset(product_offset)==product_page && book_layout_uses_native(product_page) &&
        book_layout_page_ready(product_page) && !book_layout_page_ready(product_page-1));
    const size_t resident=psram;
    const uint32_t generation=book_layout_generation();
    const reader_turn_ops_t turn_ops={.prepare=book_layout_prepare_page};
    book_layout_draw_cursor_t unavailable={0};
    assert(book_layout_draw_slice(frames[0],product_page-1,rect,36,&unavailable)==-1 && !unavailable.generation);
    arena_denied=true;
    size_t prepared_page=SIZE_MAX;
    const char *origin=session.content.utf8;
    assert(!reader_controller_reflow_at(&session,rect,40,product_offset,&prepared_page) && prepared_page==SIZE_MAX);
    assert(book_layout_page_ready(product_page) && book_layout_generation()==generation && psram==resident &&
        session.content.utf8==origin);
    const size_t previous_offset=book_layout_page_start_offset(product_page-1);
    assert(!reader_controller_prepare_offset(previous_offset,&prepared_page) && prepared_page==SIZE_MAX);
    assert(reader_turn_move(&session.position,-1,product_pages,1,&turn_ops)==READER_TURN_PREPARE_FAILED);
    assert(session.position.page==product_page && book_layout_page_ready(product_page) && book_layout_generation()==generation);
    arena_denied=false;
    assert(reader_controller_prepare_offset(previous_offset,&prepared_page) && prepared_page==product_page-1);
    assert(session.position.page==product_page);
    assert(reader_turn_move(&session.position,-1,product_pages,1,&turn_ops)==READER_TURN_MOVED);
    assert(session.position.page==product_page-1 && book_layout_page_ready(product_page-1) && !book_layout_page_ready(product_page));
    assert(reader_turn_move(&session.position,1,product_pages,1,&turn_ops)==READER_TURN_MOVED);
    assert(session.position.page==product_page && book_layout_page_ready(product_page));
    memset(frames[0],0xff,FRAME);book_layout_draw_page(frames[0],product_page,rect,36);
    assert(!memcmp(frames[0],frames[1],FRAME));
    printf("TXT product pressure peak: %zu B at cap %zu B; %zu B retained, page %zu/%zu identical after two turns\n",
           arena_peak,pressure_cap,resident,product_page+1,product_pages);
    arena_limit=SIZE_MAX;
    assert(reader_controller_reflow_at(&session,rect,40,product_offset,&prepared_page) &&
        prepared_page==book_layout_page_for_offset(product_offset) && book_layout_page_ready(prepared_page) &&
        book_layout_uses_native(prepared_page) && session.content.utf8==origin && flat_source_reads==reads);
    size_t resumed=SIZE_MAX;
    assert(book_layout_native_resolve(&previous[5],0,&resumed) && resumed==anchors[5]);
    reader_session_release_layout(&session);assert(!psram);
    const re_doc_t *doc=reader_session_document(&session);
    reader_native_fonts_t fonts={.antialias=true};
    re_chapter_options_t opts={.style={.plain_text=true,.font_px=36,.plain_line_px=45,
        .force_align=true,.paragraph_align=RE_CSS_JUSTIFY,.antialias=true},
        .geometry={.width=572,.height=1060,.reading_guides=true},
        .metrics={.ctx=&fonts,.glyph=reader_native_glyph,.vertical_advance=reader_native_vertical_advance,
                  .vertical_ink=reader_native_vertical_ink}};
    re_chapter_t whole={0},indexed={0};
    assert(re_chapter_load(&whole,doc,0,RE_CHAPTER_WHOLE,&opts)==ESP_OK);
    const uint32_t total=re_chapter_page_count(&whole),page=total-2;
    re_xpointer_t start,from_index;
    assert(total>20 && re_page_start(re_chapter_page(&whole,page),&start));
    gallery_state_t state={0};
    paint(re_chapter_page(&whole,page),fonts,&state,UINT32_MAX,1,0);
    assert(state.glyphs>0);memcpy(frames[1],frames[0],FRAME);
    re_chapter_reset(&whole);assert(!psram);
    const size_t indexed_limit=512u*1024u;
    arena_limit=indexed_limit;
    assert(re_chapter_load(&whole,doc,0,RE_CHAPTER_WHOLE,&opts)==ESP_ERR_NO_MEM && !psram);
    arena_peak=0;opts.index_only=true;
    assert(re_chapter_load(&indexed,doc,0,RE_CHAPTER_WHOLE,&opts)==ESP_OK && !re_chapter_page(&indexed,page));
    assert(re_chapter_page_count(&indexed)==total && re_chapter_page_start(&indexed,page,&from_index));
    uint8_t first_wire[RE_XP_WIRE_BYTES],index_wire[RE_XP_WIRE_BYTES];
    assert(re_xpointer_encode(&start,first_wire) && re_xpointer_encode(&from_index,index_wire) &&
        !memcmp(first_wire,index_wire,sizeof(first_wire)));
    re_chapter_view_t view={0};
    assert(re_chapter_materialize(&indexed,page,&opts,&view)==ESP_OK);
    paint(view.page,fonts,&state,UINT32_MAX,1,0);
    assert(!memcmp(frames[0],frames[1],FRAME));
    printf("TXT indexed arena peak: %zu B, whole retention rejected at %zu B, page %u/%u identical\n",
        arena_peak,indexed_limit,(unsigned)page+1,(unsigned)total);
    arena_limit=SIZE_MAX;
    re_arena_reset(&view.storage);re_chapter_reset(&indexed);
    reader_session_close(&session);assert(!psram);
}

// 原书给页面和正文同时留白时，非首行仍紧贴用户版心，首行保留作者缩进。
// Page and paragraph insets must not shift wrapped lines; keep the authored first-line indent.
static void product_prose_margins(void) {
    static const char text[]="甲乙丙丁戊己庚辛壬癸甲乙丙丁戊己庚辛壬癸甲乙丙丁戊己庚辛壬癸";
    char html[512];
    snprintf(html,sizeof(html),"<html><head><style>body{padding:1em}p{margin:0 .5%%;text-indent:2em;text-align:justify}"
        "</style></head><body><div style='padding:0 12px'><p>%s</p></div></body></html>",text);
    re_doc_t doc={.ops=&ops,.state=html,.format=RE_DOC_EPUB};
    html_slice_block_t block={0,sizeof(text)-1};
    html_text_t content={.utf8=(char *)text,.len=sizeof(text)-1,.slice_blocks=&block,.count=1};
    book_layout_enable_selection(true);book_layout_set_book_styles(true);
    const EpdRect areas[]={{0,64,W,1060},{24,64,W-24-96,1060}};
    unsigned previous=0;
    for (unsigned i=0;i<2;++i) {
        EpdRect r=areas[i];
        assert(book_layout_build_doc(&doc,0,&content,r,60));
        re_xpointer_t xp;
        assert(book_layout_native_position(0,0,&xp));
        memset(frames[0],0xff,FRAME);book_layout_draw_page(frames[0],0,r,60);
        size_t count=0;const book_layout_glyph_t *g=book_layout_glyphs(0,&count);
        const int em=ttf_em_px(60);
        assert(em>0 && em<60 && g && count==30 && g[0].x==r.x+em*2);
        unsigned line=1;
        while (line<count && g[line].y==g[0].y) ++line;
        assert(line<count && g[line].x==r.x && (!i || line<previous));
        previous=line;
    }
    book_layout_free();
}

static unsigned product_tone(int x,int y) { return (frames[0][(size_t)y*(W/2)+(unsigned)x/2]>>(4*(x&1)))&15u; }

// 用同一页绘制开关前后两帧，覆盖继承色、图注灰阶、反白与夜间路径。
// Repaint a sealed page to check inherited ink, caption tones, reverse text and night rendering.
static void product_text_ink(void) {
    static const char html[]="<html><body style='color:#1a1a1a'><p>东<span style='color:#555'>海</span>"
        "<span style='color:#8c2e0b'>注</span></p></body></html>";
    static const char reverse[]="<html><body><p style='background-color:#111;color:#999'>东海注</p></body></html>";
    static const char prose[]="<html><head><style>.chapter{color:#34434a}.chapter>p{text-align:justify}</style></head>"
        "<body class='chapter'><p>东<span>海</span><span style='color:#555'>注</span></p></body></html>";
    // 小字放在首位，避免竖排前一枚大字的下沿进入小字采样区。
    // Put small text first so a preceding full-size vertical glyph cannot bleed into its sample.
    static const char muted[]="<html><body><p style='color:#555'><small>东</small>海"
        "<span style='color:#999'>注</span></p></body></html>";
    enum { DAY, REVERSE, NO_STYLES, NIGHT };
    static const struct {const char *source;int mode;unsigned tones[2][3];} cases[]={
        {html,DAY,{{2,5,4},{0,2,1}}}, {reverse,REVERSE,{{0}}},
        {prose,NO_STYLES,{{0}}}, {prose,NIGHT,{{0}}},
        {prose,DAY,{{4,4,5},{0,0,2}}}, {muted,DAY,{{5,5,9},{2,0,6}}},
    };
    static const char text[]="东海注";
    html_slice_block_t block={0,sizeof(text)-1};
    html_text_t content={.utf8=(char *)text,.len=sizeof(text)-1,.slice_blocks=&block,.count=1};
    const EpdRect rect={24,64,W-48,1060};
    book_layout_enable_selection(true);
    for(int v=0;v<2;++v) for(size_t i=0;i<sizeof(cases)/sizeof(*cases);++i) {
        re_doc_t doc={.ops=&ops,.state=(void *)cases[i].source,.format=RE_DOC_EPUB};
        book_layout_set_vertical(v!=0);book_layout_set_book_styles(cases[i].mode!=NO_STYLES);
        book_layout_set_reading_line_monochrome(cases[i].mode==NIGHT);
        assert(book_layout_build_doc(&doc,0,&content,rect,60));
        uint32_t generation=book_layout_generation();
        for(int pass=0;pass<3;++pass) {
            int on=pass==1;
            book_layout_set_text_ink(on!=0);
            memset(frames[0],0xff,FRAME);book_layout_draw_page(frames[0],0,rect,60);
            assert(book_layout_generation()==generation && book_layout_page_count()==1);
            if(!pass) memcpy(frames[1],frames[0],FRAME);
            if(cases[i].mode!=DAY||pass==2) {assert(!memcmp(frames[1],frames[0],FRAME));continue;}
            size_t count=0;const book_layout_glyph_t *g=book_layout_glyphs(0,&count);
            assert(g&&count==3);
            for(size_t j=0;j<count;++j){
                unsigned darkest=15;
                // 取中间半格，排除竖排相邻字的出界笔画。/ Sample the central half-cell to exclude adjacent vertical overhang.
                for(int y=g[j].y+g[j].height/4;y<g[j].y+3*g[j].height/4;++y)
                    for(int x=g[j].x+g[j].width/4;x<g[j].x+3*g[j].width/4;++x){
                        unsigned tone=product_tone(x,y);if(tone<darkest)darkest=tone;
                    }
                assert(darkest==cases[i].tones[on][j]);
            }
        }
        book_layout_free();
    }
    book_layout_set_reading_line_monochrome(false);book_layout_set_text_ink(false);
    book_layout_set_vertical(false);book_layout_set_book_styles(true);
    // 行内深底白字徽章（如章号 span.num）：横排呈现深底白字，竖排无底色时回退黑字，均不白字隐身。
    // Inline reverse badge (chapter number): horizontal paints white text over dark fill; vertical falls back to black.
    static const char badge_html[]="<html><head><style>h3{text-align:center}span.num{background-color:#004d4d;color:#fff;padding:2px}</style></head>"
        "<body><h3><span class='num'>第001章</span></h3></body></html>";
    static const char badge_text[]="第001章";
    html_slice_block_t badge_block={0,sizeof(badge_text)-1};
    html_text_t badge_content={.utf8=(char *)badge_text,.len=sizeof(badge_text)-1,.slice_blocks=&badge_block,.count=1};
    for(int v=0;v<2;++v){
        re_doc_t doc={.ops=&ops,.state=(void *)badge_html,.format=RE_DOC_EPUB};
        book_layout_set_vertical(v!=0);book_layout_set_book_styles(true);
        assert(book_layout_build_doc(&doc,0,&badge_content,rect,60));
        memset(frames[0],0xff,FRAME);book_layout_draw_page(frames[0],0,rect,60);
        size_t count=0;const book_layout_glyph_t *g=book_layout_glyphs(0,&count);
        assert(g&&count==5);
        unsigned darkest=15,brightest=0;
        for(size_t j=0;j<count;++j){
            for(int y=g[j].y;y<g[j].y+g[j].height;++y)
                for(int x=g[j].x;x<g[j].x+g[j].width;++x){
                    unsigned tone=product_tone(x,y);
                    if(tone<darkest)darkest=tone;
                    if(tone>brightest)brightest=tone;
                }
        }
        assert(darkest<=4 && brightest>=13);
        book_layout_free();
    }
    book_layout_set_vertical(false);
}

static int first_line_gap(const EpdRect rect, int px) {
    memset(frames[0],0xff,FRAME);book_layout_draw_page(frames[0],0,rect,px);
    size_t count=0;const book_layout_glyph_t *g=book_layout_glyphs(0,&count);
    assert(g && count>4);
    for (size_t i=1;i<count;++i) if (g[i].y>g[0].y) return g[i].y-g[0].y;
    assert(0);
    return 0;
}

static void product_book_style_typography(void) {
    static const char html[]="<html><head><style>"
        "p{line-height:2.4;margin:30px 0;text-indent:4em}"
        "p.a{text-indent:0}"
        "p.c{text-align:center;text-indent:0}"
        "p.r{text-align:right;text-indent:0}"
        "</style></head><body>"
        "<p class='a'>　　远方的海潮在冬夜里缓慢拍打石堤，港湾里的灯火映在平静的水面上显得格外清晰。</p>"
        "<p>第二段用于检验段距与缩进微调。</p>"
        "<p class='c'>居中</p><p class='r'>落款</p>"
        "</body></html>";
    static const char legacy[]="　　远方的海潮在冬夜里缓慢拍打石堤，港湾里的灯火映在平静的水面上显得格外清晰。\n"
        "第二段用于检验段距与缩进微调。\n居中\n落款";
    static html_slice_block_t blocks[4];
    for (size_t k=0,start=0;k<4;++k) {
        const char *end=strchr(legacy+start,'\n');
        size_t len=end?(size_t)(end-(legacy+start)):strlen(legacy+start);
        blocks[k]=(html_slice_block_t){(uint32_t)start,(uint32_t)(start+len)};
        start+=len+1;
    }
    html_text_t content={.utf8=(char *)legacy,.len=strlen(legacy),.slice_blocks=blocks,.count=4};
    re_doc_t doc={.ops=&ops,.state=(void *)html,.format=RE_DOC_EPUB};
    const EpdRect rect={56,64,320,800};
    const int px=36, em=ttf_text_width_px(px,"　");
    const size_t p2_off=blocks[1].start, c_off=blocks[2].start, r_off=blocks[3].start;
    book_layout_set_vertical(false);book_layout_set_reading_line(0);book_layout_set_native_heading(0,0);
    book_layout_enable_selection(true);book_layout_set_book_styles(true);

    // 原书分别用全角空格和 CSS 缩进，阅读微调不覆盖两者。/ Preserve both printed and CSS indents despite reader adjustments.
    book_layout_set_spacing(110,0);
    book_layout_set_first_line_indent(1);
    book_layout_set_first_line_indent_adjust(8);
    assert(book_layout_build_doc(&doc,0,&content,rect,px) && book_layout_uses_native(0));
    const int tight_line=first_line_gap(rect,px);
    size_t count=0;const book_layout_glyph_t *g=book_layout_glyphs(0,&count);
    assert(g && count>10 && g[0].start==6 && g[0].x==rect.x+em*2);
    int p1_last_y=0, p2_y=0, c_x=0, c_w=0, r_x=0, r_end=0;
    for (size_t i=0;i<count;++i) {
        if (g[i].start<p2_off) p1_last_y=g[i].y;
        else if (g[i].start==p2_off) { p2_y=g[i].y; assert(g[i].x==rect.x+ttf_em_px(px)*4); }
        else if (g[i].start>=c_off && g[i].start<r_off) {
            if (!c_x) c_x=g[i].x;
            c_w=g[i].x+g[i].width-c_x;
        } else if (g[i].start>=r_off) {
            if (!r_x) r_x=g[i].x;
            r_end=g[i].x+g[i].width;
        }
    }
    assert(p2_y>p1_last_y && c_x>rect.x && r_x>c_x);
    const int tight_gap=p2_y-p1_last_y;
    const int centered_mid=c_x+c_w/2, box_mid=rect.x+rect.width/2;
    assert(centered_mid>=box_mid-2 && centered_mid<=box_mid+2);
    assert(r_end>=rect.x+rect.width-2 && r_end<=rect.x+rect.width+2);

    // 行距段距仍可调，原书缩进不变。/ Spacing still changes without moving the authored indent.
    book_layout_set_spacing(180,100);
    book_layout_set_first_line_indent(2);
    book_layout_set_first_line_indent_adjust(0);
    assert(book_layout_build_doc(&doc,0,&content,rect,px) && book_layout_uses_native(0));
    const int loose_line=first_line_gap(rect,px);
    g=book_layout_glyphs(0,&count);
    assert(g && count>10 && g[0].start==6 && g[0].x==rect.x+em*2);
    int p1_last_y2=0, p2_y2=0, c_x2=0, c_w2=0;
    for (size_t i=0;i<count;++i) {
        if (g[i].start<p2_off) p1_last_y2=g[i].y;
        else if (g[i].start==p2_off) { p2_y2=g[i].y; assert(g[i].x==rect.x+ttf_em_px(px)*4); }
        else if (g[i].start>=c_off && g[i].start<r_off) {
            if (!c_x2) c_x2=g[i].x;
            c_w2=g[i].x+g[i].width-c_x2;
        }
    }
    const int loose_gap=p2_y2-p1_last_y2;
    assert(loose_line>tight_line+15);
    assert(loose_gap-loose_line > tight_gap-tight_line+15);
    assert(c_x2==c_x && c_w2==c_w);

    // 竖排 CSS 缩进与全角空格使用相同的字身，而非字体栅格高度。
    // Vertical CSS indents and fullwidth spaces use the same em, not the font raster height.
    book_layout_set_vertical(true);
    assert(book_layout_build_doc(&doc,0,&content,rect,px) && book_layout_uses_native(0));
    first_line_gap(rect,px);
    g=book_layout_glyphs(0,&count);
    assert(g && count>10 && g[0].start==6 && g[0].y==rect.y+em*2);
    size_t second=0;
    while (second<count && g[second].start!=p2_off) ++second;
    assert(second<count && g[second].y==rect.y+ttf_em_px(px)*4);
    book_layout_set_vertical(false);
    book_layout_set_book_styles(false);
    book_layout_set_first_line_indent(1);book_layout_set_first_line_indent_adjust(8);
    assert(book_layout_build_doc(&doc,0,&content,rect,px) && book_layout_uses_native(0));
    first_line_gap(rect,px);
    g=book_layout_glyphs(0,&count);
    assert(g && count>10 && g[0].start==6 && g[0].x==rect.x+em+8);
    // 无缩进时不叠加旧微调；两个空格不占字格，首字仍按原位置往返。
    // Zero indent ignores prior fine tuning; the first visible glyph still round-trips past both blanks.
    book_layout_set_first_line_indent(0);book_layout_set_first_line_indent_adjust(8);
    assert(book_layout_build_doc(&doc,0,&content,rect,px) && book_layout_uses_native(0));
    first_line_gap(rect,px);
    g=book_layout_glyphs(0,&count);
    assert(g && count>10 && g[0].start==6 && g[0].x==rect.x);
    re_xpointer_t xp;size_t restored=0;
    assert(book_layout_native_position(6,0,&xp) && book_layout_native_resolve(&xp,0,&restored) && restored==6);

    book_layout_set_book_styles(true);book_layout_set_spacing(150,50);
    book_layout_set_first_line_indent(2);book_layout_set_first_line_indent_adjust(0);
    book_layout_free();
    puts("PASS: authored CSS and printed indentation survive reader spacing changes; uniform mode restores reader indentation");
}

static void product_markup(const char *dir) {
    product_text_ink();
    product_prose_margins();
    product_book_style_typography();
    static const char html[]="<html><head><style>p{margin-top:8px} em{font-style:italic;color:#555;background:#aaa}</style></head>"
        "<body><h2>Incoming tide</h2><p>   A <em>letter</em> from the <a href='#pier'>pier</a> in winter.</p>"
        "<p id='pier'>往后的海潮从平静的海面吹来。 The tide washes softly onto the shore.</p></body></html>";
    static const char legacy[]="Incoming tide\nA letter from the pier in winter.\n往后的海潮从平静的海面吹来。 The tide washes softly onto the shore.";
    static html_slice_block_t blocks[3];
    for (size_t k=0,start=0;k<3;++k) {
        const char *end=strchr(legacy+start,'\n');
        size_t len=end?(size_t)(end-(legacy+start)):strlen(legacy+start);
        blocks[k]=(html_slice_block_t){(uint32_t)start,(uint32_t)(start+len)}; start+=len+1;
    }
    static char targets[]="#pier";
    size_t trip=(size_t)(strstr(legacy,"pier in winter")-legacy);
    html_link_t link={.offset=trip,.len=4,.href_len=5};
    html_text_t content={.utf8=(char *)legacy,.len=strlen(legacy),.slice_blocks=blocks,.count=3,
        .links=&link,.link_count=1,.strings=targets,.strings_len=sizeof(targets)};
    re_doc_t doc={.ops=&ops,.state=(void *)html,.format=RE_DOC_EPUB};
    EpdRect rect={56,64,572,1060};
    book_layout_set_reading_line(0);book_layout_set_native_heading(0,0);
    book_layout_enable_selection(true);book_layout_set_book_styles(true);
    book_layout_set_links(&link,1);
    assert(book_layout_build_doc(&doc,0,&content,rect,36));
    re_xpointer_t xp;
    assert(book_layout_native_position(trip,0,&xp)&&xp.text_off_hint!=trip);
    re_xpointer_t phrase_start,phrase_end;
    assert(book_layout_native_quote(0,(uint32_t)trip,"from the pier",13,&phrase_start,&phrase_end));
    size_t phrase_off=0;
    assert(book_layout_native_resolve(&phrase_start,0,&phrase_off)&&!memcmp(legacy+phrase_off,"from the pier",13));
    uint32_t legacy_start=0,legacy_end=0;
    assert(book_layout_native_range(0,&phrase_start,&phrase_end,&legacy_start,&legacy_end)&&
        legacy_start==phrase_off&&legacy_end-legacy_start==13);
    assert(!book_layout_native_position(trip,1,&xp));
    size_t rest=0;
    assert(book_layout_native_resolve(&xp,0,&rest)&&rest==trip);
    memset(frames,0xff,sizeof(frames));
    book_layout_draw_page(frames[0],0,rect,36);
    size_t size=0;const book_layout_glyph_t *g=book_layout_glyphs(0,&size);
    assert(g&&size>30);
    bool hit=false;
    for(size_t i=0;i<size;++i) {
        if(g[i].start>=trip&&g[i].start<trip+4){
            assert(g[i].length==1);
            assert(book_layout_link_at(0,g[i].x+g[i].width/2,g[i].y+g[i].height/2)==0);
            hit=true;
        }
    }
    assert(hit);
    save(dir,"product-markup",frames[0]);
    uint32_t epoch=book_layout_generation();
    book_layout_set_reading_line_monochrome(true);
    memset(frames[1],0xff,FRAME);book_layout_draw_page(frames[1],0,rect,36);
    assert(book_layout_generation()==epoch&&memcmp(frames[0],frames[1],FRAME));
    size_t mono=0;
    for(size_t i=0;i<FRAME;++i){
        unsigned a=frames[1][i]&15u,b=frames[1][i]>>4u;
        assert((a==0||a==15)&&(b==0||b==15));mono+=(a==0)+(b==0);
    }
    assert(mono>100);
    book_layout_set_reading_line_monochrome(false);
    book_layout_set_vertical(true);
    assert(book_layout_build_doc(&doc,0,&content,rect,42));
    assert(book_layout_native_resolve(&xp,0,&rest)&&rest==trip);
    const uint32_t vertical_epoch=book_layout_generation();
    memset(frames,0xff,sizeof(frames));
    book_layout_draw_page(frames[0],0,rect,42);
    book_layout_set_reading_line(3);
    book_layout_draw_page(frames[1],0,rect,42);
    assert(book_layout_generation()==vertical_epoch && memcmp(frames[0],frames[1],FRAME));
    book_layout_set_reading_line(0);
    memset(frames,0xff,sizeof(frames));
    book_layout_draw_page(frames[0],0,rect,42);
    save(dir,"vertical-theme-0",frames[0]);
    for(unsigned theme=1;theme<=RE_HEADING_DIAMOND;++theme){
        book_layout_set_native_heading(theme,44);
        assert(book_layout_build_doc(&doc,0,&content,rect,42) && book_layout_uses_native(0));
        assert(book_layout_native_resolve(&xp,0,&rest)&&rest==trip&&!book_layout_page_start_offset(0));
        memset(frames[1],0xff,FRAME);
        book_layout_draw_page(frames[1],0,rect,42);
        assert(memcmp(frames[0],frames[1],FRAME));
        char label[28];snprintf(label,sizeof(label),"vertical-theme-%u",theme);save(dir,label,frames[1]);
    }
    book_layout_set_vertical(false);
    memset(frames,0xff,sizeof(frames));
    book_layout_set_native_heading(0,0);
    assert(book_layout_build_doc(&doc,0,&content,rect,42));
    book_layout_draw_page(frames[0],0,rect,42);
    book_layout_set_native_heading(2,44);
    assert(book_layout_build_doc(&doc,0,&content,rect,42) && book_layout_uses_native(0));
    assert(book_layout_native_resolve(&xp,0,&rest) && rest==trip && !book_layout_page_start_offset(0));
    book_layout_draw_page(frames[1],0,rect,42);
    assert(memcmp(frames[0],frames[1],FRAME));
    book_layout_set_native_heading(0,0);
    doc.state=(void *)"<p>Not the same text</p>";
    assert(book_layout_build_doc(&doc,0,&content,rect,40) && book_layout_uses_native(0));
    arena_denied=true;
    assert(!book_layout_build_doc(&doc,0,&content,rect,40) && !book_layout_page_count());
    arena_denied=false;
    assert(!book_layout_native_position(trip,0,&xp));
    assert(book_layout_build_doc(&doc,0,&content,rect,40) && book_layout_uses_native(0));
    book_layout_set_links(NULL,0);book_layout_free();
    puts("PASS: formatted product path projects glyphs and link hitboxes to legacy text; XPointer survives vertical reflow");
}

static const re_doc_ops_t *select_epub(re_doc_format_t format) {
    return format==RE_DOC_EPUB?&re_fmt_epub.doc:NULL;
}
static re_fragment_kind_t kind_cp1252(const void *state) {
    assert(state);
    return RE_FRAGMENT_HTML_CP1252;
}
typedef struct { const re_doc_t *doc; unsigned fragment,probes; } adapter_probe_t;
static bool adapter_dimensions(void *ctx,const char *path,int *w,int *h) {
    adapter_probe_t *p=ctx;
    unsigned width,height;
    if (re_fmt_epub.dimensions(p->doc->state,p->fragment,path,&width,&height)!=ESP_OK) return false;
    *w=(int)width;*h=(int)height;++p->probes;
    return true;
}
static const uint8_t *adapter_pixels(size_t page,unsigned slot,uint16_t *width,uint16_t *height) {
    (void)page;(void)slot;(void)width;(void)height;
    return NULL;
}
static void product_encodings(const char *fixture) {
    re_doc_t doc={0};
    assert(re_doc_open(&doc,fixture,select_epub)==ESP_OK);
    assert(re_doc_count(&doc)==21 && re_doc_fragment_kind(&doc)==RE_FRAGMENT_HTML_DETECT);
    const EpdRect rect={56,64,572,1060};
    for (unsigned i=0;i<2;++i) {
        html_text_t legacy={0};
        assert(re_fmt_epub.load(doc.state,i,NULL,SIZE_MAX,NULL,&legacy,HTML_BODY_FLOW)==ESP_OK);
        char *sentence=strstr(legacy.utf8,"A genuine EPUB chapter");
        adapter_probe_t art={.doc=&doc,.fragment=i};
        book_layout_set_image_dims(NULL,&art);
        book_layout_set_native_image_source_dims(adapter_dimensions);
        book_layout_set_native_image_pixels(adapter_pixels);
        assert(sentence && book_layout_build_doc(&doc,i,&legacy,rect,34));
        assert(book_layout_uses_native(0));
        if (!i) {
            assert(art.probes==1 && book_layout_native_images(0));
            assert(!strcmp(book_layout_native_image_path(0,0),"illustration.png"));
            assert(book_layout_native_hit(0,1,1,NULL,NULL,NULL)==0);
        } else assert(!art.probes && !book_layout_native_images(0));
        const size_t offset=(size_t)(sentence-legacy.utf8);
        size_t restored=SIZE_MAX;
        re_xpointer_t pointer;
        assert(book_layout_native_position(offset,i,&pointer) && book_layout_native_resolve(&pointer,i,&restored));
        assert(restored==offset);
        book_layout_free();
        html_text_free(&legacy);
    }
    book_layout_set_image_dims(NULL,NULL);
    book_layout_set_native_image_source_dims(NULL);
    book_layout_set_native_image_pixels(NULL);
    re_doc_close(&doc);
    const re_doc_ops_t cp_ops={.count=count,.kind=kind_cp1252,.stream=stream};
    static char normalized[]="Café costs 2 €.";
    html_slice_block_t block={0,sizeof(normalized)-1};
    const html_text_t text={.utf8=normalized,.len=sizeof(normalized)-1,.slice_blocks=&block,.count=1};
    const re_doc_t mobi={.ops=&cp_ops,.state=(void *)"<p>Caf\xe9 costs 2 \x80.</p>",.format=RE_DOC_MOBI6};
    assert(book_layout_build_doc(&mobi,0,&text,rect,34) && book_layout_uses_native(0));
    book_layout_free();
    puts("PASS: real EPUB adapter selects native pages with actual art metadata and BOM; Windows-1252 MOBI markup proves the old UTF-8 offsets");
}

static int flat_leading_delta(const html_text_t *text,EpdRect rect,int px,bool v) {
    memset(frames[0],0xff,FRAME);
    book_layout_draw_page(frames[0],0,rect,px);
    book_layout_adopt_page(0);
    size_t n=0;
    const book_layout_glyph_t *g=book_layout_glyphs(0,&n);
    int first=-1,second=-1;
    for (size_t i=0;i<n;++i) {
        if (g[i].start==text->slice_blocks[0].start) first=v?g[i].x:g[i].y;
        if (g[i].start==text->slice_blocks[1].start) second=v?g[i].x:g[i].y;
    }
    assert(first>=0 && second>=0);
    return v?first-second:second-first;
}

static void product_flat_legacy(const char *dir,const char *fixture) {
    // 真实 EPUB 的不支持矢量使原生书树不能采用，但旧正文都是普通段。
    // Unsupported vector markup prevents adopting the authored tree; its legacy body is ordinary paragraphs.
    re_doc_t doc={0};
    html_text_t old={0};
    assert(re_doc_open(&doc,fixture,select_epub)==ESP_OK);
    assert(re_fmt_epub.load(doc.state,2,NULL,SIZE_MAX,NULL,&old,HTML_BODY_FLOW)==ESP_OK && old.count==92 && !old.image_count);
    assert((old.slice_blocks[0].end_flags&HTML_FLOW_BREAK) && !(old.slice_blocks[1].end_flags&HTML_FLOW_BREAK));
    re_arena_t original;
    re_arena_init(&original,RE_ARENA_BLOCK_SMALL,RE_ARENA_CHAPTER_BUDGET,RE_ARENA_READER_RESERVE);
    re_dom_t *dom=NULL;
    re_xpointer_t authored;
    assert(re_html_load(&original,&doc,2,&dom)==ESP_OK && re_xpointer_from_text(dom,2,0,&authored));
    re_arena_reset(&original);
    const EpdRect rect={56,64,572,1060};

    book_layout_set_book_styles(true);book_layout_enable_selection(true);
    book_layout_set_spacing(150,50);
    size_t saved=SIZE_MAX;
    for (unsigned v=0;v<2;++v) {
        book_layout_set_vertical(v!=0);
        const int px=v?42:36;
        assert(book_layout_build_doc(&doc,2,&old,rect,px) && book_layout_uses_native(0));
        const int tight=flat_leading_delta(&old,rect,px,v!=0);
        old.slice_blocks[0].end_flags&=~HTML_FLOW_BREAK;
        assert(book_layout_build_doc(&doc,2,&old,rect,px) && book_layout_uses_native(0));
        const int separated=flat_leading_delta(&old,rect,px,v!=0);
        assert(tight>0 && separated-tight==ttf_em_px(px)*150/100/2);
        old.slice_blocks[0].end_flags|=HTML_FLOW_BREAK;
        assert(book_layout_build_doc(&doc,2,&old,rect,px));
        const size_t pages=book_layout_page_count();
        assert(pages>2 && book_layout_uses_native(0));
        for (size_t i=0;i<pages;++i) {
            const size_t off=book_layout_page_start_offset(i);
            re_xpointer_t xp={0};
            assert(book_layout_uses_native(i) && off<old.len && book_layout_page_for_offset(off)==i);
            assert(((uint8_t)old.utf8[off]&0xc0)!=0x80 && !book_layout_native_position(off,2,&xp));
        }
        if (!v) saved=book_layout_page_start_offset(1);
        const size_t page=book_layout_page_for_offset(saved);
        assert(book_layout_page_start_offset(page)<=saved && saved<book_layout_page_start_offset(page+1));
        size_t unmodified=SIZE_MAX;
        assert(!book_layout_native_resolve(&authored,2,&unmodified) && unmodified==SIZE_MAX);
        assert(!book_layout_native_landing(&authored,2,&unmodified) && unmodified==SIZE_MAX);
        re_xpointer_t xp={0},end={0};
        assert(!book_layout_native_quote(2,0,"Legacy",6,&xp,&end));
        assert(!book_layout_native_anchor_range(2,0,3,&xp,&end));
        memset(frames,0xff,sizeof(frames));
        book_layout_draw_page(frames[0],page,rect,v?42:36);
        book_layout_draw_cursor_t cursor={0};int result;
        do { result=book_layout_draw_slice(frames[1],page,rect,v?42:36,&cursor); } while (!result);
        assert(result==1 && !memcmp(frames[0],frames[1],FRAME));
        save(dir,v?"legacy-neutral-vertical":"legacy-neutral-horizontal",frames[0]);
        size_t count=0;
        book_layout_adopt_page(page);
        const book_layout_glyph_t *glyphs=book_layout_glyphs(page,&count);
        assert(glyphs && count>10);
        const char *word=strstr(old.utf8+book_layout_page_start_offset(page),"Chinese");
        assert(word && (size_t)(word-old.utf8)+7<book_layout_page_start_offset(page+1));
        unsigned word_glyphs=0;
        for (size_t i=0;i<count;++i) {
            const size_t off=glyphs[i].start;
            assert(off>=book_layout_page_start_offset(page) && off<old.len && ((uint8_t)old.utf8[off]&0xc0)!=0x80);
            if (!v) {
                assert(glyphs[i].x>=rect.x && glyphs[i].x+glyphs[i].width<=rect.x+rect.width);
                if (off>=(size_t)(word-old.utf8) && off<(size_t)(word-old.utf8)+7) ++word_glyphs;
            }
        }
        if (!v) assert(word_glyphs==7);

        size_t origins[64];
        assert(pages<sizeof(origins)/sizeof(*origins));
        for (size_t i=0;i<pages;++i) origins[i]=book_layout_page_start_offset(i);
        const size_t initial_grants=recovery_grants;
        arena_free_capacity=760u*1024u;
        assert(book_layout_build_doc(&doc,2,&old,rect,px) && book_layout_uses_native(0));
        assert(recovery_grants>initial_grants && !book_layout_page_ready(page) && book_layout_page_count()==pages);
        for (size_t i=0;i<pages;++i) assert(book_layout_page_start_offset(i)==origins[i]);
        assert(book_layout_prepare_page(page) && book_layout_page_ready(page));
        memset(frames[1],0xff,FRAME);
        book_layout_draw_page(frames[1],page,rect,px);
        assert(!memcmp(frames[0],frames[1],FRAME));
        const uint32_t generation=book_layout_generation();
        const size_t held=psram;
        arena_free_capacity=RE_ARENA_REPLAY_RESERVE;
        assert(!book_layout_prepare_page(0) && book_layout_page_ready(page) &&
               book_layout_generation()==generation && psram==held);
        arena_free_capacity=SIZE_MAX;
        book_layout_free();
        assert(!psram);
    }
    puts("PASS: native bounded recovery at low PSRAM preserves horizontal and vertical pages and rolls back replay below its floor");
    book_layout_set_vertical(false);
    assert(!old.change_count);
    html_flow_change_t centered[]={{.align=1},{.first=1}};
    old.changes=centered;old.change_count=2;
    assert(book_layout_build_doc(&doc,2,&old,rect,36) && book_layout_uses_native(0));
    book_layout_set_book_styles(false);
    assert(book_layout_build_doc(&doc,2,&old,rect,36) && book_layout_uses_native(0));
    old.changes=NULL;old.change_count=0;
    book_layout_set_book_styles(true);
    arena_denied=true;
    assert(!book_layout_build_doc(&doc,2,&old,rect,36) && !book_layout_page_count() && !psram);
    arena_denied=false;
    assert(book_layout_build_doc(&doc,2,&old,rect,36) && book_layout_uses_native(0));
    book_layout_free();html_text_free(&old);re_doc_close(&doc);
    assert(!psram);
    puts("PASS: real EPUB legacy neutral paragraphs use native horizontal/vertical paging, exact old glyph/page offsets, gapless inline breaks and scalar-only saves");
}

static void product_admitted_replay(const char *fixture,bool authored) {
    reader_session_t session={0};
    html_text_t old={0};
    const EpdRect rect={56,64,572,1060};
    assert(reader_session_open(&session,fixture)==ESP_OK && !psram);
    assert(book_chapter_load_flow(0,&old)==ESP_OK && old.link_count==90);
    book_layout_enable_selection(true);
    for (unsigned v=0;v<2;++v) {
        const int px=v?42:36;
        book_layout_set_vertical(v!=0);
        assert(reader_session_build_layout_at(&session,&old,0,rect,px) && book_layout_uses_native(0));
        re_xpointer_t xp;
        const size_t at=old.slice_blocks[old.count/2].start;
        assert(book_layout_native_position(at,0,&xp)==authored);
        size_t starts[64];
        const size_t pages=book_layout_page_count(),page=pages/2;
        assert(pages>2 && pages<=64);
        for (size_t i=0;i<pages;++i) starts[i]=book_layout_page_start_offset(i);
        memset(frames[0],0xff,FRAME);
        book_layout_draw_page(frames[0],page,rect,px);
        size_t glyph_count=0;
        const book_layout_glyph_t *glyphs=book_layout_glyphs(page,&glyph_count);
        assert(glyphs && glyph_count);
        int x=0,y=0,link=-1;
        for (size_t i=0;i<glyph_count && link<0;++i) {
            x=glyphs[i].x+glyphs[i].width/2; y=glyphs[i].y+glyphs[i].height/2;
            link=book_layout_link_at(page,x,y);
        }
        assert(link>=0);
        reader_session_release_layout(&session);
        assert(psram==RE_ARENA_REPLAY_BANK_BYTES);

        arena_denied=true;
        assert(reader_session_build_layout_at(&session,&old,0,rect,px) && book_layout_uses_native(0));
        assert(psram==RE_ARENA_REPLAY_BANK_BYTES && book_layout_page_count()==pages && !book_layout_page_ready(page));
        assert(book_layout_native_position(at,0,&xp)==authored);
        for (size_t i=0;i<pages;++i) assert(book_layout_page_start_offset(i)==starts[i]);
        const size_t calls=arena_calls;
        assert(book_layout_prepare_page(page) && book_layout_page_ready(page));
        assert(book_layout_prepare_page(page-1) && book_layout_prepare_page(page));
        memset(frames[1],0xff,FRAME);
        book_layout_draw_page(frames[1],page,rect,px);
        assert(book_layout_link_at(page,x,y)==link && !memcmp(frames[0],frames[1],FRAME));
        assert(arena_calls==calls && psram==RE_ARENA_REPLAY_BANK_BYTES);
        arena_denied=false;
    }
    book_layout_set_vertical(false);
    reader_session_close(&session);
    html_text_free(&old);
    assert(!psram);
    puts("PASS: one admitted PSRAM bank keeps a real EPUB native under total fresh-grant denial, with identical horizontal/vertical pixels, offsets and links");
}

static bool product_retired_art_dims(void *ctx,int image,int *w,int *h) {
    (void)ctx;
    if (image<0 || image>1) return false;
    *w=572; *h=1060;
    return true;
}
static void product_no_old_paging(void) {
    const EpdRect rect={56,64,572,1060};
    static char body[]="\xef\xbf\xbc\n\xef\xbf\xbc";
    static char *images[]={"a.png","b.png"};
    html_slice_block_t blocks[]={{0,3|HTML_SLICE_IMAGE},{4,7|HTML_SLICE_IMAGE}};
    html_flow_change_t images_at[]={{.art=1},{.first=1,.art=2}};
    html_text_t art={.utf8=body,.len=sizeof(body)-1,.slice_blocks=blocks,.count=2,.changes=images_at,.change_count=2,.images=images,.image_count=2};
    book_layout_set_native_image_pixels(adapter_pixels);
    book_layout_set_image_dims(product_retired_art_dims,NULL);
    for (unsigned v=0;v<2;++v) {
        book_layout_set_vertical(v!=0);
        assert(book_layout_build_doc(NULL,0,&art,rect,36) && book_layout_uses_native(0));
        assert(book_layout_page_count()==2);
        for (size_t i=0;i<2;++i) {
            assert(book_layout_page_start_offset(i)==blocks[i].start && book_layout_page_image_count(i)==1);
            assert(book_layout_page_image(i)==(int)i && !strcmp(book_layout_native_image_path(i,0),images[i]));
        }
        book_layout_free();
        arena_denied=true;
        // 无已准入的储备时不能偷偷进入旧排版；静态单图和全隐藏章不需要分页。
        // Without an admitted reserve there is no legacy fallback; static single art and hidden chapters need no paginator.
        assert(!book_layout_build_doc(NULL,0,&art,rect,36) && !book_layout_page_count());
        html_text_t single=art;
        single.len=3; single.count=single.image_count=1;
        // 裁剪单图时不得采用越过正文尾部的样式事件。/ A single-art view must reject events beyond its last range.
        assert(!book_layout_build_doc(NULL,0,&single,rect,36) && !book_layout_page_count());
        single.change_count=1;
        assert(book_layout_build_doc(NULL,0,&single,rect,36) && book_layout_page_image(0)==0);
        book_layout_set_images_visible(false);
        assert(book_layout_build_doc(NULL,0,&art,rect,36) && book_layout_page_is_hidden_image(0));
        book_layout_set_images_visible(true);
        arena_denied=false;
        book_layout_free();
    }
    book_layout_set_vertical(false);
    book_layout_set_image_dims(NULL,NULL);
    book_layout_set_native_image_pixels(NULL);
    assert(!psram);
    puts("PASS: the product build uses native pagination for art sequences and keeps that path under the admission policy");
}

typedef struct { int from,to,cross; unsigned glyphs; size_t start; } legacy_extent_t;
static void measure_legacy_styled(const html_text_t *text,EpdRect rect,int px,bool vertical,legacy_extent_t extents[4]) {
    memset(frames,0xff,sizeof(frames));
    book_layout_draw_page(frames[0],0,rect,px);
    book_layout_draw_cursor_t draw={0};int result;
    do { result=book_layout_draw_slice(frames[1],0,rect,px,&draw); } while(!result);
    assert(result==1 && !memcmp(frames[0],frames[1],FRAME));
    book_layout_adopt_page(0);
    size_t count=0;
    const book_layout_glyph_t *glyphs=book_layout_glyphs(0,&count);
    assert(glyphs && count>=12);
    for (unsigned k=0;k<4;++k) {
        legacy_extent_t e={.from=INT32_MAX,.to=-1,.start=SIZE_MAX};
        const html_slice_block_t *b=&text->slice_blocks[k];
        for (size_t i=0;i<count;++i) {
            const book_layout_glyph_t *g=&glyphs[i];
            if (g->start<b->start || g->start>=html_span_end(b)) continue;
            assert(((uint8_t)text->utf8[g->start]&0xc0u)!=0x80u);
            int a=vertical?g->y:g->x,end=a+(vertical?g->height:g->width);
            int cross=vertical?-g->x:g->y;
            if (!e.glyphs) e.cross=cross;
            assert(cross==e.cross);
            if (a<e.from) e.from=a;
            if (end>e.to) e.to=end;
            if (g->start<e.start) e.start=g->start;
            ++e.glyphs;
        }
        assert(e.glyphs>=2);
        extents[k]=e;
    }
}
static void product_styled_legacy(const char *dir,const char *fixture) {
    re_doc_t doc={0};html_text_t old={0};
    assert(re_doc_open(&doc,fixture,select_epub)==ESP_OK);
    assert(re_fmt_epub.load(doc.state,3,NULL,SIZE_MAX,NULL,&old,HTML_BODY_FLOW)==ESP_OK && old.count==68);
    assert(fixture_style(&old,1).align==1 && fixture_style(&old,1).before==100 && fixture_style(&old,1).after==50);
    assert(fixture_style(&old,2).align==2 && fixture_style(&old,2).before==25 && fixture_style(&old,3).indent==200);
    const EpdRect rect={56,64,572,1060};

    book_layout_set_spacing(150,50);book_layout_set_typography(0);
    book_layout_set_first_line_indent(0);book_layout_set_first_line_indent_adjust(0);
    book_layout_enable_selection(true);
    for (unsigned v=0;v<2;++v) {
        const int px=v?42:36;
        book_layout_set_vertical(v!=0);book_layout_set_book_styles(true);
        assert(book_layout_build_doc(&doc,3,&old,rect,px) && book_layout_uses_native(0));
        assert(book_layout_page_count()>2);
        legacy_extent_t styled[4],neutral[4];
        measure_legacy_styled(&old,rect,px,v!=0,styled);
        save(dir,v?"legacy-styled-vertical":"legacy-styled-horizontal",frames[0]);
        const int from=v?rect.y:rect.x,to=from+(v?rect.height:rect.width);
        assert(abs(styled[1].from+styled[1].to-from-to)<=2 && abs(styled[2].to-to)<=2);
        assert(styled[0].from==from && styled[3].from==from+2*ttf_em_px(px) && styled[3].start==old.slice_blocks[3].start);
        for (size_t page=0;page<book_layout_page_count();++page) {
            size_t offset=book_layout_page_start_offset(page);
            re_xpointer_t pos;
            assert(offset<old.len && ((uint8_t)old.utf8[offset]&0xc0u)!=0x80u &&
                book_layout_page_for_offset(offset)==page && !book_layout_native_position(offset,3,&pos));
        }
        // 保证样式关闭不丢正文，且原来的前后距在两方向都实际退出。/ Turning styles off preserves the text and removes both margins in both directions.
        book_layout_set_book_styles(false);
        assert(book_layout_build_doc(&doc,3,&old,rect,px) && book_layout_uses_native(0));
        measure_legacy_styled(&old,rect,px,v!=0,neutral);
        assert(neutral[0].from==from && neutral[1].from==from && neutral[2].from==from);
        assert(styled[1].start==neutral[1].start && styled[2].start==neutral[2].start && styled[3].start+3==neutral[3].start);
        const int em=ttf_em_px(px);
        assert(styled[1].cross-styled[0].cross-(neutral[1].cross-neutral[0].cross)==em);
        assert(styled[2].cross-styled[1].cross-(neutral[2].cross-neutral[1].cross)==em/2+em/4);
        book_layout_set_book_styles(true);book_layout_set_first_line_indent(1);
        assert(book_layout_build_doc(&doc,3,&old,rect,px) && book_layout_uses_native(0));
        measure_legacy_styled(&old,rect,px,v!=0,neutral);
        assert(neutral[0].from==styled[0].from && neutral[3].from==styled[3].from);
        assert(neutral[1].from==styled[1].from && neutral[2].from==styled[2].from);
        book_layout_set_first_line_indent(0);
        arena_denied=true;
        assert(!book_layout_build_doc(&doc,3,&old,rect,px) && !book_layout_page_count() && !psram);
        arena_denied=false;
        assert(book_layout_build_doc(&doc,3,&old,rect,px) && book_layout_uses_native(0));
        measure_legacy_styled(&old,rect,px,v!=0,neutral);
        for (unsigned i=0;i<4;++i) assert(styled[i].start==neutral[i].start && styled[i].cross==neutral[i].cross);
        save(dir,v?"styled-retry-vertical":"styled-retry-horizontal",frames[0]);
    }
    book_layout_set_vertical(false);
    book_layout_set_first_line_indent(2);
    book_layout_free();html_text_free(&old);re_doc_close(&doc);
    assert(!psram);
    puts("PASS: real EPUB projected indents, alignment and margins use native rows/columns, preserving bytes and recovery after denial");
}

static bool pressure_projection_dimensions(void *ctx,int image,int *w,int *h) {
    assert(image>=0 && image<2);
    if (!image) return adapter_dimensions(ctx,"illustration.png",w,h);
    // 第二张图头不可读，仍须把旧整页插图槽交回给外层。/ An unreadable second header still needs the outer whole-page art slot.
    ++((adapter_probe_t *)ctx)->probes;
    return false;
}
static const uint8_t *pressure_image_pixels(size_t page,unsigned slot,uint16_t *width,uint16_t *height) {
    (void)page;(void)slot;
    *width=73; *height=48;
    return portrait;
}
static size_t pressure_image_pages(const html_text_t *chapter,size_t pages,size_t art_pages[2],bool compare,bool sentinel) {
    size_t count=0;
    for (size_t i=0;i<pages;++i) {
        const int slots=book_layout_page_image_count(i);
        for (int slot=0;slot<slots;++slot) {
            int image,y,w,h;
            assert(count<2 && book_layout_page_image_at(i,slot,&image,&y,&w,&h));
            assert(image==(int)count && y>=0 && w==73 && h==48);
            if (compare) assert(art_pages[count]==i);
            else art_pages[count]=i;
            ++count;
        }
        if (!slots && sentinel && book_layout_page_image(i)==1) {
            assert(count==1 && !book_layout_native_images(i));
            if (compare) assert(art_pages[count]==i);
            else art_pages[count]=i;
            ++count;
        }
    }
    assert(count==chapter->image_count);
    return count;
}
static uint8_t product_title_style=APP_BOOK_TITLE_STYLE_ORIGINAL;
static void product_markup_pressure(const char *fixture,bool projected,bool illustrated) {
    const unsigned chapter=illustrated?(projected?19:18):projected?16:17;
    const EpdRect rect={56,64,572,1060};
    const int px=36;
    const bool semantic=projected && illustrated;
    reader_session_t session={0};
    html_text_t chapter_text={0};
    assert(reader_session_open(&session,fixture)==ESP_OK);
    assert(book_chapter_load_flow(chapter,&chapter_text)==ESP_OK && chapter_text.count==(illustrated?516u:projected?513u:514u) &&
           chapter_text.link_count==512 && chapter_text.image_count==(illustrated?2u:0u));
    book_layout_set_book_styles(true);
    book_layout_set_first_line_indent(2);book_layout_enable_selection(true);
    adapter_probe_t probe={.doc=reader_session_document(&session),.fragment=chapter};
    if (illustrated) {
        memset(portrait,0x55,sizeof(portrait));
        book_layout_set_images_visible(true);
        book_layout_set_native_image_source_dims(projected?NULL:adapter_dimensions);
        book_layout_set_native_image_pixels(pressure_image_pixels);
    }
    for (unsigned v=0;v<2;++v) {
        book_layout_set_vertical(v!=0);
        if(semantic){assert((chapter_text.slice_blocks[0].end_flags&HTML_FLOW_HEADING));product_title_style=2;}
        arena_peak=0;
        if (illustrated) book_layout_set_image_dims(projected?pressure_projection_dimensions:NULL,&probe);
        assert(reader_session_build_layout_at(&session,&chapter_text,chapter,rect,px) &&
               book_layout_uses_native(0));
        const size_t pages=book_layout_page_count(),page=pages-3,offset=book_layout_page_start_offset(page);
        const size_t full_peak=arena_peak,full_resident=psram;
        assert(pages>40 && book_layout_page_ready(page));
        if (semantic) assert(book_layout_page_start_offset(0)==0);
        re_xpointer_t position;
        assert(book_layout_native_position(offset,(uint16_t)chapter,&position)!=projected);
        const size_t bytes=pages*sizeof(size_t);
        size_t *starts=malloc(bytes);assert(starts);
        for (size_t i=0;i<pages;++i) starts[i]=book_layout_page_start_offset(i);
        memset(frames[1],0xff,FRAME);book_layout_draw_page(frames[1],page,rect,px);
        size_t count=0;
        const book_layout_glyph_t *glyph=book_layout_glyphs(page,&count);
        assert(glyph && count);
        int x=0,y=0,link=-1;
        for (size_t i=0;i<count && link<0;++i) {
            x=glyph[i].x+glyph[i].width/2;y=glyph[i].y+glyph[i].height/2;
            link=book_layout_link_at(page,x,y);
        }
        assert(link>=0);
        size_t art_pages[2];
        uint8_t *art_frame=NULL;
        if (illustrated) {
            assert(pressure_image_pages(&chapter_text,pages,art_pages,false,projected)==2);
            art_frame=malloc(FRAME);assert(art_frame);
            memset(art_frame,0xff,FRAME);book_layout_draw_page(art_frame,art_pages[1],rect,px);
            assert((memchr(art_frame,0x55,FRAME)!=NULL)!=projected);
        }
        reader_session_release_layout(&session);assert(!psram);
        // 两方向临时页不同；限额需同时排除整章驻留、容纳降级后单页。
        // The directions have different scratch peaks; each cap rejects full retention but admits one page.
        const size_t cap=(projected?(v?480u:2048u):(v?768u:2048u))*1024u;
        assert(full_peak>cap);
        arena_limit=cap;arena_peak=0;probe.probes=0;
        if (illustrated) book_layout_set_image_dims(projected?pressure_projection_dimensions:NULL,&probe);
        assert(reader_session_build_layout_at(&session,&chapter_text,chapter,rect,px) &&
               book_layout_uses_native(page) && !book_layout_page_ready(page));
        assert(book_layout_page_count()==pages);
        if (semantic) assert(book_layout_page_start_offset(0)==0);
        for (size_t i=0;i<pages;++i) assert(book_layout_page_start_offset(i)==starts[i]);
        assert(book_layout_page_for_offset(offset)==page && book_layout_prepare_page(page));
        if (!projected) {
            size_t landed=SIZE_MAX;
            assert(book_layout_native_resolve(&position,(uint16_t)chapter,&landed) && landed==offset);
        }
        memset(frames[0],0xff,FRAME);book_layout_draw_page(frames[0],page,rect,px);
        assert(book_layout_link_at(page,x,y)==link && !memcmp(frames[0],frames[1],FRAME));
        assert(book_layout_prepare_page(page-1) && book_layout_prepare_page(page));
        memset(frames[0],0xff,FRAME);book_layout_draw_page(frames[0],page,rect,px);
        assert(book_layout_link_at(page,x,y)==link && !memcmp(frames[0],frames[1],FRAME));
        if (illustrated) {
            assert(probe.probes==(projected?3u:1u) && pressure_image_pages(&chapter_text,pages,art_pages,true,projected)==2);
            const size_t art=art_pages[1];
            // 不同行高下倒数第三页也可能含第二张图。拒绝分配前先确保跨页。
            // The third-last page can now contain the second image. Require a real transition before denying allocation.
            const size_t previous=art==page?page-1:page;
            assert(book_layout_prepare_page(previous) && !book_layout_page_ready(art));
            arena_denied=true;
            assert(!book_layout_prepare_page(art) && book_layout_page_ready(previous));
            arena_denied=false;
            assert(book_layout_prepare_page(art) && book_layout_native_images(art)!=projected);
            if (projected) assert(book_layout_page_image(art)==1);
            else assert(!strcmp(book_layout_native_image_path(art,0),chapter_text.images[1]));
            memset(frames[0],0xff,FRAME);book_layout_draw_page(frames[0],art,rect,px);
            assert(!memcmp(art_frame,frames[0],FRAME) && probe.probes==(projected?3u:1u));
            if (projected) {
                assert(book_layout_prepare_page(art_pages[0]) && book_layout_native_images(art_pages[0]));
                assert(!strcmp(book_layout_native_image_path(art_pages[0],0),chapter_text.images[0]));
                assert(probe.probes==3);
            }
            free(art_frame);
        }
        printf("%s EPUB %s: full peak %zu B, bounded cap %zu B, resident %zu -> %zu B, page %zu/%zu\n",
            illustrated?(projected?"Projected-illustrated":"Authored-illustrated"):projected?"Projected":"Authored",v?"vertical":"horizontal",full_peak,cap,full_resident,psram,page+1,pages);
        free(starts);reader_session_release_layout(&session);assert(!psram);
        arena_limit=SIZE_MAX;
    }
    book_layout_set_vertical(false);
    if (illustrated) {
        book_layout_set_image_dims(NULL,NULL); book_layout_set_native_image_pixels(NULL);
        book_layout_set_native_image_source_dims(NULL);
    }
    product_title_style=APP_BOOK_TITLE_STYLE_ORIGINAL;
    html_text_free(&chapter_text);reader_session_close(&session);assert(!psram);
}

static const book_layout_glyph_t *draw_projected_page(size_t page,EpdRect rect,int px,size_t *n) {
    memset(frames,0xff,sizeof(frames));
    book_layout_draw_page(frames[0],page,rect,px);
    book_layout_draw_cursor_t draw={0};int result;
    do { result=book_layout_draw_slice(frames[1],page,rect,px,&draw); } while(!result);
    assert(result==1 && !memcmp(frames[0],frames[1],FRAME));
    book_layout_adopt_page(page);
    return book_layout_glyphs(page,n);
}
static void assert_projected_byte(size_t at,EpdRect rect,int px) {
    const size_t page=book_layout_page_for_offset(at);
    assert(book_layout_uses_native(page));
    size_t n=0;const book_layout_glyph_t *g=draw_projected_page(page,rect,px,&n);
    unsigned matches=0;
    for (size_t i=0;i<n;++i) matches+=g[i].start==at;
    assert(matches==1);
}
static void product_legacy_heading(const char *fixture) {
    re_doc_t doc={0};html_text_t old={0},only={0};
    assert(re_doc_open(&doc,fixture,select_epub)==ESP_OK);
    assert(re_fmt_epub.load(doc.state,4,NULL,SIZE_MAX,NULL,&old,HTML_BODY_FLOW)==ESP_OK && old.count==41 && (old.slice_blocks[0].end_flags&HTML_FLOW_HEADING));
    assert(re_fmt_epub.load(doc.state,5,NULL,SIZE_MAX,NULL,&only,HTML_BODY_FLOW)==ESP_OK && only.count==2);
    assert((only.slice_blocks[0].end_flags&HTML_FLOW_BREAK) && (only.slice_blocks[1].end_flags&HTML_FLOW_HEADING));
    const EpdRect rect={56,64,572,1060};
    uint8_t *neutral=malloc(FRAME);assert(neutral);
    book_layout_set_book_styles(true);book_layout_set_first_line_indent(0);book_layout_enable_selection(true);
    for (unsigned v=0;v<2;++v) {
        book_layout_set_vertical(v!=0);
        const int px=v?42:36;
        for(unsigned theme=0;theme<=RE_HEADING_DIAMOND;++theme){
            book_layout_set_native_heading(theme,56);
            assert(book_layout_build_doc(&doc,4,&old,rect,px) && book_layout_uses_native(0));
            assert(book_layout_page_start_offset(0)==0);
            re_xpointer_t xp;
            assert(!book_layout_native_position(old.slice_blocks[1].start,4,&xp));
            assert_projected_byte(0,rect,px);
            if(theme)assert(memcmp(neutral,frames[0],FRAME));
            else memcpy(neutral,frames[0],FRAME);
            assert_projected_byte(old.slice_blocks[1].start,rect,px);
            assert(book_layout_build_doc(&doc,5,&only,rect,px) && book_layout_page_count()==1);
            if(!v && theme>=RE_HEADING_EMBLEM && theme<=RE_HEADING_PLAIN){
                // 对照上一份分步绘制：空格和 br 分隔的章号须生成逐像素一致的经典题头。
                // Compare with the previous sliced paint: a space and br must yield identical classic heading pixels.
                const size_t band=(size_t)rect.y*W/2;
                memset(frames[0],0xff,FRAME);book_layout_draw_page(frames[0],0,rect,px);
                assert(!memcmp(frames[0]+band,frames[1]+band,294u*W/2));
            }
            assert_projected_byte(0,rect,px);
            assert_projected_byte(only.slice_blocks[1].start,rect,px);
        }
    }
    free(neutral);book_layout_set_vertical(false);book_layout_set_first_line_indent(2);book_layout_set_native_heading(0,0);
    book_layout_free();html_text_free(&old);html_text_free(&only);re_doc_close(&doc);
    assert(!psram);
    puts("PASS: projected EPUB headings keep every original anchor for all six horizontal and vertical heading settings");
}

static void product_heading_links(const char *fixture) {
    re_doc_t doc={0};html_text_t old={0};
    const uint16_t fragment=15;
    const int px=36;
    assert(re_doc_open(&doc,fixture,select_epub)==ESP_OK);
    assert(re_fmt_epub.load(doc.state,fragment,NULL,SIZE_MAX,NULL,&old,HTML_BODY_FLOW)==ESP_OK &&
           old.count==3 && old.link_count==2 && (old.slice_blocks[0].end_flags&HTML_FLOW_HEADING));
    const size_t body=old.slice_blocks[1].start;
    assert(old.links[0].offset+old.links[0].len<body && old.links[1].offset==body);
    book_layout_enable_selection(true);book_layout_set_book_styles(true);
    book_layout_set_links(old.links,old.link_count);book_layout_set_first_line_indent(0);
    uint8_t *baseline=malloc(FRAME);assert(baseline);
    for(unsigned v=0;v<2;++v){
        const EpdRect rect={56,64,572,1060};book_layout_set_vertical(v!=0);
        book_layout_set_native_heading(0,0);
        assert(book_layout_build_doc(&doc,fragment,&old,rect,px) && book_layout_uses_native(0));
        assert_projected_byte(old.links[0].offset,rect,px);
        memcpy(baseline,frames[0],FRAME);
        book_layout_set_native_heading(2,56);
        assert(book_layout_build_doc(&doc,fragment,&old,rect,px) && book_layout_uses_native(0));
        const size_t page=book_layout_page_for_offset(old.links[0].offset);
        size_t n=0;const book_layout_glyph_t *g=draw_projected_page(page,rect,px,&n);
        assert(!memcmp(baseline,frames[0],FRAME));
        // 旧链接范围可能包含起始空格；检查第一个有墨迹的字格。/ A link may start with a space; check its first ink-bearing cell.
        size_t label=old.links[0].offset;
        while(old.utf8[label]==' ')++label;
        bool found=false;
        for(size_t i=0;i<n;++i)if(g[i].start==label){
            assert(book_layout_link_at(page,g[i].x+g[i].width/2,g[i].y+g[i].height/2)==0);found=true;
        }
        assert(found);
        assert_projected_byte(body,rect,px);
    }
    free(baseline);
    // 受压时走原生索引；完全拒绝时不能提交伪造分页，解除压力后两个链接仍须可命中。
    // Use the native index under pressure; on total denial publish no pages and verify both links after retry.
    for (unsigned severe=0;severe<2;++severe) {
        arena_denied=severe!=0;
        arena_free_capacity=severe?SIZE_MAX:760u*1024u;
        for (unsigned v=0;v<2;++v) {
            const EpdRect rect={56,64,572,250};
            book_layout_set_vertical(v!=0);
            if (severe) {
                assert(!book_layout_build_doc(&doc,fragment,&old,rect,px) && !book_layout_page_count());
                arena_denied=false;
            }
            assert(book_layout_build_doc(&doc,fragment,&old,rect,px) && book_layout_uses_native(0));
            assert(book_layout_page_start_offset(0)==0);
            for (size_t i=0;i<2;++i) {
                const html_link_t *link=&old.links[i];
                size_t label=link->offset;
                while(old.utf8[label]==' ')++label;
                const size_t page=book_layout_page_for_offset(label);
                size_t n=0;const book_layout_glyph_t *g=draw_projected_page(page,rect,px,&n);
                bool hit=false;
                for (size_t j=0;j<n;++j) if(g[j].start==label)
                    hit=book_layout_link_at(page,g[j].x+g[j].width/2,g[j].y+g[j].height/2)==(int)i;
                assert(hit);
            }
            arena_denied=severe!=0;
        }
    }
    arena_denied=false;
    arena_free_capacity=SIZE_MAX;
    book_layout_set_native_heading(0,0);book_layout_set_vertical(false);
    book_layout_set_links(NULL,0);book_layout_set_first_line_indent(2);
    book_layout_free();html_text_free(&old);re_doc_close(&doc);assert(!psram);
    puts("PASS: projected EPUB title links stay visible and hit the original index; product denial and retry preserve both original labels and indexes");
}

static void product_face(void){
    static const char html[]="<p>Before <span style='font-family: ChapterFixture'>Wide text</span> after.</p>";
    static char legacy[]="Before Wide text after.";
    FILE *f=fopen("main/assets/clock-font/ChakraPetch-Bold.ttf","rb");
    assert(f && !fseek(f,0,SEEK_END));long len=ftell(f);
    assert(len>0 && !fseek(f,0,SEEK_SET));
    uint8_t *bytes=malloc((size_t)len);
    assert(bytes && fread(bytes,1,(size_t)len,f)==(size_t)len && !fclose(f));
    int slot=ttf_font_open_mem(bytes,(size_t)len,"ChapterFixture");assert(slot>0);
    html_run_t runs[]={{.offset=0,.len=7},{.offset=7,.len=9,.slot=(uint8_t)slot},
        {.offset=16,.len=sizeof(legacy)-1-16}};
    html_slice_block_t block={0,sizeof(legacy)-1};
    html_text_t content={.utf8=legacy,.len=sizeof(legacy)-1,.slice_blocks=&block,.count=1,.runs=runs,.run_count=3};
    re_doc_t doc={.ops=&ops,.state=(void *)html,.format=RE_DOC_EPUB};
    EpdRect rect={56,64,572,1060};
    book_layout_set_runs(runs,3);
    book_layout_set_native_face((unsigned)slot,re_css_family_key("ChapterFixture",14));
    assert(book_layout_build_doc(&doc,0,&content,rect,36));
    re_xpointer_t p;
    assert(book_layout_native_position(7,0,&p));
    memset(frames,0xff,sizeof(frames));book_layout_draw_page(frames[0],0,rect,36);
    // 跨标签的同字体字串允许缩进换行，但保留空格或真实异字体字形仍须回退。
    // A shared face may span collapsed indentation, never preserved spaces or a mismatched visible glyph.
    const char *split[]={
        "<p>Before <span style='font-family:ChapterFixture'>Wide</span>\n   <b style='font-family:ChapterFixture'>text</b> after.</p>",
        "<p>Before <span style='font-family:ChapterFixture'>Wide</span><i style='white-space:pre'> </i><b style='font-family:ChapterFixture'>text</b> after.</p>",
        "<p>Before <span style='font-family:ChapterFixture'>Wide </span>t<b style='font-family:ChapterFixture'>ext</b> after.</p>"};
    for (unsigned i=0;i<3;++i) {
        doc.state=(void *)split[i];
        assert(book_layout_build_doc(&doc,0,&content,rect,36) && book_layout_uses_native(0));
        assert(book_layout_native_position(7,0,&p)==(i==0));
    }
    doc.state=(void *)html;
    book_layout_set_native_face((unsigned)slot,0);
    assert(book_layout_build_doc(&doc,0,&content,rect,36) && book_layout_uses_native(0) &&
        book_layout_native_family((unsigned)slot) && !book_layout_native_position(7,0,&p));
    book_layout_set_book_styles(false);
    assert(book_layout_build_doc(&doc,0,&content,rect,36)&&book_layout_native_position(7,0,&p));
    book_layout_draw_page(frames[1],0,rect,36);
    assert(memcmp(frames[0],frames[1],FRAME));
    book_layout_set_book_styles(true);
    book_layout_set_runs(NULL,0);book_layout_free();ttf_font_close_embedded();
    puts("PASS: resident embedded face in native body, unresolved fallback and book-style off");
}

static unsigned image_probes, image_borrows;
static uint16_t image_sizes[3][2];
static uint8_t prepared[3][2000];
static bool product_image_dimensions(void *ctx,const char *path,int *w,int *h) {
    (void)ctx;
    ++image_probes;
    if (!strcmp(path,"note.png")) { *w=19; *h=20; return true; }
    if (!strcmp(path,"inset.png")) { *w=96; *h=31; return true; }
    if (!strcmp(path,"wide.png")) { *w=900; *h=152; return true; }
    return false;
}
static const uint8_t *product_image_borrow(size_t page,unsigned slot,uint16_t *w,uint16_t *h) {
    assert(page==0 && slot<3);
    ++image_borrows;
    *w=image_sizes[slot][0]; *h=image_sizes[slot][1];
    return prepared[slot];
}
typedef struct {
    adapter_probe_t epub;
    const html_text_t *content;
    unsigned seen[3];
    bool unavailable;
} projected_probe_t;
static bool projected_dimensions(void *ctx,int index,int *w,int *h) {
    projected_probe_t *p=ctx;
    assert(index>=0 && index<3 && (size_t)index<p->content->image_count);
    ++p->seen[index];
    return !p->unavailable && adapter_dimensions(&p->epub,p->content->images[index],w,h);
}
static int missing_projected_pixels=-1;
static const uint8_t *projected_pixels(size_t page,unsigned slot,uint16_t *w,uint16_t *h) {
    int index,width,height;
    assert(book_layout_page_image_at(page,(int)slot,&index,NULL,&width,&height) && index>=0 && index<3);
    assert(width==73 && height==48);
    ++image_borrows;
    *w=(uint16_t)width;*h=(uint16_t)height;
    return index==missing_projected_pixels?NULL:prepared[index];
}
static void count_layout_allocation(void *ctx,const void *allocation) {
    if (allocation) ++*(unsigned *)ctx;
}
static void product_legacy_art(const char *fixture) {
    re_doc_t doc={0};html_text_t old={0},only={0};
    assert(re_doc_open(&doc,fixture,select_epub)==ESP_OK);
    assert(re_fmt_epub.load(doc.state,6,NULL,SIZE_MAX,NULL,&old,HTML_BODY_FLOW)==ESP_OK && old.image_count==2 && old.count==4);
    assert(re_fmt_epub.load(doc.state,7,NULL,SIZE_MAX,NULL,&only,HTML_BODY_FLOW)==ESP_OK && only.image_count==1 && only.count==1);
    assert((fixture_style(&old,0).art-1)==0 && (fixture_style(&old,2).art-1)==1 && !strcmp(old.images[0],old.images[1]));
    projected_probe_t probe={.epub={.doc=&doc,.fragment=6},.content=&old};
    const EpdRect rect={114,64,490,1060};
    const int px=36,top_gap=9;
    book_layout_set_book_styles(true);book_layout_set_first_line_indent(0);
    book_layout_set_legacy_art_top_gap(top_gap);
    book_layout_set_image_dims(projected_dimensions,&probe);
    book_layout_set_native_image_pixels(projected_pixels);
    book_layout_enable_selection(true);
    memset(prepared[0],0x66,sizeof(prepared[0]));memset(prepared[1],0x99,sizeof(prepared[1]));
    for (unsigned v=0;v<2;++v) for (unsigned bleed=0;bleed<2;++bleed) {
        book_layout_set_vertical(v!=0);book_layout_set_image_bleed_width(bleed?W:0);
        probe.seen[0]=probe.seen[1]=0;
        assert(book_layout_build_doc(&doc,6,&old,rect,px) && book_layout_uses_native(0));
        const unsigned first_probes=probe.seen[0],second_probes=probe.seen[1];
        assert(first_probes>=1 && second_probes>=1);
        re_xpointer_t xp;
        assert(book_layout_page_start_offset(0)==0 && !book_layout_native_position(0,6,&xp));
        assert(book_layout_page_count()==(v?4u:1u));
        unsigned seen=0;
        for (size_t page=0;page<book_layout_page_count();++page) {
            size_t n=0;
            const unsigned borrows=image_borrows;
            const book_layout_glyph_t *g=draw_projected_page(page,rect,px,&n);
            const int slots=book_layout_page_image_count(page);
            assert(image_borrows==borrows+2u*(unsigned)slots);
            if (!v || slots==0) {
                assert(g && n && g[0].start==old.slice_blocks[page==3?3:1].start);
                if (!v) {
                    size_t after=0;
                    while(after<n && g[after].start<old.slice_blocks[3].start) ++after;
                    assert(after<n && g[after].start==old.slice_blocks[3].start);
                }
            } else assert(!n);
            for (int slot=0;slot<slots;++slot) {
                int index,y,w,h;
                assert(book_layout_native_images(page) && book_layout_page_image_at(page,slot,&index,&y,&w,&h));
                assert(index==(int)seen && w==73 && h==48 && ((v || !seen)?y==0:y>0));
                assert(!strcmp(book_layout_native_image_path(page,(unsigned)slot),old.images[index]));
                const size_t at=old.slice_blocks[seen*2].start;
                assert(book_layout_page_for_offset(at)==page);
                assert(book_layout_page_image(page)==(v?index:-1));
                if (v) assert(book_layout_page_start_offset(page)==at);
                const int x=bleed?(W-w)/2:rect.x+(rect.width-w)/2;
                const unsigned tone=seen?9u:6u;
                const int ink_y=rect.y+y-((bleed && !y)?top_gap:0);
                EpdRect ink;
                assert(book_layout_native_image_bounds(page,(unsigned)slot,&ink));
                assert(ink.x==x && ink.y==ink_y && ink.width==w && ink.height==h);
                assert(product_tone(x,ink_y)==tone && product_tone(x+w-1,ink_y+h-1)==tone);
                assert(product_tone(x,ink_y-1)==15 && product_tone(x-1,ink_y+h/2)==15 && product_tone(x+w,ink_y+h/2)==15);
                ++seen;
            }
        }
        assert(seen==2 && probe.seen[0]==first_probes && probe.seen[1]==second_probes);
    }
    book_layout_set_vertical(false);book_layout_set_image_bleed_width(0);book_layout_set_legacy_art_top_gap(0);
    // 封页后图片缓存缺失不应错借下一槽，也不应中断图后的正文。/ Missing prepared pixels must not borrow the next slot or stop later text.
    for (int missing=0;missing<2;++missing) {
        missing_projected_pixels=missing;
        assert(book_layout_build_doc(&doc,6,&old,rect,px) && book_layout_page_image_count(0)==2);
        size_t glyph_count=0;
        const book_layout_glyph_t *cells=draw_projected_page(0,rect,px,&glyph_count);
        assert(cells && glyph_count && cells[0].start==old.slice_blocks[1].start && cells[glyph_count-1].start>=old.slice_blocks[3].start);
        for (int slot=0;slot<2;++slot) {
            int image,y,w,h;
            assert(book_layout_page_image_at(0,slot,&image,&y,&w,&h) && image==slot);
            assert(product_tone(rect.x+(rect.width-w)/2,rect.y+y)==(slot==missing?15u:slot?9u:6u));
        }
    }
    missing_projected_pixels=-1;
    book_layout_set_images_visible(false);
    probe.seen[0]=probe.seen[1]=0;
    assert(book_layout_build_doc(&doc,6,&old,rect,px) && book_layout_uses_native(0) && book_layout_page_count()==1);
    assert(!book_layout_native_images(0) && !book_layout_page_image_count(0) && !probe.seen[0] && !probe.seen[1]);
    size_t n=0;const book_layout_glyph_t *g=draw_projected_page(0,rect,px,&n);
    assert(g && n && g[0].start==old.slice_blocks[1].start);
    assert(book_layout_build_doc(&doc,7,&only,rect,px) && !book_layout_uses_native(0) && book_layout_page_is_hidden_image(0));
    book_layout_set_images_visible(true);
    probe.unavailable=true;
    for (unsigned v=0;v<2;++v) {
        book_layout_set_vertical(v!=0);
        assert(book_layout_build_doc(&doc,6,&old,rect,px) && book_layout_uses_native(0) && book_layout_page_count()==4);
        for (unsigned i=0;i<2;++i) {
            const size_t page=(size_t)i*2;
            assert(book_layout_page_image(page)==(int)i && book_layout_page_start_offset(page)==old.slice_blocks[page].start);
            assert(!book_layout_page_image_count(page) && !book_layout_native_images(page) && !book_layout_native_image_path(page,0));
            const unsigned borrows=image_borrows;
            (void)draw_projected_page(page,rect,px,&n);
            assert(!n && image_borrows==borrows);
            g=draw_projected_page(page+1u,rect,px,&n);
            assert(g && n && g[0].start==old.slice_blocks[page+1u].start);
        }
    }
    book_layout_set_vertical(false);
    probe.epub.fragment=7;probe.content=&only;
    assert(book_layout_build_doc(&doc,7,&only,rect,px) && book_layout_uses_native(0) && book_layout_page_count()==1);
    assert(book_layout_page_image(0)==0 && !book_layout_page_image_count(0) && !book_layout_native_image_path(0,0));
    book_layout_set_native_image_pixels(NULL);
    static const char hidden_text[]="\xef\xbf\xbc\n\xef\xbf\xbc";
    html_slice_block_t hidden_blocks[]={{0,3|HTML_SLICE_IMAGE},{4,7|HTML_SLICE_IMAGE}};
    html_flow_change_t images_at[]={{.art=1},{.first=1,.art=2}};
    const html_text_t hidden={.utf8=(char *)hidden_text,.len=sizeof(hidden_text)-1,
        .slice_blocks=hidden_blocks,.count=2,.changes=images_at,.change_count=2,.images=old.images,.image_count=2};
    for (unsigned v=0;v<2;++v) for (unsigned mode=0;mode<3;++mode) {
        book_layout_set_vertical(v!=0);
        book_layout_set_images_visible(mode!=2);
        probe.unavailable=mode==1;
        const html_text_t *input=mode==2?&hidden:&only;
        // 漫画在产品中传空文档；整章隐藏则无需尺寸探针或文字缓冲。
        // Product comics pass a null document; hidden chapters need no dimension probe or text scratch.
        const unsigned reads=probe.seen[0]+probe.seen[1];
        assert(book_layout_build_doc(NULL,7,input,rect,px) && !book_layout_uses_native(0) && !psram);
        assert(book_layout_page_count()==1 && book_layout_page_start_offset(0)==0 &&
            book_layout_page_start_offset(1)==input->len);
        assert(book_layout_page_image(0)==(mode==2?-1:0) && book_layout_page_is_hidden_image(0)==(mode==2));
        assert(probe.seen[0]+probe.seen[1]==reads+(mode!=2));
        assert(book_layout_page_image_count(0)==(mode==0));
        if (mode==0) {
            int image,y,w,h;
            assert(book_layout_page_image_at(0,0,&image,&y,&w,&h) && image==0 && y==0 && w>0 && h>0);
        }
        unsigned allocations=0;
        book_layout_visit_allocations(count_layout_allocation,&allocations);
        assert(allocations==(mode==0?1u:0u));
        (void)draw_projected_page(0,rect,px,&n);
        assert(!n);
    }
    book_layout_set_vertical(false);book_layout_set_images_visible(true);probe.unavailable=false;
    puts("PASS: a standalone comic retains only measured art, with no allocation for missing or hidden art");
    book_layout_set_native_image_pixels(projected_pixels);
    arena_denied=true;
    assert(book_layout_build_doc(&doc,7,&only,rect,px) && !book_layout_uses_native(0) && !psram);
    arena_denied=false;
    assert(book_layout_build_doc(&doc,7,&only,rect,px) && book_layout_uses_native(0) && book_layout_page_image(0)==0);
    book_layout_set_first_line_indent(2);book_layout_set_native_image_pixels(NULL);book_layout_set_image_dims(NULL,NULL);
    book_layout_free();html_text_free(&only);html_text_free(&old);re_doc_close(&doc);assert(!psram);
    image_borrows=0;
    puts("PASS: real EPUB fallback raster uses native mixed/standalone paint, exact legacy element anchors and visibility/failure rollback");
}
static void product_legacy_art_heading(const char *fixture,const char *dir) {
    re_doc_t doc={0};html_text_t old={0};
    assert(re_doc_open(&doc,fixture,select_epub)==ESP_OK);
    assert(re_fmt_epub.load(doc.state,8,NULL,SIZE_MAX,NULL,&old,HTML_BODY_FLOW)==ESP_OK && old.count==3 && old.image_count==1);
    assert((fixture_style(&old,0).art-1)==0 && (old.slice_blocks[1].end_flags&HTML_FLOW_HEADING));
    projected_probe_t probe={.epub={.doc=&doc,.fragment=8},.content=&old};
    const int px=36;
    uint8_t *neutral=malloc(FRAME);assert(neutral);
    book_layout_set_book_styles(false);book_layout_set_first_line_indent(0);
    book_layout_set_native_image_pixels(projected_pixels);book_layout_set_image_dims(projected_dimensions,&probe);
    book_layout_enable_selection(true);
    for (unsigned mode=0;mode<3;++mode) {
        const bool v=mode==2;
        const EpdRect rect={114,64,490,mode==1?150:1060};
        book_layout_set_vertical(v);
        for(unsigned theme=0;theme<=2;theme+=2){
            book_layout_set_native_heading(theme,56);
            assert(book_layout_build_doc(&doc,8,&old,rect,px) && book_layout_uses_native(0));
            const size_t title=old.slice_blocks[1].start,body=old.slice_blocks[2].start;
            assert(book_layout_page_start_offset(0)==0 && book_layout_page_image_count(0)==1);
            const size_t lead_page=book_layout_page_for_offset(title);
            if(v)assert(lead_page>0 && book_layout_page_start_offset(lead_page)==title);
            if(!mode)assert(!lead_page);
            assert_projected_byte(title,rect,px);
            if(theme)assert(memcmp(neutral,frames[0],FRAME));
            else memcpy(neutral,frames[0],FRAME);
            if(theme && mode!=1)save(dir,v?"projected-heading-vertical":"projected-heading-horizontal",frames[0]);
            assert_projected_byte(body,rect,px);
            re_xpointer_t xp;assert(!book_layout_native_position(title,8,&xp));
        }
    }
    free(neutral);book_layout_set_native_heading(0,0);
    book_layout_set_vertical(false);book_layout_set_book_styles(true);book_layout_set_first_line_indent(2);
    book_layout_set_native_image_pixels(NULL);book_layout_set_image_dims(NULL,NULL);
    book_layout_free();html_text_free(&old);re_doc_close(&doc);assert(!psram);
    image_borrows=0;
    puts("PASS: projected EPUB title follows opening raster in both directions, retaining title/body bytes under decoration");
}
static bool note_from_projection(reader_footnote_ui_t *ui,const re_doc_t *doc,const html_text_t *old,
    uint16_t fragment,int link,uint32_t generation,int width,int height,bool styles,bool art,
    const reader_native_fonts_t *fonts,const reader_footnote_art_t *io) {
    // 夹具只借现有正文，生产弹层仅收到已切出的一个角标。/ The fixture borrows the projection; only one marker reaches note UI.
    const reader_session_t view={.content=*old};
    re_note_marker_t marker;
    return reader_session_note_marker(&view,link,&marker) &&
        reader_footnote_ui_open_marker(ui,doc,&marker,fragment,generation,width,height,BOOK_READER_PX_DEFAULT,styles,art,fonts,io);
}

static void assert_native_compat_note(const re_doc_t *doc,const html_text_t *old,uint16_t fragment,int link) {
    reader_footnote_ui_t ui={0};
    const reader_native_fonts_t fonts={0};
    const size_t held=psram;
    assert(note_from_projection(&ui,doc,old,fragment,link,11,W,H,true,false,&fonts,NULL));
    assert(reader_footnote_ui_active(&ui,11) && ui.count);
    const re_css_prefs_t *prefs=re_css_prefs(re_page_styles(ui.pages[0]));
    assert(prefs->font_px==38 && prefs->body_em==ttf_em_px(38) && prefs->line_percent==120);
    reader_footnote_ui_close(&ui);
    assert(psram==held);
}

static void product_legacy_links(const char *fixture) {
    re_doc_t doc={0};html_text_t old={0};
    assert(re_doc_open(&doc,fixture,select_epub)==ESP_OK);
    assert(re_fmt_epub.load(doc.state,9,NULL,SIZE_MAX,NULL,&old,HTML_BODY_FLOW)==ESP_OK);
    assert(old.link_count==2 && old.anchor_count==1 && !old.image_count && old.count==4);
    assert(!old.links[0].image_noteref && old.links[1].image_noteref);
    assert(old.links[0].href_len==old.links[1].href_len && !memcmp(old.strings+old.links[0].href,old.strings+old.links[1].href,old.links[0].href_len));
    assert(old.slice_blocks[1].start>old.links[0].offset && old.slice_blocks[1].start<old.links[0].offset+old.links[0].len);
    assert_native_compat_note(&doc,&old,9,1);
    const EpdRect rect={56,64,320,420};
    const int px=34;
    book_layout_set_first_line_indent(0);book_layout_enable_selection(true);
    book_layout_set_links(old.links,old.link_count);
    for (unsigned v=0;v<2;++v) for (unsigned styles=0;styles<2;++styles) {
        book_layout_set_vertical(v!=0);book_layout_set_book_styles(styles!=0);
        assert(book_layout_build_doc(&doc,9,&old,rect,px) && book_layout_uses_native(0));
        re_xpointer_t xp;
        assert(!book_layout_native_position(old.links[0].offset,9,&xp));
        struct { int x,y,link; size_t page; } samples[4]={{.link=-1},{.link=-1},{.link=-1},{.link=-2}};
        for (size_t page=0;page<book_layout_page_count();++page) {
            size_t n=0;
            const book_layout_glyph_t *g=draw_projected_page(page,rect,px,&n);
            assert(g && n);
            for(size_t i=0;i<n;++i){
                const size_t off=g[i].start;
                const int x=g[i].x+g[i].width/2,y=g[i].y+g[i].height/2;
                int index=-1;
                for (int link=0;link<2;++link)
                    if (off>=old.links[link].offset && off<old.links[link].offset+old.links[link].len) index=link;
                const unsigned slot=index==0?(off>=old.slice_blocks[1].start):index==1?2u:3u;
                if (index<0 && off!=0) continue;
                if (book_layout_link_at(page,x,y)!=index) continue;
                assert(!book_layout_native_hit(page,x,y,NULL,NULL,NULL));
                samples[slot].x=x;samples[slot].y=y;samples[slot].link=index;samples[slot].page=page;
            }
        }
        assert(samples[0].link==0 && samples[1].link==0 && samples[2].link==1 && samples[3].link==-1);
        // 重排后未绘页仍能命中，不依赖屏上或预绘回放。/ Hits are already available after reflow, before either paint path runs.
        assert(book_layout_build_doc(&doc,9,&old,rect,px) && book_layout_uses_native(0));
        for (unsigned i=0;i<4;++i)
            assert(book_layout_link_at(samples[i].page,samples[i].x,samples[i].y)==samples[i].link);
    }
    const size_t valid=old.links[0].offset;
    ++old.links[0].offset;--old.links[0].len;
    assert(!book_layout_build_doc(&doc,9,&old,rect,px) && !book_layout_page_count() && !psram);
    old.links[0].offset=valid;++old.links[0].len;
    assert(book_layout_build_doc(&doc,9,&old,rect,px) && book_layout_uses_native(0));
    book_layout_set_links(NULL,0);book_layout_set_vertical(false);book_layout_set_book_styles(true);
    book_layout_set_first_line_indent(2);book_layout_free();html_text_free(&old);re_doc_close(&doc);assert(!psram);
    puts("PASS: real EPUB fallback link hits keep legacy indexes before paint, across paragraph breaks and repeated targets; note labels remain actionable");
}
static void product_projected_title_note(const char *fixture) {
    re_doc_t doc={0};html_text_t old={0};const uint16_t fragment=20;
    assert(re_doc_open(&doc,fixture,select_epub)==ESP_OK);
    assert(re_fmt_epub.load(doc.state,fragment,NULL,SIZE_MAX,NULL,&old,HTML_BODY_FLOW)==ESP_OK);
    assert((old.slice_blocks[0].end_flags&HTML_FLOW_HEADING) && old.link_count==1 && old.links[0].image_noteref && !old.image_count);
    assert_native_compat_note(&doc,&old,fragment,0);
    const EpdRect rect={56,64,572,1060};const int px=36;
    uint8_t *baseline=malloc(FRAME);assert(baseline);
    book_layout_set_links(old.links,old.link_count);book_layout_enable_selection(true);
    for (unsigned v=0;v<2;++v) {
        book_layout_set_vertical(v!=0);
        for(unsigned theme=0;theme<=4;theme+=4){
            book_layout_set_native_heading(theme,56);
            assert(book_layout_build_doc(&doc,fragment,&old,rect,px) && book_layout_uses_native(0));
            re_xpointer_t xp; assert(!book_layout_native_position(0,fragment,&xp));
            size_t n=0;const book_layout_glyph_t *g=draw_projected_page(0,rect,px,&n);assert(g && n && g[0].start==0);
            if(theme)assert(!memcmp(baseline,frames[0],FRAME));else memcpy(baseline,frames[0],FRAME);
            bool hit=false;
            for(size_t i=0;i<n;++i)if(g[i].start>=old.links[0].offset && g[i].start<old.links[0].offset+old.links[0].len)
                hit|=book_layout_link_at(0,g[i].x+g[i].width/2,g[i].y+g[i].height/2)==0;
            assert(hit);
            assert_projected_byte(old.slice_blocks[1].start,rect,px);
        }
    }
    free(baseline);book_layout_set_native_heading(0,0);book_layout_set_vertical(false);book_layout_set_links(NULL,0);
    book_layout_free();html_text_free(&old);re_doc_close(&doc);assert(!psram);
    puts("PASS: projected EPUB heading with actual icon footnote keeps its text marker, hit and note instead of decoration");
}
static void product_linked_raster(const char *fixture) {
    re_doc_t doc={0};
    assert(re_doc_open(&doc,fixture,select_epub)==ESP_OK);
    const EpdRect rect={91,64,416,820};
    const int px=33,top_gap=9;
    const reader_native_fonts_t fonts={.antialias=true};
    const unsigned tones[]={6,8,4};
    for (unsigned i=0;i<3;++i) memset(prepared[i],(int)(tones[i]*17u),sizeof(prepared[i]));
    book_layout_set_first_line_indent(0);book_layout_enable_selection(true);
    book_layout_set_native_image_pixels(projected_pixels);
    for (unsigned authored=0;authored<2;++authored) {
        const unsigned fragment=13+authored;
        html_text_t old={0};
        assert(re_fmt_epub.load(doc.state,fragment,NULL,SIZE_MAX,NULL,&old,HTML_BODY_FLOW)==ESP_OK &&
            old.image_count==3 && old.link_count==2 && old.anchor_count==1);
        size_t art[3]={SIZE_MAX,SIZE_MAX,SIZE_MAX};
        for (size_t i=0;i<old.count;++i)
            if ((fixture_style(&old,i).art-1)>=0) art[(fixture_style(&old,i).art-1)]=old.slice_blocks[i].start;
        assert(old.links[0].offset<art[0] && old.links[0].offset+old.links[0].len>art[0]+3);
        assert(old.links[1].offset==art[1] && old.links[1].len==3 && art[2]>art[1]+3);
        size_t destination=SIZE_MAX;
        assert(html_text_find_anchor(&old,"destination",11,&destination));
        projected_probe_t probe={.epub={.doc=&doc,.fragment=fragment},.content=&old};
        book_layout_set_links(old.links,old.link_count);
        book_layout_set_image_dims(projected_dimensions,&probe);
        book_layout_set_native_image_source_dims(adapter_dimensions);
        for (unsigned v=0;v<2;++v) {
            book_layout_set_vertical(v!=0);
            book_layout_set_image_bleed_width(authored?0:W);
            book_layout_set_legacy_art_top_gap(top_gap);
            const bool built=book_layout_build_doc(&doc,fragment,&old,rect,px);
            assert(built && book_layout_uses_native(0));
            re_xpointer_t position;
            assert(book_layout_native_position(book_layout_page_start_offset(0),fragment,&position)==(authored!=0));
            unsigned slots=0,labels=0;
            for (size_t page=0;page<book_layout_page_count();++page) {
                size_t n=0;
                const book_layout_glyph_t *glyphs=draw_projected_page(page,rect,px,&n);
                for (size_t i=0;i<n;++i) {
                    const book_layout_glyph_t *g=&glyphs[i];
                    if (g->start<old.links[0].offset || g->start>=old.links[0].offset+old.links[0].len) continue;
                    assert(g->start<art[0] || g->start>=art[0]+3);
                    if (book_layout_link_at(page,g->x+g->width/2,g->y+g->height/2)==0) labels|=g->start<art[0]?1u:2u;
                }
                for (int slot=0;slot<book_layout_page_image_count(page);++slot) {
                    int image,y,w,h;
                    assert(book_layout_page_image_at(page,slot,&image,&y,&w,&h) && image>=0 && image<3);
                    assert(w==73 && h==48);
                    assert(book_layout_page_for_offset(art[image])==page);
                    assert(!strcmp(book_layout_native_image_path(page,(unsigned)slot),old.images[image]));
                    const int py=rect.y+y+h/2-(authored || y?0:top_gap);
                    int x=0;
                    for (int i=10;i<W-10;++i)
                        if (product_tone(i-10,py)==tones[image] && product_tone(i,py)==tones[image] &&
                            product_tone(i+10,py)==tones[image]) { x=i; break; }
                    assert(x);
                    slots|=1u<<image;
                    const re_dom_t *dom=NULL;
                    const re_doc_t *source=NULL;
                    const uint32_t hit=book_layout_native_hit(page,x,py,&dom,&source,NULL);
                    if (!authored || image==2) {
                        assert(!hit && book_layout_link_at(page,x,py)==-1);
                    } else {
                        assert(hit && dom && source==&doc);
                        reader_footnote_ui_t sheet={0};
                        re_xpointer_t jump;
                        assert(reader_footnote_ui_open(&sheet,source,dom,fragment,fragment,hit,book_layout_generation(),
                            W,H,BOOK_READER_PX_DEFAULT,true,false,&fonts,NULL,&jump)==RE_LINK_JUMP);
                        if (image==0) {
                            size_t landing=SIZE_MAX;
                            assert(book_layout_native_landing(&jump,fragment,&landing) && landing==destination);
                        } else assert(jump.fragment==0);
                        reader_footnote_ui_close(&sheet);
                    }
                }
            }
            assert(slots==7 && labels==3);
        }
        if (!authored) {
            book_layout_set_images_visible(false);
            assert(book_layout_build_doc(&doc,fragment,&old,rect,px) && book_layout_uses_native(0));
            for (size_t page=0;page<book_layout_page_count();++page) assert(!book_layout_page_image_count(page));
            book_layout_set_images_visible(true);
            --old.links[1].len;
            assert(!book_layout_build_doc(&doc,fragment,&old,rect,px) && !book_layout_page_count() && !psram);
            ++old.links[1].len;
        }
        book_layout_free();html_text_free(&old);assert(!psram);
    }
    book_layout_set_links(NULL,0);book_layout_set_vertical(false);
    book_layout_set_image_dims(NULL,NULL);book_layout_set_native_image_pixels(NULL);book_layout_set_native_image_source_dims(NULL);
    book_layout_set_image_bleed_width(0);book_layout_set_legacy_art_top_gap(0);book_layout_set_first_line_indent(2);
    re_doc_close(&doc);image_borrows=0;
    puts("PASS: real linked EPUB rasters preserve legacy slots and text-hit indexes, and authored image hits resolve exact targets");
}
static void product_legacy_face(const char *fixture) {
    re_doc_t doc={0};html_text_t old={0};
    assert(re_doc_open(&doc,fixture,select_epub)==ESP_OK);
    assert(re_fmt_epub.load(doc.state,10,NULL,SIZE_MAX,NULL,&old,HTML_BODY_FLOW)==ESP_OK && old.link_count==1 && old.count==2);
    assert(fixture_run_count(&old,0)==3 && old.run_count==3 && old.runs[1].slot>0 && !old.runs[0].slot && !old.runs[2].slot);
    const uint8_t slot=old.runs[1].slot;
    assert(ttf_font_slot_ready(slot) && re_fmt_epub.font_family(doc.state,slot));
    const char *words=strstr(old.utf8,"Wide words");
    assert(words && (size_t)(words-old.utf8)==old.runs[1].offset);
    const size_t at=(size_t)(words-old.utf8);
    uint8_t *embedded=malloc(FRAME);assert(embedded);
    const EpdRect rect={56,64,572,1060};
    const int px=36;
    book_layout_set_first_line_indent(0);
    book_layout_set_runs(old.runs,old.run_count);book_layout_set_links(old.links,old.link_count);
    book_layout_set_native_face(slot,0);book_layout_enable_selection(true);
    for (unsigned v=0;v<2;++v) {
        book_layout_set_vertical(v!=0);book_layout_set_book_styles(true);
        assert(book_layout_build_doc(&doc,10,&old,rect,px) && book_layout_uses_native(0) && book_layout_native_family(slot));
        size_t n=0;
        const book_layout_glyph_t *g=draw_projected_page(0,rect,px,&n);
        assert(g && n);
        const book_layout_glyph_t *word=g;
        while (word<g+n && word->start!=at) ++word;
        assert(word<g+n && book_layout_link_at(0,word->x+word->width/2,word->y+word->height/2)==0);
        re_xpointer_t xp;
        assert(!book_layout_native_position(at,10,&xp));
        memcpy(embedded,frames[0],FRAME);
        book_layout_set_book_styles(false);
        assert(book_layout_build_doc(&doc,10,&old,rect,px) && book_layout_uses_native(0) && !book_layout_native_family(slot));
        g=draw_projected_page(0,rect,px,&n);
        assert(g && n && memcmp(embedded,frames[0],FRAME));
        word=g;
        while (word<g+n && word->start!=at) ++word;
        assert(word<g+n && book_layout_link_at(0,word->x+word->width/2,word->y+word->height/2)==0);
    }
    book_layout_set_book_styles(true);book_layout_set_vertical(false);
    ++old.runs[1].offset;--old.runs[1].len;
    assert(!book_layout_build_doc(&doc,10,&old,rect,px) && !book_layout_page_count() && !psram);
    --old.runs[1].offset;++old.runs[1].len;
    assert(book_layout_build_doc(&doc,10,&old,rect,px) && book_layout_uses_native(0) && book_layout_native_family(slot));
    free(embedded);book_layout_set_runs(NULL,0);book_layout_set_links(NULL,0);book_layout_set_first_line_indent(2);
    book_layout_free();html_text_free(&old);re_doc_close(&doc);assert(!psram);
    puts("PASS: real EPUB embedded font projects validated legacy slots inside links in both directions, with uniform mode and malformed-range rollback");
}
static void product_legacy_front_matter(const char *fixture) {
    re_doc_t doc={0};assert(re_doc_open(&doc,fixture,select_epub)==ESP_OK);
    const EpdRect rect={56,64,572,1060};const int px=36;
    uint8_t *neutral=malloc(FRAME);assert(neutral);
    book_layout_set_book_styles(false);book_layout_set_first_line_indent(0);book_layout_enable_selection(true);
    book_layout_set_native_image_pixels(projected_pixels);
    for(unsigned art=0;art<2;++art){
        const unsigned fragment=11u+art;
        html_text_t old={0};
        assert(re_fmt_epub.load(doc.state,fragment,NULL,SIZE_MAX,NULL,&old,HTML_BODY_FLOW)==ESP_OK && old.count==art+3u);
        assert((old.slice_blocks[art].end_flags&HTML_SLICE_AUX) && (old.slice_blocks[art+1].end_flags&HTML_FLOW_HEADING) && old.image_count==art);
        projected_probe_t probe={.epub={.doc=&doc,.fragment=fragment},.content=&old};
        book_layout_set_image_dims(projected_dimensions,&probe);
        for(unsigned v=0;v<2;++v)for(unsigned aux=0;aux<2;++aux){
            book_layout_set_vertical(v!=0);
            if (aux) old.slice_blocks[art].end_flags|=HTML_SLICE_AUX;
            else old.slice_blocks[art].end_flags&=~HTML_SLICE_AUX;
            for(unsigned theme=0;theme<=4;theme+=4){
                book_layout_set_native_heading(theme,56);
                assert(book_layout_build_doc(&doc,fragment,&old,rect,px) && book_layout_uses_native(0));
                assert(book_layout_page_image_count(0)==(int)art);
                assert_projected_byte(old.slice_blocks[art].start,rect,px);
                assert_projected_byte(old.slice_blocks[art+1].start,rect,px);
                if(theme)assert((memcmp(neutral,frames[0],FRAME)!=0)==(aux!=0));
                else memcpy(neutral,frames[0],FRAME);
                assert_projected_byte(old.slice_blocks[art+2].start,rect,px);
            }
        }
        book_layout_free();html_text_free(&old);
    }
    free(neutral);book_layout_set_native_heading(0,0);book_layout_set_vertical(false);
    book_layout_set_book_styles(true);book_layout_set_first_line_indent(2);book_layout_set_image_dims(NULL,NULL);
    book_layout_set_native_image_pixels(NULL);re_doc_close(&doc);assert(!psram);image_borrows=0;
    puts("PASS: projected EPUB front matter keeps all bytes; only auxiliary TOC, not actual prose, permits a later heading");
}
static void product_images(const char *dir) {
    static const char html[]="<p>The lamp <a epub:type='noteref' href='#note1'><img src='note.png' width='19' height='20'></a> "
        "above the pier <a epub:type='noteref' href='#note1'><img src='note.png' width='19' height='20'></a> is lit.</p>"
        "<p><img src='inset.png' style='display:block' width='96' height='31'></p><aside epub:type='footnote' id='note1'>Sea chart.</aside>";
    static char old[]="The lamp [1] above the pier [1] is lit.\n\xef\xbf\xbc\nSea chart.";
    static char path[]="inset.png",targets[]="#note1";
    const size_t asset=(size_t)(strstr(old,"\xef\xbf\xbc")-old);
    const size_t note1=(size_t)(strstr(old,"[1]")-old),note2=(size_t)(strstr(old+note1+3,"[1]")-old);
    html_slice_block_t b[3]={{0,(uint32_t)asset-1},{(uint32_t)asset,((uint32_t)asset+3)|HTML_SLICE_IMAGE},
        {(uint32_t)asset+4,(uint32_t)strlen(old)}};
    html_flow_change_t changes[]={{.first=1,.art=1},{.first=2}};
    html_link_t links[]={{.offset=note1,.len=3,.href_len=6,.image_noteref=true},
        {.offset=note2,.len=3,.href_len=6,.image_noteref=true}};
    char *paths[]={path};
    html_text_t content={.utf8=old,.len=strlen(old),.slice_blocks=b,.count=3,.changes=changes,.change_count=2,.images=paths,.image_count=1,
        .links=links,.link_count=2,.strings=targets,.strings_len=sizeof(targets)};
    re_doc_t doc={.ops=&ops,.state=(void *)html,.format=RE_DOC_EPUB};
    EpdRect rect={56,64,572,1060};
    book_layout_set_links(links,2);
    book_layout_set_native_image_source_dims(product_image_dimensions);
    book_layout_set_native_image_pixels(product_image_borrow);
    assert(book_layout_build_doc(&doc,0,&content,rect,36));
    assert(image_probes==2 && book_layout_native_images(0) && book_layout_page_image_count(0)==3);
    for (unsigned i=0;i<3;++i) {
        int w=0,h=0;
        assert(book_layout_page_image_at(0,(int)i,NULL,NULL,&w,&h));
        assert(!strcmp(book_layout_native_image_path(0,i),i<2?"note.png":"inset.png"));
        assert(w==(i<2?19:96) && h==(i<2?20:31));
        image_sizes[i][0]=(uint16_t)w; image_sizes[i][1]=(uint16_t)h;
        memset(prepared[i],i<2?0x88:0xbb,sizeof(prepared[i]));
    }
    re_xpointer_t xp;
    size_t recovered=0;
    assert(book_layout_native_position(asset,0,&xp) && xp.flags==RE_XP_ELEMENT);
    assert(book_layout_native_resolve(&xp,0,&recovered) && recovered==asset);
    assert(book_layout_native_position(note2,0,&xp) && xp.flags==RE_XP_ELEMENT);
    assert(book_layout_native_resolve(&xp,0,&recovered) && recovered==note2);
    memset(frames[0],0xff,FRAME);
    book_layout_draw_page(frames[0],0,rect,36);
    assert(image_borrows==3 && image_probes==2);
    unsigned found=0;
    for (int y=rect.y+1;y<rect.y+170;++y) for (int x=rect.x+1;x<rect.x+rect.width-8;++x) {
        bool bar=true;
        for (int dx=0;dx<8;++dx) if (product_tone(x+dx,y)!=8) {bar=false; break;}
        if (bar) {
            int hit=book_layout_link_at(0,x+4,y);
            assert(hit==0||hit==1);
            found|=1u<<(unsigned)hit;
        }
    }
    assert(found==3); save(dir,"product-images",frames[0]);
    book_layout_set_vertical(true);
    assert(book_layout_build_doc(&doc,0,&content,rect,36));
    assert(book_layout_native_resolve(&xp,0,&recovered) && recovered==note2);
    assert(!book_layout_native_images(0));
    bool vertical_hit=false;
    for (int x=rect.x+rect.width-150;x<rect.x+rect.width && !vertical_hit;x+=3)
        for (int y=rect.y;y<rect.y+1060;y+=3) if (book_layout_link_at(0,x,y)==1) {vertical_hit=true;break;}
    assert(vertical_hit);
    book_layout_set_vertical(false);
    book_layout_set_images_visible(false);
    assert(book_layout_build_doc(&doc,0,&content,rect,36) && !book_layout_native_images(0));
    book_layout_set_images_visible(true);
    book_layout_set_native_image_pixels(NULL); book_layout_set_native_image_source_dims(NULL);
    book_layout_set_links(NULL,0);book_layout_free();assert(!psram);
    puts("PASS: product paint borrows prepared illustration and repeated note icon pixels; hit and element anchors survive vertical and hidden settings");
}

static void product_bleed(void) {
    static char image_path[]="wide.png", legacy[]="\xef\xbf\xbc\nText after opening art.";
    static const char html[]="<p><img src='wide.png'></p><p>Text after opening art.</p>";
    static const char declared[]="<p><img src='wide.png' width='300'></p><p>Text after opening art.</p>";
    static const char css[]="<p><img src='wide.png' style='height:40px'></p><p>Text after opening art.</p>";
    char *paths[]={image_path};
    html_slice_block_t blocks[]={{0,3|HTML_SLICE_IMAGE},{4,sizeof(legacy)-1}};
    html_flow_change_t changes[]={{.art=1},{.first=1}};
    const html_text_t content={.utf8=legacy,.len=sizeof(legacy)-1,.slice_blocks=blocks,.count=2,.changes=changes,.change_count=2,.images=paths,.image_count=1};
    re_doc_t doc={.ops=&ops,.state=(void *)html,.format=RE_DOC_EPUB};
    const EpdRect asymmetric={114,67,525,1040};
    book_layout_set_native_image_source_dims(product_image_dimensions);
    book_layout_set_native_image_pixels(product_image_borrow);
    for (unsigned vertical=0;vertical<2;++vertical) {
        book_layout_set_vertical(vertical!=0);
        book_layout_set_image_bleed_width(W);
        assert(book_layout_build_doc(&doc,0,&content,asymmetric,34) && book_layout_native_images(0));
        int w=0,h=0,y=0;
        assert(book_layout_page_image_at(0,0,NULL,&y,&w,&h) && w==W && h==W*152/900);
        EpdRect bounds;
        assert(book_layout_native_image_bounds(0,0,&bounds) && !bounds.x && bounds.y==asymmetric.y+y && bounds.width==W && bounds.height==h);
        assert(!book_layout_native_image_bounds(0,1,&bounds));
        image_sizes[0][0]=6;image_sizes[0][1]=6;
        memset(prepared[0],0x66,sizeof(prepared[0]));
        memset(frames[0],0xff,FRAME);
        book_layout_draw_page(frames[0],0,asymmetric,34);
        assert(product_tone(0,asymmetric.y+y+h/2)==6 && product_tone(W-1,asymmetric.y+y+h/2)==6);
        book_layout_set_image_bleed_width(0);
        assert(book_layout_build_doc(&doc,0,&content,asymmetric,34) && book_layout_native_images(0));
        assert(book_layout_page_image_at(0,0,NULL,NULL,&w,&h) && w==asymmetric.width);
        book_layout_set_image_bleed_width(W);
        re_doc_t sized=doc;sized.state=(void *)declared;
        assert(book_layout_build_doc(&sized,0,&content,asymmetric,34) && book_layout_native_images(0));
        assert(book_layout_page_image_at(0,0,NULL,NULL,&w,&h) && w==300 && h==300*152/900);
        sized.state=(void *)css;
        assert(book_layout_build_doc(&sized,0,&content,asymmetric,34) && book_layout_native_images(0));
        assert(book_layout_page_image_at(0,0,NULL,NULL,&w,&h) && h==40 && w==40*900/152);
    }
    book_layout_set_vertical(false);
    book_layout_set_image_bleed_width(0);
    book_layout_set_native_image_pixels(NULL);
    book_layout_set_native_image_source_dims(NULL);
    book_layout_free();assert(!psram);
    puts("PASS: naturally wide unlinked art spans both physical edges in horizontal and vertical layouts; custom width and backgrounds stay inside body margins");
}

typedef struct { const char *chapter[2]; unsigned reads[2],dimensions,decodes,resources; } rich_fixture_t;
static rich_fixture_t rich;
static size_t rich_count(const void *ctx) { return ctx?2:0; }
static const char *rich_path(const void *ctx,size_t i) { (void)ctx; return i==0?"OPS/Text/book.xhtml":i==1?"OPS/Notes/notes.xhtml":NULL; }
static esp_err_t rich_stream(void *ctx,size_t i,re_doc_sink_fn emit,void *arg) {
    rich_fixture_t *f=ctx; assert(i<2); ++f->reads[i]; return emit(arg,(const uint8_t *)f->chapter[i],strlen(f->chapter[i]));
}
static esp_err_t rich_dimensions(size_t fragment,const char *path,unsigned *w,unsigned *h) {
    assert((fragment==1 && !strcmp(path,"diagram.png")) || (fragment==0 && !strcmp(path,"../Side/chart.png"))); ++rich.dimensions; *w=27; *h=25; return ESP_OK;
}
static esp_err_t rich_decode(size_t fragment,const char *path,re_img_key_t key,uint8_t *dest,size_t bytes,uint16_t stride) {
    assert(((fragment==1 && !strcmp(path,"diagram.png")) || (fragment==0 && !strcmp(path,"../Side/chart.png"))) &&
        bytes==(size_t)stride*key.height);
    ++rich.decodes; pixels(dest,key.width,key.height,1); return ESP_OK;
}
static esp_err_t rich_resource(void *ctx,size_t i,const char *href,size_t limit,re_doc_sink_fn emit,void *arg) {
    rich_fixture_t *f=ctx;
    const char *data=i==0 && !strcmp(href,"../Side/footnotes.xhtml#note")?
        "<link rel='stylesheet' href='../Styles/note.css'><aside id='note' epub:type='footnote'>A side note with <img src='chart.png'>.</aside>":
        i==0 && !strcmp(href,"../Styles/note.css")?"aside { font-style: italic; }":NULL;
    if (!data) return ESP_ERR_NOT_FOUND;
    ++f->resources;
    assert(strlen(data)<=limit);
    return emit(arg,(const uint8_t *)data,strlen(data));
}
static void product_rich_note(const char *dir) {
    static const re_doc_ops_t note_ops={.count=rich_count,.kind=kind,.stream=rich_stream,.path=rich_path,.resource=rich_resource};
    static const reader_footnote_art_t io={.dimensions=rich_dimensions,.decode=rich_decode};
    static char notes[20000];
    rich=(rich_fixture_t){.chapter={"<p id='part'>A <a id='marker' epub:type='noteref' href='../Notes/notes.xhtml#n1'>[1]</a> "
        "<a id='jump' href='#part'>cross-reference</a> <a id='outside' href='https://example.invalid'>external</a> "
        "<a id='sidecar' href='../Side/footnotes.xhtml#note' role='doc-noteref'>[2]</a></p>",notes}};
    size_t n=(size_t)snprintf(notes,sizeof(notes),"<aside epub:type='footnote' id='n1'><p><strong>A harbor chart.</strong> "
        "<img src='diagram.png'> <a href='../Text/book.xhtml#marker' role='doc-backlink'>↑</a></p>");
    for(unsigned i=0;i<55;++i)
        n+=(size_t)snprintf(notes+n,sizeof(notes)-n,"<p>Fragment %u: <em>round the pier</em> and look for the lantern.</p>",i);
    snprintf(notes+n,sizeof(notes)-n,"</aside>");
    re_doc_t doc={.ops=&note_ops,.state=&rich,.format=RE_DOC_EPUB};
    re_arena_t source;
    re_arena_init(&source,RE_ARENA_BLOCK_SMALL,256u*1024u,RE_ARENA_READER_RESERVE);
    re_dom_t *dom=NULL;
    assert(re_html_load(&source,&doc,0,&dom)==ESP_OK);
    reader_footnote_ui_t ui={0};
    reader_native_fonts_t fonts={.antialias=true};
    re_xpointer_t landing;
    uint32_t marker=re_dom_find_id(dom,"marker",6);
    assert(reader_footnote_ui_open(&ui,&doc,dom,0,0,marker,9,W,H,BOOK_READER_PX_DEFAULT,true,true,&fonts,&io,&landing)==RE_LINK_NOTE);
    assert(landing.fragment==1 && landing.flags==RE_XP_ELEMENT && ui.count>1 && rich.dimensions==1 && rich.decodes==1);
    assert(ui.sheet.height==H/2 && ui.sheet.y+ui.sheet.height==H);
    assert(reader_footnote_ui_active(&ui,9) && !reader_footnote_ui_active(&ui,8));
    EpdRect next=reader_footnote_ui_control(&ui,READER_NOTE_NEXT);
    assert(ui.body.y>=ui.sheet.y && ui.body.y+ui.body.height<=next.y && next.y+next.height==H);
    assert(reader_footnote_ui_hit(&ui,next.x+1,next.y+1)==READER_NOTE_NEXT);
    assert(reader_footnote_ui_hit(&ui,2,2)==READER_NOTE_DISMISS);
    memset(frames[0],0xff,FRAME); reader_footnote_ui_paint(&ui,frames[0]);
    assert(rich.reads[0]==1 && rich.reads[1]==1 && rich.decodes==1);
    unsigned first=0;
    for(size_t i=0;i<FRAME;++i) if (frames[0][i]!=255) {
        assert(i*2/W>=(size_t)ui.sheet.y && i*2/W<(size_t)next.y);
        ++first;
    }
    assert(first>300);
    save(dir,"product-rich-note",frames[0]);
    assert(!reader_footnote_ui_step(&ui,-1,&io));
    assert(reader_footnote_ui_step(&ui,1,&io) && ui.page==1 && rich.decodes==1);
    memset(frames[1],0xff,FRAME); reader_footnote_ui_paint(&ui,frames[1]);
    assert(memcmp(frames[0],frames[1],FRAME) && rich.reads[1]==1);
    assert(reader_footnote_ui_step(&ui,-1,&io) && rich.decodes==2);
    reader_footnote_ui_close(&ui);
    assert(reader_footnote_ui_open(&ui,&doc,dom,0,0,re_dom_find_id(dom,"jump",4),10,W,H,BOOK_READER_PX_DEFAULT,true,true,&fonts,&io,&landing)==RE_LINK_JUMP);
    assert(landing.fragment==0 && !ui.count);
    assert(reader_footnote_ui_open(&ui,&doc,dom,0,0,re_dom_find_id(dom,"outside",7),10,W,H,BOOK_READER_PX_DEFAULT,true,true,&fonts,&io,&landing)==RE_LINK_EXTERNAL);
    assert(rich.reads[0]==1 && rich.reads[1]==1);
    assert(reader_footnote_ui_open(&ui,&doc,dom,0,0,re_dom_find_id(dom,"sidecar",7),10,W,H,BOOK_READER_PX_DEFAULT,true,true,&fonts,&io,&landing)==RE_LINK_NOTE);
    assert(!ui.allow_jump && !reader_footnote_ui_control(&ui,READER_NOTE_JUMP).width && ui.pictures && rich.resources==2);
    assert(ui.count==1 && ui.sheet.height<H/2 && ui.sheet.y+ui.sheet.height==H);
    unsigned res_before=rich.resources;
    reader_footnote_ui_paint(&ui,frames[0]);
    assert(rich.resources==res_before);
    reader_footnote_ui_close(&ui);
    // 检查实际分页样式：嵌套小字和作者字号均不覆盖阅读字号，其他样式仍生效。
    // Inspect paginated styles: nested small text and CSS cannot resize the note, but emphasis remains.
    strcpy(notes,"<aside epub:type='footnote' id='n1' style='font-size:60%'>"
        "<h3 id='head' style='line-height:3'>Heading</h3>"
        "<small id='tiny' style='font-size:8px;font-style:italic;line-height:4'>Tiny</small>"
        "<strong id='big' style='font-size:120px'>Big</strong></aside>");
    static const struct { uint16_t reader,expected; } sizes[]={{18,36},{45,36},{46,37},{48,38},{60,48},{90,56}};
    for (unsigned i=0;i<sizeof(sizes)/sizeof(sizes[0]);++i) {
        assert(reader_footnote_ui_open(&ui,&doc,dom,0,0,marker,11,W,H,sizes[i].reader,true,false,&fonts,&io,&landing)==RE_LINK_NOTE);
        const re_dom_t *target=re_page_dom(ui.pages[0]);
        const re_css_styles_t *styles=re_page_styles(ui.pages[0]);
        const re_style_t *tiny=re_css_style(styles,re_dom_find_id(target,"tiny",4));
        const re_style_t *big=re_css_style(styles,re_dom_find_id(target,"big",3));
        assert(tiny->value[RE_CSS_FONT_ITALIC] && big->value[RE_CSS_FONT_WEIGHT]>=700);
        assert(re_css_pixels(tiny->value[RE_CSS_FONT_SIZE],16,16,0,0)==sizes[i].expected);
        assert(re_css_pixels(big->value[RE_CSS_FONT_SIZE],16,16,0,0)==sizes[i].expected);
        const re_style_t *head=re_css_style(styles,re_dom_find_id(target,"head",4));
        const int px=sizes[i].expected, pitch=ttf_em_px(px)*120/100;
        assert(re_css_pixels(tiny->value[RE_CSS_LINE_HEIGHT],px,px,px,0)==pitch);
        assert(re_css_pixels(big->value[RE_CSS_LINE_HEIGHT],px,px,px,0)==pitch);
        assert(re_css_pixels(head->value[RE_CSS_LINE_HEIGHT],px,px,px,0)==pitch);
        reader_footnote_ui_close(&ui);
    }
    // 十一行能放入旧弹层，但半屏须分页；横屏也按旋转后的高度计算。
    // Eleven lines fit the old sheet but must paginate at half height, including after rotation.
    strcpy(notes,"<aside epub:type='footnote' id='n1'><p>1<br>2<br>3<br>4<br>5<br>6<br>7<br>8<br>9<br>10<br>11</p></aside>");
    for (unsigned rotated=0;rotated<2;++rotated) {
        const int width=rotated?H:W,height=rotated?W:H;
        assert(reader_footnote_ui_open(&ui,&doc,dom,0,0,marker,11,width,height,BOOK_READER_PX_MAX,false,false,&fonts,&io,&landing)==RE_LINK_NOTE);
        const re_css_prefs_t *prefs=re_css_prefs(re_page_styles(ui.pages[0]));
        assert(prefs->font_px==56 && prefs->body_em==ttf_em_px(56) && prefs->line_percent==120);
        assert(ui.count>1 && ui.sheet.height==height/2 && ui.sheet.y+ui.sheet.height==height);
        EpdRect prev=reader_footnote_ui_control(&ui,READER_NOTE_PREVIOUS);
        next=reader_footnote_ui_control(&ui,READER_NOTE_NEXT);
        assert(ui.body.y+ui.body.height<=next.y && next.y+next.height==height);
        while (ui.page+1<ui.count) {
            assert(reader_footnote_ui_hit(&ui,next.x+1,next.y+1)==READER_NOTE_NEXT);
            assert(reader_footnote_ui_step(&ui,1,&io));
        }
        assert(!reader_footnote_ui_step(&ui,1,&io) && ui.sheet.height==height/2);
        while (ui.page) {
            assert(reader_footnote_ui_hit(&ui,prev.x+1,prev.y+1)==READER_NOTE_PREVIOUS);
            assert(reader_footnote_ui_step(&ui,-1,&io));
        }
        reader_footnote_ui_close(&ui);
    }
    re_arena_reset(&source); assert(!psram);
    puts("PASS: cross-spine rich note sheet, long note pages, in-book image, no paint I/O, ordinary and external links");
}

static bool rich_position(const void *ctx,const char *href,size_t *fragment,uint32_t *offset) {
    (void)ctx;
    if (!strcmp(href,"kindle:pos:fid:0001:off:0000000000") || !strcmp(href,"mobi-pos:1024")) *fragment=1;
    else if (!strcmp(href,"kindle:pos:fid:0000:off:0000000000") || !strcmp(href,"mobi-pos:0")) *fragment=0;
    else return false;
    *offset=0;
    return true;
}
static void product_native_note_positions(void) {
    const re_doc_ops_t ops={.count=rich_count,.kind=kind,.stream=rich_stream,.target=rich_position};
    for (unsigned i=0;i<2;++i) {
        rich_fixture_t f={.chapter={
            i?"<p>Body text<a id='cite' filepos='1024'>[1]</a>.</p>":
                "<p>Body text<a id='cite' href='kindle:pos:fid:0001:off:0000000000'>[1]</a>.</p>",
            i?"<p><a filepos='0'>[1]</a> A detailed note in another fragment.</p>":
                "<p><a href='kindle:pos:fid:0000:off:0000000000'>[1]</a> A detailed note in another fragment.</p>"}};
        re_doc_t doc={.ops=&ops,.state=&f,.format=i?RE_DOC_MOBI6:RE_DOC_KF8};
        re_arena_t source={0};
        re_html_slice_t slice;
        assert(re_html_read_slice(&doc,0,0,&source,&slice)==ESP_OK);
        uint32_t link=re_dom_find_id(slice.dom,"cite",4);
        reader_native_fonts_t fonts={.antialias=true};
        reader_footnote_ui_t ui={0};
        re_xpointer_t pos;
        assert(reader_footnote_ui_open(&ui,&doc,slice.dom,0,0,link,1,W,H,BOOK_READER_PX_DEFAULT,true,false,&fonts,NULL,&pos)==RE_LINK_NOTE);
        assert(pos.fragment==1 && pos.flags==RE_XP_ELEMENT && ui.allow_jump && f.reads[1]==1);
        reader_footnote_ui_close(&ui); re_arena_reset(&source);
        assert(!psram);
    }
    puts("PASS: format-native KF8 and MOBI links require exact raw targets and verify backlinks structurally");
}

typedef struct { bool corrupt; unsigned reads; } oversized_fixture_t;
static esp_err_t oversized_stream(void *ctx,size_t fragment,re_doc_sink_fn sink,void *arg) {
    oversized_fixture_t *state=ctx;
    assert(fragment==0);
    ++state->reads;
    const char *first="<head><style>.tail{font-style:italic}</style></head><body><p id='opening'>A whole opening chapter begins here.</p>";
    esp_err_t result=sink(arg,(const uint8_t *)first,strlen(first));
    char pad[4096]; memset(pad,'x',sizeof(pad));
    memcpy(pad,"<!--",4); memcpy(pad+sizeof(pad)-3,"-->",3);
    for (unsigned i=0;i<1152 && result==ESP_OK;++i) result=sink(arg,(const uint8_t *)pad,sizeof(pad));
    const char *last="<p id='end' class='tail'>The last line can be read without a giant chapter buffer.</p></body>";
    if (result==ESP_OK) result=sink(arg,(const uint8_t *)last,strlen(last));
    return result==ESP_OK && state->corrupt?ESP_ERR_INVALID_CRC:result;
}
static void product_slices(void) {
    oversized_fixture_t state={0};
    static const re_doc_ops_t source={.count=count,.kind=kind,.stream=oversized_stream};
    re_doc_t doc={.ops=&source,.state=&state,.format=RE_DOC_EPUB};
    html_text_t first={0},last={0},found={0};
    uint32_t index=0,slices=0,base=0;
    size_t page=SIZE_MAX;
    EpdRect r={56,64,572,1060};
    assert(book_layout_build_slice(&doc,0,0,NULL,NULL,SIZE_MAX,r,36,&first,&page)==ESP_OK && !page);
    assert(book_layout_slice_info(&index,&slices,&base) && !index && slices>4 && !base);
    assert(first.len<200 && strstr(first.utf8,"opening chapter"));
    uint32_t source_begin,source_end;
    assert(book_layout_slice_bytes(&source_begin,&source_end) && !source_begin && source_end>0);
    assert(reader_controller_slice_percent(1000,0,1000,10,90,0,8,false)==1);
    assert(reader_controller_slice_percent(1000,0,1000,10,90,4,8,false)==5);
    assert(reader_controller_slice_percent(1000,100,1000,450,900,1,2,false)==77);
    assert(reader_controller_slice_percent(1000,100,1000,450,900,1,2,true)==100);
    re_xpointer_t opening,ending,left,right,early,late,exact;
    assert(reader_controller_near_target(&doc,0,4096,false,&early));
    assert(reader_controller_near_target(&doc,0,4u*1024u*1024u,false,&late));
    assert(reader_controller_exact_target(&doc,0,"end",SIZE_MAX,&exact) && exact.flags==RE_XP_ELEMENT);
    assert(early.text_off_hint<late.text_off_hint && late.text_off_hint==exact.text_off_hint);
    assert(!reader_controller_exact_target(&doc,0,"nonexistent",SIZE_MAX,&exact));
    uint32_t a=UINT32_MAX,b=UINT32_MAX;
    assert(book_layout_native_anchor_range(0,2,15,&left,&right));
    assert(book_layout_native_range(0,&left,&right,&a,&b) && a==2 && b==15);
    assert(book_layout_slice_text_offset(2,&a) && a==left.text_off_hint);
    assert(book_layout_native_position(8,0,&opening));
    uint32_t previous_generation=book_layout_generation();
    state.corrupt=true;
    exact=late;
    assert(!reader_controller_near_target(&doc,0,0,false,&exact) && !memcmp(&exact,&late,sizeof(exact)));
    assert(book_layout_build_slice(&doc,0,RE_CHAPTER_FROM(1),NULL,NULL,SIZE_MAX,r,36,&last,&page)==ESP_ERR_INVALID_CRC && !last.utf8);
    assert(book_layout_generation()==previous_generation);
    state.corrupt=false;
    unsigned before=state.reads;
    assert(book_layout_build_slice(&doc,0,RE_CHAPTER_FROM(1),NULL,NULL,SIZE_MAX,r,36,&last,&page)==ESP_OK);
    assert(state.reads==before+1);
    assert(book_layout_slice_info(&index,NULL,&base) && index==slices-1 && base>=first.len);
    assert(last.len<200 && strstr(last.utf8,"giant chapter"));
    assert(book_layout_slice_bytes(&source_begin,&source_end) && source_begin>4u*1024u*1024u && source_end>source_begin);
    assert(reader_controller_slice_percent(source_end,0,source_end,source_begin,source_end,0,2,false)>90);
    assert(book_layout_native_position(6,0,&ending) && ending.text_off_hint==base+6);
    assert(!book_layout_native_resolve(&opening,0,&page));
    assert(book_layout_native_resolve(&ending,0,&page) && page==6);
    book_layout_set_vertical(true);
    before=state.reads;
    assert(book_layout_build_slice(&doc,0,0,&ending,NULL,SIZE_MAX,r,42,&found,&page)==ESP_OK && page==0);
    assert(state.reads==before+1);
    assert(book_layout_slice_info(&index,NULL,NULL) && index==slices-1);
    assert(book_layout_native_resolve(&ending,0,&page) && page==6);
    assert(book_layout_build_slice(&doc,0,RE_CHAPTER_FROM(index+1),NULL,NULL,SIZE_MAX,r,36,&(html_text_t){0},&page)==ESP_ERR_NOT_FOUND);
    html_text_t back={0};
    assert(book_layout_build_slice(&doc,0,RE_CHAPTER_THROUGH(index-1),NULL,NULL,SIZE_MAX,r,36,&back,&page)==ESP_OK);
    assert(book_layout_slice_info(&index,NULL,NULL) && index==0 && strstr(back.utf8,"whole opening"));
    book_layout_set_vertical(false); book_layout_free();
    free(first.utf8); free(last.utf8); free(found.utf8); free(back.utf8);
    re_chapter_t styled={0};
    reader_native_fonts_t fonts={.antialias=true};
    re_chapter_options_t options={.style={.book_style=true,.font_px=36},
        .geometry={.width=572,.height=1060},.metrics={.ctx=&fonts,.glyph=reader_native_glyph}};
    before=state.reads;
    assert(re_chapter_load(&styled,&doc,0,RE_CHAPTER_LAST,&options)==ESP_OK && state.reads==before+1);
    const re_dom_t *dom=re_chapter_dom(&styled);
    uint32_t end_id=re_dom_find_id(dom,"end",3);
    assert(end_id && re_css_style(re_chapter_styles(&styled),end_id)->value[RE_CSS_FONT_ITALIC]);
    re_chapter_reset(&styled);
    assert(!psram);
    puts("PASS: 4.5 MiB slice, one verified body scan with retained author styles, local text, CRC rollback and vertical restore");
}

static esp_err_t dense_stream(void *ctx,size_t fragment,re_doc_sink_fn sink,void *arg) {
    (void)ctx;
    assert(fragment==0);
    static const char first[]="<body><p id='start'>Visible start.</p>";
    static const char para[]="<p>Article with ordinary <b>bold text</b>, <i>italic phrases</i>, and several words on the line for layout density.</p>";
    static const char last[]="<p id='finish'>Certain final paragraph.</p></body>";
    esp_err_t err=sink(arg,(const uint8_t *)first,sizeof(first)-1);
    for (unsigned i=0;i<9500&&err==ESP_OK;++i) err=sink(arg,(const uint8_t *)para,sizeof(para)-1);
    return err==ESP_OK?sink(arg,(const uint8_t *)last,sizeof(last)-1):err;
}
static void product_deep_resume(void) {
    static const char sentence[]="The deeply nested 漢字 remains selectable.";
    char html[2048]="<p>Start.</p>";
    for (unsigned i=0;i<55;++i) strcat(html,"<span>");
    strcat(html,sentence);
    for (unsigned i=0;i<55;++i) strcat(html,"</span>");
    re_doc_t doc={.ops=&ops,.state=html,.format=RE_DOC_EPUB};
    const EpdRect body={56,64,572,1060};
    html_text_t text={0},next={0};
    size_t page=SIZE_MAX;
    assert(book_layout_build_slice(&doc,0,RE_CHAPTER_FIRST,NULL,NULL,SIZE_MAX,body,34,&text,&page)==ESP_OK);
    const char *word=strstr(text.utf8,"漢字");assert(word);
    const uint32_t begin=(uint32_t)(word-text.utf8),end=begin+strlen("漢字");
    re_xpointer_t start,finish;
    assert(book_layout_native_anchor_range(0,begin,end,&start,&finish));
    assert(start.flags==RE_XP_HINT_ONLY && finish.flags==RE_XP_HINT_ONLY);
    uint32_t first,last;
    assert(book_layout_native_range(0,&start,&finish,&first,&last) && first==begin && last==end);
    book_layout_set_vertical(true);
    assert(book_layout_build_slice(&doc,0,0,&start,NULL,SIZE_MAX,body,38,&next,&page)==ESP_OK);
    assert(book_layout_native_range(0,&start,&finish,&first,&last) && first==begin && last==end);
    re_xpointer_t broken=start;
    ++broken.text_off_hint;
    size_t untouched=SIZE_MAX;
    assert(!book_layout_native_resolve(&broken,0,&untouched) && untouched==SIZE_MAX);
    html_text_t rejected={0};
    assert(book_layout_build_slice(&doc,0,0,&broken,NULL,SIZE_MAX,body,38,&rejected,&page)==ESP_ERR_NOT_FOUND);
    assert(!rejected.utf8 && book_layout_native_range(0,&start,&finish,&first,&last));
    book_layout_free();html_text_free(&text);html_text_free(&next);
    book_layout_set_vertical(false);
    assert(!psram);
    puts("PASS: overlong text paths resume and project a multibyte range after reflow; invalid hints leave the existing slice intact");
}

static void product_dense_slices(void) {
    static const re_doc_ops_t ops={.count=count,.kind=kind,.stream=dense_stream};
    const re_doc_t doc={.state=(void *)1,.ops=&ops,.format=RE_DOC_KF8};
    const EpdRect body={56,64,572,1060};
    re_xpointer_t finish;
    assert(reader_controller_exact_target(&doc,0,"finish",SIZE_MAX,&finish));
    for (unsigned vertical=0;vertical<2;++vertical) {
        html_text_t text={0};
        size_t page=0;
        book_layout_set_vertical(vertical!=0);
        esp_err_t code=book_layout_build_slice(&doc,0,RE_CHAPTER_FIRST,NULL,NULL,SIZE_MAX,body,34,&text,&page);
        if (code!=ESP_OK) fprintf(stderr,"dense slice vertical=%u: 0x%x\n",vertical,(unsigned)code);
        assert(code==ESP_OK && !page);
        const size_t first_pages=book_layout_page_count();
        assert(first_pages>10 && strstr(text.utf8,"Visible start.") && !strstr(text.utf8,"Certain final paragraph."));
        html_text_t last={0};
        assert(book_layout_build_slice(&doc,0,0,&finish,NULL,SIZE_MAX,body,34,&last,&page)==ESP_OK);
        assert(page<book_layout_page_count() && strstr(last.utf8,"Certain final paragraph."));
        free(text.utf8);book_layout_free();free(last.utf8);
    }
    book_layout_set_vertical(false);
    assert(!psram);
    puts("PASS: >1 MiB dense formatted text uses bounded native slices in both directions and lands on the last authored paragraph");
}

static void product_hybrid(char **paths) {
    const EpdRect rect={56,64,572,1060};
    for (unsigned i=0;i<6;++i) {
        assert(book_open(paths[i])==ESP_OK && book_chapter_count()==1);
        const re_doc_t *primary=book_active_doc(),*kf8=book_active_hybrid_doc();
        assert(primary->format==(i<4?RE_DOC_MOBI6:RE_DOC_KF8) && primary->hybrid==(i!=5));
        assert(book_kind()==(i<4?BOOK_KIND_MOBI:BOOK_KIND_AZW3) && (!!kf8)==(i<4));
        assert(!kf8 || kf8->format==RE_DOC_KF8);
        uint32_t total=book_total_bytes();
        html_text_t old={0};
        assert(book_chapter_load_flow(0,&old)==ESP_OK && old.len && strstr(old.utf8,"Alpha tide"));
        size_t off=(size_t)(strstr(old.utf8,"tide")-old.utf8),restored;
        re_xpointer_t old_pos,p,a,b,wire_pos;
        uint8_t wire[RE_XP_WIRE_BYTES];
        assert(book_layout_build_doc(primary,0,&old,rect,34));
        assert(book_layout_native_position(off,0,&old_pos) && !(old_pos.flags & RE_XP_HYBRID_KF8));
        for (unsigned vertical=0;vertical<2;++vertical) {
            book_layout_set_vertical(vertical!=0);
            assert(book_layout_build_hybrid_doc(primary,kf8,0,&old,rect,34));
            assert(book_layout_uses_native(0) && book_layout_native_position(off,0,&p));
            assert(((p.flags & RE_XP_HYBRID_KF8)!=0)==(i==0));
            assert(re_xpointer_encode(&p,wire) && re_xpointer_decode(wire,sizeof(wire),&wire_pos));
            assert(book_layout_native_resolve(&wire_pos,0,&restored) && restored==off);
            assert(book_layout_native_anchor_range(0,(uint32_t)off,(uint32_t)off+4,&a,&b));
            uint32_t from=0,to=0;
            assert(book_layout_native_range(0,&a,&b,&from,&to) && from==off && to==off+4);
            assert(book_total_bytes()==total && book_active_doc()==primary);
            if (i==0) {
                // 两个 DOM 都有合法序号，但同一旧位置不一定经过同样的节点。/ Both DOMs have valid paths, but the same old byte need not traverse the same nodes.
                restored=SIZE_MAX;
                assert(!book_layout_native_resolve(&old_pos,0,&restored) && restored==SIZE_MAX);
                assert(book_layout_native_quote(0,(uint32_t)off,"tide",4,&a,&b) && (a.flags & b.flags & RE_XP_HYBRID_KF8));
            }
        }
        book_layout_set_vertical(false);
        assert(book_layout_build_doc(primary,0,&old,rect,34));
        restored=SIZE_MAX;
        assert(book_layout_native_resolve(&wire_pos,0,&restored)==(i!=0) && restored==(i==0?SIZE_MAX:off));
        assert(book_layout_native_resolve(&old_pos,0,&restored) && restored==off);
        book_layout_free();
        html_text_free(&old);
        book_close();
        assert(!book_active_hybrid_doc() && !psram);
    }
    for (unsigned i=6;i<8;++i) {
        assert(book_open(paths[i])==ESP_OK && book_active_doc()->hybrid && book_kind()==BOOK_KIND_MOBI);
        uint32_t size=book_total_bytes();
        const re_doc_t *alternate=book_active_hybrid_doc();
        assert(book_active_hybrid_doc()==alternate && (!!alternate)==(i==6) && book_total_bytes()==size);
        html_text_t text={0};
        assert(book_chapter_load_flow(0,&text)==ESP_OK && strstr(text.utf8,"Alpha tide"));
        assert(book_layout_build_hybrid_doc(book_active_doc(),alternate,0,&text,rect,34));
        re_xpointer_t p;
        assert(book_layout_native_position(0,0,&p) && !(p.flags & RE_XP_HYBRID_KF8));
        book_layout_free(); html_text_free(&text); book_close();
        assert(!psram);
    }
    puts("PASS: real hybrid KF8 overlay preserves MOBI6 bytes and branch-local anchors; rejects changed words, links, unmatched spines, and unusable KF8 adapters");
    for (unsigned i=0;i<2;++i) {
        reader_session_t session={0};
        html_text_t old={0};
        assert(reader_session_open(&session,paths[i])==ESP_OK && book_chapter_load_flow(0,&old)==ESP_OK);
        size_t offset=(size_t)(strstr(old.utf8,"tide")-old.utf8);
        const re_doc_t *primary=book_active_doc(),*alternate=book_active_hybrid_doc();
        assert(book_layout_build_hybrid_doc(primary,alternate,0,&old,rect,34));
        re_xpointer_t expected,got;
        assert(book_layout_native_position(offset,0,&expected) && !!(expected.flags&RE_XP_HYBRID_KF8)==(i==0));
        const size_t expected_pages=book_layout_page_count();
        memset(frames[0],0xff,FRAME);
        book_layout_draw_page(frames[0],0,rect,34);
        book_layout_free();

        load_check_t check={.session=&session};
        const reader_chapter_load_ops_t ops={.context=&check,.rect=rect,.px=34,.begin_flat=checked_flat_begin,
            .end_flat=checked_flat_end,.rollback={.restore_images=reject_unneeded_rollback}};
        const reader_chapter_request_t request={.source_offset=SIZE_MAX};
        const unsigned reads=flat_source_reads;
        assert(reader_controller_load_chapter(&session,&request,&ops).state==READER_LOAD_READY && check.stage==2);
        const html_text_t *live=reader_session_content(&session);
        assert(live->slice_blocks && !live->runs && live->len==old.len && !memcmp(live->utf8,old.utf8,old.len));
        assert(flat_source_reads==reads+1 && book_layout_page_count()==expected_pages &&
               book_layout_native_position(offset,0,&got) && got.flags==expected.flags);
        memset(frames[1],0xff,FRAME);
        book_layout_draw_page(frames[1],0,rect,34);
        assert(!memcmp(frames[0],frames[1],FRAME));
        size_t restored=SIZE_MAX;
        assert(book_layout_native_resolve(&expected,0,&restored) && restored==offset);
        book_layout_set_vertical(true);
        assert(reader_session_build_layout(&session,live,rect,38) &&
               book_layout_native_resolve(&expected,0,&restored) && restored==offset && live->slice_blocks!=NULL);
        book_layout_set_vertical(false);
        html_text_free(&old);
        reader_session_close(&session);
        assert(!psram);
    }
    puts("PASS: product MOBI6/KF8 chapter opens and anchored reflows never read legacy blocks, including a rejected overlay");
}

typedef struct { const html_text_t *chapter; unsigned source_reads,primary_reads; } kindle_art_probe_t;
static bool kindle_dimensions(void *ctx,const char *path,int *w,int *h) {
    unsigned width,height;
    assert(ctx);
    if (book_chapter_image_dimensions(0,path,&width,&height)!=ESP_OK) return false;
    *w=(int)width; *h=(int)height; ++*(unsigned *)ctx;
    return true;
}
static bool kindle_asset_dimensions(void *ctx,const char *path,int *w,int *h) {
    kindle_art_probe_t *probe=ctx;
    return kindle_dimensions(&probe->source_reads,path,w,h);
}
static bool kindle_primary_dimensions(void *ctx,int image,int *w,int *h) {
    kindle_art_probe_t *probe=ctx;
    assert(image>=0 && (size_t)image<probe->chapter->image_count);
    ++probe->primary_reads;
    return kindle_asset_dimensions(ctx,probe->chapter->images[image],w,h);
}

enum { HYBRID_ART_COUNT=18 };
typedef struct { size_t page; int slot,y,w,h; } hybrid_art_location_t;

static bool hybrid_pressure_dimensions(void *ctx,const char *path,int *w,int *h) {
    kindle_art_probe_t *probe=ctx;
    for (size_t i=0;i<probe->chapter->image_count;++i)
        if (!strcmp(path,probe->chapter->images[i])) return kindle_asset_dimensions(probe,path,w,h);
    assert(!"hybrid dimension probe must use a legacy asset alias");
    return false;
}

static const uint8_t *hybrid_pressure_pixels(size_t page,unsigned slot,uint16_t *w,uint16_t *h) {
    static uint8_t pixels[64*64];
    int index,width,height;
    assert(book_layout_page_image_at(page,(int)slot,&index,NULL,&width,&height));
    assert(index>=0 && width>0 && height>0 && (size_t)width*height<=sizeof(pixels));
    *w=(uint16_t)width;*h=(uint16_t)height;
    memset(pixels,0x33u+index,sizeof(pixels));
    return pixels;
}

static size_t hybrid_pressure_art(hybrid_art_location_t *art,const html_text_t *text,bool compare) {
    size_t images=0;
    for (size_t page=0;page<book_layout_page_count();++page) for (int slot=0;slot<book_layout_page_image_count(page);++slot) {
        int index,y,w,h;
        assert(book_layout_page_image_at(page,slot,&index,&y,&w,&h) && index==(int)images && images<text->image_count);
        if (!compare) art[images]=(hybrid_art_location_t){page,slot,y,w,h};
        else {
            const hybrid_art_location_t *old=&art[images];
            assert(old->page==page && old->slot==slot && old->y==y && old->w==w && old->h==h);
        }
        ++images;
    }
    assert(images==text->image_count);
    return images;
}

static void product_palm_flow_fallback(const char *path) {
    reader_session_t session={0};
    assert(reader_session_open(&session,path)==ESP_OK && book_active_hybrid_doc());
    load_check_t check={.session=&session};
    const reader_chapter_load_ops_t ops={.context=&check,.rect={56,64,572,1060},.px=34,.begin_flat=checked_flat_begin,
        .end_flat=checked_flat_end,.rollback={.ctx=&check,.restore_images=reject_unneeded_rollback}};
    const reader_chapter_request_t request={.source_offset=SIZE_MAX};
    const unsigned reads=flat_source_reads;
    assert(reader_controller_load_chapter(&session,&request,&ops).state==READER_LOAD_READY && check.stage==2);
    assert(flat_source_reads==reads+1 && book_layout_page_ready(0) && strstr(reader_session_content(&session)->utf8,"still readable"));
    reader_session_close(&session);
    assert(!psram);
    puts("PASS: unsupported authored Palm DOM uses native flow in one source read without rollback");
}

static void product_hybrid_pressure(const char *path,bool illustrated) {
    const int px=34;
    extern size_t gallery_heap_reject_malloc_size[2];
    assert(book_open(path)==ESP_OK && book_chapter_count()==1);
    const re_doc_t *legacy=book_active_doc(),*hybrid=book_active_hybrid_doc();
    assert(legacy && hybrid && hybrid->shadow==legacy);
    html_text_t text={0};
    assert(book_chapter_load_flow(0,&text)==ESP_OK && text.count>40);
    assert(text.image_count==(illustrated?HYBRID_ART_COUNT:0u));
    kindle_art_probe_t probe={.chapter=&text};
    if (illustrated) {
        book_layout_set_image_dims(kindle_primary_dimensions,&probe);
        book_layout_set_native_image_source_dims(hybrid_pressure_dimensions);
        book_layout_set_native_image_pixels(hybrid_pressure_pixels);
    }
    uint8_t *full=malloc(4u*FRAME),*replayed=malloc(FRAME);
    assert(full && replayed);
    for (unsigned vertical=0;vertical<2;++vertical) {
        const EpdRect rect={48,64,vertical?115:212,360};
        book_layout_set_vertical(vertical!=0);
        probe.source_reads=probe.primary_reads=0;
        arena_peak=0;
        assert(book_layout_build_hybrid_doc(legacy,hybrid,0,&text,rect,px));
        const size_t count=book_layout_page_count(),last=count-1,peak=arena_peak;
        assert(count>20 && count<=RE_CHAPTER_PAGE_LIMIT && book_layout_page_ready(last) && peak>=4*RE_ARENA_BLOCK_SMALL);
        assert(probe.source_reads==text.image_count && !probe.primary_reads);
        size_t starts[RE_CHAPTER_PAGE_LIMIT];
        for (size_t i=0;i<count;++i) starts[i]=book_layout_page_start_offset(i);
        re_xpointer_t expected,art_pos[HYBRID_ART_COUNT];
        assert(book_layout_native_position(starts[last],0,&expected) && (expected.flags&RE_XP_HYBRID_KF8));
        hybrid_art_location_t art[HYBRID_ART_COUNT];
        size_t images=hybrid_pressure_art(art,&text,false);
        for (size_t i=0;i<text.count;++i) {
            const int image=fixture_style(&text,i).art-1;
            if (image>=0) {
                assert(book_layout_native_position(text.slice_blocks[i].start,0,&art_pos[image]));
                assert(art_pos[image].flags==(RE_XP_HYBRID_KF8|RE_XP_ELEMENT));
            }
        }
        const size_t sample[]={last,images?art[0].page:0,images?art[HYBRID_ART_COUNT/2].page:0,images?art[HYBRID_ART_COUNT-1].page:0};
        const size_t sample_count=images?4u:1u;
        for (size_t i=0;i<sample_count;++i) {
            memset(full+i*FRAME,0xff,FRAME);
            book_layout_draw_page(full+i*FRAME,sample[i],rect,px);
        }
        book_layout_free();assert(!psram);

        probe.source_reads=probe.primary_reads=0;
        arena_limit=peak-RE_ARENA_BLOCK_SMALL;
        gallery_heap_reject_malloc_size[0]=count*sizeof(size_t);
        assert(book_layout_build_hybrid_doc(legacy,hybrid,0,&text,rect,px));
        gallery_heap_reject_malloc_size[0]=0;
        printf("Hybrid %s %s: %zu pages, retained peak %zu B, indexed cap %zu B, held %zu B, ready %d\n",
               illustrated?"art":"text",vertical?"vertical":"horizontal",count,peak,arena_limit,psram,book_layout_page_ready(last));
        fflush(stdout);
        assert(book_layout_uses_native(last) && !book_layout_page_ready(last) && psram<peak);
        assert(book_layout_page_count()==count);
        for (size_t i=0;i<count;++i) assert(book_layout_page_start_offset(i)==starts[i]);
        size_t offset=SIZE_MAX;
        assert(book_layout_native_resolve(&expected,0,&offset) && offset==starts[last]);
        assert(hybrid_pressure_art(art,&text,true)==images);
        for (size_t i=0;i<text.count;++i) if ((fixture_style(&text,i).art-1)>=0) {
            assert(book_layout_native_resolve(&art_pos[(fixture_style(&text,i).art-1)],0,&offset) && offset==text.slice_blocks[i].start);
        }
        arena_denied=true;
        assert(!book_layout_prepare_page(last) && book_layout_page_ready(0));
        arena_denied=false;
        for (size_t i=0;i<sample_count;++i) {
            assert(book_layout_prepare_page(sample[i]));
            if (i) {
                const size_t index=i==1?0:i==2?HYBRID_ART_COUNT/2:HYBRID_ART_COUNT-1;
                const char *alias=book_layout_native_image_path(sample[i],(unsigned)art[index].slot);
                assert(alias && !strcmp(alias,text.images[index]));
            }
            memset(replayed,0xff,FRAME);
            book_layout_draw_page(replayed,sample[i],rect,px);
            assert(!memcmp(full+i*FRAME,replayed,FRAME));
        }
        assert(probe.source_reads==text.image_count && !probe.primary_reads);
        book_layout_free();assert(!psram);
        arena_limit=SIZE_MAX;
    }
    book_layout_set_vertical(false);
    book_layout_set_image_dims(NULL,NULL);
    book_layout_set_native_image_source_dims(NULL);
    book_layout_set_native_image_pixels(NULL);
    html_text_free(&text);book_close();free(full);free(replayed);
    assert(!psram);
    puts("PASS: paired MOBI6/KF8 retains structural and legacy starts and art slots through indexed replay and candidate OOM");
}

static void product_reject_reordered_hybrid_art(const char *path) {
    const EpdRect rect={48,64,212,360};
    assert(book_open(path)==ESP_OK && book_chapter_count()==1);
    const re_doc_t *legacy=book_active_doc(),*hybrid=book_active_hybrid_doc();
    assert(legacy && hybrid && hybrid->shadow==legacy);
    html_text_t text={0};
    assert(book_chapter_load_flow(0,&text)==ESP_OK && text.image_count==HYBRID_ART_COUNT);
    kindle_art_probe_t probe={.chapter=&text};
    book_layout_set_image_dims(kindle_primary_dimensions,&probe);
    book_layout_set_native_image_source_dims(hybrid_pressure_dimensions);
    book_layout_set_native_image_pixels(hybrid_pressure_pixels);
    arena_limit=480u*1024u;
    assert(book_layout_build_hybrid_doc(legacy,hybrid,0,&text,rect,34));
    hybrid_art_location_t art[HYBRID_ART_COUNT];
    assert(hybrid_pressure_art(art,&text,false)==HYBRID_ART_COUNT);
    for (size_t i=0;i<text.count;++i) {
        re_xpointer_t point;
        if ((fixture_style(&text,i).art-1)>=0 && book_layout_native_position(text.slice_blocks[i].start,0,&point))
            assert(!(point.flags&RE_XP_HYBRID_KF8));
    }
    assert(probe.source_reads>=HYBRID_ART_COUNT && probe.primary_reads==HYBRID_ART_COUNT);
    book_layout_free();assert(!psram);
    arena_limit=SIZE_MAX;
    book_layout_set_image_dims(NULL,NULL);
    book_layout_set_native_image_source_dims(NULL);
    book_layout_set_native_image_pixels(NULL);
    html_text_free(&text);book_close();
    puts("PASS: the pressure path rejects reordered alternate records and retains every primary raster");
}

static void product_kindle_assets(char **paths) {
    const EpdRect rect={56,64,572,1060};
    const char *uri="kindle:embed:0001?mime=image/png";
    for (unsigned i=0;i<4;++i) {
        assert(book_open(paths[i])==ESP_OK && book_chapter_count()==1);
        const re_doc_t *primary=book_active_doc(),*kf8=book_active_hybrid_doc();
        assert(i==3?(!kf8 && primary->format==RE_DOC_KF8):(kf8 && kf8->shadow==primary));
        html_text_t text={0};
        assert(book_chapter_load_flow(0,&text)==ESP_OK && text.image_count==1 && text.images && text.images[0]);
        const re_doc_t *media=kf8?kf8:primary;
        assert(re_doc_same_asset(media,primary,uri,text.images[0]));
        assert(!re_doc_same_asset(media,primary,"kindle:embed:0002",text.images[0]));
        re_doc_t unrelated=*media;
        unrelated.shadow=NULL;
        assert(!re_doc_same_asset(&unrelated,primary,uri,text.images[0]));
        uint8_t *a=NULL,*b=NULL;
        size_t na=0,nb=0;
        bool png_a=false,png_b=false;
        assert(re_fmt_kf8.image(media->state,0,uri,&a,&na,&png_a)==ESP_OK);
        assert(book_chapter_image(0,text.images[0],&b,&nb,&png_b)==ESP_OK);
        assert(na && na==nb && png_a && png_b && !memcmp(a,b,na));
        free(a); free(b);
        char *cell=strstr(text.utf8,"\xef\xbf\xbc");
        char *last=strstr(text.utf8,"Other notes");
        assert(cell && last);
        kindle_art_probe_t probe={.chapter=&text};
        book_layout_set_image_dims(kindle_primary_dimensions,&probe);
        book_layout_set_native_image_source_dims(kindle_asset_dimensions);
        book_layout_set_native_image_pixels(adapter_pixels);
        for (unsigned vertical=0;vertical<2;++vertical) {
            book_layout_set_vertical(vertical!=0);
            assert(book_layout_build_hybrid_doc(primary,kf8,0,&text,rect,34));
            assert(probe.source_reads && book_layout_uses_native(0));
            size_t page=0;
            while (page<book_layout_page_count() && !book_layout_native_images(page)) ++page;
            assert(page<book_layout_page_count() && book_layout_page_image_count(page)==1);
            const char *alias=book_layout_native_image_path(page,0);
            assert(alias && !strcmp(alias,text.images[0]));
            re_xpointer_t p;
            size_t old=(size_t)(cell-text.utf8),got=SIZE_MAX;
            if (i==1 || i==2) {
                // 像产品一样用旧图表取尺寸：拒绝备用图后只投影主源图，不写备用结构坐标。
                // Use the product's indexed dimension path: a rejected alternate can only project the primary art, with no structural address.
                int image,w,h;
                assert(probe.primary_reads && !book_layout_native_position(old,0,&p));
                assert(book_layout_page_for_offset(old)==page && book_layout_page_start_offset(page)<=old);
                assert(book_layout_page_image_at(page,0,&image,NULL,&w,&h) && image==0 && w>0 && h>0);
                continue;
            }
            assert(!probe.primary_reads);
            assert(book_layout_native_position(old,0,&p) && p.flags==(RE_XP_ELEMENT|(i==0?RE_XP_HYBRID_KF8:0u)));
            assert(book_layout_native_resolve(&p,0,&got) && got==old);
            old=(size_t)(last-text.utf8);
            assert(book_layout_native_position(old,0,&p) && book_layout_native_resolve(&p,0,&got) && got==old);
        }
        book_layout_set_vertical(false);
        book_layout_free(); html_text_free(&text); book_close();
        book_layout_set_image_dims(NULL,NULL);
        book_layout_set_native_image_source_dims(NULL);
        book_layout_set_native_image_pixels(NULL);
        assert(!psram);
    }
    puts("PASS: real Kindle image aliases match PDB record and text placement, preserve asset anchors, and reject moved/replaced art while projecting the primary image");
}

static void product_kindle_local_links(char **paths) {
    const EpdRect rect={56,64,572,1060};
    for (unsigned i=0;i<9;++i) {
        assert(book_open(paths[i])==ESP_OK && book_chapter_count()==1);
        const re_doc_t *primary=book_active_doc(),*kf8=book_active_hybrid_doc();
        assert(primary && kf8 && kf8->shadow==primary);
        html_text_t old={0};
        assert(book_chapter_load_flow(0,&old)==ESP_OK && old.link_count==1);
        book_layout_set_links(old.links,old.link_count);
        size_t old_target=0;
        assert(html_text_find_anchor(&old,"dest",4,&old_target) && old_target>old.links[0].offset);
        bool accepted=i<2 || i==6 || i==7, is_note=i==1 || i==7;
        for (unsigned vertical=0;vertical<2;++vertical) {
            book_layout_set_vertical(vertical!=0);
            assert(book_layout_build_hybrid_doc(primary,kf8,0,&old,rect,34));
            const size_t origin_byte=book_layout_page_start_offset(0);
            re_xpointer_t origin;
            assert(book_layout_native_position(origin_byte,0,&origin));
            assert(((origin.flags&RE_XP_HYBRID_KF8)!=0)==accepted);
            if (!accepted) continue;
            const re_dom_t *dom=NULL;
            const re_doc_t *hit_doc=NULL;
            uint32_t hit=0;
            for (int y=rect.y;y<rect.y+rect.height && !hit;y+=3)
                for (int x=rect.x;x<rect.x+rect.width && !hit;x+=3) {
                    hit=book_layout_native_hit(0,x,y,&dom,&hit_doc,NULL);
                    if (hit) assert(book_layout_link_at(0,x,y)==0);
                }
            assert(hit && hit_doc==kf8 && dom);
            reader_native_fonts_t fonts={.antialias=true};
            reader_footnote_ui_t ui={0};
            re_xpointer_t p;
            assert(reader_footnote_ui_open(&ui,hit_doc,dom,0,0,hit,book_layout_generation(),W,H,BOOK_READER_PX_DEFAULT,true,false,
                &fonts,NULL,&p)==(is_note?RE_LINK_NOTE:RE_LINK_JUMP));
            if (is_note) assert(ui.count && ui.allow_jump && !memcmp(&p,&ui.landing,sizeof(p)));
            size_t value=SIZE_MAX;
            assert(p.flags==(RE_XP_ELEMENT|RE_XP_HYBRID_KF8));
            assert(book_layout_native_landing(&p,0,&value) && value==old_target);
            re_nav_stack_t history={0};
            assert(re_nav_push(&history,&origin) && re_nav_peek(&history,&p));
            assert(book_layout_native_resolve(&p,0,&value) && value==origin_byte);
            reader_footnote_ui_close(&ui);
            assert(book_layout_build_doc(primary,0,&old,rect,34));
            assert(!book_layout_native_resolve(&p,0,&value));
        }
        book_layout_set_links(NULL,0); book_layout_free(); html_text_free(&old); book_close();
        assert(!psram);
    }
    book_layout_set_vertical(false);
    puts("PASS: matching hybrid jumps and rich notes (including MOBI6 filepos to KF8 fid/off) keep old hit, destination and return coordinates; unsafe links reject the overlay");
}

static void product_kindle_shifted_spine(char **paths) {
    const EpdRect rect={56,64,572,1060};
    re_xpointer_t saved;
    size_t at=0;
    for (unsigned i=0;i<2;++i) {
        assert(book_open(paths[i])==ESP_OK && book_chapter_count()==1);
        const re_doc_t *primary=book_active_doc(),*alt=book_active_hybrid_doc();
        assert(alt && alt->shadow==primary && re_doc_count(alt)==2);
        html_text_t old={0};
        assert(book_chapter_load_flow(0,&old)==ESP_OK && old.link_count==1);
        book_layout_set_links(old.links,old.link_count);
        size_t dest;
        assert(html_text_find_anchor(&old,"dest",4,&dest));
        for (unsigned vertical=0;vertical<2;++vertical) {
            book_layout_set_vertical(vertical!=0);
            assert(book_layout_build_hybrid_doc(primary,alt,0,&old,rect,34));
            const size_t origin=book_layout_page_start_offset(0);
            re_xpointer_t xp;
            assert(book_layout_native_position(origin,0,&xp) && xp.fragment==0);
            if (i) {
                assert(!(xp.flags&RE_XP_HYBRID_KF8) && !book_layout_native_resolve(&saved,0,&at));
                continue;
            }
            assert(xp.flags==(RE_XP_HYBRID_KF8|RE_XP_KF8_SPINE));
            uint8_t wire[RE_XP_WIRE_BYTES];
            assert(re_xpointer_encode(&xp,wire) && re_xpointer_decode(wire,sizeof(wire),&saved));
            assert(!re_xpointer_unpack_hybrid(&saved,0,0,&xp) && re_xpointer_unpack_hybrid(&saved,0,1,&xp));
            assert(xp.fragment==1 && !xp.flags);
            assert(book_layout_native_resolve(&saved,0,&at) && at==origin);
            const re_dom_t *dom=NULL;
            const re_doc_t *hit_doc=NULL;
            uint32_t hit=0;
            uint16_t physical=UINT16_MAX;
            for (int y=rect.y;y<rect.y+rect.height && !hit;y+=3)
                for (int x=rect.x;x<rect.x+rect.width && !hit;x+=3)
                    hit=book_layout_native_hit(0,x,y,&dom,&hit_doc,&physical);
            assert(hit && dom && hit_doc==alt && physical==1);
            re_xpointer_t from,to;
            uint32_t begin,end;
            const char *label=strstr(old.utf8,"tide");
            assert(label);
            const uint32_t marker=(uint32_t)(label-old.utf8);
            assert(book_layout_native_quote(0,marker,"tide",4,&from,&to));
            assert(from.fragment==0 && (from.flags&to.flags&RE_XP_KF8_SPINE) &&
                book_layout_native_range(0,&from,&to,&begin,&end) && begin==marker && end==marker+4u);
            reader_native_fonts_t fonts={.antialias=true};
            reader_footnote_ui_t ui={0};
            assert(reader_footnote_ui_open(&ui,hit_doc,dom,physical,0,hit,book_layout_generation(),W,H,BOOK_READER_PX_DEFAULT,
                true,false,&fonts,NULL,&xp)==RE_LINK_NOTE);
            assert(ui.count && ui.allow_jump && xp.fragment==0 && (xp.flags&RE_XP_KF8_SPINE));
            assert(book_layout_native_landing(&xp,0,&at) && at==dest);
            reader_footnote_ui_close(&ui);
            assert(book_layout_build_doc(primary,0,&old,rect,34));
            assert(!book_layout_native_resolve(&saved,0,&at));
        }
        book_layout_set_links(NULL,0); book_layout_free(); html_text_free(&old); book_close();
        assert(!psram);
    }
    book_layout_set_vertical(false);
    puts("PASS: a unique shifted Kindle spine retains legacy bytes with an independent physical identity; ambiguous copies stay legacy");
}

static void product_kindle_grouped_spine(char **paths) {
    const EpdRect rect={56,64,572,1060};
    extern size_t gallery_heap_reject_malloc_size[2];
    book_layout_enable_selection(true);
    book_layout_set_book_styles(true);
    for (unsigned i=0;i<10;++i) {
        assert(book_open(paths[i])==ESP_OK && book_chapter_count()==1);
        const re_doc_t *primary=book_active_doc(),*alt=book_active_hybrid_doc();
        assert(alt && alt->shadow==primary);
        html_text_t old={0};
        assert(book_chapter_load_flow(0,&old)==ESP_OK && !old.image_count && !old.link_count);
        book_layout_set_vertical(false);
        const size_t checkpoint=arena_calls;
        if (i<2) gallery_heap_reject_malloc_size[0]=old.count*sizeof(size_t);
        assert(book_layout_build_hybrid_doc(primary,alt,0,&old,rect,34));
        gallery_heap_reject_malloc_size[0]=0;
        const size_t build_allocations=arena_calls-checkpoint;
        re_xpointer_t first;
        assert(book_layout_native_position(book_layout_page_start_offset(0),0,&first));
        if (i<2) {
            const size_t pieces=i?4u:2u;
            assert((first.flags&RE_XP_HYBRID_KF8) && old.count==pieces);
            assert(book_layout_page_count()==pieces);
            size_t other=0;
            for (size_t j=0;j<pieces;++j) {
                const size_t at=old.slice_blocks[j].start;
                assert(book_layout_uses_native(j) && book_layout_page_start_offset(j)==at && book_layout_page_for_offset(at)==j);
                re_xpointer_t wire,bound;
                uint8_t bytes[RE_XP_WIRE_BYTES];
                assert(book_layout_native_position(at,0,&wire) && re_xpointer_encode(&wire,bytes) &&
                       re_xpointer_decode(bytes,sizeof(bytes),&wire));
                assert(wire.fragment==0 && re_xpointer_unpack_hybrid(&wire,0,(uint16_t)(j+!i),&bound));
                assert(book_layout_native_resolve(&wire,0,&other) && other==at);
            }
            const uint32_t at=(uint32_t)old.slice_blocks[1].start;
            re_xpointer_t saved,p,q;
            uint32_t start,end;
            assert(book_layout_native_position(at,0,&saved));
            assert(book_layout_native_quote(0,at,"Others",6,&p,&q) &&
                   book_layout_native_range(0,&p,&q,&start,&end) && start==at && end==at+6);
            assert(book_layout_native_anchor_range(0,at,at+6,&p,&q) &&
                   book_layout_native_range(0,&p,&q,&start,&end) && start==at && end==at+6);
            assert(!book_layout_native_anchor_range(0,0,at+6,&p,&q));
            assert(!book_layout_native_range(0,&first,&q,&start,&end));
            memset(frames,0xff,sizeof(frames));
            book_layout_draw_page(frames[0],1,rect,34);
            book_layout_draw_cursor_t cursor={0};
            int err;
            do { err=book_layout_draw_slice(frames[1],1,rect,34,&cursor); } while (!err);
            assert(err==1 && !memcmp(frames[0],frames[1],FRAME));
            size_t count=0;
            const book_layout_glyph_t *glyphs=book_layout_glyphs(1,&count);
            assert(glyphs && count>=6 && glyphs[0].start==at);
            for (size_t j=0;j<count;++j) assert(glyphs[j].start>=at && glyphs[j].start<at+(html_span_end(&old.slice_blocks[1])-old.slice_blocks[1].start));
            assert(book_layout_build_hybrid_doc(primary,alt,0,&old,rect,48));
            assert(book_layout_native_resolve(&saved,0,&other) && other==at);
            book_layout_set_vertical(true);
            assert(book_layout_build_hybrid_doc(primary,alt,0,&old,rect,36));
            assert(book_layout_native_resolve(&saved,0,&other) && other==at);
            assert(book_layout_native_landing(&saved,0,&other) && other==at);
            book_layout_set_vertical(false);
            assert(book_layout_build_doc(primary,0,&old,rect,34));
            assert(!book_layout_native_resolve(&saved,0,&other));
            assert(book_layout_native_position(at,0,&p) && !p.flags && book_layout_native_resolve(&p,0,&other) && other==at);
            if (i==1) {
                // 逐个打断后半段的 arena 分配；已分页的前缀不得作为成功结果暴露。
                // Interrupt each later arena allocation; a paginated prefix must never be published as success.
                unsigned fallbacks=0;
                book_layout_free();
                const size_t baseline=psram;
                assert(build_allocations>=old.count*2);
                for (size_t j=build_allocations/2;j<build_allocations;++j) {
                    arena_fault=arena_calls+j;
                    assert(book_layout_build_hybrid_doc(primary,alt,0,&old,rect,34));
                    arena_fault=SIZE_MAX;
                    assert(book_layout_native_position(book_layout_page_start_offset(0),0,&p));
                    if (p.flags&RE_XP_HYBRID_KF8) assert(book_layout_page_count()==pieces);
                    else ++fallbacks;
                    book_layout_free();
                    assert(psram==baseline);
                }
                assert(fallbacks);
            }
        } else assert(!(first.flags&RE_XP_HYBRID_KF8));
        book_layout_free(); html_text_free(&old); book_close();
        assert(!psram);
    }
    book_layout_enable_selection(false);
    puts("PASS: real MOBI6 chapter split across two or four KF8 trees preserves a shared page sequence and old byte offsets; bad seams, incomplete, duplicate, linked or hidden groups stay legacy");
}

static void product_kindle_grouped_links(char **paths) {
    const EpdRect rect={56,64,572,1060};
    const reader_native_fonts_t fonts={.antialias=true};
    const reader_footnote_art_t io={.hybrid_target=book_layout_hybrid_link_target};
    for (unsigned i=0;i<4;++i) {
        assert(book_open(paths[i])==ESP_OK && book_chapter_count()==1);
        const re_doc_t *primary=book_active_doc(),*alt=book_active_hybrid_doc();
        assert(alt && re_doc_count(alt)==3);
        html_text_t old={0};
        assert(book_chapter_load_flow(0,&old)==ESP_OK && old.link_count==(i==1?2u:1u));
        size_t dest;
        assert(html_text_find_anchor(&old,"dest",4,&dest));
        book_layout_set_links(old.links,old.link_count);
        for (unsigned v=0;v<2;++v) {
            book_layout_set_vertical(v!=0);
            assert(book_layout_build_hybrid_doc(primary,alt,0,&old,rect,34));
            const size_t origin=book_layout_page_start_offset(0);
            re_xpointer_t saved;
            assert(book_layout_native_position(origin,0,&saved));
            if (i>=2) { assert(!(saved.flags&RE_XP_HYBRID_KF8)); continue; }
            assert((saved.flags&RE_XP_HYBRID_KF8) && book_layout_page_count()==2);
            const re_dom_t *dom=NULL;
            const re_doc_t *hit_doc=NULL;
            uint16_t physical=UINT16_MAX;
            uint32_t link=0;
            int hit_x=0,hit_y=0;
            for (int y=rect.y;y<rect.y+rect.height && !link;y+=3)
                for (int x=rect.x;x<rect.x+rect.width && !link;x+=3) {
                    link=book_layout_native_hit(0,x,y,&dom,&hit_doc,&physical);
                    if (link) { hit_x=x; hit_y=y; }
                }
            assert(link && dom && hit_doc==alt && physical==1 && book_layout_link_at(0,hit_x,hit_y)==0);
            re_xpointer_t landing,inside;
            reader_footnote_ui_t ui={0};
            assert(reader_footnote_ui_open(&ui,hit_doc,dom,physical,0,link,book_layout_generation(),W,H,BOOK_READER_PX_DEFAULT,true,false,
                   &fonts,&io,&landing)==(i?RE_LINK_NOTE:RE_LINK_JUMP));
            assert(!i || (ui.count&&ui.allow_jump));
            size_t at;
            assert(re_xpointer_unpack_hybrid(&landing,0,2,&inside) && (inside.flags&RE_XP_ELEMENT) &&
                   book_layout_native_landing(&landing,0,&at) && at==dest && book_layout_page_for_offset(at)==1);
            assert(book_layout_native_landing(&saved,0,&at) && at==origin && book_layout_page_for_offset(at)==0);
            if (i) {
                memset(frames[0],0xff,FRAME);
                reader_footnote_ui_paint(&ui,frames[0]);
                size_t ink=0;
                for (size_t j=0;j<FRAME;++j) ink+=frames[0][j]!=255;
                assert(ink>20);
            }
            reader_footnote_ui_close(&ui);
        }
        book_layout_set_links(NULL,0); book_layout_free(); html_text_free(&old); book_close();
        assert(!psram);
    }
    book_layout_set_vertical(false);
    puts("PASS: MOBI6 filepos and KF8 record links cross physical fragments within a verified old chapter; false or outside destinations stay legacy");
}

typedef struct {
    uint16_t fragment,original;
    unsigned loads,restores;
    bool have_slice,bad_landing,load_fails;
} jump_fixture_t;
static jump_fixture_t jump_fixture;
static bool jump_sliced(size_t fragment) { return fragment==1; }
static bool jump_probe(const re_xpointer_t *target,reader_landing_t *out) {
    if (target->fragment!=jump_fixture.fragment || jump_fixture.bad_landing ||
        (jump_sliced(target->fragment) && !jump_fixture.have_slice)) return false;
    *out=(reader_landing_t){.page=3,.offset=67};
    return true;
}
static bool jump_load(void *context,const re_xpointer_t *target,bool sliced) {
    jump_fixture_t *view=context;
    assert(sliced==jump_sliced(target->fragment));
    ++view->loads;
    if (view->load_fails) return false;
    view->fragment=target->fragment;
    view->have_slice=sliced;
    return true;
}
static void jump_restore(void *context) {
    jump_fixture_t *view=context;
    ++view->restores;
    view->fragment=view->original;
}
static void product_structural_navigation(void) {
    reader_controller_t controller={0};
    const reader_jump_ops_t ops={&jump_fixture,jump_sliced,jump_probe,jump_load,jump_restore};
    re_xpointer_t a={.fragment=0,.flags=RE_XP_HINT_ONLY,.text_off_hint=4};
    re_xpointer_t b=a,c=a;
    b.fragment=1; c.fragment=2;
    reader_landing_t landed={.page=99,.offset=100};
    assert(!reader_controller_jump(&controller,READER_JUMP_RETURN,0,3,NULL,NULL,&ops,&landed));
    assert(!reader_controller_jump(&controller,READER_JUMP_DIRECT,0,2,&c,&a,&ops,&landed));
    assert(landed.page==99 && landed.offset==100 && !jump_fixture.loads);
    jump_fixture.bad_landing=true;
    assert(!reader_controller_jump(&controller,READER_JUMP_FOLLOW,0,3,&a,&a,&ops,&landed));
    assert(!jump_fixture.loads && !jump_fixture.restores);
    assert(!reader_controller_jump(&controller,READER_JUMP_FOLLOW,0,3,&c,&a,&ops,&landed));
    assert(jump_fixture.loads==1 && jump_fixture.restores==1 && jump_fixture.fragment==0);
    assert(!reader_controller_jump(&controller,READER_JUMP_FOLLOW,0,3,&b,&a,&ops,&landed));
    assert(jump_fixture.loads==2 && jump_fixture.restores==2 && jump_fixture.fragment==0);
    assert(!controller.links.count && landed.page==99);
    jump_fixture.bad_landing=false;
    assert(reader_controller_jump(&controller,READER_JUMP_FOLLOW,0,3,&b,&a,&ops,&landed));
    assert(controller.links.count==1 && landed.page==3 && landed.offset==67 && jump_fixture.fragment==1);
    jump_fixture.original=1;
    jump_fixture.load_fails=true;
    assert(!reader_controller_jump(&controller,READER_JUMP_RETURN,1,3,NULL,NULL,&ops,&landed));
    assert(controller.links.count==1 && jump_fixture.fragment==1 && jump_fixture.restores==2);
    jump_fixture.load_fails=false;
    assert(reader_controller_jump(&controller,READER_JUMP_RETURN,1,3,NULL,NULL,&ops,&landed));
    assert(!controller.links.count && !jump_fixture.fragment);
    jump_fixture=(jump_fixture_t){.fragment=1,.original=1};
    assert(reader_controller_jump(&controller,READER_JUMP_DIRECT,1,3,&b,&a,&ops,&landed));
    assert(jump_fixture.loads==1 && jump_fixture.have_slice && !controller.links.count);
    assert(reader_controller_jump(&controller,READER_JUMP_DIRECT,1,3,&b,&a,&ops,&landed));
    assert(jump_fixture.loads==1 && !controller.links.count);
    puts("PASS: precise structural jump loads only when needed, restores invalid chapters and slices, and changes history only on success");
}

static void product_kindle_merged_spine(char **paths) {
    const EpdRect rect={56,64,572,1060};
    extern size_t gallery_heap_reject_realloc_size;
    const char *prefix[]={"First","Second","Third","Fourth","Fifth"};
    const unsigned expected[]={2,4,2,2,3,2,2,5,2};
    book_layout_enable_selection(true);
    book_layout_set_book_styles(true);
    for (unsigned i=0;i<sizeof(expected)/sizeof(*expected);++i) {
        assert(book_open(paths[i])==ESP_OK && book_chapter_count()==expected[i]);
        const re_doc_t *primary=book_active_doc(),*alt=book_active_hybrid_doc();
        assert(alt && alt->shadow==primary);
        re_xpointer_t before={0};
        for (uint16_t j=0;j<expected[i];++j) {
            html_text_t old={0};
            assert(book_chapter_load_flow(j,&old)==ESP_OK && !strncmp(old.utf8,prefix[j],strlen(prefix[j])));
            re_xpointer_t saved={0};
            for (unsigned v=0;v<2;++v) {
                book_layout_set_vertical(v!=0);
                // 允许借用当前正文，不允许相邻 MOBI6 章另建旧块表。/ Borrow the current body, but forbid a new legacy block table for neighboring MOBI6 chapters.
                gallery_heap_reject_realloc_size=RETIRED_TABLE_BYTES;
                assert(book_layout_build_hybrid_doc(primary,alt,j,&old,rect,v?40:34));
                gallery_heap_reject_realloc_size=0;
                re_xpointer_t at={0},physical={0};
                const bool native=book_layout_native_position(0,j,&at);
                assert((native && (at.flags&RE_XP_HYBRID_KF8))==(i<2));
                if (i<2) {
                    assert(book_layout_page_count()==1 && book_layout_uses_native(0));
                    assert(re_xpointer_unpack_hybrid(&at,j,i?0:1,&physical));
                    if (!v) saved=at;
                    size_t out=SIZE_MAX;
                    assert(book_layout_native_resolve(&saved,j,&out) && out==0);
                    re_xpointer_t chapter_end;
                    assert(book_layout_native_position(old.len,j,&chapter_end) &&
                        book_layout_native_resolve(&chapter_end,j,&out) && out==old.len);
                    if (j) {
                        // 同一物理片段的另一旧章不能借此范围落地。/ Reject a sibling legacy chapter from the same physical fragment.
                        re_xpointer_t foreign;
                        assert(re_xpointer_unpack_hybrid(&before,j-1,i?0:1,&foreign));
                        assert(re_xpointer_pack_hybrid(&foreign,j));
                        assert(!book_layout_native_resolve(&foreign,j,&out) && !book_layout_native_landing(&foreign,j,&out));
                    }
                    const uint32_t len=(uint32_t)strlen(prefix[j]);
                    re_xpointer_t a,b;
                    uint32_t from,to;
                    assert(book_layout_native_quote(j,0,prefix[j],len,&a,&b) &&
                        book_layout_native_range(j,&a,&b,&from,&to) && from==0 && to==len);
                    const char *outside=prefix[j?0:1];
                    assert(!book_layout_native_quote(j,0,outside,strlen(outside),&a,&b));
                    assert(book_layout_native_anchor_range(j,0,(uint32_t)old.len,&a,&b) &&
                        book_layout_native_range(j,&a,&b,&from,&to) && from==0 && to==old.len);
                    memset(frames,0xff,sizeof(frames));
                    book_layout_draw_page(frames[0],0,rect,v?40:34);
                    book_layout_draw_cursor_t cursor={0};
                    int result;
                    do { result=book_layout_draw_slice(frames[1],0,rect,v?40:34,&cursor); } while (!result);
                    assert(result==1 && !memcmp(frames[0],frames[1],FRAME));
                    size_t count=0;
                    const book_layout_glyph_t *glyphs=book_layout_glyphs(0,&count);
                    assert(glyphs && count>=len && glyphs[0].start==0 && glyphs[count-1].start+glyphs[count-1].length==old.len);
                }
                book_layout_free();
            }
            before=saved;
            html_text_free(&old);
        }
        book_close();
        assert(!psram);
    }
    book_layout_set_vertical(false);
    puts("PASS: a shared KF8 fragment preserves distinct legacy chapters, chapter-local glyphs, quotes and bookmarks; neighbor probes allocate no old blocks, incomplete, reordered or ambiguous windows stay legacy");
}

typedef struct {
    const re_doc_t *primary,*alt;
    const html_text_t *old;
    EpdRect rect;
    uint16_t active;
    unsigned restores;
    bool fail_probe,vertical;
} product_remote_jump_t;

static void remote_layout(product_remote_jump_t *state,uint16_t chapter) {
    state->active=chapter;
    book_layout_set_vertical(state->vertical);
    book_layout_set_links(state->old[chapter].links,state->old[chapter].link_count);
    assert(book_layout_build_hybrid_doc(state->primary,state->alt,chapter,&state->old[chapter],state->rect,34));
}
static bool remote_is_sliced(size_t fragment){(void)fragment;return false;}
static bool remote_probe(const re_xpointer_t *target,reader_landing_t *out){
    size_t at;
    if (!book_layout_native_landing(target,target->fragment,&at)) return false;
    *out=(reader_landing_t){.offset=at,.page=book_layout_page_for_offset(at)};
    return true;
}
static bool remote_load(void *ctx,const re_xpointer_t *target,bool sliced){
    product_remote_jump_t *state=ctx;
    assert(!sliced);
    remote_layout(state,target->fragment);
    if (state->fail_probe) {
        const html_text_t *old=&state->old[target->fragment];
        assert(book_layout_build_doc(state->primary,target->fragment,old,state->rect,34));
    }
    return true;
}
static void remote_restore(void *ctx){
    product_remote_jump_t *state=ctx;
    ++state->restores; remote_layout(state,0);
}
static void product_kindle_remote_links(char **paths) {
    const reader_native_fonts_t fonts={.antialias=true};
    extern size_t gallery_heap_reject_realloc_size;
    const reader_footnote_art_t io={.hybrid_target=book_layout_hybrid_link_target,.hybrid_remote=book_layout_hybrid_remote_target};
    for (unsigned i=0;i<7;++i) {
        assert(book_open(paths[i])==ESP_OK && book_chapter_count()==2);
        html_text_t old[2]={0};
        assert(book_chapter_load_flow(0,&old[0])==ESP_OK && old[0].link_count==1);
        assert(book_chapter_load_flow(1,&old[1])==ESP_OK && old[1].link_count==(size_t)(i!=0));
        size_t dest;
        assert(html_text_find_anchor(&old[1],"dest",4,&dest));
        product_remote_jump_t state={.primary=book_active_doc(),.alt=book_active_hybrid_doc(),.old=old,.rect={56,64,572,1060}};
        assert(state.alt && state.alt->shadow==state.primary);
        for (unsigned v=0;v<2;++v) {
            state.vertical=v!=0;
            gallery_heap_reject_realloc_size=RETIRED_TABLE_BYTES;
            remote_layout(&state,0);
            gallery_heap_reject_realloc_size=0;
            re_xpointer_t start={0},saved={0};
            const size_t at=book_layout_page_start_offset(0);
            assert(book_layout_native_position(at,0,&start));
            assert((!!(start.flags&RE_XP_HYBRID_KF8))==(i<2));
            if (i>=2) continue;
            assert(re_xpointer_unpack_hybrid(&start,0,1,&saved));
            const re_dom_t *dom=NULL;
            const re_doc_t *doc=NULL;
            uint16_t physical=UINT16_MAX;
            uint32_t link=0;
            const EpdRect r=state.rect;
            for (int y=r.y;y<r.y+r.height && !link;y+=3)
                for (int x=r.x;x<r.x+r.width && !link;x+=3)
                    link=book_layout_native_hit(0,x,y,&dom,&doc,&physical);
            assert(link && dom && doc==state.alt && physical==1);
            re_xpointer_t landing={0},bound;
            reader_footnote_ui_t sheet={0};
            if (i && !v) {
                const size_t baseline=psram;
                arena_fault=arena_calls+1;
                assert(reader_footnote_ui_open(&sheet,doc,dom,physical,0,link,book_layout_generation(),W,H,BOOK_READER_PX_DEFAULT,true,false,
                    &fonts,&io,&landing)==RE_LINK_MISSING);
                arena_fault=0;
                assert(!sheet.count && !sheet.target.committed && psram==baseline);
            }
            assert(reader_footnote_ui_open(&sheet,doc,dom,physical,0,link,book_layout_generation(),W,H,BOOK_READER_PX_DEFAULT,true,false,
                    &fonts,&io,&landing)==(i?RE_LINK_NOTE:RE_LINK_JUMP));
            assert(landing.fragment==1 && re_xpointer_unpack_hybrid(&landing,1,2,&bound));
            if (i) {
                assert(sheet.count && sheet.allow_jump && sheet.art_fragment==1 && sheet.target.committed);
                memset(frames[0],0xff,FRAME); reader_footnote_ui_paint(&sheet,frames[0]);
                size_t ink=0; for (size_t j=0;j<FRAME;++j) ink+=frames[0][j]!=255;
                assert(ink>20);
            }
            reader_footnote_ui_close(&sheet);
            reader_controller_t controller={0};
            const reader_jump_ops_t ops={.context=&state,.sliced=remote_is_sliced,.probe=remote_probe,
                .load=remote_load,.restore=remote_restore};
            reader_landing_t positioned;
            state.fail_probe=true;
            const unsigned before=state.restores;
            assert(!reader_controller_jump(&controller,READER_JUMP_FOLLOW,0,2,&landing,&start,&ops,&positioned));
            assert(state.active==0 && state.restores==before+1 && !controller.links.count);
            state.fail_probe=false;
            assert(reader_controller_jump(&controller,READER_JUMP_FOLLOW,0,2,&landing,&start,&ops,&positioned));
            assert(state.active==1 && positioned.offset==dest && controller.links.count==1);
            uint16_t stale_physical=UINT16_MAX,stale_legacy=UINT16_MAX;
            uint32_t stale_source=UINT32_MAX;
            assert(!book_layout_hybrid_remote_target(state.alt,1,"kindle:pos:fid:0002:off:0000000000",
                &stale_physical,&stale_legacy,&stale_source) && stale_physical==UINT16_MAX);
            assert(reader_controller_jump(&controller,READER_JUMP_RETURN,1,2,NULL,NULL,&ops,&positioned));
            assert(state.active==0 && positioned.offset==at && !controller.links.count);
        }
        book_layout_set_links(NULL,0);book_layout_free();html_text_free(&old[0]);html_text_free(&old[1]);book_close();
        assert(!psram);
    }
    book_layout_set_vertical(false);
    puts("PASS: verified KF8 record jumps and rich notes cross real MOBI6 chapters; target probes allocate no old blocks, exact old bytes and return history survive, false destinations stay legacy");
}

static esp_err_t (*compat_fixture_stream)(void *,size_t,re_doc_sink_fn,void *);
static esp_err_t bad_compat_crc(void *ctx,size_t fragment,re_doc_sink_fn sink,void *closure) {
    esp_err_t err=compat_fixture_stream(ctx,fragment,sink,closure);
    return err==ESP_OK?ESP_ERR_INVALID_CRC:err;
}
uint8_t app_settings_book_title_size(void){return 48;}
uint8_t app_settings_book_title_style(void){return product_title_style;}
typedef struct {
    reader_session_t *session;
    EpdRect body;
    unsigned px;
    unsigned structural, slices, compact;
    bool require_compact;
} restore_product_slice_t;
static reader_session_t *s_slice_restore_session;
static bool restore_product_active(void) { return reader_session_content(s_slice_restore_session)->utf8!=NULL; }
static uint32_t restore_product_current(void) { return s_slice_restore_session->slice; }
static bool restore_product_compatible(void) { return reader_session_has_legacy_slice(s_slice_restore_session); }
static esp_err_t restore_product_apply(void *context,size_t chapter,uint32_t index,const re_xpointer_t *structure,
    size_t offset,html_text_t *shadow,bool last) {
    restore_product_slice_t *f=context;
    if (structure) ++f->structural;
    else ++f->slices;
    const bool prove=(index&~BOOK_LAYOUT_PROVE_INDEX)==BOOK_LAYOUT_PROVE_FIXED(0) ||
        index==BOOK_LAYOUT_PROVE_FIRST || index==BOOK_LAYOUT_PROVE_LAST;
    if (f->require_compact && prove) return ESP_ERR_NOT_SUPPORTED;
    if (shadow) {
        assert(shadow->slice_blocks && !shadow->changes && !shadow->runs);
        ++f->compact;
    }
    return reader_controller_load_slice(f->session,chapter,index,structure,offset,shadow,f->body,(int)f->px,last);
}
static bool restore_product_index(void *context,const reader_turn_origin_t *origin) {
    restore_product_slice_t *f=context;
    return reader_controller_restore_slice(f->session,origin,restore_product_apply,f)==ESP_OK;
}
static void product_slice_restore(reader_session_t *session,EpdRect body,unsigned px,size_t offset,bool compatible) {
    restore_product_slice_t f={.session=session,.body=body,.px=px};
    const html_slice_block_t *ranges=session->slice_meta.slice_blocks;
    const struct book_slice_history *receipt=session->slice_history;
    s_slice_restore_session=session;
    reader_turn_origin_t origin={.position=session->position,.slice=session->slice,.offset=offset,.compatible=compatible};
    assert(book_layout_native_position(offset,0,&origin.structured));
    origin.has_legacy=book_layout_slice_legacy_offset((uint32_t)offset,&origin.legacy);
    assert(origin.has_legacy==compatible && origin.slice>0);
    assert(reader_controller_load_slice(session,0,0,NULL,SIZE_MAX,NULL,body,(int)px,false)==ESP_OK);
    assert(session->slice==0 && session->position.chapter==origin.position.chapter);
    const reader_turn_restore_ops_t ops={.context=&f,.active=restore_product_active,.slice=restore_product_current,
        .compatible=restore_product_compatible,.load_slice=restore_product_index,.pages=book_layout_page_count,
        .prepare=book_layout_prepare_page,.hidden=book_layout_page_is_hidden_image};
    if (compatible) {
        const uint32_t generation=book_layout_generation();
        const char *text=reader_session_content(session)->utf8;
        const size_t current_page=session->position.page;
        reader_turn_origin_t bad=origin;
        ++bad.legacy;
        assert(!reader_turn_restore_origin(&session->position,&bad,true,&ops));
        assert(book_layout_generation()==generation && reader_session_content(session)->utf8==text &&
               session->slice==0 && session->position.page==current_page && f.structural==1);
        f.structural=0;
    }
    assert(reader_turn_restore_origin(&session->position,&origin,true,&ops));
    assert(session->slice==origin.slice && session->position.page==origin.position.page &&
           book_layout_page_ready(origin.position.page) && session->slice_meta.slice_blocks==ranges && session->slice_history==receipt);
    size_t restored;
    assert(book_layout_native_resolve(&origin.structured,0,&restored) && restored==offset);
    if (compatible) {
        uint32_t mapped;
        assert(f.structural==1 && !f.slices && book_layout_slice_legacy_offset((uint32_t)restored,&mapped) && mapped==origin.legacy);
        // 离开原章时凭证已释放；再次恢复须从书源重取，失败不能换掉当前章。
        // Leaving the origin discards its receipt. Reacquire it from the source without replacing the active chapter on failure.
        html_text_t other={0};
        assert(book_chapter_load_flow(1,&other)==ESP_OK);
        assert(reader_session_build_layout_at(session,&other,1,body,(int)px));
        reader_session_adopt_chapter(session,&other);
        session->position=(reader_position_t){1,0};
        assert(!session->sliced && !session->slice_meta.len && !session->slice_history);
        const uint32_t generation=book_layout_generation();
        const char *tail=reader_session_content(session)->utf8;
        assert(tail && strstr(tail,"Another chapter"));
        f.require_compact=true;
        arena_denied=true;
        assert(!reader_turn_restore_origin(&session->position,&origin,true,&ops));
        arena_denied=false;
        assert(session->position.chapter==1 && reader_session_content(session)->utf8==tail &&
            book_layout_generation()==generation && !session->slice_meta.len && !session->slice_history);
        const unsigned compact=f.compact;
        assert(reader_turn_restore_origin(&session->position,&origin,true,&ops));
        assert(f.compact==compact+1);
        assert(session->position.chapter==0 && session->position.page==origin.position.page &&
            session->slice==origin.slice && reader_session_has_legacy_slice(session) && book_layout_page_ready(origin.position.page));
        assert(book_layout_native_resolve(&origin.structured,0,&restored) && restored==offset &&
            book_layout_slice_legacy_offset((uint32_t)restored,&mapped) && mapped==origin.legacy);
    } else assert(!f.structural && f.slices==1);
    s_slice_restore_session=NULL;
}
static esp_err_t indexed_slice_candidate(const re_doc_t *doc,const html_text_t *old,uint32_t request,EpdRect body,html_text_t *text,size_t *page) {
    return book_layout_build_slice(doc,0,request,NULL,old,SIZE_MAX,body,34,text,page);
}

static void product_slice_index_pressure(const re_doc_t *doc,const html_text_t *old,EpdRect body) {
    for (unsigned mode=0;mode<2;++mode) {
        const html_text_t *shadow=mode?old:NULL;
        const uint32_t request=RE_CHAPTER_THROUGH(0);
        html_text_t text={0};
        size_t selected=SIZE_MAX,first=arena_calls;
        const esp_err_t baseline=indexed_slice_candidate(doc,shadow,request,body,&text,&selected);
        if (baseline!=ESP_OK) fprintf(stderr,"slice index fixture mode=%u: %d\n",mode,baseline);
        assert(baseline==ESP_OK);
        const size_t calls=arena_calls-first,pages=book_layout_page_count(),tail=book_layout_page_start_offset(selected);
        assert(pages>2 && selected==pages-1 && book_layout_page_ready(0));
        uint32_t old_byte=UINT32_MAX;
        assert(book_layout_slice_legacy_offset((uint32_t)tail,&old_byte)==(mode!=0));
        memset(frames[0],0xff,FRAME); book_layout_draw_page(frames[0],selected,body,34);
        book_layout_free(); html_text_free(&text);
        bool indexed=false;
        // 拒一个封页申请，仅未驻留首面的实际成功候选视为重放。/ Deny one grant; only real index-backed success counts.
        for (size_t i=calls;i>0;--i) {
            arena_fault=arena_calls+i-1;
            const esp_err_t err=indexed_slice_candidate(doc,shadow,request,body,&text,&selected);
            arena_fault=SIZE_MAX;
            if (err==ESP_OK && !book_layout_page_ready(0)) { indexed=true; break; }
            book_layout_free(); html_text_free(&text);
        }
        assert(indexed && selected==pages-1 && book_layout_page_count()==pages && book_layout_page_ready(selected));
        uint32_t byte=UINT32_MAX;
        assert(book_layout_page_start_offset(selected)==tail &&
            book_layout_slice_legacy_offset((uint32_t)tail,&byte)==(mode!=0) && byte==old_byte);
        memset(frames[1],0xff,FRAME); book_layout_draw_page(frames[1],selected,body,34);
        assert(!memcmp(frames[0],frames[1],FRAME));
        const uint32_t generation=book_layout_generation();
        arena_denied=true;
        assert(!book_layout_prepare_page(0) && book_layout_page_ready(selected) && book_layout_generation()==generation);
        arena_denied=false;
        assert(book_layout_prepare_page(0) && book_layout_page_ready(0));
        book_layout_free(); html_text_free(&text);
    }
    puts("PASS: raw and legacy-mapped EPUB slices replay on native indexes after page-retention OOM, with exact backward landing and pixels");
}

static void product_slice_reflow(const char *path) {
    const EpdRect body={56,64,572,1060};
    uint32_t physical=0,legacy=0;
    for (int compatible=1;compatible>=0;--compatible) {
        reader_session_t session={0};
        book_layout_set_vertical(false);
        assert(reader_session_open(&session,path)==ESP_OK);
        book_set_embedded_fonts(true);
        html_text_t old={0};
        assert(book_chapter_load_flow(0,&old)==ESP_OK && old.len>512*1024);
        assert(book_active_font_family(1) && !strcmp(book_active_font_family(1),"SliceFace"));
        if (compatible) {
            product_slice_index_pressure(reader_session_document(&session),&old,body);
            const char *needle=strstr(old.utf8,"420: international");
            assert(needle);
            legacy=(uint32_t)(needle-old.utf8);
            assert(reader_controller_load_slice(&session,0,RE_CHAPTER_FIRST,NULL,legacy,&old,body,34,false)==ESP_OK);
            physical=session.slice;
        } else {
            html_text_free(&old);
            assert(reader_controller_load_slice(&session,0,physical,NULL,SIZE_MAX,NULL,body,34,false)==ESP_OK);
        }
        assert(session.sliced && session.slice==physical && physical>0 && !old.utf8);
        const struct book_slice_history *receipt=session.slice_history;
        assert((session.slice_meta.len!=0)==compatible && (receipt!=NULL)==compatible);
        const unsigned source_reads=flat_source_reads;
        assert(book_layout_slice_has_legacy_coordinates()==(compatible!=0));
        if (compatible) {
            const char *borrowed=reader_session_legacy_window(&session,0,legacy,legacy+4u,4u);
            assert(borrowed && !memcmp(borrowed,"420:",4));
            assert(!reader_session_legacy_window(&session,0,0,4,4));
            assert(!reader_session_legacy_window(&session,1,legacy,legacy+4u,4u));
            assert(!reader_session_legacy_window(&session,0,legacy,legacy+4u,5u));
        } else assert(!reader_session_legacy_window(&session,0,legacy,legacy+4u,4u));
        const html_text_t *active=reader_session_content(&session);
        char *text=active->utf8;
        char *needle=strstr(text,"420: international");
        assert(needle && needle>text);
        size_t local=(size_t)(needle-text),before=book_layout_page_for_offset(local),page=SIZE_MAX;
        session.position.page=before;
        const uint32_t generation=book_layout_generation();
        const size_t resident=psram;
        re_xpointer_t point;
        assert(book_layout_native_position(local,0,&point));
        book_set_embedded_fonts(false);
        assert(!book_active_font_family(1));
        arena_fault=arena_calls;
        assert(!reader_controller_reflow_at(&session,body,42,local,&page));
        arena_fault=SIZE_MAX;
        assert(!reader_controller_reflow_at(&session,body,42,active->len+1,&page));
        char saved=*needle;
        *needle='?';
        assert(!reader_controller_reflow_at(&session,body,42,local,&page));
        *needle=saved;
        assert(page==SIZE_MAX && active->utf8==text && book_layout_generation()==generation && psram==resident);
        assert(book_layout_slice_has_legacy_coordinates()==(compatible!=0));
        assert(session.position.page==before && session.slice==physical && book_layout_page_ready(before));
        book_layout_set_vertical(true);
        assert(reader_controller_reflow_at(&session,body,42,local,&page));
        assert(page==book_layout_page_for_offset(local) && book_layout_page_ready(page) && page!=before);
        assert(session.position.page==before && session.slice==physical && (session.slice_meta.len!=0)==compatible &&
               session.slice_history==receipt && flat_source_reads==source_reads);
        size_t moved=SIZE_MAX;
        uint32_t exact;
        assert(book_layout_native_resolve(&point,0,&moved) && moved==local);
        assert(book_layout_slice_legacy_offset((uint32_t)moved,&exact)==(compatible!=0));
        if (compatible) assert(exact==legacy);
        session.position.page=page;
        product_slice_restore(&session,body,42,moved,compatible!=0);
        assert(book_layout_slice_has_legacy_coordinates()==(compatible!=0));
        reader_session_close(&session);
        assert(!psram && !book_layout_slice_has_legacy_coordinates());
    }
    puts("PASS: long EPUB reflow and exact slice rollback; both coordinate namespaces, cross-chapter shadow reacquisition, wrong-byte and OOM rejection");
}

static esp_err_t history_apply(void *ctx,size_t fragment,uint32_t slice,const re_xpointer_t *target,
    size_t offset,html_text_t *shadow,bool last) {
    assert(!shadow);
    return reader_controller_load_slice(ctx,fragment,slice,target,offset,shadow,(EpdRect){56,64,572,1060},34,last);
}

static void product_streamed_history(const char *path,bool medium) {
    reader_session_t session={0};
    assert(reader_session_open(&session,path)==ESP_OK);
    const re_doc_t *doc=reader_session_document(&session);
    const unsigned reads=flat_source_reads;
    const uint32_t raw=re_doc_total(doc);
    if (medium) assert(raw>128u*1024u && raw<=512u*1024u && !reader_controller_legacy_slice_candidate(0));
    const char *id=doc->format==RE_DOC_MOBI6?"p140":medium?"p220":"p420";
    const EpdRect body={56,64,572,1060};
    const reader_chapter_load_ops_t ops={.context=&session,.rect=body,.px=34,.load_slice=history_apply};
    const reader_chapter_request_t anchor={.anchor=id,.source_offset=SIZE_MAX};
    extern size_t gallery_heap_reject_malloc_size[2];
    gallery_heap_reject_malloc_size[0]=raw; gallery_heap_reject_malloc_size[1]=raw+1;
    assert(reader_controller_load_chapter(&session,&anchor,&ops).state==READER_LOAD_READY);
    gallery_heap_reject_malloc_size[0]=gallery_heap_reject_malloc_size[1]=0;
    assert(session.slice && session.slice_history && !session.identity && session.slice_meta.len &&
        session.slice_meta.slice_blocks && flat_source_reads==reads);
    html_text_t old={0}; size_t offset=SIZE_MAX;
    assert(book_chapter_load_flow_target(0,id,SIZE_MAX,&offset,&old)==ESP_OK && offset<old.len);
    uint32_t local,end;
    assert(book_layout_slice_local_offset((uint32_t)offset,&local) && session.position.page==book_layout_page_for_offset(local));
    assert(book_layout_slice_legacy_offset((uint32_t)session.content.len,&end) && end<old.len);
    const size_t begin=offset-120;
    const char *window=book_layout_slice_history_window(NULL,begin,end+1);
    assert(window && !memcmp(window,old.utf8+begin,end+1-begin));
    const struct book_slice_history *receipt=session.slice_history;
    assert(reader_session_build_layout(&session,reader_session_content(&session),body,42));
    window=book_layout_slice_history_window(NULL,begin,end+1);
    assert(window && !memcmp(window,old.utf8+begin,end+1-begin));
    assert(session.slice_history==receipt && flat_source_reads==reads);
    re_doc_t bad=*doc; re_doc_ops_t bad_ops=*doc->ops;
    compat_fixture_stream=bad_ops.stream; bad_ops.stream=bad_compat_crc; bad.ops=&bad_ops;
    html_text_t shadow={0}; struct book_slice_history *rejected=NULL;
    const uint32_t generation=book_layout_generation();
    assert(book_layout_prove_history(&bad,0,&shadow,&rejected)==ESP_ERR_INVALID_CRC);
    assert(!rejected && !shadow.slice_blocks && book_layout_generation()==generation);
    arena_fault=arena_calls;
    assert(book_layout_prove_history(doc,0,&shadow,&rejected)==ESP_ERR_NO_MEM);
    arena_fault=SIZE_MAX;
    assert(!rejected && !shadow.slice_blocks && book_layout_generation()==generation);
    reader_turn_origin_t origin={.position=session.position,.offset=local,.slice=session.slice,
        .legacy=(uint32_t)offset,.compatible=true,.has_legacy=true};
    assert(book_layout_native_position(local,0,&origin.structured));
    reader_session_close(&session);
    assert(reader_session_open(&session,path)==ESP_OK);
    const reader_chapter_request_t cold={.offset=offset,.source_offset=SIZE_MAX};
    assert(reader_controller_load_chapter(&session,&cold,&ops).state==READER_LOAD_READY);
    assert(book_layout_slice_local_offset((uint32_t)offset,&local) && session.position.page==book_layout_page_for_offset(local));
    assert(session.slice_history && session.slice_meta.len && flat_source_reads==reads);
    reader_session_close(&session);
    assert(reader_session_open(&session,path)==ESP_OK);
    const reader_proportional_seek_t ratio={.start=0,.end=(uint32_t)old.len,.target=(uint32_t)offset};
    const reader_chapter_request_t seek={.source_offset=SIZE_MAX,.seek=&ratio};
    assert(reader_controller_load_chapter(&session,&seek,&ops).state==READER_LOAD_READY);
    assert(book_layout_slice_local_offset((uint32_t)offset,&local) && session.position.page==book_layout_page_for_offset(local));
    assert(session.slice_history && flat_source_reads==reads);
    reader_session_close(&session);
    assert(reader_session_open(&session,path)==ESP_OK);
    assert(reader_controller_restore_slice(&session,&origin,history_apply,&session)==ESP_OK);
    assert(session.slice==origin.slice && book_layout_slice_local_offset((uint32_t)offset,&local));
    assert(session.position.page==book_layout_page_for_offset(local) && flat_source_reads==reads && session.slice_history);
    const uint32_t committed=book_layout_generation();
    size_t wrong_page=SIZE_MAX;
    assert(reader_session_load_slice(&session,0,BOOK_LAYOUT_PROVE_FIXED(origin.slice),&origin.structured,
        old.len+1,NULL,body,34,&wrong_page)!=ESP_OK);
    assert(wrong_page==SIZE_MAX && book_layout_generation()==committed &&
        session.slice==origin.slice && session.position.page==book_layout_page_for_offset(local));
    reader_session_close(&session); html_text_free(&old);
    assert(!psram);
    if (medium) puts("PASS: medium EPUB opens, seeks and restores from a receipt without the former large-fragment threshold");
    puts("PASS: cold multi-slice markup replays exact legacy pages and excerpts without reading or allocating a flat chapter");
}

static void product_segmented_mobi(const char *path,bool reject) {
    reader_session_t session={0};
    assert(reader_session_open(&session,path)==ESP_OK && book_kind()==BOOK_KIND_MOBI);
    assert(book_chapter_count()==3);
    const re_doc_t *doc=reader_session_document(&session);
    const EpdRect body={56,64,572,1060};
    const reader_chapter_load_ops_t ops={.context=&session,.rect=body,.px=34,.load_slice=history_apply};
    const unsigned reads=flat_source_reads;
    reader_turn_origin_t previous={0};
    for (uint16_t chapter=0;chapter<3;++chapter) {
        const uint32_t begin=re_doc_offset(doc,chapter);
        const uint32_t end=chapter==2?re_doc_total(doc):re_doc_offset(doc,chapter+1);
        const uint32_t raw=end-begin;
        html_text_t old={0};
        assert(book_chapter_load_flow(chapter,&old)==ESP_OK && old.count>50 && old.len>48u*1024u &&
            raw<128u*1024u && !old.image_count && !old.link_count);
        printf("MOBI6 physical chapter %u: raw=%u, historical UTF-8=%zu\n",chapter,raw,old.len);
        if (reject) {
            if (chapter==2) {
                html_text_t shadow={0};struct book_slice_history *denied=NULL;
                const uint32_t epoch=book_layout_generation();
                assert(book_layout_prove_history(doc,chapter,&shadow,&denied)==ESP_ERR_NOT_SUPPORTED);
                assert(!shadow.slice_blocks && !denied && book_layout_generation()==epoch && flat_source_reads==reads);
            }
            html_text_free(&old);
            continue;
        }
        const html_slice_block_t *paragraph=&old.slice_blocks[old.count*4u/5u];
        const size_t offset=paragraph->start;
        unsigned row;
        char id[20];
        assert(sscanf(old.utf8+offset,"%u:",&row)==1 && snprintf(id,sizeof(id),"row%u",row)>0);
        size_t historical=SIZE_MAX;
        assert(html_text_find_anchor(&old,id,strlen(id),&historical) && historical==offset);
        const reader_proportional_seek_t ratio={.start=0,.end=(uint32_t)old.len,.target=(uint32_t)offset};
        reader_chapter_request_t request={.chapter=chapter,.anchor=chapter==1?id:NULL,
            .source_offset=SIZE_MAX,.offset=chapter==0?offset:0,.seek=chapter==2?&ratio:NULL};
        if (chapter==1 && re_doc_fragment_kind(doc)==RE_FRAGMENT_HTML_CP1252) {
            // 用原记录内的源偏移替换 ID；与旧插锚结果独立核对。/ Land by exact record byte instead of ID and compare with the former anchor insertion.
            re_arena_t tree={0}; re_html_slice_t picked={0}; uint32_t element=0;
            assert(re_html_find_slice(doc,chapter,id,UINT32_MAX,&tree,&picked,&element)==ESP_OK);
            request.source_offset=re_dom_source(picked.dom,element);request.anchor=NULL;
            assert(request.source_offset!=RE_DOM_NO_OFFSET && request.source_offset<raw);
            re_arena_reset(&tree);
            html_text_t target={0};size_t at=SIZE_MAX;
            assert(book_chapter_load_flow_target(chapter,NULL,request.source_offset,&at,&target)==ESP_OK && at==offset);
            html_text_free(&target);
        }
        extern size_t gallery_heap_reject_malloc_size[2];
        gallery_heap_reject_malloc_size[0]=raw;gallery_heap_reject_malloc_size[1]=raw+1;
        assert(reader_controller_load_chapter(&session,&request,&ops).state==READER_LOAD_READY);
        gallery_heap_reject_malloc_size[0]=gallery_heap_reject_malloc_size[1]=0;
        assert(session.position.chapter==chapter && session.slice>0 && reader_session_replay_bytes(&session)==old.len &&
            session.slice_meta.len && session.slice_meta.count==old.count && flat_source_reads==reads);
        uint32_t local=UINT32_MAX,recovered=UINT32_MAX;
        assert(book_layout_slice_local_offset((uint32_t)offset,&local) && book_layout_slice_legacy_offset(local,&recovered) && recovered==offset);
        assert(session.position.page==book_layout_page_for_offset(local));
        const size_t excerpt=html_span_end(paragraph)-offset<80?html_span_end(paragraph)-offset:80;
        const size_t head=offset-30,tail=offset+excerpt;
        const char *window=book_layout_slice_history_window(NULL,head,tail);
        assert(window && !memcmp(window,old.utf8+head,tail-head));
        assert(book_layout_prepare_page(session.position.page));
        if (chapter==1) {
            previous=(reader_turn_origin_t){.position=session.position,.slice=session.slice,.offset=local,
                .legacy=(uint32_t)offset,.has_legacy=true,.compatible=true};
            assert(book_layout_native_position(local,chapter,&previous.structured));
        }
        html_text_free(&old);
    }
    if (!reject) {
        assert(reader_controller_restore_slice(&session,&previous,history_apply,&session)==ESP_OK);
        uint32_t offset=UINT32_MAX;
        assert(session.position.chapter==1 && session.slice==previous.slice &&
            book_layout_slice_local_offset(previous.legacy,&offset) &&
            session.position.page==book_layout_page_for_offset(offset) && flat_source_reads==reads);
    }
    reader_session_close(&session);assert(!psram);
    puts(reject?"PASS: a dangling non-envelope close rejects the entire MOBI6 proof":"PASS: physical MOBI6 cuts keep exact legacy bytes without a flat read");
}

static void product_palm_art_historical_semantics(void) {
    const char raw[]="<html><body><p>A<a role='doc-noteref' href='#n'><img recindex='0'/></a>B</p>"
        "<p>Marker <a epub:type='noteref' href='#n'><img recindex='1' role='none'/></a>.</p>"
        "<img recindex='2' role='presentation'/><img src='literal.png' role='presentation'/>"
        "<p id='n'>An independent target.</p></body></html>";
    // 旧适配先把无效记录换成空格，把有效记录换成无角色图片。/ The old adapter replaced bad records with a blank and valid ones with role-free images.
    const char normalized[]="<html><body><p>A<a role='doc-noteref' href='#n'> </a>B</p>"
        "<p>Marker <a epub:type='noteref' href='#n'><img src='mobi-7'/></a>.</p>"
        "<img src='mobi-8'/><img src='literal.png' role='presentation'/>"
        "<p id='n'>An independent target.</p></body></html>";
    html_text_t expected={0},actual={0};
    size_t old_at=SIZE_MAX,at=SIZE_MAX;
    assert(html_to_flow_with_css_target(normalized,sizeof(normalized)-1,NULL,0,NULL,"n",SIZE_MAX,&old_at,&expected)==ESP_OK);
    assert(book_mobi_project_validated(raw,sizeof(raw)-1,0,65001,7,9,"n",SIZE_MAX,&at,&actual,false)==ESP_OK);
    assert(actual.len==expected.len && !memcmp(actual.utf8,expected.utf8,actual.len+1) && at==old_at &&
        actual.link_count==1 && expected.link_count==1 && actual.links[0].image_noteref &&
        actual.links[0].offset==expected.links[0].offset && actual.links[0].len==expected.links[0].len &&
        actual.image_count==2 && expected.image_count==2 && actual.count==expected.count);
    for (size_t k=0;k<actual.image_count;++k) assert(!strcmp(actual.images[k],expected.images[k]));
    for (size_t k=0;k<actual.count;++k) assert((fixture_style(&actual,k).art-1)==(fixture_style(&expected,k).art-1) &&
        (actual.slice_blocks[k].end_flags&HTML_FLOW_DECORATIVE)==(expected.slice_blocks[k].end_flags&HTML_FLOW_DECORATIVE) &&
        actual.slice_blocks[k].start==expected.slice_blocks[k].start && (html_span_end(&actual.slice_blocks[k])-actual.slice_blocks[k].start)==(html_span_end(&expected.slice_blocks[k])-expected.slice_blocks[k].start));
    html_text_free(&actual);html_text_free(&expected);
    puts("PASS: the shared Palm art sink reproduces former blank, note-icon, raster and decoration semantics without rewriting markup");
}

static void product_palm_rasters(const char *path,const char *variant) {
    const bool invalid=!strcmp(variant,"bad-index"),bad=!strcmp(variant,"bad-raster"),short_record=!strcmp(variant,"short-record");
    if (!strcmp(variant,"utf8")) product_palm_art_historical_semantics();
    reader_session_t session={0};
    assert(reader_session_open(&session,path)==ESP_OK && book_kind()==BOOK_KIND_MOBI && book_chapter_count()>1);
    const re_doc_t *doc=reader_session_document(&session);
    const unsigned reads=flat_source_reads;
    const uint32_t raw=re_doc_offset(doc,1);
    const EpdRect body={56,64,572,1060};
    html_text_t old={0};
    assert(book_chapter_load_flow(0,&old)==ESP_OK && old.image_count==(invalid?1u:2u) && !old.link_count);
    if (short_record) {
        const uint64_t asset=doc->ops->asset_key(doc->state,old.images[1]);
        assert(asset && (uint32_t)asset>(asset>>32)+8u && truncate(path,(uint32_t)asset-1u)==0);
    }
    if (invalid || bad || short_record) {
        html_text_t meta={0};struct book_slice_history *denied=NULL;
        const uint32_t generation=book_layout_generation();
        const size_t allocated=psram;
        assert(book_layout_prove_history(doc,0,&meta,&denied)==(short_record?ESP_FAIL:ESP_ERR_NOT_SUPPORTED));
        assert(!denied && !meta.images && !meta.slice_blocks && allocated==psram &&
            book_layout_generation()==generation && flat_source_reads==reads);
        if (short_record) {
            const reader_chapter_load_ops_t ops={.context=&session,.rect=body,.px=34,.load_slice=history_apply};
            const reader_chapter_request_t request={.source_offset=SIZE_MAX};
            const reader_load_result_t result=reader_controller_load_chapter(&session,&request,&ops);
            assert(result.state==READER_LOAD_READ_FAILED && result.error==ESP_FAIL && !session.slice_history &&
                book_layout_generation()==generation && flat_source_reads==reads);
        }
    } else {
        re_arena_t art={0};re_html_slice_t pick={0};uint32_t image=0;
        re_dom_image_t picture;
        assert(re_html_find_slice(doc,0,NULL,12,&art,&pick,&image)==ESP_OK && re_dom_source(pick.dom,image)==12 &&
            re_dom_image(pick.dom,image,&picture) && !strcmp(picture.src,old.images[0]));
        re_arena_reset(&art);
        unsigned probes=0;
        book_layout_set_images_visible(true);
        const reader_chapter_load_ops_t ops={.context=&session,.rect=body,.px=34,.load_slice=history_apply};
        extern size_t gallery_heap_reject_malloc_size[2];
        gallery_heap_reject_malloc_size[0]=raw;gallery_heap_reject_malloc_size[1]=raw+1;
        for (unsigned i=0;i<2;++i) {
            book_layout_set_image_dims(NULL,&probes);
            book_layout_set_native_image_source_dims(kindle_dimensions);
            size_t target=0;
            for (size_t k=0;k<old.count;++k) if ((fixture_style(&old,k).art-1)==(int)i) {target=old.slice_blocks[k].start;break;}
            assert((i==0)==(target==0));
            const reader_proportional_seek_t seek={.start=0,.end=(uint32_t)old.len,.target=(uint32_t)target};
            const reader_chapter_request_t request={.source_offset=SIZE_MAX,.seek=i?&seek:NULL};
            assert(reader_controller_load_chapter(&session,&request,&ops).state==READER_LOAD_READY &&
                session.slice_history && session.slice_meta.len && session.slice_meta.image_count==2 && flat_source_reads==reads);
            uint32_t local=UINT32_MAX;
            assert(book_layout_slice_local_offset((uint32_t)target,&local));
            const char *window=book_layout_slice_history_window(NULL,target,target+3);
            assert(window && !memcmp(window,"\xef\xbf\xbc",3));
            const size_t page=book_layout_page_for_offset(local);
            assert(page==session.position.page && book_layout_page_image_count(page)==1);
            const char *uri=book_layout_native_image_path(page,0);
            int w=0,h=0;
            assert(uri && !strcmp(uri,old.images[i]) && book_layout_page_image_at(page,0,NULL,NULL,&w,&h) &&
                w==(i?53:17) && h==(i?71:23));
            if (!i) {
                reader_session_close(&session);
                assert(reader_session_open(&session,path)==ESP_OK);
            }
        }
        assert(probes>=2);
        gallery_heap_reject_malloc_size[0]=gallery_heap_reject_malloc_size[1]=0;
        puts("PASS: raw Palm image numbers land on their own historical slots and geometry without a flat chapter");
    }
    html_text_free(&old);reader_session_close(&session);
    book_layout_set_native_image_source_dims(NULL);
    assert(!psram);
}

static void product_segmented_corrupt(const char *path) {
    reader_session_t session={0};
    assert(reader_session_open(&session,path)==ESP_OK && book_chapter_count()==3);
    const re_doc_t *doc=reader_session_document(&session);
    size_t page=SIZE_MAX;
    assert(reader_session_load_slice(&session,0,BOOK_LAYOUT_PROVE_FIRST,NULL,SIZE_MAX,NULL,
        (EpdRect){56,64,572,1060},34,&page)==ESP_OK && book_layout_page_ready(page));
    const uint32_t epoch=book_layout_generation();
    const char *active=session.content.utf8;
    const size_t resident=psram;
    static const char marker[]="en-MOGO-DIAGNOSTIC";
    FILE *f=fopen(path,"r+b"); assert(f);
    size_t equal=0;
    for (int c;(c=fgetc(f))!=EOF;) {
        equal=(unsigned char)c==(unsigned char)marker[equal]?equal+1u:(unsigned char)c==(unsigned char)marker[0];
        if (equal==sizeof(marker)-1) break;
    }
    assert(equal==sizeof(marker)-1 && fseek(f,-(long)equal,SEEK_CUR)==0);
    assert(fwrite("\xed\xa0\x80",1,3,f)==3 && !fclose(f));
    html_text_t shadow={0};struct book_slice_history *receipt=NULL;
    assert(book_layout_prove_history(doc,2,&shadow,&receipt)==ESP_ERR_INVALID_RESPONSE);
    const unsigned reads=flat_source_reads;
    const reader_chapter_load_ops_t ops={.context=&session,.rect={56,64,572,1060},.px=34,.load_slice=history_apply};
    const reader_chapter_request_t target={.chapter=2,.source_offset=SIZE_MAX};
    reader_load_result_t failed=reader_controller_load_chapter(&session,&target,&ops);
    assert(failed.state==READER_LOAD_READ_FAILED && failed.error==ESP_ERR_INVALID_RESPONSE && flat_source_reads==reads);
    assert(book_chapter_load_flow(2,&shadow)==ESP_ERR_INVALID_RESPONSE && !shadow.utf8);
    assert(!shadow.slice_blocks && !receipt && book_layout_generation()==epoch &&
        session.content.utf8==active && book_layout_page_ready(page) && psram==resident);
    reader_session_close(&session);assert(!psram);
    puts("PASS: an invalid scalar inside a replayed MOBI6 attribute rejects after indexing and leaves the active page intact");
}

static void product_streamed_heading(const char *path) {
    reader_session_t session={0};
    assert(reader_session_open(&session,path)==ESP_OK && book_chapter_count()==1 && book_navigation_count()==1);
    html_text_t legacy={0},meta={0};
    assert(book_chapter_load_flow(0,&legacy)==ESP_OK && (legacy.slice_blocks[0].end_flags&HTML_FLOW_HEADING) && html_span_level(&legacy.slice_blocks[0])==1);
    assert(!strncmp(legacy.utf8,"Plain paragraph promoted by TOC\n",32));
    struct book_slice_history *receipt=NULL;
    const re_doc_t *doc=reader_session_document(&session);
    assert(book_verify_prose(doc,0,NULL,SIZE_MAX,NULL,legacy.utf8,legacy.len,NULL,NULL,NULL)==ESP_OK);
    assert(book_source_verify_projection(doc,0,legacy.utf8,legacy.len,NULL,NULL)==ESP_ERR_NOT_SUPPORTED);
    const uint32_t generation=book_layout_generation();
    assert(book_layout_prove_history(reader_session_document(&session),0,&meta,&receipt)==ESP_ERR_NOT_SUPPORTED);
    assert(!receipt && !meta.slice_blocks && book_layout_generation()==generation);
    html_text_free(&legacy); reader_session_close(&session);
    assert(!psram);
    puts("PASS: a real Palm TOC heading rejects the proposed prose receipt without losing historical heading style");
}

// 对真实投影反复注入相同的历史空白，覆盖差异超限后的书源复验及漂移拒绝。
// Repeat historical whitespace edits on real projections to exercise over-budget rereads and drift rejection.
static bool vary_proof_spaces;
static unsigned proof_reads;
esp_err_t gallery_read_proof(size_t chapter,html_text_t *out);
esp_err_t book_chapter_load_slice_proof(size_t chapter,html_text_t *out) {
    ++proof_reads;
    esp_err_t err=gallery_read_proof(chapter,out);
    if (err==ESP_OK && vary_proof_spaces) {
        unsigned changed=0;
        for (char *part=out->utf8;(part=strstr(part,"international words"));part+=14)
            part[13]=++changed%2?'\t':'\n';
        assert(changed>2048);
    }
    return err;
}

static void product_compatible_slices(const char *path){
    reader_session_t session={0};
    assert(reader_session_open(&session,path)==ESP_OK && book_chapter_count()==1);
    assert(reader_controller_legacy_slice_candidate(0) && !reader_controller_requires_slices(0));
    const re_doc_t *doc=reader_session_document(&session);
    html_text_t old={0},slice={0};
    assert(book_chapter_load_flow(0,&old)==ESP_OK && old.len>512*1024 && !old.image_count && !old.link_count);
    const char *needle=strstr(old.utf8,"420: international");
    assert(needle);
    uint32_t legacy=(uint32_t)(needle-old.utf8),local,exact,index,count;
    const EpdRect body={56,64,572,1060};
    size_t page=SIZE_MAX;
    book_layout_set_vertical(false);
    assert(book_layout_build_slice(doc,0,RE_CHAPTER_FIRST,NULL,&old,legacy,body,34,&slice,&page)==ESP_OK);
    assert(book_layout_slice_info(&index,&count,NULL) && index>0 && index+1<count && page<book_layout_page_count());
    assert(book_layout_slice_local_offset(legacy,&local) && !strncmp(slice.utf8+local,"420: international",18));
    assert(book_layout_slice_legacy_offset(local,&exact) && exact==legacy);
    uint32_t from=local,to=local+18;
    assert(book_layout_slice_legacy_range(&from,&to) && from==legacy && to==legacy+18);
    assert(book_layout_slice_local_range(&from,&to,false) && from==local && to==local+18);
    re_xpointer_t point;
    assert(book_layout_native_position(local,0,&point));
    uint32_t generation=book_layout_generation();
    html_text_t next={0}; size_t target_page=SIZE_MAX;
    char last=old.utf8[old.len-1];old.utf8[old.len-1]='?';
    assert(book_layout_build_slice(doc,0,0,&point,&old,SIZE_MAX,body,40,&next,&target_page)==ESP_ERR_NOT_SUPPORTED);
    assert(!next.utf8 && target_page==SIZE_MAX && book_layout_generation()==generation && book_layout_slice_legacy_offset(local,&exact) && exact==legacy);
    old.utf8[old.len-1]=last;
    re_doc_ops_t bad_ops=*doc->ops;
    re_doc_t bad=*doc;
    compat_fixture_stream=bad_ops.stream;bad_ops.stream=bad_compat_crc;bad.ops=&bad_ops;
    assert(book_layout_build_slice(&bad,0,0,&point,&old,SIZE_MAX,body,40,&next,&target_page)==ESP_ERR_INVALID_CRC);
    assert(!next.utf8 && target_page==SIZE_MAX && book_layout_generation()==generation);
    arena_fault=arena_calls;
    assert(book_layout_build_slice(doc,0,0,&point,&old,SIZE_MAX,body,40,&next,&target_page)==ESP_ERR_NO_MEM);
    arena_fault=SIZE_MAX;
    assert(book_layout_generation()==generation && !next.utf8);
    book_layout_set_vertical(true);
    assert(book_layout_build_slice(doc,0,0,&point,&old,SIZE_MAX,body,40,&next,&target_page)==ESP_OK);
    html_text_free(&slice); slice=next; next=(html_text_t){0};
    size_t relocated=SIZE_MAX;
    assert(book_layout_native_resolve(&point,0,&relocated) && book_layout_slice_legacy_offset((uint32_t)relocated,&exact) && exact==legacy);
    assert(book_layout_build_slice(doc,0,RE_CHAPTER_FROM(index+1),NULL,&old,SIZE_MAX,body,36,&next,&target_page)==ESP_OK);
    assert(book_layout_slice_info(&exact,NULL,NULL) && exact==index+1 && !book_layout_slice_local_offset(legacy,&local));
    html_text_free(&slice); slice=next; next=(html_text_t){0};
    assert(book_layout_build_slice(doc,0,RE_CHAPTER_LAST,NULL,&old,old.len,body,36,&next,&target_page)==ESP_OK);
    assert(book_layout_slice_info(&exact,NULL,NULL) && exact+1==count && book_layout_slice_local_offset((uint32_t)old.len,&local) && local==next.len);
    book_layout_free(); html_text_free(&slice); html_text_free(&next);
    const size_t history_len=old.len;
    char *expected_bytes=malloc(history_len);
    assert(expected_bytes); memcpy(expected_bytes,old.utf8,history_len);
    assert(reader_controller_load_slice(&session,0,RE_CHAPTER_FIRST,NULL,legacy,&old,body,34,false)==ESP_OK);
    const struct book_slice_history *receipt=session.slice_history;
    assert(!old.utf8 && session.slice_meta.len && receipt && session.slice_meta.count && session.slice_meta.slice_blocks &&
        session.slice==index && session.sliced);
    assert(book_layout_slice_local_offset(legacy,&local) && book_layout_page_for_offset(local)==session.position.page);
    const html_text_t *active=reader_session_content(&session);
    char *text=active->utf8;
    generation=book_layout_generation();
    const unsigned reads=flat_source_reads;
    const html_text_t bounds={.len=session.slice_meta.len,.slice_blocks=session.slice_meta.slice_blocks,.count=session.slice_meta.count};
    assert(book_layout_build_slice_history(&bad,0,RE_CHAPTER_FROM(index+1),NULL,&bounds,SIZE_MAX,
        body,34,&next,&target_page,&session.slice_history)==ESP_ERR_INVALID_CRC);
    arena_fault=arena_calls;
    assert(reader_controller_load_slice(&session,0,RE_CHAPTER_FROM(index+1),NULL,SIZE_MAX,NULL,body,34,false)==ESP_ERR_NO_MEM);
    arena_fault=SIZE_MAX;
    assert(active->utf8==text && session.slice==index && session.slice_history==receipt && book_layout_generation()==generation);
    uint32_t seam,limit;
    assert(book_layout_slice_legacy_offset((uint32_t)active->len,&seam) && seam>32772u);
    assert(reader_controller_load_slice(&session,0,RE_CHAPTER_FROM(index+1),NULL,SIZE_MAX,NULL,body,34,false)==ESP_OK);
    assert(session.slice==index+1 && !session.position.page && session.slice_history==receipt && session.slice_meta.len);
    assert(book_layout_slice_legacy_offset((uint32_t)active->len,&limit) && limit<history_len);
    const uint32_t begin=seam-32772u, end=limit+1;
    const char *window=book_layout_slice_history_window(NULL,begin,end);
    assert(window && !memcmp(window,expected_bytes+begin,end-begin));
    assert(!book_layout_slice_history_window(NULL,begin-1,end) && !book_layout_slice_history_window(NULL,begin,end+1));
    book_layout_set_vertical(false);
    assert(reader_session_build_layout(&session,reader_session_content(&session),body,44));
    window=book_layout_slice_history_window(NULL,begin,end);
    assert(window && !memcmp(window,expected_bytes+begin,end-begin));
    assert(session.slice==index+1 && !session.position.page && session.slice_history==receipt && flat_source_reads==reads);
    reader_session_close(&session);
    assert(!book_layout_slice_legacy_offset(1,&exact) && !psram && !session.slice_history &&
        !book_layout_slice_history_window(NULL,begin,end));
    free(expected_bytes);

    assert(reader_session_open(&session,path)==ESP_OK && book_chapter_load_flow(0,&old)==ESP_OK);
    assert(!old.image_count && !old.link_count && !old.run_count);
    const char *different=strstr(old.utf8,"international words");
    assert(different);
    const size_t shift=(size_t)(different-old.utf8)+13;
    old.utf8=realloc(old.utf8,old.len+3); assert(old.utf8);
    memmove(old.utf8+shift+3,old.utf8+shift+1,old.len-shift);
    memcpy(old.utf8+shift,"\xe3\x80\x80",3);
    old.len+=2;
    char *tab=strstr(old.utf8+shift+3,"international words");
    assert(tab); tab[13]='\t';
    for (size_t i=0;i<old.count;++i) {
        html_slice_block_t *span=&old.slice_blocks[i];
        if (span->start>shift) span->start+=2;
        if (html_span_end(span)>shift) span->end_flags+=2;
    }
    for (size_t i=0;i<old.anchor_count;++i) if (old.anchors[i].offset>shift) old.anchors[i].offset+=2;
    expected_bytes=malloc(old.len+1); assert(expected_bytes); memcpy(expected_bytes,old.utf8,old.len+1);
    const uint32_t old_end=(uint32_t)old.len;
    assert(reader_controller_load_slice(&session,0,RE_CHAPTER_FIRST,NULL,0,&old,body,34,false)==ESP_OK);
    receipt=session.slice_history;
    assert(receipt && session.slice_meta.len && session.slice==0);
    assert(book_layout_slice_legacy_offset((uint32_t)reader_session_content(&session)->len,&limit));
    window=book_layout_slice_history_window(NULL,0,limit+1);
    assert(window && !memcmp(window,expected_bytes,limit+1));
    assert(reader_session_build_layout(&session,reader_session_content(&session),body,44));
    window=book_layout_slice_history_window(NULL,0,limit+1);
    assert(window && !memcmp(window,expected_bytes,limit+1));
    assert(reader_controller_load_slice(&session,0,RE_CHAPTER_LAST,NULL,old_end,NULL,body,34,false)==ESP_OK);
    window=book_layout_slice_history_window(NULL,old_end-128,old_end);
    assert(window && !memcmp(window,expected_bytes+old_end-128,128));
    assert(reader_controller_load_slice(&session,0,RE_CHAPTER_FIRST,NULL,0,NULL,body,34,false)==ESP_OK);
    window=book_layout_slice_history_window(NULL,0,limit+1);
    assert(window && !memcmp(window,expected_bytes,limit+1) && session.slice_history==receipt);
    const reader_chapter_load_ops_t ops={.context=&session,.rect=body,.px=34,.load_slice=history_apply};
    const unsigned before_jump=flat_source_reads;
    const reader_chapter_request_t authored={.source_offset=SIZE_MAX,.anchor="p420"};
    assert(reader_controller_load_chapter(&session,&authored,&ops).state==READER_LOAD_READY);
    assert(book_layout_slice_local_offset(legacy+2,&local) && session.position.page==book_layout_page_for_offset(local));
    const char *cjk=strstr(expected_bytes+legacy+2,"连读"); assert(cjk);
    const uint32_t offset=(uint32_t)(cjk-expected_bytes);
    const reader_proportional_seek_t ratio={.start=0,.end=old_end,.target=offset+1};
    const reader_chapter_request_t proportional={.source_offset=SIZE_MAX,.seek=&ratio};
    assert(reader_controller_load_chapter(&session,&proportional,&ops).state==READER_LOAD_READY);
    assert(book_layout_slice_local_offset(offset,&local) && session.position.page==book_layout_page_for_offset(local));
    assert(session.slice_history==receipt && session.slice_meta.len && flat_source_reads==before_jump);
    reader_session_close(&session); free(expected_bytes);
    assert(!psram);

    assert(reader_session_open(&session,path)==ESP_OK && book_chapter_load_flow(0,&old)==ESP_OK);
    unsigned changed=0;
    for (char *part=old.utf8;(part=strstr(part,"international words"));part+=14) {
        part[13]='\t'; ++changed;
    }
    assert(changed>2048);
    assert(reader_controller_load_slice(&session,0,RE_CHAPTER_FIRST,NULL,legacy,&old,body,34,false)==ESP_OK);
    assert(!old.utf8 && session.slice_history && reader_session_has_legacy_slice(&session));
    const unsigned dense_reads=proof_reads;
    assert(reader_controller_load_slice(&session,0,RE_CHAPTER_FIRST,NULL,0,NULL,body,34,false)==ESP_OK);
    window=book_layout_slice_history_window(NULL,0,shift+1);
    assert(window && window[shift]=='\t' && !book_layout_slice_history_window(NULL,0,history_len));
    assert(reader_session_reflow_slice(&session,body,44,0,&page) && proof_reads==dense_reads);
    reader_session_close(&session);
    assert(!psram);

    assert(reader_session_open(&session,path)==ESP_OK);
    vary_proof_spaces=true;
    assert(book_chapter_load_slice_proof(0,&old)==ESP_OK && old.len==history_len);
    expected_bytes=malloc(history_len); assert(expected_bytes); memcpy(expected_bytes,old.utf8,history_len);
    assert(reader_controller_load_slice(&session,0,RE_CHAPTER_FIRST,NULL,legacy,&old,body,34,false)==ESP_OK);
    receipt=session.slice_history;
    assert(receipt && !old.utf8 && session.slice==index && reader_session_replay_bytes(&session)==history_len);
    window=book_layout_slice_history_window(NULL,legacy,legacy+128);
    assert(window && !memcmp(window,expected_bytes+legacy,128) && !book_layout_slice_history_window(NULL,0,history_len));
    text=session.content.utf8; generation=book_layout_generation();
    const size_t kept_page=session.position.page;
    const unsigned before_reread=proof_reads;
    vary_proof_spaces=false;
    assert(reader_controller_load_slice(&session,0,RE_CHAPTER_FROM(index+1),NULL,SIZE_MAX,NULL,body,34,false)==ESP_ERR_INVALID_CRC);
    assert(!reader_session_reflow_slice(&session,body,44,0,&page));
    vary_proof_spaces=true;
    extern size_t gallery_heap_reject_malloc_size[2];
    gallery_heap_reject_malloc_size[0]=end-begin;
    assert(reader_controller_load_slice(&session,0,RE_CHAPTER_FROM(index+1),NULL,SIZE_MAX,NULL,body,34,false)==ESP_ERR_NO_MEM);
    gallery_heap_reject_malloc_size[0]=0;
    assert(book_layout_generation()==generation && session.slice==index && session.content.utf8==text &&
        session.position.page==kept_page && session.slice_history==receipt && book_layout_page_ready(kept_page) &&
        book_layout_slice_history_window(NULL,legacy,legacy+128)==window && !memcmp(window,expected_bytes+legacy,128));
    assert(reader_controller_load_slice(&session,0,RE_CHAPTER_FROM(index+1),NULL,SIZE_MAX,NULL,body,34,false)==ESP_OK);
    window=book_layout_slice_history_window(NULL,begin,end);
    assert(window && !memcmp(window,expected_bytes+begin,end-begin));
    assert(!book_layout_slice_history_window(NULL,begin-1,end) && !book_layout_slice_history_window(NULL,begin,end+1));
    assert(reader_session_reflow_slice(&session,body,44,0,&page));
    window=book_layout_slice_history_window(NULL,begin,end);
    assert(window && !memcmp(window,expected_bytes+begin,end-begin));
    assert(reader_controller_load_slice(&session,0,RE_CHAPTER_THROUGH(index),NULL,SIZE_MAX,NULL,body,34,true)==ESP_OK);
    assert(session.slice==index && session.slice_history==receipt && proof_reads==before_reread+6);
    vary_proof_spaces=false;
    free(expected_bytes);
    puts("PASS: dense space repeats replay without rereading; overflow revalidates a bounded window, rejects drift and rolls back OOM");
    reader_session_close(&session);
    assert(!psram);
    // 原始 EPUB/KF8 不改字节，注入一次录制失败，验证后续从原书恢复。
    // Fail capture once on unmodified EPUB/KF8 data, then recover the exact window from the original book.
    assert(reader_session_open(&session,path)==ESP_OK && book_chapter_load_slice_proof(0,&old)==ESP_OK);
    arena_fault=arena_calls;
    assert(reader_controller_load_slice(&session,0,RE_CHAPTER_FIRST,NULL,legacy,&old,body,34,false)==ESP_OK);
    arena_fault=SIZE_MAX;
    const unsigned before_recovery=proof_reads;
    assert(!old.utf8 && session.slice==index && session.slice_history);
    assert(reader_controller_load_slice(&session,0,RE_CHAPTER_FIRST,NULL,0,NULL,body,34,false)==ESP_OK);
    window=book_layout_slice_history_window(NULL,0,shift+1);
    assert(proof_reads==before_recovery+1 && window && window[shift]==' ' && !book_layout_slice_history_window(NULL,0,history_len));
    reader_session_close(&session);
    assert(!psram);
    puts("PASS: EPUB/AZW3 long slices release flat bytes; exact space deltas survive seams, EOF, reflow and rollback, with bounded fallback");

    assert(reader_session_open(&session,path)==ESP_OK);
    restore_product_slice_t compact={.session=&session,.body=body,.px=34,.require_compact=true};
    const reader_chapter_load_ops_t compact_ops={.context=&compact,.rect=body,.px=34,.load_slice=restore_product_apply};
    const unsigned reads_at_open=flat_source_reads;
    assert(reader_controller_load_chapter(&session,&authored,&compact_ops).state==READER_LOAD_READY);
    assert(compact.compact==1 && flat_source_reads==reads_at_open && reader_session_has_legacy_slice(&session));
    assert(book_layout_slice_local_offset(legacy,&local) && session.position.page==book_layout_page_for_offset(local));
    reader_session_close(&session);
    assert(!psram);
    puts("PASS: long authored opens obtain direct slice proof without legacy blocks or a flat layout read");
}

static void compatible_hidden_range(const char *path) {
    assert(book_open(path)==ESP_OK);
    const re_doc_t *doc=book_active_doc();
    html_text_t old={0},first={0},later={0};
    assert(book_chapter_load_flow(0,&old)==ESP_OK);
    const EpdRect rect={56,64,572,1060};
    size_t page;
    uint32_t first_index,later_index;
    book_layout_set_book_styles(true);
    assert(book_layout_build_slice(doc,0,RE_CHAPTER_FIRST,NULL,&old,SIZE_MAX,rect,34,&first,&page)==ESP_OK);
    assert(book_layout_slice_info(&first_index,NULL,NULL) && first_index==0);
    const char *marker=strstr(old.utf8,"420: international");
    assert(marker);
    assert(book_layout_build_slice(doc,0,0,NULL,&old,(size_t)(marker-old.utf8),rect,34,&later,&page)!=ESP_OK && !page);
    assert(!later.utf8 && book_layout_slice_info(&later_index,NULL,NULL) && later_index==first_index);
    re_xpointer_t target, untouched={.text_off_hint=124};
    assert(reader_controller_find_exact_target(doc,0,"missing",SIZE_MAX,&untouched)==ESP_ERR_NOT_FOUND && untouched.text_off_hint==124);
    assert(reader_controller_find_exact_target(doc,0,"p420",SIZE_MAX,&target)==ESP_OK);
    assert(book_layout_build_slice(doc,0,0,&target,&old,SIZE_MAX,rect,34,&later,&page)!=ESP_OK);
    assert(!later.utf8 && book_layout_slice_info(&later_index,NULL,NULL) && later_index==first_index);
    assert(reader_controller_find_exact_target(doc,0,"p839",SIZE_MAX,&target)==ESP_OK);
    assert(book_layout_build_slice(doc,0,0,&target,&old,SIZE_MAX,rect,34,&later,&page)==ESP_OK);
    assert(book_layout_slice_info(&later_index,NULL,NULL) && later_index>1 && strstr(later.utf8,"839: international"));
    book_layout_free(); html_text_free(&later);
    assert(book_layout_build_slice(doc,0,RE_CHAPTER_FROM(1),NULL,&old,SIZE_MAX,rect,34,&later,&page)==ESP_OK);
    assert(book_layout_slice_info(&later_index,NULL,NULL) && later_index>1 && strstr(later.utf8,"839: international"));
    book_layout_free(); html_text_free(&later); html_text_free(&first); html_text_free(&old);book_close(); assert(!psram);
    puts("PASS: an authored hidden range is skipped by a turn, never by an exact legacy landing");
}

typedef struct { reader_session_t *session; EpdRect rect; re_xpointer_t origin; } sliced_jump_fixture_t;
static bool compat_link_sliced(size_t fragment) { return fragment==0; }
static bool compat_link_probe(const re_xpointer_t *target,reader_landing_t *out) {
    size_t at;
    if (!book_layout_native_landing(target,target->fragment,&at)) return false;
    size_t page=book_layout_page_for_offset(at);
    if (page>=book_layout_page_count() || book_layout_page_is_hidden_image(page)) return false;
    *out=(reader_landing_t){.page=page,.offset=at};
    return true;
}
static bool compat_link_load(void *ctx,const re_xpointer_t *target,bool sliced) {
    sliced_jump_fixture_t *fixture=ctx;
    assert(sliced);
    return reader_controller_load_slice(fixture->session,0,RE_CHAPTER_FIRST,target,SIZE_MAX,NULL,fixture->rect,34,false)==ESP_OK;
}
static void compat_link_restore(void *ctx) {
    sliced_jump_fixture_t *fixture=ctx;
    assert(compat_link_load(ctx,&fixture->origin,true));
}

static void compatible_linked(const char *path) {
    reader_session_t session={0};
    assert(reader_session_open(&session,path)==ESP_OK && reader_controller_legacy_slice_candidate(0));
    const re_doc_t *doc=reader_session_document(&session);
    html_text_t old={0},current={0},candidate={0};
    assert(book_chapter_load_flow(0,&old)==ESP_OK && old.link_count==3 && !old.image_count);
    size_t expected=SIZE_MAX;
    assert(html_text_find_anchor(&old,"p700",4,&expected));
    const EpdRect r={56,64,572,1060};
    book_layout_set_vertical(false);
    size_t page=0;
    assert(book_layout_build_slice(doc,0,RE_CHAPTER_FIRST,NULL,&old,SIZE_MAX,r,34,&current,&page)==ESP_OK);
    uint32_t generation=book_layout_generation();
    char *late=old.strings+old.links[2].href;
    char byte=late[1]; late[1]='x';
    assert(book_layout_build_slice(doc,0,RE_CHAPTER_FIRST,NULL,&old,SIZE_MAX,r,34,&candidate,&page)==ESP_ERR_NOT_SUPPORTED);
    assert(!candidate.utf8 && book_layout_generation()==generation);
    late[1]=byte;
    --old.links[2].len;
    assert(book_layout_build_slice(doc,0,RE_CHAPTER_FIRST,NULL,&old,SIZE_MAX,r,34,&candidate,&page)==ESP_ERR_NOT_SUPPORTED);
    assert(!candidate.utf8 && book_layout_generation()==generation);
    ++old.links[2].len;
    book_layout_free(); html_text_free(&current);
    assert(reader_controller_load_slice(&session,0,RE_CHAPTER_FIRST,NULL,SIZE_MAX,&old,r,34,false)==ESP_OK);
    assert(!old.utf8 && session.slice_meta.link_count==3 && session.slice==0);
    const re_dom_t *dom=NULL;
    uint32_t hit[2]={0};
    for (int y=r.y;y<r.y+200 && (!hit[0] || !hit[1]);y+=2) for (int x=r.x;x<r.x+r.width;x+=2) {
        uint32_t found=book_layout_native_hit(0,x,y,&dom,NULL,NULL);
        if (!found) continue;
        int legacy=book_layout_link_at(0,x,y);
        assert(legacy==0 || legacy==1);
        hit[legacy]=found;
    }
    assert(dom && hit[0] && hit[1]);
    const reader_native_fonts_t fonts={.antialias=true};
    reader_footnote_ui_t note={0};
    re_xpointer_t jump;
    sliced_jump_fixture_t fixture={.session=&session,.rect=r};
    assert(book_layout_native_position(book_layout_page_start_offset(0),0,&fixture.origin));
    assert(reader_footnote_ui_open(&note,doc,dom,0,0,hit[1],book_layout_generation(),W,H,BOOK_READER_PX_DEFAULT,true,false,
        &fonts,NULL,&jump)==RE_LINK_NOTE && note.count && note.target.committed);
    reader_footnote_ui_close(&note);
    assert(reader_footnote_ui_open(&note,doc,dom,0,0,hit[0],book_layout_generation(),W,H,BOOK_READER_PX_DEFAULT,true,false,
        &fonts,NULL,&jump)==RE_LINK_JUMP);
    const html_link_t *links=session.slice_meta.links;
    reader_controller_t controller={0};
    const reader_jump_ops_t ops={&fixture,compat_link_sliced,compat_link_probe,compat_link_load,compat_link_restore};
    reader_landing_t landing;
    generation=book_layout_generation();
    arena_fault=arena_calls;
    assert(!reader_controller_jump(&controller,READER_JUMP_FOLLOW,0,1,&jump,&fixture.origin,&ops,&landing));
    arena_fault=SIZE_MAX;
    assert(!controller.links.count && session.slice==0 && book_layout_generation()==generation);
    assert(reader_controller_jump(&controller,READER_JUMP_FOLLOW,0,1,&jump,&fixture.origin,&ops,&landing));
    assert(controller.links.count==1 && session.slice>0 && landing.offset<=UINT32_MAX);
    uint32_t legacy;
    assert(book_layout_slice_legacy_offset((uint32_t)landing.offset,&legacy) && legacy==expected);
    assert(reader_controller_jump(&controller,READER_JUMP_RETURN,0,1,NULL,NULL,&ops,&landing));
    assert(!controller.links.count && !session.slice && !session.position.page && session.slice_meta.links==links);
    reader_session_close(&session);
    assert(!psram);
    puts("PASS: real EPUB/AZW3 cross-slice link and rich annotation, exact legacy target, return and mismatched-tail rollback");
}

// 仅借位置候选，不借整章旧块。/ Use only structured candidates, never borrow whole legacy chapters.
static reader_session_t *palm_jump_session;
static bool palm_jump_sliced(size_t fragment) {
    return (palm_jump_session->sliced && fragment==palm_jump_session->position.chapter) || reader_controller_requires_slices(fragment);
}
static bool palm_link_load(void *ctx,const re_xpointer_t *target,bool sliced) {
    sliced_jump_fixture_t *fixture=ctx;
    assert(sliced==palm_jump_sliced(target->fragment));
    const re_doc_t *doc=reader_session_document(fixture->session);
    const size_t next=(size_t)target->fragment+1;
    const uint32_t end=next<re_doc_count(doc)?re_doc_offset(doc,next):re_doc_total(doc);
    const size_t raw=end-re_doc_offset(doc,target->fragment);
    extern size_t gallery_heap_reject_malloc_size[2];
    gallery_heap_reject_malloc_size[0]=raw;gallery_heap_reject_malloc_size[1]=raw+1;
    bool ready;
    if (sliced) ready=reader_controller_load_slice(fixture->session,target->fragment,RE_CHAPTER_FIRST,
        target,SIZE_MAX,NULL,fixture->rect,34,false)==ESP_OK;
    else {
        const reader_chapter_load_ops_t ops={.context=fixture->session,.rect=fixture->rect,.px=34,.load_slice=history_apply};
        const reader_chapter_request_t req={.chapter=target->fragment,.saved=target,.source_offset=SIZE_MAX};
        ready=reader_controller_load_chapter(fixture->session,&req,&ops).state==READER_LOAD_READY;
    }
    gallery_heap_reject_malloc_size[0]=gallery_heap_reject_malloc_size[1]=0;
    return ready;
}
static void palm_link_restore(void *ctx) {
    sliced_jump_fixture_t *fixture=ctx;
    assert(palm_link_load(ctx,&fixture->origin,palm_jump_sliced(fixture->origin.fragment)));
}
static void product_streamed_palm_links(const char *path,bool reject,bool compact) {
    reader_session_t session={0};
    assert(reader_session_open(&session,path)==ESP_OK && book_chapter_count()==2);
    const re_doc_t *doc=reader_session_document(&session);
    html_text_t old[2]={{0}};
    for (uint16_t i=0;i<2;++i) {
        assert(book_chapter_load_flow(i,&old[i])==ESP_OK);
        assert(compact ? old[i].len<4096 : old[i].len>48u*1024u);
    }
    assert(old[0].link_count==3);
    const unsigned reads=flat_source_reads;
    if (reject) {
        html_text_t meta={0};struct book_slice_history *receipt=NULL;
        const uint32_t generation=book_layout_generation();
        assert(book_layout_prove_history(doc,0,&meta,&receipt)==ESP_ERR_NOT_SUPPORTED);
        assert(!meta.slice_blocks && !receipt && flat_source_reads==reads && book_layout_generation()==generation);
    } else {
        const EpdRect rect={56,64,572,1060};
        const reader_chapter_load_ops_t load={.context=&session,.rect=rect,.px=34,.load_slice=history_apply};
        const reader_chapter_request_t first={.source_offset=SIZE_MAX};
        const uint32_t raw=re_doc_offset(doc,1)-re_doc_offset(doc,0);
        extern size_t gallery_heap_reject_malloc_size[2];
        gallery_heap_reject_malloc_size[0]=raw;gallery_heap_reject_malloc_size[1]=raw+1;
        assert(reader_controller_load_chapter(&session,&first,&load).state==READER_LOAD_READY);
        gallery_heap_reject_malloc_size[0]=gallery_heap_reject_malloc_size[1]=0;
        assert(!session.slice && session.slice_history && session.slice_meta.len && session.slice_meta.slice_blocks &&
            session.slice_meta.link_count==3 && flat_source_reads==reads);
        uint32_t count;
        assert(book_layout_slice_info(NULL,&count,NULL) && (compact ? count==1 : count>1));
        const re_dom_t *dom=NULL;
        uint32_t hits[3]={0};
        for (int y=rect.y;y<rect.y+240 && (!hits[0]||!hits[1]||!hits[2]);y+=2) {
            for (int x=rect.x;x<rect.x+rect.width;x+=2) {
                const uint32_t node=book_layout_native_hit(0,x,y,&dom,NULL,NULL);
                if (!node) continue;
                const int hit=book_layout_link_at(0,x,y);
                assert(hit>=0 && hit<3 && (re_dom_node(dom,node)->flags&RE_NODE_PALM_POSITION));
                hits[hit]=node;
            }
        }
        re_xpointer_t targets[2];
        const reader_native_fonts_t fonts={.antialias=true};
        for (unsigned i=0;i<3;++i) {
            const html_link_t *a=&old[0].links[i],*b=&session.slice_meta.links[i];
            assert(hits[i] && a->offset==b->offset && a->len==b->len && a->href_len==b->href_len && b->palm_position &&
                !memcmp(old[0].strings+a->href,session.slice_meta.strings+b->href,b->href_len));
            re_note_marker_t marker={0};
            assert(reader_session_note_marker(&session,(int)i,&marker) && marker.label_bytes==a->len &&
                !memcmp(marker.label,old[0].utf8+a->offset,a->len));
            reader_footnote_ui_t note={0};re_xpointer_t position;
            const re_link_kind_t kind=reader_footnote_ui_open(&note,doc,dom,0,0,hits[i],book_layout_generation(),W,H,BOOK_READER_PX_DEFAULT,true,false,
                &fonts,NULL,&position);
            if (i<2) { assert(kind==RE_LINK_JUMP && position.fragment==i); targets[i]=position; }
            else assert(kind==RE_LINK_NOTE && note.count && note.landing.fragment==1 && session.position.chapter==0);
            reader_footnote_ui_close(&note);
        }
        sliced_jump_fixture_t fixture={.session=&session,.rect=rect};
        assert(book_layout_native_position(book_layout_page_start_offset(0),0,&fixture.origin));
        reader_controller_t controller={0};
        palm_jump_session=&session;
        const reader_jump_ops_t jump={&fixture,palm_jump_sliced,compat_link_probe,palm_link_load,palm_link_restore};
        reader_turn_origin_t saved={0};
        for (unsigned i=0;i<2;++i) {
            size_t expected;
            uint32_t landed;
            const char *id=i?"remote":"local";
            assert(html_text_find_anchor(&old[i],id,strlen(id),&expected));
            reader_landing_t page;
            assert(reader_controller_jump(&controller,READER_JUMP_FOLLOW,0,2,&targets[i],&fixture.origin,&jump,&page));
            assert(session.position.chapter==i && (compact ? !session.slice : session.slice!=0) && session.slice_meta.len &&
                book_layout_slice_legacy_offset((uint32_t)page.offset,&landed) && landed==expected);
            if (compact && !i) {
                saved=(reader_turn_origin_t){.position=session.position,.slice=0,.legacy=landed,.compatible=true,.has_legacy=true};
                assert(book_layout_native_position(page.offset,0,&saved.structured));
            }
            assert(reader_controller_jump(&controller,READER_JUMP_RETURN,i,2,NULL,NULL,&jump,&page));
            assert(!session.slice && !session.position.chapter && !controller.links.count && flat_source_reads==reads);
        }
        palm_jump_session=NULL;
        if (compact) {
            uint32_t local;
            reader_session_close(&session);
            assert(reader_session_open(&session,path)==ESP_OK);
            assert(reader_controller_restore_slice(&session,&saved,history_apply,&session)==ESP_OK);
            assert(book_layout_slice_local_offset(saved.legacy,&local) && session.position.page==book_layout_page_for_offset(local));
            assert(!session.slice && session.slice_history && session.slice_meta.len && flat_source_reads==reads);
            puts("PASS: compact single-slice MOBI6 uses the original filepos receipt without a flat body");
        } else {
            puts("PASS: MOBI6 original filepos preserves local/cross-cut jumps, numeric notes and exact historic offsets without flat chapter reads");

            // URI 相同的普通 href 不能冒充已经证明的 Palm 字节位置。/ An identical href cannot impersonate a proved Palm byte position.
            char replacement[21];
            const int written=snprintf(replacement,sizeof(replacement),"href=\"%.*s\"",(int)old[0].links[0].href_len,
                old[0].strings+old[0].links[0].href);
            assert(written>0 && (size_t)written<sizeof(replacement));
            memset(replacement+written,' ',sizeof(replacement)-1-(size_t)written);
            const char marker[]="filepos=\"";
            FILE *f=fopen(path,"r+b");assert(f);
            size_t equal=0;
            for (int c;(c=fgetc(f))!=EOF;) {
                equal=(unsigned char)c==(unsigned char)marker[equal]?equal+1u:(unsigned char)c==(unsigned char)marker[0];
                if (equal==sizeof(marker)-1) break;
            }
            assert(equal==sizeof(marker)-1 && fseek(f,-(long)equal,SEEK_CUR)==0);
            assert(fwrite(replacement,1,sizeof(replacement)-1,f)==sizeof(replacement)-1 && !fclose(f));
            const uint32_t generation=book_layout_generation();
            struct book_slice_history *history=session.slice_history;
            const size_t old_page=session.position.page;
            size_t page=SIZE_MAX;
            assert(reader_session_load_slice(&session,0,RE_CHAPTER_FIRST,NULL,SIZE_MAX,NULL,rect,34,&page)==ESP_ERR_NOT_SUPPORTED);
            assert(book_layout_generation()==generation && session.slice_history==history && session.position.page==old_page &&
                book_layout_page_ready(old_page) && flat_source_reads==reads);
            puts("PASS: an identical literal href cannot replace a proved Palm filepos on warm replay");
        }
    }
    for (unsigned i=0;i<2;++i) html_text_free(&old[i]);
    reader_session_close(&session);assert(!psram);
}

static void product_streamed_links(const char *path,bool reject,bool art) {
    const EpdRect rect={56,64,572,1060};
    reader_session_t session={0};
    assert(reader_session_open(&session,path)==ESP_OK && reader_controller_legacy_slice_candidate(0));
    const re_doc_t *doc=reader_session_document(&session);
    const unsigned reads=flat_source_reads;
    html_text_t old={0};
    assert(book_chapter_load_flow(0,&old)==ESP_OK && old.link_count==(art?4u:3u) && old.image_count==(art?2u:0u));
    if (reject) {
        html_text_t meta={0}; struct book_slice_history *receipt=NULL;
        const size_t resident=psram;
        assert(book_layout_prove_history(doc,0,&meta,&receipt)==ESP_ERR_NOT_SUPPORTED);
        assert(!receipt && !meta.links && !meta.strings && !meta.images && psram==resident);
        html_text_free(&old); reader_session_close(&session);
        assert(!psram);
        return;
    }
    unsigned probes=0;
    if (art) {
        book_layout_set_images_visible(true);
        book_layout_set_image_dims(NULL,&probes);
        book_layout_set_native_image_source_dims(kindle_dimensions);
    }
    const reader_chapter_load_ops_t load={.context=&session,.rect=rect,.px=34,.load_slice=history_apply};
    const reader_chapter_request_t first={.source_offset=SIZE_MAX};
    const uint32_t raw=re_doc_total(doc);
    extern size_t gallery_heap_reject_malloc_size[2];
    gallery_heap_reject_malloc_size[0]=raw; gallery_heap_reject_malloc_size[1]=raw+1;
    assert(reader_controller_load_chapter(&session,&first,&load).state==READER_LOAD_READY);
    assert(!session.slice && session.slice_history && session.slice_meta.len && session.slice_meta.slice_blocks &&
        session.slice_meta.link_count==old.link_count && flat_source_reads==reads);
    for (size_t i=0;i<old.link_count;++i) {
        const html_link_t *a=&old.links[i],*b=&session.slice_meta.links[i];
        assert(a->offset==b->offset && a->len==b->len && a->href_len==b->href_len &&
            !memcmp(old.strings+a->href,session.slice_meta.strings+b->href,b->href_len));
    }
    if (art) {
        assert(session.slice_meta.image_count==2 && !strcmp(session.slice_meta.images[0],old.images[0]) &&
            !strcmp(session.slice_meta.images[1],old.images[1]));
        int slots=0,w=0,h=0;
        for (size_t p=0;p<book_layout_page_count();++p) {
            slots+=book_layout_page_image_count(p);
            if (book_layout_page_image_count(p)) {
                assert(book_layout_page_image_at(p,0,NULL,NULL,&w,&h));
                assert(!strcmp(book_layout_native_image_path(p,0),old.images[0]));
            }
        }
        assert(probes && slots==1 && w==23 && h==29);
    }
    const re_dom_t *dom=NULL;
    uint32_t hits[2]={0};
    for (int y=rect.y;y<rect.y+200 && (!hits[0] || !hits[1]);y+=2) {
        for (int x=rect.x;x<rect.x+rect.width;x+=2) {
            const uint32_t found=book_layout_native_hit(0,x,y,&dom,NULL,NULL);
            if (!found) continue;
            const int index=book_layout_link_at(0,x,y);
            assert(index>=0 && index<2);
            hits[index]=found;
        }
    }
    assert(dom && hits[0] && hits[1] && hits[0]!=hits[1]);
    const reader_native_fonts_t fonts={.antialias=true};
    re_xpointer_t targets[2];
    for (unsigned i=0;i<2;++i) {
        re_note_marker_t marker={0};
        assert(reader_session_note_marker(&session,(int)i,&marker));
        assert(marker.label_bytes==old.links[i].len &&
            !memcmp(marker.label,old.utf8+old.links[i].offset,marker.label_bytes));
        reader_footnote_ui_t note={0};
        assert(reader_footnote_ui_open(&note,doc,dom,0,0,hits[i],book_layout_generation(),W,H,BOOK_READER_PX_DEFAULT,true,false,
            &fonts,NULL,&targets[i])==RE_LINK_JUMP);
        reader_footnote_ui_close(&note);
    }
    sliced_jump_fixture_t fixture={.session=&session,.rect=rect};
    assert(book_layout_native_position(book_layout_page_start_offset(0),0,&fixture.origin));
    reader_controller_t controller={0};
    const reader_jump_ops_t jump={&fixture,compat_link_sliced,compat_link_probe,compat_link_load,compat_link_restore};
    const struct book_slice_history *receipt=session.slice_history;
    const char *ids[]={"p700","p500"};
    for (unsigned i=0;i<2;++i) {
        size_t expected=SIZE_MAX;
        uint32_t landed=UINT32_MAX;
        reader_landing_t landing;
        assert(html_text_find_anchor(&old,ids[i],4,&expected));
        assert(reader_controller_jump(&controller,READER_JUMP_FOLLOW,0,1,&targets[i],&fixture.origin,&jump,&landing));
        assert(session.slice && book_layout_slice_legacy_offset((uint32_t)landing.offset,&landed) && landed==expected);
        assert(reader_controller_jump(&controller,READER_JUMP_RETURN,0,1,NULL,NULL,&jump,&landing));
        assert(!session.slice && !controller.links.count && session.slice_history==receipt && flat_source_reads==reads);
    }
    if (art) {
        const reader_chapter_request_t last={.source_offset=SIZE_MAX,.last=true};
        assert(reader_controller_load_chapter(&session,&last,&load).state==READER_LOAD_READY && session.slice &&
            book_layout_page_ready(session.position.page) && flat_source_reads==reads);
        size_t image_page=SIZE_MAX;
        int slots=0,w=0,h=0;
        for (size_t p=0;p<book_layout_page_count();++p) {
            slots+=book_layout_page_image_count(p);
            if (book_layout_page_image_count(p)) {
                image_page=p;
                assert(book_layout_page_image_at(p,0,NULL,NULL,&w,&h));
                assert(!strcmp(book_layout_native_image_path(p,0),old.images[1]));
            }
        }
        assert(slots==1 && w==41 && h==53 && image_page!=SIZE_MAX);
        uint32_t hit=0;
        for (int y=rect.y;y<rect.y+rect.height && !hit;y+=4) for (int x=rect.x;x<rect.x+rect.width && !hit;x+=4) {
            const uint32_t node=book_layout_native_hit(image_page,x,y,&dom,NULL,NULL);
            if (node && book_layout_link_at(image_page,x,y)==2) hit=node;
        }
        assert(dom && hit);
        re_note_marker_t marker={0};
        assert(reader_session_note_marker(&session,2,&marker) && marker.label_bytes==old.links[2].len &&
            !memcmp(marker.label,old.utf8+old.links[2].offset,marker.label_bytes));
        reader_footnote_ui_t note={0};
        re_xpointer_t map_link;
        assert(reader_footnote_ui_open(&note,doc,dom,0,0,hit,book_layout_generation(),W,H,BOOK_READER_PX_DEFAULT,true,false,
            &fonts,NULL,&map_link)==RE_LINK_JUMP);
        reader_footnote_ui_close(&note);
        assert(compat_link_load(&fixture,&map_link,true) && !session.slice && flat_source_reads==reads);
    }
    re_doc_t bad=*doc;
    re_doc_ops_t ops=*doc->ops;
    compat_fixture_stream=ops.stream; ops.stream=bad_compat_crc; bad.ops=&ops;
    html_text_t discarded={0}; struct book_slice_history *rejected=NULL;
    const uint32_t generation=book_layout_generation();
    const size_t resident=psram;
    assert(book_layout_prove_history(&bad,0,&discarded,&rejected)==ESP_ERR_INVALID_CRC);
    assert(!rejected && !discarded.links && !discarded.images && psram==resident && book_layout_generation()==generation);
    gallery_heap_reject_malloc_size[0]=gallery_heap_reject_malloc_size[1]=0;
    html_text_free(&old); reader_session_close(&session);
    book_layout_set_native_image_source_dims(NULL);
    assert(!psram);
    puts(art?"PASS: streamed EPUB rasters and links preserve both image slots and byte ranges without a flat chapter":
        "PASS: cold EPUB links keep distinct destinations and exact legacy marker ranges without reading a flat chapter");
}

static void product_streamed_notes(const char *path,bool reject) {
    const EpdRect rect={56,64,572,1060};
    reader_session_t session={0};
    assert(reader_session_open(&session,path)==ESP_OK && reader_controller_legacy_slice_candidate(0));
    const re_doc_t *doc=reader_session_document(&session);
    const unsigned reads=flat_source_reads;
    html_text_t old={0};
    assert(book_chapter_load_flow(0,&old)==ESP_OK && old.link_count==2 && !old.image_count);
    assert(old.links[0].image_noteref==reject && !old.links[1].image_noteref);
    if (reject) {
        html_text_t meta={0}; struct book_slice_history *receipt=NULL;
        const size_t resident=psram;
        assert(book_layout_prove_history(doc,0,&meta,&receipt)==ESP_ERR_NOT_SUPPORTED);
        assert(!receipt && !meta.links && !meta.images && psram==resident);
    } else {
        const reader_chapter_load_ops_t load={.context=&session,.rect=rect,.px=34,.load_slice=history_apply};
        const reader_chapter_request_t first={.source_offset=SIZE_MAX};
        const uint32_t raw=re_doc_total(doc);
        extern size_t gallery_heap_reject_malloc_size[2];
        gallery_heap_reject_malloc_size[0]=raw; gallery_heap_reject_malloc_size[1]=raw+1;
        assert(reader_controller_load_chapter(&session,&first,&load).state==READER_LOAD_READY);
        assert(session.slice_history && session.slice_meta.len && session.slice_meta.slice_blocks &&
            session.slice_meta.link_count==2 && flat_source_reads==reads);
        const re_dom_t *dom=NULL;
        uint32_t hits[2]={0};
        for (int y=rect.y;y<rect.y+100 && (!hits[0] || !hits[1]);y+=2) {
            for (int x=rect.x;x<rect.x+rect.width;x+=2) {
                const uint32_t hit=book_layout_native_hit(0,x,y,&dom,NULL,NULL);
                if (!hit) continue;
                const int link=book_layout_link_at(0,x,y);
                assert(link>=0 && link<2);
                hits[link]=hit;
            }
        }
        assert(dom && hits[0] && hits[1] && hits[0]!=hits[1]);
        const uint32_t generation=book_layout_generation();
        const reader_native_fonts_t fonts={.antialias=true};
        for (unsigned i=0;i<2;++i) {
            re_note_marker_t marker={0};
            const html_link_t *before=&old.links[i],*after=&session.slice_meta.links[i];
            assert(before->offset==after->offset && before->len==after->len);
            assert(reader_session_note_marker(&session,(int)i,&marker) && !marker.icon && marker.label_bytes==before->len &&
                !memcmp(marker.label,old.utf8+before->offset,marker.label_bytes) && marker.href_bytes==before->href_len &&
                !memcmp(marker.href,old.strings+before->href,marker.href_bytes));
            reader_footnote_ui_t note={0};
            re_xpointer_t landing={0};
            assert(reader_footnote_ui_open(&note,doc,dom,0,0,hits[i],generation,W,H,BOOK_READER_PX_DEFAULT,true,false,&fonts,NULL,&landing)==RE_LINK_NOTE);
            assert(reader_footnote_ui_active(&note,generation) && !note.allow_jump && !strcmp(note.resource_path,"notes.xhtml"));
            memset(frames[i],0xff,FRAME); reader_footnote_ui_paint(&note,frames[i]);
            reader_footnote_ui_close(&note);
        }
        assert(memcmp(frames[0],frames[1],FRAME) && book_layout_generation()==generation && flat_source_reads==reads);
        reader_session_close(&session);
        assert(reader_session_open(&session,path)==ESP_OK && !session.slice_history);
        const uint32_t target=(uint32_t)old.slice_blocks[old.count*3/4].start;
        const reader_proportional_seek_t seek={.start=0,.end=(uint32_t)old.len,.target=target};
        const reader_chapter_request_t progress={.source_offset=SIZE_MAX,.seek=&seek};
        uint32_t local=UINT32_MAX;
        assert(reader_controller_load_chapter(&session,&progress,&load).state==READER_LOAD_READY && session.slice_history &&
            session.slice && session.slice_meta.len && flat_source_reads==reads);
        assert(book_layout_slice_local_offset(target,&local) && session.position.page==book_layout_page_for_offset(local));
        gallery_heap_reject_malloc_size[0]=gallery_heap_reject_malloc_size[1]=0;
        puts("PASS: cold EPUB text noterefs open distinct sidecar notes without loading a flat chapter");
    }
    html_text_free(&old); reader_session_close(&session);
    assert(!psram);
}

static unsigned sliced_art_borrows;
static const uint8_t *sliced_art_pixels(size_t page,unsigned slot,uint16_t *w,uint16_t *h) {
    (void)page; (void)slot;
    static uint8_t prepared_art[18];
    memset(prepared_art,0x55,sizeof(prepared_art));
    ++sliced_art_borrows; *w=*h=6;
    return prepared_art;
}
static void compatible_art(const char *path) {
    reader_session_t session={0};
    assert(reader_session_open(&session,path)==ESP_OK && reader_controller_legacy_slice_candidate(0));
    const re_doc_t *doc=reader_session_document(&session);
    html_text_t old={0},first={0},other={0};
    assert(book_chapter_load_flow(0,&old)==ESP_OK && old.image_count==3 && old.link_count==4);
    const EpdRect r={56,64,572,1060};
    uint32_t place[3];
    html_slice_block_t *art_blocks[3]={0};
    for (size_t i=0;i<old.count;++i) if ((fixture_style(&old,i).art-1)>=0) {
        const int k=(fixture_style(&old,i).art-1);
        assert(k<3); place[k]=(uint32_t)old.slice_blocks[i].start; art_blocks[k]=&old.slice_blocks[i];
    }
    assert(art_blocks[0] && art_blocks[1] && art_blocks[2] && !place[0]);
    size_t dest=SIZE_MAX;
    assert(html_text_find_anchor(&old,"p0",2,&dest));
    const int raster_link=2;
    assert(old.links[raster_link].offset+1==place[1] && old.links[raster_link].len==4 &&
        old.utf8[place[1]-1]=='\n' && !old.links[raster_link].image_noteref);
    assert(old.links[raster_link].href_len==3 && !memcmp(old.strings+old.links[raster_link].href,"#p0",3));
    unsigned probes=0;
    book_layout_set_images_visible(true);
    book_layout_set_vertical(false);
    book_layout_set_image_dims(NULL,&probes);
    book_layout_set_native_image_source_dims(kindle_dimensions);
    book_layout_set_native_image_pixels(sliced_art_pixels);
    size_t page=SIZE_MAX;
    assert(book_layout_build_slice(doc,0,RE_CHAPTER_FIRST,NULL,&old,0,r,34,&first,&page)==ESP_OK);
    assert(!page && book_layout_native_images(0) && probes);
    uint32_t off=UINT32_MAX;
    re_xpointer_t art;
    assert(book_layout_slice_legacy_offset((uint32_t)book_layout_page_start_offset(0),&off) && off==place[0]);
    assert(book_layout_native_position(0,0,&art) && art.flags==RE_XP_ELEMENT);
    memset(frames[0],0xff,FRAME); sliced_art_borrows=0;
    book_layout_draw_page(frames[0],0,r,34);
    assert(sliced_art_borrows>0);
    const uint32_t generation=book_layout_generation();
    re_doc_ops_t bad_ops=*doc->ops;
    re_doc_t bad=*doc;
    compat_fixture_stream=bad_ops.stream; bad_ops.stream=bad_compat_crc; bad.ops=&bad_ops;
    page=SIZE_MAX;
    assert(book_layout_build_slice(&bad,0,RE_CHAPTER_FIRST,NULL,&old,SIZE_MAX,r,34,&other,&page)==ESP_ERR_INVALID_CRC);
    assert(!other.utf8 && page==SIZE_MAX && book_layout_generation()==generation);
    char *late=old.images[2]; old.images[2]=old.images[1];
    page=SIZE_MAX;
    assert(book_layout_build_slice(doc,0,RE_CHAPTER_FIRST,NULL,&old,SIZE_MAX,r,34,&other,&page)==ESP_ERR_NOT_SUPPORTED);
    assert(!other.utf8 && page==SIZE_MAX && book_layout_generation()==generation);
    old.images[2]=late;
    char *href=old.strings+old.links[raster_link].href;
    href[2]='1';
    assert(book_layout_build_slice(doc,0,RE_CHAPTER_FIRST,NULL,&old,SIZE_MAX,r,34,&other,&page)==ESP_ERR_NOT_SUPPORTED);
    assert(!other.utf8 && page==SIZE_MAX && book_layout_generation()==generation);
    href[2]='0';
    size_t linked_offset=old.links[raster_link].offset;
    old.links[raster_link].offset=SIZE_MAX;
    assert(book_layout_build_slice(doc,0,RE_CHAPTER_FIRST,NULL,&old,SIZE_MAX,r,34,&other,&page)==ESP_ERR_NOT_SUPPORTED);
    old.links[raster_link].offset=linked_offset;
    assert(!other.utf8 && page==SIZE_MAX && book_layout_generation()==generation);
    ++art_blocks[2]->start;
    assert(book_layout_build_slice(doc,0,RE_CHAPTER_FIRST,NULL,&old,SIZE_MAX,r,34,&other,&page)==ESP_ERR_NOT_SUPPORTED);
    --art_blocks[2]->start;
    assert(!other.utf8 && book_layout_generation()==generation);
    book_layout_free(); html_text_free(&first);
    assert(reader_controller_load_slice(&session,0,RE_CHAPTER_FIRST,NULL,place[1],&old,r,34,false)==ESP_OK);
    const html_text_t *active=reader_session_content(&session);
    assert(!old.utf8 && active && session.slice>0 && session.slice_meta.image_count==3 &&
        session.slice_meta.slice_blocks && session.slice_history);
    uint32_t local,old_place;
    assert(book_layout_slice_local_offset(place[1],&local) && book_layout_slice_legacy_offset(local,&old_place) && old_place==place[1]);
    assert(!book_layout_slice_local_offset(place[1]+1,&local));
    assert(book_layout_native_position(local,0,&art) && art.flags==RE_XP_ELEMENT);
    uint32_t middle=session.slice;
    const size_t middle_pages=book_layout_page_count();
    assert(middle_pages>1);
    assert(reader_controller_load_slice(&session,0,RE_CHAPTER_LAST,NULL,place[2],NULL,r,34,false)==ESP_OK);
    assert(session.slice>middle && book_layout_slice_local_offset(place[2],&local));
    assert(book_layout_slice_legacy_offset(local,&old_place) && old_place==place[2]);
    assert(book_layout_native_images(session.position.page));
    assert(reader_session_content(&session)->len==3 && !strcmp(reader_session_content(&session)->utf8,"\xef\xbf\xbc"));
    size_t rebound;
    // 拒绝两张旧表也能按原结构返回图页。/ Follow the original art anchor with both former tables denied.
    extern size_t gallery_heap_reject_malloc_size[2];
    gallery_heap_reject_malloc_size[0]=middle_pages*sizeof(size_t);
    gallery_heap_reject_malloc_size[1]=(middle_pages+1)*sizeof(uint32_t);
    assert(reader_controller_load_slice(&session,0,RE_CHAPTER_FIRST,&art,SIZE_MAX,NULL,r,34,false)==ESP_OK);
    gallery_heap_reject_malloc_size[0]=gallery_heap_reject_malloc_size[1]=0;
    assert(book_layout_page_count()==middle_pages);
    assert(session.slice==middle && book_layout_native_landing(&art,0,&rebound) && rebound<=UINT32_MAX);
    assert(book_layout_slice_legacy_offset((uint32_t)rebound,&old_place) && old_place==place[1]);
    book_layout_set_vertical(true);
    assert(reader_controller_load_slice(&session,0,RE_CHAPTER_FIRST,&art,SIZE_MAX,NULL,r,34,false)==ESP_OK);
    assert(book_layout_native_landing(&art,0,&rebound) &&
        book_layout_slice_legacy_offset((uint32_t)rebound,&old_place) && old_place==place[1]);
    // 两种排版都必须从像素热区取得真实图链，而非下一行文字的索引。
    // In either orientation, resolve the bitmap's actual hit, not a nearby text label.
    for (unsigned v=0;v<2;++v) {
        book_layout_set_vertical(v!=0);
        assert(reader_controller_load_slice(&session,0,RE_CHAPTER_FIRST,&art,SIZE_MAX,NULL,r,34,false)==ESP_OK);
        size_t current=session.position.page;
        uint32_t hit=0;
        const re_dom_t *dom=NULL;
        for (int y=r.y;y<r.y+r.height && !hit;y+=4) for (int x=r.x;x<r.x+r.width && !hit;x+=4) {
            const uint32_t candidate=book_layout_native_hit(current,x,y,&dom,NULL,NULL);
            if (candidate && book_layout_link_at(current,x,y)==raster_link) hit=candidate;
        }
        assert(hit && dom);
        const reader_native_fonts_t fonts={.antialias=true};
        reader_footnote_ui_t sheet={0};
        re_xpointer_t jump;
        assert(reader_footnote_ui_open(&sheet,doc,dom,0,0,hit,book_layout_generation(),W,H,BOOK_READER_PX_DEFAULT,true,false,
            &fonts,NULL,&jump)==RE_LINK_JUMP);
        reader_footnote_ui_close(&sheet);
        assert(reader_controller_load_slice(&session,0,RE_CHAPTER_FIRST,&jump,SIZE_MAX,NULL,r,34,false)==ESP_OK && session.slice==0);
        size_t local_jump=SIZE_MAX;
        uint32_t old_dest;
        assert(book_layout_native_landing(&jump,0,&local_jump) && local_jump<=UINT32_MAX &&
            book_layout_slice_legacy_offset((uint32_t)local_jump,&old_dest) && old_dest==dest);
    }
    assert(reader_controller_load_slice(&session,0,RE_CHAPTER_FIRST,&art,SIZE_MAX,NULL,r,34,false)==ESP_OK);
    const uint32_t before_hide=book_layout_generation();
    book_layout_set_images_visible(false);
    assert(reader_controller_load_slice(&session,0,RE_CHAPTER_FIRST,&art,SIZE_MAX,NULL,r,34,false)!=ESP_OK);
    assert(session.slice==middle && book_layout_generation()==before_hide);
    assert(!book_layout_native_landing(&art,0,&rebound));
    book_layout_set_vertical(false);
    book_layout_set_images_visible(true);
    reader_session_close(&session);
    book_layout_set_image_dims(NULL,NULL); book_layout_set_native_image_source_dims(NULL); book_layout_set_native_image_pixels(NULL);
    assert(!psram);
    puts("PASS: real EPUB/KF8 long-slice rasters and verified image links: exact cross-slice targets, old byte anchors and rollback");
}

enum { PRESSURE_ART_COUNT=22, PRESSURE_ART_MISSING=18 };
typedef struct { unsigned total; unsigned hits[PRESSURE_ART_COUNT]; } many_art_probe_t;
static bool many_art_dims(void *ctx,int image,int *w,int *h) {
    many_art_probe_t *probe=ctx;
    assert(image>=0 && image<PRESSURE_ART_COUNT);
    ++probe->total; ++probe->hits[image];
    if (image==PRESSURE_ART_MISSING) return false;
    unsigned width,height;
    if (book_chapter_image_dimensions(0,"art.png",&width,&height)!=ESP_OK) return false;
    *w=(int)width; *h=(int)height;
    return true;
}
static void many_art_pages(size_t *art,bool compare) {
    size_t seen=0;
    for (size_t page=0;page<book_layout_page_count();++page) {
        const int slots=book_layout_page_image_count(page);
        assert(!book_layout_page_image_at(page,slots,NULL,NULL,NULL,NULL));
        assert(!book_layout_page_image_at(page,-1,NULL,NULL,NULL,NULL));
        for (int slot=0;slot<slots;++slot) {
            int image,y,w,h;
            assert(seen<PRESSURE_ART_COUNT && book_layout_page_image_at(page,slot,&image,&y,&w,&h));
            assert(image==(int)seen && image!=PRESSURE_ART_MISSING && y>=0 && w==73 && h==48);
            if (compare) assert(art[seen]==page);
            else art[seen]=page;
            ++seen;
        }
        if (!slots && book_layout_page_image(page)==PRESSURE_ART_MISSING) {
            assert(seen==PRESSURE_ART_MISSING && !book_layout_native_images(page));
            if (compare) assert(art[seen]==page);
            else art[seen]=page;
            ++seen;
        }
    }
    assert(seen==PRESSURE_ART_COUNT);
    assert(!book_layout_page_image_count(book_layout_page_count()));
    assert(!book_layout_page_image_at(book_layout_page_count(),0,NULL,NULL,NULL,NULL));
}
static void product_many_art_pressure(const char *path) {
    const EpdRect rect={56,64,572,1060};
    const int px=36;
    extern size_t gallery_heap_reject_malloc_size[2];
    reader_session_t session={0};
    html_text_t text={0};
    assert(reader_session_open(&session,path)==ESP_OK && book_chapter_load_flow(0,&text)==ESP_OK);
    assert(text.image_count==PRESSURE_ART_COUNT && text.link_count==512);
    book_layout_set_book_styles(true);
    book_layout_set_images_visible(true);
    book_layout_set_native_image_pixels(pressure_image_pixels);
    memset(portrait,0x55,sizeof(portrait));
    for (unsigned v=0;v<2;++v) {
        book_layout_set_vertical(v!=0);
        many_art_probe_t probe={0};
        book_layout_set_image_dims(many_art_dims,&probe);
        arena_peak=0;
        assert(reader_session_build_layout_at(&session,&text,0,rect,px) && book_layout_uses_native(0));
        const size_t pages=book_layout_page_count(),full_peak=arena_peak,full_resident=psram;
        assert(pages>60 && book_layout_page_ready(pages-1));
        size_t art[PRESSURE_ART_COUNT]; many_art_pages(art,false);
        const size_t target=art[PRESSURE_ART_COUNT-1u];
        assert(target>art[PRESSURE_ART_MISSING] && target<pages-1 && book_layout_native_images(target));
        re_xpointer_t synthetic;
        assert(!book_layout_native_position(book_layout_page_start_offset(target),0,&synthetic));
        size_t *starts=malloc(pages*sizeof(*starts)); assert(starts);
        for (size_t i=0;i<pages;++i) starts[i]=book_layout_page_start_offset(i);
        memset(frames[1],0xff,FRAME);book_layout_draw_page(frames[1],target,rect,px);
        assert(memchr(frames[1],0x55,FRAME));
        reader_session_release_layout(&session); assert(!psram);
        const size_t cap=(v?480u:2048u)*1024u;
        assert(full_peak>cap);
        arena_limit=cap; arena_peak=0; probe=(many_art_probe_t){0};
        book_layout_set_image_dims(many_art_dims,&probe);
        // 拒绝旧页首表和逐页图索引；不限制原生索引和图元记录。
        // Deny both former dense tables, not the native index chunks or sparse art records.
        gallery_heap_reject_malloc_size[0]=pages*sizeof(size_t);
        gallery_heap_reject_malloc_size[1]=(pages+1)*sizeof(uint32_t);
        const bool built=reader_session_build_layout_at(&session,&text,0,rect,px);
        gallery_heap_reject_malloc_size[0]=gallery_heap_reject_malloc_size[1]=0;
        printf("many-art %s: full peak=%zu B, cap=%zu B, result=%s, peak=%zu B, resident=%zu -> %zu B, target ready=%d\n",
               v?"vertical":"horizontal",full_peak,cap,!built?"error":book_layout_uses_native(target)?"native":"legacy",
               arena_peak,full_resident,psram,(int)book_layout_page_ready(target));
        fflush(stdout);
        assert(built && book_layout_uses_native(target) && !book_layout_page_ready(target));
        assert(book_layout_page_count()==pages && full_resident>psram);
        for (size_t i=0;i<pages;++i) {
            assert(book_layout_page_start_offset(i)==starts[i]);
            assert(book_layout_page_for_offset(starts[i])==i);
            if (i) assert(book_layout_page_for_offset(starts[i]-1)==i-1);
        }
        assert(book_layout_page_start_offset(pages)==text.len);
        many_art_pages(art,true);
        // 额外探针来自先尝试的作者 DOM；>16 的旧槽均只由兼容快照探测一次。
        // The authored DOM attempt may probe slot zero; every legacy slot beyond 16 is probed once.
        for (unsigned i=1;i<PRESSURE_ART_COUNT;++i) assert(probe.hits[i]==1);
        const unsigned frozen=probe.total;
        for (unsigned i=0;i<2;++i) {
            const size_t other=i?art[PRESSURE_ART_MISSING]:art[0];
            assert(book_layout_prepare_page(other) && book_layout_prepare_page(target));
            arena_denied=true;
            assert(!book_layout_prepare_page(other) && book_layout_page_ready(target));
            arena_denied=false;
            memset(frames[0],0xff,FRAME);book_layout_draw_page(frames[0],target,rect,px);
            assert(!memcmp(frames[0],frames[1],FRAME) && probe.total==frozen);
        }
        free(starts);
        reader_session_release_layout(&session); assert(!psram);
        arena_limit=SIZE_MAX;
    }
    book_layout_set_vertical(false);
    book_layout_set_native_image_pixels(NULL);
    html_text_free(&text); reader_session_close(&session); assert(!psram);
    puts("PASS: 22-slot EPUB uses bounded native projection in both axes; all offsets, art slots, missing art and late-page paint match retained layout");
}

typedef struct { const html_text_t *text; unsigned hits[PRESSURE_ART_COUNT]; } authored_art_probe_t;
static bool authored_art_dims(void *ctx,const char *path,int *w,int *h) {
    authored_art_probe_t *probe=ctx;
    const char *name=strrchr(path,'/');
    name=name?name+1:path;
    int index;
    if (!strcmp(name,"note.png")) index=PRESSURE_ART_COUNT-1;
    else assert(sscanf(name,"art%d.png",&index)==1 && index>=0 && index<PRESSURE_ART_COUNT-1);
    ++probe->hits[index];
    unsigned width,height;
    if (book_chapter_image_dimensions(0,path,&width,&height)!=ESP_OK) return false;
    *w=(int)width; *h=(int)height;
    return true;
}
static bool authored_art_old_dims(void *ctx,int i,int *w,int *h) {
    const authored_art_probe_t *probe=ctx;
    return authored_art_dims(ctx,probe->text->images[i],w,h);
}
static void authored_art_xpointer(size_t offset) {
    re_xpointer_t point; size_t recovered=SIZE_MAX;
    assert(book_layout_native_position(offset,0,&point) && point.flags==RE_XP_ELEMENT);
    assert(book_layout_native_resolve(&point,0,&recovered) && recovered==offset);
}
static void authored_art_pages(const html_text_t *text,const size_t *old,size_t *slots,bool compare,bool vertical) {
    unsigned found=0,notes=0;
    for (size_t p=0;p<book_layout_page_count();++p) for (int i=0;i<book_layout_page_image_count(p);++i) {
        int slot,y,w,h;
        assert(book_layout_page_image_at(p,i,&slot,&y,&w,&h) && y>=0);
        const char *path=book_layout_native_image_path(p,(unsigned)i);
        if (!compare) assert(path);
        if (slot<0) {
            assert(!vertical && (!path || !strcmp(path,"Art/note.png")) && w==19 && h==20);
            ++notes;
        } else {
            assert((unsigned)slot==found && found<PRESSURE_ART_COUNT && (!path || !strcmp(path,text->images[slot])));
            const int dimension=slot==19?0:slot>19?slot-1:slot;
            assert(w==60+dimension && h==35+dimension && book_layout_page_for_offset(old[slot])==p);
            if (compare) assert(slots[slot]==p); else slots[slot]=p;
            ++found;
        }
    }
    assert(found==PRESSURE_ART_COUNT && notes==(vertical?0u:1u));
}
static void product_authored_art_pressure(const char *path) {
    const EpdRect rect={56,64,572,1060};
    const int px=36;
    extern size_t gallery_heap_reject_malloc_size[2];
    reader_session_t session={0}; html_text_t text={0};
    assert(reader_session_open(&session,path)==ESP_OK && book_chapter_load_flow(0,&text)==ESP_OK);
    assert(text.image_count==PRESSURE_ART_COUNT && text.link_count==511);
    size_t old[PRESSURE_ART_COUNT]={0}, note=SIZE_MAX;
    int note_link=-1;
    for (size_t i=0;i<text.count;++i) if ((fixture_style(&text,i).art-1)>=0) old[(fixture_style(&text,i).art-1)]=text.slice_blocks[i].start;
    for (size_t i=0;i<text.link_count;++i) if (text.links[i].image_noteref) {
        assert(note_link<0);
        note_link=(int)i; note=text.links[i].offset;
    }
    assert(note_link>=0 && note>old[PRESSURE_ART_COUNT-1]);
    book_layout_set_book_styles(true);
    book_layout_set_images_visible(true);
    book_layout_set_native_image_pixels(pressure_image_pixels);
    memset(portrait,0x55,sizeof(portrait));
    for (unsigned v=0;v<2;++v) {
        book_layout_set_vertical(v!=0);
        authored_art_probe_t probe={.text=&text};
        book_layout_set_image_dims(authored_art_old_dims,&probe);
        book_layout_set_native_image_source_dims(authored_art_dims);
        arena_peak=0;
        assert(reader_session_build_layout_at(&session,&text,0,rect,px));
        authored_art_xpointer(note);
        const size_t pages=book_layout_page_count(),full_peak=arena_peak,full_resident=psram;
        size_t art[PRESSURE_ART_COUNT]; authored_art_pages(&text,old,art,false,v!=0);
        const size_t last=art[PRESSURE_ART_COUNT-1],note_page=book_layout_page_for_offset(note);
        const size_t sample[]={art[0],art[19],last,note_page};
        uint8_t *pixels=malloc(sizeof(sample)/sizeof(*sample)*FRAME); assert(pixels);
        size_t *starts=malloc(pages*sizeof(*starts)); assert(starts);
        for (size_t i=0;i<pages;++i) starts[i]=book_layout_page_start_offset(i);
        for (unsigned i=0;i<sizeof(sample)/sizeof(*sample);++i) {
            memset(pixels+i*FRAME,0xff,FRAME);
            book_layout_draw_page(pixels+i*FRAME,sample[i],rect,px);
        }
        assert(memchr(pixels+2*FRAME,0x55,FRAME));
        assert(book_layout_page_ready(last));
        reader_session_release_layout(&session); assert(!psram);
        const size_t cap=(v?768u:2048u)*1024u;
        assert(full_peak>cap);
        arena_limit=cap; arena_peak=0; probe=(authored_art_probe_t){.text=&text};
        book_layout_set_image_dims(authored_art_old_dims,&probe);
        book_layout_set_native_image_source_dims(authored_art_dims);
        gallery_heap_reject_malloc_size[0]=pages*sizeof(size_t);
        gallery_heap_reject_malloc_size[1]=(pages+1)*sizeof(uint32_t);
        const bool built=reader_session_build_layout_at(&session,&text,0,rect,px);
        gallery_heap_reject_malloc_size[0]=gallery_heap_reject_malloc_size[1]=0;
        re_xpointer_t point;
        const bool authored=built && book_layout_native_position(note,0,&point);
        printf("authored-art %s: full peak=%zu B, cap=%zu B, result=%s, peak=%zu B, resident=%zu -> %zu B, target ready=%d\n",
               v?"vertical":"horizontal",full_peak,cap,!built?"error":authored?"authored":book_layout_uses_native(0)?"projected":"legacy",
               arena_peak,full_resident,psram,(int)book_layout_page_ready(last));
        fflush(stdout);
        assert(authored && book_layout_uses_native(last) && !book_layout_page_ready(last));
        assert(book_layout_page_count()==pages && full_resident>psram);
        for (size_t i=0;i<pages;++i) assert(book_layout_page_start_offset(i)==starts[i]);
        authored_art_pages(&text,old,art,true,v!=0);
        for (unsigned i=0;i<PRESSURE_ART_COUNT;++i) authored_art_xpointer(old[i]);
        authored_art_xpointer(note);
        for (unsigned i=0;i<sizeof(sample)/sizeof(*sample);++i) {
            assert(book_layout_prepare_page(sample[i]));
            const char *expected=i==0?text.images[0]:i==1?text.images[19]:i==2?text.images[PRESSURE_ART_COUNT-1]:"Art/note.png";
            if (i<3 || !v) {
                bool found=false;
                for (int slot=0;slot<book_layout_page_image_count(sample[i]);++slot) {
                    const char *active=book_layout_native_image_path(sample[i],(unsigned)slot);
                    if (active && !strcmp(active,expected)) found=true;
                }
                assert(found);
            }
            if (i==3) {
                bool hit=false;
                for (int y=rect.y;y<rect.y+rect.height && !hit;y+=3) for (int x=rect.x;x<rect.x+rect.width && !hit;x+=3)
                    if (book_layout_link_at(note_page,x,y)==note_link) {
                        const re_dom_t *dom=NULL;
                        const uint32_t id=book_layout_native_hit(note_page,x,y,&dom,NULL,NULL);
                        assert(id && dom && !strcmp(re_dom_attr(dom,id,"href"),"#note1"));
                        hit=true;
                    }
                assert(hit);
            }
            arena_denied=true;
            assert(!book_layout_prepare_page(last==sample[i]?art[0]:last) && book_layout_page_ready(sample[i]));
            arena_denied=false;
            memset(frames[0],0xff,FRAME); book_layout_draw_page(frames[0],sample[i],rect,px);
            assert(!memcmp(frames[0],pixels+i*FRAME,FRAME));
        }
        for (unsigned i=0;i<PRESSURE_ART_COUNT;++i) assert(probe.hits[i]==(v && i==PRESSURE_ART_COUNT-1?0u:1u));
        free(starts); free(pixels);
        reader_session_release_layout(&session); assert(!psram);
        arena_limit=SIZE_MAX;
        if (v) {
            // 仅拒绝临时缓存仍可保留完整原生页。/ Denying only the scratch cache still permits fully retained authored pages.
            arena_fault=arena_calls;
            probe=(authored_art_probe_t){.text=&text};
            book_layout_set_image_dims(authored_art_old_dims,&probe);
            book_layout_set_native_image_source_dims(authored_art_dims);
            assert(reader_session_build_layout_at(&session,&text,0,rect,px));
            assert(book_layout_page_ready(last) && probe.hits[0]==2);
            authored_art_xpointer(note);
            arena_fault=SIZE_MAX;
            reader_session_release_layout(&session); assert(!psram);
        }
    }
    book_layout_set_vertical(false);
    book_layout_set_native_image_pixels(NULL);
    html_text_free(&text); reader_session_close(&session); assert(!psram);
    puts("PASS: authored EPUB retains exact art and note XPointers plus identical offset, geometry and paint under Arena pressure without reopening assets during replay");
}

static esp_err_t count_ruby(void *ctx,const re_page_t *page,const re_paint_cmd_t *cmd) {
    (void)page;
    if (cmd->kind==RE_PAINT_RUBY) ++*(unsigned *)ctx;
    return ESP_OK;
}

static void product_fragmented_layout(const char *path) {
    const EpdRect body={56,64,334,340};
    reader_session_t session={0};
    html_text_t old={0};
    assert(reader_session_open(&session,path)==ESP_OK && book_chapter_count()==2);
    book_layout_set_vertical(false);
    assert(book_chapter_load_flow(0,&old)==ESP_OK);
    arena_peak=0;
    assert(reader_session_build_layout_at(&session,&old,0,body,34) && book_layout_uses_native(0));
    const size_t peak=arena_peak, pages=book_layout_page_count();
    size_t starts[64];
    assert(pages>=4 && pages<sizeof(starts)/sizeof(*starts));
    for (size_t i=0;i<pages;++i) starts[i]=book_layout_page_start_offset(i);
    const size_t page=pages/2;
    re_xpointer_t anchor;
    assert(book_layout_native_position(starts[page],0,&anchor));
    memset(frames,0xff,sizeof(frames));
    book_layout_draw_page(frames[0],page,body,34);
    html_text_free(&old);
    reader_session_close(&session);
    assert(!psram);
    arena_single_limit=20u*1024u;
    assert(reader_session_open(&session,path)==ESP_OK && book_chapter_count()==2);
    assert(book_chapter_load_flow(0,&old)==ESP_OK);
    arena_peak=0;
    assert(reader_session_build_layout_at(&session,&old,0,body,34) && book_layout_uses_native(0));
    const size_t compact_peak=arena_peak;
    assert(book_layout_page_count()==pages && compact_peak<=peak+RE_ARENA_BLOCK_SMALL);
    for (size_t i=0;i<pages;++i) assert(book_layout_page_start_offset(i)==starts[i]);
    size_t landed=SIZE_MAX;
    assert(book_layout_native_resolve(&anchor,0,&landed) && landed==starts[page]);
    book_layout_draw_page(frames[1],page,body,34);
    assert(!memcmp(frames[0],frames[1],FRAME));
    reader_session_release_layout(&session);
    html_text_free(&old);
    assert(!psram);
    printf("Fragmented EPUB: %zu pages; normal %zu B, compact %zu B peak at %zu B contiguous\n",
           pages,peak,compact_peak,arena_single_limit);

    const re_doc_t *doc=reader_session_document(&session);
    const size_t css_size=re_doc_resource_size(doc,1,"styles.css");
    assert(css_size>16 && css_size<256 && re_doc_resource_size(doc,1,"../missing.css")==SIZE_MAX);
    const reader_native_fonts_t fonts={.antialias=true};
    const re_chapter_options_t opts={.style={.book_style=true,.font_px=34},
        .geometry={.width=334,.height=340,.left=16,.top=16},.metrics={.ctx=(void *)&fonts,.glyph=reader_native_glyph}};
    re_chapter_t normal={0},fragmented={0};
    arena_single_limit=SIZE_MAX;
    assert(re_chapter_load(&normal,doc,1,RE_CHAPTER_WHOLE,&opts)==ESP_OK);
    arena_single_limit=20u*1024u;
    assert(re_chapter_load(&fragmented,doc,1,RE_CHAPTER_WHOLE,&opts)==ESP_OK);
    const re_dom_t *authored=re_chapter_dom(&fragmented);
    const uint32_t first=re_dom_find_id(authored,"p0",2);
    const re_style_t *style=re_css_style(re_chapter_styles(&fragmented),first);
    assert(first && style && style->value[RE_CSS_COLOR]==3 && style->value[RE_CSS_FONT_SIZE]==RE_CSS_LENGTH(32,RE_CSS_PX));
    const uint32_t ruby_pages=re_chapter_page_count(&normal);
    assert(ruby_pages>=4 && re_chapter_page_count(&fragmented)==ruby_pages);
    uint8_t *reference=malloc(FRAME);assert(reference);
    unsigned annotated=0;
    for (uint32_t n=0;n<ruby_pages;++n) {
        re_xpointer_t a,b;
        uint8_t wa[RE_XP_WIRE_BYTES],wb[RE_XP_WIRE_BYTES];
        assert(re_chapter_page_start(&normal,n,&a) && re_chapter_page_start(&fragmented,n,&b));
        assert(re_xpointer_encode(&a,wa) && re_xpointer_encode(&b,wb) && !memcmp(wa,wb,sizeof(wa)));
        const re_page_t *pa=re_chapter_page(&normal,n),*pb=re_chapter_page(&fragmented,n);
        assert(re_page_command_count(pa)>0 && re_page_command_count(pa)==re_page_command_count(pb));
        re_paint_cursor_t cursor;
        re_paint_begin(pb,&cursor);
        bool done=false;
        assert(re_paint_replay(&cursor,UINT32_MAX,count_ruby,&annotated,&done)==ESP_OK && done);
        gallery_state_t state={0};
        paint(pa,fonts,&state,UINT32_MAX,1,0);
        memcpy(reference,frames[0],FRAME);
        paint(pb,fonts,&state,1,1,0);
        assert(!memcmp(reference,frames[0],FRAME));
    }
    free(reference);
    assert(annotated==48);
    const re_page_t *previous=re_chapter_page(&fragmented,0);
    const size_t resident=psram;
    arena_single_limit=8u*1024u-1u;
    assert(re_chapter_load(&fragmented,doc,1,RE_CHAPTER_WHOLE,&opts)==ESP_ERR_NO_MEM);
    assert(re_chapter_page(&fragmented,0)==previous && psram==resident);
    re_chapter_reset(&normal); re_chapter_reset(&fragmented);
    arena_single_limit=SIZE_MAX;
    reader_session_close(&session);
    assert(!psram);
    printf("PASS: %u ruby pages and plain EPUB retain native pixels, exact wire positions and OOM rollback with fragmented Arena\n",ruby_pages);
}

static void product_fragmented_recovery(const char *path) {
    reader_session_t session={0};
    html_text_t text={0};
    arena_single_limit=RE_ARENA_BLOCK_SMALL;
    assert(reader_session_open(&session,path)==ESP_OK && book_chapter_count()==2);
    assert(book_chapter_load_flow(0,&text)==ESP_OK && strstr(text.utf8,"Earlier chapter."));
    html_text_free(&text);
    assert(book_chapter_load_flow(1,&text)==ESP_OK && strstr(text.utf8,"Later chapter."));
    html_text_free(&text);
    reader_session_close(&session);
    assert(!psram);
    puts("PASS: 4200 unrelated entries do not exhaust the emergency spine sort table under a 32 KiB Arena cap");
}

static const EpdRect dense_body={56,64,572,1060};

static esp_err_t dense_slice(void *ctx,size_t fragment,uint32_t slice,const re_xpointer_t *target,
    size_t old_offset,html_text_t *shadow,bool last) {
    const bool verifies_coordinates=slice==BOOK_LAYOUT_IDENTITY_SLICE || slice==BOOK_LAYOUT_PROVE_FIRST || slice==BOOK_LAYOUT_PROVE_LAST;
    assert(!shadow && (old_offset==SIZE_MAX || verifies_coordinates));
    return reader_controller_load_slice(ctx,fragment,slice,target,old_offset,shadow,dense_body,34,last);
}

static esp_err_t identity_apply(void *ctx,size_t fragment,uint32_t slice,const re_xpointer_t *target,
    size_t old_offset,html_text_t *shadow,bool last) {
    return reader_controller_load_slice(ctx,fragment,slice,target,old_offset,shadow,dense_body,34,last);
}

static void identity_links_unexpected_flat(void *ctx,reader_chapter_t *candidate) {
    (void)ctx;
    (void)candidate;
    assert(!"direct linked EPUB called the legacy layout");
}

static void product_identity_art(reader_session_t *session,const reader_chapter_load_ops_t *ops,unsigned reads) {
    const size_t art=20;
    html_text_t old={0};
    size_t destination=SIZE_MAX,asset=SIZE_MAX;
    assert(book_chapter_load_flow_target(art,"target",SIZE_MAX,&destination,&old)==ESP_OK && old.image_count==1);
    for (size_t i=0;i<old.count;++i) if ((fixture_style(&old,i).art-1)==0) asset=old.slice_blocks[i].start;
    assert(asset>0 && asset+3<destination && !memcmp(old.utf8+asset,"\xef\xbf\xbc",3));
    adapter_probe_t image={.doc=reader_session_document(session),.fragment=art};
    book_layout_set_native_image_source_dims(adapter_dimensions);
    book_layout_set_native_image_pixels(sliced_art_pixels);
    book_layout_set_image_dims(NULL,&image);
    for (unsigned mode=0;mode<4;++mode) {
        const bool visible=(mode&1)==0;
        book_layout_set_images_visible(visible);
        book_layout_set_vertical((mode&2)!=0);
        assert(reader_session_build_layout_at(session,&old,art,dense_body,34) && book_layout_uses_native(0));
        const size_t pages=book_layout_page_count();
        size_t offsets[64];
        assert(pages>1 && pages<=64);
        for (size_t i=0;i<pages;++i) offsets[i]=book_layout_page_start_offset(i);
        memset(frames[0],0xff,FRAME);
        book_layout_draw_page(frames[0],0,dense_body,34);
        const reader_chapter_request_t first={.chapter=art,.source_offset=SIZE_MAX};
        assert(reader_controller_load_chapter(session,&first,ops).state==READER_LOAD_READY && session->identity &&
            session->position.chapter==art && flat_source_reads==reads && !session->slice_meta.len &&
            !session->content.image_count && session->content.len==old.len && !memcmp(session->content.utf8,old.utf8,old.len));
        assert(book_layout_page_count()==pages);
        size_t slots=0;
        for (size_t i=0;i<pages;++i) {
            assert(offsets[i]==book_layout_page_start_offset(i));
            const int n=book_layout_page_image_count(i);
            for (int k=0;k<n;++k) assert(!strcmp(book_layout_native_image_path(i,(unsigned)k),"../art/harbor.png"));
            slots+=n;
        }
        assert(slots==visible);
        memset(frames[1],0xff,FRAME);
        book_layout_draw_page(frames[1],0,dense_body,34);
        assert(!memcmp(frames[0],frames[1],FRAME));
        uint32_t local=UINT32_MAX;
        assert(book_layout_slice_local_offset((uint32_t)asset,&local) && local==asset &&
            !book_layout_slice_local_offset((uint32_t)(asset+1),&local));
        const size_t source=strlen("<html><body><p>Before the illustration.</p><p>");
        size_t from_source=SIZE_MAX;
        assert(book_chapter_prose_landing(art,NULL,source,&from_source)==ESP_OK && from_source==asset);
        if (visible) {
            re_xpointer_t image_pos;
            size_t image_at=SIZE_MAX;
            assert(book_layout_native_position(asset,(uint16_t)art,&image_pos) && image_pos.flags==RE_XP_ELEMENT &&
                book_layout_native_landing(&image_pos,(uint16_t)art,&image_at) && image_at==asset);
            const reader_chapter_request_t resume={.chapter=art,.offset=asset,.source_offset=SIZE_MAX,.saved=&image_pos};
            assert(reader_controller_load_chapter(session,&resume,ops).state==READER_LOAD_READY && session->identity &&
                session->position.page==book_layout_page_for_offset(asset));
        }
        const reader_chapter_request_t toc={.chapter=art,.anchor="target",.source_offset=SIZE_MAX};
        assert(reader_controller_load_chapter(session,&toc,ops).state==READER_LOAD_READY && session->identity &&
            session->position.page==book_layout_page_for_offset(destination));
        size_t rebuilt=SIZE_MAX;
        assert(reader_controller_reflow_at(session,dense_body,38,destination,&rebuilt) &&
            rebuilt==book_layout_page_for_offset(destination) && flat_source_reads==reads);
    }
    book_layout_set_images_visible(true);
    const uint32_t generation=book_layout_generation();
    const size_t held=psram;
    // 损坏在尺寸前缀之后，必须完整读取才可发现。/ Corruption is beyond the dimension prefix; only a full read can detect it.
    unsigned w=0,h=0;
    uint8_t *damaged=NULL;
    size_t bytes=0;
    bool png=false;
    assert(book_chapter_image_dimensions(art+2,"../art/broken.png",&w,&h)==ESP_OK && w==6 && h==6);
    assert(book_chapter_image(art+2,"../art/broken.png",&damaged,&bytes,&png)==ESP_ERR_INVALID_CRC && !damaged);
    for (size_t i=art+1;i<28;++i) {
        image.fragment=(unsigned)i;
        assert(identity_apply(session,i,BOOK_LAYOUT_IDENTITY_SLICE,NULL,0,NULL,false)!=ESP_OK &&
            book_layout_generation()==generation && psram==held && session->position.chapter==art && session->identity);
    }
    book_layout_set_native_image_source_dims(NULL);
    book_layout_set_native_image_pixels(NULL);
    book_layout_set_image_dims(NULL,NULL);
    html_text_free(&old);
    puts("PASS: EPUB original raster and legacy image byte anchors use the native transaction; invalid assets keep the active generation");
}

static void product_identity_comic(const char *path) {
    reader_session_t session={0};
    assert(reader_session_open(&session,path)==ESP_OK && book_is_epub_comic() && book_chapter_count()==6);
    adapter_probe_t image={.doc=reader_session_document(&session)};
    book_layout_set_native_image_source_dims(adapter_dimensions);
    book_layout_set_image_dims(NULL,&image);
    book_layout_set_image_bleed_width(dense_body.width+52);
    const reader_chapter_load_ops_t ops={.context=&session,.rect=dense_body,.px=34,
        .load_slice=identity_apply,.begin_flat=identity_links_unexpected_flat};
    const unsigned reads=flat_source_reads;
    for (unsigned mode=0;mode<2;++mode) {
        book_layout_set_vertical(mode!=0);
        for (size_t i=0;i<2;++i) {
            image.fragment=(unsigned)i;
            const reader_chapter_request_t r={.chapter=i,.last=mode!=0,.source_offset=SIZE_MAX};
            extern size_t gallery_heap_reject_malloc_size[2];
            if (i) {
                const size_t bytes=re_doc_resource_size(image.doc,i,"large.png");
                assert(bytes>128u*1024u && bytes<512u*1024u);
                gallery_heap_reject_malloc_size[0]=bytes;
            }
            assert(reader_controller_load_chapter(&session,&r,&ops).state==READER_LOAD_READY);
            gallery_heap_reject_malloc_size[0]=0;
            assert(session.identity && !session.slice_meta.len && !session.content.image_count &&
                !session.position.page && book_layout_page_count()==1 && book_layout_uses_native(0) && flat_source_reads==reads);
            assert(book_layout_page_image_count(0)==1 && !book_layout_native_images(0) &&
                !strcmp(book_layout_native_image_path(0,0),i?"large.png":"small.png"));
            int w=i?520:6,h=i?400:11, actual_w,actual_h,y;
            const EpdRect band=book_layout_image_rect();
            if (w>band.width) { h=h*band.width/w; w=band.width; }
            if (h>band.height) { w=w*band.height/h; h=band.height; }
            assert(book_layout_page_image_at(0,0,NULL,&y,&actual_w,&actual_h) && y==0 && actual_w==w && actual_h==h);
        }
    }
    const uint32_t generation=book_layout_generation();
    for (size_t i=2;i<book_chapter_count();++i) {
        image.fragment=(unsigned)i;
        assert(identity_apply(&session,i,BOOK_LAYOUT_IDENTITY_SLICE,NULL,0,NULL,false)!=ESP_OK &&
            book_layout_generation()==generation && session.position.chapter==1);
    }
    book_layout_set_images_visible(false);
    image.fragment=0;
    assert(identity_apply(&session,0,BOOK_LAYOUT_IDENTITY_SLICE,NULL,0,NULL,false)!=ESP_OK &&
        book_layout_generation()==generation && session.position.chapter==1);
    book_layout_set_images_visible(true);
    book_layout_set_native_image_source_dims(NULL);
    book_layout_set_image_dims(NULL,NULL);
    reader_session_close(&session);
    assert(!psram);
    puts("PASS: standalone comic EPUB uses one native page with its existing foreground art policy and zero flat reads");
}

static uint32_t identity_hit_href(const char *href,const re_dom_t **dom,const re_doc_t **doc) {
    for (int y=dense_body.y;y<dense_body.y+dense_body.height;y+=3)
        for (int x=dense_body.x;x<dense_body.x+dense_body.width;x+=3) {
            uint32_t hit=book_layout_native_hit(0,x,y,dom,doc,NULL);
            const char *value=hit?re_dom_attr(*dom,hit,"href"):NULL;
            if (value && !strcmp(value,href)) return hit;
        }
    return 0;
}

typedef struct {
    reader_session_t *session;
    const reader_chapter_load_ops_t *ops;
} identity_jump_t;
static bool identity_jump_load(void *ctx,const re_xpointer_t *target,bool sliced) {
    identity_jump_t *jump=ctx;
    assert(!sliced);
    const reader_chapter_request_t request={.chapter=target->fragment,.source_offset=SIZE_MAX,.saved=target};
    return reader_controller_load_chapter(jump->session,&request,jump->ops).state==READER_LOAD_READY;
}
static bool identity_jump_is_sliced(size_t chapter) {
    (void)chapter;
    return false;
}
static bool identity_jump_probe(const re_xpointer_t *target,reader_landing_t *out) {
    if (!book_layout_native_landing(target,target->fragment,&out->offset)) return false;
    out->page=book_layout_page_for_offset(out->offset);
    return book_layout_prepare_page(out->page);
}
static void identity_jump_unexpected_restore(void *ctx) {
    (void)ctx;
    assert(!"verified cross-file jump unexpectedly rolled back");
}
static void product_identity_cross_links(reader_session_t *session,const reader_chapter_load_ops_t *ops,unsigned reads) {
    const char *hrefs[]={"part0.xhtml#target","#%74arget","../notes/notes.xhtml#n1","../notes/notes.xhtml#absent","part0.xhtml",
        "../notes/appendix.xhtml#n1","../notes/appendix.xhtml#n1","../notes/appendix.xhtml#n1"};
    const size_t chapters[]={3,4,28,32,33,34,35,36};
    identity_jump_t jump={session,ops};
    const reader_jump_ops_t hops={.context=&jump,.probe=identity_jump_probe,.sliced=identity_jump_is_sliced,
        .load=identity_jump_load,.restore=identity_jump_unexpected_restore};
    reader_controller_t controller={0};
    for (unsigned vertical=0;vertical<2;++vertical) {
        book_layout_set_vertical(vertical!=0);
        for (size_t i=0;i<sizeof(chapters)/sizeof(chapters[0]);++i) {
            const reader_chapter_request_t first={.chapter=chapters[i],.source_offset=SIZE_MAX};
            assert(reader_controller_load_chapter(session,&first,ops).state==READER_LOAD_READY && session->identity &&
                session->position.chapter==chapters[i] && !session->content.link_count && flat_source_reads==reads);
            const re_dom_t *dom=NULL;
            const re_doc_t *doc=NULL;
            const uint32_t hit=identity_hit_href(hrefs[i],&dom,&doc);
            assert(hit && dom && doc);
            reader_footnote_ui_t note={0};
            const reader_native_fonts_t fonts={0};
            re_xpointer_t to={0},back={0};
            const uint32_t generation=book_layout_generation();
            re_link_kind_t kind=reader_footnote_ui_open(&note,doc,dom,(uint16_t)chapters[i],(uint16_t)chapters[i],hit,
                generation,W,H,BOOK_READER_PX_DEFAULT,true,false,&fonts,NULL,&to);
            if (i==2 || i==3 || i>4) {
                if (i==2 || i==5) assert(kind==RE_LINK_NOTE && !note.allow_jump && note.plain==(i==5) &&
                    reader_footnote_ui_active(&note,generation));
                else assert(kind==RE_LINK_MISSING && !reader_footnote_ui_active(&note,generation));
                assert(session->position.chapter==chapters[i] && book_layout_generation()==generation);
                const size_t pages=note.count;
                reader_footnote_ui_close(&note);
                if (i>4) {
                    html_text_t old={0};
                    assert(book_chapter_load_flow(chapters[i],&old)==ESP_OK && old.link_count==1);
                    bool opened=note_from_projection(&note,doc,&old,(uint16_t)chapters[i],0,generation,
                        W,H,true,false,&fonts,NULL);
                    assert(opened==(i==5) && note.count==pages && note.plain==opened && !note.allow_jump);
                    reader_footnote_ui_close(&note);
                    html_text_free(&old);
                }
                continue;
            }
            assert(kind==RE_LINK_JUMP && to.fragment==(i==1?4:0));
            size_t exact=0;
            if (i!=4) assert(book_chapter_prose_landing(to.fragment,"target",SIZE_MAX,&exact)==ESP_OK && exact);
            if (i==1) {
                size_t actual=SIZE_MAX;
                assert(book_layout_native_landing(&to,4,&actual) && actual==exact);
                continue;
            }
            assert(book_layout_native_position(book_layout_page_start_offset(0),(uint16_t)chapters[i],&back));
            reader_landing_t landed;
            assert(reader_controller_jump(&controller,READER_JUMP_FOLLOW,chapters[i],book_chapter_count(),&to,&back,&hops,&landed) &&
                landed.offset==exact && session->identity && session->position.chapter==0 && controller.links.count==1);
            assert(reader_controller_jump(&controller,READER_JUMP_RETURN,0,book_chapter_count(),NULL,NULL,&hops,&landed) &&
                session->identity && session->position.chapter==chapters[i] && !controller.links.count && !landed.offset && flat_source_reads==reads);
        }
    }
    const uint32_t generation=book_layout_generation();
    for (size_t i=29;i<32;++i)
        assert(identity_apply(session,i,BOOK_LAYOUT_IDENTITY_SLICE,NULL,0,NULL,false)==ESP_ERR_NOT_SUPPORTED &&
            session->position.chapter==36 && book_layout_generation()==generation && flat_source_reads==reads);
    puts("PASS: EPUB cross-spine links, encoded local anchors and resource-only notes use native hits and load no flat chapter");
}

static void product_identity_links(const char *path) {
    reader_session_t session={0};
    html_text_t legacy={0};
    size_t exact=0;
    assert(reader_session_open(&session,path)==ESP_OK && book_chapter_count()==37);
    assert(book_chapter_load_flow_target(0,"target",SIZE_MAX,&exact,&legacy)==ESP_OK && legacy.link_count==3);
    const unsigned reads=flat_source_reads;
    const reader_chapter_load_ops_t ops={.context=&session,.rect=dense_body,.px=34,
        .load_slice=identity_apply,.begin_flat=identity_links_unexpected_flat};
    const reader_chapter_request_t start={.source_offset=SIZE_MAX};
    for (unsigned vertical=0;vertical<2;++vertical) {
        book_layout_set_vertical(vertical!=0);
        assert(reader_session_build_layout_at(&session,&legacy,0,dense_body,34) && book_layout_uses_native(0));
        const size_t pages=book_layout_page_count();
        size_t starts[64];
        assert(pages>2 && pages<=64);
        for (size_t i=0;i<pages;++i) starts[i]=book_layout_page_start_offset(i);
        memset(frames[0],0xff,FRAME);
        book_layout_draw_page(frames[0],0,dense_body,34);
        assert(reader_controller_load_chapter(&session,&start,&ops).state==READER_LOAD_READY);
        assert(session.identity && book_layout_page_count()==pages && !session.slice_meta.len &&
            !session.content.count && !session.content.link_count && flat_source_reads==reads);
        assert(session.content.len==legacy.len && !memcmp(session.content.utf8,legacy.utf8,legacy.len));
        for (size_t i=0;i<pages;++i) assert(book_layout_page_start_offset(i)==starts[i]);
        memset(frames[1],0xff,FRAME);
        book_layout_draw_page(frames[1],0,dense_body,34);
        assert(!memcmp(frames[0],frames[1],FRAME));
        uint32_t hit=0,note_hit=0;
        const re_dom_t *dom=NULL;
        const re_doc_t *doc=NULL;
        uint16_t physical=UINT16_MAX;
        for (int y=dense_body.y;y<dense_body.y+dense_body.height && !(hit&&note_hit);y+=4) {
            for (int x=dense_body.x;x<dense_body.x+dense_body.width && !(hit&&note_hit);x+=4) {
                const uint32_t node=book_layout_native_hit(0,x,y,&dom,&doc,&physical);
                if (!node) continue;
                const char *href=re_dom_attr(dom,node,"href");
                assert(href);
                if (!strcmp(href,"#target")) hit=node;
                if (!strcmp(href,"#note")) note_hit=node;
            }
        }
        assert(hit && note_hit && physical==0);
        reader_footnote_ui_t note={0};
        reader_native_fonts_t fonts={0};
        re_xpointer_t to={0},back={0};
        assert(reader_footnote_ui_open(&note,doc,dom,0,0,note_hit,book_layout_generation(),W,H,BOOK_READER_PX_DEFAULT,true,false,&fonts,NULL,&to)==RE_LINK_NOTE);
        assert(note.allow_jump && reader_footnote_ui_active(&note,book_layout_generation()));
        reader_footnote_ui_close(&note);
        assert(reader_footnote_ui_open(&note,doc,dom,0,0,hit,book_layout_generation(),W,H,BOOK_READER_PX_DEFAULT,true,false,&fonts,NULL,&to)==RE_LINK_JUMP);
        assert(book_layout_native_position(legacy.links[0].offset,0,&back));
        size_t landed=SIZE_MAX;
        assert(book_layout_native_landing(&to,0,&landed) && landed==exact);
        const reader_chapter_request_t jump={.source_offset=SIZE_MAX,.saved=&to};
        assert(reader_controller_load_chapter(&session,&jump,&ops).state==READER_LOAD_READY && session.identity &&
            session.position.page==book_layout_page_for_offset(exact));
        const reader_chapter_request_t toc={.anchor="target",.source_offset=SIZE_MAX};
        assert(reader_controller_load_chapter(&session,&toc,&ops).state==READER_LOAD_READY && session.identity &&
            session.position.page==book_layout_page_for_offset(exact));
        size_t reflow=SIZE_MAX;
        assert(reader_controller_reflow_at(&session,dense_body,38,exact,&reflow) && reflow==book_layout_page_for_offset(exact));
        const reader_chapter_request_t returned={.source_offset=SIZE_MAX,.saved=&back};
        assert(reader_controller_load_chapter(&session,&returned,&ops).state==READER_LOAD_READY && session.identity &&
            session.position.page==book_layout_page_for_offset(legacy.links[0].offset) && flat_source_reads==reads);
        reader_footnote_ui_close(&note);
    }
    const uint32_t generation=book_layout_generation();
    const size_t held=psram;
    for (size_t i=1;i<7;++i) if (i!=3 && i!=4)
        assert(identity_apply(&session,i,BOOK_LAYOUT_IDENTITY_SLICE,NULL,0,NULL,false)==ESP_ERR_NOT_SUPPORTED &&
            session.identity && !session.position.chapter && book_layout_generation()==generation && held==psram);
    html_text_free(&legacy);
    const size_t last_styled=8;
    uint8_t *without_style=malloc(FRAME);assert(without_style);
    for (size_t styled=7;styled<=last_styled;++styled) {
        assert(book_chapter_load_flow_target(styled,"target",SIZE_MAX,&exact,&legacy)==ESP_OK &&
            legacy.link_count==3 && fixture_style(&legacy,0).align==1);
        for (unsigned mode=0;mode<4;++mode) {
            const bool styles=(mode&1)!=0;
            book_layout_set_book_styles(styles);
            book_layout_set_vertical((mode&2)!=0);
            assert(reader_session_build_layout_at(&session,&legacy,styled,dense_body,34) && book_layout_uses_native(0));
            const size_t pages=book_layout_page_count();
            size_t offsets[64];
            assert(pages>2 && pages<=64);
            for (size_t j=0;j<pages;++j) offsets[j]=book_layout_page_start_offset(j);
            memset(frames[0],0xff,FRAME);
            book_layout_draw_page(frames[0],0,dense_body,34);
            const reader_chapter_request_t first={.chapter=styled,.source_offset=SIZE_MAX};
            assert(reader_controller_load_chapter(&session,&first,&ops).state==READER_LOAD_READY && session.identity &&
                session.position.chapter==styled && !session.slice_meta.len && flat_source_reads==reads &&
                session.content.len==legacy.len && !memcmp(session.content.utf8,legacy.utf8,legacy.len));
            assert(pages==book_layout_page_count());
            for (size_t j=0;j<pages;++j) assert(offsets[j]==book_layout_page_start_offset(j));
            memset(frames[1],0xff,FRAME);
            book_layout_draw_page(frames[1],0,dense_body,34);
            assert(!memcmp(frames[0],frames[1],FRAME));
            if (styles) assert(memcmp(without_style,frames[1],FRAME));
            else memcpy(without_style,frames[1],FRAME);
            const re_dom_t *dom=NULL;
            for (int y=dense_body.y;y<dense_body.y+dense_body.height && !dom;y+=3)
                for (int x=dense_body.x;x<dense_body.x+dense_body.width && !dom;x+=3) {
                    const re_dom_t *hit=NULL;
                    if (book_layout_native_hit(0,x,y,&hit,NULL,NULL)) dom=hit;
                }
            const uint32_t origin=dom?re_dom_find_id(dom,"origin",6):0;
            assert(origin && re_dom_attr(dom,origin,"style") && strstr(re_dom_attr(dom,origin,"style"),"color:#444"));
            const reader_chapter_request_t target={.chapter=styled,.source_offset=SIZE_MAX,.anchor="target"};
            assert(reader_controller_load_chapter(&session,&target,&ops).state==READER_LOAD_READY &&
                session.position.page==book_layout_page_for_offset(exact) && flat_source_reads==reads);
        }
        html_text_free(&legacy);
    }
    free(without_style);
    const uint32_t styled_generation=book_layout_generation();
    const size_t styled_held=psram;
    for (size_t i=last_styled+1;i<20;++i) {
        size_t offset=SIZE_MAX;
        assert(book_chapter_prose_landing(i,"target",SIZE_MAX,&offset)==ESP_ERR_NOT_SUPPORTED && offset==SIZE_MAX);
        assert(identity_apply(&session,i,BOOK_LAYOUT_IDENTITY_SLICE,NULL,0,NULL,false)!=ESP_OK &&
            session.identity && session.position.chapter==last_styled && book_layout_generation()==styled_generation && psram==styled_held);
    }
    book_layout_set_book_styles(true);
    product_identity_art(&session,&ops,reads);
    product_identity_cross_links(&session,&ops,reads);
    book_layout_set_vertical(false);
    reader_session_close(&session);
    html_text_free(&legacy);
    assert(!psram);
    puts("PASS: inline, embedded and linked EPUB CSS use direct native pages; unsafe, missing, over-budget and bad-CRC sheets preserve the active page");
    puts("PASS: local EPUB links use identity slices without legacy tables; horizontal/vertical pixels, link jump, TOC, reflow and return retain exact bytes");
}

static void product_palm_identity(const char *path,bool admit,bool toc,bool record,size_t raw) {
    reader_session_t session={0};
    assert(reader_session_open(&session,path)==ESP_OK && book_chapter_count()==1);
    assert(book_kind()==BOOK_KIND_MOBI || book_kind()==BOOK_KIND_AZW3);
    html_text_t legacy={0};
    assert(book_chapter_load_flow(0,&legacy)==ESP_OK && legacy.len && legacy.count);
    if (toc) assert((legacy.slice_blocks[0].end_flags&HTML_FLOW_HEADING) && html_span_level(&legacy.slice_blocks[0])==1);
    char record_href[48] = {0};
    const unsigned reads=flat_source_reads;
    if (!admit) {
        assert(reader_session_build_layout_at(&session,&legacy,0,dense_body,34));
        const uint32_t generation=book_layout_generation();
        const size_t pages=book_layout_page_count();
        assert(pages && book_layout_page_ready(0));
        assert(identity_apply(&session,0,BOOK_LAYOUT_IDENTITY_SLICE,NULL,0,NULL,false)==ESP_ERR_NOT_SUPPORTED);
        assert(!session.content.utf8 && !session.identity && flat_source_reads==reads &&
            generation==book_layout_generation() && pages==book_layout_page_count() && book_layout_page_ready(0));
    } else {
        html_text_t oracle={0};
        size_t named=SIZE_MAX,source=SIZE_MAX;
        assert(book_chapter_load_flow_target(0,"target",SIZE_MAX,&named,&oracle)==ESP_OK && named<legacy.len);
        html_text_free(&oracle);
        assert(book_chapter_load_flow_target(0,NULL,raw,&source,&oracle)==ESP_OK && source==named);
        html_text_free(&oracle);
        size_t untouched=SIZE_MAX;
        assert(book_chapter_prose_landing(0,NULL,raw+1,&untouched)==ESP_ERR_NOT_FOUND && untouched==SIZE_MAX);
        size_t counted=0;
        assert(book_chapter_prose_landing(0,NULL,SIZE_MAX,&counted)==ESP_OK && counted==legacy.len);
        assert(identity_apply(&session,0,BOOK_LAYOUT_IDENTITY_SLICE,NULL,0,NULL,false)==ESP_OK);
        assert(legacy.link_count==1);
        if (record) {
            char synthetic[32];
            snprintf(synthetic,sizeof(synthetic),"#kf8-%zu",raw);
            const html_link_t *link=&legacy.links[0];
            assert(link->href_len==strlen(synthetic) && !memcmp(legacy.strings+link->href,synthetic,link->href_len));
            static const char digits[]="0123456789ABCDEFGHIJKLMNOPQRSTUV";
            const uint64_t relative=raw-strlen("<html><body>");
            strcpy(record_href,"kindle:pos:fid:0000:off:");
            const size_t start=strlen(record_href);
            for (unsigned i=0;i<10;++i) record_href[start+i]=digits[(relative>>(45-5*i))&31u];
        }
        const uint32_t offset=legacy.slice_blocks[legacy.count/2].start;
        const reader_chapter_load_ops_t ops={.context=&session,.rect=dense_body,.px=34,
            .load_slice=identity_apply,.begin_flat=identity_links_unexpected_flat};
        const reader_proportional_seek_t seek={.start=0,.end=(uint32_t)legacy.len,.target=offset};
        for (unsigned mode=0;mode<2;++mode) {
            book_layout_set_vertical(mode!=0);
            assert(reader_session_build_layout_at(&session,&legacy,0,dense_body,34) && book_layout_uses_native(0));
            const size_t pages=book_layout_page_count(),page=book_layout_page_for_offset(offset);
            assert(page>0 && pages>page);
            memset(frames[0],0xff,FRAME);
            book_layout_draw_page(frames[0],page,dense_body,34);
            reader_chapter_request_t request={.source_offset=SIZE_MAX,.seek=&seek};
            assert(reader_controller_load_chapter(&session,&request,&ops).state==READER_LOAD_READY_CLEAR_TOC);
            assert(session.identity && !session.content.slice_blocks && !session.slice_meta.len && flat_source_reads==reads);
            assert(session.content.len==legacy.len && !memcmp(session.content.utf8,legacy.utf8,legacy.len));
            assert(session.position.page==page && book_layout_page_count()==pages);
            memset(frames[1],0xff,FRAME);
            book_layout_draw_page(frames[1],page,dense_body,34);
            assert(!memcmp(frames[0],frames[1],FRAME));
            re_xpointer_t saved={0};
            assert(book_layout_native_position(book_layout_page_start_offset(page),0,&saved));
            request=(reader_chapter_request_t){.source_offset=SIZE_MAX,.saved=&saved};
            assert(reader_controller_load_chapter(&session,&request,&ops).state==READER_LOAD_READY &&
                session.position.page==page && flat_source_reads==reads);
            request=(reader_chapter_request_t){.source_offset=raw};
            assert(reader_controller_load_chapter(&session,&request,&ops).state==READER_LOAD_READY &&
                session.position.page==book_layout_page_for_offset(source) && flat_source_reads==reads);
            request=(reader_chapter_request_t){.source_offset=SIZE_MAX,.anchor="target"};
            assert(reader_controller_load_chapter(&session,&request,&ops).state==READER_LOAD_READY &&
                session.position.page==book_layout_page_for_offset(named) && flat_source_reads==reads);
            request=(reader_chapter_request_t){.source_offset=SIZE_MAX};
            assert(reader_controller_load_chapter(&session,&request,&ops).state==READER_LOAD_READY && !session.position.page);
            const re_dom_t *dom=NULL;
            const re_doc_t *doc=NULL;
            const uint32_t hit=identity_hit_href(record?record_href:"#target",&dom,&doc);
            re_xpointer_t destination={0};
            reader_footnote_ui_t note={0};
            const reader_native_fonts_t fonts={0};
            size_t landed=SIZE_MAX;
            assert(hit && reader_footnote_ui_open(&note,doc,dom,0,0,hit,book_layout_generation(),W,H,BOOK_READER_PX_DEFAULT,true,false,
                &fonts,NULL,&destination)==RE_LINK_JUMP);
            assert(book_layout_native_landing(&destination,0,&landed) && landed==named);
            request=(reader_chapter_request_t){.source_offset=SIZE_MAX,.saved=&destination};
            assert(reader_controller_load_chapter(&session,&request,&ops).state==READER_LOAD_READY &&
                session.position.page==book_layout_page_for_offset(named) && flat_source_reads==reads);
            reader_footnote_ui_close(&note);
            request=(reader_chapter_request_t){.source_offset=SIZE_MAX};
            request.last=true;
            assert(reader_controller_load_chapter(&session,&request,&ops).state==READER_LOAD_READY &&
                session.position.page==pages-1 && flat_source_reads==reads);
        }
        book_layout_set_vertical(false);
    }
    html_text_free(&legacy);
    reader_session_close(&session);
    assert(!psram);
    puts(admit?"PASS: Palm prose uses native pages, legacy byte offsets and pixels without a flat read":
        "PASS: protected Palm markup does not replace the active chapter");
}

static void product_streaming_identity(const char *path) {
    reader_session_t session={0};
    assert(reader_session_open(&session,path)==ESP_OK && book_chapter_count()==1);
    const re_doc_t *doc=reader_session_document(&session);
    const uint32_t raw=re_doc_total(doc);
    assert(raw>48u*1024u && raw<=128u*1024u);
    extern size_t gallery_heap_reject_malloc_size[2];
    const unsigned reads=flat_source_reads;
    const reader_chapter_load_ops_t ops={.context=&session,.rect=dense_body,.px=34,.load_slice=identity_apply,
        .begin_flat=identity_links_unexpected_flat};
    const reader_chapter_request_t anchor={.anchor="target",.source_offset=SIZE_MAX};
    gallery_heap_reject_malloc_size[0]=raw; gallery_heap_reject_malloc_size[1]=raw+1;
    assert(reader_controller_load_chapter(&session,&anchor,&ops).state==READER_LOAD_READY);
    gallery_heap_reject_malloc_size[0]=gallery_heap_reject_malloc_size[1]=0;
    assert(session.identity && flat_source_reads==reads && !session.slice_meta.len);
    html_text_t old={0}; size_t expected=SIZE_MAX;
    assert(book_chapter_load_flow_target(0,"target",SIZE_MAX,&expected,&old)==ESP_OK);
    assert(expected>0 && expected<old.len && session.content.len==old.len && !memcmp(session.content.utf8,old.utf8,old.len));
    assert(session.position.page==book_layout_page_for_offset(expected));
    const reader_proportional_seek_t seek={.start=0,.end=(uint32_t)old.len,.target=(uint32_t)expected};
    const reader_chapter_request_t proportional={.source_offset=SIZE_MAX,.seek=&seek};
    reader_session_close(&session);
    assert(reader_session_open(&session,path)==ESP_OK);
    gallery_heap_reject_malloc_size[0]=raw; gallery_heap_reject_malloc_size[1]=raw+1;
    assert(reader_controller_load_chapter(&session,&proportional,&ops).state==READER_LOAD_READY_CLEAR_TOC);
    gallery_heap_reject_malloc_size[0]=gallery_heap_reject_malloc_size[1]=0;
    assert(session.identity && flat_source_reads==reads && session.position.page==book_layout_page_for_offset(expected));
    html_text_free(&old); reader_session_close(&session);
    assert(!psram);
    puts("PASS: source above 48 KiB cold-opens with exact legacy anchor and proportional page, without a legacy chapter read");
}

static bool cancel_neighbor(void *ctx) {
    unsigned *steps=ctx;
    if (!*steps) return true;
    --*steps;
    return false;
}

static void check_neighbor(reader_session_t *session,size_t pages) {
    const re_doc_t *doc=reader_session_document(session);
    const size_t before=psram,original=session->position.page;
    const uint32_t gen=book_layout_generation();
    unsigned steps=3;
    assert(!book_layout_warm_neighbor(doc,0,false,dense_body,34,frames[1],cancel_neighbor,&steps));
    assert(psram==before && book_layout_generation()==gen && book_layout_page_ready(original));
    steps=UINT32_MAX;
    arena_denied=true;
    assert(!book_layout_warm_neighbor(doc,0,false,dense_body,34,frames[1],cancel_neighbor,&steps));
    arena_denied=false;
    assert(psram==before && book_layout_generation()==gen);
    // 题头不能通过恒等验证，预排命中也不可绕过验证或破坏原页。
    // A heading fails identity proof even with a prepared tree; the original page must survive.
    assert(book_layout_warm_neighbor(doc,1,false,dense_body,34,frames[1],cancel_neighbor,&steps));
    assert(psram>before && book_layout_generation()==gen && session->position.page==original);
    assert(identity_apply(session,1,BOOK_LAYOUT_IDENTITY_SLICE,NULL,0,NULL,false)==ESP_ERR_NOT_SUPPORTED);
    assert(psram==before && book_layout_generation()==gen && book_layout_page_ready(original));
    for (unsigned last=0;last<2;++last) {
        const size_t page=last?pages-1:0;
        memset(frames,0xff,sizeof(frames));
        book_layout_draw_page(frames[0],page,dense_body,34);
        const size_t cold=arena_calls;
        assert(identity_apply(session,0,BOOK_LAYOUT_IDENTITY_SLICE,NULL,0,NULL,last)==ESP_OK);
        const size_t cold_allocs=arena_calls-cold;
        // 提前试排不借帧；到达边界时仅预热字形，不重复构造章树。
        // Paginate without a frame one turn early; at the edge warm glyphs without rebuilding the tree.
        assert(book_layout_warm_neighbor(doc,0,last,dense_body,34,NULL,cancel_neighbor,&steps));
        const size_t paginated=arena_calls;
        assert(book_layout_warm_neighbor(doc,0,last,dense_body,34,frames[1],cancel_neighbor,&steps));
        assert(arena_calls==paginated);
        const size_t warm=arena_calls;
        assert(identity_apply(session,0,BOOK_LAYOUT_IDENTITY_SLICE,NULL,0,NULL,last)==ESP_OK);
        assert(arena_calls-warm<cold_allocs && session->position.page==page && book_layout_page_count()==pages);
        memset(frames[1],0xff,FRAME);
        book_layout_draw_page(frames[1],page,dense_body,34);
        assert(!memcmp(frames[0],frames[1],FRAME));
        printf("PASS: neighbor %s, foreground Arena requests %zu -> %zu, identical pixels\n",last?"tail":"head",cold_allocs,arena_calls-warm);
    }
    // 字号不同必须冷排；只拒绝首笔分配以区分误用旧章树。/ A size change must repaginate; deny the first allocation to detect stale reuse.
    assert(book_layout_warm_neighbor(doc,0,false,dense_body,34,frames[1],cancel_neighbor,&steps));
    arena_fault=arena_calls;
    assert(reader_controller_load_slice(session,0,BOOK_LAYOUT_IDENTITY_SLICE,NULL,0,NULL,dense_body,42,false)==ESP_ERR_NO_MEM);
    arena_fault=SIZE_MAX;
    assert(psram==before && book_layout_page_ready(pages-1));
}

static void product_identity(const char *path) {
    reader_session_t session={0};
    assert(reader_session_open(&session,path)==ESP_OK && book_chapter_count()==3);
    html_text_t legacy={0};
    assert(book_chapter_load_flow(0,&legacy)==ESP_OK && legacy.count==101 && (legacy.slice_blocks[57].end_flags&HTML_FLOW_BREAK));
    const size_t offset=legacy.slice_blocks[57].start;
    reader_chapter_request_t request={.offset=offset,.source_offset=SIZE_MAX};
    const reader_chapter_load_ops_t ops={.context=&session,.rect=dense_body,.px=34,.load_slice=identity_apply};
    const unsigned reads=flat_source_reads;
    arena_peak=0;
    assert(reader_controller_load_chapter(&session,&request,&ops).state==READER_LOAD_READY);
    const size_t full_peak=arena_peak, pages=book_layout_page_count();
    assert(pages>2);
    assert(flat_source_reads==reads && session.identity && !session.slice && !session.slice_meta.len);
    assert(book_layout_uses_native(session.position.page) && book_layout_slice_has_legacy_coordinates());
    assert(session.content.len==legacy.len && !memcmp(session.content.utf8,legacy.utf8,legacy.len));
    uint32_t old=UINT32_MAX,local=UINT32_MAX;
    assert(book_layout_slice_legacy_offset((uint32_t)offset,&old) && old==offset);
    assert(book_layout_slice_local_offset(old,&local) && local==offset);
    assert(session.position.page==book_layout_page_for_offset(offset));
    check_neighbor(&session,pages);
    const size_t reads_before_seek=flat_source_reads;
    size_t known=SIZE_MAX;
    assert(book_chapter_prose_landing(0,NULL,SIZE_MAX,&known)==ESP_OK && known==legacy.len);
    const reader_proportional_seek_t seek={.start=42,.end=42+(uint32_t)legacy.len,.target=42+(uint32_t)offset};
    reader_chapter_request_t proportional={.source_offset=SIZE_MAX,.seek=&seek};
    assert(reader_controller_load_chapter(&session,&proportional,&ops).state==READER_LOAD_READY_CLEAR_TOC);
    assert(session.identity && !session.slice_meta.len && session.position.page==book_layout_page_for_offset(offset));
    proportional.last=true;
    assert(reader_controller_load_chapter(&session,&proportional,&ops).state==READER_LOAD_READY_CLEAR_TOC);
    assert(session.identity && session.position.page==pages-1 && book_layout_page_ready(pages-1) && flat_source_reads==reads_before_seek);
    html_text_t old_target={0};
    size_t exact=SIZE_MAX;
    assert(book_chapter_load_flow_target(0,"p090",SIZE_MAX,&exact,&old_target)==ESP_OK && exact==legacy.slice_blocks[91].start);
    html_text_free(&old_target);
    const reader_chapter_request_t anchored={.anchor="p090",.source_offset=SIZE_MAX};
    assert(reader_controller_load_chapter(&session,&anchored,&ops).state==READER_LOAD_READY);
    assert(session.identity && session.position.page==book_layout_page_for_offset(exact) && flat_source_reads==reads);
    const reader_chapter_request_t raw_entry={.source_offset=sizeof("<html><body>")-1u};
    assert(reader_controller_load_chapter(&session,&raw_entry,&ops).state==READER_LOAD_READY);
    assert(session.identity && !session.position.page && flat_source_reads==reads);
    size_t missing=92;
    assert(book_chapter_prose_landing(0,"missing",SIZE_MAX,&missing)==ESP_ERR_NOT_FOUND && missing==92);
    const uint32_t generation=book_layout_generation();
    const size_t resident=psram;
    assert(identity_apply(&session,1,BOOK_LAYOUT_IDENTITY_SLICE,NULL,0,NULL,false)==ESP_ERR_NOT_SUPPORTED);
    // 编号标题由换行和内联节点拼成；没有 h 标签也不得作为普通正文提交。/ A numbered title assembled across a break and inline nodes is not plain prose even without an h tag.
    html_text_t numbered={0};
    assert(book_chapter_load_flow(2,&numbered)==ESP_OK && strstr(numbered.utf8,"\nChapter 2\n"));
    assert(book_source_verify_projection(reader_session_document(&session),2,numbered.utf8,numbered.len,NULL,NULL)==ESP_ERR_NOT_SUPPORTED);
    assert(identity_apply(&session,2,BOOK_LAYOUT_IDENTITY_SLICE,NULL,0,NULL,false)==ESP_ERR_NOT_SUPPORTED);
    html_text_free(&numbered);
    assert(session.identity && !session.position.chapter && generation==book_layout_generation() && psram==resident);
    re_doc_t bad=*reader_session_document(&session);
    re_doc_ops_t bad_ops=*bad.ops;
    compat_fixture_stream=bad_ops.stream; bad_ops.stream=bad_compat_crc; bad.ops=&bad_ops;
    html_text_t discarded={0};
    size_t untouched=SIZE_MAX;
    assert(book_layout_build_slice(&bad,0,BOOK_LAYOUT_IDENTITY_SLICE,NULL,NULL,offset,dense_body,34,&discarded,&untouched)==ESP_ERR_INVALID_CRC);
    arena_fault=arena_calls;
    assert(identity_apply(&session,0,BOOK_LAYOUT_IDENTITY_SLICE,NULL,offset,NULL,false)==ESP_ERR_NO_MEM);
    arena_fault=SIZE_MAX;
    assert(!discarded.utf8 && untouched==SIZE_MAX && generation==book_layout_generation() && psram==resident);
    size_t page=SIZE_MAX;
    book_layout_set_vertical(true);
    assert(reader_controller_reflow_at(&session,dense_body,42,offset,&page));
    assert(session.identity && page==book_layout_page_for_offset(offset));
    reader_session_release_layout(&session);
    assert(reader_session_build_layout(&session,&session.content,dense_body,42) && book_layout_slice_is_identity());
    book_layout_set_vertical(false);
    reader_session_close(&session);
    assert(reader_session_open(&session,path)==ESP_OK);
    arena_single_limit=20u*1024u;
    assert(reader_controller_load_chapter(&session,&request,&ops).state==READER_LOAD_READY);
    assert(session.identity && session.position.page==book_layout_page_for_offset(offset) && flat_source_reads==reads);
    arena_single_limit=SIZE_MAX;
    const size_t tail=book_layout_page_start_offset(pages-1);
    memset(frames,0xff,sizeof(frames));
    book_layout_draw_page(frames[0],pages-1,dense_body,34);
    reader_session_close(&session);
    assert(reader_session_open(&session,path)==ESP_OK);
    const size_t before_index=arena_calls;
    size_t denied=0;
    // 只拒一个封页申请，找出确实进入索引重放的候选；其他 OOM 不可误计为成功。/ Deny one allocation and verify that only an actual indexed page counts as recovery.
    for (size_t i=0;i<full_peak/RE_ARENA_BLOCK_SMALL+8u;++i) {
        arena_fault=arena_calls+i;
        esp_err_t err=identity_apply(&session,0,BOOK_LAYOUT_IDENTITY_SLICE,NULL,0,NULL,true);
        arena_fault=SIZE_MAX;
        if (err==ESP_OK && !book_layout_page_ready(0)) { denied=i+1; break; }
        reader_session_release_layout(&session);
    }
    assert(denied && arena_calls>before_index);
    assert(session.identity && !session.slice_meta.len && flat_source_reads==reads);
    assert(book_layout_page_count()==pages && session.position.page==pages-1 && book_layout_page_ready(pages-1));
    assert(book_layout_page_start_offset(pages-1)==tail);
    book_layout_draw_page(frames[1],pages-1,dense_body,34);
    assert(!memcmp(frames[0],frames[1],FRAME));
    const uint32_t sealed=book_layout_generation();
    arena_denied=true;
    assert(!book_layout_prepare_page(0) && book_layout_page_ready(pages-1) && book_layout_generation()==sealed);
    arena_denied=false;
    assert(book_layout_prepare_page(0) && book_layout_page_ready(0) && flat_source_reads==reads);
    reader_session_close(&session);
    html_text_free(&legacy);
    assert(!psram);
    puts("PASS: direct EPUB identity under 20 KiB fragmentation; native index recovers page retention OOM without flat reads and rolls back failed replay");
}

typedef struct { char bytes[512]; size_t len; } note_text_t;

static esp_err_t collect_note_text(void *ctx,const re_page_t *page,const re_paint_cmd_t *c) {
    if (c->kind!=RE_PAINT_TEXT_RUN || c->flags&RE_PAINT_GENERATED_HYPHEN) return ESP_OK;
    note_text_t *out=ctx;
    const re_dom_t *dom=re_page_dom(page);
    const char *text=re_dom_text(dom,c->node);
    if (!text) return ESP_ERR_INVALID_STATE;
    if (c->flags&RE_PAINT_COLLAPSED_SPACE) { text=" "; }
    else text+=c->offset;
    const size_t n=(c->flags&RE_PAINT_COLLAPSED_SPACE)?1u:c->length;
    if (n>=sizeof(out->bytes)-out->len) return ESP_ERR_INVALID_SIZE;
    memcpy(out->bytes+out->len,text,n);
    out->len+=n;
    out->bytes[out->len]=0;
    return ESP_OK;
}

static void product_icon_notes(const char *path) {
    reader_session_t session={0};
    html_text_t body={0};
    assert(reader_session_open(&session,path)==ESP_OK && book_chapter_load_flow(1,&body)==ESP_OK);
    assert(body.link_count==3 && body.image_count==2);
    const re_doc_t *doc=reader_session_document(&session);
    const reader_native_fonts_t fonts={0};
    for (unsigned mode=0;mode<4;++mode) {
        book_layout_set_vertical(mode&1);
        book_layout_set_images_visible(!(mode&2));
        book_layout_set_book_styles(!(mode&2));
        assert(reader_session_build_layout_at(&session,&body,1,dense_body,34));
        assert(book_layout_page_count()==1 && !book_layout_page_image_count(0));
        bool seen[2]={0};
        for (int y=dense_body.y;y<dense_body.y+dense_body.height;y+=4)
            for (int x=dense_body.x;x<dense_body.x+dense_body.width;x+=4) {
                int hit=book_layout_link_at(0,x,y);
                if (hit==0 || hit==1) seen[hit]=true;
            }
        for (int i=0;i<2;++i) {
            reader_footnote_ui_t ui={0};
            assert(seen[i] && note_from_projection(&ui,doc,&body,1,i,11,W,H,!(mode&2),false,&fonts,NULL));
            assert(ui.count==1 && ui.landing.fragment==(i?1:2));
            note_text_t text={0}; re_paint_cursor_t cursor; bool done=false;
            re_paint_begin(ui.pages[0],&cursor);
            assert(re_paint_replay(&cursor,UINT32_MAX,collect_note_text,&text,&done)==ESP_OK && done);
            assert(!strcmp(text.bytes,i?"Local note.":"Remote note."));
            reader_footnote_ui_close(&ui);
            // 过时索引不可弹出别处的注释。/ A stale index must not open a different note.
            const reader_session_t view={.content=body};
            re_note_marker_t stale;
            assert(reader_session_note_marker(&view,i,&stale));
            ++stale.icon_source;
            assert(!reader_footnote_ui_open_marker(&ui,doc,&stale,1,11,W,H,BOOK_READER_PX_DEFAULT,true,false,&fonts,NULL));
        }
    }
    reader_session_close(&session); html_text_free(&body); assert(!psram);
    puts("PASS: MOBI icon hits and exact local/remote note text in both axes, including hidden art");
}

static void product_compat_note(const char *path) {
    reader_session_t session={0};
    assert(reader_session_open(&session,path)==ESP_OK);
    size_t fragment=book_kind()==BOOK_KIND_EPUB?0:1;
    html_text_t old={0};
    assert(book_chapter_load_flow(fragment,&old)==ESP_OK);
    const re_doc_t *doc=reader_session_document(&session);
    reader_footnote_ui_t ui={0};
    const reader_native_fonts_t fonts={0};
    const size_t resident=psram;
    const bool epub=book_kind()==BOOK_KIND_EPUB;
    static const char *const epub_text[]={"An unstyled paragraph note.","Resource-only note.","Image note.",
        NULL,NULL,NULL,"你好呀",NULL,NULL};
    static const char *const mobi_text[]={"A readable footnote.","Cross-segment MOBI footnote."};
    static const char *const kf8_text[]={"A readable KF8 footnote.","Cross-chapter KF8 pos footnote.","Cross-chapter part HTML footnote."};
    unsigned opened=0;
    if (epub) assert(old.link_count==sizeof(epub_text)/sizeof(*epub_text));
    for (size_t i=0;i<old.link_count;++i) {
        const char *expected=epub?epub_text[i]:book_kind()==BOOK_KIND_MOBI?
            (i<sizeof(mobi_text)/sizeof(*mobi_text)?mobi_text[i]:NULL):
            (i<sizeof(kf8_text)/sizeof(*kf8_text)?kf8_text[i]:NULL);
        bool result=note_from_projection(&ui,doc,&old,(uint16_t)fragment,(int)i,
            11,W,H,true,false,&fonts,NULL);
        const html_link_t *link=&old.links[i];
        if (result!=!!expected) fprintf(stderr,"note mismatch %s link %.*s: %d != %d\n",path,(int)link->href_len,
            old.strings+link->href,result,!!expected);
        assert(result==!!expected);
        if (result) {
            ++opened;
            assert(reader_footnote_ui_active(&ui,11) && ui.count);
            assert(ui.sheet.height<H/2 && ui.sheet.y+ui.sheet.height==H);
            memset(frames[0],0xff,FRAME);
            reader_footnote_ui_paint(&ui,frames[0]);
            bool ink=false;
            for (size_t at=0;at<FRAME && !ink;++at) ink=frames[0][at]!=0xff;
            assert(ink);
            note_text_t text={0};
            re_paint_cursor_t cursor;
            re_paint_begin(ui.pages[0],&cursor);
            bool done=false;
            assert(re_paint_replay(&cursor,UINT32_MAX,collect_note_text,&text,&done)==ESP_OK && done);
            if (!strstr(text.bytes,expected)) fprintf(stderr,"note text %s: '%s', wanted '%s'\n",path,text.bytes,expected);
            assert(strstr(text.bytes,expected) && !strstr(text.bytes,"hidden text"));
            reader_footnote_ui_close(&ui);
        }
        assert(psram==resident);
    }
    assert(opened==(epub?4u:book_kind()==BOOK_KIND_MOBI?2u:3u));
    for (int invalid=-1;invalid<=(int)old.link_count;invalid+=(int)old.link_count+1)
        assert(!note_from_projection(&ui,doc,&old,(uint16_t)fragment,invalid,
            11,W,H,true,false,&fonts,NULL));
    const size_t strings=old.strings_len;
    old.strings_len=1;
    assert(!note_from_projection(&ui,doc,&old,(uint16_t)fragment,0,11,W,H,true,false,&fonts,NULL));
    old.strings_len=strings;
    // 拒绝纯原生注释的任一次 Arena 准入；失败不得发布弹层或遗留借用。
    // Fault every native note arena grant; failure must not publish a sheet or leak a borrow.
    const size_t before=arena_calls;
    assert_native_compat_note(doc,&old,(uint16_t)fragment,0);
    const size_t calls=arena_calls-before;
    assert(calls>2);
    for (size_t i=0;i<calls;++i) {
        arena_fault=arena_calls+i;
        const bool ready=note_from_projection(&ui,doc,&old,(uint16_t)fragment,0,11,W,H,true,false,&fonts,NULL);
        arena_fault=SIZE_MAX;
        assert(ready==reader_footnote_ui_active(&ui,11));
        if (!ready) assert(psram==resident && !ui.target.blocks && !ui.layout.blocks);
        reader_footnote_ui_close(&ui);
        assert(psram==resident);
    }
    html_text_free(&old);
    reader_session_close(&session);
    assert(!psram);
    puts("PASS: fallback hot zones resolve real EPUB/MOBI6/KF8 targets through native DOM and paint without legacy extraction");
}

static void product_dense_admission(const char *path) {
    reader_session_t session={0};
    html_text_t flat={0};
    const bool oversized=strstr(path,"oversized-admission.epub")!=NULL;
    extern size_t gallery_heap_limit;
    if (oversized) gallery_heap_limit=2u*1024u*1024u;
    assert(reader_session_open(&session,path)==ESP_OK);
    const bool epub=book_kind()==BOOK_KIND_EPUB;
    assert(book_chapter_count()==(epub?2u:1u));
    if (oversized) {
        char title[64];
        assert(book_chapter_byte_offset(1)>5u*1024u*1024u);
        assert(book_chapter_title(0,title,sizeof(title))==ESP_OK && !strcmp(title,"Opening line."));
    }
    assert(reader_controller_requires_slices(0)==oversized && !reader_controller_legacy_slice_candidate(0));
    assert(book_chapter_load_flow(0,&flat)==ESP_ERR_INVALID_SIZE && !flat.utf8);
    const reader_chapter_load_ops_t ops={.context=&session,.rect=dense_body,.px=34,
        .proportional_images=true,.load_slice=dense_slice};
    reader_chapter_request_t r={.source_offset=SIZE_MAX};
    assert(reader_controller_load_chapter(&session,&r,&ops).state==READER_LOAD_READY);
    assert(session.sliced && session.slice==0 && strstr(session.content.utf8,"Opening line.") &&
        book_layout_uses_native(0) && book_layout_page_ready(0));
    const uint32_t generation=book_layout_generation();
    const size_t resident=psram;
    r.offset=100u;
    const reader_load_result_t unsupported=reader_controller_load_chapter(&session,&r,&ops);
    assert(unsupported.state==(oversized?READER_LOAD_TARGET_FAILED:READER_LOAD_READ_FAILED) &&
        unsupported.error==(oversized?ESP_ERR_NOT_FOUND:ESP_ERR_INVALID_SIZE) &&
        generation==book_layout_generation() && psram==resident);
    r.offset=0;
    if (epub) {
        r.chapter=1;
        const reader_load_result_t corrupt=reader_controller_load_chapter(&session,&r,&ops);
        assert(corrupt.state==READER_LOAD_READ_FAILED && corrupt.error==ESP_ERR_INVALID_CRC &&
            generation==book_layout_generation() && psram==resident && session.position.chapter==0);
        r.chapter=0;
    }
    const unsigned before_exact=flat_source_reads;
    r.anchor="absent";
    const reader_load_result_t absent=reader_controller_load_chapter(&session,&r,&ops);
    assert(absent.state==READER_LOAD_TARGET_FAILED && absent.error==ESP_ERR_NOT_FOUND &&
        generation==book_layout_generation() && psram==resident && flat_source_reads==before_exact);
    r.anchor="end";
    assert(reader_controller_load_chapter(&session,&r,&ops).state==READER_LOAD_READY && flat_source_reads==before_exact);
    assert(session.slice>0 && book_layout_page_ready(session.position.page));
    re_xpointer_t exact;
    assert(reader_controller_exact_target(reader_session_document(&session),0,"end",SIZE_MAX,&exact));
    size_t at=SIZE_MAX;
    assert(book_layout_native_landing(&exact,0,&at) && at<session.content.len &&
        !strncmp(session.content.utf8+at,"Exact ending.",13));
    const size_t end_page=session.position.page;
    const uint32_t end_slice=session.slice;
    r.anchor=NULL; r.saved=&exact; r.offset=101u;
    assert(reader_controller_load_chapter(&session,&r,&ops).state==READER_LOAD_READY &&
        session.slice==end_slice && session.position.page==end_page && flat_source_reads==before_exact);
    r.saved=NULL; r.offset=0; r.last=true;
    assert(reader_controller_load_chapter(&session,&r,&ops).state==READER_LOAD_READY &&
        session.slice==end_slice && session.position.page+1==book_layout_page_count());
    const book_kind_t kind=book_kind();
    reader_session_close(&session);
    assert(!psram);
    if (oversized) {
        // 重新开同一本，结构续读独立于旧整章正文和旧字节影子。
        // Reopen the same book; structural resume does not depend on flat text or its byte shadow.
        assert(reader_session_open(&session,path)==ESP_OK && reader_controller_requires_slices(0));
        r.last=false;r.saved=&exact;r.offset=101u;
        assert(reader_controller_load_chapter(&session,&r,&ops).state==READER_LOAD_READY &&
            session.slice==end_slice && session.position.page==end_page);
        reader_session_close(&session);
        assert(!psram);
        printf("5 MiB text EPUB: Arena peak %zu B, single heap request limited to %zu B\n",arena_peak,gallery_heap_limit);
        gallery_heap_limit=SIZE_MAX;
    }
    printf("PASS: dense %s opens, resumes and lands without a flat shadow; rejected targets preserve the page\n",
           oversized?"5 MiB EPUB":epub?"EPUB":kind==BOOK_KIND_MOBI?"MOBI6":"KF8");
}

static void oversized_spine_policy(const char *path,bool comic) {
    reader_session_t session={0};
    const esp_err_t err=reader_session_open(&session,path);
    if (comic) assert(err==ESP_ERR_INVALID_SIZE && !reader_session_has_source(&session));
    else {
        assert(err==ESP_OK && book_chapter_count()==1 && reader_controller_requires_slices(0));
        const reader_chapter_load_ops_t ops={.context=&session,.rect=dense_body,.px=34,
            .proportional_images=true,.load_slice=dense_slice};
        const reader_chapter_request_t first={.source_offset=SIZE_MAX};
        assert(reader_controller_load_chapter(&session,&first,&ops).state==READER_LOAD_READY && session.sliced);
        assert(strstr(session.content.utf8,"Opening line."));
    }
    reader_session_close(&session);
    assert(!psram);
    puts(comic?"PASS: oversized comic keeps old admission limit":"PASS: emergency spine admits and streams the oversized text entry");
}

// 每次直接打开末尾 CSS 规则命中的章节，强制整块申请失败，再次关书检查无残留。
// Cold-open a chapter using a late CSS face, force contiguous allocation failure and check teardown on every pass.
static void product_chunked_face(const char *fixture) {
    extern size_t gallery_heap_limit, gallery_free;
    const EpdRect rect={56,64,572,1060};
    book_layout_set_book_styles(true);
    // 整块、碎片原块、快速压缩和低水位 DEFLATE 应生成相同帧。
    // Compare contiguous, fragmented raw, fast-packed and low-budget DEFLATE frames.
    for(int pass=0;pass<4;++pass){
        reader_session_t session={0};
        assert(reader_session_open(&session,fixture)==ESP_OK);
        book_epub_t *book=reader_session_document(&session)->state;
        book_epub_set_fonts_enabled(book,true);
        html_text_t text={0};
        if(pass==2){
            // 首次预算不足时不锁死槽位，同一会话恢复内存后必须能重新匹配。
            // An initial budget miss must not prevent matching again in the same session.
            gallery_free=4u*1024u*1024u;
            assert(book_chapter_load_flow(0,&text)==ESP_OK && !book_epub_font_family(book,1));
            html_text_free(&text);
        }
        gallery_free=(pass==2?7u:pass==3?5u:24u)*1024u*1024u;
        if(pass)gallery_heap_limit=1024u*1024u;
        assert(book_chapter_load_flow(0,&text)==ESP_OK);
        gallery_heap_limit=SIZE_MAX;gallery_free=24u*1024u*1024u;
        const char *name=book_epub_font_family(book,1);
        assert(name && !strcmp(name,"LateFace") && ttf_font_slot_ready(1));
        assert(reader_session_build_layout_at(&session,&text,0,rect,40) && book_layout_prepare_page(0));
        uint8_t *frame=frames[pass!=0];
        memset(frame,255,FRAME);book_layout_draw_page(frame,0,rect,40);
        if(pass)assert(!memcmp(frames[0],frames[1],FRAME));
        reader_session_release_layout(&session);html_text_free(&text);reader_session_close(&session);
        assert(!ttf_font_slot_ready(1) && !psram);
    }
    // 字库子集不含这些符号；补形必须各有墨迹，且空、实心菱形不可退成相同的缺字框。
    // The subset lacks these symbols. Require ink and distinguish hollow/solid diamonds from identical tofu.
    const char *symbols[]={"◇","◆","─","━","═","✦","✧","Ⅰ","Ⅷ","Ⅸ"};
    for(size_t i=0;i<sizeof(symbols)/sizeof(*symbols);++i){
        uint8_t *frame=frames[i%2];memset(frame,255,FRAME);
        int em=ttf_em_px(48);
        assert(ttf_text_width_px(48,symbols[i])==em);
        ttf_draw_text_px(frame,100,120,48,symbols[i],EPD_DRAW_ALIGN_LEFT,0,15);
        size_t ink=0;
        for(size_t k=0;k<FRAME;++k)ink+=frame[k]!=255;
        assert(ink && (!i || memcmp(frames[0],frames[1],FRAME)));
    }
    ttf_font_chunks_t *incomplete=ttf_font_chunks_begin(8192,0);
    uint8_t one[4096]={0,1,0,0};
    assert(incomplete && ttf_font_chunks_push(incomplete,one,sizeof(one)));
    assert(ttf_font_chunks_finish(incomplete,"incomplete")<0 && !ttf_font_slot_ready(1));
    ttf_font_unload();
}

int main(int argc,char **argv){
    setvbuf(stdout,NULL,_IOLBF,0);
    assert((argc==2 || argc==3 || argc==4 || argc==61) && ttf_font_open_builtin()==ESP_OK);
    if(argc==3 && !strcmp(argv[2],"chunked-face")){product_chunked_face(argv[1]);return 0;}
    if (argc==4) {
        const bool record=!strcmp(argv[2],"palm-record"),toc=!strcmp(argv[2],"palm-reject-toc");
        const bool admit=record || !strcmp(argv[2],"palm-identity");
        assert(admit || toc || !strcmp(argv[2],"palm-reject"));
        product_palm_identity(argv[1],admit,toc,record,(size_t)strtoul(argv[3],NULL,10));
        return 0;
    }
    if (argc==3) {
        if (!strcmp(argv[2],"icon-notes")) product_icon_notes(argv[1]);
        else if (!strcmp(argv[2],"compat-note")) product_compat_note(argv[1]);
        else if (!strcmp(argv[2],"admitted-replay") || !strcmp(argv[2],"admitted-author")) {
            const bool authored=!strcmp(argv[2],"admitted-author");
            product_admitted_replay(argv[1],authored);
            if (authored) product_no_old_paging();
        }
        else if (!strcmp(argv[2],"identity-links")) product_identity_links(argv[1]);
        else if (!strcmp(argv[2],"identity-comic")) product_identity_comic(argv[1]);
        else if (!strcmp(argv[2],"identity")) product_identity(argv[1]);
        else if (!strcmp(argv[2],"streaming-identity")) product_streaming_identity(argv[1]);
        else if (!strcmp(argv[2],"slice-reflow")) product_slice_reflow(argv[1]);
        else if (!strcmp(argv[2],"slice-history")) product_compatible_slices(argv[1]);
        else if (!strcmp(argv[2],"streamed-history") || !strcmp(argv[2],"streamed-medium"))
            product_streamed_history(argv[1],!strcmp(argv[2],"streamed-medium"));
        else if (!strcmp(argv[2],"streamed-links") || !strcmp(argv[2],"streamed-links-reject"))
            product_streamed_links(argv[1],!strcmp(argv[2],"streamed-links-reject"),false);
        else if (!strcmp(argv[2],"streamed-art") || !strcmp(argv[2],"streamed-art-reject"))
            product_streamed_links(argv[1],!strcmp(argv[2],"streamed-art-reject"),true);
        else if (!strcmp(argv[2],"streamed-notes") || !strcmp(argv[2],"streamed-notes-reject"))
            product_streamed_notes(argv[1],!strcmp(argv[2],"streamed-notes-reject"));
        else if (!strcmp(argv[2],"streamed-heading")) product_streamed_heading(argv[1]);
        else if (!strcmp(argv[2],"segmented-mobi") || !strcmp(argv[2],"segmented-reject"))
            product_segmented_mobi(argv[1],!strcmp(argv[2],"segmented-reject"));
        else if (!strncmp(argv[2],"palm-raster-",12)) product_palm_rasters(argv[1],argv[2]+12);
        else if (!strcmp(argv[2],"palm-filepos") || !strcmp(argv[2],"palm-filepos-reject") || !strcmp(argv[2],"palm-filepos-compact"))
            product_streamed_palm_links(argv[1],!strcmp(argv[2],"palm-filepos-reject"),!strcmp(argv[2],"palm-filepos-compact"));
        else if (!strcmp(argv[2],"segmented-corrupt")) product_segmented_corrupt(argv[1]);
        else if (!strcmp(argv[2],"dense-admission")) product_dense_admission(argv[1]);
        else if (!strcmp(argv[2],"oversized-emergency")) oversized_spine_policy(argv[1],false);
        else if (!strcmp(argv[2],"oversized-comic")) oversized_spine_policy(argv[1],true);
        else if (!strcmp(argv[2],"palm-proof-fallback")) product_palm_flow_fallback(argv[1]);
        else if (!strcmp(argv[2],"hybrid-pressure")) product_hybrid_pressure(argv[1],false);
        else if (!strcmp(argv[2],"hybrid-art-pressure")) product_hybrid_pressure(argv[1],true);
        else if (!strcmp(argv[2],"hybrid-reordered-art")) product_reject_reordered_hybrid_art(argv[1]);
        else if (!strcmp(argv[2],"palmdoc-pressure")) product_palmdoc_pressure(argv[1]);
        else if (!strcmp(argv[2],"palmdoc-nul")) product_palmdoc_nul(argv[1]);
        else if (!strcmp(argv[2],"txt-toc")) product_txt_toc(argv[1]);
        else if (!strcmp(argv[2],"fragmented-layout")) product_fragmented_layout(argv[1]);
        else if (!strcmp(argv[2],"fragmented-recovery")) product_fragmented_recovery(argv[1]);
        else { assert(!strcmp(argv[2],"authored")); product_authored_art_pressure(argv[1]); }
        ttf_font_unload(); return 0;
    }
    if (argc==2) { product_many_art_pressure(argv[1]); ttf_font_unload(); return 0; }
    body_spacing(argv[1]);
    compatible_hidden_range(argv[56]);
    compatible_linked(argv[57]);
    compatible_linked(argv[58]);
    compatible_art(argv[59]);
    compatible_art(argv[60]);
    product_structural_navigation();
    product_encodings(argv[2]);
    product_flat_legacy(argv[1],argv[2]);
    product_styled_legacy(argv[1],argv[2]);
    product_markup_pressure(argv[2],true,false);
    product_markup_pressure(argv[2],false,false);
    product_markup_pressure(argv[2],false,true);
    product_markup_pressure(argv[2],true,true);
    product_legacy_heading(argv[2]);
    product_heading_links(argv[2]);
    product_legacy_art(argv[2]);
    product_legacy_art_heading(argv[2],argv[1]);
    product_legacy_links(argv[2]);
    product_projected_title_note(argv[2]);
    product_linked_raster(argv[2]);
    product_legacy_face(argv[2]);
    product_legacy_front_matter(argv[2]);
    product_hybrid(argv+3);
    product_kindle_assets(argv+11);
    product_kindle_local_links(argv+15);
    product_kindle_shifted_spine(argv+24);
    product_kindle_grouped_spine(argv+26);
    product_kindle_grouped_links(argv+36);
    product_kindle_merged_spine(argv+40);
    product_kindle_remote_links(argv+49);
    pixels(photo,360,58,1);pixels(note_icon,20,20,2);pixels(portrait,73,48,3);
    re_chapter_t ch={0};re_doc_t doc={.ops=&ops,.state=(void *)sample,.format=RE_DOC_EPUB};
    reader_native_fonts_t fonts={.tracking=1,.antialias=true};
    re_chapter_options_t o={.style={.book_style=true,.font_px=32,.heading_theme=2,.antialias=true},
        .geometry={.width=W,.height=H,.left=64,.top=64,.right=64,.bottom=64},
        .metrics={.ctx=&fonts,.glyph=reader_native_glyph,.vertical_advance=reader_native_vertical_advance}};
    assert(re_chapter_load(&ch,&doc,0,RE_CHAPTER_WHOLE,&o)==ESP_OK);
    gallery_state_t result={0};
    const re_page_t *page=re_chapter_page(&ch,0);assert(page);
    paint(page,fonts,&result,4096,2,0);
    assert(result.images>=4&&result.glyphs>250&&result.emphasis);
    save(argv[1],"horizontal",frames[0]);
    const re_dom_t *dom=re_chapter_dom(&ch);
    re_note_result_t note={0};
    assert(re_footnote_resolve(dom,0,"text.xhtml",re_dom_find_id(dom,"ref",3),NULL,NULL,&note)==ESP_OK&&note.kind==RE_LINK_NOTE);
    re_layout_geometry_t g=o.geometry;g.height=330;g.top=32;
    note_ctx_t n={argv[1],fonts,&result};
    assert(re_layout_h(note.view.dom,re_chapter_styles(&ch),0,&note.view,&g,&o.metrics,note_page,&n)==ESP_OK);
    doc.state=(void *)"<h1><span>第十二章</span> 远方来信</h1><p>远方的信在雨后送到。</p>";
    o.style.heading_px=48;
    for(unsigned theme=1;theme<=RE_HEADING_DIAMOND;++theme){
        o.style.heading_theme=(uint8_t)theme;
        assert(re_chapter_load(&ch,&doc,0,RE_CHAPTER_WHOLE,&o)==ESP_OK);
        paint(re_chapter_page(&ch,0),fonts,&result,16,2,0);
        char label[16];snprintf(label,sizeof(label),"theme-%u",theme);save(argv[1],label,frames[0]);
    }
    doc.state=(void *)sample;o.style.heading_px=0;
    o.style.book_style=false;o.style.heading_theme=0;
    assert(re_chapter_load(&ch,&doc,0,RE_CHAPTER_WHOLE,&o)==ESP_OK);
    paint(re_chapter_page(&ch,0),fonts,&result,16,1,0);
    save(argv[1],"book-style-off",frames[0]);
    doc.state=(void *)vertical;o.vertical=true;o.style.book_style=true;
    assert(re_chapter_load(&ch,&doc,0,0,&o)==ESP_OK);
    paint(re_chapter_page(&ch,0),fonts,&result,17,2,0);
    save(argv[1],"vertical",frames[0]);
    o.vertical=false;doc.state=(void *)sample;o.geometry.hide_images=true;o.style.night=true;fonts.antialias=false;
    assert(re_chapter_load(&ch,&doc,0,RE_CHAPTER_WHOLE,&o)==ESP_OK);
    unsigned images=result.images;
    paint(re_chapter_page(&ch,0),fonts,&result,11,1,0);assert(result.images==images);
    for(size_t i=0;i<FRAME;++i)frames[0][i]=(uint8_t)~frames[0][i];
    save(argv[1],"night",frames[0]);
    unsigned white=0,black=0;
    for(size_t i=0;i<FRAME;++i){white+=frames[0][i]==255;black+=frames[0][i]==0;}
    assert(white>100&&black>1000);
    re_chapter_reset(&ch);product_plain(argv[1]);product_txt_borrow(argv[1]);product_markup(argv[1]);product_face();product_images(argv[1]); product_bleed();product_rich_note(argv[1]);product_native_note_positions();product_slices();product_deep_resume();product_dense_slices();ttf_font_unload();assert(!psram);
    printf("PASS: 684x1216 real TTF + 4bpp direct/budgeted replay identity, %u glyph cells with stable offsets, %u prepared image borrows\n",result.glyphs,result.images);
}
