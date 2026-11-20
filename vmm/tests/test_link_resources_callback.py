"""Bounded execution of the original Link resource-discovery callback, not firmware boot."""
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
    helper = stage[0xe3a6:0xe3cc]
    decoded = list(capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32).disasm(helper, 0x10e3a6))
    calls = [i.op_str for i in decoded if i.mnemonic == 'call']
    if (sum(i.size for i in decoded) != len(helper) or decoded[-1].mnemonic != 'jmp'
            or calls != ['0x10e229'] or decoded[-1].op_str != '0x10dedd'):
        raise ValueError('Unexpected original probe instructions')
    exe = ROOT / 'vmm/build/whp-link-resources-probe.exe'
    with tempfile.TemporaryDirectory(prefix='cros-box-link-callback-') as directory:
        path = Path(directory) / 'original-stage.bin'
        path.write_bytes(stage)
        try:
            result = subprocess.run([str(exe), str(path)], capture_output=True, timeout=10)
        except subprocess.TimeoutExpired as error:
            (ROOT / 'logs/whp-link-resources-probe.log').write_bytes((error.stdout or b'') + (error.stderr or b''))
            raise
    output = result.stdout + result.stderr
    (ROOT / 'logs/whp-link-resources-probe.log').write_bytes(output)
    print(output.decode(errors='replace'))
    result.check_returncode()
    if b'Original resource callback returned: six linked resources, absent ROM, BARs restored, code unchanged' not in output:
        raise AssertionError('Missing execution evidence')
    report = {'status': 'passed',
              'scope': 'Isolated original firmware resource-discovery callback accessing actual AHCI model; synthetic external stack/return, not boot or physical PCI observation',
              'ap_sha256': identity['ap_sha256'], 'stage_sha256': RAM_SHA256,
              'helper_sha256': hashlib.sha256(helper).hexdigest(),
              'helper_disassembly': [{'address': hex(i.address), 'bytes': i.bytes.hex(),
                                      'instruction': i.mnemonic + ' ' + i.op_str} for i in decoded],
              'decoder': 'capstone ' + capstone.__version__,
              'entry': '0x10e3a6', 'device_argument': '0x13efec',
              'argument_provenance': 'Original static SATA device pointer; single call uses original allocator and resource discovery code',
              'config_offsets': [hex(0x10+4*i) for i in range(6)]+['0x30'],
              'profile': 'One-port component fixture, BAR4 c000, BAR5 d0000000/4096; not physical Link handoff',
              'resource_sizes': [8, 4, 8, 4, 32, 4096],
              'permitted_stage_data_mutations': ['allocator cursor 0x11f80c', 'device resource pointer 0x13f020'],
              'allocated_resources': 'guest-generated linked list at 0x156000; no ROM resource',
              'read_response_source': 'ahci_pci_config_read, not a canned trace',
              'write_target': 'ahci_pci_config_write',
              'exit_code': result.returncode, 'timeout_seconds': 10,
              'exe_sha256': hashlib.sha256(exe.read_bytes()).hexdigest(),
              'log_sha256': hashlib.sha256(output).hexdigest(),
              'source_sha256': hashlib.sha256((ROOT / 'vmm/tools/whp_link_resources_probe.c').read_bytes()).hexdigest()}
    (ROOT / 'logs/whp-link-resources-probe.json').write_text(json.dumps(report, indent=2) + '\n')


def main():
    report = ROOT / 'logs/whp-link-resources-probe.json'
    log = ROOT / 'logs/whp-link-resources-probe.log'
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
