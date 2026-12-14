#!/usr/bin/env python3
"""只读预取与核验同次发布产物。/ Read-only, resumable fetch of same-run release inputs."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import subprocess
import tempfile
import time
from threading import Event
from urllib.error import HTTPError
from urllib.request import build_opener, HTTPRedirectHandler, Request
import zipfile

ROOT = Path(__file__).resolve().parents[1]
CHUNK = 1 * 1024 * 1024
NAMES = {'lgpl-relink': 'official-relink', 'firmware': 'official-build'}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def command(*args):
    return subprocess.check_output(args, text=True, cwd=ROOT, timeout=25).strip()


def sha(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def select(manifest, tag, run, prefix):
    name = f"{prefix}-{tag}-{run['databaseId']}"
    items = [a for a in manifest['artifacts'] if a['name'] == name]
    require(len(items) == 1, f'{name}: not ready or ambiguous')
    item = items[0]
    origin = item['workflow_run']
    require(not item['expired'] and origin['id'] == run['databaseId'] and origin['head_sha'] == run['headSha']
            and origin['repository_id'] == origin['head_repository_id'] and item['size_in_bytes'] > 0
            and re.fullmatch('sha256:[0-9a-f]{64}', item['digest']), f'{name}: invalid identity or digest')
    return item


class NoRedirect(HTTPRedirectHandler):
    def redirect_request(self, *args):
        return None


def signed_location(repo, artifact_id):
    # 凭据仅发给 GitHub，不传给签名下载地址。/ Never forward credentials to the signed download URL.
    token = command('gh', 'auth', 'token', '--hostname', 'github.com')
    url = f'https://api.github.com/repos/{repo}/actions/artifacts/{int(artifact_id)}/zip'
    try:
        build_opener(NoRedirect()).open(Request(url, headers={'Authorization': 'Bearer ' + token}), timeout=15)
    except HTTPError as error:
        location = error.headers.get('Location', '')
        if error.code == 302 and re.fullmatch(r'https://[^\s"\\]+', location):
            return location
    raise ValueError('No HTTPS artifact redirect')


def fetch_range(url, path, start, end, size, seconds, proxy=None):
    # 签名不进命令行或日志；低速持续传输也受总时限约束。/ Hide signatures and cap wall time even on trickle feeds.
    partial = path.with_suffix('.resume')
    total = end-start+1
    if partial.exists():
        require(0 < partial.stat().st_size < total, 'Invalid partial range')
        start += partial.stat().st_size
    temp = path.with_suffix('.part')
    args = ['curl', '-q', '--config', '-', '--silent', '--fail', '--max-time', str(seconds),
            '--connect-timeout', '6', '--range', f'{start}-{end}', '--max-filesize', str(end-start+1),
            '--dump-header', '-', '--output', str(temp)]
    if proxy:
        args.extend(['--proxy', proxy])
    result = subprocess.run(args, input=f'url = "{url}"\n', capture_output=True, text=True, timeout=seconds+2)
    headers = result.stdout.lower().splitlines()
    if (result.returncode not in (0, 18, 28) or not any(re.match(r'http/\S+ 206\b', h) for h in headers)
            or f'content-range: bytes {start}-{end}/{size}' not in headers
            or not temp.exists() or not 0 < temp.stat().st_size <= end-start+1):
        return False
    with partial.open('ab') as stream:
        stream.write(temp.read_bytes())
    temp.unlink()
    if partial.stat().st_size == total:
        partial.replace(path)
        return True
    return False


def download(repo, item, archive):
    size, digest = item['size_in_bytes'], item['digest'].split(':')[1]
    if archive.exists():
        require(archive.stat().st_size == size and sha(archive) == digest, f'Conflicting cache: {archive}')
        return
    chunks = archive.parent / f'ranges-{CHUNK}-{digest}'
    chunks.mkdir(exist_ok=True)
    offsets = range(0, size, CHUNK)
    fallback = os.getenv('RELEASE_ARTIFACT_PROXY')
    require(not fallback or re.fullmatch('http://127[.]0[.]0[.]1:[0-9]{1,5}', fallback), 'Expected local proxy')
    switch = Event()
    deadline = time.monotonic() + 150
    for attempt in range(3):
        missing = [i for i in offsets if not (chunks / str(i)).is_file()
                   or (chunks / str(i)).stat().st_size != min(CHUNK, size-i)]
        if not missing or time.monotonic() >= deadline:
            break
        print(f"{item['name']}: {len(missing)} ranges pending, pass {attempt+1}", flush=True)
        url = signed_location(repo, item['id'])

        def get(i):
            remaining = int(deadline-time.monotonic())
            if remaining > 0:
                proxy = fallback if switch.is_set() else None
                ok = fetch_range(url, chunks / str(i), i, min(size, i+CHUNK)-1, size, min(20, remaining), proxy)
                if not ok and fallback and not switch.is_set():
                    switch.set()
                    print('Direct range failed; using configured local proxy for remaining ranges', flush=True)

        with ThreadPoolExecutor(max_workers=8) as pool:
            list(pool.map(get, missing))
        if not fallback and not any((chunks/str(i)).is_file() for i in missing):
            break
    temp = archive.with_suffix('.partial')
    with temp.open('wb') as stream:
        for i in offsets:
            path = chunks / str(i)
            require(path.exists() and path.stat().st_size == min(CHUNK, size-i),
                    'Incomplete download; rerun the same command to resume missing ranges')
            stream.write(path.read_bytes())
    require(sha(temp) == digest, f'Archive digest mismatch; quarantine {chunks} before retrying')
    temp.replace(archive)


def extract(archive, dest):
    # 复用前逐文件核对，拒绝越界、链接、改写与额外文件。/ Check cached contents, paths, links and extra files.
    with zipfile.ZipFile(archive) as z, tempfile.TemporaryDirectory(dir=dest.parent) as folder:
        fresh = not dest.exists()
        target = Path(folder) / 'extract' if fresh else dest
        require(not target.is_symlink(), 'Unsafe cache root')
        seen = set()
        for entry in z.infolist():
            path = Path(entry.filename)
            require(not path.is_absolute() and '..' not in path.parts and '\\' not in entry.filename
                    and not stat.S_ISLNK(entry.external_attr >> 16), 'Unsafe ZIP entry')
            if entry.is_dir():
                continue
            require(path not in seen, 'Duplicate ZIP entry')
            seen.add(path)
            if fresh:
                z.extract(entry, target)
            else:
                require((target/path).resolve().is_relative_to(target.resolve())
                        and (target/path).read_bytes() == z.read(entry), f'Changed cache: {path}')
        paths = list(target.rglob('*'))
        require(seen and not any(p.is_symlink() for p in paths)
                and seen == {p.relative_to(target) for p in paths if p.is_file()}, 'Unexpected cache contents')
        if fresh:
            target.rename(dest)


def draft_receipt(log):
    receipts = []
    for line in log.splitlines():
        if '\tUpload draft to platform\t' in line and '{"' in line:
            try:
                obj = json.loads(line[line.index('{"'):])
            except json.JSONDecodeError:
                continue
            if obj.get('status') == 'DRAFT' and type(obj.get('id')) is int:
                receipts.append({k: obj[k] for k in ('status', 'id', 'reused')})
    require(len(receipts) == 1, 'Inspect the platform receipt; do not submit again')
    return receipts[0]


def collect_baseline(base, repo, target):
    import ota_signer_config as signer
    from theme_mirror_config import render
    api = 'https://mogo.mantake.shop/api/v2/'

    def get(path):
        return json.loads(command('curl', '-q', '-fsS', '--max-time', '20', '-H', 'Cache-Control: no-cache', api+path))

    def variable(name):
        return command('gh', 'variable', 'get', 'MOGO_THEME_'+name, '-R', 'github.com/'+repo)

    with ThreadPoolExecutor(max_workers=5) as pool:
        web = pool.submit(get, 'firmware/devices/mogo-e4p/latest')
        ota = pool.submit(get, 'ota/devices/mogo-e4p/update.json')
        mirror = render(*pool.map(variable, ('MIRROR_IPV4', 'MIRROR_PORT', 'SIGNER_HEX')))
        web, ota = web.result(), ota.result()
    version = web['version']
    require(re.fullmatch(r'[0-9]+\.[0-9]+\.[0-9]+', version) and version == ota['version'] and mirror,
            'Review current website, OTA and theme mirror')
    prior = json.loads(command('gh', 'release', 'download', 'v'+version, '-R', 'github.com/'+repo,
                               '-p', 'release-provenance.json', '-O', '-'))
    require(prior['version'] == version and prior['repository'] == repo, 'Wrong previous release')
    records = [('baseline-public-web', web), ('baseline-public-ota', ota), ('previous-release-provenance', prior)]
    if signer.required(target) and '-rc' not in target:
        from ota_release_verify import official, verify_signature
        require(version != target, 'Cannot use the target release as its own baseline')
        trusted = signer.github_keys()
        floor = verify_signature(official(signer.OFFICIAL), ota, trusted, int(time.time()), require_mirror=False)
        records.append(('baseline-signed-ota', floor))
    for name, value in records:
        path = base / (name+'.json')
        require(not path.exists() or json.loads(path.read_text()) == value, 'Baseline changed; inspect before continuing')
        path.write_text(json.dumps(value, indent=2)+'\n')
    path = base / 'theme-mirror.defaults'
    require(not path.exists() or path.read_text() == mirror, 'Theme mirror changed')
    path.write_text(mirror)
    print('Recorded website, OTA, previous release and theme mirror:', version)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('tag')
    parser.add_argument('run', type=int)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--baseline', action='store_true', help='record public compatibility inputs during build')
    mode.add_argument('--prefetch', action='store_true', help='only cache relinking inputs during regression')
    args = parser.parse_args()
    require(re.fullmatch(r'v\d{1,5}\.\d{1,5}\.\d{1,5}(-rc\d{1,5})?', args.tag), 'Invalid tag')
    origin = command('git', 'remote', 'get-url', 'origin').removesuffix('.git')
    match = re.fullmatch(r'(?:https://github.com/|git@github.com:)([\w.-]+/mogo-e4p)', origin)
    require(match, 'Check GitHub origin')
    repo = match[1]
    source = command('git', 'rev-parse', f'refs/tags/{args.tag}^{{commit}}')
    base = ROOT / 'build' / f'release-{args.tag[1:]}-{args.run}'
    base.mkdir(parents=True, exist_ok=True)
    if args.baseline:
        return collect_baseline(base, repo, args.tag[1:])
    endpoint = f'repos/{repo}/actions/runs/{args.run}'
    data = json.loads(command('gh', 'api', '--hostname', 'github.com', endpoint))
    require(data['id'] == args.run and data['path'] == '.github/workflows/ota-submit.yml'
            and data['repository']['full_name'] == repo and data['event'] in ('push', 'workflow_dispatch')
            and (data['event'] != 'push' or data['head_sha'] == source), 'Wrong release workflow or tag')
    require((args.prefetch and data['status'] == 'in_progress') or
            (data['status'] == 'completed' and data['conclusion'] == 'success'), 'Run is not eligible')
    run = dict(databaseId=args.run, headSha=data['head_sha'], url=data['html_url'], event=data['event'],
               status=data['status'], conclusion=data['conclusion'], attempt=data['run_attempt'])
    manifest = json.loads(command('gh', 'api', '--hostname', 'github.com', endpoint+'/artifacts?per_page=100'))
    for prefix, local in NAMES.items():
        item = select(manifest, args.tag, run, prefix)
        archive = base / (local + '.zip')
        download(repo, item, archive)
        extract(archive, base / local)
        print(f"{local}: {item['digest']}", flush=True)
        if args.prefetch:
            return
    meta = json.loads((base / 'official-build/platform-submission.json').read_text())
    proof = json.loads((base / 'official-build/validation-provenance.json').read_text())
    require(meta['repository'] == repo and meta['tag'] == args.tag and meta['version'] == args.tag[1:]
            and meta['commit'] == source == proof['sourceCommit'] and meta['runId'] == str(args.run)
            and run['headSha'] == proof['workflowCommit'] and proof['verifiedAfterTests'] is True
            and proof['runtimeFilesMatch'] is True and proof['appSha256BeforeValidation'] == meta['sha256']['app']
            == sha(base / 'official-build/Read_Pico.bin'), 'Release provenance mismatch')
    jobs = json.loads(command('gh', 'api', '--hostname', 'github.com', endpoint+'/jobs'))['jobs']
    logs = {}
    for job in jobs:
        if job['name'] in ('build', 'submit', 'release') and job['conclusion'] == 'success':
            logs[job['name']] = command('gh', 'run', 'view', '-R', 'github.com/'+repo,
                                        '--job', str(job['id']), '--log')
    draft = draft_receipt(logs.get('submit') or logs.get('release', ''))
    build_log = logs.get('build') or logs.get('release', '')
    image = re.search(r'Initialize containers[^\n]+Digest: (sha256:[a-f0-9]{64})', build_log)
    require(image, 'Missing IDF container digest in build log')
    run['image'] = 'espressif/idf@' + image[1]
    for name, record in [('artifact-manifest', manifest), ('official-run', run), ('ota-draft', draft)]:
        (base / (name+'.json')).write_text(json.dumps(record, indent=2)+'\n')
    print(base)


if __name__ == '__main__':
    main()
