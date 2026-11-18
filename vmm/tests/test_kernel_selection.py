import pathlib
import sys
import unittest
import io
import struct
import uuid
import zlib
import subprocess
import tempfile
from unittest.mock import patch
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'tools'))
import select_boot_kernel as selector
from select_boot_kernel import candidates, KERNEL_TYPE, select_kernel, ROOT
from boot_installed_tpm import selected_kernel_image

def part(index,priority,tries=0,successful=False,kind=KERNEL_TYPE):
    return {'index':index,'type_guid':kind,'attributes':priority<<48|tries<<52|int(successful)<<56}

def disk_fixture(overlap=False,duplicate=False,outside=False,bad_counterpart=False):
    data=bytearray(128*512);entries=bytearray(512)
    for i,(start,end) in enumerate(((4,5),(5 if overlap else 6,7))):
        offset=i*128;entries[offset:offset+16]=uuid.UUID(KERNEL_TYPE).bytes_le
        entries[offset+16:offset+32]=uuid.UUID(int=1 if duplicate else i+1).bytes_le
        struct.pack_into('<QQQ',entries,offset+32,start,end,1<<48|1<<56)
    for current,other,table in ((1,127,2),(127,1,126)):
        header=bytearray(512);header[:8]=b'EFI PART'
        struct.pack_into('<IIII',header,8,0x10000,92,0,0)
        struct.pack_into('<QQQQ',header,24,current,126 if bad_counterpart and current==1 else other,5 if outside else 4,125)
        header[56:72]=uuid.UUID(int=100).bytes_le
        struct.pack_into('<QIII',header,72,table,4,128,zlib.crc32(entries))
        struct.pack_into('<I',header,16,zlib.crc32(header[:92]))
        data[current*512:(current+1)*512]=header
        data[table*512:(table+1)*512]=entries
    return io.BytesIO(data)

class KernelSelection(unittest.TestCase):
    def test_selected_bytes_live_until_launch_scope_exits(self):
        with tempfile.TemporaryDirectory() as temporary:
            asserted=pathlib.Path(temporary)/'asserted';asserted.write_bytes(b'selected bytes')
            with selected_kernel_image(b'selected bytes',asserted) as image:
                self.assertNotEqual(image,asserted)
                asserted.write_bytes(b'changed after check')
                self.assertEqual(image.read_bytes(),b'selected bytes')
            self.assertFalse(image.exists())
            with self.assertRaisesRegex(RuntimeError,'differs'):
                with selected_kernel_image(b'selected bytes',asserted): self.fail('Mismatch accepted')

    def test_selected_image_cleanup_on_launch_failure(self):
        with self.assertRaisesRegex(RuntimeError,'launch failed'):
            with selected_kernel_image(b'selected bytes') as image:
                self.assertEqual(image.read_bytes(),b'selected bytes')
                raise RuntimeError('launch failed')
        self.assertFalse(image.exists())
    def test_gpt_cross_checks(self):
        self.assertEqual(len(selector.validated_partitions(disk_fixture(),128*512)),2)
        for option in ('overlap','duplicate','outside','bad_counterpart'):
            with self.subTest(option=option):
                with self.assertRaises(ValueError): selector.validated_partitions(disk_fixture(**{option:True}),128*512)
    def test_priority_eligibility_and_ties(self):
        entries=[part(4,2,1),part(2,2,0,True),part(6,15,0),part(8,0,15),part(10,15,15,kind='other')]
        self.assertEqual([p['index'] for p in candidates(entries)],[2,4])

    def test_original_selected_kernel(self):
        result=select_kernel(ROOT/'images/cros-box-fresh-20261117.img')
        self.assertEqual(result['partition']['name'],'KERN-A')
        self.assertIn('root=/dev/dm-0',result['config'])
        self.assertIn('init=/sbin/init',result['config'])
        self.assertEqual(result['evidence']['attempts'][0]['signature_returncode'],0)

    def test_corrupt_copy_rejected_and_lower_priority_fallback(self):
        disk=ROOT/'images/cros-box-fresh-20261117.img'
        with disk.open('rb') as stream:
            parts=selector.gpt(stream,disk.stat().st_size,1)
        a=next(p.copy() for p in parts if p['name']=='KERN-A')
        b=next(p.copy() for p in parts if p['name']=='KERN-B')
        a['attributes']=2<<48|1<<56;b['attributes']=1<<48|1<<56
        original_read=selector.read_at
        def corrupt(stream,offset,count):
            data=original_read(stream,offset,count)
            if offset==a['start']*512:
                data=bytearray(data);data[0x10080]^=1;data=bytes(data)
            return data
        # Synthetic metadata and private read copy only; original disk is read-only.
        with patch.object(selector,'candidates',return_value=[a]), patch.object(selector,'read_at',side_effect=corrupt):
            with self.assertRaisesRegex(RuntimeError,'No eligible'): select_kernel(disk)
        with patch.object(selector,'candidates',return_value=[a,b]), patch.object(selector,'read_at',side_effect=corrupt):
            result=select_kernel(disk)
        self.assertEqual(result['partition']['name'],'KERN-B')
        self.assertEqual([a['signature_returncode'] for a in result['evidence']['attempts']],[1,0])

    def test_trial_requires_persistent_update(self):
        disk=ROOT/'images/cros-box-fresh-20261117.img'
        with disk.open('rb') as stream:
            a=next(p for p in selector.gpt(stream,disk.stat().st_size,1) if p['name']=='KERN-A')
        a['attributes']=1<<48|1<<52
        with patch.object(selector,'candidates',return_value=[a]):
            with self.assertRaisesRegex(RuntimeError,'persistent retry'): select_kernel(disk)

    def test_wrapper_rejects_mismatched_kernel_before_launch(self):
        with tempfile.TemporaryDirectory() as temporary:
            directory=pathlib.Path(temporary);image=directory/'wrong-kernel';image.write_bytes(b'wrong')
            prefix=directory/'boot';state=directory/'new-tpm'
            p=subprocess.run([sys.executable,str(ROOT/'vmm/tools/boot_installed_tpm.py'),
                '--disk',str(ROOT/'images/cros-box-fresh-20261117.img'),'--verified-gpt',
                '--kernel-file',str(image),'--create-tpm','--tpm-file',str(state),
                '--log-prefix',str(prefix),'--seconds','1'],capture_output=True,timeout=20)
            self.assertNotEqual(p.returncode,0)
            self.assertIn(b'differs from original partition',p.stderr)
            self.assertFalse(state.exists())
            self.assertFalse(pathlib.Path(str(prefix)+'.log').exists())

if __name__=='__main__': unittest.main()
