"""Original Link northbridge instructions on the software CPU; no SMM entry."""
import datetime
import hashlib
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


def main():
    report = ROOT / 'logs/link-ggc-finalizer.json'
    log = ROOT / 'logs/link-ggc-finalizer.log'
    started = datetime.datetime.now(datetime.timezone.utc).isoformat()
    report.write_text(json.dumps({'status': 'running', 'started_utc': started}) + '\n')
    log.write_bytes(b'')
    try:
        image = (ROOT / 'images/link-stock-ap.bin').read_bytes()
        identity = inspect(image)
        pos = identity['cbfs_header_offset']
        size, _, _, offset = struct.unpack_from('>4I', image, pos + 8)
        stage = lzma.decompress(image[pos+offset+28:pos+offset+size], format=lzma.FORMAT_ALONE)
        assert hashlib.sha256(stage).hexdigest() == RAM_SHA256
        assert stage[0x3a97c:0x3a990] == bytes.fromhex('66a1500000f083c80166a3500000f0a15c0000f0')
        exe = ROOT / 'vmm/build/link-ggc-finalizer-probe.exe'
        sources = ['vmm/tools/link_ggc_finalizer_probe.c', 'vmm/src/x86_firmware.c',
                   'vmm/include/x86_firmware.h', 'vmm/include/intel_ggc.h',
                   'vmm/tests/test_link_ggc_finalizer.py']
        source_hashes = {p: hashlib.sha256((ROOT/p).read_bytes()).hexdigest() for p in sources}
        build_command = ['clang', '-std=c17', '-O2', '-Wall', '-Wextra', '-Werror',
                         '-Ivmm/include', sources[0], sources[1], '-o', str(exe)]
        build = subprocess.run(build_command, cwd=ROOT, capture_output=True, timeout=30)
        log.write_bytes(build.stdout + build.stderr)
        build.check_returncode()
        executable_hash = hashlib.sha256(exe.read_bytes()).hexdigest()
        with tempfile.TemporaryDirectory(prefix='cros-box-link-ggc-') as directory:
            path = Path(directory) / 'original-stage.bin'
            path.write_bytes(stage)
            result = subprocess.run([str(exe), str(path)], capture_output=True, timeout=10)
            assert path.read_bytes() == stage
        output = result.stdout + result.stderr
        log.write_bytes(output)
        print(output.decode(errors='replace'))
        result.check_returncode()
        assert b'Original GGC lock executed twice; unsupported DPR read preserved CPU and GGC' in output
        assert executable_hash == hashlib.sha256(exe.read_bytes()).hexdigest()
        assert source_hashes == {p: hashlib.sha256((ROOT/p).read_bytes()).hexdigest() for p in sources}
        report.write_text(json.dumps({
            'status': 'passed', 'started_utc': started,
            'scope': 'Isolated original finalizer prefix on software CPU; synthetic flat protected-mode entry, not SMM or boot',
            'ap_sha256': identity['ap_sha256'], 'stage_sha256': RAM_SHA256,
            'entry': '0x13a97c', 'stop_ip': '0x13a98b', 'unsupported_read': '0xf000005c',
            'ggc_states': ['Uncore reset 0x28 -> guest lock 0x29', 'retained locked 0x29 -> 0x29'],
            'successful_instructions_per_run': 3,
            'limit': 'No ECAM enable/routing setup, SMM entry, other finalizers, RSM or kernel handoff',
            'build_command': build_command, 'build_exit_code': build.returncode,
            'exe_sha256': executable_hash,
            'log_sha256': hashlib.sha256(output).hexdigest(),
            'sources': source_hashes,
        }, indent=2) + '\n')
    except BaseException as error:
        if isinstance(error, subprocess.TimeoutExpired):
            log.write_bytes((error.stdout or b'') + (error.stderr or b''))
        report.write_text(json.dumps({'status': 'failed', 'started_utc': started,
                                     'error': repr(error)}, indent=2) + '\n')
        raise


if __name__ == '__main__':
    main()
