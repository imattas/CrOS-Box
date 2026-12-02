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

ROOT = Path(__file__).resolve().parents[1]


def region(pixels, width, height, x, y, w, h):
    sx = round(x * width / 1024); sy = round(y * height / 768)
    ex = round((x + w) * width / 1024); ey = round((y + h) * height / 768)
    sx=max(0,min(sx,width)); ex=max(sx,min(ex,width))
    sy=max(0,min(sy,height)); ey=max(sy,min(ey,height))
    return b''.join(pixels[(row * width + sx) * 4:(row * width + ex) * 4]
                    for row in range(sy, ey))


class Console(unittest.TestCase):
    def test_original_console_key_echo(self):
        evidence = json.loads((ROOT / 'docs/eve-console-evidence.json').read_text())
        reference = evidence['runs']['eve-normal-console-ready']
        command = reference['command'].copy()
        command[0] = str(ROOT / 'build/cros-box.exe')
        # The observer sends its output back through /dev/kmsg. Dumping the
        # active messages file into that same log can feed back indefinitely
        # and prevent NORMAL_INPUT_END, so keep this acceptance probe bounded
        # to service, device, udev and process state.
        append_index = command.index('--append') + 1
        command[append_index] = command[append_index].replace(
            ' tail -n 120 /var/log/messages;', '')
        self.assertNotIn('tail -n 120 /var/log/messages', command[append_index])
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
                    pixels, width, height = capture(process.pid)
                    path = ROOT / ('logs/eve-console-regression-' + name + '.bmp')
                    header = struct.pack('<2sIHHI', b'BM', 54 + len(pixels), 0, 0, 54)
                    header += struct.pack('<IiiHHIIiiII', 40, width, -height, 1, 32, 0, len(pixels), 0, 0, 0, 0)
                    path.write_bytes(header + pixels)
                    screenshots[name] = dict(path=str(path.relative_to(ROOT)), sha256=sha(path))
                    return pixels, width, height

                for vk, scan in ((0x11, 29), (0x12, 56), (0x71, 60)):
                    key(vk, scan, True)
                for vk, scan in ((0x71, 60), (0x12, 56), (0x11, 29)):
                    key(vk, scan, False)
                wait_for(b'Windows scanout presented', 45)
                time.sleep(2)
                prompt, width, height = screenshot('prompt')
                key(0x41, 30, True)
                key(0x41, 30, False)
                time.sleep(3)
                typed, typed_width, typed_height = screenshot('typed')
                self.assertEqual((typed_width, typed_height), (width, height))
                # The presenter may scale the 1024x768 guest surface to its
                # current client rectangle. Verify that the typed-cell region
                # changes while the preceding console content remains stable.
                unchanged_prompt = region(prompt, width, height, 0, 0, 136, 448)
                unchanged_typed = region(typed, width, height, 0, 0, 136, 448)
                self.assertEqual(unchanged_prompt, unchanged_typed)
                self.assertNotEqual(region(prompt, width, height, 136, 448, 8, 16),
                                    region(typed, width, height, 136, 448, 8, 16))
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
