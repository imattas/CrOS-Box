import binascii
import gzip
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from extract_recovery_firmware import extract_shar_members


def shar_entry(filename, payload):
    compressed = gzip.compress(payload, mtime=0)
    encoded = [b"begin 600 _fwupdate/gzi"]
    encoded.extend(
        (line := binascii.b2a_uu(compressed[offset:offset + 45]).rstrip(b"\n"))[:1]
        + line[1:].replace(b" ", b"`")
        for offset in range(0, len(compressed), 45)
    )
    encoded = [b"X" + line if line.startswith((b"M", b"X")) else line
               for line in encoded]
    encoded.extend([b"`", b"end"])
    lines = [
        b"sed 's/^X//' << 'SHAR_EOF' | uudecode &&",
        *encoded,
        b"SHAR_EOF",
        f"gzip -dc ${{lock_dir}}/gzi > '{filename}' && \\".encode(),
    ]
    return b"\n".join(lines) + b"\n"


def test_extracts_named_shar_firmware_members_without_execution():
    ap = b"original AP firmware payload"
    ec = b"original EC firmware payload"
    updater = b"#!/bin/sh\n##CUTHERE##\n" + shar_entry("bios.bin", ap) + shar_entry("ec.bin", ec)

    assert extract_shar_members(updater) == {"bios.bin": ap, "ec.bin": ec}


def test_rejects_malformed_shar_member():
    updater = b"#!/bin/sh\n##CUTHERE##\nsed 's/^X//' << 'SHAR_EOF' | uudecode &&\nbegin 600 gzi\nnot uuencoded!\nend\nSHAR_EOF\ngzip -dc gzi > 'bios.bin'\n"

    try:
        extract_shar_members(updater)
    except ValueError as error:
        assert "shar" in str(error).lower() or "uuencoded" in str(error).lower()
    else:
        raise AssertionError("malformed shar member unexpectedly extracted")


if __name__ == "__main__":
    test_extracts_named_shar_firmware_members_without_execution()
    test_rejects_malformed_shar_member()
    print("Static recovery shar extraction tests passed")
