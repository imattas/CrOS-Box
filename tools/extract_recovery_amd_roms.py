"""Extract checksum-valid AMD PCI option ROMs from preserved recovery AP dumps.

This reads images/recovery-firmware/*/ap.bin, validates each source against
images/recovery-firmware/manifest.json, and writes extracted ROMs under the
ignored images/ directory. It never executes firmware or alters guest images.
"""

import hashlib
import json
from pathlib import Path
import struct


ROOT = Path(__file__).resolve().parents[1]
MAX_PCIR_BACKTRACK = 0x10000


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def find_rom_start(data, pcir_offset):
    """Find a PCI expansion-ROM header whose PCIR pointer targets this PCIR."""
    lower = max(0, pcir_offset - MAX_PCIR_BACKTRACK)
    pos = lower
    while True:
        start = data.find(b"\x55\xaa", pos, pcir_offset)
        if start < 0:
            return None
        pos = start + 1
        if start + 0x1A > len(data):
            continue
        pointer = struct.unpack_from("<H", data, start + 0x18)[0]
        if start + pointer == pcir_offset:
            return start


def extract_from_dump(board, path, expected_sha256):
    data = path.read_bytes()
    digest = sha256(data)
    if digest != expected_sha256:
        raise ValueError(f"{path}: AP firmware hash mismatch")

    found = {}
    pos = 0
    while True:
        pcir = data.find(b"PCIR", pos)
        if pcir < 0:
            break
        pos = pcir + 4
        if pcir + 0x18 > len(data):
            continue
        structure_length = struct.unpack_from("<H", data, pcir + 0x0A)[0]
        if structure_length < 0x18 or pcir + structure_length > len(data):
            continue
        vendor, device = struct.unpack_from("<HH", data, pcir + 4)
        if vendor != 0x1002:
            continue
        start = find_rom_start(data, pcir)
        if start is None:
            continue
        image_length = struct.unpack_from("<H", data, pcir + 0x10)[0] * 512
        if not image_length or start + image_length > len(data):
            continue
        rom = data[start:start + image_length]
        if rom[:2] != b"\x55\xaa" or rom[2] * 512 != image_length:
            continue
        if sum(rom) & 0xFF:
            continue
        key = (vendor, device, sha256(rom))
        entry = found.setdefault(key, {
            "board": board,
            "vendor_id": f"{vendor:04x}",
            "device_id": f"{device:04x}",
            "bytes": image_length,
            "sha256": key[2],
            "source_ap_sha256": digest,
            "pcir_offsets": [],
            "rom_offsets": [],
        })
        entry["pcir_offsets"].append(pcir)
        entry["rom_offsets"].append(start)
    return list(found.values())


def main():
    firmware_root = ROOT / "images" / "recovery-firmware"
    manifest_path = firmware_root / "manifest.json"
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    sources = {}
    for recovery in manifest:
        for extracted in recovery.get("extracted", []):
            if extracted.get("kind") != "ap":
                continue
            board = extracted["board"]
            path = firmware_root / board / "ap.bin"
            if path.exists():
                sources[board] = (path, extracted["sha256"])

    if not sources:
        raise RuntimeError("No manifested AP firmware dumps are available")

    roms = []
    for board, (path, expected_sha) in sorted(sources.items()):
        roms.extend(extract_from_dump(board, path, expected_sha))

    # Persist one local copy per board and distinct ROM hash. Existing files
    # are accepted only when byte-identical; this prevents accidental overwrite.
    for item in roms:
        name = (f"option-rom-{item['vendor_id']}-{item['device_id']}-"
                f"{item['sha256'][:12]}.rom")
        target = firmware_root / item["board"] / name
        item["output"] = str(target.relative_to(ROOT))
        source = (firmware_root / item["board"] / "ap.bin").read_bytes()
        start = item["rom_offsets"][0]
        rom = source[start:start + item["bytes"]]
        if target.exists():
            if target.read_bytes() != rom:
                raise RuntimeError(f"Refusing to overwrite different ROM: {target}")
        else:
            target.write_bytes(rom)

    result = {
        "source": "images/recovery-firmware/manifest.json",
        "ap_dump_count": len(sources),
        "amd_rom_copy_count": len(roms),
        "roms": roms,
    }
    output = ROOT / "logs" / "recovery-amd-rom-inventory.json"
    output.parent.mkdir(exist_ok=True)
    output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(f"Validated AP dumps: {len(sources)}")
    print(f"AMD ROM copies (board/hash grouped): {len(roms)}")
    by_id = {}
    for item in roms:
        key = f"{item['vendor_id']}:{item['device_id']}"
        by_id.setdefault(key, set()).add(item["board"])
    for pci_id, boards in sorted(by_id.items()):
        print(f"{pci_id}: {len(boards)} board dumps")
    print(output)


if __name__ == "__main__":
    main()
