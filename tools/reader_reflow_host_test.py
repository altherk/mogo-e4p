#!/usr/bin/env python3
"""中文：编译真实重排模块并注入失败。/ English: Compile real reflow control and inject failures."""
from pathlib import Path
import subprocess
import tempfile
from home_cover_cache_host_test import function

ROOT = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix="reader-reflow-") as directory:
    work = Path(directory)
    binary = work / "reflow"
    (work / "esp_log.h").write_text(
        "#pragma once\nvoid reflow_test_log(const char *, const char *, ...);\n"
        "#define ESP_LOGW(...) reflow_test_log(__VA_ARGS__)\n#define ESP_LOGI(...) reflow_test_log(__VA_ARGS__)\n"
    )
    (work / "esp_heap_caps.h").write_text(
        "#pragma once\n#include <stddef.h>\n#define MALLOC_CAP_SPIRAM 1\n#define MALLOC_CAP_8BIT 2\n"
        "size_t heap_caps_get_free_size(unsigned);\nsize_t heap_caps_get_largest_free_block(unsigned);\n"
    )
    book = ROOT / "main/apps/app_book.c"
    (work / "font_reflow_adapter.inc").write_text("\n".join(
        function(name, book).replace("s_reader_session.position", "position")
        for name in ("reader_page_offset", "reader_font_layout_failed", "select_reading_font_item")
    ))
    subprocess.run([
        "cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-g",
        "-fsanitize=address,undefined", "-I" + directory, "-Itools/book_layout_stubs", "-Itools/book_source_host_stubs",
        "-Imain/book", "-Imain", "-Imain/settings", "tools/reader_reflow_host_test.c", "main/book/reader_reflow.c",
        "main/book/reader_font_reflow.c",
        "-o", str(binary),
    ], cwd=ROOT, check=True)
    subprocess.run([str(binary)], cwd=ROOT, check=True)
