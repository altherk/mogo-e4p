/*
 * 中文：在连续内存不足时，将普通 TTF 流转为独立的内存块。只在完整校验后交给字体槽。
 * English: Pack plain TTF streams into independent RAM blocks under fragmentation. Publish only after verification.
 */
#include "ttf_font.h"
#include "ttf_font_source.h"
#include "esp_heap_caps.h"
#include <string.h>
#include <zlib.h>

#define CHUNK_BYTES 4096u
#define CHUNK_CAPS (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)

struct ttf_font_chunks {
    ttf_chunk_image_t image;
    size_t reserve, used, received, budget;
    bool packing;
    uint32_t fast_end;
    uint32_t cached;
    uint16_t lengths[2048];
    uint8_t raw[CHUNK_BYTES], encoded[CHUNK_BYTES];
    z_stream codec;
    // 编码和读取复用一份有界工作区，绘字解压不临时申请内存。
    // Share fixed scratch between encoding and reads. Decompression allocates no heap during paint.
    union {
        _Alignas(max_align_t) uint8_t scratch[40u*1024u];
        uint16_t recent[2048];
    };
};

static voidpf chunk_alloc(voidpf ctx, uInt count, uInt size) {
    ttf_font_chunks_t *c=ctx;
    size_t a=_Alignof(max_align_t), pos=(c->used+a-1)/a*a;
    if (!size || pos>sizeof(c->scratch) || count>(sizeof(c->scratch)-pos)/size) return Z_NULL;
    c->used=pos+(size_t)count*size;
    return memset(c->scratch+pos,0,(size_t)count*size);
}
static void chunk_free(voidpf ctx, voidpf ptr) { (void)ctx; (void)ptr; }

// 中等压力下每个位置只查一次最近匹配。每 8 项一个标记字节；引用为块内 12 位偏移与 4 位长度差。
// Probe one recent match per position. Eight tokens share a flag byte; references hold a 12-bit offset and 4-bit length delta.
static size_t pack_fast(const uint8_t *raw,size_t n,uint8_t *dst, uint16_t *table){
    memset(table,0,2048*sizeof(*table));
    size_t i=0,k=0;
    while(i<n){
        if(k+1>=n)return n;
        size_t head=k++;uint8_t flags=0;
        for(unsigned bit=1;bit<=128 && i<n;bit<<=1){
            if(k+2>=n)return n;
            if(i+3<=n){
                uint32_t key=((uint32_t)raw[i]<<16)|(raw[i+1]<<8)|raw[i+2];
                unsigned index=(key*2654435761u)>>21;
                size_t prev=table[index];table[index]=(uint16_t)i;
                if(i>prev && raw[prev]==raw[i] && raw[prev+1]==raw[i+1] && raw[prev+2]==raw[i+2]){
                    unsigned len=3;
                    while(len<18 && i+len<n && raw[prev+len]==raw[i+len])++len;
                    flags|=bit;dst[k++]=(uint8_t)prev;dst[k++]=(uint8_t)((prev>>8)|((len-3)<<4));
                    i+=len;continue;
                }
            }
            dst[k++]=raw[i++];
        }
        dst[head]=flags;
    }
    return k;
}

static bool unpack_fast(const uint8_t *src,size_t bytes,uint8_t *dst,size_t n){
    size_t i=0,k=0;
    while(i<bytes && k<n){
        uint8_t flags=src[i++];
        for(unsigned bit=1;bit<=128 && k<n;bit<<=1){
            if(i>=bytes)return false;
            if(!(flags&bit)){dst[k++]=src[i++];continue;}
            if(bytes-i<2)return false;
            size_t prev=src[i]|((src[i+1]&15u)<<8),len=3u+(src[i+1]>>4);
            i+=2;
            if(prev>=k || len>n-k)return false;
            while(len--)dst[k++]=dst[prev++];
        }
    }
    return i==bytes && k==n;
}

static bool chunk_read(ttf_chunk_image_t *image, uint32_t offset, void *dst, size_t bytes) {
    ttf_font_chunks_t *c=(ttf_font_chunks_t *)image;
    if (offset>image->bytes || bytes>image->bytes-offset) return false;
    uint8_t *out=dst;
    while (bytes) {
        uint32_t i=offset/CHUNK_BYTES, at=offset%CHUNK_BYTES;
        if (i>=image->count) return false;
        size_t n=image->bytes-i*CHUNK_BYTES;
        if (n>CHUNK_BYTES) n=CHUNK_BYTES;
        const uint8_t *block=image->blocks[i];
        if (c->lengths[i]<n) {
            if (c->cached!=i) {
                c->cached=UINT32_MAX;
                if (i<c->fast_end) {
                    if (!unpack_fast(block,c->lengths[i],c->raw,n)) return false;
                } else {
                    z_stream *z=&c->codec;
                    if (inflateReset(z)!=Z_OK) return false;
                    z->next_in=image->blocks[i]; z->avail_in=c->lengths[i];
                    z->next_out=c->raw; z->avail_out=sizeof(c->raw);
                    if (inflate(z,Z_FINISH)!=Z_STREAM_END || z->total_out!=n || z->avail_in) return false;
                }
                c->cached=i;
            }
            block=c->raw;
        }
        size_t take=n-at<bytes?n-at:bytes;
        memcpy(out,block+at,take);
        out+=take;offset+=(uint32_t)take;bytes-=take;
    }
    return true;
}

ttf_font_chunks_t *ttf_font_chunks_begin(size_t bytes, size_t reserve) {
    if (bytes<CHUNK_BYTES || bytes>2048u*CHUNK_BYTES) return NULL;
    size_t available=heap_caps_get_free_size(CHUNK_CAPS);
    if (available<reserve || available-reserve<sizeof(ttf_font_chunks_t)) return NULL;
    ttf_font_chunks_t *c=heap_caps_calloc(1,sizeof(*c),CHUNK_CAPS);
    if (!c) return NULL;
    c->image.bytes=(uint32_t)bytes; c->image.read_range=chunk_read;
    c->reserve=reserve; c->cached=UINT32_MAX;
    c->budget=available-reserve-sizeof(*c);
    return c;
}

// 连续空间不足不等于总量不足。只压缩到余下原块可放入为止，避免整本字体二次编码。
// Fragmentation alone needs no encoding. Stop packing once the remaining raw blocks fit.
static bool save_chunk(ttf_font_chunks_t *c, const uint8_t *raw, size_t n) {
    uint32_t i=c->image.count;
    if (!i && memcmp(raw,"\0\1\0\0",4)) return false;
    size_t remaining=c->image.bytes-i*CHUNK_BYTES;
    size_t blocks=(remaining+CHUNK_BYTES-1)/CHUNK_BYTES;
    // 计入每次分配的对齐与管理开销，分批核对 ZIP 工作区及其他任务占用。
    // Allow for per-allocation overhead. Recheck ZIP scratch and other consumers in batches.
    if (!(i%32)) {
        size_t free_bytes=heap_caps_get_free_size(CHUNK_CAPS);
        if (free_bytes<c->reserve) return false;
        if (free_bytes-c->reserve<c->budget) c->budget=free_bytes-c->reserve;
    }
    size_t bytes=n;
    // 剩余预算低于原长的 55% 时改用更紧凑的 DEFLATE；工作区复用后不再返回快速编码。
    // Switch to denser DEFLATE below 55% of the remaining size. Its workspace replaces the fast hash table.
    bool needs_pack=remaining+32u*blocks>c->budget;
    if (needs_pack && !c->packing && c->budget>=remaining*11u/20u+32u*blocks) {
        c->fast_end=i+1;
        bytes=pack_fast(raw,n,c->encoded,c->recent);
        if (bytes<n) raw=c->encoded;
    } else if (needs_pack) {
        if (!c->packing) {
            c->codec=(z_stream){.opaque=c,.zalloc=chunk_alloc,.zfree=chunk_free};
            if (deflateInit2(&c->codec,Z_BEST_SPEED,Z_DEFLATED,-12,4,Z_DEFAULT_STRATEGY)!=Z_OK) return false;
            c->packing=true;
        } else if (deflateReset(&c->codec)!=Z_OK) return false;
        z_stream *z=&c->codec;
        z->next_in=(Bytef *)raw;z->avail_in=(uInt)n;
        z->next_out=c->encoded;z->avail_out=(uInt)n;
        int rc=deflate(z,Z_FINISH);
        if (rc!=Z_STREAM_END && rc!=Z_OK) return false;
        if (rc==Z_STREAM_END && z->total_out<n) {bytes=z->total_out;raw=c->encoded;}
    }
    if (bytes+32u>c->budget) return false;
    c->budget-=bytes+32u;
    uint8_t *block=heap_caps_malloc(bytes,CHUNK_CAPS);
    if (!block) return false;
    memcpy(block,raw,bytes);
    c->lengths[i]=(uint16_t)bytes;
    c->image.blocks[c->image.count++]=block;
    return true;
}

bool ttf_font_chunks_push(ttf_font_chunks_t *c, const uint8_t *data, size_t bytes) {
    if (!c || !data || bytes>c->image.bytes-c->received) return false;
    while (bytes) {
        size_t at=c->received%CHUNK_BYTES, take=CHUNK_BYTES-at;
        if (take>bytes) take=bytes;
        bool complete=at+take==CHUNK_BYTES || c->received+take==c->image.bytes;
        if (at || !complete) memcpy(c->raw+at,data,take);
        if (complete && !save_chunk(c,at?c->raw:data,at+take)) return false;
        c->received+=take;data+=take;bytes-=take;
    }
    return true;
}

int ttf_font_chunks_finish(ttf_font_chunks_t *c, const char *label) {
    if (!c) return -1;
    if (c->packing) deflateEnd(&c->codec);
    c->used=0;
    c->codec=(z_stream){.opaque=c,.zalloc=chunk_alloc,.zfree=chunk_free};
    if (!label || c->received!=c->image.bytes || c->image.count!=(c->image.bytes+CHUNK_BYTES-1)/CHUNK_BYTES ||
        heap_caps_get_free_size(CHUNK_CAPS)<c->reserve || (c->packing && inflateInit2(&c->codec,-12)!=Z_OK)) {
        ttf_chunk_image_free(&c->image);return -1;
    }
    return ttf_font_open_chunks(&c->image,label);
}
