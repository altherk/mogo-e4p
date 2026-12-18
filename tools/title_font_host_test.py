#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# 中文：标题使用真实活动TTF，检查原字号、文件句柄、缓存复用和字库资产不变。
# English: Exercise real active TTF titles, original sizes, file handles, cache reuse and unchanged font assets.
import os
import struct
import subprocess
import tempfile
from pathlib import Path
from home_cover_cache_host_test import function
from builtin_font_host_test import HOST_MINIZ, asset
from pack_builtin_font import pack

ROOT = Path(__file__).resolve().parents[1]
font = (ROOT / 'main/assets/builtin.ttf').read_bytes()
with tempfile.TemporaryDirectory(dir=ROOT / 'build') as folder:
    work = Path(folder)
    (work / 'sdkconfig.h').write_text('#define CONFIG_READER_PERF ' + ('1' if os.environ.get('READER_MEMORY_TEST') else '0') + '\n#define CONFIG_READER_MEMORY ' + ('1' if os.environ.get('READER_MEMORY_TEST') else '0') + '\n')
    (work / 'system.ttf').write_bytes(font)
    # 同一轮廓、不同字宽的字体可验证切页后确实采用新字体，而不是缓存上一份。
    # Equal outlines with distinct advances verify the new face is used after switching, not stale cached metrics.
    reader = bytearray(font)
    for i in range(struct.unpack_from('>H', font, 4)[0]):
        at = 12 + 16 * i
        if font[at:at + 4] == b'hmtx':
            offset, size = struct.unpack_from('>II', font, at + 8)
            for p in range(offset, offset + size - 3, 4):
                advance = struct.unpack_from('>H', reader, p)[0]
                struct.pack_into('>H', reader, p, advance + advance // 4)
    (work / 'reader.ttf').write_bytes(reader)
    # 构造“有 '%' cmap 映射但 loca 轮廓为空”的字体，验证 ttf_font_has_text 零读卡检出空轮廓。
    # Build a face whose '%' has a cmap gid but a zero-length loca outline so ttf_font_has_text catches it without I/O.
    blank_pct = bytearray(font)
    tables = {}
    for i in range(struct.unpack_from('>H', font, 4)[0]):
        at = 12 + 16 * i
        tables[font[at:at + 4]] = struct.unpack_from('>II', font, at + 8)
    loca_fmt = struct.unpack_from('>H', font, tables[b'head'][0] + 50)[0]
    cmap_off = tables[b'cmap'][0]
    pct_gid = 0
    for i in range(struct.unpack_from('>H', font, cmap_off + 2)[0]):
        sub_off = cmap_off + struct.unpack_from('>I', font, cmap_off + 8 + i * 8)[0]
        if struct.unpack_from('>H', font, sub_off)[0] == 4:
            seg2 = struct.unpack_from('>H', font, sub_off + 6)[0]
            end_o, start_o = sub_off + 14, sub_off + 16 + seg2
            delta_o, range_o = start_o + seg2, start_o + 2 * seg2
            for s in range(seg2 // 2):
                ec = struct.unpack_from('>H', font, end_o + s * 2)[0]
                sc = struct.unpack_from('>H', font, start_o + s * 2)[0]
                if sc <= 0x25 <= ec:
                    delta = struct.unpack_from('>h', font, delta_o + s * 2)[0]
                    ro = struct.unpack_from('>H', font, range_o + s * 2)[0]
                    pct_gid = ((0x25 + delta) & 0xffff) if ro == 0 else struct.unpack_from('>H', font, range_o + s * 2 + ro + (0x25 - sc) * 2)[0]
                # 让测试字体缺少全角空格，保留相邻标点，并使缺字框明显窄于字身。
                # Omit U+3000 but keep adjacent punctuation; give .notdef a distinctly narrower advance.
                if sc == 0x3000 and ec > sc and not struct.unpack_from('>H', font, range_o + s * 2)[0]:
                    struct.pack_into('>H', blank_pct, start_o + s * 2, sc + 1)
    struct.pack_into('>H', blank_pct, tables[b'hmtx'][0], 500)
    assert pct_gid > 0
    loca_off = tables[b'loca'][0]
    if loca_fmt == 1:
        next_off = struct.unpack_from('>I', blank_pct, loca_off + (pct_gid + 1) * 4)[0]
        struct.pack_into('>I', blank_pct, loca_off + pct_gid * 4, next_off)
    else:
        next_off = struct.unpack_from('>H', blank_pct, loca_off + (pct_gid + 1) * 2)[0]
        struct.pack_into('>H', blank_pct, loca_off + pct_gid * 2, next_off)
    (work / 'blank_pct.ttf').write_bytes(blank_pct)
    (work / 'esp_err.h').write_text('''#pragma once
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_NO_MEM 0x101
#define ESP_ERR_NOT_FOUND 0x105
#define ESP_ERR_INVALID_RESPONSE 0x108
''')
    (work / 'esp_log.h').write_text('''#pragma once
static inline void title_test_log(const char *tag,const char *fmt,...){(void)tag;(void)fmt;}
#define ESP_LOGI(...) title_test_log(__VA_ARGS__)
#define ESP_LOGW(...) title_test_log(__VA_ARGS__)
#define ESP_LOGE(...) title_test_log(__VA_ARGS__)
''')
    (work / 'esp_timer.h').write_text('''#pragma once
#include <stdint.h>
static inline int64_t esp_timer_get_time(void){return 0;}
''')
    (work / 'esp_heap_caps.h').write_text('''#pragma once
#include <stdlib.h>
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
void *heap_caps_malloc(size_t n,int caps);
void *heap_caps_calloc(size_t n,size_t s,int caps);
void *heap_caps_realloc(void *p,size_t n,int caps);
void heap_caps_free(void *p);
size_t heap_caps_get_allocated_size(void *p);
size_t heap_caps_get_largest_free_block(int caps);
''')
    packed_builtin = not os.environ.get('TTF_HOST_RAW_BUILTIN')
    assets = '#include <stdint.h>\n'
    if packed_builtin:
        (work / 'miniz.h').write_text(HOST_MINIZ)
        assets += '#include <stdatomic.h>\natomic_uint test_inflates;\n' + asset('_binary_builtin_font_btf', pack(font))
    else:
        assets += asset('_binary_builtin_ttf', font)
    (work / 'assets.c').write_text(assets)
    unit = r'''
#include "ttf_font.h"
#include "reader_memory.h"
#include "ui_kit.h"
#include <assert.h>
#include <fcntl.h>
#include <stdalign.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#if MOGO_PACKED_BUILTIN_TTF
#include <stdatomic.h>
extern atomic_uint test_inflates;
#endif
typedef union {max_align_t align;size_t bytes;} allocation_t;
static size_t live,peak,largest_free_block;
static unsigned opens,active_fd,max_fd,painted,ui_scale=100,map_checks;
size_t heap_caps_get_largest_free_block(int caps){(void)caps;++map_checks;return largest_free_block;}
unsigned app_settings_system_font_size(void){return ui_scale;}
uint8_t app_settings_system_contrast(void){return 100;}
void *heap_caps_malloc(size_t n,int caps){(void)caps;allocation_t *p=malloc(sizeof(*p)+n);assert(p);p->bytes=n;live+=n;if(live>peak)peak=live;return p+1;}
void *heap_caps_calloc(size_t n,size_t s,int caps){void *p=heap_caps_malloc(n*s,caps);memset(p,0,n*s);return p;}
void heap_caps_free(void *p){if(!p)return;allocation_t *a=(allocation_t *)p-1;live-=a->bytes;free(a);}
size_t heap_caps_get_allocated_size(void *p){assert(p);return ((allocation_t*)p-1)->bytes;}
void *heap_caps_realloc(void *p,size_t n,int caps){
 if(!p)return heap_caps_malloc(n,caps);
 allocation_t *a=(allocation_t *)p-1;size_t old=a->bytes;
 allocation_t *next=realloc(a,sizeof(*a)+n);if(!next)return NULL;
 next->bytes=n;live=live-old+n;if(live>peak)peak=live;return next+1;
}
static const void *inventory_seen[4096];
static unsigned inventory_count;
static void inventory_count_allocation(void *context,const void *p){
 if(!p)return;
 for(unsigned i=0;i<inventory_count;++i)assert(inventory_seen[i]!=p);
 assert(inventory_count<4096);inventory_seen[inventory_count++]=p;
 *(size_t *)context+=heap_caps_get_allocated_size((void *)p);
}
static void check_font_memory(void){
 size_t inventoried=0;inventory_count=0;
 ttf_font_visit_allocations(inventory_count_allocation,&inventoried);assert(inventoried==live);
#if CONFIG_READER_PERF && CONFIG_READER_MEMORY
 reader_memory_stats_t stats={0};ttf_font_memory_stats(&stats);
 assert(stats.font_source+stats.font_tables+stats.font_blocks+stats.font_glyphs+stats.font_work+stats.font_catalog==live);
 reader_memory_stats_t again={0};ttf_font_memory_stats(&again);assert(!memcmp(&stats,&again,sizeof(stats)));
#endif
}
int title_test_open(const char *path,int flags,...){int fd=open(path,flags,0600);if(fd>=0){++opens;++active_fd;if(active_fd>max_fd)max_fd=active_fd;}return fd;}
int title_test_close(int fd){assert(active_fd);--active_fd;return close(fd);}
const char *app_settings_fonts_dir(void){return "/absent";}
const char *app_settings_font_path(void){return "builtin";}
bool ui_font_has_text(const char *s){(void)s;return true;}
int ui_font_title_px(int px,const char *s){(void)s;return px;}
int ui_font_ascender_px(int px){(void)px;assert(0);return 0;}
int ui_font_title_uses_supplement(const char *s){(void)s;return false;}
int ui_font_text_width_px(int px,const char *s){(void)px;(void)s;assert(0);return 0;}
void ui_font_measure_line_px(int px,const char *s,int *above,int *below){(void)px;(void)s;(void)above;(void)below;assert(0);}
void ui_font_draw_text_px(uint8_t *fb,int x,int y,int px,const char *s,enum EpdFontFlags a,uint8_t fg,uint8_t bg,bool bw){(void)fb;(void)x;(void)y;(void)px;(void)s;(void)a;(void)fg;(void)bg;(void)bw;assert(0);}
void ui_font_draw_title_px(uint8_t *fb,int x,int y,int px,const char *s,enum EpdFontFlags a){(void)fb;(void)x;(void)y;(void)px;(void)s;(void)a;assert(0);}
static uint8_t pixels[400*200];
static bool record_coverage;
static int screen_width=400;
int epd_rotated_display_width(void){return screen_width;}
void epd_draw_pixel(int x,int y,uint8_t c,uint8_t *fb){assert(x>=0&&x<400&&y>=0&&y<200);if(record_coverage)fb[y*400+x]=c>>4;else{assert(c==0);fb[y*400+x]=1;}++painted;}
static uint8_t *owned_font_copy(const char *path,size_t *bytes){
 FILE *file=fopen(path,"rb");assert(file);assert(!fseek(file,0,SEEK_END));long size=ftell(file);assert(size>0);rewind(file);
 uint8_t *data=heap_caps_malloc((size_t)size,3);assert(fread(data,1,(size_t)size,file)==(size_t)size&&!fclose(file));*bytes=(size_t)size;return data;
}
static void check_italic(void){
 uint8_t regular[sizeof(pixels)];
 memset(pixels,15,sizeof(pixels));painted=0;
 ttf_draw_text_px(pixels,48,100,48,"Theme hg",EPD_DRAW_ALIGN_LEFT,0,15);
 assert(painted>0);unsigned normal_ink=painted;size_t cached_live=live;
 memcpy(regular,pixels,sizeof(pixels));memset(pixels,15,sizeof(pixels));painted=0;
 ttf_draw_text_px_italic(pixels,48,100,48,"Theme hg",0,15);
 assert(painted==normal_ink && memcmp(pixels,regular,sizeof(pixels)) && live==cached_live);
 for(int y=0;y<200;++y){
  int shift=(100-y)*217/1024;
  for(int x=0;x<400;++x)if(regular[y*400+x]!=15){
   assert(x+shift>=0 && x+shift<400 && pixels[y*400+x+shift]==regular[y*400+x]);
  }
 }
}
static void check_vertical_rotated_column(void){
 // 紧行距下边列须保留超宽字形的全部墨迹，推进量保持不变。
 // At tight pitch edge columns keep all of a wide glyph's ink and preserve its advance.
 const int sizes[]={48,90};
 const char *samples[]={"`","g","|"};
 record_coverage=true;
 for(size_t n=0;n<sizeof(sizes)/sizeof(*sizes);++n){
  int px=sizes[n], em=ttf_em_px(px), pitch=em*110/100;
  int edge=200, x=edge-pitch+(pitch-em)/2;
  const int wide=ttf_vertical_rotated_ink_width_px(px,"|");
  assert(wide>pitch && !ttf_vertical_rotated_ink_width_px(px,"第123章"));
  for(size_t i=0;i<sizeof(samples)/sizeof(*samples);++i){
   screen_width=400;memset(pixels,15,sizeof(pixels));painted=0;
   int advance=ttf_draw_text_px_vertical(pixels,100,30,px,samples[i],0,0,15);
   unsigned full_ink=painted;
   assert(full_ink>0 && advance==ttf_vertical_text_height_px(px,samples[i],0));
   screen_width=edge;
   const int pens[]={0,x};
   for(size_t j=0;j<sizeof(pens)/sizeof(*pens);++j){
    int pen=pens[j];
    memset(pixels,15,sizeof(pixels));painted=0;
    assert(ttf_draw_text_px_vertical(pixels,pen,30,px,samples[i],0,0,15)==advance && painted==full_ink);
    for(int row=0;row<200;++row)for(int col=edge;col<400;++col)assert(pixels[row*400+col]==15);
   }
  }
 }
 screen_width=400;
}
static void check_weak_antialias(void){
 const char *sample="圆润文字 Oo";
 const int px=38, width=ttf_text_width_px(px,sample);
 uint8_t rasters[4][sizeof(pixels)];
 for(int vertical=0;vertical<2;++vertical){
  size_t black[3]={0},gray[3]={0};
  for(int mode=0;mode<4;++mode){
   bool prior=ttf_swap_weak_antialias(mode==1||mode==3);assert(!prior);
   ttf_set_antialias(mode<2);record_coverage=true;memset(pixels,15,sizeof(pixels));
   if(vertical)ttf_draw_text_px_vertical(pixels,120,8,26,"圆润文字",0,0,15);
   else ttf_draw_text_px_fitted(pixels,20,74,px,sample,0,width+8,0,15);
   memcpy(rasters[mode],pixels,sizeof(pixels));
   assert(ttf_swap_weak_antialias(prior)==(mode==1||mode==3));
   if(mode<3)for(size_t i=0;i<sizeof(pixels);++i){black[mode]+=pixels[i]==0;gray[mode]+=pixels[i]>0&&pixels[i]<15;}
  }
  assert(black[1]>black[0]&&gray[1]>0&&gray[1]<gray[0]&&gray[2]==0);
  assert(!memcmp(rasters[2],rasters[3],sizeof(pixels)));
  for(size_t i=0;i<sizeof(pixels);++i){
   assert(rasters[0][i]!=0||rasters[1][i]==0);
   // 弱档与关闭同在一半覆盖率落到纯黑，但弱档保留其他灰阶。/ Weak shares Off's black threshold but keeps grays elsewhere.
   assert((rasters[1][i]==0)==(rasters[2][i]==0));
  }
 }
 assert(ttf_text_width_px(px,sample)==width);ttf_set_antialias(true);
 puts("PASS: horizontal/vertical Weak AA shares the 50% black threshold with Off, retains grays and preserves advances");
}
static void check_ideographic_space(int advance){
 const int px=44;int above,below,edges[2];
 const char *indent="　　";
 ttf_measure_line_px(px,indent,&above,&below);
 assert(!above&&!below&&!ttf_horizontal_ink_px(px,0x3000,edges));
 assert(!ttf_text_left_bearing_px(px,indent)&&ttf_text_width_px(px,indent)==2*advance);
 uint32_t failures=ttf_font_draw_failures();painted=0;record_coverage=true;
 ttf_draw_text_px(pixels,20,70,px,"　",EPD_DRAW_ALIGN_LEFT,0,15);
 ttf_draw_text_px_vertical(pixels,120,20,px,indent,2,0,15);
 assert(!painted&&ttf_font_draw_failures()==failures);
 assert(ttf_vertical_text_height_px(px,indent,2)==2*advance+2);
 assert(ttf_text_width_px(px,indent)==2*advance);
 // 缩进之后的正文必须与单独在目标位置绘制时一致。/ Text after indentation must match drawing at the target pen.
 memset(pixels,15,sizeof(pixels));ttf_draw_text_px_spaced(pixels,20,70,px,"　　字",2,0,15);
 uint8_t expected[sizeof(pixels)];memcpy(expected,pixels,sizeof(pixels));memset(pixels,15,sizeof(pixels));
 ttf_draw_text_px(pixels,20+2*(advance+2),70,px,"字",EPD_DRAW_ALIGN_LEFT,0,15);
 assert(painted&&!memcmp(expected,pixels,sizeof(pixels)));
}
static void check_packed_builtin(const char *file){
 const char *sample="字体 Aa 12",*column="字体A。";
 const int sizes[]={18,28,35};
 uint8_t raw_raster[3][2][sizeof(pixels)];uint64_t key=0;
 int widths[3],heights[3],above[3],below[3];
 record_coverage=true;
 assert(ttf_font_open_stream(file)==ESP_OK&&!ttf_font_is_builtin()&&active_fd==1);
 key=ttf_font_layout_key();assert(key);
 for(unsigned i=0;i<3;++i){
  widths[i]=ttf_text_width_px(sizes[i],sample);
  ttf_measure_line_px(sizes[i],sample,&above[i],&below[i]);
  heights[i]=ttf_vertical_text_height_px(sizes[i],column,0);
  for(int vert=0;vert<2;++vert){
   memset(pixels,15,sizeof(pixels));painted=0;
   if(vert)ttf_draw_text_px_vertical(pixels,140,10,sizes[i],column,0,0,15);
   else ttf_draw_text_px(pixels,20,94,sizes[i],sample,EPD_DRAW_ALIGN_LEFT,0,15);
   assert(painted>0);memcpy(raw_raster[i][vert],pixels,sizeof(pixels));
  }
 }
 ttf_font_unload();largest_free_block=8u*1024u*1024u;
 assert(ttf_font_open_builtin()==ESP_OK&&ttf_font_is_builtin()&&!active_fd&&ttf_font_layout_key()==key);
#if MOGO_PACKED_BUILTIN_TTF
 assert(live<384u*1024u); // 内置轮廓不得整表常驻。/ Never retain the full built-in outline table.
 const unsigned before=atomic_load(&test_inflates);
#endif
 for(unsigned i=0;i<3;++i){
  int top,bottom;ttf_measure_line_px(sizes[i],sample,&top,&bottom);
  assert(top==above[i]&&bottom==below[i]);
 }
#if MOGO_PACKED_BUILTIN_TTF
 assert(atomic_load(&test_inflates)==before);
#endif
 for(unsigned i=0;i<3;++i){
  assert(ttf_text_width_px(sizes[i],sample)==widths[i]&&ttf_vertical_text_height_px(sizes[i],column,0)==heights[i]);
  for(int vert=0;vert<2;++vert){
   memset(pixels,15,sizeof(pixels));painted=0;
   if(vert)ttf_draw_text_px_vertical(pixels,140,10,sizes[i],column,0,0,15);
   else ttf_draw_text_px(pixels,20,94,sizes[i],sample,EPD_DRAW_ALIGN_LEFT,0,15);
   assert(painted>0&&!memcmp(raw_raster[i][vert],pixels,sizeof(pixels)));
  }
 }
 ttf_font_unload();check_font_memory();
 puts("PASS: real builtin reader vs original file: layout key, advances, inflate-free bounds, horizontal and vertical raster, no whole glyf map");
}
int main(int argc,char **argv){
 if(argc==3 && !strcmp(argv[1],"--check-packed-builtin")) {check_packed_builtin(argv[2]);return 0;}
 if(argc==3 && !strcmp(argv[1],"--check-pack")) {
  assert(ttf_font_open(argv[2])==ESP_OK && !ttf_font_is_builtin() && !strcmp(ttf_font_path(),argv[2]));
  const char *sample="新晰黑繁體Aa";assert(ttf_font_has_text(sample));record_coverage=true;
  for(int px=18;px<=32;px+=7){painted=0;ttf_draw_text_px(pixels,10,80,px,sample,EPD_DRAW_ALIGN_LEFT,0,15);assert(painted>0);}
  ttf_font_unload();puts("Recommended pack: loaded and painted at 18/25/32px");return 0;
 }
 if(argc==3 && !strcmp(argv[1],"--check-blank-percent")) {
  assert(ttf_font_open(argv[2])==ESP_OK && !ttf_font_is_builtin());
  assert(ttf_font_has_text("85 ") && !ttf_font_has_text("85%") && !ttf_font_has_text("%"));
  assert(!ttf_font_slot_has_text(0,"　")&&ttf_font_slot_has_text(0,"、。"));
  check_ideographic_space(ttf_em_px(44));
  // 真正缺字仍显示提示框。/ Real missing characters still paint the fallback box.
  painted=0;ttf_draw_text_px(pixels,20,70,44,"\xf4\x8f\xbf\xbf",EPD_DRAW_ALIGN_LEFT,0,15);
  assert(painted);puts("PASS: missing U+3000 keeps blank em cells without hiding other missing glyphs");
  ttf_font_unload();puts("PASS: ttf_font_has_text rejects blank-outline '%' while preserving spaces");return 0;
 }
 assert(argc==3&&ttf_get_antialias());const char *text="字体设置";unsigned widths[2];
 for(int face=0;face<2;++face){
  assert(ttf_font_open(argv[face+1])==ESP_OK&&ttf_font_ready()&&!ttf_font_is_builtin());
  check_ideographic_space(ttf_text_width_px(44,"一"));
  assert(ttf_font_has_text(text)&&!ttf_font_has_text("\xf4\x8f\xbf\xbf"));
  unsigned initial_opens=opens;size_t resident=live;unsigned old_height=0;
  ui_text_set_system_font(!face);ui_text_set_system_scale(!face);
  const int sizes[]={32,40,48};
  for(unsigned i=0;i<3;++i){
   int px=sizes[i];char title[64];strcpy(title,text);
   assert(ui_text_title_fit(title,px,300,text)==px&&!strcmp(title,text));
   int above,below;ttf_measure_line_px(px,text,&above,&below);
   assert((unsigned)(above+below)>old_height);old_height=above+below;
   record_coverage=true;memset(pixels,15,sizeof(pixels));painted=0;
   ui_text_title_vc(pixels,200,80,px,title,text,EPD_DRAW_ALIGN_CENTER);assert(painted>0);
   uint8_t expected[sizeof(pixels)];memset(expected,15,sizeof(expected));   ttf_draw_text_px(expected,200,80+(above-below)/2,px,title,EPD_DRAW_ALIGN_CENTER,0,15);
   assert(!memcmp(pixels,expected,sizeof(pixels)));
   size_t warm=live;
   for(unsigned n=0;n<15;++n)ui_text_title_vc(pixels,200,80,px,title,text,EPD_DRAW_ALIGN_CENTER);
   assert(live==warm&&opens==initial_opens&&active_fd==1&&!strcmp(ttf_font_path(),argv[face+1]));
  }
  if(!face){check_vertical_rotated_column();check_italic();check_weak_antialias();}
  // 设置字体名称复用实际活动字库；AA开关恢复，字号适配而不换字库。
  // The settings name reuses the real face, restores AA and fits UI sizes without opening another font.
  for(ui_scale=100;ui_scale<=200;ui_scale+=50){
   ui_text_set_system_scale(true);ttf_set_antialias(false);
   EpdRect box={30,30,190,80};memset(pixels,15,sizeof(pixels));painted=0;
   draw_reading_font_name(pixels,box,text);assert(painted&&!ttf_get_antialias()&&ttf_font_selected()==0);
   uint8_t actual[sizeof(pixels)];memcpy(actual,pixels,sizeof(pixels));
   int px=ui_text_effective_px(27),above,below;char fitted[64];strcpy(fitted,text);
   while(ttf_text_width_px(px,fitted)>box.width){size_t n=strlen(fitted)-1;while(n&&((unsigned char)fitted[n]&0xc0)==0x80)--n;fitted[n]=0;}
   ttf_measure_line_px(px,fitted,&above,&below);ttf_set_antialias(true);memset(pixels,15,sizeof(pixels));
   ttf_draw_text_px(pixels,box.x,box.y+box.height/2+(above-below)/2,px,fitted,EPD_DRAW_ALIGN_LEFT,0,15);
   assert(!memcmp(actual,pixels,sizeof(pixels))&&opens==initial_opens&&active_fd==1);
  }
  ui_scale=100;ui_text_set_system_scale(!face);
  // 目录标题同一活动字库原生绘制，混合白/选中灰底，临时AA不能改变正文开关。
  // Directory titles rasterize in the same active face on white/selected gray, restoring body AA afterward.
  for(ui_scale=100;ui_scale<=200;ui_scale+=100)for(int background=0xc0;background<=0xff;background+=0x3f){
   ui_text_set_system_scale(true);ui_text_set_system_font(!face);ttf_set_stroke_adjust(0);ttf_set_antialias(false);
   uint8_t back=background>>4;EpdRect box={20,30,300,100};
   memset(pixels,back,sizeof(pixels));record_coverage=true;painted=0;
   toc_title(pixels,box,30,text,(uint8_t)background);
   assert(painted&&!ttf_get_antialias()&&opens==initial_opens&&active_fd==1);
   uint8_t actual[sizeof(pixels)];memcpy(actual,pixels,sizeof(pixels));
   int px=ui_text_effective_px(30),above,below;char shown[64];strcpy(shown,text);
   px=ui_text_title_fit(shown,px,box.width,text);ttf_measure_line_px(px,shown,&above,&below);
   memset(pixels,back,sizeof(pixels));ttf_set_antialias(true);
   ttf_draw_text_px(pixels,box.x,box.y+box.height/2+(above-below)/2,px,shown,EPD_DRAW_ALIGN_LEFT,0,back);
   assert(!memcmp(actual,pixels,sizeof(pixels)));
   unsigned edges=0;for(unsigned n=0;n<sizeof(pixels);++n){assert(pixels[n]<=back);edges+=pixels[n]>0&&pixels[n]<back;}
   assert(edges);
  }
  ui_scale=100;ui_text_set_system_scale(!face);
  // 按导入字体实绘像素核对行顶、行中两种基线的墨迹区间。
  // Check line-top and centered ink bounds against actual imported-font pixels.
  ui_text_set_system_font(true);ui_text_set_system_scale(false);record_coverage=true;
  for(int centered=0;centered<2;++centered)for(int px=18;px<=48;px+=15){
   const char *ink="字体设置 Ágj";int top,end;const int anchor=86;
   ui_text_ink_y_px(px,ink,centered,&top,&end);assert(top<end);
   memset(pixels,15,sizeof(pixels));
   if(centered)ui_text_fixed_vc(pixels,20,anchor,px,ink,EPD_DRAW_ALIGN_LEFT,false);
   else ui_text(pixels,20,anchor,px-2,ink,EPD_DRAW_ALIGN_LEFT,false);
   unsigned count=0;
   for(int y=0;y<200;++y)for(int x=0;x<400;++x)if(pixels[y*400+x]!=15){
    assert(y>=anchor+top&&y<anchor+end);++count;
   }
   assert(count>0);
  }
  ui_text_set_system_font(false);ui_text_set_system_scale(!face);record_coverage=false;
  // Static imported faces must respond too, without changing advances or native normal strokes.
  int native_width=ttf_text_width_px(48,text),axis=ttf_get_weight();
  uint8_t native_mask[300*100],weighted[300*100];
  memset(native_mask,0,sizeof(native_mask));
  assert(ttf_text_mask_px(native_mask,300,100,20,70,48,text));
  size_t last_coverage=0;
  for(int level=-2;level<=2;++level){
   ttf_set_stroke_adjust(level);assert(ttf_get_stroke_adjust()==level&&ttf_get_weight()==axis);
   memset(weighted,0,sizeof(weighted));assert(ttf_text_mask_px(weighted,300,100,20,70,48,text));
   size_t coverage=0;for(unsigned n=0;n<sizeof(weighted);++n)coverage+=weighted[n];
   assert(coverage>last_coverage);last_coverage=coverage;
   assert(ttf_text_width_px(48,text)==native_width&&active_fd==1);
   if(!level)assert(!memcmp(native_mask,weighted,sizeof(weighted)));
   size_t warm=live;memset(weighted,0,sizeof(weighted));
   assert(ttf_text_mask_px(weighted,300,100,20,70,48,text)&&live==warm);
  }
  // 真实TTF普通、带字距、两端对齐绘制：关闭AA只改变覆盖率，字号/字宽/字库/缓存不变。
  record_coverage=true;
  for(int level=-2;level<=2;++level){
   ttf_set_stroke_adjust(level);ttf_set_antialias(true);
   memset(pixels,15,sizeof(pixels));ttf_draw_text_px(pixels,20,80,48,text,EPD_DRAW_ALIGN_LEFT,0,15);
   uint8_t smooth[sizeof(pixels)];memcpy(smooth,pixels,sizeof(smooth));size_t warm=live;
   unsigned mid=0;for(unsigned n=0;n<sizeof(pixels);++n)if(pixels[n]>0&&pixels[n]<15)++mid;
   assert(mid);
   ttf_set_antialias(false);assert(!ttf_get_antialias());
   for(int style=0;style<3;++style){
    memset(pixels,15,sizeof(pixels));
    if(!style)ttf_draw_text_px(pixels,20,80,48,text,EPD_DRAW_ALIGN_LEFT,0,15);
    else if(style==1)ttf_draw_text_px_spaced(pixels,20,80,48,text,2,0,15);
    else ttf_draw_text_px_fitted(pixels,20,80,48,text,0,native_width+9,0,15);
    unsigned ink=0;for(unsigned n=0;n<sizeof(pixels);++n){assert(pixels[n]==0||pixels[n]==15);ink+=pixels[n]==0;}
    assert(ink&&ttf_text_width_px(48,text)==native_width&&live==warm&&active_fd==1);
   }
   ttf_set_antialias(true);memset(pixels,15,sizeof(pixels));
   ttf_draw_text_px(pixels,20,80,48,text,EPD_DRAW_ALIGN_LEFT,0,15);assert(!memcmp(smooth,pixels,sizeof(smooth))&&live==warm);
  }
  record_coverage=false;
  ttf_set_stroke_adjust(0);assert(opens==initial_opens);
  // 清理全部槽的缓存后活动字体和句柄保留，字形按需重建且像素一致。
  // Clearing every slot retains the active face/handle; lazy glyph rebuilding produces identical pixels.
  record_coverage=true;ttf_set_antialias(true);memset(pixels,15,sizeof(pixels));
  ttf_draw_text_px(pixels,20,80,48,text,EPD_DRAW_ALIGN_LEFT,0,15);
  uint8_t before_trim[sizeof(pixels)];memcpy(before_trim,pixels,sizeof(pixels));
  size_t before_trim_live=live,freed=ttf_font_cache_clear_all();
  assert(freed>0&&live+freed==before_trim_live&&ttf_font_ready()&&active_fd==1&&opens==initial_opens);
  check_font_memory();assert(ttf_font_cache_clear_all()==0);
  memset(pixels,15,sizeof(pixels));ttf_draw_text_px(pixels,20,80,48,text,EPD_DRAW_ALIGN_LEFT,0,15);
  assert(!memcmp(before_trim,pixels,sizeof(pixels))&&opens==initial_opens&&active_fd==1);
  record_coverage=false;
  widths[face]=ttf_text_width_px(40,text);
  // 暖缓存清理后可能低于起点；直接比较上界，避免无符号减法下溢。
  // Trimming warm caches may fall below the baseline; compare the cap without unsigned subtraction.
  check_font_memory();assert(live<resident+128*1024&&peak<1024*1024);
 }
 assert(widths[1]>widths[0]&&max_fd==1);
 // 锁屏流式借用与 0 号槽暂存：跳过 glyf 整表映射，不丢阅读字形缓存，解锁零重开；失败回滚与低内存回退均无泄漏。
 // Stream-only lock stash: skips whole-table glyf maps, preserves reader glyph cache, pops with zero reopens; failure rollback, low-PSRAM fallback and unload stay leak-free.
 {
  largest_free_block=4u*1024u*1024u;
  assert(ttf_font_open(argv[2])==ESP_OK&&!strcmp(ttf_font_path(),argv[2])&&active_fd==1);
  // 验证无光栅化行高测量：冷缓存测高不新增字形缓存占用，且结果与实际光栅化绘制后的缓存字形逐像素一致。
  // Raster-free line measurement adds zero glyph-cache allocations and matches cached rasterized glyphs across sizes and strokes.
  const int check_px[]={18,26,32,40,48};
  for(int level=-2;level<=2;++level){
   ttf_set_stroke_adjust(level);
   for(unsigned i=0;i<sizeof(check_px)/sizeof(check_px[0]);++i){
    int cold_above=0,cold_below=0,warm_above=0,warm_below=0;
    ttf_font_cache_clear();
    ttf_measure_line_px(check_px[i],text,&cold_above,&cold_below);
    size_t after_cold_measure=live;
    ttf_measure_line_px(check_px[i],text,&warm_above,&warm_below);
    assert(live==after_cold_measure&&cold_above==warm_above&&cold_below==warm_below);
    record_coverage=true;memset(pixels,15,sizeof(pixels));
    ttf_draw_text_px(pixels,20,100,check_px[i],text,EPD_DRAW_ALIGN_LEFT,0,15);
    ttf_measure_line_px(check_px[i],text,&warm_above,&warm_below);
    assert(cold_above==warm_above&&cold_below==warm_below);
   }
  }
  ttf_set_stroke_adjust(0);record_coverage=true;
  // 预热阅读字形缓存，再暂存 0 号槽以流式打开 system.ttf。
  // Warm the reader glyph cache, then stash slot 0 to open system.ttf in stream-only mode.
  ttf_draw_text_px(pixels,20,100,40,text,EPD_DRAW_ALIGN_LEFT,0,15);
  size_t reader_warm_live=live;unsigned opens_before=opens;bool stashed=false;
  assert(ttf_font_push_stream(argv[1],&stashed)==ESP_OK&&stashed&&!strcmp(ttf_font_path(),argv[1])&&active_fd==2);
  assert((unsigned)ttf_text_width_px(40,text)==widths[0]);
  // 流式打开不映射 glyf 整表，且内存盘点覆盖暂存槽与当前槽全部字节。
  // Stream-only open skips whole-table glyf maps and memory inventory covers both active and stashed slots.
  check_font_memory();
  ui_text_set_system_font(true);
  assert(ui_text_fit_px(32,200,58,text)>0&&ui_text_fit_px(32,200,58,text)<=32);
  ui_text_set_system_font(false);
  assert(ttf_font_pop_stashed()&&!strcmp(ttf_font_path(),argv[2])&&active_fd==1&&opens==opens_before+1);
  assert(live==reader_warm_live&&(unsigned)ttf_text_width_px(40,text)==widths[1]);
  // 还原后直接绘制不增加任何新缓存分配，证明阅读字形缓存完整保留。
  // Drawing right after pop allocates zero new glyph bytes, proving the reader glyph cache survived intact.
  ttf_draw_text_px(pixels,20,100,40,text,EPD_DRAW_ALIGN_LEFT,0,15);
  assert(live==reader_warm_live);
  record_coverage=false;
  assert(!ttf_font_pop_stashed());
  // 目标文件不存在时回滚，原阅读槽完整保留。
  // Missing target rolls back cleanly with slot 0 intact.
  stashed=true;assert(ttf_font_push_stream("/absent/missing.ttf",&stashed)!=ESP_OK&&!stashed);
  assert(!strcmp(ttf_font_path(),argv[2])&&active_fd==1&&live==reader_warm_live);
  check_font_memory();
  // 暂存状态下调用 ttf_font_unload 同步释放暂存槽与临时槽，句柄与内存全部归零。
  // ttf_font_unload while stashed releases both active and stashed slots cleanly.
  assert(ttf_font_push_stream(argv[1],&stashed)==ESP_OK&&stashed&&active_fd==2);
  assert(ttf_font_cache_clear_all()>0);check_font_memory();
  ttf_font_unload();assert(!active_fd&&!ttf_font_ready()&&!ttf_font_pop_stashed());check_font_memory();
  // 低 PSRAM 余量时自动回退原地流式打开，不暂存且不泄漏。
  // Low PSRAM headroom falls back to in-place stream-only open without stashing or leaking.
  largest_free_block=512u*1024u;
  assert(ttf_font_open(argv[2])==ESP_OK&&active_fd==1);
  stashed=true;assert(ttf_font_push_stream(argv[1],&stashed)==ESP_OK&&!stashed&&active_fd==1&&!strcmp(ttf_font_path(),argv[1]));
  assert(!ttf_font_pop_stashed());
  largest_free_block=0;
 }
 ttf_font_unload();assert(!active_fd&&!ttf_font_ready()&&!ttf_font_has_text(text));
 // 每次失败/换槽都交还镜像；首次块工作区保留后，重复退出的常驻占用不增长。
 // Failed/replaced slots release images; after initial block workspaces persist, repeated exits retain constant resident bytes.
 _Static_assert(TTF_FONT_SLOTS == 5 && TTF_FONT_SLOT_SYSTEM == 0, "one system face and four embedded faces");
 size_t warm_live=0;
 for(unsigned round=0;round<20;++round){
  assert(ttf_font_open_builtin()==ESP_OK&&ttf_font_is_builtin()&&ttf_font_selected()==0);
  int slots[TTF_FONT_SLOTS-1];
  unsigned checks=map_checks;
  for(unsigned i=0;i<TTF_FONT_SLOTS-1;++i){
   size_t bytes;uint8_t *data=owned_font_copy(argv[1],&bytes);slots[i]=ttf_font_open_mem(data,bytes,"embedded");
   assert(slots[i]==(int)i+1&&ttf_font_slot_ready(slots[i])&&ttf_font_selected()==0&&ttf_font_slot_has_text(slots[i],text));
  }
  // 已驻留的字库无需申请整表副本和读卡块。/ Resident faces need neither table copies nor card blocks.
  assert(map_checks==checks);
#if CONFIG_READER_PERF && CONFIG_READER_MEMORY
  reader_memory_stats_t resident={0};ttf_font_memory_stats(&resident);assert(!resident.font_blocks);
#endif
  size_t before=live,bytes;uint8_t *overflow=owned_font_copy(argv[1],&bytes);
  assert(ttf_font_open_mem(overflow,bytes,"overflow")==-1&&live==before);
  // 四个书内字体占满时，面板不改变当前游标、正文身份和书内槽，关闭后完全释放。
  // With all embedded slots occupied, panel streams preserve the cursor and faces and release every allocation.
  ttf_font_select(slots[1]);largest_free_block=4u*1024u*1024u;
  ttf_font_prepare_panel(argv[1]);
  assert(ttf_font_selected()==slots[1] && ttf_font_select_panel(argv[1]) && active_fd==1);
  assert(ttf_font_selected()>=TTF_FONT_SLOTS && ttf_font_is_builtin() && ttf_font_has_text(text));
  check_font_memory();ttf_font_select(slots[1]);ttf_font_release_panel();largest_free_block=0;
  assert(live==before && !active_fd && ttf_font_selected()==slots[1]);
  for(unsigned i=0;i<TTF_FONT_SLOTS-1;++i)assert(ttf_font_slot_ready(slots[i]));
  ttf_font_unload();
  assert(ttf_font_selected()==slots[1]&&ttf_font_slot_ready(slots[1])&&!ttf_font_slot_ready(0));
  assert(ttf_font_open_builtin()==ESP_OK&&ttf_font_selected()==slots[1]);
  ttf_font_close_embedded();ttf_font_close_embedded();assert(ttf_font_selected()==0&&ttf_font_ready());
  for(unsigned i=0;i<TTF_FONT_SLOTS-1;++i)assert(!ttf_font_slot_ready(slots[i]));
  check_font_memory();before=live;uint8_t *bad=heap_caps_calloc(64,1,3);
  assert(ttf_font_open_mem(bad,64,"invalid")==-1&&live==before);
  assert(ttf_font_slot_ready(0)&&ttf_font_selected()==0&&!active_fd);
  if(round)assert(live==warm_live);else warm_live=live;
 }
 ttf_font_unload();check_font_memory();
 puts("PASS: 20 real font-slot cycles preserve system selection, reject full/invalid slots, reclaim owned images and retain constant warm workspace bytes");
 puts("PASS: actual imported system/reader TTF at 32/40/48px, direct raster identity, five stroke levels with native normal identity and fixed advances, single file/face, cache eviction/rebuild pixel identity and no duplicate font load");
}
'''
    helper='static void copy_text(char *to,size_t cap,const char *from){snprintf(to,cap,"%s",from);}'+'\n'+function('draw_reading_font_name',ROOT/'main/apps/reader_typography_ui.c')+'\n'
    for name in ('one_line','toc_title'):
        helper += function(name,ROOT/'main/apps/book_toc.c')+'\n'
    unit=unit.replace('int main(int argc,char **argv){',helper+'int main(int argc,char **argv){')
    (work / 'test.c').write_text(unit)
    flags = ['cc', '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function',
             '-Wno-unused-variable', '-fsanitize=address,undefined', '-ffunction-sections', '-fdata-sections',
             '-I' + str(work), '-I' + str(ROOT / 'main/font'), '-I' + str(ROOT / 'main/ui'),
             '-I' + str(ROOT / 'main'), "-I" + str(ROOT / "main/boot"), "-I" + str(ROOT / "main/diagnostics"), "-I" + str(ROOT / "main/display"), "-I" + str(ROOT / "main/settings"), '-I' + str(ROOT / 'tools/ui_gesture_stubs')]
    pack_sources = []
    if packed_builtin:
        flags.append('-DMOGO_PACKED_BUILTIN_TTF=1')
        pack_sources = [str(ROOT / 'main/font/builtin_font_pack.c'), '-lz']
    subprocess.run(flags + ['-Dopen=title_test_open', '-Dclose=title_test_close', '-c',
                            str(ROOT / 'main/font/ttf_font.c'), '-o', str(work / 'ttf.o')], check=True)
    subprocess.run(flags + ['-Dclose=title_test_close', '-c',
                            str(ROOT / 'main/font/ttf_font_source.c'), '-o', str(work / 'source.o')], check=True)
    gc = '-Wl,-dead_strip' if os.uname().sysname == 'Darwin' else '-Wl,--gc-sections'
    subprocess.run(flags + [str(work / 'test.c'), str(work / 'assets.c'), str(work / 'ttf.o'), str(work / 'source.o'), str(ROOT / 'main/font/ttf_block_cache.c'), str(ROOT / 'main/font/ttf_glyph_cache.c'),
                            str(ROOT / 'main/ui/ui_kit.c'), *pack_sources, '-lm', gc, '-o', str(work / 'test')], check=True)
    subprocess.run([str(work / 'test'), str(work / 'system.ttf'), str(work / 'reader.ttf')], check=True)
    if packed_builtin:
        subprocess.run([str(work / 'test'), '--check-packed-builtin', str(work / 'system.ttf')], check=True)
    subprocess.run([str(work / 'test'), '--check-blank-percent', str(work / 'blank_pct.ttf')], check=True)
    for pack in filter(None, os.environ.get('MOGO_TEST_FONT_PACKS', '').split(os.pathsep)):
        subprocess.run([str(work / 'test'), '--check-pack', pack], check=True)
