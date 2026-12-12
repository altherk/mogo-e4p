#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 chopper1026
# SPDX-License-Identifier: GPL-3.0-only
"""由固定 WHATWG 索引生成只读表。 / Generate read-only tables from pinned WHATWG indexes."""

import argparse
import hashlib
import re
from pathlib import Path
from pack_reader_mapping import pack

ROOT = Path(__file__).resolve().parents[1]
SOURCES = {
    "big5": "08e24270c8e95d998c994c03f907e972480dc01f58743e078654cc466203c8ff",
    "gb18030": "746b3c55f1a8ec4b90b451f384437a17fd37cd51cd668456a28071a758d10784",
    "gb18030-ranges": "874c6b6f6f74cf7d427ad228d5b41ddd9354fffd92a2259bf429f86e6baa7a1e",
}


def load(folder, name):
    data = (folder / f"index-{name}.txt").read_bytes()
    if hashlib.sha256(data).hexdigest() != SOURCES[name]:
        raise SystemExit(f"unexpected SHA-256 for index-{name}.txt")
    result = []
    for line in data.decode().splitlines():
        if line and not line.startswith("#"):
            index, scalar, *_ = line.split()
            result.append((int(index), int(scalar, 16)))
    return result


def packed(out, name, values):
    out.append(f"static const uint16_t {name}[{len(values)}] = {{\n")
    for start in range(0, len(values), 16):
        out.append("    " + "".join(f"0x{v:04x}," for v in values[start:start + 16]) + "\n")
    out.append("};\n")


def generate(folder):
    big5 = load(folder, "big5")
    gb = load(folder, "gb18030")
    ranges = load(folder, "gb18030-ranges")
    baseline = (ROOT / "main/book/gbk_table.h").read_text()
    gbk = [int(v, 16) for v in re.findall(r"0x([0-9a-fA-F]+)", baseline)]
    assert len(gb) == len(gbk) == 23940
    out = ["""/*
 * SPDX-FileCopyrightText: WHATWG (Apple, Google, Mozilla, Microsoft)
 * SPDX-License-Identifier: BSD-3-Clause
 * 中文：由固定的 WHATWG 2024-09-18 Big5、GB18030 及范围索引生成。
 * English: Generated from pinned WHATWG Big5, GB18030 and range indexes dated 2024-09-18.
 * License: licenses/WHATWG-Encoding-BSD-3-Clause.txt
 * 冻结：使用 tools/gen_reader_legacy_text_tables.py 生成，不手改。
 * Frozen: Generate with tools/gen_reader_legacy_text_tables.py; do not edit by hand.
 */
#pragma once
#include <stdint.h>

"""]
    # UTF-16 代理位在 BMP 标量中不用，转作扩展区字典索引。
    # BMP scalars never use surrogate slots; use them to index supplementary scalars.
    ext = sorted({cp for _, cp in big5 if cp > 0xFFFF})
    assert len(ext) <= 2048 and all(0x20000 <= cp < 0x30000 for cp in ext)
    slots = {cp: 0xD800 + i for i, cp in enumerate(ext)}
    first = big5[0][0]
    table = [0] * (big5[-1][0] + 1 - first)
    for pointer, cp in big5:
        assert not (0xD800 <= cp <= 0xDFFF)
        table[pointer - first] = slots.get(cp, cp)
    out.append(f"#define TXT_BIG5_FIRST {first}u\n")
    out.append(f"#define TXT_BIG5_COUNT {len(table)}u\n")
    out.append(pack("s_txt_big5", table))
    packed(out, "s_txt_big5_extension", [cp - 0x20000 for cp in ext])
    # 用连续区间覆盖旧 GBK 差异，避免增加一份完整双字节表。
    # Overlay contiguous differences rather than duplicate the legacy two-byte table.
    diff = []
    for pointer, cp in gb:
        assert cp <= 0xFFFF
        if cp == gbk[pointer]:
            continue
        if diff and pointer == diff[-1][1] + 1 and cp == diff[-1][2] + pointer - diff[-1][0]:
            diff[-1][1] = pointer
        else:
            diff.append([pointer, pointer, cp])
    out.append("static const struct { uint16_t first, last, cp; } s_txt_gb18030_overlay[] = {\n")
    for begin, end, cp in diff:
        out.append(f"    {{{begin},{end},0x{cp:04x}}},\n")
    assert ranges[-1] == (189000, 0x10000)
    out.append("};\nstatic const struct { uint16_t pointer, cp; } s_txt_gb18030_ranges[] = {\n")
    for pointer, cp in ranges[:-1]:
        out.append(f"    {{{pointer},0x{cp:04x}}},\n")
    out.append("};\n")
    return "".join(out)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("indexes", type=Path, help="Downloaded indexes from https://encoding.spec.whatwg.org/")
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    output = ROOT / "main/book/book_txt_legacy_tables.inc"
    expected = generate(args.indexes)
    if args.check:
        if output.read_text() != expected:
            raise SystemExit("generated text tables differ from the committed tables")
    else:
        output.write_text(expected)


if __name__ == "__main__":
    main()
