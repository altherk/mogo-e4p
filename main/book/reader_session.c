/*
 * 中文：集中章节交接、布局借用与回收；书源分派和排版引擎仍保持单实例。
 * English: Centralize chapter handoff, layout borrowing and cleanup; source dispatch and layout remain singleton engines.
 */
#include "reader_session.h"
#include "reader_session_layout.h"
#include "book_source.h"
#include "book_layout.h"
#include "../reader_engine/re_chapter.h"
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
#include <stdlib.h>
#include <string.h>
#include "book_source_internal.h"
#include "book_excerpt.h"
#include "settings.h"
#include "reader_engine/re_css.h"
#include "ttf_font.h"
#endif

static reader_session_t *s_source_owner;

esp_err_t reader_session_open(reader_session_t *session, const char *path) {
    if (!session || !path || !path[0]) return ESP_ERR_INVALID_ARG;
    if (s_source_owner) return ESP_ERR_INVALID_STATE;
    esp_err_t result = book_open(path);
    if (result == ESP_OK) {
        s_source_owner = session;
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
        book_layout_enable_replay_bank(true);
#endif
    }
    return result;
}

bool reader_session_has_source(const reader_session_t *session) {
    return session && s_source_owner == session;
}

const html_text_t *reader_session_content(const reader_session_t *session) {
    return &session->content;
}

#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
// 栈上的只借用视图没有正文，链接和图片的所有权仍在会话。/ The stack view has no body; the session still owns links and images.
static html_text_t slice_view(const reader_session_t *session) {
    const reader_slice_meta_t *m=&session->slice_meta;
    return (html_text_t){.len=m->len,.count=m->count,.slice_blocks=m->slice_blocks,.images=m->images,
        .image_count=m->image_count,.links=m->links,.link_count=m->link_count,.strings=m->strings,.strings_len=m->strings_len};
}
static void replace_slice_meta(reader_session_t *session,html_text_t *candidate) {
    html_text_t previous=slice_view(session);
    html_text_free(&previous);
    session->slice_meta=(reader_slice_meta_t){0};
    if (!candidate) return;
    session->slice_meta=(reader_slice_meta_t){.len=candidate->len,.count=candidate->count,.slice_blocks=candidate->slice_blocks,
        .images=candidate->images,.image_count=candidate->image_count,.links=candidate->links,.link_count=candidate->link_count,
        .strings=candidate->strings,.strings_len=candidate->strings_len};
    free(candidate->utf8);
    *candidate=(html_text_t){0};
}

bool reader_session_has_legacy_slice(const reader_session_t *session) {
    return session && session->sliced && session->slice_history;
}

size_t reader_session_replay_bytes(const reader_session_t *session) {
    return reader_session_has_legacy_slice(session)?session->slice_meta.len:0;
}

bool reader_session_note_marker(const reader_session_t *session,int link,re_note_marker_t *out) {
    if (!session || !out || link<0) return false;
    const html_text_t meta=slice_view(session);
    const html_text_t *text=reader_session_has_legacy_slice(session)?&meta:&session->content;
    if (!text->links || !text->strings || (size_t)link>=text->link_count) return false;
    const html_link_t *entry=&text->links[link];
    if (entry->offset>=text->len || entry->len>text->len-entry->offset || !entry->href_len ||
        entry->href>=text->strings_len || entry->href_len>text->strings_len-entry->href) return false;
    if (reader_session_has_legacy_slice(session) && !book_layout_slice_contains_legacy((uint32_t)entry->offset,
        (uint32_t)(entry->offset+entry->len))) return false;
    const char *label=text->utf8?text->utf8+entry->offset:
        session->layout_owned && session->slice_history?book_layout_slice_history_window(NULL,entry->offset,entry->offset+entry->len):NULL;
    if (!label) return false;
    *out=(re_note_marker_t){.href=text->strings+entry->href,.href_bytes=entry->href_len,
        .label=label,.label_bytes=entry->len,.icon=entry->image_noteref,.icon_source=entry->icon_source};
    return true;
}

void reader_session_observe_legacy_excerpt(const reader_session_t *session,uint32_t start,uint32_t end,bool forward) {
    if (!reader_session_has_legacy_slice(session) || !session->layout_owned || !book_layout_slice_contains_legacy(start,end)) return;
    const html_text_t meta=slice_view(session);
    book_excerpt_source_t text=book_excerpt_text_source(&meta);
    text.window=book_layout_slice_history_window;
    book_excerpt_observe_source(&text,session->position.chapter,0,start,end,start,end,forward);
}

const char *reader_session_legacy_window(const void *ctx,uint16_t chapter,uint32_t start,uint32_t end,size_t bytes) {
    const reader_session_t *session=ctx;
    if (!session || !session->sliced || chapter!=session->position.chapter || start>=end || bytes>end-start ||
        !book_layout_slice_contains_legacy(start,end)) return NULL;
    if (session->identity) return session->content.utf8 && end<=session->content.len?session->content.utf8+start:NULL;
    return session->layout_owned && end<=reader_session_replay_bytes(session)?book_layout_slice_history_window(NULL,start,end):NULL;
}
#endif

#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
const re_doc_t *reader_session_document(const reader_session_t *session) {
    return reader_session_has_source(session)?book_active_doc():NULL;
}
static void bind_native_heading(void) {
    unsigned heading=app_settings_book_title_style();
    static const uint8_t themes[APP_BOOK_TITLE_STYLE_COUNT]={
        [APP_BOOK_TITLE_STYLE_EMBLEM]=RE_HEADING_EMBLEM, [APP_BOOK_TITLE_STYLE_FRAME]=RE_HEADING_FRAME,
        [APP_BOOK_TITLE_STYLE_MARK]=RE_HEADING_MARK, [APP_BOOK_TITLE_STYLE_PLAIN]=RE_HEADING_PLAIN,
        [APP_BOOK_TITLE_STYLE_ORIGINAL]=RE_HEADING_BOOK, [APP_BOOK_TITLE_STYLE_DIAMOND]=RE_HEADING_DIAMOND,
    };
    book_layout_set_native_heading(heading<APP_BOOK_TITLE_STYLE_COUNT?themes[heading]:RE_HEADING_BOOK,app_settings_book_title_size());
}
bool reader_session_build_plain(const struct re_doc *doc,size_t fragment,const html_text_t *chapter,
                                EpdRect rect,int px,size_t offset,bool last,size_t *page) {
    if (doc && doc->format==RE_DOC_TXT) bind_native_heading();
    return book_layout_build_plain_doc(doc,fragment,chapter->utf8,chapter->len,rect,px,offset,last,page);
}
static void bind_native_faces(void) {
    bind_native_heading();
    for (unsigned slot=1;slot<TTF_FONT_SLOTS;++slot) {
        const char *name=book_active_font_family(slot);
        book_layout_set_native_face(slot,name?re_css_family_key(name,strlen(name)):0);
    }
}
bool reader_session_build_flat_candidate(reader_session_t *session, const html_text_t *chapter,
                                    size_t fragment, EpdRect rect, int px) {
    if (!reader_session_has_source(session) || !chapter || fragment>UINT16_MAX) return false;
    session->layout_owned=true;
    book_layout_set_runs(chapter->runs,chapter->run_count);
    book_layout_set_links(chapter->links,chapter->link_count);
    bind_native_faces();
    const re_doc_t *doc=book_is_epub_comic()?NULL:book_active_doc();
    const re_doc_t *alternate=doc && chapter->count && (!chapter->link_count || !chapter->image_count) ?
        book_active_hybrid_doc() : NULL;
    return book_layout_build_hybrid_doc(doc,alternate,(uint16_t)fragment,chapter,rect,px);
}
void reader_session_finish_flat_layout(reader_session_t *session) {
    session->identity=session->sliced=false; session->slice=0;
    replace_slice_meta(session,NULL);
    free(session->slice_history); session->slice_history=NULL;
}
bool reader_session_build_layout_at(reader_session_t *session, const html_text_t *chapter,
                                    size_t fragment, EpdRect rect, int px) {
    if (!reader_session_build_flat_candidate(session,chapter,fragment,rect,px)) return false;
    reader_session_finish_flat_layout(session);
    return true;
}
esp_err_t reader_session_load_slice(reader_session_t *session,size_t fragment,uint32_t slice,const re_xpointer_t *target,
    size_t old_target,html_text_t *shadow,EpdRect rect,int px,size_t *page) {
    if (!reader_session_has_source(session) || fragment>UINT16_MAX || !page || shadow==&session->content) return ESP_ERR_INVALID_ARG;
    const bool fixed=(slice&~BOOK_LAYOUT_PROVE_INDEX)==BOOK_LAYOUT_PROVE_FIXED(0);
    const bool prove=fixed || slice==BOOK_LAYOUT_PROVE_FIRST || slice==BOOK_LAYOUT_PROVE_LAST;
    const bool identity=slice==BOOK_LAYOUT_IDENTITY_SLICE || (!prove && !shadow && session->identity &&
        session->position.chapter==fragment && (target || !slice));
    const bool same=!prove && !identity && fragment==session->position.chapter && reader_session_has_legacy_slice(session);
    const html_text_t meta=slice_view(session);
    const html_text_t *legacy=shadow?shadow:same?&meta:NULL;
    struct book_slice_history *history=!shadow && same?session->slice_history:NULL;
    html_text_t pending={0};
    if (prove) {
        if (shadow) return ESP_ERR_INVALID_ARG;
        esp_err_t verified=book_layout_prove_history(book_active_doc(),(uint16_t)fragment,&pending,&history);
        if (verified!=ESP_OK) return verified;
        legacy=&pending;
        if (!fixed && old_target!=SIZE_MAX && old_target>pending.len) old_target=pending.len;
        slice=fixed?slice&BOOK_LAYOUT_PROVE_INDEX:slice==BOOK_LAYOUT_PROVE_FIRST?RE_CHAPTER_FIRST:RE_CHAPTER_LAST;
    } else if (legacy && ((!legacy->utf8 && !history) || !legacy->len || legacy->len>UINT32_MAX))
        return ESP_ERR_NOT_SUPPORTED;
    bind_native_faces();
    html_text_t next={0};
    esp_err_t err=book_layout_build_slice_history(book_active_doc(),(uint16_t)fragment,
        identity?BOOK_LAYOUT_IDENTITY_SLICE:slice,target,legacy,old_target,rect,px,&next,page,&history);
    if (err!=ESP_OK) {
        if (prove) { html_text_free(&pending); free(history); }
        return err;
    }
    if (shadow) html_text_prepare_slice_proof(shadow);
    if (shadow || !same) replace_slice_meta(session,prove?&pending:shadow);
    if (history!=session->slice_history) { free(session->slice_history); session->slice_history=history; }
    session->identity=identity;
    session->layout_owned=session->sliced=true;
    (void)book_layout_slice_info(&session->slice,NULL,NULL);
    reader_session_adopt_chapter(session,&next);
    return ESP_OK;
}
bool reader_session_reflow_slice(reader_session_t *session,EpdRect rect,int px,size_t offset,size_t *page) {
    if (!reader_session_has_source(session) || !session->sliced || !session->layout_owned) return false;
    bind_native_faces();
    html_text_t next={0};
    size_t found;
    const html_text_t meta=slice_view(session);
    const html_text_t *shadow=reader_session_has_legacy_slice(session)?&meta:NULL;
    if (book_layout_reflow_slice_history(book_active_doc(),shadow,offset,rect,px,&next,&found,&session->slice_history)!=ESP_OK) return false;
    reader_session_adopt_chapter(session,&next);
    if (page) *page=found;
    return true;
}
#endif

bool reader_session_build_layout(reader_session_t *session, const html_text_t *chapter,
                                 EpdRect rect, int px) {
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
    if (session && session->sliced && chapter==&session->content) {
        size_t page=0;
        return reader_session_load_slice(session,session->position.chapter,session->slice,NULL,SIZE_MAX,NULL,rect,px,&page)==ESP_OK;
    }
    return session && reader_session_build_layout_at(session,chapter,session->position.chapter,rect,px);
#else
    if (!reader_session_has_source(session) || !chapter) return false;
    session->layout_owned = true;
    book_layout_set_runs(chapter->runs, chapter->run_count);
    book_layout_set_links(chapter->links, chapter->link_count);
    return book_layout_build_doc(NULL, 0, chapter, rect, px);
#endif
}

void reader_session_release_layout(reader_session_t *session) {
    if (!session || !session->layout_owned) return;
    book_layout_set_image_dims(NULL, NULL);
    book_layout_free();
    book_layout_set_runs(NULL, 0);
    book_layout_set_links(NULL, 0);
    session->layout_owned = false;
}

void reader_session_adopt_chapter(reader_session_t *session, html_text_t *next) {
    if (next == &session->content) return;
    html_text_free(&session->content);
    session->content = *next;
    *next = (html_text_t){0};
}

void reader_session_release_chapter(reader_session_t *session) {
    if (!session) return;
    reader_session_release_layout(session);
    html_text_free(&session->content);
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
    reader_session_finish_flat_layout(session);
#endif
}

void reader_session_close(reader_session_t *session) {
    if (!session) return;
    reader_session_release_chapter(session);
    if (s_source_owner == session) {
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
        book_layout_enable_replay_bank(false);
#endif
        book_close();
        s_source_owner = NULL;
    }
    session->book.path[0] = 0;
    session->book.title[0] = 0;
}
