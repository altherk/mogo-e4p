/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：从阅读页面提取目标页选择和刷新许可，保留跨章可选保存及加载顺序。
 * English: Target selection and refresh eligibility extracted from the book page, retaining optional cross-chapter save/load order.
 */
#include "reader_turn.h"
#include "book_policy.h"

size_t book_offset_from_bytes(uint32_t start, uint32_t end,
                              uint32_t target, size_t len) {
    if (end <= start || !len || target <= start) return 0;
    if (target >= end) return len;
    return (size_t)((uint64_t)(target - start) * (uint64_t)len / (uint64_t)(end - start));
}

bool reader_turn_progress_target(size_t chapters, uint32_t total, int percent,
    uint32_t (*offset)(size_t), reader_progress_target_t *out) {
    if (!chapters || !total || !offset || !out) return false;
    const bool first=percent<=0,last=percent>=100;
    const uint32_t byte=book_percent_to_bytes(total,first?0u:(unsigned)percent);
    size_t chapter=last?chapters-1:0;
    if (!first && !last) {
        size_t lo=0,hi=chapters;
        while (lo<hi) {
            const size_t mid=lo+(hi-lo)/2;
            if (offset(mid)<=byte) lo=mid+1; else hi=mid;
        }
        if (lo) chapter=lo-1;
    }
    const uint32_t begin=offset(chapter),end=chapter+1<chapters?offset(chapter+1):total;
    if (end<begin || end>total) return false;
    *out=(reader_progress_target_t){.chapter=chapter,.byte=byte,.begin=begin,.end=end,.first=first,.last=last};
    return true;
}

size_t reader_turn_progress_navigation(const reader_progress_target_t *t, size_t count,
    size_t (*chapter)(size_t), size_t (*source)(size_t)) {
    const uint32_t within=t->byte>t->begin?t->byte-t->begin:0;
    size_t best=SIZE_MAX,best_ch=0,best_off=0,first_future=SIZE_MAX;
    for (size_t i=0;i<count;++i) {
        const size_t ch=chapter(i);
        if (ch>t->chapter) continue;
        const size_t src=source(i);
        if (ch==t->chapter && src!=SIZE_MAX && src>within) {
            if (first_future==SIZE_MAX) first_future=i;
            continue;
        }
        const size_t rank_off=ch==t->chapter && src!=SIZE_MAX?src:0;
        if (best==SIZE_MAX || ch>best_ch || (ch==best_ch && rank_off>=best_off)) {
            best=i; best_ch=ch; best_off=rank_off;
        }
    }
    return best==SIZE_MAX?first_future:best;
}

static bool origin_matches(const reader_position_t *position,const reader_turn_origin_t *origin,
                           const reader_turn_restore_ops_t *ops) {
    return position->chapter==origin->position.chapter && (ops->slice?ops->slice():UINT32_MAX)==origin->slice &&
        (origin->slice==UINT32_MAX || ((ops->compatible && ops->compatible())==origin->compatible &&
         (ops->identity && ops->identity())==origin->identity));
}

bool reader_turn_restore_origin(reader_position_t *position,const reader_turn_origin_t *origin,bool visible,
                               const reader_turn_restore_ops_t *ops) {
    if (!ops->active()) return false;
    if (!origin_matches(position,origin,ops)) {
        const bool loaded=origin->slice==UINT32_MAX?ops->load(ops->context,origin->position.chapter,origin->offset):
            ops->load_slice && ops->load_slice(ops->context,origin);
        if (!loaded || !ops->active() || !origin_matches(position,origin,ops)) return false;
    }
    const size_t page=origin->position.page;
    if (page>=ops->pages() || (ops->prepare && !ops->prepare(page)) || (visible && ops->hidden(page))) return false;
    *position=origin->position;
    return true;
}

reader_turn_result_t reader_turn_land_progress(reader_position_t *position, const reader_progress_target_t *t,
    const char *local_text, size_t text_len, size_t local_pages, const reader_progress_landing_ops_t *ops) {
    void *ctx=ops->context;
    if (local_text && local_pages && position->chapter==t->chapter) {
        size_t at=book_offset_from_bytes(t->begin,t->end,t->byte,text_len);
        while (at && at<text_len && ((unsigned char)local_text[at]&0xc0u)==0x80u) --at;
        if (!ops->select(t->last?local_pages-1:ops->page_for_offset(at))) return READER_TURN_PREPARE_FAILED;
    } else if (!ops->load(ctx,t)) return READER_TURN_LOAD_FAILED;
    if (!ops->has_text()) return READER_TURN_EDGE;
    reader_turn_origin_t start;
    ops->capture(&start);
    reader_hidden_status_t status=ops->scan(ctx,t->last?-1:1);
    // 原候选可能在同一章的另一切片；逆扫必须先回到实际的原切片和页。
    // The candidate can be on another slice of this chapter; resume only from the actual starting slice and page.
    if (!t->last && status==READER_HIDDEN_EDGE && (start.position.chapter || start.position.page ||
        (start.slice!=UINT32_MAX && start.slice)) && reader_turn_restore_origin(position,&start,false,ops->restore))
        status=ops->scan(ctx,-1);
    return status==READER_HIDDEN_VISIBLE && ops->has_text()?READER_TURN_MOVED:READER_TURN_EDGE;
}

bool reader_turn_chapter_target(int dir, size_t chapters, size_t current, size_t count, size_t entry,
    size_t (*chapter_for_entry)(size_t), size_t *out_entry, size_t *out_chapter) {
    if (out_entry) *out_entry=SIZE_MAX;
    if (out_chapter) *out_chapter=SIZE_MAX;
    if (!dir || !chapters) return false;
    size_t chapter=SIZE_MAX, found=SIZE_MAX;
    if (!count) {
        if (current>=chapters || (dir<0 ? !current : current==chapters-1)) return false;
        chapter=dir<0?current-1:current+1;
    } else if (dir<0) {
        if (entry>=count) return false;
        while (entry) {
            chapter=chapter_for_entry(--entry);
            if (chapter<chapters) { found=entry; break; }
        }
    } else {
        for (size_t i=entry==SIZE_MAX?0:entry+1;i<count;++i) {
            chapter=chapter_for_entry(i);
            if (chapter<chapters) { found=i; break; }
        }
    }
    if (chapter>=chapters) return false;
    if (out_entry) *out_entry=found;
    if (out_chapter) *out_chapter=chapter;
    return true;
}

bool reader_turn_chapter_visible(const reader_position_t *position, int dir, size_t target, size_t chapters,
    const reader_turn_ops_t *ops, reader_hidden_status_t (*scan)(void *, int, size_t), bool (*has_text)(void)) {
    void *ctx=ops->context;
    // 向前先检查目标章的余页；上一章不越回起始章。/ Scan the target suffix without crossing back into the origin on Previous.
    reader_hidden_status_t status=scan(ctx,1,dir>0?chapters:target+1);
    if (dir<0 && status==READER_HIDDEN_EDGE && has_text()) {
        status=scan(ctx,-1,chapters);
        if (status==READER_HIDDEN_VISIBLE && has_text() && position->chapter<target) {
            const size_t replacement=position->chapter;
            status=ops->load(ctx,replacement,false)
                ? scan(ctx,1,replacement+1) : READER_HIDDEN_FAILED;
        }
    }
    return status==READER_HIDDEN_VISIBLE && has_text();
}

reader_turn_result_t reader_turn_move(reader_position_t *position, int direction,
                                      size_t pages, size_t chapters,
                                      const reader_turn_ops_t *ops) {
    if (direction > 0 ? position->page+1<pages : direction<0 && position->page) {
        const size_t page=direction>0?position->page+1:position->page-1;
        if (ops->prepare && !ops->prepare(page)) return READER_TURN_PREPARE_FAILED;
        position->page=page;
    }
    else if (direction > 0 && position->chapter + 1 < chapters) {
        if (ops->save) ops->save(ops->context);
        return ops->load(ops->context, position->chapter + 1, false)
            ? READER_TURN_MOVED : READER_TURN_LOAD_FAILED;
    } else if (direction < 0 && position->chapter) {
        if (ops->save) ops->save(ops->context);
        return ops->load(ops->context, position->chapter - 1, true)
            ? READER_TURN_MOVED : READER_TURN_LOAD_FAILED;
    } else return READER_TURN_EDGE;
    return READER_TURN_MOVED;
}

reader_hidden_result_t reader_turn_scan_hidden(reader_position_t *position, int direction, size_t chapters,
                                              size_t (*pages)(void), bool (*hidden)(size_t),
                                              const reader_turn_ops_t *ops, unsigned budget,
                                              bool (*pause)(void *), void *pause_ctx) {
    unsigned loads = 0;
    while (hidden(position->page)) {
        if (direction > 0 && position->page + 1 < pages()) {
            ++position->page;
        } else if (direction < 0 && position->page) {
            --position->page;
        } else {
            size_t chapter;
            if (direction > 0 && position->chapter + 1 < chapters) chapter = position->chapter + 1;
            else if (direction < 0 && position->chapter) chapter = position->chapter - 1;
            else return (reader_hidden_result_t){.status = READER_HIDDEN_EDGE};
            if (loads == budget || (pause && pause(pause_ctx)))
                return (reader_hidden_result_t){.status = READER_HIDDEN_MORE, .next_chapter = chapter};
            ++loads;
            if (!ops->load(ops->context, chapter, direction < 0))
                return (reader_hidden_result_t){.status = READER_HIDDEN_FAILED};
        }
    }
    return (reader_hidden_result_t){.status = READER_HIDDEN_VISIBLE};
}

reader_hidden_result_t reader_turn_skip_hidden(reader_position_t *position, int direction, size_t chapters,
                                              size_t (*pages)(void), bool (*hidden)(size_t),
                                              const reader_turn_ops_t *ops) {
    enum { CHAPTER_SCAN_BUDGET = 128 };
    return reader_turn_scan_hidden(position, direction, chapters, pages, hidden, ops,
                                   CHAPTER_SCAN_BUDGET, NULL, NULL);
}

reader_turn_effects_t reader_turn_effects(const reader_turn_frame_t *frame) {
    return (reader_turn_effects_t){
        .text = !frame->chrome_changed && frame->area_redraw && !frame->images &&
                (frame->background ? frame->from_stable : frame->from_text),
        .water = !frame->chrome_changed && frame->area_redraw && !frame->cleanup &&
                 frame->water_effect && frame->from_stable && !frame->images,
        .footer_strong = !frame->chrome_changed && !frame->cleanup && frame->chapter_changed,
    };
}
