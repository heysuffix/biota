import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from eco_host import Landscape, Subscription, NativeError
from eco_scenario import compile_scenario
from eco_wire import frame, journal, digest


def main(library):
    doc = {'version': 1, 'species': [{'id': 1, 'acclimation_limit': 10}],
           'cells': [{'x': x, 'y': 0, 'terrain': {'surface': 1000},
                      'cohorts': [{'species': 1, 'carbon': 100, 'nitrogen': 10}]} for x in range(-4, 4)]}
    raw = compile_scenario(doc)
    initial = frame(1, raw)
    with Landscape(library, initial) as a, Landscape(library, initial) as b:
        assert a.clock() == {k: a.info()[k] for k in ('revision', 'day', 'cell_count')}
        assert a.snapshot() == initial
        sub = Subscription((-2, 0, 2, 0), ['surface', 'fire'], capacity=16)
        sub.sample(a.info()['revision'], a.pages(2))
        assert len(sub.drain()['events']) == 5
        rec = {'initial_digest': digest(raw), 'initial_day': 0,
               'records': [{'day': 0, 'operation': 2, 'commands': []}]}
        a.replay(journal(rec), 4)
        b.step(1)
        assert a.snapshot() == b.snapshot()
        sub.sample(a.info()['revision'], a.pages(3))
        assert sub.drain()['lost'] == 0
        try:
            a.replay(journal(rec))
        except NativeError:
            pass
        else:
            raise AssertionError('accepted stale journal')
        assert a.snapshot() == b.snapshot()
    print('native scenario, replay and subscription parity passed')


if __name__ == '__main__':
    main(sys.argv[1])
