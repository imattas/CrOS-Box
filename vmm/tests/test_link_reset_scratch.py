"""Original reset execution through timestamp scratchpads; not a stage handoff."""
import hashlib
import json
import re
import subprocess
from datetime import datetime, timezone
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
def main():
    report = ROOT / 'logs/whp-link-reset-scratch.json'
    log = ROOT / 'logs/whp-link-reset-scratch.log'
    report.write_text(json.dumps({'status': 'running'}) + '\n')
    log.write_bytes(b'')
    try:
        image = ROOT / 'images/link-stock-ap.bin'
        expected = '3867f2efe74abf5b252885955cc8f62e877085bc07d65f7545e4872cf3c05c90'
        assert hashlib.sha256(image.read_bytes()).hexdigest() == expected
        command = [str(ROOT / 'vmm/build/whp-link-reset-probe.exe'), str(image)]
        run = subprocess.run(command, cwd=ROOT, capture_output=True, timeout=10)
        output = run.stdout + run.stderr
        log.write_bytes(output)
        text = output.decode(errors='replace')
        assert run.returncode == 3, text
        transactions = re.findall(r'IO port=(\w+) write=(\d+) width=(\d+) RAX=(\w+)', text)
        assert [(a,b,c) for a,b,c,d in transactions] == [
            ('0080','1','1'),('0080','1','1'),('0cf8','1','4'),
            ('0cfc','1','4'),('0cf8','1','4'),('0cfc','1','4'),('0cf8','1','4')], text
        assert [transactions[i][3] for i in (2,4,6)] == ['800000dc','8000fad0','8000f8dc'], text
        states = re.findall(r'Scratchpad address=(\w+) host=(\w+) sata=(\w+)', text)
        assert len(states) == 4, text
        assert int(states[-1][1],16) == int(transactions[3][3],16) & 0xffffffff
        assert int(states[-1][2],16) == int(transactions[5][3],16) & 0xffffffff
        assert 'RIP=fffffa94' in text and 'Explicit stop' in text
        assert hashlib.sha256(image.read_bytes()).hexdigest() == expected
        hashes = {name: hashlib.sha256((ROOT/name).read_bytes()).hexdigest() for name in [
            'vmm/tools/whp_link_reset_probe.c','vmm/include/link_boot_scratch.h',
            'vmm/build/whp-link-reset-probe.exe','logs/whp-link-reset-scratch.log']}
        report.write_text(json.dumps({'status':'passed', 'scope':'Original timestamp writes; explicit stop before LPC selection',
            'timestamp_utc':datetime.now(timezone.utc).isoformat(), 'command':command,
            'timeout_seconds':10,'exit_code':run.returncode,'image_sha256':expected,'hashes':hashes},indent=2)+'\n')
        print('Original Link timestamp writes retained; explicit LPC selection stop verified')
    except BaseException as error:
        if isinstance(error,subprocess.TimeoutExpired):
            log.write_bytes((error.stdout or b'')+(error.stderr or b''))
        report.write_text(json.dumps({'status':'failed','error':repr(error)})+'\n')
        raise
if __name__ == '__main__':
    main()
