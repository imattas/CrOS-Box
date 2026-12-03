"""Regression checks for the original recovery KERN-A/KERN-B root contract."""

from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from inspect_recovery_boot_binding import _verity_table, audit


class RecoveryBootBinding(unittest.TestCase):
    def test_parses_sha256_recovery_table_and_relative_root(self):
        table = _verity_table(
            "1 vroot none ro 1,0 1000 verity "
            "payload=PARTUUID=%U/PARTNROFF=1 "
            "hashtree=PARTUUID=%U/PARTNROFF=1 hashstart=1000 alg=sha256 "
            "root_hexdigest=" + "a" * 64 + " salt=" + "b" * 64
        )
        self.assertEqual(table["payload_sectors"], 1000)
        self.assertEqual(table["algorithm"], "sha256")
        self.assertEqual(table["payload_reference"], "PARTUUID=%U/PARTNROFF=1")

    def test_accepts_documented_legacy_sha1_and_blake2b_digest_sizes(self):
        base = (
            "1 vroot none ro 1,0 1000 verity payload=PARTUUID=%U/PARTNROFF=1 "
            "hashtree=PARTUUID=%U/PARTNROFF=1 hashstart=1000 alg={algorithm} "
            "root_hexdigest={digest} salt={salt}"
        )
        for algorithm, digest in (("sha1", "a" * 40), ("blake2b-256", "a" * 64)):
            with self.subTest(algorithm=algorithm):
                parsed = _verity_table(base.format(algorithm=algorithm, digest=digest, salt="b" * 64))
                self.assertEqual(parsed["algorithm"], algorithm)

    def test_rejects_redirected_root_and_bad_bounds(self):
        template = (
            "1 vroot none ro 1,0 1000 verity payload={payload} hashtree={hashes} "
            "hashstart={hashstart} alg=sha256 root_hexdigest={digest} salt={salt}"
        )
        with self.assertRaisesRegex(ValueError, "relative ROOT-A"):
            _verity_table(template.format(payload="/dev/sda3", hashes="/dev/sda3",
                                          hashstart=1000, digest="a" * 64, salt="b" * 64))
        with self.assertRaisesRegex(ValueError, "bounds"):
            _verity_table(template.format(payload="PARTUUID=%U/PARTNROFF=1",
                                          hashes="PARTUUID=%U/PARTNROFF=1", hashstart=999,
                                          digest="a" * 64, salt="b" * 64))

    def test_audits_every_preserved_original_recovery_image(self):
        images = sorted((ROOT / "images").glob("*recovery*.bin"))
        self.assertGreaterEqual(len(images), 12, "preserved recovery image set is incomplete")
        for image in images:
            with self.subTest(image=image.name):
                report = audit(image)
                self.assertTrue(report["kern_b"]["matches_kern_a_hash"])
                self.assertTrue(report["recovery_dm_verity"]["payload_fits_root"])
                self.assertTrue(report["recovery_dm_verity"]["hashstart_inside_root"])
                self.assertEqual(report["recovery_dm_verity"]["root_partition"]["name"], "ROOT-A")
                self.assertTrue(all(item["matches"] for item in report["signed_extra_partition_hashes"]))


if __name__ == "__main__":
    unittest.main()
