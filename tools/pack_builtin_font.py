#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 chopper1026
# SPDX-License-Identifier: GPL-3.0-only
"""将原始内置 TTF 的简单轮廓按字形边界打包。
Pack the built-in TTF's simple outlines at glyph boundaries without changing the source face.
"""
import argparse
import bisect
import struct
import zlib
from pathlib import Path

BLOCK_MAX = 8192
OUTLINE_MAX = 1152


def pack(raw: bytes) -> bytes:
    def need(ok: bool, what: str) -> None:
        if not ok:
            raise ValueError(what)

    need(len(raw) >= 12 and raw[:4] == b"\x00\x01\x00\x00", "expected a TrueType face")
    count = struct.unpack_from(">H", raw, 4)[0]
    directory_end = 12 + count * 16
    need(0 < count <= 32 and directory_end <= len(raw), "invalid table directory")
    tables = {}
    for tag, _, off, size in struct.iter_unpack(">4sIII", raw[12:directory_end]):
        need(tag not in tables and off >= directory_end and off + size <= len(raw), "invalid SFNT table bounds")
        tables[tag] = (off, size)
    need(set(tables) >= {b"glyf", b"loca", b"maxp", b"head", b"cmap", b"hhea", b"hmtx"}, "missing required tables")
    outline_off, outline_size = tables[b"glyf"]
    end = outline_off + outline_size
    need(outline_size > 0, "missing outline bytes")
    for tag, (off, size) in tables.items():
        if tag != b"glyf":
            need(off + size <= outline_off or off >= end, "non-outline table overlaps glyf")
    for tag in (b"loca", b"maxp", b"head", b"cmap", b"hhea", b"hmtx"):
        off, size = tables[tag]
        need(size and off + size <= outline_off, "layout tables must precede glyf")
    head, head_size = tables[b"head"]
    maxp, maxp_size = tables[b"maxp"]
    need(head_size >= 54 and maxp_size >= 6, "invalid face metadata")
    need(raw[head + 50:head + 52] == b"\0\1", "the packed built-in face uses 32-bit loca")
    num_glyphs = struct.unpack_from(">H", raw, maxp + 4)[0]
    loca, loca_size = tables[b"loca"]
    need(num_glyphs and loca_size == 4 * (num_glyphs + 1), "invalid loca length")
    offsets = [value for (value,) in struct.iter_unpack(">I", raw[loca:loca + loca_size])]
    need(offsets[0] == 0 and offsets[-1] == outline_size and offsets == sorted(offsets), "invalid glyph offsets")

    glyph = raw[outline_off:end]
    boxes = bytearray()
    for lo, hi in zip(offsets, offsets[1:]):
        if lo == hi:
            boxes.extend(bytes(8))
        else:
            need(10 <= hi - lo <= OUTLINE_MAX, "outline exceeds built-in staging bounds")
            need(struct.unpack_from(">h", glyph, lo)[0] >= 0, "compound glyph requires a different packed rasterizer")
            boxes.extend(glyph[lo + 2:lo + 10])

    index = bytearray()
    payload = bytearray()
    lo = 0
    while lo < outline_size:
        hi = offsets[bisect.bisect_right(offsets, min(lo + BLOCK_MAX, outline_size)) - 1]
        need(hi > lo, "a glyph cannot fit the outline chunk")
        index.extend(struct.pack("<II", lo, len(payload)))
        payload.extend(zlib.compress(glyph[lo:hi], 9))
        lo = hi
    blocks = len(index) // 8
    index.extend(struct.pack("<II", outline_size, len(payload)))
    # 终止项同时给出最后一块边界；非轮廓字节保持原样。/ A sentinel closes the final chunk; non-outline bytes are unchanged.
    return b"BTF1" + struct.pack("<5I", len(raw), outline_off, outline_size, blocks, num_glyphs) + index + raw[:outline_off] + raw[end:] + boxes + payload


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    try:
        payload = pack(args.source.read_bytes())
        args.output.parent.mkdir(parents=True, exist_ok=True)
        if not args.output.exists() or args.output.read_bytes() != payload:
            args.output.write_bytes(payload)
    except (OSError, ValueError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
