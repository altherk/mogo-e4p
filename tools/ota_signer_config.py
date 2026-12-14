#!/usr/bin/env python3
"""核对 OTA 发布公钥和最终固件。/ Verify OTA release public keys and the final firmware."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import subprocess

from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric import ec

# 轮换需先让旧设备信任下一把密钥。/ Deploy trust in the next signer before rotating.
PINS = {
    'primary': 'bd8607145f9f74bfdfa18ced0f143dd72792550680cf1a4ae4b5025ef9b78019',
    'backup': '9e171d0f83d38c0a8dd24826c0bdd13538ecde1d3b30a0e237ff20c0704ea49c',
}
NAMES = ('MOGO_OTA_SIGNER_HEX', 'MOGO_OTA_BACKUP_HEX')
OFFICIAL = 'https://mogo.mantake.shop/api/v2/ota/devices/mogo-e4p/signed/stable.json'
CNB = 'https://cnb.cool/mogo-ota/mogo-e4p/-/'
RAW = CNB + 'git/raw/main/ota/mogo-e4p/stable.json'
ASSET = CNB + 'releases/download/v%s/mogo-e4p-update-%s.bin'


def required(version):
    if not re.fullmatch(r'[0-9]+\.[0-9]+\.[0-9]+(?:-rc[0-9]+)?', version):
        raise ValueError('Invalid OTA build version')
    return tuple(map(int, version.partition('-')[0].split('.'))) >= (1, 3, 4)


def keys(primary, backup, *, release=True):
    result = {}
    for role, point in (('primary', primary), ('backup', backup)):
        if not re.fullmatch('04[0-9a-f]{128}', point):
            raise ValueError(f'Missing or malformed {role} OTA P-256 SEC1 point')
        key = ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(), bytes.fromhex(point))
        spki = key.public_bytes(serialization.Encoding.DER, serialization.PublicFormat.SubjectPublicKeyInfo)
        if release and hashlib.sha256(spki).hexdigest() != PINS[role]:
            raise ValueError(f'Wrong {role} OTA public key fingerprint')
        result[role] = key
    if primary == backup:
        raise ValueError('OTA keys must be independent')
    return result


def render(primary, backup, *, release=False):
    if not release and not primary and not backup:
        return ''
    keys(primary, backup, release=release)
    return ('CONFIG_MOGO_OTA_SIGNED=y\n'
            f'CONFIG_MOGO_OTA_SIGNER_HEX="{primary}"\n'
            f'CONFIG_MOGO_OTA_BACKUP_HEX="{backup}"\n')


def github_keys():
    repo = 'chopper1026/mogo-e4p'
    origin = subprocess.check_output(['git', 'remote', 'get-url', 'origin'], text=True).strip().removesuffix('.git')
    if origin not in ('https://github.com/'+repo, 'git@github.com:'+repo):
        raise ValueError('Check GitHub origin before verifying OTA variables')
    return keys(*(subprocess.check_output(['gh', 'variable', 'get', name, '-R', 'github.com/'+repo],
                                         text=True, timeout=20).rstrip('\n') for name in NAMES))


def check_build(folder):
    lines = (folder/'config/sdkconfig.h').read_text().splitlines()

    def value(name):
        prefix = '#define CONFIG_' + name + ' '
        matches = [line[len(prefix):] for line in lines if line.startswith(prefix)]
        if len(matches) != 1:
            raise ValueError(f'Missing or duplicate {name}')
        return matches[0]

    if value('MOGO_OTA_SIGNED') != '1':
        raise ValueError('Unsigned OTA build')
    points = [value(name) for name in NAMES]
    if not all(re.fullmatch('"04[0-9a-f]{128}"', p) for p in points):
        raise ValueError('Invalid OTA build configuration')
    points = [p[1:-1] for p in points]
    trusted = keys(*points)
    app = (folder/'Read_Pico.bin').read_bytes()
    if len(app) > 0x500000 or not all(s.encode()+b'\0' in app for s in (*points, OFFICIAL, RAW, ASSET)):
        raise ValueError('Oversized app or missing OTA keys/routes in image')
    return trusted


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--release', metavar='VERSION')
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('output', nargs='?', type=Path)
    mode.add_argument('--check-github', action='store_true')
    mode.add_argument('--verify-build', type=Path)
    args = parser.parse_args()
    if args.check_github:
        github_keys()
        print('OTA Actions variables match primary and backup SPKI pins')
    elif args.release and not required(args.release):
        # 历史标签不注入新配置。/ Keep historical tag retries free of new defaults.
        if args.output:
            args.output.write_text('')
    elif args.verify_build:
        check_build(args.verify_build)
        print('Signed OTA firmware and both public keys verified')
    else:
        args.output.write_text(render(*(os.getenv(n, '') for n in NAMES), release=bool(args.release)), encoding='ascii')
