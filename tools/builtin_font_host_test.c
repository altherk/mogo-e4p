/* SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：原始字体是对照；直接运行固件的 UI 轮廓路径与随机读取解码器。
 * English: Use the original face as the oracle and run the product UI outline path and random-access decoder.
 */
#include "ui_font.c"
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>

atomic_uint test_inflates;
extern uint8_t pack_bytes[] asm("_binary_builtin_font_btf_start");
static const uint8_t *raw;
static size_t raw_bytes;

bool ui_hanzi_has(uint32_t cp) { (void)cp;return false; }
bool ui_hanzi_get(uint32_t cp,uint8_t record[UI_HANZI_RECORD]) { (void)cp;(void)record;return false; }
void epd_draw_pixel(int x,int y,uint8_t color,uint8_t *fb) { (void)x;(void)y;(void)color;(void)fb; }

static uint32_t test_le32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}

static void *random_reader(void *arg) {
    builtin_font_consumer_t consumer=*(builtin_font_consumer_t *)arg;
    uint32_t sequence=1037u+(unsigned)consumer;
    uint8_t out[1280];
    for (unsigned i=0;i<1800;++i) {
        sequence=sequence*1664525u+1013904223u;
        uint32_t off=sequence%(uint32_t)raw_bytes;
        size_t len=sizeof(out);
        if (len>raw_bytes-off)len=raw_bytes-off;
        assert(builtin_font_read(consumer,off,out,len));
        assert(!memcmp(raw+off,out,len));
    }
    return NULL;
}

static void check_raster(void) {
    assert(ready());
    stbtt_fontinfo oracle={0};
    assert(stbtt_InitFont(&oracle,raw,0));
    assert(oracle.numGlyphs==1694 && oracle.numGlyphs==s_font.numGlyphs);
    const int sizes[]={12,32,72};
    size_t rendered=0;
    const unsigned before_boxes=atomic_load(&test_inflates);
    for (int gid=0;gid<oracle.numGlyphs;++gid) {
        int a,b,c,d,x,y,u,v;
        outline_box(gid,scale_for(40),&a,&b,&c,&d);
        stbtt_GetGlyphBitmapBox(&oracle,gid,scale_for(40),scale_for(40),&x,&y,&u,&v);
        assert(a==x && b==y && c==u && d==v);
    }
    assert(atomic_load(&test_inflates)==before_boxes);
    for (int gid=0;gid<oracle.numGlyphs;++gid) {
        for (size_t i=0;i<sizeof(sizes)/sizeof(*sizes);++i) {
            const float scale=scale_for(sizes[i]);
            int a,b,c,d,x,y,u,v;
            outline_box(gid,scale,&a,&b,&c,&d);
            stbtt_GetGlyphBitmapBox(&oracle,gid,scale,scale,&x,&y,&u,&v);
            assert(a==x && b==y && c==u && d==v);
            if (u<=x || v<=y)continue;
            size_t area=(size_t)(u-x)*(v-y);
            assert(area<=96*96);
            uint8_t expected[96*96], actual[96*96];
            memset(expected,0x3d,area);memset(actual,0x3d,area);
            stb_glyph_result_t result=stb_glyph_make_bitmap(&oracle,gid,scale,x,y,u-x,v-y,expected);
            assert(outline_bitmap(gid,scale,x,y,u-x,v-y,actual)==result);
            assert(!memcmp(expected,actual,area));
            ++rendered;
        }
    }
    assert(rendered>4950);
    printf("PASS: all %d glyph boxes and visible UI outline pixels at 12/32/72 px, no box inflates\n", oracle.numGlyphs);
}

static void check_invalid_block(void) {
    const uint32_t glyf=test_le32(pack_bytes+8), blocks=test_le32(pack_bytes+16);
    const size_t payload=24+(blocks+1)*8+raw_bytes-test_le32(pack_bytes+12)+8*test_le32(pack_bytes+20);
    uint8_t byte;
    assert(builtin_font_read(BUILTIN_FONT_UI,glyf+test_le32(pack_bytes+32),&byte,1));
    const uint8_t saved=pack_bytes[payload];
    pack_bytes[payload]=0;
    assert(!builtin_font_read(BUILTIN_FONT_UI,glyf,&byte,1));
    assert(builtin_font_read(BUILTIN_FONT_UI,glyf+test_le32(pack_bytes+32),&byte,1));
    pack_bytes[payload]=saved;
    assert(builtin_font_read(BUILTIN_FONT_UI,glyf,&byte,1) && byte==raw[glyf]);
    assert(!builtin_font_read(BUILTIN_FONT_UI,(uint32_t)raw_bytes,&byte,1));
    assert(!builtin_font_read(BUILTIN_FONT_UI,UINT32_MAX,&byte,1));
    assert(!builtin_font_read(BUILTIN_FONT_UI,0,&byte,SIZE_MAX));
    assert(!builtin_font_read(BUILTIN_FONT_UI,0,NULL,1));
    assert(builtin_font_read(BUILTIN_FONT_UI,(uint32_t)raw_bytes,NULL,0));
    assert(!builtin_font_box(s_font.numGlyphs) && !builtin_font_box(-1));
    assert(raw_bytes==builtin_font_size());
}

int main(int argc,char **argv) {
    assert(argc==2);
    FILE *file=fopen(argv[1],"rb");
    assert(file && !fseek(file,0,SEEK_END));
    raw_bytes=(size_t)ftell(file); rewind(file);
    uint8_t *copy=malloc(raw_bytes), *restored=malloc(raw_bytes);
    assert(copy && restored && fread(copy,1,raw_bytes,file)==raw_bytes && !fclose(file));
    raw=copy;
    assert(builtin_font_read(BUILTIN_FONT_UI,0,restored,raw_bytes) && !memcmp(raw,restored,raw_bytes));
    free(restored);
    check_raster();
    check_invalid_block();
    builtin_font_consumer_t sides[]={BUILTIN_FONT_UI,BUILTIN_FONT_READER};
    pthread_t ui,reader;
    assert(!pthread_create(&ui,NULL,random_reader,sides));
    assert(!pthread_create(&reader,NULL,random_reader,sides+1));
    assert(!pthread_join(ui,NULL) && !pthread_join(reader,NULL));
    free(copy);
    puts("PASS: byte-exact SFNT, parallel UI/reader cache isolation, invalid ranges and corrupt chunk recovery");
    return 0;
}
