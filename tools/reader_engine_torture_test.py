#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 chopper1026
# SPDX-License-Identifier: GPL-3.0-only
"""合成阅读引擎夹具并经 ASan/UBSan 运行。/ Generate synthetic reader-engine fixtures and run under ASan/UBSan."""
import html.entities
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    with tempfile.TemporaryDirectory(prefix="reader-engine-") as td:
        path = Path(td)
        names = path / "entity-vectors.txt"
        names.write_text("".join(f"{name} {s.encode().hex()}\n" for name, s in sorted(html.entities.html5.items())),
                         encoding="ascii")
        exe = path / "reader-engine-host"
        sources = [f"main/reader_engine/re_{s}.c" for s in ("arena", "chapter", "css", "css_lex", "css_match", "css_selector", "css_values", "doc", "dom", "footnote", "html", "html_entity", "img_cache", "layout_h", "layout_v", "legacy_text", "line_edge", "nav_stack", "paint", "position_map", "utf8_scalar", "woff1", "xpointer", "xpointer_wire", "zip")]
        subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-g", "-D_DEFAULT_SOURCE",
                        "-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-Itools/book_epub_stubs",
                        "-Itools/zip_host_stubs", "-Imain/reader_engine", *sources, "tools/reader_engine_host_test.c",
                        "-lz", "-o", str(exe)], cwd=ROOT, check=True)
        subprocess.run([str(exe), str(names)], cwd=ROOT, check=True)


if __name__ == "__main__":
    main()
