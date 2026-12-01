"""Original Eve diagnostic DRM initialization and modetest; no visible desktop."""
import hashlib
import json
import re
from pathlib import Path
import subprocess
import unittest
ROOT = Path(__file__).resolve().parents[2]
def digest(p):
    with p.open('rb') as f: return hashlib.file_digest(f,'sha256').hexdigest()
class EveVirtio2d(unittest.TestCase):
    def test_cli_scope(self):
        for args in ([],['--probe'],['--self-test'],['--kernel','missing','--virtio-gpu-probe'],['--kernel','missing','--gpu-probe']):
            p=subprocess.run([str(ROOT/'vmm/build/cros-box.exe'),'--virtio-gpu-2d',*args],capture_output=True,timeout=5)
            self.assertEqual(p.returncode,2)
            self.assertIn(b'VirtIO GPU probe requires a kernel boot',p.stderr)
    def test_original_driver(self):
        original=json.loads((ROOT/'docs/eve-virtio-driver-evidence.json').read_text())['driver_probe']
        c=original['command'].copy();c[c.index('--virtio-gpu-probe')]='--virtio-gpu-2d'
        c[0]=str(ROOT/'vmm/build/cros-box.exe')
        c[c.index('--kernel')+1]=str(ROOT/'images/eve-kern-b-vmlinuz')
        c[c.index('--disk')+1]=str(ROOT/'images/chromeos_15886.44.0_eve_recovery_stable-channel_mp-v5.bin')
        a=c.index('--append')+1
        mode_test=("connector=$(/usr/bin/modetest -M virtio_gpu -c | awk '$3 ~ /^connected$/ {print $1; exit}'); "
                   "echo CONNECTOR_ID=$connector; { printf '\\n' | /usr/bin/modetest -M virtio_gpu "
                   "-s ${connector}:1024x768; echo MODETEST_RC=$?; } | while read line; do echo $line; done; ")
        c[a]=c[a].replace(' init=/bin/sh',' printk.devkmsg=on init=/bin/sh').replace('sleep 60',
            'ls /dev/dri; ls /sys/class/drm; '+mode_test+
            'grep virtio /proc/interrupts; cat /sys/class/drm/card0-Virtual-1/status; sleep 60')
        image=Path(c[c.index('--disk')+1]);kernel=Path(c[c.index('--kernel')+1])
        before=(digest(image),digest(kernel));self.assertEqual(before,(original['image_sha256'],original['kernel_sha256']))
        p=subprocess.run(c,capture_output=True,timeout=40,cwd=ROOT);raw=p.stdout+p.stderr
        (ROOT/'logs/eve-virtio-2d.log').write_bytes(raw)
        (ROOT/'logs/eve-virtio-2d.json').write_text(json.dumps(dict(scope=__doc__,command=c,exit_code=p.returncode,image_sha256=before[0],kernel_sha256=before[1],executable_sha256=digest(Path(c[0])),log_sha256=hashlib.sha256(raw).hexdigest()),indent=2)+'\n')
        self.assertEqual(p.returncode,0,raw[-6000:])
        for marker in (b'[drm] Initialized virtio_gpu',b'MODPROBE_RC=0',b'card0',b'renderD128',
                       b'setting mode 1024x768-',b'MODETEST_RC=0',b'Guest execution stopped at time limit'):
            self.assertIn(marker,raw)
        for marker in (b'Kernel panic',b'GPU command rejected',b'MMIO emulation failed',b'Run /sbin/init as init process',b'write error',b'EDID is invalid',b'EDID has major version'):
            self.assertNotIn(marker,raw)
        irq=re.search(rb'10:\s+(\d+)\s+[^\r\n]*virtio0',raw)
        self.assertIsNotNone(irq,raw[-6000:]);self.assertGreater(int(irq.group(1)),1)
        for opcode in range(0x100,0x108):
            self.assertIn(f'VirtIO GPU completed queue=0 opcode=0x{opcode:x}'.encode(),raw)
        self.assertIn(b'VirtIO GPU completed queue=0 opcode=0x10a',raw)
        self.assertIn(b'GPA=0xd2000200 size=1 value=0x1',raw)
        self.assertEqual(before,(digest(image),digest(kernel)))
if __name__=='__main__': unittest.main()
