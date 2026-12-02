import unittest

from guest_output import exit_marker_present


class GuestOutput(unittest.TestCase):
    def test_kernel_log_can_split_marker_from_newline(self):
        # Observed interruption position, with the new explicit token terminator.
        data = (b'\r\nALTERED_KERNEL_RC=1:END[    2.929479] clocksource: '
                b'Long readout interval, skipping watchdog check\r\n\r\n')
        self.assertTrue(exit_marker_present(data, 'ALTERED_KERNEL', 1))

    def test_exact_code_and_marker_are_required(self):
        for data in (b'\nALTERED_KERNEL_RC=0:END\n', b'\nALTERED_KERNEL_RC=10:END\n',
                     b'\nALTERED_KERNEL_RC=11:END[    2.929479] clocksource\n',
                     b'\n~ # echo ALTERED_KERNEL_RC=1:END\n',
                     b'\nOTHER_ALTERED_KERNEL_RC=1:END\n',
                     b'\nALTERED_KERNEL_RC=1:END[not a timestamp]\n',
                     b'\nALTERED_KERNEL_RC=1', b'\nALTERED_KERNEL_RC=1\n',
                     b'\nALTERED_KERNEL_RC=1[    2.929479] log\n0:END\n',
                     b'\nALTERED_KERNEL_RC=1:EN', b'\nALTERED_KERNEL_RC=1:ENDING\n'):
            with self.subTest(data=data):
                self.assertFalse(exit_marker_present(data, 'ALTERED_KERNEL', 1))

    def test_normal_line_and_kernel_interleaving_preserve_exit_code(self):
        self.assertTrue(exit_marker_present(b'\r\nAP_VERIFY_RC=0:END\r\n', 'AP_VERIFY', 0))
        self.assertTrue(exit_marker_present(b'\nAP_VERIFY_RC=0:END[   3.000001] log\n', 'AP_VERIFY', 0))
        self.assertFalse(exit_marker_present(b'\nAP_VERIFY_RC=1:END[   3.000001] log\n', 'AP_VERIFY', 0))


if __name__ == '__main__':
    unittest.main()
