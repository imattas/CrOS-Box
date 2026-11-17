"""Apply the reviewed host reference-engine profile to an exact pinned checkout."""
import hashlib
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]
REPO = ROOT / 'downloads/ms-tpm-20-ref'
REV = 'ee21db0a941decd3cac67925ea3310873af60ab3'
CHANGES = {
    'TPMCmd/tpm/cryptolibs/Ossl/include/Ossl/BnToOsslMath.h': [
        ('#if OPENSSL_VERSION_NUMBER >= 0x30100000L',
         '#if OPENSSL_VERSION_NUMBER >= 0x30100000L && OPENSSL_VERSION_NUMBER != 0x30500090L')],
    'TPMCmd/TpmConfiguration/TpmConfiguration/TpmProfile_Common.h': [
        ('#define     RSA_3072                        (YES * ALG_RSA)', '#define     RSA_3072                        (NO  * ALG_RSA)'),
        ('#define     RSA_4096                        (YES * ALG_RSA)', '#define     RSA_4096                        (NO  * ALG_RSA)'),
        ('#define  MAX_COMMAND_SIZE               (4096-0x80)', '#define  MAX_COMMAND_SIZE               2048'),
        ('#define  MAX_RESPONSE_SIZE              (4096-0x80)', '#define  MAX_RESPONSE_SIZE              2048')],
    'TPMCmd/TpmConfiguration/TpmConfiguration/TpmProfile_Misc.h': [
        ('#define MAX_CONTEXT_SIZE           2168', '#define MAX_CONTEXT_SIZE           2048')],
}

def main():
    revision = subprocess.check_output(['git', '-C', str(REPO), 'rev-parse', 'HEAD'], text=True).strip()
    if revision != REV: raise RuntimeError('Unexpected TPM reference revision')
    record = {'revision': REV, 'profile': 'CrOS-Box experimental Cr50 transport profile v2', 'files': {}}
    pending = []
    for name, replacements in CHANGES.items():
        original = subprocess.check_output(['git', '-C', str(REPO), 'show', f'{REV}:{name}']).decode().replace('\r\n', '\n')
        desired = original
        for old, new in replacements:
            if desired.count(old) != 1: raise RuntimeError(f'Unexpected source: {name}')
            desired = desired.replace(old, new)
        path = REPO / name
        current = path.read_text()
        if current not in (original, desired): raise RuntimeError(f'Refusing unrelated edits: {name}')
        if current != desired: pending.append((path, desired))
        record['files'][name] = hashlib.sha256(desired.encode()).hexdigest()
    for path, desired in pending: path.write_text(desired, newline='\n')
    (ROOT / 'logs/tpm-profile.json').write_text(json.dumps(record, indent=2) + '\n')
    print('Pinned TPM profile prepared; rebuild all reference libraries.')

if __name__ == '__main__': main()
