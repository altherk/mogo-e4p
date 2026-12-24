#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 chopper1026
# SPDX-License-Identifier: GPL-3.0-only
# 中文：真实字典、选区与渲染观察回归，启用 ASan/UBSan。/ English: Actual dictionary, selection and observed renderer checks with sanitizers.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/dictionary-tests
# 字典读取器只用无状态堆替身，故把 book_source_host_stubs 排在前面，避免引入带失败注入的布局替身。
# The dictionary reader only needs the stateless heap shim, so book_source_host_stubs comes first.
flags=(-std=c11 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -g -fsanitize=address,undefined -fno-omit-frame-pointer -Itools/book_source_host_stubs -Itools/book_layout_stubs -Imain/book)
cc "${flags[@]}" tools/reader_selection_host_test.c main/book/reader_selection.c main/book/reader_sweep.c -o build/dictionary-tests/selection
cc "${flags[@]}" tools/dictionary_host_test.c main/book/book_dictionary.c main/book/book_dictionary_catalog.c main/book/book_dictionary_stardict.c main/book/gbk.c main/book/reader_selection.c -lz -o build/dictionary-tests/dictionary
build/dictionary-tests/selection
python3 tools/reader_dictionary_host_test.py
python3 tools/reader_stardict_host_test.py
python3 tools/reader_dictionary_build_host_test.py
python3 tools/reader_english_dictionary_host_test.py
python3 tools/reader_dictionary_worker_host_test.py
python3 tools/reader_dictionary_ui_host_test.py
python3 tools/reader_dictionary_view_host_test.py
python3 tools/ui_refresh_feedback_host_test.py
python3 tools/ttf_glyph_positions_host_test.py
