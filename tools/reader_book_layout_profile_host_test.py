#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 mogo
# SPDX-License-Identifier: GPL-3.0-only
"""中文：每书独立排版快照存储的宿主回归。覆盖首次写入建目录、全字段往返、多书隔离与覆盖、
参数校验、哈希与完整路径双重匹配、CRC 与头部损坏、截断、空仓库、容量上限、删除幂等与 .tmp 不残留。
English: Host regression for the per-book layout snapshot store: first-write parent creation, full-field
round trip, per-book isolation and overwrite, argument validation, hash plus full-path matching, CRC and
header corruption, truncation, empty store, capacity limit, idempotent removal and no leftover .tmp.

宿主平台说明 / Host platform notes:
  POSIX 上直接可用。在 Windows/mingw 上需要额外两件事，都通过环境变量注入，不改动仓库源码：
  - MOGO_HOST_POSIX_COMPAT  指向一个兼容头（补 mkdir 双参数形式与 POSIX 覆盖式 rename）。
  - MOGO_HOST_RUNTIME_DIR   指向 ASan 运行时 DLL 所在目录，运行测试时加入 PATH。
"""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
BINARY_DIR = ROOT / "build/book-layout-tests"
BINARY_DIR.mkdir(parents=True, exist_ok=True)

CC = os.environ.get("CC", "cc")
COMPAT = os.environ.get("MOGO_HOST_POSIX_COMPAT")
RUNTIME_DIR = os.environ.get("MOGO_HOST_RUNTIME_DIR")

with tempfile.TemporaryDirectory(dir=ROOT / "build") as folder:
    parent = (Path(folder) / ".readpico").as_posix()
    binary = BINARY_DIR / "layout-profile"
    command = [
        CC, "-std=c11", "-D_DEFAULT_SOURCE", "-Wall", "-Wextra", "-Werror", "-g",
        "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
        "-Itools/book_source_host_stubs", "-Imain",
        f'-DBOOK_LAYOUT_PARENT="{parent}"',
        f'-DBOOK_LAYOUT_PATH="{parent}/book-layouts.bin"',
    ]
    if COMPAT:
        command += ["-include", COMPAT]
    command += [
        "tools/reader_book_layout_profile_host_test.c",
        "main/book/book_layout_profile.c",
        "-o", str(binary),
    ]
    subprocess.run(command, cwd=ROOT, check=True)

    env = os.environ.copy()
    if RUNTIME_DIR:
        env["PATH"] = RUNTIME_DIR + os.pathsep + env.get("PATH", "")
    subprocess.run([str(binary), folder], check=True, env=env)
