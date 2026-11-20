"""Bounded execution of the original Link domain-constraint callback, not firmware boot."""
import hashlib
import datetime
import json
import lzma
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import capstone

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
    helper = stage[0xe3cc:0xe41d]
    decoded = list(capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32).disasm(helper, 0x10e3cc))
    calls = [i.op_str for i in decoded if i.mnemonic == 'call']
    if (sum(i.size for i in decoded) != len(helper) or decoded[-1].mnemonic != 'ret'
            or calls != ['0x10c3c7', '0x10c3c7']):
        raise ValueError('Unexpected original probe instructions')
    exe = ROOT / 'vmm/build/whp-link-domain-probe.exe'
    with tempfile.TemporaryDirectory(prefix='cros-box-link-callback-') as directory:
        path = Path(directory) / 'original-stage.bin'
        path.write_bytes(stage)
        try:
            result = subprocess.run([str(exe), str(path)], capture_output=True, timeout=10)
        except subprocess.TimeoutExpired as error:
            (ROOT / 'logs/whp-link-domain-probe.log').write_bytes((error.stdout or b'') + (error.stderr or b''))
            raise
    output = result.stdout + result.stderr
    (ROOT / 'logs/whp-link-domain-probe.log').write_bytes(output)
    print(output.decode(errors='replace'))
    result.check_returncode()
    if b'Original domain discovery returned: two guest-created constraints, code unchanged, no hardware accesses' not in output:
        raise AssertionError('Missing execution evidence')
    report = {'status': 'passed',
              'scope': 'Isolated original domain callback; synthetic external stack/return, no usable-window assignment, not boot',
              'ap_sha256': identity['ap_sha256'], 'stage_sha256': RAM_SHA256,
              'helper_sha256': hashlib.sha256(helper).hexdigest(),
              'helper_disassembly': [{'address': hex(i.address), 'bytes': i.bytes.hex(),
                                      'instruction': i.mnemonic + ' ' + i.op_str} for i in decoded],
              'decoder': 'capstone ' + capstone.__version__,
              'entry': '0x10e3cc', 'device_argument': '0x13ef14',
              'argument_provenance': 'Original static domain device pointer',
              'profile': 'Isolated callback with original initialized stage and zero-filled surrounding RAM',
              'constraints': [{'index':'0x10000000','limit':'0xffff','flags':'0x40040100'},
                              {'index':'0x10000100','limit':'0xffffffff','flags':'0x40040200'}],
              'permitted_stage_data_mutations': ['allocator cursor 0x11f80c', 'domain resource pointer 0x13ef48'],
              'hardware_responses_supplied': False,
              'exit_code': result.returncode, 'timeout_seconds': 10,
              'exe_sha256': hashlib.sha256(exe.read_bytes()).hexdigest(),
              'log_sha256': hashlib.sha256(output).hexdigest(),
              'source_sha256': hashlib.sha256((ROOT / 'vmm/tools/whp_link_domain_probe.c').read_bytes()).hexdigest()}
    (ROOT / 'logs/whp-link-domain-probe.json').write_text(json.dumps(report, indent=2) + '\n')


def main():
    report = ROOT / 'logs/whp-link-domain-probe.json'
    log = ROOT / 'logs/whp-link-domain-probe.log'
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
