#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""中文：使用真实字体、图标与阅读面板绘制生成设计预览。/ English: Render actual reader sheets, glyphs and icons for design review."""
import argparse
import re
import subprocess
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont
import reader_title_style_preview as host
from run_reader_baseline import toolchain
from reader_native_layout_test_support import native_layout_flags, native_layout_units

ROOT = Path(__file__).resolve().parents[1]
BOOK = ROOT / 'main/apps/app_book.c'
TYPOGRAPHY = BOOK.with_name('reader_typography_ui.c')
KIT = ROOT / 'main/ui/ui_kit.c'


def unit():
    code = host.host_preamble()
    code = re.sub(r'^static [^\n]*\bui_font_\w+\([^\n]*\n', '', code, flags=re.M)
    code += r'''
#undef UI_ICON_CHEVRON_RIGHT
#undef UI_ICON_CHEVRON_LEFT
#undef UI_ICON_ANIMATE_CIRCLE_CHEVRON_LEFT
#undef READER_SHEET_BACK_PX
#define READER_SHEET_BACK_PX 52
#include "ui_font.h"
#include "assets/ui_icons.h"
#include "ui_reader_settings.h"
#include "book/book_font_size.h"
#include "book/book_layout.h"
#include <limits.h>
void *heap_caps_realloc(void *old,size_t n,int caps){
 if(!old)return heap_caps_malloc(n,caps);
 for(unsigned i=0;i<8192;++i)if(allocations[i].p==old){
  size_t before=allocations[i].bytes;if(n>capacity-live+before)return NULL;
  void *next=realloc(old,n);if(!next)return NULL;
  allocations[i].p=next;allocations[i].bytes=n;live=live-before+n;return next;
 }
 abort();
}
static unsigned font_scale=100;
static unsigned app_settings_system_font_size(void){return font_scale;}
static void ui_click_feedback_register(uint8_t *fb,EpdRect r,int kind,int icon){(void)fb;(void)r;(void)kind;(void)icon;}
uint8_t ui_read_pixel(const uint8_t *fb,int x,int y);
'''
    code += host.epdiy_slices()
    code += host.function('ui_control_gray', ROOT / 'main/ui/ui_kit.h') + '\n'
    for name in ('clamp_radius', 'draw_arc', 'ui_draw_round_rect_raw', 'ui_draw_round_rect',
                 'ui_fill_round_rect_raw', 'ui_fill_round_rect', 'ui_inset_rect', 'ui_draw_control_frame',
                 'ui_draw_separator', 'ui_hairline', 'icon_row_decode', 'icon_nibble', 'ui_draw_icon', 'ui_read_pixel',
                 'ui_text_effective_px', 'ui_text_use_builtin', 'ui_text_fixed_context_width_px', 'ui_text_fixed_width_px',
                 'ui_text_fixed_context_vc', 'ui_text_fixed_vc', 'ui_text_fit_px', 'ui_text_box_bw'):
        code += host.function(name, KIT) + '\n'
    code += host.function('ui_text_box', KIT).replace('void ui_text_box(', 'static void actual_text_box(') + '\n'
    code += r'''
static unsigned text_checks;
static void ui_text_box(uint8_t *fb,EpdRect box,int px,const char *text,enum EpdFontFlags align,bool inverted){
 assert(box.x>=0&&box.x+box.width<=684&&box.y>=0&&box.y+box.height<=1216);
 if(!ui_font_has_text(text)){fprintf(stderr,"Missing UI glyphs: %s\n",text);abort();}
 int fit=ui_text_effective_px(px),above,below;
 while(fit>1){ui_font_measure_line_px(fit,text,&above,&below);if(ui_text_fixed_width_px(fit,text)<=box.width&&above+below+2<=box.height)break;--fit;}
 assert(fit>=12);++text_checks;
 actual_text_box(fb,box,px,text,align,inverted);
}
'''
    code += host.function('ui_text_value_box', KIT) + '\n'
    code += host.enum_block(ROOT / 'main/settings/settings.h', 'APP_BOOK_AA_OFF', 'app_book_antialias_t')
    code += r'''
static void copy_text(char *out,size_t cap,const char *text){snprintf(out,cap,"%s",text);}
static int s_px=36,s_reader_slider=-1;
static ui_reader_settings_group_t s_reader_settings_group;
static int app_settings_book_weight_fine(void){return 0;}
static int app_settings_book_title_style(void){return 3;}
static bool app_settings_book_text_ink(void){return true;}
static bool app_settings_book_fonts(void){return true;}
static app_book_antialias_t app_settings_book_antialias(void){return APP_BOOK_AA_STANDARD;}
static struct {struct {char path[32];} book;} s_reader_session = {{"/sdcard/books/preview.txt"}};
typedef struct {unsigned count;} mock_highlight_view_t;
static const mock_highlight_view_t *reader_annotations_view(void){return NULL;}
#define book_highlights_t mock_highlight_view_t
static bool book_is_epub_comic(void){return false;}
static unsigned guide_style;
static book_guide_t levels=BOOK_GUIDE_DEFAULT;
static book_guide_t app_settings_guide_levels(void){return levels;}
static bool app_settings_set_guide_level(book_guide_field_t field,unsigned level){levels.level[field]=level;return true;}
static bool guide_night;
static char s_reader_notice[128];
static int64_t s_reader_notice_until;
static bool guide_follow;
static unsigned guide_invalidations;
static unsigned app_settings_book_reading_line(void){return guide_style;}
static void app_settings_set_book_reading_line(unsigned style){guide_style=style;}
static bool app_settings_book_reading_line_follow_text(void){return guide_follow;}
static void app_settings_set_book_reading_line_follow_text(bool on){guide_follow=on;}
static int guide_offset;
static int app_settings_book_reading_line_offset(void){return guide_offset;}
static void app_settings_set_book_reading_line_offset(int offset){guide_offset=offset;}
static void invalidate_prep(void){++guide_invalidations;}
typedef enum {APP_REDRAW_NONE,APP_REDRAW_PAGE} app_redraw_t;
static bool ui_rect_hit(EpdRect r,int x,int y){return x>=r.x&&x<r.x+r.width&&y>=r.y&&y<r.y+r.height;}
static unsigned app_settings_reader_full_pages(void){return 10;}
static bool app_settings_reader_turn_effect(void){return false;}
static bool app_settings_reader_vertical_turn(void){return false;}
typedef enum {
    APP_READER_TAP_HORIZONTAL,
    APP_READER_TAP_VERTICAL,
    APP_READER_TAP_GRID,
    APP_READER_TAP_SWIPE,
} app_reader_tap_mode_t;
static app_reader_tap_mode_t app_settings_reader_tap_mode(void){return app_settings_reader_vertical_turn()?APP_READER_TAP_VERTICAL:APP_READER_TAP_HORIZONTAL;}
static bool reader_auto_turn_active(void){return false;}
static uint8_t app_settings_reader_auto_turn_sec(void){return 10;}

static bool app_settings_reader_statusbar(void){return true;}
static bool app_settings_reader_shake_turn(void){return false;}
static bool reader_night_active(void){return guide_night;}
static bool reader_images_hidden(void){return false;}
static bool app_settings_book_vertical(void){return false;}
typedef enum {APP_ANNOTATION_STYLE_HIGHLIGHT=0,APP_ANNOTATION_STYLE_UNDERLINE=1} app_annotation_style_t;
static app_annotation_style_t app_settings_annotation_style(void){return APP_ANNOTATION_STYLE_UNDERLINE;}
static bool app_settings_book_styles(void){return true;}
static bool app_settings_reader_touch_disabled(void){return false;}
static bool bookmark_is_current(void){return false;}
#define READER_WIDTH 684
#define READER_HEIGHT 1216
#define READER_BAR_TOP 1096
#define READER_CHAPTER_BAR_HEIGHT 84
#define READER_CHAPTER_SCRUBBER_HEIGHT 152
#define READER_CHAPTER_BAR_GAP 18
#define READER_CHAPTER_BAR_SHADOW 4
#define READER_CHAPTER_BAR_TOP (READER_BAR_TOP - READER_CHAPTER_BAR_GAP - READER_CHAPTER_BAR_HEIGHT)
#define READER_CHAPTER_SCRUBBER_TOP (READER_BAR_TOP - READER_CHAPTER_BAR_GAP - READER_CHAPTER_SCRUBBER_HEIGHT)
#define BOOK_TOOL_COUNT 5
#define READER_TOOL_ICON_PX 40
#define BOOK_PX_MIN BOOK_READER_PX_MIN
#define BOOK_PX_MAX BOOK_READER_PX_MAX
static bool s_chapter_scrubber_open,s_chapter_scrubber_presented;
typedef struct {bool active,sliced;unsigned current,total;} reader_controls_chapter_progress_t;
typedef struct {bool sliced,dragging,can_undo;unsigned value,total,origin;} reader_controls_chapter_scrubber_t;
static bool reader_chapter_progress_snapshot(reader_controls_chapter_progress_t *out){if(out)*out=(reader_controls_chapter_progress_t){0};return false;}
static void reader_chapter_scrubber_snapshot(reader_controls_chapter_scrubber_t *out){if(out)*out=(reader_controls_chapter_scrubber_t){0};}
static void reader_controls_chapter_bar_progress_paint(uint8_t *fb,EpdRect bar,EpdRect prev,EpdRect next,const char *title,bool can_prev,bool can_next,const reader_controls_chapter_progress_t *progress){(void)fb;(void)bar;(void)prev;(void)next;(void)title;(void)can_prev;(void)can_next;(void)progress;}
static void reader_controls_chapter_scrubber_paint(uint8_t *fb,EpdRect bar,const reader_controls_chapter_scrubber_t *scrubber){(void)fb;(void)bar;(void)scrubber;}
static bool reader_chapter_jump_available(int index){return index == 1;}
static void reader_chapter_bar_title(char *dst,size_t cap){snprintf(dst,cap,"%s","第 1 章 目录与排版");}
static const char *ui_reader_bg_settings_summary(char *buf,size_t cap){snprintf(buf,cap,"%s","方格");return buf;}
'''
    code += host.enum_block(BOOK, 'READER_PANEL_NONE', 'reader_panel_t')
    code += host.enum_block(ROOT / 'main/settings/settings.h', 'APP_BOOK_TITLE_STYLE_EMBLEM', 'app_book_title_style_t')
    code += re.search(r'^#define APP_BOOK_WEIGHT_FINE_MAX .*', (ROOT / 'main/settings/settings.h').read_text(), re.M)[0] + '\n'
    code += host.string_table(host.CONTROLS, 's_title_style_names')
    code += host.function('reader_title_style_name', host.CONTROLS) + '\n'
    code += 'static reader_panel_t s_reader_panel;\n'
    code += 'static bool reader_presets_has_saved(void){return false;}\n'
    code += 'static void ui_reader_presets_draw_entry(uint8_t *fb,int top,bool has_saved_presets){(void)fb;(void)top;(void)has_saved_presets;}\n'
    typography = TYPOGRAPHY.read_text()
    code += typography[typography.index('const EpdRect s_rule_follow'):typography.index('EpdRect indent_choice_rect')]
    for name in ('s_font_card', 's_weight_card', 's_title_style_card', 's_layout_card', 's_book_display_card', 's_rule_card', 's_antialias_card'):
        code += re.search(r'^#define ' + name + r' .*', TYPOGRAPHY.with_suffix('.h').read_text(), re.M)[0] + '\n'
    for name in ('draw_reader_tool_icon','reader_controls_chapter_bar_title','reader_controls_chapter_bar_paint','reader_controls_toolbar_paint'):
        code += host.function(name, host.CONTROLS) + '\n'
    code += re.search(r'typedef struct \{[^}]*\} reader_typography_t;', TYPOGRAPHY.with_suffix('.h').read_text(), re.S)[0] + '\n'
    typography_names = ('reader_ui_extra','reader_font_top','reader_font_card','reader_slider_rect',
                        'reader_slider_minus_rect','reader_slider_plus_rect','reader_slider_track_rect',
                        'reader_panel_text_vc','reader_panel_text','draw_pill_slider','draw_reader_size_slider',
                        'draw_reading_font_name','draw_font_pair','reader_weight_value',
                        'reader_typography_paint', 'reader_weight_rect',
                        'reader_typography_weight_paint','indent_choice_rect','indent_adjust_rect',
                        'reader_typography_indent_paint','reader_typography_indent_nudge_paint')
    for name in ('reader_tools_area', 'tool_rect', 'reader_chapter_bar_rect', 'reader_chapter_jump_rect',
                 'reader_chapter_scrubber_rect', 'draw_reader_chapter_scrubber',
                 'reader_more_rows', 'reader_more_top', 'reader_more_rect', 'reader_ui_extra', 'reader_font_top',
                 'reader_font_card', 'reader_slider_rect', 'reader_slider_minus_rect', 'reader_slider_plus_rect',
                 'reader_slider_track_rect', 'reader_panel_text_vc', 'reader_panel_text', 'draw_sheet', 'reader_sheet_back_rect', 'draw_sheet_back',
                 'draw_pill_slider', 'draw_reader_size_slider', 'draw_reading_font_name', 'draw_font_pair', 'reader_weight_value',
                 'reader_typography_paint', 'draw_font_settings',
                 'draw_rule_settings', 'reader_weight_rect','reader_typography_weight_paint','draw_weight_settings',
                 'indent_choice_rect','indent_adjust_rect','reader_typography_indent_paint','reader_typography_indent_nudge_paint',
                 'draw_reader_more', 'reading_setting_rect',
                 'reading_settings_top', 'draw_book_display', 'draw_reading_settings', 'draw_reader_chapter_bar', 'draw_reader_toolbar'):
        code += host.function(name, TYPOGRAPHY if name in typography_names else BOOK) + '\n'
    code += re.sub(r'^#include[^\n]*\n', '', (ROOT / 'main/ui/ui_reader_settings.c').read_text(), flags=re.M)
    settings = ROOT / 'main/settings/settings.h'
    code += host.enum_block(settings, 'APP_READER_KEY_PREV', 'app_reader_key_action_t')
    code += host.enum_block(settings, 'APP_KEY_SINGLE', 'app_key_gesture_t')
    code += r'''
#define APP_KEY_UP 3
static app_reader_key_action_t double_pick=APP_READER_KEY_NONE;
static app_reader_key_action_t app_settings_key_binding(unsigned key,app_key_gesture_t gesture){
 if(key==1 && gesture==APP_KEY_DOUBLE)return double_pick;
 static const app_reader_key_action_t taps[]={APP_READER_KEY_PREV,APP_READER_KEY_TOOLS,APP_READER_KEY_NEXT,APP_READER_KEY_NONE};
 return gesture==APP_KEY_SINGLE?taps[key]:key==1&&gesture==APP_KEY_HOLD?APP_READER_KEY_HOME:APP_READER_KEY_NONE;
}
static bool app_settings_reader_volume_turn(void){return false;}
static bool app_settings_reader_volume_reverse(void){return false;}
'''
    controls = ROOT / 'main/apps/reader_controls_ui.c'
    header = (ROOT / 'main/apps/reader_controls_ui.h').read_text()
    code += header[header.index('#define READER_KEY_SETTINGS_TOP'):] + '\n'
    text = controls.read_text()
    code += text[text.index('const char *reader_controls_key_label('):] + '\n'
    key_sheet = controls.with_name('reader_controls_settings.c')
    key_text = key_sheet.read_text()
    code += key_text[key_text.index('static struct {\n    unsigned tab;'):key_text.index('void reader_controls_key_begin(')]
    code += '#define s_key_tab s_keys.tab\n#define s_key_gesture s_keys.gesture\n'
    for name in ('reader_controls_key_sheet_top','reader_controls_key_sheet_title','reader_controls_key_sheet_paint'):
        code += host.function(name, key_sheet) + '\n'
    code += host.function('draw_key_settings', BOOK) + '\n' + host.function('draw_key_picker', BOOK) + '\n'
    # 只模拟预览未覆盖的子面板；展示的面板使用实际绘制。/ Stub only leaf sheets outside this preview; rendered sheets use production paint.
    for name in ('draw_layout_settings', 'draw_font_picker',
                 'draw_reader_stats', 'draw_reader_bookmarks', 'draw_reader_highlights', 'draw_reader_stats_recent', 'draw_turn_settings', 'draw_auto_turn_settings',
                 'draw_tap_grid', 'draw_chrome_settings', 'draw_chrome_picker',
                 'draw_title_style_picker', 'draw_note_sheet', 'draw_reader_background_sheet', 'draw_reader_presets_sheet'):
        code += f'static void {name}(uint8_t *fb){{(void)fb;}}\n'
    code += 'static void ui_text_set_system_scale(bool enabled){s_system_text_scale=enabled;}\n'
    code += r'''
typedef struct {int slot, stroke; bool antialias;} app_panel_font_t;
static const char *panel_path;
static bool pico_boot_recovery(void){return false;}
static const char *app_settings_system_font_path(void){return panel_path;}
'''
    code += host.function('ui_text_set_reader_panel_font', KIT) + '\n'
    for name in ('reader_panel_path', 'app_font_prepare_reader_panel', 'app_font_begin_reader_panel', 'app_font_end_reader_panel'):
        code += host.function(name, ROOT / 'main/services/app_font_context.c') + '\n'
    code += host.function('draw_reader_panel', BOOK) + '\n'
    actions = host.function('reader_panel_action', BOOK)
    first = actions.index('    if (s_reader_panel == READER_PANEL_RULE_SETTINGS) {')
    last = actions.index('    if (s_reader_panel == READER_PANEL_FONT_PICKER)', first)
    code += 'static app_redraw_t guide_action(int x,int y){struct {int64_t now_ms;} time={0},*ctx=&time;\n' + actions[first:last] + 'return APP_REDRAW_NONE;\n}\n'
    code += r'''
static void background(uint8_t *fb){
 memset(fb,255,684*1216/2);
 ui_text_fixed_vc(fb,36,40,26,"08:30",EPD_DRAW_ALIGN_LEFT,false);
 ui_text_fixed_vc(fb,648,40,26,"88%",EPD_DRAW_ALIGN_RIGHT,false);
 static const char *const lines[]={"阅读，是让时间慢下来。", "一页一页，读完一本书。", "每一次阅读，都有新的发现。", "", "从文字中看见更多，", "也在安静中重新认识自己。"};
 for(int i=0;i<16;++i)ttf_draw_text_px(fb,48,170+i*58,36,lines[i%6],EPD_DRAW_ALIGN_LEFT,0,15);
}
static void body_guides(uint8_t *fb,const char *output){
 static const char text[]="阅读，让时间慢下来。\n短句。\n   \nabc   \n每一次阅读，都有新的发现。";
 EpdRect body={48,176,588,900};
 uint8_t *reference=malloc(684*1216/2);assert(reference);
 for(unsigned vertical=0;vertical<2;++vertical){
  book_layout_set_vertical(vertical);book_layout_set_first_line_indent(2);
  book_layout_set_reading_line_offset(0);
  book_layout_set_spacing(150,50);book_layout_enable_selection(true);
  assert(book_layout_build_plain(text,strlen(text),body,36,0,false,NULL));
  memset(reference,255,684*1216/2);book_layout_set_reading_line(0);
  book_layout_draw_page(reference,0,body,36);
  for(unsigned style=1;style<=3;++style)for(unsigned follow=0;follow<2;++follow){
   memset(fb,255,684*1216/2);
   book_layout_set_reading_line(style);book_layout_set_reading_line_follow_text(follow);
   book_layout_draw_page(fb,0,body,36);
   size_t count=0;const book_layout_glyph_t *glyphs=book_layout_glyphs(0,&count);assert(glyphs&&count);
   unsigned guide_pixels=0;
   if(follow&&!vertical){
    for(int y=body.y;y<body.y+body.height;++y)for(int x=body.x;x<body.x+body.width;++x){
     if(ui_read_pixel(fb,x,y)==ui_read_pixel(reference,x,y))continue;
     assert(ui_read_pixel(fb,x,y)==3);++guide_pixels;
     bool row=false,inside=false;
     for(size_t at=0;at<count;++at){
      const book_layout_glyph_t *g=&glyphs[at];
      if((unsigned char)text[g->start]<=0x20)continue;
      int first=INT_MAX,last=0,below=0;
      for(size_t i=0;i<count;++i)if(glyphs[i].y==g->y){
       const book_layout_glyph_t *cell=&glyphs[i];
       assert(cell->length<5);char cp[5]={0};memcpy(cp,text+cell->start,cell->length);
       int descent=0;ttf_measure_line_px(36,cp,NULL,&descent);
       if(descent>below)below=descent;
       if(cell->x<first)first=cell->x;
       if(cell->x+cell->width>last)last=cell->x+cell->width;
      }
      int gy=g->y+ttf_em_ascender_px(36)+below;
      if(y!=gy&&y!=gy+1)continue;
      row=true;
      if(x>=first&&x<last)inside=true;
     }
     assert(row&&inside);
    }
    assert(guide_pixels>0);
   }
   char path[1024];snprintf(path,sizeof(path),"%s/body-guides-%u-%u-%u.raw",output,vertical,style,follow);save(path,fb);
  }
 }
 free(reference);book_layout_free();book_layout_set_vertical(false);
}
static void guide_levels(uint8_t *fb,const char *output){
 const size_t bytes=684*1216/2;
 EpdRect body={36,86,612,1040};
 const char text[]="雨停以后，山里渐渐安静下来。\n我推开窗，看见一小片云沿着山脊，\n慢慢地往西走。\n屋檐还在滴水，一滴一滴地落进\n窗下那只白色的小杯子里。";
 book_layout_set_first_line_indent(0);book_layout_set_spacing(170,0);
 book_layout_set_reading_line_offset(0);book_layout_set_reading_line_follow_text(false);
 for(int vertical=0;vertical<2;++vertical){
  book_layout_set_vertical(vertical);
  assert(book_layout_build_plain("A",1,body,36,0,false,NULL));
  uint32_t gen=book_layout_generation();
  for(int style=1;style<=3;++style)for(int level=0;level<5;++level){
   book_guide_t values={{level,level,level,level,level}};
   book_layout_set_reading_line(style);book_layout_set_guide_levels(values);
   memset(fb,255,bytes);book_layout_draw_page(fb,0,body,36);
   assert(book_layout_generation()==gen);
   // 在字形以外量测沿轴墨迹、留白和圆点直径。/ Measure runs, gaps and dot diameters past the glyph.
   int length=style==1?5*(level+1):level+2;
   const int gap=style==1?(int[]){25,16,9,6,3}[level]:(int[]){23,16,11,7,4}[level];
   int thick=0,first=-1;
   for(int cross=0;cross<(vertical?body.width:body.height);++cross){
    bool hit=false;
    for(int along=100;along<400;++along){
     int x=body.x+(vertical?cross:along),y=body.y+(vertical?along:cross);
     int p=ui_read_pixel(fb,x,y);
     if(p!=15){assert(p==12-level*3);hit=true;}
    }
    if(hit){if(first<0)first=cross;++thick;}
   }
   if(thick!=(style==2?length:2))fprintf(stderr,"Guide width mismatch: vertical=%d style=%d level=%d first=%d thickness=%d\n",vertical,style,level,first,thick);
   assert(thick==(style==2?length:2));
   for(int along=100;along<400;++along){
    int cross=first+thick/2;
    int p=ui_read_pixel(fb,body.x+(vertical?cross:along),body.y+(vertical?along:cross));
    assert(p==((style==3||along%(length+gap)<length)?12-level*3:15));
   }
  }
 }
 book_layout_set_vertical(false);book_layout_set_reading_line_follow_text(true);
 book_layout_set_spacing(145,25);
 assert(book_layout_build_plain(text,strlen(text),body,44,0,false,NULL));
 font_scale=100;guide_offset=0;guide_follow=true;s_reader_panel=READER_PANEL_RULE_SETTINGS;
 for(guide_style=1;guide_style<=3;++guide_style){
  levels=(book_guide_t){{guide_style==2?4:2,2,2,3,4}};
  book_layout_set_reading_line(guide_style);book_layout_set_guide_levels(levels);
  memset(fb,255,bytes);book_layout_draw_page(fb,0,body,44);
  ui_text_fixed_vc(fb,36,42,23,"山间来信",EPD_DRAW_ALIGN_LEFT,false);
  ui_text_fixed_vc(fb,648,42,23,"42 / 186",EPD_DRAW_ALIGN_RIGHT,false);
  draw_reader_panel(fb);
  char path[1024];snprintf(path,sizeof(path),"%s/guide-panel-%u.raw",output,guide_style);save(path,fb);
 }
 book_layout_free();book_layout_set_guide_levels((book_guide_t)BOOK_GUIDE_DEFAULT);
}
static void guide_text_ink(uint8_t *fb){
 const char text[]="pgjy\npgjy";EpdRect body={48,176,588,160};
 uint8_t *reference=malloc(684*1216/2);assert(reference);
 book_layout_set_first_line_indent(0);
 for(unsigned spacing=100;spacing<=200;spacing+=10){
  book_layout_set_spacing(spacing,50);assert(book_layout_build_plain(text,strlen(text),body,36,0,false,NULL));
  memset(reference,255,684*1216/2);book_layout_set_reading_line(0);book_layout_draw_page(reference,0,body,36);
  if(spacing<=110 || spacing==200){
   // 使用真实 1em 作为行距下限；仅在实际字形上下界更高时扩展。
   // Use 1em for minimum line spacing, growing only when actual glyph ink needs room.
   assert(ttf_em_px(48)==33&&ttf_em_ascender_px(48)==29);
   size_t gc=0;const book_layout_glyph_t *gm=book_layout_glyphs(0,&gc);
   assert(gm&&gc==8&&gm[0].height==ttf_em_px(36));
   int row0=gm[0].y,row1=gm[gc-1].y,lh=ttf_em_px(36)*spacing/100,above=0,below=0;
   ttf_measure_line_px(36,"pgjy",&above,&below);
   int pitch=lh>above+below+2?lh:above+below+2;
   assert(row1-row0==pitch+lh*50/100);
  }
  for(unsigned follow=0;follow<2;++follow)for(int offset=-8;offset<=8;offset+=8){
   memset(fb,255,684*1216/2);book_layout_set_reading_line(3);book_layout_set_reading_line_follow_text(follow);
   book_layout_set_reading_line_offset(offset);book_layout_draw_page(fb,0,body,36);
   for(int y=body.y;y<body.y+body.height;++y)for(int x=body.x;x<body.x+body.width;++x)
    if(ui_read_pixel(reference,x,y)==0)assert(ui_read_pixel(fb,x,y)==0);
  }
 }
 free(reference);book_layout_free();
}
static void body_antialias(uint8_t *fb,const char *output){
 const char text[]="圆润的笔画，清晰的边缘。\n保留一点平滑过渡。";
 const EpdRect body={48,36,588,132};const size_t bytes=684*1216/2;
 uint8_t *slice=malloc(bytes);assert(slice);
 book_layout_set_first_line_indent(0);book_layout_set_reading_line(0);
 assert(book_layout_build_plain(text,strlen(text),body,40,0,false,NULL));
 const size_t pages=book_layout_page_count();const uint32_t generation=book_layout_generation();
 for(int mode=0;mode<3;++mode){
  ttf_set_antialias(mode!=2);book_layout_set_weak_antialias(mode==1);
  memset(fb,255,bytes);book_layout_draw_page(fb,0,body,40);
  assert(!ttf_swap_weak_antialias(false));
  memset(slice,255,bytes);book_layout_draw_cursor_t cursor={0};int result;
  unsigned steps=0;
  do {result=book_layout_draw_slice(slice,0,body,40,&cursor);++steps;} while(result==0);
  assert(result==1&&steps>1&&!memcmp(slice,fb,bytes)&&!ttf_swap_weak_antialias(false));
  assert(book_layout_generation()==generation&&book_layout_page_count()==pages);
  char path[1024];snprintf(path,sizeof(path),"%s/antialias-%d.raw",output,mode);save(path,fb);
 }
 puts("PASS: every AA mode renders byte-identically in full and sliced 4bpp frames, without changing pagination or leaking into UI");
 free(slice);book_layout_free();ttf_set_antialias(true);book_layout_set_weak_antialias(false);
}
static void night_guide_ink(uint8_t *fb){
 const char text[]="甲乙丙丁\n夜间阅读";EpdRect body={48,176,588,500};
 const size_t bytes=684*1216/2;
 uint8_t *reference=malloc(bytes),*prefetch=malloc(bytes);assert(reference&&prefetch);
 ttf_set_antialias(false);book_layout_set_reading_line_monochrome(true);
 book_layout_set_guide_levels((book_guide_t){{0,4,4,4,4}});
 book_layout_set_reading_line_offset(0);
 for(unsigned vertical=0;vertical<2;++vertical){
  book_layout_set_vertical(vertical);assert(book_layout_build_plain(text,strlen(text),body,36,0,false,NULL));
  memset(reference,255,bytes);book_layout_set_reading_line(0);book_layout_draw_page(reference,0,body,36);
  for(unsigned style=1;style<=3;++style)for(unsigned follow=0;follow<2;++follow){
   book_layout_set_reading_line(style);book_layout_set_reading_line_follow_text(follow);
   memset(fb,255,bytes);book_layout_draw_page(fb,0,body,36);
   memset(prefetch,255,bytes);book_layout_draw_cursor_t cursor={0};
   while(book_layout_draw_slice(prefetch,0,body,36,&cursor)==0){}
   assert(!cursor.failed&&!memcmp(prefetch,fb,bytes));
   unsigned guide_pixels=0;
   for(int y=body.y;y<body.y+body.height;++y)for(int x=body.x;x<body.x+body.width;++x){
    const uint8_t pixel=ui_read_pixel(fb,x,y),old=ui_read_pixel(reference,x,y);
    // 反色将共同的纯黑变为纯白。/ Inversion maps the shared pure black to pure white.
    assert(pixel==0||pixel==15);
    if(pixel!=old){assert(old==15&&pixel==0);++guide_pixels;}
   }
   assert(guide_pixels>0);
  }
 }
 free(prefetch);free(reference);book_layout_free();
}
int main(int argc,char **argv){
 (void)s_reader_notice_until;
 assert(argc==3);assert(ttf_font_open(argv[2])==ESP_OK);assert(ttf_font_ready());
 uint8_t *fb=malloc(684*1216/2);assert(fb);
 // 内建正文配独立系统字库：控件优先用系统字，绘制后还原正文。/ A separate UI face wins over built-in body glyphs only within panel draws.
 assert(ttf_font_open_builtin()==ESP_OK);panel_path=argv[2];app_font_prepare_reader_panel();
 ttf_set_antialias(false);ttf_set_stroke_adjust_fine_scoped(2);
 app_panel_font_t saved=app_font_begin_reader_panel();
 assert(s_reader_panel_ttf && !ui_text_use_builtin("Aa") && ttf_font_selected()>=TTF_FONT_SLOTS);
 assert(ttf_get_antialias() && !ttf_get_stroke_adjust_fine());
 app_font_end_reader_panel(saved);
 s_reader_panel=READER_PANEL_FONT_SETTINGS;memset(fb,255,684*1216/2);draw_reader_panel(fb);
 assert(ttf_font_is_builtin() && !s_reader_panel_ttf && !s_system_text_scale && !ttf_font_selected());
 assert(!ttf_get_antialias() && ttf_get_stroke_adjust_fine()==2);
 ttf_set_antialias(true);ttf_set_stroke_adjust_fine_scoped(0);
 assert(ttf_font_open(argv[2])==ESP_OK);app_font_prepare_reader_panel();
 static const char *const names[]={"toolbar","typography","settings-input","settings-page","settings-refresh","more","book-display"};
 for(font_scale=100;font_scale<=200;font_scale+=50)for(int frame=0;frame<7;++frame){
  background(fb);
  s_reader_panel=frame==0?READER_PANEL_TOOLS:frame==1?READER_PANEL_FONT_SETTINGS:frame==5?READER_PANEL_MORE:frame==6?READER_PANEL_BOOK_DISPLAY:READER_PANEL_REFRESH_SETTINGS;
  s_reader_settings_group=frame-2;
  draw_reader_panel(fb);
  char path[1024];snprintf(path,sizeof(path),"%s/%s-%u.raw",argv[1],names[frame],font_scale);save(path,fb);
 }
 for(font_scale=100;font_scale<=200;font_scale+=50)for(s_key_tab=0;s_key_tab<4;++s_key_tab){
  s_reader_panel=READER_PANEL_KEY_SETTINGS;background(fb);draw_reader_panel(fb);
  char path[1024];snprintf(path,sizeof(path),"%s/keys-%u-%u.raw",argv[1],s_key_tab,font_scale);save(path,fb);
 }
 for(font_scale=100;font_scale<=200;font_scale+=50){
  background(fb);s_reader_panel=READER_PANEL_WEIGHT_SETTINGS;
  const int prior_weight=ttf_get_stroke_adjust_fine(),prior_font=ttf_font_selected();
  draw_reader_panel(fb);
  assert(ttf_get_stroke_adjust_fine()==prior_weight&&ttf_font_selected()==prior_font);
  char path[1024];snprintf(path,sizeof(path),"%s/weight-%u.raw",argv[1],font_scale);save(path,fb);
  background(fb);ui_text_set_system_scale(true);
  reader_typography_indent_paint(fb,2);reader_typography_indent_nudge_paint(fb,-16,0);
  ui_text_set_system_scale(false);
  snprintf(path,sizeof(path),"%s/indent-%u.raw",argv[1],font_scale);save(path,fb);
 }
 s_reader_panel=READER_PANEL_KEY_PICKER;s_key_tab=0;s_key_gesture=APP_KEY_DOUBLE;
 for(font_scale=100;font_scale<=200;font_scale+=100){
  double_pick=font_scale==100?APP_READER_KEY_NONE:APP_READER_KEY_NEXT_CHAPTER;
  background(fb);draw_reader_panel(fb);char path[1024];
  snprintf(path,sizeof(path),"%s/%s.raw",argv[1],font_scale==100?"key-picker":"key-picker-200");save(path,fb);
 }
 // 内置与自选系统字体的滑杆都只能输出黑白，才能复用完整 DU 差分。/ Both UI faces must draw binary rails for complete DU differences.
 for(font_scale=100;font_scale<=200;font_scale+=50)for(int custom=0;custom<2;++custom){
  memset(fb,255,684*1216/2);s_system_ttf=custom!=0;ui_text_set_system_scale(true);
  EpdRect rail=reader_slider_rect(0);draw_reader_size_slider(fb,36);
  unsigned black=0;
  for(int y=rail.y;y<rail.y+rail.height;++y)for(int x=rail.x;x<rail.x+rail.width;++x){
   unsigned pixel=ui_read_pixel(fb,x,y);assert(pixel==0||pixel==15);black+=pixel==0;
  }
  assert(black>200);
 }
 s_system_ttf=false;ui_text_set_system_scale(false);
 for(font_scale=100;font_scale<=200;font_scale+=50)for(guide_style=0;guide_style<4;++guide_style)for(unsigned follow=0;follow<2;++follow){
  guide_follow=follow;s_reader_panel=READER_PANEL_RULE_SETTINGS;
  background(fb);draw_reader_panel(fb);
  const EpdRect dash=rule_style_rect(guide_style,1);
  for(int x=0;x<40;++x)assert(ui_read_pixel(fb,dash.x+25+x,dash.y+79)==(x%20<12?0:15));
  char path[1024];snprintf(path,sizeof(path),"%s/guides-%u-%u-%u.raw",argv[1],guide_style,follow,font_scale);save(path,fb);
 }
 s_reader_panel=READER_PANEL_RULE_SETTINGS;guide_style=3;
 for(unsigned style=0;style<4;++style){
  EpdRect card=rule_style_rect(guide_style,style);
  assert(guide_action(card.x+card.width/2,card.y+card.height/2)==APP_REDRAW_PAGE&&guide_style==style);
  assert(guide_action(600,reader_rule_top(style)+54)==APP_REDRAW_NONE&&s_reader_panel==READER_PANEL_RULE_SETTINGS);
 }
 bool prior=guide_follow;
 assert(guide_action(600,1010)==APP_REDRAW_PAGE&&guide_follow!=prior);
 assert(guide_action(56,1050)==APP_REDRAW_PAGE&&guide_follow==prior);
 unsigned before=guide_invalidations;
 assert(guide_action(650,1096)==APP_REDRAW_NONE&&guide_invalidations==before);
 assert(guide_action(260,1130)==APP_REDRAW_PAGE&&guide_offset==-2);
 assert(guide_action(400,1130)==APP_REDRAW_PAGE&&guide_offset==0);
 assert(guide_action(580,1130)==APP_REDRAW_PAGE&&guide_offset==2);
 for(int style=1;style<=3;++style){
  guide_style=style;
  for(int row=style==3?2:0;row<3;++row)for(int i=0;i<5;++i){
   EpdRect cell=rule_level_rect(row,i);
   int field=style==3||!row?0:row+(style==2?2:0);
   book_guide_t expected=levels;bool changed=expected.level[field]!=i;expected.level[field]=i;
   before=guide_invalidations;
   assert(guide_action(cell.x+42,cell.y+42)==(changed?APP_REDRAW_PAGE:APP_REDRAW_NONE));
   assert(guide_invalidations==before+changed&&!memcmp(&levels,&expected,sizeof(levels)));
  }
 }
 guide_style=2;guide_night=true;
 assert(guide_action(220,710)==APP_REDRAW_NONE&&levels.level[0]==4);
 assert(guide_action(220,800)==APP_REDRAW_PAGE&&levels.level[3]==0);
 guide_night=false;
 guide_style=0;before=guide_invalidations;
 assert(guide_action(156,1200)==APP_REDRAW_NONE&&guide_offset==2&&guide_invalidations==before);
 EpdRect back=reader_sheet_back_rect(reader_rule_top(guide_style));
 assert(guide_action(back.x+1,back.y+1)==APP_REDRAW_PAGE&&s_reader_panel==READER_PANEL_FONT_SETTINGS);
 levels=(book_guide_t)BOOK_GUIDE_DEFAULT;book_layout_set_guide_levels(levels);
 body_guides(fb,argv[1]);
 guide_levels(fb,argv[1]);
 guide_text_ink(fb);
 body_antialias(fb,argv[1]);
 night_guide_ink(fb);
 printf("PASS: actual reader renders, %u fitted UI text bounds/glyph checks; guide styles/follow/offset/back touch dispatch\n",text_checks);
 free(fb);return 0;
}
'''
    return code


def run(output):
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='reader-toolbar-') as directory:
        work = Path(directory)
        host.write_shims(work)
        (work / "esp_err.h").write_text((ROOT / "tools/book_epub_stubs/esp_err.h").read_text())
        (work / "sdkconfig.h").write_text("#define CONFIG_READER_PERF 0\n#define CONFIG_READER_MEMORY 0\n")
        (work / 'esp_heap_caps.h').write_text((work / 'esp_heap_caps.h').read_text() + '\nvoid *heap_caps_realloc(void *,size_t,int);\n')
        (work / 'miniz.h').write_text('''#pragma once
#include <stddef.h>
#include <zlib.h>
typedef struct {int state;} tinfl_decompressor;
typedef int tinfl_status;
#define TINFL_STATUS_DONE 0
#define TINFL_FLAG_PARSE_ZLIB_HEADER 1
#define TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF 4
#define tinfl_init(s) ((s)->state=0)
static inline tinfl_status tinfl_decompress(tinfl_decompressor *s,const unsigned char *in,size_t *n,unsigned char *base,unsigned char *out,size_t *m,int flags){(void)s;(void)base;(void)flags;uLongf size=*m;int result=uncompress(out,&size,in,*n);*m=size;return result==Z_OK?0:-1;}
''')
        payload = (ROOT / 'main/assets/ui-hanzi.bin').read_bytes()
        with (work / 'assets.c').open('a') as assets:
            assets.write('const uint8_t hanzi[] asm("_binary_ui_hanzi_bin_start")={' + ','.join(map(str, payload)) + '};\n')
            assets.write(f'asm(".globl _binary_ui_hanzi_bin_end\\n.set _binary_ui_hanzi_bin_end, _binary_ui_hanzi_bin_start + {len(payload)}");\n')
        (work / 'epdiy.h').write_text((work / 'epdiy.h').read_text().replace(
            'EPD_DRAW_ALIGN_LEFT, EPD_DRAW_ALIGN_CENTER, EPD_DRAW_ALIGN_RIGHT',
            'EPD_DRAW_ALIGN_LEFT=2, EPD_DRAW_ALIGN_CENTER=8, EPD_DRAW_ALIGN_RIGHT=4'))
        (work / 'test.c').write_text(unit())
        env, compiler = toolchain(work)
        flags = compiler + ['-std=gnu11', '-Wall', '-Wextra', '-Werror', '-Wno-unused-variable',
                            '-Wno-unused-function', '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
                            '-I'+str(work), '-I'+str(ROOT/'main'), '-I'+str(ROOT/'main/font'),
                            '-I'+str(ROOT/'main/ui'), '-I'+str(ROOT/'main/settings'), '-I'+str(ROOT/'main/diagnostics')]
        units = [work/'test.c', work/'assets.c'] + native_layout_units() + [ROOT/'main/font'/name for name in (
            'ttf_font.c', 'ttf_font_source.c', 'ttf_block_cache.c', 'ttf_glyph_cache.c', 'ui_font.c', 'ui_hanzi.c')]
        subprocess.run(flags+native_layout_flags()+list(map(str, units))+[ '-lm', '-lz', '-o', str(work/'test')], env=env, check=True)
        subprocess.run([str(work/'test'), str(output), str(ROOT/'main/assets/builtin.ttf')], env=env, check=True)
    for raw in output.glob('*.raw'):
        Image.frombytes('L', (684,1216), raw.read_bytes()).point(lambda v: min(255,v*255//240)).save(raw.with_suffix('.png'))
        raw.unlink()
    face='/System/Library/Fonts/Supplemental/Arial Unicode.ttf'
    if Path(face).exists():
        panels=[('toolbar','底部工具栏'),('typography','字体与排版'),('settings-page','设置 · 页面'),('settings-input','设置 · 操作')]
        canvas=Image.new('RGB',(4*342+5*24,716),'#ededeb');draw=ImageDraw.Draw(canvas)
        font=ImageFont.truetype(face,20)
        for index,(name,label) in enumerate(panels):
            x=24+index*366
            draw.text((x,22),label,font=font,fill='#222222')
            canvas.paste(Image.open(output/f'{name}-100.png').resize((342,608)),(x,68))
        canvas.save(output/'overview.png')
        panels=[('guide-panel-1','虚线 · 中灰'),('guide-panel-2','点线 · 纯黑'),('guide-panel-3','实线 · 中灰')]
        canvas=Image.new('RGB',(3*342+4*24,716),'#ededeb');draw=ImageDraw.Draw(canvas)
        for index,(name,label) in enumerate(panels):
            x=24+index*366
            draw.text((x,22),label,font=font,fill='#222222')
            canvas.paste(Image.open(output/f'{name}.png').resize((342,608)),(x,68))
        canvas.save(output/'guides-overview.png')
        panels=[('body-guides-0-3-0','实线 · 铺满整行'),('body-guides-0-3-1','实线 · 跟随正文'),('body-guides-1-3-1','竖排 · 跟随正文')]
        canvas=Image.new('RGB',(3*342+4*24,716),'#ededeb');draw=ImageDraw.Draw(canvas)
        for index,(name,label) in enumerate(panels):
            x=24+index*366
            draw.text((x,22),label,font=font,fill='#222222')
            canvas.paste(Image.open(output/f'{name}.png').resize((342,608)),(x,68))
        canvas.save(output/'body-guides-overview.png')
        canvas=Image.new('RGB',(684,3*104),'#ffffff');draw=ImageDraw.Draw(canvas)
        for index,label in enumerate(('标准','弱','关闭')):
            y=index*104
            draw.text((48,y+6),label,font=font,fill='#444444')
            canvas.paste(Image.open(output/f'antialias-{index}.png').crop((0,28,684,88)),(0,y+30))
            if index<2: draw.line((48,y+99,636,y+99),fill='#dddddd')
        canvas.save(output/'antialias-overview.png')
    print(f'Reader previews: {output}')


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,default=ROOT/'build/reader-toolbar-preview')
    run(parser.parse_args().output.resolve())
