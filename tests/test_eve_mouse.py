"""Original Eve psmouse/evdev via Windows pointer messages and virtual AUX IRQ12."""
import ctypes as C
from ctypes import wintypes as W
import hashlib,json,re,struct,subprocess,time,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
def sha(p):
    with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
class Mouse(unittest.TestCase):
    def test_evdev(self):
        c=json.loads((ROOT/'docs/eve-userspace-evidence.json').read_text())['observations']['eve-identity']['command'].copy()
        c[0]=str(ROOT/'build/cros-box.exe')
        for flag in ('--kernel','--disk','--flash-readonly'):c[c.index(flag)+1]=str(ROOT/'images'/Path(c[c.index(flag)+1]).name)
        a=c.index('--append')+1
        script=('exec >/dev/kmsg 2>&1; mount -t proc proc /proc; mount -t sysfs sysfs /sys; '
                'cat /proc/bus/input/devices; '
                'for p in /sys/class/input/event*; do '
                "if grep -q '^PS/2 Generic Mouse$' $p/device/name; then "
                'echo PS2_MOUSE_READY; '
                'dd if=/dev/input/${p##*/} bs=24 count=6 | od -An -tx1 -v -N144 | '
                'while read line; do echo MOUSEHEX=$line; done; '
                'echo PS2_MOUSE_DONE; fi; done; sleep 60')
        c[a]=c[a].split('init=/bin/sh')[0]+'psmouse.proto=bare atkbd.reset=1 init=/bin/sh -- -c "'+script+'"'
        # Full ChromeOS boot plus host window-message delivery can exceed the
        # old 15-second VM deadline on a busy Windows host.
        c+=['--display','--ps2-keyboard','--ps2-mouse'];c[c.index('--run-seconds')+1]='30'
        sources=[Path(c[c.index(flag)+1]) for flag in ('--kernel','--disk','--flash-readonly')];before=list(map(sha,sources))
        self.assertEqual(before,['5b6ac80c65af6ecc39c6122bfa8eedccd79e631d4aad528f71cde57e56f9314b',
            '3931aa759548795818b08498946c16e5467be21ca98b83d4c3104beb15c8bb78',
            'c0b59a24a80ea6c2b7eb387632fd80f959ffe9bbbbc8a50e48375d648fda2e32'])
        log=ROOT/'logs/eve-mouse.log'
        with log.open('wb') as out:
            p=subprocess.Popen(c,stdout=out,stderr=subprocess.STDOUT,cwd=ROOT)
            try:
                end=time.monotonic()+10
                while time.monotonic()<end and p.poll() is None:
                    if b'] PS2_MOUSE_READY' in log.read_bytes():break
                    time.sleep(.05)
                self.assertIn(b'] PS2_MOUSE_READY',log.read_bytes())
                u=C.WinDLL('user32',use_last_error=True)
                u.FindWindowW.argtypes=[W.LPCWSTR,W.LPCWSTR];u.FindWindowW.restype=W.HWND
                u.GetWindowThreadProcessId.argtypes=[W.HWND,C.POINTER(W.DWORD)]
                u.PostMessageW.argtypes=[W.HWND,W.UINT,W.WPARAM,W.LPARAM];u.PostMessageW.restype=W.BOOL
                w=u.FindWindowW('CrOSBoxScanout',None);self.assertTrue(w)
                owner=W.DWORD();u.GetWindowThreadProcessId(w,C.byref(owner));self.assertEqual(owner.value,p.pid)
                # Reset presenter anchor, then move 10 right / 20 down with left held.
                self.assertTrue(u.PostMessageW(w,0x8,0,0))
                self.assertTrue(u.PostMessageW(w,0x200,0,100|(100<<16)))
                self.assertTrue(u.PostMessageW(w,0x201,1,110|(120<<16)))
                time.sleep(.1)
                self.assertTrue(u.PostMessageW(w,0x8,0,0))
                self.assertEqual(p.wait(timeout=40),0)
            finally:
                if p.poll() is None:p.kill();p.wait()
        raw=log.read_bytes();self.assertIn(b'] PS2_MOUSE_DONE',raw)
        data=bytes.fromhex(b' '.join(re.findall(rb'\] MOUSEHEX=([0-9a-f ]+)',raw)).decode())
        self.assertEqual(len(data),144)
        events=[struct.unpack_from('<HHi',data,i+16) for i in range(0,len(data),24)]
        self.assertEqual(events,[(1,272,1),(2,0,10),(2,1,20),(0,0,0),(1,272,0),(0,0,0)])
        self.assertEqual(before,list(map(sha,sources)))
        for bad in (b'PS/2 unsupported',b'PS/2 mouse unsupported',b'Kernel panic',b'PS/2 mouse service failed'):self.assertNotIn(bad,raw)
        (ROOT/'logs/eve-mouse.json').write_text(json.dumps(dict(scope=__doc__,command=c,exit_code=0,
            kernel_sha256=before[0],image_sha256=before[1],rom_sha256=before[2],log_sha256=sha(log),evdev_events=events),indent=2)+'\n')
if __name__=='__main__':unittest.main()
