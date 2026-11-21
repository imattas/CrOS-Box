"""Original Eve LPC protocol negotiation; power/discovery/hash cache, original init and alternate-mode stop."""
from pathlib import Path
import hashlib,json,subprocess,tempfile,unittest,zipfile
ROOT=Path(__file__).resolve().parents[2]
def sha(p):
    with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
class OriginalLpc(unittest.TestCase):
    def test_original_negotiation(self):
        evidence=json.loads((ROOT/'docs/eve-userspace-evidence.json').read_text())['observations']['eve-identity']
        c=evidence['command'].copy();c[0]=str(ROOT/'vmm/build/cros-box.exe')
        for flag in ('--kernel','--disk','--flash-readonly'):
            c[c.index(flag)+1]=str(ROOT/'images'/Path(c[c.index(flag)+1]).name)
        c[c.index('--run-seconds')+1]='15'
        # Boot original init without the reference diagnostic shell.
        c[c.index('--append')+1]=c[c.index('--append')+1].split('init=/bin/sh')[0]
        paths=[Path(c[c.index(f)+1]) for f in ('--kernel','--disk','--flash-readonly')]
        before=list(map(sha,paths))
        self.assertEqual(before,[evidence['kernel_sha256'],evidence['image_sha256'],evidence['rom_sha256']])
        package=ROOT/'downloads/eve-firmwareupdate'
        self.assertEqual(sha(package),'fec94200e1e7378ed560538f2f32049cb66b84b55aeb11dca88e7c3d096baf0e')
        with tempfile.TemporaryDirectory() as directory:
            ec=Path(directory)/'ec.bin'
            with zipfile.ZipFile(package) as z:ec.write_bytes(z.read('images/ec-eve.ro-1-1-6585.rw-1-1-6659.bin'))
            ec_hash=sha(ec);self.assertEqual(ec_hash,'253fadd84c48be3e20cc2c8f2fddc9b70c1cbec4dcd596777f3ae0a3fd35a4eb')
            command=c+['--ec-lpc-probe',str(ec)]
            p=subprocess.run(command,capture_output=True,timeout=30,cwd=ROOT);raw=p.stdout+p.stderr
            log=ROOT/'logs/eve-ec-lpc-regression.log';log.write_bytes(raw)
            (ROOT/'logs/eve-ec-lpc-regression.json').write_text(json.dumps(dict(command=command,exit_code=p.returncode,
                kernel_sha256=before[0],image_sha256=before[1],rom_sha256=before[2],ec_sha256=ec_hash,log_sha256=sha(log)),indent=2)+'\n')
            self.assertEqual(p.returncode,1,raw[-3000:])
            for marker in (b'EC LPC read port=0x920 width=1 value=0x45',b'EC LPC read port=0x921 width=1 value=0x43',
                b'command=0x000b version=0 request=0 response prepared result=0 response=12',
                b'EC LPC read port=0x200 width=1 value=0x0',b'EC LPC read port=0x813 width=1 value=0x0',
                b'command=0x400b version=0 request=0 response prepared result=1 response=0',
                b'command=0x0008 version=0 request=1 response prepared result=0 response=4',
                b'command=0x0008 version=0 request=1 response prepared result=3 response=0',
                b'command=0x008d version=0 request=0 response prepared result=0 response=4',
                b'command=0x000d version=0 request=0 response prepared result=0 response=8',
                b'command=0x002b version=1 request=13 response prepared result=0 response=2',
                b'command=0x0102 version=0 request=0 response prepared result=0 response=1',
                b'command=0x0105 version=0 request=0 response prepared result=1 response=0',
                b'command=0x0134 version=0 request=0 response prepared result=1 response=0',
                b'command=0x00a9 version=0 request=1 response prepared result=1 response=0',
                b'Chrome EC device registered',
                b'command=0x0067 version=0 request=0 response prepared result=9 response=0',
                b'command=0x0112 version=0 request=1 response prepared result=0 response=27',
                b'command=0x00d3 version=0 request=0 response prepared result=0 response=0',
                b'command=0x0103 version=0 request=1 response prepared result=0 response=16',
                b'command=0x0113 version=0 request=1 response prepared result=0 response=5',
                b'command=0x0111 version=0 request=27 response prepared result=0 response=0',
                b'device-mapper: verity:',b'Run /sbin/init as init process',
                b'EC LPC pending command unsupported; no completion published'):
                self.assertIn(marker,raw)
            # Preserve the first unsupported alternate-mode operation after original init.
            stops=[line.strip() for line in raw.splitlines() if line.startswith(b'EC LPC command=') and b' unsupported' in line]
            self.assertEqual(stops,[b'EC LPC command=0x0117 version=0 request=8 unsupported'])
            self.assertGreater(raw.index(stops[0]),raw.index(b'command=0x00d3 version=0 request=0 response prepared result=0 response=0'))
            if b'command=0x0097' in raw:
                self.assertIn(b'command=0x0097 version=0 request=0 response prepared result=0 response=0',raw)
            if b'command=0x0098' in raw:
                self.assertIn(b'command=0x0098 version=1 request=1 response prepared result=0 response=0',raw)
            if b'command=0x0121' in raw:
                self.assertIn(b'command=0x0121 version=0 request=0 response prepared result=1 response=0',raw)
            self.assertNotIn(b'Kernel panic',raw)
            self.assertEqual(sha(ec),ec_hash)
            damaged=bytearray(ec.read_bytes());damaged[0x184]^=1;ec.write_bytes(damaged)
            rejected=subprocess.run(command,capture_output=True,timeout=15,cwd=ROOT)
            self.assertNotEqual(rejected.returncode,0)
            self.assertIn(b'EC image does not match supported Eve profile',rejected.stderr)
            self.assertNotIn(b'Linux version',rejected.stdout+rejected.stderr)
        self.assertEqual(before,list(map(sha,paths)))
    def test_requires_explicit_profile(self):
        p=subprocess.run([str(ROOT/'vmm/build/cros-box.exe'),'--ec-lpc-probe','missing'],capture_output=True,timeout=5)
        self.assertEqual(p.returncode,2);self.assertIn(b'requires --eve-userspace-profile',p.stderr)
if __name__=='__main__':unittest.main()
