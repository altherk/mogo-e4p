#!/usr/bin/env python3
"""只读检查草稿、公开附件及平台清单。/ Read-only verification of release assets and platform manifests."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import re
import time

import ota_signer_config as signer
from ota_release_verify import unique, verify_channels
from release_bundle import PARTS, describe, signed_provenance
from release_fetch import command, require
from release_materials import read
from verify_flash_bundle import LAYOUT


def get(url, allow_missing=False):
    body, code = command('curl', '-q', '-sS', '--max-time', '20', '-H', 'Cache-Control: no-cache',
                         '-w', '\n%{http_code}', url).rsplit('\n', 1)
    if allow_missing and code == '404':
        return None
    require(code == '200', f'Cannot verify {url}: HTTP {code}')
    return json.loads(body, object_pairs_hook=unique)


def check_assets(remote, result, proof, release_id, draft):
    version = result['version']
    require(remote['id'] == release_id and remote['draft'] is draft and remote['prerelease'] is False
            and remote['tag_name'] == 'v'+version and remote['name'] == 'mogo E4p '+version
            and result['commit'] in remote['body'] and proof['relinking']['materialUrl'] in remote['body']
            and proof['workflow']['url'] in remote['body'], 'Wrong release or description')
    expected = {a['name']:a for a in result['assets']}
    require(len(remote['assets']) == len(expected) == 6, 'Incomplete asset set')
    for asset in remote['assets']:
        row = expected.pop(asset['name'])
        require(asset['state'] == 'uploaded' and asset['size'] == row['size']
                and asset.get('digest') == 'sha256:'+row['sha256'], f"Check remote bytes: {asset['name']}")


def signed_build(base, proof, result):
    version = proof['version']
    if not signer.required(version):
        return None
    folder = base/'official-build'
    app = describe(folder/'Read_Pico.bin')
    update = dict(app, name=f'mogo-e4p-update-{version}.bin')
    require(proof.get('signedOta') == signed_provenance(base)
            and app == proof['buildParts']['app'] and update in result['assets'], 'Wrong signed OTA build or update')
    return signer.check_build(folder)


def platform(base, proof, trusted):
    version = proof['version']
    api = 'https://mogo.mantake.shop/api/v2/'
    with ThreadPoolExecutor(max_workers=3) as pool:
        web = pool.submit(get, api+'firmware/devices/mogo-e4p/latest')
        ota = pool.submit(get, api+'ota/devices/mogo-e4p/update.json')
        fixed = get(api+'firmware/devices/mogo-e4p/versions/'+version, True)
        web, ota = web.result(), ota.result()
    old = read(base/'baseline-public-ota.json')
    if fixed is None and version != web['version'] == ota['version'] == old['version']:
        require(ota['sha256'] == old['sha256'] and web['parts'] == read(base/'baseline-public-web.json')['parts'],
                'Public baseline changed')
        return {'publicVersion': old['version'], 'targetPublic': False}
    meta = proof['platformSubmission']
    require(fixed and version == web['version'] == ota['version'] == fixed['version']
            and fixed['parts'] == web['parts'] and len(web['parts']) == 4
            and fixed['releaseNotes'] == web['releaseNotes'] == ota['notes'] == meta['releaseNotes']
            and all(ota[key] == LAYOUT[key] for key in ('project', 'board', 'layout'))
            and ota['minimum_base_version'] == old['minimum_base_version'], 'Partial or incompatible publication')
    args = read(base/'official-build/flasher_args.json')
    require({int(p['offset'], 0): PARTS[p['name']] for p in fixed['parts']} ==
            {int(k, 0): v for k, v in args['flash_files'].items()}, 'Wrong public addresses')
    for item in [*fixed['parts'], dict(ota, name='app')]:
        part = proof['buildParts'][item['name']]
        require(item['url'].startswith('https://mogo.mantake.shop/files/firmware/')
                and item['size'] == part['size'] and item['sha256'] == part['sha256'] == meta['sha256'][item['name']],
                'Public file metadata mismatch')
    receipt = {'publicVersion': version, 'targetPublic': True, 'platformManifestsVerified': True}
    if signer.required(version):
        try:
            signed = proof['signedOta']
            floor = dict(seq=signed['previousSeq'], issuedAt=signed['previousIssuedAt'])
            receipt['signedOta'] = verify_channels(ota, trusted, proof['buildParts']['app'], previous=floor)
        except Exception as exc:
            raise SystemExit(f'Official {version} is public; dual OTA NOT verified: {exc}. '
                             'Inspect mirror status and retry verification, not publication.') from exc
    return receipt


def verify(base, release_id, draft, require_public=False):
    delivery = base/'delivery'
    result = read(delivery/'packaging-result.json')
    proof = read(delivery/'assets/release-provenance.json')
    repo = proof['repository']
    require(re.fullmatch(r'[\w.-]+/mogo-e4p', repo) and result['version'] == proof['version']
            and result['commit'] == proof['commit'] and result['runId'] == proof['workflow']['databaseId']
            and result['assets'] == [describe(p) for p in sorted((delivery/'assets').iterdir())], 'Changed local bundle')
    trusted = signed_build(base, proof, result)
    api = f'repos/{repo}/releases/'
    remote = json.loads(command('gh', 'api', '--hostname', 'github.com', api+str(release_id)))
    check_assets(remote, result, proof, release_id, draft)
    receipt = dict(releaseId=release_id, githubDraft=draft, assetsVerified=6,
                   submittedDraftId=proof['platformDraft']['id'])
    if not draft:
        public = get(f"https://api.github.com/{api}tags/{proof['tag']}?verify={time.time_ns()}")
        check_assets(public, result, proof, release_id, False)
        receipt.update(platform(base, proof, trusted))
    print(json.dumps(receipt, indent=2))
    if require_public and not receipt['targetPublic']:
        raise SystemExit('Platform approval pending: verify again after publication')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('base', type=Path)
    parser.add_argument('release_id', type=int)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--draft', action='store_true')
    mode.add_argument('--require-public', action='store_true', help='fail if platform approval is still pending')
    args = parser.parse_args()
    verify(args.base, args.release_id, args.draft, args.require_public)
