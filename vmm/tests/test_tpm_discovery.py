"""Preserve stock driver availability; inventory discovery without claiming a TPM."""
from pathlib import Path
import tempfile
import unittest

from test_nvram_guest import guest


class TpmDiscovery(unittest.TestCase):
    def test_original_kernel_has_cr50_driver(self):
        with tempfile.TemporaryDirectory() as directory:
            rc, data = guest(Path(directory) / 'nvram',
                'test -d /sys/bus/i2c/drivers/cr50_i2c; echo CR50_DRIVER_RC=$?\n'
                'echo ACPI_INVENTORY_BEGIN; ls /sys/bus/acpi/devices; echo ACPI_INVENTORY_END\n'
                'echo TPM_INVENTORY_BEGIN; ls /sys/class/tpm; echo TPM_INVENTORY_END\n',
                'tpm-discovery')
            self.assertEqual(rc, 0, data[-2000:])
            self.assertIn(b'CR50_DRIVER_RC=0', data)
            self.assertIn(b'TPM_INVENTORY_END', data)
            self.assertNotIn(b'Kernel panic', data)


if __name__ == '__main__': unittest.main()
