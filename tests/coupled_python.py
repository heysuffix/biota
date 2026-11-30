import ctypes as C
import sys
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from eco_coupled import Animal, Command, Individual, Info, Species, Water, Flux, Audit, Coord, Handle, assign, point, view


class CoupledTypes(unittest.TestCase):
    def test_layout(self):
        for kind, size in [(Coord, 8), (Handle, 8), (Info, 96), (Species, 96), (Animal, 96),
                           (Individual, 104), (Water, 120), (Command, 32), (Flux, 192), (Audit, 60)]:
            with self.subTest(kind=kind):
                self.assertEqual(C.sizeof(kind), size)
        self.assertEqual(Animal.alleles.offset, 68)
        self.assertEqual(Info.mode.offset, 80)

    def test_input_ranges(self):
        a = assign(Animal(), {'x': -1024, 'species': 1, 'alleles': [1000]*12, 'mother': {'slot': 3, 'generation': 2}})
        self.assertEqual(view(a)['mother'], {'slot': 3, 'generation': 2})
        self.assertEqual(view(a)['alleles'], [1000]*12)
        for data in ({'x': 2**63}, {'species': -1}, {'species': True}, {'extra': 1},
                     {'alleles': [0]}, {'alleles': [65536]*12}, {'father': {'slot': 1}}):
            with self.subTest(data=data), self.assertRaises(ValueError):
                assign(Animal(), data)
        self.assertEqual(view(point([-2**31, 2**31-1])), {'x': -2**31, 'y': 2**31-1})
        with self.assertRaises(ValueError):
            point([2**31, 0])


if __name__ == '__main__':
    unittest.main()
