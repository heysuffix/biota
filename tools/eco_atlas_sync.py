#!/usr/bin/env python3
"""Download a sequence-pinned catalog from the local Atlas authority."""
import argparse
import hashlib
import http.client
import json
import os
import re
import shutil
import tempfile
from pathlib import Path
from urllib.parse import urlencode
from eco_atlas_authority import INDEX_LIMIT, FILE_LIMIT, CATALOG_LIMIT, FILE_COUNT, sync_directory
from eco_authority import MAX_SEQUENCE, Conflict
from eco_package import safe_name
from eco_coupled import Simulation
from eco_host import NativeError
from eco_wire import integer, unique


def manifest(data):
    if len(data) > INDEX_LIMIT:
        raise ValueError('index byte limit')
    doc = json.loads(data, object_pairs_hook=unique)
    if not isinstance(doc, dict) or set(doc) != {'version', 'sequence', 'digest', 'files'} or type(doc['version']) is not int or doc['version'] != 1:
        raise ValueError('invalid index header')
    integer(doc['sequence'], 0, MAX_SEQUENCE)
    if not isinstance(doc['digest'], str) or not re.fullmatch(r'[0-9a-f]{16}', doc['digest']):
        raise ValueError('invalid catalog digest')
    rows = doc['files']
    if not isinstance(rows, list) or not 1 <= len(rows) <= FILE_COUNT:
        raise ValueError('file count')
    names = set()
    directories = set()
    total = 0
    for row in rows:
        if not isinstance(row, dict) or set(row) != {'path', 'size', 'sha256'}:
            raise ValueError('invalid index row')
        name = safe_name(row['path']).casefold()
        if name in names or name in directories:
            raise ValueError('duplicate or conflicting path')
        parts = name.split('/')
        parents = {'/'.join(parts[:i]) for i in range(1, len(parts))}
        if names & parents:
            raise ValueError('file used as directory')
        names.add(name)
        directories.update(parents)
        total += integer(row['size'], 0, FILE_LIMIT)
        if total > CATALOG_LIMIT or not isinstance(row['sha256'], str) or not re.fullmatch(r'[0-9a-f]{64}', row['sha256']):
            raise ValueError('catalog limits')
    if not any(row['path'] == 'manifest.eco' for row in rows):
        raise ValueError('missing native manifest')
    return doc


def content_length(response, maximum):
    values = response.headers.get_all('Content-Length', [])
    if len(values) != 1 or not re.fullmatch(r'[0-9]{1,20}', values[0]):
        raise ValueError('invalid response length')
    return integer(int(values[0]), 0, maximum)


def download(port, token, destination, library, timeout=30):
    destination = Path(destination).absolute()
    if destination.exists() or destination.is_symlink() or not destination.parent.is_dir():
        raise ValueError('destination must not exist and parent must be a directory')
    integer(port, 1, 65535)
    if not isinstance(token, str) or not re.fullmatch(r'[A-Za-z0-9_-]{32,128}', token):
        raise ValueError('invalid token')
    def request(path, consume):
        connection = http.client.HTTPConnection('127.0.0.1', port, timeout=timeout)
        try:
            connection.request('GET', path, headers={'Authorization': 'Bearer '+token})
            response = connection.getresponse()
            if response.status == 409:
                raise Conflict('catalog changed; restart synchronization')
            if response.status != 200:
                raise ValueError('authority response '+str(response.status))
            return consume(response)
        finally:
            connection.close()

    def read_index(response):
        size = content_length(response, INDEX_LIMIT)
        data = response.read(size)
        if len(data) != size:
            raise ValueError('truncated index')
        doc = manifest(data)
        if response.getheader('X-Eco-Sequence') != str(doc['sequence']):
            raise ValueError('sequence mismatch')
        return doc

    doc = request('/catalog', read_index)
    with tempfile.TemporaryDirectory(prefix='.eco-sync-', dir=destination.parent) as tmp:
        staging = Path(tmp)/'catalog'
        staging.mkdir()
        for row in doc['files']:
            target = staging/row['path']
            target.parent.mkdir(parents=True, exist_ok=True)
            def receive(response):
                if content_length(response, FILE_LIMIT) != row['size'] or response.getheader('X-Eco-Sequence') != str(doc['sequence']) or response.getheader('X-Eco-SHA256') != row['sha256']:
                    raise ValueError('file metadata mismatch')
                remaining = row['size']
                digest = hashlib.sha256()
                with target.open('xb') as stream:
                    while remaining:
                        data = response.read(min(1024*1024, remaining))
                        if not data:
                            raise ValueError('truncated catalog file')
                        remaining -= len(data)
                        stream.write(data)
                        digest.update(data)
                    stream.flush()
                    os.fsync(stream.fileno())
                if digest.hexdigest() != row['sha256']:
                    raise ValueError('catalog file digest mismatch')
            request('/catalog-file?'+urlencode({'sequence': doc['sequence'], 'path': row['path']}), receive)
        scratch = Path(tmp)/'scratch'; scratch.mkdir()
        with Simulation.open_catalog(library, staging, scratch, True, 8) as sim:
            if format(sim.digest(), '016x') != doc['digest']:
                raise ValueError('native catalog digest mismatch')
        for folder in sorted([staging]+[p for p in staging.rglob('*') if p.is_dir()], key=lambda p: len(p.parts), reverse=True):
            sync_directory(folder)
        # Exclusive destination allocation avoids replacing a pre-existing empty folder.
        # The caller must not share this destination with another writer.
        destination.mkdir()
        try:
            # Publish native manifest last; incomplete destinations cannot be opened as catalogs.
            for p in sorted(staging.iterdir(), key=lambda p: p.name == 'manifest.eco'):
                p.rename(destination/p.name)
            sync_directory(destination)
            sync_directory(destination.parent)
        except BaseException:
            shutil.rmtree(destination)
            raise
    return doc


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('library', type=Path)
    parser.add_argument('destination', type=Path)
    parser.add_argument('--port', type=int, default=8766)
    args = parser.parse_args()
    try:
        result = download(args.port, os.environ.get('ECO_AUTH_TOKEN', ''), args.destination, args.library)
        print(json.dumps({'sequence': result['sequence'], 'digest': result['digest']}, sort_keys=True))
    except (ValueError, OSError, NativeError, http.client.HTTPException) as exc:
        parser.exit(1, f'{exc}\n')


if __name__ == '__main__':
    main()
