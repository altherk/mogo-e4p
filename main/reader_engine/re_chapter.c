/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：章级事务、作者层与版心物化；不拥有书源、不读写持久化或触摸设备。
 * English: Chapter admission, author styling and page materialization, without owning the source or touching persistence or hardware.
 */
#include "re_chapter.h"
#include "re_html.h"

#define PAGE_GROUP 32u
#define ORIGIN_NODE_BITS 17u
#define ORIGIN_NODE_MASK ((1u<<ORIGIN_NODE_BITS)-1u)
#define ORIGIN_EXTENDED (UINT32_MAX & ~ORIGIN_NODE_MASK)
_Static_assert(RE_DOM_NODE_LIMIT<=ORIGIN_NODE_MASK+1u && RE_DOM_STRING_MAX<(ORIGIN_EXTENDED>>ORIGIN_NODE_BITS),"packed page origin");
// 普通页首压入一个字，腾出投影字节；超长借用叶仍能用第二个字保存完整局部偏移。
// Pack ordinary origins in one word to leave room for a projected byte. Long borrowed leaves keep the full local offset in the second word.
typedef struct {
    const re_page_t *page;
    uint32_t origin,value;
} slot_t;
_Static_assert(sizeof(slot_t)==sizeof(void*)+2u*sizeof(uint32_t),"page slot must not grow");
static uint32_t local_offset(const slot_t *s) {
    return s->origin>=ORIGIN_EXTENDED?s->value:s->origin>>ORIGIN_NODE_BITS;
}
struct re_chapter_data {
    const re_dom_t *dom;
    const re_css_styles_t *styles;
    slot_t *slots[RE_CHAPTER_PAGE_LIMIT/PAGE_GROUP];
    uint32_t count, slice, slice_count, source_begin, source_end;
    uint16_t fragment;
    bool vertical;
    re_layout_geometry_t geometry;
};
typedef struct {
    re_arena_t *memory;
    re_chapter_data_t *data;
    const re_chapter_options_t *opts;
    bool index_only, retention_failed;
} builder_t;
static slot_t *slot(const re_chapter_data_t *d,uint32_t page){return &d->slots[page/PAGE_GROUP][page%PAGE_GROUP];}
static esp_err_t retain_page(void *ctx,uint32_t page,const re_page_t *source){
    builder_t *b=ctx;
    if(b->opts->cancelled&&b->opts->cancelled(b->opts->cancel_ctx))return ESP_ERR_NOT_FINISHED;
    if(page>=RE_CHAPTER_PAGE_LIMIT)return ESP_ERR_INVALID_SIZE;
    if(page%PAGE_GROUP==0){
        slot_t *entries=re_arena_calloc(b->memory,PAGE_GROUP,sizeof(*entries));
        if(!entries){b->retention_failed=true;return ESP_ERR_NO_MEM;}
        b->data->slots[page/PAGE_GROUP]=entries;
    }
    slot_t *e=slot(b->data,page);
    esp_err_t err=b->index_only?ESP_OK:re_page_clone(b->memory,source,&e->page);
    if(err==ESP_OK){
        uint32_t offset=0;
        const uint32_t node=re_page_start_node(source,&offset);
        const bool extended=offset>=(ORIGIN_EXTENDED>>ORIGIN_NODE_BITS);
        e->origin=node|(extended?ORIGIN_EXTENDED:offset<<ORIGIN_NODE_BITS);
        e->value=extended?offset:RE_DOM_NO_OFFSET;
        b->data->count=page+1;
    } else b->retention_failed=true;
    return err;
}
static esp_err_t make_styles(re_arena_t *memory,const re_doc_t *doc,uint16_t fragment,const re_dom_t *dom,
    re_arena_t *head_storage,const re_dom_t *head,const re_css_prefs_t *prefs,re_css_styles_t **out){
    re_arena_t rules;
    // 已通过原始流校验的作者章也能做低水位重放；内存不足时不默默丢弃作者样式。
    // Verified authored chapters can replay at low water too; do not silently drop their CSS on OOM.
    const bool recovery=memory->reserve==RE_ARENA_REPLAY_RESERVE;
    re_arena_init(&rules,RE_ARENA_BLOCK_SMALL,
        recovery?(doc?RE_ARENA_REPLAY_PAGE_BUDGET:RE_ARENA_BLOCK_SMALL):RE_CHAPTER_RULE_BUDGET,memory->reserve);
    rules.bank=memory->bank;
    re_css_t *sheet=NULL;
    esp_err_t css=ESP_OK;
    if(prefs->book_style){
        sheet=re_css_create(&rules);
        // 首片随候选片一并保留，样式读取不重新扫描正文。/ Retain the first slice with the candidate; CSS loading never rescans the body.
        if(sheet && head)(void)re_css_add_dom(sheet,doc,fragment,head);
        css=sheet?re_css_add_dom(sheet,doc,fragment,dom):ESP_ERR_NO_MEM;
    }
    re_arena_reset(head_storage);
    esp_err_t err=recovery && doc && css!=ESP_OK?css:re_css_compute(memory,sheet,dom,prefs,out);
    re_arena_reset(&rules);
    return err;
}
static unsigned position_rank(void *ctx,const re_html_slice_t *slice){
    const re_xpointer_t *xp=ctx;
    re_xp_target_t hit=re_xpointer_resolve(slice->dom,xp->fragment,xp);
    const re_node_t *n=re_dom_node(slice->dom,hit.node);
    if(hit.match==RE_XP_EXACT&&n&&!(n->flags&RE_NODE_CONTINUED))return 4;
    if(hit.match==RE_XP_EXACT)return 3;
    if(hit.match==RE_XP_NEARBY)return 2;
    if(hit.match!=RE_XP_HINT)return 0;
    // 与下一切片共用的端点优先选实际包含文本的一边。
    // At a shared boundary, prefer the slice that actually contains the text.
    return xp->text_off_hint<re_dom_text_bytes(slice->dom)?2:1;
}
typedef struct { uint32_t bound; bool last, images; } edge_choice_t;
static unsigned visible_slice(void *ctx,const re_html_slice_t *slice) {
    const edge_choice_t *edge=ctx;
    if (edge->last?slice->index>edge->bound:slice->index<edge->bound) return 0;
    const re_dom_t *dom=slice->dom;
    bool visible=false;
    for (uint32_t i=re_dom_next_text(dom,0);i&&!visible;i=re_dom_next_text(dom,i+1u)) {
        const unsigned char *text=(const unsigned char *)re_dom_text(dom,i);
        const unsigned char *end=text+re_dom_node(dom,i)->text_len;
        while (text<end && *text<=' ') ++text;
        visible=text<end;
    }
    if (edge->images && !visible) for (uint32_t i=1;i<re_dom_count(dom);++i) {
        re_dom_image_t image;
        if (!(re_dom_node(dom,i)->flags&RE_NODE_HIDDEN) && re_dom_image(dom,i,&image) && image.src && *image.src) {
            visible=true;
            break;
        }
    }
    return visible?(edge->last?slice->index+1u:1u):0;
}
static size_t work_budget(const re_chapter_options_t *opts) {
    return opts->arena_budget && opts->arena_budget<RE_ARENA_CHAPTER_BUDGET?
        opts->arena_budget:RE_ARENA_CHAPTER_BUDGET;
}
static esp_err_t paginate(const re_chapter_data_t *data,const re_layout_metrics_t *metrics,
                        re_layout_page_fn visit,void *ctx) {
    const re_dom_t *dom=data->dom;
    const re_css_styles_t *styles=data->styles;
    const uint16_t fragment=data->fragment;
    return data->vertical?re_layout_v(dom,styles,fragment,&data->geometry,metrics,visit,ctx):
                          re_layout_h(dom,styles,fragment,NULL,&data->geometry,metrics,visit,ctx);
}
// 共同的唯一发布点；封装页失败时归还整份候选章。/ The single publish point reclaims the whole candidate if sealing pages fails.
static esp_err_t finish(re_chapter_t *chapter,re_arena_t *work,const re_doc_t *doc,uint16_t fragment,
    const re_html_slice_t *meta,re_arena_t *head_storage,const re_dom_t *head,const re_chapter_options_t *opts,
    const re_xpointer_t *target,uint32_t *page) {
    const re_dom_t *dom=meta->dom;
    re_chapter_data_t *data=NULL;
    re_css_styles_t *styles=NULL;
    esp_err_t err=make_styles(work,doc,fragment,dom,head_storage,head,&opts->style,&styles);
    if(err==ESP_OK && !(data=re_arena_calloc(work,1,sizeof(*data))))err=ESP_ERR_NO_MEM;
    if(err==ESP_OK){
        *data=(re_chapter_data_t){.dom=dom,.styles=styles,.fragment=fragment,.slice=meta->index,.slice_count=meta->count,
            .source_begin=meta->source_start,.source_end=meta->source_end,.vertical=opts->vertical,.geometry=opts->geometry};
        builder_t b={.memory=work,.data=data,.opts=opts,.index_only=opts->index_only};
        const re_arena_mark_t before=re_arena_mark(work);
        err=paginate(data,&opts->metrics,retain_page,&b);
        if (b.retention_failed && opts->index_on_pressure && !b.index_only) {
            // 只释放未发布的页，复用已校验的 DOM、样式和源坐标；不重新打开书源。
            // Reclaim unpublished pages only. Retry with the verified DOM, styles and coordinates without reopening the source.
            re_arena_rewind(work,before);
            // 次轮从第 0 页重新登记每组；只访问新 count 内的索引。
            // The next pass replaces each group from page zero; only slots below the new count are accessible.
            data->count=0;
            b.index_only=true;
            err=paginate(data,&opts->metrics,retain_page,&b);
        }
    }
    re_chapter_t next={.storage=*work,.data=data};
    uint32_t found=0;
    if(err==ESP_OK && target && !re_chapter_locate(&next,target,&found))err=ESP_ERR_NOT_FOUND;
    if(err==ESP_OK){
        re_chapter_reset(chapter);
        *chapter=next;
        if(page)*page=found;
    }else re_chapter_reset(&next);
    return err;
}
static esp_err_t load(re_chapter_t *chapter,const re_doc_t *doc,uint16_t fragment,uint32_t slice,
                       const re_chapter_options_t *opts,const re_xpointer_t *target,uint32_t *page,const re_chapter_slice_choice_t *custom){
    if(!chapter||!opts||fragment>=re_doc_count(doc))return ESP_ERR_INVALID_ARG;
    if(opts->cancelled&&opts->cancelled(opts->cancel_ctx))return ESP_ERR_NOT_FINISHED;
    const bool recovery=opts->geometry.bounded_recovery;
    size_t budget=work_budget(opts);
    if (opts->geometry.replay_bank && !recovery) return ESP_ERR_INVALID_ARG;
    if (recovery) {
        // 切片选择有独立源缓冲；预留库只服务有界整章索引。/ Slice selection has its own source scratch; the bank backs bounded whole-chapter indexes only.
        if (!opts->index_only || target || custom || slice!=RE_CHAPTER_WHOLE) return ESP_ERR_INVALID_ARG;
        if (budget>RE_ARENA_REPLAY_CHAPTER_BUDGET) budget=RE_ARENA_REPLAY_CHAPTER_BUDGET;
    }
    re_arena_t work;
    re_arena_init(&work,RE_ARENA_BLOCK_SMALL,budget,recovery?RE_ARENA_REPLAY_RESERVE:RE_ARENA_READER_RESERVE);
    work.bank=opts->geometry.replay_bank;
    re_html_slice_t metadata={.count=1};
    const re_dom_t *head=NULL;
    re_arena_t head_storage={0};
    re_arena_t *keep_head=opts->style.book_style?&head_storage:NULL;
    const re_dom_t **head_out=keep_head?&head:NULL;
    esp_err_t err;
    if(!target && !custom && slice==RE_CHAPTER_WHOLE){
        re_dom_t *loaded=NULL;
        err=re_html_load(&work,doc,fragment,&loaded);metadata.dom=loaded;
    }else{
        re_html_choose_fn choose=NULL;
        void *ctx=NULL;
        edge_choice_t choice;
        if(custom){choose=custom->choose;ctx=custom->ctx;}
        else if(target){choose=position_rank;ctx=(void *)target;}
        else if(slice==RE_CHAPTER_FIRST || slice==RE_CHAPTER_LAST ||
                (slice&~RE_CHAPTER_RANGE_INDEX)==RE_CHAPTER_FROM(0) ||
                (slice&~RE_CHAPTER_RANGE_INDEX)==RE_CHAPTER_THROUGH(0)){
            choice=(edge_choice_t){.bound=slice==RE_CHAPTER_FIRST?0:slice&RE_CHAPTER_RANGE_INDEX,
                .last=slice==RE_CHAPTER_LAST || (slice&~RE_CHAPTER_RANGE_INDEX)==RE_CHAPTER_THROUGH(0),
                .images=!opts->geometry.hide_images};
            choose=visible_slice;ctx=&choice;
        }
        err=re_html_select_slice(doc,fragment,slice,choose,ctx,&work,&metadata,keep_head,head_out);
        work.budget=budget;
        if(err==ESP_OK && work.committed>budget)err=ESP_ERR_NO_MEM;
        if(err==ESP_OK && custom && custom->complete)err=custom->complete(custom->ctx,&metadata);
    }
    if(err==ESP_OK)return finish(chapter,&work,doc,fragment,&metadata,&head_storage,head,opts,target,page);
    re_arena_reset(&head_storage);
    re_arena_reset(&work);
    return err;
}
esp_err_t re_chapter_build(re_chapter_t *chapter,uint16_t fragment,const re_chapter_options_t *opts,
    re_chapter_populate_fn populate,void *ctx) {
    if(!chapter||!opts||!populate)return ESP_ERR_INVALID_ARG;
    if(opts->cancelled&&opts->cancelled(opts->cancel_ctx))return ESP_ERR_NOT_FINISHED;
    re_arena_t work;
    const bool recovery=opts->geometry.bounded_recovery;
    size_t budget=work_budget(opts);
    if (opts->geometry.replay_bank && !recovery) return ESP_ERR_INVALID_ARG;
    if (recovery) {
        if (!opts->index_only) return ESP_ERR_INVALID_ARG;
        if (budget>RE_ARENA_REPLAY_CHAPTER_BUDGET) budget=RE_ARENA_REPLAY_CHAPTER_BUDGET;
    }
    re_arena_init(&work,RE_ARENA_BLOCK_SMALL,budget,recovery?RE_ARENA_REPLAY_RESERVE:RE_ARENA_READER_RESERVE);
    work.bank=opts->geometry.replay_bank;
    re_dom_t *dom=re_dom_create(&work);
    esp_err_t err=dom?populate(ctx,dom):ESP_ERR_NO_MEM;
    if(err==ESP_OK)err=re_dom_is_slice(dom)?ESP_ERR_INVALID_ARG:re_dom_seal(dom);
    if(err==ESP_OK){
        const re_html_slice_t meta={.dom=dom,.count=1};
        return finish(chapter,&work,NULL,fragment,&meta,NULL,NULL,opts,NULL,NULL);
    }
    re_arena_reset(&work);
    return err;
}
esp_err_t re_chapter_load(re_chapter_t *chapter,const re_doc_t *doc,uint16_t fragment,uint32_t slice,
                          const re_chapter_options_t *opts){
    return load(chapter,doc,fragment,slice,opts,NULL,NULL,NULL);
}
esp_err_t re_chapter_load_position(re_chapter_t *chapter,const re_doc_t *doc,const re_xpointer_t *target,
                                   const re_chapter_options_t *opts,uint32_t *page){
    if(!re_xpointer_valid(target)||!page)return ESP_ERR_INVALID_ARG;
    return load(chapter,doc,target->fragment,0,opts,target,page,NULL);
}
esp_err_t re_chapter_load_chosen(re_chapter_t *chapter,const re_doc_t *doc,uint16_t fragment,
    const re_chapter_options_t *opts,const re_chapter_slice_choice_t *choice){
    if(!choice||!choice->choose)return ESP_ERR_INVALID_ARG;
    return load(chapter,doc,fragment,0,opts,NULL,NULL,choice);
}
uint32_t re_chapter_slice(const re_chapter_t *c){return c&&c->data?c->data->slice:0;}
uint32_t re_chapter_slice_count(const re_chapter_t *c){return c&&c->data?c->data->slice_count:0;}
bool re_chapter_slice_bytes(const re_chapter_t *c,uint32_t *begin,uint32_t *end){
    if(!c||!c->data||!begin||!end||!re_dom_is_slice(c->data->dom))return false;
    *begin=c->data->source_begin;*end=c->data->source_end;
    return true;
}
void re_chapter_reset(re_chapter_t *c){if(c){c->data=NULL;re_arena_reset(&c->storage);}}
const re_dom_t *re_chapter_dom(const re_chapter_t *c){return c&&c->data?c->data->dom:NULL;}
const re_css_styles_t *re_chapter_styles(const re_chapter_t *c){return c&&c->data?c->data->styles:NULL;}
uint32_t re_chapter_page_count(const re_chapter_t *c){return c&&c->data?c->data->count:0;}
const re_page_t *re_chapter_page(const re_chapter_t *c,uint32_t page){return page<re_chapter_page_count(c)?slot(c->data,page)->page:NULL;}
uint32_t re_chapter_page_origin(const re_chapter_t *c,uint32_t page,uint32_t *offset) {
    if (page>=re_chapter_page_count(c)) return 0;
    const slot_t *start=slot(c->data,page);
    const uint32_t node=start->origin&ORIGIN_NODE_MASK;
    if (node) *offset=local_offset(start);
    return node;
}
uint32_t re_chapter_page_byte(const re_chapter_t *c,uint32_t page) {
    if (page>=re_chapter_page_count(c)) return RE_DOM_NO_OFFSET;
    const slot_t *entry=slot(c->data,page);
    return entry->origin<ORIGIN_EXTENDED?entry->value:RE_DOM_NO_OFFSET;
}
bool re_chapter_set_page_byte(re_chapter_t *c,uint32_t page,uint32_t byte) {
    if (page>=re_chapter_page_count(c)) return false;
    slot_t *entry=slot(c->data,page);
    if (entry->origin>=ORIGIN_EXTENDED) return false;
    entry->value=byte;
    return true;
}
bool re_chapter_page_start(const re_chapter_t *c,uint32_t page,re_xpointer_t *position) {
    uint32_t offset;
    const uint32_t node=re_chapter_page_origin(c,page,&offset);
    return node && re_xpointer_make(c->data->dom,c->data->fragment,node,offset,position);
}
typedef struct {
    re_chapter_view_t next;
    const re_chapter_data_t *data;
    const re_chapter_options_t *opts;
    uint32_t wanted;
} materialize_t;
static bool matches_start(const re_chapter_data_t *data,uint32_t page,const re_page_t *source) {
    const slot_t *expected=slot(data,page);
    uint32_t offset=0;
    return re_page_start_node(source,&offset)==(expected->origin&ORIGIN_NODE_MASK) && offset==local_offset(expected);
}

typedef struct {
    const re_chapter_data_t *data;
    re_layout_page_fn visit;
    void *ctx;
    uint32_t count;
} index_replay_t;
static esp_err_t replay_index_page(void *ctx,uint32_t page,const re_page_t *source) {
    index_replay_t *r=ctx;
    if (page>=r->data->count || !matches_start(r->data,page,source)) return ESP_ERR_INVALID_STATE;
    r->count=page+1;
    return r->visit(r->ctx,page,source);
}
esp_err_t re_chapter_replay_index(const re_chapter_t *chapter,const re_layout_metrics_t *metrics,
                                  re_layout_page_fn visit,void *ctx) {
    if (!re_chapter_page_count(chapter) || !metrics || !visit) return ESP_ERR_INVALID_ARG;
    index_replay_t r={.data=chapter->data,.visit=visit,.ctx=ctx};
    esp_err_t err=paginate(r.data,metrics,replay_index_page,&r);
    return err==ESP_OK && r.count!=r.data->count?ESP_ERR_INVALID_STATE:err;
}

static esp_err_t materialize_page(void *ctx,uint32_t page,const re_page_t *source) {
    materialize_t *m=ctx;
    if (m->opts->cancelled && m->opts->cancelled(m->opts->cancel_ctx)) return ESP_ERR_NOT_FINISHED;
    if (page!=m->wanted) return ESP_OK;
    if (!matches_start(m->data,page,source)) return ESP_ERR_INVALID_STATE;
    const esp_err_t err=re_page_clone(&m->next.storage,source,&m->next.page);
    // 找到目标即可退出；仅真的复制成功时把该退出和取消区分开。
    // Stop after the target; distinguish intentional termination from cancellation by a successful clone.
    return err==ESP_OK?ESP_ERR_NOT_FINISHED:err;
}
esp_err_t re_chapter_materialize(const re_chapter_t *c,uint32_t page,const re_chapter_options_t *opts,
                               re_chapter_view_t *view) {
    if (page>=re_chapter_page_count(c) || !opts || !view) return ESP_ERR_INVALID_ARG;
    if (opts->cancelled && opts->cancelled(opts->cancel_ctx)) return ESP_ERR_NOT_FINISHED;
    materialize_t m={.data=c->data,.opts=opts,.wanted=page};
    const bool recovery=c->data->geometry.bounded_recovery;
    size_t budget=work_budget(opts);
    if (recovery && budget>RE_ARENA_REPLAY_PAGE_BUDGET) budget=RE_ARENA_REPLAY_PAGE_BUDGET;
    re_arena_init(&m.next.storage,RE_ARENA_BLOCK_SMALL,budget,recovery?RE_ARENA_REPLAY_RESERVE:RE_ARENA_READER_RESERVE);
    m.next.storage.bank=c->data->geometry.replay_bank;
    const esp_err_t err=paginate(c->data,&opts->metrics,materialize_page,&m);
    if (err==ESP_ERR_NOT_FINISHED && m.next.page) {
        re_arena_reset(&view->storage);
        *view=m.next;
        return ESP_OK;
    }
    re_arena_reset(&m.next.storage);
    return err==ESP_OK?ESP_ERR_NOT_FOUND:err;
}
bool re_chapter_locate(const re_chapter_t *c,const re_xpointer_t *xp,uint32_t *page){
    uint32_t n=re_chapter_page_count(c);
    if(!n||!xp||!page)return false;
    const re_chapter_data_t *d=c->data;
    re_xp_target_t t=re_xpointer_resolve(d->dom,d->fragment,xp);
    if(t.match==RE_XP_MISSING)return false;
    uint32_t best=0,last_node=0,last_at=0;
    for(uint32_t i=0;i<n;++i){
        const slot_t *s=slot(d,i);
        const uint32_t node=s->origin&ORIGIN_NODE_MASK, offset=local_offset(s);
        if(!node||node>t.node||(node==t.node&&offset>t.offset))continue;
        if(node>last_node||(node==last_node&&offset>=last_at)){best=i;last_node=node;last_at=offset;}
    }
    *page=best;
    return true;
}
