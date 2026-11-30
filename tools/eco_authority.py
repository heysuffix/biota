#!/usr/bin/env python3
"""Single-node, loopback-only landscape authority with transactional checkpoints."""
import argparse
import hashlib
import hmac
import json
import os
import re
import sqlite3
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
from eco_host import Landscape, NativeError
from eco_coupled import Simulation
from eco_wire import HEADER, MAX_PAYLOAD, MAX_JOURNAL, read_bounded

MAX_SEQUENCE = (1 << 63) - 1
FRAME_LIMIT = MAX_PAYLOAD + HEADER.size
JOURNAL_LIMIT = MAX_JOURNAL + HEADER.size


class Conflict(ValueError):
    pass


class Authority:
    def __init__(self, path, initial=None):
        self.db = sqlite3.connect(path, isolation_level=None, timeout=5)
        try:
            self.db.execute('PRAGMA journal_mode=WAL')
            self.db.execute('PRAGMA synchronous=FULL')
            self.db.execute('CREATE TABLE IF NOT EXISTS state (id INTEGER PRIMARY KEY CHECK(id=1), seq INTEGER NOT NULL CHECK(seq>=0), checkpoint BLOB NOT NULL, last_hash BLOB)')
            self.db.execute('BEGIN IMMEDIATE')
            try:
                row = self.db.execute('SELECT seq FROM state WHERE id=1').fetchone()
                if row is None:
                    if initial is None:
                        raise ValueError('initial checkpoint required for new database')
                    self.validate_size(initial, FRAME_LIMIT)
                    self.db.execute('INSERT INTO state VALUES(1,0,?,NULL)', (initial,))
                elif initial is not None:
                    raise Conflict('database already initialized')
                self.db.execute('COMMIT')
            except BaseException:
                self.db.execute('ROLLBACK')
                raise
        except BaseException:
            self.db.close()
            raise

    @staticmethod
    def validate_size(data, limit):
        if not isinstance(data, bytes) or not HEADER.size <= len(data) <= limit:
            raise ValueError('frame size limit')

    def close(self):
        self.db.close()

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()

    def snapshot(self):
        seq, data = self.db.execute('SELECT seq,CASE WHEN length(checkpoint) BETWEEN ? AND ? THEN checkpoint END FROM state WHERE id=1', (HEADER.size, FRAME_LIMIT)).fetchone()
        self.validate_size(data, FRAME_LIMIT)
        return seq, data

    def apply(self, expected, journal, replay):
        if type(expected) is not int or not 0 <= expected < MAX_SEQUENCE:
            raise ValueError('sequence limit')
        self.validate_size(journal, JOURNAL_LIMIT)
        fingerprint = hashlib.sha256(journal).digest()
        self.db.execute('BEGIN IMMEDIATE')
        try:
            seq, size, previous = self.db.execute('SELECT seq,length(checkpoint),last_hash FROM state WHERE id=1').fetchone()
            if seq == expected + 1 and previous == fingerprint:
                self.db.execute('COMMIT')
                return seq, True
            if seq != expected:
                raise Conflict('stale sequence')
            if not HEADER.size <= size <= FRAME_LIMIT:
                raise ValueError('stored checkpoint limit')
            checkpoint = self.db.execute('SELECT checkpoint FROM state WHERE id=1').fetchone()[0]
            candidate = replay(checkpoint, journal)
            self.validate_size(candidate, FRAME_LIMIT)
            self.db.execute('UPDATE state SET seq=?,checkpoint=?,last_hash=? WHERE id=1', (seq+1, candidate, fingerprint))
            self.db.execute('COMMIT')
            return seq+1, False
        except BaseException:
            if self.db.in_transaction:
                self.db.execute('ROLLBACK')
            raise


def handler(authority, replay, token):
    class Handler(BaseHTTPRequestHandler):
        protocol_version = 'HTTP/1.0'

        def setup(self):
            self.request.settimeout(10)
            super().setup()

        def log_message(self, *_):
            pass

        def authorized(self):
            values = self.headers.get_all('Authorization', [])
            if len(values) != 1 or not hmac.compare_digest(values[0].encode('utf-8'), b'Bearer '+token):
                self.respond(401, {'error': 'unauthorized'})
                return False
            return True

        def respond(self, status, value):
            body = json.dumps(value, separators=(',', ':')).encode()
            self.send_response(status)
            self.send_header('Content-Type', 'application/json')
            self.send_header('Content-Length', str(len(body)))
            self.send_header('Cache-Control', 'no-store')
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            if not self.authorized():
                return
            if self.path != '/checkpoint':
                self.respond(404, {'error': 'not found'})
                return
            try:
                seq, body = authority.snapshot()
            except (ValueError, sqlite3.Error):
                self.respond(503, {'error': 'storage unavailable'})
                return
            self.send_response(200)
            self.send_header('Content-Type', 'application/octet-stream')
            self.send_header('Content-Length', str(len(body)))
            self.send_header('X-Eco-Sequence', str(seq))
            self.send_header('Cache-Control', 'no-store')
            self.end_headers()
            self.wfile.write(body)

        def do_POST(self):
            if not self.authorized():
                return
            if self.path != '/journal':
                self.respond(404, {'error': 'not found'})
                return
            try:
                size = self.headers.get_all('Content-Length', [])
                seq = self.headers.get_all('X-Eco-Sequence', [])
                if self.headers.get_all('Transfer-Encoding', []) or len(size) != 1 or len(seq) != 1:
                    raise ValueError('invalid headers')
                if not re.fullmatch(r'[0-9]{1,10}', size[0]) or not re.fullmatch(r'[0-9]{1,19}', seq[0]):
                    raise ValueError('invalid headers')
                size, seq = int(size[0]), int(seq[0])
                if not HEADER.size <= size <= JOURNAL_LIMIT:
                    raise ValueError('journal size limit')
                data = self.rfile.read(size)
                if len(data) != size:
                    raise ValueError('truncated request')
                new, duplicate = authority.apply(seq, data, replay)
            except Conflict:
                self.respond(409, {'error': 'stale sequence'})
            except (ValueError, NativeError):
                self.respond(400, {'error': 'journal rejected'})
            except (sqlite3.Error, OSError):
                self.respond(503, {'error': 'request incomplete; query checkpoint before retry'})
            else:
                self.respond(200, {'sequence': new, 'duplicate': duplicate})

    return Handler


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('library', type=Path)
    p.add_argument('database', type=Path)
    p.add_argument('--initial', type=Path)
    p.add_argument('--kind', choices=['landscape', 'ecosystem'], default='landscape')
    p.add_argument('--port', type=int, default=8765)
    p.add_argument('--workers', type=int, default=1)
    args = p.parse_args()
    try:
        token = os.environ.get('ECO_AUTH_TOKEN', '').encode('ascii')
        if not re.fullmatch(rb'[A-Za-z0-9_-]{32,128}', token):
            raise ValueError('set ECO_AUTH_TOKEN to 32–128 URL-safe characters')
        if not 1 <= args.port <= 65535:
            raise ValueError('port limit')
        Landscape.workers(args.workers)
        initial = None
        def open_world(checkpoint):
            return Landscape(args.library, checkpoint) if args.kind == 'landscape' else Simulation.load(args.library, checkpoint)
        def snapshot_world(land):
            return land.snapshot() if args.kind == 'landscape' else land.save()
        if args.initial:
            if args.initial.resolve() == args.database.resolve():
                raise ValueError('database must be separate from checkpoint')
            with open_world(read_bounded(args.initial, FRAME_LIMIT)) as land:
                initial = snapshot_world(land)
        def replay(checkpoint, journal):
            with open_world(checkpoint) as land:
                land.replay(journal, args.workers)
                return snapshot_world(land)
        with Authority(args.database, initial) as authority:
            with open_world(authority.snapshot()[1]):
                pass
            with HTTPServer(('127.0.0.1', args.port), handler(authority, replay, token)) as server:
                print(f'Eco authority: http://127.0.0.1:{args.port}', flush=True)
                server.serve_forever()
    except KeyboardInterrupt:
        pass
    except (ValueError, OSError, NativeError, sqlite3.Error) as exc:
        p.exit(1, f'{exc}\n')


if __name__ == '__main__':
    main()
