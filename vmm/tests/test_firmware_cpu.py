"""Execute original firmware bytes with the native partial interpreter."""
import hashlib
import json
import pathlib
import subprocess
import sys
import tempfile
import unittest

ROOT=pathlib.Path(__file__).resolve().parents[2]

class FirmwareCpu(unittest.TestCase):
    def flash_input(self):
        path=ROOT/'images/gumboz-stock-ap.bin'
        before=path.read_bytes()
        self.assertEqual(hashlib.sha256(before).hexdigest(),
                         '84af3e24d8220155ff398c5227f5fea9f934060f314df8c8210b5574fa5186ec')
        return path,before

    def test_invalid_flash_inputs(self):
        exe=str(ROOT/'vmm/build/firmware-cpu.exe')
        boot=str(ROOT/'images/gumboz-stock-bootblock.bin')
        self.assertEqual(subprocess.run([exe,boot],capture_output=True,timeout=10).returncode,1)
        with tempfile.TemporaryDirectory(prefix='cros-box-flash-input-') as directory:
            path=pathlib.Path(directory)/'invalid.bin'
            for size in (0,16777217):
                with path.open('wb') as f: f.truncate(size)
                p=subprocess.run([exe,boot,str(path)],capture_output=True,timeout=10)
                self.assertEqual(p.returncode,1)
                self.assertIn(b'AP flash must be exactly 16777216 bytes',p.stderr)
                self.assertNotIn(b'FIRMWARE_STATE',p.stdout)

    def test_original_s3_resume_entry(self):
        path=ROOT/'images/gumboz-stock-bootblock.bin'
        before=path.read_bytes()
        flash,flash_before=self.flash_input()
        self.assertEqual(hashlib.sha256(before).hexdigest(),
                         '39ec8f63fb484c7fa8e14269670ec9d81a187cd68d01bbe869e58289235d6369')
        p=subprocess.run([str(ROOT/'vmm/build/firmware-cpu.exe'),str(path),str(flash),'--test-s3-wake'],
                         capture_output=True,timeout=10)
        (ROOT/'logs/firmware-s3-entry.log').write_bytes(p.stdout+p.stderr)
        self.assertEqual(p.returncode,2,p.stderr)
        self.assertEqual(p.stdout.count(b'WRMSR c00110e0: 00000000020300ac'),1)
        self.assertIn(b'Host-triggered S3 test wake: restored IP=020300ac',p.stdout)
        self.assertIn(b'POST b0',p.stdout)
        self.assertEqual(p.stdout.count(b'POST a0'),2)
        self.assertEqual(p.stdout.count(b'POST a2'),2)
        self.assertIn(b'PM1 read address=fed80804 size=2 value=0c00',p.stdout)
        self.assertNotIn(b'Rejected WRMSR index=c00110e0',p.stdout)
        self.assertIn(b'WRMSR c0010058: 00000000f8000019',p.stdout)
        self.assertIn(b'CPUID 80000008: 00003030 00000000 00000000 00000000',p.stdout)
        self.assertIn(b'RDMSR c0010061: 0000000000000000',p.stdout)
        self.assertIn(b'RDMSR c0010064: 8000000000000828',p.stdout)
        self.assertIn(b'Watched firmware write IP=020344b4 address=0203b50c value=000003e8',p.stdout)
        self.assertIn(b'RDMSR 0000001b: 00000000fee00100',p.stdout)
        self.assertIn(b'Platform OUT port=0cd7 width=1 value=00000001',p.stdout)
        self.assertIn(b'Platform IN port=0cd7 width=1 value=00000000',p.stdout)
        for offset in (0x44,0x48,0x4c,0x60,0x90):
            self.assertIn(f'PCI config write address={0xf80a3000+offset:08x} size=4 value=00000000'.encode(),p.stdout)
        self.assertIn(b'Memory write rejected address=fed80901 size=1',p.stdout)
        self.assertIn(b'Stopped result=2 after 1832 steps IP=020351e9',p.stdout)
        state=json.loads(next(line.removeprefix(b'FIRMWARE_STATE ') for line in p.stdout.splitlines()
                              if line.startswith(b'FIRMWARE_STATE ')))
        self.assertEqual(state['pm1'],{'control':'0c00','status':'8000','sleep_type':0})
        self.assertEqual(state['mmio_conf_base'],'00000000f8000019')
        self.assertEqual(state['tsc_hz'],1000000000)
        self.assertEqual(state['apic_bar'],'00000000fee00100')
        self.assertEqual(state['lpc'],{'pm_index':7,'enabled':1,'decode':'00000000'})
        self.assertEqual(state['spi'],{'bar':'fec10002','rom_range2':'ffffff00','commands':0,'errors':0,'touched':True})
        self.assertIn(b'PCI config write address=f80a30a0 size=4 value=fec10000',p.stdout)
        self.assertIn(b'PCI config write address=f80a30a0 size=4 value=fec10002',p.stdout)
        self.assertIn(b'PCI config write address=f80a30b8 size=4 value=01800000',p.stdout)
        self.assertIn(b'SPI MMIO write address=fec10000 size=4 value=40c00000',p.stdout)
        self.assertIn(b'SPI MMIO write address=fec10022 size=2 value=00001000',p.stdout)
        self.assertIn(b'SPI MMIO write address=fec10020 size=2 value=00000001',p.stdout)
        self.assertEqual(state['pm_decode'],'00000b10')
        self.assertEqual(state['smbus'],{'timing':41,'host_status':0,'slave_status':0,'asf_status':0,'touched':True})
        for address,size,value in ((0xfed80300,4,0xb10),(0xfed80a0e,1,41),(0xfed80a00,1,255),(0xfed80a01,1,31),(0xfed80900,1,255)):
            self.assertIn(f'FCH MMIO write address={address:08x} size={size} value={value:08x}'.encode(),p.stdout)
        self.assertEqual(state['acpi_mmio_decode'],'00000002')
        self.assertIn(b'Platform OUT port=0cd7 width=1 value=00000002',p.stdout)
        self.assertEqual(state['rom_prefetch'],{'control':'01800000','host_reads':0,'usb_reads':0})
        self.assertEqual(path.read_bytes(),before)
        self.assertEqual(flash.read_bytes(),flash_before)

    def test_original_reset_reaches_protected_mode(self):
        subprocess.run([sys.executable,str(ROOT/'vmm/tools/extract_picasso_bootblock.py')],
                       check=True,capture_output=True,timeout=10)
        path=ROOT/'images/gumboz-stock-bootblock.bin'
        before=path.read_bytes()
        flash,flash_before=self.flash_input()
        self.assertEqual(hashlib.sha256(before).hexdigest(),
                         '39ec8f63fb484c7fa8e14269670ec9d81a187cd68d01bbe869e58289235d6369')
        p=subprocess.run([str(ROOT/'vmm/build/firmware-cpu.exe'),str(path),str(flash)],
                         capture_output=True,timeout=10)
        (ROOT/'logs/firmware-cpu.log').write_bytes(p.stdout+p.stderr)
        self.assertEqual(p.returncode,2,p.stderr)
        self.assertIn(b'POST 01',p.stdout);self.assertIn(b'POST 10',p.stdout)
        self.assertIn(b'POST a0',p.stdout)
        self.assertIn(b'POST a2',p.stdout)
        self.assertIn(b'CS=0008 base=00000000 limit=ffffffff db=1 CR0=00000011',p.stdout)
        self.assertIn(b'CPUID 80000000: 8000001f 68747541 444d4163 69746e65',p.stdout)
        self.assertIn(b'CPUID 80000008: 00003030 00000000 00000000 00000000',p.stdout)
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
        self.assertIn(b'WRMSR c00110e0: 00000000020300ac',p.stdout)
        self.assertIn(b'WRMSR c0010058: 00000000f8000019',p.stdout)
        self.assertIn(b'RDMSR c0010061: 0000000000000000',p.stdout)
        self.assertIn(b'RDMSR c0010064: 8000000000000828',p.stdout)
        self.assertIn(b'Watched firmware write IP=020344b4 address=0203b50c value=000003e8',p.stdout)
        self.assertIn(b'RDMSR 0000001b: 00000000fee00100',p.stdout)
        self.assertIn(b'Platform OUT port=0cd7 width=1 value=00000001',p.stdout)
        self.assertIn(b'Platform IN port=0cd7 width=1 value=00000000',p.stdout)
        for offset in (0x44,0x48,0x4c,0x60,0x90):
            self.assertIn(f'PCI config write address={0xf80a3000+offset:08x} size=4 value=00000000'.encode(),p.stdout)
        self.assertIn(b'Memory write rejected address=fed80901 size=1',p.stdout)
        self.assertIn(b'Stopped result=2 after 1326 steps IP=020351e9',p.stdout)
        self.assertIn(b'bytes=c64001',p.stdout)
        states=[line.removeprefix(b'FIRMWARE_STATE ') for line in p.stdout.splitlines()
                if line.startswith(b'FIRMWARE_STATE ')]
        self.assertEqual(len(states),1)
        state=json.loads(states[0])
        self.assertEqual(state['schema'],1)
        self.assertEqual(state['completed_steps'],1326)
        self.assertEqual(state['result'],2)
        self.assertFalse(state['replayable'])
        self.assertEqual(state['cpu']['ip'],'020351e9')
        self.assertEqual(state['cpu']['gpr']['ecx'],'00000000')
        self.assertEqual(state['tsc_hz'],1000000000)
        self.assertEqual(state['apic_bar'],'00000000fee00100')
        self.assertEqual(state['lpc'],{'pm_index':7,'enabled':1,'decode':'00000000'})
        self.assertEqual(state['spi'],{'bar':'fec10002','rom_range2':'ffffff00','commands':0,'errors':0,'touched':True})
        self.assertIn(b'PCI config write address=f80a30a0 size=4 value=fec10000',p.stdout)
        self.assertIn(b'PCI config write address=f80a30a0 size=4 value=fec10002',p.stdout)
        self.assertIn(b'PCI config write address=f80a30b8 size=4 value=01800000',p.stdout)
        self.assertIn(b'SPI MMIO write address=fec10000 size=4 value=40c00000',p.stdout)
        self.assertIn(b'SPI MMIO write address=fec10022 size=2 value=00001000',p.stdout)
        self.assertIn(b'SPI MMIO write address=fec10020 size=2 value=00000001',p.stdout)
        self.assertEqual(state['pm_decode'],'00000b10')
        self.assertEqual(state['smbus'],{'timing':41,'host_status':0,'slave_status':0,'asf_status':0,'touched':True})
        for address,size,value in ((0xfed80300,4,0xb10),(0xfed80a0e,1,41),(0xfed80a00,1,255),(0xfed80a01,1,31),(0xfed80900,1,255)):
            self.assertIn(f'FCH MMIO write address={address:08x} size={size} value={value:08x}'.encode(),p.stdout)
        self.assertEqual(state['acpi_mmio_decode'],'00000002')
        self.assertIn(b'Platform OUT port=0cd7 width=1 value=00000002',p.stdout)
        self.assertEqual(state['rom_prefetch'],{'control':'01800000','host_reads':0,'usb_reads':0})
        self.assertEqual(state['mmio_conf_base'],'00000000f8000019')
        self.assertEqual(state['cpu']['gpr']['edx'],'fed80300')
        self.assertEqual(state['cpu']['cr0'],'00000011')
        self.assertEqual(state['memory']['top_mem'],'0000000020000000')
        self.assertEqual(state['memory']['syscfg'],'00000000007c0000')
        self.assertEqual(state['memory']['def_type'],'0000000000000c00')
        self.assertEqual(len(state['memory']['fixed']),11)
        self.assertEqual(len(state['memory']['variable']),16)
        self.assertEqual(len(state['cpu']['segments']),6)
        self.assertEqual(len(state['cpu']['fp']),8)
        self.assertGreater(state['memory']['cache_valid_lines'],0)
        self.assertGreater(state['memory']['cache_dirty_lines'],0)
        report={'bootblock_sha256':hashlib.sha256(before).hexdigest(),'ap_flash_sha256':hashlib.sha256(flash_before).hexdigest(),'stop':state}
        (ROOT/'logs/firmware-stop-state.json').write_text(json.dumps(report,indent=2)+'\n')
        self.assertEqual(path.read_bytes(),before)
        self.assertEqual(flash.read_bytes(),flash_before)

if __name__=='__main__': unittest.main()
