#!/usr/bin/env python3
"""中文：以真实书源和分配跟踪核对容量归属、解析借用、失败与重复退出。
English: Check ownership capacities, parser borrows, failures and repeated exit using real sources and tracked allocations.
"""
from pathlib import Path
import hashlib
import json
import subprocess
import struct
import zipfile
import tempfile
import summarize_reader_memory as summary
from test_book_epub import IDPF_OBFUSCATION, encryption_xml, make_book, make_large_book, obfuscated_font
from test_book_mobi import make_mobi, make_palmdoc
from test_book_kf8 import make_kf8
from test_zip_reader import add_zip64_end

ROOT = Path(__file__).resolve().parents[1]



def test_summary(folder):
    record = 'READER_SOURCE_MEMORY v=1 event=reader_exit ' + ' '.join(
        field+'='+('3' if field == 'id' else '0') for field in summary.SOURCE_FIELDS)
    present = record.replace('event=reader_exit', 'event=present').replace('epub_text=0', 'epub_text=100')
    samples = summary.parse_source_samples(present+'\n'+record+'\n'+record)
    result = summary.summarize_source(samples)
    assert result['reader_exit']['samples'] == 2
    assert result['reader_exit']['fields']['listed_capacity']['max'] == 0
    assert result['present']['fields']['listed_capacity']['first'] == 100
    for invalid in (record.replace('v=1','v=2'), record+' id=1', record+' extra=1',
                    record.replace('zip_names=0',''), record.replace('open_files=0','open_files=2'),
                    record.replace('epub_text=0','epub_text=-1'), record.replace('id=3','id=３'),
                    record.replace('event=reader_exit','event=unknown')):
        try:
            summary.parse_source_samples(invalid)
        except ValueError:
            pass
        else:
            raise AssertionError('invalid source record accepted: '+invalid)
    legacy = 'READER_MEMORY v=1 event=reader_exit '+' '.join(field+'=0' for field in summary.FIELDS)
    assert not summary.parse_source_samples(legacy)
    log, report = folder/'mixed.log', folder/'summary.json'
    log.write_text(legacy+'\n'+present+'\n'+record+'\n'+record)
    subprocess.run(['python3', 'tools/summarize_reader_memory.py', str(log), '--output', str(report)],
                   cwd=ROOT, check=True)
    data = json.loads(report.read_text())
    assert data['log_sha256'] == hashlib.sha256(log.read_bytes()).hexdigest()
    assert data['source_events'] == result and data['events']['reader_exit']['samples'] == 1
    print('PASS: source schema, unsigned values, duplicate/partial rejection, repeated events, legacy coexistence and log hash')



def main():
    with tempfile.TemporaryDirectory(prefix='source-memory-') as directory:
        folder = Path(directory)
        test_summary(folder)
        def add_embedded_font(files):
            files['meta-inf/CONTAINER.XML'] = files.pop('META-INF/container.xml')
            files['OPS/pkg/book.opf'] = files['OPS/pkg/book.opf'].replace('<package>',
                '<package unique-identifier="book"><metadata><identifier id="book">example</identifier></metadata>')
            files['OPS/fonts/Example.ttf'] = obfuscated_font(b'OTTO' + b'\0' * 64, hashlib.sha1(b'example').digest(), 1040)
            files['META-INF/encryption.xml'] = encryption_xml((IDPF_OBFUSCATION, 'OPS/fonts/Example.ttf'))
            files['OPS/styles/example.css'] = (
                '@font-face{font-family:Example;src:url("../fonts/Example.ttf");}'
                'body{font-family:Example;}')
            for name in list(files):
                if name.startswith('OPS/text/'):
                    files[name] = files[name].replace('<html>', '<html><head>'
                        '<link rel="stylesheet" href="../styles/example.css"/></head>', 1)
            files['OPS/notes.xhtml'] = ('<html><body><p id="fn1">[1] Cross-chapter EPUB footnote.</p>'
                                      '<p>Body <a id="mid">[2]</a> prose.</p>'
                                      '<a name="empty"></a><p><em>[12]</em> 你好<span>呀</span><br>Do not include</p>'
                                      '<p><a id="tail">[3]</a> First&nbsp;only<span hidden> wrong</span></p>'
                                      '<p id="hidden" hidden>Hidden note</p></body></html>')
        make_book(folder / 'small.epub', add_embedded_font)
        # 旧整章分配超过 96 KiB，流式正文只需要小窗口。前后两张内联表验证样式顺序；注释中的伪样式不能劫持后续规则。
        # The old whole-chapter allocation exceeds 96 KiB. Split the source and check inline cascade order and skipped comment styles.
        make_large_book(folder / 'large.epub', 256, first_page=(
            '<html><head><style>.frame p{text-align:left}</style>'
            '<!--' + ('padding x' * 11000) + '<style>.frame p{text-align:justify}</style>-->'
            '<style>.frame > p{text-align:right}</style></head>'
            '<body><h1>第1章 记录</h1><p><a href="#target">转到正文</a></p><div class="frame">'
            '<!--' + ('boundary ' * 1013) + '--><p id="target">投影正文</p></div></body></html>'))
        (folder / 'sample.txt').write_text('第一章 开始\n正文\n第二章 返回\n正文\n')
        make_mobi(folder / 'sample.mobi', hybrid=True)
        make_kf8(folder / 'sample.azw3', compression=17480, hybrid=True)
        (folder / 'parts.txt').write_text(''.join(f'{n+2}.第{n}章 测试\n正文\n'
                                                 for n in range(1, 81)))
        # 同时验证真实开书分派与容错目录，而不是只验证书源探测器。
        # Exercise real source dispatch and directory tolerance, not only the format probe.
        make_kf8(folder / 'pure-kf8.MOBI', hybrid=False)
        epub = bytearray((folder / 'small.epub').read_bytes())
        with zipfile.ZipFile(folder / 'small.epub') as z:
            for info in z.infolist():
                struct.pack_into('<III', epub, info.header_offset + 14, 0, 0, 0)
        (folder / 'zip64.txt').write_bytes(add_zip64_end(epub))
        make_kf8(folder / 'guide.azw3', html_toc='guide', hybrid=True)
        first = b'Literal <tag> &amp; Caf\xe9 \x80\n'
        palm = [first.ljust(4096, b' ')] + [b'x' * 4096] * 25 + [b'Last record.\n']
        make_palmdoc(folder / 'palm-raw.txt', 1, palm)
        make_palmdoc(folder / 'palm-compressed.mobi', 2, palm)
        make_mobi(folder / 'pure-mobi.AZW3')
        (folder / 'hybrid.MOBI').write_bytes((folder / 'sample.azw3').read_bytes())
        make_kf8(folder / 'bad-boundary.azw3', hybrid=True, bad_boundary=True)
        broken = bytearray(78)
        broken[60:68] = b'BOOKMOBI'
        (folder / 'broken.txt').write_bytes(broken)
        # 拦截比原章更小的分配；含跨记录注释、旧编码、样式以及脚注实体落点。
        # Block allocations smaller than the raw chapter, with cross-record comments, legacy encoding, CSS and a note landing inside an entity.
        pad = (b'<!--' + b'x' * 5000 + b'-->') * 20
        def base32(n):
            chars = '0123456789ABCDEFGHIJKLMNOPQRSTUV'
            return ''.join(chars[(n >> shift) & 31] for shift in range(45, -1, -5)).encode()
        for ext, uri, make in (
                ('mobi', b"filepos='0000000000'", make_mobi),
                ('azw3', b"href='kindle:pos:fid:0000:off:0000000000'", make_kf8)):
            raw = (b'<style>.end{text-align:right}</style><p><a ' + uri + b'>Open</a></p>' + pad +
                   b'<p class=end>&amp; Caf\xe9 \x80</p>' + (b'<mbp:pagebreak/>' if ext == 'azw3' else b''))
            site = raw.index(b'&amp;') + 2
            dest = base32(site) if ext == 'azw3' else f'{site:010d}'.encode()
            raw = raw.replace(b'0000000000', dest, 1)
            make(folder / f'large.{ext}', encoding=1252, **({'paired_body': raw} if ext == 'azw3' else {'raw': raw}))
        (folder / 'sdkconfig.h').write_text('#define CONFIG_READER_PERF 1\n#define CONFIG_READER_MEMORY 1\n')
        heap = (ROOT / 'tools/book_epub_stubs/esp_heap_caps.h').read_text()
        (folder / 'esp_heap_caps.h').write_text(heap + '\nsize_t heap_caps_get_allocated_size(void *pointer);\n')
        flags = ['cc', '-std=c11', '-D_DEFAULT_SOURCE', '-Wall', '-Wextra', '-Werror', '-g',
                 '-fsanitize=address,undefined', '-fno-omit-frame-pointer', '-I'+str(folder),
                 '-Itools/book_epub_stubs', '-Itools/zip_host_stubs', '-Itools/book_layout_stubs', '-DMOGO_EPUB_TEST_PROSE',
                 '-Imain', "-Imain/diagnostics", '-Imain/book', '-Icomponents/mobi_codec/include']
        objects = []
        for name in ('book_source', 're_fmt_epub', 're_fmt_kf8', 're_fmt_mobi', 're_fmt_txt', 'book_txt', 'book_txt_codec', 'gbk', 'book_epub', 'book_index_cache',
                     'book_mobi', 'book_mobi_markup', 'book_kf8', 'book_kf8_indx', 'book_palm_ncx', 'book_palm_toc', 'book_kf8_markup',
                     'palm_doc', 'huff_cdic', 'book_image_header', 're_zip_archive', 'html_text', 're_legacy_text', 're_utf8_scalar', 're_doc', 're_zip', 're_arena', 're_font_obfuscation', 're_woff1', 're_dom', 're_html', 're_html_entity', 're_css', 're_css_lex', 're_css_match', 're_css_selector', 're_css_values', 'reader_arena_mm'):
            obj = folder / (name+'.o')
            source = ('components/mobi_codec/' if name in ('palm_doc', 'huff_cdic') else
                      'main/image/' if name == 'book_image_header' else
                      'main/reader_engine/' if name in ('re_zip_archive', 're_legacy_text', 're_utf8_scalar', 're_doc', 're_zip', 're_arena', 're_font_obfuscation', 're_woff1', 're_dom', 're_html', 're_html_entity', 're_css', 're_css_lex', 're_css_match', 're_css_selector', 're_css_values') else
                      'tools/book_epub_stubs/' if name == 'reader_arena_mm' else 'main/book/') + name + '.c'
            subprocess.run(flags + ['-Dmalloc=tracked_malloc', '-Dcalloc=tracked_calloc',
                                   '-Drealloc=tracked_realloc', '-Dfree=tracked_free',
                                   '-c', source, '-o', str(obj)], cwd=ROOT, check=True)
            objects.append(str(obj))
        exe = folder / 'source-memory'
        subprocess.run(flags + ['tools/reader_source_memory_host_test.c', *objects, '-lz', '-o', str(exe)],
                       cwd=ROOT, check=True)
        subprocess.run([str(exe), str(folder/'sample.txt'), str(folder/'small.epub'),
                        str(folder/'large.epub'), str(folder/'sample.mobi'), str(folder/'sample.azw3'),
                        str(folder/'parts.txt'), str(folder/'pure-kf8.MOBI'), str(folder/'zip64.txt'), str(folder/'guide.azw3'),
                        *(str(folder/n) for n in ('palm-raw.txt', 'palm-compressed.mobi', 'pure-mobi.AZW3',
                                                   'hybrid.MOBI', 'bad-boundary.azw3', 'broken.txt',
                                                   'large.mobi', 'large.azw3'))],
                       cwd=ROOT, check=True)
        # 产品和纯计时配置不得引入资源遍历符号。/ Product and timing-only configurations must not introduce resource-walk symbols.
        for config in ('#define CONFIG_READER_PERF 0\n',
                       '#define CONFIG_READER_PERF 1\n#define CONFIG_READER_MEMORY 0\n'):
            (folder/'sdkconfig.h').write_text(config)
            for name in ('book_source', 're_fmt_epub', 're_fmt_kf8', 're_fmt_mobi', 're_fmt_txt', 'book_epub', 'book_mobi', 'book_kf8', 're_zip_archive'):
                obj = folder/(name+'-disabled.o')
                src_dir = 'main/reader_engine/' if name == 're_zip_archive' else 'main/book/'
                subprocess.run(flags+['-c', src_dir+name+'.c', '-o', str(obj)], cwd=ROOT, check=True)
                assert 'memory_stats' not in subprocess.check_output(['nm', str(obj)], text=True)
        print('PASS: source walks absent from product and timing-only objects')


if __name__ == '__main__':
    main()
