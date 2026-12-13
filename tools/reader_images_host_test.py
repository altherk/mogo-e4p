#!/usr/bin/env python3
"""中文：实际阅读插图函数的缓存、失败回退及灰阶边界回归。
English: Regress actual reader image caching, failure recovery and grayscale bounds.
SPDX-FileCopyrightText: 2026 mindreset
SPDX-License-Identifier: Apache-2.0
"""
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from reader_font_reflow_test_code import FONT_REFLOW, layout_declaration

root = Path(__file__).resolve().parents[1]
source = (root / 'main/apps/app_book.c').read_text()
art_source = (root / 'main/book/reader_art.c').read_text()

def function(name, source=source):
    match = re.search(r'^(?:static )?[^\n]+\b' + name + r'\([^;{}]*\)\s*\{', source, re.M)
    assert match, name
    cleaned = re.sub(r'/\*.*?\*/|//[^\n]*', lambda m: ' ' * len(m[0]), source, flags=re.S)
    at, depth, quote, escaped = match.end(), 1, None, False
    while depth:
        c = cleaned[at]
        if quote:
            if escaped: escaped = False
            elif c == '\\': escaped = True
            elif c == quote: quote = None
        elif c in "\"'": quote = c
        elif c == '{': depth += 1
        elif c == '}': depth -= 1
        at += 1
    return source[match.start():at]

unit = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "html_text.h"
#include "reader_session.h"
#include "reader_art.h"
#include "reader_session_layout.h"
#include "reader_chapter.h"
#include "book_source.h"
static reader_session_t s_reader_session = {.position = {.chapter = 3}, .book = {.path = "test"}};
#define s_chapter s_reader_session.position.chapter
#define s_page s_reader_session.position.page
esp_err_t book_open(const char *path){(void)path;return ESP_OK;}
void book_close(void){}
static void reader_bind_chapter(void);
typedef struct {int leaf;int64_t now_ms;} app_ctx_t;
typedef enum {APP_REDRAW_PAGE,APP_REDRAW_FULL} app_redraw_t;
#include "display_orientation.h"
static struct {display_orientation_t locked;} s_orientation;
static char s_reader_notice[96];
static int64_t s_reader_notice_until;
enum {READER_PANEL_NONE, READER_PANEL_MORE};
static int s_reader_panel,s_turns,full_requests;
static bool display_refresh_night_text_available(void){return true;}
static void display_request_full_refresh(void){++full_requests;}
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
#define UI_PX_CAPTION 20
#define EPD_DRAW_ALIGN_CENTER 0
// load_chapter_at 按题头带高算预留；测试只关心图片路径，取值与固件一致即可。
// load_chapter_at reserves the heading band height; the test only exercises image paths, so the
// value just has to match the firmware.
#define TAG "test"
static void test_log(const char *tag,const char *format,...){(void)tag;(void)format;}
#define ESP_LOGW(...) test_log(__VA_ARGS__)
#define ESP_LOGI(...) test_log(__VA_ARGS__)
#define ESP_FAIL -1
enum {READING,SHELF};
static reader_art_bitmap_t *s_page_images;
static int s_page_image_count;
static size_t s_page_images_for=SIZE_MAX;
static uint32_t s_page_images_generation;
static size_t s_image_count;
static char **s_images;
static bool hidden,locked,s_night_enabled;
#define night s_night_enabled

static int alloc_fail_after=-1,read_failure=-1,decode_failure=-1;
static unsigned reads,decodes,pixels,notices,invalidations,enhancements;
static bool marked_comic;
bool book_is_epub_comic(void){return marked_comic;}
static void image_enhance_comic(uint8_t *gray,unsigned w,unsigned h,bool reduced){
 assert(gray && w==20 && h==6 && reduced);++enhancements;
}
static int reading_image;
static EpdRect body={40,20,100,200};
// 插图可用区域：默认等于正文栏，通栏用例把它换成更宽的一条带。
// Illustration region: the body column by default; the full-bleed case widens the band.
static EpdRect image_band={40,20,100,200};
static EpdRect reader_area_rect={40,20,100,200};
enum { MARGIN_LEFT, MARGIN_RIGHT, MARGIN_TOP, MARGIN_BOTTOM, MARGIN_COUNT };
static int s_margin[MARGIN_COUNT];
static int pixel_min_x=1<<30,pixel_max_x=-1,pixel_min_y=1<<30,pixel_max_y=-1;
static struct {int image,y,width,height;} slots[40];
static int slot_count;
static int whole_image=-1;
static const char *native_art_path;
static const char *book_layout_native_image_path(size_t page,unsigned slot){return page==s_page&&!slot?native_art_path:NULL;}
typedef struct {size_t chapter;char **images;size_t count;} reader_dims_ctx_t;
static reader_dims_ctx_t s_reader_dims_ctx;
static bool (*dims_fn)(void*,int,int*,int*);
static void *dims_ctx;
static size_t measured_chapter;
static uint32_t generation=1;
static bool app_settings_reader_hide_images(void){return hidden;}
// 阅读背景只改变插图与正文栏的对齐方式，测试直接改这个路径来模拟。
// A reading background only changes how the illustration aligns with the body column, so the
// test flips this path to simulate it.
static const char *background_path="";
#define MOGO_READER_NIGHT_27 1
static const char *app_settings_book_background_path(void){return background_path;}
static EpdRect body_rect(void){return body;}
static EpdRect reader_area(void){return reader_area_rect;}
static EpdRect book_layout_image_rect(void){return image_band;}
static size_t free_block=4u*1024u*1024u;
static size_t heap_caps_get_largest_free_block(int caps){(void)caps;return free_block;}
static size_t heap_caps_get_free_size(int caps){(void)caps;return free_block;}
static unsigned uxTaskGetStackHighWaterMark(void *task){(void)task;return 4096;}
// 竖排题头：本套用例只覆盖排版侧，几何一律留零。
// Vertical heading: this suite only covers the layout side, so the geometry stays zero.
static unsigned reader_view_heading_width(const char *title,const char *label,EpdRect area){
 (void)title;(void)label;(void)area;return 0;
}
static bool app_settings_book_vertical(void){return false;}
static uint32_t book_layout_generation(void){return generation;}
static int book_layout_page_image_count(size_t page){return page==s_page?slot_count:0;}
static int book_layout_page_image(size_t page){return page==s_page?whole_image:-1;}
void book_layout_set_image_dims(bool (*fn)(void*,int,int*,int*),void *ctx){dims_fn=fn;dims_ctx=ctx;}
void book_layout_free(void) { ++generation; }
static bool book_layout_page_image_at(size_t page,int i,int *image,int *y,int *w,int *h){
 if(page!=s_page||i<0||i>=slot_count)return false;
 if(image)*image=slots[i].image;
 if(y)*y=slots[i].y;
 if(w)*w=slots[i].width;
 if(h)*h=slots[i].height;
 return true;
}
static bool fail_alloc(void){if(!alloc_fail_after)return true;if(alloc_fail_after>0)--alloc_fail_after;return false;}
static void *heap_caps_malloc(size_t n,int c){
 (void)c;

 if(n>free_block)return NULL;
 return fail_alloc()?NULL:malloc(n);
}
static void *heap_caps_calloc(size_t n,size_t size,int c){(void)c;return fail_alloc()?NULL:calloc(n,size);}
static void invalidate_prep(void){++invalidations;}
static void copy_text(char *out,size_t size,const char *in){snprintf(out,size,"%s",in);}
static int ui_text_effective_px(int px){return px;}
static int ui_text_fixed_width_px(int px,const char *text){(void)px;return (int)strlen(text)*2;}
static const char *esp_err_to_name(int err){(void)err;return "error";}
static void vTaskDelay(unsigned ticks){(void)ticks;}
esp_err_t book_chapter_image(size_t chapter,const char *path,uint8_t **out,size_t *size,bool *png){
 assert(path);if(locked)measured_chapter=chapter;else assert(chapter==s_chapter);++reads;reading_image=atoi(path);
 if(reading_image==read_failure)return ESP_FAIL;
 *out=malloc(1);assert(*out);*size=1;*png=false;return ESP_OK;
}

static bool book_image_dimensions(const uint8_t *data,size_t len,bool png,unsigned *w,unsigned *h){
 (void)png;assert(data&&len==1);*w=60;*h=20;return true;
}
static bool book_image_grayscale(const uint8_t *data,size_t len,bool png,unsigned w,unsigned h,uint8_t *gray){
 (void)png;assert(data&&len==1&&w&&h&&gray);++decodes;
 if(reading_image==decode_failure)return false;
 memset(gray,128,(size_t)w*h);return true;
}
static unsigned comic_decodes,header_reads;
static bool image_comic_grayscale(const uint8_t *data,size_t len,bool png,unsigned w,unsigned h,uint8_t *gray){
 ++comic_decodes;return book_image_grayscale(data,len,png,w,h,gray);
}
esp_err_t book_chapter_image_dimensions(size_t chapter,const char *src,unsigned *w,unsigned *h){
 assert(src);++header_reads;measured_chapter=chapter;*w=60;*h=20;return ESP_OK;
}
static int gray_probe=-1;
static uint8_t ui_image_dither_gray(uint8_t g,int x,int y){(void)x;(void)y;assert(g==(gray_probe<0?128:gray_probe++));return 128;}
static void epd_draw_pixel(int x,int y,uint8_t gray,uint8_t *fb){
 (void)fb;
 assert(x>=image_band.x&&x<image_band.x+image_band.width&&gray==128);++pixels;
 assert(y>=reader_area_rect.y&&y<reader_area_rect.y+reader_area_rect.height);
 if(x<pixel_min_x)pixel_min_x=x;
 if(x>pixel_max_x)pixel_max_x=x;
 if(y<pixel_min_y)pixel_min_y=y;
 if(y>pixel_max_y)pixel_max_y=y;
}
static unsigned packed_blits;
static void ui_blit_gray_bitmap(uint8_t *fb,EpdRect rect,const uint8_t *gray){
 assert(fb && gray && rect.width==20 && rect.height==6);
 for(int i=0;i<rect.width*rect.height;++i)assert(gray[i]==128);
 ++packed_blits;
}
static void ui_text_vc(uint8_t *fb,int x,int y,int px,const char *text,int align,bool inv){
 (void)fb;(void)align;assert(!inv);assert(x>=body.x&&x<=body.x+body.width&&y-px/2>=body.y&&y+px/2<=body.y+body.height&&text);++notices;
}
static void dictionary_cancel(void){}
static char *s_text;
static html_run_t *s_runs;
static size_t s_run_count;
void book_layout_set_runs(const html_run_t *runs,size_t count){(void)runs;(void)count;}
void book_layout_set_links(const html_link_t *links,size_t count){(void)links;(void)count;}
static size_t s_text_len,s_selected_toc=2,s_jump_offset,s_jump_page;
static int s_px=10,s_view=READING;
static char s_message[128],s_chapter_heading_title[128],s_chapter_heading_label[32];
FONT_LAYOUT_DECLARATIONS
static reader_font_layout_t s_font_layout;
static int load_error,reflow_failures,reflows;
static void lock_draw(void){assert(!locked);locked=true;}
static void unlock_draw(void){assert(locked);locked=false;}
book_kind_t book_kind(void){return BOOK_KIND_EPUB;}
static const char *ttf_font_path(void){return "font";}
static uint64_t ttf_font_layout_key(void){return 1;}
esp_err_t book_chapter_title(size_t chapter,char *out,size_t cap){snprintf(out,cap,"chapter%zu",chapter);return ESP_OK;}
void html_text_free(html_text_t *text){
 free(text->utf8);free(text->slice_blocks);free(text->runs);for(size_t i=0;i<text->image_count;++i)free(text->images[i]);free(text->images);memset(text,0,sizeof(*text));
}
esp_err_t book_chapter_load_flow_target(size_t chapter,const char *anchor,size_t source,size_t *off,html_text_t *out){
 (void)chapter;(void)anchor;(void)source;assert(!locked);if(load_error)return ESP_FAIL;*off=4;
 out->utf8=strdup("new\nIMG");out->len=7;out->slice_blocks=calloc(2,sizeof(html_slice_block_t));out->count=2;
 out->slice_blocks[0]=(html_slice_block_t){0,3};out->slice_blocks[1]=(html_slice_block_t){4,7|HTML_SLICE_IMAGE};
 out->images=calloc(1,sizeof(char*));out->images[0]=strdup("0");out->image_count=1;return ESP_OK;
}
bool book_layout_build_doc(const struct re_doc *doc, uint16_t fragment, const html_text_t *chapter, EpdRect r, int px) {
 assert(!doc && fragment==0 && chapter);(void)r;(void)px;assert(locked);++reflows;++generation;
 if(dims_fn){int w=0,h=0;assert(dims_fn(dims_ctx,0,&w,&h)&&w==60&&h==20);}
 if(reflow_failures){--reflow_failures;return false;}return true;
}
size_t book_layout_page_count(void){return 2;}
size_t book_layout_page_for_offset(size_t off){return off>=4?1:0;}
static bool images_visible=true,book_styles=true;
static void book_layout_set_images_visible(bool visible){assert(locked);images_visible=visible;}
static bool book_layout_images_visible(void){return images_visible;}
static bool book_layout_book_styles(void){return book_styles;}
static size_t reader_page_offset(size_t page){return page ? 5 : 0;}
static bool reader_reflow_build(size_t offset,size_t *page){
 assert(locked);++reflows;++generation;
 if(reflow_failures){--reflow_failures;return false;}
 if(page)*page=book_layout_page_for_offset(offset);
 return true;
}
static unsigned skips,excerpt_repositions;
static bool fail_page_prepare;
static bool reader_prepare_page(size_t page){assert(!locked&&page==s_page);return !fail_page_prepare;}
static bool suppress_antialias,monochrome_guides;
static void app_font_suppress_reading_antialias(bool suppress){assert(locked);suppress_antialias=suppress;}
static void book_layout_set_reading_line_monochrome(bool enabled){assert(locked);monochrome_guides=enabled;}

static int skip_hidden_image_pages(app_ctx_t *ctx,int dir){(void)ctx;assert(dir==1&&!images_visible&&!locked);++skips;return 0;}
static void reader_excerpt_reposition(void){++excerpt_repositions;}
static bool s_reader_chrome_fp_valid,s_reader_footer_pending,s_reader_image_refresh_pending;
static bool s_reader_footer_strong,s_water_turn_pending,s_reader_turn_pending,s_night_turn_pending,s_night_manual_clean_pending;
static void release_page_images(void);
static void free_book(void){

 release_page_images();reader_session_close(&s_reader_session);reader_bind_chapter();
 book_layout_set_image_dims(NULL,NULL);s_reader_dims_ctx=(reader_dims_ctx_t){0};
}
'''
undo_start = source.index('typedef struct {\n    reader_dims_ctx_t dims;')
undo_end = source.index('} chapter_layout_undo_t;', undo_start) + len('} chapter_layout_undo_t;')
unit += '\n' + source[undo_start:undo_end] + '\n'
unit += '#include "book_policy.h"\n'
unit += '#include "reader_controller.h"\n'
unit = unit.replace("FONT_LAYOUT_DECLARATIONS", layout_declaration())
unit += "\n" + function("reader_font_layout_capture", FONT_REFLOW.read_text())
unit += '\n' + function('illustration_bounds', (root / 'main/apps/reader_view.c').read_text())
unit += '\n' + function('reader_view_illustration', (root / 'main/apps/reader_view.c').read_text())
for name in ('reader_image_slots', 'reader_art_slot', 'reader_art_matches', 'reader_art_bitmap',
             'alloc_page_bitmap', 'reader_art_release', 'reader_art_prepare'):
    unit += '\n' + function(name, art_source)
for name in ('reader_night_active', 'reader_night_portrait', 'reader_night_switch_visible', 'reader_images_hidden', 'reader_background_path', 'reader_image_dims', 'release_page_images', 'prepare_inline_image', 'reader_bind_chapter', 'chapter_begin_layout', 'chapter_restore_images', 'chapter_begin_flat', 'chapter_end_flat', 'reader_load_chapter', 'load_chapter_at_impl', 'load_chapter_at', 'reader_night_set', 'reader_night_toggle'):
    body = function(name)
    if name == 'reader_night_set':
        # 编译物化守卫，不为其余宿主替身打开 ESP 分支。/ Compile the landing guard without enabling ESP branches in other host fakes.
        assert body.count('#ifdef ESP_PLATFORM') == body.count('#endif') == 1
        body = body.replace('#ifdef ESP_PLATFORM', '').replace('#endif', '')
    unit += '\n' + body
unit += r'''
static bool native_paint,cached_slot;
static unsigned native_cache_reads;
#include "reader_engine/re_img_cache.h"
static bool book_layout_native_images(size_t page){assert(page==s_page||page==s_page+1);return native_paint;}
static bool reader_art_cached(size_t chapter,size_t page,unsigned slot,re_img_view_t *out){
 (void)out;assert(chapter==s_chapter&&page==s_page&&slot<(unsigned)slot_count);
 ++native_cache_reads;return cached_slot&&slot==0;
}
static EpdRect native_box;
static bool book_layout_native_image_bounds(size_t page,unsigned slot,EpdRect *r){
 assert(page==s_page&&!slot);*r=native_box;return true;
}
#define ESP_PLATFORM 1
'''
unit += '\n' + function('reader_view_art_regions', (root / 'main/apps/reader_view.c').read_text())
unit += '\n' + function('reader_art_native_pixels', art_source)
unit += '\n' + function('reader_view_images', (root / 'main/apps/reader_view.c').read_text()) + '\n#undef ESP_PLATFORM\n'
unit += r'''
static void draw_reader_images(uint8_t *fb,size_t page,EpdRect body){
    reader_view_images(fb,page,body,s_page,s_chapter,reader_area().y+s_margin[MARGIN_TOP],
                       reader_images_hidden(),app_settings_book_background_path()[0]!=0);
}
static void setup_images(int count){
 release_page_images();for(size_t i=0;i<s_image_count;++i)free(s_images[i]);free(s_images);
 s_images=calloc((size_t)count,sizeof(char*));s_image_count=(size_t)count;slot_count=count;
 for(int i=0;i<count;++i){char path[16];snprintf(path,sizeof(path),"%d",i);s_images[i]=strdup(path);slots[i].image=i;slots[i].y=i*12;slots[i].width=20;slots[i].height=10;}
 ++generation;alloc_fail_after=-1;hidden=false;read_failure=decode_failure=-1;reads=decodes=pixels=notices=0;whole_image=-1;
}
int main(void){
 assert(reader_session_open(&s_reader_session,"image.epub")==ESP_OK);
 uint8_t fb=0;
 uint8_t levels[256];for(size_t i=0;i<sizeof(levels);++i)levels[i]=(uint8_t)i;
 const EpdRect old_band=image_band;image_band.width=256;gray_probe=0;
 reader_view_illustration(&fb,(EpdRect){image_band.x,reader_area_rect.y,256,1},(EpdRect){0},0,false,levels,256,1,false);
 assert(gray_probe==256&&pixels==256);gray_probe=-1;image_band=old_band;
 // 实画边界、阈值与缓存代次。/ Painted bounds, threshold and bitmap generation.
 setup_images(1);prepare_inline_image();assert(s_page_images && s_page_images[0].gray);
 EpdRect art[2],band={40,10,100,200};slots[0].height=60;
 s_page_images[0].width=50;s_page_images[0].height=59;
 assert(!reader_view_art_regions(s_page,band,12,false,3000,art,2));
 s_page_images[0].height=60;
 assert(reader_view_art_regions(s_page,band,12,false,3000,art,2)==1 && art[0].x==65 && art[0].y==12);
 assert(reader_view_art_regions(s_page,band,12,true,3000,art,2)==1 && art[0].y==20);
 native_paint=true;native_box=(EpdRect){38,5,60,70};
 assert(reader_view_art_regions(s_page,band,12,false,3000,art,2)==1 && art[0].x==40 && art[0].y==10 && art[0].width==58 && art[0].height==65);
 native_box.y=200;assert(!reader_view_art_regions(s_page,band,12,false,3000,art,2));native_paint=false;
 s_page_images[0].comic=true;assert(!reader_view_art_regions(s_page,band,12,false,3000,art,2));s_page_images[0].comic=false;
 ++generation;assert(!reader_view_art_regions(s_page,band,12,false,3000,art,2));
 setup_images(1);decode_failure=0;prepare_inline_image();assert(!reader_view_art_regions(s_page,band,12,false,3000,art,2));
 // Text-to-text within one layout keeps prefetch; image pages and reflows still invalidate it.
 setup_images(0);prepare_inline_image();unsigned prior_invalidations=invalidations;
 ++s_page;prepare_inline_image();assert(invalidations==prior_invalidations);
 ++generation;prepare_inline_image();assert(invalidations==prior_invalidations+1);
 // 只增强已标记漫画的独图页，缓存命中不能重复加深。
 // Enhance only a marked single-image page and never repeat on a cache hit.
 setup_images(1);whole_image=0;prepare_inline_image();assert(!enhancements);
 marked_comic=true;setup_images(1);prepare_inline_image();assert(!enhancements);
 whole_image=0;++generation;prepare_inline_image();prepare_inline_image();assert(enhancements==1 && comic_decodes==1 && s_page_images[0].comic);
 reader_dims_ctx_t comic_dims={s_chapter,s_images,s_image_count};
 draw_reader_images(&fb,s_page,body);assert(packed_blits==1);
 unsigned before=reads;int cw=0,ch=0;
 assert(reader_image_dims(&comic_dims,0,&cw,&ch)&&cw==60&&ch==20&&header_reads==1&&reads==before);
 marked_comic=false;
 // 非漫画排版同样优先探测图片文件头，不整图解压。
 // Non-comic layout also probes image headers first without full image extraction.
 cw=ch=0;
 assert(reader_image_dims(&comic_dims,0,&cw,&ch)&&cw==60&&ch==20&&header_reads==2&&reads==before);
 // 原生漫画没有旧图片表，绘制仍走漫画增强与整页灰阶而非 4bpp/LRU。
 // A native comic has no flat image table but still uses comic enhancement and full-page grayscale, not 4bpp or the LRU.
 marked_comic=true;setup_images(0);slot_count=1;slots[0].image=-1;slots[0].y=0;slots[0].width=20;slots[0].height=10;
 native_art_path="6.png";
 prepare_inline_image();prepare_inline_image();
 assert(reads==1&&reading_image==6&&enhancements==2&&comic_decodes==2&&s_page_images[0].comic);
 uint16_t native_w=0,native_h=0;
 assert(!reader_art_native_pixels(s_chapter,s_page,0,&native_w,&native_h)&&!native_cache_reads);
 draw_reader_images(&fb,s_page,body);assert(packed_blits==2&&!native_cache_reads);
 native_art_path=NULL;marked_comic=false;
 setup_images(12);prepare_inline_image();assert(reads==12&&decodes==12&&s_page_image_count==12);
 draw_reader_images(&fb,s_page,body);assert(pixels==12*20*6&&!notices);

 // 进入夜间后，即使旧位图仍在也不绘制；清理不读取新图。/ Night never draws stale images and cleanup reads nothing.
 night=true;const unsigned old_blits=packed_blits;
 draw_reader_images(&fb,s_page,body);assert(pixels==12*20*6&&packed_blits==old_blits&&!notices);
 prepare_inline_image();assert(!s_page_images&&!s_page_image_count&&reads==12&&!hidden);
 night=false;reads=0;
 prepare_inline_image();assert(reads==12);
 unsigned old_pixels=pixels;draw_reader_images(&fb,s_page+1,body);assert(pixels==old_pixels);
 ++generation;draw_reader_images(&fb,s_page,body);assert(pixels==old_pixels);
 prepare_inline_image();assert(reads==24);draw_reader_images(&fb,s_page,body);assert(pixels==24*20*6);
 hidden=true;prepare_inline_image();assert(!s_page_images&&!s_page_image_count);draw_reader_images(&fb,s_page,body);assert(pixels==24*20*6);
 hidden=false;prepare_inline_image();assert(reads==36&&s_page_image_count==12);
 // 未知尺寸槽仍解码，保持原始比例和灰阶；失败提示留在自己的位置。
 // Unknown-size slots still decode proportionally in grayscale; failures stay in their own slots.
 setup_images(1);slots[0].width=100;slots[0].height=200;
 prepare_inline_image();assert(s_page_images[0].width==60&&s_page_images[0].height==20);
 draw_reader_images(&fb,s_page,body);assert(pixels==1200);
 // PR9 整页回退没有混排记录，调用侧仍须显示图片。/ PR9's full-page fallback has no inline record but must still draw.
 setup_images(1);slot_count=0;whole_image=0;prepare_inline_image();
 assert(s_page_image_count==1&&s_page_images[0].gray&&reads==1);
 draw_reader_images(&fb,s_page,body);assert(pixels==1200);
 setup_images(3);for(int i=0;i<3;++i){slots[i].width=100;slots[i].height=40;slots[i].y=i*50;}
 read_failure=0;decode_failure=1;prepare_inline_image();draw_reader_images(&fb,s_page,body);
 assert(reads==3&&decodes==2&&notices==2&&pixels==60*20);
 // 原生路径只用外框补真正缺失的槽；位图或缓存已有像素时不重复绘制。
 // Native body paint owns present pixels; the compositor only labels genuinely missing slots.
 native_paint=true;cached_slot=true;pixels=notices=0;
 draw_reader_images(&fb,s_page,body);
 assert(reads==3&&decodes==2&&!pixels&&notices==1&&native_cache_reads==2);
 draw_reader_images(&fb,s_page+1,body);
 assert(native_cache_reads==2);
 native_paint=cached_slot=false;
 // 数组及位图分配失败都安全释放，下一次布局代次可恢复。
 // Array and bitmap allocation failures release safely and recover on a new layout generation.
 setup_images(1);slots[0].width=100;slots[0].height=200;
 alloc_fail_after=0;prepare_inline_image();assert(!s_page_images&&!reads);draw_reader_images(&fb,s_page,body);assert(notices==1);
 alloc_fail_after=-1;++generation;prepare_inline_image();assert(s_page_images[0].gray);
 setup_images(1);slots[0].width=100;slots[0].height=200;
 alloc_fail_after=1;prepare_inline_image();assert(s_page_images&&!s_page_images[0].gray);draw_reader_images(&fb,s_page,body);assert(notices==1);
 night=true;draw_reader_images(&fb,s_page,body);

 assert(notices==1);
 night=false;
 alloc_fail_after=-1;++generation;prepare_inline_image();assert(s_page_images[0].gray);
 // 新章节加载/重排失败保留原章、图名、页码、目录选择及题头。
 // Failed chapter load/layout preserves the old chapter, images, page, selection and header.
 s_text=strdup("old\nIMG");s_text_len=7;html_slice_block_t *blocks=calloc(2,sizeof(*blocks));assert(blocks);
 blocks[0]=(html_slice_block_t){0,3};blocks[1]=(html_slice_block_t){4,7|HTML_SLICE_IMAGE};
 s_chapter=3;s_page=1;s_selected_toc=2;
 html_text_t initial={.utf8=s_text,.len=s_text_len,.slice_blocks=blocks,.count=2,.runs=s_runs,.run_count=s_run_count,.images=s_images,.image_count=s_image_count};
 reader_session_adopt_chapter(&s_reader_session,&initial);reader_bind_chapter();
 strcpy(s_chapter_heading_title,"old title");char *old_text=s_text;char **old_images=s_images;app_ctx_t ctx={0};
 s_reader_dims_ctx=(reader_dims_ctx_t){s_chapter,s_images,s_image_count};book_layout_set_image_dims(reader_image_dims,&s_reader_dims_ctx);
 load_error=1;assert(!load_chapter_at(&ctx,4,0,false,NULL,SIZE_MAX));
 assert(s_text==old_text&&s_images==old_images&&s_chapter==3&&s_page==1&&s_selected_toc==2&&!locked);
 load_error=0;reflow_failures=1;assert(!load_chapter_at(&ctx,4,0,false,NULL,SIZE_MAX));
 assert(reflows==2&&s_text==old_text&&s_images==old_images&&s_chapter==3&&s_page==1&&s_selected_toc==2&&!locked);
 assert(!strcmp(s_chapter_heading_title,"old title"));
 assert(measured_chapter==3&&s_reader_dims_ctx.images==old_images);
 assert(load_chapter_at(&ctx,4,0,false,NULL,SIZE_MAX));
 assert(s_chapter==4&&!strcmp(s_text,"new\nIMG")&&s_page==0&&s_selected_toc==SIZE_MAX&&!locked);
 assert(measured_chapter==4&&s_reader_dims_ctx.images==s_images&&!strcmp(s_chapter_heading_title,"chapter4"));
 // 同章目录锚点和源偏移保留目录选择；末页加载仍落在最后一页。
 // Same-chapter anchors/source offsets retain TOC selection; last-page loads still select the last page.
 s_selected_toc=42;
 assert(load_chapter_at(&ctx,4,0,false,"inside",SIZE_MAX));
 assert(s_page==1&&s_jump_offset==4&&s_jump_page==1&&s_selected_toc==42);
 assert(load_chapter_at(&ctx,4,0,false,NULL,128));
 assert(s_page==1&&s_jump_offset==4&&s_selected_toc==42);
 assert(load_chapter_at(&ctx,4,0,true,NULL,SIZE_MAX));
 assert(s_page==1&&s_jump_offset==SIZE_MAX&&s_selected_toc==SIZE_MAX);
 // 试排失去页表也保留现有章节，供调用方恢复旧设置。/ A trial keeps the active chapter for the caller to restore.
 old_text=s_text;old_images=s_images;
 reflow_failures=2;assert(!load_chapter_at_impl(&ctx,4,0,false,NULL,SIZE_MAX,true));
 assert(s_text==old_text&&s_images==old_images&&s_chapter==4&&s_page==1&&s_view!=SHELF&&!locked);
 reflow_failures=2;assert(!load_chapter_at(&ctx,5,0,false,NULL,SIZE_MAX));assert(!s_text&&s_view==SHELF&&!locked);
 assert(!dims_fn&&!s_reader_dims_ctx.images);
 free_book();release_page_images();
 // 通栏位图放不进最大空闲块时按块大小缩一档，而不是丢掉整页插图。
 // A full-bleed bitmap that does not fit the largest free block steps down instead of dropping.
 setup_images(1);slots[0].width=100;slots[0].height=200;
 free_block=600;prepare_inline_image();
 assert(s_page_images[0].gray&&s_page_images[0].width==39&&s_page_images[0].height==12);
 pixel_min_x=1<<30;pixel_max_x=-1;
 draw_reader_images(&fb,s_page,body);assert(pixels==468&&pixel_min_x==70&&pixel_max_x==108);
 free_block=4u*1024u*1024u;release_page_images();
 // 页首插图贴到阅读区顶端，正文上方的呼吸空间只留给正文。
 // A page-start illustration sits at the top of the reading area; the inset above body text
 // stays with the text.
 setup_images(1);slots[0].width=100;slots[0].height=100;slots[0].y=0;
 reader_area_rect=(EpdRect){40,0,100,200};
 prepare_inline_image();assert(s_page_images[0].width==60&&s_page_images[0].height==20);
 pixel_min_y=1<<30;pixel_max_y=-1;
 draw_reader_images(&fb,s_page,body);assert(pixel_min_y==0&&pixel_max_y==19);
 // 用户设置的上边距要作用到页首插图，固定呼吸空间仍留给正文。
 // A user-set top margin applies to a page-start illustration; the fixed inset stays with text.
 s_margin[MARGIN_TOP]=24;
 pixel_min_y=1<<30;pixel_max_y=-1;
 draw_reader_images(&fb,s_page,body);assert(pixel_min_y==24&&pixel_max_y==43);
 s_margin[MARGIN_TOP]=0;
 // 有阅读背景时插图跟正文栏走：页首图不再借用正文上方那道固定留白，否则会压到背景内框。
 // With a reading background the illustration follows the body column, so a page-start image
 // no longer borrows the fixed inset above the body and cannot cross the background's frame.
 background_path="/sdcard/pictures/a.jpg";
 slots[0].height=20;++generation;prepare_inline_image();
 pixel_min_y=1<<30;pixel_max_y=-1;
 draw_reader_images(&fb,s_page,body);assert(pixel_min_y==body.y&&pixel_max_y==body.y+19);
 background_path="";
 reader_area_rect=body;release_page_images();
 // 通栏：插图在整屏宽的一条带里居中，正文栏的左右边距不再限制它。
 // Full bleed: the illustration centers in the panel-wide band and the body margins no longer
 // bound it.
 setup_images(1);slots[0].width=60;slots[0].height=20;
 image_band=(EpdRect){0,body.y,200,body.height};
 pixel_min_x=1<<30;pixel_max_x=-1;
 prepare_inline_image();assert(s_page_images[0].width==60&&s_page_images[0].height==20);
 draw_reader_images(&fb,s_page,body);
 assert(pixels==1200&&pixel_min_x==70&&pixel_max_x==129);
 image_band=body;
 release_page_images();
// 校验夜间切换的排版、锚点和失败回滚。
// Check reflow, anchors and rollback when switching night mode.
 assert(reader_session_open(&s_reader_session,"regular.epub")==ESP_OK);
 strcpy(s_reader_session.book.path,"regular.epub");
 setup_images(1);marked_comic=false;s_page=1;
 html_text_t mode_chapter={.utf8=strdup("plain"),.len=5,.images=s_images,.image_count=s_image_count};
 reader_session_adopt_chapter(&s_reader_session,&mode_chapter);reader_bind_chapter();
 prepare_inline_image();assert(reads==1&&s_page_images);
 const int layout_before=reflows;
 app_ctx_t ctx_mode={.now_ms=10};
 s_orientation.locked=DISPLAY_ORIENTATION_RIGHT;
 assert(!reader_night_switch_visible()&&!reader_night_set(&ctx_mode,true)&&!night&&reflows==layout_before);
 s_orientation.locked=DISPLAY_ORIENTATION_INVERTED;
 assert(reader_night_switch_visible());
 background_path="/sdcard/day-background.png";
 assert(reader_night_set(&ctx_mode,true)&&night&&!hidden&&!images_visible&&suppress_antialias&&monochrome_guides);
 assert(!reader_background_path()[0]&&background_path[0]);
 assert(!s_page_images&&reads==1&&s_page==1&&s_jump_offset==5&&skips==1&&excerpt_repositions==1);
 reflow_failures=1;
 s_orientation.locked=DISPLAY_ORIENTATION_RIGHT;
 assert(reader_night_switch_visible()&&!reader_background_path()[0]);
 s_reader_panel=READER_PANEL_MORE;s_turns=3;
 assert(reader_night_toggle(&ctx_mode)==APP_REDRAW_PAGE&&night&&!images_visible&&!s_page_images&&reads==1&&s_page==1);
 assert(s_reader_panel==READER_PANEL_MORE&&s_turns==3&&full_requests==0);
 assert(!strcmp(s_reader_notice,"排版失败，请重试")&&s_reader_notice_until==1810);
 assert(suppress_antialias&&monochrome_guides&&!reader_background_path()[0]);
 assert(reader_night_toggle(&ctx_mode)==APP_REDRAW_FULL&&!night&&!hidden&&images_visible&&s_page_images&&reads==2);
 assert(s_reader_panel==READER_PANEL_NONE&&s_turns==0&&full_requests==1);
 assert(!reader_night_switch_visible());
 s_orientation.locked=DISPLAY_ORIENTATION_PORTRAIT;
 assert(!suppress_antialias&&!monochrome_guides&&!strcmp(reader_background_path(),background_path));
 assert(reflows==layout_before+4&&excerpt_repositions==3);
 hidden=true;images_visible=false;
 assert(reader_night_set(&ctx_mode,true)&&reader_images_hidden()&&suppress_antialias&&monochrome_guides);
 assert(reader_night_set(&ctx_mode,false)&&reader_images_hidden()&&!suppress_antialias&&!monochrome_guides&&reflows==layout_before+4);
 // 未准备的夜间落点不能留到绘制；关书且不应用失败的模式切换。
 // Never publish an unprepared night landing; close the document without applying the failed mode switch.
 hidden=false;images_visible=true;fail_page_prepare=true;s_view=READING;ctx_mode.leaf=3;
 assert(!reader_night_set(&ctx_mode,true)&&s_view==SHELF&&!night&&!s_text&&!s_page_images&&ctx_mode.leaf==0);
 free_book();
 puts("PASS: night suppresses antialiasing and background, hides images with anchor preservation, and restores after rollback or exit");

 puts("PASS: >8 images, layout cache generation, grayscale bounds, partial decode/OOM, fallback aspect fit, full bleed and chapter rollback");
}
'''
with tempfile.TemporaryDirectory() as folder:
    c, binary = Path(folder) / 'test.c', Path(folder) / 'test'
    c.write_text(unit)
    gc = '-Wl,-dead_strip' if sys.platform == 'darwin' else '-Wl,--gc-sections'
    subprocess.run(['cc', '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function',
                    '-fsanitize=address,undefined', '-ffunction-sections', '-fdata-sections', gc,
                    '-I'+str(root/'main'), '-I'+str(root/'main/apps'), '-I'+str(root/'main/book'), '-I'+str(root/'main/display'),
                    '-I'+str(root/'tools/book_layout_stubs'),
                    '-I'+str(root/'tools/book_source_host_stubs'), str(root/'main/book/reader_session.c'), str(root/'main/book/reader_chapter.c'),
                    str(root/'main/book/reader_turn.c'), str(root/'main/apps/reader_controller.c'), str(c), '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
