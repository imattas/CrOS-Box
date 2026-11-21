"""Original ectool HELLO and flashrom discovery with unchanged Eve software.

Diagnostic shell boot, not normal startup, completed installation or EC update.
"""
from pathlib import Path
import json
import subprocess
import tempfile
import unittest
import zipfile
from test_ec_lpc_original import ROOT, sha


class OriginalUserspace(unittest.TestCase):
    def test_original_tools(self):
        reference = json.loads((ROOT / 'docs/eve-userspace-evidence.json').read_text())['observations']['eve-identity']
        command = reference['command'].copy()
        command[0] = str(ROOT / 'vmm/build/cros-box.exe')
        for flag in ('--kernel', '--disk', '--flash-readonly'):
            command[command.index(flag) + 1] = str(ROOT / 'images' / Path(command[command.index(flag) + 1]).name)
        command[command.index('--run-seconds') + 1] = '25'
        script = ('exec >/dev/kmsg 2>&1; mount -t proc proc /proc; mount -t sysfs sysfs /sys; '
                  'mount -t devtmpfs devtmpfs /dev; mount -t tmpfs tmpfs /tmp; '
                  'mount -t tmpfs tmpfs /run; mkdir -p /run/lock; '
                  'echo EC_USERSPACE_BEGIN; ls -l /dev/cros_ec; echo EC_HELLO_BEGIN; '
                  '/usr/sbin/ectool --interface=dev hello; echo EC_HELLO_RC=$?; '
                  'echo EC_FLASHROM_BEGIN; /usr/sbin/flashrom -p ec -V --flash-name; '
                  'echo EC_FLASHROM_RC=$?; echo EC_USERSPACE_END; sleep 60')
        index = command.index('--append') + 1
        command[index] = command[index].split('init=/bin/sh')[0] + ' init=/bin/sh -- -c "' + script + '"'
        sources = [Path(command[command.index(flag) + 1]) for flag in ('--kernel', '--disk', '--flash-readonly')]
        before = list(map(sha, sources))
        self.assertEqual(before, [reference['kernel_sha256'], reference['image_sha256'], reference['rom_sha256']])
        package = ROOT / 'downloads/eve-firmwareupdate'
        self.assertEqual(sha(package), 'fec94200e1e7378ed560538f2f32049cb66b84b55aeb11dca88e7c3d096baf0e')
        with tempfile.TemporaryDirectory() as directory:
            ec = Path(directory) / 'ec.bin'
            with zipfile.ZipFile(package) as archive:
                ec.write_bytes(archive.read('images/ec-eve.ro-1-1-6585.rw-1-1-6659.bin'))
            ec_hash = sha(ec)
            self.assertEqual(ec_hash, '253fadd84c48be3e20cc2c8f2fddc9b70c1cbec4dcd596777f3ae0a3fd35a4eb')
            command += ['--ec-lpc-probe', str(ec)]
            process = subprocess.run(command, capture_output=True, timeout=40, cwd=ROOT)
            self.assertEqual(sha(ec), ec_hash)
        self.assertEqual(before, list(map(sha, sources)))
        raw = process.stdout + process.stderr
        log = ROOT / 'logs/eve-ec-userspace-regression.log'
        log.write_bytes(raw)
        (ROOT / 'logs/eve-ec-userspace-regression.json').write_text(json.dumps(dict(
            scope=__doc__, command=command, exit_code=process.returncode, source_hashes=before,
            ec_sha256=ec_hash, log_sha256=sha(log)), indent=2) + '\n')
        self.assertEqual(process.returncode, 1, raw[-3000:])
        for marker in (b'EC modeled RO context loaded: 140976 bytes, entry 0x10088171; no EC CPU execution',
                       b'device-mapper: verity:', b'EC_HELLO_RC=0', b'EC says hello!',
                       b'CROS_EC detected at /dev/cros_ec', b'cros_ec_test: response: 0xf1e2d3c4',
                       b'command=0x0002 version=0 request=0 response prepared result=0 response=100',
                       b'command=0x0010 version=2 request=4 response prepared result=0 response=16',
                       b'command=0x0010 version=2 request=4 response prepared result=0 response=24'):
            self.assertIn(marker, raw)
        stops = [line for line in raw.splitlines() if line.startswith(b'EC LPC command=') and b' unsupported' in line]
        self.assertEqual(stops, [b'EC LPC command=0x0005 version=0 request=0 unsupported'])
        self.assertNotIn(b'EC_FLASHROM_RC=0', raw)
        self.assertNotIn(b'Kernel panic', raw)


if __name__ == '__main__':
    unittest.main()
