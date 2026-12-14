#!/usr/bin/env python3
"""发布前快检与隔离的正式回归。/ Preflight and isolated release regression gates."""
import argparse
import importlib.util
import json
import os
from pathlib import Path
import re
import subprocess
import sys

import prepare_release_validation as validation

SHARDS = 5
SMOKE = ('excerpt', 'journal_reader', 'orientation', 'open')
EXTRA = ('boot_panel_actions_host_test.py', 'lock_pin_host_test.py', 'lock_screen_host_test.py',
         'reader_line_controls_host_test.py', 'test_book_toc.py', 'vertical_punctuation_host_test.py',
         'vertical_number_host_test.py', 'test_platform_submission.py')


def baseline(root):
    spec = importlib.util.spec_from_file_location('baseline', root / 'tools/run_reader_baseline.py')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def plan(root, runner):
    # 每次从本次验证提交枚举，新增套件自动参加。/ Discover every suite from the validation revision.
    suites, extras = list(runner.SUITES), list(EXTRA)
    if not (root / 'tools/reader_line_controls_host_test.py').exists():
        extras[3] = 'reader_spacing_host_test.py'
    if len(suites) < SHARDS:
        raise ValueError('An empty shard would accidentally run the full baseline')
    return [dict(suites=suites[i::SHARDS], standalone=extras[i::SHARDS]) for i in range(SHARDS)]


def run_checks(root, runner, selection, output):
    output.mkdir(parents=True, exist_ok=True)
    (root / 'build/book-tests').mkdir(parents=True, exist_ok=True)
    report = output / 'results.json'
    report.unlink(missing_ok=True)
    subprocess.run([sys.executable, 'tools/run_reader_baseline.py', '--output', str(output),
                    *selection['suites']], cwd=root, check=True)
    results = json.loads(report.read_text())
    if (results['sanitizer_probe'] != 'passed' or list(results['suites']) != selection['suites']
            or any(row['exit_code'] != 0 for row in results['suites'].values())):
        raise ValueError('Missing or failed baseline results')
    # 额外入口必须独立执行，不能靠基线强制包含的头文件通过。/ Keep standalone checks free of baseline includes.
    for name in selection['standalone']:
        result = runner.run([sys.executable, 'tools/' + name], os.environ.copy(), 180)
        (output / (name + '.log')).write_text(result['output'])
        if result['exit_code']:
            raise SystemExit(f"{name}: exit {result['exit_code']}\n{result['output'][-3000:]}")
        print(name + ': PASS', flush=True)


def preflight(root, version):
    if (not re.fullmatch(r'[0-9]{1,5}\.[0-9]{1,5}\.[0-9]{1,5}(?:-rc[0-9]{1,5})?', version)
            or any(int(n) > 65535 for n in re.findall('[0-9]+', version))
            or ('-rc' not in version and f'set(PROJECT_VER "{version}")' not in (root/'CMakeLists.txt').read_text())):
        raise SystemExit('Invalid version or inconsistent stable CMake default')
    if sys.platform == 'darwin':
        clt = '/Library/Developer/CommandLineTools/usr/bin'
        if (os.getenv('CC') != clt + '/clang' or os.getenv('CXX') != clt + '/clang++'
                or not os.getenv('SDKROOT') or sys.version_info[:2] != (3, 13)):
            raise SystemExit('Activate the fixed IDF and CLT environment in docs/ONBOARDING.md')
        os.environ['PATH'] = clt + ':' + os.environ['PATH']
    subprocess.run([sys.executable, 'tools/prepare_platform_submission.py', '--check-notes'],
                   env=dict(os.environ, PICO_PROJECT_VER=version), check=True)
    runner = baseline(root)
    plan(root, runner)
    from ota_signer_config import required
    suites = [*SMOKE, 'ota_release_gate'] if required(version) else list(SMOKE)
    run_checks(root, runner, dict(suites=suites, standalone=list(EXTRA)),
               root / 'build/release-preflight')


def check_reports(reports, expected, provenance, candidate):
    keys = ('sourceCommit', 'workflowCommit', 'validationCommit', 'patchSha256',
            'appSha256BeforeValidation', 'changedFiles', 'runtimeFilesMatch')
    seen = set()
    for report in reports:
        index = report['index']
        if (type(index) is not int or not 0 <= index < SHARDS or report['candidate'] != candidate
                or report['passed'] != expected[index] or report['verifiedAfterTests'] is not True
                or any(report[key] != provenance[key] for key in keys)):
            raise ValueError('Shard coverage or provenance mismatch')
        seen.add(index)
    # 重跑同组只允许完全匹配的成功凭证。/ A retry may repeat only a matching, successful receipt.
    if seen != set(range(SHARDS)):
        raise ValueError('Missing release shard')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--preflight', metavar='VERSION')
    mode.add_argument('--plan', action='store_true')
    mode.add_argument('--shard', type=int, choices=range(SHARDS))
    mode.add_argument('--merge', type=Path)
    args = parser.parse_args()
    root = Path.cwd()
    if args.preflight:
        return preflight(root, args.preflight)
    if args.plan:
        print(json.dumps(plan(root, baseline(root)), indent=2))
        return
    candidate = os.environ['CANDIDATE_SHA256']
    path = root / 'build/validation-provenance.json'
    info = validation.prepare(root, os.environ.get('RELEASE_VALIDATION_COMMIT', ''), path)
    work = Path(info['validationRoot'])
    runner = baseline(work)
    groups = plan(work, runner)
    if args.shard is not None:
        selection = groups[args.shard]
        run_checks(work, runner, selection, root / 'build/reader-baseline')
        receipt = validation.verify(root, path)
        receipt.update(index=args.shard, candidate=candidate, passed=selection)
        (root / 'build/receipt.json').write_text(json.dumps(receipt))
    else:
        reports = [json.loads(p.read_text()) for p in args.merge.glob('*/receipt.json')]
        check_reports(reports, groups, info, candidate)
        verified = validation.verify(root, path)
        verified.update(shards=groups, candidateSha256=candidate)
        path.write_text(json.dumps(verified, indent=2) + '\n')
        print(f"{SHARDS} shards verified: {len(runner.SUITES)} suites + {len(EXTRA)} standalone")


if __name__ == '__main__':
    main()
