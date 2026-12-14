"""实际快捷层/点击缓存/汉字缩放的像素与内存检查。
Actual quick-layer, pressed-tile and Han scaling pixel/memory checks.
SPDX-License-Identifier: Apache-2.0
"""
from pathlib import Path
import re, subprocess, tempfile
root = Path(__file__).resolve().parents[1]

def body(path):
    return re.sub(r'^#include[^\n]*\n', '', (root/path).read_text(), flags=re.M)

def function(path, name):
    text=(root/path).read_text()
    start=re.search(r'^(?:static )?[^\n]+\b'+name+r'\([^;{}]*\)\s*\{',text,re.M)
    assert start, name
    at=start.end(); depth=1
    while depth:
        depth += (text[at]=='{')-(text[at]=='}'); at+=1
    return text[start.start():at]+'\n'

code=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "ui/ui_nav_layout.h"
#include "ui/ui_image_dither.h"
#include "assets/ui_icons.h"
#include "font/ui_hanzi_scale.h"
#define UI_LOCK_WIDTH 684
#define UI_LOCK_HEIGHT 1216
#define UI_TOUCH_SLOP_PX 24
#define UI_GRAY_WHITE 255
#define UI_GRAY_BLACK 0
#define UI_GRAY_LIGHT 0x90
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
typedef struct {int x,y,width,height;} EpdRect;
typedef enum {UI_CLICK_BACK,UI_CLICK_BACK_SMALL} ui_click_kind_t;
enum {EPD_ROT_LANDSCAPE,EPD_ROT_PORTRAIT,EPD_ROT_INVERTED_LANDSCAPE,EPD_ROT_INVERTED_PORTRAIT};
static int rotation;
#define W 1216
#define H 684
#define BYTES (W*H/2)
static uint8_t frame[BYTES],saved[BYTES],again[BYTES],fresh[BYTES];
static int live,allocs,max_bytes;
static bool oom,fast;
static int epd_width(void){return W;}
static int epd_height(void){return H;}
static int epd_get_rotation(void){return rotation;}
static int epd_rotated_display_width(void){return rotation&1?H:W;}
static int epd_rotated_display_height(void){return rotation&1?W:H;}
static uint8_t epd_get_pixel(int x,int y,int w,int h,const uint8_t *fb){assert(w==W&&h==H&&x>=0&&x<w&&y>=0&&y<h);unsigned value=fb[(size_t)y*w/2+x/2];return (uint8_t)((x&1?value>>4:value&15)<<4);}
static void epd_draw_pixel(int x,int y,uint8_t gray,uint8_t *fb){
 if(x<0||y<0||x>=epd_rotated_display_width()||y>=epd_rotated_display_height())return;
 int px=x,py=y;
 switch(rotation){case 1:px=W-y-1;py=x;break;case 2:px=W-x-1;py=H-y-1;break;case 3:px=y;py=H-x-1;break;}
 size_t i=(size_t)py*W/2+px/2;unsigned shift=(px&1)*4;
 fb[i]=(uint8_t)((fb[i]&~(15u<<shift))|((gray>>4)<<shift));
}
static void epd_fill_rect(EpdRect r,uint8_t gray,uint8_t *fb){for(int y=0;y<r.height;++y)for(int x=0;x<r.width;++x)epd_draw_pixel(r.x+x,r.y+y,gray,fb);}
static void epd_draw_circle(int cx,int cy,int r,uint8_t gray,uint8_t *fb){for(int y=-r;y<=r;++y)for(int x=-r;x<=r;++x)if(x*x+y*y<=r*r&&x*x+y*y>(r-1)*(r-1))epd_draw_pixel(cx+x,cy+y,gray,fb);}
static void epd_fill_circle(int cx,int cy,int r,uint8_t gray,uint8_t *fb){for(int y=-r;y<=r;++y)for(int x=-r;x<=r;++x)if(x*x+y*y<=r*r)epd_draw_pixel(cx+x,cy+y,gray,fb);}
static void ui_nav_status(uint8_t *fb){epd_fill_rect((EpdRect){36,29,52,16},0,fb);}
enum {EPD_DRAW_ALIGN_LEFT=0x2,EPD_DRAW_ALIGN_RIGHT=0x4,EPD_DRAW_ALIGN_CENTER=0x8};
static bool app_settings_main_fast_refresh(void){return fast;}
static void *heap_caps_malloc(size_t n,unsigned caps){assert(caps==3&&n<=4096);++allocs;if((int)n>max_bytes)max_bytes=(int)n;if(oom)return NULL;++live;return malloc(n);}
static void heap_caps_free(void *p){if(p){--live;free(p);}assert(live>=0);}
'''
code+='static void ui_fill_rect_fast(EpdRect r,uint8_t gray,uint8_t *fb){epd_fill_rect(r,gray,fb);}\n'
header=(root/'main/ui/ui_quick_menu.h').read_text()
code+='#include "app/app_quick_items.h"\n'
code+='\n'.join(re.findall(r'^#define UI_QUICK[^\n]*',header,re.M))+'\n'
code+=re.search(r'typedef enum \{\s*UI_QUICK_CTL_NONE.*?\} ui_quick_control_t;',header,re.S).group(0)+'\n'
code+=re.search(r'typedef struct \{.*?\} ui_quick_menu_t;',header,re.S).group(0)+'\n'
code+='typedef struct { int row, column, columns, left, width, hit_radius; } ui_quick_button_layout_t;\n'
for name in ('ui_quick_menu_item_available', 'ui_quick_menu_layout', 'ui_quick_menu_item', 'ui_quick_menu_button_count', 'ui_quick_menu_find_button', 'ui_quick_menu_base_button_count', 'ui_quick_menu_lock_button',
             'ui_quick_menu_cellular_button', 'ui_quick_menu_rotation_button',
             'ui_quick_menu_haptics_button', 'ui_quick_menu_memory_button', 'ui_quick_menu_screenshot_button', 'ui_quick_menu_landscape', 'ui_quick_menu_button_layout', 'ui_quick_menu_button_x',
             'ui_quick_menu_row_offset', 'ui_quick_menu_button_y', 'ui_quick_menu_height',
             'ui_quick_menu_frontlight_track', 'ui_quick_menu_frontlight_hit'):
    code+=function('main/ui/ui_quick_menu.h',name)
code+='static void epd_draw_vline(int x,int y,int n,uint8_t c,uint8_t *fb){for(int i=0;i<n;++i)epd_draw_pixel(x,y+i,c,fb);}'
code+=function('components/epdiy/src/epdiy.c','epd_fill_circle_helper')
code+=function('main/ui/ui_kit.h','ui_control_gray')
for name in ('ui_read_pixel','ui_image_bw_rect','icon_row_decode', 'icon_nibble','ui_draw_icon','ui_inset_rect',
             'clamp_radius','draw_arc','ui_draw_round_rect_raw','ui_draw_round_rect',
             'ui_fill_round_rect_raw','ui_fill_round_rect'):
    code+=function('main/ui/ui_kit.c',name)
code+='static void ui_text_fixed_vc(uint8_t *fb,int x,int y,int px,const char *s,int align,bool bold){(void)fb;(void)x;(void)y;(void)px;(void)s;(void)align;(void)bold;}\n'
code+=body('main/ui/ui_quick_menu.c')+body('main/ui/ui_click_feedback.c')
code+=r'''
static uint8_t pixel(uint8_t *fb,int x,int y){return ui_read_pixel(fb,x,y)*17u;}
static EpdRect icon_regions[APP_QUICK_MAX_VISIBLE + 2];
static int icon_region_count;
// 每帧预先读取同一份真实几何，逐像素仍检查完整遮罩，不在每个像素重复遍历配置。
// Read the real geometry once per frame; retain every mask assertion without rewalking configuration for every pixel.
static void cache_icon_regions(const ui_quick_menu_t *menu){
 icon_region_count=0;
 for(int i=0;i<ui_quick_menu_button_count(menu);++i){
  int radius=i==ui_quick_menu_rotation_button(menu)?30:22;
  icon_regions[icon_region_count++]=(EpdRect){center_x(menu,i)-radius,ui_quick_menu_button_y(menu,i)-radius,2*radius+1,2*radius+1};
 }
 for(int control=UI_QUICK_CTL_BRIGHTNESS;control<=UI_QUICK_CTL_CCT;++control){
  EpdRect track=ui_quick_menu_frontlight_track(menu,(ui_quick_control_t)control);
  icon_regions[icon_region_count++]=(EpdRect){track.x+48-UI_QUICK_FL_ICON_SIZE/2,track.y+track.height/2-UI_QUICK_FL_ICON_SIZE/2,UI_QUICK_FL_ICON_SIZE+1,UI_QUICK_FL_ICON_SIZE+1};
 }
}
static bool icon_edge(int x,int y){
 for(int i=0;i<icon_region_count;++i){
  EpdRect r=icon_regions[i];
  if(x>=r.x&&x<r.x+r.width&&y>=r.y&&y<r.y+r.height)return true;
 }
 return false;
}
static void patterned(void){for(size_t i=0;i<BYTES;++i)frame[i]=(uint8_t)(i*13u+7u);memcpy(saved,frame,BYTES);}
int main(void){
 for(rotation=0;rotation<4;++rotation){
  for(int policy=0;policy<3;++policy){
   // 三种层状态：无前光、开灯展开卡片、有前光但熄灯收起。
   // Three layer states: no frontlight, card expanded while on, collapsed while off.
   for(int fl=0;fl<3;++fl)for(int haptics=0;haptics<3;++haptics)for(int cellular=0;cellular<2;++cellular){
    ui_quick_menu_t menu={.rotation_available=policy>0,.rotation_enabled=policy==2,
     .haptics_available=haptics>0,.haptics_enabled=haptics==2,.cellular_available=cellular!=0};menu.frontlight=fl!=0;menu.fl_on=fl==1;menu.fl_bri=60;menu.fl_cct=30;
    const int layer_height=ui_quick_menu_height(&menu);
    cache_icon_regions(&menu);
    assert(layer_height<=epd_rotated_display_height());
    if(ui_quick_menu_landscape())assert(layer_height==404);
    patterned();int before=allocs;ui_quick_menu_draw(frame,&menu,true,false);
    assert(allocs==before&&!live);int grays=0;
    for(int y=0;y<epd_rotated_display_height();++y)for(int x=0;x<epd_rotated_display_width();++x){
     bool mask=y<layer_height&&layer_pixel(x,y,epd_rotated_display_width(),layer_height);
     uint8_t p=pixel(frame,x,y);
     if(!mask)assert(p==pixel(saved,x,y));
     else {if(!icon_edge(x,y))assert(p==0||p==153||p==255);grays+=p==153;}
    }
    assert(grays>1000);
    assert(ui_quick_menu_rect(&menu).height==layer_height);
    memcpy(again,frame,BYTES);memset(frame,0x33,BYTES);ui_quick_menu_draw(frame,&menu,true,false);
    for(int y=0;y<layer_height;++y)for(int x=0;x<epd_rotated_display_width();++x)
     if(layer_pixel(x,y,epd_rotated_display_width(),layer_height))assert(pixel(frame,x,y)==pixel(again,x,y));
    for(int key=0;key<ui_quick_menu_button_count(&menu);++key){
     memcpy(again,frame,BYTES);EpdRect dirty;
     assert(ui_quick_menu_draw_button(frame,&menu,key,false,true,&dirty));
     assert(dirty.x>=0&&dirty.x+dirty.width<=epd_rotated_display_width());
     assert(dirty.y>=0&&dirty.y+dirty.height<=layer_height);
     if(key>=4){
      assert(dirty.y>UI_QUICK_CIRCLE_Y+UI_QUICK_RADIUS);
      EpdRect track=ui_quick_menu_frontlight_track(&menu,UI_QUICK_CTL_BRIGHTNESS);
      if(ui_quick_menu_landscape())assert(dirty.x+dirty.width<track.x);
      else assert(dirty.y+dirty.height<UI_QUICK_FL_BRI_HIT_Y0+ui_quick_menu_row_offset(&menu));
     }
     for(int other=0;other<key;++other){EpdRect r=key_rect(&menu,other);
      assert(dirty.x+dirty.width<r.x||r.x+r.width<dirty.x||dirty.y+dirty.height<r.y||r.y+r.height<dirty.y);
     }
     if(fl==1)for(int ctl=UI_QUICK_CTL_BRIGHTNESS;ctl<=UI_QUICK_CTL_CCT;++ctl){
      EpdRect r=ui_quick_menu_frontlight_hit(&menu,(ui_quick_control_t)ctl);
      assert(dirty.x+dirty.width<r.x||r.x+r.width<dirty.x||dirty.y+dirty.height<r.y||r.y+r.height<dirty.y);
     }
     for(int y=0;y<layer_height;++y)for(int x=0;x<epd_rotated_display_width();++x)
      if(x<dirty.x||x>=dirty.x+dirty.width||y<dirty.y||y>=dirty.y+dirty.height)assert(pixel(frame,x,y)==pixel(again,x,y));
     ui_quick_menu_draw(frame,&menu,true,false);
    }
   }
  }
  // 每个图标在任意位置的实际像素都与单独显示时一致，避免排序后仍按旧槽位绘图。
  // Every icon's actual pixels match its standalone reference in every slot, catching stale positional drawing.
  for(unsigned item=0;item<APP_QUICK_ITEM_COUNT;++item){
   ui_quick_menu_t custom={.frontlight=true,.fl_on=true,.haptics_available=true,.cellular_available=true};
   custom.layout.count=1;custom.layout.order[0]=item;unsigned next=1;
   for(unsigned other=0;other<APP_QUICK_ITEM_COUNT;++other)if(other!=item)custom.layout.order[next++]=other;
   memset(frame,255,BYTES);EpdRect dirty;
   assert(ui_quick_menu_draw_button(frame,&custom,0,false,false,&dirty));
   int cx=center_x(&custom,0),cy=ui_quick_menu_button_y(&custom,0);
   uint8_t reference[109*109];
   for(int y=-54;y<=54;++y)for(int x=-54;x<=54;++x)reference[(y+54)*109+x+54]=pixel(frame,cx+x,cy+y);
   for(unsigned slot=0;slot<8;++slot){
    unsigned hidden0=(item+1)%APP_QUICK_ITEM_COUNT;
    unsigned hidden1=(item+2)%APP_QUICK_ITEM_COUNT;
    custom.layout.count=8;next=0;unsigned selected=0;
    for(unsigned other=0;other<APP_QUICK_ITEM_COUNT;++other)
     if(other!=hidden0&&other!=hidden1){if(other==item)selected=next;custom.layout.order[next++]=other;}
    custom.layout.order[8]=hidden0;custom.layout.order[9]=hidden1;
    custom.layout.order[selected]=custom.layout.order[slot];custom.layout.order[slot]=item;
    memset(frame,255,BYTES);assert(ui_quick_menu_draw_button(frame,&custom,slot,false,false,&dirty));
    cx=center_x(&custom,slot);cy=ui_quick_menu_button_y(&custom,slot);
    for(int y=-54;y<=54;++y)for(int x=-54;x<=54;++x)assert(reference[(y+54)*109+x+54]==pixel(frame,cx+x,cy+y));
   }
  }
  // 图标固定，双向拖动仅改变黑白像素；松手重绘无变化且不越出脏区。
  // Fixed icons leave only binary changes during bidirectional drags; release is idempotent and stays within dirty bounds.
  for(int reader=0;reader<2;++reader){
  ui_quick_menu_t slider={.frontlight=true,.fl_on=true,.rotation_available=reader!=0};
  memset(frame,255,BYTES);ui_quick_menu_draw(frame,&slider,false,false);
  const uint8_t values[]={1,25,80,100,70,20,0};
  for(int c=UI_QUICK_CTL_BRIGHTNESS;c<=UI_QUICK_CTL_CCT;++c)for(unsigned i=0;i<sizeof(values);++i){
   memcpy(again,frame,BYTES);if(c==UI_QUICK_CTL_BRIGHTNESS)slider.fl_bri=values[i];else slider.fl_cct=values[i];
   EpdRect dirty;assert(ui_quick_menu_draw_control(frame,&slider,c,&dirty));
   for(int y=0;y<epd_rotated_display_height();++y)for(int x=0;x<epd_rotated_display_width();++x){
    uint8_t a=pixel(again,x,y),b=pixel(frame,x,y);if(a==b)continue;
    assert(x>=dirty.x&&x<dirty.x+dirty.width&&y>=dirty.y&&y<dirty.y+dirty.height);
    assert((a==0&&b==255)||(a==255&&b==0));
   }
   memset(fresh,255,BYTES);ui_quick_menu_draw(fresh,&slider,false,false);
   assert(!memcmp(frame,fresh,BYTES));
   memcpy(again,frame,BYTES);assert(ui_quick_menu_draw_control(frame,&slider,c,&dirty));assert(!memcmp(frame,again,BYTES));
  }
  }
  for(fast=false;;fast=true){
   patterned();ui_click_feedback_begin(frame);
   ui_click_feedback_register(again,(EpdRect){26,82,64,64},UI_CLICK_BACK,UI_ICON_CHEVRON_LEFT);
   EpdRect r;assert(!ui_click_feedback_press(frame,58,114,&r));
   ui_click_feedback_register(frame,(EpdRect){26,82,64,64},UI_CLICK_BACK,UI_ICON_CHEVRON_LEFT);
   assert(ui_click_feedback_press(frame,58,114,&r)&&live==1&&max_bytes==4096);
   assert(memcmp(frame,saved,BYTES));assert(!ui_click_feedback_press(frame,58,114,&r));
   for(int y=0;y<epd_rotated_display_height();++y)for(int x=0;x<epd_rotated_display_width();++x)
    if(x<26||x>=90||y<82||y>=146)assert(pixel(frame,x,y)==pixel(saved,x,y));
   assert(!ui_click_feedback_cancel_at(58,114)&&ui_click_feedback_cancel_at(100,114));
   assert(ui_click_feedback_release(frame,&r)&&!live&&!memcmp(frame,saved,BYTES));
   assert(!ui_click_feedback_release(frame,&r));
   oom=true;assert(!ui_click_feedback_press(frame,58,114,&r)&&!live&&!memcmp(frame,saved,BYTES));oom=false;
   ui_click_feedback_reset();assert(!ui_click_feedback_press(frame,58,114,&r));
   patterned();ui_click_feedback_begin(frame);
   ui_click_feedback_register(frame,(EpdRect){36,84,44,44},UI_CLICK_BACK_SMALL,UI_ICON_CHEVRON_LEFT);
   assert(ui_click_feedback_press(frame,58,106,&r));
   assert(r.x>=36&&r.y>=84&&r.x+r.width<=80&&r.y+r.height<=128);
   for(int yy=0;yy<epd_rotated_display_height();++yy)for(int xx=0;xx<epd_rotated_display_width();++xx)
    if(xx<36||xx>=80||yy<84||yy>=128)assert(pixel(frame,xx,yy)==pixel(saved,xx,yy));
   assert(ui_click_feedback_release(frame,&r)&&!live&&!memcmp(frame,saved,BYTES));
   if(fast)break;
  }
  fprintf(stderr,"quick pixels: rotation %d/4 verified\n",rotation+1);
 }
 // 原尺寸保持精确位图；缩放产生中间覆盖率且不改变空白与满墨端点。
 // Native sizes remain exact; scaling produces intermediate coverage with preserved blank/full endpoints.
 uint8_t han[UI_HANZI_RECORD]={0};han[2]=han[3]=24;int intermediate=0;
 for(int y=0;y<24;++y)for(int x=0;x<24;++x)if(x==y){unsigned b=(unsigned)y*24+x;han[5+b/8]|=1u<<(b&7);}
 for(int y=0;y<24;++y)for(int x=0;x<24;++x)assert(ui_hanzi_coverage(han,24,24,x,y)==(x==y?255:0));
 for(int y=0;y<39;++y)for(int x=0;x<39;++x){unsigned v=ui_hanzi_coverage(han,39,39,x,y);intermediate+=v>0&&v<255;}
 assert(intermediate>100);
 memset(han+5,0,sizeof(han)-5);for(int y=0;y<72;++y)for(int x=0;x<72;++x)assert(!ui_hanzi_coverage(han,72,72,x,y));
 memset(han+5,255,sizeof(han)-5);assert(ui_hanzi_coverage(han,39,39,19,19)==255);
 puts("PASS: actual quick layer uses no allocations, fixed palette and underlay-independent masks in all three modes across four rotations; click cache <=4096 bytes restores exact pixels, ignores prefetch and tolerates OOM; Han scaling retains native bits and smooths enlarged edges");
 return 0;
}
'''
with tempfile.TemporaryDirectory() as tmp:
    src=Path(tmp)/'test.c';src.write_text(code)
    exe=Path(tmp)/'test'
    subprocess.run(['cc','-O1','-std=c11','-Wall','-Wextra','-Werror','-g','-fsanitize=address,undefined',
                    '-I'+str(root/'main'), "-I" + str(root / "main/display"), "-I" + str(root / "main/settings"),str(src),str(root/'main/ui/ui_image_dither.c'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
