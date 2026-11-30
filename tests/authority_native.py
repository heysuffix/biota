"""Exercise real native journal publication through both authority implementations."""
import sys
import tempfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from eco_authority import Authority, Conflict
from eco_atlas_authority import CatalogAuthority
from eco_coupled import Simulation
from eco_host import NativeError
from eco_scenario import compile_scenario
from eco_wire import frame, journal


def command(world, kind, bad=False):
    day = world.clock()['day']
    records = [{'day': day, 'operation': 2, 'commands': []}]
    if bad:
        records.append({'day': day+1, 'operation': 1, 'commands': [
            {'kind': 0, 'x': 999, 'y': 999, 'species': 0, 'carbon': 1, 'nitrogen': 0}]})
    return journal({'initial_digest': world.digest(), 'initial_day': day, 'records': records}, kind)


def main(library):
    terrain = frame(1, compile_scenario({'version': 1, 'species': [],
        'cells': [{'x': x, 'y': 0, 'terrain': {'surface': 1000}} for x in range(-1, 3)]}))
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        with Simulation.from_land(library, terrain, 32) as world:
            initial = world.save()
            good, bad = command(world, 4), command(world, 4, True)
            world.replay(good, 2)
            expected = world.save()
        def replay(checkpoint, data):
            with Simulation.load(library, checkpoint) as sim:
                sim.replay(data, 1)
                return sim.save()
        with Authority(root/'resident.sqlite', initial) as authority:
            try:
                authority.apply(0, bad, replay)
            except NativeError:
                pass
            else:
                raise AssertionError('invalid native journal accepted')
            assert authority.snapshot() == (0, initial)
            assert authority.apply(0, good, replay) == (1, False)
            assert authority.snapshot() == (1, expected)
            assert authority.apply(0, good, replay) == (1, True)
        with Authority(root/'resident.sqlite') as authority:
            assert authority.snapshot() == (1, expected)
        scratch = root/'scratch'; scratch.mkdir()
        with Simulation.from_land(library, terrain, 32, scratch=scratch) as world:
            good, bad = command(world, 5), command(world, 5, True)
            def initial_catalog(dest):
                world.save_catalog(dest)
                return world.digest()
            def replay_catalog(source, data, dest):
                with Simulation.open_catalog(library, source, scratch, True, 2) as sim:
                    sim.replay(data, 1)
                    sim.save_catalog(dest)
                    return sim.digest()
            with CatalogAuthority(root/'atlas', initial_catalog) as authority:
                before = authority.manifest()[2]
                try:
                    authority.apply(0, bad, replay_catalog)
                except NativeError:
                    pass
                else:
                    raise AssertionError('invalid native Atlas journal accepted')
                assert authority.manifest()[2] == before
                assert authority.apply(0, good, replay_catalog) == (1, False)
                assert authority.apply(0, good, replay_catalog) == (1, True)
                seq, path, doc, _ = authority.manifest()
                world.replay(good, 4)
                assert seq == 1 and doc['digest'] == format(world.digest(), '016x')
                with Simulation.open_catalog(library, path, scratch, True, 2) as restored:
                    assert restored.digest() == world.digest()
            with CatalogAuthority(root/'atlas') as authority:
                assert authority.manifest()[0] == 1
    print('Native resident and Atlas authority transactions passed')


if __name__ == '__main__':
    main(sys.argv[1])
