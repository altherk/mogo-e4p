#!/usr/bin/env python3
"""独立生成验签向量，覆盖设备端解析器。/ Generate independent vectors for the device parser."""
import base64
import json
import os
from pathlib import Path
import subprocess
import tempfile
from ota_signer_config import render
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec, utils

root = Path(__file__).resolve().parents[1]
psa = Path(os.environ['IDF_PATH']) / 'components/mbedtls/mbedtls/tf-psa-crypto'
build = root / 'build/ota-signed-psa'
compat = build / 'compat/mbedtls'
compat.mkdir(parents=True, exist_ok=True)
for header in ('bignum', 'ecp'):
    (compat / f'{header}.h').write_text(f'#include "mbedtls/private/{header}.h"\n')
flags = ['-fsanitize=address,undefined', '-I'+str(compat.parent)]
subprocess.run(['cmake', '-G', 'Ninja', '-S', psa, '-B', build, '-DENABLE_TESTING=OFF',
                '-DENABLE_PROGRAMS=OFF', '-DGEN_FILES=OFF', '-DCMAKE_C_FLAGS='+' '.join(flags)], check=True)
subprocess.run(['cmake', '--build', build], check=True)
key = ec.generate_private_key(ec.SECP256R1())
point = key.public_key().public_bytes(serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint).hex()


backup = ec.generate_private_key(ec.SECP256R1()).public_key().public_bytes(
    serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint).hex()
assert not render('', '') and 'CONFIG_MOGO_OTA_SIGNED=y' in render(point, backup)
for invalid in ('', point, '04' + '0' * 128, '02' + 'a' * 64):
    try:
        render(point, invalid)
    except ValueError:
        continue
    raise AssertionError('invalid backup accepted')


def encode(b):
    return base64.urlsafe_b64encode(b).decode().rstrip('=')


def sign(body):
    payload = json.dumps(body, ensure_ascii=False, separators=(',', ':')).encode()
    message = b'mogo-ota-v2\0primary\0' + payload
    r, s = utils.decode_dss_signature(key.sign(message, ec.ECDSA(hashes.SHA256())))
    return json.dumps(dict(schema=2, kid='primary', payload=encode(payload),
                           sig=encode(r.to_bytes(32, 'big')+s.to_bytes(32, 'big'))))


paused = dict(device='mogo-e4p', channel='stable', state='paused', seq=42, issued_at=1800000000, expires_at=1800259200)
release = dict(schema=1, version='1.3.3', project='Read_Pico', board='METALIO-EINK4P', layout='mogo-e4p-dual-5m-v1',
               minimum_base_version='0.0.0', sha256='a'*64, size=4803376, notes='测试',
               url='https://mogo.mantake.shop/files/firmware/ota/'+'a'*64+'-v39.bin')
active = dict(paused, state='active', cnb_enabled=True, release=release)
with tempfile.TemporaryDirectory() as tmp:
    test = Path(tmp) / 'test'
    wire = Path(tmp) / 'wire'
    cjson = root / 'managed_components/espressif__cjson/cJSON'
    subprocess.run(['cc', '-std=gnu11', '-Wno-deprecated-declarations', *flags, '-DCONFIG_IDF_TARGET_ESP32S31',
                    '-I'+str(psa/'include'), '-I'+str(psa/'drivers/builtin/include'), '-I'+str(cjson),
                    '-Imain/ota', '-Itools/ota_stubs', 'tools/ota_signed_host_test.c', 'main/ota/ota_signed.c',
                    'main/ota/ota_release.c', cjson/'cJSON.c', build/'core/libtfpsacrypto.a', '-lm', '-o', test],
                   cwd=root, check=True)
    cases = [('active', sign(active)), ('paused', sign(paused)), ('reject', json.dumps(release)),
             ('reject', sign(active) + 'x'), ('reject', sign(active).replace('"schema":', '"schema":2,"schema":')),
             ('reject', sign(active).replace('"sig": "', '"sig": "X'))]
    for delta in (dict(channel='beta'), dict(seq=0), dict(seq=1.5), dict(device='other'), dict(expires_at=1800259201),
                  dict(cnb_enabled='true'), dict(release=dict(release, version='1.3.3-rc1')),
                  dict(release=dict(release, notes='a\0b')), dict(release=dict(release, url='https://cnb.cool/other.bin'))):
        cases.append(('reject', sign(dict(active, **delta))))
    for expected, data in cases:
        wire.write_text(data)
        subprocess.run([test, point, wire, expected], check=True)
    print('PASS:',len(cases),'signed OTA fixtures')
    # 独立 Java OtaSigner 的临时公钥和原始响应，不含私钥。/ Exact Java responses with a throwaway public key only.
    java = json.loads((root / 'tools/ota_signed_java_fixture.json').read_text())
    for state in ('active', 'paused'):
        wire.write_text(java[state])
        subprocess.run([test, java['point'], wire, state], check=True)
    print('PASS: Java OtaSigner -> firmware PSA (active, paused)')
