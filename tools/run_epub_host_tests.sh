#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 mindreset
# SPDX-License-Identifier: Apache-2.0
# 在已有 zlib 开发包的主机或测试容器运行；本脚本不安装包。
# Run on a host or test container with zlib development headers; this script installs no packages.
# 可复用 read-pico-epub-host:local 镜像，仓库绑定到 /project 后用 bash 执行本文件。
# Reuse read-pico-epub-host:local with the repository mounted at /project and run this file with bash.
# 冻结：仅验证解析与平台替身，不替代 ROM 或真机验收。
# Frozen: Test parsing and platform shims only, never substitute for ROM or device acceptance.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/book-tests

python3 tools/gen_book_fixtures.py
python3 tools/test_zip_reader.py
python3 tools/test_book_epub.py

flags=(-std=c11 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -g -fsanitize=address,undefined -fno-omit-frame-pointer)
includes=(-Itools/book_epub_stubs -Itools/zip_host_stubs -Itools/book_layout_stubs -Imain/book -Icomponents/mobi_codec/include)
cc "${flags[@]}" -Itools/html_text_stubs -Imain/book tools/html_text_host_test.c main/book/html_text.c main/reader_engine/re_css_lex.c main/reader_engine/re_css_match.c main/reader_engine/re_legacy_text.c main/reader_engine/re_utf8_scalar.c -o build/book-tests/epub-html
build/book-tests/epub-html

# 同时链接 TXT 与 EPUB，防止分派变更破坏旧书源。
# Link TXT and EPUB together so dispatch changes retain the existing source behavior.
cc "${flags[@]}" "${includes[@]}" tools/book_source_host_test.c tools/reader_session_no_layout_stubs.c \
    main/book/reader_session.c main/book/book_source.c main/book/re_fmt_epub.c main/book/re_fmt_kf8.c main/book/re_fmt_mobi.c main/book/re_fmt_txt.c main/reader_engine/re_doc.c main/reader_engine/re_dom.c main/reader_engine/re_html.c main/reader_engine/re_html_entity.c main/book/book_txt.c main/book/book_txt_codec.c main/book/gbk.c \
    main/book/book_mobi.c main/book/book_mobi_markup.c main/book/book_kf8.c main/book/book_kf8_indx.c main/book/book_palm_ncx.c main/book/book_palm_toc.c main/book/book_kf8_markup.c \
    components/mobi_codec/palm_doc.c components/mobi_codec/huff_cdic.c \
    main/book/book_epub.c main/reader_engine/re_arena.c main/reader_engine/re_font_obfuscation.c main/reader_engine/re_woff1.c tools/book_epub_stubs/reader_arena_mm.c main/book/book_index_cache.c main/image/book_image_header.c main/reader_engine/re_zip_archive.c main/reader_engine/re_zip.c main/book/html_text.c main/reader_engine/re_css_lex.c main/reader_engine/re_css_match.c main/reader_engine/re_legacy_text.c main/reader_engine/re_utf8_scalar.c \
    -lz -o build/book-tests/epub-source
shopt -s nullglob
fixtures=(build/book-fixtures/books/*.txt build/book-fixtures/books/*.epub)
build/book-tests/epub-source "${fixtures[@]}"
