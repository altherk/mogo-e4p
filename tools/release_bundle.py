#!/usr/bin/env python3
"""从已验证材料一次生成六个附件，不上传。/ Build six release assets from verified inputs without uploading."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

import ota_signer_config as signer
from package_flash import package
from release_fetch import ROOT, command, require, sha
from release_materials import read, verified_inputs
from verify_flash_bundle import LAYOUT, parse_partition_table

PARTS = {'bootloader': 'bootloader/bootloader.bin', 'partition-table': 'partition_table/partition-table.bin',
         'ota-data-initial': 'ota_data_initial.bin', 'app': 'Read_Pico.bin'}
LICENSE = re.compile(r'^(?:.*[-_])?(?:LICENSE|COPYING|OFL|PATENTS|AUTHORS|NOTICES?)(?:[._-][\w.-]+)?$', re.I)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def describe(p):
    return dict(name=p.name, size=p.stat().st_size, sha256=sha(p))


def licenses(source, deps):
    def notice(path):
        return path.suffix.lower() not in ('.c', '.h', '.py') and LICENSE.fullmatch(path.name)

    result = {}
    for name in command('git', 'ls-tree', '-r', '--name-only', source).splitlines():
        if name.startswith('licenses/') or notice(Path(name)):
            result[name] = subprocess.check_output(['git', 'show', f'{source}:{name}'], cwd=ROOT)
    for p in sorted((deps / 'managed_components').rglob('*')):
        if p.is_file() and notice(p):
            result[p.relative_to(deps).as_posix()] = p.read_bytes()
    require('licenses/WHATWG-Encoding-BSD-3-Clause.txt' in result, 'Missing WHATWG notice')
    for name, data in result.items():
        require(Path(name).suffix in ('', '.txt', '.md', '.Metalio', '.pypinyin', '.LESSER', '.Info-Zip')
                and b'\0' not in data, f'Review non-text license: {name}')
    return result


def public_tree(repo, version, commit):
    # 匿名验证固定引用及全部对象，不上传也不回下载大包。/ Verify immutable public objects without re-downloading blobs.
    def api(path):
        return json.loads(command('curl', '-q', '-fsS', '--max-time', '20', '-H', 'Cache-Control: no-cache',
                                  f'https://api.github.com/repos/{repo}/git/{path}'))
    ref = api('ref/heads/codex/relink-' + version)
    require(ref['object']['sha'] == commit, 'Wrong public materials ref')
    tree = api('commits/' + commit)['tree']['sha']
    listing = api('trees/' + tree + '?recursive=1')
    require(not listing['truncated'] and listing['sha'] == tree, 'Incomplete material tree')
    return {entry['path']: (entry['mode'], entry['sha']) for entry in listing['tree'] if entry['type'] != 'tree'}


def material_tree(base, proof):
    tree = {}
    for name, expected in proof['materialFiles'].items():
        data = (base / 'materials' / name).read_bytes()
        require(digest(data) == expected, f'Changed material: {name}')
        tree[name] = ('100644', hashlib.sha1(f'blob {len(data)}\0'.encode()+data).hexdigest())
    return tree


def signed_provenance(base):
    floor = read(base/'baseline-signed-ota.json')
    require(all(type(floor[k]) is int and floor[k] > 0 for k in ('seq', 'issuedAt')), 'Missing signed OTA baseline')
    return dict(schema=2, spkiSha256=signer.PINS, previousSeq=floor['seq'], previousIssuedAt=floor['issuedAt'])


def build(base, commit):
    require(__debug__, 'Do not disable bundle assertions with python -O')
    require(re.fullmatch('[a-f0-9]{40}', commit), 'Expected exact material commit')
    run, meta, artifacts = verified_inputs(base)
    f = base / 'official-build'
    version, source, tag, repo = (meta[k] for k in ('version', 'commit', 'tag', 'repository'))
    require(meta['channel'] == 'stable' and '-rc' not in tag, 'Stable versions only')
    notes = command('git', 'show', f'{source}:docs/ota-release-notes/{version}.txt')
    require(notes == meta['releaseNotes'] and 0 < len(notes.encode()) <= 383 and '\0' not in notes, 'Incorrect notes')
    draft = read(base / 'ota-draft.json')
    require(draft['status'] == 'DRAFT' and type(draft['id']) is int and draft['reused'] is False,
            'Inspect missing or reused draft before distribution')
    validation = read(f / 'validation-provenance.json')
    target = validation['validationCommit']
    require(re.fullmatch('[0-9a-f]{40}', target), 'Incorrect validation commit')
    changed = command('git', 'diff', '--no-renames', '--name-only', source, target).splitlines()
    patch = subprocess.check_output(['git', 'diff', '--binary', '--abbrev=7', source, target, '--', 'tools/'], cwd=ROOT)
    require(validation['verifiedAfterTests'] is True and validation['runtimeFilesMatch'] is True
            and validation['sourceCommit'] == source and validation['workflowCommit'] == run['headSha']
            and validation['changedFiles'] == changed and all(p.startswith('tools/') for p in changed)
            and validation['patchSha256'] == sha(f/'host-validation-patch.diff') == digest(patch)
            and validation['appSha256BeforeValidation'] == meta['sha256']['app'], 'Validation mismatch')
    command('git', 'diff', '--exit-code', '--quiet', source, '--', 'tools/package_flash.py',
            'tools/verify_flash_bundle.py', 'flash')
    for key, name in PARTS.items():
        require(sha(f/name) == meta['sha256'][key], name)
    app = (f/'Read_Pico.bin').read_bytes()
    require(len(app) <= 0x500000 and app[48:80].rstrip(b'\0') == version.encode(), 'Wrong firmware')
    config = (f/'config/sdkconfig.h').read_text().splitlines()
    mirror = dict(line.split('=', 1) for line in (base/'theme-mirror.defaults').read_text().splitlines())
    require(set(mirror) == {'CONFIG_MOGO_THEME_'+k for k in ('MIRROR_IPV4', 'MIRROR_PORT', 'SIGNER_HEX')}
            and all(f'#define {k} {v}' in config for k, v in mirror.items())
            and all(mirror['CONFIG_MOGO_THEME_'+k].strip('"').encode()+b'\0' in app for k in ('MIRROR_IPV4', 'SIGNER_HEX')),
            'Theme mirror mismatch')
    require(all('#define CONFIG_'+k in config for k in ('IDF_TARGET "esp32s31"', 'ESPTOOLPY_FLASHFREQ "80m"',
            'SPIRAM_MODE_OCT 1', 'SPIRAM_SPEED 200', 'BOOTLOADER_APP_ROLLBACK_ENABLE 1'))
            and not any('#define CONFIG_'+k+' 1' in config for k in ('PM_ENABLE', 'FREERTOS_USE_TICKLESS_IDLE')),
            'Unexpected production config')
    web, ota = (read(base / f'baseline-public-{k}.json') for k in ('web', 'ota'))
    prior = read(base / 'previous-release-provenance.json')
    prev = prior['version']
    parts = {p['name']: p for p in web['parts']}
    require(web['version'] == ota['version'] == prev and prev != version
            and prior['commit'] == command('git', 'rev-parse', f'refs/tags/v{prev}^{{commit}}')
            and parts['partition-table']['sha256'] == prior['buildParts']['partition-table']['sha256']
            == meta['sha256']['partition-table'] and ota['layout'] == LAYOUT['layout']
            and ota['sha256'] == parts['app']['sha256'] and ota['minimum_base_version'] == '0.0.0', 'Check base compatibility')
    args = read(f/'flasher_args.json')
    offsets = {int(k, 0): v for k, v in args['flash_files'].items()}
    require(args['extra_esptool_args']['chip'] == 'esp32s31' and len(parts) == len(web['parts']) == len(offsets) == 4
            and offsets == {int(p['offset'], 0): PARTS[k] for k, p in parts.items()}
            and args['flash_settings'] == {'flash_mode':'dio', 'flash_size':'16MB', 'flash_freq':'80m'}, 'Flash layout')
    lines = (f/'flash_args').read_text().splitlines()
    require(len(lines) == 5 and sorted(lines[0].split()) == sorted(args['write_flash_args'])
            and {int(off, 0): name for off, name in (line.split() for line in lines[1:])} == offsets,
            'USB flash_args differs from the merged image')
    layout = parse_partition_table((f/PARTS['partition-table']).read_bytes())
    relink = read(base/'relink-verification.json')
    require(relink['matches'] is True and relink['sourceCommit'] == source and relink['officialRunId'] == run['databaseId']
            and relink['elfSha256'] == relink['relinkedElfSha256'] == sha(base/'official-relink/build/Read_Pico.elf')
            and relink['distributionArchiveSha256'] == sha(base/'official-relink.zip') and relink['container'] == run['image']
            and material_tree(base, relink) == public_tree(repo, version, commit), 'Unverified public materials')
    url = f'https://github.com/{repo}/tree/{commit}'
    relink.update(materialCommit=commit, materialUrl=url, materialRef='refs/heads/codex/relink-'+version)
    provenance = dict(schema=1, repository=repo, version=version, tag=tag, commit=source, workflow=run,
                      artifacts=artifacts, platformSubmission=meta, platformDraft=draft, hostValidation=validation,
                      layout=LAYOUT, partitions=layout, relinking=relink, previousPlatformMinimumBaseVersion=ota['minimum_base_version'],
                      buildParts={k:describe(f/name) for k, name in PARTS.items()},
                      verification=dict(unchangedPartitionTable=True, sameOfficialBuild=True, fullPartsMatch=True,
                                        originalAndPackagedELFRelinkMatch=True, deviceTestedThisRelease=False))
    migration = ''
    if signer.required(version):
        signer.check_build(f)
        provenance['signedOta'] = signed_provenance(base)
        migration = (f'应用大小：{len(app)} 字节。官网优先，CNB 仅作为官方签名的备用下载线路。'
                     '1.3.3 及更早版本首次升级仍需访问官网；官网不可达时，请使用可信的 TF 或 USB 升级方式。'
                     '应用 BIN 不是整机包，不能从 0x0 写入。\n\n')
    out = base/'delivery'
    require(not out.exists(), 'Use the existing verified delivery; do not overwrite')
    with tempfile.TemporaryDirectory(dir=base) as tmp:
        stage = Path(tmp) / 'delivery'
        assets = stage / 'assets'
        assets.mkdir(parents=True)
        package(f, stage/'web-stage', notes)
        update = f'mogo-e4p-update-{version}.bin'
        full, usb = (f'mogo-e4p-{version}-{suffix}' for suffix in ('full.bin', 'usb.zip'))
        shutil.copyfile(f/'Read_Pico.bin', assets/update)
        cmd = [sys.executable, '-m', 'esptool', '--chip', 'esp32s31', 'merge-bin', '--output', str(assets/full),
               *args['write_flash_args']]
        for offset, name in sorted(offsets.items()):
            cmd.extend([hex(offset), str(f/name)])
        subprocess.run(cmd, check=True, timeout=30)
        merged, end = (assets/full).read_bytes(), 0
        for offset, name in sorted(offsets.items()):
            data = (f/name).read_bytes()
            require(offset >= end and merged[end:offset] == b'\xff'*(offset-end)
                    and merged[offset:offset+len(data)] == data, 'Incorrect full image')
            end = offset + len(data)
        require(end == len(merged) < layout['storage'][2] and app == (stage/'web-stage/firmware.bin').read_bytes(), 'Layout')
        (assets/'release-provenance.json').write_text(json.dumps(provenance, indent=2, ensure_ascii=False)+'\n')
        body = f'''## 更新日志

{notes}

## 下载

Metalio E-INK4 Plus（ESP32-S31，16 MB）。请先备份，不要整片擦除。

{migration}- `{update}`：TF / OTA 应用镜像。
- `{full}`：USB 单文件镜像，从 `0x0` 写入。
- `{usb}`：完整 USB 包，解压后在 `flash_args` 所在目录使用 ESP-IDF v6.1 的 esptool：`python -m esptool --chip esp32s31 --port <串口> write-flash @flash_args`。
- `README.txt`、`SHA256SUMS`、`release-provenance.json`：说明、校验值和来源。
- [标签源码](https://github.com/{repo}/tree/{source})、[同次 LGPL 重链接材料和说明]({url})、[WHATWG 许可](https://github.com/{repo}/blob/{source}/licenses/WHATWG-Encoding-BSD-3-Clause.txt)。

## 验证

[正式构建 #{run['databaseId']}]({run['url']})，源提交 `{source}`，验证提交 `{target}`。宿主回归通过，分区与 {prev} 相同，重链接 ELF 一致。应用 SHA-256：`{digest(app)}`。
平台草稿 #{draft['id']}，官网和 OTA 以管理员审核后的公开版本为准。未执行刷机或实屏验收。
'''
        (assets/'README.txt').write_text(f'mogo E4p {version}\n\n'+body)
        (stage/'release-body.md').write_text(body)
        files = {name:(f/name).read_bytes() for name in (*PARTS.values(), 'flash_args', 'flasher_args.json')}
        files.update({name:(assets/name).read_bytes() for name in ('README.txt', 'release-provenance.json')})
        files.update(licenses(source, base/'official-relink'))
        files['SHA256SUMS'] = ''.join(f'{digest(data)}  {name}\n' for name,data in files.items()).encode()
        with zipfile.ZipFile(assets/usb, 'x', zipfile.ZIP_DEFLATED) as z:
            for name, data in files.items():
                z.writestr(name, data)
        with zipfile.ZipFile(assets/usb) as z:
            require(z.namelist() == list(files) and all(z.read(n) == data for n,data in files.items()), 'USB mismatch')
        sums = ''.join(f'{sha(p)}  {p.name}\n' for p in sorted(assets.iterdir()))
        (assets/'SHA256SUMS').write_text(sums)
        result = dict(version=version, commit=source, runId=run['databaseId'], assets=[describe(p) for p in sorted(assets.iterdir())])
        (stage/'packaging-result.json').write_text(json.dumps(result, indent=2)+'\n')
        stage.rename(out)
    print(out)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('base', type=Path)
    parser.add_argument('material_commit')
    args = parser.parse_args()
    build(args.base.resolve(), args.material_commit)
