"""Original guest consumes a real loader E820 reservation; no GPU attached."""
import pathlib
import subprocess
import sys
import unittest

ROOT=pathlib.Path(__file__).resolve().parents[2]

class ReservedBoot(unittest.TestCase):
    def test_original_guest_reservation_and_login(self):
        prefix=ROOT/'logs/reserved-top-regression'
        result=subprocess.run([sys.executable,str(ROOT/'vmm/tools/boot_installed_tpm.py'),
            '--verified-gpt','--reserve-top-mib','72','--seconds','15',
            '--log-prefix',str(prefix)],capture_output=True,timeout=45)
        data=prefix.with_suffix('.log').read_bytes()
        self.assertEqual(result.returncode,0,result.stderr+data[-3000:])
        self.assertIn(b'BIOS-e820: [mem 0x000000001b800000-0x000000001fffffff] reserved',data)
        for marker in (b'device-mapper: verity: sha256',b'Run /sbin/init as init process',
                       b'TPM ready',b'localhost login:'):
            self.assertIn(marker,data)
        for marker in (b'Kernel panic',b'Unhandled guest exit',b'Fatal Cr50'):
            self.assertNotIn(marker,data)

    def test_invalid_cli_reservations(self):
        exe=str(ROOT/'vmm/build/cros-box.exe')
        for value in ('0','-1','+1','2048','4294967296','1junk',''):
            result=subprocess.run([exe,'--kernel','unused','--reserve-top-mib',value],
                                  capture_output=True,timeout=5)
            self.assertEqual(result.returncode,2)
            self.assertIn(b'Invalid top-of-RAM reservation',result.stderr)
        result=subprocess.run([exe,'--self-test','--reserve-top-mib','72'],capture_output=True,timeout=5)
        self.assertEqual(result.returncode,2)
        self.assertIn(b'requires diagnostic kernel boot',result.stderr)

if __name__=='__main__': unittest.main()
