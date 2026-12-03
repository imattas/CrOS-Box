import importlib.util
from pathlib import Path
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
SPEC = importlib.util.spec_from_file_location(
    "inventory_online_initramfs", ROOT / "tools" / "inventory_online_initramfs.py"
)
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


class InitramfsInventoryTests(unittest.TestCase):
    def test_unparseable_image_is_reported_without_aborting_batch(self):
        with tempfile.TemporaryDirectory() as folder:
            image = Path(folder) / "not-a-recovery.bin"
            image.write_bytes(b"not a GPT image")
            result = MODULE.inspect_image(image)
        self.assertEqual(result["status"], "not proven")
        self.assertIn("error", result)
        self.assertNotIn("gpu_module_paths", result)


if __name__ == "__main__":
    unittest.main()
