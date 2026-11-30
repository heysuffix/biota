import sys
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from eco_experiment import prepare, summarize


class Experiments(unittest.TestCase):
    def test_plan(self):
        plan = {'version': 1, 'scenario': {'version': 1, 'species': [], 'cells': [{'x': 0, 'y': 0}]},
                'seeds': [2, 1], 'days': 3, 'treatment': {'rain': 0}}
        days, workers, jobs = prepare(plan)
        jobs = list(jobs)
        self.assertEqual((days, workers), (3, 1))
        self.assertEqual([j[0] for j in jobs], [2, 1])
        self.assertEqual(jobs[0][1]['config'], {'seed': 2})
        self.assertEqual(jobs[0][2]['config'], {'rain': 0, 'seed': 2})
        self.assertNotIn('config', plan['scenario'])
        for override in ({'seeds': [1, 1]}, {'days': 0}, {'treatment': {'seed': 3}}, {'workers': 65}, {'treatment': {'rain': -1}}):
            with self.assertRaises(ValueError):
                prepare(dict(plan, **override))

    def test_summary(self):
        a = dict(water=10, carbon=5, nitrogen=6)
        b = dict(water=14, carbon=3, nitrogen=6)
        c = dict(water=6, carbon=5, nitrogen=8)
        result = summarize([{'control': a, 'treatment': b}, {'control': a, 'treatment': c}])
        self.assertEqual(result['water']['mean_difference'], 0)
        self.assertEqual(result['carbon']['minimum_difference'], -2)
        self.assertEqual(result['nitrogen']['maximum_difference'], 2)
        self.assertIsNone(summarize([{'control': a, 'treatment': b}])['water']['sample_stdev'])


if __name__ == '__main__':
    unittest.main()
