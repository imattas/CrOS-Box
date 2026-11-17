import importlib.util
from pathlib import Path
import tempfile
import unittest
spec = importlib.util.spec_from_file_location('create_disk', Path(__file__).resolve().parents[1]/'tools/create_disk.py')
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)

class CreateDiskTests(unittest.TestCase):
    def test_sparse_zero_disk_and_no_overwrite(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory)/'target.img'
            module.create_disk(path, 1024*1024)
            self.assertEqual(path.stat().st_size, 1024*1024)
            with path.open('rb') as f:
                f.seek(1024*1024-512)
                self.assertEqual(f.read(), bytes(512))
            path.write_bytes(b'preserve')
            with self.assertRaises(FileExistsError):
                module.create_disk(path, 1024*1024)
            self.assertEqual(path.read_bytes(), b'preserve')

    def test_invalid_size_creates_nothing(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory)/'target.img'
            for size in (0, 511, 513, -512):
                with self.assertRaises(ValueError):
                    module.create_disk(path, size)
                self.assertFalse(path.exists())

if __name__ == '__main__':
    unittest.main(verbosity=2)
