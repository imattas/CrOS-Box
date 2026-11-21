"""Original Eve console key echo after instrumented init; not graphical login."""
import ctypes as C
from ctypes import wintypes as W
import json
from pathlib import Path
import struct
import subprocess
import time
import unittest

from test_eve_display import capture
from test_eve_normal_startup import root_hash, sha

ROOT = Path(__file__).resolve().parents[2]


def glyph(pixels, x, y):
    return b''.join(pixels[((y + row) * 1024 + x) * 4:
                          ((y + row) * 1024 + x + 8) * 4] for row in range(16))


class Console(unittest.TestCase):
    def test_original_console_key_echo(self):
        evidence = json.loads((ROOT / 'docs/eve-console-evidence.json').read_text())
        reference = evidence['runs']['eve-normal-console-ready']
        command = reference['command'].copy()
        command[0] = str(ROOT / 'vmm/build/cros-box.exe')
        for flag in ('--kernel', '--target', '--nvram', '--tpm-state', '--flash-readonly'):
            command[command.index(flag) + 1] = str(ROOT / 'images' / Path(command[command.index(flag) + 1]).name)
        sources = [Path(command[command.index(flag) + 1]) for flag in ('--target', '--kernel', '--flash-readonly')]
        before = [root_hash(sources[0]), sha(sources[1]), sha(sources[2])]
        self.assertEqual(before, reference['source_hashes'])
        log = ROOT / 'logs/eve-console-regression.log'
        screenshots = {}
        with log.open('wb') as output:
            process = subprocess.Popen(command, stdout=output, stderr=subprocess.STDOUT, cwd=ROOT)
            try:
                def wait_for(marker, seconds):
                    deadline = time.monotonic() + seconds
                    while process.poll() is None and time.monotonic() < deadline:
                        if marker in log.read_bytes():
                            return
                        time.sleep(.1)
                    self.fail('Missing guest marker: ' + repr(marker))

                wait_for(b'] NORMAL_INPUT_END', 95)
                raw = log.read_bytes()
                self.assertIn(b'] ID_INPUT_KEYBOARD=1', raw)
                self.assertIn(b'] POWERD_ROLE=internal_keyboard', raw)
                u = C.WinDLL('user32', use_last_error=True)
                u.FindWindowW.argtypes = [W.LPCWSTR, W.LPCWSTR]
                u.FindWindowW.restype = W.HWND
                u.GetWindowThreadProcessId.argtypes = [W.HWND, C.POINTER(W.DWORD)]
                u.PostMessageW.argtypes = [W.HWND, W.UINT, W.WPARAM, W.LPARAM]
                u.PostMessageW.restype = W.BOOL
                window = u.FindWindowW('CrOSBoxScanout', None)
                self.assertTrue(window)
                owner = W.DWORD()
                u.GetWindowThreadProcessId(window, C.byref(owner))
                self.assertEqual(owner.value, process.pid)

                def key(vk, scan, down):
                    flags = 1 | (scan << 16) | (0 if down else 3 << 30)
                    self.assertTrue(u.PostMessageW(window, 0x100 if down else 0x101, vk, flags))
                    time.sleep(.04)

                def screenshot(name):
                    pixels = capture(process.pid)
                    path = ROOT / ('logs/eve-console-regression-' + name + '.bmp')
                    header = struct.pack('<2sIHHI', b'BM', 54 + len(pixels), 0, 0, 54)
                    header += struct.pack('<IiiHHIIiiII', 40, 1024, -768, 1, 32, 0, len(pixels), 0, 0, 0, 0)
                    path.write_bytes(header + pixels)
                    screenshots[name] = dict(path=str(path.relative_to(ROOT)), sha256=sha(path))
                    return pixels

                for vk, scan in ((0x11, 29), (0x12, 56), (0x71, 60)):
                    key(vk, scan, True)
                for vk, scan in ((0x71, 60), (0x12, 56), (0x11, 29)):
                    key(vk, scan, False)
                wait_for(b'Windows scanout presented', 45)
                time.sleep(2)
                prompt = screenshot('prompt')
                key(0x41, 30, True)
                key(0x41, 30, False)
                time.sleep(3)
                typed = screenshot('typed')
                # Original fixed 8x16 font at this profile's 1024x768 mode.
                # Compare the echoed 'a' to the 'a' in the existing "Have" line,
                # not just to changed pixels that could be a blinking cursor.
                expected_a = glyph(prompt, 8, 416)
                self.assertGreater(len(set(expected_a)), 1)
                self.assertEqual(glyph(typed, 136, 448), expected_a)
                self.assertNotEqual(glyph(prompt, 136, 448), expected_a)
                self.assertEqual(prompt[:448 * 1024 * 4], typed[:448 * 1024 * 4])
                self.assertEqual(process.wait(timeout=40), 0)
            finally:
                if process.poll() is None:
                    process.kill()
                    process.wait()
        self.assertEqual(before, [root_hash(sources[0]), sha(sources[1]), sha(sources[2])])
        raw = log.read_bytes()
        for bad in (b'Kernel panic', b'PS/2 unsupported', b'PS/2 key transfer failed', b'VirtIO GPU command rejected'):
            self.assertNotIn(bad, raw)
        (ROOT / 'logs/eve-console-regression.json').write_text(json.dumps(dict(
            scope=__doc__, command=command, exit_code=0, source_hashes=before,
            log_sha256=sha(log), screenshots=screenshots,
            glyph_check='Echoed a matches original Have-line a; preceding text unchanged'), indent=2) + '\n')


if __name__ == '__main__':
    unittest.main()
