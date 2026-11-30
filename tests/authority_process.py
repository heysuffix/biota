"""Check loopback Atlas sync and SQLite publication across hard process exits."""
import http.client
from http.server import HTTPServer
import json
import os
import secrets
import subprocess
import sys
import tempfile
from threading import Thread
from pathlib import Path
from urllib.parse import urlencode

from authority_native import command
from eco_atlas_authority import CatalogAuthority, catalog_handler
from eco_authority import Authority
from eco_coupled import Simulation
from eco_scenario import compile_scenario
from eco_wire import frame

TOOLS = Path(__file__).resolve().parents[1] / 'tools'
CRASH_EXIT = 91


def replay_resident(library, checkpoint, journal):
    with Simulation.load(library, checkpoint) as sim:
        sim.replay(journal, 1)
        return sim.save()


def replay_atlas(library, scratch, source, journal, destination):
    with Simulation.open_catalog(library, source, scratch, True, 2) as sim:
        sim.replay(journal, 1)
        sim.save_catalog(destination)
        return sim.digest()


class CrashAtCommit:
    def __init__(self, connection, boundary):
        self.connection = connection
        self.boundary = boundary

    def execute(self, sql, *args):
        if sql == 'COMMIT' and self.boundary == 'before-commit':
            os._exit(CRASH_EXIT)
        result = self.connection.execute(sql, *args)
        if sql == 'COMMIT':
            os._exit(CRASH_EXIT)
        return result


def crash(library, root, kind, boundary):
    if kind == 'resident':
        with Authority(root/'resident.sqlite') as authority:
            authority.db = CrashAtCommit(authority.db, boundary)
            authority.apply(0, (root/'resident.journal').read_bytes(),
                            lambda checkpoint, journal: replay_resident(library, checkpoint, journal))
    else:
        with CatalogAuthority(root/'atlas') as authority:
            authority.db = CrashAtCommit(authority.db, boundary)
            authority.apply(0, (root/'atlas.journal').read_bytes(), lambda source, journal, destination:
                            replay_atlas(library, root/'scratch', source, journal, destination))
    raise AssertionError('publication boundary was not reached')


def crash_checks(library, root, terrain, boundary):
    scratch = root/'scratch'
    scratch.mkdir(parents=True)
    with Simulation.from_land(library, terrain, 32) as world:
        initial = world.save()
        resident = command(world, 4)
        world.replay(resident, 4)
        expected = world.save()
    with Authority(root/'resident.sqlite', initial):
        pass
    (root/'resident.journal').write_bytes(resident)
    with Simulation.from_land(library, terrain, 32, scratch=scratch) as world:
        initial_digest = world.digest()
        journal = command(world, 5)

        def initialize(destination):
            world.save_catalog(destination)
            return world.digest()

        with CatalogAuthority(root/'atlas', initialize):
            pass
        world.replay(journal, 4)
        expected_digest = world.digest()
    (root/'atlas.journal').write_bytes(journal)
    for kind in ('resident', 'atlas'):
        child = subprocess.run([sys.executable, __file__, library, root, kind, boundary], timeout=30)
        assert child.returncode == CRASH_EXIT, (kind, boundary, child.returncode)
    committed = boundary == 'after-commit'
    with Authority(root/'resident.sqlite') as authority:
        assert authority.db.execute('PRAGMA integrity_check').fetchone() == ('ok',)
        assert authority.snapshot() == ((1, expected) if committed else (0, initial))
        assert authority.apply(0, resident, lambda checkpoint, data:
                               replay_resident(library, checkpoint, data)) == (1, committed)
        assert authority.snapshot() == (1, expected)
    with CatalogAuthority(root/'atlas') as authority:
        assert authority.db.execute('PRAGMA integrity_check').fetchone() == ('ok',)
        seq, path, doc, _ = authority.manifest()
        digest = expected_digest if committed else initial_digest
        assert (seq, doc['digest']) == (int(committed), f'{digest:016x}')
        with Simulation.open_catalog(library, path, scratch, True, 2) as restored:
            assert restored.digest() == digest
        assert authority.apply(0, journal, lambda source, data, destination:
                               replay_atlas(library, scratch, source, data, destination)) == (1, committed)
        seq, path, doc, _ = authority.manifest()
        assert (seq, doc['digest']) == (1, f'{expected_digest:016x}')
        with Simulation.open_catalog(library, path, scratch, True, 2) as restored:
            assert restored.digest() == expected_digest
    print(f'Resident and Atlas restart/retry passed {boundary}')


def main(library):
    terrain = frame(1, compile_scenario({'version': 1, 'species': [],
        'cells': [{'x': x, 'y': 0, 'terrain': {'surface': 1000}} for x in range(-1, 3)]}))
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        for boundary in ('before-commit', 'after-commit'):
            crash_checks(library, root/boundary, terrain, boundary)
        sync_checks(library, root/'after-commit')


def sync_checks(library, root):
    token = secrets.token_urlsafe(32)
    with CatalogAuthority(root/'atlas') as authority:
        seq, _, doc, _ = authority.manifest()
    # Open the real authority on its HTTP thread so SQLite retains single-thread ownership.
    def handler(request, address, server):
        with CatalogAuthority(root/'atlas') as authority:
            def replay(source, data, destination):
                return replay_atlas(library, root/'scratch', source, data, destination)
            catalog_handler(authority, replay, token.encode())(request, address, server)

    with HTTPServer(('127.0.0.1', 0), handler) as server:
        worker = Thread(target=server.serve_forever)
        worker.start()
        port = server.server_address[1]
        try:
            destination = root/'download'
            result = subprocess.run([sys.executable, TOOLS/'eco_atlas_sync.py', library, destination,
                                     '--port', str(port)], env=dict(os.environ, ECO_AUTH_TOKEN=token),
                                    check=True, capture_output=True, text=True, timeout=30)
            assert json.loads(result.stdout) == {'sequence': seq, 'digest': doc['digest']}
            with Simulation.open_catalog(library, destination, root/'scratch', True, 2) as restored:
                assert f'{restored.digest():016x}' == doc['digest']
            connection = http.client.HTTPConnection('127.0.0.1', port, timeout=10)
            try:
                query = urlencode({'sequence': seq-1, 'path': 'manifest.eco'})
                connection.request('GET', '/catalog-file?'+query, headers={'Authorization': 'Bearer '+token})
                response = connection.getresponse()
                assert response.status == 409, response.status
                response.read()
            finally:
                connection.close()
        finally:
            server.shutdown()
            worker.join()
    print('Atlas sync CLI reopened native digest and authority rejected stale sequence')


if __name__ == '__main__':
    if len(sys.argv) > 2:
        crash(sys.argv[1], Path(sys.argv[2]), sys.argv[3], sys.argv[4])
    else:
        main(sys.argv[1])
