"""Bounded execution of the original Link subsystem callback, not firmware boot."""
import hashlib
import datetime
import json
import lzma
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'vmm/tools'))
from inspect_link_static_pci import inspect, RAM_SHA256


def run():
    image = (ROOT / 'images/link-stock-ap.bin').read_bytes()
    identity = inspect(image)
    pos = identity['cbfs_header_offset']
    size, _, _, offset = struct.unpack_from('>4I', image, pos + 8)
    stage = lzma.decompress(image[pos + offset + 28:pos + offset + size], format=lzma.FORMAT_ALONE)
    if hashlib.sha256(stage).hexdigest() != RAM_SHA256:
        raise ValueError('Unexpected original stage')
    exe = ROOT / 'vmm/build/whp-link-subsystem-probe.exe'
    with tempfile.TemporaryDirectory(prefix='cros-box-link-callback-') as directory:
        path = Path(directory) / 'original-stage.bin'
        path.write_bytes(stage)
        try:
            result = subprocess.run([str(exe), str(path)], capture_output=True, timeout=10)
        except subprocess.TimeoutExpired as error:
            (ROOT / 'logs/whp-link-subsystem-probe.log').write_bytes((error.stdout or b'') + (error.stderr or b''))
            raise
    output = result.stdout + result.stderr
    (ROOT / 'logs/whp-link-subsystem-probe.log').write_bytes(output)
    print(output.decode(errors='replace'))
    result.check_returncode()
    if b'Original callback returned; CF8=8000fa2c CFC=c0001ae0; original stage bytes unchanged' not in output:
        raise AssertionError('Missing execution evidence')
    report = {'status': 'passed',
              'scope': 'Isolated original callback with synthetic external stack/return sentinel; not boot or PCI readback',
              'ap_sha256': identity['ap_sha256'], 'stage_sha256': RAM_SHA256,
              'entry': '0x105239', 'device_argument': '0x13efec',
              'argument_provenance': 'Subsystem values read from the unchanged original static device record',
              'writes': [{'port': '0xcf8', 'value': '0x8000fa2c'}, {'port': '0xcfc', 'value': '0xc0001ae0'}],
              'exit_code': result.returncode, 'timeout_seconds': 10,
              'exe_sha256': hashlib.sha256(exe.read_bytes()).hexdigest(),
              'log_sha256': hashlib.sha256(output).hexdigest(),
              'source_sha256': hashlib.sha256((ROOT / 'vmm/tools/whp_link_subsystem_probe.c').read_bytes()).hexdigest()}
    (ROOT / 'logs/whp-link-subsystem-probe.json').write_text(json.dumps(report, indent=2) + '\n')


def main():
    report = ROOT / 'logs/whp-link-subsystem-probe.json'
    log = ROOT / 'logs/whp-link-subsystem-probe.log'
    started = datetime.datetime.now(datetime.timezone.utc).isoformat()
    report.write_text(json.dumps({'status': 'running', 'started_utc': started}) + '\n')
    log.write_bytes(b'')
    try:
        run()
    except BaseException as error:
        report.write_text(json.dumps({'status': 'failed', 'started_utc': started,
                                     'error_type': type(error).__name__, 'error': str(error)}, indent=2) + '\n')
        raise


if __name__ == '__main__':
    main()
