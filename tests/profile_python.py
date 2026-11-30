import copy
import sys
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from eco_profile import compare
from eco_system_scenario import validate


class ProfileTests(unittest.TestCase):
    def test_threshold(self):
        old = {'version': 1, 'platform': 'test', 'architecture': 'x', 'processor': 'x',
               'scenario_sha256': 'a', 'days': 10, 'runs': 3, 'final_sha256': 'b',
               'measurements': [{'workers': 1, 'median_ns': 100}, {'workers': 4, 'median_ns': 100}]}
        current = copy.deepcopy(old)
        current['measurements'][0]['median_ns'] = 115
        self.assertEqual(compare(current, old, 150), [])
        current['measurements'][0]['median_ns'] = 116
        self.assertEqual(compare(current, old, 150)[0]['workers'], 1)
        for key in ('days', 'architecture', 'final_sha256'):
            with self.assertRaises(ValueError):
                compare(dict(current, **{key: None}), old, 150)

    def test_scenario_validation(self):
        doc = {'version': 1, 'landscape': {'version': 1, 'species': [], 'cells': [{'x': 0, 'y': 0}]},
               'species': [{'id': 1}], 'strains': [{'id': 2}],
               'animals': [{'animal': {'species': 1, 'carbon': 100}, 'infections': [2]}],
               'water': [{'id': 1, 'body': {'water': 100}}], 'ports': [{'cell': [0, 0], 'body': 1, 'fraction': 100}]}
        self.assertEqual(validate(doc)[1], 4096)
        for override in ({'species': []}, {'strains': []}, {'water': []}, {'population_capacity': 0}):
            with self.assertRaises(ValueError):
                validate(dict(doc, **override))


if __name__ == '__main__':
    unittest.main()
