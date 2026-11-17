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
                'test -L /sys/bus/platform/drivers/i2c_designware/AMDI0010:00; echo I2C_BOUND_RC=$?\n'
                'cat /sys/class/i2c-adapter/i2c-*/name\n'
                'test -L /sys/bus/platform/drivers/amd_gpio/AMD0030:00; echo GPIO_BOUND_RC=$?\n'
                'echo ACPI_INVENTORY_BEGIN; ls /sys/bus/acpi/devices; echo ACPI_INVENTORY_END\n'
                'echo TPM_INVENTORY_BEGIN; ls /sys/class/tpm; echo TPM_INVENTORY_END\n',
                'tpm-discovery')
            self.assertEqual(rc, 0, data[-2000:])
            self.assertIn(b'CR50_DRIVER_RC=0', data)
            self.assertIn(b'I2C_BOUND_RC=0', data)
            self.assertIn(b'Synopsys DesignWare I2C adapter', data)
            self.assertIn(b'GPIO_BOUND_RC=0', data)
            self.assertIn(b'TPM_INVENTORY_END', data)
            self.assertNotIn(b'Kernel panic', data)


if __name__ == '__main__': unittest.main()
