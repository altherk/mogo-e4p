"""真实字号滑杆的逐像素拖动和两端步进回归。
Real reader-size rail drags and unified minus/plus steps.
SPDX-License-Identifier: Apache-2.0
"""
from pathlib import Path
import re, subprocess, tempfile
root = Path(__file__).resolve().parents[1]
source = (root / 'main/apps/app_book.c').read_text()
typography = (root / 'main/apps/reader_typography_ui.c').read_text()


def function(name, text=source):
    m = re.search(r'^(?:static )?[^\n]+\b' + name + r'\([^;{}]*\)\s*\{', text, re.M)
    assert m, name
    at = m.end()
    depth = 1
    while depth:
        depth += (text[at] == '{') - (text[at] == '}')
        at += 1
    return text[m.start():at] + '\n'


unit = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "book_font_size.h"
#define BOOK_PX_MIN BOOK_READER_PX_MIN
#define BOOK_PX_MAX BOOK_READER_PX_MAX
#define BOOK_MARGIN_CHOICES 17
#define BOOK_MARGIN_V_CHOICES 24
enum { MARGIN_LEFT, MARGIN_RIGHT, MARGIN_TOP, MARGIN_BOTTOM, MARGIN_COUNT };
#define APP_BOOK_TRACK_MIN -15
#define APP_BOOK_TRACK_COUNT 31
#define APP_BOOK_PARAGRAPH_COUNT 11
typedef struct {int x,y,width,height;}EpdRect;
static int s_px=48,s_margin[4]={24,24,0,0},s_line_spacing=130;
static int s_reader_slider,s_reader_preview_px,s_reader_preview_margin[4],s_reader_preview_line,s_reader_preview_para,s_reader_preview_tracking;
static EpdRect reader_slider_rect(int slider){return (EpdRect){36,slider==0?326:516+(slider-1)*66,612,slider==0?76:66};}
static int app_settings_book_tracking(void){return 15;}
static int app_settings_book_line_spacing(void){return s_line_spacing;}
static int app_settings_book_paragraph_spacing(void){return 25;}
static int app_settings_book_paragraph_value(uint8_t value){return value;}
static int app_settings_book_paragraph_level(uint8_t value){return value;}
static int reader_margin_choices(int side){return side==MARGIN_TOP||side==MARGIN_BOTTOM?BOOK_MARGIN_V_CHOICES:BOOK_MARGIN_CHOICES;}
static int reader_margin_value_for(int side,int level){(void)side;return level*6;}
static int reader_margin_level_for(int side,int px){(void)side;return px/6;}
static int reader_margin_input(EpdRect r,int x,int current){(void)r;(void)x;return current;}
static int reader_margin_input_for(int side,EpdRect r,int x,int current){(void)side;return reader_margin_input(r,x,current);}
static bool ui_rect_hit(EpdRect r,int x,int y){return x>=r.x&&x<r.x+r.width&&y>=r.y&&y<r.y+r.height;}
'''
for name in ('reader_slider_minus_rect', 'reader_slider_plus_rect', 'reader_slider_track_rect'):
    unit += function(name, typography)
for name in ('reader_slider_span', 'reader_slider_track_start', 'slider_index',
             'reader_line_position', 'reader_line_input_for', 'reader_slider_step_hit',
             'reader_slider_adjust', 'reader_slider_map', 'reader_slider_tap_value', 'reader_slider_begin'):
    unit += function(name)
unit += r'''
int main(void){
 (void)s_reader_slider;(void)s_reader_preview_para;(void)s_reader_preview_tracking;
 EpdRect size=reader_slider_rect(0),size_track=reader_slider_track_rect(size);
 EpdRect size_minus=reader_slider_minus_rect(size),size_plus=reader_slider_plus_rect(size);
 int mx=size_minus.x+size_minus.width/2,my=size_minus.y+size_minus.height/2;
 int px=size_plus.x+size_plus.width/2,py=size_plus.y+size_plus.height/2;
 bool seen[91]={0};int previous=18;
 for(int x=-200;x<1000;++x){reader_slider_map(0,x);assert(s_reader_preview_px>=18&&s_reader_preview_px<=90);assert(s_reader_preview_px>=previous);seen[s_reader_preview_px]=true;previous=s_reader_preview_px;}
 for(int p=18;p<=90;++p){
  assert(seen[p]);s_px=p;
  reader_slider_begin(0,mx,my);assert(s_reader_preview_px==(p==18?18:p-1));
  reader_slider_begin(0,px,py);assert(s_reader_preview_px==(p==90?90:p+1));
 }
 s_px=48;reader_slider_begin(0,size_track.x+size_track.width/2,size_track.y+size_track.height/2);assert(s_reader_preview_px==54);
 assert(BOOK_READER_PX_DEFAULT==48);
 EpdRect rail=reader_slider_rect(5),track=reader_slider_track_rect(rail);
 EpdRect minus=reader_slider_minus_rect(rail),plus=reader_slider_plus_rect(rail);
 int lmx=minus.x+minus.width/2,lmy=minus.y+minus.height/2;
 int lpx=plus.x+plus.width/2,lpy=plus.y+plus.height/2;
 bool lines[11]={0};previous=100;
 for(int x=track.x;x<track.x+track.width;++x){
  reader_slider_map(5,x);
  assert(s_reader_preview_line>=previous&&s_reader_preview_line<=200&&s_reader_preview_line%10==0);
  lines[(s_reader_preview_line-100)/10]=true;previous=s_reader_preview_line;
 }
 for(int line=100;line<=200;line+=10){
  assert(lines[(line-100)/10]);s_line_spacing=line;
  int x=track.x+40+reader_line_position(line,reader_slider_span(rail));
  reader_slider_map(5,x);assert(s_reader_preview_line==line);
  reader_slider_begin(5,x,rail.y+rail.height/2);assert(s_reader_preview_line==line);
  reader_slider_begin(5,lmx,lmy);assert(s_reader_preview_line==(line==100?100:line-10));
  reader_slider_begin(5,lpx,lpy);assert(s_reader_preview_line==(line==200?200:line+10));
 }
 for(int line=101;line<200;++line){
  if(line%10==0)continue;
  s_line_spacing=line;
  reader_slider_begin(5,0,0);assert(s_reader_preview_line==line);
  reader_slider_begin(5,lmx,lmy);assert(s_reader_preview_line==line-line%10);
  reader_slider_begin(5,lpx,lpy);assert(s_reader_preview_line==line-line%10+10);
 }
 puts("PASS: 73 sizes and 11 line stops; 10-point steps, centered 30% default and directional snapping from legacy values");
}
'''
with tempfile.TemporaryDirectory(prefix='kiiko-size-') as tmp:
    p = Path(tmp)
    (p / 'test.c').write_text(unit)
    subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                    '-I' + str(root / 'main/book'), str(p / 'test.c'), '-o', str(p / 'test')], check=True)
    subprocess.run([str(p / 'test')], check=True)
