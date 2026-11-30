import copy
import sys
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from eco_scenario import compile_scenario
from eco_migrate import migrate_scenario


class ScenarioV2(unittest.TestCase):
    def setUp(self):
        self.doc = {'version': 1, 'species': [{'id': 1, 'acclimation_limit': 30}],
                    'cells': [{'x': -1, 'y': 1, 'cohorts': [{'species': 1, 'carbon': 50}]}]}

    def test_migration(self):
        result = migrate_scenario(self.doc)
        self.assertEqual(result['version'], 2)
        self.assertEqual(self.doc['version'], 1)
        self.assertEqual(compile_scenario(self.doc), compile_scenario(result))
        self.assertEqual(result, migrate_scenario(result))

    def test_weather_and_thermal(self):
        doc = migrate_scenario(self.doc)
        doc['weather'] = [{'id': 5, 'min_x': -4, 'max_x': -1, 'last_day': 10, 'drift_x': 500},
                          {'id': 2, 'rain_factor': 2000}]
        doc['cells'][0]['cohorts'][0]['thermal_offset'] = -20
        data = compile_scenario(doc)
        self.assertTrue(data.startswith(b'ECO-LAND 4\n'))
        self.assertIn(b'\n2 0 0 0 0 0 0 2000 0 0 0 0 0\n5 -4 0 -1 0 0 10 1000 0 0 0 500 0\n', data)
        self.assertTrue(data.endswith(b'1 50 0 0 0 -20\nEND\n'))
        doc['weather'].reverse()
        self.assertEqual(data, compile_scenario(doc))

    def test_reject(self):
        doc = migrate_scenario(self.doc)
        for r in ({'id': 1, 'min_x': 1}, {'id': 1, 'last_day': -1}, {'id': 1, 'rain_factor': 4001},
                  {'id': 1, 'min_x': 2**31-1, 'max_x': 2**31-1, 'drift_x': 1, 'last_day': 1000}):
            with self.subTest(r=r), self.assertRaises(ValueError):
                compile_scenario(dict(doc, weather=[r]))
        with self.assertRaises(ValueError):
            compile_scenario(dict(self.doc, weather=[]))
        doc['cells'][0]['cohorts'][0]['thermal_offset'] = 31
        with self.assertRaises(ValueError):
            compile_scenario(doc)

    def test_static_weather_version(self):
        doc = {'version': 2, 'species': [], 'cells': [{'x': 0, 'y': 0}], 'weather': [{'id': 1}]}
        self.assertTrue(compile_scenario(doc).startswith(b'ECO-LAND 2\n'))


if __name__ == '__main__':
    unittest.main()
