"""Execute original firmware bytes with the native partial interpreter."""
import hashlib
import pathlib
import subprocess
import sys
import unittest

ROOT=pathlib.Path(__file__).resolve().parents[2]

class FirmwareCpu(unittest.TestCase):
    def test_original_reset_reaches_protected_mode(self):
        subprocess.run([sys.executable,str(ROOT/'vmm/tools/extract_picasso_bootblock.py')],
                       check=True,capture_output=True,timeout=10)
        path=ROOT/'images/gumboz-stock-bootblock.bin'
        before=path.read_bytes()
        self.assertEqual(hashlib.sha256(before).hexdigest(),
                         '39ec8f63fb484c7fa8e14269670ec9d81a187cd68d01bbe869e58289235d6369')
        p=subprocess.run([str(ROOT/'vmm/build/firmware-cpu.exe'),str(path)],
                         capture_output=True,timeout=10)
        (ROOT/'logs/firmware-cpu.log').write_bytes(p.stdout+p.stderr)
        self.assertEqual(p.returncode,2,p.stderr)
        self.assertIn(b'POST 01',p.stdout);self.assertIn(b'POST 10',p.stdout)
        self.assertIn(b'POST a0',p.stdout)
        self.assertIn(b'POST a2',p.stdout)
        self.assertIn(b'CS=0008 base=00000000 limit=ffffffff db=1',p.stdout)
        self.assertIn(b'CPUID 80000000: 8000001f 68747541 444d4163 69746e65',p.stdout)
        self.assertIn(b'CPUID 80000008: 00003030 00000007 00000000 00000000',p.stdout)
        self.assertIn(b'RDMSR 000000fe: 0000000000000508',p.stdout)
        self.assertIn(b'RDMSR c001001a: 0000000020000000',p.stdout)
        self.assertIn(b'RDMSR c0010010: 0000000000100000',p.stdout)
        self.assertIn(b'RDMSR 000002ff: 0000000000000000',p.stdout)
        self.assertIn(b'WRMSR c0010010: 0000000000180000',p.stdout)
        for index in range(0x200,0x210):
            self.assertIn(f'WRMSR {index:08x}: 0000000000000000'.encode(),p.stdout)
        self.assertIn(b'after 327 steps IP=0203178a',p.stdout)
        self.assertIn(b'bytes=ff7424',p.stdout)
        self.assertEqual(path.read_bytes(),before)

if __name__=='__main__': unittest.main()
