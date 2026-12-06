import pathlib
import sys
import tempfile
import unittest
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]/'tools'))
from install_guest import command
from inspect_installed import inspect, SOURCE
from output_paths import validate_outputs
from install_guest import install

class InstallRunner(unittest.TestCase):
    def test_separate_target_and_original_flash(self):
        with tempfile.TemporaryDirectory() as directory:
            target=pathlib.Path(directory)/'target.img';target.write_bytes(bytes(512))
            args=command(target, 60)
            self.assertEqual(args[args.index('--target')+1], str(target.resolve()))
            self.assertTrue(args[args.index('--flash-readonly')+1].endswith('gumboz-stock-ap.bin'))
            self.assertNotIn('--flash', args)
            self.assertEqual(args[args.index('--run-seconds')+1], '60')

    def test_reject_source_target_alias(self):
        with self.assertRaisesRegex(ValueError, 'aliases'): command(SOURCE, 60)

    def test_explicit_recovery_image_and_kernel_are_used(self):
        with tempfile.TemporaryDirectory() as directory:
            root=pathlib.Path(directory)
            target=root/'target.img'; target.write_bytes(bytes(512))
            recovery=root/'recovery.bin'; recovery.write_bytes(b'recovery')
            kernel=root/'kernel'; kernel.write_bytes(b'kernel')
            args=command(target,60,recovery_image=recovery,kernel=kernel)
            self.assertEqual(args[args.index('--disk')+1],str(recovery.resolve()))
            self.assertEqual(args[args.index('--kernel')+1],str(kernel.resolve()))

    def test_explicit_board_firmware_image_is_used(self):
        with tempfile.TemporaryDirectory() as directory:
            root=pathlib.Path(directory)
            target=root/'target.img'; target.write_bytes(bytes(512))
            firmware=root/'atlas-ap.bin'; firmware.write_bytes(b'ap')
            args=command(target,60,flash_image=firmware)
            self.assertEqual(args[args.index('--flash-readonly')+1],str(firmware.resolve()))

    def test_explicit_firmware_image_cannot_alias_install_target(self):
        with tempfile.TemporaryDirectory() as directory:
            target=pathlib.Path(directory)/'target.img'; target.write_bytes(bytes(512))
            with self.assertRaisesRegex(ValueError,'aliases'):
                command(target,60,flash_image=target)

    def test_explicit_recovery_source_cannot_be_install_target(self):
        with tempfile.TemporaryDirectory() as directory:
            target=pathlib.Path(directory)/'target.img'; target.write_bytes(bytes(512))
            with self.assertRaisesRegex(ValueError,'aliases'):
                command(target,60,recovery_image=target)

    def test_inspection_uses_explicit_recovery_source_for_alias_protection(self):
        with tempfile.TemporaryDirectory() as directory:
            root=pathlib.Path(directory)
            target=root/'target.img'; target.write_bytes(bytes(512))
            source=root/'recovery.bin'; source.write_bytes(b'recovery')
            with self.assertRaisesRegex(ValueError,'aliases'):
                inspect(target,source,root/'report.json',source=source)
            self.assertEqual(source.read_bytes(),b'recovery')

    def test_inspection_rejects_output_input_alias(self):
        with tempfile.TemporaryDirectory() as directory:
            target=pathlib.Path(directory)/'target.img';target.write_bytes(bytes(512))
            with self.assertRaisesRegex(ValueError, 'aliases'):
                inspect(target, target, pathlib.Path(directory)/'report.json')
            self.assertEqual(target.read_bytes(), bytes(512))

    def test_output_aliases_and_hardlinks(self):
        with tempfile.TemporaryDirectory() as directory:
            root=pathlib.Path(directory);target=root/'target.log';target.write_bytes(b'preserved')
            alias=root/'alias.log';alias.hardlink_to(target)
            for output in (target,alias):
                with self.assertRaisesRegex(ValueError,'aliases'): validate_outputs([output],[target])
            with self.assertRaisesRegex(ValueError,'aliases'): validate_outputs([target,alias],[])
            with self.assertRaisesRegex(ValueError,'aliases'): install(target,30,root/'target')
            self.assertEqual(target.read_bytes(),b'preserved')

if __name__=='__main__': unittest.main()
