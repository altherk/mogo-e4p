#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 chopper1026
# SPDX-License-Identifier: GPL-3.0-only
"""中文：划线双轨存储（二进制索引 + TXT 导出、重叠合并、重命名迁移、删书清理）与 UI 悬浮框/多行注释编辑宿主回归。
English: Host regression for dual-track highlight storage (binary index + TXT export, overlap merge,
relocation, removal) and highlight UI popup/underline/multi-line note editor.
"""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]

STORE_TEST = r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "book_file_path.h"
#include "book_highlight_store.h"

static char *read_all(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    char *buf = malloc((size_t)n + 1);
    assert(buf);
    assert(fread(buf, 1, (size_t)n, f) == (size_t)n);
    buf[n] = 0;
    fclose(f);
    return buf;
}

static uint32_t slice_base;
static bool to_local(const book_highlight_entry_t *entry,uint32_t *from,uint32_t *to) {
    if (!entry->has_position || entry->start_position.text_off_hint<slice_base ||
        entry->end_position.text_off_hint>slice_base+16) return false;
    *from=entry->start_position.text_off_hint-slice_base;
    *to=entry->end_position.text_off_hint-slice_base;
    return true;
}
static bool to_position(uint16_t ch,uint32_t from,uint32_t to,re_xpointer_t *a,re_xpointer_t *b) {
    if (to>12) return false;
    *a=(re_xpointer_t){.fragment=ch,.path_len=1,.path={1},.offset=from,.text_off_hint=slice_base+from};
    *b=(re_xpointer_t){.fragment=ch,.path_len=1,.path={1},.offset=to,.text_off_hint=slice_base+to};
    return true;
}
static void projected_test(void) {
    const book_highlight_projection_t project={to_local,to_position};
    const char *book=HIGHLIGHT_PATH_PREFIX "books/large.epub";
    book_highlights_t marks={0};
    book_highlights_init(&marks,book,5000000,"Large");
    static const char text[]="0123456789ABCDEF";
    uint32_t first=0,last=0,merged=0;
    slice_base=2;
    assert(book_highlights_change_projected(&marks,0,1,1,7,1,"title",text,16,&project,&first)==ESP_OK);
    slice_base=1000;
    assert(book_highlights_change_projected(&marks,0,1,1,7,2,"title",text,16,&project,&last)==ESP_OK);
    assert(first!=last && marks.count==2);
    assert(book_highlights_set_note(&marks,last,"last note")==ESP_OK);
    assert(book_highlights_change_projected(&marks,last,1,2,14,0,NULL,text,16,&project,&merged)==ESP_ERR_NOT_FOUND);
    assert(marks.count==2 && marks.entries[1].start_byte==1001);
    assert(book_highlights_change_projected(&marks,0,1,5,9,2,"title",text,16,&project,&merged)==ESP_OK);
    assert(marks.count==2 && marks.entries[0].id==first && marks.entries[1].id==merged);
    assert(marks.entries[1].start_byte==1001 && marks.entries[1].end_byte==1009);
    assert(!strcmp(marks.entries[1].quote,"12345678") && !strcmp(marks.entries[1].note,"last note"));
    assert(book_highlight_store_save(&marks)==ESP_OK);
    book_highlights_free(&marks);
    assert(book_highlight_store_load(book,5000000,&marks)==ESP_OK && marks.count==2);
    assert(marks.entries[0].has_position && marks.entries[1].start_position.text_off_hint==1001);
    book_highlights_free(&marks);
    assert(book_highlight_store_remove(book)==ESP_OK);
}

typedef struct {
    const char *text;
    uint32_t begin,end;
    char *borrowed;
    bool deny;
} quote_window_t;
static const char *read_quote_window(const void *opaque,uint16_t chapter,uint32_t start,uint32_t end,size_t bytes) {
    quote_window_t *ctx=(quote_window_t *)opaque;
    assert(chapter==3 && start==ctx->begin && end==ctx->end && bytes<=end-start);
    if (ctx->deny) return NULL;
    assert(!ctx->borrowed);
    ctx->borrowed=malloc(bytes); assert(ctx->borrowed);
    memcpy(ctx->borrowed,ctx->text+start,bytes);
    return ctx->borrowed;
}
static void bounded_quote_test(void) {
    enum { CAP=BOOK_HIGHLIGHT_QUOTE_MAX, LEN=CAP+28 };
    char text[LEN];
    memset(text,'x',sizeof(text));
    memcpy(text+10+CAP-1,"雪",3);
    book_highlights_t bounded={0},flat={0};
    uint32_t id,flat_id;
    assert(book_highlights_upsert(&bounded,3,10,27,1,"title",text,LEN,"note",&id)==ESP_OK);
    assert(book_highlights_upsert(&flat,3,10,27,1,"title",text,LEN,"note",&flat_id)==ESP_OK);
    quote_window_t ctx={.text=text,.begin=10,.end=LEN};
    assert(book_highlights_change_window(&bounded,0,3,20,LEN,2,"new",read_quote_window,&ctx,&id)==ESP_OK);
    assert(book_highlights_upsert(&flat,3,20,LEN,2,"new",text,LEN,NULL,&flat_id)==ESP_OK);
    assert(bounded.count==1 && flat.count==1 && bounded.entries[0].start_byte==10 && bounded.entries[0].end_byte==LEN);
    assert(strlen(bounded.entries[0].quote)==CAP-1 && !strcmp(bounded.entries[0].quote,flat.entries[0].quote));
    assert(!strcmp(bounded.entries[0].note,"note"));
    free(ctx.borrowed); ctx.borrowed=NULL;
    ctx.begin=25; ctx.deny=true;
    uint32_t untouched=17;
    assert(book_highlights_change_window(&bounded,id,3,25,LEN,0,NULL,read_quote_window,&ctx,&untouched)==ESP_ERR_NOT_FOUND);
    assert(bounded.count==1 && bounded.entries[0].id==id && bounded.entries[0].start_byte==10 && untouched==17);
    assert(!strcmp(bounded.entries[0].quote,flat.entries[0].quote) && !strcmp(bounded.entries[0].note,"note"));
    book_highlights_free(&bounded); book_highlights_free(&flat);
}

int main(void) {
    projected_test();
    bounded_quote_test();
    const char *chapter_text = "给岁月以文明，而不是给文明以岁月。物理学从来就没有存在过，将来也不会存在。";
    const size_t ch_len = strlen(chapter_text);
    const char *book_a = HIGHLIGHT_PATH_PREFIX "books/科幻/三体.epub";
    const char *book_b = HIGHLIGHT_PATH_PREFIX "books/其他/三体.txt";
    const char *book_a_moved = HIGHLIGHT_PATH_PREFIX "books/收藏/三体.epub";
    const char *book_a_renamed = HIGHLIGHT_PATH_PREFIX "books/收藏/三体第一部.epub";

    book_highlights_t list;
    book_highlights_init(&list, book_a, 12345, "三体");

    // 1) 插入两条不重叠划线，并核对按位置排序。
    uint32_t id2 = 0, id1 = 0;
    size_t s2 = (size_t)(strstr(chapter_text, "物理学") - chapter_text);
    size_t e2 = ch_len;
    assert(book_highlights_upsert(&list, 0, (uint32_t)s2, (uint32_t)e2, 0, "第二章 台球",
                                  chapter_text, ch_len, NULL, &id2) == ESP_OK);
    size_t e1 = s2;
    assert(book_highlights_upsert(&list, 0, 0, (uint32_t)e1, 1733376000, "第一章 科学边界",
                                  chapter_text, ch_len, "全书最震撼的一句话。", &id1) == ESP_OK);
    assert(list.count == 2);
    assert(list.entries[0].id == id1 && list.entries[0].start_byte == 0);
    assert(list.entries[1].id == id2 && list.entries[1].start_byte == s2);

    // 2) 保存并核对内部二进制加载 + 可读 TXT 导出内容。
    assert(book_highlight_store_save(&list) == ESP_OK);
    assert(!strcmp(list.export_name, "三体.txt"));

    char txt_path[512];
    snprintf(txt_path, sizeof(txt_path), "%s/%s", HIGHLIGHT_EXPORT_ROOT, list.export_name);
    char *txt = read_all(txt_path);
    assert(txt && strstr(txt, "《三体》") && strstr(txt, "共 2 条划线"));
    assert(strstr(txt, "第一章 科学边界 · ") && strstr(txt, "给岁月以文明"));
    assert(strstr(txt, "注释：全书最震撼的一句话。"));
    assert(strstr(txt, "第二章 台球") && strstr(txt, "物理学从来就没有存在过"));
    free(txt);

    book_highlights_t reloaded;
    memset(&reloaded, 0, sizeof(reloaded));
    assert(book_highlight_store_load(book_a, 12345, &reloaded) == ESP_OK);
    assert(reloaded.count == 2 && !strcmp(reloaded.entries[0].note, "全书最震撼的一句话。"));
    assert(reloaded.entries[1].note == NULL);
    assert(book_highlight_store_load(book_a, 99999, &reloaded) == ESP_ERR_INVALID_SIZE);
    assert(!reloaded.entries[0].has_position && !reloaded.entries[1].has_position);

    // 升级仅改内部索引，1 条结构范围和 1 条旧范围共存；TXT 的用户内容不受影响。
    // Upgrade only the index; one structured and one legacy range coexist, without rewriting user TXT contents.
    FILE *user=fopen(txt_path,"ab"); assert(user);
    const char *keep="\n-- user additions --\n";
    assert(fputs(keep,user)>=0 && !fclose(user));
    reloaded.entries[0].has_position=true;
    reloaded.entries[0].start_position=(re_xpointer_t){.fragment=2,.path_len=1,.path={1},.offset=3,.text_off_hint=8};
    reloaded.entries[0].end_position=(re_xpointer_t){.fragment=3,.path_len=1,.path={2},.offset=4,.text_off_hint=77};
    assert(re_xpointer_pack_hybrid(&reloaded.entries[0].start_position,0));
    assert(book_highlight_store_save_positions(&reloaded)==ESP_ERR_INVALID_ARG);
    re_xpointer_t wrong_spine=reloaded.entries[0].end_position;
    assert(re_xpointer_pack_hybrid(&wrong_spine,0));
    reloaded.entries[0].end_position.fragment=2;
    assert(re_xpointer_pack_hybrid(&reloaded.entries[0].end_position,0));
    re_xpointer_t paired=reloaded.entries[0].end_position;
    reloaded.entries[0].end_position=wrong_spine;
    assert(book_highlight_store_save_positions(&reloaded)==ESP_ERR_INVALID_ARG);
    reloaded.entries[0].end_position=paired;
    assert(book_highlight_store_save_positions(&reloaded)==ESP_OK);
    txt=read_all(txt_path);assert(txt&&strstr(txt,keep));free(txt);
    book_highlights_t restored={0};
    assert(book_highlight_store_load(book_a,12345,&restored)==ESP_OK && restored.count==2);
    assert(restored.entries[0].has_position && restored.entries[0].start_byte==0 &&
           restored.entries[0].end_byte==e1 && restored.entries[0].end_position.text_off_hint==77 &&
           (restored.entries[0].start_position.flags & restored.entries[0].end_position.flags & RE_XP_KF8_SPINE) &&
           re_xpointer_same_origin(&restored.entries[0].start_position,&restored.entries[0].end_position) &&
           !restored.entries[1].has_position && !strcmp(restored.entries[0].quote,reloaded.entries[0].quote) &&
           !strcmp(restored.entries[0].note,reloaded.entries[0].note));
    book_highlights_free(&restored);
    reloaded.entries[0].end_position.fragment=1;
    assert(book_highlight_store_save_positions(&reloaded)==ESP_ERR_INVALID_ARG);
    reloaded.entries[0].end_position.fragment=0;
    assert(book_highlight_store_load(book_a,12345,&restored)==ESP_OK && restored.entries[0].has_position);
    book_highlights_free(&restored);


    // 3) 重叠划线自动合并，并保留两边的注释。
    assert(book_highlights_set_note(&reloaded, id2, "第二条注释") == ESP_OK);
    uint32_t merged_id = 0;
    assert(book_highlights_upsert(&reloaded, 0, 3, (uint32_t)(s2 + 9), 1733376100, "第一章",
                                  chapter_text, ch_len, "补充想法", &merged_id) == ESP_OK);
    assert(reloaded.count == 1 && !reloaded.entries[0].has_position);
    assert(reloaded.entries[0].start_byte == 0 && reloaded.entries[0].end_byte == ch_len);
    assert(strstr(reloaded.entries[0].note, "全书最震撼的一句话。") &&
           strstr(reloaded.entries[0].note, "第二条注释") &&
           strstr(reloaded.entries[0].note, "补充想法"));

    // 4) 重新划线（缩小范围）保留原注释。
    uint32_t shrunk_id = 0;
    assert(book_highlights_update_range(&reloaded, merged_id, 0, (uint32_t)e1,
                                        chapter_text, ch_len, &shrunk_id) == ESP_OK);
    assert(reloaded.count == 1 && reloaded.entries[0].end_byte == e1);
    assert(strstr(reloaded.entries[0].note, "全书最震撼的一句话。"));

    // 5) 500 字节 UTF-8 注释安全截断。
    char long_note[700];
    for (int i = 0; i < 200; ++i) memcpy(long_note + i * 3, "字", 3);
    long_note[600] = 0;
    assert(book_highlights_set_note(&reloaded, shrunk_id, long_note) == ESP_OK);
    assert(strlen(reloaded.entries[0].note) <= BOOK_HIGHLIGHT_NOTE_MAX);
    assert(strlen(reloaded.entries[0].note) % 3 == 0);
    assert(book_highlight_store_save(&reloaded) == ESP_OK);

    // 6) 同名不同书自动追加短后缀防止覆盖 TXT。
    book_highlights_t other;
    book_highlights_init(&other, book_b, 555, "三体");
    uint32_t other_id = 0;
    assert(book_highlights_upsert(&other, 0, 0, (uint32_t)e1, 0, "", chapter_text, ch_len, NULL, &other_id) == ESP_OK);
    assert(book_highlight_store_save(&other) == ESP_OK);
    assert(strcmp(other.export_name, "三体.txt") != 0 && strncmp(other.export_name, "三体-", 7) == 0);

    // 7) 跨目录移动同名书籍保持原 TXT；改名后 TXT 随书名更新并清理旧 TXT。
    assert(book_highlight_store_relocate(book_a, book_a_moved, 12345, "三体") == ESP_OK);
    book_highlights_t moved;
    memset(&moved, 0, sizeof(moved));
    assert(book_highlight_store_load(book_a_moved, 12345, &moved) == ESP_OK);
    assert(!strcmp(moved.export_name, "三体.txt"));
    assert(book_highlight_store_load(book_a, 12345, &moved) == ESP_ERR_NOT_FOUND);

    assert(book_highlight_store_relocate(book_a_moved, book_a_renamed, 12345, "三体第一部") == ESP_OK);
    struct stat st;
    assert(stat(txt_path, &st) != 0); // 旧 三体.txt 已清理
    char renamed_txt[512];
    snprintf(renamed_txt, sizeof(renamed_txt), "%s/三体第一部.txt", HIGHLIGHT_EXPORT_ROOT);
    assert(stat(renamed_txt, &st) == 0);

    // 8) 删书同步清理索引与 TXT；清空最后一条划线同样删除空 TXT。
    assert(book_highlight_store_remove(book_a_renamed) == ESP_OK);
    assert(stat(renamed_txt, &st) != 0);
    assert(book_highlight_store_load(book_a_renamed, 12345, &moved) == ESP_ERR_NOT_FOUND);

    char other_txt[512];
    snprintf(other_txt, sizeof(other_txt), "%s/%s", HIGHLIGHT_EXPORT_ROOT, other.export_name);
    assert(stat(other_txt, &st) == 0);
    assert(book_highlights_delete(&other, other_id));
    assert(book_highlight_store_save(&other) == ESP_OK);
    assert(stat(other_txt, &st) != 0);

    book_highlights_free(&list);
    book_highlights_free(&reloaded);
    book_highlights_free(&other);
    book_highlights_free(&moved);
    puts("PASS: highlight dual-track store, overlap merge, TXT export, collision suffix, relocate and delete");
    return 0;
}
'''

UI_TEST = r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui_reader_highlight.h"
#include "book_file_path.h"

int epd_rotated_display_width(void) { return 684; }
int epd_rotated_display_height(void) { return 1216; }
int epd_width(void) { return 684; }
EpdRect ui_rotate_rect_to_fb(EpdRect r) { return r; }
bool ui_rect_hit(EpdRect r, uint16_t x, uint16_t y) { return x>=r.x && x<r.x+r.width && y>=r.y && y<r.y+r.height; }
static unsigned rect_draws, pixel_draws, text_draws;
static int last_vc_px, last_fit_h;
void ui_fill_rect_fast(EpdRect r, uint8_t gray, uint8_t *fb) { (void)gray; (void)fb; assert(r.x>=0&&r.y>=0&&r.width>0&&r.height>0); ++rect_draws; }
void ui_fill_round_rect(uint8_t *fb, EpdRect r, int rad, uint8_t gray) { (void)fb;(void)r;(void)rad;(void)gray; ++rect_draws; }
void ui_draw_round_rect(uint8_t *fb, EpdRect r, int rad, uint8_t gray) { (void)fb;(void)r;(void)rad;(void)gray; }
void epd_draw_pixel(int x, int y, uint8_t color, uint8_t *fb) { (void)x;(void)y;(void)color;(void)fb; ++pixel_draws; }
void ui_clear_page(uint8_t *fb) { (void)fb; }
void ui_nav_status(uint8_t *fb) { (void)fb; }
void ui_draw_separator(uint8_t *fb, int y, int x, int w, uint8_t g) { (void)fb;(void)y;(void)x;(void)w;(void)g; }
void ui_keyboard_draw(uint8_t *fb, int top) { (void)fb; assert(top == UI_HL_EDITOR_KEYBOARD_TOP); }
static int utf8_chars(const char *s) {
    int n = 0;
    for (const unsigned char *p = (const unsigned char *)s; p && *p; ++p)
        if ((*p & 0xC0) != 0x80) ++n;
    return n;
}
int ui_text_fixed_width_px(int px, const char *s) { return utf8_chars(s) * ((px * 7 + 5) / 10); }
int ui_text_fit_px(int px, int w, int h, const char *s) {
    last_fit_h = h;
    while (px > 8 && (ui_text_fixed_width_px(px, s) > w || px > h)) --px;
    return px;
}
void ui_text_fixed(uint8_t *fb, int x, int y, int px, const char *s, enum EpdFontFlags a, bool inv) { (void)fb;(void)x;(void)y;(void)px;(void)s;(void)a;(void)inv; ++text_draws; }
void ui_text_fixed_vc(uint8_t *fb, int x, int y, int px, const char *s, enum EpdFontFlags a, bool inv) { (void)fb;(void)x;(void)y;(void)s;(void)a;(void)inv; last_vc_px = px; ++text_draws; }

int main(void) {
    uint8_t fb[16] = {0};
    // 1) 悬浮框正常居于选区上方，近顶边时自动翻转到下方，并保持放大后的清晰字号。
    ui_reader_highlight_menu_t menu;
    assert(ui_reader_highlight_menu_layout(&menu, UI_HL_MENU_SELECT, true, true, false,
                                           (EpdRect){120, 400, 200, 40}, 684, 1216, 48));
    assert(!menu.placed_below && menu.box.y + menu.box.height < 400 && menu.count == 2);
    assert(ui_reader_highlight_menu_hit(&menu, menu.buttons[0].x + 10, menu.buttons[0].y + 10) == UI_HL_ACTION_HIGHLIGHT);
    assert(ui_reader_highlight_menu_hit(&menu, menu.buttons[1].x + 10, menu.buttons[1].y + 10) == UI_HL_ACTION_DICTIONARY);
    assert(ui_reader_highlight_menu_hit(&menu, 10, 10) == UI_HL_ACTION_NONE);
    last_vc_px = 0; last_fit_h = 0;
    ui_reader_highlight_menu_draw(fb, &menu);
    assert(last_vc_px == 42 && last_fit_h >= 60);

    // 4 按钮已有划线场景按标签宽度分配槽宽，竖屏不越界且维持满字号。
    assert(ui_reader_highlight_menu_layout(&menu, UI_HL_MENU_EXISTING, true, true, true,
                                           (EpdRect){120, 400, 200, 40}, 684, 1216, 48));
    assert(menu.count == 4 && menu.box.x >= 12 && menu.box.x + menu.box.width <= 672);
    assert(menu.buttons[0].width > menu.buttons[2].width && menu.buttons[1].width > menu.buttons[3].width);
    last_vc_px = 0;
    ui_reader_highlight_menu_draw(fb, &menu);
    assert(last_vc_px == 42);

    // 近顶边自动翻转到下方，且超 32 字时仅保留「划线」。
    assert(ui_reader_highlight_menu_layout(&menu, UI_HL_MENU_SELECT, true, false, false,
                                           (EpdRect){120, 60, 200, 40}, 684, 1216, 48));
    assert(menu.placed_below && menu.box.y > 100 && menu.count == 1 && menu.actions[0] == UI_HL_ACTION_HIGHLIGHT);

    // 刚保存划线切换为「写注释」「删除」。
    assert(ui_reader_highlight_menu_layout(&menu, UI_HL_MENU_JUST_SAVED, true, false, false,
                                           (EpdRect){120, 400, 200, 40}, 684, 1216, 48));
    assert(menu.count == 2 && menu.actions[0] == UI_HL_ACTION_NOTE && menu.actions[1] == UI_HL_ACTION_DELETE);

    // 2) 已保存划线绘制（无论有无注释统一双线+点标，skip_id 生效）。
    book_highlights_t list;
    book_highlights_init(&list, "/sdcard/books/a.txt", 10, "A");
    const char *txt = "abcdef";
    uint32_t id1 = 0, id2 = 0;
    assert(book_highlights_upsert(&list, 0, 0, 3, 0, "", txt, 6, NULL, &id1) == ESP_OK);
    assert(book_highlights_upsert(&list, 0, 3, 6, 0, "", txt, 6, "note", &id2) == ESP_OK);
    book_layout_glyph_t g[6];
    for (int i = 0; i < 6; ++i) g[i] = (book_layout_glyph_t){(uint32_t)i, 1, (int16_t)(40 + i * 20), 200, 20, 32};
    rect_draws = 0;
    ui_reader_highlight_draw_saved(fb, &list, 0, 0, g, 6, false, false, false);
    assert(rect_draws == 6); // 两条划线均画双线 + 末端点标（各 3 个矩形）
    rect_draws = 0;
    ui_reader_highlight_draw_saved(fb, &list, 0, id2, g, 6, false, false, false);
    assert(rect_draws == 3); // 跳过 id2 后只画 id1（双线 + 点标）

    // 2b) 高亮模式：铺浅灰底色但不覆盖已有墨迹像素，也不画下划线矩形。
    static uint8_t band_fb[684 * 1216 / 2];
    memset(band_fb, 0xff, sizeof(band_fb));
    band_fb[225 * 342 + 20] = 0x00; // 墨迹像素 (x=41,y=225) 保持黑
    rect_draws = 0;
    ui_reader_highlight_draw_saved(band_fb, &list, 0, id2, g, 6, false, false, true);
    assert(rect_draws == 0);
    assert(band_fb[225 * 342 + 30] == 0xcc); // 两个像素均为浅灰底色 0xC
    assert(band_fb[225 * 342 + 20] == 0x00);
    assert(band_fb[100 * 342 + 30] == 0xff); // 行外保持白色

    // 3) 多行注释编辑绘制与轻点定位光标。
    char note_buf[BOOK_HIGHLIGHT_NOTE_MAX + 1] = "第一行测试\n第二行测试";
    ui_text_edit_t edit;
    ui_text_edit_init(&edit, note_buf, sizeof(note_buf));
    ui_reader_highlight_editor_draw(fb, "摘录原文示例", &edit, "");
    EpdRect field = ui_reader_highlight_editor_field_rect();
    assert(ui_reader_highlight_editor_tap_field(&edit, field.x + 18, field.y + 18));
    assert(edit.cursor == 0);
    assert(ui_reader_highlight_editor_tap_field(&edit, field.x + 18, field.y + 60));
    assert(edit.cursor == strlen("第一行测试\n"));

    // 4) highlights 导出路径识别：忽略大小写，不误伤普通书库目录。
    assert(book_file_path_is_highlight_export("/sdcard/highlights/三体.txt"));
    assert(book_file_path_is_highlight_export("/sdcard/Highlights/foo.txt"));
    assert(!book_file_path_is_highlight_export("/sdcard/books/highlights.txt"));
    assert(!book_file_path_is_highlight_export("/flash/books/demo.txt"));

    book_highlights_free(&list);
    puts("PASS: highlight floating menu layout/hit, saved underline styles and multi-line note editor");
    return 0;
}
'''

with tempfile.TemporaryDirectory(dir=ROOT / "build") as folder:
    work = Path(folder)
    sd = work / "sd"
    sd.mkdir()

    # 1. Storage test
    (work / "store_test.c").write_text(STORE_TEST)
    subprocess.run(
        [
            "cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
            "-fsanitize=address,undefined",
            f'-DHIGHLIGHT_INTERNAL_PARENT="{sd}/.readpico"',
            f'-DHIGHLIGHT_INTERNAL_ROOT="{sd}/.readpico/highlights"',
            f'-DHIGHLIGHT_EXPORT_ROOT="{sd}/highlights"',
            f'-DHIGHLIGHT_PATH_PREFIX="{sd}/"',
            "-I" + str(ROOT / "main/book"),
            "-I" + str(ROOT / "tools/book_source_host_stubs"),
            str(work / "store_test.c"),
            str(ROOT / "main/time/device_zone.c"), str(ROOT / "main/book/book_highlight_store.c"),
            str(ROOT / "main/reader_engine/re_xpointer_wire.c"),
            "-o", str(work / "store_test"),
        ],
        check=True,
    )
    subprocess.run([str(work / "store_test")], check=True)

    # 2. UI test
    (work / "ui_kit.h").write_text('''#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "epdiy.h"
#define UI_LOCK_WIDTH 684
#define UI_LOCK_HEIGHT 1216
#define UI_GRAY_WHITE 0xFF
#define UI_GRAY_BLACK 0x00
static inline bool ui_rect_hit(EpdRect r, int x, int y) { return x>=r.x && x<r.x+r.width && y>=r.y && y<r.y+r.height; }
void ui_fill_rect_fast(EpdRect, uint8_t, uint8_t *);
void ui_fill_round_rect(uint8_t *, EpdRect, int, uint8_t);
void ui_draw_round_rect(uint8_t *, EpdRect, int, uint8_t);
void epd_draw_pixel(int, int, uint8_t, uint8_t *);
void ui_clear_page(uint8_t *);
void ui_draw_separator(uint8_t *, int, int, int, uint8_t);
int ui_text_fit_px(int, int, int, const char *);
int ui_text_fixed_width_px(int, const char *);
void ui_text_fixed(uint8_t *, int, int, int, const char *, enum EpdFontFlags, bool);
void ui_text_fixed_vc(uint8_t *, int, int, int, const char *, enum EpdFontFlags, bool);
int epd_rotated_display_width(void);
int epd_rotated_display_height(void);
int epd_width(void);
EpdRect ui_rotate_rect_to_fb(EpdRect);
''')
    (work / "ui_nav.h").write_text("#pragma once\n#include <stdint.h>\nvoid ui_nav_status(uint8_t *);\n")
    (work / "ui_keyboard.h").write_text("#pragma once\n#include <stdint.h>\nvoid ui_keyboard_draw(uint8_t *, int);\n")
    (work / "ui_locale.h").write_text("#pragma once\nstatic inline const char *ui_tr(const char *s){return s;}\n")
    (work / "ui_test.c").write_text(UI_TEST)
    subprocess.run(
        [
            "cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
            "-fsanitize=address,undefined",
            "-I" + str(work),
            "-I" + str(ROOT / "main/ui"),
            "-I" + str(ROOT / "main/book"),
            "-I" + str(ROOT / "tools/ui_gesture_stubs"),
            "-I" + str(ROOT / "tools/book_source_host_stubs"),
            str(work / "ui_test.c"),
            str(ROOT / "main/ui/ui_reader_highlight.c"),
            str(ROOT / "main/ui/ui_text_edit.c"),
            str(ROOT / "main/time/device_zone.c"), str(ROOT / "main/book/book_highlight_store.c"),
            str(ROOT / "main/reader_engine/re_xpointer_wire.c"),
            "-o", str(work / "ui_test"),
        ],
        check=True,
    )
    subprocess.run([str(work / "ui_test")], check=True)
