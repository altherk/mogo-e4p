"""Exercise actual full-width reader sheets and native text-box fitting at all UI scales.
SPDX-License-Identifier: Apache-2.0
"""
from pathlib import Path
from reader_settings_test_support import declarations, implementation
import re,subprocess,tempfile
def function(name,path):
    text=path.read_text()
    scan=re.sub(r'//[^\n]*|/\*[\s\S]*?\*/|"(?:\\.|[^"\\])*"',lambda m:' '*len(m[0]),text)
    match=re.search(r'^(?:static )?(?:void|int|bool|EpdRect) '+name+r'\([^;{}]*\)\s*\{',scan,re.M)
    assert match,name
    at,depth=match.end(),1
    while depth:
        depth+=(scan[at]=='{')-(scan[at]=='}');at+=1
    return text[match.start():at]
ROOT=Path(__file__).resolve().parents[1]
book=ROOT/'main/apps/app_book.c'
kit=ROOT/'main/ui/ui_kit.c'
typography=book.with_name('reader_typography_ui.c')
s=typography.with_suffix('.h').read_text()
unit=r'''
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
typedef struct {int x,y,width,height;}EpdRect;
enum EpdFontFlags {EPD_DRAW_ALIGN_LEFT,EPD_DRAW_ALIGN_CENTER,EPD_DRAW_ALIGN_RIGHT};
#define UI_LOCK_WIDTH 684
#define UI_LOCK_HEIGHT 1216
#define UI_GRAY_WHITE 255
#define UI_GRAY_BLACK 0
#define UI_INK_WHITE 15
#define UI_INK_BLACK 0
#define BOOK_PX_MIN 24
#define BOOK_PX_MAX 60
typedef enum {UI_ICON_CHEVRON_RIGHT,UI_ICON_ROTATE_CW,UI_ICON_CHEVRON_DOWN,UI_ICON_CHEVRON_LEFT,UI_ICON_CHEVRON_UP,UI_ICON_LOCK} ui_icon_t;
#define TTF_FONT_NAME_MAX 64
#define TTF_FONT_SLOT_SYSTEM 0
static unsigned scale=100,face;
static int selected_slot=2;
static bool antialias;
static bool ttf_get_antialias(void){return antialias;}
static void ttf_set_antialias(bool on){antialias=on;}
static int ttf_font_select(int slot){int keep=selected_slot;selected_slot=slot;return keep;}
static int ttf_text_width_px(int px,const char *text);

static bool scaling=true,s_system_ttf;
static unsigned glyphs;
static EpdRect last_box;
static int s_px=32;
static unsigned app_settings_system_font_size(void){return scale;}
static bool app_settings_reader_touch_disabled(void){return false;}
static int ui_text_effective_px(int px){return scaling?(px+2)*scale/100:px+2;}
static bool ttf_font_ready(void){return true;}
static bool ttf_font_is_builtin(void){return face==0;}
static bool ui_font_has_text(const char *text){(void)text;return true;}
static int chars(const char *s){int n=0;for(;*s;s++)if(((unsigned char)*s&0xc0)!=0x80)++n;return n;}
static int ui_text_fixed_width_px(int px,const char *text){return chars(text)*px*(face==2?12:9)/10;}
static void ttf_measure_line_px(int px,const char *text,int *above,int *below){(void)text;*above=px*3/4;*below=px*(face==2?5:2)/10;}
static void ui_font_measure_line_px(int px,const char *text,int *above,int *below){ttf_measure_line_px(px,text,above,below);}
static void ui_text_fixed_vc(uint8_t *fb,int x,int cy,int px,const char *text,enum EpdFontFlags align,bool inv){
 (void)fb;(void)inv;int above,below;ttf_measure_line_px(px,text,&above,&below);
 int w=ui_text_fixed_width_px(px,text),baseline=cy+(above-below)/2;
 int left=align==EPD_DRAW_ALIGN_LEFT?x:align==EPD_DRAW_ALIGN_RIGHT?x-w:x-w/2;
 assert(left>=last_box.x&&left+w<=last_box.x+last_box.width);
 assert(baseline-above>=last_box.y&&baseline+below<=last_box.y+last_box.height);
 assert(!strchr(text,'\n'));++glyphs;
}
static int ttf_text_width_px(int px,const char *text){return ui_text_fixed_width_px(px,text);}
static unsigned ttf_draws;
static void ttf_draw_text_px(uint8_t *fb,int x,int baseline,int px,const char *text,enum EpdFontFlags a,int fg,int bg){
 (void)fb;assert(antialias&&selected_slot==0&&fg==0&&bg==15);
 int above,below;ttf_measure_line_px(px,text,&above,&below);
 int w=ttf_text_width_px(px,text);
 int left=a==EPD_DRAW_ALIGN_LEFT?x:a==EPD_DRAW_ALIGN_RIGHT?x-w:x-w/2;
 assert(left>=last_box.x&&left+w<=last_box.x+last_box.width);
 assert(baseline-above>=last_box.y&&baseline+below<=last_box.y+last_box.height);++glyphs;++ttf_draws;
}
static void epd_fill_rect(EpdRect r,int color,uint8_t *fb){(void)r;(void)color;(void)fb;}
static void ui_fill_rect_fast(EpdRect r,uint8_t gray,uint8_t *fb){epd_fill_rect(r,gray,fb);}static void epd_fill_circle(int x,int y,int radius,int color,uint8_t *fb){(void)x;(void)y;(void)radius;(void)color;(void)fb;}
static void epd_draw_circle(int x,int y,int radius,int color,uint8_t *fb){epd_fill_circle(x,y,radius,color,fb);}
static void ui_fill_round_rect(uint8_t *fb,EpdRect r,int radius,int color){(void)fb;(void)radius;(void)color;assert(r.x>=0&&r.x+r.width<=684&&r.y>=0);}
static void ui_draw_round_rect(uint8_t *fb,EpdRect r,int radius,int color){ui_fill_round_rect(fb,r,radius,color);}
static void ui_draw_control_frame(uint8_t *fb,EpdRect r,int radius,int color){ui_fill_round_rect(fb,r,radius,color);}
static int lock_count,lock_x,lock_y;
static void ui_draw_icon(uint8_t *fb,int x,int y,int px,ui_icon_t icon,int color){
 (void)fb;(void)px;(void)color;
 if(icon==UI_ICON_LOCK){++lock_count;lock_x=x;lock_y=y;}
}
static void ui_hairline(uint8_t *fb,int y,int x,int w,uint8_t color){(void)fb;(void)y;(void)x;(void)w;(void)color;}
static void copy_text(char *to,size_t cap,const char *from){snprintf(to,cap,"%s",from);}
static int app_settings_book_weight_fine(void){return 2;}
static int app_settings_book_title_style(void){return 3;}
static const char *reader_title_style_name(int style){(void)style;return "静页余白";}
#define APP_BOOK_WEIGHT_FINE_MAX 32
static bool app_settings_book_vertical(void){return true;}
static bool app_settings_book_styles(void){return true;}
static bool app_settings_book_text_ink(void){return true;}
static bool app_settings_book_fonts(void){return true;}
typedef enum { APP_BOOK_AA_OFF, APP_BOOK_AA_STANDARD, APP_BOOK_AA_WEAK } app_book_antialias_t;
static app_book_antialias_t app_settings_book_antialias(void){return APP_BOOK_AA_WEAK;}
static struct {struct {char path[32];} book;} s_reader_session = {{"/sdcard/books/preview.txt"}};
typedef struct {unsigned count;} mock_highlight_view_t;
static const mock_highlight_view_t *reader_annotations_view(void){return NULL;}
#define book_highlights_t mock_highlight_view_t
static bool book_is_epub_comic(void){return false;}
static unsigned app_settings_book_reading_line(void){return 2;}
static const char *ttf_font_display_name(void){return "测试字体的名称";}
static unsigned app_settings_reader_full_pages(void){return 15;}
static unsigned app_settings_reader_turn_effect(void){return 1;}
static bool app_settings_reader_vertical_turn(void){return true;}
typedef enum {
    APP_READER_TAP_HORIZONTAL,
    APP_READER_TAP_VERTICAL,
    APP_READER_TAP_GRID,
    APP_READER_TAP_SWIPE,
} app_reader_tap_mode_t;
static app_reader_tap_mode_t app_settings_reader_tap_mode(void){return app_settings_reader_vertical_turn()?APP_READER_TAP_VERTICAL:APP_READER_TAP_HORIZONTAL;}
static bool reader_auto_turn_active(void){return true;}
static uint8_t app_settings_reader_auto_turn_sec(void){return 15;}

static bool app_settings_reader_shake_turn(void){return true;}
static bool app_settings_reader_statusbar(void){return true;}
#define MOGO_READER_NIGHT_27 1
static bool night;
static bool reader_night_active(void){return night;}
static bool reader_night_switch_visible(void){return true;}
static bool reader_images_hidden(void){return night;}
static const char *ui_reader_bg_settings_summary(char *buf,size_t cap){snprintf(buf,cap,"方格");return buf;}
'''
unit+=function('ui_text_fit_px',kit)+'\n'
unit+=function('ui_text_box',kit).replace('void ui_text_box(', 'static void actual_text_box(')+'\n'
unit+=r'''
static bool ordinary_turn,ripple_turn,background_paused,aa_weak_label,aa_off_label;
static void ui_text_box(uint8_t *fb,EpdRect box,int px,const char *text,enum EpdFontFlags align,bool inv){
 aa_weak_label|=!strcmp(text,"弱");aa_off_label|=!strcmp(text,"关闭");
 ordinary_turn|=!strcmp(text,"普通");ripple_turn|=!strcmp(text,"水波纹");background_paused|=!strcmp(text,"夜间暂停");
 assert(box.x>=0&&box.y>=0&&box.x+box.width<=684&&box.y+box.height<=1216);
 assert(box.width>0&&box.height>0);last_box=box;actual_text_box(fb,box,px,text,align,inv);
}
static void ui_text_box_bw(uint8_t *fb,EpdRect box,int px,const char *text,enum EpdFontFlags align,bool inv){
 ui_text_box(fb,box,px,text,align,inv);
}
'''
unit+=function('ui_text_value_box',kit)+'\n'
unit+=function('reader_controls_chapter_bar_title',ROOT/'main/apps/reader_controls_ui.c')+'\n'
unit+=function('draw_reading_font_name',typography).replace('static void draw_reading_font_name(', 'static void actual_reading_font_name(')+'\n'
unit+=r'''
static void draw_reading_font_name(uint8_t *fb,EpdRect box,const char *text){
 last_box=box;int old_slot=selected_slot;bool old_aa=antialias;
 actual_reading_font_name(fb,box,text);assert(selected_slot==old_slot&&antialias==old_aa);
}
'''
unit+=declarations()+'\n'+implementation()+'\nstatic ui_reader_settings_group_t s_reader_settings_group;\n'
unit+='static void draw_sheet_back(uint8_t *fb,int top){(void)fb;(void)top;}\n'
unit+=function('draw_sheet',book)+'\n'
for name in ('reader_more_rows', 'reader_more_top','reader_more_rect','reading_setting_rect','reading_settings_top'):
    unit+=function(name,book)+'\n'
for name in ('reader_ui_extra','reader_font_top','reader_font_card','reader_slider_rect',
             'draw_pill_slider','draw_reader_size_slider','draw_font_pair'):
    unit+=function(name,typography)+'\n'
for name in ['s_font_card','s_weight_card','s_title_style_card','s_layout_card','s_book_display_card','s_rule_card','s_antialias_card']:
    unit+=re.search(r'^#define '+name+r' .*',s,re.M)[0]+'\n'
controls=ROOT/'main/apps/reader_controls_ui.c'
controls_header=controls.with_suffix('.h').read_text()
unit+='\n'.join(re.findall(r'^#define (?:CHROME_SETTINGS_TOP .*|CHROME_ROW_.*|CHROME_PROGRESS_ROW.*)',controls_header,re.M))+'\n'
unit+=r'''
typedef int app_reader_slot_item_t;
static const char *reader_chrome_item_label(app_reader_slot_item_t item){(void)item;return "页码与全书进度";}
static bool reader_presets_has_saved(void){return false;}
static void ui_reader_presets_draw_entry(uint8_t *fb,int top,bool has_saved_presets){(void)fb;(void)top;(void)has_saved_presets;}
'''
unit+=re.search(r'typedef struct \{[^}]*\} reader_controls_chrome_t;',controls_header,re.S)[0]+'\n'
for name in ('reader_controls_chrome_row_rect','chrome_row_visible','chrome_height_button','draw_chrome_row'):
    unit+=function(name,controls)+'\n'
unit+=re.search(r'typedef struct \{[^}]*\} reader_typography_t;',s,re.S)[0]+'\n'
for name in ('reader_weight_value','reader_typography_paint'):
    unit+=function(name,typography)+'\n'
for name in ('draw_font_settings', 'draw_reader_more', 'draw_book_display', 'draw_reading_settings', 'draw_turn_settings', 'draw_auto_turn_settings'):
    unit+=function(name,book)+'\n'
unit+=function('reader_font_picker_top',typography)+'\n'+function('reader_font_pick_rect',typography)+'\n'
view=ROOT/'main/apps/reader_view.c'
header=view.with_suffix('.h').read_text()
unit+=header[header.index('#define READER_BOOKMARK_SHEET_TOP'):header.index('/// 只绘制已有正文')]
unit+=r'''
#ifndef ui_tr
#define ui_tr(text) (text)
#endif
static void ui_draw_button(uint8_t *fb,EpdRect r,const char *text,bool active){
 ui_text_box(fb,r,22,text,EPD_DRAW_ALIGN_CENTER,active);
}
static void epd_draw_line(int x,int y,int right,int bottom,uint8_t gray,uint8_t *fb){
 (void)gray;(void)fb;assert(x>=0&&right<=684&&y>=0&&bottom<=1216);
}
'''
for name in ('reader_view_bookmark_step','reader_view_bookmark_rows','reader_view_bookmark_rect','bookmark_text','reader_view_bookmarks'):
    unit+=function(name,view)+'\n'
unit+=function('fit_text',book)+'\n'
unit+=r'''
static bool overlap(EpdRect a,EpdRect b){return a.x<b.x+b.width&&b.x<a.x+a.width&&a.y<b.y+b.height&&b.y<a.y+a.height;}
static void check_night_controls(uint8_t *fb,bool locked){
 night=locked;
 aa_weak_label=aa_off_label=false;lock_count=0;draw_font_settings(fb);
 EpdRect aa=s_antialias_card;
 assert(lock_count==locked&&aa_weak_label!=locked&&aa_off_label==locked);
 if(locked)assert(lock_x==aa.x+aa.width-20&&lock_y==aa.y+aa.height/2);
 lock_count=0;background_paused=false;draw_reader_more(fb);
 EpdRect bg=reader_more_rect(3);
 assert(lock_count==locked&&background_paused==locked);
 if(locked)assert(lock_x==bg.x+bg.width-20&&lock_y==bg.y+bg.height/2);
 s_reader_settings_group=UI_READER_SETTINGS_PAGE;
 lock_count=0;draw_reading_settings(fb);
 assert(!lock_count);draw_book_display(fb);
 EpdRect images=ui_book_display_rect(scale,UI_BOOK_HIDE_IMAGES);
 assert(lock_count==locked);
 if(locked)assert(lock_x==images.x+images.width-90+49&&lock_y==images.y+images.height/2);
 s_reader_settings_group=UI_READER_SETTINGS_REFRESH;
 lock_count=0;ordinary_turn=ripple_turn=false;draw_reading_settings(fb);
 EpdRect effect=reading_setting_rect(1);
 assert(lock_count==locked&&ordinary_turn==locked&&ripple_turn!=locked);
 if(locked)assert(lock_x==effect.x+effect.width-38&&lock_y==effect.y+effect.height/2);
}
int main(void){uint8_t fb[1]={0};
 for(face=0;face<3;++face)for(scale=100;scale<=200;scale+=10){
   reader_controls_chrome_t values={.height={144,121},.visible={true,true},.progress=true};
   for(int scroll=0;scroll<=CHROME_ROW_MAX_SCROLL;scroll+=CHROME_ROW_PITCH)
     for(int row=0;row<CHROME_ROW_COUNT;++row)draw_chrome_row(fb,&values,scroll,row);
   check_night_controls(fb,true);check_night_controls(fb,false);
   assert(!antialias&&selected_slot==2);
   EpdRect ch_box={226,1004,232,64};last_box=ch_box;
   unsigned ttf_before=ttf_draws;
   reader_controls_chapter_bar_title(fb,ch_box,36,"第十八章 风起云涌之长篇章节标题测试");
   assert(!antialias&&selected_slot==2);
   assert((ttf_draws-ttf_before)==(face==0?0u:1u));
   reader_controls_chapter_bar_title(fb,ch_box,36,"序章");
   assert(!antialias&&selected_slot==2);
   assert((ttf_draws-ttf_before)==(face==0?0u:2u));
   for(s_reader_settings_group=0;s_reader_settings_group<UI_READER_SETTINGS_GROUP_COUNT;++s_reader_settings_group){
    draw_reading_settings(fb);
    for(int i=0;i<UI_READER_SETTINGS_COUNT;++i){EpdRect a=reading_setting_rect(i);
     if(ui_reader_settings_group(i)!=s_reader_settings_group){assert(!a.width&&!a.height);continue;}
     assert(a.width==612&&a.y>=reading_settings_top()+196&&a.y+a.height<=1200);
     for(int j=0;j<i;++j)if(ui_reader_settings_group(j)==s_reader_settings_group)assert(!overlap(a,reading_setting_rect(j)));
    }
   }
   draw_turn_settings(fb);
   draw_auto_turn_settings(fb);
   for(int i=0;i<7;++i){EpdRect a=reader_font_card(i);assert(a.y>=reader_font_top()+100&&a.y+a.height<=1200);for(int j=0;j<i;++j)assert(!overlap(a,reader_font_card(j)));}
   EpdRect slider=reader_slider_rect(0);assert(slider.y>reader_font_top()+100&&slider.y+slider.height<reader_font_card(0).y);
   for(int i=0;i<9;++i){EpdRect a=reader_font_pick_rect(i);assert(a.y>reader_font_picker_top()+120&&a.y+a.height<1141);for(int j=0;j<i;++j)assert(!overlap(a,reader_font_pick_rect(j)));}
   for(int edit=0;edit<2;++edit){
    const int step=reader_view_bookmark_step(scale),rows=reader_view_bookmark_rows(step,edit);
    reader_view_bookmarks_t sheet={.step=step,.row_count=rows,.pages=2,.edit=edit,.confirm=edit,.selected_count=1};
    assert(rows>=3&&rows<=READER_BOOKMARK_VISIBLE_ROWS);
    for(int row=0;row<rows;++row){
     EpdRect a=reader_view_bookmark_rect(step,row);assert(a.y+a.height<=560+(edit?520:600));
     if(row)assert(!overlap(a,reader_view_bookmark_rect(step,row-1)));
     strcpy(sheet.row[row].title,"测试书签标题｜Pagination with the original chapter title");
     sheet.row[row].chapter=row+12;sheet.row[row].page=row?0:103;sheet.row[row].current=row==0;sheet.row[row].selected=row==1;
    }
    reader_view_bookmarks_t before;
    memcpy(&before,&sheet,sizeof(before));
    unsigned was=glyphs;reader_view_bookmarks(fb,&sheet,fit_text);assert(glyphs>was);
    assert(!memcmp(&before,&sheet,sizeof(before)));
   }
 }
 assert(glyphs>500);
 scaling=false;scale=200;assert(ui_text_effective_px(30)==32);
 puts("PASS: 100–200% native glyph bounds for 3 font metrics, grouped full-width sheets/sliders/switches and shared hits, expanded font grid and bookmark rows; body scaling isolated");
}
'''
with tempfile.TemporaryDirectory(dir=ROOT/'build') as folder:
    c,b=Path(folder)/'test.c',Path(folder)/'test'
    c.write_text(unit)
    subprocess.run(['cc','-std=gnu11','-Wall','-Wextra','-Werror',str(c),'-o',str(b)],check=True)
    subprocess.run([str(b)],check=True)
