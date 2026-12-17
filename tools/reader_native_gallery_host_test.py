#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 chopper1026
# SPDX-License-Identifier: GPL-3.0-only
# 中文：真实阅读字体的宿主快照；原生 4bpp PNG 无调色板和外部图像依赖。
# English: Host gallery with real reader fonts and native 4bpp grayscale PNGs; no external image dependencies.
import argparse
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib
import zipfile

from reader_title_style_preview import ROOT, write_shims
from test_book_kf8 import make_indx, make_kf8, png, vwi_fwd
from test_book_mobi import ICON_VARIANTS, make_icon_notes, make_mobi, make_palmdoc

WIDTH, HEIGHT = 684, 1216


def chunk(tag, data):
    return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data))


def write_png(path, frame):
    stride = WIDTH // 2
    assert len(frame) == stride * HEIGHT
    swapped = frame.translate(bytes((v >> 4) | ((v & 15) << 4) for v in range(256)))
    scanlines = b''.join(b'\0' + swapped[y:y + stride] for y in range(0, len(swapped), stride))

    path.write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', WIDTH, HEIGHT, 4, 0, 0, 0, 0))
                     + chunk(b'IDAT', zlib.compress(scanlines, 9)) + chunk(b'IEND', b''))


def make_art_pressure_fixture(path, authored=False):
    prefix = '<html xmlns:epub="http://www.idpf.org/2007/ops"><body>'
    if not authored:
        prefix += '<svg xmlns="http://www.w3.org/2000/svg"><path d="M 1 2 L 3 4"/></svg>'
    row = ('<p style="margin-top:1em;margin-bottom:.5em">港口 来信。The harbor sends '
           '<a href="#end">a second letter</a> during the morning. 沿岸渔船继续停靠。'
           'A third letter is on its way to the harbor. 白纸上留下了新墨迹。'
           'The remaining letters may arrive before the next tide.</p>')
    art = {f'Art/art{i}.png': (60 + i, 35 + i) for i in range(21)} if authored else {'art.png': (73, 48)}
    sources = list(art)
    if authored:
        sources.insert(19, sources[0])
        art['Art/note.png'] = (19, 20)
    else:
        sources *= 22
    body = ''.join(row * 23 + f'<p><img src="{src}"/></p>' for src in sources)
    if authored:
        body += ('<p>The lamp <a epub:type="noteref" href="#note1"><img src="Art/note.png"/></a> '
                 'above the pier is lit.</p><aside epub:type="footnote" id="note1">Sea chart.</aside>')
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED) as book:
        book.writestr('mimetype', 'application/epub+zip', compress_type=zipfile.ZIP_STORED)
        book.writestr('META-INF/container.xml', '<container><rootfiles><rootfile full-path="book.opf"/></rootfiles></container>')
        manifest = ''.join(f'<item id="art{i}" href="{src}" media-type="image/png"/>' for i, src in enumerate(art))
        book.writestr('book.opf', '<package><metadata><title>Art pressure</title></metadata><manifest>'
                     '<item id="body" href="body.xhtml" media-type="application/xhtml+xml"/>'
                     f'{manifest}</manifest><spine><itemref idref="body"/></spine></package>')
        book.writestr('body.xhtml', prefix + body + row * (4 if authored else 6)
                      + '<p id="end">来信的最后一页。</p></body></html>')
        for src, dims in art.items():
            book.writestr(src, png(*dims))


LONG_COMPAT_LINE = 'inter<em>na</em>tional words. 连读不分割。' * 18


def long_compat_paragraphs(count=840):
    return ''.join(f'<p id="p{i}">{i}: {LONG_COMPAT_LINE}<br/>After the break.</p>' for i in range(count))


def make_long_compat_epub(path, paragraphs, embedded=False, extra_chapter=False, notes=None, note_icon=False):
    with zipfile.ZipFile(path, 'w', compression=zipfile.ZIP_DEFLATED) as book:
        book.writestr('mimetype', 'application/epub+zip', compress_type=zipfile.ZIP_STORED)
        book.writestr('META-INF/container.xml', '<container><rootfiles><rootfile full-path="package.opf"/></rootfiles></container>')
        manifest = ''
        head = ''
        if embedded:
            manifest = ('<item id="styles" href="styles.css" media-type="text/css"/>'
                        '<item id="face" href="face.ttf" media-type="font/ttf"/>')
            head = '<head><link rel="stylesheet" href="styles.css"/></head>'
            book.writestr('styles.css', '@font-face{font-family:SliceFace;src:url(face.ttf)}p{font-family:SliceFace}')
            book.writestr('face.ttf', (ROOT / 'main/assets/clock-font/ChakraPetch-Bold.ttf').read_bytes())
        tail = ''
        if extra_chapter:
            manifest += '<item id="tail" href="tail.xhtml" media-type="application/xhtml+xml"/>'
            tail = '<itemref idref="tail"/>'
            book.writestr('tail.xhtml', '<html><body><p>Another chapter stays live on a failed restore.</p></body></html>')
        if notes:
            manifest += '<item id="notes" href="notes.xhtml" media-type="application/xhtml+xml"/>'
            book.writestr('notes.xhtml', notes)
        if note_icon:
            manifest += '<item id="note-icon" href="note.png" media-type="image/png"/>'
            book.writestr('note.png', png(23, 29))
        book.writestr('package.opf', '<package><manifest><item id="body" href="body.xhtml" media-type="application/xhtml+xml"/>'
                      f'{manifest}</manifest><spine><itemref idref="body"/>{tail}</spine></package>')
        root = '<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops">' if notes else '<html>'
        book.writestr('body.xhtml', root + head + '<body>' + paragraphs + '</body></html>')


def make_fragmented_layout_epub(path):
    normal = '远方来信。 A letter from the harbor, printed here at the start of the wet season.'
    ruby = '<ruby>遠<rt>とお</rt></ruby> <ruby>山<rt>やま</rt></ruby> '
    with zipfile.ZipFile(path, 'w', compression=zipfile.ZIP_DEFLATED) as book:
        book.writestr('mimetype', 'application/epub+zip', compress_type=zipfile.ZIP_STORED)
        book.writestr('META-INF/container.xml', '<container><rootfiles><rootfile full-path="package.opf"/></rootfiles></container>')
        items = ''.join(f'<item id="{name}" href="{name}.xhtml" media-type="application/xhtml+xml"/>'
                        for name in ('body', 'ruby'))
        items += '<item id="styles" href="styles.css" media-type="text/css"/>'
        book.writestr('styles.css', 'p {color:#333;font-size:32px;line-height:45px}rt {color:#444}')
        book.writestr('package.opf', f'<package><manifest>{items}</manifest><spine>'
                      '<itemref idref="body"/><itemref idref="ruby"/></spine></package>')
        head = '<head><link rel="stylesheet" href="styles.css"/></head>'
        for name in ('body', 'ruby'):
            prefix = '' if name == 'body' else ruby
            book.writestr(f'{name}.xhtml', '<html>' + head + '<body>' + ''.join(
                f'<p id="p{i}">{prefix}{i}: {normal}</p>' for i in range(24)) + '</body></html>')


def make_fragmented_recovery_epub(path):
    with zipfile.ZipFile(path, 'w') as book:
        book.writestr('mimetype', 'application/epub+zip')
        book.writestr('chapter10.xhtml', '<p>Later chapter.</p>')
        book.writestr('chapter2.html', '<p>Earlier chapter.</p>')
        for i in range(4200):
            book.writestr(f'Art/asset{i}.bin', b'x')


def make_dense_admission_epub(path, *, oversized=False, comic=False, emergency=False):
    row = ('<p>远方的信在雨后送到。 A harbor letter arrives after the rain. The storekeeper '
           'opens the shutters at dawn, and the ferry carries the first travelers across the bay.</p>')
    repeat = (5*1024*1024)//len(row.encode('utf-8')) + 1 if oversized else 16500
    marker = b'CRC-checked body contents.'
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED) as book:
        book.writestr('mimetype', 'application/epub+zip', compress_type=zipfile.ZIP_STORED)
        if not emergency:
            book.writestr('META-INF/container.xml', '<container><rootfiles><rootfile full-path="book.opf"/></rootfiles></container>')
            meta = '<metadata><meta name="book-type" content="comic"/></metadata>' if comic else ''
            book.writestr('book.opf', f'<package>{meta}<manifest><item id="text" href="body.xhtml" media-type="application/xhtml+xml"/>'
                          '<item id="bad" href="bad.xhtml" media-type="application/xhtml+xml"/></manifest>'
                          '<spine><itemref idref="text"/><itemref idref="bad"/></spine></package>')
        opener = '<h1>Opening line.</h1>' if oversized else '<p>Opening line.</p>'
        book.writestr('body.xhtml', '<html><body>' + opener
                      + (row if oversized else '<p>Middle.</p>') * repeat
                      + '<p id="end">Exact ending.</p></body></html>')
        if not emergency:
            book.writestr('bad.xhtml', b'<p>' + marker + b'</p>', compress_type=zipfile.ZIP_STORED)
    if emergency:
        return
    # 只破坏载荷，不改长度或 ZIP CRC，验证坏章不能凭原生回退提交。
    # Corrupt the payload without touching its size or ZIP CRC; native recovery must not admit the bad chapter.
    data = path.read_bytes()
    assert data.count(marker) == 1
    path.write_bytes(data.replace(marker, b'XXX' + marker[3:]))


def flat_gallery_prose(links=False):
    wording = 'Legacy wording' if not links else '<a href="#origin">Legacy wording</a>'
    opener = '<p>' if not links else '<p id="origin">'
    return ('<html><body><svg xmlns="http://www.w3.org/2000/svg">'
            '<path d="M 1 2 L 3 4"/></svg>' + opener + '第一行<br/>同段第二行</p>' +
            ''.join(f'<p>段落 {i}: {wording} with Chinese punctuation。 More ink after the marker.</p>'
                    for i in range(90)) + '</body></html>')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', default=ROOT / 'build/reader-native-gallery', type=Path)
    parser.add_argument('--art-pressure', action='store_true', help='Run only the many-illustration pressure fixture')
    parser.add_argument('--authored-art-pressure', action='store_true', help='Run only the authored DOM illustration pressure fixture')
    parser.add_argument('--slice-reflow', action='store_true', help='Run only the active long-EPUB slice reflow fixture')
    parser.add_argument('--cold-history', action='store_true', help='Check cold native receipts for EPUB, MOBI6 and KF8')
    parser.add_argument('--dense-admission', action='store_true', help='Check native admission beyond old block-count and spine-byte limits')
    parser.add_argument('--fragmented-layout', action='store_true', help='Run the real EPUB under a per-allocation Arena limit')
    parser.add_argument('--hybrid-pressure', action='store_true', help='Check indexed paging of paired MOBI6/KF8')
    parser.add_argument('--compat-note', action='store_true', help='Check compatibility hit zones with native EPUB and Kindle notes')
    parser.add_argument('--admitted-replay', action='store_true', help='Deny fresh PSRAM grants after admitting an index replay bank')
    parser.add_argument('--identity-links', action='store_true', help='Prove local EPUB links without legacy blocks')
    parser.add_argument('--palm-identity', action='store_true', help='Check MOBI6 and KF8 prose without flat chapter reads')
    parser.add_argument('--identity', action='store_true', help='Check direct EPUB chapter admission and old byte identity')
    parser.add_argument('--palmdoc-pressure', action='store_true', help='Check record decoding and indexed PalmDOC pagination')
    args = parser.parse_args()
    if not (args.compat_note or args.admitted_replay or args.identity_links or args.identity or args.palm_identity or args.art_pressure or args.authored_art_pressure or args.slice_reflow or args.cold_history or args.fragmented_layout or args.dense_admission or args.hybrid_pressure or args.palmdoc_pressure):
        args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='mogo-reader-gallery-') as folder:
        work = Path(folder)
        write_shims(work)
        header = (ROOT / 'tools/book_epub_stubs/esp_err.h').read_text()
        (work / 'esp_err.h').write_text(header)
        (work / 'sdkconfig.h').write_text('#define CONFIG_READER_PERF 0\n#define CONFIG_READER_MEMORY 0\n')
        with (work / 'esp_heap_caps.h').open('a') as header:
            header.write('\nvoid *heap_caps_realloc(void *,size_t,int);\n')
        (work / 'host_heap.c').write_text('''#include <stdlib.h>
#include <stdint.h>
size_t gallery_heap_limit=SIZE_MAX;
size_t gallery_free=24u*1024u*1024u;
size_t gallery_heap_reject_malloc_size[2];
size_t gallery_heap_reject_realloc_size;
void *heap_caps_malloc(size_t n,int c){(void)c;return n!=gallery_heap_reject_malloc_size[0]&&n!=gallery_heap_reject_malloc_size[1]&&n<=gallery_heap_limit?malloc(n):NULL;}
void *heap_caps_calloc(size_t n,size_t s,int c){(void)c;return !s||n<=gallery_heap_limit/s?calloc(n,s):NULL;}
void *heap_caps_realloc(void *p,size_t n,int c){(void)c;return n!=gallery_heap_reject_realloc_size&&n<=gallery_heap_limit?realloc(p,n):NULL;}
void heap_caps_free(void *p){free(p);}
size_t heap_caps_get_free_size(int c){(void)c;return gallery_free;}
size_t heap_caps_get_largest_free_block(int c){return heap_caps_get_free_size(c);}
''')
        units = ['tools/reader_native_gallery_host.c', 'main/book/reader_native_draw.c',
                 'main/book/book_layout.c', 'main/reader_engine/re_line_edge.c', 'main/book/book_hyphen_en.c', 'main/book/re_fmt_epub.c', 'main/book/reader_session.c',
                 'main/book/reader_turn.c',
                 'main/book/book_epub.c', 'main/book/book_index_cache.c', 'main/reader_engine/re_zip_archive.c',
                 *[f'main/book/{name}.c' for name in ('book_source', 're_fmt_kf8', 're_fmt_mobi', 're_fmt_txt', 'book_txt',
                    'book_txt_codec', 'gbk', 'book_mobi', 'book_mobi_markup', 'book_kf8', 'book_kf8_markup',
                    'book_kf8_indx', 'book_palm_ncx', 'book_palm_toc')],
                 'components/mobi_codec/palm_doc.c', 'components/mobi_codec/huff_cdic.c',
                 'main/book/html_text.c', 'main/reader_engine/re_css_lex.c', 'main/reader_engine/re_css_match.c', 'main/reader_engine/re_legacy_text.c', 'main/reader_engine/re_utf8_scalar.c', 'main/image/book_image_header.c', 'main/apps/reader_footnote_ui.c', 'main/apps/reader_controller.c',
                 *[f'main/reader_engine/re_{name}.c' for name in ('arena', 'chapter', 'css', 'css_selector',
                    'css_values', 'doc', 'dom', 'footnote', 'html', 'html_entity', 'layout_h', 'layout_v',
                    'paint', 'position_map', 'nav_stack', 'xpointer', 'xpointer_wire', 'zip', 'font_obfuscation', 'woff1')], *[f'main/font/{name}.c' for name in
                    ('ttf_font', 'ttf_font_chunks', 'ttf_font_source', 'ttf_block_cache', 'ttf_glyph_cache')]]
        gc = '-Wl,-dead_strip' if os.uname().sysname == 'Darwin' else '-Wl,--gc-sections'
        flags = ['cc', '-std=gnu11', '-g', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                 '-fno-omit-frame-pointer', '-DREADER_NATIVE_TEXT_HOST', '-ffunction-sections', '-fdata-sections', '-I' + str(work),
                 *['-I' + str(ROOT / sub) for sub in ('main', 'main/font', 'main/diagnostics', 'main/settings', 'tools/book_epub_stubs', 'tools/zip_host_stubs', 'components/mobi_codec/include')]]
        exe = work / 'gallery'
        chapter = work / 'reader-chapter.o'
        subprocess.run(flags + ['-Dreader_chapter_read_source=gallery_read_chapter_source',
                                '-c', 'main/book/reader_chapter.c', '-o', str(chapter)], cwd=ROOT, check=True)
        source = work / 'book-source.o'
        units.remove('main/book/book_source.c')
        subprocess.run(flags + ['-Dbook_chapter_load_slice_proof=gallery_read_proof',
                                '-c', 'main/book/book_source.c', '-o', str(source)], cwd=ROOT, check=True)
        subprocess.run(flags + units + [str(source), str(chapter), str(work / 'assets.c'), str(work / 'host_heap.c'), '-lm', '-lz', gc,
                                       '-o', str(exe)], cwd=ROOT, check=True)
        if args.compat_note:
            icons = work / 'icon-notes.mobi'
            for variant in ICON_VARIANTS:
                make_icon_notes(icons, *variant)
                subprocess.run([str(exe), str(icons), 'icon-notes'], cwd=ROOT, check=True)
            epub = work / 'compat-note.epub'
            mobi = work / 'compat-note.mobi'
            kf8 = work / 'compat-note.azw3'
            make_mobi(mobi)
            make_kf8(kf8)
            with zipfile.ZipFile(epub, 'w', compression=zipfile.ZIP_DEFLATED) as book:
                book.writestr('META-INF/container.xml', '<container><rootfiles><rootfile full-path="book.opf"/></rootfiles></container>')
                book.writestr('book.opf', '<package><manifest><item id="body" href="a.xhtml" media-type="application/xhtml+xml"/>'
                              '<item id="notes" href="notes_&amp;_demo.xhtml" media-type="application/xhtml+xml"/>'
                              '</manifest><spine><itemref idref="body"/></spine></package>')
                book.writestr('a.xhtml', '<html><body><p><a href="#n1">[1]</a> <a href="notes_&amp;_demo.xhtml#n2">[2]</a> '
                              '<a href="#n3" epub:type="noteref"><img src="icon.png"/></a> '
                              '<a href="#missing">[4]</a> <a href="#backlink">[5]</a> <a href="#n1">ordinary</a> '
                              '<a href="notes_&amp;_demo.xhtml#%65mpty">[6]</a> '
                              '<a href="notes_&amp;_demo.xhtml#hidden">[7]</a> '
                              '<a href="../../../notes_&amp;_demo.xhtml#n2">[8]</a></p>'
                              '<p id="n1">An unstyled paragraph note.</p><p id="n3">Image note.</p>'
                              '<p>Body first <a id="backlink"></a> body continues.</p></body></html>')
                book.writestr('notes_&_demo.xhtml','<html><body><p id="n2">Resource-only note.</p>'
                              '<p><a name="empty"></a>你好<em>呀</em><span hidden="hidden">hidden text</span></p>'
                              '<p id="hidden" hidden="hidden">Hidden note</p></body></html>')
                book.writestr('icon.png',png(17,23))
            for book in (epub,mobi,kf8):
                subprocess.run([str(exe), str(book), 'compat-note'], cwd=ROOT, check=True)
            return
        if args.palm_identity:
            target = b'<p id="target">The exact destination.</p>'
            source = b'<p>The story points to <a href="#target">a different paragraph</a>.</p>'
            def prose(text, codec):
                return source + ''.join(f'<p>{n:03d} {text} <em>repeat</em><br/>Second line.</p>' for n in range(80)).encode(codec) + target
            body = prose('海风轻轻吹过。Café &amp; a quiet harbor with letters from far away.', 'utf-8')
            cp1252 = prose('“Café” costs €3 — at the quiet harbor &amp; café. A letter!', 'cp1252')
            for ext in ('mobi', 'azw3'):
                for name, variant, encoding, mode in (
                    ('plain', body, 65001, 'palm-identity'),
                    ('cp1252', cp1252, 1252, 'palm-identity'),
                    ('styled', b'<p style="display:none">Hidden sentence.</p>' + body, 65001, 'palm-reject'),
                    ('heading', b'<h1>Authored heading</h1>' + body, 65001, 'palm-reject'),
                    ('missing-link', body.replace(b'href="#target"', b'href="#missing"'), 65001, 'palm-reject'),
                    ('external-link', body.replace(b'href="#target"', b'href="outside.html#target"'), 65001, 'palm-reject'),
                ):
                    fixture = work / f'{name}.{ext}'
                    if ext == 'mobi':
                        make_mobi(fixture, raw=b'<html><body>' + variant + b'</body></html>', encoding=encoding, chunk=257)
                    else:
                        make_kf8(fixture, paired_body=variant, encoding=encoding)
                    subprocess.run([str(exe), str(fixture), mode, str(len(b'<html><body>') + variant.index(target)) if target in variant else '0'], cwd=ROOT, check=True)
            def position(fragment, off):
                digits = b'0123456789ABCDEFGHIJKLMNOPQRSTUV'
                return b'kindle:pos:fid:%04d:off:' % fragment + bytes(digits[(off >> shift) & 31] for shift in range(45, -1, -5))
            empty = b'<p id="target"><span></span></p>'
            for name, original, encoding, shift, fid, mode, marker in (
                ('record', body, 65001, 0, 0, 'palm-record', target),
                ('record-1252', cp1252, 1252, 0, 0, 'palm-record', target),
                ('record-inside', body, 65001, 1, 0, 'palm-reject', target),
                ('record-missing', body, 65001, 0, 1, 'palm-reject', target),
                ('record-text', body, 65001, len(b'<p id="target">'), 0, 'palm-reject', target),
                ('record-loose', body.replace(target, b'Unclosed loose text.' + target), 65001, 0, 0, 'palm-reject', target),
                ('record-empty', body.replace(target, empty + b'<p>Not the destination.</p>'), 65001, 0, 0, 'palm-reject', empty),
            ):
                uri = position(fid, 0)
                variant = original.replace(b'#target', uri, 1)
                where = variant.index(marker)
                variant = variant.replace(uri, position(fid, where + shift), 1)
                fixture = work / f'{name}.azw3'
                make_kf8(fixture, paired_body=variant, encoding=encoding)
                subprocess.run([str(exe), str(fixture), mode, str(len(b'<html><body>') + where)], cwd=ROOT, check=True)
            toc = work / 'toc-heading.mobi'
            label = b'Plain paragraph promoted by TOC'
            wrapper = b'<html><body>'
            ncx = make_indx([(1, 1, 1, 0), (3, 1, 2, 0), (0, 0, 0, 1)], 1,
                            [(b'0', b'\x03', [vwi_fwd(len(wrapper)), vwi_fwd(0)])], [label])
            make_mobi(toc, raw=wrapper + b'<p>' + label + b'</p>' + body + b'</body></html>', ncx=ncx, chunk=257)
            subprocess.run([str(exe), str(toc), 'palm-reject-toc', '0'], cwd=ROOT, check=True)
            return
        if args.identity_links:
            fixture = work / 'prose-links.epub'
            word = '<p>海岸的屋子里有一盏灯。A quiet street is full of beautiful moments and friendly faces.</p>'
            linked = ('<p id="origin">First sentence with <a href="#target"><em>the final</em> paragraph</a>. '
                      '<a href="#note">[2]</a></p>' + word * 58 +
                      '<p id="target">Exact destination.</p>'
                      '<p><a name="note"></a>The lantern is kept in the old harbor. <a href="#origin">Return to source</a>.</p>')
            cases = (linked, linked.replace('id="target"', 'id="origin"'),
                     linked.replace('<p id="target">', '<p id="target">Duplicate.</p><p id="target">'),
                     linked.replace('href="#target"', 'href="part0.xhtml#target"'),
                     linked.replace('href="#target"', 'href="#%74arget"'),
                     linked.replace('id="target">', 'id="target"></p><p>'),
                     linked.replace('<em>the final</em> paragraph', '   '))
            styled = linked.replace('<p id="origin">', '<p id="origin" style="color:#444;text-indent:0.5em">')
            style = '<style type="text/css">p#origin {text-align:center; font-size:40px;} #target {font-style:italic;}</style>'
            def css_link(name):
                return f'<link rel="stylesheet" href="../styles/{name}.css" type="text/css"/>'
            wrappers = [(body, '') for body in cases] + [
                (styled, style),
                (styled, css_link('base') + css_link('body')),
                (styled.replace('color:#444', 'display:none'), style),
                (styled.replace('color:#444', 'color:red&#59;display:none'), style),
                (styled, style.replace('font-style:italic', 'white-space:pre-wrap')),
                (styled, style.replace('p#origin', '@media print')),
                (styled, style.replace('font-style:italic', 'background-image:url(pic.png)')),
                (styled.replace('color:#444', 'font-family:Unknown'), style),
                (styled, css_link('hidden')),
                (styled, css_link('missing')),
                (styled, css_link('broken')),
                (styled, css_link('large')),
                (styled, css_link('body') * 33),
            ]
            art = ('<p>Before the illustration.</p><p><img src="../art/harbor.png" alt="Harbor"/></p>'
                   '<p id="target">After the illustration.</p>' + word * 32)
            wrappers += [(body, '') for body in (
                art, art.replace('harbor.png', 'missing.png'), art.replace('harbor.png', 'broken.png'),
                art.replace('harbor.png', 'oversize.png'),
                art.replace('<img ', '<img role="presentation" '),
                art.replace('<img ', '<a href="#target"><img ').replace('/></p>', '/></a></p>'),
                art.replace('<img ', '<img srcset="other.png" '),
                art.replace('<img ', 'Text inside the same paragraph <img '),
            )]
            remote_note = '<p>Text with <a href="../notes/notes.xhtml#n1">[3]</a>.</p>'
            wrappers += [(body, '') for body in (remote_note,
                remote_note.replace('notes.xhtml', 'absent.xhtml'),
                remote_note.replace('../notes/', 'https://example.invalid/'),
                remote_note.replace('#n1', '#%00n1'), remote_note.replace('#n1', '#absent'),
                '<p>Text with <a href="part0.xhtml">the opening chapter</a>.</p>',
                '<p>A marked resource <a href="../notes/appendix.xhtml#n1">[4]</a>.</p>',
                '<p>An ordinary resource <a href="../notes/appendix.xhtml#n1">Appendix</a>.</p>',
                '<p>A spaced label <a href="../notes/appendix.xhtml#n1">[ 4]</a>.</p>')]
            with zipfile.ZipFile(fixture, 'w', compression=zipfile.ZIP_DEFLATED) as book:
                book.writestr('META-INF/container.xml', '<container><rootfiles><rootfile full-path="book.opf"/></rootfiles></container>')
                items = ''.join(f'<item id="p{i}" href="chapters/part{i}.xhtml" media-type="application/xhtml+xml"/>'
                                for i in range(len(wrappers)))
                spine = ''.join(f'<itemref idref="p{i}"/>' for i in range(len(wrappers)))
                book.writestr('book.opf', f'<package><manifest>{items}</manifest><spine>{spine}</spine></package>')
                for i, (chapter, head) in enumerate(wrappers):
                    book.writestr(f'chapters/part{i}.xhtml', '<html>' + ('<head>' + head + '</head>' if head else '') +
                                  '<body>' + chapter + '</body></html>')
                body_css = 'p#origin {text-align:center; font-size:40px;} #target {font-style:italic;}'
                book.writestr('styles/base.css', 'p#origin {text-align:right;}')
                book.writestr('styles/body.css', body_css)
                book.writestr('styles/hidden.css', '#target {display:none;}')
                book.writestr('styles/large.css', body_css + ' ' * (128 * 1024))
                book.writestr('styles/broken.css', body_css, compress_type=zipfile.ZIP_STORED)
                book.writestr('notes/notes.xhtml', '<html><body><aside id="n1" role="doc-footnote">Outside the spine.</aside></body></html>')
                book.writestr('notes/appendix.xhtml', '<html><body><p id="n1">A legacy unlabelled note block.</p></body></html>')
                book.writestr('art/harbor.png', png(6, 6))
                book.writestr('art/oversize.png', png(6, 6) + bytes(512 * 1024))
                book.writestr('art/broken.png', png(6, 6) + bytes(128 * 1024), compress_type=zipfile.ZIP_STORED)
                broken_offsets = [(book.getinfo(name).header_offset, offset) for name, offset in
                                  (('styles/broken.css', 20), ('art/broken.png', 96 * 1024))]
            with fixture.open('r+b') as raw:
                for broken_offset, damage in broken_offsets:
                    raw.seek(broken_offset + 26)
                    name_len, extra_len = struct.unpack('<HH', raw.read(4))
                    raw.seek(name_len + extra_len + damage, os.SEEK_CUR)
                    raw.write(b'q')
            subprocess.run([str(exe), str(fixture), 'identity-links'], cwd=ROOT, check=True)
            comic = work / 'identity-comic.epub'
            small = '<img src="small.png"/>'
            large = '<img src="large.png"/>'
            with zipfile.ZipFile(comic, 'w', compression=zipfile.ZIP_DEFLATED) as book:
                book.writestr('META-INF/container.xml', '<container><rootfiles><rootfile full-path="book.opf"/></rootfiles></container>')
                parts = [small, '<p>' + large + '</p>', small.replace('/>', ' width="4"/>'),
                         '<p style="text-align:center">' + small + '</p>', '<p>Caption</p>' + small,
                         small.replace('small.png', 'missing.png')]
                manifest = ''.join(f'<item id="p{i}" href="{i}.xhtml" media-type="application/xhtml+xml"/>' for i in range(len(parts)))
                spine = ''.join(f'<itemref idref="p{i}"/>' for i in range(len(parts)))
                book.writestr('book.opf', '<package><metadata><meta name="book-type" content="comic"/></metadata>'
                              f'<manifest>{manifest}</manifest><spine>{spine}</spine></package>')
                for i, part in enumerate(parts):
                    book.writestr(f'{i}.xhtml', '<html><body>' + part + '</body></html>')
                book.writestr('small.png', png(6, 11))
                large_png = png(520, 400)
                book.writestr('large.png', large_png[:-12] + chunk(b'paDd', bytes(128 * 1024)) + large_png[-12:])
            subprocess.run([str(exe), str(comic), 'identity-comic'], cwd=ROOT, check=True)
            return
        if args.identity:
            fixture = work / 'prose-identity.epub'
            with zipfile.ZipFile(fixture, 'w', compression=zipfile.ZIP_DEFLATED) as book:
                book.writestr('META-INF/container.xml', '<container><rootfiles><rootfile full-path="book.opf"/></rootfiles></container>')
                book.writestr('book.opf', '<package><manifest><item id="body" href="a.xhtml" media-type="application/xhtml+xml"/>'
                              '<item id="title" href="b.xhtml" media-type="application/xhtml+xml"/>'
                              '<item id="numbered" href="c.xhtml" media-type="application/xhtml+xml"/></manifest>'
                              '<spine><itemref idref="body"/><itemref idref="title"/><itemref idref="numbered"/></spine></package>')
                book.writestr('a.xhtml', '<html><body>' + ''.join(
                    f'<p id="p{i:03}">{i:03} The café &amp; its courtyard open before dawn.' +
                    ('<br/>' if i == 57 else ' ') + 'A quiet street is full of beautiful moments and friendly faces.</p>'
                    for i in range(100)) + '</body></html>')
                book.writestr('b.xhtml', '<html><body><h1>Chapter 1</h1><p>The authored heading is not pure prose.</p></body></html>')
                book.writestr('c.xhtml', '<html><body><p>Quiet prologue.<br/>Chapter <em>2</em></p>'
                              '<p>The numbered title has no heading tag.</p></body></html>')
            subprocess.run([str(exe), str(fixture), 'identity'], cwd=ROOT, check=True)
            comment = '<!--' + 'quiet' * 980 + '-->'
            body = ''.join(comment + f'<p>{i:02d} The café &amp; <em>quiet</em> harbor sends a new letter.</p>'
                           for i in range(14)) + '<p id="target">The exact last paragraph.</p>'
            for suffix in ('epub', 'mobi', 'azw3'):
                fixture = work / f'streamed-proof.{suffix}'
                if suffix == 'epub':
                    make_long_compat_epub(fixture, body)
                elif suffix == 'mobi':
                    make_mobi(fixture, extra=0, raw=('<html><body>' + body + '</body></html>').encode(), chunk=253)
                else:
                    make_kf8(fixture, extra=0, paired_body=body.encode())
                subprocess.run([str(exe), str(fixture), 'streaming-identity'], cwd=ROOT, check=True)
            return
        if args.dense_admission:
            fixture = work / 'dense-admission.epub'
            make_dense_admission_epub(fixture)
            oversized = work / 'oversized-admission.epub'
            make_dense_admission_epub(oversized, oversized=True)
            legacy = work / 'dense-admission.mobi'
            kindle = work / 'dense-admission.azw3'
            # <br> 走旧块表，但不会触发 MOBI 的 96 KiB 前安全切章。
            # Breaks fill the flat table without triggering a safe MOBI split before 96 KiB.
            kindle_body = b'<p>Opening line.</p>' + b'<br>x' * 16500 + b'<p id="end">Exact ending.</p>'
            make_mobi(legacy, raw=b'<html><body>' + kindle_body + b'</body></html>', chunk=4096)
            make_kf8(kindle, paired_body=kindle_body)
            for book in (fixture, legacy, kindle, oversized):
                subprocess.run([str(exe), str(book), 'dense-admission'], cwd=ROOT, check=True)
            emergency = work / 'oversized-emergency.epub'
            make_dense_admission_epub(emergency, oversized=True, emergency=True)
            subprocess.run([str(exe), str(emergency), 'oversized-emergency'], cwd=ROOT, check=True)
            comic = work / 'oversized-comic.epub'
            make_dense_admission_epub(comic, oversized=True, comic=True)
            subprocess.run([str(exe), str(comic), 'oversized-comic'], cwd=ROOT, check=True)
            return
        if args.hybrid_pressure:
            rows = [f'Harbor {i:02d} opens with a lantern, a letter and a line of text.'.encode() for i in range(170)]
            for illustrated in (False, True):
                mode = 'hybrid-art-pressure' if illustrated else 'hybrid-pressure'
                fixture = work / f'{mode}.mobi'
                old, new, payload = [], [], []
                for i, row in enumerate(rows):
                    old.append(b'<p>' + row + b'</p>')
                    new.append(b'<p><em>' + row[:9] + b'</em>' + row[9:] + b'</p>')
                    if illustrated and i % 9 == 8 and len(payload) < 18:
                        payload.append(png(12 + len(payload), 24 + len(payload)))
                        record = 5 + len(payload)
                        digit = '0123456789ABCDEFGHIJKLMNOPQRSTUV'[record]
                        old.append(f'<img recindex="{record}"/>'.encode())
                        new.append(f'<img src="kindle:embed:000{digit}?mime=image/png"/>'.encode())
                make_kf8(fixture, extra=0, hybrid=True, paired_body=b''.join(new), legacy_body=b''.join(old), extra_media=payload)
                subprocess.run([str(exe), str(fixture), mode], cwd=ROOT, check=True)
                if illustrated:
                    reordered = b''.join(new).replace(b'embed:0006?', b'embed:XXXX?').replace(
                        b'embed:0007?', b'embed:0006?').replace(b'embed:XXXX?', b'embed:0007?')
                    wrong = work / 'hybrid-reordered-art.mobi'
                    make_kf8(wrong, extra=0, hybrid=True, paired_body=reordered,
                             legacy_body=b''.join(old), extra_media=payload)
                    subprocess.run([str(exe), str(wrong), 'hybrid-reordered-art'], cwd=ROOT, check=True)
            fallback = work / 'hybrid-proof-fallback.mobi'
            unsupported = b'<p>The harbor is still readable.</p><object></object>'
            make_kf8(fallback, extra=0, hybrid=True, paired_body=unsupported, legacy_body=unsupported)
            subprocess.run([str(exe), str(fallback), 'palm-proof-fallback'], cwd=ROOT, check=True)
            return
        if args.palmdoc_pressure:
            row = b'Literal <tag> &amp; Caf\xe9 \x80; the harbor receives the letter.\r\n'
            raw = (row * (92 * 1024 // len(row))) + row[:8]
            parts = [raw[i:i+4096] for i in range(0, len(raw), 4096)]
            for compression in (1, 2):
                fixture = work / f'plain-{compression}.mobi'
                make_palmdoc(fixture, compression, parts)
                subprocess.run([str(exe), str(fixture), 'palmdoc-pressure'], cwd=ROOT, check=True)
            broken = work / 'plain-nul.mobi'
            make_palmdoc(broken, 1, [*parts, b'A' * 4096, b'B' * 4096, b'Tail!'])
            subprocess.run([str(exe), str(broken), 'palmdoc-nul'], cwd=ROOT, check=True)
            txt = work / 'plain-gbk-toc.txt'
            txt.write_bytes(('中文\r\n8.第1章\r\n' + '中文海港收到第一封信。\r\n' * 100 + '9.第2章').encode('gbk'))
            subprocess.run([str(exe), str(txt), 'txt-toc'], cwd=ROOT, check=True)
            return
        if args.fragmented_layout:
            fixture = work / 'fragmented-layout.epub'
            make_fragmented_layout_epub(fixture)
            subprocess.run([str(exe), str(fixture), 'fragmented-layout'], cwd=ROOT, check=True)
            recovery = work / 'fragmented-recovery.epub'
            make_fragmented_recovery_epub(recovery)
            subprocess.run([str(exe), str(recovery), 'fragmented-recovery'], cwd=ROOT, check=True)
            return
        if args.slice_reflow or args.cold_history:
            if args.slice_reflow:
                fixture = work / 'slice-reflow.epub'
                make_long_compat_epub(fixture, long_compat_paragraphs(), embedded=True, extra_chapter=True)
                subprocess.run([str(exe), str(fixture), 'slice-reflow'], cwd=ROOT, check=True)
            for suffix in ('epub','azw3'):
                history = work / f'slice-history.{suffix}'
                paragraphs = long_compat_paragraphs()
                if suffix == 'epub':
                    make_long_compat_epub(history, paragraphs)
                else:
                    make_kf8(history, extra=0, paired_body=paragraphs.encode())
                mode = 'streamed-history' if args.cold_history else 'slice-history'
                subprocess.run([str(exe), str(history), mode], cwd=ROOT, check=True)
            if not args.cold_history:
                return
            links = ('<p>First <a href="#p700">Look <em>ahead</em></a> or '
                     '<a href="#p500">Look <em>ahead</em></a> now.</p>' + long_compat_paragraphs() +
                     '<p>Last <a href="#p0">look back</a>.</p>')
            for reject in (False, True):
                fixture = work / f'streamed-links-{reject}.epub'
                # An escaped URI can retain the same visible text but is outside the verified href subset.
                source = links.replace('href="#p0"', 'href="#p&#48;"') if reject else links
                make_long_compat_epub(fixture, source)
                subprocess.run([str(exe), str(fixture), 'streamed-links-reject' if reject else 'streamed-links'], cwd=ROOT, check=True)
            notes = ('<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops"><body>'
                     '<aside id="one" epub:type="footnote"><p>An annotated harbor lighthouse.</p></aside>'
                     '<aside id="two" role="doc-footnote"><p>A different account of a distant river.</p></aside>'
                     '</body></html>')
            for reject in (False, True):
                marks = ('<p>Read <a epub:type="noteref" href="notes.xhtml#one">[1]</a> and '
                         '<a role="doc-noteref" href="notes.xhtml#two">[1]</a>.</p>')
                if reject:
                    # Even a valid raster is not ordinary linked art: the legacy icon can synthesize bytes.
                    marks = marks.replace('>[1]</a>', '><img src="note.png"/></a>', 1)
                fixture = work / f'streamed-notes-{reject}.epub'
                make_long_compat_epub(fixture, marks + long_compat_paragraphs(), notes=notes, note_icon=reject)
                subprocess.run([str(exe), str(fixture), 'streamed-notes-reject' if reject else 'streamed-notes'], cwd=ROOT, check=True)
            art = links.replace(' now.</p>', ' now.</p><p><img src="map.png"/></p>', 1)
            art = art.replace('<p>Last ', '<p>Map: <a href="#p0"><img src="note.png"/></a></p><p>Last ', 1)
            base_art = work / 'streamed-art-base.epub'
            make_long_compat_epub(base_art, art)
            for reject in (False, True):
                fixture = work / f'streamed-art-{reject}.epub'
                second = png(41, 53)
                with zipfile.ZipFile(base_art) as base, zipfile.ZipFile(fixture, 'w') as book:
                    for item in base.infolist():
                        payload = base.read(item)
                        if item.filename == 'package.opf':
                            payload = payload.replace(b'</manifest>', b'<item id="map" href="map.png" media-type="image/png"/>'
                                                      b'<item id="note" href="note.png" media-type="image/png"/></manifest>')
                        book.writestr(item, payload)
                    book.writestr('map.png', png(23, 29))
                    book.writestr('note.png', second)
                if reject:
                    # Header and dimensions remain parseable; only a complete resource check can catch this.
                    payload = fixture.read_bytes()
                    assert payload.count(second) == 1
                    fixture.write_bytes(payload.replace(second, second[:-13] + bytes([second[-13] ^ 1]) + second[-12:]))
                subprocess.run([str(exe), str(fixture), 'streamed-art-reject' if reject else 'streamed-art'], cwd=ROOT, check=True)
            mobi = work / 'slice-history.mobi'
            paragraphs = ''.join(f'<span id="p{i}">{i}: {LONG_COMPAT_LINE}</span><br/>' for i in range(280))
            wrapper = b'<html><body>'
            label = b'Plain paragraph promoted by TOC'
            raw = wrapper + b'<span>' + label + b'</span><br/>' + paragraphs.encode() + b'</body></html>'
            make_mobi(mobi, raw=raw, chunk=4093)
            subprocess.run([str(exe), str(mobi), 'streamed-history'], cwd=ROOT, check=True)
            ncx = make_indx([(1, 1, 1, 0), (3, 1, 2, 0), (0, 0, 0, 1)], 1,
                            [(b'0', b'\x03', [vwi_fwd(len(wrapper)), vwi_fwd(0)])], [label])
            heading = work / 'slice-history-heading.mobi'
            make_mobi(heading, raw=wrapper + b'<p>' + label + b'</p><p>A short body.</p></body></html>', ncx=ncx, chunk=4093)
            subprocess.run([str(exe), str(heading), 'streamed-heading'], cwd=ROOT, check=True)
            medium = work / 'medium-history.epub'
            make_long_compat_epub(medium, long_compat_paragraphs(451))
            subprocess.run([str(exe), str(medium), 'streamed-medium'], cwd=ROOT, check=True)
            # Exercise real record cuts on both encodings, not an inflated single chapter.
            for cp1252, reject in ((False, False), (True, False), (False, True)):
                codec = 'cp1252' if cp1252 else 'utf-8'
                line = ('Café &amp; coût € inter<em>na</em>tional. ' * 21) if cp1252 else LONG_COMPAT_LINE
                rows = [f'<p id="row{i}">{i}: {line}</p>' for i in range(315)]
                # The first CP1252 chapter ends at an authored marker; ordinary size cuts end at </p>.
                if cp1252:
                    rows[100] += '<mbp:pagebreak/>'
                if reject:
                    rows[-1] += '</div>'
                cut = work / f'segmented-{codec}-{reject}.mobi'
                make_mobi(cut, encoding=1252 if cp1252 else 65001,
                          raw=('<html><body>' + ''.join(rows) + '</body></html>').encode(codec), chunk=4093)
                mode = 'segmented-reject' if reject else 'segmented-mobi'
                subprocess.run([str(exe), str(cut), mode], cwd=ROOT, check=True)
            for variant in ('utf8', 'cp1252', 'bad-index', 'bad-raster', 'short-record'):
                codec = 'cp1252' if variant == 'cp1252' else 'utf-8'
                line = ('Café &amp; côte € inter<em>na</em>tional. ' * 21) if codec == 'cp1252' else LONG_COMPAT_LINE
                paragraphs = [f'<p id="p{i}">{i}: {line}</p>' for i in range(315)]
                index = 99 if variant == 'bad-index' else 2
                body = '<html><body><img recindex=0001>' + ''.join(paragraphs[:74]) + f'<img recindex="{index:04d}"/>'
                body += ''.join(paragraphs[74:]) + '</body></html>'
                fixture = work / f'palm-raster-{variant}.mobi'
                def corrupt_record(blob, _):
                    # 只损坏第二张实际插图，不改正文或记录表。
                    # Damage only the second actual asset, not the markup or record table.
                    picture = png(53, 71)
                    offset = blob.find(picture)
                    assert offset >= 0 and blob.find(picture, offset+1) < 0
                    blob[offset] = 0
                make_mobi(fixture, raw=body.encode(codec), encoding=1252 if codec == 'cp1252' else 65001,
                          chunk=4093, mutate=corrupt_record if variant == 'bad-raster' else None)
                subprocess.run([str(exe), str(fixture), 'palm-raster-' + variant], cwd=ROOT, check=True)
            for codec, variant in (('utf-8', 'valid'), ('cp1252', 'valid'), ('utf-8', 'compact'),
                                   ('cp1252', 'compact'), ('utf-8', 'inside'),
                                   ('utf-8', 'continuation'), ('utf-8', 'dangling'), ('utf-8', 'mixed-attr')):
                compact = variant == 'compact'
                line = 'Café &amp; coût € and a quiet lantern at the harbor. ' * (3 if compact else 14)
                rows_link = ''.join(f'<p>Harbor position {i:03}: {line}</p>' for i in range(6 if compact else 80))
                open_links = ('<html><body><p>See <a filepos="LOCAL00000">Look ahead</a> and '
                              '<a filepos=CROSS00000>Look ahead</a>, then <a filepos="NOTES00000">[1]</a>.</p>')
                source = (open_links + rows_link + '<p id="local">The local destination.</p><mbp:pagebreak/>'
                          + rows_link + '<p id="remote">The remote destination.</p>'
                          + '<p id="note">A brief explanation.</p></body></html>').encode(codec)
                if variant == 'mixed-attr':
                    source = source.replace(b'<a filepos=', b'<a hidden filepos=', 1)
                for idx, (placeholder, tag) in enumerate(((b'LOCAL00000', b'<p id="local"'),
                                                         (b'CROSS00000', b'<p id="remote"'),
                                                         (b'NOTES00000', b'<p id="note"'))):
                    position = source.index(tag)
                    if idx == 1 and variant == 'inside':
                        position = source.rindex(b'&amp;', 0, position) + 3
                    if idx == 1 and variant == 'continuation':
                        position = source.rindex(b'\xc3\xa9', 0, position) + 1
                    if idx == 1 and variant == 'dangling':
                        position = len(source) + 923
                    source = source.replace(placeholder, f'{position:010d}'.encode(), 1)
                linked = work / f'palm-filepos-{codec}-{variant}.mobi'
                make_mobi(linked, raw=source, compression=1, encoding=1252 if codec == 'cp1252' else 65001, chunk=4093)
                mode = 'palm-filepos' if variant == 'valid' else 'palm-filepos-compact' if compact else 'palm-filepos-reject'
                subprocess.run([str(exe), str(linked), mode], cwd=ROOT, check=True)
            corrupt = work / 'segmented-corrupt.mobi'
            rows[-10] = rows[-10].replace('<p ', '<p lang="en-MOGO-DIAGNOSTIC" ', 1)
            rows[-1] = rows[-1].removesuffix('</div>')
            make_mobi(corrupt, compression=1, raw=('<html><body>' + ''.join(rows) + '</body></html>').encode(), chunk=4093)
            subprocess.run([str(exe), str(corrupt), 'segmented-corrupt'], cwd=ROOT, check=True)
            return
        if args.art_pressure or args.authored_art_pressure:
            fixture = work / 'art-pressure.epub'
            make_art_pressure_fixture(fixture, authored=args.authored_art_pressure)
            subprocess.run([str(exe), str(fixture), *(['authored'] if args.authored_art_pressure else [])], cwd=ROOT, check=True)
            return
        if args.admitted_replay:
            for authored in (False, True):
                fixture = work / f'admitted-replay-{authored}.epub'
                text = flat_gallery_prose(links=True)
                with zipfile.ZipFile(fixture, 'w', compression=zipfile.ZIP_DEFLATED) as book:
                    book.writestr('mimetype', 'application/epub+zip', compress_type=zipfile.ZIP_STORED)
                    book.writestr('META-INF/container.xml', '<container><rootfiles><rootfile full-path="package.opf"/></rootfiles></container>')
                    css_item = '<item id="s" href="book.css" media-type="text/css"/>' if authored else ''
                    book.writestr('package.opf', '<package><manifest><item id="p" href="flat.xhtml" media-type="application/xhtml+xml"/>' +
                                  css_item + '</manifest><spine><itemref idref="p"/></spine></package>')
                    if authored:
                        end = text.index('</svg>') + len('</svg>')
                        text = '<html><head><link rel="stylesheet" href="book.css"/></head><body>' + text[end:]
                        book.writestr('book.css', 'p { margin-top: 0.3em; text-align: right; } a { font-weight: bold; }')
                    book.writestr('flat.xhtml', text)
                subprocess.run([str(exe), str(fixture), 'admitted-author' if authored else 'admitted-replay'], cwd=ROOT, check=True)
            return
        # 独立字库加尾部填充跨过 4 MiB，不随仓库分发大测试字体。/ Pad a real face past 4 MiB without shipping a large fixture.
        fixture = work / 'late-face.epub'
        with zipfile.ZipFile(fixture, 'w', compression=zipfile.ZIP_DEFLATED) as book:
            book.writestr('META-INF/container.xml', '<container><rootfiles><rootfile full-path="package.opf"/></rootfiles></container>')
            book.writestr('package.opf', '<package><manifest><item id="body" href="body.xhtml" media-type="application/xhtml+xml"/>'
                          '</manifest><spine><itemref idref="body"/></spine></package>')
            book.writestr('body.xhtml', '<html><head><link rel="stylesheet" href="book.css"/></head><body>'
                          '<p class="badge">A12 B34</p><p>◆　────　◇　────　◆</p></body></html>')
            book.writestr('book.css', '@font-face{font-family:LateFace;src:url(face.ttf)}' +
                          ''.join(f'.unused{i}{{text-align:left}}' for i in range(90)) + '.badge{font-family:LateFace}')
            book.writestr('face.ttf', (ROOT / 'main/assets/clock-font/ChakraPetch-Bold.ttf').read_bytes() + bytes(4 * 1024 * 1024))
        subprocess.run([str(exe), str(fixture), 'chunked-face'], cwd=ROOT, check=True)
        fixture = work / 'native-adapter.epub'
        with zipfile.ZipFile(fixture, 'w', compression=zipfile.ZIP_DEFLATED) as book:
            book.writestr('mimetype', 'application/epub+zip', compress_type=zipfile.ZIP_STORED)
            book.writestr('META-INF/container.xml', '<container><rootfiles><rootfile full-path="package.opf"/></rootfiles></container>')
            book.writestr('package.opf', '<package><manifest><item id="body" href="body.xhtml" media-type="application/xhtml+xml"/>'
                          '<item id="bom" href="bom.xhtml" media-type="application/xhtml+xml"/>'
                          '<item id="flat" href="flat.xhtml" media-type="application/xhtml+xml"/>'
                          '<item id="styled" href="styled.xhtml" media-type="application/xhtml+xml"/>'
                          '<item id="heading" href="heading.xhtml" media-type="application/xhtml+xml"/>'
                          '<item id="headingonly" href="heading-only.xhtml" media-type="application/xhtml+xml"/>'
                          '<item id="fallback-art" href="fallback-art.xhtml" media-type="application/xhtml+xml"/>'
                          '<item id="fallback-art-only" href="fallback-art-only.xhtml" media-type="application/xhtml+xml"/>'
                          '<item id="fallback-art-title" href="fallback-art-title.xhtml" media-type="application/xhtml+xml"/>'
                          '<item id="fallback-links" href="fallback-links.xhtml" media-type="application/xhtml+xml"/>'
                          '<item id="fallback-face" href="fallback-face.xhtml" media-type="application/xhtml+xml"/>'
                          '<item id="fallback-front" href="fallback-front.xhtml" media-type="application/xhtml+xml"/>'
                          '<item id="fallback-art-front" href="fallback-art-front.xhtml" media-type="application/xhtml+xml"/>'
                          '<item id="fallback-linked-raster" href="fallback-linked-raster.xhtml" media-type="application/xhtml+xml"/>'
                          '<item id="authored-linked-raster" href="authored-linked-raster.xhtml" media-type="application/xhtml+xml"/>'
                          '<item id="folded-link" href="folded-link.xhtml" media-type="application/xhtml+xml"/>'
                          '<item id="pressure-authored" href="pressure-authored.xhtml" media-type="application/xhtml+xml"/>'
                          '<item id="pressure-projected" href="pressure-projected.xhtml" media-type="application/xhtml+xml"/>'
                          '<item id="pressure-authored-art" href="pressure-authored-art.xhtml" media-type="application/xhtml+xml"/>'
                          '<item id="pressure-projected-art" href="pressure-projected-art.xhtml" media-type="application/xhtml+xml"/>'
                          '<item id="title-note" href="title-note.xhtml" media-type="application/xhtml+xml"/>'
                          '<item id="fixture-style" href="legacy-face.css" media-type="text/css"/>'
                          '<item id="fixture-face" href="fixture.ttf" media-type="font/ttf"/>'
                          '<item id="art" href="illustration.png" media-type="image/png"/></manifest>'
                          '<spine><itemref idref="body"/><itemref idref="bom"/><itemref idref="flat"/>'
                          '<itemref idref="styled"/><itemref idref="heading"/><itemref idref="headingonly"/>'
                          '<itemref idref="fallback-art"/><itemref idref="fallback-art-only"/>'
                          '<itemref idref="fallback-art-title"/><itemref idref="fallback-links"/>'
                          '<itemref idref="fallback-face"/><itemref idref="fallback-front"/>'
                          '<itemref idref="fallback-art-front"/><itemref idref="fallback-linked-raster"/>'
                          '<itemref idref="authored-linked-raster"/><itemref idref="folded-link"/><itemref idref="pressure-projected"/><itemref idref="pressure-authored"/><itemref idref="pressure-authored-art"/><itemref idref="pressure-projected-art"/>'
                          '<itemref idref="title-note"/></spine></package>')
            chapter = '<html><body><p>A genuine EPUB chapter with <em>styled</em> text.</p></body></html>'
            illustrated = chapter.replace('<body>', '<body><p><img src="illustration.png" alt=""/></p>')
            book.writestr('body.xhtml', illustrated)
            book.writestr('illustration.png', b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', 73, 48, 8, 0, 0, 0, 0))
                          + chunk(b'IDAT', zlib.compress((b'\0' + bytes(range(73))) * 48)) + chunk(b'IEND', b''))
            book.writestr('bom.xhtml', '\ufeff' + chapter)
            book.writestr('flat.xhtml', flat_gallery_prose())
            book.writestr('styled.xhtml', '<html><body><svg xmlns="http://www.w3.org/2000/svg">'
                          '<path d="M 1 2 L 3 4"/></svg><p>开头</p>'
                          '<p style="text-align:center;margin-top:1em;margin-bottom:.5em">中间</p>'
                          '<p style="text-align:right;margin-top:.25em">末端</p>'
                          '<p style="text-indent:2em">　正文</p>'
                          + '<p>重复段落测试正文继续阅读</p>' * 64 + '</body></html>')
            heading = ('<html><body><svg xmlns="http://www.w3.org/2000/svg">'
                       '<path d="M 1 2 L 3 4"/></svg><h2>第一章 旧章题</h2>')
            rows = ('<p style="margin-top:1em;margin-bottom:.5em">'
                    '港口 来信。The harbor sends <a href="#last">a second letter</a> during the morning. '
                    '沿岸渔船继续停靠。A third letter is on its way to the harbor. '
                    '白纸上留下了新墨迹。The remaining letters may arrive before the next tide.</p>')
            book.writestr('pressure-projected.xhtml', '<html><body><svg xmlns="http://www.w3.org/2000/svg">'
                          '<path d="M 1 2 L 3 4"/></svg>' + rows * 512
                          + '<p id="last">来信的最后一页。</p></body></html>')
            book.writestr('pressure-authored.xhtml', '<html><body><h2 id="first">Port letters</h2>'
                          + rows * 512 + '<p id="last">来信的最后一页。</p></body></html>')
            art = '<p><img src="illustration.png" alt=""/></p>'
            illustrated = '<h2 id="first">Port letters</h2>' + rows * 3 + art + rows * 497 + art + rows * 12
            end = '<p id="last">来信的最后一页。</p></body></html>'
            book.writestr('pressure-authored-art.xhtml', '<html><body>' + illustrated + end)
            book.writestr('pressure-projected-art.xhtml', '<html><body><svg xmlns="http://www.w3.org/2000/svg">'
                          '<path d="M 1 2 L 3 4"/></svg>' + illustrated + end)
            book.writestr('heading.xhtml', heading + '<p>段落正文可继续阅读。</p>' * 40 + '</body></html>')
            book.writestr('heading-only.xhtml', heading.replace('第一章 ', '<span>第一章</span><br/>') + '</body></html>')
            book.writestr('title-note.xhtml', heading.replace('</h2>', '<a epub:type="noteref" href="#fn12">'
                          '<img src="illustration.png"/></a></h2>')
                          + '<p>标题脚注之后的正文</p><p id="fn12">原书题头脚注。</p></body></html>')
            book.writestr('folded-link.xhtml', heading.replace('旧章题', '<a href="#dest">旧章题</a>')
                          + '<p><a href="#dest">正文链接</a>和普通字</p><p id="dest">目标段落。</p></body></html>')
            art = ('<html><body><svg xmlns="http://www.w3.org/2000/svg">'
                   '<path d="M 1 2 L 3 4"/></svg><p><img src="illustration.png"/></p>')
            book.writestr('fallback-art.xhtml', art + '<p>首图正文</p>'
                          '<p><img src="illustration.png"/></p><p>第二段正文</p></body></html>')
            book.writestr('fallback-art-only.xhtml', art + '</body></html>')
            book.writestr('fallback-art-title.xhtml', art + '<h2>第一章 旧章题</h2><p>延后题头正文</p></body></html>')
            book.writestr('fallback-links.xhtml', '<html><body><svg xmlns="http://www.w3.org/2000/svg">'
                          '<path d="M 1 2 L 3 4"/></svg>'
                          '<p>普通字<a href="#fn12">双行标记甲<br/>双行标记乙</a>尾字</p>'
                          '<p>再读<a epub:type="noteref" href="#fn12"><img src="illustration.png"/></a>页内链接</p>'
                          '<p id="fn12">可靠本章注释</p></body></html>')
            book.writestr('fixture.ttf', (ROOT / 'main/assets/clock-font/ChakraPetch-Bold.ttf').read_bytes())
            book.writestr('legacy-face.css', '@font-face{font-family:ChapterFixture;src:url(fixture.ttf)}'
                          '.fixture{font-family:ChapterFixture}')
            book.writestr('fallback-face.xhtml', '<html><head><link rel="stylesheet" href="legacy-face.css"/></head>'
                          '<body><svg xmlns="http://www.w3.org/2000/svg"><path d="M 1 2 L 3 4"/></svg>'
                          '<p>Plain <a href="#fn12">text <span class="fixture">Wide words</span> tail</a> done.</p>'
                          '<p id="fn12">Local reference.</p></body></html>')
            front = '<nav epub:type="toc"><p>书前目录</p></nav><h2>第一章 旧章题</h2><p>真正的正文</p></body></html>'
            book.writestr('fallback-front.xhtml', art.removesuffix('<p><img src="illustration.png"/></p>') + front)
            book.writestr('fallback-art-front.xhtml', art + front)
            raster_link = ('<p>开头 <a href="#destination">前字<img src="illustration.png"/>后字</a> 尾字</p>'
                           '<p><a href="body.xhtml"><img src="illustration.png"/></a></p>'
                           '<p><img src="illustration.png"/></p><p id="destination">确定的落点</p>')
            book.writestr('fallback-linked-raster.xhtml', '<html><body>'
                          '<svg xmlns="http://www.w3.org/2000/svg"><path d="M 1 2 L 3 4"/></svg>'
                          + raster_link + '</body></html>')
            book.writestr('authored-linked-raster.xhtml', '<html><body>' + raster_link + '</body></html>')
        legacy = b'<p>Alpha tide comes in.</p><p>Other notes stay still.</p>'
        paired = b'<p><em>Alpha tide</em> comes in.</p><p>Other notes stay still.</p>'
        hybrids = []
        for name, body in (('paired.mobi', paired), ('different.mobi', paired.replace(b'tide', b'time')),
                           ('with-link.mobi', paired.replace(b'<em>', b'<a href="#other"><em>').replace(b'</em>', b'</em></a>')),
                           ('wrong-boundaries.mobi', paired.replace(b'Alpha tide', b'Alphatide')),
                           ('paired.azw3', paired), ('pure.mobi', paired)):
            path = work / name
            make_kf8(path, extra=0, hybrid=name != 'pure.mobi', paired_body=body, legacy_body=legacy)
            hybrids.append(path)
        split = work / 'different-spine.mobi'
        make_kf8(split, extra=0, hybrid=True, legacy_body=legacy)
        blocked = work / 'unusable-kf8.mobi'

        def block_kf8(data, start):
            second_header = data.index(b'BOUNDARY', start) + len(b'BOUNDARY')
            struct.pack_into('>H', data, second_header + 12, 1)

        make_kf8(blocked, extra=0, hybrid=True, legacy_body=legacy, paired_body=paired, mutate=block_kf8)
        old_art = legacy.replace(b'<p>Other', b'<img recindex="1"/><p>Other')
        art = b'<img src="kindle:embed:0001?mime=image/png"/>'
        shared = paired.replace(b'<p>Other', art + b'<p>Other')
        images = []
        for name, body, hybrid in (
            ('shared-art.mobi', shared, True),
            ('different-record.mobi', shared.replace(b'0001?mime=image/png', b'0002?mime=image/jpeg'), True),
            ('moved-art.mobi', paired + art, True),
            ('pure-art.azw3', shared, False),
        ):
            path = work / name
            make_kf8(path, extra=0, hybrid=hybrid, paired_body=body, legacy_body=old_art)
            images.append(path)
        old_link = (b'<p>Alpha <a href="#dest">tide</a> comes in.</p>'
                    b'<p id="dest">Other notes stay still.</p><p>More follows here.</p>')
        rich_link = old_link.replace(b'>tide</a>', b'><em>tide</em></a>')
        local_links = []
        for name, body in (
            ('local-link.mobi', rich_link),
            ('local-note.mobi', rich_link.replace(b'href="#dest"', b'epub:type="noteref" href="#dest"')
             .replace(b'id="dest"', b'epub:type="footnote" id="dest"')),
            ('moved-link.mobi', rich_link.replace(b'Alpha <a href="#dest"><em>tide</em></a>',
                                                  b'<a href="#dest">Alpha</a> <em>tide</em>')),
            ('moved-target.mobi', rich_link.replace(b' id="dest"', b'').replace(b'<p>More', b'<p id="dest">More')),
            ('hidden-link.mobi', rich_link.replace(b'href="#dest"', b'style="display:none" href="#dest"')),
            ('opaque-link.mobi', rich_link.replace(b'href="#dest"', b'href="kindle:pos:fid:0000:off:0000000000"')),
        ):
            path = work / name
            make_kf8(path, extra=0, hybrid=True, paired_body=body, legacy_body=old_link)
            local_links.append(path)
        raw_old = old_link.replace(b'href="#dest"', b'filepos="0000000000"')
        old_offset = raw_old.index(b'<p id="dest">')
        raw_old = raw_old.replace(b'0000000000', f'{old_offset:010d}'.encode())
        raw_new = rich_link.replace(b'href="#dest"', b'href="kindle:pos:fid:0000:off:##########"')
        raw_mark = raw_new.index(b'<p id="dest">')
        for name, mark, semantic in (
            ('real-pos-jump.mobi', raw_mark, False), ('real-pos-note.mobi', raw_mark, True),
            ('wrong-real-pos.mobi', raw_mark + 1, False),
        ):
            body = raw_new
            if semantic:
                body = body.replace(b'<a href=', b'<a epub:type="noteref" href=')
                body = body.replace(b'<p id="dest"', b'<p epub:type="footnote" id="dest"')
                mark = body.index(b'<p epub:type="footnote" id="dest">')
            alphabet = '0123456789ABCDEFGHIJKLMNOPQRSTUV'
            tag = ''.join(alphabet[(mark >> (5*i)) & 31] for i in reversed(range(10)))
            path = work / name
            make_kf8(path, extra=0, hybrid=True, paired_body=body.replace(b'##########', tag.encode()), legacy_body=raw_old)
            local_links.append(path)
        shifted = []
        preface = b'<h1>Unmatched prefatory material.</h1>'
        note = rich_link.replace(b'href="#dest"', b'epub:type="noteref" href="#dest"')
        note = note.replace(b'id="dest"', b'epub:type="footnote" id="dest"')
        for name, first in (('shifted-spine.mobi', preface), ('ambiguous-spine.mobi', rich_link)):
            path = work / name
            make_kf8(path, extra=0, hybrid=True, paired_spine=(first, note), legacy_body=old_link)
            shifted.append(path)
        grouped = []
        a = b'<p>Alpha tide comes in.</p>'
        b = b'<p>Others stay still.</p>'
        c = b'<p>Third chapter sentence.</p>'
        d = b'<p>Delta has five words now.</p>'
        e = b'<p>Echo ends it all.</p>'
        for name, spine, legacy_flat in (
                ('group-two', (preface, a, b), a+b),
                ('group-four', (a, b, c, d), a+b+c+d),
                ('group-incomplete', (a, preface, b), a+b),
                ('group-duplicate', (a, b, a, b), a+b),
                ('group-with-single', (a, b, a+b), a+b),
                ('group-inline-seam', (b'<p>Alpha tide</p>', b'<p>comes in.</p>'), a),
                ('group-link', (a, b.replace(b'Others', b'<a href="#anything">Others</a>')), a+b),
                ('group-image', (a, b+art), a+b),
                ('group-oversize-count', (a, b, c, d, e), a+b+c+d+e),
                ('group-hidden', (a, b.replace(b'<p>', b'<p style="display:none">')), a+b),
        ):
            path = work / (name+'.mobi')
            make_kf8(path, extra=0, hybrid=True, paired_spine=spine, legacy_body=legacy_flat)
            grouped.append(path)
        group_links = []
        group_a = b'<p><a id="origin" filepos="##########">Alpha</a> tide comes in.</p>'
        group_b = (b'<p id="dest">Other notes stay still. <a filepos="@@@@@@@@@@">back</a></p>'
                   b'<p id="wrong">A second paragraph follows.</p>')
        old_origin = group_a.index(b'<a id="origin"')
        base = b'kindle:pos:fid:%04d:off:'
        alphabet = '0123456789ABCDEFGHIJKLMNOPQRSTUV'

        def locator(fid, mark):
            return (base % fid) + ''.join(alphabet[(mark >> (5*i)) & 31] for i in reversed(range(10))).encode()

        for name, semantic, invalid in (
                ('group-pos-jump', False, ''), ('group-pos-note', True, ''),
                ('group-pos-wrong', False, 'wrong'), ('group-pos-outside', False, 'outside'),
        ):
            body_b = group_b if semantic else group_b.replace(b'<a filepos="@@@@@@@@@@">back</a>', b'back')
            legacy_jump = (group_a + body_b).replace(b'##########', f'{len(group_a):010d}'.encode())
            legacy_jump = legacy_jump.replace(b'@@@@@@@@@@', f'{old_origin:010d}'.encode())
            new_a = group_a.replace(b'filepos=', b'href=')
            new_b = body_b.replace(b'filepos=', b'href=')
            if semantic:
                new_a = new_a.replace(b'href=', b'epub:type="noteref" href=')
                new_b = new_b.replace(b'id="dest"', b'id="dest" epub:type="footnote"')
            fid = 0 if invalid == 'outside' else 2
            mark = new_b.index(b'<p id="wrong"') if invalid == 'wrong' else 0
            new_a = new_a.replace(b'##########', locator(fid, mark))
            new_b = new_b.replace(b'@@@@@@@@@@', locator(1, new_a.index(b'<a id="origin"')))
            path = work / (name+'.mobi')
            make_kf8(path, extra=0, hybrid=True, paired_spine=(preface, new_a, new_b), legacy_body=legacy_jump)
            group_links.append(path)
        merged = []
        old_merge = (b'<p>First cedar rises.</p><p>Amber glows within.</p>', b'<p>Second silver swims.</p>',
                     b'<p>Third willow grows.</p>', b'<p>Fourth olive waits.</p>', b'<p>Fifth violet sleeps.</p>')
        sections = tuple(b'<section>'+p+b'</section>' for p in old_merge)
        for name, spine, old_merge_parts in (
                ('merge-two', (preface, b''.join(sections[:2])), old_merge[:2]),
                ('merge-four', (b''.join(sections[:4]),), old_merge[:4]),
                ('merge-together', (b'<section>'+b''.join(old_merge[:2])+b'</section>',), old_merge[:2]),
                ('merge-duplicate', (b''.join(sections[:2]),)*2, old_merge[:2]),
                ('merge-shuffled', (sections[0]+sections[2]+sections[1],), old_merge[:3]),
                ('merge-hidden', (sections[0]+sections[1].replace(b'<p>', b'<p style="display:none">'),), old_merge[:2]),
                ('merge-link', (sections[0]+sections[1].replace(b'Second', b'<a href="#fake">Second</a>'),), old_merge[:2]),
                ('merge-oversize-count', (b''.join(sections),), old_merge),
                ('merge-extra-body', (sections[0]+sections[1]+b'<p>unknown chapter</p>',), old_merge[:2]),
        ):
            path = work / (name+'.mobi')
            make_kf8(path, extra=0, hybrid=True, paired_spine=spine,
                     legacy_body=b'<mbp:pagebreak/>'.join(old_merge_parts))
            merged.append(path)
        remote_links = []
        sep = b'<mbp:pagebreak/>'
        remote_a = b'<p id="origin"><a filepos="##########">[12]</a> Alpha remains visible.</p>'
        remote_b = (b'<p id="dest">Verified second chapter annotation. <a filepos="@@@@@@@@@@">back</a></p>'
                    b'<p id="wrong">Different position in the same chapter.</p>')
        for case in ('jump', 'note', 'wrong-old-dest', 'wrong-physical', 'wrong-kf8-dest', 'duplicate-kf8', 'hidden-kf8'):
            a = remote_a if case != 'jump' else remote_a.replace(b'[12]', b'Link')
            b = remote_b if case != 'jump' else remote_b.replace(b' <a filepos="@@@@@@@@@@">back</a>', b'')
            old_dest = len(a) + len(sep) + (b.index(b'<p id="wrong"') if case == 'wrong-old-dest' else 0)
            old_text = (a+sep+b).replace(b'##########', f'{old_dest:010d}'.encode()).replace(b'@@@@@@@@@@', b'0000000000')
            new_a, new_b = (part.replace(b'filepos=', b'href=') for part in (a,b))
            if case != 'jump':
                new_a = new_a.replace(b'href=', b'epub:type="noteref" href=')
                new_b = new_b.replace(b'id="dest"', b'id="dest" epub:type="footnote"')
            if case == 'hidden-kf8':
                new_b = new_b.replace(b'id="dest"', b'id="dest" style="display:none"')
            new_a = new_a.replace(b'##########', locator(0 if case == 'wrong-physical' else 2,
                                new_b.index(b'<p id="wrong"') if case == 'wrong-kf8-dest' else 0))
            new_b = new_b.replace(b'@@@@@@@@@@', locator(1,0))
            spine = (preface,new_a,new_b)
            if case == 'duplicate-kf8':
                spine += (new_b,)
            path = work / (f'remote-{case}.mobi')
            make_kf8(path, extra=0, hybrid=True, paired_spine=spine, legacy_body=old_text)
            remote_links.append(path)
        paragraphs = long_compat_paragraphs()
        compat = work / 'native-real-long-compat.epub'
        make_long_compat_epub(compat, paragraphs)
        linked = ('<p>First <a id="warmjump" href="#p700">Look <em>ahead</em></a> now.</p>'
                  '<p><a id="coldnote" epub:type="noteref" href="#noteText">[88]</a></p>' + paragraphs +
                  '<aside epub:type="footnote" id="noteText"><p>Late rich <em>note text</em>.</p></aside>'
                  '<p>Last <a href="#p0">look back</a>.</p>')
        linked_epub = work / 'native-real-long-linked.epub'
        with zipfile.ZipFile(compat) as original, zipfile.ZipFile(linked_epub, 'w', compression=zipfile.ZIP_DEFLATED) as book:
            for info in original.infolist():
                book.writestr(info, '<html><body>' + linked + '</body></html>' if info.filename == 'body.xhtml'
                              else original.read(info))
        linked_kf8 = work / 'native-real-long-linked.azw3'
        make_kf8(linked_kf8, extra=0, paired_body=linked.encode())
        illustrated = ('<p><img id="firstArt" src="ASSET_A"/></p>' +
                       linked.replace(paragraphs, paragraphs[:paragraphs.index('<p id="p605">')])
                       .replace('<p id="p420">', '<p id="p420">nearby text<a href="#p0">'
                                '<img id="midArt" src="ASSET_B" width="80" height="55"/></a>') +
                       ('<!--' + 'x' * 4089 + '-->') * 68 + '<p><img id="lastArt" src="ASSET_A"/></p>')
        illustrated_epub = work / 'native-real-long-art.epub'
        with zipfile.ZipFile(compat) as original, zipfile.ZipFile(illustrated_epub, 'w', compression=zipfile.ZIP_DEFLATED) as book:
            for info in original.infolist():
                value = original.read(info)
                if info.filename == 'body.xhtml':
                    value = ('<html><body>' + illustrated.replace('ASSET_A', 'map.png').replace('ASSET_B', 'plate.png') + '</body></html>').encode()
                if info.filename == 'package.opf':
                    value = value.replace(b'</manifest>', b'<item id="map" href="map.png" media-type="image/png"/>'
                                          b'<item id="plate" href="plate.png" media-type="image/png"/></manifest>')
                book.writestr(info, value)
            book.writestr('map.png', png(17, 23))
            book.writestr('plate.png', png(78, 54))
        illustrated_kf8 = work / 'native-real-long-art.azw3'
        make_kf8(illustrated_kf8, extra=0, paired_body=illustrated.replace('ASSET_A', 'kindle:embed:0001?mime=image/png')
                 .replace('ASSET_B', 'kindle:embed:0002?mime=image/jpeg').encode())
        hidden_compat = work / 'native-long-hidden-range.azw3'
        # Keep the distinct starting and ending paragraphs visible around whole hidden windows.
        hidden = ''.join(f'<p{" class=hidden" if 1<=i<839 else ""} id="p{i}">{i}: {LONG_COMPAT_LINE}<br/>After the break.</p>' for i in range(840))
        make_kf8(hidden_compat,extra=0,paired_body=('<style>.hidden { display: none; }</style>'+hidden).encode())
        subprocess.run([str(exe), str(work), str(fixture), *map(str, hybrids), str(split), str(blocked),
                        *map(str, images), *map(str, local_links), *map(str, shifted), *map(str, grouped), *map(str, group_links), *map(str, merged), *map(str, remote_links), str(hidden_compat), str(linked_epub), str(linked_kf8), str(illustrated_epub), str(illustrated_kf8)],
                       cwd=ROOT, check=True)
        raw = list(work.glob('*.4bpp'))
        assert len(raw) == 31 and ({'leading-0','leading-10','leading-30'} | {f'theme-{i}' for i in range(1,6)} | {f'vertical-theme-{i}' for i in range(6)} | {'legacy-neutral-horizontal', 'legacy-neutral-vertical',
                                   'legacy-styled-horizontal', 'legacy-styled-vertical',
                                   'styled-retry-horizontal', 'styled-retry-vertical',
                                   'projected-heading-horizontal', 'projected-heading-vertical'}) <= {f.stem for f in raw}
        # Drop only the retired filenames from the legacy OOM oracle.
        for orientation in ('horizontal', 'vertical'):
            (args.output / f'fallback-styled-{orientation}.png').unlink(missing_ok=True)
        for image in raw:
            write_png(args.output / (image.stem + '.png'), image.read_bytes())
        print(f'Wrote {len(raw)} grayscale 4bpp PNGs to {args.output}')


if __name__ == '__main__':
    main()
