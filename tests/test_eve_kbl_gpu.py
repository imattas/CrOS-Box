"""Unmodified Eve i915 probe against the opt-in Kaby Lake PCI slice."""
import hashlib
import json
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]

class EveKblGpu(unittest.TestCase):
    def test_identity_and_pvinfo_boundary(self):
        meta=json.loads((ROOT/'docs/eve-installed-kernel-diagnostic.json').read_text())
        image=ROOT/'images/chromeos_15886.44.0_eve_recovery_stable-channel_mp-v5.bin'
        kernel=ROOT/'images/eve-kern-b-vmlinuz'
        def sha(p):
            with p.open('rb') as stream:
                return hashlib.file_digest(stream, 'sha256').hexdigest()
        self.assertEqual(sha(image),meta['image_sha256']);self.assertEqual(sha(kernel),meta['kernel_sha256'])
        append=meta['command'][meta['command'].index('--append') + 1]
        command=[str(ROOT/'build/cros-box.exe'),'--kernel',str(kernel),'--disk',str(image),
                 '--append',append,'--amd-conservative-cpu','--kbl-gpu-probe','--run-seconds','20']
        p=subprocess.run(command,capture_output=True,timeout=40,cwd=ROOT)
        raw=p.stdout+p.stderr
        (ROOT/'logs/eve-kbl-gpu-probe.log').write_bytes(raw)
        (ROOT/'logs/eve-kbl-gpu-probe.json').write_text(json.dumps({
            'command':command,'exit_code':p.returncode,'image_sha256':sha(image),
            'kernel_sha256':sha(kernel),'log_sha256':hashlib.sha256(raw).hexdigest()},indent=2)+'\n')
        self.assertEqual(p.returncode,1,raw[-5000:])
        for marker in (b'Experimental Kaby Lake GPU 00:02.0 8086:591e rev 02',
                       b'KBL host bridge PCI read offset=0x2 size=2 value=0x590c',
                       b'KBL GPU PCI read offset=0x0 size=2 value=0x8086',
                       b'KBL GPU PCI read offset=0x2 size=2 value=0x591e',
                       b'KBL GPU PCI read offset=0x8 size=4 value=0x3000002',
                       b'KBL GPU MMIO read GPA=0xd0078000 size=8 value=0x4776544776544776',
                       b'KBL GPU MMIO read GPA=0xd0078008 size=2 value=0x1',
                       b'KBL GPU MMIO read GPA=0xd0078010 size=4 value=0x1c',
                       b'KBL GPU MMIO read GPA=0xd0042300 size=4 value=0x0',
                       b'KBL GPU MMIO read GPA=0xd0009120 size=4 value=0x0 unsupported',
                       b'MMIO emulation failed at GPA 0xd0009120: 0x8'):
            self.assertIn(marker,raw)
        self.assertNotIn(b'graphical login',raw.lower())

    def test_native_profile_uses_reserved_mmio_semantics(self):
        meta=json.loads((ROOT/'docs/eve-installed-kernel-diagnostic.json').read_text())
        image=ROOT/'images/chromeos_15886.44.0_eve_recovery_stable-channel_mp-v5.bin'
        kernel=ROOT/'images/eve-kern-b-vmlinuz'
        append=meta['command'][meta['command'].index('--append') + 1]
        command=[str(ROOT/'build/cros-box.exe'),'--kernel',str(kernel),'--disk',str(image),
                 '--append',append,'--amd-conservative-cpu','--kbl-gpu-native','--run-seconds','3']
        p=subprocess.run(command,capture_output=True,timeout=40,cwd=ROOT)
        raw=p.stdout+p.stderr
        (ROOT/'logs/eve-kbl-gpu-native-probe.log').write_bytes(raw)
        # Forcewake now follows the pinned GVT immediate-ack contract, so the
        # unmodified guest reaches the explicit Eve fuse boundary instead of
        # spinning on an unready acknowledgement register.
        self.assertEqual(p.returncode,1,raw[-5000:])
        for marker in (b'native PCI/display profile (PVINFO disabled)',
                       b'KBL host bridge PCI read offset=0x2 size=2 value=0x590c',
                       b'KBL GPU PCI read offset=0x0 size=2 value=0x8086',
                       b'KBL GPU PCI read offset=0x2 size=2 value=0x591e',
                       b'KBL GPU MMIO read GPA=0xd0078000 size=8 value=0x0',
                       b'KBL GPU MMIO write GPA=0xd000a278 size=4 value=0xffff0000',
                       b'KBL GPU MMIO read GPA=0xd0042300 size=4 value=0x0',
                       b'KBL GPU MMIO read GPA=0xd0130044 size=4 value=0x0',
                       b'KBL GPU MMIO read GPA=0xd0130044 size=4 value=0x1',
                       b'KBL GPU MMIO read GPA=0xd0009120 size=4 value=0x0 unsupported',
                       b'MMIO emulation failed at GPA 0xd0009120: 0x8'):
            self.assertIn(marker,raw)
        self.assertNotIn(b'MMIO emulation failed at GPA 0xd0078000',raw)
        self.assertNotIn(b'graphical login',raw.lower())

    def test_inferred_profile_reaches_reset_loop_without_unknown_mmio(self):
        meta=json.loads((ROOT/'docs/eve-installed-kernel-diagnostic.json').read_text())
        image=ROOT/'images/chromeos_15886.44.0_eve_recovery_stable-channel_mp-v5.bin'
        kernel=ROOT/'images/eve-kern-b-vmlinuz'
        append=meta['command'][meta['command'].index('--append') + 1]
        command=[str(ROOT/'build/cros-box.exe'),'--kernel',str(kernel),'--disk',str(image),
                 '--append',append,'--amd-conservative-cpu','--kbl-gpu-eve-inferred',
                 '--run-seconds','3']
        p=subprocess.run(command,capture_output=True,timeout=20,cwd=ROOT)
        raw=p.stdout+p.stderr
        (ROOT/'logs/eve-kbl-gpu-inferred-probe.log').write_bytes(raw)
        self.assertEqual(p.returncode,0,raw[-5000:])
        for marker in (b'explicit inferred Eve GT2 topology (not raw fuse evidence)',
                       b'KBL GPU MMIO read GPA=0xd0009120 size=4 value=0x2000000',
                       b'KBL GPU MMIO read GPA=0xd0004094 size=4 value=0x0',
                       b'KBL GPU MMIO write GPA=0xd000941c size=4 value=0x1',
                       b'Guest execution stopped at time limit'):
            self.assertIn(marker,raw)
        self.assertNotIn(b'MMIO emulation failed',raw)
        self.assertNotIn(b'graphical login',raw.lower())

if __name__=='__main__': unittest.main()
