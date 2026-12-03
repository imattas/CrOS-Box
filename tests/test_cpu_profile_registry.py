"""Checks full board/image coverage and rejects unsupported CPU assignments."""

from copy import deepcopy
import json
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import build_cpu_profile_registry as builder
import validate_cpu_profile_registry as validator

REGISTRY_PATH = ROOT / "docs/board-cpu-profile-registry.json"
INDEX_PATH = ROOT / "docs/all-board-identity-index.json"


class CpuProfileRegistryTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.registry = json.loads(REGISTRY_PATH.read_text(encoding="utf-8"))
        cls.index = json.loads(INDEX_PATH.read_text(encoding="utf-8"))

    def test_registry_covers_every_local_identity_image_record(self):
        summary = validator.validate_registry(
            self.registry, self.index, builder.sha256(INDEX_PATH), ROOT
        )
        self.assertEqual(summary["image_records"], 144)
        self.assertEqual(summary["boards"], len({row["board"] for row in self.index["images"]}))
        self.assertEqual(summary["unresolved"], 144)
        self.assertEqual(summary["promoted"], 0)

    def test_unknown_cpu_identity_stays_null_and_link_candidate_is_not_assigned(self):
        link = [row for row in self.registry["records"] if row["board"] == "link"]
        self.assertTrue(link)
        for record in link:
            assignment = record["cpu_assignment"]
            self.assertEqual(assignment["status"], "unresolved")
            for field in validator.IDENTITY_FIELDS:
                self.assertIsNone(assignment[field], field)
            self.assertFalse(assignment["promotion_eligible"])
        candidate = self.registry["reference_candidates"][0]
        self.assertEqual(candidate["candidate_signature"], "000306A9")
        self.assertFalse(candidate["assigned_to_board"])
        self.assertFalse(candidate["promotion_eligible"])

    def test_conflicting_duplicate_image_identity_is_rejected(self):
        registry = deepcopy(self.registry)
        conflict = deepcopy(registry["records"][0])
        conflict["cpu_assignment"]["vendor"] = "GenuineIntel"
        registry["records"].append(conflict)
        with self.assertRaisesRegex(ValueError, "duplicate or conflicting"):
            validator.validate_registry(registry, self.index)

    def test_conditional_or_unresolved_identity_values_must_remain_null(self):
        assignment = deepcopy(self.registry["records"][0]["cpu_assignment"])
        assignment["status"] = "conditional"
        assignment["vendor"] = "GenuineIntel"
        with self.assertRaisesRegex(ValueError, "conditional or unresolved"):
            validator.validate_cpu_assignment(assignment)

    def test_vendor_feature_consistency_and_signature_decode(self):
        intel = {
            "status": "confirmed", "profile_id": "fixture-intel",
            "vendor": "GenuineIntel", "family": 6, "model": 58,
            "stepping": 9, "signature": "000306A9", "features": ["VMX", "AVX2"],
            "promotion_eligible": True, "evidence": ["board-specific-fixture"],
        }
        validator.validate_cpu_assignment(intel)
        bad_signature = deepcopy(intel)
        bad_signature["signature"] = "000306A8"
        with self.assertRaisesRegex(ValueError, "signature decodes"):
            validator.validate_cpu_assignment(bad_signature)
        bad_feature = deepcopy(intel)
        bad_feature["features"] = ["SVM"]
        with self.assertRaisesRegex(ValueError, "inconsistent with vendor"):
            validator.validate_cpu_assignment(bad_feature)
        missing_feature_inventory = deepcopy(intel)
        missing_feature_inventory["features"] = None
        with self.assertRaisesRegex(ValueError, "known feature inventory"):
            validator.validate_cpu_assignment(missing_feature_inventory)

    def test_build_is_deterministic_and_preserves_unknowns(self):
        rebuilt = builder.build_registry(
            self.index,
            builder.sha256(INDEX_PATH),
            builder.sha256(ROOT / "docs/link-cpu-reference.json"),
            builder.sha256(ROOT / "logs/all-board-recovery-downloads.json"),
        )
        self.assertEqual(rebuilt, self.registry)


if __name__ == "__main__":
    unittest.main()
