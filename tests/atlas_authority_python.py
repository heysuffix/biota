import hashlib
import http.client
import json
import queue
import sys
import tempfile
import threading
import unittest
from http.server import HTTPServer
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from eco_atlas_authority import CatalogAuthority, catalog_handler
from eco_authority import Conflict
from eco_wire import frame


def make(dest, data):
    dest.mkdir()
    (dest/'manifest.eco').write_bytes(data)
    return len(data)


def initial(dest):
    return make(dest, b'a')


def replay(source, journal, dest):
    return make(dest, (source/'manifest.eco').read_bytes()+journal)


class CatalogTests(unittest.TestCase):
    def test_commit_reopen_retry(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            j = frame(5, b'x')
            with CatalogAuthority(root, initial) as a:
                seq, path, doc, raw = a.manifest()
                self.assertEqual((seq, doc['digest']), (0, '0000000000000001'))
                self.assertEqual(a.file(0, 'manifest.eco')[0].read_bytes(), b'a')
                self.assertEqual(a.apply(0, j, replay), (1, False))
                self.assertEqual(a.apply(0, j, replay), (1, True))
                with self.assertRaises(Conflict):
                    a.apply(0, frame(5, b'y'), replay)
                def fail(source, journal, dest):
                    make(dest, b'incomplete')
                    raise ValueError('rejected')
                with self.assertRaises(ValueError):
                    a.apply(1, j, fail)
                self.assertEqual(a.manifest()[0], 1)
                self.assertEqual(path.joinpath('manifest.eco').read_bytes(), b'a')
                with self.assertRaises(ValueError):
                    a.file(1, '../authority.sqlite')
            with CatalogAuthority(root) as a:
                self.assertEqual(a.apply(0, j, replay), (1, True))
                self.assertEqual(a.file(1, 'manifest.eco')[0].read_bytes(), b'a'+j)
                self.assertEqual(a.apply(1, j, replay), (2, False))

    def test_loopback_sync(self):
        with tempfile.TemporaryDirectory() as tmp:
            ready = queue.Queue()
            token = b'q'*32
            def serve():
                with CatalogAuthority(tmp, initial) as a:
                    with HTTPServer(('127.0.0.1', 0), catalog_handler(a, replay, token)) as server:
                        ready.put(server)
                        server.serve_forever(poll_interval=0.01)
            thread = threading.Thread(target=serve, daemon=True)
            thread.start()
            server = ready.get(timeout=5)
            auth = {'Authorization': 'Bearer '+token.decode()}
            def call(method, url, data=None, headers=None):
                c = http.client.HTTPConnection('127.0.0.1', server.server_port, timeout=3)
                try:
                    c.request(method, url, body=data, headers=headers or {})
                    r = c.getresponse()
                    return r.status, dict(r.getheaders()), r.read()
                finally:
                    c.close()
            try:
                self.assertEqual(call('GET', '/catalog')[0], 401)
                status, _, body = call('GET', '/catalog', headers=auth)
                self.assertEqual(status, 200)
                doc = json.loads(body)
                status, headers, data = call('GET', '/catalog-file?sequence=0&path=manifest.eco', headers=auth)
                self.assertEqual((status, data), (200, b'a'))
                self.assertEqual(headers['X-Eco-SHA256'], doc['files'][0]['sha256'])
                self.assertEqual(hashlib.sha256(data).hexdigest(), doc['files'][0]['sha256'])
                headers = dict(auth, **{'X-Eco-Sequence': '0'})
                j = frame(5, b'x')
                self.assertEqual(call('POST', '/journal', j, headers)[0], 200)
                self.assertEqual(call('GET', '/catalog-file?sequence=0&path=manifest.eco', headers=auth)[0], 409)
                self.assertEqual(call('GET', '/catalog-file?sequence=1&path=../authority.sqlite', headers=auth)[0], 400)
            finally:
                server.shutdown()
                thread.join(timeout=5)


if __name__ == '__main__':
    unittest.main()
