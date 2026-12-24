#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 mogo
# SPDX-License-Identifier: GPL-3.0-only
"""中文：构建原创 StarDict 夹具并运行真实读取器，覆盖归一、截断与格式边界。
English: Build original StarDict fixtures and run the actual reader across folding, truncation and format boundaries.

宿主平台说明 / Host platform notes:
  POSIX 上直接可用，编译器取环境变量 CC（缺省 cc），与基线其余套件保持一致。
  本套件不需要 MOGO_HOST_POSIX_COMPAT：测试与被测源码都不调用 mkdir/rename，
  测试内的 make_dir 已按 _WIN32 自行分流。
  在 Windows/mingw 上需要两件事，都通过环境变量注入，不改动仓库源码：
  - MOGO_HOST_RUNTIME_DIR   指向 ASan 运行时 DLL 所在目录，运行测试时加入 PATH。
  - MOGO_HOST_EXTRA_FLAGS   追加到编译命令的额外参数（空格分隔），用于自建 zlib 的 -I/-L。
"""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
BINARY_DIR = ROOT / "build/dictionary-tests"
BINARY_DIR.mkdir(parents=True, exist_ok=True)

CC = os.environ.get("CC", "cc")
RUNTIME_DIR = os.environ.get("MOGO_HOST_RUNTIME_DIR")
EXTRA = os.environ.get("MOGO_HOST_EXTRA_FLAGS", "").split()

with tempfile.TemporaryDirectory(dir=ROOT / "build") as folder:
    binary = BINARY_DIR / "stardict"
    command = [
        CC, "-std=c11", "-D_DEFAULT_SOURCE", "-Wall", "-Wextra", "-Werror", "-g",
        "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
        "-Itools/book_source_host_stubs", "-Itools/book_layout_stubs", "-Imain/book",
        *EXTRA,
        "tools/reader_stardict_host_test.c", "main/book/book_dictionary.c",
        "main/book/book_dictionary_catalog.c", "main/book/book_dictionary_stardict.c",
        "main/book/gbk.c", "main/book/reader_selection.c", "-lz",
        "-o", str(binary),
    ]
    subprocess.run(command, cwd=ROOT, check=True)

    env = os.environ.copy()
    if RUNTIME_DIR:
        env["PATH"] = RUNTIME_DIR + os.pathsep + env.get("PATH", "")
    subprocess.run([str(binary), folder], check=True, env=env)
