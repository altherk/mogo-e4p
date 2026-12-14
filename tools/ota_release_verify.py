#!/usr/bin/env python3
"""只读验收线上双通道，不提交升级回执。/ Verify live dual delivery without sending OTA receipts."""
import argparse
import base64
import hashlib
import http.client
import json
import re
import time
from urllib.parse import urlsplit

from cryptography.exceptions import InvalidSignature
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric import ec, utils

from ota_cnb_probe import fetch, read_body
from ota_signer_config import ASSET, OFFICIAL, RAW, github_keys
from release_fetch import command, require
from verify_flash_bundle import LAYOUT


def unique(pairs):
    obj = dict(pairs)
    require(len(obj) == len(pairs), 'Duplicate OTA manifest field')
    return obj


def decode(value):
    require(isinstance(value, str) and re.fullmatch('[a-zA-Z0-9_-]+', value), 'Invalid OTA base64url')
    raw = base64.urlsafe_b64decode(value+'='*(-len(value) % 4))
    require(base64.urlsafe_b64encode(raw).rstrip(b'=') == value.encode(), 'Noncanonical OTA base64url')
    return raw


def verify_signature(wire, legacy, trusted, now, *, require_mirror=True):
    require(0 < len(wire) <= 8192, 'Invalid signed manifest size')
    doc = json.loads(wire.decode(), object_pairs_hook=unique)
    require(isinstance(doc, dict) and set(doc) == {'schema', 'kid', 'payload', 'sig'}
            and doc['schema'] == 2 and doc['kid'] in ('primary', 'backup'), 'Invalid signed envelope')
    kid = doc['kid']
    payload, sig = decode(doc['payload']), decode(doc['sig'])
    require(len(sig) == 64, 'Invalid signature size')
    der = utils.encode_dss_signature(int.from_bytes(sig[:32], 'big'), int.from_bytes(sig[32:], 'big'))
    try:
        trusted[kid].verify(der, b'mogo-ota-v2\0'+kid.encode()+b'\0'+payload, ec.ECDSA(hashes.SHA256()))
    except InvalidSignature as exc:
        raise ValueError('Invalid OTA signature') from exc
    body = json.loads(payload.decode(), object_pairs_hook=unique)
    require(isinstance(body, dict) and set(body) == {'device', 'channel', 'state', 'seq', 'issued_at', 'expires_at',
                                                   'cnb_enabled', 'release'}
            and body['device'] == 'mogo-e4p' and body['channel'] == 'stable' and body['state'] == 'active',
            'Paused OTA or wrong scope')
    require(all(type(body[k]) is int and 0 < body[k] < 2**53 for k in ('seq', 'issued_at', 'expires_at'))
            and body['issued_at'] <= now < body['expires_at'] <= body['issued_at']+72*3600, 'Invalid OTA lifetime or seq')
    require(json.dumps(body['release'], sort_keys=True) == json.dumps(legacy, sort_keys=True),
            'Signed release differs from legacy update.json')
    require(type(body['cnb_enabled']) is bool, 'Missing mirror decision')
    if require_mirror:
        require(body['cnb_enabled'], 'CNB not authorized yet; check mirror status and retry verification only')
    return dict(kid=kid, seq=body['seq'], issuedAt=body['issued_at'], expiresAt=body['expires_at'])


def official(url, *, head_size=None):
    # 不下载官网 BIN，避免验收被算作用户任务。/ Use HEAD on the official app to avoid counting a download.
    target = urlsplit(url)
    require(target.scheme == 'https' and target.netloc == 'mogo.mantake.shop', 'Unexpected official origin')
    conn = http.client.HTTPSConnection(target.hostname, timeout=12)
    try:
        conn.request('HEAD' if head_size else 'GET', target.path+'?t='+str(int(time.time())),
                     headers={'Cache-Control': 'no-cache', 'Accept-Encoding': 'identity'})
        res = conn.getresponse()
        require(res.status == 200, f'Official endpoint: HTTP {res.status}')
        if head_size:
            require(res.headers.get_all('Content-Length') == [str(head_size)], 'Official app length mismatch')
            return
        if url == OFFICIAL:
            require(res.getheader('Content-Length') and 'no-store' in res.getheader('Cache-Control', ''),
                    'Signed endpoint requires Content-Length and no-store')
        return read_body(res, 8192)
    finally:
        conn.close()


def verify_channels(legacy, trusted, app, *, previous=None):
    version, size, sha = legacy['version'], legacy['size'], legacy['sha256']
    require(re.fullmatch(r'[0-9]+\.[0-9]+\.[0-9]+', version) and len(legacy) == 10
            and type(legacy['schema']) is int and legacy['schema'] == 1 and isinstance(legacy.get('notes'), str)
            and all(legacy[k] == LAYOUT[k] for k in ('project', 'layout', 'board'))
            and legacy['minimum_base_version'] == '0.0.0' and type(size) is int and 16 < size <= 0x500000
            and (size, sha) == (app['size'], app['sha256']) and re.fullmatch('[a-f0-9]{64}', sha)
            and re.fullmatch(r'https://mogo\.mantake\.shop/files/firmware/ota/'+sha+r'-v[1-9][0-9]{0,18}\.bin',
                             legacy['url']), 'Incompatible or unexpected official OTA release')
    wire = official(OFFICIAL)
    receipt = verify_signature(wire, legacy, trusted, int(time.time()))
    if previous is not None:
        require(receipt['seq'] > previous['seq'] and receipt['issuedAt'] >= previous['issuedAt'],
                'Signed publication did not advance the previous device watermark')
    official(legacy['url'], head_size=size)
    raw = urlsplit(RAW).path+'?t='+str(int(time.time()))
    require(fetch(raw)[0] == wire, 'CNB Raw differs from official signed bytes')
    asset = urlsplit(ASSET % (version, version)).path
    data = fetch(asset, offset=0, size=size)[0]
    require(len(data) == size and hashlib.sha256(data).hexdigest() == sha, 'CNB app digest mismatch')
    require(fetch(asset, offset=size-16, size=size)[0] == data[-16:], 'CNB resume bytes mismatch')
    require(time.time() < receipt['expiresAt'], 'Authorization expired during verification')
    return dict(receipt, version=version, size=size, sha256=sha, rawMatches=True, rangeVerified=True)


if __name__ == '__main__':
    argparse.ArgumentParser(description=__doc__).parse_args()
    # 打标前检查当前线上版本；不替代新版本的同源验收。/ Check the current baseline, not the next release.
    trusted = github_keys()
    legacy = json.loads(official(OFFICIAL.removesuffix('signed/stable.json')+'update.json'), object_pairs_hook=unique)
    version = legacy['version']
    require(re.fullmatch(r'[0-9]+\.[0-9]+\.[0-9]+', version), 'Expected a stable baseline')
    release = json.loads(command('gh', 'api', '--hostname', 'github.com',
                                 'repos/chopper1026/mogo-e4p/releases/tags/v'+version))
    require(release['tag_name'] == 'v'+version and not release['draft'] and not release['prerelease'], 'Wrong baseline')
    asset, = [a for a in release['assets'] if a['name'] == f'mogo-e4p-update-{version}.bin']
    require(asset['state'] == 'uploaded' and asset['digest'] == 'sha256:'+legacy['sha256'], 'GitHub digest mismatch')
    print(json.dumps(verify_channels(legacy, trusted, dict(size=asset['size'], sha256=legacy['sha256'])), indent=2))
