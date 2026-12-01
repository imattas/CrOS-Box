"""Original init and automatic VirtIO driver loading on the existing failed-install Eve target.

Not firmware/GPT boot, completed installation, or graphical login. Uses the
existing target/TPM pair; no state recreation or guest shell/module injection.
"""
import hashlib,json,subprocess,sys,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'vmm/tools'))
from inspect_installed import gpt,partition_hash
def sha(p):
    with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
def root_hash(p):
    with p.open('rb') as f:
        part=next(x for x in gpt(f,p.stat().st_size,1) if x['name']=='ROOT-A')
        return partition_hash(f,part)
class Startup(unittest.TestCase):
    def test_original_init(self):
        c=json.loads((ROOT/'docs/eve-polling-diagnostics.json').read_text())['eve-polling-long']['command'].copy()
        c[c.index('--virtio-gpu-probe')]='--virtio-gpu-2d'
        c[0]=str(ROOT/'vmm/build/cros-box.exe')
        for flag in ('--kernel','--target','--nvram','--tpm-state'):
            c[c.index(flag)+1]=str(ROOT/'images'/Path(c[c.index(flag)+1]).name)
        c[c.index('--append')+1]+=' clocksource=acpi_pm'
        c+=['--eve-userspace-profile','--flash-readonly',str(ROOT/'images/eve-stock-ap.bin'),'--display']
        target=Path(c[c.index('--target')+1]);kernel=Path(c[c.index('--kernel')+1]);rom=Path(c[c.index('--flash-readonly')+1])
        before=(root_hash(target),sha(kernel),sha(rom))
        self.assertEqual(before,('a94a54114ae19b837efe790f78895c6e8cc54e4bd4c8a0abfb13bad95e61bc8e',
            '5b6ac80c65af6ecc39c6122bfa8eedccd79e631d4aad528f71cde57e56f9314b',
            'c0b59a24a80ea6c2b7eb387632fd80f959ffe9bbbbc8a50e48375d648fda2e32'))
        p=subprocess.run(c,capture_output=True,timeout=140,cwd=ROOT);raw=p.stdout+p.stderr
        log=ROOT/'logs/eve-normal-startup.log';log.write_bytes(raw)
        (ROOT/'logs/eve-normal-startup.json').write_text(json.dumps(dict(scope=__doc__,command=c,exit_code=p.returncode,
            root_a_sha256=before[0],kernel_sha256=before[1],rom_sha256=before[2],log_sha256=sha(log)),indent=2)+'\n')
        self.assertEqual(p.returncode,0,raw[-5000:])
        for marker in (b'Run /sbin/init as init process',b'device-mapper: verity:',b'[drm] Initialized virtio_gpu',
                       b'cr50 TPM 2.0',b'Guest execution stopped at time limit',b'0x000000007fffffff] usable'):
            self.assertIn(marker,raw)
        for marker in (b'cros_configfs pre-start process',b'Kernel panic',b'Out of memory:',b'tpm_try_transmit: send(): error',
                       b'probe of i2c-GOOG0005:00 failed',b'VirtIO GPU command rejected'):
            self.assertNotIn(marker,raw)
        # This is the concrete startup boundary: frecon runs before the
        # modular driver is loaded, so the normal path must not be described
        # as a graphical-login success or a presenter failure.
        headless=raw.find(b'No monitor available, running headless!')
        initialized=raw.find(b'[drm] Initialized virtio_gpu')
        self.assertGreaterEqual(headless,0)
        self.assertGreaterEqual(initialized,0)
        self.assertLess(headless,initialized)
        self.assertNotIn(b'Windows scanout presented',raw)
        self.assertEqual(before,(root_hash(target),sha(kernel),sha(rom)))
if __name__=='__main__':unittest.main()
