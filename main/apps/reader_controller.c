/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：书源导航、章节与重排事务，不持有界面状态。
 * English: Document navigation, chapter loading, and reflow transactions without UI ownership.
 */
#include "../diagnostics/reader_perf.h"
#include "reader_controller.h"
#include "reader_controller_input.h"
#include "reader_engine/re_html.h"
#include "reader_engine/re_chapter.h"

#include "book/book_policy.h"
#include "book/book_file_path.h"
#include "book/book_excerpt.h"
#include "book/book_layout.h"
#include "book/book_source.h"
#include "book/reader_session_layout.h"
#include "book/reader_art.h"
#include "book/reader_prefetch.h"
#include "book/reader_progress_queue.h"

/* ---- 阅读进度事务 / Checkpoint transactions ---- */

// 测量百分比和提交不共用深栈；量完再分配完整的持久化记录。
// Keep percent measurement off the commit stack; allocate the full persisted record only after sampling.
static __attribute__((noinline)) bool commit_progress(reader_checkpoint_t *state,const reader_session_t *session,
    uint8_t px,reader_checkpoint_measure_t measure,bool stage) {
    const char *path=session->book.path;
    const bool failed=state->failed;
    book_progress_t p={.file_size=session->book.file_size,.chapter=(uint16_t)session->position.chapter,
                      .byte_off=measure.byte_off,.px=px,.pct=measure.pct};
#ifdef ESP_PLATFORM
    p.has_position=book_layout_native_position(p.byte_off,p.chapter,&p.position);
    // 没有旧影子的大章可回退到章首；有影子却无法验证坐标时必须保留旧存档。
    // An oversized chapter without a shadow can fall back to its start; an unverified mapping must keep the old save.
    if (session->sliced && !book_layout_slice_legacy_offset(p.byte_off,&p.byte_off)) {
        if (book_layout_slice_has_legacy_coordinates()) { state->failed=true;return !failed; }
        p.byte_off=0;
    }
#endif
    if (reader_progress_write(path,&p,stage)) {
        if (stage) return false;
        state->manual_jump=false;
        state->unsaved=0;
        state->failed=reader_progress_dirty();
    } else {
        if (!state->unsaved) state->unsaved=1;
        state->failed=true;
    }
    return failed!=state->failed;
}

bool reader_controller_save_progress(reader_checkpoint_t *state,const reader_session_t *session,
    bool eligible,uint8_t px,reader_checkpoint_measure_fn measure,bool stage) {
    const char *path=session->book.path;
    if (!eligible || !*path || !book_layout_page_count() || book_layout_page_is_hidden_image(session->position.page) ||
        book_file_path_is_highlight_export(path)) return false;
    if (!stage) {
#if CONFIG_READER_PERF && !CONFIG_READER_MEMORY
        READER_PERF_SCOPE(READER_PERF_SAVE_EXCERPT);
#endif
        (void)book_excerpt_flush(path);
    }
    if (!reader_progress_watch_ready(path)) { state->failed=true;return false; }
    return commit_progress(state,session,px,measure(session->position.page),stage);
}

void reader_controller_retry_progress(reader_checkpoint_t *state,const char *path,bool has_body,void (*save)(void)) {
    state->failed=false;
    const reader_progress_retry_t retry=reader_progress_retry(path,has_body);
    state->failed=retry.background_failed;
    if (retry.cleared_active) state->unsaved=0;
    if (has_body && (state->unsaved || retry.had_dirty)) save();
    state->failed=reader_progress_dirty();
}

void reader_controller_progress_turn(reader_checkpoint_t *state,bool chapter_changed) {
    state->manual_jump=false;
    if (chapter_changed) state->unsaved=READER_PROGRESS_SAVE_TURNS;
    else if (state->unsaved<READER_PROGRESS_SAVE_TURNS) ++state->unsaved;
    state->frame_ms=0;
}

void reader_controller_progress_frame(reader_checkpoint_t *state,int64_t visible_ms) {
    state->frame_ms=visible_ms;
}

reader_checkpoint_action_t reader_controller_progress_due(reader_checkpoint_t *state,int64_t now_ms,int64_t last_input_ms,
    bool reading,bool blocked,bool frame_visible) {
    const bool retry=state->failed;
    if (!retry && (!reading || state->unsaved<READER_PROGRESS_SAVE_TURNS)) return READER_CHECKPOINT_WAIT;
    if (blocked || now_ms-last_input_ms<READER_PROGRESS_IDLE_MS) return READER_CHECKPOINT_WAIT;
    if (reading && (!frame_visible || !state->frame_ms || now_ms-state->frame_ms<READER_PROGRESS_IDLE_MS))
        return READER_CHECKPOINT_WAIT;
    if (retry && now_ms-state->attempt_ms<READER_PROGRESS_RETRY_MS) return READER_CHECKPOINT_WAIT;
    state->attempt_ms=now_ms;
    return retry?READER_CHECKPOINT_RETRY:READER_CHECKPOINT_SAVE;
}

void reader_controller_close_document(reader_session_t *session,reader_checkpoint_t *checkpoint) {
    const char *path=session->book.path;
    checkpoint->manual_jump=false;
    reader_controller_progress_frame(checkpoint,0);
    if (reader_progress_discard_clean(path)) checkpoint->failed=reader_progress_dirty();
    if (*path) reader_prefetch_discard();
    else reader_prefetch_invalidate();
    book_layout_set_image_dims(NULL,NULL);
    reader_session_release_layout(session);
    reader_art_clear();
#ifdef ESP_PLATFORM
    book_layout_set_native_image_pixels(NULL);
    book_layout_set_native_image_source_dims(NULL);
#endif
    reader_session_close(session);
}

/* ---- 翻页事务 / Turn transaction ---- */

reader_step_result_t reader_controller_turn(reader_controller_t *controller,reader_position_t *position,int direction,
    const reader_step_ops_t *ops) {
    reader_hidden_cursor_t *pending=&controller->hidden;
    const reader_position_t prior=*position;
    uint32_t prior_slice=UINT32_MAX,slices=0;
    const bool sliced=ops->slice && book_layout_slice_info(&prior_slice,&slices,NULL);
    const bool resume=direction && pending->direction==direction && pending->origin.chapter==prior.chapter &&
        pending->origin.page==prior.page && pending->generation==book_layout_generation();
    const size_t resume_chapter=pending->next_chapter;
    pending->direction=0;
    reader_turn_ops_t turn=ops->turn;
    // 只在可见落点提交后由页面排队保存，不在跨章加载前阻塞写盘。
    // Queue persistence in the page only after a visible landing, never before loading a chapter.
    turn.save=NULL;
    reader_turn_result_t moved=READER_TURN_EDGE;
    bool local=false;
    if (resume) {
        moved=turn.load(turn.context,resume_chapter,direction<0)?READER_TURN_MOVED:READER_TURN_LOAD_FAILED;
    } else {
        const size_t pages=book_layout_page_count();
        if (sliced && direction && (direction>0?prior.page+1>=pages && prior_slice+1<slices:!prior.page && prior_slice>0)) {
            uint32_t seek=direction>0?RE_CHAPTER_FROM(prior_slice+1):RE_CHAPTER_THROUGH(prior_slice-1);
            esp_err_t error=ops->slice(turn.context,prior.chapter,seek,direction<0);
            // 存储或排版错误不能伪装为空范围，也不能跳到下一章。
            // I/O and layout failures cannot masquerade as empty ranges or cross into the next chapter.
            if (error==ESP_OK) moved=READER_TURN_MOVED;
            else if (error!=ESP_ERR_NOT_FOUND) return READER_STEP_REFUSED;
        }
        if (moved!=READER_TURN_MOVED) {
            local=direction>0?prior.page+1<pages:direction<0 && prior.page!=0;
            moved=reader_turn_move(position,direction,pages,book_chapter_count(),&turn);
        }
    }
    if (moved==READER_TURN_PREPARE_FAILED) return READER_STEP_REFUSED;
    if (moved==READER_TURN_EDGE) return READER_STEP_STAY;
    if (moved==READER_TURN_LOAD_FAILED) return READER_STEP_CHAPTER_FAILED;

    const reader_position_t candidate=*position;
    const uint32_t generation=book_layout_generation();
    const reader_hidden_result_t scan=reader_turn_skip_hidden(position,direction,book_chapter_count(),
        book_layout_page_count,book_layout_page_is_hidden_image,&turn);
    if (!ops->active()) return READER_STEP_NO_BODY;
    if (scan.status==READER_HIDDEN_VISIBLE && position->page<book_layout_page_count() &&
        (!turn.prepare || (local && position->chapter==candidate.chapter && position->page==candidate.page &&
            generation==book_layout_generation()) || turn.prepare(position->page))) return READER_STEP_MOVED;

    // 先在原布局恢复精确页（同章跨切片也要恢复），再发布可选的续扫游标。
    // Restore the exact origin layout, including same-chapter slice changes, before publishing a continuation.
    uint32_t restored_slice=UINT32_MAX;
    if (!ops->restore(turn.context,ops->origin) || !ops->active() || position->chapter!=prior.chapter ||
        position->page!=prior.page || position->page>=book_layout_page_count() ||
        sliced!=(ops->slice && book_layout_slice_info(&restored_slice,NULL,NULL)) ||
        (sliced && restored_slice!=prior_slice)) return READER_STEP_ORIGIN_LOST;
    if (scan.status==READER_HIDDEN_MORE)
        *pending=(reader_hidden_cursor_t){.origin=prior,.next_chapter=scan.next_chapter,
            .direction=direction,.generation=book_layout_generation()};
    return READER_STEP_STAY;
}

reader_key_route_t reader_controller_key_route(unsigned key,app_key_gesture_t gesture,
    app_reader_key_action_t action,bool blocked,bool up_hidden) {
    if (action==APP_READER_KEY_TOUCH || action==APP_READER_KEY_SCREENSHOT) return READER_KEY_BYPASS;
    if (key!=APP_KEY_UP && gesture==APP_KEY_SINGLE) return READER_KEY_PHYSICAL_TAP;
    if (blocked || action==APP_READER_KEY_NONE) return READER_KEY_IGNORED;
    if (key==APP_KEY_UP && up_hidden && action!=APP_READER_KEY_BACK && action!=APP_READER_KEY_HOME &&
        action!=APP_READER_KEY_REFRESH && action!=APP_READER_KEY_FRONTLIGHT) return READER_KEY_IGNORED;
    return READER_KEY_BOUND_ACTION;
}

bool reader_controller_remote_allowed(app_reader_key_action_t action,bool blocked) {
    switch (action) {
        case APP_READER_KEY_PREV: case APP_READER_KEY_NEXT: case APP_READER_KEY_REFRESH: return !blocked;
        case APP_READER_KEY_BACK: case APP_READER_KEY_FRONTLIGHT: return true;
        default: return false;
    }
}

esp_err_t reader_controller_find_exact_target(const re_doc_t *doc,size_t fragment,const char *anchor,size_t source,re_xpointer_t *target) {
    if (!target || fragment>UINT16_MAX || (!anchor && source>=UINT32_MAX)) return ESP_ERR_INVALID_ARG;
    re_arena_t storage={0};
    re_html_slice_t picked={0};
    uint32_t node=0;
    re_xpointer_t position;
    esp_err_t err=re_html_find_slice(doc,fragment,anchor,(uint32_t)source,&storage,&picked,&node);
    if (err==ESP_OK && (!re_xpointer_make(picked.dom,(uint16_t)fragment,node,0,&position) || position.flags!=RE_XP_ELEMENT))
        err=ESP_ERR_NOT_FOUND;
    re_arena_reset(&storage);
    if (err==ESP_OK) *target=position;
    return err;
}

bool reader_controller_exact_target(const re_doc_t *doc,size_t fragment,const char *anchor,size_t source,re_xpointer_t *target) {
    return reader_controller_find_exact_target(doc,fragment,anchor,source,target)==ESP_OK;
}

typedef struct { uint32_t source; bool images; } near_target_t;
static unsigned nearby_node(const re_dom_t *dom,const near_target_t *target,uint32_t *node) {
    unsigned best=0;
    for (uint32_t i=1;i<re_dom_count(dom);++i) {
        uint32_t start=re_dom_source(dom,i);
        if (start==RE_DOM_NO_OFFSET) continue;
        const re_node_t *n=re_dom_node(dom,i);
        if (n->flags&RE_NODE_HIDDEN) continue;
        if (n->tag==RE_TAG_TEXT) {
            const unsigned char *text=(const unsigned char *)re_dom_text(dom,i);
            if (re_dom_text_offset(dom,i)==RE_DOM_NO_OFFSET || !text) continue;
            const unsigned char *end=text+n->text_len;
            while (text<end && *text<=' ') ++text;
            if (text==end) continue;
        } else {
            re_dom_image_t image;
            if (!target->images || !re_dom_image(dom,i,&image) || !image.src || !*image.src) continue;
        }
        uint32_t distance=start>target->source?start-target->source:target->source-start;
        unsigned score=UINT32_MAX-distance;
        if (score>best) { best=score; *node=i; }
    }
    return best;
}
static unsigned nearby_rank(void *ctx,const re_html_slice_t *slice) {
    uint32_t node=0;
    return nearby_node(slice->dom,ctx,&node);
}
bool reader_controller_near_target(const re_doc_t *doc,size_t fragment,uint32_t source,bool images,re_xpointer_t *target) {
    if (!target || fragment>UINT16_MAX || source==UINT32_MAX) return false;
    re_arena_t storage={0};
    re_html_slice_t picked={0};
    near_target_t near={source,images};
    uint32_t node=0;
    bool found=re_html_choose_slice(doc,fragment,nearby_rank,&near,&storage,&picked)==ESP_OK &&
        nearby_node(picked.dom,&near,&node) && re_xpointer_make(picked.dom,(uint16_t)fragment,node,0,target);
    re_arena_reset(&storage);
    return found;
}

unsigned reader_controller_slice_percent(uint32_t total,uint32_t chapter_begin,uint32_t chapter_end,
    uint32_t slice_begin,uint32_t slice_end,size_t page,size_t count,bool last) {
    if (!total || chapter_end<chapter_begin || chapter_end>total) return 0;
    const uint32_t length=chapter_end-chapter_begin;
    if (slice_end>length) slice_end=length;
    if (slice_begin>slice_end) slice_begin=slice_end;
    uint32_t off=chapter_begin+slice_begin;
    if (count && page<count) {
        if (last && page==count-1) off=chapter_end;
        else off+=(uint32_t)((uint64_t)(slice_end-slice_begin)*page/count);
    }
    return (unsigned)((uint64_t)off*100u/total);
}

bool reader_controller_jump(reader_controller_t *controller,reader_jump_mode_t mode,size_t current,size_t count,
    const re_xpointer_t *target,const re_xpointer_t *origin,const reader_jump_ops_t *ops,reader_landing_t *out) {
    if (!controller || !ops || !out || !ops->sliced || !ops->probe || !ops->load || !ops->restore) return false;
    re_xpointer_t back;
    if (mode==READER_JUMP_RETURN) {
        if (!re_nav_peek(&controller->links,&back)) return false;
        target=&back;
    }
    if (!target || current>=count || target->fragment>=count) return false;
    reader_landing_t candidate;
    if (current!=target->fragment || !ops->probe(target,&candidate)) {
        bool sliced=ops->sliced(target->fragment);
        if ((!sliced && current==target->fragment) || !ops->load(ops->context,target,sliced)) return false;
        if (!ops->probe(target,&candidate)) {
            ops->restore(ops->context);
            return false;
        }
    }
    if (mode==READER_JUMP_RETURN) (void)re_nav_consume(&controller->links,&back);
    else if (mode==READER_JUMP_FOLLOW && origin) (void)re_nav_push(&controller->links,origin);
    *out=candidate;
    return true;
}

#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
#include "book/book_epub.h"
#include "book/book_kf8.h"
#include "book/book_mobi_markup.h"
#include "book/book_source_internal.h"

static bool plain_document(const re_doc_t *doc) {
    return doc && (doc->format==RE_DOC_TXT || doc->format==RE_DOC_PALMDOC);
}

static __attribute__((noinline)) bool chapter_stream_failed(esp_err_t err) {
    // 源流损坏不是不支持的标记；重读旧整章无法修复它。
    // A damaged source stream is not unsupported markup; reading a flat chapter cannot repair it.
    return err==ESP_FAIL || err==ESP_ERR_INVALID_RESPONSE || err==ESP_ERR_INVALID_CRC;
}

static uint32_t flat_source_limit(void) {
    switch (book_kind()) {
    case BOOK_KIND_EPUB: return book_is_epub_comic()?0:BOOK_EPUB_FLAT_CHAPTER_LIMIT;
    case BOOK_KIND_AZW3: return BOOK_KF8_FLAT_CHAPTER_LIMIT;
    case BOOK_KIND_MOBI: return MOBI_SEGMENT_MAX;
    default: return 0;
    }
}

static uint32_t chapter_raw_bytes(size_t fragment) {
    const size_t count=book_chapter_count();
    if (fragment>=count) return 0;
    const uint32_t start=book_chapter_byte_offset(fragment);
    const uint32_t end=fragment+1<count?book_chapter_byte_offset(fragment+1):book_total_bytes();
    return end>start?end-start:0;
}

static bool legacy_slice_candidate(uint32_t bytes,uint32_t limit) {
    // 原始字节只是准入提示；完整切片证明仍决定能否使用旧书位。/ Raw size is only admission; the full slice proof decides whether legacy offsets are safe.
    return bytes>512u*1024u && bytes<=limit;
}
#ifdef READER_NATIVE_TEXT_HOST
bool reader_controller_legacy_slice_candidate(size_t fragment) {
    return legacy_slice_candidate(chapter_raw_bytes(fragment),flat_source_limit());
}
#endif
bool reader_controller_requires_slices(size_t fragment) {
    const uint32_t limit=flat_source_limit();
    return limit && chapter_raw_bytes(fragment)>limit;
}

static size_t excerpt_begin(size_t page,size_t anchor) {
    const size_t text_start=book_layout_page_start_offset(page);
    return anchor>text_start?anchor:text_start;
}

void reader_controller_excerpt_reposition(size_t chapter,uint32_t slice,size_t page,size_t anchor,bool has_shadow) {
    size_t begin=excerpt_begin(page,anchor),end=book_layout_page_start_offset(page+1);
    if (slice!=UINT32_MAX) {
        uint32_t a=(uint32_t)begin,b=(uint32_t)end;
        if (!book_layout_slice_legacy_range(&a,&b)) {
            // 两种坐标不混；没有可信旧区间时等下一次实际呈现。/ Never mix domains; wait for the next frame when an old span cannot be proven.
            if (has_shadow) return;
            a=0;
            (void)book_layout_slice_text_offset((uint32_t)begin,&a);
            if (!book_layout_slice_text_offset((uint32_t)end,&b)) b=a;
        }
        begin=a;end=b;
    }
    book_excerpt_reposition(chapter,begin,end);
}

void reader_controller_excerpt_observe(const reader_session_t *session,uint32_t slice,size_t page,size_t anchor,bool forward) {
    const size_t begin=excerpt_begin(page,anchor),end=book_layout_page_start_offset(page+1);
    if (begin>=end) return;
    const html_text_t *text=reader_session_content(session);
    const size_t chapter=session->position.chapter;
    if (slice==UINT32_MAX || book_layout_slice_is_identity()) book_excerpt_observe(text,chapter,begin,end,forward);
    else {
        uint32_t a=(uint32_t)begin,b=(uint32_t)end;
        if (reader_session_has_legacy_slice(session)) {
            if (book_layout_slice_legacy_range(&a,&b)) reader_session_observe_legacy_excerpt(session,a,b,forward);
        } else if (book_layout_slice_text_offset((uint32_t)begin,&a) && book_layout_slice_text_offset((uint32_t)end,&b))
            book_excerpt_observe_slice(text,chapter,slice,begin,end,a,b,forward);
    }
}

esp_err_t reader_controller_load_slice(reader_session_t *session,size_t fragment,uint32_t slice,
    const re_xpointer_t *target,size_t old_target,html_text_t *shadow,EpdRect body,int px,bool last) {
    size_t page=0;
    // 身份片须先物化最终页再发布；超出旧正文的偏移会截到尾页。/ Materialize the identity slice's final page before publication; an oversize old offset clamps to its end.
    if (slice==BOOK_LAYOUT_IDENTITY_SLICE && last && !target) old_target=SIZE_MAX-1u;
    esp_err_t err=reader_session_load_slice(session,fragment,slice,target,old_target,shadow,body,px,&page);
    if (err==ESP_OK) session->position=(reader_position_t){.chapter=fragment,.page=page};
    return err;
}
esp_err_t reader_controller_restore_slice(const reader_session_t *session,const reader_turn_origin_t *origin,
    reader_apply_slice_fn apply,void *ctx) {
    if (!reader_session_has_source(session) || origin->slice>RE_CHAPTER_RANGE_INDEX) return ESP_ERR_INVALID_ARG;
    const size_t chapter=origin->position.chapter;
    if (origin->identity) return apply(ctx,chapter,BOOK_LAYOUT_IDENTITY_SLICE,NULL,origin->offset,NULL,false);
    const bool borrowed=session->position.chapter==chapter && reader_session_has_legacy_slice(session);
    if (borrowed && !origin->compatible) return ESP_ERR_INVALID_STATE;
    if (origin->compatible && !borrowed && origin->has_legacy && origin->slice<=BOOK_LAYOUT_PROVE_INDEX) {
        // 用原片号同时核对新旧落点，不能只按其中一个位置提交。/ Check both coordinates in the original slice before publishing.
        const esp_err_t proved=apply(ctx,chapter,BOOK_LAYOUT_PROVE_FIXED(origin->slice),&origin->structured,origin->legacy,NULL,false);
        if (proved==ESP_OK || chapter_stream_failed(proved)) return proved;
    }
    html_text_t shadow={0};
    esp_err_t err=origin->compatible && !borrowed?book_chapter_load_slice_proof(chapter,&shadow):ESP_OK;
    if (err==ESP_OK) {
        const bool paired=origin->compatible && origin->has_legacy;
        err=apply(ctx,chapter,origin->slice,paired?&origin->structured:NULL,
            paired?origin->legacy:SIZE_MAX,shadow.utf8?&shadow:NULL,false);
    }
    html_text_free(&shadow);
    return err;
}
#endif

/* ---- 换章事务 / Chapter load transaction ---- */

static size_t chapter_body_byte(size_t len,const reader_chapter_request_t *r) {
    size_t at=r->seek?book_offset_from_bytes(r->seek->start,r->seek->end,r->seek->target,len):r->offset;
    return at>len?len:at;
}
static size_t chapter_body_offset(const html_text_t *text,const reader_chapter_request_t *r) {
    size_t at=chapter_body_byte(text->len,r);
    while (at && at<text->len && ((unsigned char)text->utf8[at]&0xc0)==0x80) --at;
    return at;
}

#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
static reader_load_result_t load_native_slice(reader_session_t *session,const reader_chapter_request_t *r,
    const reader_chapter_load_ops_t *ops,uint32_t slice) {
    const re_doc_t *doc=reader_session_document(session);
    re_xpointer_t found;
    const re_xpointer_t *target=r->saved;
    esp_err_t err=ESP_OK;
    if (!target && r->seek) {
        uint32_t source=r->seek->target<=r->seek->start?0:r->seek->target-r->seek->start;
        if (!r->last && source) {
            target=&found;
            if (!reader_controller_near_target(doc,r->chapter,source,ops->proportional_images,&found)) err=ESP_ERR_NOT_FOUND;
        }
    } else if (!target && (r->anchor || r->source_offset!=SIZE_MAX)) {
        target=&found;
        err=reader_controller_find_exact_target(doc,r->chapter,r->anchor,r->source_offset,&found);
    }
    if (err==ESP_OK) err=ops->load_slice(ops->context,r->chapter,slice,target,SIZE_MAX,NULL,r->last);
    return (reader_load_result_t){err!=ESP_OK?READER_LOAD_TARGET_FAILED:r->seek?READER_LOAD_READY_CLEAR_TOC:READER_LOAD_READY,err};
}
static esp_err_t load_legacy_slice(reader_session_t *session,const reader_chapter_request_t *r,
    const reader_chapter_load_ops_t *ops,uint32_t slice,html_text_t *fresh,size_t replay_bytes) {
    if (r->anchor || r->source_offset!=SIZE_MAX) {
        // 精确目录项不走比例算法。/ An exact authored entry does not use the percentage heuristic.
        re_xpointer_t exact;
        esp_err_t err=reader_controller_find_exact_target(reader_session_document(session),r->chapter,r->anchor,r->source_offset,&exact);
        return err==ESP_OK?ops->load_slice(ops->context,r->chapter,slice,&exact,SIZE_MAX,fresh,false):err;
    }
    const size_t old=fresh?chapter_body_offset(fresh,r):chapter_body_byte(replay_bytes,r);
    if (!r->last && r->saved) {
        esp_err_t err=ops->load_slice(ops->context,r->chapter,slice,r->saved,SIZE_MAX,fresh,false);
        if (err==ESP_OK || chapter_stream_failed(err)) return err;
    }
    return ops->load_slice(ops->context,r->chapter,slice,NULL,(r->last || !old)?SIZE_MAX:old,fresh,r->last);
}
#endif

reader_load_result_t reader_controller_load_chapter(reader_session_t *session,const reader_chapter_request_t *r,
                                                   const reader_chapter_load_ops_t *ops) {
    const bool authored=r->anchor || r->source_offset!=SIZE_MAX;
    const bool clear_toc=session->position.chapter!=r->chapter || !authored;
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
    const uint32_t slice=r->last?RE_CHAPTER_LAST:RE_CHAPTER_FIRST;
    const bool slice_landing=!r->offset || authored || r->saved || r->seek || r->last;
    const re_doc_t *doc=reader_session_document(session);
    const uint32_t raw=chapter_raw_bytes(r->chapter),limit=flat_source_limit();
    const bool can_prove=ops->load_slice && doc && !doc->hybrid && raw &&
        (doc->format==RE_DOC_EPUB || doc->format==RE_DOC_MOBI6 || doc->format==RE_DOC_KF8);
    bool prose_rejected=false;
    if (can_prove && raw<=BOOK_PROSE_IDENTITY_BYTES && (!authored || !r->last)) {
        const reader_proportional_seek_t *seek=r->last?NULL:r->seek;
        size_t old=r->offset;
        // 只计数，不构造旧正文；未命中邻章切片预排时先做轻量语法预检，避免白排整章后再因校验失败丢弃。
        // Count without building the old body; pre-check prose eligibility before cold pagination to avoid wasting a full layout.
        esp_err_t direct=ESP_OK;
        if (authored || seek) {
            direct=book_chapter_prose_landing(r->chapter,seek?NULL:r->anchor,
                seek?SIZE_MAX:r->source_offset,&old);
        } else if (!book_layout_has_neighbor_slice(doc,(uint16_t)r->chapter)) {
            size_t probe_len=0;
            direct=book_chapter_prose_landing(r->chapter,NULL,SIZE_MAX,&probe_len);
            if (direct==ESP_ERR_NOT_SUPPORTED) prose_rejected=true;
        }
        if (direct==ESP_OK) {
            if (seek) old=book_offset_from_bytes(seek->start,seek->end,seek->target,old);
            const re_xpointer_t *saved=authored || r->last || seek?NULL:r->saved;
            direct=ops->load_slice(ops->context,r->chapter,BOOK_LAYOUT_IDENTITY_SLICE,saved,old,NULL,r->last);
        }
        if (direct==ESP_OK) return (reader_load_result_t){r->seek?READER_LOAD_READY_CLEAR_TOC:READER_LOAD_READY,ESP_OK};
        if (chapter_stream_failed(direct)) return (reader_load_result_t){READER_LOAD_READ_FAILED,direct};
    }
    // 同章优先复用凭证；差异超限时由布局先复验书源。/ Reuse the receipt first; layout revalidates the source for over-budget edits.
    const size_t replay_bytes=reader_session_replay_bytes(session);
    if (ops->load_slice && replay_bytes && r->chapter==session->position.chapter) {
        esp_err_t replay=load_legacy_slice(session,r,ops,slice,NULL,replay_bytes);
        if (replay==ESP_OK) return (reader_load_result_t){READER_LOAD_READY,ESP_OK};
        if (chapter_stream_failed(replay) || replay==ESP_ERR_NO_MEM)
            return (reader_load_result_t){READER_LOAD_TARGET_FAILED,replay};
    }
    // 不按章长猜测兼容性；单片或多片均须通过完整历史验证。/ Do not infer compatibility from chapter length; one or many slices must prove the full history.
    if (can_prove && raw<=limit && !(prose_rejected && doc->format==RE_DOC_EPUB)) {
        const uint32_t attempt=r->last?BOOK_LAYOUT_PROVE_LAST:BOOK_LAYOUT_PROVE_FIRST;
        size_t bytes=r->offset;
        esp_err_t proved=r->seek && !r->last && !authored?book_chapter_prose_landing(r->chapter,NULL,SIZE_MAX,&bytes):ESP_OK;
        if (proved==ESP_OK) proved=load_legacy_slice(session,r,ops,attempt,NULL,bytes);
        if (proved==ESP_OK) return (reader_load_result_t){READER_LOAD_READY,ESP_OK};
        if (chapter_stream_failed(proved)) return (reader_load_result_t){READER_LOAD_READ_FAILED,proved};
    }
    // 同章已提交无影子切片时，精确结构目标不必重新尝试构造旧正文。
    // An exact target in the same committed shadowless chapter needs no retry of the flat parser.
    const bool native_origin=(r->saved || authored) && session->sliced && !book_layout_slice_has_legacy_coordinates() &&
        session->position.chapter==r->chapter;
    if (native_origin || (limit && raw>limit))
        return slice_landing?load_native_slice(session,r,ops,slice):
            (reader_load_result_t){READER_LOAD_TARGET_FAILED,ESP_ERR_NOT_FOUND};
    if (ops->load_slice && legacy_slice_candidate(raw,limit)) {
        // 先试原生切片，只读取校验需要的边界；只有无法采用切片时才生成兼容版面。
        // Try the native slice with only proof bounds; build compatibility layout data only if the slice cannot be adopted.
        html_text_t proof={0};
        const esp_err_t read=book_chapter_load_slice_proof(r->chapter,&proof);
        if (read==ESP_OK) {
            const esp_err_t sliced=load_legacy_slice(session,r,ops,slice,&proof,0);
            html_text_free(&proof);
            if (sliced==ESP_OK) return (reader_load_result_t){READER_LOAD_READY,ESP_OK};
            if (chapter_stream_failed(sliced)) return (reader_load_result_t){READER_LOAD_TARGET_FAILED,sliced};
        } else if (chapter_stream_failed(read)) return (reader_load_result_t){READER_LOAD_READ_FAILED,read};
    }
#endif
    reader_chapter_t candidate={0};
    esp_err_t err;
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
    const bool plain=plain_document(doc);
    if (plain) {
        candidate.fragment=r->chapter;
        err=book_source_load_plain(r->chapter,r->source_offset,&candidate.anchor_offset,&candidate.content);
    } else
#endif
    err=reader_chapter_read_source(&candidate,r->chapter,r->anchor,r->source_offset);
    if (err!=ESP_OK) {
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
        // 密集章节可能耗尽正文预算；只有落点可证明时才改用原生切片。/ Retry a dense chapter as native slices only with a provable landing.
        if ((err==ESP_ERR_INVALID_SIZE || err==ESP_ERR_NO_MEM) && slice_landing && limit && ops->load_slice)
            return load_native_slice(session,r,ops,slice);
#endif
        return (reader_load_result_t){READER_LOAD_READ_FAILED,err};
    }
    candidate.last_page=r->last;
    candidate.landing=authored?candidate.anchor_offset:r->offset;
    if (r->seek && !r->last) candidate.landing=chapter_body_offset(&candidate.content,r);
    ops->begin_flat(ops->context,&candidate);
    reader_chapter_result_t flat;
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
    if (plain) {
        size_t page;
        if (reader_session_build_plain(doc,r->chapter,&candidate.content,ops->rect,ops->px,
                                       candidate.landing,candidate.last_page,&page)) {
            reader_session_finish_flat_layout(session);
            session->layout_owned=true;
            reader_session_adopt_chapter(session,&candidate.content);
            session->position=(reader_position_t){.chapter=candidate.fragment,.page=page};
            flat=READER_CHAPTER_APPLIED;
        } else {
            ops->rollback.restore_images(ops->rollback.ctx);
            html_text_free(&candidate.content);
            flat=book_layout_page_ready(session->position.page)?READER_CHAPTER_RESTORED:READER_CHAPTER_LOST_LAYOUT;
        }
    } else
#endif
    flat=reader_chapter_apply_locked(session,&candidate,ops->rect,ops->px,&ops->rollback);
    ops->end_flat(ops->context,flat,&candidate,authored?candidate.anchor_offset:SIZE_MAX,clear_toc);
    return (reader_load_result_t){flat==READER_CHAPTER_APPLIED?READER_LOAD_READY:
                                  flat==READER_CHAPTER_RESTORED?READER_LOAD_RESTORED:READER_LOAD_LOST,ESP_OK};
}

/* ---- 重排与方向事务 / Reflow and orientation transaction ---- */

bool reader_controller_prepare_offset(size_t offset,size_t *page) {
    const size_t count=book_layout_page_count();
    if (!count) return false;
    const size_t target=book_layout_page_for_offset(offset);
    if (target>=count) return false;
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
    if (!book_layout_prepare_page(target)) return false;
#endif
    if (page) *page=target;
    return true;
}

bool reader_controller_reflow_at(reader_session_t *session,EpdRect body,int px,size_t offset,size_t *page) {
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
    if (session->sliced) return reader_session_reflow_slice(session,body,px,offset,page);
    if (plain_document(reader_session_document(session))) {
        const html_text_t *text=reader_session_content(session);
        return reader_session_build_plain(reader_session_document(session),session->position.chapter,
                                          text,body,px,offset,false,page);
    }
#endif
    return reader_session_build_layout(session,reader_session_content(session),body,px) &&
        reader_controller_prepare_offset(offset,page);
}

reader_rotation_result_t reader_controller_rotate_locked(reader_position_t *position,size_t offset,
    display_orientation_t before,display_orientation_t next,const reader_rotation_ops_t *ops) {
    ops->set(next);
    if (!position) return READER_ROTATED;
    size_t page;
    if (ops->build(offset,&page)) {
        position->page=page;
        return READER_ROTATED;
    }
    ops->set(before);
    if (!ops->build(offset,&page)) return READER_ROTATION_LOST_LAYOUT;
    position->page=page;
    return READER_ROTATION_RESTORED;
}
