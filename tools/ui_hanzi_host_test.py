#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# 中文：验证实际汉字补充解码、字形覆盖与栈界限。/ English: Test actual Han supplement decoding, coverage and bounded stack use.
import os,re,struct,subprocess,tempfile,zlib
from pathlib import Path
from builtin_font_host_test import HOST_MINIZ, asset as make_asset
from pack_builtin_font import pack
ROOT=Path(__file__).resolve().parents[1]
asset=(ROOT/'main/assets/ui-hanzi.bin').read_bytes()
magic,count,px,block=struct.unpack_from('<4sIII',asset)
assert (magic,px,block)==(b'PIF1',24,32)
chars=struct.unpack_from('<'+'H'*count,asset,16);assert list(chars)==sorted(set(chars))
start=16+count*2;offsets=struct.unpack_from('<'+'I'*((count+31)//32+1),asset,start);data=start+len(offsets)*4
assert offsets[0]==0 and data+offsets[-1]==len(asset)
for i in range(len(offsets)-1):
 decoded=zlib.decompress(asset[data+offsets[i]:data+offsets[i+1]])
 assert len(decoded)==min(32,count-i*32)*77
 for at in range(0,len(decoded),77):
  record=decoded[at:at+77];assert 0<record[2]<=24 and 0<record[3]<=24 and 0<record[4]<=24 and any(record[5:])
with tempfile.TemporaryDirectory() as temp:
 work=Path(temp)
 (work/'esp_heap_caps.h').write_text('''#pragma once
#include <stdlib.h>
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
extern int fail;
extern int fail_block;
static inline void *heap_caps_malloc(size_t n,int c){(void)c;return fail||(fail_block&&n==32*77)?NULL:malloc(n);}
static inline void *heap_caps_calloc(size_t n,size_t s,int c){(void)c;return fail?NULL:calloc(n,s);}
''')
 (work/'miniz.h').write_text(HOST_MINIZ)
 assets='#include <stdint.h>\n#include <stdatomic.h>\natomic_uint test_inflates;\n'
 raw_font=os.environ.get('UI_FONT_TEST_FONT')
 if raw_font:
  assets+=make_asset('_binary_builtin_ttf',Path(raw_font).read_bytes())
 else:
  assets+=make_asset('_binary_builtin_font_btf',pack((ROOT/'main/assets/builtin.ttf').read_bytes()))
 assets+=make_asset('_binary_ui_hanzi_bin',asset)
 (work/'assets.c').write_text(assets)
 unit='''#include "ui_hanzi.h"
#include "ui_font.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int fail,fail_block;
static unsigned painted;
static bool capture;
static uint8_t actual[192*192];
static bool preview;
static uint8_t raster[684*384];
void epd_draw_pixel(int x,int y,uint8_t color,uint8_t *fb){(void)fb;painted++;if(preview){assert(x>=0&&x<684&&y>=0&&y<384);raster[y*684+x]=(color>>4)*17;}if(capture){assert(x>=0&&x<192&&y>=0&&y<192);assert(color==0);actual[y*192+x]=1;}}
int main(void){
 uint8_t record[77],fb=0;
 static const uint16_t cps[]={CPS};
 fail=1;assert(!ui_hanzi_get(TEST_CP,record));fail=0;
 // 只让解码块分配失败，位图仍可分配，验证不会留下 .notdef。
 // Fail only the decode buffer allocation, leaving bitmap allocations available; do not retain .notdef.
 bool recovered=false;
 for(unsigned i=0;i<sizeof(cps)/sizeof(cps[0]);i++){
  char utf[4]={0xe0|(cps[i]>>12),0x80|((cps[i]>>6)&63),0x80|(cps[i]&63),0};
  if(!ui_font_title_uses_supplement(utf))continue;
  painted=0;fail_block=1;
  ui_font_draw_title_px(&fb,100,100,24,utf,EPD_DRAW_ALIGN_LEFT);assert(painted==0);
  fail_block=0;
  ui_font_draw_title_px(&fb,100,100,24,utf,EPD_DRAW_ALIGN_LEFT);assert(painted>0);
  recovered=true;break;
 }
 assert(recovered);
 assert(ui_hanzi_get(TEST_CP,record));assert(!ui_hanzi_get(0x10ffff,record));
 unsigned supplement_seen=0;
 for(unsigned i=0;i<sizeof(cps)/sizeof(cps[0]);i++){
  assert(ui_hanzi_has(cps[i])&&ui_hanzi_get(cps[i],record));
  char utf[4]={0xe0|(cps[i]>>12),0x80|((cps[i]>>6)&63),0x80|(cps[i]&63),0};assert(ui_font_has_text(utf));
  // 上游 rc96 的内建字库新增了部分汉字；这些字走原生字形，不再走 24px 补充点阵。
  // Upstream rc96's builtin face now covers some Han glyphs natively instead of the 24 px supplement.
  if(!ui_font_title_uses_supplement(utf))continue;
  ++supplement_seen;
  if(i%487==0)for(int px=18;px<=64;px+=7){int top,bottom;ui_font_measure_line_px(px,utf,&top,&bottom);assert(top>0&&bottom>=0);assert(ui_font_text_width_px(px,utf)>0);
   painted=0;ui_font_draw_text_px(&fb,100,100,px,utf,EPD_DRAW_ALIGN_LEFT,0,15,false);assert(painted>0);
   assert(ui_font_title_px(px,utf)==24);memset(actual,0,sizeof(actual));capture=true;
   ui_font_draw_title_px(&fb,100,100,px,utf,EPD_DRAW_ALIGN_LEFT);capture=false;
   for(int y=0;y<192;++y)for(int x=0;x<192;++x){int xx=x-100-(int8_t)record[0],yy=y-100-(int8_t)record[1];
    unsigned expected=0;if(xx>=0&&yy>=0&&xx<record[2]&&yy<record[3]){unsigned bit=yy*24+xx;expected=(record[5+bit/8]>>(bit&7))&1u;}
    assert(actual[y*192+x]==expected);}}
 }
 assert(supplement_seen>0);
 assert(ui_font_title_px(48,"ABC")==48);
 assert(!ui_font_title_uses_supplement("ABC")&&!ui_font_title_uses_supplement(NULL));
 assert(!ui_font_title_uses_supplement(""));
 const char *output=getenv("UI_FONT_PREVIEW");
 if(output){
  memset(raster,255,sizeof(raster));preview=true;
  const int sizes[]={26,36,48,64};
  for(unsigned i=0;i<4;++i){
   int baseline=60+(int)i*90;
   ui_font_draw_text_px(&fb,24,baseline,sizes[i],"页眉页脚",EPD_DRAW_ALIGN_LEFT,0,15,false);
   ui_font_draw_text_px(&fb,350,baseline,sizes[i],"左锋题签",EPD_DRAW_ALIGN_LEFT,0,15,false);
  }
  FILE *file=fopen(output,"wb");assert(file);
  assert(fprintf(file,"P5\\n684 384\\n255\\n")>0);
  assert(fwrite(raster,1,sizeof(raster),file)==sizeof(raster)&&fclose(file)==0);
 }
 puts("Han supplement: PASS (actual decoder/cache, common glyphs, rendering, supplement detection, OOM and metrics)");
}
'''.replace('TEST_CP',str(chars[0])).replace('CPS',','.join(map(str,chars)))
 (work/'test.c').write_text(unit)
 packed=[] if raw_font else ['-DMOGO_PACKED_BUILTIN_TTF=1',str(ROOT/'main/font/builtin_font_pack.c')]
 subprocess.run(['cc','-std=gnu11','-Wall','-Wextra','-Werror','-Wno-unused-function','-fsanitize=address,undefined','-I'+str(work),'-I'+str(ROOT/'main/font'),'-I'+str(ROOT/'tools/ui_gesture_stubs'),str(work/'test.c'),str(work/'assets.c'),str(ROOT/'main/font/ui_font.c'),str(ROOT/'main/font/ui_hanzi.c'),*packed,'-lz','-o',str(work/'test')],check=True)
 subprocess.run([str(work/'test')],check=True)
print(f'Compressed blocks: PASS ({count} glyphs, {len(asset)} bytes; bounded decoding)')
