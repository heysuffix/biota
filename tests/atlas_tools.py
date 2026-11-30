import hashlib
import json
import sys
import tempfile
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from eco_atlas_authority import CatalogAuthority
from eco_atlas_retention import maintain
from eco_atlas_sync import manifest
from eco_wire import frame


def row(path):
    return {'path': path, 'size': 0, 'sha256': hashlib.sha256(b'').hexdigest()}


class AtlasTools(unittest.TestCase):
    def test_manifest_paths(self):
        doc = {'version': 1, 'sequence': 0, 'digest': '0'*16, 'files': [row('manifest.eco'), row('terrain/cell.eco')]}
        self.assertEqual(manifest(json.dumps(doc).encode()), doc)
        for name in ('../secret', 'MANIFEST.eco', 'terrain', 'terrain/cell.eco/child'):
            bad = dict(doc, files=doc['files']+[row(name)])
            with self.assertRaises(ValueError):
                manifest(json.dumps(bad).encode())

    def test_retention(self):
        with tempfile.TemporaryDirectory() as tmp:
            def publish(dest, data):
                dest.mkdir()
                (dest/'manifest.eco').write_bytes(data)
                return len(data)
            with CatalogAuthority(tmp, lambda p: publish(p, b'initial')) as authority:
                for i in range(3):
                    authority.apply(i, frame(5, bytes([i])), lambda src, journal, dest: publish(dest, journal))
                active = authority.manifest()[1]
            dry = maintain(tmp, keep=1)
            self.assertEqual(len(dry['candidates']), 2)
            self.assertTrue(active.exists())
            maintain(tmp, keep=1, apply=True)
            self.assertTrue(active.exists())
            self.assertEqual(len(list((Path(tmp)/'catalogs').iterdir())), 2)


if __name__ == '__main__':
    unittest.main()
