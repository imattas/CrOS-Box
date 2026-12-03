"""Run the isolated OVMF reset-vector regression from the repository root."""
import argparse
import bz2
import hashlib
from pathlib import Path
import subprocess
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
CODE = ROOT / "build/edk2-v9.2-code.fd"
URL = "https://raw.githubusercontent.com/qemu/qemu/v9.2.0/pc-bios/edk2-x86_64-code.fd.bz2"
SHA256 = "33090cc07675baa5190d9f1e84bf5176b33bcbfa9bacac522961150cdb6dbb2a"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fetch", action="store_true", help="fetch the pinned firmware if missing")
    args = parser.parse_args()
    CODE.parent.mkdir(exist_ok=True)
    if args.fetch and not CODE.exists():
        with urllib.request.urlopen(URL, timeout=30) as response:
            data = bz2.decompress(response.read())
        if hashlib.sha256(data).hexdigest() != SHA256:
            raise ValueError("downloaded EDK2 CODE digest mismatch")
        with CODE.open("xb") as output:
            output.write(data)
    if hashlib.sha256(CODE.read_bytes()).hexdigest() != SHA256:
        raise ValueError("EDK2 CODE digest mismatch")
    exe = ROOT / "build/whp-ovmf-reset.exe"
    subprocess.run(["clang", "-std=c17", "-Wall", "-Wextra", "-Werror",
                    ROOT / "tools/whp_ovmf_reset_probe.c", "-lwinhvplatform",
                    "-o", exe], check=True)
    proc = subprocess.run([exe, CODE], check=True, capture_output=True, text=True, timeout=10)
    expected = "reset=fffffff0 exit=2 csbase=0 rip=fffcf754 port=0cf8 write=0 width=4"
    if proc.stdout.strip() != expected:
        raise RuntimeError(f"unexpected first firmware exit: {proc.stdout!r}")
    print(proc.stdout.strip())


if __name__ == "__main__":
    main()
