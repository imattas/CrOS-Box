"""Collect WHP transport evidence on AMD or Intel; never certify Link compatibility.

Needs Windows, Python 3, clang and the Windows SDK. No Google images or VM disks.
MSR instructions run only inside disposable WHP partitions.
"""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from datetime import datetime, timezone

PROBES = ('whp_cpuid_probe', 'whp_msr_behavior_probe', 'whp_intel_msr_actions_probe')


def main():
    if len(sys.argv) != 2:
        raise SystemExit('Usage: python collect_link_host.py OUTPUT_DIRECTORY')
    output = Path(sys.argv[1]).resolve()
    # Refuse reuse so stale successful records cannot mix with new failures.
    output.mkdir(parents=True, exist_ok=False)
    report = {'status': 'incomplete', 'qualified_for_link': False,
              'utc': datetime.now(timezone.utc).isoformat(), 'probes': [],
              'scope': 'Host/virtual CPU and MSR transport observations; no Intel profile or guest boot'}
    report_path = output / 'report.json'

    def save():
        report_path.write_text(json.dumps(report, indent=2)+'\n', encoding='utf-8')

    save()
    inventory = subprocess.run(['powershell', '-NoProfile', '-Command',
        '$cpu=Get-CimInstance Win32_Processor; $os=Get-CimInstance Win32_OperatingSystem; '
        '@{cpu=@($cpu | Select-Object Manufacturer,Name,ProcessorId); '
        'windows=@($os | Select-Object Version,BuildNumber,OSArchitecture)} | ConvertTo-Json -Depth 4'],
        capture_output=True, text=True, timeout=30, check=True)
    report['host'] = json.loads(inventory.stdout)
    report['compiler'] = subprocess.run(['clang', '--version'], capture_output=True,
                                       text=True, check=True, timeout=10).stdout
    save()
    with tempfile.TemporaryDirectory(prefix='cros-box-host-probe-') as work:
        for name in PROBES:
            source = Path(__file__).resolve().parent / (name+'.c')
            content = source.read_bytes()
            exe = Path(work) / (name+'.exe')
            record = {'name': name, 'source_sha256': hashlib.sha256(content).hexdigest()}
            report['probes'].append(record)
            save()
            compile_command = ['clang', '-std=c17', '-O2', '-Wall', '-Wextra', '-Werror',
                               str(source), '-lwinhvplatform', '-o', str(exe)]
            compiled = subprocess.run(compile_command, capture_output=True, text=True, timeout=60)
            record['compile_exit'] = compiled.returncode
            (output / (name+'.compile.log')).write_text(compiled.stdout+compiled.stderr)
            save()
            if compiled.returncode:
                continue
            record['executable_sha256'] = hashlib.sha256(exe.read_bytes()).hexdigest()
            try:
                result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
                record['exit'] = result.returncode
                (output / (name+'.log')).write_text(result.stdout+result.stderr)
                if name == 'whp_cpuid_probe' and result.returncode == 0:
                    record['data'] = json.loads(result.stdout)
                    leaf = next(x for x in record['data']['leaves'] if x['leaf'] == '00000000')
                    vendor = b''.join(int(leaf[k], 16).to_bytes(4, 'little') for k in ('ebx', 'edx', 'ecx'))
                    report['vp_vendor'] = vendor.decode('ascii')
            except subprocess.TimeoutExpired as error:
                record['timeout_seconds'] = 30
                def decoded(value):
                    return value.decode(errors='replace') if isinstance(value, bytes) else value or ''
                (output / (name+'.log')).write_text(decoded(error.stdout)+decoded(error.stderr))
            if source.read_bytes() != content:
                raise ValueError('Probe source changed during execution')
            save()
    report['status'] = 'collection_finished'
    report['interpretation'] = ('Nonzero probe exits and timeouts remain failures or unavailable capabilities; '
                                'zero exits classify probe outcomes, not CPU compatibility. '
                                'Intel-host observations still require semantic and original-kernel validation.')
    save()
    print(report_path)
    # Propagate failures instead of making rejected capability probes look green.
    return int(any(p.get('compile_exit') != 0 or p.get('exit') != 0 for p in report['probes']))


if __name__ == '__main__':
    raise SystemExit(main())
