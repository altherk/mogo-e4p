#!/usr/bin/env python3
"""验证公开 OTA 测试线路，不写远端、不使用正式包。/ Probe public OTA fixtures without remote writes or real firmware."""
import argparse
import hashlib
import http.client
import json
import os
from pathlib import Path
import re
import secrets
import ssl
import time
from urllib.parse import urlsplit

SIZE = 5 * 1024 * 1024
TAG = 'probe-v1'
NAME = 'mogo-network-test-not-firmware.bin'
RAW = 'probe/network.json'
OUT = Path(__file__).resolve().parents[1] / 'build' / 'cnb-probe' / TAG


def fixture():
    # 固定前缀不可能是 ESP 应用头。/ The fixed prefix cannot be an ESP application header.
    prefix = b'mogo NETWORK TEST ONLY - NOT FIRMWARE\n'
    blob = prefix + hashlib.shake_256(prefix).digest(SIZE - len(prefix))
    meta = dict(purpose='network-test-only', tag=TAG, file=NAME, size=SIZE,
                sha256=hashlib.sha256(blob).hexdigest())
    return meta, blob


def prepare():
    meta, blob = fixture()
    for path, data in [(OUT / RAW, (json.dumps(meta, indent=2) + '\n').encode()), (OUT / NAME, blob)]:
        path.parent.mkdir(parents=True, exist_ok=True)
        if path.exists():
            if path.read_bytes() != data:
                raise ValueError(f'refusing to overwrite {path.name}')
        else:
            with path.open('xb') as f:
                f.write(data)
        print(path)
    print(json.dumps(meta))


def repo_name(value):
    if not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9_-]{0,49}/[A-Za-z0-9][A-Za-z0-9_.-]{0,99}', value):
        raise argparse.ArgumentTypeError('expected org/repo')
    return value


def read_body(response, limit):
    lengths = response.headers.get_all('Content-Length', [])
    enc = response.getheader('Transfer-Encoding', '').lower()
    if (response.getheader('Content-Encoding', 'identity').lower() != 'identity'
            or enc not in ('', 'chunked') or (enc and lengths) or len(lengths) > 1):
        raise ValueError('ambiguous HTTP framing or compressed response')
    if lengths:
        if not re.fullmatch('[0-9]+', lengths[0]) or int(lengths[0]) > limit:
            raise ValueError('bad Content-Length')
    elif not enc:
        raise ValueError('missing response framing')
    body = response.read(limit + 1)
    if len(body) > limit or (lengths and len(body) != int(lengths[0])):
        raise ValueError('oversized or truncated response')
    return body


def redirect(response):
    locations = response.headers.get_all('Location', [])
    if len(locations) != 1 or not re.fullmatch(
            r'https://asset\.cnb\.cool/assets/t/[A-Za-z0-9_-]{1,256}', locations[0]):
        raise ValueError('unexpected CNB redirect; review host and path before allowing it')
    return urlsplit(locations[0]).path


def fetch(path, *, offset=None, api=False, size=SIZE):
    # API 凭据只交给元数据接口；附件请求始终匿名。/ Only metadata receives credentials; assets are always anonymous.
    host = 'api.cnb.cool' if api else 'cnb.cool'
    headers = {'User-Agent': 'PICO_HTTPS_OTA_V1', 'Cache-Control': 'no-cache', 'Accept-Encoding': 'identity'}
    if api:
        token = os.getenv('CNB_PROBE_READ_TOKEN')
        if not token:
            raise ValueError('set CNB_PROBE_READ_TOKEN locally (repo-release:r)')
        headers.update(Authorization='Bearer ' + token, Accept='application/vnd.cnb.api+json')
    if offset:
        headers['Range'] = f'bytes={offset}-'
    for hop in range(2):
        conn = http.client.HTTPSConnection(host, timeout=12, context=ssl.create_default_context())
        try:
            conn.request('GET', path, headers=headers)
            res = conn.getresponse()
            if offset is not None and res.status == 302 and not hop and not api:
                path = redirect(res)
                host = 'asset.cnb.cool'
                continue
            if res.status != (206 if offset else 200):
                raise ValueError(f'{host}: unexpected HTTP {res.status}')
            if offset and res.headers.get_all('Content-Range') != [f'bytes {offset}-{size-1}/{size}']:
                raise ValueError('wrong resume offset or total size')
            limit = size - offset if offset is not None else (1024 * 1024 if api else 8192)
            return read_body(res, limit), hop, res.chunked
        finally:
            conn.close()
    raise ValueError('redirect limit reached')


def check(repo):
    meta, blob = fixture()
    raw = f'/{repo}/-/git/raw/main/{RAW}'
    asset = f'/{repo}/-/releases/download/{TAG}/{NAME}'
    for suffix in ('', f'?t={int(time.time())}'):
        body, _, chunked = fetch(raw + suffix)
        if json.loads(body) != meta:
            raise ValueError('unexpected probe manifest')
        print(f'Raw OK: {len(body)} bytes, chunked={chunked}, timestamp={bool(suffix)}', flush=True)
    for offset in (0, SIZE * 7 // 10, SIZE - 16):
        started = time.monotonic()
        data, hops, _ = fetch(asset, offset=offset)
        if not secrets.compare_digest(data, blob[offset:]):
            raise ValueError('unexpected attachment bytes')
        print(f'offset={offset} bytes={len(data)} redirects={hops} elapsed={time.monotonic()-started:.2f}s OK', flush=True)
    print('Verified SHA-256:', meta['sha256'])


def count(repo):
    data, _, _ = fetch(f'/{repo}/-/releases/tags/{TAG}', api=True)
    release = json.loads(data)
    assets = [a for a in release['assets'] if a['name'] == NAME]
    if release['tag_name'] != TAG or len(assets) != 1 or assets[0]['size'] != SIZE:
        raise ValueError('unexpected test release')
    value = assets[0].get('download_count')
    # 缺失不是零，不向生产统计写入。/ Missing is not zero; never write production counters.
    print('download_count:', value if type(value) is int and value >= 0 else 'unavailable')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest='action', required=True)
    sub.add_parser('prepare', help='create non-firmware fixtures under build/ only')
    for cmd in ('check', 'count'):
        sub.add_parser(cmd).add_argument('repo', type=repo_name)
    args = parser.parse_args()
    try:
        if args.action == 'prepare':
            prepare()
        elif args.action == 'check':
            check(args.repo)
        else:
            count(args.repo)
    except (OSError, http.client.HTTPException, KeyError, TypeError, ValueError) as exc:
        # 不输出响应正文、令牌及临时地址。/ Never print response bodies, tokens or temporary URLs.
        detail = str(exc) if type(exc) is ValueError and args.action != 'count' else type(exc).__name__
        parser.exit(1, f'{args.action} failed: {detail}\n')


if __name__ == '__main__':
    main()
