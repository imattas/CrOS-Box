"""Preserved fresh-install artifact and subsequent direct-boot regression.

Does not rerun the destructive installer or prove firmware-selected boot.
"""
import pathlib
import subprocess
import sys
import unittest
import json
ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/'vmm/tools'))
from inspect_installed import gpt, partition_hash
DISK = ROOT/'images/cros-box-fresh-20261117.img'

class FreshInstalled(unittest.TestCase):
    def test_original_partitions_and_enabled_gpt(self):
        with DISK.open('rb') as stream:
            size=DISK.stat().st_size
            parts=gpt(stream,size,1)
            self.assertEqual(parts,gpt(stream,size,size//512-1))
            by_name={p['name']:p for p in parts}
            self.assertIn('STATE',by_name)
            for name in ('KERN-A','KERN-B','ROOT-A','ROOT-B'):
                expected=('75b03bfa2f593994a635738caeb8b8a27f60d8793f3a3552df5272a0cc09fa95'
                          if name.startswith('KERN') else
                          '03a67237fc6edbd0d9268c01ddec79c76148f97df916a23c9a8260892f5d6ca8')
                self.assertEqual(partition_hash(stream,by_name[name]),expected,name)
            attrs=by_name['KERN-A']['attributes']
            self.assertGreater((attrs>>48)&15,0)
            self.assertTrue((attrs>>56)&1 or (attrs>>52)&15)

    def test_persistent_tpm_and_original_userspace(self):
        prefix=ROOT/'logs/fresh-20261117-regression-boot'
        p=subprocess.run([sys.executable,str(ROOT/'vmm/tools/boot_installed_tpm.py'),
            '--disk',str(DISK),
            '--verified-gpt','--seconds','15','--log-prefix',str(prefix)],capture_output=True,timeout=40)
        data=pathlib.Path(str(prefix)+'.log').read_bytes()
        self.assertEqual(p.returncode,0,p.stderr+data[-3000:])
        selected=json.loads(pathlib.Path(str(prefix)+'-selection.json').read_text())
        self.assertEqual(selected['selected']['name'],'KERN-A')
        self.assertEqual(selected['attempts'][0]['signature_returncode'],0)
        command=json.loads(pathlib.Path(str(prefix)+'-command.json').read_text())
        loaded_image=pathlib.Path(command[command.index('--kernel')+1])
        self.assertFalse(loaded_image.exists(),'Private verified kernel file was not cleaned up')
        self.assertIn('Private temporary file',selected['kernel_transport'])
        for marker in (b'device-mapper: verity: sha256',b'Run /sbin/init as init process',
                       b'TPM ready',b'Found encstateful NVRAM area.',b'already populated.',b'localhost login:'):
            self.assertIn(marker,data)
        for marker in (b'Kernel panic',b'Unhandled guest exit',b'Failed to write NVRAM area.'):
            self.assertNotIn(marker,data)
        self.assertNotRegex(data,rb'Generating\s+new\s+encryption\s+key')
        self.assertNotRegex(data,rb'/dev/mapper/encstateful:\s+Formatting')

if __name__=='__main__': unittest.main()
