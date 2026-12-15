/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：阅读书签快照、存储事务与列表交互；仅返回落点，不切换会话或推屏。
 * English: Reading bookmark snapshot, storage transactions and list input; returns a landing without changing the session or display.
 */
#include "reader_bookmarks_panel.h"
#include "book/book_bookmark_compat.h"
#include "book/book_layout.h"
#include "book/book_source.h"
#include "ui/ui_locale.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static reader_bookmarks_unbounded_t *s_reader_bookmarks;
static int s_bookmark_page;
static bool s_bookmark_edit, s_bookmark_delete_confirm, s_bookmark_delete_error;
static esp_err_t s_bookmark_read_status;
static reader_view_bookmarks_t s_bookmark_sheet;
static uint8_t *s_bookmark_selection_bits;
static size_t s_bookmark_selection_bytes;

// 保留原标量条目与已有结构尾块，失败不丢旧快照。/ Preserve scalar entries and existing positions; allocation failure retains the old snapshot.
static bool bookmark_expand(reader_bookmarks_unbounded_t **marks,uint32_t count,bool structural) {
    reader_bookmarks_unbounded_t *old=*marks;
    bool had_tail=old->magic==BOOKMARK_MAGIC_V4;
    uint32_t prior=old->count,magic=structural||had_tail?BOOKMARK_MAGIC_V4:BOOKMARK_MAGIC_V3;
    size_t bytes;
    if (count<prior || !reader_bookmarks_record_size(magic,count,&bytes)) return false;
    if (count==prior && magic==old->magic) return true;
    reader_bookmarks_unbounded_t *grown=realloc(old,bytes);
    if (!grown) return false;
    if (magic==BOOKMARK_MAGIC_V4) {
        uint8_t *dst=(uint8_t *)(grown->entries+count);
        if (had_tail) memmove(dst,grown->entries+prior,(size_t)prior*RE_XP_WIRE_BYTES);
        uint32_t keep=had_tail?prior:0;
        memset(dst+(size_t)keep*RE_XP_WIRE_BYTES,0,(size_t)(count-keep)*RE_XP_WIRE_BYTES);
    }
    memset(grown->entries+prior,0,(size_t)(count-prior)*sizeof(*grown->entries));
    grown->count=count; grown->magic=magic; grown->reserved=0;
    *marks=grown;
    return true;
}
static esp_err_t bookmark_load(const reader_session_t *session, reader_bookmarks_unbounded_t **out) {
    return book_bookmark_compat_load(session->book.path,session->book.file_size,out);
}
static esp_err_t bookmark_remove_current(const reader_session_t *session) {
    return book_bookmark_compat_remove(session->book.path,session->book.file_size);
}
static void bookmark_selection_clear(void) {
    free(s_bookmark_selection_bits);
    s_bookmark_selection_bits = NULL;
    s_bookmark_selection_bytes = 0;
}
static bool bookmark_selection_prepare(size_t count) {
    size_t bytes = count / 8 + (count % 8 != 0);
    if (bytes == s_bookmark_selection_bytes) return true;
    uint8_t *next = bytes ? calloc(1, bytes) : NULL;
    if (bytes && !next) return false;
    free(s_bookmark_selection_bits);
    s_bookmark_selection_bits = next;
    s_bookmark_selection_bytes = bytes;
    return true;
}
static bool bookmark_selected_at(size_t index) {
    return s_bookmark_selection_bits && index / 8u < s_bookmark_selection_bytes &&
        (s_bookmark_selection_bits[index / 8u] & (uint8_t)(1u << (index % 8u)));
}
static void bookmark_selected_set(size_t index, bool selected) {
    if (!s_bookmark_selection_bits || index / 8u >= s_bookmark_selection_bytes) return;
    uint8_t mask = (uint8_t)(1u << (index % 8u));
    if (selected) {
        s_bookmark_selection_bits[index / 8u] |= mask;
    } else s_bookmark_selection_bits[index / 8u] &= (uint8_t)~mask;
}
// 正文和预绘补画只查询开书时的快照；写入成功后才替换，不在绘制中读卡或 NVS。
// Body and prefetched chrome read the open book's snapshot; replace it only after successful writes, never read TF/NVS from the painter.
static void bookmark_snapshot_replace(reader_bookmarks_unbounded_t *marks) {
    free(s_reader_bookmarks);
    s_reader_bookmarks = marks;
}
// 只升级已在当前 DOM 验证的条目；其他章节等到实际载入。/ Upgrade only items verified by the current DOM; other fragments wait until loaded.
static bool bookmark_migrate_current(const reader_session_t *session,reader_bookmarks_unbounded_t **marks) {
    if (!*marks) return false;
    bool changed=false;
    const uint16_t chapter=(uint16_t)session->position.chapter;
    for (uint32_t i=0;i<(*marks)->count;++i) {
        const reader_bookmark_entry_t *entry=&(*marks)->entries[i];
        re_xpointer_t p;
        if (entry->chapter!=chapter || reader_bookmark_position(*marks,i,&p)) continue;
        uint32_t offset=entry->byte_off;
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
        if (session->sliced && !book_layout_slice_local_offset(offset,&offset)) continue;
#endif
        if (!book_layout_native_position(offset,chapter,&p)) continue;
        if (!bookmark_expand(marks,(*marks)->count,true)) break;
        changed=reader_bookmark_set_position(*marks,i,&p)||changed;
    }
    return changed;
}
void reader_bookmarks_load(const reader_session_t *session) {
    reader_bookmarks_unbounded_t *marks = NULL;
    (void)bookmark_load(session,&marks);
    if (bookmark_migrate_current(session,&marks)) (void)book_bookmark_compat_save(marks);
    bookmark_snapshot_replace(marks);
}
typedef struct {
    size_t start, end;
    bool last;
} bookmark_page_span_t;

static bookmark_page_span_t bookmark_page_span(size_t page, size_t pages) {
    return (bookmark_page_span_t){book_layout_page_start_offset(page),
                                  book_layout_page_start_offset(page + 1), page + 1 == pages};
}
// 书签跟随字节锚点而不是页号；重排后仍落在包含该位置的页上。
// Match the page containing the byte anchor, not the old page number, after reflow.
static bool bookmark_local_offset(const reader_session_t *session,const reader_bookmarks_unbounded_t *marks,
                                  uint32_t index,size_t *out) {
    const reader_bookmark_entry_t *mark=&marks->entries[index];
    if (mark->chapter!=session->position.chapter) return false;
    *out=mark->byte_off;
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
    if (session->sliced) {
        re_xpointer_t pos;
        uint32_t local;
        if (reader_bookmark_position(marks,index,&pos) && book_layout_native_resolve(&pos,mark->chapter,out)) return true;
        if (!book_layout_slice_local_offset(mark->byte_off,&local)) return false;
        *out=local;
    }
#endif
    return true;
}
static bool bookmark_in_span(const reader_session_t *session,const reader_bookmarks_unbounded_t *marks,
                             uint32_t index,bookmark_page_span_t span) {
    size_t offset;
    return bookmark_local_offset(session,marks,index,&offset) &&
        offset>=span.start && (offset<span.end || (span.last && offset==span.end));
}
bool reader_bookmarks_marked(const reader_session_t *session,size_t page) {
    if (!s_reader_bookmarks || !s_reader_bookmarks->count) return false;
    const size_t pages = book_layout_page_count();
    if (page >= pages) return false;
    const bookmark_page_span_t span = bookmark_page_span(page, pages);
    for (size_t i = 0; i < s_reader_bookmarks->count; ++i)
        if (bookmark_in_span(session,s_reader_bookmarks,(uint32_t)i,span)) return true;
    return false;
}
size_t reader_bookmarks_count(void) {
    return s_reader_bookmarks ? s_reader_bookmarks->count : 0;
}
static int bookmark_rows(void) { return s_bookmark_edit ? READER_BOOKMARK_EDIT_ROWS : READER_BOOKMARK_VISIBLE_ROWS; }
static int bookmark_pages(size_t count) {
    return count ? ((int)count + bookmark_rows() - 1) / bookmark_rows() : 1;
}
static size_t bookmark_selected_count(void) {
    size_t count = 0;
    for (size_t i = 0; i < s_bookmark_selection_bytes; ++i) {
        uint8_t bits = s_bookmark_selection_bits[i];
        while (bits) { count += bits & 1u; bits >>= 1; }
    }
    return count;
}
static void bookmark_compact(reader_bookmarks_unbounded_t* marks) {
    size_t write = 0;
    for (size_t i = 0; i < marks->count; ++i)
        if (!bookmark_selected_at(i)) reader_bookmarks_copy_entry(marks,(uint32_t)write++,(uint32_t)i);
    reader_bookmarks_trim(marks,(uint32_t)write);
}
static bool bookmark_delete_selected(const reader_session_t *session) {
    if (!bookmark_selected_count() || !session->book.path[0]) return false;
    reader_bookmarks_unbounded_t *marks = NULL;
    if (bookmark_load(session,&marks) != ESP_OK) return false;
    // 只删屏幕快照中选中的条目；外部变更不能把相同索引换成另一条。 / Never remove a different entry substituted at a displayed index.
    size_t bytes;
    const size_t header=reader_bookmarks_unbounded_header_size();
    if (!s_reader_bookmarks || marks->magic!=s_reader_bookmarks->magic || marks->count!=s_reader_bookmarks->count ||
        !reader_bookmarks_record_size(marks->magic,marks->count,&bytes) ||
        memcmp(marks->entries,s_reader_bookmarks->entries,bytes-header)) {
        free(marks);
        return false;
    }
    bookmark_compact(marks);
    esp_err_t err = marks->count ? book_bookmark_compat_save(marks) : bookmark_remove_current(session);
    if (err != ESP_OK) { free(marks); return false; }
    bookmark_snapshot_replace(marks);
    bookmark_selection_clear();
    s_bookmark_page = 0;
    s_bookmark_edit = marks->count != 0;
    return true;
}
// 卡片标题仅在打开与换行时读取；选择、确认及重绘不触碰书源。 / Read titles only on open or row changes, not on selection, confirmation or repaint.
static void bookmark_sheet_refresh(const reader_session_t *session,bool titles) {
    reader_view_bookmarks_t *sheet=&s_bookmark_sheet;
    const reader_bookmarks_unbounded_t *marks=s_bookmark_read_status==ESP_OK?s_reader_bookmarks:NULL;
    sheet->pages=bookmark_pages(marks?marks->count:0);
    if (s_bookmark_page>=sheet->pages) s_bookmark_page=sheet->pages-1;
    if (s_bookmark_page<0) s_bookmark_page=0;
    sheet->page=s_bookmark_page;
    sheet->edit=s_bookmark_edit;
    sheet->confirm=s_bookmark_delete_confirm;
    sheet->delete_error=s_bookmark_delete_error;
    sheet->read_error=s_bookmark_read_status!=ESP_OK && s_bookmark_read_status!=ESP_ERR_NOT_FOUND;
    sheet->total_count=marks?marks->count:0;
    sheet->selected_count=bookmark_selected_count();
    sheet->row_count=0;
    if (!marks || !marks->count) return;
    int rows=bookmark_rows(),first=s_bookmark_page*rows;
    const bookmark_page_span_t span=bookmark_page_span(session->position.page,book_layout_page_count());
    for (int row=0; row<rows && first+row<(int)marks->count; ++row) {
        uint32_t index=marks->count-1u-(uint32_t)(first+row);
        const reader_bookmark_entry_t *mark=&marks->entries[index];
        reader_view_bookmark_row_t *item=&sheet->row[row];
        item->current=bookmark_in_span(session,marks,index,span);
        item->selected=s_bookmark_edit && bookmark_selected_at(index);
        if (titles) {
            item->chapter=(unsigned)mark->chapter+1;
            item->page=0;
            size_t offset;
            if (bookmark_local_offset(session,marks,index,&offset)) item->page=(unsigned)book_layout_page_for_offset(offset)+1;
            if (book_chapter_title(mark->chapter,item->title,sizeof(item->title))!=ESP_OK)
                snprintf(item->title,sizeof(item->title),ui_tr("第 %u 节"),item->chapter);
        }
        ++sheet->row_count;
    }
}
void reader_bookmarks_open(const reader_session_t *session) {
    reader_bookmarks_unbounded_t *marks=NULL;
    s_bookmark_read_status=bookmark_load(session,&marks);
    if (s_bookmark_read_status==ESP_OK || s_bookmark_read_status==ESP_ERR_NOT_FOUND) bookmark_snapshot_replace(marks);
    s_bookmark_page=0;
    s_bookmark_edit=s_bookmark_delete_confirm=s_bookmark_delete_error=false;
    bookmark_selection_clear();
    bookmark_sheet_refresh(session,true);
}
reader_bookmarks_toggle_t reader_bookmarks_toggle(const reader_session_t *session) {
    const size_t page = session->position.page;
    const size_t pages = book_layout_page_count();
    if (!session->book.path[0] || page >= pages) return READER_BOOKMARKS_UNCHANGED;
    const bookmark_page_span_t span = bookmark_page_span(page, pages);
    reader_bookmarks_unbounded_t *marks = NULL;
    esp_err_t loaded = bookmark_load(session,&marks);
    if (loaded == ESP_ERR_NOT_FOUND) {
        marks = book_bookmark_alloc(0);
        if (marks) {
            marks->file_size = session->book.file_size;
            snprintf(marks->path, sizeof(marks->path), "%s", session->book.path);
        }
    }
    if (!marks) return READER_BOOKMARKS_SAVE_ERROR;
    // 重排可把多个锚点合到同一页；取消时清除该页全部锚点，保留其他页和章节。
    // Reflow may merge anchors onto one page; clear all anchors on that page only.
    uint32_t keep = 0;
    for (uint32_t i = 0; i < marks->count; ++i) {
        if (!bookmark_in_span(session,marks,i,span)) reader_bookmarks_copy_entry(marks,keep++,i);
    }
    if (keep != marks->count) {
        reader_bookmarks_trim(marks,keep);
    } else {
        uint32_t index=marks->count;
        re_xpointer_t pos;
        bool structural=book_layout_native_position(span.start,(uint16_t)session->position.chapter,&pos);
        uint32_t shadow=(uint32_t)span.start;
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
        if (session->sliced) {
            if (!structural) { free(marks); return READER_BOOKMARKS_SAVE_ERROR; }
            if (!book_layout_slice_legacy_offset(shadow,&shadow)) {
                if (book_layout_slice_has_legacy_coordinates()) { free(marks); return READER_BOOKMARKS_SAVE_ERROR; }
                shadow=0;
            }
        }
#endif
        if (index==UINT32_MAX || !bookmark_expand(&marks,index+1,structural)) { free(marks); return READER_BOOKMARKS_SAVE_ERROR; }
        time_t now = time(NULL);
        marks->entries[index] = (reader_bookmark_entry_t){
            .chapter = (uint16_t)session->position.chapter, .byte_off = shadow,
            .saved_s = now >= 1704067200 ? (uint32_t)now : 0,
        };
        if (structural) (void)reader_bookmark_set_position(marks,index,&pos);
    }
    esp_err_t err = marks->count ? book_bookmark_compat_save(marks) : bookmark_remove_current(session);
    if (err != ESP_OK) { free(marks); return READER_BOOKMARKS_SAVE_ERROR; }
    bookmark_snapshot_replace(marks);
    return READER_BOOKMARKS_SAVED;
}


const reader_view_bookmarks_t *reader_bookmarks_view(void) {
    return &s_bookmark_sheet;
}

void reader_bookmarks_reset_panel(void) {
    s_bookmark_edit=s_bookmark_delete_confirm=s_bookmark_delete_error=false;
    bookmark_selection_clear();
}

void reader_bookmarks_close(void) {
    bookmark_snapshot_replace(NULL);
    reader_bookmarks_reset_panel();
}

void reader_bookmarks_landing_failed(const reader_session_t *session) {
    bookmark_sheet_refresh(session,false);
}

bool reader_bookmarks_back(const reader_session_t *session) {
    if (s_bookmark_delete_confirm) {
        s_bookmark_delete_confirm=s_bookmark_delete_error=false;
        bookmark_sheet_refresh(session,false);
    } else if (s_bookmark_edit) {
        s_bookmark_edit=false;
        bookmark_selection_clear();
        bookmark_sheet_refresh(session,true);
    } else return false;
    return true;
}

bool reader_bookmarks_editing(void) {
    return s_bookmark_edit;
}

bool reader_bookmarks_confirming(void) {
    return s_bookmark_delete_confirm;
}

reader_bookmarks_event_t reader_bookmarks_toggle_edit(const reader_session_t *session) {
    const reader_bookmarks_unbounded_t *marks = s_bookmark_read_status == ESP_OK ? s_reader_bookmarks : NULL;
    if (!s_bookmark_edit && (!marks || !marks->count)) return READER_BOOKMARKS_NONE;
    if (!s_bookmark_edit) {
        if (!bookmark_selection_prepare(marks->count)) return READER_BOOKMARKS_NO_MEMORY;
        s_bookmark_edit = true;
    } else {
        s_bookmark_edit = false;
        bookmark_selection_clear();
    }
    s_bookmark_delete_confirm = s_bookmark_delete_error = false;
    s_bookmark_page = 0;
    bookmark_sheet_refresh(session, true);
    return READER_BOOKMARKS_REDRAW;
}

reader_bookmarks_event_t reader_bookmarks_select_all_page(const reader_session_t *session) {
    const reader_bookmarks_unbounded_t *marks = s_bookmark_read_status == ESP_OK ? s_reader_bookmarks : NULL;
    if (!s_bookmark_edit || !marks || !marks->count) return READER_BOOKMARKS_NONE;
    if (!bookmark_selection_prepare(marks->count)) return READER_BOOKMARKS_NO_MEMORY;
    int first = s_bookmark_page * bookmark_rows();
    for (int row = 0; row < bookmark_rows() && first + row < (int)marks->count; ++row)
        bookmark_selected_set(marks->count - 1u - (size_t)(first + row), true);
    bookmark_sheet_refresh(session, false);
    return READER_BOOKMARKS_REDRAW;
}

reader_bookmarks_event_t reader_bookmarks_request_delete(const reader_session_t *session) {
    if (!s_bookmark_edit || !bookmark_selected_count()) return READER_BOOKMARKS_NONE;
    s_bookmark_delete_confirm = true;
    s_bookmark_delete_error = false;
    bookmark_sheet_refresh(session, false);
    return READER_BOOKMARKS_REDRAW;
}

reader_bookmarks_event_t reader_bookmarks_confirm_delete(const reader_session_t *session, bool confirm) {
    if (!s_bookmark_delete_confirm) return READER_BOOKMARKS_NONE;
    bool rows_changed = false;
    if (!confirm) {
        s_bookmark_delete_confirm = s_bookmark_delete_error = false;
    } else if (bookmark_delete_selected(session)) {
        s_bookmark_delete_confirm = s_bookmark_delete_error = false;
        rows_changed = true;
    } else {
        s_bookmark_delete_error = true;
    }
    bookmark_sheet_refresh(session, rows_changed);
    return READER_BOOKMARKS_REDRAW;
}

bool reader_bookmarks_page_step(const reader_session_t *session, int delta) {
    if (s_bookmark_delete_confirm || !delta) return false;
    int pages = s_bookmark_sheet.pages;
    int next = s_bookmark_page + delta;
    if (next < 0) next = 0;
    if (next >= pages) next = pages - 1;
    if (next == s_bookmark_page) return false;
    s_bookmark_page = next;
    bookmark_sheet_refresh(session, true);
    return true;
}

reader_bookmarks_event_t reader_bookmarks_row_action(const reader_session_t *session, int row,
                                                     reader_bookmarks_target_t *target) {
    if (s_bookmark_delete_confirm) return READER_BOOKMARKS_NONE;
    const reader_bookmarks_unbounded_t *marks = s_bookmark_read_status == ESP_OK ? s_reader_bookmarks : NULL;
    if (!marks) return s_bookmark_edit ? READER_BOOKMARKS_READ_ERROR : READER_BOOKMARKS_NONE;
    int position = s_bookmark_page * bookmark_rows() + row;
    if (row < 0 || row >= bookmark_rows() || position >= (int)marks->count) return READER_BOOKMARKS_NONE;
    size_t newest = marks->count - 1u - (size_t)position;
    if (s_bookmark_edit) {
        if (!bookmark_selection_prepare(marks->count)) return READER_BOOKMARKS_NO_MEMORY;
        bookmark_selected_set(newest, !bookmark_selected_at(newest));
        bookmark_sheet_refresh(session, false);
        return READER_BOOKMARKS_REDRAW;
    }
    target->mark = marks->entries[newest];
    target->structural = reader_bookmark_position(marks, (uint32_t)newest, &target->position);
    return READER_BOOKMARKS_LAND;
}
