"""中文：执行真实槽位排布和列表点击分支的边界回归。
English: Exercise the real chrome layout and list-action branch at their boundaries.
"""
from pathlib import Path
import re
import subprocess
import tempfile
from home_cover_cache_host_test import function
from run_reader_baseline import toolchain
from reader_native_layout_test_support import native_layout_flags, native_layout_units

ROOT = Path(__file__).resolve().parents[1]
chrome = ROOT / 'main/book/reader_chrome.c'
book = ROOT / 'main/apps/app_book.c'
source = chrome.read_text()
page = book.read_text()
view_header = (ROOT / 'main/apps/reader_view.h').read_text()
controls = ROOT / 'main/apps/reader_controls_ui.c'
controls_header = controls.with_suffix('.h').read_text()
style = book.with_name('reader_style_settings.c')
style_header = style.with_suffix('.h').read_text()
style_source = style.read_text()
unit = r'''
#define READER_WIDTH 684
#define READER_HEIGHT 1216
#define READER_BAR_TOP 1096
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "settings.h"
#include "reader_chrome.h"
#include "reader_position.h"
typedef struct {int x,y,width,height;} EpdRect;
typedef struct {uint8_t *fb;} app_ctx_t;
typedef enum {APP_REDRAW_NONE,APP_REDRAW_PAGE,APP_REDRAW_AREA} app_redraw_t;
enum {UI_GESTURE_MOVE,UI_GESTURE_SWIPE_U,UI_GESTURE_SWIPE_D};
typedef struct {int type,x0,y0,x,y;} ui_gesture_event_t;
enum EpdFontFlags {EPD_DRAW_ALIGN_LEFT,EPD_DRAW_ALIGN_CENTER,EPD_DRAW_ALIGN_RIGHT};
enum {MODE_GL16,UI_GRAY_BLACK,UI_ICON_CHEVRON_DOWN};
static EpdRect s_area,drawn_card;
static unsigned renders,drawn_rows;
static void render(app_ctx_t *ctx,uint8_t *fb){assert(ctx->fb==fb);++renders;}
static void ui_fill_round_rect(uint8_t *fb,EpdRect card,int radius,int gray){(void)fb;(void)radius;(void)gray;drawn_card=card;++drawn_rows;}
static void ui_draw_control_frame(uint8_t *fb,EpdRect card,int radius,int gray){(void)fb;(void)card;(void)radius;(void)gray;}
static void ui_text_box(uint8_t *fb,EpdRect box,int px,const char *text,enum EpdFontFlags align,bool inverted){
 (void)fb;(void)px;(void)text;(void)align;(void)inverted;
 assert(box.x>=drawn_card.x&&box.x+box.width<=drawn_card.x+drawn_card.width);
 assert(box.y>=drawn_card.y&&box.y+box.height<=drawn_card.y+drawn_card.height);
 assert(box.y+box.height/2==drawn_card.y+drawn_card.height/2);
}
static void ui_reader_settings_switch(uint8_t *fb,EpdRect track,bool on){
 (void)fb;(void)on;
 assert(track.x>=drawn_card.x&&track.x+track.width<=drawn_card.x+drawn_card.width);
 assert(track.y>=drawn_card.y&&track.y+track.height<=drawn_card.y+drawn_card.height);
}
static void ui_draw_icon(uint8_t *fb,int x,int cy,int size,int icon,int gray){
 (void)fb;(void)x;(void)size;(void)icon;(void)gray;
 assert(cy==drawn_card.y+drawn_card.height/2);
}
enum {READER_PANEL_NONE,READER_PANEL_REFRESH_SETTINGS,READER_PANEL_CHROME_SETTINGS,READER_PANEL_CHROME_PICKER};
static app_reader_slot_item_t items[2][3];
static int s_reader_panel,s_mode;
static bool save_ok=true,progress_bar=true,statusbar=true;
enum { MARGIN_LEFT, MARGIN_RIGHT, MARGIN_TOP, MARGIN_BOTTOM, MARGIN_COUNT };
static int s_margin[MARGIN_COUNT];
bool app_settings_reader_statusbar(void){return statusbar;}
static bool saved_visible[2]={true,true};
static bool s_reader_footer_pending,s_reader_image_refresh_pending,s_reader_footer_strong,s_water_turn_pending;
static size_t s_jump_offset;
static char s_message[96];
enum {SHELF, READING};
static int s_view=READING;
static struct {reader_position_t position;} s_reader_session;
static unsigned builds,build_failures,maps,progress_saves,freed;
static EpdRect built_body;
static bool locked;
static size_t book_layout_page_start_offset(size_t page){return page*100;}
static size_t book_layout_page_for_offset(size_t offset){assert(locked);++maps;return offset/80;}
static void lock_draw(void){assert(!locked);locked=true;}
static void unlock_draw(void){assert(locked);locked=false;}
static void release_page_images(void){}
static void prepare_inline_image(void){}
static void save_progress(void){assert(!locked);++progress_saves;}
static void free_book(void){assert(!locked);++freed;}
static unsigned saves,invalidates;
static app_reader_slot_item_t app_settings_reader_chrome_item_impl(unsigned bar,unsigned slot){return items[bar][slot];}
#define app_settings_reader_chrome_item app_settings_reader_chrome_item_impl
static bool app_settings_set_reader_chrome_item_impl(unsigned bar,unsigned slot,app_reader_slot_item_t item){++saves;if(save_ok)items[bar][slot]=item;return save_ok;}
#define app_settings_set_reader_chrome_item app_settings_set_reader_chrome_item_impl
static bool reset_default(void){++saves;if(save_ok){progress_bar=true;saved_visible[0]=saved_visible[1]=true;}return save_ok;}
#define app_settings_set_reader_chrome_default reset_default
static bool set_visibility(bool header,bool footer){assert(locked);++saves;if(save_ok){saved_visible[0]=header;saved_visible[1]=footer;}return save_ok;}
#define app_settings_set_reader_chrome_visibility set_visibility
static bool set_progress_bar(bool on){assert(locked);++saves;if(save_ok)progress_bar=on;return save_ok;}
#define app_settings_set_reader_progress_bar set_progress_bar
static bool set_heights(uint8_t h,uint8_t f){assert(locked);(void)h;(void)f;++saves;return save_ok;}
#define app_settings_set_reader_chrome_heights set_heights
static void invalidate_prep(void){++invalidates;}
static void copy_text(char *to,size_t cap,const char *from){snprintf(to,cap,"%s",from);}
static bool ui_rect_hit(EpdRect r,int x,int y){return x>=r.x&&x<r.x+r.width&&y>=r.y&&y<r.y+r.height;}
static int chrome_face_width(int px,const char *text){int width=0;for(const unsigned char *p=(const unsigned char*)text;*p;++p)if((*p&0xc0)!=0x80)width+=*p<128?px/2:px;return width;}
static int epd_rotated_display_width(void){return READER_WIDTH;}
static struct {int text_calls,icon_calls,text_x,text_y,icon_x,icon_cy;enum EpdFontFlags align;char text[64];} chrome_spy;
static void chrome_spy_reset(void){memset(&chrome_spy,0,sizeof(chrome_spy));}
static void chrome_face_vc(uint8_t *fb,int x,int center_y,int px,const char *text,enum EpdFontFlags align){
 (void)fb;(void)px;++chrome_spy.text_calls;chrome_spy.text_x=x;chrome_spy.text_y=center_y;chrome_spy.align=align;snprintf(chrome_spy.text,sizeof(chrome_spy.text),"%s",text);
}
static void chrome_face_draw(uint8_t *fb,int x,int y_top,int px,const char *text,enum EpdFontFlags align){
 (void)fb;(void)px;++chrome_spy.text_calls;chrome_spy.text_x=x;chrome_spy.text_y=y_top;chrome_spy.align=align;snprintf(chrome_spy.text,sizeof(chrome_spy.text),"%s",text);
}
static void ui_nav_battery_draw(uint8_t *fb,int x,int cy){
 (void)fb;++chrome_spy.icon_calls;chrome_spy.icon_x=x;chrome_spy.icon_cy=cy;
}
'''
unit += '\n'.join(re.findall(r'^#define CHROME_.*', source, re.M)) + '\n'
unit += re.search(r'typedef struct \{\s*app_reader_slot_item_t item;.*?\} chrome_slot_t;', source, re.S)[0] + '\n'
for name in ('chrome_copy', 'cut_last_utf8', 'slot_text', 'slot_measure', 'slot_trim', 'layout_slots',
             'slot_place', 'slot_battery_icon_left', 'reader_chrome_draw_header',
             'reader_chrome_draw_footer_row', 'reader_chrome_header_fingerprint'):
    unit += function(name, chrome) + '\n'
unit += '\n'.join(re.findall(r'^#define (?:CHROME_.*|READER_CHROME_ITEM_ROWS .*)', controls_header, re.M)) + '\n'
unit += re.search(r'static const app_reader_slot_item_t s_chrome_item_order\[\] = \{.*?\};', controls.read_text(), re.S)[0] + '\n'
for name in ('reader_controls_chrome_t', 'reader_controls_chrome_kind_t', 'reader_controls_chrome_action_t'):
    unit += re.search(r'typedef (?:struct|enum) \{[^}]*\} '+name+r';', controls_header, re.S)[0] + '\n'
unit += f'\n#include "{ROOT / "main/book/reader_reflow.h"}"\n'
for name in ('reader_style_chrome_geometry_t', 'reader_style_chrome_event_t', 'reader_style_chrome_trial_t'):
    unit += re.search(r'typedef (?:struct|enum) \{[^}]*\} '+name+r';', style_header, re.S)[0] + '\n'
unit += re.search(r'static reader_style_chrome_geometry_t s_reader_chrome = \{.*?\};', page, re.S)[0] + '\n'
unit += '\n'.join(re.findall(r'^#define s_(?:chrome_(?:height|visible)|reader_progress_bar) .*', page, re.M)) + '\n'
unit += style_source[style_source.index('static struct {'):style_source.index('static struct { int scroll;')]
unit += '#define ui_tr(s) (s)\n'
unit += '\n'.join(re.findall(r'^#define UI_LOCK_(?:WIDTH|HEIGHT) .*', (ROOT / 'main/ui/ui_kit.h').read_text(), re.M)) + '\n'
unit += '\n'.join(re.findall(r'^#define UI_BAR_(?:TOP|H|MARGIN) .*', (ROOT / 'main/ui/ui_kit.h').read_text(), re.M)) + '\n'
unit += '\n'.join(re.findall(r'^#define READER_(?:FOOTER|EDGE)_PROGRESS_SPACE .*', page, re.M)) + '\n'
unit += re.search(r'^#define READER_FOOTER_PROGRESS_SPACE .*', view_header, re.M)[0] + '\n'
for name in ('reader_footer_height', 'reader_area', 'body_rect_for_tracking', 'progress_rect'):
    unit += function(name, book) + '\n'
unit += r'''
static bool reader_reflow_build(size_t offset,size_t *page){
 assert(locked);++builds;built_body=body_rect_for_tracking(0);
 if(build_failures){--build_failures;return false;}
 const size_t prepared=book_layout_page_for_offset(offset);
 if(page)*page=prepared;
 return true;
}
'''
unit += function('reader_sheet_back_rect', book) + '\n'
for name in ('reader_controls_chrome_row_rect', 'reader_controls_chrome_pick_rect', 'chrome_row_visible',
             'chrome_height_button', 'reader_controls_chrome_hit'):
    unit += function(name, controls) + '\n'
unit += function('reader_chrome_item_label', chrome) + '\n'
unit += function('draw_chrome_row', controls) + '\n'
unit += function('chrome_snapshot', style) + '\n'
unit += r'''
static EpdRect chrome_row_rect(int row){return reader_controls_chrome_row_rect(s_chrome.scroll,row);}
static EpdRect chrome_pick_card(int row){return reader_controls_chrome_pick_rect(s_chrome.pick_scroll,row);}
'''
for name in ('style_scroll', 'reader_style_chrome_scroll', 'reader_style_chrome_tap'):
    unit += function(name, style) + '\n'
unit += function('reader_style_scroll_present', book) + '\n'
unit += function('reader_reflow_trial_locked', ROOT / 'main/book/reader_reflow.c') + '\n'
unit += re.search(r'typedef struct \{[^}]+\} chrome_trial_t;', style_source, re.S)[0] + '\n'
for name in ('chrome_stage', 'chrome_persist', 'reader_style_chrome_apply_locked'):
    unit += function(name, style) + '\n'
unit += function('apply_reader_chrome', book) + '\n'
unit += r'''
static app_redraw_t scroll_chrome(app_ctx_t *ctx,const ui_gesture_event_t *ev,bool picker){
 EpdRect dirty;
 return reader_style_chrome_scroll(picker,ev,&dirty)?reader_style_scroll_present(ctx,dirty):APP_REDRAW_NONE;
}
static app_redraw_t change_chrome(reader_controls_chrome_kind_t kind,unsigned bar,int delta){
 const reader_controls_chrome_action_t intent={.kind=kind,.bar=bar,.delta=delta};
 return apply_reader_chrome(&intent);
}
'''
action = function('reader_panel_action', book)
start = action.index('    if (s_reader_panel == READER_PANEL_CHROME_SETTINGS ||')
end = action.index('    if (s_reader_panel == READER_PANEL_TURN_SETTINGS)', start)
unit += 'static app_redraw_t action(app_ctx_t *ctx,int x,int y){(void)ctx;\n' + action[start:end] + 'return APP_REDRAW_NONE;}\n'
unit += r'''
static void check_layout(reader_chrome_data_t *d){
 chrome_slot_t slots[3];layout_slots(d,false,28,36,648,slots);
 int end=36-24;
 for(int i=0;i<3;++i)if(slots[i].drawn&&slots[i].width){
  int x=i==0?36:i==1?342-slots[i].width/2:648-slots[i].width;
  assert(x>=36&&x+slots[i].width<=648&&x>=end+24);
  end=x+slots[i].width;
 }
}
int main(void){
 reader_chrome_data_t data={.title="这是一本标题非常长的测试图书用于确认排布",.chapter="这是一个需要截短的章节名称防止覆盖页码",.clock="12:34",.date="11-01 周日",.page=122,.page_count=123,.percent=99,.battery=100};
 items[1][0]=APP_READER_SLOT_CHAPTER;items[1][1]=APP_READER_SLOT_BLANK;items[1][2]=APP_READER_SLOT_PAGE_PROGRESS;
 check_layout(&data);
 for(unsigned a=0;a<APP_READER_SLOT_COUNT;++a)for(unsigned b=0;b<APP_READER_SLOT_COUNT;++b)for(unsigned c=0;c<APP_READER_SLOT_COUNT;++c){
  items[1][0]=a;items[1][1]=b;items[1][2]=c;check_layout(&data);
  data.page=123455;data.page_count=123456;data.percent=100;check_layout(&data);
  data.clock="";data.date="";check_layout(&data);data.clock="12:34";data.date="11-01 周日";
 }
 // 电量百分比·电量图标：三格排布、右侧与状态栏对齐、未知电量与指纹更新。
 // Battery percentage + icon: three-slot geometry, status-bar right alignment, unknown percent and fingerprint updates.
 assert(!strcmp(reader_chrome_item_label(APP_READER_SLOT_BATTERY_ICON),"电量百分比·电量图标"));
 {
  const int pct_w=chrome_face_width(28,"85%");
  const int combo_w=pct_w+CHROME_BATTERY_GAP+CHROME_ICON_W;
  reader_chrome_data_t bd={.battery=85,.charging=false};
  for(unsigned slot=0;slot<3;++slot){
   items[0][0]=items[0][1]=items[0][2]=APP_READER_SLOT_BLANK;
   items[0][slot]=APP_READER_SLOT_BATTERY_ICON;
   chrome_spy_reset();
   reader_chrome_draw_header(NULL,&bd,40);
   assert(chrome_spy.text_calls==1&&chrome_spy.icon_calls==1&&!strcmp(chrome_spy.text,"85%"));
   assert(chrome_spy.align==EPD_DRAW_ALIGN_RIGHT&&chrome_spy.text_y==40&&chrome_spy.icon_cy==40);
   assert(chrome_spy.icon_x-chrome_spy.text_x==CHROME_BATTERY_GAP);
   if(slot==0)assert(chrome_spy.text_x-pct_w==36);
   else if(slot==1)assert(chrome_spy.icon_x+CHROME_ICON_W-(chrome_spy.text_x-pct_w)==combo_w);
   else assert(chrome_spy.icon_x==READER_WIDTH-78&&chrome_spy.text_x==READER_WIDTH-89);
   items[1][0]=items[1][1]=items[1][2]=APP_READER_SLOT_BLANK;
   items[1][slot]=APP_READER_SLOT_BATTERY_ICON;
   chrome_spy_reset();
   reader_chrome_draw_footer_row(NULL,&bd,1140,28,36,648);
   assert(chrome_spy.text_calls==1&&chrome_spy.icon_calls==1&&!strcmp(chrome_spy.text,"85%"));
   assert(chrome_spy.text_y==1154&&chrome_spy.icon_cy==1154&&chrome_spy.icon_x-chrome_spy.text_x==CHROME_BATTERY_GAP);
   if(slot==2)assert(chrome_spy.icon_x==READER_WIDTH-78&&chrome_spy.text_x==READER_WIDTH-89);
  }
  // 全部自定义文字槽位在页眉与页脚均通过阅读字体入口绘制，不绕过 chrome_face_* 直接落到内建字体。
  // Every custom text slot paints through chrome_face_* in header and footer without bypassing to ui_text_fixed*.
  for(unsigned item=0;item<APP_READER_SLOT_COUNT;++item){
   items[0][0]=items[0][1]=items[0][2]=APP_READER_SLOT_BLANK;
   items[1][0]=items[1][1]=items[1][2]=APP_READER_SLOT_BLANK;
   items[0][2]=(app_reader_slot_item_t)item;
   items[1][2]=(app_reader_slot_item_t)item;
   const bool has_text=item!=APP_READER_SLOT_BLANK&&item!=APP_READER_SLOT_ICON_BATTERY;
   const bool has_icon=item==APP_READER_SLOT_ICON_BATTERY||item==APP_READER_SLOT_BATTERY_ICON;
   chrome_spy_reset();
   reader_chrome_draw_header(NULL,&data,40);
   assert(chrome_spy.text_calls==(has_text?1:0)&&chrome_spy.icon_calls==(has_icon?1:0));
   chrome_spy_reset();
   reader_chrome_draw_footer_row(NULL,&data,1140,28,36,648);
   assert(chrome_spy.text_calls==(has_text?1:0)&&chrome_spy.icon_calls==(has_icon?1:0));
  }
  items[0][0]=items[0][1]=APP_READER_SLOT_BLANK;
  items[0][2]=APP_READER_SLOT_BATTERY_ICON;
  const uint32_t fp_85=reader_chrome_header_fingerprint(&bd);
  bd.charging=true;
  assert(reader_chrome_header_fingerprint(&bd)!=fp_85);
  bd.battery=-1;bd.charging=false;
  chrome_spy_reset();
  reader_chrome_draw_header(NULL,&bd,40);
  assert(chrome_spy.text_calls==1&&chrome_spy.icon_calls==1&&!strcmp(chrome_spy.text,"--%"));
  assert(reader_chrome_header_fingerprint(&bd)!=fp_85);
 }
 app_ctx_t ctx={0};
 assert(CHROME_ROW_VISIBLE==10&&CHROME_ROW_COUNT==10&&CHROME_ROW_MAX_SCROLL==0&&CHROME_ROW_HEIGHT<80);
 assert(CHROME_ROW_TOP>=CHROME_SETTINGS_TOP+92&&CHROME_ROW_TOP<=CHROME_SETTINGS_TOP+108);
 assert(CHROME_ROW_TOP+CHROME_ROW_VIEW_HEIGHT<=1174);
 for(int row=0;row<CHROME_ROW_COUNT;++row)
  assert(row < CHROME_ROW_VISIBLE || !chrome_row_visible(chrome_row_rect(row),CHROME_ROW_TOP,CHROME_ROW_VIEW_HEIGHT));
 for(s_chrome.scroll=0;s_chrome.scroll<=CHROME_ROW_MAX_SCROLL;s_chrome.scroll+=CHROME_ROW_PITCH){
  drawn_rows=0;
  reader_controls_chrome_t values=chrome_snapshot(&s_reader_chrome);
  for(int row=0;row<CHROME_ROW_COUNT;++row)draw_chrome_row(NULL,&values,s_chrome.scroll,row);
  assert(drawn_rows==CHROME_ROW_VISIBLE);
  s_reader_panel=READER_PANEL_CHROME_SETTINGS;unsigned before=saves;
  assert(action(&ctx,300,1193)==APP_REDRAW_NONE&&s_reader_panel==READER_PANEL_CHROME_SETTINGS&&saves==before);
  assert(action(&ctx,300,CHROME_ROW_TOP-1)==APP_REDRAW_NONE);
  assert(action(&ctx,300,CHROME_ROW_TOP+CHROME_ROW_VIEW_HEIGHT)==APP_REDRAW_NONE);
  assert(action(&ctx,300,CHROME_ROW_TOP+CHROME_ROW_HEIGHT)==APP_REDRAW_NONE);
  for(int row=0;row<CHROME_ROW_COUNT;++row){
   EpdRect card=chrome_row_rect(row);
   if(card.y<CHROME_ROW_TOP||card.y+card.height>CHROME_ROW_TOP+CHROME_ROW_VIEW_HEIGHT)continue;
   s_reader_panel=READER_PANEL_CHROME_SETTINGS;
   assert(action(&ctx,(row==6||row==8)?600:card.x,card.y)==APP_REDRAW_PAGE);
   if(row<6)assert(s_reader_panel==READER_PANEL_CHROME_PICKER&&s_chrome.bar==(unsigned)row/3&&s_chrome.slot==(unsigned)row%3);
  }
 }
 // 显隐整行四角均触发重排，失败恢复旧布局；滑出行边界无效。
 // Every corner reflows visibility, failures restore the old layout, and out-of-row taps are inert.
 s_chrome.scroll=CHROME_ROW_MAX_SCROLL;s_reader_panel=READER_PANEL_CHROME_SETTINGS;
 EpdRect progress=chrome_row_rect(CHROME_PROGRESS_ROW);
 assert(chrome_row_visible(progress,CHROME_ROW_TOP,CHROME_ROW_VIEW_HEIGHT));
 const int points[4][2]={{progress.x,progress.y},{progress.x+progress.width-1,progress.y},
  {progress.x,progress.y+progress.height-1},{progress.x+progress.width-1,progress.y+progress.height-1}};
 for(unsigned footer=0;footer<2;++footer)for(unsigned status=0;status<2;++status)
 for(unsigned fail=0;fail<2;++fail)for(unsigned i=0;i<4;++i){
  statusbar=status;s_chrome_visible[1]=footer;save_ok=!fail;progress_bar=s_reader_progress_bar=true;s_chrome.error=NULL;
  unsigned old_builds=builds,old_invalidates=invalidates;
  assert(action(&ctx,points[i][0],points[i][1])==APP_REDRAW_PAGE);
  assert(progress_bar==(bool)fail&&s_reader_progress_bar==progress_bar);
  assert(builds==old_builds+(fail?2:1)&&!locked&&invalidates==old_invalidates+1);
  assert((s_chrome.error!=0)==(bool)fail&&s_reader_panel==READER_PANEL_CHROME_SETTINGS);
 }
 save_ok=true;unsigned progress_saves_before=saves;
 assert(action(&ctx,progress.x,progress.y+progress.height)==APP_REDRAW_NONE&&saves==progress_saves_before);
 progress_bar=s_reader_progress_bar=false;statusbar=true;
 assert(action(&ctx,36,chrome_row_rect(CHROME_ROW_COUNT-1).y)==APP_REDRAW_PAGE&&progress_bar);
 for(s_chrome.pick_scroll=0;s_chrome.pick_scroll<=CHROME_PICK_MAX_SCROLL;s_chrome.pick_scroll+=CHROME_PICK_PITCH){
  s_reader_panel=READER_PANEL_CHROME_PICKER;unsigned before=saves;
  assert(action(&ctx,300,1186)==APP_REDRAW_NONE&&saves==before);
  for(int row=0;row<READER_CHROME_ITEM_ROWS;++row){
   EpdRect card=chrome_pick_card(row);
   if(card.y<CHROME_PICK_TOP||card.y+card.height>CHROME_PICK_TOP+CHROME_PICK_VIEW_HEIGHT)continue;
   s_reader_panel=READER_PANEL_CHROME_PICKER;
   assert(action(&ctx,card.x+1,card.y+1)==APP_REDRAW_PAGE&&items[s_chrome.bar][s_chrome.slot]==s_chrome_item_order[row]);
  }
 }
 // 选择失败保留选择器，不提交设置或让预绘失效；成功一次才返回。
 // A failed item write stays in the picker with the old setting and prefetch; success returns once.
 s_reader_panel=READER_PANEL_CHROME_PICKER;s_chrome.pick_scroll=0;s_chrome.bar=0;s_chrome.slot=0;
 EpdRect item=chrome_pick_card(0);
 const app_reader_slot_item_t other=s_chrome_item_order[1];
 items[0][0]=other;save_ok=false;
 unsigned before_pick_invalidate=invalidates;
 assert(action(&ctx,item.x,item.y)==APP_REDRAW_PAGE&&s_reader_panel==READER_PANEL_CHROME_PICKER);
 assert(items[0][0]==other&&s_chrome.error&&invalidates==before_pick_invalidate);
 save_ok=true;
 assert(action(&ctx,item.x,item.y)==APP_REDRAW_PAGE&&s_reader_panel==READER_PANEL_CHROME_SETTINGS);
 assert(items[0][0]==s_chrome_item_order[0]&&!s_chrome.error&&invalidates==before_pick_invalidate+1);
 s_chrome.scroll=CHROME_ROW_MAX_SCROLL;s_reader_panel=READER_PANEL_CHROME_SETTINGS;save_ok=false;
 EpdRect reset=chrome_row_rect(CHROME_ROW_COUNT-1);action(&ctx,300,reset.y+20);assert(s_chrome.error);
 // 全部默认时仍恢复项目偏好，但不重排正文或写阅读进度。
 // Reset still saves item preferences when the geometry is already default, without reflow or a resume write.
 s_reader_chrome=(reader_style_chrome_geometry_t){.heights={80,57},.visible={true,true},.progress=true};
 save_ok=true;
 unsigned before_reset_builds=builds,before_reset_resume=progress_saves,before_reset_saves=saves;
 assert(action(&ctx,300,reset.y+20)==APP_REDRAW_PAGE&&!s_chrome.error);
 assert(builds==before_reset_builds&&progress_saves==before_reset_resume&&saves==before_reset_saves+1);
 for(unsigned full=0;full<2;++full)for(unsigned bar=0;bar<2;++bar)for(unsigned fail=0;fail<4;++fail){
  progress_bar=s_reader_progress_bar=true;s_chrome_visible[0]=s_chrome_visible[1]=true;
  statusbar=full;s_chrome_height[0]=80;s_chrome_height[1]=57;
  s_reader_session.position.page=3;builds=maps=progress_saves=freed=0;
  save_ok=fail!=3;build_failures=fail==1?1:fail==2?2:0;s_view=READING;
  assert(change_chrome(READER_CHROME_ACTION_HEIGHT,bar,1)==APP_REDRAW_PAGE);
  bool success=fail==0;
  assert(!locked&&s_chrome_height[0]==(success&&bar==0?88:80)&&s_chrome_height[1]==(success&&bar==1?65:57));
  assert(s_reader_session.position.page==(success?300/80:3));
  assert(maps==(fail==3?2:fail==2?0:1)&&progress_saves==success);
  assert(builds==(success?1:2));assert(freed==(fail==2));
 }
 // 两种阅读模式、显隐双向、默认恢复及全部失败路径均保留当前位置和持久化边界。
 // Both modes, toggle directions, defaults and all failure paths preserve the anchor and persistence boundary.
 for(unsigned full=0;full<2;++full)for(unsigned previous=0;previous<2;++previous)
 for(unsigned reset=0;reset<2;++reset)for(unsigned fail=0;fail<4;++fail){
  statusbar=full;progress_bar=s_reader_progress_bar=previous;
  s_chrome_height[0]=80;s_chrome_height[1]=57;s_reader_session.position.page=3;
  builds=maps=progress_saves=freed=0;s_jump_offset=42;s_view=READING;s_chrome.error=NULL;
  s_chrome_visible[0]=saved_visible[0]=false;s_chrome_visible[1]=saved_visible[1]=true;
  bool next=reset||!previous,reflow=next!=previous || reset;
  save_ok=fail!=3;build_failures=reflow?(fail==1?1:fail==2?2:0):0;
  app_redraw_t result=change_chrome(reset?READER_CHROME_ACTION_RESET:READER_CHROME_ACTION_PROGRESS,0,0);
  bool success=save_ok&&(!reflow||fail==0);
  assert(result==APP_REDRAW_PAGE&&!locked);
  assert(s_reader_progress_bar==(success?next:previous)&&progress_bar==s_reader_progress_bar);
  assert(s_chrome_visible[0]==(success&&reset)&&s_chrome_visible[1]);
  assert(saved_visible[0]==s_chrome_visible[0]&&saved_visible[1]==s_chrome_visible[1]);
  assert(builds==(reflow?(success?1:2):0)&&maps==(reflow?(fail==3?2:fail==2?0:1):0));
  assert(progress_saves==(success&&reflow));
  assert(s_reader_session.position.page==(success&&reflow?300/80:3));
  assert(s_jump_offset==(success&&reflow?SIZE_MAX:42));
  assert(freed==(reflow&&fail==2)&&s_view==(freed?SHELF:READING));
  if(!success&&!freed)assert(s_chrome.error);
  if(reflow&&!freed){
   EpdRect expected=body_rect_for_tracking(0);
   assert(!memcmp(&built_body,&expected,sizeof(expected)));
  }
 }
 // 每个信息栏、两个方向与保存/试排/回滚失败；所有显隐变化都围绕当前位置重排。
 // Each bar, both directions and save/build/rollback failures; all visibility changes reflow around the current anchor.
 for(unsigned full=0;full<2;++full)for(unsigned old=0;old<4;++old)
 for(unsigned bar=0;bar<2;++bar)for(unsigned fail=0;fail<4;++fail){
  statusbar=full;bool previous[2]={old&1,old&2},next[2]={old&1,old&2};
  next[bar]=!next[bar];
  for(unsigned i=0;i<2;++i)s_chrome_visible[i]=saved_visible[i]=previous[i];
  s_reader_session.position.page=3;builds=maps=progress_saves=freed=0;
  s_jump_offset=42;s_view=READING;s_chrome.error=NULL;
  save_ok=fail!=3;build_failures=fail==1?1:fail==2?2:0;
  assert(change_chrome(READER_CHROME_ACTION_VISIBILITY,bar,0)==APP_REDRAW_PAGE);
  bool success=save_ok&&fail==0;
  for(unsigned i=0;i<2;++i){
   assert(s_chrome_visible[i]==(success?next[i]:previous[i]));
   assert(saved_visible[i]==s_chrome_visible[i]);
  }
  assert(!locked&&builds==(success?1:2));
  assert(maps==(fail==3?2:fail==2?0:1)&&progress_saves==success);
  assert(s_reader_session.position.page==(success?300/80:3));
  assert(s_jump_offset==(success?SIZE_MAX:42));
  assert(freed==(fail==2)&&s_view==(freed?SHELF:READING));
  if(!success&&!freed)assert(s_chrome.error);
  if(!freed){EpdRect expected=body_rect_for_tracking(0);assert(!memcmp(&built_body,&expected,sizeof(expected)));}
 }
 for(unsigned full=0;full<2;++full)for(unsigned fail=0;fail<4;++fail){
  statusbar=full;progress_bar=s_reader_progress_bar=true;
  s_chrome_height[0]=144;s_chrome_height[1]=121;
  s_chrome_visible[0]=saved_visible[0]=false;s_chrome_visible[1]=saved_visible[1]=false;
  s_reader_session.position.page=3;builds=maps=progress_saves=freed=0;s_view=READING;
  save_ok=fail!=3;build_failures=fail==1?1:fail==2?2:0;
  assert(change_chrome(READER_CHROME_ACTION_RESET,0,0)==APP_REDRAW_PAGE);
  bool success=save_ok&&fail==0;
  assert(s_chrome_height[0]==(success?80:144)&&s_chrome_height[1]==(success?57:121));
  assert(s_chrome_visible[0]==success&&s_chrome_visible[1]==success);
  assert(saved_visible[0]==success&&saved_visible[1]==success);
  assert(builds==(success?1:2)&&maps==(fail==3?2:fail==2?0:1));
  assert(freed==(fail==2));
 }
 s_chrome_visible[0]=s_chrome_visible[1]=true;
 // Every bar/status/progress/height combination shares pagination and refresh bounds.
 for(unsigned status=0;status<2;++status)
 for(int header=64;header<=144;header+=8)for(int footer=57;footer<=121;footer+=8)
 for(unsigned progress=0;progress<2;++progress)for(unsigned visible=0;visible<4;++visible){
  statusbar=status;s_chrome_height[0]=header;s_chrome_height[1]=footer;
  s_reader_progress_bar=progress;s_chrome_visible[0]=visible&1;s_chrome_visible[1]=visible&2;
  s_margin[0]=18;s_margin[1]=30;s_margin[2]=12;s_margin[3]=24;
  EpdRect body=body_rect_for_tracking(0),area=reader_area(),footer_rect=progress_rect();
  int expected_top=(status?80:0)+(s_chrome_visible[0]?header:0);
  int expected_bottom=UI_LOCK_HEIGHT-(s_chrome_visible[1]?UI_BAR_MARGIN+footer-(progress?0:19):(progress?12:0));
  assert(area.y==expected_top&&area.y+area.height==expected_bottom);
  assert(body.x==18&&body.width==READER_WIDTH-48&&body.y==expected_top+9+12);
  assert(body.y+body.height+24+9==expected_bottom);
  assert(footer_rect.height==(s_chrome_visible[1]?footer-(progress?0:19):(progress?12:0)));
  assert(expected_bottom==footer_rect.y);
 }
 // 隐藏栏高度不重排，但切换屏底进度线须重排并映射阅读锚点。
 // Hidden bar heights skip reflow; toggling the bottom line reflows and remaps the reading anchor.
 s_chrome_visible[0]=s_chrome_visible[1]=false;save_ok=true;build_failures=0;
 s_chrome_height[0]=80;s_chrome_height[1]=57;s_reader_progress_bar=true;
 builds=maps=progress_saves=0;s_reader_session.position.page=3;
 for(unsigned bar=0;bar<2;++bar)assert(change_chrome(READER_CHROME_ACTION_HEIGHT,bar,1)==APP_REDRAW_PAGE);
 assert(s_chrome_height[0]==88&&s_chrome_height[1]==65);
 assert(builds==0&&maps==0&&progress_saves==0&&s_reader_session.position.page==3);
 change_chrome(READER_CHROME_ACTION_PROGRESS,0,0);
 assert(!s_reader_progress_bar&&builds==1&&maps==1&&progress_saves==1);
 assert(s_reader_session.position.page==300/80);
 s_chrome_visible[0]=s_chrome_visible[1]=true;
 progress_bar=s_reader_progress_bar=true;statusbar=true;
 save_ok=true;statusbar=true;s_chrome_height[0]=APP_READER_HEADER_HEIGHT_MAX;s_chrome_height[1]=57;
 s_chrome.scroll=0;s_reader_panel=READER_PANEL_CHROME_SETTINGS;
 EpdRect height=chrome_row_rect(6);unsigned before=saves;
 assert(action(&ctx,602,height.y+48)==APP_REDRAW_NONE&&saves==before);
 assert(action(&ctx,474,height.y+48)==APP_REDRAW_NONE&&saves==before);
 assert(action(&ctx,374,height.y+48)==APP_REDRAW_PAGE&&s_chrome_height[0]==APP_READER_HEADER_HEIGHT_MAX-8);
 // 高度与显隐命中独立：开关两侧边界均可点，数字/间隙不改值。
 // Height and visibility have separate hits; labels/switch bounds toggle, numeric/gaps are inert.
 for(unsigned bar=0;bar<2;++bar){
  EpdRect card=chrome_row_rect(6+bar);
  const int xs[]={36,218,286,319};
  for(unsigned i=0;i<sizeof(xs)/sizeof(*xs);++i){
   bool old=s_chrome_visible[bar],other=s_chrome_visible[1-bar];
   assert(action(&ctx,xs[i],card.y+20)==APP_REDRAW_PAGE);
   assert(s_chrome_visible[bar]!=old&&s_chrome_visible[1-bar]==other);
  }
  unsigned before=saves;
  assert(action(&ctx,320,card.y+20)==APP_REDRAW_NONE&&saves==before);
 }
 // 主面板无滚动；内容选择保留整行滚动、边界与拖动锁存。
 // The settings sheet stays fixed; picker scrolling retains bounds and drag latching.
 s_chrome.pick_scroll=0;s_chrome.pick_drag=false;
 ui_gesture_event_t ev={.type=UI_GESTURE_SWIPE_U,.x0=300,.x=300,.y0=CHROME_ROW_TOP+120,.y=CHROME_ROW_TOP};
 unsigned old_renders=renders;
 assert(scroll_chrome(&ctx,&ev,false)==APP_REDRAW_NONE&&renders==old_renders);
 ev.y0=CHROME_PICK_TOP+120;ev.y=CHROME_PICK_TOP;
 for(int expected=CHROME_PICK_PITCH;expected<=CHROME_PICK_MAX_SCROLL;expected+=CHROME_PICK_PITCH){
  assert(scroll_chrome(&ctx,&ev,true)==APP_REDRAW_AREA);
  assert(s_chrome.pick_scroll==expected&&s_area.y==CHROME_PICK_TOP&&s_area.height==CHROME_PICK_VIEW_HEIGHT);
 }
 assert(s_chrome.pick_scroll==CHROME_PICK_MAX_SCROLL);
 old_renders=renders;
 assert(scroll_chrome(&ctx,&ev,true)==APP_REDRAW_NONE&&renders==old_renders);
 ev.type=UI_GESTURE_SWIPE_D;
 for(int expected=CHROME_PICK_MAX_SCROLL-CHROME_PICK_PITCH;expected>=0;expected-=CHROME_PICK_PITCH){
  assert(scroll_chrome(&ctx,&ev,true)==APP_REDRAW_AREA&&s_chrome.pick_scroll==expected);
 }
 assert(scroll_chrome(&ctx,&ev,true)==APP_REDRAW_NONE);
 ev.type=UI_GESTURE_MOVE;ev.y=ev.y0-107;
 assert(scroll_chrome(&ctx,&ev,true)==APP_REDRAW_NONE&&!s_chrome.pick_drag);
 ev.y=ev.y0-120;ev.x=ev.x0+140;
 assert(scroll_chrome(&ctx,&ev,true)==APP_REDRAW_NONE&&!s_chrome.pick_drag);
 ev.x=ev.x0;
 assert(scroll_chrome(&ctx,&ev,true)==APP_REDRAW_AREA&&s_chrome.pick_drag);
 assert(scroll_chrome(&ctx,&ev,true)==APP_REDRAW_NONE&&s_chrome.pick_drag);
 ev.type=UI_GESTURE_SWIPE_U;
 assert(scroll_chrome(&ctx,&ev,true)==APP_REDRAW_NONE&&!s_chrome.pick_drag);
 const int outside_y[]={CHROME_PICK_TOP-1,CHROME_PICK_TOP+CHROME_PICK_VIEW_HEIGHT};
 for(unsigned i=0;i<2;++i){
  ev.y0=outside_y[i];old_renders=renders;
  assert(scroll_chrome(&ctx,&ev,true)==APP_REDRAW_NONE&&renders==old_renders);
 }
 puts("PASS: all chrome slot combinations stay bounded and disjoint; visible rows alone accept taps; reset reports failures");
 (void)s_mode;
}
'''
with tempfile.TemporaryDirectory(dir=ROOT / 'build') as folder:
    path = Path(folder)
    (path / 'test.c').write_text(unit)
    env, compiler = toolchain(path)
    subprocess.run(compiler + ['-std=gnu11', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                    '-I'+str(ROOT/'main/settings'), '-I'+str(ROOT/'main/book'), '-I'+str(ROOT/'tools/settings_backup_stubs'),
                    str(path/'test.c'), '-o', str(path/'test')], env=env, check=True)
    subprocess.run([str(path/'test')], env=env, check=True)

# 复用分页测试的字体替身，正文尺寸与分页器均取真实源码。
# Reuse the layout test's font fixture with real reader geometry and the real paginator.
layout_unit = (ROOT / "tools/book_layout_font_fixture.inc").read_text()
layout_unit += r'''
#define READER_WIDTH 684
#define READER_HEIGHT 1216
#define READER_BAR_TOP 1096
#define UI_LOCK_WIDTH 684
#define UI_LOCK_HEIGHT 1216
#define UI_BAR_TOP 1096
#define UI_BAR_H 96
#define UI_BAR_MARGIN 24
#define READER_FOOTER_PROGRESS_SPACE 19
#define READER_EDGE_PROGRESS_SPACE 12
static bool aa=true;
static int fine;
bool ttf_get_antialias(void){return aa;}
void ttf_set_antialias(bool on){aa=on;}
int ttf_get_stroke_adjust_fine(void){return fine;}
void ttf_set_stroke_adjust_fine_scoped(int value){fine=value;}
static unsigned warmed;
bool ttf_warm_bounds_px(int px,const uint32_t *cps,size_t count){
 assert(px>0 && count>=2 && count<=64 && ttf_font_selected()==TTF_FONT_SLOT_SYSTEM);
 for(size_t i=0;i<count;++i)assert(cps[i]>127);
 warmed+=(unsigned)count;return true;
}
void ttf_measure_line_px(int px,const char *text,int *above,int *below){(void)text;*above=px;*below=0;}
void ttf_draw_text_px_italic_observed(uint8_t *fb,int x,int y,int px,const char *text,uint8_t fg,uint8_t bg,const ttf_glyph_observer_t *ob){
 ttf_draw_text_px_spaced_observed(fb,x,y,px,text,0,fg,bg,ob);
}
int epd_rotated_display_width(void){return READER_WIDTH;}
int epd_rotated_display_height(void){return READER_HEIGHT;}
void epd_draw_pixel(int x,int y,uint8_t gray,uint8_t *fb){(void)x;(void)y;(void)gray;(void)fb;}
enum { MARGIN_LEFT, MARGIN_RIGHT, MARGIN_TOP, MARGIN_BOTTOM, MARGIN_COUNT };
static bool statusbar=true,s_reader_progress_bar=true;
static int s_chrome_height[2]={80,57},s_margin[MARGIN_COUNT]={36,36,0,0};
static bool s_chrome_visible[2]={true,true};
static bool app_settings_reader_statusbar(void){return statusbar;}
'''
for name in ('reader_footer_height', 'reader_area', 'body_rect_for_tracking'):
    layout_unit += function(name, book) + '\n'
layout_unit += r'''
int main(void){
 char text[4097];for(size_t i=0;i<sizeof(text)-1;++i)text[i]="abcdefghijklmnopqrstuvxyz"[i%25];text[4096]=0;
 const int sizes[]={18,24,36,48,60,72,90};unsigned gained[4]={0};uint8_t fb=0;
 for(unsigned full=0;full<2;++full)for(unsigned size=0;size<sizeof(sizes)/sizeof(sizes[0]);++size){
 for(unsigned line=100;line<=200;line+=10)for(int footer=57;footer<=121;footer+=64)
 for(unsigned variant=0;variant<4;++variant){
  s_chrome_visible[0]=s_chrome_visible[1]=true;
  int px=sizes[size];statusbar=full;s_chrome_height[1]=footer;s_reader_progress_bar=true;
  book_layout_set_spacing(line,0);book_layout_set_first_line_indent(0);
  EpdRect shown=body_rect_for_tracking(0);
  assert(book_layout_build_plain(text,strlen(text),shown,px,0,false,NULL));
  size_t shown_end=book_layout_page_start_offset(1),anchor=book_layout_page_start_offset(2);
  size_t shown_pages=book_layout_page_count();
  assert(shown_end&&shown_pages>2);
  book_layout_draw_cursor_t old_cursor={0};drawn[0]=0;
  assert(book_layout_draw_slice(&fb,0,shown,px,&old_cursor)==0);
  if(variant==0)s_reader_progress_bar=false;
  else {
   s_chrome_visible[0]=variant==2;
   s_chrome_visible[1]=variant==1;
  }
  EpdRect hidden=body_rect_for_tracking(0);
  size_t page=SIZE_MAX;
  assert(book_layout_build_plain(text,strlen(text),hidden,px,anchor,false,&page));
  assert(book_layout_draw_slice(&fb,0,shown,px,&old_cursor)==-1);
  size_t hidden_end=book_layout_page_start_offset(1);
  assert(page==book_layout_page_for_offset(anchor));
  assert(hidden_end>=shown_end&&book_layout_page_count()<=shown_pages);
  if(hidden_end>shown_end)++gained[variant];
  assert(book_layout_page_start_offset(page)<=anchor&&anchor<book_layout_page_start_offset(page+1));
  drawn[0]=0;
  for(size_t p=0;p<book_layout_page_count();++p){
   assert(book_layout_prepare_page(p));
   book_layout_draw_page(&fb,p,hidden,px);
   assert(last_draw_y<=hidden.y+hidden.height);
  }
  assert(!strcmp(drawn,text));
  capture_lines=true;captured_count=0;drawn[0]=0;assert(book_layout_prepare_page(0));book_layout_draw_page(&fb,0,hidden,px);
  assert(captured_count>0);
  for(unsigned i=0;i<captured_count;++i)assert(captured_y[i]<=hidden.y+hidden.height);
  char expected[sizeof(drawn)];strcpy(expected,drawn);capture_lines=false;drawn[0]=0;
  book_layout_draw_cursor_t cursor={0};int done,steps=0;
  do{done=book_layout_draw_slice(&fb,0,hidden,px,&cursor);assert(done>=0&&++steps<128);}while(!done);
  assert(!strcmp(expected,drawn));
  s_chrome_visible[0]=s_chrome_visible[1]=true;s_reader_progress_bar=true;
  assert(book_layout_build_plain(text,strlen(text),shown,px,0,false,NULL));
  assert(book_layout_page_start_offset(1)==shown_end&&book_layout_page_count()==shown_pages);
 }
  fprintf(stderr,"pagination: statusbar=%u, font=%d px verified\n",full,sizes[size]);
 }
 assert(gained[0]&&gained[1]&&gained[2]&&gained[3]);
 // 横排预读按完整标量分批，禁超读借用文本，逐字测量仍照旧。/ Hint whole scalars in bounded batches; keep measuring in source order.
 char cjk[130*3];for(size_t i=0;i<sizeof(cjk);i+=3)memcpy(cjk+i,"字",3);
 warmed=0;
 assert(book_layout_build_plain(cjk,sizeof(cjk),body_rect_for_tracking(0),36,0,false,NULL));
 assert(warmed>=130 && warmed%130==0);
 book_layout_free();
 // 未完成或缺字的候选不得接管当前选区；已完成者直到显式接管才可见。
 // Incomplete or glyph-failed candidates cannot replace the active glyph map; a sealed one needs adoption.
 book_layout_enable_selection(true);
 const EpdRect rect=body_rect_for_tracking(0);const int px=36;
 assert(book_layout_build_plain(text,strlen(text),rect,px,0,false,NULL));
 assert(book_layout_page_count()>2);
 drawn[0]=0;book_layout_draw_page(&fb,0,rect,px);
 size_t glyph_count=0;const book_layout_glyph_t *g=book_layout_glyphs(0,&glyph_count);
 assert(g&&glyph_count&&g[0].start==0);
 book_layout_draw_cursor_t candidate={0};drawn[0]=0;
 assert(book_layout_draw_slice(&fb,1,rect,px,&candidate)==0);
 assert(book_layout_glyphs(0,NULL)&&!book_layout_glyphs(1,NULL));
 test_fail_next_draw=true;
 assert(book_layout_draw_slice(&fb,1,rect,px,&candidate)==-1&&candidate.failed);
 assert(book_layout_glyphs(0,NULL)&&!book_layout_glyphs(1,NULL));
 book_layout_adopt_page(1);assert(!book_layout_glyphs(0,NULL)&&!book_layout_glyphs(1,NULL));
 candidate=(book_layout_draw_cursor_t){0};drawn[0]=0;int done;
 do {done=book_layout_draw_slice(&fb,1,rect,px,&candidate);assert(done>=0);} while (!done);
 assert(!book_layout_glyphs(1,NULL));book_layout_adopt_page(1);
 g=book_layout_glyphs(1,&glyph_count);
 assert(g&&glyph_count&&g[0].start==book_layout_page_start_offset(1));
 book_layout_adopt_page(1);assert(book_layout_glyphs(1,NULL));
 book_layout_free();assert(!book_layout_glyphs(1,NULL));
 printf("PASS: real pagination reclaims progress/header/footer/both space (extra-line samples: %u/%u/%u/%u), retains anchors, continuous text, idle drawing, selection adoption and round trips\n",gained[0],gained[1],gained[2],gained[3]);
 return 0;
}
'''
with tempfile.TemporaryDirectory(dir=ROOT / 'build') as folder:
    path = Path(folder)
    (path / 'pagination.c').write_text(layout_unit)
    (path / 'layout_shim.h').write_text("""#pragma once
#include <stdlib.h>
#include <stdbool.h>
#include "ttf_font.h"
int epd_rotated_display_width(void);
int epd_rotated_display_height(void);
void epd_draw_pixel(int x,int y,uint8_t gray,uint8_t *fb);
void ttf_draw_text_px_italic_observed(uint8_t *fb,int x,int y,int px,const char *text,uint8_t fg,uint8_t bg,const ttf_glyph_observer_t *ob);
static inline void *heap_caps_calloc(size_t n,size_t item,int caps){(void)caps;return calloc(n,item);}
int ttf_get_stroke_adjust_fine(void);
bool ttf_get_antialias(void);
void ttf_set_antialias(bool on);
void ttf_set_stroke_adjust_fine_scoped(int value);
bool ttf_warm_bounds_px(int px,const uint32_t *cps,size_t count);
static inline bool ttf_warm_bounds_leaf_px(int px,const char *s,size_t n){(void)px;(void)s;(void)n;return false;}
static inline bool ttf_horizontal_ink_px(int px,uint32_t cp,int edges[2]){(void)px;(void)cp;(void)edges;return false;}
void ttf_measure_line_px(int px,const char *text,int *above,int *below);
""")
    env, compiler = toolchain(path)
    subprocess.run(compiler + ['-std=c11', '-D_DEFAULT_SOURCE', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function',
                    '-fsanitize=address,undefined', '-fno-omit-frame-pointer', '-include', str(path/'layout_shim.h'),
                    '-Itools/book_layout_stubs',
                    str(path/'pagination.c')] + native_layout_flags() + native_layout_units() +
                    ['-o', str(path/'pagination')], cwd=ROOT, env=env, check=True)
    subprocess.run([str(path/'pagination')], env=env, check=True)
