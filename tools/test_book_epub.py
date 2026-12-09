#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 mindreset
# SPDX-License-Identifier: Apache-2.0
"""中文：生成有界 EPUB 元数据测试。/ English: Generate bounded EPUB metadata tests.
冻结：仅测试，不写产品构建。/ Frozen: Tests only, no product build writes.
"""
from pathlib import Path
import struct
import os
import subprocess
import tempfile
import zipfile

from test_zip_reader import empty_stored_size_quirk

ROOT = Path(__file__).resolve().parents[1]


def make_large_book(path, chapters=5000):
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
            archive.writestr(f'OPS/text/ch{i}.xhtml',
                             f'<html><body><h1>第{i}章 {title}</h1><p>正文 {i}</p></body></html>')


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
#include "zip_reader.h"
size_t heading_prefix_calls, heading_full_calls, heading_prefix_bytes;
static esp_err_t count_prefix(zip_reader_t *zip, int index, void *dst, size_t cap) {
    ++heading_prefix_calls; heading_prefix_bytes += cap;
    return zip_extract_prefix(zip, index, dst, cap);
}
static esp_err_t count_full(zip_reader_t *zip, int index, void *dst, size_t cap) {
    ++heading_full_calls;
    return zip_extract(zip, index, dst, cap);
}
#define zip_extract_prefix count_prefix
#define zip_extract count_full
''' + (ROOT / 'main/book/book_epub.c').read_text())
        exe = work / 'test'
        subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-g', '-fsanitize=address,undefined',
                        '-DMOGO_EPUB_TEST_HEADING_IO',
                        '-I' + str(ROOT / 'tools/book_epub_stubs'), '-I' + str(ROOT / 'tools/zip_host_stubs'),
                        '-I' + str(ROOT / 'main/book'), str(ROOT / 'tools/book_epub_host_test.c'),
                        str(epub_source), str(ROOT / 'main/book/zip_reader.c'),
                        str(ROOT / 'main/book/html_text.c'), str(cache_source),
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



def main():
    test_recovered_toc_cache()
    with tempfile.TemporaryDirectory(prefix='book-epub-') as temp:
        work = Path(temp)
        exe = work / 'test'
        subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-g', '-fsanitize=address,undefined',
                        '-DMOGO_EPUB_TEST_HEAP_BUDGET',
                        '-I' + str(ROOT / 'tools/book_epub_stubs'), '-I' + str(ROOT / 'tools/zip_host_stubs'),
                        '-I' + str(ROOT / 'main/book'), str(ROOT / 'tools/book_epub_host_test.c'),
                        str(ROOT / 'main/book/book_epub.c'), str(ROOT / 'main/book/zip_reader.c'),
                        str(ROOT / 'main/book/html_text.c'), str(ROOT / 'main/book/book_index_cache.c'),
                        str(ROOT / 'main/image/book_image_header.c'),
                        '-lz', '-o', str(exe)], check=True)
        cases = []

        def case(name, edit=None):
            file = work / (name + '.epub'); make_book(file, edit); cases.append(file)

        def replace_opf(old, new):
            return lambda files: files.__setitem__('OPS/pkg/book.opf', files['OPS/pkg/book.opf'].replace(old, new))

        case('good_paths')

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
        case('bad_escape', replace_opf('../text/part%201%26x.xhtml#start', '../../../escape.xhtml'))
        case('bad_url', replace_opf('../text/part%201%26x.xhtml#start', 'https://example.org/a.xhtml'))
        for name, href in (
                ('encoded_scheme', 'https%3a//example.org/a.xhtml'),
                ('file_scheme', 'file:///tmp/a.xhtml'),
                ('data_scheme', 'data:text/plain,hello'),
                ('drive', 'C:/a.xhtml'),
                ('absolute', '/a.xhtml'),
                ('network', '//example.org/a.xhtml'),
                ('encoded_escape', '%2e%2e/%2e%2e/%2e%2e/a.xhtml')):
            case('bad_' + name, replace_opf('../text/part%201%26x.xhtml#start', href))
        case('bad_percent', replace_opf('../text/part%201%26x.xhtml#start', '../text/%XX.xhtml'))
        case('bad_duplicate', replace_opf('id="c2"', 'id="c1"'))
        case('bad_missingref', replace_opf('idref="c2"', 'idref="missing"'))
        case('bad_nul', replace_opf('</package>', '\0</package>'))
        case('bad_xml', replace_opf('</manifest>', '</wrong>'))
        case('bad_multiroot', replace_opf('</package>', '</package><extra/>'))
        case('bad_spine_limit', replace_opf('<itemref idref="c1"/>', '<itemref idref="c1"/>' * 8193))
        case('bad_container', lambda f: f.__setitem__('META-INF/container.xml', '<container><rootfile full-path="../../escape.opf"/></container>'))
        subprocess.run([str(exe)] + [str(p) for p in sorted((ROOT / 'build/book-fixtures/books').glob('*.epub'))] + [str(p) for p in cases], check=True)

        large = work / 'long_5000.epub'
        make_large_book(large)
        large_exe = work / 'large-test'
        subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-g', '-fsanitize=address,undefined',
                        '-I' + str(ROOT / 'tools/book_epub_stubs'), '-I' + str(ROOT / 'tools/zip_host_stubs'),
                        '-I' + str(ROOT / 'main/book'), str(ROOT / 'tools/book_epub_large_host_test.c'),
                        str(ROOT / 'main/book/book_epub.c'), str(ROOT / 'main/book/zip_reader.c'),
                        str(ROOT / 'main/book/html_text.c'), str(ROOT / 'main/book/book_index_cache.c'),
                        str(ROOT / 'main/image/book_image_header.c'),
                        '-lz', '-o', str(large_exe)], check=True)
        subprocess.run([str(large_exe), str(large)], check=True)


if __name__ == '__main__':
    main()
