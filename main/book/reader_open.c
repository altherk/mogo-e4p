/*
 * 中文：控制旧书交还、书源打开、进度选择和正文恢复，保留原失败边界及执行顺序。
 * English: Control old-book handoff, source opening, progress selection and content restore while retaining failure boundaries and execution order.
 */
#include "reader_open.h"
#include "book_source.h"
#include "book_layout.h"
#include "book_cover_jobs.h"
#include "reader_prefetch.h"
#include "book_font_size.h"
#include "settings.h"

reader_open_result_t reader_open_run(const reader_open_t *open, const char *path,
                                     uint32_t file_size, esp_err_t *source_error) {
    if (!open->reserve(path)) return READER_OPEN_RESERVE_OLD;
    open->replace();
    if (!open->reserve(path)) return READER_OPEN_RESERVE_NEW;
    esp_err_t error = reader_session_open(open->session, path);
    if (error != ESP_OK) {
        *source_error = error;
        return READER_OPEN_SOURCE_FAILED;
    }
    open->describe(path);
    open->session->book.file_size = file_size;
    book_progress_t progress = {0};
    bool resume = open->pending_restore(path, file_size, &progress) ||
                  book_progress_load(path, file_size, &progress);
    // 旧进度只决定位置，字号沿用当前全局阅读设置。
    // Old progress selects position only; size follows the current global reading setting.
    *open->px = app_settings_book_px();
    if (*open->px < BOOK_READER_PX_MIN || *open->px > BOOK_READER_PX_MAX) *open->px = 48;
    size_t chapter = resume && progress.chapter < book_chapter_count() ? progress.chapter : 0;
    size_t offset = resume && progress.chapter == chapter ? progress.byte_off : 0;
    const re_xpointer_t *position = resume && progress.chapter == chapter && progress.has_position &&
        progress.position.fragment == chapter ? &progress.position : NULL;
    if (!open->load(open->load_ctx, chapter, offset, position)) {
        open->close();
        return READER_OPEN_CONTENT_FAILED;
    }
    return READER_OPEN_READY;
}

reader_open_admission_t reader_open_admit(const char *path,bool replacing,const reader_open_admission_ops_t *ops) {
    memory_peak_token_t peak;
    esp_err_t error=memory_peak_try_begin(MEMORY_PEAK_READER,&peak);
    if (error!=ESP_OK) return (reader_open_admission_t){.state=READER_OPEN_PEAK_DENIED,.error=error};
    if (!book_cover_jobs_quiesce(2000)) {
        memory_peak_finish(peak);
        return (reader_open_admission_t){.state=READER_OPEN_COVERS_BUSY};
    }
    // 拟关闭的旧书仍占布局和字体，不把其存活占用当成替换失败。/ A live book being replaced still owns layout and faces; do not reject on that basis.
    const size_t block=replacing?0:book_open_min_psram_block(path);
    const memory_peak_heap_t need={.psram_free=block,.psram_block=block};
    const memory_peak_heap_t target={
        .psram_free=block>768u*1024u?block:768u*1024u,
        .psram_block=block>256u*1024u?block:256u*1024u,
    };
    memory_peak_heap_t heap=memory_peak_snapshot();
    if (memory_peak_check_at(heap,target)!=ESP_OK) {
        ops->drop_covers();
        heap=memory_peak_snapshot();
        if (memory_peak_check_at(heap,target)!=ESP_OK && reader_prefetch_trim()) heap=memory_peak_snapshot();
        if (memory_peak_check_at(heap,target)!=ESP_OK && reader_prefetch_try_lock()) {
            ops->drop_glyphs();
            reader_prefetch_unlock();
            heap=memory_peak_snapshot();
        }
    } else ops->keep_covers();
    error=memory_peak_check_at(heap,need);
    if (error!=ESP_OK) {
        memory_peak_finish(peak);
        return (reader_open_admission_t){.state=READER_OPEN_CAPACITY,.error=error};
    }
    error=ops->boot_begin(path);
    if (error!=ESP_OK) {
        memory_peak_finish(peak);
        return (reader_open_admission_t){.state=READER_OPEN_BOOT_FAILED,.error=error};
    }
    return (reader_open_admission_t){.state=READER_OPEN_ADMITTED,.token=peak};
}

void reader_open_release(memory_peak_token_t token,bool ready,void (*boot_end)(bool)) {
    boot_end(ready);
    memory_peak_finish(token);
}

reader_open_scan_t reader_open_scan_begin(reader_position_t origin,size_t offset) {
    return (reader_open_scan_t){.origin=origin,.offset=offset,.direction=1};
}

typedef struct {
    int64_t start;
    int64_t (*now)(void);
} open_budget_t;

static bool open_scan_expired(void *context) {
    const open_budget_t *budget=context;
    return (uint64_t)budget->now()-(uint64_t)budget->start>=25000u;
}

reader_hidden_status_t reader_open_scan_step(reader_open_scan_t *scan,reader_position_t *position,const reader_open_scan_ops_t *ops) {
    if (!scan->direction) return READER_HIDDEN_FAILED;
    if (scan->rewind) {
        const reader_position_t origin=scan->origin;
        if (position->chapter==origin.chapter || ops->reload(ops->turn.context,origin.chapter,scan->offset)) {
            *position=origin;
            scan->rewind=false;
            return READER_HIDDEN_MORE;
        }
    } else {
        open_budget_t budget={.start=ops->clock_us(),.now=ops->clock_us};
        const reader_hidden_status_t status=reader_turn_scan_hidden(position,scan->direction,book_chapter_count(),
            book_layout_page_count,book_layout_page_is_hidden_image,&ops->turn,4,open_scan_expired,&budget).status;
        if (status==READER_HIDDEN_MORE) return status;
        if (status==READER_HIDDEN_EDGE && scan->direction>0 && (scan->origin.chapter || scan->origin.page)) {
            scan->direction=-1;
            scan->rewind=true;
            return READER_HIDDEN_MORE;
        }
        if (status==READER_HIDDEN_VISIBLE && ops->active() && position->page<book_layout_page_count() &&
            ops->turn.prepare(position->page)) {
            scan->direction=0;
            return status;
        }
    }
    scan->direction=0;
    return READER_HIDDEN_FAILED;
}
