import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from inventory_online_graphics import dri_driver_exports

CORAL_BETA = (
    ROOT / "images/all-board-recoveries/coral"
    / "chromeos_16883.23.0_coral_recovery_beta-channel_CoralMPKeys-v28.bin"
)


class GraphicsInventoryTests(unittest.TestCase):
    def test_requires_defined_public_functions_and_preserves_driver_names(self):
        output = """
  1: 0000000000000000     0 FUNC    GLOBAL DEFAULT   UND __driDriverGetExtensions_swrast
  2: 0000000000001000    12 FUNC    GLOBAL DEFAULT    15 __driDriverGetExtensions_iris
  3: 0000000000001010    12 FUNC    WEAK   PROTECTED  15 __driDriverGetExtensions_crocus
  4: 0000000000001020    12 FUNC    GLOBAL DEFAULT    15 __driDriverGetExtensions_virgl@@DRI_1.0
  5: 0000000000001030    12 FUNC    GLOBAL DEFAULT    15 __driDriverGetExtensions_radeonsi
  6: 0000000000001040    12 FUNC    GLOBAL HIDDEN     15 __driDriverGetExtensions_zink
  7: 0000000000001050    12 OBJECT  GLOBAL DEFAULT    15 __driDriverGetExtensions_i965
  8: 0000000000001060    12 FUNC    LOCAL  DEFAULT    15 __driDriverGetExtensions_i915
"""
        self.assertEqual(
            dri_driver_exports(output),
            [
                "__driDriverGetExtensions_crocus",
                "__driDriverGetExtensions_iris",
                "__driDriverGetExtensions_radeonsi",
                "__driDriverGetExtensions_virgl",
            ],
        )

    def test_coral_reports_iris_export_in_its_unified_dri_library(self):
        with tempfile.TemporaryDirectory() as tmp:
            output = Path(tmp) / "graphics.json"
            subprocess.run(
                [
                    sys.executable, str(ROOT / "tools/inventory_online_graphics.py"),
                    str(CORAL_BETA), "--output", str(output),
                ],
                check=True,
                capture_output=True,
            )
            image = json.loads(output.read_text(encoding="utf-8"))["images"][0]
        self.assertEqual(
            image["sha256"],
            "3cc537e9288513d5c74e0884b36123ea79f15ba7275543624796022130fd0fcc",
        )
        libraries = {entry["path"]: entry for entry in image["renderer_paths"]}
        self.assertIn("/usr/lib64/libgallium_dri.so", libraries)
        self.assertEqual(
            libraries["/usr/lib64/libgallium_dri.so"]["dri_driver_exports"],
            ["__driDriverGetExtensions_iris"],
        )
        self.assertIn(
            "libgallium_dri.so",
            libraries["/usr/lib64/libEGL.so.1.0.0"]["dt_needed"],
        )


if __name__ == "__main__":
    unittest.main()
