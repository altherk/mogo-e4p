/*
 * 中文：验证真实翻页模块的保存/加载顺序、失败位置归属与帧效果边界。
 * English: Verify real turn control save/load order, failed-position ownership and frame-effect boundaries.
 */
#include <assert.h>
#include <stdio.h>
#include "reader_turn.h"

typedef struct {
    reader_position_t position;
    reader_position_t saved;
    unsigned saves, loads;
    size_t loaded_chapter;
    bool loaded_last, fail, discard, expect_save;
} fixture_t;

static void save(void *context) {
    fixture_t *f = context;
    assert(f->saves == 0 && f->loads == 0);
    f->saved = f->position;
    ++f->saves;
}

static bool load(void *context, size_t chapter, bool last) {
    fixture_t *f = context;
    assert(f->saves == (f->expect_save ? 1u : 0u) && f->loads == 0);
    if (f->expect_save)
        assert(f->position.chapter == f->saved.chapter && f->position.page == f->saved.page);
    ++f->loads;
    f->loaded_chapter = chapter;
    f->loaded_last = last;
    if (!f->fail || f->discard) f->position = (reader_position_t){chapter, last ? 6 : 0};
    return !f->fail;
}

static reader_turn_result_t move_with(fixture_t *f, int direction, bool with_save) {
    f->expect_save = with_save;
    reader_turn_ops_t ops = {.context = f, .save = with_save ? save : NULL, .load = load};
    return reader_turn_move(&f->position, direction, 4, 3, &ops);
}

static reader_turn_result_t move(fixture_t *f, int direction) {
    return move_with(f, direction, true);
}

static size_t long_chapter_pages(void) { return 301; }
static bool middle_pages_hidden(size_t page) { return page > 0 && page < 300; }

static bool all_pages_hidden(size_t page) { (void)page; return true; }

typedef struct {
    reader_position_t position;
    uint32_t slice, loaded_slice;
    size_t expected_offset;
    const re_xpointer_t *expected_structure;
    unsigned flat_loads, slice_loads, paired_loads, preparations, scans;
    bool active, load_ok, prepare_ok, hidden, disappear, compatible, loaded_compatible;
} restore_fixture_t;
static restore_fixture_t rollback;

static bool rollback_active(void) { return rollback.active; }
static uint32_t rollback_slice(void) { return rollback.slice; }
static bool rollback_compatible(void) { return rollback.compatible; }
static size_t rollback_pages(void) { return 8; }
static bool rollback_hidden(size_t page) { (void)page; return rollback.hidden; }
static bool rollback_prepare(size_t page) {
    assert(page<rollback_pages() && rollback.position.page!=page);
    ++rollback.preparations;
    return rollback.prepare_ok;
}
static bool rollback_reload(size_t chapter) {
    if (!rollback.load_ok) return false;
    rollback.position=(reader_position_t){.chapter=chapter};
    rollback.slice=rollback.loaded_slice;
    rollback.compatible=rollback.loaded_compatible;
    if (rollback.disappear) rollback.active=false;
    return true;
}
static bool rollback_load(void *ctx,size_t chapter,size_t offset) {
    assert(ctx==&rollback && offset==rollback.expected_offset);
    ++rollback.flat_loads;
    return rollback_reload(chapter);
}
static bool rollback_load_slice(void *ctx,const reader_turn_origin_t *origin) {
    assert(ctx==&rollback && origin->slice==3);
    ++rollback.slice_loads;
    if (origin->has_legacy) {
        assert(origin->compatible && origin->legacy==rollback.expected_offset &&
            origin->structured.fragment==rollback.expected_structure->fragment &&
            origin->structured.text_off_hint==rollback.expected_structure->text_off_hint);
        ++rollback.paired_loads;
    }
    return rollback_reload(origin->position.chapter);
}
static const reader_turn_restore_ops_t restore_ops={.context=&rollback,.active=rollback_active,.slice=rollback_slice,
    .compatible=rollback_compatible,.load=rollback_load,.load_slice=rollback_load_slice,
    .pages=rollback_pages,.prepare=rollback_prepare,.hidden=rollback_hidden};

static void restore_origin_boundaries(void) {
    reader_turn_origin_t origin={.position={4,5},.offset=34,.slice=UINT32_MAX};
    rollback=(restore_fixture_t){.active=true,.load_ok=true,.prepare_ok=true,.position={4,0},.slice=UINT32_MAX};
    assert(reader_turn_restore_origin(&rollback.position,&origin,true,&restore_ops));
    assert(rollback.position.page==5 && !rollback.flat_loads && rollback.preparations==1);
    rollback.position.page=0;
    rollback.hidden=true;
    assert(!reader_turn_restore_origin(&rollback.position,&origin,true,&restore_ops) && !rollback.position.page);
    assert(reader_turn_restore_origin(&rollback.position,&origin,false,&restore_ops) && rollback.position.page==5);

    // 同章异片必须直接加载原片。获得相同章号但错误片号仍失败，不准备候选页。
    // Same-chapter mismatch reloads the original slice, and a wrong returned slice never reaches paint preparation.
    origin.slice=3;
    rollback=(restore_fixture_t){.active=true,.load_ok=true,.prepare_ok=true,.position={4,2},.slice=2,.loaded_slice=2};
    assert(!reader_turn_restore_origin(&rollback.position,&origin,false,&restore_ops));
    assert(rollback.slice_loads==1 && !rollback.preparations && !rollback.position.page);
    rollback.loaded_slice=3;
    assert(reader_turn_restore_origin(&rollback.position,&origin,false,&restore_ops));
    assert(rollback.slice_loads==2 && rollback.preparations==1 && rollback.position.page==5);

    // 已验证的兼容旧字节与结构坐标只成对交付，拒绝后不尝试裸片号或片内原始字节。
    // Pass a verified legacy byte and structure as a pair; do not retry a bare slice or local byte on failure.
    origin.compatible=origin.has_legacy=true;
    origin.legacy=8192;
    origin.structured=(re_xpointer_t){.fragment=4,.text_off_hint=731};
    rollback=(restore_fixture_t){.active=true,.load_ok=false,.prepare_ok=true,.position={5,1},.slice=UINT32_MAX,
        .loaded_slice=3,.loaded_compatible=true,.expected_offset=8192,.expected_structure=&origin.structured};
    assert(!reader_turn_restore_origin(&rollback.position,&origin,false,&restore_ops));
    assert(!rollback.flat_loads && rollback.paired_loads==1 && !rollback.preparations && rollback.position.chapter==5);
    rollback.load_ok=true;
    rollback.prepare_ok=false;
    assert(!reader_turn_restore_origin(&rollback.position,&origin,false,&restore_ops));
    assert(rollback.slice==3 && rollback.paired_loads==2 && rollback.preparations==1 && !rollback.position.page);
    rollback.prepare_ok=true;
    assert(reader_turn_restore_origin(&rollback.position,&origin,false,&restore_ops));

    origin.slice=UINT32_MAX; origin.compatible=origin.has_legacy=false;
    rollback.expected_offset=origin.offset; rollback.expected_structure=NULL;
    assert(!reader_turn_restore_origin(&rollback.position,&origin,false,&restore_ops));
    assert(rollback.flat_loads==1 && rollback.paired_loads==2 && rollback.preparations==2 && !rollback.position.page);
    rollback.loaded_slice=UINT32_MAX;
    rollback.disappear=true;
    assert(!reader_turn_restore_origin(&rollback.position,&origin,false,&restore_ops));
    assert(!rollback.active && rollback.flat_loads==2 && rollback.paired_loads==2 && rollback.preparations==2 && !rollback.position.page);
}

static bool rollback_progress_load(void *ctx,const reader_progress_target_t *target) {
    assert(ctx==&rollback && target->chapter==4);
    rollback.position=(reader_position_t){4,5};
    rollback.slice=3;
    return true;
}
static void rollback_progress_capture(reader_turn_origin_t *out) {
    *out=(reader_turn_origin_t){.position=rollback.position,.slice=rollback.slice,.offset=34};
}
static reader_hidden_status_t rollback_progress_scan(void *ctx,int direction) {
    assert(ctx==&rollback && rollback.position.chapter==4 && rollback.position.page==5 && rollback.slice==3);
    if (++rollback.scans==1) {
        assert(direction==1);
        rollback.slice=4;
        rollback.position.page=0;
        return READER_HIDDEN_EDGE;
    }
    assert(direction==-1 && rollback.scans==2 && rollback.slice_loads==1 && rollback.preparations==1);
    rollback.position.page=4;
    return READER_HIDDEN_VISIBLE;
}
static void restore_progress_reversal(void) {
    const reader_progress_target_t target={.chapter=4};
    const reader_progress_landing_ops_t ops={.context=&rollback,.load=rollback_progress_load,
        .capture=rollback_progress_capture,.restore=&restore_ops,.scan=rollback_progress_scan,.has_text=rollback_active};
    rollback=(restore_fixture_t){.active=true,.load_ok=true,.prepare_ok=true,.loaded_slice=3};
    assert(reader_turn_land_progress(&rollback.position,&target,NULL,0,0,&ops)==READER_TURN_MOVED);
    assert(rollback.position.page==4 && rollback.slice==3 && rollback.scans==2 && !rollback.flat_loads);
    rollback=(restore_fixture_t){.active=true,.load_ok=true,.prepare_ok=true,.loaded_slice=4};
    assert(reader_turn_land_progress(&rollback.position,&target,NULL,0,0,&ops)==READER_TURN_EDGE);
    assert(!rollback.position.page && rollback.slice==4 && rollback.scans==1 && rollback.slice_loads==1);
    puts("PASS: exact origin chapter and slice, verified old-byte anchor, failed preparation and same-chapter progress reversal");
}

int main(void) {
    restore_origin_boundaries();
    restore_progress_reversal();
    fixture_t f = {.position = {1, 1}};
    assert(move(&f, 1) == READER_TURN_MOVED && f.position.page == 2);
    assert(move(&f, -1) == READER_TURN_MOVED && f.position.page == 1);
    assert(f.position.chapter == 1 && f.saves == 0 && f.loads == 0);
    f = (fixture_t){.position = {1, 3}};
    assert(move(&f, 1) == READER_TURN_MOVED);
    assert(f.saves == 1 && f.loads == 1 && f.saved.chapter == 1 && f.saved.page == 3);
    assert(f.loaded_chapter == 2 && !f.loaded_last && f.position.chapter == 2 && f.position.page == 0);
    f = (fixture_t){.position = {1, 0}};
    assert(move(&f, -1) == READER_TURN_MOVED);
    assert(f.loaded_chapter == 0 && f.loaded_last && f.position.chapter == 0 && f.position.page == 6);
    // 延后保存模式（save == NULL）：跨章直接加载，不阻塞写盘。
    // Deferred-save mode (save == NULL): cross-chapter moves load directly without synchronous save.
    f = (fixture_t){.position = {1, 3}};
    assert(move_with(&f, 1, false) == READER_TURN_MOVED && f.saves == 0 && f.loads == 1);
    assert(f.loaded_chapter == 2 && !f.loaded_last && f.position.chapter == 2 && f.position.page == 0);
    f = (fixture_t){.position = {1, 0}};
    assert(move_with(&f, -1, false) == READER_TURN_MOVED && f.saves == 0 && f.loads == 1);
    assert(f.loaded_chapter == 0 && f.loaded_last && f.position.chapter == 0 && f.position.page == 6);
    f = (fixture_t){.position = {1, 3}, .fail = true};
    assert(move_with(&f, 1, false) == READER_TURN_LOAD_FAILED && f.saves == 0 && f.loads == 1);
    assert(f.position.chapter == 1 && f.position.page == 3);
    for (int failed = 0; failed < 2; ++failed) {
        f = (fixture_t){.position = {1, 3}, .fail = true, .discard = failed};
        assert(move(&f, 1) == READER_TURN_LOAD_FAILED && f.saves == 1 && f.loads == 1);
        // 加载器可能保留旧布局或已提交失败位置，控制器不得擅自回滚。
        // A loader may retain old layout or commit a failed position; control must not roll it back.
        assert(f.position.chapter == (failed ? 2 : 1) && f.position.page == (failed ? 0 : 3));
    }
    f = (fixture_t){.position = {0, 0}};
    assert(move(&f, -1) == READER_TURN_EDGE && f.saves == 0 && f.loads == 0);
    f = (fixture_t){.position = {2, 3}};
    assert(move(&f, 1) == READER_TURN_EDGE && f.saves == 0 && f.loads == 0);
    assert(move(&f, 0) == READER_TURN_EDGE && f.position.chapter == 2 && f.position.page == 3);

    // 同一章内的隐藏页只读内存，不消耗跨章预算；到边界与 I/O 失败有不同结果。
    // Same-chapter hidden pages use no I/O budget; a book edge and a failed load are distinct outcomes.
    for (int dir = -1; dir <= 1; dir += 2) {
        f = (fixture_t){.position = {0, dir > 0 ? 1 : 299}};
        reader_turn_ops_t ops = {.context = &f, .load = load};
        reader_hidden_result_t scan = reader_turn_skip_hidden(&f.position, dir, 1, long_chapter_pages,
                                                              middle_pages_hidden, &ops);
        assert(scan.status == READER_HIDDEN_VISIBLE && !f.loads && f.position.page == (dir > 0 ? 300 : 0));
        scan = reader_turn_skip_hidden(&f.position, dir, 1, long_chapter_pages, all_pages_hidden, &ops);
        assert(scan.status == READER_HIDDEN_EDGE && !f.loads);
        f = (fixture_t){.position = {1, dir > 0 ? 300 : 0}, .fail = true};
        scan = reader_turn_skip_hidden(&f.position, dir, 3, long_chapter_pages, all_pages_hidden, &ops);
        assert(scan.status == READER_HIDDEN_FAILED && f.loads == 1 && f.position.chapter == 1);
    }

    reader_turn_frame_t frame = {.area_redraw = true, .from_text = true,
        .from_stable = true, .water_effect = true, .chapter_changed = true};
    reader_turn_effects_t effect = reader_turn_effects(&frame);
    assert(effect.text && effect.water && effect.footer_strong);
    frame.background = true;
    effect = reader_turn_effects(&frame);
    assert(effect.text && effect.water && effect.footer_strong);
    frame.images = true;
    effect = reader_turn_effects(&frame);
    assert(!effect.text && !effect.water && effect.footer_strong);
    frame.images = frame.background = false;
    frame.cleanup = true;
    effect = reader_turn_effects(&frame);
    assert(effect.text && !effect.water && !effect.footer_strong);
    frame.cleanup = false;
    frame.chrome_changed = true;
    effect = reader_turn_effects(&frame);
    assert(!effect.text && !effect.water && !effect.footer_strong);
    frame.chrome_changed = false;
    frame.from_text = frame.from_stable = false;
    effect = reader_turn_effects(&frame);
    assert(!effect.text && !effect.water && effect.footer_strong);
    frame.from_text = frame.from_stable = true;
    frame.area_redraw = false;
    effect = reader_turn_effects(&frame);
    assert(!effect.text && !effect.water && effect.footer_strong);
    puts("PASS: real turn control order, loader-owned failure positions, bounded hidden scans, book edges and frame effects");
}
