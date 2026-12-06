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
from unittest.mock import Mock, patch
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'tools'))
import select_boot_kernel as selector
from select_boot_kernel import candidates, KERNEL_TYPE, select_kernel, ROOT
from boot_installed_tpm import selected_kernel_image

def part(index,priority,tries=0,successful=False,kind=KERNEL_TYPE):
    return {'index':index,'type_guid':kind,'attributes':priority<<48|tries<<52|int(successful)<<56}

def disk_fixture(overlap=False,duplicate=False,outside=False,bad_counterpart=False,
                 attrs=(1<<48|1<<56,1<<48|1<<56)):
    data=bytearray(128*512);entries=bytearray(512)
    for i,(row,(start,end)) in enumerate(zip((1,3),((4,5),(5 if overlap else 6,7)))):
        offset=row*128;entries[offset:offset+16]=uuid.UUID(KERNEL_TYPE).bytes_le
        entries[offset+16:offset+32]=uuid.UUID(int=1 if duplicate else i+1).bytes_le
        struct.pack_into('<QQQ',entries,offset+32,start,end,attrs[i])
        entries[offset+56:offset+68]=('KERN-A' if i==0 else 'KERN-B').encode('utf-16le')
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
    def test_gumboz_and_atlas_profile_bundles_bind_exact_ap_and_slot(self):
        self.assertTrue(callable(getattr(selector, 'firmware_profile_inputs', None)),
                        'profile-bound trust bundle loader is missing')
        gumboz = selector.firmware_profile_inputs('gumboz', 'A')
        atlas = selector.firmware_profile_inputs('atlas', 'B')
        self.assertEqual(len(gumboz), 3)
        self.assertEqual(len(atlas), 3)
        self.assertNotEqual(gumboz[0], atlas[0])
        self.assertNotEqual(gumboz[1], atlas[1])

    def test_trust_bundle_rejects_unpinned_ap_and_unknown_board(self):
        with tempfile.TemporaryDirectory() as temporary:
            wrong_ap = pathlib.Path(temporary) / 'wrong-ap.bin'
            wrong_ap.write_bytes(b'not the pinned AP')
            with self.assertRaisesRegex(ValueError, 'AP firmware hash'):
                selector.firmware_profile_inputs('atlas', 'B', wrong_ap)
        with self.assertRaisesRegex(ValueError, 'Unknown board profile'):
            selector.firmware_profile_inputs('not-a-board', 'A')

    def test_trust_bundle_rejects_missing_slot_area_and_duplicate_fmap_names(self):
        def make_ap(area_names, overlap=False):
            data = bytearray(8192)
            fmap = 128
            struct.pack_into('<BBQI32sH', data, fmap + 8, 1, 1,
                             0xff000000, len(data), b'FLASH', len(area_names))
            data[fmap:fmap + 8] = b'__FMAP__'
            gbb_offset = 4096
            struct.pack_into('<II', data, gbb_offset + 24, 32, 4)
            data[gbb_offset + 32:gbb_offset + 36] = b'root'
            offsets = {'GBB': gbb_offset, 'VBLOCK_B': 5120, 'FW_MAIN_B': 6144}
            if overlap:
                offsets['FW_MAIN_B'] = offsets['VBLOCK_B'] + 8
            for index, name in enumerate(area_names):
                struct.pack_into('<II32sH', data, fmap + 56 + index * 42,
                                 offsets[name], 64, name.encode().ljust(32, b'\0'), 0)
            return bytes(data)

        with tempfile.TemporaryDirectory() as temporary:
            ap_path = pathlib.Path(temporary) / 'ap.bin'
            cases = (
                (('GBB', 'VBLOCK_B'), False, 'missing FMAP areas: FW_MAIN_B'),
                (('GBB', 'VBLOCK_B', 'GBB'), False, 'Duplicate FMAP area: GBB'),
                (('GBB', 'VBLOCK_B', 'FW_MAIN_B'), True, '(?i)required FMAP areas overlap'),
            )
            for names, overlap, message in cases:
                with self.subTest(names=names, overlap=overlap):
                    data = make_ap(names, overlap)
                    ap_path.write_bytes(data)
                    config = {'ap_path': ap_path,
                              'ap_sha256': __import__('hashlib').sha256(data).hexdigest()}
                    with patch.dict(selector.FIRMWARE_PROFILES, {'fixture': config}):
                        with self.assertRaisesRegex(ValueError, message):
                            selector.firmware_profile_inputs('fixture', 'B')

    def test_kernel_slot_requires_consistent_chromeos_partition_identity(self):
        self.assertEqual(selector.kernel_slot({'name': 'KERN-A', 'index': 2}), 'A')
        self.assertEqual(selector.kernel_slot({'name': 'KERN-B', 'index': 4}), 'B')
        with self.assertRaisesRegex(ValueError, 'name and GPT index disagree'):
            selector.kernel_slot({'name': 'KERN-A', 'index': 4})
        with self.assertRaisesRegex(ValueError, 'name and GPT index disagree'):
            selector.kernel_slot({'name': 'KERN-A', 'index': 3})
        self.assertEqual(selector.kernel_slot({'name': 'ROOT-A', 'index': 2}), 'A')
        with self.assertRaisesRegex(ValueError, 'Cannot determine'):
            selector.kernel_slot({'name': 'ROOT-A', 'index': 3})

    def test_selector_rejects_gumboz_disk_with_atlas_trust_profile(self):
        disk = ROOT/'images/cros-box-zork-16883.23-beta-install.img'
        before = disk.stat()
        with self.assertRaisesRegex(RuntimeError, 'No eligible kernel passed'):
            select_kernel(disk, profile='atlas')
        after = disk.stat()
        self.assertEqual((after.st_size, after.st_mtime_ns), (before.st_size, before.st_mtime_ns))

    def test_selector_pairs_kern_b_with_atlas_slot_b_firmware(self):
        with tempfile.TemporaryDirectory() as temporary:
            source = pathlib.Path(temporary) / 'disk.img'
            source.write_bytes(disk_fixture().getvalue())
            kernel = bytearray(512)
            struct.pack_into('<I', kernel, 72, 5)
            partition = {'index': 4, 'name': 'KERN-B', 'start': 20, 'sectors': 1,
                         'attributes': 1 << 56}
            firmware = Mock(return_value=(b'root', b'vblock-b', b'fw-b'))
            original_read = selector.read_at
            def read_kernel(stream, offset, count):
                if offset == partition['start'] * 512:
                    return bytes(kernel)
                return original_read(stream, offset, count)
            with patch.object(selector, 'candidates', return_value=[partition]), \
                 patch.object(selector, 'firmware_inputs', firmware), \
                 patch.object(selector, 'read_at', side_effect=read_kernel), \
                 patch.object(selector.subprocess, 'run',
                              return_value=SimpleNamespace(returncode=0, stdout=b'', stderr=b'')), \
                 patch.object(selector, 'extract_kernel',
                              return_value=(b'kernel', 'root=/dev/dm-0 init=/sbin/init root_hexdigest=x')):
                result = select_kernel(source, profile='atlas')
            firmware.assert_called_once_with('atlas', 'B')
            self.assertEqual(result['evidence']['board_profile'], 'atlas')
            self.assertEqual(result['evidence']['firmware_slot'], 'B')

    def test_large_kernel_partition_uses_bounded_prefix_and_records_scope(self):
        with tempfile.TemporaryDirectory() as temporary:
            source=pathlib.Path(temporary)/'large-kern.img'
            source.write_bytes(disk_fixture().getvalue())
            partition={'index':2,'name':'KERN-A','type_guid':KERNEL_TYPE,'start':4,
                       'sectors':8,'attributes':1<<48|1<<56}
            limit=1024
            prefix=bytearray(limit);struct.pack_into('<I',prefix,72,5)
            original_read=selector.read_at
            read_sizes=[]
            verifier_inputs=[]
            def bounded_read(stream,offset,count):
                if offset==partition['start']*512:
                    read_sizes.append(count)
                    return bytes(prefix[:count])
                return original_read(stream,offset,count)
            def inspect_verifier(argv,**kwargs):
                verifier_inputs.append(pathlib.Path(argv[4]).read_bytes())
                return SimpleNamespace(returncode=0,stdout=b'',stderr=b'')
            with patch.object(selector,'KERNEL_VERIFIER_INPUT_LIMIT',limit), \
                 patch.object(selector,'candidates',return_value=[partition]), \
                 patch.object(selector,'firmware_inputs',return_value=(b'root',b'vblock',b'body')), \
                 patch.object(selector,'read_at',side_effect=bounded_read), \
                 patch.object(selector.subprocess,'run',side_effect=inspect_verifier), \
                 patch.object(selector,'extract_kernel',return_value=(b'kernel','root=/dev/dm-0 init=/sbin/init root_hexdigest=x')):
                result=select_kernel(source)
            attempt=result['evidence']['attempts'][0]
            self.assertEqual(read_sizes,[limit])
            self.assertEqual(attempt['kernel_partition_bytes'],8*512)
            self.assertEqual(attempt['kernel_bytes_supplied_to_verifier'],limit)
            expected=__import__('hashlib').sha256(prefix).hexdigest()
            self.assertEqual(attempt['kernel_verification_prefix_sha256'],expected)
            self.assertEqual(result['evidence']['kernel_partition_bytes'],8*512)
            self.assertEqual(result['evidence']['kernel_bytes_supplied_to_verifier'],limit)
            self.assertEqual(result['evidence']['kernel_verification_prefix_sha256'],expected)
            self.assertNotIn('kernel_partition_sha256',result['evidence'])
            self.assertEqual(verifier_inputs,[bytes(prefix)])

    def test_large_kernel_rejected_when_signed_body_exceeds_supplied_prefix(self):
        with tempfile.TemporaryDirectory() as temporary:
            source=pathlib.Path(temporary)/'large-kern.img'
            source.write_bytes(disk_fixture().getvalue())
            partition={'index':2,'name':'KERN-A','type_guid':KERNEL_TYPE,'start':4,
                       'sectors':8,'attributes':1<<48|1<<56}
            limit=1024
            prefix=bytearray(limit);struct.pack_into('<I',prefix,72,5)
            original_read=selector.read_at
            def bounded_read(stream,offset,count):
                if offset==partition['start']*512: return bytes(prefix[:count])
                return original_read(stream,offset,count)
            with patch.object(selector,'KERNEL_VERIFIER_INPUT_LIMIT',limit), \
                 patch.object(selector,'candidates',return_value=[partition]), \
                 patch.object(selector,'firmware_inputs',return_value=(b'root',b'vblock',b'body')), \
                 patch.object(selector,'read_at',side_effect=bounded_read), \
                 patch.object(selector.subprocess,'run',return_value=SimpleNamespace(
                     returncode=1,stdout=b'',stderr=b'signed body exceeds input')):
                with self.assertRaisesRegex(RuntimeError,'No eligible kernel passed'):
                    select_kernel(source)

    def test_large_trial_kernel_does_not_update_source_without_state_copy(self):
        with tempfile.TemporaryDirectory() as temporary:
            source=pathlib.Path(temporary)/'large-trial.img'
            source.write_bytes(disk_fixture(attrs=(1<<48|1<<52,1<<48|1<<56)).getvalue())
            original=source.read_bytes();original_stat=source.stat()
            partition={'index':2,'name':'KERN-A','type_guid':KERNEL_TYPE,'start':4,
                       'sectors':8,'attributes':1<<48|1<<52}
            prefix=bytearray(1024);struct.pack_into('<I',prefix,72,5)
            original_read=selector.read_at
            def bounded_read(stream,offset,count):
                if offset==partition['start']*512: return bytes(prefix[:count])
                return original_read(stream,offset,count)
            with patch.object(selector,'KERNEL_VERIFIER_INPUT_LIMIT',1024), \
                 patch.object(selector,'candidates',return_value=[partition]), \
                 patch.object(selector,'firmware_inputs',return_value=(b'root',b'vblock',b'body')), \
                 patch.object(selector,'read_at',side_effect=bounded_read), \
                 patch.object(selector.subprocess,'run',return_value=SimpleNamespace(returncode=0,stdout=b'',stderr=b'')), \
                 patch.object(selector,'extract_kernel',return_value=(b'kernel','root=/dev/dm-0 init=/sbin/init root_hexdigest=x')):
                with self.assertRaisesRegex(RuntimeError,'persistent private GPT state copy'):
                    select_kernel(source)
            self.assertEqual(source.read_bytes(),original)
            self.assertEqual(source.stat().st_mtime_ns,original_stat.st_mtime_ns)
            self.assertFalse(pathlib.Path(str(source)+'.cros-box-state.json').exists())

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
            selector.update_entry_state(image,2,'try')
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
                self.assertEqual(first['partition']['index'],2)
                self.assertEqual(first['evidence']['attempts'][0]['gpt_update']['attributes'],1<<48|1<<52)
                with state.open('rb') as stream: first_parts=selector.validated_partitions(stream,state.stat().st_size)
                self.assertEqual(first_parts[0]['attributes'],1<<48|1<<52)
                second=select_kernel(source,state)
                self.assertEqual(second['evidence']['attempts'][0]['gpt_update']['attributes'],0)
                with state.open('rb') as stream: second_parts=selector.validated_partitions(stream,state.stat().st_size)
                self.assertEqual(second_parts[0]['attributes'],0)
                third=select_kernel(source,state)
                self.assertEqual(third['partition']['index'],4)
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
            self.assertEqual(result['partition']['index'],4)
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
            self.assertEqual(result['partition']['index'],4)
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
            selector.update_entry_state(image,2,'try')
            selector.update_entry_state(image,2,'try')
            with image.open('rb') as stream:
                parts=selector.validated_partitions(stream,image.stat().st_size)
            self.assertEqual(parts[0]['attributes'],0)
            selector.update_entry_state(image,4,'try')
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
                    selector.update_entry_state(private,2,'try')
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
