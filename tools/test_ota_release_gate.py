#!/usr/bin/env python3
"""离线测试发布门禁，不使用真实签名私钥。/ Exercise release gates offline with ephemeral signers."""
import base64
import hashlib
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from cryptography.hazmat.primitives import serialization, hashes
from cryptography.hazmat.primitives.asymmetric import ec, utils

import ota_release_verify as live
import ota_signer_config as signer
import release_verify as release


def encode(value):
    return base64.urlsafe_b64encode(value).decode().rstrip('=')


class ReleaseGate(unittest.TestCase):
    def setUp(self):
        self.private = {role: ec.generate_private_key(ec.SECP256R1()) for role in ('primary', 'backup')}
        self.public = {role: k.public_key() for role, k in self.private.items()}
        pins = {role: hashlib.sha256(k.public_bytes(serialization.Encoding.DER,
                serialization.PublicFormat.SubjectPublicKeyInfo)).hexdigest() for role, k in self.public.items()}
        self.points = [k.public_bytes(serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint).hex()
                       for k in self.public.values()]
        pin_patch = patch.object(signer, 'PINS', pins)
        pin_patch.start()
        self.addCleanup(pin_patch.stop)
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.base = Path(tmp.name)
        self.folder = self.base/'official-build'
        (self.folder/'config').mkdir(parents=True)
        self.config = self.folder/'config/sdkconfig.h'
        self.config.write_text('#define CONFIG_MOGO_OTA_SIGNED 1\n'+''.join(
            f'#define CONFIG_{n} "{v}"\n' for n, v in zip(signer.NAMES, self.points)))
        self.bin = self.folder/'Read_Pico.bin'
        self.app = b''.join(s.encode()+b'\0' for s in (*self.points, signer.OFFICIAL, signer.RAW, signer.ASSET))
        self.bin.write_bytes(self.app)
        self.part = release.describe(self.bin)
        sha = self.part['sha256']
        self.legacy = dict(schema=1, version='1.3.4', project='Read_Pico', board='METALIO-EINK4P',
                           layout='mogo-e4p-dual-5m-v1', notes='测试', minimum_base_version='0.0.0',
                           url=f'https://mogo.mantake.shop/files/firmware/ota/{sha}-v40.bin', sha256=sha, size=len(self.app))

    def sign(self, kid='primary', **changes):
        body = dict(device='mogo-e4p', channel='stable', state='active', seq=4, issued_at=1000, expires_at=2000,
                    cnb_enabled=True, release=self.legacy)
        body.update(changes)
        payload = json.dumps(body).encode()
        msg = b'mogo-ota-v2\0'+kid.encode()+b'\0'+payload
        r, s = utils.decode_dss_signature(self.private[kid].sign(msg, ec.ECDSA(hashes.SHA256())))
        return json.dumps(dict(schema=2, kid=kid, payload=encode(payload),
                               sig=encode(r.to_bytes(32, 'big')+s.to_bytes(32, 'big')))).encode()

    def test_build_policy(self):
        self.assertFalse(signer.required('1.3.3'))
        for version in ('1.3.4', '1.3.10', '1.4.0-rc1', '2.0.0'):
            self.assertTrue(signer.required(version))
        self.assertFalse(signer.render('', ''))
        a, b = self.points
        for pair in (('', ''), (a, ''), (b, a), (a, a), ('04'+'0'*128, b)):
            with self.subTest(pair=pair), self.assertRaises(ValueError):
                signer.render(*pair, release=True)
        self.assertIn('CONFIG_MOGO_OTA_SIGNED=y', signer.render(a, b, release=True))
        config = self.config.read_text()
        for invalid in (config.replace('SIGNED 1', 'SIGNED 0'), config+config, config.replace(a, b)):
            self.config.write_text(invalid)
            with self.assertRaises(ValueError):
                signer.check_build(self.folder)
        self.config.write_text(config)
        for bad in (self.app.replace(b.encode(), b''), self.app[:-1], self.app.ljust(0x500001, b'0')):
            self.bin.write_bytes(bad)
            with self.assertRaises(ValueError):
                signer.check_build(self.folder)

    def test_provenance(self):
        self.assertIsNone(release.signed_build(self.base, dict(version='1.3.3'), {}))
        (self.base/'baseline-signed-ota.json').write_text(json.dumps(dict(seq=3, issuedAt=999)))
        proof = dict(version='1.3.4', buildParts=dict(app=self.part), signedOta=release.signed_provenance(self.base))
        result = dict(assets=[dict(self.part, name='mogo-e4p-update-1.3.4.bin')])
        self.assertEqual(set(release.signed_build(self.base, proof, result)), set(self.public))
        for bad in (dict(proof, signedOta=None), dict(proof, buildParts=dict(app={}))):
            with self.assertRaises(ValueError):
                release.signed_build(self.base, bad, result)
        with self.assertRaises(ValueError):
            release.signed_build(self.base, proof, dict(assets=[]))

    @patch('release_verify.get')
    @patch('ota_release_verify.time.time', return_value=1500)
    @patch('ota_release_verify.official')
    @patch('ota_release_verify.fetch')
    def test_approved_platform(self, fetch, official, clock, get):
        (self.base/'baseline-public-ota.json').write_text(json.dumps(dict(self.legacy, version='1.3.3')))
        parts = [dict(self.part, name=k, offset=hex(i*4096), url=self.legacy['url']) for i, k in enumerate(release.PARTS)]
        files = {p['offset']: release.PARTS[p['name']] for p in parts}
        (self.folder/'flasher_args.json').write_text(json.dumps(dict(flash_files=files)))
        public = dict(version='1.3.4', parts=parts, releaseNotes=self.legacy['notes'])
        get.side_effect = lambda url, *args: self.legacy if url.endswith('update.json') else public
        proof = dict(version='1.3.4', buildParts={k: self.part for k in release.PARTS},
                     signedOta=dict(previousSeq=3, previousIssuedAt=999),
                     platformSubmission=dict(releaseNotes=self.legacy['notes'],
                                             sha256={k: self.part['sha256'] for k in release.PARTS}))
        official.return_value = self.sign(cnb_enabled=False)
        with self.assertRaisesRegex(SystemExit, 'dual OTA NOT verified'):
            release.platform(self.base, proof, self.public)
        fetch.assert_not_called()
        wire = official.return_value = self.sign()
        fetch.side_effect = [(x, 0, False) for x in (wire, self.app, self.app[-16:])]
        receipt = release.platform(self.base, proof, self.public)
        self.assertTrue(receipt['targetPublic'])
        self.assertEqual(receipt['signedOta']['seq'], 4)

    def test_signed_scope_and_freshness(self):
        for kid in self.public:
            self.assertEqual(live.verify_signature(self.sign(kid), self.legacy, self.public, 1000)['kid'], kid)
        wire = self.sign()
        for bad in (wire.replace(b'primary', b'backup'), wire.replace(b'"schema":', b'"schema":2,"schema":'),
                    wire.replace(b'"sig": "', b'"sig": "='), self.sign(seq=True), self.sign(seq=0),
                    self.sign(expires_at=1500), self.sign(issued_at=1501), self.sign(expires_at=260201),
                    self.sign(channel='beta'), self.sign(device='other'), self.sign(state='paused'),
                    self.sign(cnb_enabled=False), self.sign(release=dict(self.legacy, notes='changed'))):
            with self.assertRaises(ValueError):
                live.verify_signature(bad, self.legacy, self.public, 1500)

    @patch('ota_release_verify.time.time', return_value=1500)
    @patch('ota_release_verify.official')
    @patch('ota_release_verify.fetch')
    def test_public_bytes(self, fetch, official, clock):
        wire = official.return_value = self.sign()
        for floor in (dict(seq=4, issuedAt=999), dict(seq=3, issuedAt=1001)):
            with self.assertRaises(ValueError):
                live.verify_channels(self.legacy, self.public, self.part, previous=floor)
        good = [wire, self.app, self.app[-16:]]
        fetch.side_effect = [(x, 0, False) for x in good]
        self.assertTrue(live.verify_channels(self.legacy, self.public, self.part)['rangeVerified'])
        self.assertEqual(fetch.call_args.kwargs, dict(size=len(self.app), offset=len(self.app)-16))
        self.assertEqual(fetch.call_args.args[0], '/mogo-ota/mogo-e4p/-/releases/download/v1.3.4/mogo-e4p-update-1.3.4.bin')
        for i in range(3):
            fetch.side_effect = [(x if j != i else b'X'+x[1:], 0, False) for j, x in enumerate(good)]
            with self.assertRaises(ValueError):
                live.verify_channels(self.legacy, self.public, self.part)
        with self.assertRaises(ValueError):
            live.verify_channels(dict(self.legacy, url='https://other.invalid/app.bin'), self.public, self.part)

    @patch('release_verify.verify_channels')
    @patch('release_verify.get')
    def test_admin_pending_does_not_require_new_mirror(self, get, verify):
        old = dict(self.legacy, version='1.3.3', parts=[])
        for key in ('web', 'ota'):
            (self.base/f'baseline-public-{key}.json').write_text(json.dumps(old))
        get.side_effect = lambda url, *args: None if '/versions/' in url else old
        receipt = release.platform(self.base, dict(version='1.3.4'), self.public)
        self.assertFalse(receipt['targetPublic'])
        verify.assert_not_called()


if __name__ == '__main__':
    unittest.main()
