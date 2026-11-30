#!/usr/bin/env python3
"""Local authenticated Atlas authority; immutable catalog generations and CAS."""
import argparse
import hashlib
import json
import os
import re
import sqlite3
import tempfile
import uuid
from http.server import HTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlsplit
from eco_authority import Conflict, handler, MAX_SEQUENCE, JOURNAL_LIMIT
from eco_coupled import Simulation
from eco_host import NativeError
from eco_package import safe_name, stream_hash
from eco_wire import integer, read_bounded, unique

INDEX_LIMIT = 32*1024*1024
FILE_LIMIT = 1024**3
CATALOG_LIMIT = 64*1024**3
FILE_COUNT = 100000


def sync_directory(path):
    if os.name == 'posix':
        fd = os.open(path, os.O_RDONLY | os.O_DIRECTORY)
        try:
            os.fsync(fd)
        finally:
            os.close(fd)


def index_catalog(root, sequence, digest):
    entries = []
    total = 0
    names = set()
    directories = [root]
    for p in sorted(root.rglob('*')):
        if p.is_symlink():
            raise ValueError('catalog symlink')
        if p.is_dir():
            directories.append(p)
            continue
        if not p.is_file():
            raise ValueError('invalid catalog entry')
        name = safe_name(p.relative_to(root).as_posix())
        size = p.stat().st_size
        total += size
        if name.casefold() in names or len(entries) >= FILE_COUNT or size > FILE_LIMIT or total > CATALOG_LIMIT:
            raise ValueError('catalog index limits')
        names.add(name.casefold())
        with p.open('rb') as stream:
            actual, sha = stream_hash(stream, limit=size)
            if actual != size:
                raise ValueError('catalog changed during indexing')
        # Native has closed the catalog; fsync every regular file before publication.
        with p.open('r+b') as stream:
            os.fsync(stream.fileno())
        entries.append({'path': name, 'size': size, 'sha256': sha})
    if not entries or 'manifest.eco' not in {r['path'] for r in entries}:
        raise ValueError('missing catalog manifest')
    for p in sorted(directories, key=lambda p: len(p.parts), reverse=True):
        sync_directory(p)
    result = json.dumps({'version': 1, 'sequence': sequence, 'digest': format(integer(digest, 0, 2**64-1), '016x'),
                         'files': entries}, sort_keys=True, separators=(',', ':')).encode()+b'\n'
    if len(result) > INDEX_LIMIT:
        raise ValueError('catalog index byte limit')
    return result


class CatalogAuthority:
    """One database writer; published generations are immutable and retained."""
    def __init__(self, root, initial=None):
        self.root = Path(root).resolve()
        self.root.mkdir(parents=True, exist_ok=True)
        self.catalogs = self.root/'catalogs'
        self.scratch = self.root/'scratch'
        for p in (self.catalogs, self.scratch):
            p.mkdir(exist_ok=True)
            if p.is_symlink() or not p.is_dir():
                raise ValueError('invalid authority directory')
        sync_directory(self.root)
        db = self.root/'authority.sqlite'
        if db.is_symlink():
            raise ValueError('database symlink')
        self.db = sqlite3.connect(db, isolation_level=None, timeout=5)
        try:
            self.db.execute('PRAGMA journal_mode=WAL')
            self.db.execute('PRAGMA synchronous=FULL')
            self.db.execute('CREATE TABLE IF NOT EXISTS catalog_state (id INTEGER PRIMARY KEY CHECK(id=1), seq INTEGER NOT NULL CHECK(seq>=0), generation TEXT NOT NULL, index_hash TEXT NOT NULL, last_hash BLOB)')
            self.db.execute('BEGIN IMMEDIATE')
            try:
                row = self.db.execute('SELECT seq FROM catalog_state WHERE id=1').fetchone()
                if row is None:
                    if initial is None:
                        raise ValueError('initial catalog required')
                    name, sha = self.stage(0, lambda dest: initial(dest))
                    self.db.execute('INSERT INTO catalog_state VALUES(1,0,?,?,NULL)', (name, sha))
                elif initial is not None:
                    raise Conflict('authority already initialized')
                self.db.execute('COMMIT')
            except BaseException:
                if self.db.in_transaction:
                    self.db.execute('ROLLBACK')
                raise
            sync_directory(self.root)
            self.manifest()
        except BaseException:
            self.db.close()
            raise

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.db.close()

    def generation(self, name):
        if not isinstance(name, str) or not re.fullmatch(r'g-[0-9a-f]{32}', name):
            raise ValueError('invalid generation')
        p = self.catalogs/name
        if p.is_symlink() or not p.is_dir() or (p/'world').is_symlink() or not (p/'world').is_dir():
            raise ValueError('missing generation')
        return p

    def stage(self, sequence, builder):
        name = 'g-'+uuid.uuid4().hex
        parent = self.catalogs/name
        parent.mkdir()
        world = parent/'world'
        digest = builder(world)
        if not world.is_dir() or world.is_symlink():
            raise ValueError('builder did not publish a catalog')
        index = index_catalog(world, sequence, digest)
        with (parent/'index.json').open('xb') as stream:
            stream.write(index)
            stream.flush()
            os.fsync(stream.fileno())
        sync_directory(parent)
        sync_directory(self.catalogs)
        # A failed or ambiguous commit leaves an unreferenced generation, never
        # removes a potentially published snapshot. Maintenance is offline.
        return name, hashlib.sha256(index).hexdigest()

    def manifest(self, expected=None):
        seq, name, sha = self.db.execute('SELECT seq,generation,index_hash FROM catalog_state WHERE id=1').fetchone()
        if expected is not None and seq != expected:
            raise Conflict('stale sequence')
        parent = self.generation(name)
        path = parent/'index.json'
        if path.is_symlink() or not path.is_file():
            raise ValueError('missing index')
        data = read_bounded(path, INDEX_LIMIT)
        if hashlib.sha256(data).hexdigest() != sha:
            raise ValueError('catalog index checksum')
        doc = json.loads(data, object_pairs_hook=unique)
        if doc.get('sequence') != seq or doc.get('version') != 1:
            raise ValueError('catalog index sequence')
        return seq, parent/'world', doc, data

    def file(self, sequence, name):
        name = safe_name(name)
        _, root, doc, _ = self.manifest(sequence)
        row = next((r for r in doc['files'] if r['path'] == name), None)
        if row is None:
            raise FileNotFoundError(name)
        p = root
        for part in name.split('/'):
            p = p/part
            if p.is_symlink():
                raise ValueError('catalog symlink')
        if not p.is_file() or p.stat().st_size != row['size']:
            raise ValueError('catalog file changed')
        return p, row

    def apply(self, expected, journal, replay):
        if type(expected) is not int or not 0 <= expected < MAX_SEQUENCE:
            raise ValueError('sequence limit')
        if not isinstance(journal, bytes) or not 24 <= len(journal) <= JOURNAL_LIMIT:
            raise ValueError('journal limit')
        fingerprint = hashlib.sha256(journal).digest()
        self.db.execute('BEGIN IMMEDIATE')
        try:
            seq, old, previous = self.db.execute('SELECT seq,generation,last_hash FROM catalog_state WHERE id=1').fetchone()
            if seq == expected+1 and previous == fingerprint:
                self.db.execute('COMMIT')
                return seq, True
            if seq != expected:
                raise Conflict('stale sequence')
            _, source, _, _ = self.manifest(seq)
            name, sha = self.stage(seq+1, lambda dest: replay(source, journal, dest))
            self.db.execute('UPDATE catalog_state SET seq=?,generation=?,index_hash=?,last_hash=? WHERE id=1',
                            (seq+1, name, sha, fingerprint))
            self.db.execute('COMMIT')
            return seq+1, False
        except BaseException:
            if self.db.in_transaction:
                self.db.execute('ROLLBACK')
            raise


def catalog_handler(authority, replay, token):
    class CatalogHandler(handler(authority, replay, token)):
        def do_GET(self):
            if not self.authorized():
                return
            try:
                url = urlsplit(self.path)
                if url.path == '/catalog' and not url.query:
                    seq, _, _, data = authority.manifest()
                    self.send_response(200)
                    self.send_header('Content-Type', 'application/json')
                    self.send_header('Content-Length', str(len(data)))
                    self.send_header('X-Eco-Sequence', str(seq))
                    self.send_header('Cache-Control', 'no-store')
                    self.end_headers()
                    self.wfile.write(data)
                elif url.path == '/catalog-file':
                    params = parse_qs(url.query, strict_parsing=True, max_num_fields=2)
                    if set(params) != {'sequence', 'path'} or any(len(v) != 1 for v in params.values()):
                        raise ValueError('invalid query')
                    if not re.fullmatch(r'[0-9]{1,19}', params['sequence'][0]):
                        raise ValueError('invalid sequence')
                    seq = int(params['sequence'][0])
                    path, row = authority.file(seq, params['path'][0])
                    with path.open('rb') as stream:
                        self.send_response(200)
                        self.send_header('Content-Type', 'application/octet-stream')
                        self.send_header('Content-Length', str(row['size']))
                        self.send_header('X-Eco-Sequence', str(seq))
                        self.send_header('X-Eco-SHA256', row['sha256'])
                        self.send_header('Cache-Control', 'no-store')
                        self.end_headers()
                        remaining = row['size']
                        while remaining:
                            data = stream.read(min(1024*1024, remaining))
                            if not data:
                                self.close_connection = True
                                return
                            self.wfile.write(data)
                            remaining -= len(data)
                else:
                    self.respond(404, {'error': 'not found'})
            except Conflict:
                self.respond(409, {'error': 'stale sequence'})
            except FileNotFoundError:
                self.respond(404, {'error': 'not found'})
            except (ValueError, sqlite3.Error):
                self.respond(400, {'error': 'catalog request rejected'})
            except OSError:
                self.close_connection = True
    return CatalogHandler


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('library', type=Path)
    p.add_argument('root', type=Path)
    p.add_argument('--initial', type=Path)
    p.add_argument('--port', type=int, default=8766)
    p.add_argument('--workers', type=int, default=1)
    p.add_argument('--fauna-cache', type=int, default=8)
    args = p.parse_args()
    try:
        token = os.environ.get('ECO_AUTH_TOKEN', '').encode('ascii')
        if not re.fullmatch(rb'[A-Za-z0-9_-]{32,128}', token):
            raise ValueError('set ECO_AUTH_TOKEN to 32–128 URL-safe characters')
        integer(args.port, 1, 65535)
        integer(args.workers, 1, 64)
        integer(args.fauna_cache, 1, 1024)
        def publish(source, journal, destination):
            with tempfile.TemporaryDirectory(dir=args.root/'scratch') as tmp:
                with Simulation.open_catalog(args.library, source, tmp, True, args.fauna_cache) as world:
                    if journal is not None:
                        world.replay(journal, args.workers)
                    digest = world.digest()
                    world.save_catalog(destination)
                    return digest
        initial = (lambda dest: publish(args.initial, None, dest)) if args.initial else None
        with CatalogAuthority(args.root, initial) as authority:
            with HTTPServer(('127.0.0.1', args.port), catalog_handler(authority, publish, token)) as server:
                print(f'Eco Atlas authority: http://127.0.0.1:{args.port}', flush=True)
                server.serve_forever()
    except KeyboardInterrupt:
        pass
    except (ValueError, OSError, NativeError, sqlite3.Error) as exc:
        p.exit(1, f'{exc}\n')


if __name__ == '__main__':
    main()
