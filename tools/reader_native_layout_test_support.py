"""Link narrow host integrations to the firmware paginator, not a test implementation."""
from pathlib import Path
import platform

ROOT = Path(__file__).resolve().parents[1]


def native_layout_flags():
    linker = '-Wl,-dead_strip' if platform.system() == 'Darwin' else '-Wl,--gc-sections'
    return ['-DREADER_NATIVE_TEXT_HOST', '-ffunction-sections', '-fdata-sections', linker,
            '-I' + str(ROOT / 'main'), '-I' + str(ROOT / 'main/book'),
            '-I' + str(ROOT / 'tools/book_epub_stubs')]


def native_layout_units():
    paths = [f'main/book/{name}.c' for name in ('book_layout', 'book_hyphen_en', 'reader_native_draw')]
    paths += [f'main/reader_engine/re_{name}.c' for name in (
        'arena', 'chapter', 'css', 'css_lex', 'css_match', 'css_selector', 'css_values',
        'doc', 'dom', 'footnote', 'html', 'html_entity', 'layout_h', 'layout_v', 'line_edge',
        'paint', 'position_map', 'utf8_scalar', 'xpointer', 'xpointer_wire', 'legacy_text')]
    paths.append('tools/book_epub_stubs/reader_arena_mm.c')
    return [str(ROOT / path) for path in paths]
