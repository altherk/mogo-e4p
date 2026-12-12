#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 mindreset
# SPDX-License-Identifier: Apache-2.0
# 在仓库根目录运行；产物仅在build。/ Run from the repository root; artifacts stay in build.
# EPUB主机解压替身需要zlib开发包。/ The EPUB host inflate shim requires zlib development headers.
set -euo pipefail
mkdir -p build/book-tests
python3 tools/gen_book_fixtures.py
python3 tools/gen_book_hyphen_en.py --check
flags=(-std=c11 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -g -fsanitize=address,undefined -fno-omit-frame-pointer -Imain/book -Imain -Imain/diagnostics -Imain/display -Imain/settings)
if [[ "$(uname -s)" == Darwin ]]; then link_gc=(-Wl,-dead_strip); else link_gc=(-Wl,--gc-sections); fi
gcc "${flags[@]}" -Itools/book_epub_stubs -Itools/zip_host_stubs -Itools/book_layout_stubs -Icomponents/mobi_codec/include tools/book_source_host_test.c tools/reader_session_no_layout_stubs.c main/book/reader_session.c main/book/book_source.c main/book/re_fmt_epub.c main/book/re_fmt_kf8.c main/book/re_fmt_mobi.c main/book/re_fmt_txt.c main/reader_engine/re_doc.c main/reader_engine/re_dom.c main/reader_engine/re_html.c main/reader_engine/re_html_entity.c main/book/book_index_cache.c main/book/book_txt.c main/book/book_txt_codec.c main/book/gbk.c main/book/book_epub.c main/reader_engine/re_arena.c main/reader_engine/re_font_obfuscation.c main/reader_engine/re_woff1.c tools/book_epub_stubs/reader_arena_mm.c main/book/book_mobi.c main/book/book_mobi_markup.c main/book/book_kf8.c main/book/book_kf8_indx.c main/book/book_palm_ncx.c main/book/book_palm_toc.c main/book/book_kf8_markup.c components/mobi_codec/palm_doc.c components/mobi_codec/huff_cdic.c main/image/book_image_header.c main/reader_engine/re_zip_archive.c main/reader_engine/re_zip.c main/book/html_text.c main/reader_engine/re_css_lex.c main/reader_engine/re_css_match.c main/reader_engine/re_legacy_text.c main/reader_engine/re_utf8_scalar.c -lz -o build/book-tests/source
gcc "${flags[@]}" -Itools/book_storage_stubs -DPROGRESS_PARENT='"."' -Itools/ota_stubs -Drename=progress_test_rename tools/book_storage_host_test.c main/book/book_progress.c main/book/book_progress_store.c main/reader_engine/re_xpointer_wire.c -o build/book-tests/progress
gcc "${flags[@]}" -Imain -Imain/diagnostics -Imain/display -Imain/settings -Itools/book_storage_stubs -Icomponents/board_support/include -Itools/ota_stubs tools/book_store_host_test.c -o build/book-tests/store
gcc "${flags[@]}" tools/book_policy_host_test.c main/book/reader_turn.c -o build/book-tests/policy
build/book-tests/source build/book-fixtures/books/*.txt build/book-fixtures/books/*.epub
build/book-tests/progress
build/book-tests/store
build/book-tests/policy
gcc "${flags[@]}" -Itools/ui_gesture_stubs -Imain/ui tools/ui_gesture_host_test.c main/ui/ui_gesture.c -o build/book-tests/gesture
gcc "${flags[@]}" -ffunction-sections -fdata-sections "${link_gc[@]}" -Itools/ui_gesture_stubs -Itools/html_text_stubs -Imain -Imain/diagnostics -Imain/display -Imain/settings -Imain/ui -Imain/font tools/ui_kit_host_test.c main/ui/ui_kit.c -o build/book-tests/ui_kit
build/book-tests/gesture
build/book-tests/ui_kit
gcc "${flags[@]}" -Itools/html_text_stubs tools/html_text_host_test.c main/book/html_text.c main/reader_engine/re_css_lex.c main/reader_engine/re_css_match.c main/reader_engine/re_legacy_text.c main/reader_engine/re_utf8_scalar.c -o build/book-tests/html
build/book-tests/html
python3 tools/book_txt_cache_host_test.py
