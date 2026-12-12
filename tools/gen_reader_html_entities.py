#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 chopper1026
# SPDX-License-Identifier: GPL-3.0-only
"""生成有界实体表，基于 WHATWG HTML 标准数据。/ Pack the normative WHATWG HTML entity table."""
import argparse
import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "main/reader_engine/re_html_entities.inc"


def varint(v):
    while v >= 128:
        yield (v & 127) | 128
        v >>= 7
    yield v


# 字母表沿用 ASCII 字典序，每个字符占 6 位。/ Preserve ASCII order while encoding each alphanumeric in six bits.
NAME_ALPHABET = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"


def pack_suffix(suffix):
    lane = bits = 0
    for char in suffix:
        lane |= NAME_ALPHABET.index(char) << bits
        bits += 6
        if bits >= 8:
            yield lane & 255
            lane >>= 8
            bits -= 8
    if bits:
        yield lane


def generate(raw):
    data = json.loads(raw)
    names = sorted(key[1:-1] for key in data if key.endswith(";"))
    packed, offsets = [], []
    prev = ""
    legacy_max = 0
    for i, name in enumerate(names):
        if i % 16 == 0:
            offsets.append(len(packed))
            prev = ""
        n = 0
        while n < min(len(name), len(prev)) and prev[n] == name[n]:
            n += 1
        suffix = name[n:]
        cps = data[f"&{name};"]["codepoints"]
        legacy = f"&{name}" in data
        assert not legacy or cps == data[f"&{name}"]["codepoints"]
        if legacy:
            legacy_max = max(legacy_max, len(name))
        assert len(name) <= 31 and len(cps) in (1, 2)
        assert suffix
        # 两个三位长度字段；前缀 7、后缀 0 表示后随的扩展字节。
        # Two 3-bit lengths; prefix 7 and suffix 0 introduce a full length byte.
        size = len(suffix)
        packed.append((min(n, 7) << 3) | (size if size < 8 else 0) |
                      (128 if legacy else 0) | (64 if len(cps) == 2 else 0))
        if n >= 7:
            packed.append(n)
        if size >= 8:
            packed.append(size)
        packed.extend(pack_suffix(suffix))
        for cp in cps:
            packed.extend(varint(cp))
        prev = name
    assert len(packed) <= 65535
    def rows(seq, n):
        return "\n".join("    " + ", ".join(str(x) for x in seq[i:i+n]) + "," for i in range(0, len(seq), n))
    return f'''/*
 * SPDX-FileCopyrightText: WHATWG (Apple, Google, Mozilla, Microsoft)
 * SPDX-License-Identifier: BSD-3-Clause
 * 中文：标准实体数据转换结果，不手改；见 licenses/WHATWG-Encoding-BSD-3-Clause.txt。
 * English: Generated from normative HTML entity data; do not edit. See licenses/WHATWG-Encoding-BSD-3-Clause.txt.
 * Source: https://html.spec.whatwg.org/entities.json
 * SHA256: {hashlib.sha256(raw).hexdigest()}
 */
#define HTML_ENTITY_COUNT {len(names)}u
#define HTML_ENTITY_LEGACY_MAX {legacy_max}u
static const uint16_t entity_blocks[] = {{
{rows(offsets, 12)}
}};
static const uint8_t entity_data[] = {{
{rows(packed, 20)}
}};
'''


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("entities_json", type=Path)
    cli.add_argument("--check", action="store_true")
    args = cli.parse_args()
    expected = generate(args.entities_json.read_bytes())
    if args.check:
        assert OUTPUT.read_text() == expected, "HTML entity table drift"
    else:
        OUTPUT.write_text(expected)


if __name__ == "__main__":
    main()
