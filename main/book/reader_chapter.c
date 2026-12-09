/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：保留章节读取、题头折叠、布局回滚与会话交接顺序；页面处理绘制和导航。
 * English: Preserve chapter reads, heading folding, layout rollback and session handoff order; the page owns drawing and navigation.
 */
#include "../ui/ui_locale.h"
#include "reader_chapter.h"
#include "book_source.h"
#include <stdio.h>
#include <string.h>

// 标题匹配要宽松：书内导航与正文的写法常常不同（"第一章 出发" 对 "出发"、"1. Prologue" 对
// "序章"，竖排书尤其如此）。逐字比较失败时正文标题块不会被跳过，题头与正文就各显示一次。
// Heading matching has to be forgiving: an authored navigation title rarely matches the body text
// verbatim ("Chapter 1 Departure" against "Departure", a numbered English title against its
// Japanese one), and a strict compare leaves the body heading on the page, so it shows up twice.
static bool heading_text_matches(const char *text, const char *toc, const char *heading,
                                 const char *label) {
    if (text == NULL || text[0] == 0) return false;
    const char *candidates[3] = {toc, heading, label};
    for (int i = 0; i < 3; ++i) {
        const char *cand = candidates[i];
        if (cand == NULL || cand[0] == 0) continue;
        // 互相包含即视为同一标题；短于三个字节的候选不作为依据，免得误吞正文。
        // Either containing the other counts as the same heading; candidates shorter than three
        // bytes are ignored so ordinary body text cannot be swallowed.
        if (strlen(cand) < 3) continue;
        if (strstr(text, cand) != NULL || strstr(cand, text) != NULL) return true;
    }
    return false;
}

static bool is_blank_utf8(const char *s, size_t len) {
    for (size_t i = 0; i < len;) {
        unsigned char c = (unsigned char)s[i];
        if (c == ' ' || (c >= '\t' && c <= '\r')) { ++i; continue; }
        if (i + 1 < len && c == 0xc2 && (unsigned char)s[i + 1] == 0xa0) { i += 2; continue; }
        if (i + 2 < len && c == 0xe3 && (unsigned char)s[i + 1] == 0x80 &&
            (unsigned char)s[i + 2] == 0x80) { i += 3; continue; }
        if (i + 2 < len && c == 0xef && (unsigned char)s[i + 1] == 0xbb &&
            (unsigned char)s[i + 2] == 0xbf) { i += 3; continue; }
        return false;
    }
    return true;
}

static bool block_is_hidden_image(const blk_t *block, bool book_styles, bool images_visible) {
    if (block->image < 0) return false;
    return !images_visible || (!book_styles && block->css_background);
}

static bool block_has_noteref(const html_text_t *content, const blk_t *block) {
    for (size_t i = 0; i < content->link_count; ++i) {
        const html_link_t *link = &content->links[i];
        if (link->offset >= block->offset + block->len) break;
        if (link->offset >= block->offset && link->offset < content->len &&
            link->len <= content->len - link->offset &&
            (link->image_noteref || html_text_note_is_marker(content->utf8 + link->offset, link->len)))
            return true;
    }
    return false;
}

static bool block_has_anchor(const html_text_t *content, const blk_t *block) {
    for (size_t i = 0; i < content->anchor_count; ++i) {
        size_t offset = content->anchors[i].offset;
        if (offset >= block->offset && offset - block->offset < block->len) return true;
    }
    return false;
}

// 只有标题标签忽略分隔符；普通段落保留标点与词界，只统一空白宽度。
// Only tagged headings ignore separators; plain prose retains punctuation and word boundaries.
static void normalize_heading_text(const char *src, char *dst, size_t cap, bool tagged) {
    if (!dst || !cap) return;
    dst[0] = 0;
    if (!src) return;
    size_t out = 0;
    bool pending_space = false;
    for (size_t i = 0; src[i] && out + 1 < cap;) {
        unsigned char c = (unsigned char)src[i];
        size_t space = c == ' ' || (c >= '\t' && c <= '\r') ? 1u :
            c == 0xc2 && (unsigned char)src[i + 1] == 0xa0 ? 2u :
            !strncmp(src + i, "　", 3) ? 3u : 0u;
        if (space) {
            pending_space = !tagged && out != 0;
            i += space;
            continue;
        }
        if (tagged) {
            if (c < 0x80 && strchr(":-_|/.", c)) { ++i; continue; }
            if (!strncmp(src + i, "、", 3) || !strncmp(src + i, "：", 3) ||
                !strncmp(src + i, "—", 3)) { i += 3; continue; }
            if (!strncmp(src + i, "·", 2)) { i += 2; continue; }
        }
        if (pending_space) {
            if (out + 2 >= cap) break;
            dst[out++] = ' ';
            pending_space = false;
        }
        dst[out++] = src[i++];
    }
    dst[out] = 0;
}

static bool normalized_heading_matches(const char *text, const char *toc,
                                       const char *heading, const char *label, bool tagged) {
    char norm_text[128], norm_toc[128], norm_head[128], norm_label[64];
    normalize_heading_text(text, norm_text, sizeof(norm_text), tagged);
    if (!norm_text[0]) return false;
    normalize_heading_text(toc, norm_toc, sizeof(norm_toc), tagged);
    normalize_heading_text(heading, norm_head, sizeof(norm_head), tagged);
    normalize_heading_text(label, norm_label, sizeof(norm_label), tagged);
    return (norm_toc[0] && !strcmp(norm_text, norm_toc)) ||
           (norm_head[0] && !strcmp(norm_text, norm_head)) ||
           (norm_label[0] && !strcmp(norm_text, norm_label));
}

static void split_chapter_title(const char *toc_title, char heading[128], char label[32]) {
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
    size_t label_len = (size_t)(mark + mark_len - heading);
    if (*after && label_len < 32) {
        memcpy(label, heading, label_len);
        label[label_len] = 0;
        memmove(heading, after, strlen(after) + 1);
    }
}

// 只在已知章号与章名之间容许分隔差异，例如「第一章：初生」与「第一章 初生」。
// Allow separator variants only between an explicit chapter label and its matching title.
static bool plain_numbered_title_matches(const char *text, const char *heading, const char *label) {
    if (strncmp(label, "第", strlen("第")) || !heading[0]) return false;
    char body_title[128], body_label[32];
    split_chapter_title(text, body_title, body_label);
    return body_label[0] && normalized_heading_matches(body_label, NULL, NULL, label, false) &&
           normalized_heading_matches(body_title, NULL, heading, NULL, false);
}

static size_t fold_heading_run(const html_text_t *content, size_t start, bool uniform,
                               bool book_styles, bool images_visible,
                               const char *toc_title, const char *heading, const char *label,
                               size_t *end_out, bool *noteref_blocked) {
    size_t cursor = start, matched = 0, last_end = start;
    bool needs_title_after_label = false;
    *noteref_blocked = false;
    // 原书模式保留最多四段的旧规则；统一模式只允许未带跳转锚点的第二段补全单独的章号。
    // Authored mode keeps the legacy four-block rule; uniform mode only lets an unanchored second block complete a lone chapter number.
    while (cursor < content->count && matched < 4) {
        const blk_t *block = &content->blocks[cursor];
        if (uniform && matched > 0 &&
            (block_is_hidden_image(block, book_styles, images_visible) ||
             (block->image < 0 && is_blank_utf8(content->utf8 + block->offset, block->len)))) {
            ++cursor;
            continue;
        }
        if (block->image >= 0 || (uniform && block->auxiliary)) break;
        bool is_heading_tag = uniform ? (block->heading || block->heading_level > 0) : block->heading;
        if (uniform && matched && (!needs_title_after_label || block_has_anchor(content, block))) break;
        if (!is_heading_tag && (!uniform || block->linked)) break;
        char body_heading[128] = {0};
        size_t len = block->len;
        if (len >= sizeof(body_heading)) break;
        memcpy(body_heading, content->utf8 + block->offset, len);
        while (len) {
            if (body_heading[len - 1] == ' ' || body_heading[len - 1] == '\t') { body_heading[--len] = 0; continue; }
            if (len >= 3 && !memcmp(body_heading + len - 3, "　", 3)) { len -= 3; body_heading[len] = 0; continue; }
            break;
        }
        const char *trimmed = body_heading;
        while (*trimmed == ' ' || *trimmed == '\t' || !strncmp(trimmed, "　", 3))
            trimmed += (*trimmed == ' ' || *trimmed == '\t') ? 1 : 3;
        // 统一模式仅按完整章名或章号折叠，不把含有相同字样的小节吞掉。
        // In uniform mode require a whole title or chapter number, not a section that merely contains it.
        const bool require_exact = uniform || !is_heading_tag;
        bool hit = !require_exact ? heading_text_matches(trimmed, toc_title, heading, label)
            : normalized_heading_matches(trimmed, toc_title, heading,
                                         uniform && needs_title_after_label ? NULL : label, is_heading_tag);
        if (!hit && uniform && !is_heading_tag && !matched)
            hit = plain_numbered_title_matches(trimmed, heading, label);
        // 脚注文字本身可能令严格匹配失败；此时也不能用题头带盖掉已匹配的章号。
        // Note labels can defeat a strict match; in that case do not replace the already matched chapter number either.
        if (block_has_noteref(content, block) &&
            (hit || (is_heading_tag && heading_text_matches(trimmed, toc_title, heading, label)))) {
            *noteref_blocked = true;
            *end_out = start;
            return 0;
        }
        if (!hit) break;
        needs_title_after_label = !matched && label[0] &&
            normalized_heading_matches(trimmed, NULL, NULL, label, is_heading_tag);
        ++matched;
        ++cursor;
        last_end = cursor;
    }
    *end_out = last_end;
    return matched;
}

void reader_chapter_resolve_lead(const html_text_t *content, const char *toc_title,
                                 bool book_styles, bool images_visible,
                                 int body_height, unsigned heading_height,
                                 reader_chapter_lead_t *out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    if (!content || !content->len || !content->utf8 || !toc_title || !toc_title[0]) return;

    split_chapter_title(toc_title, out->heading, out->label);

    const bool uniform = !book_styles;
    size_t start = 0;
    while (start < content->count) {
        const blk_t *block = &content->blocks[start];
        if (block_is_hidden_image(block, book_styles, images_visible)) { ++start; continue; }
        if (uniform && block->image < 0 && is_blank_utf8(content->utf8 + block->offset, block->len)) {
            ++start;
            continue;
        }
        break;
    }
    // 全章都是被隐藏的插图或空白时，不预留题头，保留给纯插图跳过路径识别。
    // Reserve nothing when the whole chapter is hidden images or blanks so image-only skipping stays intact.
    if (content->count && start >= content->count) return;

    if (start < content->count && (content->blocks[start].image >= 0 ||
                                   (uniform && content->blocks[start].auxiliary))) {
        // 保留书内样式时，章首可见插图不预留题头。
        // With book styles on, reserve no heading for a visible leading illustration.
        if (!uniform) return;
        // 明确的装饰图可折叠；保留书内目录等辅助内容和真实首图，在其后替换匹配的正文章名。
        // Explicit decorations can fold; keep embedded contents and real art before the matched body heading.
        size_t probe = start;
        unsigned leading_images = 0;
        bool keep_prefix = false;
        while (probe < content->count) {
            const blk_t *block = &content->blocks[probe];
            if (block_is_hidden_image(block, book_styles, images_visible)) { ++probe; continue; }
            if (block->image >= 0) {
                if (leading_images >= 2) break;
                keep_prefix |= !block->decorative_image;
                ++leading_images;
                ++probe;
                continue;
            }
            if (is_blank_utf8(content->utf8 + block->offset, block->len)) { ++probe; continue; }
            if (block->auxiliary) { keep_prefix = true; ++probe; continue; }
            break;
        }
        if (probe < content->count && content->blocks[probe].image < 0) {
            size_t end_block = probe;
            bool noteref_blocked = false;
            size_t matched = fold_heading_run(content, probe, uniform, book_styles, images_visible,
                                              toc_title, out->heading, out->label,
                                              &end_block, &noteref_blocked);
            if (!noteref_blocked && matched > 0 && body_height > (int)heading_height) {
                if (keep_prefix) out->lead_start = content->blocks[probe].offset;
                out->lead_skip = end_block < content->count ? content->blocks[end_block].offset : content->len;
                out->lead_height = heading_height;
            }
        }
        return;
    }

    size_t end_block = start;
    bool noteref_blocked = false;
    size_t matched = fold_heading_run(content, start, uniform, book_styles, images_visible,
                                      toc_title, out->heading, out->label,
                                      &end_block, &noteref_blocked);
    if (noteref_blocked) return;

    size_t skip_blocks = matched > 0 ? end_block : start;
    if (skip_blocks)
        out->lead_skip = skip_blocks < content->count ? content->blocks[skip_blocks].offset : content->len;

    size_t next_visible = skip_blocks;
    while (next_visible < content->count &&
           block_is_hidden_image(&content->blocks[next_visible], book_styles, images_visible))
        ++next_visible;

    // 保留书内样式时沿用旧规矩：折叠后紧接可见插图则放弃题头；
    // 关闭书内样式时统一启用标题样式，插图自然顺排在题头下方或下一页。
    // Keep the legacy illustration-first cutoff with book styles on; with book styles off, render
    // the unified heading band and let following illustrations flow below it or onto the next page.
    if (!uniform && next_visible < content->count && content->blocks[next_visible].image >= 0) {
        out->lead_skip = 0;
        out->lead_height = 0;
    } else {
        out->lead_height = body_height > (int)heading_height ? heading_height : 0;
    }
}

esp_err_t reader_chapter_read_styled(reader_chapter_t *out, size_t chapter, const char *anchor,
                                     size_t source_offset, int body_height, unsigned heading_height,
                                     bool book_styles, bool images_visible) {
    esp_err_t err = book_chapter_load_blocks_target(chapter, anchor, source_offset,
                                                   &out->anchor_offset, &out->content);
    if (err != ESP_OK) return err;
    if (book_has_chapter_headings() && out->content.len) {
        // 已识别的正文编号题头优先；没有时沿用书内导航或备用标题。
        // Prefer a recognized numbered body heading, then authored navigation or a fallback title.
        if (book_chapter_title(chapter, out->toc_title, sizeof(out->toc_title)) != ESP_OK)
            snprintf(out->toc_title, sizeof(out->toc_title), ui_tr("第 %u 节"), (unsigned)chapter + 1);
        reader_chapter_lead_t lead = {0};
        reader_chapter_resolve_lead(&out->content, out->toc_title, book_styles, images_visible,
                                    body_height, heading_height, &lead);
        memcpy(out->heading, lead.heading, sizeof(out->heading));
        memcpy(out->label, lead.label, sizeof(out->label));
        out->lead_start = lead.lead_start;
        out->lead_skip = lead.lead_skip;
        out->lead_height = lead.lead_height;
    }
    return ESP_OK;
}

esp_err_t reader_chapter_read(reader_chapter_t *out, size_t chapter, const char *anchor,
                             size_t source_offset, int body_height, unsigned heading_height) {
    return reader_chapter_read_styled(out, chapter, anchor, source_offset, body_height,
                                      heading_height, true, true);
}

reader_chapter_result_t reader_chapter_apply_locked(reader_session_t *session,
                                                   reader_chapter_t *candidate,
                                                   EpdRect rect, int px,
                                                   const reader_chapter_rollback_t *rollback) {
    if (!reader_session_build_layout(session, &candidate->content, rect, px)) {
        rollback->restore_images(rollback->ctx);
        html_text_free(&candidate->content);
        rollback->restore_lead(rollback->ctx);
        const html_text_t *previous = reader_session_content(session);
        bool restored = previous->utf8 && reader_session_build_layout(session, previous, rect, px);
        return restored ? READER_CHAPTER_RESTORED : READER_CHAPTER_LOST_LAYOUT;
    }
    reader_session_adopt_chapter(session, &candidate->content);
    return READER_CHAPTER_APPLIED;
}
