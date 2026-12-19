/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：面向墨水屏的横排行盒、块盒与分页；字体和图片只经借用回调。
 * English: E-paper horizontal line and block boxes with pagination and borrowed metric adapters.
 */
#include "re_layout_h.h"
#include "re_line_edge.h"
#include "re_utf8_scalar.h"
#include <string.h>

#define LINE_LIMIT 640u
#define CLOSER_LIMIT 8u
#define PAGE_BUDGET (768u * 1024u)
#define MAX_GAP 768
#define BOX_FRAME_LIMIT RE_DOM_MAX_DEPTH

enum { I_TEXT, I_IMG, I_RUBY, I_GENERATED, I_MARK, I_PAD };
enum { I_SPACE = 1, I_UNBREAK = 2 };
enum { JUSTIFY_WORD, JUSTIFY_CJK, JUSTIFY_MIXED };

typedef struct {
    uint32_t node, offset, cp, link;
    uint16_t width, ascent, descent;
    uint16_t note; // 注音索引、列表序号或文字左裁白量加一。/ Ruby index, list ordinal or text left trim + 1.
    int16_t rise;
    // 只存四字节 UTF-8 长度与封闭枚举，避免行缓冲跨过 20 KiB。/ Pack scalar lengths and bounded enums to stay below 20 KiB.
    unsigned char bytes:3, kind:3;
    unsigned char flags:2, edge:2;
} inline_t;
_Static_assert(sizeof(inline_t)==28 && I_PAD<8 && RE_LINE_CLOSE<4 && I_UNBREAK<4,"packed line item limits");
typedef struct {
    uint32_t rb, rt;
    uint16_t body_w, note_w, body_up, note_h;
} ruby_t;
typedef struct {
    const re_style_t *style;
    re_rect_t *background, *edge[4],*ornament;
    uint32_t node;
    int outer_x, outer_w, x, w, start, last_margin, first_indent;
    int border[4];
    int first_visual,lead;
    bool first_line, prose, trim_indent, move_top;
} box_t;
typedef struct {
    const re_dom_t *dom;
    const re_css_styles_t *styles;
    const re_note_view_t *view;
    const re_layout_geometry_t *g;
    const re_layout_metrics_t *m;
    re_layout_page_fn visit;
    void *ctx;
    re_arena_t page_memory;
    re_arena_t *scratch;
    ruby_t *ruby;
    inline_t *line;
    box_t stack[BOX_FRAME_LIMIT];
    re_page_t *page;
    uint32_t pages;
    unsigned count, rubies, depth;
    int y, visual, float_x, float_bottom;
    uint16_t fragment;
    bool space_pending, measure_only, table_row, plain_cr, plain_in_line;
    inline_t space;
    esp_err_t err;
} layout_t;
_Static_assert(sizeof(layout_t)+4*sizeof(max_align_t)<=20u*1024u &&
               LINE_LIMIT*sizeof(inline_t)+4*sizeof(max_align_t)<=20u*1024u,"horizontal scratch fits fragmented spans");

static int max(int a, int b) { return a > b ? a : b; }
static int min(int a, int b) { return a < b ? a : b; }
static int clamp(int a, int lo, int hi) { return max(lo,min(hi,a)); }
static re_rect_t rect(int x,int y,int w,int h) { return (re_rect_t){(int16_t)x,(int16_t)y,(int16_t)max(0,w),(int16_t)max(0,h)}; }
static void failure(layout_t *l, esp_err_t err) { if (l->err == ESP_OK && err != ESP_OK) l->err = err; }
static const re_style_t *style(const layout_t *l,uint32_t id) { return re_css_style(l->styles,id); }
static const re_node_t *node(const layout_t *l,uint32_t id) { return re_dom_node(l->dom,id); }
static int val(const re_style_t *s,unsigned prop) { return s->value[prop]; }
static int font(const re_style_t *s) { return clamp(re_css_pixels(val(s,RE_CSS_FONT_SIZE),16,16,0,16),1,256); }
static int dim(int raw,int em,int basis,int automatic) { return clamp(re_css_pixels(raw,em,em,basis,automatic),-4096,4096); }
static int color(const re_style_t *s) { return clamp(val(s,RE_CSS_COLOR),0,15); }
static int bottom(const layout_t *l) { return l->g->height-l->g->bottom; }
static box_t *box(layout_t *l) { return &l->stack[l->depth-1]; }
static bool skip(layout_t *l, uint32_t id) {
    if (l->g->window.first && id>re_dom_body(l->dom) && !re_dom_window_contains(l->g->window,id)) return true;
    const re_node_t *n=node(l,id);
    if(n->flags&RE_NODE_FLOW_MARK)return true;
    if(!l->view)return (n->flags&RE_NODE_HIDDEN)||val(style(l,id),RE_CSS_DISPLAY)==RE_CSS_NONE;
    // 弹层可显示被正文隐藏的注释根，但不显示独立标记为隐藏的子节点。
    // A sheet may reveal its note root, but not descendants explicitly hidden on their own.
    if((id!=l->view->first && (n->flags&RE_NODE_HIDDEN) && re_dom_attr(l->dom,id,"hidden"))||re_footnote_excluded(l->view,id))return true;
    switch(n->tag){
    case RE_TAG_HEAD: case RE_TAG_SCRIPT: case RE_TAG_STYLE: case RE_TAG_TITLE:
    case RE_TAG_TEMPLATE: case RE_TAG_RP: return true;
    default: return false;
    }
}
static bool ascii_space(uint32_t cp) { return cp==' ' || cp=='\t' || cp=='\r' || cp=='\n' || cp=='\f'; }
static bool cjk(uint32_t cp) {
    return (cp>=0x2e80 && cp<=0xa4cf) || (cp>=0xf900 && cp<=0xfaff) || (cp>=0xff01 && cp<=0xffef) || cp>=0x20000;
}
static re_glyph_metrics_t measure(const layout_t *l,const re_style_t *s,uint32_t cp) {
    int px=font(s);
    re_glyph_metrics_t g = l->m && l->m->glyph ? l->m->glyph(l->m->ctx,s,cp) :
        (re_glyph_metrics_t){.advance=(uint16_t)(cjk(cp)?px:(px+1)/2),.ascent=(uint16_t)(px*4/5),.descent=(uint16_t)((px+4)/5)};
    g.advance=(uint16_t)min(g.advance,4096); g.ascent=(uint16_t)min(g.ascent,512); g.descent=(uint16_t)min(g.descent,512);
    return g;
}
static int ascent(const inline_t *i) { return max(0,(int)i->ascent+i->rise); }
static int descent(const inline_t *i) { return max(0,(int)i->descent-i->rise); }
static int normal_line(const re_style_t *s) {
    int px=font(s);
    return clamp(dim(val(s,RE_CSS_LINE_HEIGHT),px,px,(px*5+3)/4),1,768);
}

/* ---- 分页与装饰 / Pagination and decoration ---- */

static void push_cmd(layout_t *l,re_paint_cmd_t cmd, re_rect_t **tracked) {
    if (!l->measure_only && l->err==ESP_OK) failure(l,re_page_append_placeholder(l->page,&cmd,tracked));
}
static void borders_at(layout_t *l,box_t *b,int y,bool next_page) {
    b->start=y;b->first_visual=l->visual;
    b->background=b->ornament=NULL;
    for(unsigned i=0;i<4;++i) b->edge[i]=NULL;
    int bg=val(b->style,RE_CSS_BACKGROUND);
    if(bg>=0 && bg<RE_CSS_GRAY_TRANSPARENT)
        push_cmd(l,(re_paint_cmd_t){.kind=RE_PAINT_RECT_FILL,.gray=(uint8_t)bg,.node=b->node,
                  .box=rect(b->outer_x,y,b->outer_w,0)},&b->background);
    for (unsigned i=0;i<4;++i) {
        if (!b->border[i] || (i==0 && next_page)) continue;
        int x=i==1?b->outer_x+b->outer_w-b->border[1]:b->outer_x;
        int w=i%2?b->border[i]:b->outer_w;
        push_cmd(l,(re_paint_cmd_t){.kind=RE_PAINT_LINE_RULE,.node=b->node,
                  .pattern=(uint8_t)val(b->style,RE_CSS_BORDER_STYLE_T+i),.gray=(uint8_t)clamp(val(b->style,RE_CSS_BORDER_COLOR_T+i),0,15),
                  .box=rect(x,y,w,0)},&b->edge[i]);
    }
}
static void borders_open(layout_t *l,box_t *b,bool next_page) {
    borders_at(l,b,l->y,next_page);
}
static void borders_close(box_t *b,int y,bool page_cut) {
    int h=max(0,y-b->start);
    if(b->background)b->background->h=(int16_t)h;
    if(b->ornament)b->ornament->h=(int16_t)h;
    if(b->edge[0])b->edge[0]->h=(int16_t)min(h,b->border[0]);
    if(b->edge[1])b->edge[1]->h=(int16_t)h;
    if(b->edge[2]&&!page_cut){b->edge[2]->y=(int16_t)max(b->start,y-b->border[2]);b->edge[2]->h=(int16_t)min(h,b->border[2]);}
    if(b->edge[3])b->edge[3]->h=(int16_t)h;
}
static void new_page(layout_t *l) {
    if(l->err!=ESP_OK)return;
    if(l->page){
        // 首个子块被推到下一页时，不能把容器上边框单独留在本页。
        // Carry the top border with the first child when no content has landed in the box yet.
        for(unsigned i=1;i<l->depth;++i){
            box_t *b=&l->stack[i];
            b->move_top=b->edge[0] && b->first_visual==l->visual;
            borders_close(b,b->move_top?b->start:min(bottom(l),l->y),true);
        }
        re_page_seal(l->page);
        if(l->visual)failure(l,l->visit(l->ctx,l->pages++,l->page));
        re_arena_reset(&l->page_memory);
        l->page=NULL;
    }
    if(l->err!=ESP_OK)return;
    l->y=l->g->top; l->visual=0; l->float_x=l->float_bottom=0;
    l->page=re_page_create(&l->page_memory,l->dom,l->styles,l->fragment,l->g->width,l->g->height);
    if(!l->page){l->err=ESP_ERR_NO_MEM;return;}
    for(unsigned i=1;i<l->depth;++i){
        box_t *b=&l->stack[i];
        borders_open(l,b,!b->move_top);
        if(b->move_top)l->y=min(bottom(l),l->y+b->lead);
    }
}
static void reserve_y(layout_t *l,int amount) {
    if(!l->measure_only && !l->table_row && amount>0 && l->visual && l->y+amount>bottom(l))new_page(l);
}
static int collapse(int a,int b) {
    return a>=0 && b>=0 ? max(a,b) : a<=0 && b<=0 ? min(a,b) : a+b;
}
static void spacing(layout_t *l,int amount) {
    if(l->visual) l->y=clamp(l->y + clamp(amount,-MAX_GAP,MAX_GAP),l->g->top,bottom(l));
    else if (l->depth>1 && amount>0) l->y=min(bottom(l),l->y+amount);
}

/* ---- 行内度量、断行与命中 / Inline metrics, wrapping and hits ---- */

static int edge_left(layout_t *l) {
    box_t *b=box(l);
    int float_left=l->y<l->float_bottom?l->float_x:0;
    return max(b->x+(b->first_line?b->first_indent:0),float_left);
}
static int room(layout_t *l) { return max(4,box(l)->x+box(l)->w-edge_left(l)); }
static unsigned width(const layout_t *l,unsigned n) {
    unsigned w=0;
    for(unsigned i=0;i<n;++i)w+=l->line[i].width;
    return w;
}
static bool can_break(const inline_t *a,const inline_t *b) {
    if(a->flags&I_SPACE)return true;
    if((a->flags|b->flags)&I_UNBREAK)return false;
    if(a->cp==' '||a->cp=='\t')return true;
    if(a->edge==RE_LINE_OPEN||b->edge==RE_LINE_CLOSE||b->cp==0xa0||a->cp==0xa0)return false;
    return cjk(a->cp)||cjk(b->cp)||a->cp=='-'||a->kind==I_IMG||b->kind==I_IMG||a->kind==I_RUBY||b->kind==I_RUBY;
}
static bool word_gap(const inline_t *a,const inline_t *b) {
    // 保留原有连续空格，只在一组可折行空格之后分配余量。/ Preserve runs of spaces; expand only after the last breakable space.
    return (a->flags&I_SPACE) ||
        (a->kind==I_TEXT && a->cp==' ' && b->cp!=' ' && can_break(a,b));
}
static bool cjk_gap(const inline_t *a,const inline_t *b) {
    return cjk(a->cp) && can_break(a,b);
}
static bool justify_gap(const inline_t *a,const inline_t *b,int mode) {
    return mode==JUSTIFY_CJK ? cjk_gap(a,b) :
           mode==JUSTIFY_MIXED ? (word_gap(a,b) || cjk_gap(a,b)) : word_gap(a,b);
}
// 行内装饰和行尾浮动均以行内祖先为界，不能穿过块盒。
// Resolve inline decorations and trailing floats only up to the nearest block boundary.
static uint32_t inline_owner(const layout_t *l,uint32_t id,bool right_float) {
    for(uint32_t cur=id;cur;cur=node(l,cur)->parent){
        if(node(l,cur)->tag==RE_TAG_TEXT)continue;
        const re_style_t *s=style(l,cur);
        int display=val(s,RE_CSS_DISPLAY);
        if(display!=RE_CSS_INLINE && display!=RE_CSS_INLINE_BLOCK)break;
        if(right_float){
            if(val(s,RE_CSS_FLOAT)==RE_CSS_FLOAT_RIGHT)return cur;
            continue;
        }
        if(val(s,RE_CSS_BACKGROUND)<RE_CSS_GRAY_TRANSPARENT)return cur;
        for(unsigned i=0;i<4;++i)if(val(s,RE_CSS_BORDER_STYLE_T+i)!=RE_CSS_BORDER_NONE)return cur;
    }
    return 0;
}
static bool expanded_hit(const layout_t *l,const inline_t *i) {
    return i->kind==I_IMG || i->kind==I_GENERATED || i->rise!=0 || re_css_note_ref_link(l->dom,i->link);
}
static void fire_hit(layout_t *l,const inline_t *i,re_rect_t r) {
    if(!l->measure_only && i->link && l->err==ESP_OK)failure(l,re_page_add_hit(l->page,i->link,r,expanded_hit(l,i)));
}
static void glyph_run(layout_t *l,const inline_t *i,uint32_t len,int x,int baseline,int w,const re_style_t *s,unsigned kind,unsigned flags,int cell_above) {
    const re_rect_t r=rect(x,baseline-ascent(i),w,ascent(i)+descent(i));
    push_cmd(l,(re_paint_cmd_t){.kind=(uint8_t)kind,.flags=(uint8_t)flags,.gray=(uint8_t)color(s),.node=i->node,
             .pattern=(uint8_t)cell_above,.aux=i->kind==I_TEXT?i->note:0,.offset=i->offset,.length=len,.baseline=(int16_t)(baseline-i->rise),.box=r},NULL);
    if(kind==RE_PAINT_TEXT_RUN || kind==RE_PAINT_RUBY)fire_hit(l,i,r);
}
static void ruby_draw(layout_t *l,const inline_t *i,int x,int base) {
    const ruby_t *r=&l->ruby[i->note];
    const re_style_t *parent=style(l,r->rb),*small=style(l,r->rt);
    int h1=font(parent),h2=font(small);
    inline_t a=*i,b=*i;
    a.node=r->rb;a.offset=0;a.ascent=r->body_up;a.rise=0;
    b.node=r->rt;b.offset=0;b.ascent=(uint16_t)max(1,r->note_h-h2/5);b.descent=(uint16_t)(h2/5);b.rise=0;
    a.descent=(uint16_t)max(0,h1-a.ascent);
    glyph_run(l,&a,node(l,r->rb)->text_len,x+(i->width-r->body_w)/2,base,r->body_w,parent,RE_PAINT_TEXT_RUN,0,0);
    glyph_run(l,&b,node(l,r->rt)->text_len,x+(i->width-r->note_w)/2,base-r->body_up-b.descent-2,r->note_w,small,RE_PAINT_RUBY,0,0);
}
static void emit_line(layout_t *l,unsigned take,bool wrapped,bool hyphen,bool force) {
    if(l->err!=ESP_OK)return;
    unsigned n=take;
    while(n && (l->line[n-1].flags&I_SPACE))--n;
    if(!n && !force){
        memmove(l->line,l->line+take,(l->count-take)*sizeof(l->line[0]));l->count-=take;return;
    }
    box_t *b=box(l);
    const re_style_t *bs=b->style;
    const re_css_prefs_t *pref=re_css_prefs(l->styles);
    bool prose=b->prose && n && !l->table_row && !l->measure_only && !l->view;
    bool has_inline_bg=false;
    int up=0,down=0,used=(int)width(l,n),gaps=0;
    for(unsigned i=0;i<n;++i){up=max(up,ascent(&l->line[i]));down=max(down,descent(&l->line[i]));
        if(!has_inline_bg && inline_owner(l,l->line[i].node,false))has_inline_bg=true;
        if((l->line[i].kind!=I_TEXT && l->line[i].kind!=I_PAD) || l->line[i].rise || (prose && l->line[i].kind==I_TEXT &&
           (font(style(l,l->line[i].node))!=pref->font_px || val(style(l,l->line[i].node),RE_CSS_TEXT_DECORATION))))prose=false;
        if(i+1<n && word_gap(&l->line[i],&l->line[i+1]))++gaps;}
    int hyw=hyphen&&n?measure(l,style(l,l->line[n-1].node),'-').advance:0;
    used+=hyw;
    // 同一字身给出稳定基线，实际墨迹过高时才扩行；页尾只可省掉墨迹以下的余白。
    // Anchor to the em, growing for tall ink. Only blank space below the last ink may fall off the page.
    prose=prose && up+down>0 && !hyphen;
    int h=max(normal_line(bs),up+down+(prose?2:0));
    int baseline=(h-up-down)/2+up;
    if(prose)baseline=clamp((h-pref->body_em)/2+pref->body_ascent,up+1,h-down-1);
    // 即使下伸字母迫使基线上移，选区字格也要在每行的相同位置。
    // Keep selection cells centered on each row even when descenders lift the ink baseline.
    int cell_above=prose?clamp(baseline-(h-pref->body_em)/2,1,255):0;
    reserve_y(l,prose?min(h,baseline+down+2):h);
    if(l->err!=ESP_OK)return;
    int x=edge_left(l), spare=max(0,room(l)-used);
    int base=l->y+baseline;
    int align=val(bs,RE_CSS_TEXT_ALIGN), justify_mode=JUSTIFY_WORD;
    int cjk_gaps=0;
    for(unsigned i=0;i+1<n;++i)if(cjk_gap(&l->line[i],&l->line[i+1]))++cjk_gaps;
    // 纯西文行不再拉长词间距：行尾由连字符断词填满，词距保持原样，混排与纯汉字照旧分摊。
    // Latin-only lines keep natural word spacing and let hyphenation fill the line end; mixed and CJK lines still share.
    const bool latin_only=l->g->english_hyphen && l->m && l->m->hyphen && gaps && !cjk_gaps;
    if(align==RE_CSS_CENTER)x+=spare/2;
    else if(align==RE_CSS_END)x+=spare;
    else if(wrapped && !latin_only && (align==RE_CSS_JUSTIFY || (prose && !pref->book_style && align==RE_CSS_START))){
        int em_ref=pref->body_em?pref->body_em:font(bs);
        if(!gaps && cjk_gaps){
            justify_mode=JUSTIFY_CJK; gaps=cjk_gaps;
            // 禁则回退造成的大空白不能全部摊到少量汉字之间。/ Never stretch a handful of ideographs across a large kinsoku retreat.
            if(pref->body_em)spare=min(spare,cjk_gaps*max(1,pref->body_em/8));
        }else if(gaps && cjk_gaps && spare>gaps*max(1,em_ref/2)){
            // 混排仅含少量西文空格时协同汉字分摊余白，避免单个空格被拉裂。
            // Share large excess across CJK gaps too so a single ASCII space is not stretched into a river.
            justify_mode=JUSTIFY_MIXED;
            int max_spare=gaps*max(1,em_ref/2)+cjk_gaps*max(1,em_ref/8);
            gaps+=cjk_gaps;
            if(pref->body_em)spare=min(spare,max_spare);
        }
    }
    const bool justify=(align==RE_CSS_JUSTIFY || justify_mode!=JUSTIFY_WORD) && wrapped && gaps && spare && !latin_only;
    // 仅将行尾完整的右浮动标签移至右缘；留白不计入字形、背景或链接热区。
    // Shift a trailing right float without widening its text, background or hit target.
    unsigned tail=n;
    if(n && spare && !wrapped && (align==RE_CSS_START || align==RE_CSS_JUSTIFY)){
        uint32_t owner=inline_owner(l,l->line[n-1].node,true);
        if(owner)while(tail && inline_owner(l,l->line[tail-1].node,true)==owner)--tail;
    }
    if (l->g->reading_guides && !l->measure_only) {
        bool text=false;
        for (unsigned i=0;i<n && !text;++i) {
            const inline_t *t=&l->line[i];
            text=t->kind==I_RUBY || t->kind==I_GENERATED ||
                (t->kind==I_TEXT && !(t->flags&I_SPACE) && t->cp>0x20u && t->cp!=0xa0u && t->cp!=0x3000u);
        }
        if (text) {
            const int left=max(l->g->left,l->y<l->float_bottom?l->float_x:0),right=l->g->width-l->g->right;
            const int end=min(right,x+used+((justify || tail<n)?spare:0));
            const int start=max(left,x);
            if (end>start) push_cmd(l,(re_paint_cmd_t){.kind=RE_PAINT_READING_GUIDE,
                .box=rect(left,min(base+down,bottom(l)-2),right-left,2),
                .offset=(uint32_t)start,.length=(uint32_t)end},NULL);
        }
    }
    if(has_inline_bg && !l->measure_only && l->err==ESP_OK){
        // 先画合并后的行内背景色块，确保文字与反白徽章绘制在背景之上。
        // Paint merged inline background rects before text runs so reverse badges remain legible.
        int bx=x, bg_x=0, bg_end=0, bg_up=0, bg_down=0;
        uint32_t bg_node=0;
        unsigned bg_gaps=0;
        for(unsigned i=0;i<=n && l->err==ESP_OK;++i){
            uint32_t cur=i<n?inline_owner(l,l->line[i].node,false):0;
            if(bg_node && cur!=bg_node){
                if(bg_up+bg_down>0 && bg_end>bg_x){
                    const re_style_t *bgs=style(l,bg_node);
                    int sz=font(bgs);
                    int pt=clamp(dim(val(bgs,RE_CSS_PADDING_T),sz,b->w,0),0,sz/2);
                    int pb=clamp(dim(val(bgs,RE_CSS_PADDING_B),sz,b->w,0),0,sz/2);
                    int y0=max(l->g->top,base-bg_up-pt), y1=min(bottom(l),base+bg_down+pb);
                    if(y1>y0){
                        box_t badge={.node=bg_node,.style=bgs,.outer_x=bg_x,.outer_w=bg_end-bg_x};
                        for(unsigned k=0;k<4;++k)if(val(bgs,RE_CSS_BORDER_STYLE_T+k)!=RE_CSS_BORDER_NONE)
                            badge.border[k]=clamp(dim(val(bgs,RE_CSS_BORDER_WIDTH_T+k),sz,b->w,0),0,min(32,badge.outer_w));
                        borders_at(l,&badge,y0,false);
                        borders_close(&badge,y1,false);
                    }
                }
                bg_node=0;
            }
            if(i==n)break;
            if(i==tail)bx+=spare;
            const inline_t *it=&l->line[i];
            if(cur){
                if(!bg_node){bg_node=cur;bg_x=bx;bg_up=0;bg_down=0;}
                if(it->kind!=I_PAD){bg_up=max(bg_up,ascent(it));bg_down=max(bg_down,descent(it));}
                bg_end=bx+it->width;
            }
            int adv=it->width;
            if(justify && i+1<n && justify_gap(it,it+1,justify_mode)){
                adv+=(int)(((bg_gaps+1)*spare)/gaps-(bg_gaps*spare)/gaps);++bg_gaps;
            }
            bx+=adv;
        }
    }
    unsigned gaps_seen=0;
    for(unsigned i=0;i<n && l->err==ESP_OK;){
        if(i==tail)x+=spare;
        const inline_t *it=&l->line[i];
        const re_style_t *s=style(l,it->node);
        int w=it->width;unsigned span=1;
        if(it->kind==I_TEXT){
            uint32_t len=it->bytes;
            while(i+span<n && !it->note && !(it->flags&I_SPACE) && it->cp!='\t'){
                const inline_t *j=&l->line[i+span];
                if(justify && justify_gap(j-1,j,justify_mode))break;
                if(j->kind!=I_TEXT || j->note || (j->flags&I_SPACE) || j->cp=='\t' || j->node!=it->node || j->offset!=it->offset+len || j->rise!=it->rise ||
                   j->ascent!=it->ascent || j->descent!=it->descent)break;
                w+=j->width;len+=j->bytes;++span;
            }
            unsigned flags=(it->flags&I_SPACE)?RE_PAINT_COLLAPSED_SPACE:(it->cp=='\t'||it->cp=='\r'||it->cp=='\n')?RE_PAINT_TAB:0;
            glyph_run(l,it,len,x,base,w,s,RE_PAINT_TEXT_RUN,flags,cell_above);
        } else if(it->kind==I_RUBY) ruby_draw(l,it,x,base);
        else if(it->kind==I_IMG){
            re_rect_t image=rect(x,base-ascent(it),w,ascent(it)+descent(it));
            push_cmd(l,(re_paint_cmd_t){.kind=RE_PAINT_INLINE_IMG,.node=it->node,.box=image,.baseline=(int16_t)base},NULL);
            fire_hit(l,it,image);
        } else if(it->kind==I_PAD) {
            // 行内留白只推进横坐标，背景已在前方统一绘制。/ Inline padding advances x; its backdrop is painted above.
        } else {
            re_rect_t r=rect(x,base-ascent(it),w,ascent(it)+descent(it));
            unsigned flag=it->kind==I_GENERATED?RE_PAINT_NOTE_FALLBACK:0;
            push_cmd(l,(re_paint_cmd_t){.kind=RE_PAINT_LIST_MARKER,.node=it->node,.aux=it->note,.flags=(uint8_t)flag,
                .gray=(uint8_t)color(s),.box=r,.baseline=(int16_t)base},NULL);fire_hit(l,it,r);
        }
        if (justify && i+span<n && justify_gap(&l->line[i+span-1],&l->line[i+span],justify_mode)){
            w+=(int)(((gaps_seen+1)*spare)/gaps-(gaps_seen*spare)/gaps);++gaps_seen;
        }
        x+=w;i+=span;
    }
    if(hyw && n){
        inline_t i=l->line[n-1];i.offset+=i.bytes;
        glyph_run(l,&i,0,x,base,hyw,style(l,i.node),RE_PAINT_TEXT_RUN,RE_PAINT_GENERATED_HYPHEN,0);
    }
    b->first_line=false;++l->visual;
    l->y=l->measure_only ? l->y+h : min(bottom(l),l->y+h);
    memmove(l->line,l->line+take,(l->count-take)*sizeof(l->line[0])); l->count-=take;
    while(l->count && (l->line[0].flags&I_SPACE)){--l->count;memmove(l->line,l->line+1,l->count*sizeof(l->line[0]));}
    if(!l->count)l->rubies=0;
}
typedef struct { layout_t *layout; unsigned word,at,advance; } native_hyphen_t;

static int64_t native_hyphen_width(void *ctx,size_t boundary) {
    native_hyphen_t *s=ctx;
    layout_t *l=s->layout;
    unsigned end=s->word+(unsigned)boundary;
    while(s->at<end)s->advance+=l->line[s->at++].width;
    return s->advance+measure(l,style(l,l->line[end-1].node),'-').advance;
}

static unsigned hyphen_at(layout_t *l,unsigned fit) {
    if(!l->g->english_hyphen||!l->m||!l->m->hyphen||!fit||fit>=l->count||!re_line_ascii_letter(l->line[fit].cp))return 0;
    unsigned a=fit,b=fit;
    while(a&&l->line[a-1].kind==I_TEXT&&re_line_ascii_letter(l->line[a-1].cp))--a;
    while(b<l->count&&l->line[b].kind==I_TEXT&&re_line_ascii_letter(l->line[b].cp))++b;
    if(b==l->count || b-a>RE_LINE_ENGLISH_LIMIT || b-a<5)return 0;
    char word[RE_LINE_ENGLISH_LIMIT];for(unsigned i=a;i<b;++i)word[i-a]=(char)l->line[i].cp;
    native_hyphen_t state={.layout=l,.word=a};
    size_t best=re_line_hyphen_fit(l->m->hyphen(word,b-a),1,fit-a,room(l),native_hyphen_width,&state,NULL);
    return best?a+(unsigned)best:0;
}
/* 溢出词仍贴着缓冲末端时断词表看不到完整单词；此时先等后续输入，而不是把整词推到下一行。
   The overflow word still touches the buffer edge, so the hyphenation table cannot see it whole;
   wait for more input instead of pushing the whole word down and leaving a gap. */
static bool hyphen_pending(layout_t *l,unsigned fit) {
    if(!l->g->english_hyphen||!l->m||!l->m->hyphen||!fit||fit>=l->count||!re_line_ascii_letter(l->line[fit].cp))return false;
    unsigned a=fit,b=fit;
    while(a&&l->line[a-1].kind==I_TEXT&&re_line_ascii_letter(l->line[a-1].cp))--a;
    while(b<l->count&&l->line[b].kind==I_TEXT&&re_line_ascii_letter(l->line[b].cp))++b;
    return b==l->count && b-a<=RE_LINE_ENGLISH_LIMIT;
}
// 只在溢出时查询标点的实际字框。先试算整串，失败时不改变下一行的字格。
// Query real bounds only on overflow. Plan the whole cluster before changing any cell.
static bool fit_closers(layout_t *l,unsigned first,unsigned end,int excess){
    const re_css_prefs_t *p=re_css_prefs(l->styles);
    const box_t *b=box(l);
    if(!p->body_em)return end-first==1 && excess<=max(1,font(style(l,l->line[first].node))/2);
    if(!first || end-first>CLOSER_LIMIT || !b->prose || l->table_row || l->view ||
       !cjk(l->line[first-1].cp) || (l->line[first-1].flags&I_UNBREAK))return false;
    struct { int left,right,amount; } plan[CLOSER_LIMIT]={0};
    int total=0;
    for(unsigned k=first;k<end;++k){
        const inline_t *t=&l->line[k];
        int ink[2];
        if(t->kind!=I_TEXT || (t->flags&I_UNBREAK))return false;
        if(!l->m || !l->m->horizontal_ink || !l->m->horizontal_ink(l->m->ctx,style(l,t->node),t->cp,ink))continue;
        int left=max(0,ink[0]-2),right=max(0,t->width-ink[1]-2);
        int amount=min(t->width/2,left+right);
        plan[k-first].left=left;plan[k-first].right=right;plan[k-first].amount=amount;
        total+=amount;
    }
    // 只借最外侧真实右边距，最多悬出四分之一字身；内嵌块不能借用相邻区域。
    // Only the outermost edge can borrow up to a quarter em from the physical right margin.
    int hang=b->x+b->w==l->g->width-l->g->right ? min(p->margin_right,p->body_em/4) : 0;
    hang=min(hang,l->line[end-1].width/2);
    // 标点收白还不够时，仅在相邻汉字的空白处收 1 px。先核算，再统一落位。
    // Before hanging, reclaim at most one blank pixel per adjacent CJK pair. Commit only a complete fit.
    unsigned tighten[CLOSER_LIMIT],count=0;
    int need=excess-total;
    if(need>hang+(int)CLOSER_LIMIT)return false;
    if(need>0 && l->m && l->m->horizontal_ink){
        for(unsigned i=1;i<first && i<=CLOSER_LIMIT && (int)count<need;++i){
            const inline_t *t=&l->line[first-i-1];
            int ink[2];
            if(t->kind!=I_TEXT || t->edge!=RE_LINE_FREE || !cjk_gap(t,t+1))break;
            if(l->m->horizontal_ink(l->m->ctx,style(l,t->node),t->cp,ink) && ink[1]>0 && ink[1]+2<=t->width)
                tighten[count++]=first-i-1;
        }
    }
    if(need>hang+(int)count)return false;
    for(unsigned i=0;i<count;++i){
        inline_t *t=&l->line[tighten[i]];
        --t->width;t->note=1;
    }
    int remaining=min(excess,total);
    for(unsigned k=first;k<end && remaining;++k){
        int i=k-first,limit=plan[i].amount;
        int trim=(remaining*limit+total-1)/total;
        total-=limit;remaining-=trim;
        if(!trim)continue;
        int left=clamp(trim/2,max(0,trim-plan[i].right),plan[i].left);
        l->line[k].width-=trim;
        l->line[k].note=(uint16_t)(1+left);
    }
    return true;
}
static bool divider_gap(const inline_t *it){
    uint32_t cp=it->cp;
    return (it->flags&I_SPACE) || cp==0x3000 || cp==0xa0 || (cp>=0x2000 && cp<=0x200a) || cp==0x202f;
}
static bool divider_rule(uint32_t cp){
    return cp==0x2500 || cp==0x2501 || cp==0x2550 || cp==0x2014 || cp==0x2015;
}
static bool joined_rule(const inline_t *it,unsigned remaining){
    return remaining>1 && divider_rule(it->cp) && it[1].cp==it->cp && it[1].width==it->width &&
           it[1].ascent==it->ascent && it[1].descent==it->descent;
}
// 只在短居中行溢出时延迟断行，跨标签检查实测字格。混入正文或超出预算就正常折行。
// Defer only overflowing short centered rows. Inspect measured cells across spans; prose or oversized rows wrap normally.
static bool defer_or_fit_divider(layout_t *l,bool finish){
    const re_css_prefs_t *prefs=re_css_prefs(l->styles);
    if(l->count>128 || !box(l)->first_line || !prefs->book_style || prefs->plain_text ||
       val(box(l)->style,RE_CSS_TEXT_ALIGN)!=RE_CSS_CENTER)return false;
    int space=0,rule=0,marks=0;
    for(unsigned i=0;i<l->count;++i){
        const inline_t *it=&l->line[i];
        if(it->kind!=I_TEXT || it->link || it->rise || val(style(l,it->node),RE_CSS_WHITE_SPACE)!=RE_CSS_WS_NORMAL)return false;
        uint32_t cp=it->cp;
        if(divider_gap(it)){space+=it->width*3/4;continue;}
        if(divider_rule(cp)){
            if(joined_rule(it,l->count-i))rule+=it->width*2/3;
        }else if(cp!='*' && cp!=0xb7 && cp!=0x2022 && !(cp>=0x25a0 && cp<=0x27bf) && !(cp>=0x2b00 && cp<=0x2bff))return false;
        ++marks;
    }
    if(!finish)return true;
    // 先收空白，再重叠等宽连续横线；保留各段末笔和独立符号的完整宽度。
    // Shrink spaces first, then overlap matching strokes. Preserve terminal strokes and standalone symbols.
    int excess=(int)width(l,l->count)-room(l);
    if(marks<2 || space+rule<excess)return false;
    int gaps=min(excess,space),lines=excess-gaps;
    for(unsigned i=0;i<l->count;++i){
        inline_t *it=&l->line[i];
        bool gap=divider_gap(it);
        if(!gap && !joined_rule(it,l->count-i))continue;
        int *remaining=gap?&gaps:&lines,*capacity=gap?&space:&rule;
        if(!*remaining)continue;
        int amount=gap?it->width*3/4:it->width*2/3;
        int cut=(int)((int64_t)(*remaining)*amount/(*capacity));
        *remaining-=cut;*capacity-=amount;
        // 独立绘制收窄的字格，确保绘制与选区使用相同的起点和宽度。
        // Isolate adjusted cells so painting and selection use the same origin and width.
        if(cut){it->width-=cut;it->note=1;}
    }
    return true;
}
static void wrap(layout_t *l,bool finish) {
    while(l->err==ESP_OK&&l->count){
        unsigned cap=(unsigned)room(l),fit=l->count,sum=0;
        for(unsigned i=0;i<l->count;++i){sum+=l->line[i].width;if(sum>cap){fit=i;break;}}
        if(fit==l->count) {if(finish||l->count==LINE_LIMIT)emit_line(l,l->count,false,false,false);break;}
        if(defer_or_fit_divider(l,finish)){
            if(finish)emit_line(l,l->count,false,false,false);
            break;
        }
        if(!fit){emit_line(l,1,true,false,false);continue;}
        if(l->line[fit].kind==I_TEXT && l->line[fit].edge==RE_LINE_CLOSE){
            unsigned first=fit,end=fit+1;
            while(first && l->line[first-1].edge==RE_LINE_CLOSE)--first;
            while(end<l->count && l->line[end].edge==RE_LINE_CLOSE)sum+=l->line[end++].width;
            if(end==l->count && !finish && end<LINE_LIMIT && end-first<=CLOSER_LIMIT)break;
            if(fit_closers(l,first,end,(int)(sum-cap))){
                emit_line(l,end,end<l->count,false,false);continue;
            }
        }
        unsigned split=0;
        for(unsigned k=fit;k;--k) if(can_break(&l->line[k-1],&l->line[k])){split=k;break;}
        // 延迟纯拉丁词，直到有词尾可供语言层断词，或达到缓冲上限。
        // 行内已有空格断点但溢出词仍贴缓冲末端时也要等，否则断词永远用不上、整词被推走。
        // Hold a Latin word until a delimiter makes hyphenation possible, or the buffer cap is reached.
        // Also hold when an earlier space break exists but the overflow word still touches the buffer edge.
        if(!finish && l->count<LINE_LIMIT && re_line_ascii_letter(l->line[l->count-1].cp) &&
           l->count-fit<=RE_LINE_ENGLISH_LIMIT && (!split || hyphen_pending(l,fit)))break;
        unsigned hyp=hyphen_at(l,fit);
        if(hyp>split){emit_line(l,hyp,true,true,false);continue;}
        if(!split){split=fit;while(split>1 && l->line[split-1].edge==RE_LINE_OPEN)--split;}
        emit_line(l,split,true,false,false);
    }
}
static void inline_item(layout_t *l,inline_t item) {
    if(l->err!=ESP_OK)return;
    if(item.kind!=I_PAD)box(l)->trim_indent=false;
    if(l->space_pending){
        if(l->count && l->count<LINE_LIMIT)l->line[l->count++]=l->space;
        l->space_pending=false;
    }
    if(l->count==LINE_LIMIT)wrap(l,true);
    if(l->err!=ESP_OK)return;
    l->line[l->count++]=item;
    wrap(l,false);
}
static void flush(layout_t *l,bool blank){
    bool had=l->count!=0;
    l->space_pending=false;wrap(l,true);
    if(blank&&!had)emit_line(l,0,false,false,true);
}
static void text(layout_t *l,uint32_t id,uint32_t link,int rise){
    const re_node_t *n=node(l,id);const re_style_t *s=style(l,id);
    const char *p=re_dom_text(l->dom,id);int px=font(s),ws=val(s,RE_CSS_WHITE_SPACE);
    bool pre=ws==RE_CSS_WS_PRE||ws==RE_CSS_WS_PRE_WRAP;
    const re_css_prefs_t *pref=re_css_prefs(l->styles);
    bool plain=pref->plain_text;
    const bool uniform=plain && l->g->uniform_plain && !n->parent;
    uint32_t warmed=l->m && l->m->warm_bounds ? 0 : n->text_len;
    const uint32_t start=box(l)->trim_indent && box(l)->first_line?re_indent_start(p,n->text_len,ws):0;
    for(uint32_t off=start;off<n->text_len&&l->err==ESP_OK;){
        uint32_t cp;unsigned step=re_utf8_read_nonzero(p+off,n->text_len-off,&cp);
        if(!step){failure(l,ESP_ERR_INVALID_RESPONSE);return;}
        if(uniform && re_plain_skip(cp,&l->plain_in_line)){off+=step;continue;}
        if(off>=warmed && cp>0x7f){
            size_t bytes=l->m->warm_bounds(l->m->ctx,s,p+off,n->text_len-off);
            warmed=bytes && bytes<n->text_len-off ? off+(uint32_t)bytes : n->text_len;
        }
        if(plain&&l->plain_cr&&cp=='\n'){l->plain_cr=false;off+=step;continue;}
        l->plain_cr=plain&&cp=='\r';
        if((pre||ws==RE_CSS_WS_PRE_LINE)&&(cp=='\n'||cp=='\r')){
            if(!plain&&cp=='\r'&&off+step<n->text_len&&p[off+step]=='\n')++step;
            // 空白行也有结构起点，续读与重排不用推断上一页的字节位置。
            // Blank lines get a structural start so resume and reflow need not infer their source offset.
            if(plain&&!uniform&&!l->count){
                inline_t blank={.node=id,.offset=off,.bytes=(uint8_t)step,.cp=cp};
                inline_item(l,blank);
            }
            flush(l,!uniform);
            if(plain){
                box(l)->first_line=true;
                if (!l->m || !l->m->plain_no_paragraph_gap ||
                    !l->m->plain_no_paragraph_gap(l->m->ctx,re_dom_text_offset(l->dom,id)+off))
                    spacing(l,dim(pref->paragraph_space,px,box(l)->w,0));
            }
            off+=step;continue;
        }
        bool space=ascii_space(cp);re_glyph_metrics_t g=measure(l,s,space?' ':cp);
        if(pre&&cp=='\t')g.advance=(uint16_t)min(4096,g.advance*4);
        inline_t i={.node=id,.offset=off,.cp=cp,.link=link,.bytes=(uint8_t)step,.width=g.advance,.ascent=g.ascent,
                   .descent=g.descent,.rise=(int16_t)rise,.edge=re_line_edge(cp,false),
                   .flags=ws==RE_CSS_WS_PRE||ws==RE_CSS_WS_NOWRAP?I_UNBREAK:0};
        if(space&&!pre){
            i.flags|=I_SPACE;
            if(l->count&&!l->space_pending){
                l->space=i;l->space_pending=true;
                if(l->count<LINE_LIMIT && re_line_ascii_letter(l->line[l->count-1].cp) && (int)width(l,l->count)>room(l)){
                    l->line[l->count++]=i;l->space_pending=false;wrap(l,false);
                }
            }
        }
        else inline_item(l,i);
        off+=step;
    }
}

/* ---- 行内图片与注音 / Inline images and ruby ---- */

static int authored_int(const char *s) {
    int n=0;
    if(!s)return 0;
    while(*s==' ')++s;
    while(*s>='0'&&*s<='9'&&n<=8192)n=n*10+*s++-'0';
    while(*s==' ')++s;
    return !*s || !strcmp(s,"px") ? min(n,4096) : 0;
}
static bool dimensions(layout_t *l,uint32_t id,const re_dom_image_t *image,bool standalone,int *w,int *h){
    const re_style_t *s=style(l,id);
    int px=font(s), maxw=box(l)->w, maxh=bottom(l)-l->g->top;
    uint16_t iw=0,ih=0;
    if(l->m&&l->m->image)(void)l->m->image(l->m->ctx,id,image,&iw,&ih);
    // 仅无声明的大幅独立图使用屏幕带；作者尺寸、链接、行内图与浮动图仍留在版心。
    // Only naturally large standalone art uses the screen band; preserve authored sizes, links, inline art and floats.
    bool projected=(node(l,id)->flags&RE_NODE_PROJECTED_IMAGE)!=0;
    if(projected && (!iw || !ih)){*w=*h=0;return false;}
    bool bleed=standalone && !l->table_row && maxw>=l->g->width-l->g->left-l->g->right && (projected || iw>l->g->width) &&
        l->g->art_width>l->g->width && l->g->art_width<=RE_PAINT_EDGE_MAX &&
        !image->width && !image->height && !val(s,RE_CSS_WIDTH) && !val(s,RE_CSS_HEIGHT) &&
        val(s,RE_CSS_MAX_WIDTH)==RE_CSS_LENGTH(100,RE_CSS_PERCENT);
    if (bleed) maxw=l->g->art_width;
    int sw=dim(val(s,RE_CSS_WIDTH),px,maxw,authored_int(image->width));
    int sh=dim(val(s,RE_CSS_HEIGHT),px,maxh,authored_int(image->height));
    if(sw<=0&&sh<=0){sw=iw?iw:px;sh=ih?ih:px;}
    else if(sw<=0)sw=iw&&ih?(int)((int64_t)sh*iw/ih):sh;
    else if(sh<=0)sh=iw&&ih?(int)((int64_t)sw*ih/iw):sw;
    maxw=clamp(dim(val(s,RE_CSS_MAX_WIDTH),px,maxw,maxw),1,maxw);
    maxh=clamp(dim(val(s,RE_CSS_MAX_HEIGHT),px,maxh,maxh),1,maxh);
    if(sw>maxw){sh=(int)((int64_t)sh*maxw/sw);sw=maxw;}
    if(sh>maxh){sw=(int)((int64_t)sw*maxh/sh);sh=maxh;}
    *w=max(1,sw);*h=max(1,sh);
    return bleed;
}
static void image_item(layout_t *l,uint32_t id,uint32_t link,bool force_block,bool floating){
    const re_style_t *s=style(l,id);
    re_dom_image_t data;
    if(!re_dom_image(l->dom,id,&data))return;
    int fs=font(s);
    if(l->g->hide_images){
        if(link && (node(l,link)->flags&RE_NODE_NOTEREF)){
            inline_t cell={.node=id,.link=link,.kind=I_GENERATED,.width=(uint16_t)(fs*2),.ascent=(uint16_t)(fs*4/5),
                .descent=(uint16_t)(fs/5)};inline_item(l,cell);
        }
        return;
    }
    int w,h;
    bool bleed=dimensions(l,id,&data,!link&&!floating,&w,&h);
    if(!w || !h){
        // 无尺寸的旧图独占一页，只留资源锚点，外层按原办法准备整页位图。
        // A projected raster without dimensions keeps a full-page anchor; the outer view prepares it as before.
        flush(l,false);
        if(l->visual)new_page(l);
        if(l->err!=ESP_OK)return;
        push_cmd(l,(re_paint_cmd_t){.kind=RE_PAINT_BLOCK_IMG,.node=id},NULL);
        ++l->visual;new_page(l);return;
    }
    if(floating && w*100<=box(l)->w*45 && h*2<=bottom(l)-l->g->top){
        flush(l,false);reserve_y(l,h);
        if(l->err!=ESP_OK)return;
        if(l->y<l->float_bottom)l->y=l->float_bottom;
        reserve_y(l,h);
        re_rect_t r=rect(box(l)->x,l->y,w,h);
        push_cmd(l,(re_paint_cmd_t){.kind=RE_PAINT_BLOCK_IMG,.node=id,.box=r},NULL);
        if(link)failure(l,re_page_add_hit(l->page,link,r,false));
        l->float_bottom=l->y+h;l->float_x=box(l)->x+w+max(2,fs/3);++l->visual;
    } else if(bleed||force_block||floating||(!link && (w>box(l)->w/2 || h>fs*3))){
        flush(l,false);reserve_y(l,h);
        if(l->err!=ESP_OK)return;
        int x=box(l)->x,available=box(l)->w;
        int a=val(s,RE_CSS_TEXT_ALIGN);
        if(bleed)x=l->g->art_x+(l->g->art_width-w)/2;
        else if(a==RE_CSS_CENTER || (node(l,id)->flags&RE_NODE_PROJECTED_IMAGE))x+=(available-w)/2;
        else if(a==RE_CSS_END)x+=available-w;
        re_rect_t r=rect(x,l->y,w,h);
        push_cmd(l,(re_paint_cmd_t){.kind=RE_PAINT_BLOCK_IMG,.node=id,.box=r},NULL);
        if(link)failure(l,re_page_add_hit(l->page,link,r,false));
        l->y=min(bottom(l),l->y+h);++l->visual;
    } else {
        int rise=0,up=h,down=0;
        switch(val(s,RE_CSS_VERTICAL_ALIGN)){
        case RE_CSS_MIDDLE:up=(h+fs/2)/2;down=h-up;break;
        case RE_CSS_TEXT_BOTTOM:down=min(h,fs/5);up=h-down;break;
        case RE_CSS_TOP:up=min(h,fs*4/5);down=h-up;break;
        case RE_CSS_SUPER:rise=fs/3;break;
        case RE_CSS_SUB:rise=-fs/5;break;
        default:break;
        }
        inline_item(l,(inline_t){.node=id,.link=link,.kind=I_IMG,.width=(uint16_t)w,.ascent=(uint16_t)up,
                   .descent=(uint16_t)down,.rise=(int16_t)rise});
    }
}
static int text_width(layout_t *l,uint32_t id,int *up,int *down){
    const char *s=re_dom_text(l->dom,id);int width_px=0;
    const re_node_t *n=node(l,id); const re_style_t *st=style(l,id);
    for(uint32_t off=0;off<n->text_len && width_px<=4096;){
        uint32_t cp;unsigned step=re_utf8_read_nonzero(s+off,n->text_len-off,&cp);
        if(!step){failure(l,ESP_ERR_INVALID_RESPONSE);return 0;}
        off+=step;re_glyph_metrics_t g=measure(l,st,cp);
        width_px+=g.advance;*up=max(*up,g.ascent);*down=max(*down,g.descent);
    }
    return min(4096,width_px);
}
static bool ruby_pair(layout_t *l,uint32_t id,uint32_t link){
    uint32_t base=0,rt=0;
    for(uint32_t c=node(l,id)->first_child;c;c=node(l,c)->next_sibling){
        if(node(l,c)->tag==RE_TAG_TEXT){if(base)return false;base=c;}
        else if(node(l,c)->tag==RE_TAG_RT){
            uint32_t a=node(l,c)->first_child;
            if(rt||!a||node(l,a)->tag!=RE_TAG_TEXT||node(l,a)->next_sibling)return false;
            rt=a;
        }else if(node(l,c)->tag!=RE_TAG_RP)return false;
    }
    if(!base||!rt)return false;
    if(l->rubies==LINE_LIMIT || l->count+1>=LINE_LIMIT)flush(l,false);
    if(l->err!=ESP_OK)return true;
    int ba=0,bd=0,ra=0,rd=0;
    int bw=text_width(l,base,&ba,&bd),rw=text_width(l,rt,&ra,&rd);
    if(l->err!=ESP_OK)return true;
    if(bw>box(l)->w || rw>box(l)->w)return false;
    // 普通横排只需要一个 32 KiB 块；有效注音到达时另用一块，避免要求连续 64 KiB。
    // Normal horizontal flow uses one 32 KiB block. Valid ruby takes a second block without requiring a contiguous 64 KiB span.
    if(!l->ruby && !(l->ruby=re_arena_alloc(l->scratch,LINE_LIMIT*sizeof(*l->ruby)))){
        failure(l,ESP_ERR_NO_MEM);return true;
    }
    unsigned which=l->rubies++;
    l->ruby[which]=(ruby_t){.rb=base,.rt=rt,.body_w=(uint16_t)bw,.note_w=(uint16_t)rw,.body_up=(uint16_t)ba,.note_h=(uint16_t)(ra+rd)};
    inline_item(l,(inline_t){.node=id,.kind=I_RUBY,.link=link,.width=(uint16_t)max(bw,rw),.ascent=(uint16_t)(ba+ra+rd+2),
                             .descent=(uint16_t)bd,.note=(uint16_t)which});
    return true;
}

/* ---- 块级格式化 / Block formatting ---- */

static void walk(layout_t *l,uint32_t id,uint32_t link,int rise,unsigned depth);
static bool cell_scan(layout_t *l,uint32_t id,int *word,int *largest,int *pref,unsigned *budget);
static bool cell_rule(layout_t *l,uint32_t id);
static int cell_lines(layout_t *l,uint32_t id,uint32_t link,unsigned depth,int x,int w,int top,int height,bool measure);
static int measure_title(layout_t *l,uint32_t id,unsigned depth) {
    unsigned budget=192;
    int word=0,largest=0,width=0;
    for (uint32_t c=node(l,id)->first_child;c;c=node(l,c)->next_sibling)
        if (!cell_scan(l,c,&word,&largest,&width,&budget)) return 0;
    const int y=l->y,visual=l->visual,x=l->float_x,tail=l->float_bottom;
    l->float_x=l->float_bottom=0; l->measure_only=true;
    int height=cell_lines(l,id,0,depth,box(l)->x,box(l)->w,0,0,true);
    l->measure_only=false; l->y=y; l->visual=visual; l->float_x=x; l->float_bottom=tail;
    return height;
}
static unsigned number_of(layout_t *l,uint32_t id){
    unsigned i=1;
    for(uint32_t c=node(l,id)->prev_sibling;c&&i<9999;c=node(l,c)->prev_sibling)if(node(l,c)->tag==RE_TAG_LI)++i;
    int start=authored_int(re_dom_attr(l->dom,node(l,id)->parent,"start"));
    int explicit_n=authored_int(re_dom_attr(l->dom,id,"value"));
    return explicit_n?(unsigned)explicit_n:i+(unsigned)max(0,start-1);
}
/* ---- 经典横排题头 / Classic horizontal headings ---- */

// 借用刚清空的行缓冲，保留每个标量的原节点和偏移；复杂内容仍按原书流排版。
// Reuse the flushed line buffer, keeping each scalar's node and offset. Rich content stays in flow.
static bool heading_items(layout_t *l,uint32_t id,unsigned *count,unsigned *break_at) {
    for(uint32_t c=node(l,id)->first_child;c;c=node(l,c)->next_sibling){
        const re_node_t *n=node(l,c);
        if(skip(l,c))continue;
        if(n->flags&(RE_NODE_CONTINUED|RE_NODE_TAIL_OPEN))return false;
        if(n->tag==RE_TAG_BR){
            // 先记下唯一的换行位置，收齐文字后再核对是否恰好分隔章号和章名。
            // Record a single break; verify its position against the label after collecting all text.
            if(!*count || *break_at)return false;
            *break_at=*count;
            continue;
        }
        if(n->tag!=RE_TAG_TEXT){
            if(val(style(l,c),RE_CSS_DISPLAY)!=RE_CSS_INLINE || n->tag==RE_TAG_RUBY ||
               n->tag==RE_TAG_SUP || n->tag==RE_TAG_SUB || !heading_items(l,c,count,break_at))return false;
            continue;
        }
        const char *p=re_dom_text(l->dom,c);
        int ws=val(style(l,c),RE_CSS_WHITE_SPACE);
        if(ws!=RE_CSS_WS_NORMAL && ws!=RE_CSS_WS_PRE_WRAP)return false;
        for(uint32_t at=0;at<n->text_len;){
            uint32_t cp;unsigned bytes=re_utf8_read_nonzero(p+at,n->text_len-at,&cp);
            if(!bytes || *count>=128)return false;
            // 兼容投影以 pre-wrap 保留字节；显式换行和制表符仍交给正文流。
            // Projected headings use pre-wrap. Leave explicit breaks and tabs to regular flow.
            if(ws==RE_CSS_WS_PRE_WRAP && ascii_space(cp) && cp!=' ')return false;
            if(ws==RE_CSS_WS_PRE_WRAP || !ascii_space(cp) || (*count && l->line[*count-1].cp!=' ')){
                if(ascii_space(cp))cp=' ';
                l->line[(*count)++]=(inline_t){.node=c,.offset=at,.cp=cp,.bytes=bytes,.edge=re_line_edge(cp,false)};
            }
            at+=bytes;
        }
    }
    return true;
}
static int heading_scale(int n,int px){return (n*px+24)/48;}
static int heading_width(layout_t *l,unsigned a,unsigned b,int px,int *up,int *down){
    int w=0;*up=*down=0;
    for(unsigned i=a;i<b;++i){
        inline_t *t=&l->line[i];
        re_style_t s=*style(l,t->node);s.value[RE_CSS_FONT_SIZE]=RE_CSS_LENGTH(px,RE_CSS_PX);
        re_glyph_metrics_t g=measure(l,&s,t->cp);
        t->width=g.advance;t->ascent=g.ascent;t->descent=g.descent;
        *up=max(*up,g.ascent);*down=max(*down,g.descent);w+=g.advance;
    }
    return w;
}
static void heading_run(layout_t *l,unsigned a,unsigned b,int px,int x,int cy,bool centered,bool label,bool reverse){
    int up=0,down=0,w=0;
    for(unsigned i=a;i<b;++i){up=max(up,l->line[i].ascent);down=max(down,l->line[i].descent);w+=l->line[i].width;}
    if(centered)x-=w/2;
    int base=cy+(up-down)/2;
    while(a<b){
        const inline_t *t=&l->line[a++];
        unsigned len=t->bytes;int width=t->width;
        while(a<b && l->line[a].node==t->node && l->line[a].offset==t->offset+len && l->line[a].cp!=' ' && t->cp!=' '){
            len+=l->line[a].bytes;width+=l->line[a++].width;
        }
        push_cmd(l,(re_paint_cmd_t){.kind=RE_PAINT_TEXT_RUN,.flags=RE_PAINT_CLASSIC_HEADING|(t->cp==' '?RE_PAINT_COLLAPSED_SPACE:0),
            .node=t->node,.offset=t->offset,.length=len,.aux=(uint16_t)px,.pattern=label,.gray=reverse?15:0,
            .box=rect(x,base-up,width,up+down),.baseline=(int16_t)base},NULL);
        x+=width;
    }
}
static bool classic_heading(layout_t *l,uint32_t id){
    const re_css_prefs_t *pref=re_css_prefs(l->styles);
    // 保留旧档 294 px 带高；新档随内容块加高，上下各留至少 4 px，分页和绘制共用。
    // Keep the legacy 294 px band; grow with the block plus 4 px on each side for both paging and paint.
    const int theme=pref->heading_theme,px=pref->heading_px;
    const int block_h=heading_scale(176,px),band=max(294,block_h+8);
    box_t *parent=box(l);
    if(theme<RE_HEADING_EMBLEM || theme>RE_HEADING_PLAIN || px<36 || px>108 ||
       bottom(l)-l->g->top<band || parent->w<160 || l->table_row || (node(l,id)->flags&RE_NODE_TAIL_OPEN))return false;
    unsigned n=0,break_at=0;
    if(!heading_items(l,id,&n,&break_at))return false;
    while(n && l->line[n-1].cp==' ')--n;
    if(!n)return false;
    // 只拆原文中的章号，不用目录替换标题。/ Split only a source label, never substitute the TOC.
    unsigned label=0,start=0;
    for(unsigned k=0;k+1<n && k<8;++k){
        uint32_t cp=l->line[k].cp;
        if(cp==0x7ae0 || (l->line[0].cp==0x7b2c && (cp==0x5377 || cp==0x56de || cp==0x8282))){
            label=start=k+1;
            while(start<n && (l->line[start].cp==' ' || l->line[start].cp==0x3000 || l->line[start].cp==0xa0))++start;
            if(start==n)label=start=0;
            break;
        }
    }
    // 经典样式已将章号单独排一行；其他位置的换行必须由原书流保留。
    // Classic labels already occupy a separate line. Preserve other breaks in authored flow.
    if(break_at && (!label || break_at<label || break_at>start))return false;
    const bool frame=theme==RE_HEADING_FRAME,mark=theme==RE_HEADING_MARK,emblem=theme==RE_HEADING_EMBLEM;
    const bool centered=!frame&&!mark;
    const int x=parent->x,w=parent->w,mid=x+w/2,tx=centered?mid:x+(frame?58:44),room=w-(frame?102:mark?68:0)-2;
    // 两行也放不下时退回原文流，不截断标题。/ Fall back to normal flow rather than truncating a third line.
    int size=px,up,down;
    unsigned split=n;
    for(;;){
        int total=heading_width(l,start,n,size,&up,&down);
        split=n;
        if(total<=room && up+down<=heading_scale(frame && label?56:68,px))break;
        if(total<=2*room && 2*(up+down)+heading_scale(6,px)<=heading_scale(label?116:148,px)){
            int used=0;
            for(unsigned k=start;k+1<n;++k){
                used+=l->line[k].width;
                if(used>room)break;
                if(total-used<=room && can_break(&l->line[k],&l->line[k+1]))split=k+1;
            }
            if(split<n)break;
        }
        if(size<=28)return false;
        size=max(28,min(size-2,total>2*room?size*2*room/total:size-2));
    }
    const bool wrapped=split<n;
    const int pitch=up+down+heading_scale(6,px),small=wrapped?max(16,size/2):px/2;
    int label_w=heading_width(l,0,label,small,&up,&down);
    int pill_w=label_w+heading_scale(wrapped?36:44,px),pill_h=heading_scale(wrapped?40:54,px);
    if(label_w>room || up+down>pill_h || (emblem && label && pill_w>w))return false;
    if(!l->visual && l->y+band>bottom(l))return false;
    if(l->float_bottom>l->y)l->y=l->float_bottom;
    if(l->visual)spacing(l,parent->last_margin);
    parent->last_margin=0;
    reserve_y(l,band+normal_line(parent->style)*2);
    if(l->err!=ESP_OK)return true;
    const int top=l->y+(band-block_h)/2;
    int ly=top+heading_scale(wrapped?26:theme==RE_HEADING_PLAIN?25:mark?46:48,px);
    int ty=top+heading_scale(theme==RE_HEADING_PLAIN?108:label?(mark?132:136):frame?87:103,px);
    if(wrapped)ty=top+heading_scale(label?110:94,px)-pitch/2;
    re_rect_t r={0};
    if(emblem && label)r=rect(mid-pill_w/2,ly-pill_h/2,pill_w,pill_h);
    else if(frame)r=rect(x+24,top+heading_scale(6,px),w-48,heading_scale(162,px));
    else if(mark)r=rect(x+16,top+heading_scale(label?22:wrapped?20:55,px),8,heading_scale(label||wrapped?146:96,px));
    else if(!emblem){int len=min(w,heading_scale(264,px));r=rect(mid-len/2,top+heading_scale(170,px),len,1);}
    push_cmd(l,(re_paint_cmd_t){.kind=RE_PAINT_DECORATED_HEADING,.node=id,.flags=RE_PAINT_CLASSIC_HEADING,
        .aux=(uint16_t)theme,.box=r},NULL);
    heading_run(l,0,label,small,tx,ly,centered,true,emblem);
    heading_run(l,start,split,size,tx,ty,centered,false,false);
    if(wrapped)heading_run(l,split,n,size,tx,ty+pitch,centered,false,false);
    l->y+=band;++l->visual;
    return true;
}

static bool flex_row(layout_t *l,box_t *b,uint32_t link,unsigned depth,int lead,int tail);

static void block(layout_t *l,uint32_t id,uint32_t link,unsigned depth){
    if(l->depth>=BOX_FRAME_LIMIT)return;
    const re_style_t *s=style(l,id);const re_node_t *n=node(l,id);
    int size=font(s),d=val(s,RE_CSS_DISPLAY);
    box_t *parent=box(l);
    bool continued=(n->flags&RE_NODE_CONTINUED)!=0;
    bool heading=n->tag>=RE_TAG_H1&&n->tag<=RE_TAG_H6 &&
        (!(n->flags&RE_NODE_PROJECTED_PARAGRAPH)||id==re_css_heading(l->styles));
    flush(l,false);
    if(l->err!=ESP_OK)return;
    if(val(s,RE_CSS_CLEAR) && l->float_bottom>l->y)l->y=l->float_bottom;
    if(val(s,RE_CSS_BREAK_BEFORE)==RE_CSS_BREAK_ALWAYS && l->visual && !continued)new_page(l);
    bool decorated=!l->view && !l->measure_only && id==re_css_heading(l->styles);
    if(decorated && !link && classic_heading(l,id)){
        if(val(s,RE_CSS_BREAK_AFTER)==RE_CSS_BREAK_ALWAYS && l->err==ESP_OK)new_page(l);
        return;
    }
    int title_height=decorated?measure_title(l,id,depth):0;
    int margin[4],padding[4];
    box_t *b=&l->stack[l->depth];
    *b=(box_t){.style=s,.node=id,.first_line=!continued};
    b->trim_indent=!l->view && re_css_reader_indent(l->styles,l->dom,id);
    for(unsigned i=0;i<4;++i){
        margin[i]=clamp(dim(val(s,RE_CSS_MARGIN_T+i),size,parent->w,0),-MAX_GAP,MAX_GAP);
        padding[i]=clamp(dim(val(s,RE_CSS_PADDING_T+i),size,parent->w,0),0,parent->w/3);
        if(val(s,RE_CSS_BORDER_STYLE_T+i)!=RE_CSS_BORDER_NONE)b->border[i]=clamp(dim(val(s,RE_CSS_BORDER_WIDTH_T+i),size,parent->w,0),0,32);
    }
    if(continued){margin[0]=0;padding[0]=0;b->border[0]=0;}
    if(l->y>l->g->top && l->visual)spacing(l,collapse(parent->last_margin,margin[0]));
    parent->last_margin=0;
    const bool auto_l=re_css_unit(val(s,RE_CSS_MARGIN_L))==RE_CSS_AUTO;
    const bool auto_r=re_css_unit(val(s,RE_CSS_MARGIN_R))==RE_CSS_AUTO;
    int insetL=auto_l?0:clamp(margin[3],-parent->x,parent->w-4),insetR=auto_r?0:clamp(margin[1],0,parent->w-4);
    b->outer_x=parent->x+insetL;b->outer_w=max(4,parent->w-insetL-insetR);
    int box_width=dim(val(s,RE_CSS_WIDTH),size,parent->w,b->outer_w);
    // 原图宽度在替换元素阶段应用，避免把百分比在块盒与图像上重复解析。
    // Replaced images resolve authored width at image layout, not twice through the block box.
    if(n->tag!=RE_TAG_IMG&&n->tag!=RE_TAG_IMAGE){
        int avail=b->outer_w;
        b->outer_w=clamp(box_width,4,avail);
        if(b->outer_w<avail){
            int spare=avail-b->outer_w;
            if(auto_l && auto_r)b->outer_x+=spare/2;
            else if(auto_l)b->outer_x+=spare;
        }
    }
    int left=min(b->outer_w-4,padding[3]+b->border[3]);
    b->x=b->outer_x+left;b->w=max(4,b->outer_w-left-padding[1]-b->border[1]);
    b->first_indent=clamp(dim(val(s,RE_CSS_TEXT_INDENT),size,b->w,0),-b->x,b->w-4);
    int lead=b->border[0]+padding[0];
    b->lead=lead;
    int need=title_height?title_height:lead+normal_line(s);
    if(heading||val(s,RE_CSS_BREAK_INSIDE)==RE_CSS_BREAK_AVOID)need+=normal_line(parent->style)*2;
    if (title_height && l->float_bottom>l->y) l->y=l->float_bottom;
    const re_css_prefs_t *pref=re_css_prefs(l->styles);
    b->prose=pref->body_em && size==pref->font_px && !heading && !decorated && !lead && !padding[2] &&
        !b->border[2] && !b->border[1] && !b->border[3] && !l->table_row &&
        val(s,RE_CSS_BREAK_INSIDE)!=RE_CSS_BREAK_AVOID && val(s,RE_CSS_BACKGROUND)==RE_CSS_GRAY_TRANSPARENT &&
        (n->tag==RE_TAG_P || n->tag==RE_TAG_DIV || n->tag==RE_TAG_BODY || (n->flags&RE_NODE_PROJECTED_PARAGRAPH));
    if((d==RE_CSS_FLEX || d==RE_CSS_TABLE) && !decorated && !continued && !(n->flags&RE_NODE_TAIL_OPEN) &&
       flex_row(l,b,link,depth,lead,padding[2]+b->border[2])){
        parent->last_margin=margin[2];
        if(val(s,RE_CSS_BREAK_AFTER)==RE_CSS_BREAK_ALWAYS&&l->visual&&l->err==ESP_OK)new_page(l);
        return;
    }
    // 在取得首行墨迹前不预扣整行；有装饰的盒子仍整体预留。/ Defer plain first lines until ink is known, not decorated boxes.
    if(!b->prose)reserve_y(l,need);
    if(l->err!=ESP_OK)return;
    ++l->depth;
    borders_open(l,b,false);
    if (title_height && title_height<=bottom(l)-l->y) {
        const re_css_prefs_t *prefs=re_css_prefs(l->styles);
        push_cmd(l,(re_paint_cmd_t){.kind=RE_PAINT_DECORATED_HEADING,.node=id,.aux=prefs->heading_theme,
            .box=rect(b->outer_x,l->y,b->outer_w,0),.gray=(uint8_t)color(s)},&b->ornament);
    }
    l->y=min(bottom(l),l->y+lead);
    if(n->tag==RE_TAG_HR){
        int len=max(1,min(b->w,b->outer_w));
        if(!b->border[0])push_cmd(l,(re_paint_cmd_t){.node=id,.kind=RE_PAINT_LINE_RULE,.gray=(uint8_t)color(s),
            .pattern=RE_CSS_SOLID,.box=rect(b->x,l->y,len,1)},NULL);
        l->y=min(bottom(l),l->y+max(1,normal_line(s)/5));++l->visual;
    }else if(n->tag==RE_TAG_IMG||n->tag==RE_TAG_IMAGE)image_item(l,id,link,true,val(s,RE_CSS_FLOAT)==RE_CSS_FLOAT_LEFT);
    else {
        if(d==RE_CSS_LIST_ITEM&&val(s,RE_CSS_LIST_STYLE)!=RE_CSS_LIST_NONE&&!continued){
            re_glyph_metrics_t g=measure(l,s,'0');
            unsigned count=number_of(l,id);
            inline_item(l,(inline_t){.node=id,.kind=I_MARK,.width=(uint16_t)min(b->w/3,g.advance*(count>=10?4:3)),
                              .ascent=g.ascent,.descent=g.descent,.note=(uint16_t)count});
        }
        for(uint32_t c=n->first_child;c && l->err==ESP_OK;c=node(l,c)->next_sibling){
            walk(l,c,link,0,depth+1);
            // 退回单列时仍分隔相邻标签与数值。/ Keep adjacent labels and values separate in single-column fallback.
            if(d==RE_CSS_FLEX)flush(l,false);
        }
        flush(l,false);
    }
    if(l->y<l->float_bottom && (n->tag==RE_TAG_FIGURE||n->tag==RE_TAG_BODY))l->y=l->float_bottom;
    if(!(n->flags&RE_NODE_TAIL_OPEN))l->y=min(bottom(l),l->y+padding[2]+b->border[2]);
    borders_close(b,l->y,(n->flags&RE_NODE_TAIL_OPEN)!=0);
    --l->depth;
    parent->last_margin=margin[2];
    if(val(s,RE_CSS_BREAK_AFTER)==RE_CSS_BREAK_ALWAYS&&l->visual&&l->err==ESP_OK)new_page(l);
}
/* ---- 双遍表格与逐行降级 / Two-pass table grid and row fallback ---- */

#define TABLE_COLS 6u
#define TABLE_ROWS 256u
#define TABLE_CELL_SCAN 384u

static bool cell_tag(unsigned t){return t==RE_TAG_TD || t==RE_TAG_TH;}
static bool rowgroup(unsigned t){return t==RE_TAG_THEAD||t==RE_TAG_TBODY||t==RE_TAG_TFOOT;}
static uint32_t row_from(layout_t *l,uint32_t id,uint32_t table){
    while(id){
        unsigned t=node(l,id)->tag;
        if(t==RE_TAG_TR&&!skip(l,id))return id;
        if(rowgroup(t)&&!skip(l,id)&&node(l,id)->first_child){id=node(l,id)->first_child;continue;}
        while(id!=table&&!node(l,id)->next_sibling)id=node(l,id)->parent;
        if(id==table)return 0;
        id=node(l,id)->next_sibling;
    }
    return 0;
}
static uint32_t row_after(layout_t *l,uint32_t id,uint32_t table){
    while(id!=table&&!node(l,id)->next_sibling)id=node(l,id)->parent;
    return id==table?0:row_from(l,node(l,id)->next_sibling,table);
}
static bool cell_scan(layout_t *l,uint32_t id,int *word,int *largest,int *pref,unsigned *budget){
    if(!*budget)return false;
    --*budget;
    if(skip(l,id))return true;
    unsigned t=node(l,id)->tag;
    if(t==RE_TAG_TEXT){
        const char *text=re_dom_text(l->dom,id);uint32_t bytes=node(l,id)->text_len;
        for(uint32_t off=0;off<bytes;){
            uint32_t cp;unsigned step=re_utf8_read_nonzero(text+off,bytes-off,&cp);
            if(!step){failure(l,ESP_ERR_INVALID_RESPONSE);return false;}
            off+=step;
            int w=measure(l,style(l,id),cp).advance;
            if(ascii_space(cp)||cjk(cp)){
                *largest=max(*largest,max(*word,cjk(cp)?w:0));*word=0;
            }else *word=min(8192,*word+w);
            *pref=min(8192,*pref+w);
        }
        return true;
    }
    if(t==RE_TAG_BR){*largest=max(*largest,*word);*word=0;return true;}
    int display=val(style(l,id),RE_CSS_DISPLAY);
    if(display!=RE_CSS_INLINE || t==RE_TAG_RUBY || t==RE_TAG_P || t==RE_TAG_TABLE || t==RE_TAG_SVG ||
       t==RE_TAG_IMG || t==RE_TAG_IMAGE || val(style(l,id),RE_CSS_FLOAT)) return false;
    for(uint32_t c=node(l,id)->first_child;c;c=node(l,c)->next_sibling)
        if(!cell_scan(l,c,word,largest,pref,budget))return false;
    return true;
}
static int cell_inset(layout_t *l,const re_style_t *s,int basis,unsigned i){
    (void)l;
    int fs=font(s);
    int pad=clamp(dim(val(s,RE_CSS_PADDING_T+i),fs,basis,0),0,basis/3);
    int border=val(s,RE_CSS_BORDER_STYLE_T+i)!=RE_CSS_BORDER_NONE?clamp(dim(val(s,RE_CSS_BORDER_WIDTH_T+i),fs,basis,0),0,32):0;
    return pad+border;
}
static bool table_widths(layout_t *l,uint32_t id,int w,bool shrink,int *chosen,unsigned *columns){
    int minimum[TABLE_COLS]={0},preferred[TABLE_COLS]={0};
    unsigned rows=0, cols=0;
    for(uint32_t r=row_from(l,node(l,id)->first_child,id);r;r=row_after(l,r,id)){
        if(++rows>TABLE_ROWS)return false;
        unsigned col=0;
        for(uint32_t c=node(l,r)->first_child;c;c=node(l,c)->next_sibling){
            if(skip(l,c)||!cell_tag(node(l,c)->tag))continue;
            if(col==TABLE_COLS||authored_int(re_dom_attr(l->dom,c,"colspan"))>1||authored_int(re_dom_attr(l->dom,c,"rowspan"))>1)return false;
            unsigned budget=TABLE_CELL_SCAN;
            int word=0,largest=0,pref=0;
            for(uint32_t v=node(l,c)->first_child;v;v=node(l,v)->next_sibling)
                if(!cell_scan(l,v,&word,&largest,&pref,&budget))return false;
            const re_style_t *s=style(l,c);
            int chrome=cell_inset(l,s,w,1)+cell_inset(l,s,w,3);
            int authored_w=re_css_unit(val(s,RE_CSS_WIDTH))==RE_CSS_AUTO?0:clamp(dim(val(s,RE_CSS_WIDTH),font(s),w,0),0,w);
            int floor_w=authored_w?max(authored_w,largest):max(font(s)*2,largest);
            int want_w=authored_w?max(authored_w,pref):max(font(s)*2,pref);
            largest=max(largest,word);
            minimum[col]=max(minimum[col],max(floor_w,largest)+chrome);
            preferred[col]=max(preferred[col],max(want_w,largest)+chrome);
            ++col;
        }
        if(!cols)cols=col;
        if(cols!=col||!cols)return false;
    }
    if(cols<2)return false;
    int total=0,demand=0,pref_total=0;
    for(unsigned i=0;i<cols;++i){total+=minimum[i];demand+=preferred[i]-minimum[i];pref_total+=preferred[i];}
    if(total>w)return false;
    int target=shrink?min(w,pref_total):w;
    int left=target-total,remaining=left;
    for(unsigned i=0;i<cols;++i){
        int extra=i+1==cols?remaining:demand?left*(preferred[i]-minimum[i])/demand:left/(int)cols;
        chosen[i]=minimum[i]+extra;remaining-=extra;
    }
    *columns=cols;
    return true;
}
static void cell_setup(layout_t *l,box_t *b,uint32_t id,int x,int w){
    *b=(box_t){.style=style(l,id),.node=id,.outer_x=x,.outer_w=w,.first_line=true};
    for(unsigned i=0;i<4;++i)if(val(b->style,RE_CSS_BORDER_STYLE_T+i)!=RE_CSS_BORDER_NONE)
        b->border[i]=clamp(dim(val(b->style,RE_CSS_BORDER_WIDTH_T+i),font(b->style),w,0),0,32);
    int left=cell_inset(l,b->style,w,3), right=cell_inset(l,b->style,w,1);
    b->x=x+min(w-4,left);b->w=max(4,w-left-right);
}
static int cell_lines(layout_t *l,uint32_t id,uint32_t link,unsigned depth,int x,int w,int top,int height,bool measure){
    box_t *b=&l->stack[l->depth++];
    cell_setup(l,b,id,x,w);
    l->y=top;
    if(!measure)borders_open(l,b,false);
    l->y+=cell_inset(l,b->style,w,0);
    int start=l->y;
    for(uint32_t c=node(l,id)->first_child;c&&l->err==ESP_OK;c=node(l,c)->next_sibling){
        if(skip(l,c))continue;
        // 只有预检通过的双层文字栏可包含段落；不进入会自行分页的普通块布局。
        // Only preflighted text columns contain paragraphs. Keep them out of the paginating block path.
        if(val(b->style,RE_CSS_DISPLAY)==RE_CSS_TABLE_CELL && cell_rule(l,c)){
            box_t *line=&l->stack[l->depth];
            cell_setup(l,line,c,b->x,b->w);
            if(!measure)borders_open(l,line,false);
            l->y+=line->border[0]+line->border[2];
            if(!measure)borders_close(line,l->y,false);
        }else if(node(l,c)->tag==RE_TAG_P){
            flush(l,false);
            const re_style_t *p=style(l,c);
            int mt=dim(val(p,RE_CSS_MARGIN_T),font(p),b->w,0);
            l->y+=clamp(collapse(b->last_margin,mt),0,MAX_GAP);
            cell_lines(l,c,link,depth+1,b->x,b->w,l->y,0,measure);
            b->last_margin=dim(val(p,RE_CSS_MARGIN_B),font(p),b->w,0);
        }else walk(l,c,link,0,depth+1);
    }
    flush(l,false);
    if(l->y==start)l->y+=normal_line(b->style);
    l->y+=cell_inset(l,b->style,w,2);
    if(!measure)borders_close(b,height?top+height:l->y,false);
    --l->depth;
    return l->y-top;
}
static bool table(layout_t *l,uint32_t id,uint32_t link,unsigned depth){
    if(l->depth>=BOX_FRAME_LIMIT-1)return false;
    box_t *parent=box(l);
    const re_style_t *s=style(l,id);
    const int sz=font(s);
    const bool auto_l=re_css_unit(val(s,RE_CSS_MARGIN_L))==RE_CSS_AUTO;
    const bool auto_r=re_css_unit(val(s,RE_CSS_MARGIN_R))==RE_CSS_AUTO;
    int insetL=auto_l?0:clamp(dim(val(s,RE_CSS_MARGIN_L),sz,parent->w,0),-parent->x,parent->w-4);
    int insetR=auto_r?0:clamp(dim(val(s,RE_CSS_MARGIN_R),sz,parent->w,0),0,parent->w-4);
    int avail=max(4,parent->w-insetL-insetR);
    const bool explicit_w=re_css_unit(val(s,RE_CSS_WIDTH))!=RE_CSS_AUTO;
    int w=explicit_w?clamp(dim(val(s,RE_CSS_WIDTH),sz,parent->w,avail),4,avail):avail;
    int widths[TABLE_COLS]={0};unsigned cols=0;
    if(!table_widths(l,id,w,!explicit_w && (auto_l || auto_r),widths,&cols))return false;
    int used_w=0;
    for(unsigned i=0;i<cols;++i)used_w+=widths[i];
    int x=parent->x+insetL;
    if(used_w<avail){
        if(auto_l && auto_r)x+=(avail-used_w)/2;
        else if(auto_l)x+=avail-used_w;
    }
    flush(l,false);
    if(l->err!=ESP_OK)return true;
    if(l->float_bottom>l->y)l->y=l->float_bottom;
    int row_heights[TABLE_ROWS];unsigned nr=0;
    // 精确预排同一批行内项，禁用写命令/翻页；过高的原子行整表改走卡片。
    // Dry-run the same inline formatting without commands or paging; oversized rows use card fallback.
    int saved_y=l->y,saved_visual=l->visual,saved_x=l->float_x,saved_b=l->float_bottom;
    l->measure_only=true;l->float_x=l->float_bottom=0;
    bool compact=true;
    for(uint32_t r=row_from(l,node(l,id)->first_child,id);r;r=row_after(l,r,id)){
        int h=1;unsigned col=0;
        for(uint32_t c=node(l,r)->first_child;c;c=node(l,c)->next_sibling){
            if(skip(l,c)||!cell_tag(node(l,c)->tag))continue;
            h=max(h,cell_lines(l,c,link,depth,x,widths[col++],0,0,true));
        }
        if(h>bottom(l)-l->g->top){compact=false;break;}
        row_heights[nr++]=h;
    }
    l->measure_only=false;l->y=saved_y;l->visual=saved_visual;l->float_x=saved_x;l->float_bottom=saved_b;
    if(!compact)return false;
    spacing(l,collapse(parent->last_margin,dim(val(s,RE_CSS_MARGIN_T),font(s),w,0)));
    for(uint32_t it=node(l,id)->first_child;it && l->err==ESP_OK;it=node(l,it)->next_sibling)
        if(node(l,it)->tag==RE_TAG_CAPTION)walk(l,it,link,0,depth+1);
    unsigned row=0;
    for(uint32_t r=row_from(l,node(l,id)->first_child,id);r&&l->err==ESP_OK;r=row_after(l,r,id)){
        int height=row_heights[row++];
        reserve_y(l,height);
        if(l->err!=ESP_OK)break;
        int y=l->y,left=x;
        unsigned col=0;
        l->table_row=true;
        for(uint32_t c=node(l,r)->first_child;c&&l->err==ESP_OK;c=node(l,c)->next_sibling){
            if(skip(l,c)||!cell_tag(node(l,c)->tag))continue;
            int cw=widths[col++];
            (void)cell_lines(l,c,link,depth,left,cw,y,height,false);
            left+=cw;
        }
        l->table_row=false;l->y=y+height;++l->visual;
    }
    parent->last_margin=dim(val(s,RE_CSS_MARGIN_B),font(s),w,0);
    return true;
}

/* ---- 有界单行文字布局 / Bounded single-row text flex ---- */

typedef struct {
    uint32_t id;
    int x,w,h,minimum;
} flex_item_t;

static bool flex_space(layout_t *l,uint32_t id){
    if(node(l,id)->tag!=RE_TAG_TEXT)return false;
    const char *p=re_dom_text(l->dom,id);
    for(uint32_t i=0;i<node(l,id)->text_len;++i)if(!ascii_space((uint8_t)p[i]))return false;
    return true;
}

// 表格装饰线通常是一个空块的上边框。/ Table separators commonly use the top border of an empty block.
static bool cell_rule(layout_t *l,uint32_t id){
    const re_style_t *s=style(l,id);
    return node(l,id)->tag==RE_TAG_SPAN && !node(l,id)->first_child && val(s,RE_CSS_DISPLAY)==RE_CSS_BLOCK &&
        !val(s,RE_CSS_FLOAT) && val(s,RE_CSS_BORDER_STYLE_T)!=RE_CSS_BORDER_NONE &&
        !val(s,RE_CSS_BREAK_BEFORE) && !val(s,RE_CSS_BREAK_AFTER) && !val(s,RE_CSS_WIDTH) &&
        dim(val(s,RE_CSS_HEIGHT),font(s),1,0)==0;
}
static bool flex_measure(layout_t *l,flex_item_t *item,int basis,unsigned *budget){
    uint32_t id=item->id;
    const re_style_t *s=style(l,id);
    int display=val(s,RE_CSS_DISPLAY);
    if((display!=RE_CSS_INLINE && display!=RE_CSS_BLOCK && display!=RE_CSS_INLINE_BLOCK && display!=RE_CSS_TABLE_CELL) ||
       val(s,RE_CSS_FLOAT) || val(s,RE_CSS_BREAK_BEFORE) || val(s,RE_CSS_BREAK_AFTER))return false;
    switch(node(l,id)->tag){
    case RE_TAG_P: case RE_TAG_DIV: case RE_TAG_SPAN: case RE_TAG_STRONG: case RE_TAG_B:
    case RE_TAG_SMALL: case RE_TAG_I: case RE_TAG_EM: break;
    default:return false;
    }
    uint32_t only=node(l,id)->first_child;
    if(display==RE_CSS_TABLE_CELL && only && !node(l,only)->next_sibling && cell_rule(l,only)){
        item->w=item->minimum=4;return true;
    }
    int word=0,largest=0,pref=0;
    bool paragraphs=false;
    for(uint32_t c=node(l,id)->first_child;c;c=node(l,c)->next_sibling){
        if(skip(l,c))continue;
        if(node(l,c)->tag==RE_TAG_P){
            const re_style_t *p=style(l,c);
            if(!*budget || (!paragraphs && pref) || val(p,RE_CSS_DISPLAY)!=RE_CSS_BLOCK || val(p,RE_CSS_FLOAT) ||
               val(p,RE_CSS_BREAK_BEFORE) || val(p,RE_CSS_BREAK_AFTER))return false;
            --*budget;paragraphs=true;
            int line=0;word=0;
            for(uint32_t t=node(l,c)->first_child;t;t=node(l,t)->next_sibling)
                if(!cell_scan(l,t,&word,&largest,&line,budget))return false;
            largest=max(largest,word);pref=max(pref,line);
        }else if(!flex_space(l,c) && (paragraphs || !cell_scan(l,c,&word,&largest,&pref,budget)))return false;
    }
    if(!pref)return false;
    int inset=cell_inset(l,s,basis,3)+cell_inset(l,s,basis,1);
    item->minimum=max(4,max(largest,word))+inset;
    item->w=max(item->minimum,pref+inset);
    return true;
}

static bool flex_row(layout_t *l,box_t *b,uint32_t link,unsigned depth,int lead,int tail){
    const re_style_t *s=b->style;
    if(l->measure_only || l->table_row || l->view || l->depth+3>BOX_FRAME_LIMIT || l->y<l->float_bottom ||
       val(s,RE_CSS_FLEX_DIRECTION) || val(s,RE_CSS_FLEX_WRAP))return false;
    flex_item_t items[TABLE_COLS];
    // CSS 表格可省略行标签。只处理一排合计 100% 的直接单元格，其余沿用分块回退。
    // A CSS table can omit the row wrapper. Admit only one row of direct cells totaling 100%.
    const bool cells=val(s,RE_CSS_DISPLAY)==RE_CSS_TABLE;
    unsigned budget=TABLE_CELL_SCAN;
    int n=0,grow=0,halves=0,used=0,minimum=0,percent=0;
    for(uint32_t c=node(l,b->node)->first_child;c;c=node(l,c)->next_sibling){
        if(skip(l,c) || flex_space(l,c))continue;
        if(n==(int)TABLE_COLS)return false;
        const re_style_t *cs=style(l,c);
        if(cells!=(val(cs,RE_CSS_DISPLAY)==RE_CSS_TABLE_CELL))return false;
        if(cells){
            int v=val(cs,RE_CSS_WIDTH);
            if(re_css_unit(v)!=RE_CSS_PERCENT || v<=RE_CSS_LENGTH(0,RE_CSS_PERCENT) || v>RE_CSS_LENGTH(100,RE_CSS_PERCENT))return false;
            percent+=v-RE_CSS_LENGTH(0,RE_CSS_PERCENT);
        }else if(val(cs,RE_CSS_WIDTH)==RE_CSS_LENGTH(50,RE_CSS_PERCENT))++halves;
        else if(val(cs,RE_CSS_WIDTH))return false;
        grow+=val(cs,RE_CSS_FLEX_GROW);
        flex_item_t *it=&items[n++];it->id=c;
        if(!flex_measure(l,it,b->w,&budget))return false;
        if(cells){
            it->w=dim(percent+RE_CSS_LENGTH(0,RE_CSS_PERCENT),font(cs),b->w,0)-used;
        }
        used+=it->w;minimum+=it->minimum;
    }
    if(cells && (percent!=RE_CSS_LENGTH(100,RE_CSS_PERCENT)-RE_CSS_LENGTH(0,RE_CSS_PERCENT) || grow || val(s,RE_CSS_GAP)))return false;
    // 对称装饰表格的中栏装不下一个字形时，从两侧空线等量借宽，不拆成三个块。
    // Borrow equally from two empty rules when a centered cell would otherwise split the table.
    if(cells && n==3 && items[1].w<items[1].minimum &&
       val(style(l,items[0].id),RE_CSS_WIDTH)==val(style(l,items[2].id),RE_CSS_WIDTH) &&
       val(style(l,items[1].id),RE_CSS_TEXT_ALIGN)==RE_CSS_CENTER &&
       cell_rule(l,node(l,items[0].id)->first_child) && cell_rule(l,node(l,items[2].id)->first_child)){
        int side=(b->w-items[1].minimum)/2;
        if(side<4)return false;
        items[0].w=items[2].w=side;items[1].w=b->w-2*side;
    }
    if(n<2 || (grow && grow!=n) || (halves && (halves!=2 || n!=2)))return false;
    int gap=dim(val(s,RE_CSS_GAP),font(s),b->w,0),avail=b->w-gap*(n-1);
    if(minimum>avail)return false;
    int spare=(grow||halves)?0:max(0,avail-used),x=b->x;
    int shrink_left=max(0,used-avail),capacity=used-minimum;
    for(int i=0;i<n;++i){
        flex_item_t *it=&items[i];
        if(grow || halves)it->w=avail*(i+1)/n-avail*i/n;
        else if(shrink_left){
            // 按可压缩量分摊换行，保留每栏最长单词。/ Share shrinkage without splitting the longest word in each column.
            int extra=it->w-it->minimum;
            int shrink=(int)((int64_t)shrink_left*extra/capacity);
            shrink_left-=shrink;capacity-=extra;it->w-=shrink;
        }
        if(it->w<it->minimum)return false;
        int offset=0;
        switch(val(s,RE_CSS_JUSTIFY_CONTENT)){
        case RE_FLEX_BETWEEN:offset=spare*i/(n-1);break;
        case RE_FLEX_AROUND:offset=spare*(2*i+1)/(2*n);break;
        case RE_FLEX_CENTER:offset=spare/2;break;
        case RE_FLEX_END:offset=spare;break;
        }
        it->x=x+offset;x+=it->w+gap;
    }
    // 预排期间不能写绘制命令或命中区；整行放不下时回到原文流。
    // A dry run emits neither paint nor hits. Oversized rows fall back to source flow.
    int y=l->y,visual=l->visual,height=0;
    ++l->depth;l->table_row=l->measure_only=true;
    for(int i=0;i<n && l->err==ESP_OK;++i){
        flex_item_t *it=&items[i];
        it->h=cell_lines(l,it->id,link,depth+1,it->x,it->w,y,0,true);
        height=max(height,it->h);
    }
    --l->depth;l->table_row=l->measure_only=false;l->y=y;l->visual=visual;
    if(l->err!=ESP_OK)return true;
    int total=lead+height+tail;
    if(total>bottom(l)-(visual?l->g->top:y))return false;
    reserve_y(l,total);
    if(l->err!=ESP_OK)return true;
    ++l->depth;borders_open(l,b,false);l->table_row=true;
    int top=l->y+lead,align=val(s,RE_CSS_ALIGN_ITEMS);
    for(int i=0;i<n && l->err==ESP_OK;++i){
        flex_item_t *it=&items[i];
        if(cells)align=val(style(l,it->id),RE_CSS_VERTICAL_ALIGN)==RE_CSS_MIDDLE?RE_FLEX_MIDDLE:RE_FLEX_TOP;
        int dy=align==RE_FLEX_MIDDLE?(height-it->h)/2:align==RE_FLEX_BOTTOM?height-it->h:0;
        cell_lines(l,it->id,link,depth+1,it->x,it->w,top+dy,align==RE_FLEX_STRETCH?height:it->h,false);
    }
    l->table_row=false;l->y=top+height+tail;borders_close(b,l->y,false);--l->depth;
    return true;
}

static bool float_text(layout_t *l,uint32_t id,uint32_t link){
    const re_node_t *n=node(l,id);
    uint32_t child=n->first_child;
    if(!child || node(l,child)->tag!=RE_TAG_TEXT || node(l,child)->next_sibling || l->measure_only)return false;
    const char *t=re_dom_text(l->dom,child);
    const uint32_t len=node(l,child)->text_len;
    if(memchr(t,'\n',len)||memchr(t,'\r',len)||memchr(t,'\t',len))return false;
    int up=0,down=0,w=text_width(l,child,&up,&down),x=box(l)->x;
    const re_style_t *s=style(l,id);
    int em=font(s), basis=box(l)->w;
    int inset_l=cell_inset(l,s,basis,3),inset_r=cell_inset(l,s,basis,1);
    int inset_t=cell_inset(l,s,basis,0),inset_b=cell_inset(l,s,basis,2);
    int used_w=max(w+inset_l+inset_r,dim(val(s,RE_CSS_WIDTH),em,basis,0));
    int h=max(normal_line(s),up+down)+inset_t+inset_b;
    if(used_w*100>basis*45||h*2>bottom(l)-l->g->top||w<=0)return false;
    flush(l,false);
    if(l->y<l->float_bottom)l->y=l->float_bottom;
    reserve_y(l,h);
    if(l->err!=ESP_OK)return true;
    box_t floating={0};cell_setup(l,&floating,id,x,used_w);
    borders_open(l,&floating,false);
    int base=l->y+inset_t+(h-inset_t-inset_b-up-down)/2+up;
    inline_t item={.node=child,.link=link,.width=(uint16_t)w,.ascent=(uint16_t)up,.descent=(uint16_t)down};
    glyph_run(l,&item,node(l,child)->text_len,x+inset_l,base,w,style(l,child),RE_PAINT_TEXT_RUN,0,0);
    borders_close(&floating,l->y+h,false);
    l->float_x=x+used_w+max(2,em/5);l->float_bottom=l->y+h;
    ++l->visual;
    return true;
}

// 短文本标签若整块能放进新行，先在标签前断开；长文本和复杂子树沿用普通断行。
// Move a compact text badge as a unit if it fits a fresh line. Leave long or complex content to ordinary wrapping.
static void reserve_badge(layout_t *l,uint32_t child,int padding){
    const re_node_t *n=node(l,child);
    if(!l->count || n->tag!=RE_TAG_TEXT || n->next_sibling || !n->text_len || n->text_len>128)return;
    const char *text=re_dom_text(l->dom,child);
    for(uint32_t i=0;i<n->text_len;++i)if(ascii_space((unsigned char)text[i]))return;
    int up=0,down=0;
    int badge=text_width(l,child,&up,&down)+padding;
    int used=(int)width(l,l->count)+(l->space_pending?l->space.width:0);
    if(badge<=box(l)->w && used+badge>room(l))flush(l,false);
}

static void walk(layout_t *l,uint32_t id,uint32_t link,int rise,unsigned depth){
    if(depth>RE_DOM_MAX_DEPTH||l->err!=ESP_OK||skip(l,id))return;
    const re_node_t *n=node(l,id);const re_style_t *s=style(l,id);
    if(n->tag==RE_TAG_TEXT){
        if(box(l)->last_margin){
            const char *t=re_dom_text(l->dom,id);
            const char *end=t+n->text_len;
            while(t<end&&ascii_space((uint8_t)*t))++t;
            if(t<end || val(s,RE_CSS_WHITE_SPACE)!=RE_CSS_WS_NORMAL) {
                spacing(l,box(l)->last_margin);box(l)->last_margin=0;
            }
        }
        text(l,id,link,rise);return;
    }
    if(n->tag==RE_TAG_A&&(re_dom_attr(l->dom,id,"href")||re_dom_attr(l->dom,id,"filepos")))link=id;
    if(n->tag==RE_TAG_BR){flush(l,true);return;}
    if(n->tag==RE_TAG_RUBY&&ruby_pair(l,id,link))return;
    if(n->flags&RE_NODE_PROJECTED_IMAGE){
        // 图块只预留图片本身，不再预留一个文本行。/ Reserve the raster itself, not an additional text line.
        flush(l,false);
        if(l->visual)spacing(l,dim(val(s,RE_CSS_MARGIN_T),font(s),box(l)->w,0));
        image_item(l,id,0,true,false);
        return;
    }
    int display=val(s,RE_CSS_DISPLAY);
    bool float_non_image=val(s,RE_CSS_FLOAT)==RE_CSS_FLOAT_LEFT&&n->tag!=RE_TAG_IMG&&n->tag!=RE_TAG_IMAGE;
    if(float_non_image && float_text(l,id,link))return;
    if(float_non_image && display==RE_CSS_INLINE)display=RE_CSS_BLOCK;
    if(l->view && display==RE_CSS_NONE && (n->tag==RE_TAG_P||n->tag==RE_TAG_DIV||n->tag==RE_TAG_ASIDE||
        n->tag==RE_TAG_LI||n->tag==RE_TAG_DD||n->tag==RE_TAG_BLOCKQUOTE||n->tag==RE_TAG_SECTION))display=RE_CSS_BLOCK;
    if(display==RE_CSS_TABLE&&table(l,id,link,depth))return;
    if(display==RE_CSS_BLOCK||display==RE_CSS_FLEX||display==RE_CSS_LIST_ITEM||display==RE_CSS_TABLE||display==RE_CSS_TABLE_ROW||
       display==RE_CSS_TABLE_CELL||display==RE_CSS_TABLE_GROUP){block(l,id,link,depth);return;}
    if(n->tag==RE_TAG_IMG||n->tag==RE_TAG_IMAGE){image_item(l,id,link,false,val(s,RE_CSS_FLOAT)==RE_CSS_FLOAT_LEFT);return;}
    int align=val(s,RE_CSS_VERTICAL_ALIGN);
    if(align==RE_CSS_SUPER)rise+=font(s)/3;else if(align==RE_CSS_SUB)rise-=font(s)/5;
    int pad_l=0,pad_r=0;
    if((display==RE_CSS_INLINE || display==RE_CSS_INLINE_BLOCK) && n->first_child){
        int sz=font(s);
        pad_l=clamp(dim(val(s,RE_CSS_PADDING_L),sz,box(l)->w,0),0,sz);
        pad_r=clamp(dim(val(s,RE_CSS_PADDING_R),sz,box(l)->w,0),0,sz);
        if(display==RE_CSS_INLINE_BLOCK || val(s,RE_CSS_FLOAT)==RE_CSS_FLOAT_RIGHT)
            reserve_badge(l,n->first_child,pad_l+pad_r);
    }
    if(pad_l)inline_item(l,(inline_t){.node=id,.link=link,.kind=I_PAD,.width=(uint16_t)pad_l,.edge=RE_LINE_OPEN});
    for(uint32_t c=n->first_child;c && l->err==ESP_OK;c=node(l,c)->next_sibling)walk(l,c,link,clamp(rise,-256,256),depth+1);
    if(pad_r && l->err==ESP_OK)inline_item(l,(inline_t){.node=id,.link=link,.kind=I_PAD,.width=(uint16_t)pad_r,.edge=RE_LINE_CLOSE});
}

esp_err_t re_layout_h(const re_dom_t *d,const re_css_styles_t *styles,uint16_t frag,const re_note_view_t *view,
                       const re_layout_geometry_t *g,const re_layout_metrics_t *m,re_layout_page_fn visit,void *ctx){
    if(!d||!styles||!g||!visit||g->width>RE_PAINT_EDGE_MAX||g->height>RE_PAINT_EDGE_MAX||
       g->left+g->right+4>g->width||g->top+g->bottom+4>g->height||
       !re_dom_window_valid(d,g->window)||!re_css_style(styles,re_dom_count(d)-1u)||(view&&g->window.first)||(view&&(view->dom!=d||!view->first||!re_dom_node(d,view->first)||!re_dom_node(d,view->last))))return ESP_ERR_INVALID_ARG;
    re_arena_t scratch;
    const size_t reserve=g->bounded_recovery?RE_ARENA_REPLAY_RESERVE:RE_ARENA_READER_RESERVE;
    re_arena_init(&scratch,RE_ARENA_BLOCK_SMALL,2*RE_ARENA_BLOCK_SMALL,reserve);
    scratch.bank=g->bounded_recovery?g->replay_bank:NULL;
    layout_t *l=re_arena_calloc(&scratch,1,sizeof(*l));
    // 行缓冲和排版状态独立申请，不要求同一个连续块。/ Allocate the line and layout state separately under fragmentation.
    if(!l || !(l->line=re_arena_alloc(&scratch,LINE_LIMIT*sizeof(*l->line)))) {
        re_arena_reset(&scratch);
        return ESP_ERR_NO_MEM;
    }
    l->scratch=&scratch;l->dom=d;l->styles=styles;l->fragment=frag;l->view=view;l->g=g;l->m=m;l->visit=visit;l->ctx=ctx;l->depth=1;
    l->stack[0]=(box_t){.style=style(l,0),.x=g->left,.w=g->width-g->left-g->right,.first_line=true};
    const re_css_prefs_t *pref=re_css_prefs(styles);
    l->stack[0].prose=pref->body_em && pref->plain_text;
    if(pref->plain_text)l->stack[0].first_indent=clamp(dim(pref->paragraph_indent,font(style(l,0)),l->stack[0].w,0),
                                                    0,l->stack[0].w/2);
    re_arena_init(&l->page_memory,RE_ARENA_BLOCK_SMALL,
        g->bounded_recovery?RE_ARENA_REPLAY_PAGE_BUDGET:PAGE_BUDGET,reserve);
    l->page_memory.bank=g->bounded_recovery?g->replay_bank:NULL;
    new_page(l);
    if(view){
        for(uint32_t id=view->first;id&&l->err==ESP_OK;id=node(l,id)->next_sibling){walk(l,id,0,0,1);if(id==view->last)break;}
    }else{
        for(uint32_t id=node(l,0)->first_child;id&&l->err==ESP_OK;id=node(l,id)->next_sibling)walk(l,id,0,0,1);
    }
    flush(l,false);
    if(l->err==ESP_OK && l->visual){re_page_seal(l->page);failure(l,visit(ctx,l->pages,l->page));}
    esp_err_t err=l->err;
    re_arena_reset(&l->page_memory);re_arena_reset(&scratch);
    return err;
}
