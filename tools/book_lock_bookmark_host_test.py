#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
# 中文：编译真实PNG行解码与透明书封，验证PNG alpha、JPG纯色边缘键控、任意当前底图和两种取景方式。
# English: Compile the real PNG row decoder and cover compositor; verify PNG alpha, solid-edge JPEG keying, arbitrary current backgrounds and both framing modes.
from pathlib import Path
import os,re,struct,subprocess,tempfile,zlib
from home_cover_cache_host_test import function
from run_reader_baseline import toolchain
r=Path(__file__).resolve().parents[1]
c=r/'main/image/image_decode.c'
u=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <errno.h>
#include <utime.h>
#include "png.h"
#include "ui_image_dither.h"
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
#define BYTES (684u*1216u/2u)
#define BOOK_IMAGE_FILE_MAX (50u*1024u*1024u)
typedef struct {int x,y,width,height;}EpdRect;
enum {EPD_ROT_PORTRAIT=1,EPD_ROT_INVERTED_PORTRAIT=2,EPD_ROT_INVERTED_LANDSCAPE=3};
#ifdef MIRROR
// 产品几何：逻辑684x1216落在1216x684的倒置竖屏缓冲里。/ Product geometry: logical 684x1216 stored in a 1216x684 inverted-portrait buffer.
#define PANEL_W 1216
#define PANEL_H 684
#define PANEL_ROT 2
#else
#define PANEL_W 684
#define PANEL_H 1216
#define PANEL_ROT 0
#endif
static unsigned budget=8u*1024u*1024u;
static size_t heap_caps_get_free_size(unsigned flags){(void)flags;return budget;}
static unsigned stage_attempts,stage_frees,stage_writes;
static size_t stage_write_bytes[4];
static bool count_stage_writes,fail_stage_alloc,fail_stage_write;
static void *stage_ptr;
static void *heap_caps_malloc(size_t n,unsigned flags){
 if(n!=32768)return budget>=n?malloc(n):NULL;
 assert(flags==(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)&&!stage_ptr);++stage_attempts;
 return stage_ptr=!fail_stage_alloc&&budget>=n?malloc(n):NULL;
}
static void fixture_free(void *p){
 if(p&&p==stage_ptr){stage_ptr=NULL;++stage_frees;}
 free(p);
}
static size_t fixture_fwrite(const void *p,size_t size,size_t n,FILE *f){
 if(p==stage_ptr&&count_stage_writes){
  assert(size==1&&stage_writes<4);stage_write_bytes[stage_writes++]=n;
  if(fail_stage_write)return n-1;
 }
 return fwrite(p,size,n,f);
}
static int epd_get_rotation(void){return PANEL_ROT;}
static int epd_width(void){return PANEL_W;}
static int epd_height(void){return PANEL_H;}
static uint8_t epd_get_pixel(int x,int y,int w,int h,const uint8_t *fb){assert(x>=0&&y>=0&&x<w&&y<h);int i=y*w+x;return ((fb[i/2]>>(i%2?4:0))&15)<<4;}
static void epd_draw_pixel(int x,int y,uint8_t gray,uint8_t *fb){
 int px=x,py=y;
#ifdef MIRROR
 px=y;py=PANEL_H-1-x;
#endif
 assert(px>=0&&py>=0&&px<PANEL_W&&py<PANEL_H);int i=py*PANEL_W+px;
 fb[i/2]=(fb[i/2]& (i%2?15:240))|((gray>>4)<<(i%2?4:0));}

static void *cover_alloc(size_t n){return heap_caps_malloc(n,0);}
static void decode_yield(unsigned at){(void)at;}
typedef struct{unsigned x,y,width,height;}book_crop_t;
'''
for n in ('luminance','scale_axis'):u+=function(n,c)+'\n'
u+='typedef struct{uint16_t at;uint8_t frac;}scale_step_t;\n'
for n in ('scale_gap','scale_map','scale_next','bilinear4','book_cover_crop'):u+=function(n,c)+'\n'
u+='typedef bool (*image_cancel_fn)(void *);\ntypedef struct{const uint8_t *data;size_t size,pos;FILE *file;image_cancel_fn cancelled;void *context;}png_input_t;\n'
for n in ('png_read_mem','png_gray_input_cancel','png_gray_input','book_png_file_layer_cancel','book_png_file_layer'):u+=function(n,c)+'\n'
u+=r'''
static bool book_image_file_dimensions(const char *path,bool png,unsigned *w,unsigned *h){
 FILE *jpg=!png?fopen(path,"rb"):NULL;
 if(jpg){fclose(jpg);*w=strstr(path,"wide")?64:32;*h=32;return true;}
 uint8_t b[24];FILE *f=fopen(path,"rb");if(!f)return false;bool ok=fread(b,1,24,f)==24&&!memcmp(b,"\211PNG\r\n\032\n",8);fclose(f);
 *w=(uint32_t)b[16]<<24|(uint32_t)b[17]<<16|(uint32_t)b[18]<<8|b[19];*h=(uint32_t)b[20]<<24|(uint32_t)b[21]<<16|(uint32_t)b[22]<<8|b[23];return ok;
}
static bool book_image_file_grayscale_cancel(const char *path,bool png,unsigned w,unsigned h,uint8_t *out,
                                              image_cancel_fn cancelled,void *context){
 (void)context;if(png||!out||(cancelled&&cancelled(context)))return false;
 unsigned edge=strstr(path,"dark")?16:strstr(path,"coral")?96:255;
 unsigned ink=strstr(path,"dark")?240:0;
 for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){bool body=x>=w/4&&x<3*w/4&&y>=h/4&&y<3*h/4;out[y*w+x]=(uint8_t)(body?ink:edge);}
 return true;
}
'''
source=(r/'main/book/book_lock_bookmark.c').read_text()
source=re.sub(r'^#include[^\n]*\n','',source,flags=re.M)
source=source.replace('#define ROOT "/sdcard/.read-pico-cache"','#define ROOT CACHE_ROOT')
u+=function("ui_image_dither_gray",r/"main/ui/ui_image_dither.c")+"\n"
u+='#define free fixture_free\n#define fwrite fixture_fwrite\n'+source+'\n#undef free\n#undef fwrite\n'
u+=r'''

static void check_stage(void){
 // 257 个 128 字节字面块：逐字节检查跨满块与尾块，随后注入短写。
 // 257 literal runs of 128 bytes: verify the full and tail batches byte-for-byte, then inject a short write.
 enum {INPUT=257*128,ENCODED=257*129};
 uint8_t plain[INPUT],packed[ENCODED],expected[ENCODED];
 uint32_t bytes=0,hash=0;
 for(unsigned i=0;i<257;++i){
  expected[i*129]=127;
  for(unsigned j=0;j<128;++j)expected[i*129+1+j]=plain[i*128+j]=(uint8_t)(j&1);
 }
 unsigned attempts=stage_attempts,frees=stage_frees;
 FILE *f=tmpfile();assert(f);
 count_stage_writes=true;
 assert(layer_encode(f,plain,sizeof(plain),&bytes,&hash));
 assert(stage_attempts==attempts+1&&stage_frees==frees+1&&!stage_ptr);
 assert(stage_writes==2&&stage_write_bytes[0]==LOCK_LAYER_STAGE&&stage_write_bytes[1]==ENCODED-LOCK_LAYER_STAGE);
 assert(bytes==ENCODED&&hash==layer_hash(expected,sizeof(expected),2166136261u));
 rewind(f);assert(fread(packed,1,sizeof(packed),f)==sizeof(packed)&&!memcmp(packed,expected,sizeof(packed)));
 assert(fgetc(f)==EOF&&!fclose(f));
 f=tmpfile();assert(f);
 stage_writes=0;fail_stage_write=true;bytes=0;hash=0;
 assert(!layer_encode(f,plain,sizeof(plain),&bytes,&hash));
 assert(stage_attempts==attempts+2&&stage_frees==frees+2&&!stage_ptr);
 assert(stage_writes==1&&bytes==0&&hash==0&&!fclose(f));
 fail_stage_write=false;count_stage_writes=false;
}

static bool thumb_cancel(void *ctx){(void)ctx;return true;}
static void check_white_regions(void){
 uint8_t gray[31*19],before[31*19],alpha[31*19],reach[31*19];unsigned queue[31*19],seed=47;
 // 和独立像素BFS对照，覆盖分岔、窄缝、封闭白岛及单行单列。
 // Compare against an independent pixel BFS across branches, narrow passages, enclosed islands and one-row/column inputs.
 for(unsigned trial=0;trial<400;++trial){
  unsigned w=trial%31+1,h=trial%19+1,n=w*h,head=0,tail=0;
  memset(alpha,255,n);memset(reach,0,n);
  for(unsigned at=0;at<n;++at){seed=seed*1664525u+1013904223u;gray[at]=(seed>>29)<5?255:(seed&1?249:80);}
  memcpy(before,gray,n);
  for(unsigned corner=0;corner<4;++corner){unsigned at=(unsigned[]){0,w-1,(h-1)*w,h*w-1}[corner];if(gray[at]>=250&&!reach[at]){reach[at]=1;queue[tail++]=at;}}
  while(head<tail){unsigned at=queue[head++],x=at%w,y=at/w,adj[4]={x?at-1:at,x+1<w?at+1:at,y?at-w:at,y+1<h?at+w:at};for(unsigned d=0;d<4;++d){unsigned next=adj[d];if(!reach[next]&&gray[next]>=250){reach[next]=1;queue[tail++]=next;}}}
  assert(remove_white_background(gray,alpha,w,h));
  for(unsigned at=0;at<n;++at){assert(alpha[at]==(reach[at]?0:255));assert(gray[at]==(reach[at]?0:before[at]));}
 }
 // 真实透明度不作颜色键，保留白色主体；内存不足不修改输入。
 // Existing alpha bypasses color-keying and preserves white art; allocation failure leaves inputs untouched.
 memset(gray,255,sizeof(gray));memset(alpha,255,sizeof(alpha));alpha[100]=128;
 assert(remove_white_background(gray,alpha,31,19)&&alpha[0]==255&&alpha[100]==128&&gray[0]==255);
 alpha[100]=255;budget=0;assert(!remove_white_background(gray,alpha,31,19));budget=8u*1024u*1024u;
 for(unsigned at=0;at<sizeof(gray);++at)assert(gray[at]==255&&alpha[at]==255);
 uint8_t *large=malloc(2*684u*1216u);assert(large);memset(large,255,2*684u*1216u);
 assert(remove_white_background(large,large+684u*1216u,684,1216));
 for(unsigned at=0;at<2*684u*1216u;++at)assert(!large[at]);free(large);
}
static void check_corner_keying(void){
 uint8_t gray[9*9],alpha[9*9];
 memset(gray,80,sizeof(gray));memset(alpha,255,sizeof(alpha));
 // Broad white background reaches the corners; a separate white pixel touches the left edge only.
 for(unsigned y=0;y<3;++y)for(unsigned x=0;x<9;++x)gray[y*9+x]=255;
 for(unsigned x=0;x<9;++x)gray[8*9+x]=255;
 gray[4*9]=255;
 assert(remove_flat_background(gray,alpha,9,9));
 for(unsigned x=0;x<9;++x){assert(alpha[x]==0);assert(alpha[8*9+x]==0);}
 assert(alpha[4*9]==255&&gray[4*9]==255);
}
int main(int argc,char **argv){
 check_stage();
 assert(argc>=4);check_white_regions();check_corner_keying();
 uint8_t thumbnail[160*284+16];memset(thumbnail,0xaa,sizeof(thumbnail));
 assert(book_lock_bookmark_thumbnail(argv[2],160,284,thumbnail,NULL,NULL));
 assert(thumbnail[15*160+15]>=238&&thumbnail[90*160+120]==0);
 for(unsigned i=160*284;i<sizeof(thumbnail);++i)assert(thumbnail[i]==0xaa);
 assert(!book_lock_bookmark_thumbnail(argv[2],160,284,thumbnail,thumb_cancel,NULL));
 assert(book_lock_bookmark_thumbnail(argv[4],160,284,thumbnail,NULL,NULL));
 budget=0;assert(!book_lock_bookmark_thumbnail(argv[2],160,284,thumbnail,NULL,NULL));budget=8u*1024u*1024u;

 uint8_t *fb=malloc(BYTES),*original=malloc(BYTES);assert(fb&&original);memset(original,0xaa,BYTES);
 memcpy(fb,original,BYTES);
 assert(book_lock_bookmark_draw(fb,argv[2]));
 // 整张正方形PNG上下留白，黑色保留不透明；透明区保留原文字底图。
 // A square PNG has vertical canvas margins; black stays opaque, transparency preserves reading pixels.
 assert(pixel(fb,300,100)==170&&pixel(fb,300,1150)==170);
 assert(pixel(fb,80,350)==170);assert(pixel(fb,520,350)==0);
 assert(pixel(fb,80,800)>=187&&pixel(fb,80,800)<=221);assert(pixel(fb,520,800)==255);
 // 验证中间灰前景套用壁纸调色曲线，且不改变纯黑、纯白、透明底页与缩图棋盘。
 // Verify midtone foregrounds apply the wallpaper tone curve while preserving black, white, underlay and thumbnail checker.
 uint8_t tone_thumb[160*284];
 assert(book_lock_bookmark_thumbnail(argv[8],160,284,tone_thumb,NULL,NULL));
 assert(tone_thumb[15*160+15]>=238);
 assert(tone_thumb[142*160+120]==ui_image_wallpaper_tone(160));
 memset(fb,0xaa,BYTES);
 assert(book_lock_bookmark_draw(fb,argv[8]));
 assert(pixel(fb,300,100)==170&&pixel(fb,80,350)==170);
 assert(pixel(fb,520,350)==ui_image_dither_gray(ui_image_wallpaper_tone(160),520,350));
 assert(pixel(fb,80,800)==ui_image_dither_gray((ui_image_wallpaper_tone(160)*128u+170u*127u+127u)/255u,80,800));
 if(argc>=11){
  FILE *bg=fopen(argv[9],"rb");assert(bg&&fread(original,1,BYTES,bg)==BYTES);fclose(bg);
  memcpy(fb,original,BYTES);
  assert(book_lock_bookmark_draw(fb,argv[10]));
  FILE *out=fopen("preview.pgm","wb");assert(out);fprintf(out,"P5\n684 1216\n255\n");
  for(int y=0;y<1216;++y)for(int x=0;x<684;++x)fputc(pixel(fb,x,y),out);fclose(out);
 }
 // 首页、设置、阅读等任意页面直接作为底图；没有书籍文件或阅读记录前提。
 // Any Home/settings/reader frame works without a book file or reading-history prerequisite.
 for(unsigned shade=0;shade<16;++shade){
  memset(fb,shade*17u,BYTES);assert(book_lock_bookmark_draw(fb,argv[2]));
  assert(pixel(fb,300,100)==shade*17u&&pixel(fb,80,350)==shade*17u&&pixel(fb,520,350)==0);
 }
 // 不透明白底PNG：边缘显示当前页面，黑色外框及内部白色图案保持不透明。
 // Opaque white-background PNG: reveal the current page at the edges, retaining the black border and enclosed white artwork.
 memset(fb,0xaa,BYTES);assert(book_lock_bookmark_draw(fb,argv[3]));
 assert(pixel(fb,10,300)==170&&pixel(fb,100,400)==0&&pixel(fb,342,600)==255);
 // JPG无alpha，连通纯色画布透明；中心主体覆盖底图。
 // JPEG has no alpha: connected flat canvas becomes transparent while the center subject covers the page.
 memset(fb,0xaa,BYTES);assert(book_lock_bookmark_draw(fb,argv[4]));
 assert(pixel(fb,10,300)==170&&pixel(fb,342,608)==0);
 // 深色与彩色（转灰后的中灰）纯底也按边缘主色键控，中心主体保留。
 // Dark and colored (mid-gray after conversion) flat backgrounds use the edge tone too, preserving the subject.
 memset(fb,0xaa,BYTES);assert(book_lock_bookmark_draw(fb,argv[5]));
 assert(pixel(fb,10,300)==170&&pixel(fb,342,608)>=221&&pixel(fb,342,608)<=255);
 memset(fb,0xaa,BYTES);assert(book_lock_bookmark_draw(fb,argv[6]));
 assert(pixel(fb,10,300)==170&&pixel(fb,342,608)==0);
 // 显示方式参与缓存键：宽图完整显示留上下边，裁切填满在同一位置显示主体。
 // The fit mode participates in the cache key: a wide image has top/bottom margins in fit mode, while crop fills that position.
 memset(fb,0xaa,BYTES);assert(book_lock_bookmark_draw_mode(fb,argv[7],true));
 assert(pixel(fb,342,400)==0&&!book_lock_bookmark_cached());
 memset(fb,0xaa,BYTES);assert(book_lock_bookmark_draw_mode(fb,argv[7],true));
 assert(pixel(fb,342,400)==0&&book_lock_bookmark_cached());
 memset(fb,0xaa,BYTES);assert(book_lock_bookmark_draw_mode(fb,argv[7],false));
 assert(pixel(fb,342,400)==170&&!book_lock_bookmark_cached());
 memset(fb,0xaa,BYTES);assert(book_lock_bookmark_draw_mode(fb,argv[7],true));
 assert(pixel(fb,342,400)==0&&!book_lock_bookmark_cached());
 memcpy(original,fb,BYTES);budget=0;
 assert(!book_lock_bookmark_draw(fb,argv[2])&&!memcmp(fb,original,BYTES));budget=8u*1024u*1024u;
 assert(!book_lock_bookmark_draw(fb,"file.jpg")&&!memcmp(fb,original,BYTES));
 char invalid[512];snprintf(invalid,sizeof(invalid),"%s/broken.png",argv[1]);
 FILE *bad=fopen(invalid,"wb"),*good=fopen(argv[2],"rb");assert(bad&&good);
 uint8_t header[24];assert(fread(header,1,sizeof(header),good)==sizeof(header));fclose(good);
 assert(fwrite(header,1,sizeof(header),bad)==sizeof(header));fclose(bad);
 assert(!book_lock_bookmark_draw(fb,invalid)&&!memcmp(fb,original,BYTES));
 // 图层缓存：首绘写入，再绘命中且像素完全一致；缓存损坏后回退重解并重写。
 // Layer cache: the first draw stores it, the second hits it with identical pixels; a corrupt cache falls back and is rewritten.
 // 先给样本固定mtime并复制出同尺寸同mtime的别名，验证路径参与缓存键。
 // Pin the sample's mtime and copy an alias with the same size and mtime so the path-keyed check is exercised.
 struct utimbuf fixed={.actime=1600000000,.modtime=1600000000};assert(!utime(argv[2],&fixed));
 char alias[512];snprintf(alias,sizeof(alias),"%s/alias.png",argv[1]);
 FILE *src=fopen(argv[2],"rb"),*dst=fopen(alias,"wb");assert(src&&dst);
 for(int c;(c=fgetc(src))!=EOF;)fputc(c,dst);fclose(src);assert(!fclose(dst));
 assert(!utime(alias,&fixed));
 memset(fb,0xaa,BYTES);
 assert(book_lock_bookmark_draw(fb,argv[2])&&!book_lock_bookmark_cached());
 uint8_t *first=malloc(BYTES);assert(first);memcpy(first,fb,BYTES);
 memset(fb,0xaa,BYTES);
 assert(book_lock_bookmark_draw(fb,argv[2])&&book_lock_bookmark_cached()&&!memcmp(fb,first,BYTES));
 // 别名路径同尺寸同mtime，仍必须重解而只读预览不回写，样本缓存保持有效。
 // The alias shares size and mtime but must still decode; the read-only preview stores nothing, so the sample cache stays valid.
 unsigned attempts=stage_attempts,frees=stage_frees;
 memset(fb,0xaa,BYTES);
 assert(book_lock_bookmark_preview(fb,alias)&&!book_lock_bookmark_cached()&&!memcmp(fb,first,BYTES));
 assert(stage_attempts==attempts&&!stage_ptr);
 // 暂存分配失败不影响合成，不替换旧缓存，不留下临时文件。
 // Stage allocation failure preserves compositing and the old cache, without leaving a temporary file.
 fail_stage_alloc=true;
 memset(fb,0xaa,BYTES);
 assert(book_lock_bookmark_draw(fb,alias)&&!book_lock_bookmark_cached()&&!memcmp(fb,first,BYTES));
 struct stat tmp;assert(stat(LOCK_LAYER_PATH ".tmp",&tmp)!=0&&errno==ENOENT);
 assert(stage_attempts==attempts+1&&stage_frees==frees&&!stage_ptr);
 memset(fb,0xaa,BYTES);
 assert(book_lock_bookmark_draw(fb,argv[2])&&book_lock_bookmark_cached()&&!memcmp(fb,first,BYTES));
 assert(stage_attempts==attempts+1&&stage_frees==frees&&!stage_ptr);
 fail_stage_alloc=false;
 FILE *cache=fopen(LOCK_LAYER_ROOT "/locks/bookmark-layer.bin","r+b");assert(cache);
 assert(fseek(cache,-1,SEEK_END)==0);int ch=fgetc(cache);assert(ch!=EOF&&fseek(cache,-1,SEEK_END)==0);
 assert(fputc(ch^0xff,cache)!=EOF&&fclose(cache)==0);
 memset(fb,0xaa,BYTES);
 assert(book_lock_bookmark_draw(fb,argv[2])&&!book_lock_bookmark_cached()&&!memcmp(fb,first,BYTES));
 memset(fb,0xaa,BYTES);
 assert(book_lock_bookmark_draw(fb,argv[2])&&book_lock_bookmark_cached()&&!memcmp(fb,first,BYTES));
 free(first);
 free(fb);free(original);
 puts("PASS: PNG alpha/premultiplication, corner-connected white/dark/colored flat-background keying, edge-touching white art preservation, opaque black, fit/crop framing and mode-keyed cache, all 16 current-page backgrounds, 400 flood/BFS comparisons, enclosed whites and original alpha preserved, path-keyed layer cache store/hit/corruption/alias, PSRAM-only staging and release on full/tail writes, cache hits and failed allocation/write fallback");
}
'''
def chunk(k,b):return struct.pack('>I',len(b))+k+b+struct.pack('>I',zlib.crc32(k+b))
raw=b''.join(b'\0'+b''.join(bytes((255,255,255,0)) if x<16 and y<16 else bytes((0,0,0,255)) if y<16 else bytes((255,255,255,128)) if x<16 else bytes((255,255,255,255)) for x in range(32)) for y in range(32))
png=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',32,32,8,6,0,0,0))+chunk(b'IDAT',zlib.compress(raw))+chunk(b'IEND',b'')
with tempfile.TemporaryDirectory() as d:
 d=Path(d);(d/'test.c').write_text(u);(d/'fixture.png').write_bytes(png)
 (d/'fixture.jpg').write_bytes(b'\xff\xd8\xff\xd9')
 (d/'dark.jpg').write_bytes(b'\xff\xd8\xff\xd9')
 (d/'coral.jpg').write_bytes(b'\xff\xd8\xff\xd9')
 (d/'wide.jpg').write_bytes(b'\xff\xd8\xff\xd9')
 white_raw=b''.join(b'\0'+b''.join(bytes((0,0,0)) if 3<=x<=28 and 3<=y<=28 and not (9<=x<=22 and 9<=y<=22) else bytes((255,255,255)) for x in range(32)) for y in range(32))
 (d/'white.png').write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',32,32,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(white_raw))+chunk(b'IEND',b''))
 mid_raw=b''.join(b'\0'+b''.join(bytes((160,160,160,0)) if x<16 and y<16 else bytes((160,160,160,128)) if x<16 else bytes((160,160,160,255)) for x in range(32)) for y in range(32))
 (d/'mid.png').write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',32,32,8,6,0,0,0))+chunk(b'IDAT',zlib.compress(mid_raw))+chunk(b'IEND',b''))
 vendor=r/'managed_components/espressif__libpng/libpng'
 if not vendor.exists():vendor=Path('/private/tmp/kiikoread-rc90-lock-build-20261011/managed_components/espressif__libpng/libpng')
 if not vendor.exists():vendor=Path('/private/tmp/kiikoread-rc90-lock-build-20261011/managed_components/espressif__libpng/libpng')
 (d/'pnglibconf.h').write_bytes((vendor/'scripts/pnglibconf.h.prebuilt').read_bytes())
 names='png pngerror pngget pngmem pngpread pngread pngrio pngrtran pngrutil pngset pngtrans pngwrite pngwio pngwtran pngwutil'.split()
 env,compiler=toolchain(d)
 base=[str(d/'cc'),'-std=gnu11','-O2','-Wall','-Wextra','-Werror','-Wno-unused-function','-Wno-misleading-indentation','-fsanitize=address,undefined','-DPNG_ARM_NEON_OPT=0','-DPNG_INTEL_SSE_OPT=0','-DCACHE_ROOT="'+str(d/'cache')+'"','-DLOCK_LAYER_ROOT="'+str(d/'cache')+'"','-I'+str(d),'-I'+str(r/'main/ui'),'-I'+str(vendor),str(d/'test.c')]+[str(vendor/(n+'.c')) for n in names]+['-lz','-lm']
 # 同一套断言跑两遍：通用几何(rotation 0)走 pixel()/epd_draw_pixel，产品几何走直写快速路径。
 # The same assertions run twice: generic geometry (rotation 0) uses pixel()/epd_draw_pixel, product geometry uses the direct fast path.
 for variant,extra in (('generic',[]),('mirror',['-DMIRROR'])):
  exe=str(d/('test_'+variant))
  subprocess.run(base+extra+['-o',exe],check=True)
  args=[exe,str(d),str(d/'fixture.png'),str(d/'white.png'),str(d/'fixture.jpg'),str(d/'dark.jpg'),str(d/'coral.jpg'),str(d/'wide.jpg'),str(d/'mid.png')]
  if os.environ.get('BOOKMARK_SAMPLE') and os.environ.get('BOOKMARK_BACKGROUND'):args += [os.environ['BOOKMARK_BACKGROUND'],os.environ['BOOKMARK_SAMPLE']]
  subprocess.run(args,check=True)
  print(variant,'ok')
