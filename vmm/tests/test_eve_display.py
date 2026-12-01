"""Original Eve modetest pixels in the Windows presenter; not a ChromeOS desktop."""
import ctypes as C
from ctypes import wintypes as W
import hashlib,json,subprocess,time,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
class Display(unittest.TestCase):
    def test_original_cursor(self):
        record=json.loads((ROOT/'docs/virtio-control-evidence.json').read_text())['original_guest_modeset_regression']
        cmd=record['command'].copy();cmd[0]=str(ROOT/'vmm/build/cros-box.exe')
        for flag in ('--kernel','--disk'):cmd[cmd.index(flag)+1]=str(ROOT/'images'/Path(cmd[cmd.index(flag)+1]).name)
        a=cmd.index('--append')+1
        cmd[a]=cmd[a].replace("printf '\\n' |", "{ sleep 15; printf '\\n'; } |")
        cmd[cmd.index('--run-seconds')+1]='8';cmd+=['--display']
        def sha(p):
            with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
        sources=[Path(cmd[cmd.index(f)+1]) for f in ('--kernel','--disk')]
        before=list(map(sha,sources));self.assertEqual(before,[record['kernel_sha256'],record['image_sha256']])
        captures=[];logs=[];commands=[]
        for cursor in (False,True):
            run=cmd.copy()
            if cursor:run[a]=run[a].replace('-s ${connector}:1024x768','-s ${connector}:1024x768 -C')
            log=ROOT/('logs/eve-cursor-visible.log' if cursor else 'logs/eve-cursor-base.log')
            with log.open('wb') as out:
                p=subprocess.Popen(run,stdout=out,stderr=subprocess.STDOUT,cwd=ROOT)
                try:
                    marker=b'VirtIO cursor state applied opcode=0x301' if cursor else b'Windows scanout presented 1024x768'
                    deadline=time.monotonic()+6
                    while time.monotonic()<deadline and p.poll() is None:
                        if marker in log.read_bytes():break
                        time.sleep(.05)
                    self.assertIn(marker,log.read_bytes())
                    time.sleep(.6);captures.append(capture(p.pid))
                    if cursor:time.sleep(.4);captures.append(capture(p.pid))
                    self.assertEqual(p.wait(timeout=15),0)
                finally:
                    if p.poll() is None:p.kill();p.wait()
            raw=log.read_bytes()
            for bad in (b'GPU command rejected',b'presenter failed',b'Kernel panic',b'MMIO emulation failed'):self.assertNotIn(bad,raw)
            logs.append(dict(path=str(log.relative_to(ROOT)),sha256=sha(log)));commands.append(run)
        base,cap_w,cap_h=captures[0];bounds=[]
        for data,w,h in captures[1:]:
            self.assertEqual((w,h),(cap_w,cap_h))
            changed=[i//4 for i in range(0,len(data),4) if data[i:i+3]!=base[i:i+3]]
            expected_w=round(64*cap_w/1024);expected_h=round(64*cap_h/768)
            # PrintWindow can include one antialiased edge row/column when the
            # guest cursor is scaled to a non-native client area.
            self.assertGreaterEqual(len(changed),expected_w*expected_h)
            self.assertLessEqual(len(changed),(expected_w+1)*(expected_h+1))
            xs=[i%cap_w for i in changed];ys=[i//cap_w for i in changed]
            bounds.append([min(xs),min(ys),max(xs),max(ys)])
            self.assertIn(max(xs)-min(xs)+1,(expected_w,expected_w+1))
            self.assertIn(max(ys)-min(ys)+1,(expected_h,expected_h+1))
            # Original modetest's 0x77 translucent white square, blended over
            # its independently captured original SMPTE frame; no trails.
            for pixel in changed:
                for channel in range(3):
                    i=pixel*4+channel
                    self.assertEqual(data[i],119+(136*base[i]+127)//255)
        self.assertNotEqual(bounds[0],bounds[1])
        raw=(ROOT/'logs/eve-cursor-visible.log').read_bytes()
        self.assertIn(b'queue=1 opcode=0x300',raw);self.assertIn(b'format=2',raw)
        self.assertGreater(raw.count(b'VirtIO cursor state applied opcode=0x301'),20)
        self.assertEqual(before,list(map(sha,sources)))
        (ROOT/'logs/eve-cursor-display.json').write_text(json.dumps(dict(
            scope='Original Eve modetest cursor rendering and movement; diagnostic init, no graphical login or mouse input',
            commands=commands,source_sha256=before,logs=logs,cursor_bounds=bounds,
            capture_sha256=[hashlib.sha256(c[0]).hexdigest() for c in captures]),indent=2)+'\n')
    def test_original_frecon(self):
        record=json.loads((ROOT/'docs/virtio-control-evidence.json').read_text())['original_guest_modeset_regression']
        cmd=record['command'].copy();cmd[0]=str(ROOT/'vmm/build/cros-box.exe')
        for flag in ('--kernel','--disk'):cmd[cmd.index(flag)+1]=str(ROOT/'images'/Path(cmd[cmd.index(flag)+1]).name)
        a=cmd.index('--append')+1
        script=('exec >/dev/kmsg 2>&1; mount -t proc proc /proc; mount -t sysfs sysfs /sys; '
            'mount -t tmpfs tmpfs /run; mkdir -p /run/frecon /dev/pts; mount -t devpts devpts /dev/pts; '
            '/sbin/modprobe virtio_gpu; echo MODPROBE_RC=$?; /sbin/frecon --enable-vts --no-login & '
            'sleep 1; if test -L /run/frecon/vt1; then echo FRECON_READY; sleep 3; '
            'echo ORIGINAL_FRECON_DIAGNOSTIC >/run/frecon/vt1; echo WRITE_RC=$?; fi; sleep 60')
        cmd[a]=cmd[a].split('init=/bin/sh')[0]+'init=/bin/sh -- -c "'+script+'"'
        cmd[cmd.index('--run-seconds')+1]='12';cmd+=['--display']
        def sha(p):
            with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
        sources=[Path(cmd[cmd.index(f)+1]) for f in ('--kernel','--disk')]
        before=list(map(sha,sources));self.assertEqual(before,[record['kernel_sha256'],record['image_sha256']])
        log=ROOT/'logs/eve-frecon-display.log';screenshot=ROOT/'logs/eve-frecon-display.bmp'
        with log.open('wb') as out:
            p=subprocess.Popen(cmd,stdout=out,stderr=subprocess.STDOUT,cwd=ROOT)
            try:
                deadline=time.monotonic()+10
                while time.monotonic()<deadline and p.poll() is None:
                    if b'] FRECON_READY' in log.read_bytes():break
                    time.sleep(.1)
                self.assertIn(b'] FRECON_READY',log.read_bytes())
                blank,cap_w,cap_h=capture(p.pid)
                while time.monotonic()<deadline and p.poll() is None:
                    raw=log.read_bytes()
                    if b'] WRITE_RC=0' in raw and raw.count(b'Windows scanout presented')>=3:break
                    time.sleep(.1)
                self.assertIn(b'] WRITE_RC=0',log.read_bytes())
                data,w,h=capture(p.pid);self.assertEqual((w,h),(cap_w,cap_h));self.assertNotEqual(data,blank)
                self.assertGreater(sum(data[(y*w+x)*4]>0 for y in range(min(16,h)) for x in range(min(240,w))),100)
                self.assertFalse(any(data[w*32*4:]))
                import struct
                header=struct.pack('<2sIHHI',b'BM',54+len(data),0,0,54)+struct.pack('<IiiHHIIiiII',40,w,-h,1,32,0,len(data),0,0,0,0)
                screenshot.write_bytes(header+data)
                self.assertEqual(p.wait(timeout=20),0)
            finally:
                if p.poll() is None:p.kill();p.wait()
        raw=log.read_bytes();self.assertIn(b'Frecon using drm driver virtio_gpu',raw)
        for bad in (b'GPU command rejected',b'Could not create splash term',b'Failed to open pty',b'Kernel panic'):self.assertNotIn(bad,raw)
        self.assertEqual(before,list(map(sha,sources)))
        (ROOT/'logs/eve-frecon-display.json').write_text(json.dumps(dict(scope='Original frecon rendering diagnostic text; no login or input forwarding',
            command=cmd,exit_code=p.returncode,kernel_sha256=before[0],image_sha256=before[1],log_sha256=sha(log),screenshot_sha256=sha(screenshot)),indent=2)+'\n')
    def test_scope(self):
        for args in ([],['--kernel','missing'],['--self-test','--virtio-gpu-2d']):
            p=subprocess.run([str(ROOT/'vmm/build/cros-box.exe'),'--display',*args],capture_output=True,timeout=5)
            self.assertEqual(p.returncode,2)
            self.assertIn(b'Display requires --virtio-gpu-2d kernel boot',p.stderr)
    def test_original_pixels(self):
        record=json.loads((ROOT/'docs/virtio-control-evidence.json').read_text())['original_guest_modeset_regression']
        cmd=record['command'].copy();cmd[0]=str(ROOT/'vmm/build/cros-box.exe')
        for flag in ('--kernel','--disk'):cmd[cmd.index(flag)+1]=str(ROOT/'images'/Path(cmd[cmd.index(flag)+1]).name)
        a=cmd.index('--append')+1
        cmd[a]=cmd[a].replace("printf '\\n' |", "{ sleep 15; printf '\\n'; } |")
        cmd+=['--display']
        log=ROOT/'logs/eve-display.log'; screenshot=ROOT/'logs/eve-display.bmp'
        def sha(p):
            with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
        sources=[Path(cmd[cmd.index(f)+1]) for f in ('--kernel','--disk')]
        before=list(map(sha,sources));self.assertEqual(before,[record['kernel_sha256'],record['image_sha256']])
        with log.open('wb') as out:
            p=subprocess.Popen(cmd,stdout=out,stderr=subprocess.STDOUT,cwd=ROOT)
            try:
                deadline=time.monotonic()+20
                while time.monotonic()<deadline and p.poll() is None:
                    if b'Windows scanout presented 1024x768' in log.read_bytes():break
                    time.sleep(.1)
                self.assertIn(b'Windows scanout presented 1024x768',log.read_bytes())
                # Capture the actual window through PrintWindow, not device RAM.
                data,w,h=capture(p.pid)
                import struct
                header=struct.pack('<2sIHHI',b'BM',54+len(data),0,0,54)+struct.pack('<IiiHHIIiiII',40,w,-h,1,32,0,len(data),0,0,0,0)
                screenshot.write_bytes(header+data)
                self.assertGreater(len(set(data[i:i+4] for i in range(0,len(data),4))),4)
                # Retained original modetest SMPTE pattern: validates channel order
                # and orientation, not just that a nonempty bitmap was returned.
                for x,y,bgr in [(70,100,(192,192,192)),(210,100,(0,192,192)),
                    (350,100,(192,192,0)),(500,100,(0,192,0)),(650,100,(192,0,192)),
                    (800,100,(0,0,192)),(950,100,(192,0,0)),(210,650,(255,255,255)),
                    (70,550,(192,0,0))]:
                    sx=min(w-1,int((x+0.5)*w/1024));sy=min(h-1,int((y+0.5)*h/768))
                    start=(sy*w+sx)*4;self.assertEqual(data[start:start+3],bytes(bgr))
                self.assertEqual(p.wait(timeout=35),0)
            finally:
                if p.poll() is None:p.kill();p.wait()
        raw=log.read_bytes()
        self.assertIn(b'MODETEST_RC=0',raw);self.assertIn(b'[drm] Initialized virtio_gpu',raw)
        for bad in (b'GPU command rejected',b'Windows presenter failed',b'Kernel panic'):self.assertNotIn(bad,raw)
        self.assertEqual(before,list(map(sha,sources)))
        (ROOT/'logs/eve-display.json').write_text(json.dumps(dict(scope=__doc__,command=cmd,exit_code=p.returncode,
            kernel_sha256=before[0],image_sha256=before[1],log_sha256=sha(log),screenshot_sha256=sha(screenshot)),indent=2)+'\n')
def capture(pid):
    u=C.WinDLL('user32',use_last_error=True);g=C.WinDLL('gdi32',use_last_error=True)
    u.FindWindowW.argtypes=[W.LPCWSTR,W.LPCWSTR];u.FindWindowW.restype=W.HWND
    u.GetWindowThreadProcessId.argtypes=[W.HWND,C.POINTER(W.DWORD)]
    u.GetDC.argtypes=[W.HWND];u.GetDC.restype=W.HDC
    u.ReleaseDC.argtypes=[W.HWND,W.HDC]
    u.PrintWindow.argtypes=[W.HWND,W.HDC,W.UINT];u.PrintWindow.restype=W.BOOL
    g.CreateCompatibleDC.argtypes=[W.HDC];g.CreateCompatibleDC.restype=W.HDC
    g.CreateDIBSection.argtypes=[W.HDC,C.c_void_p,W.UINT,C.POINTER(C.c_void_p),W.HANDLE,W.DWORD];g.CreateDIBSection.restype=W.HBITMAP
    g.SelectObject.argtypes=[W.HDC,W.HANDLE];g.SelectObject.restype=W.HANDLE
    g.DeleteObject.argtypes=[W.HANDLE];g.DeleteDC.argtypes=[W.HDC]
    w=u.FindWindowW('CrOSBoxScanout',None);assert w
    owner=W.DWORD();u.GetWindowThreadProcessId(w,C.byref(owner));assert owner.value==pid
    import struct
    rect=W.RECT();assert u.GetClientRect(w,C.byref(rect));width,height=rect.right-rect.left,rect.bottom-rect.top
    assert width>0 and height>0
    info=C.create_string_buffer(struct.pack('<IiiHHIIiiII',40,width,-height,1,32,0,0,0,0,0,0))
    screen=u.GetDC(w);dc=g.CreateCompatibleDC(screen);bits=C.c_void_p()
    bitmap=g.CreateDIBSection(screen,info,0,C.byref(bits),None,0);assert bitmap and bits.value
    old=g.SelectObject(dc,bitmap)
    try:
        assert u.PrintWindow(w,dc,1) # PW_CLIENTONLY marshals drawing across processes
        g.GdiFlush()
        return C.string_at(bits,width*height*4),width,height
    finally:
        g.SelectObject(dc,old);g.DeleteObject(bitmap);g.DeleteDC(dc);u.ReleaseDC(w,screen)
if __name__=='__main__':unittest.main()
