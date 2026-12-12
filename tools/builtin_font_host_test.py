#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 chopper1026
# SPDX-License-Identifier: GPL-3.0-only
"""比较固件压缩字库与原始 TTF 的字节、字框和界面像素。
Compare original TTF bytes, boxes and UI pixels against the product outline pack.
"""
import struct
import subprocess
import tempfile
from pathlib import Path
from pack_builtin_font import pack

ROOT = Path(__file__).resolve().parents[1]

# ROM 解码符号在主机上换成 zlib；仍验证消耗长度、输出边界和校验和。
# Substitute zlib for the ROM symbol, retaining consumed-length, output-bound and checksum checks.
HOST_MINIZ = '''#pragma once
#include <stdatomic.h>
#include <stddef.h>
#include <zlib.h>
typedef struct {int state;} tinfl_decompressor;
typedef int tinfl_status;
#define TINFL_STATUS_DONE 0
#define TINFL_FLAG_PARSE_ZLIB_HEADER 1
#define TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF 4
#define tinfl_init(s) ((s)->state=0)
extern atomic_uint test_inflates;
static inline tinfl_status tinfl_decompress(tinfl_decompressor *s,const unsigned char *in,size_t *n,
    unsigned char *base,unsigned char *out,size_t *m,int flags) {
    (void)s;(void)base;(void)flags;
    atomic_fetch_add(&test_inflates,1);
    z_stream z={.next_in=(Bytef *)in,.avail_in=(uInt)*n,.next_out=out,.avail_out=(uInt)*m};
    if(inflateInit(&z)!=Z_OK)return -1;
    int result=inflate(&z,Z_FINISH);*n=z.total_in;*m=z.total_out;
    inflateEnd(&z);
    return result==Z_STREAM_END ? TINFL_STATUS_DONE : -1;
}
'''


def asset(symbol: str, payload: bytes, mutable: bool = False) -> str:
    # 数据符号贴近 ESP-IDF 的嵌入 API，测试仍可注入坏块。/ Match IDF embedded symbols but allow fault injection in the fixture.
    return f'{"" if mutable else "const "}uint8_t {symbol}[] asm("{symbol}_start")={{' + ','.join(map(str, payload)) + '};\n' + \
           f'asm(".globl {symbol}_end\\n.set {symbol}_end, {symbol}_start + {len(payload)}");\n'


def check_generator(raw: bytes, packed: bytes) -> None:
    assert len(raw) - len(packed) >= 104_000
    assert pack(raw) == packed
    tables = {tag: (off, length) for tag, _, off, length in struct.iter_unpack(
        '>4sIII', raw[12:12 + 16 * struct.unpack_from('>H', raw, 4)[0]])}
    compound = bytearray(raw)
    compound[tables[b'glyf'][0]:tables[b'glyf'][0]+2] = b'\xff\xff'
    bad_offset = bytearray(raw)
    struct.pack_into('>I', bad_offset, tables[b'loca'][0]+4, len(raw))
    too_big = bytearray(raw)
    start = tables[b'loca'][0]
    for off in range(start + 4, start + tables[b'loca'][1], 4):
        if struct.unpack_from('>I', too_big, off)[0] >= 1153:
            break
        struct.pack_into('>I', too_big, off, 1153)
    for candidate, expected in ((compound, 'compound glyph'), (bad_offset, 'invalid glyph offsets'),
                                (too_big, 'outline exceeds'), (raw[:100], 'invalid table directory')):
        try:
            pack(bytes(candidate))
        except ValueError as exc:
            assert expected in str(exc), str(exc)
        else:
            raise AssertionError('bad font was packed')


def main() -> None:
    raw_path = ROOT / 'main/assets/builtin.ttf'
    raw = raw_path.read_bytes()
    compressed = pack(raw)
    check_generator(raw, compressed)
    with tempfile.TemporaryDirectory(dir=ROOT / 'build') as folder:
        work = Path(folder)
        (work / 'miniz.h').write_text(HOST_MINIZ)
        (work / 'esp_heap_caps.h').write_text('''#pragma once
#include <stdlib.h>
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
static inline void *heap_caps_malloc(size_t n,int c){(void)c;return malloc(n);}
static inline void *heap_caps_calloc(size_t n,size_t s,int c){(void)c;return calloc(n,s);}
''')
        (work / 'packed.c').write_text('#include <stdint.h>\n' + asset('_binary_builtin_font_btf', compressed, mutable=True))
        subprocess.run(['cc', '-std=gnu11', '-g', '-O1', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function',
                        '-fsanitize=address,undefined', '-DMOGO_PACKED_BUILTIN_TTF=1',
                        '-I' + str(work), '-I' + str(ROOT / 'tools/ui_gesture_stubs'), '-I' + str(ROOT / 'main/font'),
                        str(ROOT / 'tools/builtin_font_host_test.c'), str(ROOT / 'main/font/builtin_font_pack.c'),
                        str(work / 'packed.c'), '-lm', '-lz', '-pthread', '-o', str(work / 'test')], check=True)
        subprocess.run([str(work / 'test'), str(raw_path)], check=True)


if __name__ == '__main__':
    main()
