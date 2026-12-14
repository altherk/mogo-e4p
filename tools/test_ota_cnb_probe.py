#!/usr/bin/env python3
"""离线检查 CNB 样本与下载契约。/ Check CNB fixture and transfer rules offline."""
import contextlib
from email.message import Message
import hashlib
import io
import json
import unittest
from unittest.mock import patch

import ota_cnb_probe as probe


class Response(io.BytesIO):
    def __init__(self, status, body=b'', headers=()):
        super().__init__(body)
        self.status = status
        self.headers = Message()
        for key, value in headers:
            self.headers[key] = value
        self.chunked = self.headers.get('Transfer-Encoding') == 'chunked'

    def getheader(self, name, default=None):
        return self.headers.get(name, default)


class ProbeTest(unittest.TestCase):
    def test_non_firmware(self):
        meta, blob = probe.fixture()
        self.assertTrue(blob.startswith(b'mogo NETWORK TEST ONLY'))
        self.assertEqual(len(blob), 5242880)
        self.assertEqual(hashlib.sha256(blob).hexdigest(), meta['sha256'])
        self.assertNotIn('version', meta)

    def test_redirect(self):
        good = 'https://asset.cnb.cool/assets/t/example'
        for target in (good + '/..', good + '?key=1', good.replace('https:', 'http:'),
                       good.replace('cool/', 'cool.evil/'), good.replace('cool/', 'cool@other/')):
            with self.assertRaises(ValueError):
                probe.redirect(Response(302, headers=[('Location', target)]))
        with self.assertRaises(ValueError):
            probe.redirect(Response(302, headers=[('Location', good)] * 2))

    @patch('ota_cnb_probe.http.client.HTTPSConnection')
    def test_resume(self, client):
        first = Response(302, headers=[('Location', 'https://asset.cnb.cool/assets/t/demo')])
        tail = Response(206, b'abc', [('Content-Length', '3'), ('Content-Range', 'bytes 5242877-5242879/5242880')])
        client.return_value.getresponse.side_effect = [first, tail]
        self.assertEqual(probe.fetch('/asset', offset=5242877), (b'abc', 1, False))
        self.assertEqual([call.args[0] for call in client.call_args_list], ['cnb.cool', 'asset.cnb.cool'])
        for request in client.return_value.request.call_args_list:
            headers = request.kwargs['headers']
            self.assertEqual(headers['Range'], 'bytes=5242877-')
            self.assertNotIn('Authorization', headers)

    @patch('ota_cnb_probe.http.client.HTTPSConnection')
    def test_bad_resumes(self, client):
        for res in (Response(200), Response(206, headers=[('Content-Range', 'bytes 1-3/4')]),
                    Response(302, headers=[('Location', 'https://unknown.host/asset')])):
            client.return_value.getresponse.return_value = res
            with self.assertRaises(ValueError):
                probe.fetch('/asset', offset=2)

    def test_framing(self):
        chunked = ('Transfer-Encoding', 'chunked')
        self.assertEqual(probe.read_body(Response(200, b'ok', [chunked]), 2), b'ok')
        for headers in ([], [('Content-Length', '3')], [('Content-Length', '1')],
                        [chunked, ('Content-Length', '2')], [chunked, ('Content-Encoding', 'gzip')]):
            with self.assertRaises(ValueError):
                probe.read_body(Response(200, b'ok', headers), 2)

    @patch('ota_cnb_probe.fetch')
    def test_no_counter_is_not_zero(self, fetch):
        for fields, expected in (({}, 'unavailable'), ({'download_count': 0}, '0'), ({'download_count': 3}, '3')):
            asset = dict(name=probe.NAME, size=probe.SIZE, **fields)
            fetch.return_value = (json.dumps(dict(tag_name=probe.TAG, assets=[asset])), 0, False)
            with contextlib.redirect_stdout(io.StringIO()) as output:
                probe.count('org/repo')
            self.assertEqual(output.getvalue().strip(), f'download_count: {expected}')


if __name__ == '__main__':
    unittest.main()
