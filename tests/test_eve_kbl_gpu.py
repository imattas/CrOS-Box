"""Unmodified Eve i915 probe against the opt-in Kaby Lake PCI slice."""
import hashlib
import json
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]

class EveKblGpu(unittest.TestCase):
    def test_identity_and_unknown_ggc_stop(self):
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
                       b'KBL GPU PCI read offset=0xa size=2 value=0x300',
                       b'KBL GPU PCI read offset=0x50 size=2 value=0x0 unsupported',
                       b'I/O emulation failed: 0x4'):
            self.assertIn(marker,raw)
        self.assertNotIn(b'KBL GPU MMIO read',raw)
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
        # Native profile now stops at the unresolved GGC word before MMIO.
        self.assertEqual(p.returncode,1,raw[-5000:])
        for marker in (b'native PCI/display profile (PVINFO disabled)',
                       b'KBL host bridge PCI read offset=0x2 size=2 value=0x590c',
                       b'KBL GPU PCI read offset=0x0 size=2 value=0x8086',
                       b'KBL GPU PCI read offset=0x2 size=2 value=0x591e',
                       b'KBL GPU PCI read offset=0xa size=2 value=0x300',
                       b'KBL GPU PCI read offset=0x50 size=2 value=0x0 unsupported',
                       b'I/O emulation failed: 0x4'):
            self.assertIn(marker,raw)
        self.assertNotIn(b'KBL GPU MMIO read',raw)
        self.assertNotIn(b'graphical login',raw.lower())

    def test_inferred_profile_preserves_unknown_ggc_stop(self):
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
        self.assertEqual(p.returncode,1,raw[-5000:])
        for marker in (b'explicit inferred Eve GT2 topology (not raw fuse evidence)',
                       b'KBL GPU PCI read offset=0xa size=2 value=0x300',
                       b'KBL GPU PCI read offset=0x50 size=2 value=0x0 unsupported',
                       b'I/O emulation failed: 0x4'):
            self.assertIn(marker,raw)
        self.assertNotIn(b'KBL GPU MMIO read',raw)
        self.assertNotIn(b'graphical login',raw.lower())

if __name__=='__main__': unittest.main()
