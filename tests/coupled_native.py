import sys
import tempfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from eco_coupled import Simulation, NativeError
from eco_scenario import compile_scenario
from eco_wire import frame, journal
from eco_host import Subscription


def main(library):
    checkpoint = frame(1, compile_scenario({'version': 1, 'species': [{'id': 1}],
        'config': {'ignition': 0}, 'cells': [{'x': x, 'y': 0, 'terrain': {'surface': 1500, 'mineral_n': 300},
        'cohorts': [{'species': 1, 'carbon': 200, 'nitrogen': 20}]} for x in range(-2, 3)]}))
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        with Simulation.from_land(library, checkpoint, 32) as a, Simulation.from_land(library, checkpoint, 32, scratch=root) as b:
            for sim in (a, b):
                sim.register_species({'id': 1, 'breeding': 0})
                sim.register_strain({'id': 1})
                ident = sim.spawn({'species': 1, 'carbon': 100, 'nitrogen': 10, 'energy': 400})
                sim.infect(ident, 1)
                assert sim.infection(ident, 1)['remaining'] > 0
                sim.add_water(1, {'water': 200, 'oxygen': 100})
                sim.water_port((0, 0), 1, 100)
                assert sim.clock() == {k: sim.info()[k] for k in ('revision', 'day', 'cells', 'individuals')}
                assert len(sim.animals()) == 1
                assert sim.cells([(-1, 0), (100, 0)])[1] is None
            sub = Subscription((-2, 0, 2, 0), ['surface', 'fire'], capacity=16)
            b.sample_region(sub)
            assert len(sub.drain()['events']) == 5
            base = b.digest()
            b.focus([], 0)
            b.page_water(True)
            b.page_fauna(True, 2)
            assert b.digest() == base
            for sim, kind in ((a, 4), (b, 5)):
                j = journal({'initial_digest': sim.digest(), 'initial_day': 0,
                             'records': [{'day': 0, 'operation': 2, 'commands': []}]}, kind)
                sim.replay(j, 2)
                try:
                    sim.replay(j)
                except NativeError:
                    pass
                else:
                    raise AssertionError('stale journal accepted')
            for key in ('water', 'carbon', 'nitrogen', 'day', 'individuals'):
                assert a.info()[key] == b.info()[key], key
            b.sample_region(sub)
            assert sub.drain()['lost'] == 0
            assert a.flux() == b.flux()
            assert a.water(1) == b.water(1)
            assert a.cells([(-1, 0), (0, 0)]) == b.cells([(-1, 0), (0, 0)])
            with Simulation.load(library, a.save()) as restored:
                assert restored.digest() == a.digest()
            saved = root/'catalog'
            b.save_catalog(saved)
            scratch = root/'reopened'
            scratch.mkdir()
            with Simulation.open_catalog(library, saved, scratch, True, 2) as restored:
                assert restored.digest() == b.digest()
    print('coupled Python consumer passed')


if __name__ == '__main__':
    main(sys.argv[1])
