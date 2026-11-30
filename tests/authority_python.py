import sys
import http.client
import queue
import threading
from http.server import HTTPServer
import tempfile
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from eco_authority import Authority, Conflict, handler
from eco_wire import frame, unframe


class AuthorityTests(unittest.TestCase):
    def test_commit_restart_retry_and_rollback(self):
        with tempfile.TemporaryDirectory() as temp:
            db = Path(temp) / 'state.db'
            initial = frame(1, b'a')
            journal = frame(3, b'b')
            def replay(checkpoint, command):
                return frame(1, unframe(checkpoint, 1)+unframe(command, 3))
            def failure(*args):
                raise ValueError('replay rejected')
            with Authority(db, initial) as authority:
                self.assertEqual(authority.snapshot(), (0, initial))
                self.assertEqual(authority.apply(0, journal, replay), (1, False))
                self.assertEqual(authority.apply(0, journal, failure), (1, True))
                with self.assertRaises(Conflict):
                    authority.apply(0, frame(3, b'c'), replay)
                with self.assertRaises(ValueError):
                    authority.apply(1, journal, failure)
                self.assertEqual(authority.snapshot(), (1, frame(1, b'ab')))
            with Authority(db) as authority:
                self.assertEqual(authority.apply(0, journal, failure), (1, True))
                self.assertEqual(authority.apply(1, journal, replay), (2, False))
                with self.assertRaises(Conflict):
                    authority.apply(0, journal, replay)
                self.assertEqual(authority.snapshot(), (2, frame(1, b'abb')))
            with self.assertRaises(Conflict):
                Authority(db, initial)

    def test_http_protocol(self):
        token = b'x' * 32
        ready = queue.Queue()
        initial, command = frame(1, b'a'), frame(3, b'b')
        def replay(checkpoint, journal):
            return frame(1, unframe(checkpoint, 1)+unframe(journal, 3))
        def serve():
            with Authority(':memory:', initial) as authority:
                with HTTPServer(('127.0.0.1', 0), handler(authority, replay, token)) as server:
                    ready.put(server)
                    server.serve_forever(poll_interval=0.01)
        thread = threading.Thread(target=serve, daemon=True)
        thread.start()
        server = ready.get(timeout=5)
        def request(method, path, body=None, headers=None):
            conn = http.client.HTTPConnection('127.0.0.1', server.server_port, timeout=3)
            try:
                conn.request(method, path, body=body, headers=headers or {})
                res = conn.getresponse()
                return res.status, res.getheader('X-Eco-Sequence'), res.read()
            finally:
                conn.close()
        auth = {'Authorization': 'Bearer '+token.decode()}
        try:
            self.assertEqual(request('GET', '/checkpoint')[0], 401)
            self.assertEqual(request('GET', '/checkpoint', headers=auth), (200, '0', initial))
            headers = dict(auth, **{'X-Eco-Sequence': '0'})
            self.assertEqual(request('POST', '/journal', command, headers)[0], 200)
            self.assertIn(b'"duplicate":true', request('POST', '/journal', command, headers)[2])
            self.assertEqual(request('POST', '/journal', frame(3, b'c'), headers)[0], 409)
            self.assertEqual(request('POST', '/journal', b'short', headers)[0], 400)
            self.assertEqual(request('GET', '/checkpoint', headers=auth), (200, '1', frame(1, b'ab')))
        finally:
            server.shutdown()
            thread.join(timeout=5)

    def test_invalid_sequence(self):
        with Authority(':memory:', frame(1, b'a')) as authority:
            for bad in (-1, True, 1 << 63):
                with self.assertRaises(ValueError):
                    authority.apply(bad, frame(3, b'b'), lambda *_: b'')
            self.assertEqual(authority.snapshot()[0], 0)


if __name__ == '__main__':
    unittest.main()
