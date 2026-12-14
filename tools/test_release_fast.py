#!/usr/bin/env python3
"""发布流程离线故障回归。/ Offline release gate and recovery fixtures."""
import copy
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

import release_checks as checks
import release_fetch as fetch
import release_verify as verify


class Shards(unittest.TestCase):
    def setUp(self):
        runner = checks.baseline(fetch.ROOT)
        self.groups = checks.plan(fetch.ROOT, runner)
        self.proof = dict(sourceCommit='source', validationCommit='validation', workflowCommit='workflow',
                          appSha256BeforeValidation='app', patchSha256='patch', runtimeFilesMatch=True,
                          changedFiles=['tools/fixture.py'], verifiedAfterTests=True)
        self.reports = [dict(self.proof, passed=group, index=i, candidate='sealed')
                        for i, group in enumerate(self.groups)]

    def check(self, reports):
        checks.check_reports(reports, self.groups, self.proof, 'sealed')

    def test_exact_coverage_and_matching_retry(self):
        runner = checks.baseline(fetch.ROOT)
        self.assertCountEqual([s for group in self.groups for s in group['suites']], list(runner.SUITES))
        self.assertCountEqual([s for group in self.groups for s in group['standalone']], checks.EXTRA)
        self.assertTrue(set(checks.SMOKE) <= runner.SUITES.keys())
        self.check(self.reports + self.reports[:1])
        with self.assertRaisesRegex(ValueError, 'Missing'):
            self.check(self.reports[:-1]+self.reports[:1])

    def test_reject_mixed_or_incomplete_receipts(self):
        for k in ('patchSha256', 'candidate', 'appSha256BeforeValidation', 'verifiedAfterTests',
                  'sourceCommit', 'workflowCommit', 'validationCommit', 'runtimeFilesMatch', 'changedFiles'):
            with self.subTest(k=k), self.assertRaises(ValueError):
                self.check([dict(self.reports[0], **{k: None}), *self.reports[1:]])
        for key in ('suites', 'standalone'):
            reports = copy.deepcopy(self.reports)
            reports[0]['passed'][key].pop()
            with self.assertRaises(ValueError):
                self.check(reports)

    def test_full_workflow_with_synthetic_suites(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root/'tools').mkdir()
            (root/'build').mkdir()
            (root/'build/Read_Pico.bin').write_bytes(b'candidate')
            (root/'.gitignore').write_text('build/\n')
            (root/'tools/reader_line_controls_host_test.py').touch()
            (root/'tools/run_reader_baseline.py').write_text('''import json, sys
from pathlib import Path
SUITES = {str(i): [] for i in range(12)}
def run(cmd, env, timeout):
    return dict(exit_code=0, output=cmd[-1])
if __name__ == '__main__':
    assert sys.argv[1] == '--output'
    report = dict(sanitizer_probe='passed', suites={k:dict(exit_code=0) for k in sys.argv[3:]})
    (Path(sys.argv[2])/'results.json').write_text(json.dumps(report))
''')
            for args in (['init', '-q'], ['add', '.'], ['-c', 'user.name=Fixture', '-c', 'user.email=fixture@example.invalid',
                                                     'commit', '-qm', 'test fixture']):
                subprocess.run(['git', *args], cwd=root, check=True)
            def invoke(*args):
                subprocess.run([sys.executable, checks.__file__, *args], check=True, cwd=root,
                               env=dict(os.environ, RELEASE_VALIDATION_COMMIT='', CANDIDATE_SHA256='sealed',
                                        GITHUB_ENV=str(root/'build/github-env')))
            for i in range(checks.SHARDS):
                invoke('--shard', str(i))
                dest = root / f'build/receipts/{i}'
                dest.mkdir(parents=True)
                (root/'build/receipt.json').rename(dest/'receipt.json')
            invoke('--merge', 'build/receipts')
            verified = json.loads((root/'build/validation-provenance.json').read_text())
            self.assertIs(verified['verifiedAfterTests'], True)
            self.assertEqual(verified['candidateSha256'], 'sealed')
            self.assertEqual((root/'build/host-validation-patch.diff').read_bytes(), b'')


class Recovery(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def test_range_resume_and_bad_headers(self):
        path = self.root/'0'
        def response(cmd, **kwargs):
            start = int(cmd[cmd.index('--range')+1].split('-')[0])
            Path(cmd[cmd.index('--output')+1]).write_bytes(b'cd' if start else b'ab')
            return subprocess.CompletedProcess(cmd, 0 if start else 28, f'HTTP/2 206\nContent-Range: bytes {start}-3/4\n')
        with patch('release_fetch.subprocess.run', side_effect=response):
            self.assertFalse(fetch.fetch_range('https://example.invalid', path, 0, 3, 5, 3))
            self.assertFalse(fetch.fetch_range('https://example.invalid', path, 0, 3, 4, 3))
            self.assertTrue(fetch.fetch_range('https://example.invalid', path, 0, 3, 4, 3))
        self.assertEqual(path.read_bytes(), b'abcd')

    def test_assembly_and_conflicting_cache(self):
        content = b'abcde'
        sha = hashlib.sha256(content).hexdigest()
        item = dict(size_in_bytes=5, digest='sha256:'+sha, id=1, name='fixture')
        archive = self.root/'a.zip'
        chunks = self.root/('ranges-3-'+sha)
        chunks.mkdir()
        (chunks/'0').write_bytes(b'abc')
        def get(url, path, start, *args):
            self.assertEqual(start, 3)
            path.write_bytes(b'de')
            return True
        with patch.object(fetch, 'CHUNK', 3), patch.object(fetch, 'signed_location', return_value='mock'), \
                patch.object(fetch, 'fetch_range', side_effect=get):
            fetch.download('fixture', item, archive)
        self.assertEqual(archive.read_bytes(), content)
        archive.write_bytes(b'bad!!')
        with self.assertRaisesRegex(ValueError, 'Conflicting'):
            fetch.download('fixture', item, archive)

    def test_zip_traversal_and_mutation(self):
        archive, dest = self.root/'archive.zip', self.root/'dest'
        with zipfile.ZipFile(archive, 'w') as z:
            z.writestr('../escape', b'no')
        with self.assertRaises(ValueError):
            fetch.extract(archive, dest)
        self.assertFalse(dest.exists())
        with zipfile.ZipFile(archive, 'w') as z:
            z.writestr('build/input', b'original')
        fetch.extract(archive, dest)
        (dest/'build/input').write_bytes(b'changed')
        with self.assertRaises(ValueError):
            fetch.extract(archive, dest)

    def test_remote_asset_and_draft_mismatch(self):
        items = [dict(name=str(i), size=i+1, sha256=str(i)*64) for i in range(6)]
        result = dict(version='1.2.3', commit='source', assets=items)
        proof = dict(workflow=dict(url='run'), relinking=dict(materialUrl='relink'))
        remote = dict(id=42, name='mogo E4p 1.2.3', tag_name='v1.2.3', draft=True, prerelease=False,
                      body='source run relink', assets=[dict(a, state='uploaded', digest='sha256:'+a['sha256']) for a in items])
        verify.check_assets(remote, result, proof, 42, True)
        with self.assertRaises(ValueError):
            verify.check_assets(remote, result, proof, 42, False)
        remote['assets'][0]['digest'] = None
        with self.assertRaises(ValueError):
            verify.check_assets(remote, result, proof, 42, True)

    def test_wrong_run_and_ambiguous_platform_result(self):
        item = dict(name='firmware-v1-42', expired=False, size_in_bytes=1, digest='sha256:'+'a'*64,
                    workflow_run=dict(id=42, head_sha='a', repository_id=1, head_repository_id=1))
        manifest = dict(artifacts=[dict(name='candidate-other'), item])
        run = dict(databaseId=42, headSha='a')
        self.assertEqual(fetch.select(manifest, 'v1', run, 'firmware'), item)
        item['workflow_run']['id'] = 43
        with self.assertRaises(ValueError):
            fetch.select(manifest, 'v1', run, 'firmware')
        log = 'submit\tUpload draft to platform\tdate {"status":"DRAFT","id":12,"reused":false}\n'
        self.assertEqual(fetch.draft_receipt(log)['id'], 12)
        with self.assertRaises(ValueError):
            fetch.draft_receipt(log*2)


if __name__ == '__main__':
    unittest.main()
