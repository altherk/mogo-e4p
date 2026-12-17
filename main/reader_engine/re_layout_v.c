/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：竖排共享 DOM 和坐标，简化复杂盒样式，不复制字体层标点规则。
 * English: Shared DOM and coordinates for vertical reading, simplifying complex boxes without duplicating glyph positioning.
 */
#include "re_layout_v.h"
#include "re_utf8_scalar.h"
#include <string.h>

#define COLUMN_LIMIT 512u
#define PAGE_BUDGET (768u * 1024u)
#define HEADING_SIDE 16
#define HEADING_END 8
typedef struct { uint32_t node, at, cp, link; uint16_t advance, px; uint8_t bytes, flags; } cell_t;
typedef struct {
    const re_dom_t *dom;
    const re_css_styles_t *styles;
    const re_layout_geometry_t *geo;
    const re_layout_metrics_t *metrics;
    re_layout_page_fn visit;
    void *ctx;
    re_arena_t page_arena;
    re_page_t *page;
    re_rect_t *heading_box;
    uint32_t heading;
    cell_t cells[COLUMN_LIMIT];
    uint32_t page_no;
    uint16_t fragment, n;
    int right, count, indent, gap, pending, align;
    bool space, plain, projected, first_column, plain_cr, plain_in_line;
    esp_err_t err;
} vertical_t;
static int max(int a,int b){return a>b?a:b;}
static int min(int a,int b){return a<b?a:b;}
static const re_node_t *node(vertical_t *l,uint32_t id){return re_dom_node(l->dom,id);}
static const re_style_t *style(vertical_t *l,uint32_t id){return re_css_style(l->styles,id);}
static int vprop(vertical_t *l,uint32_t id,unsigned p){return style(l,id)->value[p];}
static int font(vertical_t *l,uint32_t id){return max(1,min(256,re_css_pixels(vprop(l,id,RE_CSS_FONT_SIZE),16,16,0,16)));}
static void fail(vertical_t *l,esp_err_t err){if(l->err==ESP_OK)l->err=err;}
static void start(vertical_t *l){
    l->right=l->geo->width-l->geo->right;l->count=0;
    l->page=re_page_create(&l->page_arena,l->dom,l->styles,l->fragment,l->geo->width,l->geo->height);
    if(!l->page)fail(l,ESP_ERR_NO_MEM);
}
static void send(vertical_t *l,bool next){
    if(l->err!=ESP_OK)return;
    re_page_seal(l->page);
    if(l->count||(!next&&!l->page_no))fail(l,l->visit(l->ctx,l->page_no++,l->page));
    re_arena_reset(&l->page_arena);l->page=NULL;l->heading_box=NULL;
    if(next&&l->err==ESP_OK)start(l);
}
static bool space(uint32_t c){return c==' '||c=='\t'||c=='\n'||c=='\r'||c=='\f';}
static bool open_cp(uint32_t c){
    return c=='('||c=='['||c==0x3008||c==0x300a||c==0x300c||c==0x300e||c==0x3010||c==0xff08;
}
static bool close_cp(uint32_t c){
    return c==','||c=='.'||c==')'||c==']'||c==0x3001||c==0x3002||c==0x3009||c==0x300b||c==0x300d||
           c==0x300f||c==0x3011||c==0xff01||c==0xff09||c==0xff0c||c==0xff1f;
}
static int advance(vertical_t *l,uint32_t id,uint32_t cp,int px){
    if(l->metrics&&l->metrics->vertical_advance)return max(1,min(4096,l->metrics->vertical_advance(l->metrics->ctx,style(l,id),cp)));
    return cp>=0x2e80?px:(px+1)/2;
}
static int column_bottom(const vertical_t *l){
    return l->geo->height-l->geo->bottom-(l->heading?HEADING_END:0);
}
static int column_top(const vertical_t *l) {
    return l->geo->top+(l->heading?HEADING_END:0)+(l->first_column?l->indent:0);
}
static void paint_column(vertical_t *l,unsigned take){
    unsigned n=take;
    while(n&&(l->cells[n-1].flags&RE_PAINT_COLLAPSED_SPACE))--n;
    if(n&&l->err==ESP_OK){
        int pitch=8, widest=0;
        for(unsigned i=0;i<n;++i){
            const cell_t *c=&l->cells[i];
            int fallback=(c->px*5+3)/4;
            pitch=max(pitch,min(512,re_css_pixels(vprop(l,c->node,RE_CSS_LINE_HEIGHT),c->px,c->px,c->px,fallback)));
            int ink=0;
            if (l->metrics && l->metrics->vertical_ink && c->cp>0x20u)
                ink=l->metrics->vertical_ink(l->metrics->ctx,style(l,c->node),c->cp);
            widest=max(widest,max(c->px,ink));
            if (ink) pitch=max(pitch,ink+2);
        }
        int side=l->heading?HEADING_SIDE:0;
        pitch=min(pitch,l->geo->width-l->geo->left-l->geo->right-2*side);
        if(l->count&&l->right-l->pending-pitch-side-(l->heading_box?0:side)<l->geo->left)send(l,true);
        if(l->err!=ESP_OK)return;
        if(l->count) l->right-=l->pending;
        l->pending=0;
        if(l->heading){
            // 每页只绘制一块题头；页面交付前记录实际占用的列宽。/ One ornament per page; record the occupied columns before handing it off.
            if(!l->heading_box){
                fail(l,re_page_append_placeholder(l->page,&(re_paint_cmd_t){.kind=RE_PAINT_DECORATED_HEADING,
                    .node=l->heading,.flags=RE_PAINT_VERTICAL,.aux=re_css_prefs(l->styles)->heading_theme,
                    .gray=(uint8_t)min(15,vprop(l,l->heading,RE_CSS_COLOR)),
                    .box={(int16_t)(l->right-2*side),(int16_t)l->geo->top,(int16_t)(2*side),
                          (int16_t)(l->geo->height-l->geo->bottom-l->geo->top)}},&l->heading_box));
                if(l->err!=ESP_OK)return;
                l->right-=side;
            }
            l->heading_box->x-=(int16_t)pitch;
            l->heading_box->w+=(int16_t)pitch;
        }
        int y=column_top(l);
        if ((l->projected||l->heading) && (l->align==RE_CSS_CENTER || l->align==RE_CSS_END)) {
            // 旧居中和右对齐分别映射到列内居中和列尾。/ Legacy center and right map to the column center and end.
            int spare=column_bottom(l)-y;
            for(unsigned i=0;i<n;++i)spare-=l->cells[i].advance;
            y+=max(0,spare)/(l->align==RE_CSS_CENTER?2:1);
        }
        if (l->geo->reading_guides) {
            const int bottom=l->geo->height-l->geo->bottom;
            int at=y,first=bottom,last=y;
            for (unsigned i=0;i<n;++i) {
                const cell_t *c=&l->cells[i];
                if (!(c->flags&(RE_PAINT_COLLAPSED_SPACE|RE_PAINT_TAB)) && c->cp>0x20u && c->cp!=0xa0u && c->cp!=0x3000u) {
                    first=min(first,at);last=min(bottom,at+c->advance);
                }
                at+=c->advance;
            }
            if (last>first) fail(l,re_page_append(l->page,&(re_paint_cmd_t){.kind=RE_PAINT_READING_GUIDE,
                .flags=RE_PAINT_VERTICAL,.box={(int16_t)max(l->geo->left,l->right-2),(int16_t)l->geo->top,2,(int16_t)(bottom-l->geo->top)},
                .baseline=(int16_t)(l->right-(pitch-min(pitch,widest))/2),
                .offset=(uint32_t)first,.length=(uint32_t)last}));
        }
        for(unsigned i=0;i<n&&l->err==ESP_OK;){
            const cell_t *a=&l->cells[i];
            unsigned end=i+1,len=a->bytes;
            int h=a->advance;
            while(end<n&&!a->flags){
                const cell_t *b=&l->cells[end];
                if(b->flags||a->node!=b->node||a->link!=b->link||b->at!=a->at+len)break;
                h+=b->advance;len+=b->bytes;++end;
            }
            re_rect_t r={(int16_t)(l->right-(pitch+a->px)/2),(int16_t)y,(int16_t)min(a->px,pitch),(int16_t)h};
            unsigned kind=(a->flags&RE_PAINT_NOTE_FALLBACK)?RE_PAINT_LIST_MARKER:RE_PAINT_TEXT_RUN;
            fail(l,re_page_append(l->page,&(re_paint_cmd_t){.kind=(uint8_t)kind,.node=a->node,.offset=a->at,.length=len,
                .flags=(uint8_t)(a->flags|RE_PAINT_VERTICAL),.gray=(uint8_t)min(15,vprop(l,a->node,RE_CSS_COLOR)),.box=r}));
            if(a->link&&l->err==ESP_OK) {
                const int node_va=vprop(l,a->node,RE_CSS_VERTICAL_ALIGN),link_va=vprop(l,a->link,RE_CSS_VERTICAL_ALIGN);
                const bool expanded=kind==RE_PAINT_LIST_MARKER ||
                    node_va==RE_CSS_SUPER || node_va==RE_CSS_SUB || link_va==RE_CSS_SUPER || link_va==RE_CSS_SUB ||
                    re_css_note_ref_link(l->dom,a->link);
                fail(l,re_page_add_hit(l->page,a->link,r,expanded));
            }
            y+=h;i=end;
        }
        l->right-=pitch;++l->count;
        l->first_column=false;
    }
    memmove(l->cells,l->cells+take,(l->n-take)*sizeof(cell_t));l->n-=take;
    while(l->n && (l->cells[0].flags&RE_PAINT_COLLAPSED_SPACE)){--l->n;memmove(l->cells,l->cells+1,l->n*sizeof(cell_t));}
}
static void wrap(vertical_t *l,bool end){
    while(l->n&&l->err==ESP_OK){
        const int max_h=column_bottom(l)-column_top(l);
        unsigned fit=0;int h=0;
        while(fit<l->n && h+l->cells[fit].advance<=max_h)h+=l->cells[fit++].advance;
        if(fit==l->n){if(end||l->n==COLUMN_LIMIT)paint_column(l,fit);break;}
        if(!fit){paint_column(l,1);continue;}
        if(close_cp(l->cells[fit].cp) && h+l->cells[fit].advance<=max_h+(l->cells[fit].px+1)/2)paint_column(l,fit+1);
        else{
            while(fit>1&&(open_cp(l->cells[fit-1].cp)||close_cp(l->cells[fit].cp)))--fit;
            paint_column(l,fit);
        }
    }
}
static void add(vertical_t *l,cell_t c){
    if(l->n==COLUMN_LIMIT)wrap(l,true);
    if(l->err==ESP_OK){l->cells[l->n++]=c;wrap(l,false);}
}
static void flush(vertical_t *l){l->space=false;wrap(l,true);}
static void body_text(vertical_t *l,uint32_t id,uint32_t link){
    const char *text=re_dom_text(l->dom,id);
    uint32_t len=node(l,id)->text_len;
    int px=font(l,id),ws=vprop(l,id,RE_CSS_WHITE_SPACE);
    bool preserve=ws==RE_CSS_WS_PRE || ws==RE_CSS_WS_PRE_WRAP;
    const bool uniform=l->plain && l->geo->uniform_plain && !node(l,id)->parent;
    const bool leading=l->first_column && !l->n && !l->plain && !l->projected && re_css_prefs(l->styles)->force_indent;
    for(uint32_t at=leading?re_indent_start(text,len,ws):0;at<len&&l->err==ESP_OK;){
        uint32_t cp;unsigned bytes=re_utf8_read_nonzero(text+at,len-at,&cp);
        if(!bytes){fail(l,ESP_ERR_INVALID_RESPONSE);return;}
        if(uniform && re_plain_skip(cp,&l->plain_in_line)){at+=bytes;continue;}
        if(l->plain && l->plain_cr && cp=='\n') { l->plain_cr=false; at+=bytes; continue; }
        l->plain_cr=l->plain && cp=='\r';
        bool blank=space(cp);
        if((preserve||ws==RE_CSS_WS_PRE_LINE)&&(cp=='\n'||cp=='\r')){
            if(!l->plain && cp=='\r'&&at+bytes<len&&text[at+bytes]=='\n')++bytes;
            // TXT 空列也保留换行的原文位置，CRLF 跨节点仍只换一列。
            // An empty TXT column still anchors to its newline; CRLF across nodes advances only once.
            if(l->plain && !uniform && !l->n) add(l,(cell_t){.node=id,.at=at,.cp=cp,.px=(uint16_t)px,.bytes=(uint8_t)bytes,.flags=RE_PAINT_TAB});
            flush(l);
            if(l->plain) {
                l->first_column=true;
                l->pending=l->metrics && l->metrics->plain_no_paragraph_gap &&
                    l->metrics->plain_no_paragraph_gap(l->metrics->ctx,re_dom_text_offset(l->dom,id)+at)?0:l->gap;
            }
            at+=bytes;continue;
        }
        if(!blank||preserve||(l->n&&!l->space)){
            unsigned flag=blank&&!preserve?RE_PAINT_COLLAPSED_SPACE:cp=='\t'?RE_PAINT_TAB:0;
            int a=advance(l,id,blank?' ':cp,px);
            if(preserve&&cp=='\t')a=min(4096,a*4);
            add(l,(cell_t){.node=id,.at=at,.cp=cp,.link=link,.advance=(uint16_t)a,.px=(uint16_t)px,
                           .bytes=(uint8_t)bytes,.flags=(uint8_t)flag});
            l->space=blank;
        }
        at+=bytes;
    }
}
static int authored_int(const char *s){
    int n=0;
    if(!s)return 0;
    while(*s==' ')++s;
    while(*s>='0'&&*s<='9'&&n<=8192)n=n*10+*s++-'0';
    while(*s==' ')++s;
    return !*s || !strcmp(s,"px") ? min(n,4096) : 0;
}
static void picture(vertical_t *l,uint32_t id,uint32_t link){
    re_dom_image_t img;
    if(!re_dom_image(l->dom,id,&img))return;
    int px=font(l,id);
    int xw=l->geo->width-l->geo->left-l->geo->right, yh=l->geo->height-l->geo->top-l->geo->bottom;
    int w=min(4096,re_css_pixels(vprop(l,id,RE_CSS_WIDTH),px,px,xw,authored_int(img.width)));
    int h=min(4096,re_css_pixels(vprop(l,id,RE_CSS_HEIGHT),px,px,yh,authored_int(img.height)));
    uint16_t iw=0,ih=0;
    bool semantic=link && (node(l,link)->flags&RE_NODE_NOTEREF);
    if(!semantic&&!l->geo->hide_images&&l->metrics&&l->metrics->image)
        (void)l->metrics->image(l->metrics->ctx,id,&img,&iw,&ih);
    if(w<=0&&h<=0){w=iw;h=ih;}
    else if(w<=0)w=iw&&ih?max(1,(int)((int64_t)h*iw/ih)):h;
    else if(h<=0)h=iw&&ih?max(1,(int)((int64_t)w*ih/iw)):w;
    if(semantic||(link&&node(l,id)->parent==link&&w>0&&h>0&&w<=px*2&&h<=px*2)){
        add(l,(cell_t){.node=id,.link=link,.advance=(uint16_t)advance(l,id,'*',px),.px=(uint16_t)px,.flags=RE_PAINT_NOTE_FALLBACK});
        return;
    }
    if(l->geo->hide_images)return;
    flush(l);
    if(l->count)send(l,true);
    if(l->err!=ESP_OK)return;
    const bool projected=(node(l,id)->flags&RE_NODE_PROJECTED_IMAGE)!=0;
    if(projected && (!iw || !ih)){
        // 无尺寸旧图仅留下页锚点，绘图由外层按旧整页路径完成。/ A dimensionless projection only anchors the page; the outer view retains legacy full-page decoding.
        fail(l,re_page_append(l->page,&(re_paint_cmd_t){.kind=RE_PAINT_BLOCK_IMG,.node=id}));
        ++l->count;send(l,true);return;
    }
    int left=l->geo->left;
    if (!link && (iw>l->geo->width || projected) && !img.width && !img.height && !vprop(l,id,RE_CSS_WIDTH) && !vprop(l,id,RE_CSS_HEIGHT) &&
        vprop(l,id,RE_CSS_MAX_WIDTH)==RE_CSS_LENGTH(100,RE_CSS_PERCENT) &&
        l->geo->art_width>l->geo->width && l->geo->art_width<=RE_PAINT_EDGE_MAX) {
        xw=l->geo->art_width; left=l->geo->art_x;
    }
    if(w<=0||h<=0){w=xw;h=yh;}
    int mw=max(1,min(xw,re_css_pixels(vprop(l,id,RE_CSS_MAX_WIDTH),px,px,xw,xw)));
    int mh=max(1,min(yh,re_css_pixels(vprop(l,id,RE_CSS_MAX_HEIGHT),px,px,yh,yh)));
    if(w>mw){h=max(1,(int)((int64_t)h*mw/w));w=mw;}
    if(h>mh){w=max(1,(int)((int64_t)w*mh/h));h=mh;}
    // 迁移插图保持旧竖排页顶；原书 DOM 插图仍居中。/ Projected raster keeps the legacy vertical top; authored DOM art remains centered.
    const int y=l->geo->top+(projected?0:(yh-h)/2);
    re_rect_t r={(int16_t)(left+(xw-w)/2),(int16_t)y,(int16_t)w,(int16_t)h};
    fail(l,re_page_append(l->page,&(re_paint_cmd_t){.kind=RE_PAINT_BLOCK_IMG,.box=r,.node=id}));
    if(link&&l->err==ESP_OK)fail(l,re_page_add_hit(l->page,link,r,false));
    ++l->count;send(l,true);
}
static void walk(vertical_t *l,uint32_t id,uint32_t link,unsigned depth){
    if(depth>RE_DOM_MAX_DEPTH||l->err!=ESP_OK)return;
    if (l->geo->window.first && id>re_dom_body(l->dom) && !re_dom_window_contains(l->geo->window,id)) return;
    const re_node_t *n=node(l,id);
    int display=vprop(l,id,RE_CSS_DISPLAY);
    if(n->flags&(RE_NODE_HIDDEN|RE_NODE_FLOW_MARK)||display==RE_CSS_NONE||n->tag==RE_TAG_RT)return;
    if(n->tag==RE_TAG_A&&(re_dom_attr(l->dom,id,"href")||re_dom_attr(l->dom,id,"filepos")))link=id;
    if(n->tag==RE_TAG_TEXT){body_text(l,id,link);return;}
    if(n->tag==RE_TAG_IMG||n->tag==RE_TAG_IMAGE){picture(l,id,link);return;}
    if(n->tag==RE_TAG_BR){flush(l);if(!l->plain&&!l->projected)l->first_column=false;return;}
    bool block=display!=RE_CSS_INLINE&&display!=RE_CSS_INLINE_BLOCK;
    if(block)flush(l);
    if(vprop(l,id,RE_CSS_BREAK_BEFORE)==RE_CSS_BREAK_ALWAYS && l->count)send(l,true);
    bool projected=(n->flags&RE_NODE_PROJECTED_PARAGRAPH)!=0;
    // 第一列可用原书缩进，但不吞原书段首空格；续片不重新缩进。
    // Apply authored indents to the first column without stripping printed blanks or re-indenting continuations.
    const re_css_prefs_t *prefs=re_css_prefs(l->styles);
    const bool authored=display==RE_CSS_BLOCK && !l->plain && prefs->book_style && !prefs->force_indent;
    const bool prose=authored || (block && re_css_reader_indent(l->styles,l->dom,id));
    int old_indent=l->indent,old_align=l->align;
    bool old_projected=l->projected;
    if(projected || prose){
        const int px=font(l,id),h=l->geo->height-l->geo->top-l->geo->bottom;
        l->projected=projected;l->first_column=!(n->flags&RE_NODE_CONTINUED);
        l->align=vprop(l,id,RE_CSS_TEXT_ALIGN);
        l->indent=max(0,min(h-4,re_css_pixels(vprop(l,id,RE_CSS_TEXT_INDENT),px,px,h,0)));
        if(projected)l->pending=max(0,re_css_pixels(vprop(l,id,RE_CSS_MARGIN_T),px,px,l->geo->width,0));
    }
    const bool heading=id==re_css_heading(l->styles) && l->geo->width-l->geo->left-l->geo->right>=48 &&
        l->geo->height-l->geo->top-l->geo->bottom>=36;
    const bool plain_title=l->geo->uniform_plain && n->tag==RE_TAG_H3;
    if(plain_title)l->indent=0;
    if(heading){l->heading=id;l->align=vprop(l,id,RE_CSS_TEXT_ALIGN);}
    for(uint32_t c=n->first_child;c&&l->err==ESP_OK;c=node(l,c)->next_sibling)walk(l,c,link,depth+1);
    if(block)flush(l);
    if(heading){
        if(l->heading_box)l->right-=HEADING_SIDE;
        l->heading_box=NULL;l->heading=0;l->align=old_align;
    }
    if(plain_title){l->indent=old_indent;l->first_column=true;l->pending=l->gap;}
    if(projected || prose){
        l->indent=old_indent;l->align=old_align;l->projected=old_projected;
        l->first_column=false;if(projected)l->pending=0;
    }
    if(vprop(l,id,RE_CSS_BREAK_AFTER)==RE_CSS_BREAK_ALWAYS && l->count)send(l,true);
}
esp_err_t re_layout_v(const re_dom_t *d,const re_css_styles_t *styles,uint16_t frag,const re_layout_geometry_t *g,
                       const re_layout_metrics_t *m,re_layout_page_fn visit,void *ctx){
    if(!d||!styles||!g||!visit||g->width>RE_PAINT_EDGE_MAX||g->height>RE_PAINT_EDGE_MAX||
        g->left+g->right+4>g->width||g->top+g->bottom+4>g->height||!re_dom_window_valid(d,g->window)||!re_css_style(styles,re_dom_count(d)-1u))return ESP_ERR_INVALID_ARG;
    re_arena_t temporary;
    const size_t reserve=g->bounded_recovery?RE_ARENA_REPLAY_RESERVE:RE_ARENA_READER_RESERVE;
    re_arena_init(&temporary,RE_ARENA_BLOCK_SMALL,RE_ARENA_BLOCK_SMALL,reserve);
    temporary.bank=g->bounded_recovery?g->replay_bank:NULL;
    vertical_t *l=re_arena_calloc(&temporary,1,sizeof(*l));
    if(!l)return ESP_ERR_NO_MEM;
    l->dom=d;l->styles=styles;l->geo=g;l->metrics=m;l->visit=visit;l->ctx=ctx;l->fragment=frag;
    const re_css_prefs_t *prefs=re_css_prefs(styles);
    if ((l->plain=prefs->plain_text)) {
        const int px=font(l,0),h=g->height-g->top-g->bottom,w=g->width-g->left-g->right;
        l->first_column=true;
        l->indent=max(0,min(h/2,re_css_pixels(prefs->paragraph_indent,px,px,h,0)));
        l->gap=max(0,min(w/2,re_css_pixels(prefs->paragraph_space,px,px,w,0)));
    }
    re_arena_init(&l->page_arena,RE_ARENA_BLOCK_SMALL,
        g->bounded_recovery?RE_ARENA_REPLAY_PAGE_BUDGET:PAGE_BUDGET,reserve);
    l->page_arena.bank=g->bounded_recovery?g->replay_bank:NULL;
    start(l);
    for(uint32_t c=node(l,0)->first_child;c&&l->err==ESP_OK;c=node(l,c)->next_sibling)walk(l,c,0,1);
    flush(l);send(l,false);
    esp_err_t err=l->err;
    re_arena_reset(&l->page_arena);re_arena_reset(&temporary);
    return err;
}
