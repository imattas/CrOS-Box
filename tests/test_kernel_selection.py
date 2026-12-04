import pathlib
import sys
import unittest
import io
import struct
import uuid
import zlib
import subprocess
import tempfile
from types import SimpleNamespace
from unittest.mock import patch
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'tools'))
import select_boot_kernel as selector
from select_boot_kernel import candidates, KERNEL_TYPE, select_kernel, ROOT
from boot_installed_tpm import selected_kernel_image

def part(index,priority,tries=0,successful=False,kind=KERNEL_TYPE):
    return {'index':index,'type_guid':kind,'attributes':priority<<48|tries<<52|int(successful)<<56}

def disk_fixture(overlap=False,duplicate=False,outside=False,bad_counterpart=False,
                 attrs=(1<<48|1<<56,1<<48|1<<56)):
    data=bytearray(128*512);entries=bytearray(512)
    for i,(start,end) in enumerate(((4,5),(5 if overlap else 6,7))):
        offset=i*128;entries[offset:offset+16]=uuid.UUID(KERNEL_TYPE).bytes_le
        entries[offset+16:offset+32]=uuid.UUID(int=1 if duplicate else i+1).bytes_le
        struct.pack_into('<QQQ',entries,offset+32,start,end,attrs[i])
    for current,other,table in ((1,127,2),(127,1,126)):
        header=bytearray(512);header[:8]=b'EFI PART'
        struct.pack_into('<IIII',header,8,0x10000,92,0,0)
        struct.pack_into('<QQQQ',header,24,current,126 if bad_counterpart and current==1 else other,5 if outside else 4,125)
        header[56:72]=uuid.UUID(int=100).bytes_le
        struct.pack_into('<QIII',header,72,table,4,128,zlib.crc32(entries))
        struct.pack_into('<I',header,16,zlib.crc32(header[:92]))
        data[current*512:(current+1)*512]=header
        data[table*512:(table+1)*512]=entries
    for sector in (4,6): struct.pack_into('<I',data,sector*512+72,5)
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

    def test_latest_zork_beta_installed_kernel_passes_signed_normal_mode_selection(self):
        # The latest locally available Zork recovery is 16883.23 Beta. Its
        # installed KERN-A is checked against the unchanged Gumboz AP firmware
        # package whose SHA-256 matches the official Zork 16868.29 Stable AP
        # package. This is a host-side verification/selection test, not firmware
        # execution or Verified Boot enforcement.
        disk=ROOT/'images/cros-box-zork-16883.23-beta-install.img'
        source=ROOT/'images/all-board-recoveries/zork/chromeos_16883.23.0_zork_recovery_beta-channel_ZorkMPKeys-v15.bin'
        current_ap=ROOT/'images/all-board-recovery-firmware/zork/16868.29.0/gumboz/ap.bin'
        self.assertEqual(selector._sha256(source),'711a5ab6d7aa936294b8f24a4e4d0072c2d2f654bc3510cef036e6e8b0ad9aec')
        self.assertEqual(selector._sha256(current_ap),'84af3e24d8220155ff398c5227f5fea9f934060f314df8c8210b5574fa5186ec')
        self.assertEqual(selector._sha256(ROOT/'images/gumboz-stock-ap.bin'),selector._sha256(current_ap))
        result=select_kernel(disk)
        self.assertEqual(result['partition']['name'],'KERN-A')
        self.assertEqual(result['evidence']['firmware_sha256'],'84af3e24d8220155ff398c5227f5fea9f934060f314df8c8210b5574fa5186ec')
        self.assertEqual(result['evidence']['kernel_partition_sha256'],'8486974cac61c3d6a4b12b097a36bc964b973a42a88e7d8caca5046d4fd0817e')
        self.assertEqual(result['evidence']['attempts'][0]['signature_returncode'],0)
        self.assertEqual(result['evidence']['keyblock_flags']&5,5)
        self.assertIn('root=/dev/dm-0',result['config'])
        self.assertIn('root_hexdigest=',result['config'])
        self.assertIn('init=/sbin/init',result['config'])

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
            with self.assertRaisesRegex(RuntimeError,'persistent private GPT'): select_kernel(disk)

    def test_verifier_operational_error_does_not_mark_trial_slot_bad(self):
        with tempfile.TemporaryDirectory() as temporary:
            source=pathlib.Path(temporary)/'source.img';state=pathlib.Path(temporary)/'state.img'
            source.write_bytes(disk_fixture(attrs=(1<<48|2<<52,1<<48|1<<56)).getvalue())
            original=source.read_bytes()
            with patch.object(selector,'firmware_inputs',return_value=(b'root',b'vblock',b'body')), \
                 patch.object(selector.subprocess,'run',return_value=SimpleNamespace(returncode=2,stdout=b'',stderr=b'input read failed')):
                with self.assertRaisesRegex(RuntimeError,'failed to execute normally'):
                    select_kernel(source,state)
            with state.open('rb') as stream:
                parts=selector.validated_partitions(stream,state.stat().st_size)
            self.assertEqual(parts[0]['attributes'],1<<48|2<<52)
            self.assertEqual(source.read_bytes(),original)

    def test_gpt_trial_updates_are_mirrored_and_persistent(self):
        with tempfile.TemporaryDirectory() as temporary:
            image=pathlib.Path(temporary)/'state.img'
            image.write_bytes(disk_fixture(attrs=(1<<48|2<<52,1<<48|1<<56)).getvalue())
            with image.open('rb') as stream:
                before=selector.validated_partitions(stream,image.stat().st_size)
            selector.update_entry_state(image,1,'try')
            with image.open('rb') as stream:
                after=selector.validated_partitions(stream,image.stat().st_size)
                primary=selector.read_at(stream,2*512,512)
                backup=selector.read_at(stream,126*512,512)
            self.assertEqual([p['attributes'] for p in before],[1<<48|2<<52,1<<48|1<<56])
            self.assertEqual(after[0]['attributes'],1<<48|1<<52)
            self.assertEqual(after[1]['attributes'],1<<48|1<<56)
            self.assertEqual(primary,backup)

    def test_trial_selection_persists_decrement_before_handoff(self):
        with tempfile.TemporaryDirectory() as temporary:
            source=pathlib.Path(temporary)/'source.img';state=pathlib.Path(temporary)/'state.img'
            source.write_bytes(disk_fixture(attrs=(1<<48|2<<52,1<<48|1<<56)).getvalue())
            original=source.read_bytes()
            with patch.object(selector,'firmware_inputs',return_value=(b'root',b'vblock',b'body')), \
                 patch.object(selector.subprocess,'run',return_value=SimpleNamespace(returncode=0,stdout=b'',stderr=b'')), \
                 patch.object(selector,'extract_kernel',return_value=(b'kernel','root=/dev/dm-0 init=/sbin/init root_hexdigest=x')):
                first=select_kernel(source,state)
                self.assertEqual(first['partition']['index'],1)
                self.assertEqual(first['evidence']['attempts'][0]['gpt_update']['attributes'],1<<48|1<<52)
                with state.open('rb') as stream: first_parts=selector.validated_partitions(stream,state.stat().st_size)
                self.assertEqual(first_parts[0]['attributes'],1<<48|1<<52)
                second=select_kernel(source,state)
                self.assertEqual(second['evidence']['attempts'][0]['gpt_update']['attributes'],0)
                with state.open('rb') as stream: second_parts=selector.validated_partitions(stream,state.stat().st_size)
                self.assertEqual(second_parts[0]['attributes'],0)
                third=select_kernel(source,state)
                self.assertEqual(third['partition']['index'],2)
            self.assertEqual(source.read_bytes(),original)

    def test_bad_signed_trial_is_persistently_invalidated_before_fallback(self):
        with tempfile.TemporaryDirectory() as temporary:
            source=pathlib.Path(temporary)/'source.img';state=pathlib.Path(temporary)/'state.img'
            source.write_bytes(disk_fixture(attrs=(2<<48|2<<52,1<<48|1<<56)).getvalue())
            original=source.read_bytes()
            with patch.object(selector,'firmware_inputs',return_value=(b'root',b'vblock',b'body')), \
                 patch.object(selector.subprocess,'run',side_effect=[SimpleNamespace(returncode=1,stdout=b'',stderr=b''),SimpleNamespace(returncode=0,stdout=b'',stderr=b'')]), \
                 patch.object(selector,'extract_kernel',return_value=(b'kernel','root=/dev/dm-0 init=/sbin/init root_hexdigest=x')):
                result=select_kernel(source,state)
            self.assertEqual(result['partition']['index'],2)
            self.assertEqual(result['evidence']['attempts'][0]['gpt_update']['attributes'],0)
            with state.open('rb') as stream: parts=selector.validated_partitions(stream,state.stat().st_size)
            self.assertEqual(parts[0]['attributes'],0)
            self.assertEqual(source.read_bytes(),original)

    def test_invalid_kernel_format_is_persistently_invalidated_before_fallback(self):
        with tempfile.TemporaryDirectory() as temporary:
            source=pathlib.Path(temporary)/'source.img';state=pathlib.Path(temporary)/'state.img'
            source.write_bytes(disk_fixture(attrs=(2<<48|2<<52,1<<48|1<<56)).getvalue())
            with patch.object(selector,'firmware_inputs',return_value=(b'root',b'vblock',b'body')), \
                 patch.object(selector.subprocess,'run',return_value=SimpleNamespace(returncode=0,stdout=b'',stderr=b'')), \
                 patch.object(selector,'extract_kernel',side_effect=[ValueError('invalid test keyblock'),(b'kernel','root=/dev/dm-0 init=/sbin/init root_hexdigest=x')]):
                result=select_kernel(source,state)
            self.assertEqual(result['partition']['index'],2)
            self.assertEqual(result['evidence']['attempts'][0]['gpt_update']['attributes'],0)
            with state.open('rb') as stream: parts=selector.validated_partitions(stream,state.stat().st_size)
            self.assertEqual(parts[0]['attributes'],0)

    def test_successful_slot_try_is_noop_before_handoff(self):
        with tempfile.TemporaryDirectory() as temporary:
            source=pathlib.Path(temporary)/'source.img';state=pathlib.Path(temporary)/'state.img'
            source.write_bytes(disk_fixture().getvalue())
            with patch.object(selector,'firmware_inputs',return_value=(b'root',b'vblock',b'body')), \
                 patch.object(selector.subprocess,'run',return_value=SimpleNamespace(returncode=0,stdout=b'',stderr=b'')), \
                 patch.object(selector,'extract_kernel',return_value=(b'kernel','root=/dev/dm-0 init=/sbin/init root_hexdigest=x')):
                result=select_kernel(source,state)
            self.assertNotIn('gpt_update',result['evidence']['attempts'][0])
            self.assertEqual(state.read_bytes(),source.read_bytes())

    def test_gpt_try_at_one_marks_bad_but_successful_slot_try_is_noop(self):
        with tempfile.TemporaryDirectory() as temporary:
            image=pathlib.Path(temporary)/'state.img'
            image.write_bytes(disk_fixture(attrs=(1<<48|1<<52,1<<48|1<<56)).getvalue())
            selector.update_entry_state(image,1,'try')
            selector.update_entry_state(image,1,'try')
            with image.open('rb') as stream:
                parts=selector.validated_partitions(stream,image.stat().st_size)
            self.assertEqual(parts[0]['attributes'],0)
            selector.update_entry_state(image,2,'try')
            with image.open('rb') as stream:
                parts=selector.validated_partitions(stream,image.stat().st_size)
            self.assertEqual(parts[1]['attributes'],1<<48|1<<56)

    def test_gpt_update_write_failure_is_explicit_and_source_unchanged(self):
        with tempfile.TemporaryDirectory() as temporary:
            source=pathlib.Path(temporary)/'source.img'
            source.write_bytes(disk_fixture(attrs=(1<<48|2<<52,1<<48|1<<56)).getvalue())
            private=pathlib.Path(temporary)/'private.img'
            selector.initialize_private_copy(source,private)
            source_before=source.read_bytes()
            original=selector._write_exact
            calls=[]
            def fail_second(stream,offset,data):
                calls.append(offset)
                if len(calls)==2: raise OSError('injected GPT write failure')
                return original(stream,offset,data)
            with patch.object(selector,'_write_exact',side_effect=fail_second):
                with self.assertRaisesRegex(OSError,'injected GPT write failure'):
                    selector.update_entry_state(private,1,'try')
            self.assertEqual(source.read_bytes(),source_before)

    def test_private_copy_is_source_identified_and_refuses_unmanaged_existing_file(self):
        with tempfile.TemporaryDirectory() as temporary:
            source=pathlib.Path(temporary)/'source.img';source.write_bytes(disk_fixture().getvalue())
            private=pathlib.Path(temporary)/'private.img'
            selector.initialize_private_copy(source,private)
            source_hash=__import__('hashlib').sha256(source.read_bytes()).digest()
            self.assertEqual(source.read_bytes(),disk_fixture().getvalue())
            self.assertEqual(private.read_bytes(),source.read_bytes())
            selector.initialize_private_copy(source,private)
            source.write_bytes(b'changed source')
            with self.assertRaisesRegex(ValueError,'source image changed'):
                selector.initialize_private_copy(source,private)
            self.assertNotEqual(source_hash,__import__('hashlib').sha256(source.read_bytes()).digest())

    def test_private_copy_refuses_unmanaged_existing_image(self):
        with tempfile.TemporaryDirectory() as temporary:
            source=pathlib.Path(temporary)/'source.img';source.write_bytes(disk_fixture().getvalue())
            private=pathlib.Path(temporary)/'private.img';private.write_bytes(source.read_bytes())
            with self.assertRaisesRegex(ValueError,'no source manifest'):
                selector.initialize_private_copy(source,private)

    def test_wrapper_rejects_mismatched_kernel_before_launch(self):
        with tempfile.TemporaryDirectory() as temporary:
            directory=pathlib.Path(temporary);image=directory/'wrong-kernel';image.write_bytes(b'wrong')
            prefix=directory/'boot';state=directory/'new-tpm'
            p=subprocess.run([sys.executable,str(ROOT/'tools/boot_installed_tpm.py'),
                '--disk',str(ROOT/'images/cros-box-fresh-20261117.img'),'--verified-gpt',
                '--kernel-file',str(image),'--create-tpm','--tpm-file',str(state),
                '--log-prefix',str(prefix),'--seconds','1'],capture_output=True,timeout=20)
            self.assertNotEqual(p.returncode,0)
            self.assertIn(b'differs from original partition',p.stderr)
            self.assertFalse(state.exists())
            self.assertFalse(pathlib.Path(str(prefix)+'.log').exists())

if __name__=='__main__': unittest.main()
