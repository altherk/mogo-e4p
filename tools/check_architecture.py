#!/usr/bin/env python3
"""中文：检查当前产品的目录依赖、源文件登记和宿主回归入口。
English: Check product directory dependencies, source registration and host-suite entry points.
"""
import argparse
import ast
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]


def check(root):
    root = root.resolve()
    main = root / "main"
    errors = []
    # 根目录只保留启动入口和构建配置，功能代码放入职责目录。
    # Keep only boot assembly and build configuration at the root; group feature code by owner.
    root_files = {"app_main.c", "CMakeLists.txt", "Kconfig.projbuild", "idf_component.yml"}
    for path in sorted(main.iterdir()):
        if path.is_file() and not path.name.startswith(".") and path.name not in root_files:
            errors.append(f"main/{path.name}: feature files must live in an ownership directory")
    cmake = (main / "CMakeLists.txt").read_text()
    registered = set(re.findall(r'"([^"\n]+\.c)"', cmake))
    sources = {path.relative_to(main).as_posix() for path in main.rglob("*.c")}
    for name in sorted(sources - registered):
        errors.append(f"main/{name}: source is absent from main/CMakeLists.txt")
    for name in sorted(registered - sources):
        errors.append(f"main/CMakeLists.txt: missing source {name}")
    if re.search(r"(?<![\w])INCLUDE_DIRS\b", cmake):
        errors.append("main/CMakeLists.txt: main headers must use PRIV_INCLUDE_DIRS")

    private = re.search(r"\bPRIV_INCLUDE_DIRS\b(.*?)(?:\bEMBED_FILES\b|\))", cmake, re.S)
    include_dirs = [main / name for name in re.findall(r'"([^"\n]+)"', private[1])] if private else []
    headers = {}
    for path in main.rglob("*.h"):
        if path.name in headers:
            errors.append(f"main: ambiguous header name {path.name}")
        headers[path.name] = path

    if (root / "tools/book_layout_pagination_oracle.inc").exists():
        errors.append("tools: the legacy pagination implementation has been retired")

    paths = sorted(main.rglob("*.c")) + sorted(main.rglob("*.h"))
    components = root / "components"
    paths += sorted(components.rglob("*.c")) + sorted(components.rglob("*.h"))
    # 不让已迁出的脚注解析和旧链接助手重新进入产品。/ Keep the retired note parser and old link helpers out of production.
    retired_note = re.compile(r"\b(?:BOOK_FMT_LEGACY_NOTE|book_(?:source|epub|mobi|kf8)_resolve_note|"
                              r"book_palm_note_\w+|html_text_(?:(?:extract|project)_note|decode_uri|note_is_marker)|"
                              r"reader_footnote_ui_(?:plain_open|compat_note))\b")
    retired_slice = re.compile(r"\b(?:slice_shadow|book_layout_build_(?:identity|legacy)_slice|book_epub_(?:prose_landing|verify_fragment)|"
                               r"html_compact_prose|chapter_project_prose|book_hybrid_load_shadow|book_verify_palm_prose|book_palm_targets_insert|html_text_project_label|html_to_blocks_(?:with_css_anchor|record_art)|"
                               r"re_position_slice_(?:match(?:_window)?|complete))\b")
    # 正文只允许紧凑段界和稀疏样式事件，拒绝整章旧排版块和二次装载。/ Keep retired block arrays and redundant whole-chapter reads out of markup flow.
    retired_blocks = re.compile(r"\b(?:blk_t|HTML_BODY_BLOCKS|book_chapter_load_blocks(?:_target)?|html_(?:to|read)_blocks\w*|"
                                r"reader_chapter_read_palm_proof|book_chapter_load_palm_proof|build_native_compat_text|native_compat_styled_populate)\b")
    for path in paths:
        relative = path.relative_to(root).as_posix()
        # 保留行号；注释内的示例不属于实际依赖。/ Keep line numbers; examples inside comments are not dependencies.
        source = re.sub(r"/\*[\s\S]*?\*/|//[^\n]*", lambda match: "\n" * match[0].count("\n"),
                        path.read_text(errors="replace"))
        if relative.startswith(("main/book/", "main/apps/", "main/reader_engine/")):
            obsolete = retired_blocks.search(source)
            if obsolete:
                errors.append(f"{relative}: retired reader block path {obsolete[0]}; use native flow")
        obsolete = retired_note.search(source)
        if obsolete:
            errors.append(f"{relative}: retired note implementation {obsolete[0]}; use the native note path")
        obsolete = retired_slice.search(source)
        if obsolete:
            errors.append(f"{relative}: retired reader entry {obsolete[0]}; use the remaining shared entry")
        if relative.startswith("main/book/") and re.search(r"\b(?:compatibility_flow|take_line|build_compatibility_pages)\b", source):
            errors.append(f"{relative}: old paging must not be implemented under main/book")
        if re.search(r"\b(?:BOOK_LAYOUT_ORACLE|book_layout_build_blocks|book_layout_build|oracle_build_pages|book_layout_pagination_oracle)\b", source):
            errors.append(f"{relative}: retired pagination must not return; use native layout")
        # 内容消费者使用引文／角标窗口，不直接借用旧整章。/ Consumers use quote/marker windows without borrowing the whole flat chapter.
        if relative == "main/book/reader_session.h":
            # 会话中只有当前正文允许使用完整文本类型。/ Only the current body may own a complete text object.
            fields = re.findall(r"\bhtml_text_t\s+([^;()]+);", source)
            if fields != ["content"] or re.search(r"\butf8\b", source):
                errors.append(f"{relative}: store slice metadata and a receipt, not a second chapter body")
        if relative.startswith("main/apps/") and re.search(r"\b(?:slice_meta|slice_history)\b", source):
            errors.append(f"{relative}: reader UI must consume verified windows, not retain legacy slices")
        # 出厂标定保留原低层出口；产品页面只表达意图，波形选择属于 display。
        # Factory calibration retains its low-level exit; product pages express intent and display owns waveforms.
        if relative.startswith("main/") and not relative.startswith("main/display/") and relative != "main/factory/vcom_setup.c":
            raw_wave = r"\b(?:E0470_\w*WAVEFORM|display_(?:main_\w*waveform|reader_\w*waveform|normalize_waveform)|update_display_\w+_with|update_display_area_diff_padded)\b"
            if re.search(raw_wave, source):
                errors.append(f"{relative}: product waveform selection must stay in display")
        if relative.startswith("main/") and not relative.startswith(("main/display/", "main/factory/")):
            if re.search(r'#\s*include\s*[<"](?:.*/)?(?:display_waveform_catalog|display_refresh_policy|display_(?:main_waveform|reader_waveform|normalize)|e0470_epaper_waveform)\.h[>"]', source):
                errors.append(f"{relative}: product waveform selection must stay in display")
        if relative.startswith("main/") and relative != "main/book/book_shelf_category_state.c":
            # 上下文可以由页面静态持有，内部字段只能由所属模块访问。/ Pages may store contexts, but only their owner may access internals.
            contexts = re.findall(r"\bbook_shelf_categories_t\s+\*?\s*(\w+)", source)
            for context in contexts:
                if re.search(r"\b" + re.escape(context) + r"\s*(?:\.|->)", source):
                    errors.append(f"{relative}: shelf category state must be accessed through its API")
        if relative.startswith("main/") and relative != "main/book/book_shelf_covers.c":
            contexts = re.findall(r"\bbook_shelf_covers_t\s+\*?\s*(\w+)", source)
            for context in contexts:
                if re.search(r"\b" + re.escape(context) + r"\s*(?:\.|->)", source):
                    errors.append(f"{relative}: shelf cover state must be accessed through its API")
        for match in re.finditer(r'^\s*#\s*include\s*[<"]([^>"\n]+)[>"]', source, re.M):
            name = match[1]
            candidates = [path.parent / name]
            if relative.startswith("components/"):
                component = components / path.relative_to(components).parts[0]
                candidates += [component / "include" / name, component / "src" / name]
            candidates += [directory / name for directory in include_dirs]
            target = next((candidate.resolve() for candidate in candidates if candidate.is_file()), None)
            if target is None:
                if relative.startswith("main/") and name in headers:
                    errors.append(f"{relative}: main header is outside declared private include paths ({name})")
                elif relative.startswith("main/") and name.startswith("."):
                    errors.append(f"{relative}: missing relative include ({name})")
                continue
            if not target.is_relative_to(main):
                continue
            target_name = target.relative_to(main).as_posix()
            target_group = target_name.split("/")[0] if "/" in target_name else "."
            location = f"{relative}:{source.count(chr(10), 0, match.start()) + 1}"
            reason = None
            if relative.startswith("components/"):
                reason = "components must not depend on main"
            elif relative.startswith("main/app/") and target_group == "apps":
                reason = "app coordinators must depend on contracts/services, not page headers"
            elif relative.startswith("main/image/") and target_group in {"app", "apps", "book", "reader_engine", "ui", "font", "services"}:
                reason = "generic image code must not depend on application or book layers"
            elif relative.startswith("main/font/") and target_group in {"app", "apps", "services"}:
                reason = "font engines must not depend on application policy"
            elif relative.startswith("main/reader_engine/") and target_group in {"app", "apps", "book", "ui"}:
                reason = "reader engine must not depend on reader adapters or UI"
            elif relative.startswith("main/book/") and target_group == "apps":
                reason = "book modules must not depend on page headers"
            elif relative in {"main/book/book_shelf_covers.c", "main/book/book_shelf_covers.h"} and target_group != "book":
                reason = "shelf cover state must not depend on UI or system policy"
            elif relative == "main/book/book_shelf_category_state.c" and target_group != "book":
                reason = "shelf category state must not depend on UI or system policy"
            if relative in {"main/ui/ui_reader_settings.c", "main/ui/ui_reader_settings.h"} and target_group != "ui":
                reason = "reader settings view must not depend on page state or system policy"
            if reason:
                errors.append(f"{location}: {reason} ({target_name})")

    runner = root / "tools/run_reader_baseline.py"
    module = ast.parse(runner.read_text())
    suites = next((node.value for node in module.body if isinstance(node, ast.Assign)
                   and any(isinstance(target, ast.Name) and target.id == "SUITES" for target in node.targets)), None)
    if not isinstance(suites, ast.Dict) or not suites.keys:
        errors.append("tools/run_reader_baseline.py: missing suite registry")
    else:
        for name, command in zip(suites.keys, suites.values):
            entries = [node.value for node in ast.walk(command) if isinstance(node, ast.Constant)
                       and isinstance(node.value, str) and node.value.startswith("tools/")]
            if not entries:
                errors.append(f"suite {name.value}: missing tool entry")
            for entry in entries:
                if not (root / entry).is_file():
                    errors.append(f"suite {name.value}: missing {entry}")
    return errors


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=ROOT)
    args = parser.parse_args()
    errors = check(args.root)
    for error in errors:
        print(error)
    if errors:
        return 1
    print("architecture: PASS (dependencies, private headers, sources, suite entries)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
