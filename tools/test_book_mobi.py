#!/usr/bin/env python3
"""中文：生成自有 MOBI 夹具，验证原生后端；外部样书仅显式本机读取。
English: Generate original MOBI fixtures and test the native backend; external samples are opt-in/local.
"""
import argparse
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zlib

from test_book_kf8 import make_indx, vwi_fwd

ROOT = Path(__file__).resolve().parents[1]


def png(width, height):
    def chunk(tag, data):
        return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data))
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 0, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress((b'\0' + bytes([128]) * width) * height)) + chunk(b'IEND', b''))


def palmdoc(raw):
    out = bytearray()
    for at in range(0, len(raw), 8):
        part = raw[at:at+8]
        out.append(len(part))
        out.extend(part)
    return bytes(out)


def make_palmdoc(path, compression, chunks):
    # 偏移 12 的非零值是旧版阅读位置。/ A nonzero offset 12 is the original reading position.
    head = struct.pack('>HHIHHI', compression, 0, sum(map(len, chunks)), len(chunks), 4096, 0x12345678)
    records = [head, *(palmdoc(c) if compression == 2 else c for c in chunks)]
    pdb = bytearray(78)
    pdb[:8] = b'PalmDOC!'
    pdb[60:68] = b'TEXtREAd'
    struct.pack_into('>H', pdb, 76, len(records))
    position = 78 + 8 * len(records) + 2
    table = bytearray()
    for record in records:
        table += struct.pack('>II', position, 0)
        position += len(record)
    path.write_bytes(pdb + table + b'\0\0' + b''.join(records))


def make_mobi(path, *, compression=2, encoding=65001, hybrid=False, extra=3,
              raw=None, chunk=73, version=6, encrypted=False, mutate=None, ncx=None):
    if raw is None:
        template = ('<html><head><guide><reference type="toc" filepos="{toc:010d}"/></guide></head><body>'
                    '<p>Front matter</p><mbp:pagebreak/>'
                    '<p id="one">Chapter 1</p><p>Caf\u00e9 \u20ac &amp; words '
                    '<a filepos="{note:010d}">[1]</a> <a filepos="{xnote:010d}">[2]</a></p><img recindex="1"/>'
                    '<p id="note">A readable footnote.</p><mbp:pagebreak/><p id="two">Chapter 2</p>'
                    '<p>Last paragraph.</p><aside><p id="xnote">[2] Cross-segment MOBI footnote.</p></aside><mbp:pagebreak/><div id="toc">'
                    '<a filepos="{one:010d}">Chapter 1</a><br/>'
                    '<a filepos="{two:010d}">Chapter 2</a></div></body></html>')
        codec = 'utf-8' if encoding == 65001 else 'cp1252'
        initial = template.format(toc=0, note=0, xnote=0, one=0, two=0).encode(codec)
        positions = {name: initial.index(needle) for name, needle in
                     [('one', b'<p id="one">'), ('two', b'<p id="two">'),
                      ('note', b'<p id="note">'), ('xnote', b'<p id="xnote">'), ('toc', b'<div id="toc">')]}
        raw = template.format(**positions).encode(codec)
    records = [raw[i:i+chunk] for i in range(0, len(raw), chunk)]
    count = len(records)
    first_image = count + 1
    exth_values = [(100, b'Original Author'), (503, b'Original Fixture'), (201, struct.pack('>I', 1))]
    if hybrid:
        exth_values.append((121, struct.pack('>I', count + 5)))
    body = b''.join(struct.pack('>II', key, len(value)+8) + value for key, value in exth_values)
    exth = b'EXTH' + struct.pack('>II', len(body)+12, len(exth_values)) + body
    header = bytearray(16 + 264)
    struct.pack_into('>HHIHHHH', header, 0, compression, 0, len(raw), count, 4096, int(encrypted), 0)
    header[16:20] = b'MOBI'
    for at, value in [(20,264),(24,2),(28,encoding),(36,version),(108,first_image),(128,0x40)]:
        struct.pack_into('>I', header, at, value)
    struct.pack_into('>H', header, 242, extra)
    header.extend(exth)
    encoded = []
    for record in records:
        data = palmdoc(record) if compression == 2 else record
        if extra == 3:
            data += b'\0xy\x83'
        elif extra:
            raise ValueError('fixture extra flag unsupported')
        encoded.append(data)
    # 帧头在 4 KiB 之后的 JPEG，验证 MOBI 尺寸探测回退到完整读取。
    # JPEG whose SOF lies past 4 KiB, exercising the MOBI full-read dimension fallback.
    late_jpeg = (b'\xff\xd8' + b'\xff\xe1' + struct.pack('>H', 6144) + b'x' * 6142 +
                 b'\xff\xc0\x00\x0b\x08\x00\x20\x00\x40\x01\x01\x11\x00\xff\xd9')
    payload = [bytes(header), *encoded, png(17,23), png(53,71), late_jpeg]
    if ncx:
        struct.pack_into('>I', header, 244, len(payload))
        payload[0] = bytes(header)
        payload.extend(ncx)
    if hybrid:
        kf8 = bytearray(header)
        struct.pack_into('>I', kf8, 36, 8)
        payload += [b'BOUNDARY', bytes(kf8), b'KF8 TEXT MUST NOT APPEAR']
    pdb = bytearray(78)
    pdb[:12] = b'MOBI fixture'
    pdb[60:68] = b'BOOKMOBI'
    struct.pack_into('>H', pdb, 76, len(payload))
    offset = len(pdb) + len(payload)*8 + 2
    table = bytearray()
    for i, record in enumerate(payload):
        table += struct.pack('>I', offset) + bytes([0,0,0,(i+1)&255])
        offset += len(record)
    result = pdb + table + b'\0\0' + b''.join(payload)
    if mutate:
        mutate(result, len(pdb) + len(table) + 2)
    Path(path).write_bytes(result)
    return raw


def make_tree_mobi(path, mode):
    # 把页前和页后的作者条目放在不同分段，另加普通正文链接。
    # Use separated front/back segments, including an ordinary body link which must not enter the TOC.
    template = ('<html><head><guide><reference type="toc" filepos="{toc:010d}"/></guide></head><body>'
                '<nav epub:type="toc"><ol><li><a filepos="{pre:010d}"><span> Preface&#160; </span></a></li>'
                '<li><span>Volume&nbsp; A</span><ol><li><a filepos="{first:010d}">Chapter 1</a>'
                '<ol><li><a filepos="{nested:010d}">Nested</a></li></ol></li></ol></li>'
                '<li><a filepos="{last:010d}">Afterword</a></li></ol></nav>'
                '<mbp:pagebreak/><h1 id="pre">Preface</h1><p>text</p><mbp:pagebreak/>'
                '<h1 id="first">Chapter 1</h1><p><a filepos="{last:010d}">Text link</a></p>'
                '<h2 id="nested">Nested</h2><p>text</p><mbp:pagebreak/>'
                '<h1 id="last">Afterword</h1><p>Final page.</p></body></html>')
    draft = template.format(**dict.fromkeys(['toc', 'pre', 'first', 'nested', 'last'], 0)).encode()
    pos = {name: draft.index(marker) for name, marker in [
        ('toc', b'<nav '), ('pre', b'<h1 id="pre"'), ('first', b'<h1 id="first"'),
        ('nested', b'<h2 id="nested"'), ('last', b'<h1 id="last"'),
    ]}
    ncx = None
    if mode in ('index', 'depth'):
        # BFS with parent tags but no first/last range, or preorder with only tag 4.
        rows = [('Preface', 'pre', 0, None), ('Volume B', None, 0, None),
                ('Afterword', 'last', 0, None), ('Chapter 1', 'first', 1, 1), ('Nested', 'nested', 2, 3)]
        if mode == 'depth':
            rows = [rows[i] for i in (0, 1, 3, 4, 2)]
        titles, data, off = [], [], 0
        for i, (title, target, level, parent) in enumerate(rows):
            lbl = title.encode()
            values, ctrl = [vwi_fwd(off), vwi_fwd(level)], 0x06
            if target:
                values.insert(0, vwi_fwd(pos[target])); ctrl |= 1
            if parent is not None and mode == 'index':
                values.append(vwi_fwd(parent)); ctrl |= 8
            titles.append(lbl)
            off += len(vwi_fwd(len(lbl))) + len(lbl)
            data.append((str(i).encode(), bytes([ctrl]), values))
        ncx = make_indx([(1, 1, 1, 0), (3, 1, 2, 0), (4, 1, 4, 0), (21, 1, 8, 0), (0, 0, 0, 1)], 1, data, titles)
    elif mode == 'corrupt':
        ncx = [b'BAD-INDX']
    make_mobi(path, raw=template.format(**pos).encode(), ncx=ncx, chunk=43)


ICON_VARIANTS = (
    ('li/p', '◎', '◎'), ('p', '↩', '①'), ('li', '※', '[12]'),
    ('dd', '＊', '❶'), ('div', '&#x21a9;', '【注３】'), ('aside', '†', '★'),
)


def make_icon_notes(path, block, local, remote):
    # 同一图号用于两条注释、普通图与歧义图，按原始图标签位置而非出现顺序匹配。
    # Two notes, ordinary art and ambiguous art share one record. Match by raw tag offset, not order.
    img = '<img recindex="1" width="19" height="25"></img>'
    icon = '<sup><small>' + img + '</small></sup>'
    raw = ('<html><body><p>Front</p><mbp:pagebreak/><p>First海' + icon + 'tail.</p>'
           '<p>Second' + icon + '</p>').encode()
    first, second = raw.index(b'<img'), raw.rindex(b'<img')

    def note(pos, text, label, container=block):
        tags = container.split('/')
        start = ''.join('<' + tag + '>' for tag in tags)
        end = ''.join('</' + tag + '>' for tag in reversed(tags))
        return (f'{start}<sup><a filepos={pos:010}><font size="2">{label}</font></a></sup>'
                f'<font size="2">{text}</font>{end}').encode()

    wrapper = {'li': 'ol', 'dd': 'dl'}.get(block.split('/')[0], 'section')
    for pos, text, label in [(second, 'Local note.', local), (first, 'Remote note.', remote)]:
        raw += f'<{wrapper}>'.encode() + note(pos, text, label) + f'</{wrapper}><mbp:pagebreak/>'.encode()
    # 反例都有精确的回跳坐标，不能仅凭 filepos 生成脚注。/ All negatives have exact filepos links, which alone prove nothing.
    raw += ('<p>Ordinary' + img + '</p><p>Duplicate' + icon + '</p>').encode()
    ordinary = raw.index(b'<img', raw.index(b'Ordinary'))
    duplicate = raw.rindex(b'<img')
    raw += note(ordinary, 'Not raised.', '①', 'p') + note(duplicate, 'Ambiguous A.', '*', 'p')
    raw += note(duplicate, 'Ambiguous B.', '[2]', 'li/p')
    for template in ('<p><a filepos={pos}>Index</a>Word</p>',
                     '<p>Before <a filepos={pos}>↩</a>Middle</p>',
                     '<p><a filepos={pos}>①</a>&nbsp;　</p><p>Unrelated.</p>',
                     '<nav><p><a filepos={pos}>[1]</a>Contents</p></nav>',
                     '<h2><a filepos={pos}>※</a>Heading</h2>',
                     '<div role="doc-toc"><div><p><a filepos={pos}>1</a>Chapter</p></div></div>',
                     '<aside hidden><p><a filepos={pos}>↩</a>Hidden</p></aside>',
                     '<div><a filepos={pos}>①</a>Intro<p>Another paragraph.</p></div>',
                     '<p><a filepos={pos}>[1]</a></p><p>Other paragraph.</p>',
                     '<p><a filepos={pos}>12345</a>Long</p>',
                     '<p><a filepos={pos}>★</a><span hidden="hidden">Invisible</span></p>',
                     '<p><a filepos={pos}>[3]</a><a href="#other">Other link</a></p>'):
        raw += ('<p>Other' + icon + '</p>').encode()
        raw += template.format(pos=raw.rindex(b'<img')).encode()
    # 已有链接的上标图仍归原链接，不另补反向脚注。/ Never override an existing link around the superscript.
    raw += ('<p>Linked<a href="#dest">' + icon + '</a></p>').encode()
    raw += note(raw.rindex(b'<img'), 'Authored link.', '①', 'p') + b'</body></html>'
    # 刻意在首个标记或实体中拆分记录。/ Force a record boundary inside the first marker or entity.
    make_mobi(path, raw=raw, chunk=raw.index(local.encode(), raw.index(b'<font size="2">')) + 1)


def compile_test(folder):
    compiler = os.environ.get('CC', 'cc')
    flags = ['-std=c11', '-D_DEFAULT_SOURCE', '-DBOOK_PALM_MARKUP_ALLOC_TEST', '-Wall', '-Wextra', '-Werror', '-g',
             '-fsanitize=address,undefined', '-fno-omit-frame-pointer']
    modern = Path('/Library/Developer/CommandLineTools/usr/bin/clang')
    if sys.platform == 'darwin' and 'CC' not in os.environ and modern.exists():
        compiler = str(modern)
        flags += ['-isysroot', '/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk']
    exe = folder / 'mobi-test'
    subprocess.run([compiler, *flags, '-Itools/book_epub_stubs', '-Itools/zip_host_stubs',
                    '-Itools/book_layout_stubs', '-Icomponents/mobi_codec/include', '-Imain/book',
                    'tools/book_mobi_host_test.c', 'main/book/book_kf8_indx.c',
                    'main/book/book_palm_ncx.c', 'main/book/book_palm_toc.c', 'main/book/book_mobi_markup.c', 'main/book/book_kf8_markup.c',
                    'components/mobi_codec/palm_doc.c',
                    'main/book/html_text.c', 'main/reader_engine/re_css_lex.c', 'main/reader_engine/re_css_match.c', 'main/reader_engine/re_legacy_text.c', 'main/reader_engine/re_utf8_scalar.c', 'main/reader_engine/re_html_entity.c', 'main/image/book_image_header.c', '-o', str(exe)], cwd=ROOT, check=True)
    return exe


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--sample', type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='mogo-mobi-') as temp:
        folder = Path(temp)
        exe = compile_test(folder)
        icons = folder / 'icon-notes.mobi'
        for variant in ICON_VARIANTS:
            make_icon_notes(icons, *variant)
            subprocess.run([str(exe), 'icon-notes', str(icons)], check=True)
        for compression, encoding, hybrid in [(1,65001,False), (2,65001,False), (2,1252,False), (2,65001,True)]:
            path = folder / 'fixture.mobi'
            expected = make_mobi(path, compression=compression, encoding=encoding, hybrid=hybrid)
            subprocess.run([str(exe), 'fixture', str(path)], check=True)
            actual = subprocess.check_output([str(exe), 'raw', str(path)])
            assert actual == expected
        for mode in ('html', 'index', 'depth', 'corrupt'):
            path = folder / (mode + '.mobi')
            make_tree_mobi(path, mode)
            subprocess.run([str(exe), 'tree-index' if mode in ('index', 'depth') else 'tree-html', str(path)], check=True)
        for name, options in [('kf8', {'version':8}), ('drm', {'encrypted':True}),
                              ('huff', {'compression':17480}), ('encoding', {'encoding':932, 'raw':b'<p>test</p>'})]:
            path = folder / (name+'.mobi')
            make_mobi(path, **options)
            subprocess.run([str(exe), 'unsupported', str(path)], check=True)
        for name, change in [
            ('offset', lambda b,h: struct.pack_into('>I', b, 78, len(b)+1)),
            ('text_total', lambda b,h: struct.pack_into('>I', b, h+4, 0xffffffff)),
            ('exth_length', lambda b,h: struct.pack_into('>I', b, h+284, 0xffffffff)),
            ('backref', lambda b,h: b.__setitem__(slice(struct.unpack_from('>I', b, 86)[0], struct.unpack_from('>I', b, 86)[0]+2), b'\x80\0')),
            ('extra', lambda b,h: b.__setitem__(struct.unpack_from('>I', b, 94)[0]-1, 0x7f)),
            ('metadata_bounds', lambda b,h: struct.pack_into('>II', b, h+84, 0xffffff00, 999)),
        ]:
            path = folder / (name+'.mobi')
            make_mobi(path, mutate=change)
            subprocess.run([str(exe), 'invalid', str(path)], check=True)
        for name, raw in [('nul', b'<p>bad\0text</p>'), ('utf8', b'<p>bad\xc0\xaf</p>'),
                          ('utf8_truncated', b'<p>bad\xf0\x90'),
                          ('segments', b'<p>text</p><mbp:pagebreak/>'*2050)]:
            path = folder / (name+'.mobi')
            make_mobi(path, raw=raw, chunk=4096)
            subprocess.run([str(exe), 'invalid', str(path)], check=True)
        path = folder / 'navigation-cap.mobi'
        make_mobi(path, raw=b'<h1>Title</h1>' * 2050, chunk=4096)
        subprocess.run([str(exe), 'navigation-cap', str(path)], check=True)
        for length in [0, 77, 120]:
            path = folder / 'truncated.mobi'
            make_mobi(path)
            with path.open('r+b') as stream:
                stream.truncate(length)
            subprocess.run([str(exe), 'invalid', str(path)], check=True)
        path = folder / ('Book ' + '字'*70 + '.mobi')
        make_mobi(path)
        subprocess.run([str(exe), 'fixture', str(path)], check=True)
        path = folder/'long.mobi'
        raw = b'<html><body>' + b'<p>Repeated paragraph, always readable.</p>'*9000 + b'</body></html>'
        make_mobi(path, raw=raw, chunk=4096)
        subprocess.run([str(exe), 'long', str(path)], check=True)
        path = folder/'oversize.mobi'
        make_mobi(path, raw=b'<p>'+b'x'*(256*1024)+b'</p>', chunk=4096)
        subprocess.run([str(exe), 'invalid', str(path)], check=True)
        subprocess.run([str(exe), 'codec'], check=True)
        subprocess.run([sys.executable, 'tools/mobi_product_host_test.py'], cwd=ROOT, check=True)
        if args.sample:
            subprocess.run([str(exe), 'sample', str(args.sample)], check=True)
            raw = subprocess.check_output([str(exe), 'raw', str(args.sample)])
            digest = hashlib.sha256(raw).hexdigest()
            assert digest == 'ade7219d83bb7f0189480f8ee7f58a79fd52797ab9150d14714ff1bae9407ca3'
            print('PASS: external sample MOBI6 raw SHA-256', digest)
        print('PASS: native MOBI fixtures, compression, encodings, hybrids, malformed headers, limits and codec')


if __name__ == '__main__':
    main()
