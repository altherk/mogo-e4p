/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：只在打开或翻注时读书源；绘制只重放已封装的注释页。
 * English: Read document resources only on opening or changing note pages; paint replays sealed pages.
 */
#include "reader_footnote_ui.h"
#include "../reader_engine/re_html.h"
#include "../reader_engine/re_legacy_text.h"
#include "../reader_engine/re_zip.h"
#include "../book/book_kf8.h"
#include "../book/book_mobi_markup.h"
#include <string.h>
#ifdef ESP_PLATFORM
#include "ui/ui_kit.h"
#include "ui/ui_locale.h"
#endif

#define NOTE_LAYOUT_BYTES (1536u*1024u)
#define NOTE_ART_BYTES (448u*1024u)

struct reader_footnote_picture {
    reader_footnote_picture_t *next;
    uint32_t node;
    re_img_view_t pixels;
};

typedef struct {
    reader_footnote_ui_t *ui;
    const re_doc_t *doc;
    const re_dom_t *source;
    uint16_t fragment,legacy;
    const reader_footnote_art_t *io;
    bool compat,reverse_icon;
} reader_footnote_build_t;

void reader_footnote_ui_close(reader_footnote_ui_t *ui) {
    if (!ui) return;
    re_arena_reset(&ui->images); re_arena_reset(&ui->layout); re_arena_reset(&ui->target);
    memset(ui,0,sizeof(*ui));
}

static const char *path_at(const re_doc_t *doc,size_t fragment) {
    return doc && doc->ops && doc->ops->path ? doc->ops->path(doc->state,fragment) : NULL;
}
static esp_err_t feed_note(void *ctx,const uint8_t *bytes,size_t len) { return re_html_feed(ctx,bytes,len); }

// 从非书脊注释的目录解析，再相对原书脊目录打开；所有路径保持在同一包内。
// Resolve relative to the non-spine note directory, then rebase to the originating spine item without leaving the package.
static bool note_resource(const reader_footnote_ui_t *ui,const char *href,char relative[RE_ZIP_PATH_CAP]) {
    char canonical[RE_ZIP_PATH_CAP];
    if (!ui->origin_path || !re_zip_path_resolve(ui->resource_path,href,canonical)) return false;
    size_t common=0;
    for (size_t i=0;canonical[i] && canonical[i]==ui->origin_path[i];++i)
        if (canonical[i]=='/') common=i+1;
    size_t used=0;
    for (const char *p=ui->origin_path+common;*p;++p) if (*p=='/') {
        if (used+3>=RE_ZIP_PATH_CAP) return false;
        memcpy(relative+used,"../",3); used+=3;
    }
    for (const unsigned char *p=(const unsigned char *)canonical+common;*p;++p) {
        bool escape=*p=='%' || *p=='#';
        if (used+(escape?3u:1u)>=RE_ZIP_PATH_CAP) return false;
        if (escape) { memcpy(relative+used,*p=='%'?"%25":"%23",3); used+=3; }
        else relative[used++]=(char)*p;
    }
    relative[used]=0;
    return used!=0;
}
static size_t note_css_count(const void *ctx) { return re_doc_count(((const reader_footnote_build_t *)ctx)->doc); }
static esp_err_t note_css_stream(void *ctx,size_t frag,const char *href,size_t limit,re_doc_sink_fn sink,void *arg) {
    reader_footnote_build_t *b=ctx;
    char relative[RE_ZIP_PATH_CAP];
    if (!note_resource(b->ui,href,relative)) return ESP_ERR_NOT_FOUND;
    return re_doc_stream_resource(b->doc,frag,relative,limit,sink,arg);
}
static esp_err_t load_resource_target(reader_footnote_build_t *b,uint16_t origin,const char *href,const char *path,
    re_note_destination_t *out) {
    if (b->doc->format!=RE_DOC_EPUB) return ESP_ERR_NOT_FOUND;
    re_arena_init(&b->ui->target,RE_ARENA_BLOCK_SMALL,NOTE_LAYOUT_BYTES,RE_ARENA_READER_RESERVE);
    re_html_t *parser=re_html_begin(&b->ui->target,RE_FRAGMENT_HTML_DETECT);
    if (!parser) return ESP_ERR_NO_MEM;
    esp_err_t err=re_doc_stream_resource(b->doc,origin,href,512u*1024u,feed_note,parser);
    re_dom_t *dom=NULL;
    if (err==ESP_OK) err=re_html_finish(parser,&dom);
    if (err!=ESP_OK) return err;
    memcpy(b->ui->resource_path,path,strlen(path)+1);
    b->ui->origin_path=path_at(b->doc,origin);
    *out=(re_note_destination_t){.dom=dom,.path=b->ui->resource_path,.fragment=origin,.resource_only=true,.legacy_marker=b->compat};
    return ESP_OK;
}
static bool native_backlink(void *ctx,const char *href,uint32_t origin_source) {
    const reader_footnote_build_t *b=ctx;
    size_t fragment;
    uint32_t offset;
    return re_doc_link_target(b->doc,href,&fragment,&offset) && fragment==b->fragment && offset==origin_source;
}
static esp_err_t load_local_native(void *ctx,uint16_t origin,const char *href,re_note_destination_t *out) {
    reader_footnote_build_t *b=ctx;
    uint16_t fragment=origin;
    const re_dom_t *dom=b->source;
    uint32_t node=0;
    if (!b->io || !b->io->hybrid_target || !b->io->hybrid_target(b->doc,origin,href,&dom,&fragment,&node)) {
        dom=b->source; fragment=origin;
        node=re_footnote_local_native(b->doc,dom,fragment,href);
    }
    if (!node && b->io && b->io->hybrid_remote) {
        uint16_t legacy;
        uint32_t source;
        if (b->io->hybrid_remote(b->doc,origin,href,&fragment,&legacy,&source)) {
            re_dom_t *loaded=NULL;
            re_arena_init(&b->ui->target,RE_ARENA_BLOCK_SMALL,NOTE_LAYOUT_BYTES,RE_ARENA_READER_RESERVE);
            esp_err_t err=re_html_load(&b->ui->target,b->doc,fragment,&loaded);
            if (err!=ESP_OK) return err;
            node=re_dom_find_source_element(loaded,source);
            if (!node) return ESP_ERR_NOT_FOUND;
            dom=loaded; b->legacy=legacy;
        }
    }
    if (!node || !dom) return ESP_ERR_NOT_FOUND;
    *out=(re_note_destination_t){.dom=dom,.fragment=fragment,.node=node,
        .points_to_origin=native_backlink,.position_ctx=b};
    return ESP_OK;
}
static esp_err_t load_target(void *ctx,uint16_t origin,const char *href,re_note_destination_t *out) {
    reader_footnote_build_t *b=ctx;
    size_t native_fragment;
    uint32_t native_offset;
    bool positioned=re_doc_link_target(b->doc,href,&native_fragment,&native_offset);
    if (b->compat && !positioned && href[0]=='#') {
        if (b->doc->format==RE_DOC_MOBI6 && !strncmp(href,"#mobi-",6) && strlen(href+6)<=10) {
            char uri[20]="mobi-pos:";
            strcpy(uri+9,href+6);
            positioned=re_doc_link_target(b->doc,uri,&native_fragment,&native_offset);
        } else if (b->doc->format==RE_DOC_KF8 && !strncmp(href,"#kf8-",5)) {
            native_fragment=origin;
            positioned=book_mobi_number(href+5,strlen(href+5),&native_offset);
        }
    }
    if (positioned) {
        if (native_fragment>UINT16_MAX) return ESP_ERR_NOT_FOUND;
        re_html_slice_t picked={0};
        uint32_t node;
        esp_err_t err=re_html_find_slice(b->doc,native_fragment,NULL,native_offset,&b->ui->target,&picked,&node);
        if (err==ESP_OK) *out=(re_note_destination_t){.dom=picked.dom,.fragment=(uint16_t)native_fragment,.node=node,
            .points_to_origin=native_backlink,.position_ctx=b,.legacy_marker=b->compat,.reverse_icon=b->reverse_icon};
        return err;
    }
    const char *source=path_at(b->doc,origin);
    char wanted[RE_ZIP_PATH_CAP];
    size_t fragment=origin;
    if (b->compat && b->doc->format==RE_DOC_KF8 && *href!='#') {
        const char *hash=strchr(href,'#');
        if (!hash || !re_legacy_link_path(href,(size_t)(hash-href),wanted,sizeof(wanted)) ||
            !book_kf8_compat_part(wanted,&fragment) || fragment==origin || fragment>=re_doc_count(b->doc)) return ESP_ERR_NOT_FOUND;
    } else if (*href!='#') {
        if (!source || !re_zip_path_resolve(source,href,wanted)) return ESP_ERR_NOT_FOUND;
        size_t count=re_doc_count(b->doc);
        for (fragment=0;fragment<count && fragment<=UINT16_MAX;++fragment) {
            const char *path=path_at(b->doc,fragment);
            if (path && !strcmp(path,wanted)) break;
        }
        if (fragment>=count || fragment>UINT16_MAX) return load_resource_target(b,origin,href,wanted,out);
    }
    re_html_slice_t slice={0};
    uint32_t node=0;
    char anchor[RE_NOTE_ID_BYTES];
    esp_err_t err=strchr(href,'#')?(re_footnote_anchor(href,anchor)?
        re_html_find_slice(b->doc,fragment,anchor,UINT32_MAX,&b->ui->target,&slice,&node):ESP_ERR_NOT_FOUND):
        re_html_read_slice(b->doc,fragment,0,&b->ui->target,&slice);
    if (err==ESP_OK) *out=(re_note_destination_t){.dom=slice.dom,.path=path_at(b->doc,fragment),.fragment=(uint16_t)fragment,.node=node,.legacy_marker=b->compat};
    return err;
}
static re_glyph_metrics_t glyph(void *ctx,const re_style_t *s,uint32_t cp) {
    const reader_footnote_build_t *b=ctx;
    return reader_native_glyph(&b->ui->fonts,s,cp);
}
static bool dimensions(void *ctx,uint32_t node,const re_dom_image_t *pic,uint16_t *w,uint16_t *h) {
    (void)node;
    const reader_footnote_build_t *b=ctx;
    unsigned width=0,height=0;
    char relative[RE_ZIP_PATH_CAP];
    const char *src=pic->src;
    if (src && b->ui->resource_path[0]) {
        if (!note_resource(b->ui,src,relative)) return false;
        src=relative;
    }
    if (!b->io || !b->io->dimensions || !src || b->io->dimensions(b->fragment,src,&width,&height)!=ESP_OK ||
        !width || !height || width>UINT16_MAX || height>UINT16_MAX) return false;
    *w=(uint16_t)width; *h=(uint16_t)height;
    return true;
}
static esp_err_t keep_page(void *ctx,uint32_t index,const re_page_t *page) {
    reader_footnote_ui_t *ui=ctx;
    if (index>=READER_NOTE_PAGE_LIMIT) return ESP_ERR_INVALID_SIZE;
    esp_err_t err=re_page_clone(&ui->layout,page,&ui->pages[index]);
    if (err==ESP_OK) ui->count=index+1;
    return err;
}
static bool picture(void *ctx,const re_page_t *p,const re_paint_cmd_t *c,re_img_view_t *view) {
    (void)p;
    const reader_footnote_ui_t *ui=ctx;
    for (const reader_footnote_picture_t *item=ui->pictures;item;item=item->next) {
        if (item->node==c->node) { *view=item->pixels; return true; }
    }
    return false;
}
static esp_err_t prepare_one(void *ctx,const re_page_t *p,const re_paint_cmd_t *c) {
    reader_footnote_build_t *b=ctx;
    if ((c->kind!=RE_PAINT_INLINE_IMG && c->kind!=RE_PAINT_BLOCK_IMG) || c->box.w<=0 || c->box.h<=0) return ESP_OK;
    re_img_view_t found;
    if (picture(b->ui,p,c,&found)) return ESP_OK;
    re_dom_image_t image;
    if (!re_dom_image(re_page_dom(p),c->node,&image) || !image.src) return ESP_OK;
    const char *src=image.src;
    char relative[RE_ZIP_PATH_CAP];
    if (b->ui->resource_path[0]) {
        if (!note_resource(b->ui,src,relative)) return ESP_OK;
        src=relative;
    }
    re_img_key_t key={.width=(uint16_t)c->box.w,.height=(uint16_t)c->box.h};
    uint16_t stride=(uint16_t)((key.width+1u)/2u);
    size_t bytes=(size_t)stride*key.height;
    re_arena_mark_t mark=re_arena_mark(&b->ui->images);
    reader_footnote_picture_t *item=re_arena_alloc(&b->ui->images,sizeof(*item));
    uint8_t *pixels=item?re_arena_alloc(&b->ui->images,bytes):NULL;
    if (!pixels || b->io->decode(b->fragment,src,key,pixels,bytes,stride)!=ESP_OK) {
        re_arena_rewind(&b->ui->images,mark);
        return ESP_OK;
    }
    *item=(reader_footnote_picture_t){b->ui->pictures,c->node,{pixels,key.width,key.height,stride}};
    b->ui->pictures=item;
    return ESP_OK;
}
static void prepare_page(reader_footnote_ui_t *ui,const reader_footnote_art_t *io) {
    re_arena_reset(&ui->images);
    ui->pictures=NULL;
    if (!ui->allow_art || !io || !io->decode) return;
    re_arena_init(&ui->images,RE_ARENA_BLOCK_SMALL,NOTE_ART_BYTES,RE_ARENA_READER_RESERVE);
    reader_footnote_build_t b={.ui=ui,.fragment=ui->art_fragment,.io=io};
    re_paint_cursor_t cursor;
    re_paint_begin(ui->pages[ui->page],&cursor);
    bool done=false;
    (void)re_paint_replay(&cursor,UINT32_MAX,prepare_one,&b,&done);
}

static void note_geometry(reader_footnote_ui_t *ui,uint32_t generation,int width,int height,const reader_native_fonts_t *fonts) {
    ui->generation=generation;
    ui->fonts=*fonts;
    // 标题和底部操作区计入半屏上限，先按剩余高度分页。/ Include the header and controls in the half-screen pagination budget.
    const int cap=height/2;
    ui->sheet=(EpdRect){0,height-cap,width,cap};
    ui->body=(EpdRect){44,ui->sheet.y+84,width-88,cap-84-76};
    re_arena_init(&ui->layout,RE_ARENA_BLOCK_SMALL,NOTE_LAYOUT_BYTES,RE_ARENA_READER_RESERVE);
}
static esp_err_t note_bottom(void *ctx,const re_page_t *page,const re_paint_cmd_t *cmd) {
    (void)page;
    int *bottom=ctx;
    const int edge=cmd->box.y+cmd->box.h;
    if (edge>*bottom) *bottom=edge;
    return ESP_OK;
}
// 单页按已排好的图文收起多余空白；多页不随末页变高或变矮，按钮始终贴底。
// Trim only a single page using sealed text and image bounds. Keep multi-page sheets stable and controls bottom-aligned.
static void fit_single_note(reader_footnote_ui_t *ui) {
    re_paint_cursor_t cursor;
    re_paint_begin(ui->pages[0],&cursor);
    int bottom=0;
    bool done=false;
    if (re_paint_replay(&cursor,UINT32_MAX,note_bottom,&bottom,&done)!=ESP_OK || !done) return;
    const int trim=ui->body.height-bottom-12;
    if (trim<=0) return;
    ui->sheet.y+=trim;
    ui->sheet.height-=trim;
    ui->body.y+=trim;
    ui->body.height-=trim;
}
static bool layout_note(reader_footnote_build_t *b,const re_css_t *css,const re_note_view_t *view,uint16_t reader_px,bool book_styles) {
    reader_footnote_ui_t *ui=b->ui;
    // 排版前锁定正文的九成字号，防止原书样式或嵌套小字再次缩小注释。
    // Lock 90% of the reading size before pagination so CSS and nested small text cannot shrink notes again.
    const unsigned px=(reader_px*9u+5u)/10u;
    const uint16_t note_px=px<36?36:px>56?56:px;
    // 注释用阅读字体的实际字身加 20% 行距，不继承正文行距或字号自带的上下留白。
    // Use 20% leading on the reading face's em, independent of body spacing and raster padding.
    const int old=ttf_font_select(TTF_FONT_SLOT_SYSTEM);
    const re_css_prefs_t prefs={.book_style=book_styles,.force_size=true,.font_px=note_px,
        .body_em=ttf_em_px(note_px),.body_ascent=ttf_em_ascender_px(note_px),
        .line_percent=120,.antialias=ui->fonts.antialias};
    ttf_font_select(old);
    re_css_styles_t *styles=NULL;
    if (re_css_compute(&ui->layout,css,view->dom,&prefs,&styles)!=ESP_OK) return false;
    const re_layout_geometry_t box={.width=(uint16_t)ui->body.width,.height=(uint16_t)ui->body.height,
        .hide_images=!ui->allow_art,.english_hyphen=true};
    const re_layout_metrics_t metrics={.ctx=b,.glyph=glyph,.image=dimensions,.hyphen=b->io?b->io->hyphen:NULL};
    return re_layout_h(view->dom,styles,b->fragment,view,&box,&metrics,keep_page,ui)==ESP_OK && ui->count;
}

static re_link_kind_t open_note(reader_footnote_ui_t *ui,const re_doc_t *doc,const re_dom_t *dom,
    uint16_t fragment,uint16_t legacy,uint32_t link,uint32_t generation,int width,int height,uint16_t reader_px,bool book_styles,bool art,
    const reader_native_fonts_t *fonts,const reader_footnote_art_t *io,re_xpointer_t *landing,const re_note_marker_t *marker) {
    const bool compat=marker!=NULL;
    if (!ui || !fonts || !landing || width<300 || height<340 || width>4096 || height>4096) return RE_LINK_MISSING;
    reader_footnote_ui_close(ui);
    reader_footnote_build_t b={.ui=ui,.doc=doc,.source=dom,.fragment=fragment,.legacy=legacy,.io=io,.compat=compat,
        .reverse_icon=marker && marker->icon_source};
    re_note_result_t note;
    const bool hybrid=doc && doc->shadow;
    if (re_footnote_resolve(dom,fragment,path_at(doc,fragment),link,hybrid?load_local_native:load_target,&b,&note)!=ESP_OK) goto fail;
    // 样式用真实物理片段，回跳编码已验证的目标旧章（不一定是来源章）。
    // Style the physical destination and tag its verified legacy chapter, not necessarily the origin.
    const uint16_t physical=note.has_landing?note.landing.fragment:fragment;
    if (hybrid && (note.kind==RE_LINK_JUMP || note.kind==RE_LINK_NOTE) &&
        (!note.has_landing || !re_xpointer_pack_hybrid(&note.landing,b.legacy))) goto fail;
    if (note.kind!=RE_LINK_NOTE) {
        if (note.kind==RE_LINK_JUMP) *landing=note.landing;
        reader_footnote_ui_close(ui);
        return note.kind;
    }
    b.fragment=physical;
    ui->art_fragment=hybrid?b.legacy:b.fragment;
    ui->landing=note.landing;
    ui->allow_jump=note.has_landing;
    ui->plain=(compat || note.preview_marker) && !note.has_landing;
    ui->allow_art=art;
    note_geometry(ui,generation,width,height,fonts);
    re_arena_t rules;
    re_arena_init(&rules,RE_ARENA_BLOCK_SMALL,512u*1024u,RE_ARENA_READER_RESERVE);
    re_css_t *css=book_styles?re_css_create(&rules):NULL;
    if (css) {
        static const re_doc_ops_t css_ops={.count=note_css_count,.resource=note_css_stream};
        const re_doc_t rebased={.ops=&css_ops,.state=&b,.format=RE_DOC_EPUB};
        (void)re_css_add_dom(css,ui->resource_path[0]?&rebased:doc,b.fragment,note.view.dom);
    }
    bool ready=layout_note(&b,css,&note.view,reader_px,book_styles);
    re_arena_reset(&rules);
    if (!ready) goto fail;
    if (ui->count==1) fit_single_note(ui);
    prepare_page(ui,io);
    *landing=note.landing;
    return RE_LINK_NOTE;
fail:
    reader_footnote_ui_close(ui);
    return RE_LINK_MISSING;
}

re_link_kind_t reader_footnote_ui_open(reader_footnote_ui_t *ui,const re_doc_t *doc,const re_dom_t *dom,
    uint16_t fragment,uint16_t legacy,uint32_t link,uint32_t generation,int width,int height,uint16_t reader_px,bool book_styles,bool art,
    const reader_native_fonts_t *fonts,const reader_footnote_art_t *io,re_xpointer_t *landing) {
    return open_note(ui,doc,dom,fragment,legacy,link,generation,width,height,reader_px,book_styles,art,fonts,io,landing,NULL);
}

bool reader_footnote_ui_active(const reader_footnote_ui_t *ui,uint32_t generation) {
    return ui && ui->count && ui->generation==generation;
}
void reader_footnote_ui_paint(const reader_footnote_ui_t *ui,uint8_t *fb) {
    if (!ui || !fb || ui->page>=ui->count) return;
    reader_native_draw_t draw={.fb=fb,.x=ui->body.x,.y=ui->body.y,.fonts=&ui->fonts,.ctx=(void *)ui,.image=picture};
    const re_page_t *page=ui->pages[ui->page];
    re_paint_cursor_t cursor;
    re_paint_begin(page,&cursor);
    bool done=false;
    (void)re_paint_replay(&cursor,UINT32_MAX,reader_native_emit,&draw,&done);
}
EpdRect reader_footnote_ui_control(const reader_footnote_ui_t *ui,reader_footnote_action_t action) {
    if (!ui || action<READER_NOTE_PREVIOUS || action>READER_NOTE_JUMP ||
        (action==READER_NOTE_JUMP && !ui->allow_jump)) return (EpdRect){0};
    const int part=ui->sheet.width/(ui->allow_jump?3:2);
    const int x=part*(action-READER_NOTE_PREVIOUS);
    return (EpdRect){x,ui->sheet.y+ui->sheet.height-68,part,68};
}
reader_footnote_action_t reader_footnote_ui_hit(const reader_footnote_ui_t *ui,int x,int y) {
    if (!ui || !ui->count) return READER_NOTE_DISMISS;
    for (reader_footnote_action_t action=READER_NOTE_PREVIOUS;action<=READER_NOTE_JUMP;++action) {
        if ((action==READER_NOTE_PREVIOUS && !ui->page) ||
            (action==READER_NOTE_NEXT && ui->page+1>=ui->count)) continue;
        EpdRect r=reader_footnote_ui_control(ui,action);
        if (x>=r.x && x<r.x+r.width && y>=r.y && y<r.y+r.height) return action;
    }
    return READER_NOTE_DISMISS;
}
bool reader_footnote_ui_step(reader_footnote_ui_t *ui,int direction,const reader_footnote_art_t *io) {
    if (!ui || !ui->count || !direction || (direction<0 && !ui->page) ||
        (direction>0 && ui->page+1>=ui->count)) return false;
    if (direction<0) --ui->page; else ++ui->page;
    prepare_page(ui,io);
    return true;
}

/* ---- 兼容热区适配 / Compatibility hit adapter ---- */
bool reader_footnote_ui_open_marker(reader_footnote_ui_t *ui,const re_doc_t *doc,const re_note_marker_t *marker,
    uint16_t fragment,uint32_t generation,int width,int height,uint16_t reader_px,bool book_styles,bool art,
    const reader_native_fonts_t *fonts,const reader_footnote_art_t *io) {
    if (!marker || !doc || !marker->href || !marker->href_bytes || marker->href_bytes>HTML_LINK_HREF_MAX ||
        memchr(marker->href,0,marker->href_bytes) || (!marker->icon &&
        (!marker->label || !re_footnote_numeric_label(marker->label,marker->label_bytes)))) return false;
    const char *raw=marker->href;
    char href[HTML_LINK_HREF_MAX+1];
    size_t len=0;
    // 旧表存原属性值；实体解码后再交给包路径校验，不先展开 %XX。/ Old hits retain raw attributes. Decode entities before path validation, not percent escapes.
    for (size_t i=0;i<marker->href_bytes;++i) {
        href[len++]=raw[i];
        if (raw[i]=='&' && marker->href_bytes-i>=5 && !memcmp(raw+i,"&amp;",5)) i+=4;
    }
    href[len]=0;
    if (!memchr(href,'#',len) &&
        !(len>9 && !memcmp(href,"mobi-pos:",9)) && !(len>8 && !memcmp(href,"kf8-pos:",8))) return false;
    // 旧热区只作为候选标记；真正目标、注释语义和可见内容均由原生树决定。
    // The legacy hit supplies a candidate marker only; the real destination, note semantics and visible content come from the native tree.
    uint32_t source=0;
    if (marker->icon_source) {
        if (!marker->icon || doc->format!=RE_DOC_MOBI6 || !doc->ops || !doc->ops->offset ||
            fragment>=re_doc_count(doc) || strncmp(href,"mobi-pos:",9)) return false;
        const uint32_t start=re_doc_offset(doc,fragment);
        if (marker->icon_source<start) return false;
        source=marker->icon_source-start;
    }
    re_arena_t reference;
    re_arena_init(&reference,RE_ARENA_BLOCK_SMALL,64u*1024u,RE_ARENA_READER_RESERVE);
    re_dom_t *dom=re_dom_create(&reference);
    uint32_t node;
    re_xpointer_t landing;
    bool ready=dom && re_dom_add_element(dom,0,RE_TAG_A,NULL,0,marker->icon?RE_NODE_NOTEREF:0,source,&node)==ESP_OK &&
        re_dom_set_attr(dom,node,"href",4,href,len)==ESP_OK &&
        (marker->icon || re_dom_add_text(dom,node,marker->label,marker->label_bytes,0,NULL)==ESP_OK) &&
        re_dom_seal(dom)==ESP_OK && open_note(ui,doc,dom,fragment,fragment,node,generation,
            width,height,reader_px,book_styles,art,fonts,io,&landing,marker)==RE_LINK_NOTE;
    re_arena_reset(&reference);
    return ready;
}

#ifdef ESP_PLATFORM
void reader_footnote_ui_sheet_paint(const reader_footnote_ui_t *ui,uint8_t *fb) {
    // 默认系统字号 120% 时分别为 40、32 像素。/ At 120% system scale these request 40 and 32 pixels.
    enum { TITLE_PX=31, ACTION_PX=25 };
    EpdRect sheet=ui->sheet;
    ui_fill_rect_fast(sheet,UI_GRAY_WHITE,fb);
    ui_draw_control_frame(fb,sheet,16,0x58);
    ui_text_box(fb,(EpdRect){sheet.x+40,sheet.y+18,sheet.width-80,58},TITLE_PX,"注释",EPD_DRAW_ALIGN_CENTER,false);
    reader_footnote_ui_paint(ui,fb);
    if (ui->plain && ui->count==1) ui_text_box(fb,(EpdRect){42,sheet.y+sheet.height-60,sheet.width-84,44},
        ACTION_PX,"点击任意处关闭",EPD_DRAW_ALIGN_CENTER,false);
    static const char *const labels[]={"上一页","下一页","跳转原处"};
    for (reader_footnote_action_t action=READER_NOTE_PREVIOUS;action<=READER_NOTE_JUMP;++action) {
        if ((action==READER_NOTE_PREVIOUS && !ui->page) ||
            (action==READER_NOTE_NEXT && ui->page+1>=ui->count)) continue;
        EpdRect r=reader_footnote_ui_control(ui,action);
        if (!r.width) continue;
        r.x+=12; r.y+=6; r.width-=24; r.height-=14;
        ui_draw_control_frame(fb,r,12,0x58);
        ui_text_box(fb,r,ACTION_PX,ui_tr(labels[action-READER_NOTE_PREVIOUS]),EPD_DRAW_ALIGN_CENTER,false);
    }
}
#endif
