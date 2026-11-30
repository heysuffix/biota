import copy
import sys
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from eco_scenario import compile_scenario
from eco_wire import frame, unframe


class ScenarioTests(unittest.TestCase):
    def setUp(self):
        self.doc = {'version': 1, 'species': [{'id': 2}, {'id': 1}],
                    'biomes': {'wet': {'surface': 120, 'mineral_n': 50}},
                    'cells': [{'x': -2, 'y': 1, 'cohorts': [{'species': 2, 'carbon': 50}, {'species': 1, 'carbon': 20}]}],
                    'grid': {'origin': [-2, -2], 'stride': 1, 'rows': [[{'biome': 'wet', 'elevation': 15}, None], [None, {'biome': 'wet', 'elevation': 16}]]}}

    def test_order_and_frame(self):
        a = compile_scenario(self.doc)
        b = copy.deepcopy(self.doc)
        b['species'].reverse()
        b['cells'][0]['cohorts'].reverse()
        self.assertEqual(a, compile_scenario(b))
        self.assertEqual(a, unframe(frame(1, a), 1))
        self.assertIn(b'\n-2 -2 15 0 1000 300 10000 20000 120 0 0 50 0 0 0 0 0\n', a)
        self.assertTrue(a.endswith(b'1 20 0 0 0\n2 50 0 0 0\nEND\n'))

    def test_extended(self):
        self.doc['species'][0]['acclimation_limit'] = 10
        a = compile_scenario(self.doc)
        self.assertTrue(a.startswith(b'ECO-LAND 3\n0 1 360 180 120 300 100 1 600\n0\n'))
        self.assertTrue(a.endswith(b'1 20 0 0 0 0\n2 50 0 0 0 0\nEND\n'))

    def test_rejections(self):
        changes = [lambda d: d.update(version=True), lambda d: d.update(extra=0),
                   lambda d: d['species'].append({'id': 1}), lambda d: d['species'][0].update(lifespan=1),
                   lambda d: d['cells'][0].update(x=2**31), lambda d: d['cells'][0]['cohorts'][0].update(species=99),
                   lambda d: d['cells'][0]['cohorts'][0].update(carbon=10001),
                   lambda d: d['cells'][0].update(terrain={'surface': 10001}),
                   lambda d: d['cells'][0].update(terrain={'litter_c': 10**9}),
                   lambda d: d['cells'].append({'x': -2, 'y': -2}),
                   lambda d: d['grid']['rows'][1].append(None),
                   lambda d: d['grid'].update(origin=[2**31-1, 0]),
                   lambda d: d['grid']['rows'][0][0].update(biome='bad')]
        for change in changes:
            doc = copy.deepcopy(self.doc)
            change(doc)
            with self.subTest(change=change), self.assertRaises(ValueError):
                compile_scenario(doc)


if __name__ == '__main__':
    unittest.main()
