#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 mindreset
# SPDX-License-Identifier: Apache-2.0
"""中文：生成有界 EPUB 元数据测试。/ English: Generate bounded EPUB metadata tests.
冻结：仅测试，不写产品构建。/ Frozen: Tests only, no product build writes.
"""
from pathlib import Path
import hashlib
import uuid
import struct
import os
import subprocess
import tempfile
import zipfile
import zlib

from test_zip_reader import empty_stored_size_quirk

ROOT = Path(__file__).resolve().parents[1]


def invalid_entry_crc(path, *names):
    """只破坏 CRC 记录，保持原压缩载荷。/ Change CRC records while retaining the compressed payload."""
    bad = bytearray(path.read_bytes())
    with zipfile.ZipFile(path) as archive:
        central = archive.start_dir
        for item in archive.infolist():
            assert bad[central:central + 4] == b'PK\x01\x02'
            if item.filename in names:
                struct.pack_into('<I', bad, item.header_offset + 14, item.CRC ^ 1)
                struct.pack_into('<I', bad, central + 16, item.CRC ^ 1)
            central += 46 + sum(struct.unpack_from('<HHH', bad, central + 28))
    return bad


def make_large_book(path, chapters=5000, first_page=None):
    """Original small chapters exercise a larger spine without shipping copyrighted books."""
    items = ''.join(f'<item id="c{i}" href="text/ch{i}.xhtml" media-type="application/xhtml+xml"/>'
                    for i in range(1, chapters + 1))
    spine = ''.join(f'<itemref idref="c{i}"/>' for i in range(1, chapters + 1))
    opf = ('<package><manifest>' + items +
           '<item id="toc" href="toc.ncx" media-type="application/x-dtbncx+xml"/>' +
           '</manifest><spine toc="toc">' + spine + '</spine></package>')
    points = ''.join(
        f'<navPoint><navLabel><text>第{i}章 {"终点" if i == chapters else "记录"}</text></navLabel>'
        f'<content src="text/ch{i}.xhtml"/></navPoint>' for i in range(1, chapters + 1))
    with zipfile.ZipFile(path, 'w', compression=zipfile.ZIP_DEFLATED) as archive:
        archive.writestr('mimetype', 'application/epub+zip')
        archive.writestr('META-INF/container.xml',
                         '<container><rootfiles><rootfile full-path="OPS/book.opf" '
                         'media-type="application/oebps-package+xml"/></rootfiles></container>')
        archive.writestr('OPS/book.opf', opf)
        archive.writestr('OPS/toc.ncx', '<ncx><navMap>' + points + '</navMap></ncx>')
        for i in range(1, chapters + 1):
            title = '终点' if i == chapters else '记录'
            page = first_page if i == 1 and first_page is not None else (
                f'<html><body><h1>第{i}章 {title}</h1><p>正文 {i}</p></body></html>')
            archive.writestr(f'OPS/text/ch{i}.xhtml', page)


def make_book(path, change=None, directory_quirk=False):
    container = '<container><rootfiles><rootfile full-path="OPS/pkg/book.opf" media-type="application/oebps-package+xml"/></rootfiles></container>'
    items = ''.join(f'<item id="c{i}" href="../text/part%20{i}%26x.xhtml#start" media-type="application/xhtml+xml"/>' for i in range(1, 5))
    items += '<item id="toc" href="../toc/book.ncx" media-type="application/x-dtbncx+xml"/><item id="nav" href="../toc/nav.xhtml" media-type="application/xhtml+xml" properties="cover nav"/>'
    spine = ''.join(f'<itemref idref="c{i}"/>' for i in range(1, 5))
    opf = f'<package><manifest>{items}</manifest><spine toc="toc">{spine}</spine></package>'
    points = '<navPoint><navLabel><text>Parent &amp; One</text></navLabel><content src="../text/part%201&amp;x.xhtml#title"/><navPoint><navLabel><text>Child &#84;wo</text></navLabel><content src="../text/part%202%26x.xhtml#child"/></navPoint></navPoint>'
    points += ''.join(f'<navPoint><navLabel><text>Chapter {i}</text></navLabel><content src="../text/part%20{i}%26x.xhtml"/></navPoint>' for i in (3, 4))
    ncx = f'<?xml version="1.0"?><!DOCTYPE ncx SYSTEM "http://invalid.example/never-read.dtd"><ncx><navMap>{points}</navMap></ncx>'
    links = ''.join(f'<li><a href="../text/part%20{i}%26x.xhtml"><span>NAV</span> {i}</a></li>' for i in range(1, 5))
    nav = f'<html><body><nav epub:type="landmarks"><a href="../text/part%201%26x.xhtml">WRONG</a></nav><nav epub:type="toc"><ol>{links}</ol></nav></body></html>'
    files = {'META-INF/container.xml': container, 'OPS/pkg/book.opf': opf, 'OPS/toc/book.ncx': ncx, 'OPS/toc/nav.xhtml': nav}
    for i in range(1, 5):
        files[f'OPS/text/part {i}&x.xhtml'] = f'<html><body><h1>Chapter {i}</h1><div>正文 {i} &amp; safe</div></body></html>'
    if change:
        change(files)
    with zipfile.ZipFile(path, 'w', compression=zipfile.ZIP_DEFLATED) as archive:
        archive.writestr('mimetype', 'application/epub+zip', compress_type=zipfile.ZIP_STORED)
        if directory_quirk:
            archive.writestr('META-INF/', b'', compress_type=zipfile.ZIP_STORED)
        for name, content in files.items():
            archive.writestr(name, content)
    if directory_quirk:
        path.write_bytes(empty_stored_size_quirk(path.read_bytes(), 'META-INF/'))



IDPF_OBFUSCATION = 'http://www.idpf.org/2008/embedding'
ADOBE_OBFUSCATION = 'http://ns.adobe.com/pdf/enc#RC'
DRM_ALGORITHM = 'http://www.w3.org/2001/04/xmlenc#aes128-cbc'


def encryption_xml(*entries):
    records = ''.join(f'<e:EncryptedData><e:EncryptionMethod Algorithm="{algorithm}"/>'
                      f'<e:CipherData><e:CipherReference URI="{uri}"/></e:CipherData></e:EncryptedData>'
                      for algorithm, uri in entries)
    return ('<encryption xmlns="urn:oasis:names:tc:opendocument:xmlns:container" '
            'xmlns:e="http://www.w3.org/2001/04/xmlenc#">' + records + '</encryption>')


def obfuscated_font(plain, key, limit):
    return bytes(b ^ key[i % len(key)] if i < limit else b for i, b in enumerate(plain))


def woff_fixture(files):
    # 不带真实字形的原创建档夹具；独立计算目录和校验和。
    # Original archive fixture with no glyphs; compute the directory and checksums independently.
    head = bytes.fromhex('00010000 00010000 00000000 5f0f3cf5') + bytes(38)
    name = bytes(range(15)) * 20
    def pad(blob):
        return blob + bytes(-len(blob) % 4)
    def checksum(blob):
        return sum(x[0] for x in struct.iter_unpack('>I', pad(blob))) & 0xffffffff
    comp = zlib.compress(name, 9)
    idx = (struct.pack('>4sIIII', b'head', 84, len(head), len(head), checksum(head)) +
           struct.pack('>4sIIII', b'name', 84 + len(pad(head)), len(comp), len(name), checksum(name)))
    sections = pad(head) + pad(comp)
    n = 44 + len(idx) + len(sections)
    woff = struct.pack('>4sIIHHIHHIIIII', b'wOFF', 0x00010000, n, 2, 0,
                       44 + len(pad(head)) + len(pad(name)), 1, 0, 0, 0, 0, 0, 0) + idx + sections
    key = hashlib.sha1(b'epub-woff').digest()
    files['OPS/pkg/book.opf'] = files['OPS/pkg/book.opf'].replace('<package>',
        '<package unique-identifier="book"><metadata><identifier id="book">epub-woff</identifier></metadata>')
    files['OPS/fonts/Wrapped.woff'] = obfuscated_font(woff, key, 1040)
    broken = bytearray(woff)
    broken[84 + len(pad(head))] ^= 255
    files['OPS/fonts/BrokenWoff.woff'] = broken
    files['META-INF/encryption.xml'] = encryption_xml((IDPF_OBFUSCATION, 'OPS/fonts/Wrapped.woff'))
    files['OPS/text/part 1&x.xhtml'] = ('<html><head><style>'
        '@font-face{font-family:Wrapped;src:url("../fonts/Wrapped.woff") format("woff")}'
        '</style></head><body><p style="font-family:Wrapped">Wrapped text</p>'
        '<p style="font-family:BrokenWoff">Fallback text</p></body></html>')


def font_protection_fixture(files, no_key=False):
    # 多块 SHA-1、二次填充、XML 空白、实体与非 ASCII 字符均由独立 Python 夹具生成。
    # Independent Python oracle covers several SHA-1 blocks, extra padding, XML whitespace, entities and UTF-8.
    selected = 'x' * 115 + '&卷'
    ed = uuid.UUID('f25ad62c-e135-4b52-ab86-efd7a57c9144')
    files['OPS/pkg/book.opf'] = files['OPS/pkg/book.opf'].replace('<package>',
        '<package xmlns:dc="http://purl.org/dc/elements/1.1/" '
        'xmlns:legacy="http://www.idpf.org/2007/opf" unique-identifier="picked"><metadata>'
        '<dc:identifier id="other">Wrong first ID</dc:identifier>'
        '<dc:identifier legacy:scheme="UUID">' + str(ed).upper() + '</dc:identifier>'
        '<dc:identifier id="' + ('absent' if no_key else 'picked') + '">\n' + selected[:58] +
        ' \t&#xD;' + selected[58:].replace('&', '&amp;') + '</dc:identifier></metadata>')
    fonts = [('Idpf', 1301, IDPF_OBFUSCATION, hashlib.sha1(selected.encode()).digest(), 1040),
             ('Adobe', 1117, ADOBE_OBFUSCATION, ed.bytes, 1024),
             ('Short', 80, IDPF_OBFUSCATION, hashlib.sha1(selected.encode()).digest(), 1040),
             ('Locked', 128, DRM_ALGORITHM, b'\x10', 128)]
    declarations = []
    paragraphs = []
    for face, length, method, key, limit in fonts:
        name = f'{face} Font.ttf'
        plain = b'\0\1\0\0' + bytes((i * 29 + 11) & 255 for i in range(length - 4))
        files[f'OPS/fonts/{name}'] = obfuscated_font(plain, key, limit)
        declarations.append((method, 'OPS/FONTS/' + name.replace(' ', '%20')))
        paragraphs.append(f'<p style="font-family:\'{face} Font\'">{face} text</p>')
    files['META-INF/encryption.xml'] = encryption_xml(*declarations)
    files['OPS/text/part 1&x.xhtml'] = '<html><body>' + ''.join(paragraphs) + '</body></html>'



def tree_fixture(files, kind='nav'):
    nav = 'OPS/toc/nav.xhtml'
    ncx = 'OPS/toc/book.ncx'
    opf = 'OPS/pkg/book.opf'
    a = '../text/part%201%26x.xhtml'
    b = '../text/part%202%26x.xhtml'
    c = '../text/part%203%26x.xhtml'
    files['OPS/text/part 1&x.xhtml'] = '<html><body><p id="one">序言正文</p><p id="extra">附记正文</p></body></html>'
    files['OPS/text/part 2&x.xhtml'] = '<html><body><p id="two">章内正文</p></body></html>'
    links = (f'<li><span>卷一</span><ol><li><a href="{a}#one">序言</a><ol>'
             f'<li><a href="{a}#%65xtra">附记</a></li></ol></li>'
             f'<li><a href="{b}#two">第二章</a></li></ol></li>'
             f'<li><a href="{c}">后记</a></li>')
    def point(title, href, children=''):
        content = f'<content src="{href}"/>' if href else ''
        return f'<navPoint><navLabel><text>{title}</text></navLabel>{content}{children}</navPoint>'
    if kind == 'nav':
        files[nav] = ('<html><body><nav epub:type="landmarks">' +
                      f'<a href="{c}">不应出现</a></nav><nav epub:type="toc"><ol>' + links + '</ol></nav></body></html>')
    elif kind == 'ncx':
        files[nav] = '<html><body><nav epub:type="toc"><ol><li>broken'
        files[ncx] = ('<ncx><pageList>' + point('页码', a) + '</pageList><navMap>' +
                      point('卷一', None, point('序言', a + '#one', point('附记', a + '#extra')) +
                            point('第二章', b + '#two')) + point('后记', c) + '</navMap></ncx>')
    elif kind in ('guide', 'legacy', 'legacy_markup', 'spine_html'):
        files.pop(ncx)
        if kind == 'spine_html':
            files[opf] = files[opf].replace('</manifest>',
                '<item id="htmltoc" href="../toc/Contents.HTML" media-type="text/html"/></manifest>')
            files['OPS/toc/Contents.HTML'] = '<html><body><ol>' + links + '</ol></body></html>'
        else:
            files[opf] = files[opf].replace('</package>',
              '<guide><reference type="toc" href="../toc/localtable.html#contents"/></guide></package>')
            files['OPS/toc/localtable.html'] = ('<html><body><ol>' + links + '</ol></body></html>' if kind == 'guide' else
                 f'<html><body><ol><li><a href="{a}#one">序言</a><li><a href="{a}#extra">附记</a>'
                 f'<li><a href="{b}#two">第二章</a><li><a href="{c}">后记</a>')
        if kind == 'legacy_markup':
            files['OPS/toc/localtable.html'] = (
                f'<html><head><script>"<a href={a}>Wrong</a>"</script></head><body><ol>'
                f'<li><a href={a}#one>序<b>言</b><span hidden>Wrong</span></a>'
                f'<li><a href={a}#%65xtra>附&#x8BB0;</a>'
                f'<li><a href=https://example.invalid>External</a>'
                f'<li><a hidden href={b}>Hidden</a>'
                f'<li><a href={b}#two>第二<!-- comment -->章</a>'
                f'<li><a href={c}>后<br>记</a>')
        files[nav] = '<html><body><nav epub:type="landmarks"><ol>' + links + '</ol></nav></body></html>'
    elif kind == 'deep':
        for i in range(8):
            links = f'<li><a href="{a}">L{7-i}</a><ol>' + links + '</ol></li>'
        files[nav] = '<html><body><nav epub:type="toc"><ol>' + links + '</ol></nav></body></html>'


def test_recovered_toc_cache():
    # 仅重定向宿主构建的挂载路径，使用真实索引缓存读写。
    # Relocate only the mount in the host build; exercise the real cache I/O.
    with tempfile.TemporaryDirectory(prefix='mogo-toc-', dir='/tmp') as temp:
        work = Path(temp)
        mount = work / 'card'
        mount.mkdir()
        index = mount / '.readpico/index'
        wrapper = (ROOT / 'main/book/book_index_cache.c').read_text()
        prefix = 'strncmp(source, "/sdcard/", 8)'
        assert prefix in wrapper
        cache_source = work / 'book_index_cache.c'
        cache_source.write_text(wrapper.replace(prefix, 'strncmp(source, "/sdcard/", sizeof("/sdcard/") - 1)')
                                .replace('/sdcard', str(mount)))
        # 只在宿主翻译单元拦截 ZIP 调用；固件不携带计数桩。
        # Count actual ZIP calls in the host translation unit only, never in the firmware.
        epub_source = work / 'book_epub.c'
        epub_source.write_text(r'''
#include "reader_engine/re_zip_archive.h"
size_t heading_prefix_calls, heading_full_calls, heading_prefix_bytes;
static esp_err_t count_prefix(re_zip_archive_t *zip, int index, void *dst, size_t cap) {
    ++heading_prefix_calls; heading_prefix_bytes += cap;
    return re_zip_extract_prefix(zip, index, dst, cap);
}
static esp_err_t count_full(re_zip_archive_t *zip, int index, void *dst, size_t cap) {
    ++heading_full_calls;
    return re_zip_extract(zip, index, dst, cap);
}
#define re_zip_extract_prefix count_prefix
#define re_zip_extract count_full
''' + (ROOT / 'main/book/book_epub.c').read_text())
        exe = work / 'test'
        subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-g', '-fsanitize=address,undefined',
                        '-DMOGO_EPUB_TEST_HEADING_IO',
                        '-I' + str(ROOT / 'tools/book_epub_stubs'), '-I' + str(ROOT / 'tools/zip_host_stubs'),
                        '-I' + str(ROOT / 'main'), '-I' + str(ROOT / 'main/book'),
                        str(ROOT / 'tools/book_epub_host_test.c'),
                        str(epub_source), str(ROOT / 'main/reader_engine/re_zip_archive.c'),
                        str(ROOT / 'main/reader_engine/re_zip.c'),
                        str(ROOT / 'main/reader_engine/re_arena.c'),
                        str(ROOT / 'main/reader_engine/re_doc.c'),
                        str(ROOT / 'main/reader_engine/re_dom.c'),
                        str(ROOT / 'main/reader_engine/re_html.c'),
                        str(ROOT / 'main/reader_engine/re_html_entity.c'),
                        str(ROOT / 'main/reader_engine/re_font_obfuscation.c'),
                        str(ROOT / 'main/reader_engine/re_woff1.c'),
                        str(ROOT / 'tools/book_epub_stubs/reader_arena_mm.c'),
                        str(ROOT / 'main/book/html_text.c'), str(ROOT / 'main/reader_engine/re_css_lex.c'), str(ROOT / 'main/reader_engine/re_css_match.c'), str(ROOT / 'main/reader_engine/re_legacy_text.c'), str(ROOT / 'main/reader_engine/re_utf8_scalar.c'), str(cache_source),
                        str(ROOT / 'main/image/book_image_header.c'), '-lz', '-o', str(exe)], check=True)
        book = mount / 'no-epub-toc.epub'
        names = [f'c{i}.xhtml' for i in range(258)]
        manifest = ''.join(f'<item id="i{i}" href="{name}" media-type="application/xhtml+xml"/>'
                           for i, name in enumerate(names))
        spine = ''.join(f'<itemref idref="i{i}"/>' for i in range(len(names)))
        with zipfile.ZipFile(book, 'w', compression=zipfile.ZIP_DEFLATED) as z:
            z.writestr('mimetype', 'application/epub+zip', compress_type=zipfile.ZIP_STORED)
            z.writestr('META-INF/container.xml', '<container><rootfiles><rootfile full-path="book.opf" '
                       'media-type="application/oebps-package+xml"/></rootfiles></container>')
            z.writestr('book.opf', f'<package><manifest>{manifest}</manifest><spine>{spine}</spine></package>')
            for i, name in enumerate(names):
                start = '<h1>第1章 开端</h1><p>正文开始。</p>' if i == 0 else ''
                title = '同文件' if i == 0 else '后续'
                z.writestr(name, f'<html><body>{start}<h1>第{i + 2}章 {title}</h1><p>这是正文。</p></body></html>')
            end = z.fp.tell()
        data = book.read_bytes()[:end]
        book.write_bytes(data)

        def run(action):
            subprocess.run([str(exe), '--recovered-toc', str(book), action], check=True)


        tree = mount / 'good_tree_nav.epub'
        make_book(tree, tree_fixture)
        subprocess.run([str(exe), '--tree-cache', str(tree)], check=True)
        tree_cache, = index.glob('*-epub.bin')
        snapshot = tree_cache.read_bytes()
        header, payload, chapter_record = 32, 16, 12
        chapters, _, entries, _, _ = struct.unpack_from('<IIIBB', snapshot, header)
        assert chapters == 4 and entries == 5
        first_entry = header + payload
        for _ in range(chapters):
            first_entry += chapter_record + 2 + struct.unpack_from('<H', snapshot, first_entry + chapter_record)[0]
        # 错误层级及损坏的累计章节偏移都必须重建，不能被当作原书数据。
        # Reject corrupt hierarchy and inconsistent cumulative chapter offsets; rebuild from the book.
        for offset, value in [(first_entry + 6, 5), (header + payload + 4, 7)]:
            corrupt = bytearray(snapshot)
            assert corrupt[offset] == 0
            corrupt[offset] = value
            tree_cache.write_bytes(corrupt)
            subprocess.run([str(exe), '--tree-cache', str(tree)], check=True)
            assert tree_cache.read_bytes() == snapshot
        tree_cache.unlink()
        run('open')
        assert list(index.glob('*-epub-rzip.bin'))
        body, = index.glob('*-epub-body.bin')
        good = body.read_bytes()
        assert good[12:16] == bytes(4)
        # 旧写法可能留下非零对齐字节；它们仍不应影响命中。
        # Old writers could leave nonzero padding; it must still count as a cache hit.
        legacy = good[:12] + bytes.fromhex('a5 5a 3c c3') + good[16:]
        body.write_bytes(legacy)
        os.utime(body, (1_700_000_000,) * 2)
        run('jump')
        assert body.stat().st_mtime == 1_700_000_000 and body.read_bytes() == legacy
        body.write_bytes(legacy[:-1] + bytes([legacy[-1] ^ 1]))
        run('open')
        assert body.read_bytes() == good and book.read_bytes() == data
        os.utime(book, (1_800_000_000,) * 2)
        run('open')
        assert body.read_bytes() != good and book.read_bytes() == data
        assert not list(index.glob('*-epub.bin'))
        print('Recovered EPUB TOC: ready on open; same-file jump, cache hit and CRC fallback passed')

        cold = mount / 'cold-headings.epub'
        start, heading = '<html><body><!--', '--><h1>North'
        cross = start + 'x' * (65536 - len(start) - len(heading)) + heading + ' Star</h1></body></html>'
        assert cross[65536:65541] == ' Star'
        long_tail = '<!--' + 'x' * 96000 + '-->'
        pages = [cross, '<html><body><nav><h2>Contents</h2></nav><h1>East<br/>Gate</h1><h1>Separate</h1></body></html>',
                 f'<html><body><h4>Not a title</h4>{long_tail}</body></html>',
                 f'<html><body><h1>Provisional</h1>{long_tail}</body></html>']
        manifest = ''.join(f'<item id="h{i}" href="h{i}.xhtml" media-type="application/xhtml+xml"/>'
                           for i in range(len(pages)))
        spine = ''.join(f'<itemref idref="h{i}"/>' for i in range(len(pages)))
        with zipfile.ZipFile(cold, 'w', compression=zipfile.ZIP_DEFLATED) as z:
            z.writestr('mimetype', 'application/epub+zip', compress_type=zipfile.ZIP_STORED)
            z.writestr('META-INF/container.xml', '<container><rootfiles><rootfile full-path="book.opf" '
                       'media-type="application/oebps-package+xml"/></rootfiles></container>')
            z.writestr('book.opf', f'<package><manifest>{manifest}</manifest><spine>{spine}</spine></package>')
            for i, page in enumerate(pages):
                z.writestr(f'h{i}.xhtml', page)
        subprocess.run([str(exe), '--cold-headings', str(cold)], check=True)

        # 破坏短章和长章尾部校验值，不改变前缀或压缩长度。
        # Break both short and long chapter CRCs without changing their prefixes or compressed lengths.
        crc = mount / 'cold-headings-bad-crc.epub'
        crc.write_bytes(invalid_entry_crc(cold, 'h1.xhtml', 'h3.xhtml'))
        subprocess.run([str(exe), '--cold-heading-crc', str(crc)], check=True)



def main():
    test_recovered_toc_cache()
    with tempfile.TemporaryDirectory(prefix='book-epub-') as temp:
        work = Path(temp)
        exe = work / 'test'
        subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-g', '-fsanitize=address,undefined',
                        '-DMOGO_EPUB_TEST_HEAP_BUDGET', '-DMOGO_EPUB_TEST_PROSE',
                        '-I' + str(ROOT / 'tools/book_epub_stubs'), '-I' + str(ROOT / 'tools/zip_host_stubs'),
                        '-I' + str(ROOT / 'main'), '-I' + str(ROOT / 'main/book'),
                        str(ROOT / 'tools/book_epub_host_test.c'),
                        str(ROOT / 'main/book/book_epub.c'), str(ROOT / 'main/reader_engine/re_zip_archive.c'),
                        str(ROOT / 'main/reader_engine/re_zip.c'),
                        str(ROOT / 'main/reader_engine/re_arena.c'),
                        str(ROOT / 'main/reader_engine/re_doc.c'),
                        str(ROOT / 'main/reader_engine/re_dom.c'),
                        str(ROOT / 'main/reader_engine/re_position_map.c'),
                        str(ROOT / 'main/reader_engine/re_xpointer.c'),
                        str(ROOT / 'main/reader_engine/re_xpointer_wire.c'),
                        str(ROOT / 'main/reader_engine/re_html.c'),
                        str(ROOT / 'main/reader_engine/re_html_entity.c'),
                        str(ROOT / 'main/reader_engine/re_font_obfuscation.c'),
                        str(ROOT / 'main/reader_engine/re_woff1.c'),
                        str(ROOT / 'tools/book_epub_stubs/reader_arena_mm.c'),
                        str(ROOT / 'main/book/html_text.c'), str(ROOT / 'main/reader_engine/re_css_lex.c'), str(ROOT / 'main/reader_engine/re_css_match.c'), str(ROOT / 'main/reader_engine/re_legacy_text.c'), str(ROOT / 'main/reader_engine/re_utf8_scalar.c'), str(ROOT / 'main/book/book_index_cache.c'),
                        str(ROOT / 'main/image/book_image_header.c'),
                        '-lz', '-o', str(exe)], check=True)
        cases = []

        def case(name, edit=None):
            file = work / (name + '.epub'); make_book(file, edit); cases.append(file)

        def replace_opf(old, new):
            return lambda files: files.__setitem__('OPS/pkg/book.opf', files['OPS/pkg/book.opf'].replace(old, new))

        case('good_paths')
        for nav_format in ('nav', 'ncx', 'guide', 'legacy', 'legacy_markup', 'spine_html', 'deep'):
            case('good_tree_' + nav_format, lambda files, kind=nav_format: tree_fixture(files, kind))

        prose = ('\ufeff<?xml version="1.0"?><!DOCTYPE html><html xmlns="http://www.w3.org/1999/xhtml">'
                 '<head><meta charset="utf-8"/><title>Metadata</title></head><body id="body">'
                 '<div><h1>章名<br/>第二行<br/></h1><p/>before<!-- comment --> <p class="main">'
                 ' A &nbsp; <strong> 中&#x1F4D6;</strong>&amp;&mdash; <a name="first"/>'
                 'the <span id="target">anchor</span><br/><br/>last</p><h4>Other</h4>  끝</div></body></html>')
        for postfix, src in (
            ('native_identity', '<html><body><p>A &amp; 中&#x1F4D6;</p><p id="target">Second.</p></body></html>'),
            ('standard', prose),
            ('empty', '<html><body><p id="target"> &nbsp; </p></body></html>'),
            ('long', '<html><body><p id="target">' + '语句 &amp; 结束。 ' * 14500 + '</p></body></html>'),
            ('fallback_auxiliary', prose.replace('class="main"', 'class="main doc-toc"')),
            ('fallback_style', prose.replace('class="main"', 'style="text-align:right"')),
            ('fallback_comment_style', prose.replace('<!-- comment -->', '<!-- <style>p{text-align:center}</style> -->')),
            ('fallback_nested_block', prose.replace('<strong> 中&#x1F4D6;</strong>', '<strong><p>nested</p></strong>')),
            ('link', prose.replace('<span id="target">anchor</span>', '<a href="#first" id="target">anchor</a>')),
            ('block_links', '<html><body><p><a href="#target">link<br/>whole</a></p>'
                            '<p id="target"><a href="#target"> </a> mixed <a href="a&amp;b#target">right</a></p></body></html>'),
            ('long_link', '<html><body><p><a href="#target">' + '长链接 &amp; 长链接。' * 200 + '</a></p>'
                          '<p id="target">Done</p></body></html>'),
            ('fallback_nested_link', '<html><body><p><a href="#target">outer<a href="#target">nested</a></a></p>'
                                     '<p id="target">Done</p></body></html>'),
            ('fallback_slash_space', prose.replace('</strong>', '</strong><span/  >')),
            ('fallback_cdata', prose.replace('>anchor<', '><![CDATA[anchor]]><')),
        ):
            case('good_prose_' + postfix, lambda files, src=src: files.__setitem__('OPS/text/part 1&x.xhtml', src))

        for kind in ('valid', 'crc'):
            case('good_note_' + kind, lambda files: files.__setitem__('OPS/notes.xhtml',
                '<html><body><p id="n">[1] verified note</p></body></html>'))
            if kind == 'crc':
                cases[-1].write_bytes(invalid_entry_crc(cases[-1], 'OPS/notes.xhtml'))

        case('good_protection_fonts', font_protection_fixture)
        case('good_protection_missing_idpf', lambda f: font_protection_fixture(f, no_key=True))

        def protect(files, *entries):
            files['META-INF/encryption.xml'] = encryption_xml(*entries)

        part2 = 'OPS/text/part%202%26x.xhtml'
        case('drm_spine', lambda f: protect(f, (DRM_ALGORITHM, part2)))
        case('drm_spine_with_font_method', lambda f: protect(f, (IDPF_OBFUSCATION, part2)))
        case('drm_spine_implicit_method', lambda f: f.__setitem__('META-INF/encryption.xml',
            encryption_xml((DRM_ALGORITHM, part2)).replace(f'<e:EncryptionMethod Algorithm="{DRM_ALGORITHM}"/>', '')))

        case('drm_container', lambda f: protect(f, (DRM_ALGORITHM, 'META-INF/container.xml')))
        case('drm_package', lambda f: protect(f, (DRM_ALGORITHM, 'OPS/pkg/book.opf')))
        case('drm_emergency_spine', lambda f: (f.pop('OPS/pkg/book.opf'), protect(f, (DRM_ALGORITHM, part2))))
        case('bad_protection_duplicate', lambda f: protect(f, (DRM_ALGORITHM, part2), (IDPF_OBFUSCATION, part2)))
        case('bad_protection_bad_xml', lambda f: f.__setitem__('META-INF/encryption.xml', '<encryption>'))
        case('bad_protection_unsafe_uri', lambda f: protect(f, (DRM_ALGORITHM, '../' + part2)))


        def ncx_last(files):
            files.pop('OPS/toc/nav.xhtml')
            files['OPS/toc/book.ncx'] = files.pop('OPS/toc/book.ncx')

        for name in ('good_recover_directory', 'good_defaults_recover_ncx', 'bad_recover_spine'):
            path = work / (name + '.epub')
            make_book(path, ncx_last if name == 'good_defaults_recover_ncx' else None)
            with zipfile.ZipFile(path) as archive:
                if name == 'good_recover_directory':
                    cut = archive.start_dir + 53
                elif name == 'good_defaults_recover_ncx':
                    ncx = archive.getinfo('OPS/toc/book.ncx')
                    cut = archive.start_dir - ncx.compress_size // 2
                else:
                    cut = archive.getinfo('OPS/text/part 4&x.xhtml').header_offset
            path.write_bytes(path.read_bytes()[:cut])
            cases.append(path)

        def duplicate_css(files, missing_first=False, css_id='main-css', before=False,
                          second_href='../styles/main.css', in_spine=False):
            css = (f'<item id="{css_id}" href="../styles/font.css" media-type="text/css"/>'
                   f'<item id="{css_id}" href="{second_href}" media-type="text/css"/>')
            opf = files['OPS/pkg/book.opf']
            opf = opf.replace('<manifest>', '<manifest>' + css) if before else opf.replace(
                '</manifest>', css + '</manifest>')
            if in_spine:
                opf = opf.replace('idref="c1"', f'idref="{css_id}"')
            files['OPS/pkg/book.opf'] = opf
            if not missing_first:
                files['OPS/styles/font.css'] = '.first{text-align:center;}'
            files['OPS/styles/main.css'] = '.second{text-align:right;}'
            files['OPS/text/part 1&x.xhtml'] = (
                '<html><head><link rel="stylesheet" href="../styles/font.css"/>'
                '<link rel="stylesheet" href="../styles/main.css"/></head>'
                '<body><p class="first">First</p><p class="second">Second</p></body></html>')

        case('good_duplicate_css', duplicate_css)
        case('good_duplicate_css_missing_first', lambda f: duplicate_css(f, missing_first=True))
        case('bad_css_collides_with_chapter', lambda f: duplicate_css(f, css_id='c1'))
        case('bad_chapter_collides_with_css', lambda f: duplicate_css(f, css_id='c1', before=True))
        case('bad_css_collides_with_ncx', lambda f: duplicate_css(f, css_id='toc'))
        case('bad_duplicate_css_escape', lambda f: duplicate_css(f, second_href='../../../escape.css'))
        case('bad_duplicate_css_in_spine', lambda f: duplicate_css(f, in_spine=True))
        for suffix, fields in [('empty', '<dc:title>Book</dc:title><dc:creator/><dc:publisher>Publisher</dc:publisher>'),
                               ('creator_only', '<dc-metadata><dc:creator>Writer</dc:creator></dc-metadata>')]:
            case('good_author_' + suffix, replace_opf('<manifest>', '<metadata>' + fields + '</metadata><manifest>'))
        case('good_comic_meta', replace_opf('<manifest>', '<metadata><meta content="comic" name="book-type"/></metadata><manifest>'))
        case('good_comic_dc', replace_opf('<manifest>', '<metadata><dc:type> Manga </dc:type></metadata><manifest>'))
        case('good_fixed_layout', replace_opf('<manifest>', '<metadata><meta property="rendition:layout">pre-paginated</meta></metadata><manifest>'))
        def colon_paths(files):
            renamed = {}
            for name, content in files.items():
                for i in range(1, 5):
                    target = f'_**::*{i}:chapter'
                    name = name.replace(f'part {i}&x', target)
                    for old in (f'part%20{i}%26x', f'part%20{i}&amp;x'):
                        content = content.replace(old, target)
                renamed[name] = content
            files.clear()
            files.update(renamed)
        case('good_colons', colon_paths)
        def bounded_cover(files):
            files['OPS/pkg/book.opf'] = files['OPS/pkg/book.opf'].replace(
                '</manifest>', '<item id="image-cover" href="../covers/test.png" '
                'media-type="image/png" properties="cover-image"/></manifest>')
            files['OPS/covers/test.png'] = bytes(range(128))
        case('good_bounded_cover', bounded_cover)
        directory_quirk = work / 'good_bounded_cover_directory_quirk.epub'
        make_book(directory_quirk, bounded_cover, directory_quirk=True)
        cases.append(directory_quirk)
        case('good_no_cover', lambda f: f.__setitem__(
            'OPS/pkg/book.opf', f['OPS/pkg/book.opf'].replace('properties="cover nav"', 'properties="nav"')))
        case('good_navfallback', lambda f: f.__setitem__('OPS/toc/book.ncx', '<ncx><broken></ncx>'))
        case('good_navfallback_partial', lambda f: f.__setitem__('OPS/toc/book.ncx', f['OPS/toc/book.ncx'] + '<broken>'))
        def partial_ncx(files, nav_entries=(1, 2, 3, 4)):
            files['OPS/toc/book.ncx'] = ('<ncx><navMap>' + ''.join(
                f'<navPoint><navLabel><text>NCX {i}</text></navLabel>'
                f'<content src="../text/part%20{i}%26x.xhtml"/></navPoint>'
                for i in (1, 3)) + '</navMap></ncx>')
            links = ''.join(
                f'<li><a href="../text/part%20{i}%26x.xhtml">NAV {i}</a></li>'
                for i in nav_entries)
            files['OPS/toc/nav.xhtml'] = (
                '<html><body><nav epub:type="toc"><ol>' + links +
                '</ol></nav></body></html>')
        case('good_ncx_partial_nav_full', partial_ncx)
        case('good_ncx_nav_complement', lambda f: partial_ncx(f, (2, 4)))
        case('good_ncx_nav_corrupt', lambda f: (
            partial_ncx(f), f.__setitem__('OPS/toc/nav.xhtml', '<html><nav>broken')))
        case('good_navrole', lambda f: (f.pop('OPS/toc/book.ncx'), f.__setitem__('OPS/toc/nav.xhtml', f['OPS/toc/nav.xhtml'].replace('epub:type="toc"', 'role="doc-toc"'))))
        case('good_navtype', lambda f: (f.pop('OPS/toc/book.ncx'), f.__setitem__('OPS/toc/nav.xhtml', f['OPS/toc/nav.xhtml'].replace('epub:type="toc"', 'type="toc"'))))
        case('good_navunmarked', lambda f: (f.pop('OPS/toc/book.ncx'), f.__setitem__('OPS/toc/nav.xhtml', f['OPS/toc/nav.xhtml'].replace('<nav epub:type="landmarks"><a href="../text/part%201%26x.xhtml">WRONG</a></nav>', '').replace('epub:type="toc"', ''))))
        case('good_defaults', lambda f: (f.pop('OPS/toc/book.ncx'), f.pop('OPS/toc/nav.xhtml')))
        case('good_defaults_emptytoc', lambda f: (f.pop('OPS/toc/book.ncx'), f.__setitem__('OPS/toc/nav.xhtml', '<html><nav epub:type="toc"/><a href="../text/part%201%26x.xhtml">WRONG</a></html>')))
        case('good_samefile', lambda f: (f.pop('OPS/toc/book.ncx'), f.__setitem__('OPS/pkg/book.opf', f['OPS/pkg/book.opf'].replace('../text/part%201%26x.xhtml#start', '../toc/nav.xhtml')), f.__setitem__('OPS/toc/nav.xhtml', f['OPS/toc/nav.xhtml'].replace('../text/part%201%26x.xhtml', '#start'))))
        def footnote(files):
            files['OPS/text/part 1&x.xhtml'] = (
                '<html><body><h1>Chapter 1</h1>'
                '<p>正文<a href="#note1"><sup>[1]</sup></a> &amp; safe</p>'
                '<hr/><span id="note1"></span><p>[1] 注释正文</p></body></html>')
        case('good_footnote', footnote)
        def frontmatter(files, fallback=False):
            files['OPS/pkg/book.opf'] = files['OPS/pkg/book.opf'].replace(
                '<item id="c1"', '<item id="front" href="../text/front.xhtml" media-type="application/xhtml+xml"/><item id="c1"').replace(
                '<itemref idref="c1"/>', '<itemref idref="front"/><itemref idref="c1"/>')
            files['OPS/text/front.xhtml'] = '<html><body><h1>作者信息</h1><p>出版社与版权资料</p></body></html>'
            if fallback:
                files.pop('OPS/toc/book.ncx')
                files.pop('OPS/toc/nav.xhtml')
            else:
                files['OPS/toc/book.ncx'] = files['OPS/toc/book.ncx'].replace(
                    '<navMap>', '<navMap><navPoint><navLabel><text>作者信息</text></navLabel>'
                    '<content src="../text/front.xhtml"/></navPoint>')
                files['OPS/toc/nav.xhtml'] = files['OPS/toc/nav.xhtml'].replace(
                    '<nav epub:type="toc"><ol>',
                    '<nav epub:type="toc"><ol><li><a href="../text/front.xhtml">作者信息</a></li>')
        case('good_frontmatter_nav', frontmatter)
        case('good_frontmatter_fallback', lambda f: frontmatter(f, True))
        def multianchor(files):
            files['OPS/pkg/book.opf'] = ('<package><manifest>'
                '<item id="body" href="../text/combined.xhtml" media-type="application/xhtml+xml"/>'
                '<item id="toc" href="../toc/book.ncx" media-type="application/x-dtbncx+xml"/>'
                '</manifest><spine toc="toc"><itemref idref="body"/></spine></package>')
            files['OPS/text/combined.xhtml'] = ('<html><body><h1 id="info">作者信息</h1><p>出版社</p>'
                '<h1 id="one">第一章 起点</h1><p>第一章正文</p>'
                '<h1 id="two">第二章 继续</h1><p>第二章正文</p></body></html>')
            files['OPS/toc/book.ncx'] = ('<ncx><navMap>'
                '<navPoint><navLabel><text>作者信息</text></navLabel><content src="../text/combined.xhtml#info"/></navPoint>'
                '<navPoint><navLabel><text>第一章 起点</text></navLabel><content src="../text/combined.xhtml#one"/></navPoint>'
                '<navPoint><navLabel><text>第二章 继续</text></navLabel><content src="../text/combined.xhtml#two"/></navPoint>'
                '</navMap></ncx>')
        case('good_multianchor', multianchor)
        def chapter_breaks(files, named=False, fallback=False, auxiliary=False, long_body=False):
            files['OPS/pkg/book.opf'] = ('<package><manifest>'
                '<item id="body" href="../text/combined.xhtml" media-type="application/xhtml+xml"/>'
                '<item id="toc" href="../toc/book.ncx" media-type="application/x-dtbncx+xml"/>'
                '</manifest><spine toc="toc"><itemref idref="body"/></spine></package>')
            first, second = ('出发', '归来') if named else ('第一章 起点', '第2章 第二站')
            files['OPS/text/combined.xhtml'] = (
                '<html><body' + (' epub:type="copyright"' if auxiliary else '') + '>'
                '<h1>作者信息</h1><p>出版社与版权资料</p>'
                '<h1>内容简介</h1><p>一本用于分页测试的虚构作品。</p>'
                '<h1>目录</h1><p>第一章 假目录条目</p><p>第2章 假目录条目</p><p>目录说明</p>'
                '<section role="doc-toc"><h2>第3章 容器中的目录</h2></section>'
                '<p><a href="#one">第4章 目录链接</a></p>'
                f'<h1 id="one">{first}</h1><p>第一章正文内容。</p>'
                '<h2>普通小节</h2><p>同一章节里的另一段正文。</p>'
                '<p>第1章说到的人物并不是本章的标题</p>'
                f'<h1 id="two">{second}</h1><p>第二章正文内容。</p></body></html>')
            files['OPS/toc/book.ncx'] = ('<ncx><navMap>'
                f'<navPoint><navLabel><text>{first}</text></navLabel><content src="../text/combined.xhtml#one"/></navPoint>'
                f'<navPoint><navLabel><text>{second}</text></navLabel><content src="../text/combined.xhtml#two"/></navPoint>'
                '</navMap></ncx>')
            files.pop('OPS/toc/nav.xhtml')
            if long_body:
                files['OPS/text/combined.xhtml'] = files['OPS/text/combined.xhtml'].replace(
                    '第一章正文内容。', '真正的长段落。' * 100 + '<a href="#note">注</a>继续正文。')
            if fallback:
                files.pop('OPS/toc/book.ncx')
        case('good_chapter_breaks_numbered', chapter_breaks)
        case('good_chapter_breaks_named', lambda f: chapter_breaks(f, named=True))
        case('good_chapter_breaks_fallback', lambda f: chapter_breaks(f, fallback=True))
        case('good_chapter_breaks_auxiliary', lambda f: chapter_breaks(f, auxiliary=True))
        case('good_chapter_breaks_long_body', lambda f: chapter_breaks(f, fallback=True, long_body=True))
        def multianchor_nav(files):
            multianchor(files)
            files['OPS/pkg/book.opf'] = files['OPS/pkg/book.opf'].replace(
                '<item id="toc" href="../toc/book.ncx" media-type="application/x-dtbncx+xml"/>',
                '<item id="nav" href="../toc/nav.xhtml" media-type="application/xhtml+xml" properties="nav"/>')
            files.pop('OPS/toc/book.ncx')
            files['OPS/toc/nav.xhtml'] = ('<html><body><nav epub:type="toc"><ol>'
                '<li><a href="../text/combined.xhtml#info">作者信息</a></li>'
                '<li><a href="../text/combined.xhtml#one">第一章 起点</a></li>'
                '<li><a href="../text/combined.xhtml#two">第二章 继续</a></li>'
                '</ol></nav></body></html>')
        case('good_multianchor_nav', multianchor_nav)
        def dual_samefile_partial_ncx(files):
            multianchor(files)
            files['OPS/pkg/book.opf'] = files['OPS/pkg/book.opf'].replace(
                '<item id="toc" href="../toc/book.ncx" media-type="application/x-dtbncx+xml"/>',
                '<item id="toc" href="../toc/book.ncx" media-type="application/x-dtbncx+xml"/>'
                '<item id="nav" href="../toc/nav.xhtml" media-type="application/xhtml+xml" properties="nav"/>')
            files['OPS/toc/book.ncx'] = ('<ncx><navMap><navPoint><navLabel>'
                '<text>第一章 起点</text></navLabel><content src="../text/combined.xhtml#one"/>'
                '</navPoint></navMap></ncx>')
            files['OPS/toc/nav.xhtml'] = ('<html><body><nav epub:type="toc"><ol>'
                '<li><a href="../text/combined.xhtml#one">第一章 起点</a></li>'
                '<li><a href="../text/combined.xhtml#two">第二章 继续</a></li>'
                '</ol></nav></body></html>')
        case('good_dual_samefile_partial_ncx', dual_samefile_partial_ncx)
        def body_priority(files, authored=True):
            frontmatter(files, not authored)
            files['OPS/text/part 1&x.xhtml'] = '<html><body><h1>第一章 起点</h1><p>正文一</p></body></html>'
            files['OPS/text/part 2&x.xhtml'] = '<html><body><p>第2章 第二站</p><p>正文二</p></body></html>'
            files['OPS/text/part 3&x.xhtml'] = '<html><body><h2>第三章 继续</h2><p>正文三</p></body></html>'
            files['OPS/text/part 4&x.xhtml'] = '<html><body><h1>第四章 终点</h1><p>正文四</p></body></html>'
        case('good_body_priority', body_priority)
        case('good_body_without_nav', lambda f: body_priority(f, False))
        case('good_body_ideographic', lambda f: (body_priority(f), f.__setitem__(
            'OPS/text/part 2&x.xhtml', f['OPS/text/part 2&x.xhtml'].replace('第2章 第二站', '第2章　第二站'))))
        def body_samefile(files):
            multianchor(files)
            files['OPS/text/combined.xhtml'] = ('<html><body><h1>作者信息</h1><p>出版社</p>'
                '<h1>第一章 起点</h1><p>正文一</p>'
                '<p>第2章 第二站</p><p>正文二</p></body></html>')
            files['OPS/toc/book.ncx'] = ('<ncx><navMap><navPoint><navLabel><text>全书</text></navLabel>'
                '<content src="../text/combined.xhtml"/></navPoint></navMap></ncx>')
        case('good_body_samefile', body_samefile)
        def body_partial(files):
            files['OPS/text/part 1&x.xhtml'] = '<html><body><h1>第一章 起点</h1><p>正文一</p></body></html>'
        case('good_body_partial', body_partial)
        def body_false_positive(files):
            files['OPS/text/part 1&x.xhtml'] = ('<html><body><p>第1章说到的人物并不是本章的标题</p>'
                '<h1>无编号标题</h1><p>正文</p></body></html>')
        case('good_body_false_positive', body_false_positive)
        def resources(files):
            files['OPS/text/part 1&x.xhtml'] = ('<html><head><link rel="stylesheet" href="../styles/book.css"/></head>'
                '<body><p class="center">正文</p><img data-src="../images/pic&amp;one.png"/></body></html>')
            files['OPS/styles/book.css'] = '.center{text-align:center}'
            files['OPS/images/pic&one.png'] = b'\x89PNG\r\n\x1a\n\x00\x00\x00\x0dIHDR' + struct.pack('>II', 80, 20)
            files['OPS/images/wrapper.svg'] = '<svg><image href="pic&amp;one.png"/></svg>'
            # SOF follows more than 64 KiB of metadata, past the bounded prefix probe.
            files['OPS/images/late.jpg'] = (b'\xff\xd8' +
                (b'\xff\xe1\xff\xff' + b'x' * 65533) * 2 +
                b'\xff\xc0\x00\x0b\x08\x00\x14\x00\x50\x01\x01\x11\x00\xff\xd9')
            files['OPS/images/broken.jpg'] = b'\xff\xd8\xff\xe1\x00\x20broken'
            # A genuinely large, incompressible unused asset must not reject the entire book.
            files['OPS/images/unused.bin'] = os.urandom(24 * 1024 * 1024)
        case('good_resources', resources)
        def cross_chapter_opt(files):
            files['OPS/pkg/book.opf'] = (
                '<package><manifest>'
                '<item id="c1" href="../text/ch1.xhtml" media-type="application/xhtml+xml"/>'
                '<item id="c2" href="../text/interlude.xhtml" media-type="application/xhtml+xml"/>'
                '<item id="c3" href="../text/ch2.xhtml" media-type="application/xhtml+xml"/>'
                '<item id="c4" href="../text/sub/ch3.xhtml" media-type="application/xhtml+xml"/>'
                '<item id="toc" href="../toc/book.ncx" media-type="application/x-dtbncx+xml"/>'
                '</manifest><spine toc="toc">'
                '<itemref idref="c1"/><itemref idref="c2"/><itemref idref="c3"/><itemref idref="c4"/>'
                '</spine></package>')
            files.pop('OPS/toc/nav.xhtml')
            # 刻意省略第一章目录项，验证载章时顺带解析正文 h1 标题，不再二次解压。
            # Deliberately omit chapter 0 from NCX to verify loading resolves its h1 heading in one pass.
            files['OPS/toc/book.ncx'] = (
                '<ncx><navMap>'
                '<navPoint><navLabel><text>插页</text></navLabel><content src="../text/interlude.xhtml"/></navPoint>'
                '<navPoint><navLabel><text>第二幕</text></navLabel><content src="../text/ch2.xhtml"/></navPoint>'
                '<navPoint><navLabel><text>深层章</text></navLabel><content src="../text/sub/ch3.xhtml"/></navPoint>'
                '</navMap></ncx>')
            files['OPS/styles/book.css'] = (
                '@font-face{font-family:"CustomFace";src:url("../fonts/custom.ttf");}'
                'body{background-image:url("../images/mid.jpg");font-family:"CustomFace",serif;}'
                '.center{text-align:center;}')
            files['OPS/fonts/custom.ttf'] = b'OTTO' + b'\x00' * 64
            # SOF follows 4 KiB of EXIF metadata: misses the 1 KiB probe and hits the 64 KiB pass.
            files['OPS/images/mid.jpg'] = (
                b'\xff\xd8' + b'\xff\xe1' + struct.pack('>H', 4096) + b'x' * 4094 +
                b'\xff\xc0\x00\x0b\x08\x00\x14\x00\x50\x01\x01\x11\x00\xff\xd9')
            files['OPS/text/ch1.xhtml'] = (
                '<html><head><link rel="stylesheet" href="../styles/book.css"/></head>'
                '<body><nav epub:type="toc"><h2>Contents</h2><p><a href="#body">第一幕</a></p></nav>'
                '<h1 id="body">第一幕 标题</h1><p class="center">正文一</p></body></html>')
            files['OPS/text/interlude.xhtml'] = (
                '<html><body><p>无样式插页</p></body></html>')
            files['OPS/text/ch2.xhtml'] = (
                '<html><head><link rel="stylesheet" href="../styles/book.css"/></head>'
                '<body><p class="center">正文二</p></body></html>')
            files['OPS/text/sub/ch3.xhtml'] = (
                '<html><head><link rel="stylesheet" href="../../styles/book.css"/></head>'
                '<body><p class="center">正文三</p></body></html>')
        case('good_cross_chapter_opt', cross_chapter_opt)
        def used_book_faces(files):
            # 未匹配的选择器、图片占位符都不能占槽；启用后共享 CSS 的下一章仍可装载新字体。
            # Unmatched selectors and image placeholders must not claim slots; cached CSS can still supply new faces.
            files['OPS/styles/book.css'] = (
                '@font-face{font-family:Heading;src:url("../fonts/heading-subset.ttf");}'
                '.absent{font-family:Unused}.ornament{font-family:Unused}'
                'body{font-family:Missing} div{font-family:Missing}'
                'h2{font-family:Heading}.verse{font-family:Missing,Broken,Verse,Heading}'
                '.note{font-family:Note}.later{font-family:Later,Verse}'
                '.overflow{font-family:Overflow,Later}.overflow-default{font-family:Overflow}')
            for name in ('heading-subset', 'Verse', 'Unused', 'Broken', 'Note', 'Later', 'Overflow'):
                files[f'OPS/fonts/{name}.ttf'] = b'\x00\x01\x00\x00' + b'\x00' * 64
            prefix = '<html><head><link rel="stylesheet" href="../styles/book.css"/></head><body>'
            chunks = (
                '<div class="ornament"><img src="../images/unused.png"/></div><p>序</p>',
                '<h2>章</h2><div class="verse"><p style="text-align:center">诗一</p><p>诗二</p></div>'
                '<p>文<span class="note">注</span>末</p>',
                '<p class="later">以后</p>',
                '<p class="overflow">末章</p><p class="overflow-default">正文</p>',
            )
            for i, chunk in enumerate(chunks, 1):
                files[f'OPS/text/part {i}&x.xhtml'] = prefix + chunk + '</body></html>'
        case('good_woff1', woff_fixture)
        case('good_used_book_faces', used_book_faces)
        def font_review_runs(files):
            files['OPS/styles/book.css'] = (
                '.a{font-family:Common,BackupA}.b{font-family:Common,BackupB}'
                '.late{font-family:Late}')
            for name in ('Common', 'Late', 'BackupA', 'BackupB'):
                files[f'OPS/fonts/{name}.ttf'] = b'\x00\x01\x00\x00' + bytes(64)
            spans = '<span class="a">A</span><span class="b">B</span>' * 16388
            files['OPS/text/part 1&x.xhtml'] = (
                '<html><head><link rel="stylesheet" href="../styles/book.css"/></head><body>'
                f'<p>{spans}</p><p class="late" id="late"><a href="#late">后来</a></p></body></html>')
        case('good_font_review_runs', font_review_runs)

        def font_review_body(files):
            files['OPS/pkg/book.opf'] = files['OPS/pkg/book.opf'].replace(
                'media-type="application/xhtml+xml"', 'media-type="text/html"')
            files['OPS/styles/book.css'] = (
                'html{font-family:Verse}body{font-family:DefaultFace}.verse{font-family:Missing,Verse}'
                '.plain{font-family:serif}')
            for name in ('DefaultFace', 'Verse'):
                files[f'OPS/fonts/{name}.ttf'] = b'\x00\x01\x00\x00' + bytes(64)
            head = '<head><link rel="stylesheet" href="../styles/book.css"/></head>'
            files['OPS/text/part 1&x.xhtml'] = (
                '<!DOCTYPE html><html>' + head + '<p>继承</p><p class="verse">诗句'
                '<p>恢复</p><div class="verse"><p class="plain">覆写</p><p>末段</div>'
                '<p>外段</p></html>')
            files['OPS/text/part 2&x.xhtml'] = (
                '<html>' + head + '<body class="verse"><p>显式</p>'
                '<p class="plain">不继承</p></body></html>')
            for index, endings in ((3, ''), (4, '</p></li>')):
                files[f'OPS/text/part {index}&x.xhtml'] = (
                    '<html>' + head + '<body><div class="verse"><ul><li><p>列表诗句'
                    + endings + '</ul></div><p id="outside"><a href="#outside">列表外正文</a>'
                    '</p></body></html>')
        case('good_font_review_body', font_review_body)

        def font_review_budget(files, gated=False):
            prefix = 'Unfit,' if gated else ''
            files['OPS/styles/book.css'] = (
                'h1{font-family:Big,Poem}'
                f'.prose{{font-family:{prefix}Small}}.verse{{font-family:{prefix}Poem}}')
            for name, kib in (('Big', 900), ('Small', 150), ('Poem', 160), ('Unfit', 1100)):
                files[f'OPS/fonts/{name}.ttf'] = b'\x00\x01\x00\x00' + bytes(kib * 1024 - 4)
            files['OPS/text/part 1&x.xhtml'] = (
                '<html><head><link rel="stylesheet" href="../styles/book.css"/></head><body>'
                '<h1>大标题</h1><p class="prose">正文</p><p class="verse">诗句</p></body></html>')
        case('good_font_review_budget', font_review_budget)
        case('good_font_review_budget_gated', lambda files: font_review_budget(files, gated=True))
        def large_face(files):
            mib = 1024 * 1024
            for family, size in [('Pixel', 7*mib), ('Fallback', 128), ('Another', 5*mib), ('Later', 128), ('Huge', 8*mib+1)]:
                files[f'OPS/fonts/{family}.ttf'] = b'\0\1\0\0' + bytes(size-4)
            files['OPS/fonts/Fake.ttf'] = b'ttcf' + bytes(4*mib)
            files['OPS/text/part 1&x.xhtml'] = '<html><body><p style="font-family:Huge,Fake,Pixel,Fallback">正文</p></body></html>'
            files['OPS/text/part 2&x.xhtml'] = '<html><body><p style="font-family:Huge,Another,Later">正文</p></body></html>'
        case('good_font_review_large_face', large_face)
        # 仍拒绝这些资源引用，只允许对剩余有效正文开书。
        # These resource references still fail; the remaining valid spine can now open.
        for name, href in (
                ('escape', '../../../escape.xhtml'),
                ('url', 'https://example.org/a.xhtml'),
                ('encoded_scheme', 'https%3a//example.org/a.xhtml'),
                ('file_scheme', 'file:///tmp/a.xhtml'),
                ('data_scheme', 'data:text/plain,hello'),
                ('drive', 'C:/a.xhtml'),
                ('absolute', '/a.xhtml'),
                ('network', '//example.org/a.xhtml'),
                ('encoded_escape', '%2e%2e/%2e%2e/%2e%2e/a.xhtml'),
                ('backslash_escape', r'..\..\..\a.xhtml'),
                ('dot_scheme', './https%3a//example.org/a.xhtml'),
                ('percent', '../text/%XX.xhtml'),
                ('too_long', '../text/' + 'a' * 512 + '.xhtml')):
            case('good_skip_manifest_' + name, replace_opf('../text/part%201%26x.xhtml#start', href))
        case('good_skip_spine_missingref', replace_opf('idref="c2"', 'idref="missing"'))
        case('good_skip_spine_noidref', replace_opf('<itemref idref="c2"/>', '<itemref/>'))
        case('good_skip_spine_missing_entry', lambda f: f.pop('OPS/text/part 2&x.xhtml'))
        case('good_skip_extra_manifest', replace_opf('</manifest>',
             '<item id="unneeded" href="../../../outside.png" media-type="image/png"/></manifest>'))
        case('bad_duplicate', replace_opf('id="c2"', 'id="c1"'))
        case('bad_spine_limit', replace_opf('<itemref idref="c1"/>', '<itemref idref="c1"/>' * 8193))
        for name, change in (
                ('missing', lambda f: f.pop('META-INF/container.xml')),
                ('invalid', lambda f: f.__setitem__('META-INF/container.xml', '<container>')),
                ('traversal', lambda f: f.__setitem__('META-INF/container.xml',
                 '<container><rootfile full-path="../../escape.opf"/></container>')),
                ('wrong_path', lambda f: f.__setitem__('META-INF/container.xml',
                 '<container><rootfile full-path="OPS/missing.opf"/></container>'))):
            case('good_package_' + name, change)

        def emergency(files, reason):
            files.clear()
            if reason == 'nul':
                files['OPS/book.opf'] = '<package>\0</package>'
            elif reason == 'xml':
                files['OPS/book.opf'] = '<package><manifest></wrong>'
            elif reason == 'multiroot':
                files['OPS/book.opf'] = '<package/><package/>'
            for name, label in (('part10.xhtml', 'TEN'), ('part2.htm', 'TWO'),
                                ('part1.html', 'ONE'), ('../escape.html', 'WRONG'),
                                ('OPS/../../escape2.htm', 'WRONG AGAIN'),
                                ('https://example.org/remote.xhtml', 'EXTERNAL')):
                files[name] = f'<html><body><p>{label}</p></body></html>'

        def compatible_paths(files):
            files[r'meta-inf\CONTAINER.XML'] = files.pop('META-INF/container.xml')
            files[r'ops\pkg\tmp\..\BOOK.OPF'] = files.pop('OPS/pkg/book.opf').replace(
                '../text/part%202%26x.xhtml', r'..\Text\.\Part 2%26x.xhtml')
            part = files.pop('OPS/text/part 1&x.xhtml')
            files[r'ops\TEXT\.\PART%201%26x.XHTML'] = part.replace(
                '正文 1 &amp; safe', '正文 1 &amp; safe<img src="../images/../Images/pixel.PNG"/>')
            files[r'ops\text\part 2&x.xhtml'] = files.pop('OPS/text/part 2&x.xhtml')
            files[r'OPS\Images\pixel.png'] = b'\x89PNG\r\n\x1a\n'

        case('good_zip_path_aliases', compatible_paths)
        for reason in ('missing', 'nul', 'xml', 'multiroot'):
            case('good_emergency_spine_' + reason, lambda files, why=reason: emergency(files, why))
        subprocess.run([str(exe)] + [str(p) for p in sorted((ROOT / 'build/book-fixtures/books').glob('*.epub'))] + [str(p) for p in cases], check=True)

        large = work / 'long_5000.epub'
        make_large_book(large)
        large_exe = work / 'large-test'
        subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-g', '-fsanitize=address,undefined',
                        '-I' + str(ROOT / 'tools/book_epub_stubs'), '-I' + str(ROOT / 'tools/zip_host_stubs'),
                        '-I' + str(ROOT / 'main/book'), str(ROOT / 'tools/book_epub_large_host_test.c'),
                        str(ROOT / 'main/book/book_epub.c'), str(ROOT / 'main/reader_engine/re_zip_archive.c'),
                        str(ROOT / 'main/reader_engine/re_zip.c'),
                        str(ROOT / 'main/reader_engine/re_arena.c'),
                        str(ROOT / 'main/reader_engine/re_doc.c'),
                        str(ROOT / 'main/reader_engine/re_dom.c'),
                        str(ROOT / 'main/reader_engine/re_html.c'),
                        str(ROOT / 'main/reader_engine/re_html_entity.c'),
                        str(ROOT / 'main/reader_engine/re_font_obfuscation.c'),
                        str(ROOT / 'main/reader_engine/re_woff1.c'),
                        str(ROOT / 'tools/book_epub_stubs/reader_arena_mm.c'),
                        str(ROOT / 'main/book/html_text.c'), str(ROOT / 'main/reader_engine/re_css_lex.c'), str(ROOT / 'main/reader_engine/re_css_match.c'), str(ROOT / 'main/reader_engine/re_legacy_text.c'), str(ROOT / 'main/reader_engine/re_utf8_scalar.c'), str(ROOT / 'main/book/book_index_cache.c'),
                        str(ROOT / 'main/image/book_image_header.c'),
                        '-lz', '-o', str(large_exe)], check=True)
        subprocess.run([str(large_exe), str(large)], check=True)


if __name__ == '__main__':
    main()
