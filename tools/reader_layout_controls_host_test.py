#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
# 中文：四向边距输入/几何与扩展缩进编码，覆盖非对称组合和旧配置。
# English: Four-side margin input/geometry and extended indent encoding, across asymmetric combinations and legacy configurations.
from pathlib import Path
import subprocess,tempfile,re
from home_cover_cache_host_test import function
r=Path(__file__).resolve().parents[1]
f=r/'main/apps/app_book.c'
u=r'''
static int screen_width=684,screen_height=1216;
#define READER_WIDTH screen_width
#define READER_HEIGHT screen_height
#define READER_BAR_TOP 1096
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#define UI_LOCK_WIDTH 684
#define UI_BAR_TOP 1120
#define UI_BAR_H 96
#define UI_BAR_MARGIN 24
#define UI_LOCK_HEIGHT 1216
#define READER_FOOTER_PROGRESS_SPACE 19
#define READER_EDGE_PROGRESS_SPACE 12
#define BOOK_MARGIN_MIN 0
#define BOOK_MARGIN_MAX 96
#define BOOK_MARGIN_V_MAX 138
#define BOOK_MARGIN_STEP 6
#define BOOK_MARGIN_CHOICES 17
#define BOOK_MARGIN_V_CHOICES 24
enum { MARGIN_LEFT, MARGIN_RIGHT, MARGIN_TOP, MARGIN_BOTTOM, MARGIN_COUNT };
typedef struct {int x,y,width,height;} EpdRect;
static bool s_reader_progress_bar=true;
static int s_margin[MARGIN_COUNT];
static bool statusbar=true;
static bool app_settings_reader_statusbar(void){return statusbar;}
static int s_chrome_height[2]={80,57};
static bool s_chrome_visible[2]={true,true};
static unsigned s_book_indent_adjust=20;
static void nvs_put_u8(const char *key,uint8_t v){(void)key;assert(v==s_book_indent_adjust);}
#define NVS_KEY_BOOK_INDENT_ADJUST "bk_indent_adj"
'''
settings=(r/'main/settings/settings.h').read_text()
for name in ('APP_BOOK_TRACK_MIN','APP_BOOK_TRACK_MAX','APP_BOOK_TRACK_COUNT','APP_BOOK_PARAGRAPH_COUNT'):
    u+=re.search(r'^#define '+name+r' .*',settings,re.M)[0]+'\n'
for name in ('app_settings_book_paragraph_value','app_settings_book_paragraph_level'):
    u+=function(name,r/'main/settings/settings.c')+'\n'
u+=function('reader_slider_track_rect',r/'main/apps/reader_typography_ui.c')+'\n'
for n in ('reader_slider_span','reader_slider_track_start'):
    u+=function(n,f)+'\n'
u+=function('slider_index',f)+'\n'
for n in ('reader_footer_height','reader_area','body_rect_for_tracking','reader_margin_choices','reader_margin_level_for','reader_margin_value_for','reader_margin_input_for'):
    u+=function(n,f)+'\n'
for n in ('app_settings_book_indent_adjust','app_settings_set_book_indent_adjust'):
    u+=function(n,r/'main/settings/settings.c')+'\n'
u+=r'''
int main(void){
 const uint8_t stops[]={0,5,10,15,20,25,30,40,50,75,100};
 EpdRect slider={36,0,612,66};
 assert(APP_BOOK_PARAGRAPH_COUNT==11&&APP_BOOK_TRACK_COUNT==31);
 const int track_start=reader_slider_track_start(slider),track_span=reader_slider_span(slider);
 int midpoint=track_start+track_span/2;
 assert(app_settings_book_paragraph_value(slider_index(slider,midpoint,APP_BOOK_PARAGRAPH_COUNT))==25);
 assert(slider_index(slider,midpoint,APP_BOOK_TRACK_COUNT)+APP_BOOK_TRACK_MIN==0);
 for(unsigned i=0;i<11;++i){
  int x=track_start+i*(track_span/10);
  assert(app_settings_book_paragraph_value(slider_index(slider,x,11))==stops[i]);
  assert(app_settings_book_paragraph_level(stops[i])==i);
 }
 for(int px=-15;px<=15;++px){
  int x=track_start+((px+15)*track_span+15)/30;
  assert(slider_index(slider,x,31)+APP_BOOK_TRACK_MIN==px);
 }

 // 四向边距共用固定十七档，就近吸附到 6 px 台阶。
 // All four sides share the fixed 17-step ladder and snap to the nearest 6 px stop.
 assert(BOOK_MARGIN_CHOICES==17);
 for(int i=0;i<17;++i){
  assert(reader_margin_value_for(MARGIN_LEFT,i)==i*6&&reader_margin_level_for(MARGIN_LEFT,i*6)==i);
  if(i>0)assert(reader_margin_level_for(MARGIN_LEFT,i*6+2)==i);
  if(i<16)assert(reader_margin_level_for(MARGIN_LEFT,i*6+4)==i+1);
 }
 assert(reader_margin_level_for(MARGIN_LEFT,-7)==0&&reader_margin_level_for(MARGIN_LEFT,100)==16);
 assert(reader_margin_value_for(MARGIN_LEFT,-3)==0&&reader_margin_value_for(MARGIN_LEFT,99)==96);
 EpdRect rail={36,540,612,66};
 const int rail_start=reader_slider_track_start(rail),rail_span=reader_slider_span(rail);
 assert(reader_margin_input_for(MARGIN_LEFT,rail,rail_start-10,24)==18);
 assert(reader_margin_input_for(MARGIN_LEFT,rail,rail_start+rail_span+5,24)==30);
 assert(reader_margin_input_for(MARGIN_LEFT,rail,rail_start,24)==0);
 assert(reader_margin_input_for(MARGIN_LEFT,rail,rail_start+rail_span-1,24)==96);
 assert(reader_margin_input_for(MARGIN_LEFT,rail,rail_start-10,0)==0);
 assert(reader_margin_input_for(MARGIN_LEFT,rail,rail_start+rail_span+5,96)==96);
 assert(reader_margin_input_for(MARGIN_LEFT,rail,rail_start-10,96)==90);
 assert(BOOK_MARGIN_V_CHOICES==24&&reader_margin_choices(MARGIN_TOP)==24&&reader_margin_choices(MARGIN_BOTTOM)==24);
 for(int i=0;i<24;++i){
  assert(reader_margin_value_for(MARGIN_TOP,i)==i*6&&reader_margin_level_for(MARGIN_TOP,i*6)==i);
 }
 assert(reader_margin_level_for(MARGIN_TOP,150)==23&&reader_margin_value_for(MARGIN_TOP,99)==138);
 assert(reader_margin_input_for(MARGIN_TOP,rail,rail_start+rail_span-1,96)==138);
 assert(reader_margin_input_for(MARGIN_BOTTOM,rail,rail_start+rail_span-1,138)==138);
 assert(reader_margin_input_for(MARGIN_BOTTOM,rail,rail_start-10,138)==132);

 // 四向内缩互不牵连：横排竖排同一公式，左大右小也不会互相顶替。
 // The four insets stay independent: both writing modes share one formula, and a large left
 // margin never stands in for a small right one.
 for(int orientation=0;orientation<2;++orientation)
 for(int status=0;status<2;++status)for(int visible=0;visible<4;++visible)
 for(int progress=0;progress<2;++progress){
  screen_width=orientation?1216:684;screen_height=orientation?684:1216;
  statusbar=status;s_chrome_visible[0]=visible&1;s_chrome_visible[1]=visible&2;
  s_reader_progress_bar=progress;
  const int outer_top=(status?80:0)+(s_chrome_visible[0]?80:0);
  const int outer_bottom=screen_height-(s_chrome_visible[1]?24+57-(progress?0:19):(progress?12:0));
  const int top=outer_top+(s_chrome_visible[0]?0:9),bottom=outer_bottom-9;
  const int lefts[]={0,12,24,48,96},rights[]={0,24,48,96};
  const int tops[]={0,18,48,96,138},bottoms[]={0,30,48,96,138};
  for(unsigned li=0;li<5;++li)for(unsigned ri=0;ri<4;++ri)
   for(unsigned ti=0;ti<5;++ti)for(unsigned bi=0;bi<5;++bi){
    s_margin[MARGIN_LEFT]=lefts[li];s_margin[MARGIN_RIGHT]=rights[ri];
    s_margin[MARGIN_TOP]=tops[ti];s_margin[MARGIN_BOTTOM]=bottoms[bi];
    EpdRect a=body_rect_for_tracking(2);
    assert(a.x==s_margin[MARGIN_LEFT]);
    assert(a.y==top+s_margin[MARGIN_TOP]);
    assert(a.width==screen_width-s_margin[MARGIN_LEFT]-s_margin[MARGIN_RIGHT]);
    assert(a.height==bottom-top-s_margin[MARGIN_TOP]-s_margin[MARGIN_BOTTOM]);
    assert(a.y-outer_top==(s_chrome_visible[0]?0:9)+s_margin[MARGIN_TOP]);
    assert(outer_bottom-a.y-a.height==9+s_margin[MARGIN_BOTTOM]);
    if(!s_chrome_visible[0]&&!status)assert(a.y==9+s_margin[MARGIN_TOP]);
    if(!s_chrome_visible[1])assert(screen_height-a.y-a.height==(progress?12:0)+9+s_margin[MARGIN_BOTTOM]);
   }
 }
 for(int i=-100;i<=100;++i){app_settings_set_book_indent_adjust(i);assert(app_settings_book_indent_adjust()==i&&s_book_indent_adjust<=200);}
 for(int old=0;old<=40;++old){s_book_indent_adjust=old;assert(app_settings_book_indent_adjust()==old-20);}
 puts("PASS: unified slider rows and gaps across both orientations and all bar/status/progress switches, independent user margins, spacing ladders, snapping, indent adjustments and legacy encoding");
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'test.c';p.write_text(u);out=p.with_suffix('')
 subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-Wno-unused-function','-fsanitize=address,undefined',str(p),'-o',str(out)],check=True)
 subprocess.run([str(out)],check=True)
