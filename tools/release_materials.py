#!/usr/bin/env python3
"""离线重链接、准备长期材料；不创建远端引用。/ Replay the link and stage durable inputs without publishing."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import tarfile
import tempfile

from release_fetch import ROOT, NAMES, command, extract, require, select, sha


def read(path):
    return json.loads(path.read_text())


def verified_inputs(base):
    require(base.resolve().is_relative_to(ROOT / 'build'), 'Use an isolated build directory')
    run = read(base / 'official-run.json')
    meta = read(base / 'official-build/platform-submission.json')
    tag, repo = meta['tag'], meta['repository']
    require(re.fullmatch(r'v[0-9]+\.[0-9]+\.[0-9]+(?:-rc[0-9]+)?', tag) and tag == 'v'+meta['version']
            and command('git', 'remote', 'get-url', 'origin').removesuffix('.git') in
            ('https://github.com/'+repo, 'git@github.com:'+repo)
            and run['status'] == 'completed' and run['conclusion'] == 'success'
            and meta['commit'] == command('git', 'rev-parse', f'refs/tags/{tag}^{{commit}}')
            and str(run['databaseId']) == meta['runId']
            and run['url'] == f"https://github.com/{repo}/actions/runs/{meta['runId']}", 'Invalid release identity')
    manifest = read(base / 'artifact-manifest.json')
    artifacts = []
    for prefix, local in NAMES.items():
        item = select(manifest, tag, run, prefix)
        archive = base / (local + '.zip')
        require(archive.stat().st_size == item['size_in_bytes'] and 'sha256:'+sha(archive) == item['digest'], local)
        extract(archive, base / local)
        artifacts.append(item)
    require(sha(base / 'official-relink/build/config/sdkconfig.h') == sha(base / 'official-build/config/sdkconfig.h'),
            'Different build configurations')
    return run, meta, artifacts


def stage(base):
    run, meta, _ = verified_inputs(base)
    image, source = run['image'], meta['commit']
    require(re.fullmatch('espressif/idf@sha256:[a-f0-9]{64}', image), 'Expected immutable IDF image')
    inputs = base / 'official-relink'
    env = (inputs / 'build/relink-environment.txt').read_text().splitlines()
    workspace = '/__w/mogo-e4p/mogo-e4p'
    require(env[:3] == ['workspace='+workspace, 'idf_path=/opt/esp/idf', 'container=espressif/idf:v6.1']
            and re.fullmatch('[a-f0-9]{40}', env[-1]), 'Unexpected build environment')
    files = [p.relative_to(inputs) for p in sorted(inputs.rglob('*')) if p.is_file()]
    for p in files:
        require(p.parts[0] in ('build', 'managed_components', 'sdkconfig') and not re.search(
            r'cloudzao_integration\.h|(^|/)(\.git|\.env|id_rsa)(/|$)|\.(key|pem|p12|nvs|log)$|[\r\n]', str(p), re.I),
            f'Review disallowed distribution path: {p}')
    require(any('license' in p.name.lower() and p.parts[0] == 'managed_components' for p in files)
            and all(any(p.suffix == ext for p in files) for ext in ('.a', '.obj', '.ld')), 'Incomplete materials')
    archive = base / 'official-relink.zip'
    archive_hash = sha(archive)
    original = sha(inputs / 'build/Read_Pico.elf')
    dest = base / 'materials'
    require(not dest.exists(), 'Materials already staged; verify the receipt instead of overwriting')
    with tempfile.TemporaryDirectory(dir=base) as tmp:
        work = Path(tmp) / 'work'
        work.mkdir()
        src = Path(tmp) / 'source.tar'
        subprocess.run(['git', 'archive', '-o', str(src), source], cwd=ROOT, check=True, timeout=30)
        with tarfile.open(src) as tf:
            tf.extractall(work, filter='data')
        shutil.copytree(inputs, work, dirs_exist_ok=True)
        cmd = ['docker', 'run', '--rm', '--network', 'none', '--platform', 'linux/amd64', '--pull', 'never',
               '--mount', f'type=bind,src={work},dst={workspace}', '-w', workspace, '--entrypoint', '/bin/bash',
               image, '-ec', f'''. "$IDF_PATH/export.sh"
test "$(git -c safe.directory="$IDF_PATH" -C "$IDF_PATH" rev-parse HEAD)" = {env[-1]}
cd build
rm Read_Pico.elf
bash relink-command.sh''']
        with (base / 'relink.log').open('w') as log:
            subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT, timeout=120, check=True)
        require(sha(work / 'build/Read_Pico.elf') == original, 'ELF mismatch')
        out = Path(tmp) / 'materials'
        (out / 'chunks').mkdir(parents=True)
        hashes = []
        with archive.open('rb') as stream:
            while chunk := stream.read(4 * 1024 * 1024):
                path = f'chunks/part-{len(hashes):03d}'
                (out / path).write_bytes(chunk)
                hashes.append(f'{hashlib.sha256(chunk).hexdigest()}  {path}\n')
        (out / 'SHA256SUMS').write_text(''.join(hashes))
        (out / 'RELINK_ARCHIVE.sha256').write_text(f'{archive_hash}  official-relink.zip\n')
        (out / 'INPUT_SHA256SUMS').write_text(''.join(f'{sha(inputs/p)}  {p}\n' for p in files))
        (out / 'README.md').write_text(f'''# mogo E4p {meta['version']} · LGPL 重新链接 / Relinking

[对应源码 / Source](https://github.com/{meta['repository']}/tree/{source}) · [CI]({run['url']}) · IDF `{env[-1]}`

先还原同次构建材料。/ Reconstruct the exact build inputs:

```sh
shasum -a 256 -c SHA256SUMS
cat chunks/part-* > official-relink.zip
shasum -a 256 -c RELINK_ARCHIVE.sha256
unzip official-relink.zip -d relink-inputs
(cd relink-inputs && shasum -a 256 -c ../INPUT_SHA256SUMS)
```

将 `relink-inputs/` 内容覆盖到已解压的上述源码根，在根目录执行：
Overlay `relink-inputs/` on the extracted source tree and run at its root:

```sh
docker run --rm --platform linux/amd64 -v "$PWD:{workspace}" -w {workspace} --entrypoint /bin/bash {image} -ec '. "$IDF_PATH/export.sh"; cd build; cp Read_Pico.elf reference.elf; bash relink-command.sh; cmp reference.elf Read_Pico.elf'
```

可替换修改后重建的 LGPL 库并重新链接（此时不比较原 ELF）。项目条款不限制第三方许可授予的修改、调试和重链接权利。
Replace any rebuilt LGPL library and relink without comparing to the original ELF. Third-party rights to modify, debug and relink remain intact.
''')
        out.rename(dest)
    proof = dict(sourceCommit=source, officialRunId=run['databaseId'], elfSha256=original,
                 relinkedElfSha256=original, container=image, idfCommit=env[-1], matches=True,
                 distributionArchiveSha256=archive_hash, distributionArchiveSize=archive.stat().st_size,
                 files=len(files), archiveParts=len(hashes), sha256sums=sha(dest/'SHA256SUMS'),
                 extractedInputSha256sums=sha(dest/'INPUT_SHA256SUMS'),
                 materialFiles={str(p.relative_to(dest)): sha(p) for p in sorted(dest.rglob('*')) if p.is_file()})
    (base / 'relink-verification.json').write_text(json.dumps(proof, indent=2)+'\n')
    print(f'ELF verified: {original}; staged {len(hashes)} parts at {dest}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('base', type=Path)
    stage(parser.parse_args().base.resolve())
