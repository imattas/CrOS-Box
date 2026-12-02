"""Preserve stock driver availability; inventory discovery without claiming a TPM."""
from pathlib import Path
import re
import tempfile
import unittest

from test_nvram_guest import guest


class TpmDiscovery(unittest.TestCase):
    def test_os_handoff_stock_nv_authorization(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            commands = ('chroot /mnt /usr/bin/tpmc definespace 0x800010 4 0x40004; echo NV_DEFINE_RC=$?\n'
                        'chroot /mnt /usr/bin/tpmc write 0x800010 1 2 3 4; echo NV_WRITE_RC=$?\n'
                        'chroot /mnt /usr/bin/tpmc read 0x800010 4; echo NV_READ_RC=$?\n')
            rc, data = guest(root / 'nvram', commands, 'tpm-os-handoff',
                             ['--tpm-create', str(root / 'state.tpm'), '--tpm-os-handoff'])
            self.assertEqual(rc, 0, data[-2500:])
            for result in (b'NV_DEFINE_RC=0', b'NV_WRITE_RC=0', b'NV_READ_RC=0'):
                self.assertIn(result, data)

    def test_original_kernel_initializes_real_engine(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            commands = ('test -c /dev/tpm0; echo TPM_DEVICE_RC=$?\n'
                        'printf TPM_VERSION=; cat /sys/class/tpm/tpm0/tpm_version_major\n'
                        'chroot /mnt /usr/bin/tpmc getversion; echo TPM_GETVERSION_RC=$?\n'
                        'chroot /mnt /usr/bin/tpmc selftestfull; echo TPM_SELFTEST_RC=$?\n'
                        'chroot /mnt /usr/bin/tpmc getrandom 16; echo TPM_RANDOM_RC=$?\n')
            rc, data = guest(root / 'nvram', commands, 'tpm-engine',
                             ['--tpm-create', str(root / 'state.tpm')])
            self.assertEqual(rc, 0, data[-2500:])
            self.assertIn(b'TPM_DEVICE_RC=0', data)
            self.assertIn(b'TPM_VERSION=2', data)
            for result in (b'TPM_GETVERSION_RC=0', b'TPM_SELFTEST_RC=0', b'TPM_RANDOM_RC=0'):
                self.assertIn(result, data)
            self.assertNotIn(b'probe of i2c-GOOG0005:00 failed', data)
            self.assertNotIn(b'Kernel panic', data)

    def test_original_kernel_has_cr50_driver(self):
        with tempfile.TemporaryDirectory() as directory:
            rc, data = guest(Path(directory) / 'nvram',
                'test -d /sys/bus/i2c/drivers/cr50_i2c; echo CR50_DRIVER_RC=$?\n'
                'test -L /sys/bus/platform/drivers/i2c_designware/AMDI0010:00; echo I2C_BOUND_RC=$?\n'
                'cat /sys/class/i2c-adapter/i2c-*/name\n'
                'test -L /sys/bus/platform/drivers/amd_gpio/AMD0030:00; echo GPIO_BOUND_RC=$?\n'
                'echo ACPI_INVENTORY_BEGIN; ls /sys/bus/acpi/devices; echo ACPI_INVENTORY_END\n'
                'echo TPM_INVENTORY_BEGIN; ls /sys/class/tpm; echo TPM_INVENTORY_END\n'
                'cat /proc/interrupts\n',
                'tpm-discovery')
            self.assertEqual(rc, 0, data[-2000:])
            self.assertIn(b'CR50_DRIVER_RC=0', data)
            self.assertIn(b'I2C_BOUND_RC=0', data)
            self.assertIn(b'Synopsys DesignWare I2C adapter', data)
            self.assertIn(b'GPIO_BOUND_RC=0', data)
            self.assertIn(b'cr50 TPM 2.0 (i2c 0x50 irq ', data)
            self.assertNotIn(b'No IRQ, will use', data)
            self.assertNotIn(b'Timeout waiting for TPM ready', data)
            gpio_irq = re.search(rb'(?m)^[ \t]*\d+:[ \t]+(\d+)[ \t]+amd_gpio[ \t]+3\b', data)
            self.assertIsNotNone(gpio_irq, data[-3000:])
            self.assertGreater(int(gpio_irq.group(1)), 0)
            self.assertIn(b'TPM_INVENTORY_END', data)
            self.assertNotIn(b'Kernel panic', data)


if __name__ == '__main__': unittest.main()
