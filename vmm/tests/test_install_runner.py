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
