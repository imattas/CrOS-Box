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
        self.assertIn(b'CS=0008 base=00000000 limit=ffffffff db=1 CR0=00000011',p.stdout)
        self.assertIn(b'CPUID 80000000: 8000001f 68747541 444d4163 69746e65',p.stdout)
        self.assertIn(b'CPUID 80000008: 00003030 00000007 00000000 00000000',p.stdout)
        self.assertIn(b'RDMSR 000000fe: 0000000000000508',p.stdout)
        self.assertIn(b'RDMSR c001001a: 0000000020000000',p.stdout)
        self.assertIn(b'RDMSR c0010010: 0000000000100000',p.stdout)
        self.assertIn(b'RDMSR 000002ff: 0000000000000000',p.stdout)
        self.assertIn(b'WRMSR c0010010: 0000000000180000',p.stdout)
        for index in range(0x200,0x210):
            self.assertIn(f'WRMSR {index:08x}: 0000000000000000'.encode(),p.stdout)
        self.assertIn(b'WRMSR 00000200: 0000000000000006',p.stdout)
        self.assertIn(b'WRMSR 00000201: 0000ffffe0000800',p.stdout)
        self.assertIn(b'WRMSR 00000202: 00000000ff000005',p.stdout)
        self.assertIn(b'WRMSR 00000203: 0000ffffff000800',p.stdout)
        for index in (0x250,0x258,*range(0x268,0x270)):
            self.assertIn(f'WRMSR {index:08x}: 1e1e1e1e1e1e1e1e'.encode(),p.stdout)
        self.assertIn(b'WRMSR 00000259: 0000000000000000',p.stdout)
        self.assertIn(b'WRMSR 000002ff: 0000000000000c00',p.stdout)
        self.assertIn(b'WRMSR c0010010: 00000000007c0000',p.stdout)
        self.assertIn(b'PM1 read address=fed80804 size=2 value=0000',p.stdout)
        self.assertNotIn(b'Memory read rejected address=fed80804',p.stdout)
        self.assertIn(b'Rejected WRMSR index=c00110e0 value=00000000020300ac',p.stdout)
        self.assertIn(b'Stopped result=1 after 545 steps IP=02034403',p.stdout)
        self.assertIn(b'bytes=0f3083',p.stdout)
        self.assertEqual(path.read_bytes(),before)

if __name__=='__main__': unittest.main()
