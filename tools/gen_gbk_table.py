#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 mindreset
# SPDX-License-Identifier: Apache-2.0
# 中文：从固定 GBK 映射生成紧凑表。/ English: Generate a compact table from the pinned GBK mapping.
# 冻结：生成产物勿手改。/ Frozen: Do not edit generated output by hand.
import argparse
from pathlib import Path
import re
from pack_reader_mapping import pack

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'main/book/gbk_table.h'
OUTPUT = ROOT / 'main/book/gbk_compact_table.inc'
HEADER = '''/* SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：固定 GBK 原表的只读打包版本；运行 tools/gen_gbk_table.py。
 * English: Read-only packed variant of the fixed GBK source; run tools/gen_gbk_table.py.
 * 冻结：生成产物勿手改。/ Frozen: Do not edit generated output by hand.
 */
'''


def main():
    parser = argparse.ArgumentParser(description='Pack the frozen GBK mapping without changing legacy byte semantics.')
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    values = [int(v, 16) for v in re.findall(r'0x([a-fA-F0-9]{4})', SOURCE.read_text())]
    assert len(values) == 23940
    result = HEADER + pack('s_gbk', values)
    if args.check:
        assert OUTPUT.read_text() == result, 'Regenerate the packed GBK table'
    else:
        OUTPUT.write_text(result)
    print('PASS: the packed GBK table matches all 23940 legacy pairs')


if __name__ == '__main__':
    main()
