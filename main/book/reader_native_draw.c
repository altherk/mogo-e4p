/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：用同一组真实字体度量和描画新引擎的文字与图形指令。
 * English: Measure and paint native reader text and graphics with the same real font faces.
 */
#include "reader_native_draw.h"
#include "reader_engine/re_utf8_scalar.h"
#include <stdio.h>
#include <string.h>

static int min(int a,int b){return a<b?a:b;}
static int max(int a,int b){return a>b?a:b;}
static int font_px(const re_style_t *s){return max(1,min(256,re_css_pixels(s->value[RE_CSS_FONT_SIZE],16,16,0,16)));}
static int face(const reader_native_fonts_t *f,const re_style_t *s){
    uint32_t key=(uint32_t)s->value[RE_CSS_FONT_FAMILY];
    if(key&&f)for(int i=1;i<TTF_FONT_SLOTS;++i)
        if(f->family[i]==key&&ttf_font_slot_ready(i))return i;
    return TTF_FONT_SLOT_SYSTEM;
}
static void scalar(char out[5],uint32_t cp){
    if(cp==0||cp>0x10ffffu||(cp>=0xd800u&&cp<=0xdfffu))cp=0xfffdu;
    size_t n=re_utf8_encode_scalar(cp,out);
    out[n]=0;
}
size_t reader_native_warm_bounds(void *ctx,const re_style_t *s,const char *text,size_t bytes){
    if(!s || bytes<6 || face(ctx,s)!=TTF_FONT_SLOT_SYSTEM)return bytes;
    // 借用的文本叶不保证 NUL 结尾；不要提前扫描整个长段或把正文指针留给字体层。
    // Borrowed leaves need not end in NUL. Limit lookahead and never hand text pointers to the font cache.
    uint32_t cps[64];
    size_t used=0,count=0;
    while(used<bytes && count<sizeof(cps)/sizeof(*cps)){
        uint32_t cp;
        size_t step=re_utf8_read_nonzero(text+used,bytes-used,&cp);
        if(!step)return bytes;
        used+=step;
        if(cp>0x7f)cps[count++]=cp;
        if(used>=256)break;
    }
    if(count<2)return used;
    int old=ttf_font_select(TTF_FONT_SLOT_SYSTEM);
    bool enabled=ttf_warm_bounds_px(font_px(s),cps,count);
    ttf_font_select(old);
    return enabled?used:bytes;
}
re_glyph_metrics_t reader_native_glyph(void *ctx,const re_style_t *s,uint32_t cp){
    if(!s)return (re_glyph_metrics_t){0};
    const reader_native_fonts_t *f=ctx;
    char text[5];scalar(text,cp);
    int px=font_px(s), above=0, below=0, old=ttf_font_select(face(f,s));
    int width=ttf_text_width_px(px,text);
    ttf_measure_line_px(px,text,&above,&below);
    ttf_font_select(old);
    return (re_glyph_metrics_t){(uint16_t)max(0,min(4096,width+(f?f->tracking:0))),
                              (uint16_t)max(0,above),(uint16_t)max(0,below)};
}
bool reader_native_horizontal_ink(void *ctx,const re_style_t *s,uint32_t cp,int edges[2]){
    if(!s || s->value[RE_CSS_FONT_ITALIC])return false;
    int old=ttf_font_select(face(ctx,s));
    bool ok=ttf_horizontal_ink_px(font_px(s),cp,edges);
    ttf_font_select(old);
    return ok;
}
uint16_t reader_native_vertical_advance(void *ctx,const re_style_t *s,uint32_t cp){
    if(!s)return 0;
    char text[5];scalar(text,cp);
    int old=ttf_font_select(face(ctx,s));
    int height=ttf_vertical_text_height_px(font_px(s),text,0);
    ttf_font_select(old);
    const reader_native_fonts_t *fonts=ctx;
    return (uint16_t)max(1,min(4096,height+(fonts?fonts->tracking:0)));
}
uint16_t reader_native_vertical_ink(void *ctx,const re_style_t *s,uint32_t cp) {
    if (!s) return 0;
    char text[5];scalar(text,cp);
    // 连续四个数字会旋转，按最宽的排法预留，不依赖当前字形段边界。
    // Four consecutive digits can rotate; reserve their widest form independently of paint-run boundaries.
    if (cp>='0' && cp<='9') for (int i=1;i<4;++i) text[i]=text[0];
    if (cp>='0' && cp<='9') text[4]=0;
    int old=ttf_font_select(face(ctx,s));
    int width=ttf_vertical_rotated_ink_width_px(font_px(s),text);
    ttf_font_select(old);
    return (uint16_t)max(0,min(4096,width));
}

static void solid(reader_native_draw_t *d,int x,int y,int w,int h,uint8_t gray){
    const int sw=epd_rotated_display_width(),sh=epd_rotated_display_height();
    int a=max(0,d->x+x),b=max(0,d->y+y),e=min(sw,d->x+x+w),f=min(sh,d->y+y+h);
    if(e>a&&f>b)epd_fill_rect((EpdRect){a,b,e-a,f-b},(uint8_t)(gray<<4),d->fb);
}
static void rule(reader_native_draw_t *d,re_rect_t r,uint8_t gray,unsigned pattern){
    if(r.w<=0||r.h<=0)return;
    if(pattern!=RE_CSS_DASHED&&pattern!=RE_CSS_DOTTED){solid(d,r.x,r.y,r.w,r.h,gray);return;}
    bool vertical=r.h>r.w;
    int weight=vertical?r.w:r.h, length=vertical?r.h:r.w;
    int dash=pattern==RE_CSS_DASHED?max(3,weight*3):max(1,weight);
    for(int i=0;i<length;i+=dash+max(2,weight)){
        int segment=min(dash,length-i);
        if(vertical)solid(d,r.x,r.y+i,weight,segment,gray);
        else solid(d,r.x+i,r.y,segment,weight,gray);
    }
}
// 用扫描行画胶囊和双层边框，避免在引擎中引入 UI 依赖。/ Rasterize pills and frames without UI dependencies in the engine.
static void round_fill(reader_native_draw_t *d,re_rect_t r,int radius,uint8_t gray){
    int edge=min(radius,min(r.w,r.h)/2),inset=edge;
    for(int y=0;y<edge;++y){
        int dy=edge-y-1;
        while(inset>0 && (edge-inset+1)*(edge-inset+1)+dy*dy<=edge*edge)--inset;
        solid(d,r.x+inset,r.y+y,r.w-2*inset,1,gray);
        solid(d,r.x+inset,r.y+r.h-1-y,r.w-2*inset,1,gray);
    }
    solid(d,r.x,r.y+edge,r.w,r.h-2*edge,gray);
}
static void classic_ornament(reader_native_draw_t *d,re_rect_t r,unsigned theme){
    if(!r.w || !r.h)return;
    if(theme==RE_HEADING_EMBLEM)round_fill(d,r,r.h/2,0);
    else if(theme==RE_HEADING_FRAME){
        round_fill(d,r,14,0);
        r.x+=2;r.y+=2;r.w-=4;r.h-=4;
        round_fill(d,r,12,15);
        r.w=14;round_fill(d,r,7,0);
    }else solid(d,r.x,r.y,r.w,r.h,theme==RE_HEADING_PLAIN&&!d->night_ink?9:0);
}
static void ornament_fill(reader_native_draw_t *d,bool rotated,int x,int y,int w,int h,uint8_t gray){
    if(rotated)solid(d,-y-h,x,h,w,gray);
    else solid(d,x,y,w,h,gray);
}
static void decorate(const reader_native_draw_t *d,re_rect_t r,unsigned theme,uint8_t gray,bool rotated){
    // 只旋转装饰笔画；竖排字形仍由正文路径按字排布。/ Rotate ornament strokes only; body layout keeps its vertical glyph rules.
    reader_native_draw_t ink={.fb=d->fb,.x=d->x+r.x+(rotated?r.w:0),.y=d->y+r.y};
    if(rotated){int w=r.w;r.w=r.h;r.h=w;}
    r.x=r.y=0;
    if (r.w<20 || r.h<12) return;
    const int mid=r.x+r.w/2,y=r.y+r.h;
    switch (theme) {
        case RE_HEADING_EMBLEM: {
            // 竖排和需保留原文流的复杂标题只画胶囊，不抽走章号。/ Keep labels in flow for vertical or rich headings.
            int width=min(52,r.w/3),h=min(10,r.h/6);
            re_rect_t pill=rotated?(re_rect_t){-h,mid-width/2,h,width}:(re_rect_t){mid-width/2,0,width,h};
            round_fill(&ink,pill,h/2,gray);
            break;
        }
        case RE_HEADING_DIAMOND: {
            int mark=min(8,r.h/10),line=min(64,r.w/6);
            for (int i=0;i<2*mark-1;++i) {
                int reach=i<mark?i:2*mark-2-i;
                ornament_fill(&ink,rotated,mid-reach,r.y+i,2*reach+1,1,gray);
            }
            ornament_fill(&ink,rotated,mid-line-2*mark,r.y+mark-1,line,1,gray);
            ornament_fill(&ink,rotated,mid+2*mark,r.y+mark-1,line,1,gray);
            break;
        }
        case RE_HEADING_FRAME:
            ornament_fill(&ink,rotated,r.x,r.y,r.w,1,gray); ornament_fill(&ink,rotated,r.x,y-1,r.w,1,gray);
            ornament_fill(&ink,rotated,r.x,r.y,1,r.h,gray); ornament_fill(&ink,rotated,r.x+r.w-1,r.y,1,r.h,gray);
            ornament_fill(&ink,rotated,r.x+6,r.y,min(44,r.w/5),3,gray);
            break;
        case RE_HEADING_MARK:
            ornament_fill(&ink,rotated,r.x,r.y+6,4,r.h-12,gray);
            ornament_fill(&ink,rotated,r.x+4,y-7,min(56,r.w/4),1,gray);
            break;
        case RE_HEADING_PLAIN:
            ornament_fill(&ink,rotated,mid-min(20,r.w/8),y-3,2*min(20,r.w/8),1,gray);
            break;
        default: break;
    }
}
static void image(reader_native_draw_t *d,const re_page_t *page,const re_paint_cmd_t *cmd){
    re_img_view_t v={0};
    const re_rect_t r=cmd->box;
    if(r.w<=0||r.h<=0||!d->image||!d->image(d->ctx,page,cmd,&v)||!v.data||!v.width||!v.height||
       v.stride<(v.width+1u)/2u)return;
    const int sw=epd_rotated_display_width(),sh=epd_rotated_display_height(),ox=d->x+r.x,oy=d->y+r.y;
    for(int y=max(0,-oy),end=min(r.h,sh-oy);y<end;++y){
        const uint8_t *row=v.data+(size_t)(y*v.height/r.h)*v.stride;
        for(int x=max(0,-ox),endx=min(r.w,sw-ox);x<endx;++x){
            unsigned sx=(unsigned)(x*v.width/r.w);
            uint8_t ink=(uint8_t)((row[sx/2u]>>(4*(sx%2u)))&15u);
            epd_draw_pixel(ox+x,oy+y,(uint8_t)(ink<<4),d->fb);
        }
    }
}
static void roman(char out[24],unsigned val,bool upper){
    static const struct{unsigned val;const char *label;} numerals[]={{1000,"M"},{900,"CM"},{500,"D"},{400,"CD"},
         {100,"C"},{90,"XC"},{50,"L"},{40,"XL"},{10,"X"},{9,"IX"},{5,"V"},{4,"IV"},{1,"I"}};
    if(!val||val>3999){snprintf(out,24,"%u.",val);return;}
    unsigned n=0;
    for(unsigned i=0;i<sizeof(numerals)/sizeof(numerals[0]);++i)while(val>=numerals[i].val){
        val-=numerals[i].val;
        for(const char *p=numerals[i].label;*p;++p)out[n++]=(char)(upper?*p:*p+32);
    }
    out[n++]='.';out[n]=0;
}
static void marker(char out[24],const re_paint_cmd_t *c,const re_style_t *s){
    unsigned val=c->aux;
    if(c->flags&RE_PAINT_NOTE_FALLBACK){strcpy(out,"*");return;}
    switch(s->value[RE_CSS_LIST_STYLE]){
        case RE_CSS_CIRCLE: strcpy(out,"◦");break;
        case RE_CSS_SQUARE: strcpy(out,"▪");break;
        case RE_CSS_DECIMAL: snprintf(out,24,"%u.",val);break;
        case RE_CSS_LOWER_ROMAN: case RE_CSS_UPPER_ROMAN:
            roman(out,val,s->value[RE_CSS_LIST_STYLE]==RE_CSS_UPPER_ROMAN);break;
        case RE_CSS_LOWER_ALPHA: case RE_CSS_UPPER_ALPHA: {
            char rev[8];unsigned n=0;
            char a=s->value[RE_CSS_LIST_STYLE]==RE_CSS_LOWER_ALPHA?'a':'A';
            for(unsigned k=val?val:1;k;k=(k-1)/26u)rev[n++]=(char)(a+(k-1)%26u);
            for(unsigned k=0;k<n;++k)out[k]=rev[n-k-1];
            out[n]='.';out[n+1]=0;break;
        }
        default: strcpy(out,"•");break;
    }
}
static uint8_t background(const re_page_t *page,uint32_t id,bool vertical){
    const re_dom_t *dom=re_page_dom(page);
    const re_css_styles_t *styles=re_page_styles(page);
    for(uint32_t i=id;i;){
        const re_node_t *n=re_dom_node(dom,i);
        const re_style_t *s=re_css_style(styles,i);
        int bg=s?s->value[RE_CSS_BACKGROUND]:RE_CSS_GRAY_TRANSPARENT;
        if(n&&n->tag!=RE_TAG_TEXT&&bg>=0&&bg<16&&(!vertical||s->value[RE_CSS_DISPLAY]!=RE_CSS_INLINE))return (uint8_t)bg;
        i=n?n->parent:0;
    }
    return 15;
}

typedef struct {reader_native_draw_t *draw;uint32_t node,offset;int cell_x,cell_w,cell_y,cell_h;} observe_t;
static void observe(void *ctx,const ttf_glyph_position_t *cell){
    observe_t *o=ctx;
    ttf_glyph_position_t c=*cell;c.start+=o->offset;c.end+=o->offset;
    if(o->cell_h){c.y=o->cell_y;c.height=o->cell_h;}
    if(o->cell_w){c.x=o->cell_x;c.width=o->cell_w;}
    o->draw->glyph(o->draw->ctx,o->node,&c);
}
static void text_run(reader_native_draw_t *d,const re_page_t *page,const re_paint_cmd_t *c,const char *text,bool original){
    const re_style_t *s=re_css_style(re_page_styles(page),c->node);
    if(!s||!*text)return;
    const reader_native_fonts_t *fonts=d->fonts;
    int old=ttf_font_select(face(fonts,s)), stroke=ttf_get_stroke_adjust_fine();
    bool aa=ttf_get_antialias();
    const bool classic=(c->flags&RE_PAINT_CLASSIC_HEADING)!=0;
    int add=classic?(c->pattern?0:8):s->value[RE_CSS_FONT_WEIGHT]>=600?6:0;
    if(fonts){ttf_set_antialias(fonts->antialias&&!d->night_ink);add+=fonts->stroke;}
    ttf_set_stroke_adjust_fine_scoped(add);
    int px=classic?c->aux:font_px(s),x=d->x+c->box.x,y=d->y+c->baseline;
    const bool vertical=(c->flags&RE_PAINT_VERTICAL)!=0;
    uint8_t fg=d->night_ink?0:(uint8_t)min(15,c->gray), bg=d->night_ink?15:background(page,c->node,vertical);
    if(classic){fg=c->gray;bg=15-fg;}
    // 竖排不绘制色块背景；原书白字徽章在白底上改用黑字，避免文字消失。
    // Vertical layout does not paint backdrop fills; render white badge text in black so it stays visible.
    else if(vertical && !d->night_ink && bg>=14 && fg>=14) fg=0;
    // 仅在最终绘字时映射一次，近黑归黑，保留图注与脚注的灰阶差；不动反白和浅色装饰。
    // Map ink once at paint time: snap near-black to black, retain caption/note contrast and spare reverse or pale text.
    else if(d->text_ink && !d->night_ink && bg>=12 && fg<=10) fg=fg>3?fg-3:0;
    observe_t state={.draw=d,.node=c->node,.offset=c->offset}; ttf_glyph_observer_t ob={observe,&state};
    if(c->kind==RE_PAINT_TEXT_RUN && !(c->flags&RE_PAINT_VERTICAL) && !classic){
        // 选区按横排字身定位，避免首行栅格框伸入页眉、后续行互相覆盖。
        // Use the horizontal em for selection, not a taller raster cell crossing the header or adjacent lines.
        const re_css_prefs_t *p=re_css_prefs(re_page_styles(page));
        if(p->body_em && px==p->font_px){
            state.cell_y=max(d->y,y-(c->pattern?c->pattern:p->body_ascent));
            state.cell_h=p->body_em;
        }
        if(c->aux){state.cell_x=x;state.cell_w=c->box.w;x-=c->aux-1;}
    }
    const ttf_glyph_observer_t *sink=original&&d->glyph?&ob:NULL;
    int spacing=fonts?fonts->tracking:0;
    if(c->flags&RE_PAINT_VERTICAL)
        ttf_draw_text_px_vertical_observed(d->fb,x,d->y+c->box.y,px,text,spacing,fg,bg,sink);
    else if(s->value[RE_CSS_FONT_ITALIC]){
        if(!spacing)ttf_draw_text_px_italic_observed(d->fb,x,y,px,text,fg,bg,sink);
        else{
            for(const char *p=text;*p;){
                const char *next=p+1;while(((unsigned char)*next&0xc0u)==0x80u)++next;
                char one[5];size_t bytes=(size_t)(next-p);if(bytes>=sizeof(one))break;
                memcpy(one,p,bytes);one[bytes]=0;
                state.offset=c->offset+(uint32_t)(p-text);
                ttf_draw_text_px_italic_observed(d->fb,x,y,px,one,fg,bg,sink);
                x+=max(0,ttf_text_width_px(px,one)+spacing);p=next;
            }
        }
    }else ttf_draw_text_px_spaced_observed(d->fb,x,y,px,text,spacing,fg,bg,sink);
    ttf_set_stroke_adjust_fine_scoped(stroke);ttf_set_antialias(aa);ttf_font_select(old);
    int dec=s->value[RE_CSS_TEXT_DECORATION];
    if(!(c->flags&RE_PAINT_VERTICAL)){
        if(dec&RE_CSS_UNDERLINE)solid(d,c->box.x,c->baseline+max(1,px/12),c->box.w,max(1,px/24),fg);
        if(dec&RE_CSS_STRIKE)solid(d,c->box.x,c->baseline-max(1,px/4),c->box.w,max(1,px/24),fg);
    }
}
esp_err_t reader_native_emit(void *ctx,const re_page_t *page,const re_paint_cmd_t *c){
    reader_native_draw_t *d=ctx;
    if(!d||!d->fb||!page||!c)return ESP_ERR_INVALID_ARG;
    switch(c->kind){
        case RE_PAINT_RECT_FILL: if(!d->night_ink)solid(d,c->box.x,c->box.y,c->box.w,c->box.h,c->gray);break;
        case RE_PAINT_LINE_RULE: rule(d,c->box,d->night_ink?0:c->gray,c->pattern);break;
        case RE_PAINT_DECORATED_HEADING:
            if(c->flags&RE_PAINT_CLASSIC_HEADING)classic_ornament(d,c->box,c->aux);
            else decorate(d,c->box,c->aux,d->night_ink?0:c->gray,(c->flags&RE_PAINT_VERTICAL)!=0);
            break;
        case RE_PAINT_READING_GUIDE: break; // 正文适配器按用户偏好绘制。/ The body adapter applies user guide preferences.
        case RE_PAINT_INLINE_IMG: case RE_PAINT_BLOCK_IMG: if(!d->night_ink)image(d,page,c);break;
        case RE_PAINT_LIST_MARKER:{
            const re_style_t *s=re_css_style(re_page_styles(page),c->node);
            if(s){char text[24];marker(text,c,s);text_run(d,page,c,text,false);}break;
        }
        case RE_PAINT_TEXT_RUN: case RE_PAINT_RUBY:{
            if(c->flags&(RE_PAINT_COLLAPSED_SPACE|RE_PAINT_TAB))break;
            if(c->flags&RE_PAINT_GENERATED_HYPHEN){text_run(d,page,c,"-",false);break;}
            const re_node_t *n=re_dom_node(re_page_dom(page),c->node);
            if(!n||c->offset>n->text_len||c->length>n->text_len-c->offset)break;
            const char *src=re_dom_text(re_page_dom(page),c->node)+c->offset;
            if(!(n->flags&RE_NODE_BORROWED_TEXT)&&c->length==n->text_len-c->offset)text_run(d,page,c,src,true);
            else{
                // 限制栈空间；命令只来自正常的短原子行段，超长借用则拒绝绘制。
                // Bound stack use; normal commands are short line runs, reject oversized partial borrows.
                char tmp[2049];
                if(c->length>=sizeof(tmp))return ESP_ERR_INVALID_SIZE;
                memcpy(tmp,src,c->length);tmp[c->length]=0;text_run(d,page,c,tmp,true);
            }
            break;
        }
        default: return ESP_ERR_NOT_SUPPORTED;
    }
    return ESP_OK;
}
