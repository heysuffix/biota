import sys
import tempfile
import unittest
import zipfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from eco_package import build, verify, safe_name, MANIFEST


class PackageTests(unittest.TestCase):
    def test_reproducible(self):
        with tempfile.TemporaryDirectory() as temp:
            d = Path(temp);root = d/'install';root.mkdir()
            (root/'include').mkdir();(root/'include'/'eco.h').write_bytes(b'header')
            (root/'readme.txt').write_bytes(b'notes')
            a, b = d/'a.zip', d/'b.zip'
            build(root, a, 'a'*40);build(root, b, 'a'*40)
            self.assertEqual(a.read_bytes(), b.read_bytes())
            self.assertEqual(len(verify(a)['files']), 2)
            with self.assertRaises(FileExistsError):
                build(root, a, 'a'*40)
            self.assertEqual(a.read_bytes(), b.read_bytes())
            with self.assertRaises(ValueError):
                build(root, root/'bad.zip', 'a'*40)

    def test_paths_and_manifest(self):
        for name in ('.','../a', '/a', 'x/../a', 'a\\b', 'C:x', 'a//b', './a', 'CON.txt', 'x.'):
            with self.subTest(name=name), self.assertRaises(ValueError):
                safe_name(name)
        with tempfile.TemporaryDirectory() as temp:
            d = Path(temp);root = d/'install';root.mkdir()
            (root/'readme').write_bytes(b'ok')
            archive = d/'a.zip';build(root, archive, 'b'*40)
            with zipfile.ZipFile(archive, 'a') as z:
                z.writestr('extra', 'unlisted')
            with self.assertRaises(ValueError):
                verify(archive)
            (root/MANIFEST).write_text('bad')
            with self.assertRaises(ValueError):
                build(root, d/'b.zip', 'b'*40)


if __name__ == '__main__':
    unittest.main()
