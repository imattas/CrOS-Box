import json
from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[2]


class RepositoryLayoutTests(unittest.TestCase):
    def test_architecture_roots_exist(self):
        for relative in (
            "boards", "devices", "firmware", "profiles/manifests",
            "tests/component", "tests/board", "tests/guest",
            "vmm/src", "vmm/include", "vmm/tests",
        ):
            self.assertTrue((ROOT / relative).is_dir(), relative)

    def test_manifest_schema_is_valid_json(self):
        schema = ROOT / "profiles/manifests/schema.json"
        self.assertTrue(schema.is_file())
        document = json.loads(schema.read_text(encoding="utf-8"))
        self.assertEqual(document["schema_version"], 1)

    def test_test_index_points_to_existing_tests(self):
        index = json.loads((ROOT / "tests/test-index.json").read_text(encoding="utf-8"))
        for category, paths in index["categories"].items():
            for relative in paths:
                self.assertTrue((ROOT / relative).is_file(), f"{category}: {relative}")

    def test_gpu_families_have_owned_sources_and_compatibility_wrappers(self):
        for family, names in {
            "amdgpu": ("amd_gpu_regs", "amd_sdma", "amd_ih_controller"),
            "virtio_gpu": ("virtio_gpu_pci", "virtio_gpu_2d"),
            "i915": ("kbl_gpu_pci", "gen9_gtt", "cml_gpu_pci"),
        }.items():
            for name in names:
                owned = ROOT / "devices" / family / f"{name}.c"
                self.assertTrue(owned.is_file(), str(owned))
                if family in ("amdgpu", "i915"):
                    wrapper = ROOT / "vmm" / "src" / f"{name}.c"
                    self.assertIn(f"../../devices/{family}/{name}.c", wrapper.read_text())


if __name__ == "__main__":
    unittest.main()
