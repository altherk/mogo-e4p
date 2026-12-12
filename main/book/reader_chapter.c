/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：保留章节读取、显示标题、布局回滚与会话交接顺序；页面处理绘制和导航。
 * English: Preserve chapter reads, display titles, layout rollback and session handoff order; the page owns drawing and navigation.
 */
#include "../ui/ui_locale.h"
#include "reader_chapter.h"
#include "book_source.h"
#include "book_layout.h"
#include <stdio.h>
#include <string.h>

static void chapter_display_title(const char *toc_title, char heading[128], char label[32]) {
    snprintf(heading, 128, "%s", toc_title);
    label[0] = 0;
    const char *mark = strstr(heading, "章");
    size_t mark_len = strlen("章");
    if ((!mark || mark - heading >= 24) && !strncmp(heading, "第", strlen("第"))) {
        static const char *const alt_marks[] = {"卷", "回", "节"};
        for (size_t i = 0; i < sizeof(alt_marks) / sizeof(alt_marks[0]); ++i) {
            const char *found = strstr(heading, alt_marks[i]);
            if (found && found - heading < 24) {
                mark = found;
                mark_len = strlen(alt_marks[i]);
                break;
            }
        }
    }
    if (!mark || mark - heading >= 24) return;
    const char *after = mark + mark_len;
    while (*after == ' ' || *after == '\t' || *after == ':' || *after == '-' ||
           !strncmp(after, "：", strlen("：")) || !strncmp(after, "、", strlen("、")) ||
           !strncmp(after, "　", strlen("　"))) {
        if (*after == ' ' || *after == '\t' || *after == ':' || *after == '-') ++after;
        else after += 3;
    }
    size_t len=(size_t)(mark+mark_len-heading);
    if (*after && len<32) {
        memcpy(label,heading,len);
        label[len]=0;
        memmove(heading,after,strlen(after)+1);
    }
}

static esp_err_t finish_read(reader_chapter_t *out,size_t chapter,esp_err_t err) {
    if (err!=ESP_OK) return err;
    out->fragment=chapter;
    if(book_has_chapter_headings() && out->content.len){
        if(book_chapter_title(chapter,out->toc_title,sizeof(out->toc_title))!=ESP_OK)
            snprintf(out->toc_title,sizeof(out->toc_title),ui_tr("第 %u 节"),(unsigned)chapter+1);
        chapter_display_title(out->toc_title,out->display_title,out->display_label);
    }
    return ESP_OK;
}

esp_err_t reader_chapter_read_source(reader_chapter_t *out,size_t chapter,const char *anchor,size_t source_offset) {
    return finish_read(out,chapter,book_chapter_load_flow_target(chapter,anchor,source_offset,&out->anchor_offset,&out->content));
}

reader_chapter_result_t reader_chapter_apply_locked(reader_session_t *session,
                                                   reader_chapter_t *candidate,
                                                   EpdRect rect, int px,
                                                   const reader_chapter_rollback_t *rollback) {
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
    bool applied=reader_session_build_flat_candidate(session,&candidate->content,candidate->fragment,rect,px);
#else
    bool applied=reader_session_build_layout(session,&candidate->content,rect,px);
#endif
    size_t page=0;
    if (applied) {
        const size_t count=book_layout_page_count();
        page=!count?0:candidate->last_page?count-1:book_layout_page_for_offset(candidate->landing);
        applied=page<count;
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
        applied=applied && book_layout_prepare_page(page);
#endif
    }
    if (!applied) {
        // 先断开候选正文借用，再恢复原位。/ Detach candidate borrows before restoring the origin.
        reader_session_release_layout(session);
        rollback->restore_images(rollback->ctx);
        html_text_free(&candidate->content);
        const html_text_t *previous = reader_session_content(session);
        bool restored = previous->utf8 && reader_session_build_layout(session, previous, rect, px);
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
        restored=restored && book_layout_prepare_page(session->position.page);
#endif
        return restored ? READER_CHAPTER_RESTORED : READER_CHAPTER_LOST_LAYOUT;
    }
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
    reader_session_finish_flat_layout(session);
#endif
    reader_session_adopt_chapter(session,&candidate->content);
    session->position=(reader_position_t){.chapter=candidate->fragment,.page=page};
    return READER_CHAPTER_APPLIED;
}
