"""真实字号滑杆的逐像素拖动和两端点击回归。
Real reader-size rail drags and endpoint clicks.
SPDX-License-Identifier: Apache-2.0
"""
from pathlib import Path
import re,subprocess,tempfile
root=Path(__file__).resolve().parents[1];source=(root/'main/apps/app_book.c').read_text()
def function(name):
 m=re.search(r'^static [^\n]+\b'+name+r'\([^;{}]*\)\s*\{',source,re.M);assert m,name
 at=m.end();depth=1
 while depth:
  depth+=(source[at]=='{')-(source[at]=='}');at+=1
 return source[m.start():at]+'\n'
unit=r'''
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
static EpdRect reader_slider_rect(int slider){return (EpdRect){36,700,slider==5?294:612,76};}
static int app_settings_book_tracking(void){return 15;}
static int app_settings_book_line_spacing(void){return s_line_spacing;}
static int app_settings_book_paragraph_spacing(void){return 25;}
static int app_settings_book_paragraph_value(uint8_t value){return value;}
static int app_settings_book_paragraph_level(uint8_t value){return value;}
static int reader_margin_choices(int side){return side==MARGIN_TOP||side==MARGIN_BOTTOM?BOOK_MARGIN_V_CHOICES:BOOK_MARGIN_CHOICES;}
static int reader_margin_value_for(int side,int level){(void)side;return level*6;}
static int reader_margin_input(EpdRect r,int x,int current){(void)r;(void)x;return current;}
static int reader_margin_input_for(int side,EpdRect r,int x,int current){(void)side;return reader_margin_input(r,x,current);}
'''
for name in ['slider_index','reader_line_position','reader_line_input_for','reader_slider_map','reader_slider_begin']:unit+=function(name)
unit+=r'''
int main(void){
 bool seen[91]={0};int previous=18;
 for(int x=-200;x<1000;++x){reader_slider_map(0,x);assert(s_reader_preview_px>=18&&s_reader_preview_px<=90);assert(s_reader_preview_px>=previous);seen[s_reader_preview_px]=true;previous=s_reader_preview_px;}
 for(int px=18;px<=90;++px){
  assert(seen[px]);s_px=px;
  reader_slider_begin(0,40);assert(s_reader_preview_px==(px==18?18:px-1));
  reader_slider_begin(0,645);assert(s_reader_preview_px==(px==90?90:px+1));
 }
 s_px=48;reader_slider_begin(0,342);assert(s_reader_preview_px==54);
 assert(BOOK_READER_PX_DEFAULT==48);
 EpdRect rail=reader_slider_rect(5);
 bool lines[11]={0};previous=100;
 for(int x=rail.x;x<rail.x+rail.width;++x){
  reader_slider_map(5,x);
  assert(s_reader_preview_line>=previous&&s_reader_preview_line<=200&&s_reader_preview_line%10==0);
  lines[(s_reader_preview_line-100)/10]=true;previous=s_reader_preview_line;
 }
 for(int line=100;line<=200;line+=10){
  assert(lines[(line-100)/10]);s_line_spacing=line;
  int x=rail.x+64+reader_line_position(line,rail.width-128);
  reader_slider_map(5,x);assert(s_reader_preview_line==line);
  reader_slider_begin(5,x);assert(s_reader_preview_line==line);
  reader_slider_begin(5,40);assert(s_reader_preview_line==(line==100?100:line-10));
  reader_slider_begin(5,329);assert(s_reader_preview_line==(line==200?200:line+10));
 }
 for(int line=101;line<200;++line){
  if(line%10==0)continue;
  s_line_spacing=line;
  reader_slider_begin(0,342);assert(s_reader_preview_line==line);
  reader_slider_begin(5,40);assert(s_reader_preview_line==line-line%10);
  reader_slider_begin(5,329);assert(s_reader_preview_line==line-line%10+10);
 }
 reader_slider_begin(5,183);assert(s_reader_preview_line==130);
 puts("PASS: 73 sizes and 11 line stops; 10-point steps, centered 30% default and directional snapping from legacy values");
}
'''
with tempfile.TemporaryDirectory(prefix='kiiko-size-') as tmp:
 p=Path(tmp);(p/'test.c').write_text(unit)
 subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I'+str(root/'main/book'),str(p/'test.c'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
