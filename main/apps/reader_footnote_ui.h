/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：阅读脚注弹层的已准备页面与交互；借用同代正文 DOM。
 * English: Prepared footnote sheet pages and interaction, borrowing the active body DOM generation.
 */
#pragma once
#include "../book/reader_native_draw.h"
#include "../reader_engine/re_footnote.h"
#include "epdiy.h"
#include "../reader_engine/re_zip.h"

#define READER_NOTE_PAGE_LIMIT 64u

typedef struct reader_footnote_picture reader_footnote_picture_t;
typedef struct {
    re_arena_t target,layout,images; ///< 跨章树、指令和单页像素分别持有 / Owned external DOM, commands, and displayed-page pixels
    const re_page_t *pages[READER_NOTE_PAGE_LIMIT];
    reader_footnote_picture_t *pictures;
    reader_native_fonts_t fonts;
    re_xpointer_t landing;
    EpdRect sheet,body;
    uint32_t generation;
    unsigned page,count;
    bool allow_art,allow_jump,plain;
    uint16_t art_fragment; ///< 解析图片引用时使用的书脊章节 / Spine base for image resources
    const char *origin_path; ///< 借用的书脊路径；仅在同一会话有效 / Borrowed spine path; valid for the same session only
    char resource_path[RE_ZIP_PATH_CAP]; ///< 非书脊注释所在的包内路径 / Canonical path of a non-spine note
} reader_footnote_ui_t;

typedef struct {
    esp_err_t (*dimensions)(size_t fragment,const char *path,unsigned *w,unsigned *h);
    esp_err_t (*decode)(size_t fragment,const char *path,re_img_key_t key,uint8_t *pixels,size_t bytes,uint16_t stride);
    uint64_t (*hyphen)(const char *word,size_t len);
    /// 可选：返回已验证的跨旧章目标坐标；不加载目标树。/ Optional verified remote coordinates, without loading the tree.
    bool (*hybrid_remote)(const re_doc_t *doc,uint16_t origin,const char *href,
        uint16_t *physical,uint16_t *legacy,uint32_t *source);
    /// 可选：借用已经验证的混合章跨片目标；不加载新书源。/ Optional verified hybrid target; the callback must never read a new source.
    bool (*hybrid_target)(const re_doc_t *doc,uint16_t origin,const char *href,
        const re_dom_t **dom,uint16_t *physical,uint32_t *node);
} reader_footnote_art_t;

typedef enum { READER_NOTE_DISMISS, READER_NOTE_PREVIOUS, READER_NOTE_NEXT, READER_NOTE_JUMP } reader_footnote_action_t;

/// reader_px 为当前阅读字号，非系统字号。/ reader_px is the active reading size, not the system UI size.
/// 解析并准备首屏；普通内链只返回落点。不保留回调，也不在绘制中执行 I/O。
/// Resolve and prepare the first sheet page; ordinary links only return a landing. Paint never performs I/O.
re_link_kind_t reader_footnote_ui_open(reader_footnote_ui_t *ui,const re_doc_t *doc,const re_dom_t *dom,
    uint16_t fragment,uint16_t legacy,uint32_t link,uint32_t generation,int width,int height,uint16_t reader_px,bool book_styles,bool art,
    const reader_native_fonts_t *fonts,const reader_footnote_art_t *io,re_xpointer_t *landing);
void reader_footnote_ui_close(reader_footnote_ui_t *ui);
bool reader_footnote_ui_active(const reader_footnote_ui_t *ui,uint32_t generation);
void reader_footnote_ui_paint(const reader_footnote_ui_t *ui,uint8_t *fb);
reader_footnote_action_t reader_footnote_ui_hit(const reader_footnote_ui_t *ui,int x,int y);
EpdRect reader_footnote_ui_control(const reader_footnote_ui_t *ui,reader_footnote_action_t action);
bool reader_footnote_ui_step(reader_footnote_ui_t *ui,int direction,const reader_footnote_art_t *io);

/// 从兼容热区重定位原生注释，未确认的交叉引用不会作为脚注打开。/ Resolve a compatibility hit to a native note; don't preview unconfirmed cross-references.
bool reader_footnote_ui_open_marker(reader_footnote_ui_t *ui,const re_doc_t *doc,const re_note_marker_t *marker,
    uint16_t fragment,uint32_t generation,int width,int height,uint16_t reader_px,bool book_styles,bool art,
    const reader_native_fonts_t *fonts,const reader_footnote_art_t *io);
#ifdef ESP_PLATFORM
/// 只绘制已准备的注释，不读书源。/ Draw prepared notes without reading the source.
void reader_footnote_ui_sheet_paint(const reader_footnote_ui_t *ui,uint8_t *fb);
#endif
