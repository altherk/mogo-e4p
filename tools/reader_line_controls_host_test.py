#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
"""中文：依次运行行距、缩进长按与四向边距/新版滑条几何的宿主夹具。
English: Run the spacing, indent-hold, and margin/slider-geometry host fixtures in order.

The three upstream fixtures now carry their own stubs and expectations for the unified
one-row sliders, so this wrapper no longer rewrites their generated C units.
"""
from pathlib import Path
import subprocess
import sys

TOOLS = Path(__file__).resolve().parent

FIXTURES = (
    'reader_spacing_host_test.py',
    'reader_indent_hold_host_test.py',
    'reader_layout_controls_host_test.py',
)

if __name__ == '__main__':
    for name in FIXTURES:
        subprocess.run([sys.executable, str(TOOLS / name)], check=True)
