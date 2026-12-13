/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: GPL-3.0-only AND Apache-2.0
 * 中文：自 app_book.c 迁入的现有绘制代码保留 Apache-2.0；新增原创部分适用 GPL-3.0-only。
 * English: Existing painting code moved from app_book.c retains Apache-2.0; new original portions are GPL-3.0-only.
 * 中文：合成正文、题头、插图、信息栏和叠层；预绘正文直接交接，不清除。
 * English: Compose the body, headings, art, chrome and overlays; adopt prefetched body pixels without clearing.
 */
#include "reader_view.h"
#include "reader_typography_ui.h"
#include "book/reader_art.h"
#include "ui/ui_kit.h"
#include "ui/ui_locale.h"

#include "ui/ui_image_dither.h"
#include "ui/ui_nav.h"
#include "ui/ui_reader_background.h"
#include "ui/ui_reader_notice.h"
#include "font/ttf_font.h"
#include <stdio.h>
#include <string.h>

int reader_view_bookmark_step(int scale) {
    if (scale<100) scale=100;
    if (scale>200) scale=200;
    return 82+(scale-100)/2;
}
int reader_view_bookmark_rows(int step,bool edit) { return (edit?424:492)/step; }
EpdRect reader_view_bookmark_rect(int step,int row) {
    return (EpdRect){36,READER_BOOKMARK_SHEET_TOP+96+row*step,612,step-10};
}
static void bookmark_text(uint8_t *fb,int x,int cy,int px,const char *text) {
    int half=x<342?x-42:642-x;
    ui_text_box(fb,(EpdRect){x-half,cy-22,2*half,44},px,text,EPD_DRAW_ALIGN_CENTER,false);
}
void reader_view_bookmarks(uint8_t *fb,const reader_view_bookmarks_t *sheet,
                           void (*fit_title)(char *,int,int)) {
    const int top=READER_BOOKMARK_SHEET_TOP;
    epd_draw_line(55, top + 49, 64, top + 58, UI_GRAY_BLACK, fb);
    epd_draw_line(64, top + 58, 73, top + 49, UI_GRAY_BLACK, fb);
    if (sheet->row_count) {
        EpdRect manage = {544, top + 30, 104, 54};
        ui_fill_round_rect(fb, manage, 20, UI_GRAY_WHITE);
        ui_draw_control_frame(fb, manage, 20, sheet->edit ? UI_GRAY_BLACK : 0x78);
        if (sheet->edit) {
            ui_draw_control_frame(fb, (EpdRect){manage.x + 1, manage.y + 1, manage.width - 2, manage.height - 2},
                                  19, UI_GRAY_BLACK);
        }
        bookmark_text(fb, 596, top + 57, 20, sheet->edit ? "完成" : "管理");
    }
    if (sheet->read_error) {
        bookmark_text(fb, 342, top + 260, 26, "书签读取失败");
        return;
    }
    if (!sheet->row_count) {
        bookmark_text(fb, 342, top + 260, 26, "还没有保存书签");
        bookmark_text(fb, 342, top + 309, 18, "阅读时点按“书签”即可保存当前位置");
        return;
    }
    for (int row=0; row<sheet->row_count; ++row) {
        const reader_view_bookmark_row_t *mark=&sheet->row[row];
        EpdRect item=reader_view_bookmark_rect(sheet->step,row);
        bool current=mark->current,selected=mark->selected;
        // 书签列表卡片统一纯白底，去除灰底，当前位置/选中态以双黑框区分。
        // Keep bookmark rows pure white (no gray fill); highlight current/selected with a double border.
        ui_fill_round_rect(fb, item, 14, UI_GRAY_WHITE);
        ui_draw_control_frame(fb, item, 14, (selected || current) ? UI_GRAY_BLACK : 0x88);
        if (selected || current) {
            ui_draw_control_frame(fb, (EpdRect){item.x + 1, item.y + 1, item.width - 2, item.height - 2},
                                  13, UI_GRAY_BLACK);
        }
        char chapter[sizeof(mark->title)];
        memcpy(chapter,mark->title,sizeof(chapter));
        char where[52];
        snprintf(where,sizeof(where),ui_tr(mark->page ? "第 %u 页" : "章节 %u"),
                 mark->page ? mark->page : mark->chapter);
        int end=item.x+item.width-(sheet->edit?70:20);
        int where_width=ui_text_fixed_width_px(ui_text_effective_px(20),where);
        if(where_width>220)where_width=220;
        int chapter_width=end-where_width-item.x-34;
        fit_title(chapter,24,chapter_width);
        ui_text_box(fb,(EpdRect){item.x+18,item.y+5,chapter_width,item.height/2-10},24,chapter,EPD_DRAW_ALIGN_LEFT,false);
        ui_text_box(fb,(EpdRect){end-where_width,item.y+5,where_width,item.height/2-10},20,where,EPD_DRAW_ALIGN_RIGHT,false);
        ui_text_box(fb,(EpdRect){item.x+18,item.y+item.height/2,item.width-90,item.height/2-5},18,
                    sheet->edit?"点按选择":current?"当前阅读位置":"点按跳转到此处",EPD_DRAW_ALIGN_LEFT,false);
        if (sheet->edit) {
            epd_draw_circle(item.x + item.width - 35, item.y + 36, 12, UI_GRAY_BLACK, fb);
            if (selected) epd_fill_circle(item.x + item.width - 35, item.y + 36, 7, UI_GRAY_BLACK, fb);
        }
    }
    if (sheet->edit) {
        EpdRect all = {36, top + 520, 258, 64}, remove = {312, top + 520, 336, 64};
        ui_draw_button(fb, all, "全选本页", false);
        char label[40]; snprintf(label, sizeof(label), ui_tr("删除已选 · %u"), (unsigned)sheet->selected_count);
        ui_draw_button(fb, remove, label, sheet->selected_count > 0);
    }
    char page[64]; snprintf(page, sizeof(page), "‹   %d / %d   ›", sheet->page + 1, sheet->pages);
    bookmark_text(fb, 342, top + 606, 22, page);
    if (sheet->confirm) {
        EpdRect panel = {54, top + 196, 576, 240};
        ui_fill_round_rect(fb, panel, 24, UI_GRAY_WHITE);
        ui_draw_control_frame(fb, panel, 24, 0x48);
        bookmark_text(fb, 342, top + 252, 27,
                   sheet->delete_error ? "删除失败，请重试" : "删除选中的书签？");
        bookmark_text(fb, 342, top + 298, 18, "只删除书签，不影响阅读进度");
        ui_draw_button(fb, (EpdRect){76, top + 348, 244, 64}, "取消", false);
        ui_draw_button(fb, (EpdRect){364, top + 348, 244, 64}, "确认删除", true);
    }
}

static EpdRect illustration_bounds(EpdRect slot,int leading_top,bool leading,int width,int height) {
    return (EpdRect){slot.x+(slot.width-width)/2,leading?leading_top:slot.y+(slot.height-height)/2,width,height};
}

unsigned reader_view_art_regions(size_t page,EpdRect body,int leading_top,bool background,
                                 int min_pixels,EpdRect *out,unsigned capacity) {
    if (!out || !capacity || body.width<=0 || body.height<=0 || !reader_art_matches(page)) return 0;
    const EpdRect band=book_layout_image_rect();
    const int slots=reader_image_slots(page);
    unsigned used=0;
    for (int i=0;i<slots && used<capacity;++i) {
        const reader_art_bitmap_t *image=reader_art_bitmap(page,i);
        if (!image || !image->gray || image->comic || (int64_t)image->width*image->height<min_pixels) continue;
        EpdRect r;
#ifdef ESP_PLATFORM
        if (book_layout_native_images(page)) {
            if (!book_layout_native_image_bounds(page,(unsigned)i,&r)) continue;
        } else
#endif
        {
            int y,height;
            if (!reader_art_slot(page,i,NULL,&y,NULL,&height)) continue;
            r=illustration_bounds((EpdRect){band.x,band.y+y,band.width,height},leading_top,
                                  y==0 && !background,image->width,image->height);
        }
        // 通栏允许越过文字边距，但不能碰到栏位。/ Bleed can cross text margins, never reader chrome.
        if (r.x<body.x) { r.width-=body.x-r.x; r.x=body.x; }
        if (r.y<body.y) { r.height-=body.y-r.y; r.y=body.y; }
        if (r.x+r.width>body.x+body.width) r.width=body.x+body.width-r.x;
        if (r.y+r.height>body.y+body.height) r.height=body.y+body.height-r.y;
        if (r.width>0 && r.height>0 && (int64_t)r.width*r.height>=min_pixels) out[used++]=r;
    }
    return used;
}

void reader_view_illustration(uint8_t *fb,EpdRect slot,EpdRect notice,int leading_top,bool leading,
    const uint8_t *gray,int width,int height,bool comic) {
    if (gray) {
        const EpdRect bounds=illustration_bounds(slot,leading_top,leading,width,height);
        const int left=bounds.x,top=bounds.y;
        if (comic) {
            ui_blit_gray_bitmap(fb,(EpdRect){left,top,width,height},gray);
            return;
        }
        // 保留解码灰阶，直接按实际屏幕坐标抖动。 / Keep decoded grays and dither at the actual screen coordinates.
        for (int y=0;y<height;++y) for (int x=0;x<width;++x)
            epd_draw_pixel(left+x,top+y,ui_image_dither_gray(gray[(size_t)y*width+x],left+x,top+y),fb);
        return;
    }
    if (notice.height < UI_PX_CAPTION+4 || notice.width < 70) return;
    const char *label=ui_tr("此插图暂无法显示");
    char text[64];
    size_t n=strlen(label);
    if (n>=sizeof(text)) {
        n=sizeof(text)-1;
        while (n && ((unsigned char)label[n]&0xc0)==0x80) --n;
    }
    memcpy(text,label,n);
    text[n]=0;
    int px=ui_text_effective_px(UI_PX_CAPTION);
    while (n && ui_text_fixed_width_px(px,text)>notice.width-8) {
        do { --n; } while (n && ((unsigned char)text[n]&0xc0)==0x80);
        text[n]=0;
    }
    ui_text_vc(fb,notice.x,notice.y,UI_PX_CAPTION,text,EPD_DRAW_ALIGN_CENTER,false);
}

void reader_view_saved_marks(uint8_t *fb,size_t page,const book_highlights_t *marks,uint16_t chapter,
    uint32_t skip_id,bool reading_line,ui_highlight_range_fn project) {
    if (!marks || !marks->count) return;
    size_t count=0;
    const book_layout_glyph_t *glyphs=book_layout_glyphs(page,&count);
    ui_reader_highlight_draw_projected(fb,marks,chapter,skip_id,glyphs,count,book_layout_vertical(),reading_line,project);
}

void reader_view_selection(uint8_t *fb,size_t page,bool notice,const reader_selection_t *selection,
    const ui_reader_highlight_menu_t *menu,const ui_reader_dictionary_t *dictionary,const book_dictionary_result_t *result) {
    if (notice) ui_reader_dictionary_notice(fb);
    if (!selection->active) return;
    size_t count=0;
    const book_layout_glyph_t *glyphs=book_layout_glyphs(page,&count);
    ui_reader_dictionary_selection_ex(fb,selection,glyphs,count,book_layout_vertical());
    if (menu->mode!=UI_HL_MENU_NONE) ui_reader_highlight_menu_draw(fb,menu);
    else if (dictionary->open) ui_reader_dictionary_draw(fb,dictionary,result,result->query[0]?result->query:selection->query);
}

void reader_view_bookmark(uint8_t *fb,EpdRect body,int top,int screen_width) {
    const int y=top+2;
    int height = 20;
    // 优先放右侧留白；边距很窄时缩进顶部空隙，不覆盖正文或改变分页。
    // Prefer the right gutter; with tight margins, fit into the top gap without covering text or reflowing.
    if (screen_width - body.x - body.width < 20 && body.y - y < height) height = body.y - y;
    if (height < 4) return;
    const int width = height * 7 / 10;
    const int x = screen_width - 4 - width;
    const int notch = height / 3;
    ui_fill_rect_fast((EpdRect){x, y, width, height - notch}, UI_GRAY_BLACK, fb);
    for (int row = 0; row < notch; ++row) {
        const int arm = 1 + (width - 2) * (notch - row - 1) / (2 * notch);
        const int py = y + height - notch + row;
        ui_fill_rect_fast((EpdRect){x, py, arm, 1}, UI_GRAY_BLACK, fb);
        ui_fill_rect_fast((EpdRect){x + width - arm, py, arm, 1}, UI_GRAY_BLACK, fb);
    }
}

void reader_view_footer(uint8_t *fb,EpdRect track,bool bar,unsigned progress,const reader_chrome_data_t *data) {
    if (bar) {
        EpdRect fill={track.x,track.y+(data?8:3),track.width,data?6:3};
        int radius=data?3:1;
        ui_fill_round_rect(fb,fill,radius,data?UI_GRAY_LIGHT:0x90);
        fill.width=fill.width*(int)progress/100;
        if (fill.width) ui_fill_round_rect(fb,fill,radius,UI_GRAY_BLACK);
    }
    if (data) {
        // 进度栏收起时分配给正文的 19px 不改变文字顶边。
        // Reclaim 19 px for the body when progress is hidden without moving the footer text.
        const int y=track.y+27-(bar?0:READER_FOOTER_PROGRESS_SPACE);
        reader_chrome_draw_footer_row(fb,data,y,28,track.x,track.x+track.width);
    }
}

void reader_night_invert(uint8_t *fb, EpdRect bounds) {
    // 区域转到物理坐标后按 4bpp 半字节反相，不碰相邻栏位。
    // Rotate to physical coordinates and invert packed 4bpp without touching adjacent chrome.
    const int width = epd_width(), height = epd_height();
    EpdRect r = bounds;
    switch (epd_get_rotation()) {
        case EPD_ROT_PORTRAIT: r = (EpdRect){width - r.y - r.height, r.x, r.height, r.width}; break;
        case EPD_ROT_INVERTED_LANDSCAPE: r.x = width - r.x - r.width; r.y = height - r.y - r.height; break;
        case EPD_ROT_INVERTED_PORTRAIT: r = (EpdRect){r.y, height - r.x - r.width, r.height, r.width}; break;
        default: break;
    }
    const int left = r.x < 0 ? 0 : r.x, right = r.x + r.width < width ? r.x + r.width : width;
    const int top = r.y < 0 ? 0 : r.y, bottom = r.y + r.height < height ? r.y + r.height : height;
    if (left >= right || top >= bottom) return;
    for (int y = top; y < bottom; ++y) {
        uint8_t *row = fb + (size_t)y * (width / 2);
        if (left & 1) row[left / 2] ^= 0xf0;
        if (right & 1) row[right / 2] ^= 0x0f;
        uint8_t *it = row + (left + 1) / 2;
        uint8_t *end = row + right / 2;
        // 半字节与非对齐边缘按字节处理；正文大块用对齐字，减少逐字节 PSRAM 读改写。
        // Keep the edges byte-wise and use aligned words for the body to reduce byte-wide PSRAM writes.
        while (it < end && ((uintptr_t)it & 3u)) *it++ ^= 0xff;
        while (end - it >= 4) {
            uint8_t *aligned = __builtin_assume_aligned(it, 4);
            uint32_t word;
            memcpy(&word, aligned, sizeof(word));
            word = ~word;
            memcpy(aligned, &word, sizeof(word));
            it += sizeof(word);
        }
        while (it < end) *it++ ^= 0xff;
    }
}

// 只借用与当前页和布局代次匹配的位图；不解码、不加载。/ Borrow matching page/generation pixels; never decode or load.
static void reader_view_images(uint8_t *fb,size_t page,EpdRect body,size_t current,size_t chapter,int leading_top,
                               bool hidden,bool art_background) {
    // 位图和布局代次必须匹配；预渲染另一页不能复用当前页插图。
    // Match page and layout generation; a prefetched page must never borrow current-page bitmaps.
    if (hidden || page!=current || !reader_art_matches(page)) return;
#ifdef ESP_PLATFORM
    const bool native=book_layout_native_images(page);
#else
    (void)chapter;
#endif
    // 横向按插图区域居中：通栏时图片铺满整屏，不再留正文边距。
    // Center horizontally in the illustration region: with full bleed the image spans the
    // panel and no longer carries the body margins.
    EpdRect band = book_layout_image_rect();
    for (int i = 0; i < reader_image_slots(page); ++i) {
        int y, width, height;
        if (!reader_art_slot(page, i, NULL, &y, &width, &height)) continue;
        const reader_art_bitmap_t *image = reader_art_bitmap(page,i);
#ifdef ESP_PLATFORM
        if (native) {
            re_img_view_t cached;
            if ((image && image->gray) || reader_art_cached(chapter,page,(unsigned)i,&cached)) continue;
        }
#endif
        // 无背景的页首插图忽略正文固定留白，但保留用户上边距。 / With no background, leading art skips text-only breathing room but keeps the user margin.
        const EpdRect slot = {band.x, band.y + y, band.width, height};
        const EpdRect notice = {body.x + body.width / 2, body.y + y + height / 2, width, height};
        const bool leading = y==0 && !art_background;
        reader_view_illustration(fb, slot, notice, leading?leading_top:slot.y,
                                 leading, image ? image->gray : NULL, image ? image->width : 0,
                                 image ? image->height : 0, image && image->comic);
    }
}

void reader_view_header(uint8_t *fb,const reader_chrome_data_t *data,int width,int height,bool statusbar,bool background) {
    if (!data) return;
    // 分隔线贴下沿；阅读背景开启时不画线。/ Keep the rule at the lower edge and omit it over a reading background.
    const int top=statusbar?80:0;
    reader_chrome_draw_header(fb,data,top+height/2+1);
    if (!background) ui_hairline(fb,top+height-2,36,width-72,UI_GRAY_LIGHT);
}

static void reader_view_composite(uint8_t *fb,const reader_view_page_t *v) {
    ui_text_set_system_scale(false);
    if (v->statusbar) ui_nav_status(fb);
    reader_view_header(fb,v->header,v->bounds.width,v->header_height,v->statusbar,v->header_background);
    if (!v->night) {
        ui_reader_background_paint(fb,v->bounds,true);
        reader_view_images(fb,v->page,v->body,v->current_page,v->chapter,v->leading_top,v->art_hidden,v->art_background);
    }
    reader_view_saved_marks(fb,v->page,v->highlights,(uint16_t)v->chapter,v->selected_highlight,v->reading_line,v->project_highlight);
    if (v->marked) reader_view_bookmark(fb,v->body,v->bookmark_top,v->bounds.width);
    reader_view_footer(fb,v->progress_track,v->progress_bar,v->progress,v->footer);
    // 反色只处理底层正文、页眉页脚和书签；控件及提示不反色。 / Invert the whole reading surface but not controls or notices.
    if (v->night) reader_night_invert(fb,v->bounds);
    if (v->panel) v->panel(fb);
    if (v->return_link) v->return_link(fb);
    reader_view_selection(fb,v->page,v->dictionary_notice,v->selection,v->highlight_menu,v->dictionary,v->dictionary_result);
    if (v->landscape_notice)
        ui_reader_notice_confirm_draw(fb,v->landscape_notice,"今后不再提示","确认",v->landscape_muted,v->notice_font);
    ui_reader_notice_draw(fb,v->notice,v->notice_font);
}

void reader_view_render(uint8_t *fb,const reader_view_page_t *v,int px,const uint8_t *prepared,size_t bytes) {
    if (prepared) {
        memcpy(fb,prepared,bytes);
        // 交接正文命中表后才能合成划线和选区。/ Adopt the body hit maps before painting highlights and selection.
        book_layout_adopt_page(v->page);
    } else {
        ui_text_set_system_scale(false);
        ui_clear_page(fb);
        book_layout_draw_page(fb,v->page,v->body,px);
    }
    reader_view_composite(fb,v);
}

/* ---- 划线手柄与释义翻页 / Selection handles and dictionary pagination ---- */
bool reader_view_selection_handle(const reader_selection_t *selection,const book_layout_glyph_t *g,
    size_t count,int x,int y,bool *first) {
    if (!g || !selection || !selection->active || !first) return false;
    size_t ends[] = {selection->anchor, selection->focus};
    for (int i = 0; i < 2; ++i) if (ends[i] < count) {
        const book_layout_glyph_t *p = &g[ends[i]];
        if (x >= p->x - 24 && x < p->x + p->width + 24 && y >= p->y - 24 && y < p->y + p->height + 30) { *first = i == 0; return true; }
    }
    return false;
}
EpdRect reader_view_selection_bounds(const reader_selection_t *selection,const book_layout_glyph_t *g,
    size_t count,int width,int height) {
    uint32_t start = 0, end = 0;
    if (!reader_selection_range(selection, g, count, &start, &end))
        return (EpdRect){width / 2 - 40, height / 2 - 20, 80, 40};
    int x0 = width, y0 = height, x1 = 0, y1 = 0;
    for (size_t i = 0; i < count; ++i) {
        if (g[i].start >= start && g[i].start < end) {
            if (g[i].x < x0) x0 = g[i].x;
            if (g[i].y < y0) y0 = g[i].y;
            if (g[i].x + g[i].width > x1) x1 = g[i].x + g[i].width;
            if (g[i].y + g[i].height > y1) y1 = g[i].y + g[i].height;
        }
    }
    if (x0 >= x1 || y0 >= y1) return (EpdRect){width / 2 - 40, height / 2 - 20, 80, 40};
    return (EpdRect){x0, y0, x1 - x0, y1 - y0};
}

static void dictionary_next_offset(ui_reader_dictionary_t *view,const book_dictionary_result_t *result,size_t depth) {
    view->next_offset=depth<READER_DICTIONARY_HISTORY_MAX?ui_reader_dictionary_next_page(result,view->offset):0;
}
void reader_view_dictionary_ready(ui_reader_dictionary_t *view,const book_dictionary_result_t *result,size_t depth) {
    view->loading=false;
    view->can_character=view->kind==BOOK_DICTIONARY_CHINESE &&
        (result->status==BOOK_DICTIONARY_OK || result->status==BOOK_DICTIONARY_NOT_FOUND);
    dictionary_next_offset(view,result,depth);
}
bool reader_view_dictionary_step(ui_reader_dictionary_t *view,const book_dictionary_result_t *result,
    size_t history[READER_DICTIONARY_HISTORY_MAX],size_t *depth,ui_dictionary_action_t action) {
    if (view->loading || *depth>READER_DICTIONARY_HISTORY_MAX) return false;
    if (action==UI_DICTIONARY_PREV && *depth) view->offset=history[--*depth];
    else if (action==UI_DICTIONARY_NEXT && view->next_offset && *depth<READER_DICTIONARY_HISTORY_MAX) {
        history[(*depth)++]=view->offset;
        view->offset=view->next_offset;
    } else return false;
    dictionary_next_offset(view,result,*depth);
    return true;
}

/* ---- 阅读统计与划线列表 / Reading statistics and highlights list ---- */

void reader_view_stats(uint8_t *fb,const reader_view_stats_t *stats) {
    const int top = READER_STATS_SHEET_TOP;
    char values[3][32];
    snprintf(values[0], sizeof(values[0]), "%u%%", stats->percent);
    snprintf(values[1], sizeof(values[1]), ui_tr("%lu 分钟"), (unsigned long)(stats->elapsed_ms / 60000));
    snprintf(values[2], sizeof(values[2]), ui_tr("%lu 次"), (unsigned long)stats->turns);
    const char* labels[] = {"阅读进度", "本次阅读", "翻页"};
    for (int i = 0; i < 3; ++i) {
        int cx = 114 + i * 228;
        ui_text_box(fb,(EpdRect){cx-100,top+100,200,48},33,values[i],EPD_DRAW_ALIGN_CENTER,false);
        ui_text_box(fb,(EpdRect){cx-100,top+154,200,36},20,labels[i],EPD_DRAW_ALIGN_CENTER,false);
        if (i < 2) ui_fill_rect_fast((EpdRect){228 + i * 228, top + 99, 1, 74}, UI_GRAY_LIGHT, fb);
    }
    ui_text_box(fb,(EpdRect){54,top+192,576,42},21,"本书进度",EPD_DRAW_ALIGN_LEFT,false);
    EpdRect track = {54, top + 245, 576, 12};
    ui_fill_round_rect(fb, track, 6, 0xd0);
    EpdRect fill = track; fill.width = fill.width * (int)stats->percent / 100;
    if (fill.width) ui_fill_round_rect(fb, fill, 6, 0x40);
    char left[32], right[32];
    const char *location = "当前页 —", *total = "总页数 —";
    if (stats->pages) {
        snprintf(left, sizeof(left), ui_tr("第 %u 页"), stats->page + 1);
        snprintf(right, sizeof(right), ui_tr("共 %u 页"), stats->pages);
        location = left;
        total = right;
    }
    reader_panel_text(fb, 54, top + 272, 19, location, EPD_DRAW_ALIGN_LEFT, false);
    reader_panel_text(fb, 630, top + 272, 19, total, EPD_DRAW_ALIGN_RIGHT, false);
    EpdRect details = {36, top + 319, 294, 78}, recent = {354, top + 319, 294, 78};
    ui_fill_round_rect(fb, details, 20, 0xd8); ui_draw_control_frame(fb, details, 20, 0x68);
    ui_fill_round_rect(fb, recent, 20, 0xd8); ui_draw_control_frame(fb, recent, 20, 0x68);
    char marks[32]; snprintf(marks, sizeof(marks), ui_tr("查看书签 · %u"), stats->bookmarks);
    ui_text_box(fb,(EpdRect){48,top+331,270,54},24,marks,EPD_DRAW_ALIGN_CENTER,false);
    ui_text_box(fb,(EpdRect){366,top+331,270,54},24,"最近 30 天",EPD_DRAW_ALIGN_CENTER,false);
}

void reader_view_stats_recent(uint8_t *fb,const uint32_t days[30]) {
    const int top = READER_STATS_RECENT_TOP;
    epd_draw_line(55, top + 49, 64, top + 58, UI_GRAY_BLACK, fb);
    epd_draw_line(64, top + 58, 73, top + 49, UI_GRAY_BLACK, fb);
    if (!days) {
        reader_panel_text_vc(fb, 342, top + 280, 23, "请先完成日期与时间设置", EPD_DRAW_ALIGN_CENTER, false);
        reader_panel_text_vc(fb, 342, top + 326, 18, "完成对时后开始记录每天的阅读时长", EPD_DRAW_ALIGN_CENTER, false);
        return;
    }
    uint64_t sum = 0;
    uint32_t maximum = 0;
    for (int i = 0; i < 30; ++i) {
        sum += days[i];
        if (days[i] > maximum) maximum = days[i];
    }
    char total[64];
    snprintf(total, sizeof(total), ui_tr("累计 %llu 小时 %llu 分钟"),
             (unsigned long long)(sum / 3600), (unsigned long long)((sum / 60) % 60));
    reader_panel_text_vc(fb, 342, top + 112, 28, total, EPD_DRAW_ALIGN_CENTER, false);
    const int base_y = top + 438, max_h = 250;
    ui_hairline(fb, base_y, 42, 600, 0xb0);
    for (int i = 0; i < 30; ++i) {
        if (!days[i]) continue;
        int h = (int)((uint64_t)days[i] * max_h / maximum);
        if (h < 5) h = 5;
        ui_fill_round_rect(fb, (EpdRect){47 + i * 20, base_y - h, 10, h}, 5, 0x38);
    }
    reader_panel_text(fb, 42, base_y + 22, 19, "30 天前", EPD_DRAW_ALIGN_LEFT, false);
    reader_panel_text(fb, 642, base_y + 22, 19, "今天", EPD_DRAW_ALIGN_RIGHT, false);
}

int reader_view_highlights_pages(size_t count) {
    return count ? (int)((count + READER_HIGHLIGHT_LIST_ROWS - 1) / READER_HIGHLIGHT_LIST_ROWS) : 1;
}
EpdRect reader_view_highlight_row(int row) {
    return (EpdRect){36, READER_HIGHLIGHTS_SHEET_TOP + 98 + row * 94, 612, 84};
}
void reader_view_highlights(uint8_t *fb,bool supported,const book_highlights_t *marks,int page,bool edit,
                            void (*fit_text)(char *,int,int)) {
    const int top = READER_HIGHLIGHTS_SHEET_TOP;
    if (!supported) {
        reader_panel_text_vc(fb, 342, top + 270, 25, "仅 TF 卡书籍支持划线笔记", EPD_DRAW_ALIGN_CENTER, false);
        return;
    }
    size_t count = marks ? marks->count : 0;
    if (!count) {
        reader_panel_text_vc(fb, 342, top + 260, 26, "还没有保存划线", EPD_DRAW_ALIGN_CENTER, false);
        reader_panel_text_vc(fb, 342, top + 309, 18, "在正文长按拖动即可划线或写注释", EPD_DRAW_ALIGN_CENTER, false);
        return;
    }
    int pages = reader_view_highlights_pages(count);
    if (page >= pages) page = pages - 1;
    if (page < 0) page = 0;
    EpdRect manage = {544, top + 30, 104, 54};
    ui_fill_round_rect(fb, manage, 20, UI_GRAY_WHITE);
    ui_draw_control_frame(fb, manage, 20, edit ? UI_GRAY_BLACK : 0x78);
    if (edit) {
        ui_draw_control_frame(fb, (EpdRect){manage.x + 1, manage.y + 1, manage.width - 2, manage.height - 2},
                              19, UI_GRAY_BLACK);
    }
    reader_panel_text_vc(fb, 596, top + 57, 20, edit ? "完成" : "管理", EPD_DRAW_ALIGN_CENTER, false);
    int first = page * READER_HIGHLIGHT_LIST_ROWS;
    const book_highlight_entry_t *e = marks->entries + first;
    for (int row = 0; row < READER_HIGHLIGHT_LIST_ROWS && first + row < (int)count; ++row, ++e) {
        EpdRect item = reader_view_highlight_row(row);
        // 划线笔记卡片统一纯白底，去除灰底。/ Keep highlight list cards pure white without gray fill.
        ui_fill_round_rect(fb, item, 14, UI_GRAY_WHITE);
        ui_draw_control_frame(fb, item, 14, 0x88);

        char text[128] = "";
        if (e->quote && e->quote[0]) {
            size_t j = 0;
            for (const char *p = e->quote; *p && j + 1 < sizeof(text); ++p)
                text[j++] = (*p == '\n' || *p == '\r') ? ' ' : *p;
            text[j] = 0;
        }
        int text_w = item.width - (edit ? 116 : 36);
        fit_text(text, 22, text_w);
        ui_text_box(fb, (EpdRect){item.x + 18, item.y + 8, text_w, 34}, 22, text, EPD_DRAW_ALIGN_LEFT, false);

        if (e->note && e->note[0]) {
            snprintf(text, sizeof(text), "%s：%s", ui_tr("注释"), e->note);
            for (char *p = text; *p; ++p) if (*p == '\n' || *p == '\r') *p = ' ';
        } else if (e->chapter_title[0]) {
            memcpy(text, e->chapter_title, sizeof(e->chapter_title));
            text[sizeof(e->chapter_title)] = 0;
        } else {
            snprintf(text, sizeof(text), ui_tr("第 %u 章"), (unsigned)e->chapter + 1);
        }
        fit_text(text, 18, text_w);
        ui_text_box(fb, (EpdRect){item.x + 18, item.y + 44, text_w, 30}, 18, text, EPD_DRAW_ALIGN_LEFT, false);

        if (edit) {
            EpdRect del = {item.x + item.width - 88, item.y + 20, 74, 44};
            ui_fill_round_rect(fb, del, 12, UI_GRAY_WHITE);
            ui_draw_control_frame(fb, del, 12, UI_GRAY_BLACK);
            reader_panel_text_vc(fb, del.x + del.width / 2, del.y + del.height / 2, 18, "删除",
                                 EPD_DRAW_ALIGN_CENTER, false);
        }
    }
    char page_label[64];
    snprintf(page_label, sizeof(page_label), "‹   %d / %d   ›", page + 1, pages);
    reader_panel_text_vc(fb, 342, top + 606, 22, page_label, EPD_DRAW_ALIGN_CENTER, false);
}
