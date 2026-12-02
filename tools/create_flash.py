"""Create exclusive VM-owned flash state from a preserved 16 MiB AP image."""
import argparse
import os
from pathlib import Path

def create_flash(source, target):
    data = source.read_bytes()
    if len(data) != 16 * 1024 * 1024:
        raise ValueError('AP source must be exactly 16 MiB')
    header = b'CrOSBox-FLASH-1\0' + bytes(16)
    assert len(header) == 32
    with target.open('xb') as f:
        f.write(header); f.write(data); f.flush(); os.fsync(f.fileno())

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('target', type=Path)
    args = parser.parse_args()
    create_flash(args.source, args.target)
