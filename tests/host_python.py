import sys
import tempfile
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from eco_host import Subscription, atomic_replace


class HostTests(unittest.TestCase):
    def test_backpressure(self):
        sub = Subscription((-2, -2, 2, 2), ['fire'], capacity=2)
        sub.sample(0, [[{'x': 0, 'y': 0, 'fire': 0}, {'x': 1, 'y': 0, 'fire': 1}, {'x': -1, 'y': 0, 'fire': 2}, {'x': 3, 'y': 0, 'fire': 3}]])
        result = sub.drain()
        self.assertEqual(result['lost'], 1)
        self.assertEqual([e['x'] for e in result['events']], [0, 1])
        self.assertEqual(len(sub.baseline()['cells']), 3)
        sub.sample(1, [[{'x': 1, 'y': 0, 'fire': 1}, {'x': 0, 'y': 0, 'fire': 3}]])
        result = sub.drain()
        self.assertEqual([e['kind'] for e in result['events']], ['removed', 'changed'])
        self.assertEqual(result['lost'], 0)

    def test_invalid_sampling_atomic(self):
        sub = Subscription((0, 0, 3, 3), ['fire'], max_cells=1)
        c = {'x': 0, 'y': 0, 'fire': 0}
        sub.sample(1, [[c]])
        before = sub.baseline()
        with self.assertRaises(ValueError):
            sub.sample(2, [[c, c]])
        with self.assertRaises(ValueError):
            sub.sample(0, [])
        with self.assertRaises(ValueError):
            sub.sample(1, [])
        self.assertEqual(sub.baseline(), before)
        self.assertEqual(len(sub.drain()['events']), 1)

    def test_replacement(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d)/'state.eco'
            atomic_replace(p, b'old')
            atomic_replace(p, b'new')
            self.assertEqual(p.read_bytes(), b'new')
            self.assertEqual(list(Path(d).iterdir()), [p])


if __name__ == '__main__':
    unittest.main()
