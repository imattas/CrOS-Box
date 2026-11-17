"""Create a new, zero-filled sparse image; never overwrite an existing path."""
import argparse
import os
from pathlib import Path

def create_disk(path: Path, size: int):
    if size < 512 or size % 512:
        raise ValueError('Size must be a positive multiple of 512 bytes')
    with path.open('xb') as f:
        if os.name == 'nt':
            import ctypes
            from ctypes import wintypes
            import msvcrt
            kernel = ctypes.WinDLL('kernel32', use_last_error=True)
            ioctl = kernel.DeviceIoControl
            ioctl.argtypes = [wintypes.HANDLE, wintypes.DWORD, wintypes.LPVOID, wintypes.DWORD,
                              wintypes.LPVOID, wintypes.DWORD, ctypes.POINTER(wintypes.DWORD), wintypes.LPVOID]
            ioctl.restype = wintypes.BOOL
            returned = wintypes.DWORD()
            if not ioctl(msvcrt.get_osfhandle(f.fileno()), 0x900c4, None, 0, None, 0, ctypes.byref(returned), None):
                raise ctypes.WinError(ctypes.get_last_error())
            # CPython's Windows truncate path can explicitly zero-extend a file.
            # SetEndOfFile preserves sparse holes instead of writing gigabytes.
            seek = kernel.SetFilePointerEx
            seek.argtypes = [wintypes.HANDLE, ctypes.c_longlong, ctypes.c_void_p, wintypes.DWORD]
            seek.restype = wintypes.BOOL
            end = kernel.SetEndOfFile
            end.argtypes = [wintypes.HANDLE]
            end.restype = wintypes.BOOL
            handle = msvcrt.get_osfhandle(f.fileno())
            if not seek(handle, size, None, 0) or not end(handle):
                raise ctypes.WinError(ctypes.get_last_error())
        else:
            f.truncate(size)
        f.flush()
        os.fsync(f.fileno())

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('path', type=Path)
    parser.add_argument('--gib', type=int, default=64)
    args = parser.parse_args()
    if not 1 <= args.gib <= 1024:
        parser.error('--gib must be between 1 and 1024')
    create_disk(args.path, args.gib*1024**3)
    print(f'Created {args.gib} GiB sparse virtual disk: {args.path}')
