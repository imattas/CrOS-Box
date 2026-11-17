"""Read stock installed-system logs through its existing chronos serial login."""
import json
from pathlib import Path
import subprocess
import time

ROOT = Path(__file__).resolve().parents[2]
COMMANDS = (
    "sleep 4; echo CROS_SERVICES_BEGIN; id; "
    "ls -ld /dev/dri; ls -l /var/log/ui /var/log/chrome; "
    "tail -n 100 /var/log/ui/ui.LATEST; "
    "tail -n 100 /var/log/chrome/chrome*; "
    "echo CROS_SERVICES_END\n"
)

def main():
    # Reuse the exact recorded original-kernel boot configuration, including verity.
    cmd = json.loads((ROOT / 'logs/installed-tpm-command.json').read_text())
    if '--tpm-state' not in cmd or '--tpm-create' in cmd:
        raise RuntimeError('First run boot_installed_tpm.py with an existing TPM state')
    cmd[cmd.index('--run-seconds') + 1] = '25'
    cmd += ['--serial-stdin']
    log = ROOT / 'logs/installed-service-probe.log'
    (ROOT / 'logs/installed-service-probe-command.json').write_text(json.dumps(cmd, indent=2) + '\n')
    with log.open('wb') as output:
        process = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=output, stderr=subprocess.STDOUT)
        def wait(marker, seconds):
            deadline = time.monotonic() + seconds
            while process.poll() is None and time.monotonic() < deadline:
                if marker in log.read_bytes(): return True
                time.sleep(.1)
            return False
        try:
            if not wait(b'localhost login:', 15): raise RuntimeError('No stock serial login prompt')
            process.stdin.write(b'chronos\n'); process.stdin.flush()
            if not wait(b'chronos@', 5): raise RuntimeError('Stock chronos login did not succeed')
            process.stdin.write(COMMANDS.encode()); process.stdin.flush()
            process.wait(timeout=30)
        finally:
            if process.poll() is None: process.kill(); process.wait()
            process.stdin.close()
    data = log.read_bytes().replace(b'\r', b'')
    if process.returncode: raise RuntimeError(f'VM failed: {process.returncode}; see {log}')
    if b'\nCROS_SERVICES_END\n' not in data: raise RuntimeError(f'Incomplete diagnostic command output: {log}')
    print(log)

if __name__ == '__main__': main()
