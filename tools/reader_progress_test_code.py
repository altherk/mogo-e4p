"""中文：将真实待写队列与宿主储存替身放在同一编译单元。
English: Compile the actual checkpoint queue in the same translation unit as host storage fakes.
"""
from pathlib import Path

BOOK = Path(__file__).resolve().parents[1] / "main/book"
SOURCE = BOOK / "reader_progress_queue.c"


def queue_code() -> str:
    return "\n" + "\n".join(
        line for path in (BOOK / "reader_progress_queue.h", SOURCE)
        for line in path.read_text().splitlines()
        if not line.startswith(("#include ", "#pragma once"))
    ) + "\n"


CONTROLLER = BOOK.parent / "apps" / "reader_controller.c"


def checkpoint_types() -> str:
    header = CONTROLLER.with_suffix(".h").read_text()
    declarations = header.split("/* ---- 阅读进度状态 / Reading checkpoint state ---- */", 1)[1]
    return "\n#include <stdbool.h>\n#include <stdint.h>\n#include <stddef.h>\n" + declarations.split(
        "/* ---- 阅读进度事务 / Checkpoint transactions ---- */", 1)[0] + "\n"
