import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import probe_installed_services as probe


class InstalledServicesProbe(unittest.TestCase):
    def test_runtime_command_contains_only_cloned_writable_inputs(self):
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "source"
            source.mkdir()
            clone = Path(directory) / "clone"
            clone.mkdir()
            for name in ("os.img", "os.nvram", "os.tpm", "kernel"):
                (source / name).write_bytes(b"source")
            command = [
                "build/cros-box.exe",
                "--kernel", str(source / "kernel"),
                "--target", str(source / "os.img"),
                "--nvram", str(source / "os.nvram"),
                "--tpm-state", str(source / "os.tpm"),
                "--tpm-os-handoff",
                "--append", "init=/sbin/init root=/dev/dm-0 root_hexdigest=abc",
                "--run-seconds", "35",
            ]
            isolated = probe.isolated_command(command, clone)
            for option, name in probe.WRITABLE_INPUTS.items():
                self.assertEqual(isolated[isolated.index(option) + 1], str(clone / name))
                original = Path(command[command.index(option) + 1])
                self.assertEqual(original.read_bytes(), b"source")
                self.assertEqual((clone / name).read_bytes(), b"source")
            self.assertEqual(isolated[isolated.index("--append") + 1],
                             command[command.index("--append") + 1])
            self.assertIn("--serial-stdin", isolated)
            with self.assertRaisesRegex(ValueError, "Unsupported"):
                probe.isolated_command(command + ["--flash-state", "writable"], clone)

    def test_command_echo_does_not_complete_capture(self):
        self.assertFalse(probe.completed(probe.COMMANDS.encode()))
        self.assertFalse(probe.completed(b"\n__CROS_SERVICES_END__\r\r\n"))
        self.assertTrue(probe.completed(
            b"\n__CROS_SERVICES_BEGIN__\r\r\noutput\r\r\n__CROS_SERVICES_END__\r\r\n",
        ))


if __name__ == "__main__":
    unittest.main()
