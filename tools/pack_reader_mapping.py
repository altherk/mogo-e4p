#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 chopper1026
# SPDX-License-Identifier: GPL-3.0-only
"""中文：定长分组压缩中文字码表。/ English: Fixed-block packing for CJK pair tables."""


def pack(name, values):
    modes, offsets, payload = [], [], bytearray()
    for start in range(0, len(values), 32):
        rows = values[start:start + 32]
        offsets.append(len(payload))
        raw = b''.join(cp.to_bytes(2, 'little') for cp in rows)
        base = min(rows)
        width = (max(rows) - base).bit_length()
        delta = sum((cp - base) << (i * width) for i, cp in enumerate(rows))
        relative = base.to_bytes(2, 'little') + delta.to_bytes((len(rows) * width + 7) // 8, 'little')
        starts = [0] + [i for i in range(1, len(rows)) if not ((rows[i - 1] and rows[i] == rows[i - 1] + 1)
                                or rows[i] == rows[i - 1] == 0)]
        mask = sum(1 << i for i in starts)
        runs = mask.to_bytes(4, 'little') + b''.join(rows[i].to_bytes(2, 'little') for i in starts)
        mode, block = min(((16, raw), (width, relative), (17, runs)), key=lambda pair: len(pair[1]))
        assert mode != 16 or block == raw
        modes.append(mode)
        payload.extend(block)
    # 解码器可跨过最后一个有效位域读取两个额外字节，便于固定开销查找。
    # Allow two read-ahead bytes past the final bit field for a fixed-cost lookup.
    payload.extend(b'\0\0')
    assert len(payload) < 65536
    for index, expected in enumerate(values):
        group, inner = divmod(index, 32)
        off, mode = offsets[group], modes[group]
        if mode == 16:
            at = off + inner * 2
            got = int.from_bytes(payload[at:at + 2], 'little')
        elif mode == 17:
            prefix = int.from_bytes(payload[off:off + 4], 'little') & ((2 << inner) - 1)
            at = off + 4 + 2 * (prefix.bit_count() - 1)
            run = int.from_bytes(payload[at:at + 2], 'little')
            got = run + inner - (prefix.bit_length() - 1) if run else 0
        else:
            bit = inner * mode
            at = off + 2 + bit // 8
            field = int.from_bytes(payload[at:at + 3], 'little') >> (bit % 8)
            got = int.from_bytes(payload[off:off + 2], 'little') + (field & ((1 << mode) - 1))
        assert got == expected, (index, mode, got, expected)

    def array(kind, suffix, items, fmt):
        body = ''.join('    ' + ''.join(fmt(v) + ',' for v in items[i:i + 16]) + '\n'
                       for i in range(0, len(items), 16))
        return f'static const {kind} {name}_{suffix}[{len(items)}] = {{\n{body}}};\n'

    return (array('uint16_t', 'offset', offsets, str) + array('uint8_t', 'mode', modes, str) +
            array('uint8_t', 'payload', payload, lambda v: f'0x{v:02x}'))
