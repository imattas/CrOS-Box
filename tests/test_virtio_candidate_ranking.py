import importlib.util
import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location(
    "virtio_candidate_ranking", ROOT / "tools" / "rank_virtio_gpu_candidates.py"
)
RANKER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(RANKER)


def indexes(records):
    loading = []
    graphics = []
    for board, early, module, renderer in records:
        image_hash = (board + "-image").encode().hex()
        loading.append({
            "board": board,
            "platform_version": "1.0",
            "image_sha256": image_hash,
            "kernel_sha256": board + "-kernel",
            "image_path": "images/" + board + ".bin",
            "image_present": True,
            "initramfs_status": "archive found" if early != "unknown" else "not proven",
            "initramfs_gpu_module_paths": (
                ["/initramfs/drivers/gpu/drm/virtio/virtio-gpu.ko"]
                if early == "module" else []
            ),
            "root_a_builtin_graphics_metadata": (
                ["kernel/drivers/gpu/drm/virtio/virtio-gpu.ko"]
                if early == "builtin" else []
            ),
            "root_a_module_paths": (
                ["/lib/modules/kernel/drivers/gpu/drm/virtio/virtio-gpu.ko.gz"]
                if module else []
            ),
        })
        graphics.append({
            "board": board,
            "platform_version": "1.0",
            "recovery_image_sha256": image_hash,
            "recovery_url": "https://example.invalid/" + board,
            "products": [board + " product"],
            "root_a_renderer_driver_files": (
                ["virtio_gpu_dri.so"] if renderer else []
            ),
        })
    return (
        {"scope": "fixture", "board_count": len(loading), "boards": loading},
        {"scope": "fixture", "board_count": len(graphics), "boards": graphics},
    )


class VirtioCandidateRankingTests(unittest.TestCase):
    def test_built_in_driver_and_renderer_is_only_a_shortlist_candidate(self):
        loading, graphics = indexes([("board-a", "builtin", False, True)])
        result = RANKER.rank_inventories(loading, graphics, {})
        candidate = result["records"][0]
        self.assertEqual(candidate["classification"], "early-driver-and-renderer-file")
        self.assertEqual(candidate["renderer"]["dependency_closure"], "not assessed by these inventories")
        self.assertEqual(result["summary"]["complete_renderer_closure_proven"], 0)
        self.assertEqual(candidate["guest_run"], "not inferred from package inventory")

    def test_initramfs_driver_is_early_and_root_module_alone_is_not(self):
        loading, graphics = indexes([
            ("early", "module", False, False),
            ("late", "none", True, True),
        ])
        result = RANKER.rank_inventories(loading, graphics, {})
        by_board = {entry["board"]: entry for entry in result["records"]}
        self.assertTrue(by_board["early"]["early_driver"]["early_available"])
        self.assertEqual(by_board["late"]["early_driver"]["status"], "ROOT-A module only")
        self.assertFalse(by_board["late"]["early_driver"]["early_available"])
        self.assertEqual(by_board["late"]["classification"], "renderer-file-no-proven-early-driver")

    def test_unproven_archive_is_not_reported_as_negative(self):
        loading, graphics = indexes([("unknown", "unknown", False, False)])
        result = RANKER.rank_inventories(loading, graphics, {})
        entry = result["records"][0]
        self.assertIsNone(entry["early_driver"]["early_available"])
        self.assertEqual(entry["classification"], "early-driver-status-unknown")

    def test_flex_exclusion_removes_otherwise_matching_board_from_nonflex_count(self):
        loading, graphics = indexes([("reven", "builtin", False, True)])
        result = RANKER.rank_inventories(
            loading, graphics, {"reven": "ChromeOS Flex"}
        )
        self.assertEqual(result["records"][0]["classification"], "excluded")
        self.assertEqual(result["summary"]["early_driver_plus_renderer_file"], 1)
        self.assertEqual(result["summary"]["non_excluded_early_driver_plus_renderer_file"], 0)

    def test_pair_mismatch_is_rejected(self):
        loading, graphics = indexes([("board-a", "none", False, False)])
        graphics["boards"][0]["recovery_image_sha256"] = "different-image"
        with self.assertRaisesRegex(ValueError, "no matching graphics record"):
            RANKER.rank_inventories(loading, graphics, {})

    def test_current_144_board_inventory_has_no_nonflex_early_renderer_candidate(self):
        with (ROOT / "docs" / "all-board-driver-loading-index.json").open(encoding="utf-8") as stream:
            loading = json.load(stream)
        with (ROOT / "docs" / "all-board-graphics-index.json").open(encoding="utf-8") as stream:
            graphics = json.load(stream)
        result = RANKER.rank_inventories(loading, graphics)
        self.assertEqual(result["summary"]["indexed_images"], 144)
        self.assertEqual(result["summary"]["early_virtio_driver_evidence"], 1)
        self.assertEqual(result["summary"]["initramfs_virtio_gpu_module"], 0)
        self.assertEqual(result["summary"]["root_a_virtio_module_only"], 55)
        self.assertEqual(result["summary"]["virtio_gpu_renderer_file"], 1)
        self.assertEqual(result["summary"]["early_driver_plus_renderer_file"], 1)
        self.assertEqual(result["summary"]["non_excluded_early_driver_plus_renderer_file"], 0)
        reven = next(item for item in result["records"] if item["board"] == "reven")
        self.assertEqual(reven["classification"], "excluded")
        self.assertEqual(reven["renderer"]["virtio_gpu_dri_file_present"], True)


if __name__ == "__main__":
    unittest.main()
