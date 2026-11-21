"""Original Eve configuration selection using the attached ROM's actual RO identity."""
import hashlib,json,subprocess,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
def sha(p):
    with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
class Identity(unittest.TestCase):
    def test_scope(self):
        for flags in ([],['--kernel','missing'],['--kernel','missing','--virtio-gpu-2d'],['--self-test']):
            p=subprocess.run([str(ROOT/'vmm/build/cros-box.exe'),'--eve-userspace-profile',*flags],capture_output=True,timeout=5)
            self.assertEqual(p.returncode,2)
            self.assertIn(b'Eve userspace profile requires',p.stderr)
    def test_original_identity(self):
        r=json.loads((ROOT/'docs/virtio-control-evidence.json').read_text())['original_guest_modeset_regression']
        c=r['command'].copy();c[0]=str(ROOT/'vmm/build/cros-box.exe')
        for flag in ('--kernel','--disk'):c[c.index(flag)+1]=str(ROOT/'images'/Path(c[c.index(flag)+1]).name)
        a=c.index('--append')+1
        script=('exec >/dev/kmsg 2>&1; mount -t proc proc /proc; mount -t sysfs sysfs /sys; '
                'mount -t tmpfs tmpfs /run; crossystem ro_fwid; crossystem fwid; '
                '/usr/bin/crosid -v; echo CROSID_RC=$?; /usr/sbin/cros_config_setup; echo CONFIG_SETUP_RC=$?; '
                '/usr/bin/cros_config / name; echo CONFIG_READ_RC=$?; sleep 60')
        c[a]=c[a].split('init=/bin/sh')[0]+'init=/bin/sh -- -c "'+script+'"'
        c[c.index('--run-seconds')+1]='12';c+=['--eve-userspace-profile','--flash-readonly',str(ROOT/'images/eve-stock-ap.bin')]
        sources=[Path(c[c.index(flag)+1]) for flag in ('--kernel','--disk','--flash-readonly')]
        before=list(map(sha,sources));self.assertEqual(before,[r['kernel_sha256'],r['image_sha256'],'c0b59a24a80ea6c2b7eb387632fd80f959ffe9bbbbc8a50e48375d648fda2e32'])
        p=subprocess.run(c,capture_output=True,timeout=25,cwd=ROOT);raw=p.stdout+p.stderr
        log=ROOT/'logs/eve-identity.log';log.write_bytes(raw)
        (ROOT/'logs/eve-identity.json').write_text(json.dumps(dict(scope=__doc__,command=c,exit_code=p.returncode,
            kernel_sha256=before[0],image_sha256=before[1],rom_sha256=before[2],log_sha256=sha(log)),indent=2)+'\n')
        self.assertEqual(p.returncode,0,raw[-5000:])
        for marker in (b'Google_Eve.9584.107.0',b'CrOS-Box-development',b'CROSID_RC=0',b'CONFIG_SETUP_RC=0',b'CONFIG_READ_RC=0',b"CONFIG_INDEX='1'",b'0x000000007fffffff] usable'):
            self.assertIn(marker,raw)
        for marker in (b'Kernel panic',b'FATAL: No device identity matched',b'Read FRID "Google_Gumboz"',b'Read SKU=1518796801'):
            self.assertNotIn(marker,raw)
        self.assertEqual(before,list(map(sha,sources)))
        wrong=c.copy();wrong[wrong.index('--flash-readonly')+1]=str(ROOT/'images/gumboz-stock-ap.bin')
        q=subprocess.run(wrong,capture_output=True,timeout=8,cwd=ROOT)
        self.assertNotEqual(q.returncode,0);self.assertIn(b'Eve userspace profile rejected attached ROM',q.stderr)
        self.assertNotIn(b'Linux version',q.stdout)
if __name__=='__main__':unittest.main()
