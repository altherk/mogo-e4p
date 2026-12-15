/*
 * 中文：阅读划线快照、兼容坐标和笔记编辑。绘制不读卡、不写入，页面负责导航和推屏。
 * English: Reader highlight snapshot, compatibility positions and note editing. Paint never accesses storage; the page navigates and presents.
 */
#include "reader_annotations.h"
#include "book_file_path.h"
#include "book_source.h"
#include "book_layout.h"
#include "ui_kit.h"
#include "ui_locale.h"
#include "ui_reader_highlight.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static struct {
    book_highlights_t records;
    bool loaded, available, editing, confirm, delete_error;
    int page;
    uint8_t *selection_bits;
    size_t selection_bytes;
    reader_annotations_list_view_t view;
} s_list;

static struct {
    uint32_t id;
    char quote[256],draft[BOOK_HIGHLIGHT_NOTE_MAX+1],notice[64];
    ui_text_edit_t input;
} s_note;

static void annotation_copy(char* dst, size_t cap, const char* src) {
    src = ui_tr(src);
    if (!cap) return;
    size_t n = strlen(src);
    if (n >= cap) {
        n = cap - 1;
        while (n && ((unsigned char)src[n] & 0xc0) == 0x80) --n;
    }
    memcpy(dst, src, n);
    dst[n] = 0;
}

bool reader_annotations_available(const reader_session_t *session) {
    return !strncmp(session->book.path, "/sdcard/", 8) &&
        !book_file_path_is_highlight_export(session->book.path) && !book_is_epub_comic();
}
void reader_annotations_clear(void) {
    book_highlights_free(&s_list.records);
    s_list.loaded=false;
    s_list.available=false;
    reader_annotations_list_reset();
}
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
// 已有划线优先用原文锚定；引文被截断时不可拿它的末字代替原选区结尾。
// Anchor existing highlights by the full quote; a clipped quote must not replace the original range end.
static bool highlight_pin_entry(const reader_session_t *session,book_highlight_entry_t *entry) {
    if (!entry || entry->has_position || !entry->quote || entry->chapter!=session->position.chapter) return false;
    size_t length=strlen(entry->quote);
    if (!length || length!=entry->end_byte-entry->start_byte) return false;
    if (session->sliced) {
        uint32_t a=entry->start_byte,b=entry->end_byte;
        if (!book_layout_slice_local_range(&a,&b,false)) return false;
        const char *old=reader_session_legacy_window(session,entry->chapter,entry->start_byte,entry->end_byte,length);
        if (!old || memcmp(old,entry->quote,length) ||
            !book_layout_native_anchor_range(entry->chapter,a,b,&entry->start_position,&entry->end_position)) return false;
    } else if (!book_layout_native_quote(entry->chapter,entry->start_byte,entry->quote,length,
                                  &entry->start_position,&entry->end_position)) return false;
    entry->has_position=true;
    return true;
}
#endif
void reader_annotations_upgrade(const reader_session_t *session) {
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
    bool changed=false;
    for (size_t i=0;i<s_list.records.count;++i) changed=highlight_pin_entry(session,&s_list.records.entries[i])||changed;
    if (changed) (void)book_highlight_store_save_positions(&s_list.records);
#else
    (void)session;
#endif
}
void reader_annotations_project(const reader_session_t *session,const book_highlight_entry_t *e,uint32_t *start,uint32_t *end) {
    *start=e->start_byte; *end=e->end_byte;
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
    if (e->has_position && book_layout_native_range(e->chapter,&e->start_position,&e->end_position,start,end)) return;
    if (session->sliced && !book_layout_slice_local_range(start,end,true)) *start=*end=UINT32_MAX;
#else
    (void)session;
#endif
}
uint32_t reader_annotations_hit(const reader_session_t *session,uint16_t chapter,uint32_t at,uint32_t *start,uint32_t *end) {
    for (size_t i=0;i<s_list.records.count;++i) {
        const book_highlight_entry_t *e=&s_list.records.entries[i];
        if (e->chapter!=chapter) continue;
        reader_annotations_project(session,e,start,end);
        if (*start<=at && at<*end) return e->id;
    }
    return 0;
}
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
static bool highlight_read_slice(const book_highlight_entry_t *entry,uint32_t *from,uint32_t *to) {
    return entry->has_position && book_layout_native_range(entry->chapter,&entry->start_position,&entry->end_position,from,to);
}
#endif
static esp_err_t highlight_change(const reader_session_t *session,uint32_t id,uint32_t from,uint32_t to,int64_t created_at,
                                  const char *chapter_title,uint32_t *out_id) {
    const uint16_t chapter=(uint16_t)session->position.chapter;
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
    if (session->sliced && book_layout_slice_has_legacy_coordinates()) {
        if (!book_layout_slice_legacy_range(&from,&to)) return ESP_ERR_NOT_FOUND;
        return book_highlights_change_window(&s_list.records,id,chapter,from,to,created_at,chapter_title,
            reader_session_legacy_window,session,out_id);
    }
    if (session->sliced) {
        static const book_highlight_projection_t projection={highlight_read_slice,book_layout_native_anchor_range};
        return book_highlights_change_projected(&s_list.records,id,chapter,from,to,created_at,chapter_title,
            session->content.utf8,session->content.len,&projection,out_id);
    }
#endif
    return id?book_highlights_update_range(&s_list.records,id,from,to,session->content.utf8,session->content.len,out_id):
        book_highlights_upsert(&s_list.records,chapter,from,to,created_at,chapter_title,session->content.utf8,session->content.len,NULL,out_id);
}
static esp_err_t highlight_save_entry(const reader_session_t *session,uint32_t id) {
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
    (void)highlight_pin_entry(session,book_highlights_find_by_id(&s_list.records,id));
#else
    (void)session; (void)id;
#endif
    return book_highlight_store_save(&s_list.records);
}
void reader_annotations_load(const reader_session_t *session) {
    reader_annotations_clear();
    if (!reader_annotations_available(session)) return;
    s_list.available = true;
    const char *title = session->book.title[0] ? session->book.title : "";
    book_highlights_init(&s_list.records, session->book.path, session->book.file_size, title);
    esp_err_t err = book_highlight_store_load(session->book.path, session->book.file_size, &s_list.records);
    if (err == ESP_OK) {
        if (title[0] && !s_list.records.book_title[0])
            annotation_copy(s_list.records.book_title, sizeof(s_list.records.book_title), title);
        reader_annotations_upgrade(session);
    } else if (err != ESP_ERR_NOT_FOUND) {
        book_highlights_free(&s_list.records);
        book_highlights_init(&s_list.records, session->book.path, session->book.file_size, title);
    }
    s_list.loaded = true;
}
static int64_t highlight_now_timestamp(void) {
    time_t now = time(NULL);
    return now >= 1704067200 ? (int64_t)now : 0;
}
static void highlight_chapter_title(const reader_session_t *session,uint16_t chapter, char *out, size_t cap) {
    if (!out || !cap) return;
    out[0] = 0;
    if (book_chapter_title_cached(chapter, out, cap) == ESP_OK && out[0]) return;
    if (book_chapter_title(chapter, out, cap) == ESP_OK && out[0]) return;
    if (chapter == session->position.chapter && session->book.chapter_title[0]) {
        annotation_copy(out, cap, session->book.chapter_title);
        return;
    }
    snprintf(out, cap, ui_tr("第 %u 章"), (unsigned)chapter + 1);
}
const book_highlights_t *reader_annotations_view(void) {
    return s_list.loaded?&s_list.records:NULL;
}

bool reader_annotations_has_note(uint32_t id) {
    const book_highlight_entry_t *entry=s_list.loaded?book_highlights_find_by_id(&s_list.records,id):NULL;
    return entry && entry->note && entry->note[0];
}

bool reader_annotations_range(const reader_session_t *session,uint32_t id,uint32_t *start,uint32_t *end) {
    const book_highlight_entry_t *entry=book_highlights_find_by_id(&s_list.records,id);
    if (!entry) return false;
    reader_annotations_project(session,entry,start,end);
    return true;
}

bool reader_annotations_change(const reader_session_t *session,uint32_t id,uint32_t start,uint32_t end,uint32_t *saved) {
    char title[BOOK_HIGHLIGHT_CHAPTER_TITLE_MAX];
    if (!id) highlight_chapter_title(session,(uint16_t)session->position.chapter,title,sizeof(title));
    return highlight_change(session,id,start,end,id?0:highlight_now_timestamp(),id?NULL:title,saved)==ESP_OK &&
           highlight_save_entry(session,*saved)==ESP_OK;
}

bool reader_annotations_remove_failed(uint32_t id) {
    return s_list.loaded && book_highlights_delete(&s_list.records,id) && book_highlight_store_save(&s_list.records)!=ESP_OK;
}

/* ---- 划线列表与批量管理 / Highlight list and batch selection ---- */

static void annotation_selection_clear(void) {
    free(s_list.selection_bits);
    s_list.selection_bits = NULL;
    s_list.selection_bytes = 0;
}

static bool annotation_selection_prepare(size_t count) {
    size_t bytes = count / 8u + (count % 8u != 0u);
    if (bytes == s_list.selection_bytes) return true;
    uint8_t *next = bytes ? calloc(1, bytes) : NULL;
    if (bytes && !next) return false;
    free(s_list.selection_bits);
    s_list.selection_bits = next;
    s_list.selection_bytes = bytes;
    return true;
}

static bool annotation_selected_at(size_t index) {
    return s_list.selection_bits && index / 8u < s_list.selection_bytes &&
        (s_list.selection_bits[index / 8u] & (uint8_t)(1u << (index % 8u)));
}

static void annotation_selected_set(size_t index, bool selected) {
    if (!s_list.selection_bits || index / 8u >= s_list.selection_bytes) return;
    uint8_t mask = (uint8_t)(1u << (index % 8u));
    if (selected) s_list.selection_bits[index / 8u] |= mask;
    else s_list.selection_bits[index / 8u] &= (uint8_t)~mask;
}

static size_t annotation_selected_count(void) {
    size_t count = 0;
    for (size_t i = 0; i < s_list.selection_bytes; ++i) {
        uint8_t bits = s_list.selection_bits[i];
        while (bits) { count += bits & 1u; bits >>= 1; }
    }
    return count;
}

static int annotation_rows(void) {
    return s_list.editing ? READER_ANNOTATION_EDIT_ROWS : READER_ANNOTATION_VISIBLE_ROWS;
}

static int annotation_pages(size_t count) {
    int rows = annotation_rows();
    return count ? ((int)count + rows - 1) / rows : 1;
}

static void annotation_view_refresh(const reader_session_t *session) {
    if (session) s_list.available = reader_annotations_available(session);
    reader_annotations_list_view_t *view = &s_list.view;
    const size_t count = (s_list.available && s_list.loaded) ? s_list.records.count : 0;
    view->available = s_list.available;
    view->total_count = count;
    view->pages = annotation_pages(count);
    if (s_list.page >= view->pages) s_list.page = view->pages - 1;
    if (s_list.page < 0) s_list.page = 0;
    view->page = s_list.page;
    view->edit = s_list.editing && count > 0;
    view->confirm = view->edit && s_list.confirm;
    view->delete_error = s_list.delete_error;
    view->selected_count = view->edit ? annotation_selected_count() : 0;
    view->row_count = 0;
    if (!count) return;
    int rows = annotation_rows();
    int first = s_list.page * rows;
    for (int row = 0; row < rows && first + row < (int)count; ++row) {
        size_t pos = (size_t)(first + row);
        view->row[row].entry = &s_list.records.entries[pos];
        view->row[row].selected = view->edit && annotation_selected_at(pos);
        ++view->row_count;
    }
}

void reader_annotations_list_reset(void) {
    s_list.page = 0;
    s_list.editing = false;
    s_list.confirm = false;
    s_list.delete_error = false;
    annotation_selection_clear();
    annotation_view_refresh(NULL);
}

void reader_annotations_list_open(const reader_session_t *session) {
    s_list.page = 0;
    s_list.editing = false;
    s_list.confirm = false;
    s_list.delete_error = false;
    annotation_selection_clear();
    annotation_view_refresh(session);
}

bool reader_annotations_list_back(void) {
    if (s_list.confirm) {
        s_list.confirm = false;
        s_list.delete_error = false;
        annotation_view_refresh(NULL);
        return true;
    }
    if (s_list.editing) {
        s_list.editing = false;
        annotation_selection_clear();
        annotation_view_refresh(NULL);
        return true;
    }
    return false;
}

bool reader_annotations_editing(void) {
    return s_list.editing;
}

bool reader_annotations_confirming(void) {
    return s_list.confirm;
}

const reader_annotations_list_view_t *reader_annotations_list_view(void) {
    return &s_list.view;
}

reader_annotations_event_t reader_annotations_toggle_edit(const reader_session_t *session) {
    if (session) s_list.available = reader_annotations_available(session);
    const size_t count = (s_list.available && s_list.loaded) ? s_list.records.count : 0;
    if (!s_list.editing && !count) return READER_ANNOTATIONS_NONE;
    if (!s_list.editing) {
        if (!annotation_selection_prepare(count)) return READER_ANNOTATIONS_NO_MEMORY;
        s_list.editing = true;
    } else {
        s_list.editing = false;
        annotation_selection_clear();
    }
    s_list.confirm = false;
    s_list.delete_error = false;
    s_list.page = 0;
    annotation_view_refresh(session);
    return READER_ANNOTATIONS_REDRAW;
}

reader_annotations_event_t reader_annotations_select_all_page(const reader_session_t *session) {
    const size_t count = (s_list.available && s_list.loaded) ? s_list.records.count : 0;
    if (!s_list.editing || !count) return READER_ANNOTATIONS_NONE;
    if (!annotation_selection_prepare(count)) return READER_ANNOTATIONS_NO_MEMORY;
    int rows = annotation_rows();
    int first = s_list.page * rows;
    for (int row = 0; row < rows && first + row < (int)count; ++row)
        annotation_selected_set((size_t)(first + row), true);
    annotation_view_refresh(session);
    return READER_ANNOTATIONS_REDRAW;
}

reader_annotations_event_t reader_annotations_request_delete(const reader_session_t *session) {
    if (!s_list.editing || !annotation_selected_count()) return READER_ANNOTATIONS_NONE;
    s_list.confirm = true;
    s_list.delete_error = false;
    annotation_view_refresh(session);
    return READER_ANNOTATIONS_REDRAW;
}

reader_annotations_event_t reader_annotations_confirm_delete(const reader_session_t *session, bool confirm) {
    if (!s_list.confirm) return READER_ANNOTATIONS_NONE;
    if (!confirm) {
        s_list.confirm = false;
        s_list.delete_error = false;
        annotation_view_refresh(session);
        return READER_ANNOTATIONS_REDRAW;
    }
    bool removed = false;
    for (size_t i = s_list.records.count; i > 0; --i) {
        size_t pos = i - 1u;
        if (annotation_selected_at(pos)) {
            removed = book_highlights_delete(&s_list.records, s_list.records.entries[pos].id) || removed;
        }
    }
    esp_err_t err = removed ? book_highlight_store_save(&s_list.records) : ESP_OK;
    annotation_selection_clear();
    s_list.confirm = false;
    s_list.delete_error = (err != ESP_OK);
    if (!s_list.records.count) s_list.editing = false;
    else if (s_list.editing && !annotation_selection_prepare(s_list.records.count)) s_list.editing = false;
    annotation_view_refresh(session);
    return err == ESP_OK ? READER_ANNOTATIONS_REDRAW : READER_ANNOTATIONS_DELETE_ERROR;
}

bool reader_annotations_page_step(const reader_session_t *session, int delta) {
    if (s_list.confirm || !delta) return false;
    int pages = s_list.view.pages;
    int next = s_list.page + delta;
    if (next < 0) next = 0;
    if (next >= pages) next = pages - 1;
    if (next == s_list.page) return false;
    s_list.page = next;
    annotation_view_refresh(session);
    return true;
}

reader_annotations_event_t reader_annotations_row_action(const reader_session_t *session, int row,
                                                         reader_annotations_target_t *target) {
    if (s_list.confirm) return READER_ANNOTATIONS_NONE;
    const size_t count = (s_list.available && s_list.loaded) ? s_list.records.count : 0;
    int rows = annotation_rows();
    int pos = s_list.page * rows + row;
    if (row < 0 || row >= rows || pos >= (int)count) return READER_ANNOTATIONS_NONE;
    if (s_list.editing) {
        if (!annotation_selection_prepare(count)) return READER_ANNOTATIONS_NO_MEMORY;
        annotation_selected_set((size_t)pos, !annotation_selected_at((size_t)pos));
        annotation_view_refresh(session);
        return READER_ANNOTATIONS_REDRAW;
    }
    const book_highlight_entry_t *entry = &s_list.records.entries[pos];
    *target = (reader_annotations_target_t){
        .chapter = entry->chapter,
        .byte = entry->start_byte,
        .has_position = entry->has_position,
        .position = entry->start_position,
    };
    return READER_ANNOTATIONS_LAND;
}

/* ---- 笔记编辑 / Note editor ---- */

bool reader_annotations_note_stage(uint32_t id) {
    const book_highlight_entry_t *entry=s_list.loaded?book_highlights_find_by_id(&s_list.records,id):NULL;
    if (!entry) return false;
    s_note.id=entry->id;
    annotation_copy(s_note.quote,sizeof(s_note.quote),entry->quote?entry->quote:"");
    annotation_copy(s_note.draft,sizeof(s_note.draft),entry->note?entry->note:"");
    s_note.notice[0]=0;
    return true;
}

void reader_annotations_note_begin(void) {
    ui_text_edit_init(&s_note.input,s_note.draft,sizeof(s_note.draft));
    ui_keyboard_begin(&s_note.input,false);
}

void reader_annotations_note_paint(uint8_t *fb) {
    ui_reader_highlight_editor_draw(fb,s_note.quote,&s_note.input,s_note.notice);
}

ui_keyboard_update_t reader_annotations_note_update(uint8_t *fb,bool force_field) {
    ui_keyboard_update_t update=ui_keyboard_update(fb,UI_HL_EDITOR_KEYBOARD_TOP,
        (EpdRect){0},25,false,NULL,force_field);
    if (update.field || force_field) {
        const EpdRect field=ui_reader_highlight_editor_draw_field(fb,&s_note.input);
        if (field.width) update.area=update.area.width?ui_rect_union(update.area,field):field;
    }
    return update;
}

static reader_annotation_note_event_t save_note(void) {
    if (ui_keyboard_pending()) {
        annotation_copy(s_note.notice,sizeof(s_note.notice),"请先选择候选字");
        return READER_ANNOTATION_NOTE_REDRAW;
    }
    if (s_list.loaded) {
        esp_err_t err=book_highlights_set_note(&s_list.records,s_note.id,s_note.draft);
        if (err==ESP_OK) err=book_highlight_store_save(&s_list.records);
        if (err!=ESP_OK) {
            annotation_copy(s_note.notice,sizeof(s_note.notice),"保存失败，请检查 TF 卡");
            return READER_ANNOTATION_NOTE_REDRAW;
        }
    }
    ui_keyboard_end();
    return READER_ANNOTATION_NOTE_SAVED;
}

reader_annotation_note_event_t reader_annotations_note_tap(int x,int y,int64_t now_ms) {
    if (y<146 && x<160) {
        ui_keyboard_end();
        return READER_ANNOTATION_NOTE_CANCEL;
    }
    if (y<146 && x>=524) return save_note();
    if (s_note.draft[0] && ui_rect_hit(ui_reader_highlight_editor_clear_rect(),x,y)) {
        s_note.draft[0]=s_note.notice[0]=0;
        reader_annotations_note_begin();
        return READER_ANNOTATION_NOTE_REDRAW;
    }
    if (ui_reader_highlight_editor_tap_field(&s_note.input,x,y)) return READER_ANNOTATION_NOTE_FIELD;
    const ui_keyboard_result_t event=ui_keyboard_tap(x,y,UI_HL_EDITOR_KEYBOARD_TOP,now_ms);
    if (event==UI_KEYBOARD_DONE) return save_note();
    return event==UI_KEYBOARD_CHANGED?READER_ANNOTATION_NOTE_INPUT:READER_ANNOTATION_NOTE_MISS;
}
