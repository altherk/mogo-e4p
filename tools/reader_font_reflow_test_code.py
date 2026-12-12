"""中文：为读页的源片段夹具提供生产字体布局快照及无硬件助手。
English: Supply production font state and hardware-free helpers to reader-page extraction fixtures.
"""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
FONT_REFLOW = ROOT / "main/book/reader_font_reflow.c"


def layout_declaration(existing_path_cap: bool = False) -> str:
    font_header = (ROOT / "main/font/ttf_font.h").read_text()
    layout_header = FONT_REFLOW.with_suffix(".h").read_text()
    cap = re.search(r"^#define TTF_FONT_PATH_MAX .*", font_header, re.M)[0]
    layout = re.search(r"typedef struct \{[^}]*\} reader_font_layout_t;", layout_header)[0]
    return ("" if existing_path_cap else cap + "\n") + layout + "\n"
