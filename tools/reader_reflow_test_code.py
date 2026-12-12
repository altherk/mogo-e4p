"""中文：页面回归复用真实重排事务与 UI 绑定。/ English: Page regressions reuse real reflow transactions and UI bindings."""
from pathlib import Path
from home_cover_cache_host_test import function

ROOT = Path(__file__).resolve().parents[1]


def reflow_code(kind, *extra):
    code = f'\n#include "{ROOT / "main/book/reader_reflow.h"}"\n'
    for name in (kind, *extra):
        if name == "option_locked":
            code += function("reader_reflow_set_option", ROOT / "main/book/reader_reflow.c") + "\n"
        code += function("reader_reflow_" + name, ROOT / "main/book/reader_reflow.c") + "\n"
    for name in ("reader_controller_prepare_offset", "reader_controller_reflow_at"):
        code += function(name, ROOT / "main/apps/reader_controller.c") + "\n"
    for name in ("reader_reflow_begin", "reader_reflow_build", "reader_reflow_context"):
        code += function(name, ROOT / "main/apps/app_book.c") + "\n"
    return code


def jump_origin_code(*, return_origin=True, exact_ui=False):
    """运行页面原位适配器，真正的恢复算法由 reader_turn 链接。/ Use the page adapters and link the real restore transaction."""
    book = ROOT / "main/apps/app_book.c"
    origin = book.read_text().split("} reader_jump_origin_t;", 1)[0].rsplit("typedef struct {", 1)[1]
    names = ["reader_jump_has_text", "reader_capture_layout_origin", "reader_capture_jump_origin",
             "reader_reload_layout_origin", "reader_origin_ops", "reader_restore_origin_layout"]
    if return_origin:
        names.append("reader_jump_origin")
    if exact_ui:
        names.append("reader_restore_jump_origin")
    return "typedef struct {" + origin + "} reader_jump_origin_t;\n" + "".join(function(name, book)+"\n" for name in names)


def turn_transaction_code(*, mock_slices=False):
    """翻页和回滚运行产品代码，只替换设备接缝。/ Run the real turn and rollback with device seams stubbed."""
    book = ROOT / "main/apps/app_book.c"
    controller = ROOT / "main/apps/reader_controller.c"
    declarations = controller.with_suffix(".h").read_text().split("typedef enum {\n    READER_STEP_MOVED", 1)[1].split("typedef enum {\n    READER_JUMP_DIRECT", 1)[0]
    code = f'\n#include "{ROOT / "tools/book_epub_stubs/esp_err.h"}"\n'
    code += "typedef struct { reader_hidden_cursor_t hidden; } reader_controller_t;\nstatic reader_controller_t s_reader_controller;\n"
    code += jump_origin_code(return_origin=False)
    code += "typedef enum {\n    READER_STEP_MOVED" + declarations
    code += "\n".join(line for line in (ROOT / "main/reader_engine/re_chapter.h").read_text().splitlines()
                      if line.startswith(("#define RE_CHAPTER_FROM(", "#define RE_CHAPTER_THROUGH("))) + "\n"
    if not mock_slices:
        code += "static bool book_layout_slice_info(uint32_t *i,uint32_t *n,uint32_t *t){(void)i;(void)n;(void)t;return false;}\n"
    code += "static reader_jump_origin_t s_turn_origin;\n"
    code += function("reader_turn_restore", book) + "\n"
    return code + function("reader_controller_turn", controller) + "\n"
