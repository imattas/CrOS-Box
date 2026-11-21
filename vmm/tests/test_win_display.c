#include "win_display.h"
#include <windows.h>
#include <assert.h>
#include <stdio.h>
int main(void) {
    struct win_display *d=win_display_new(false);assert(d);
    HWND w=FindWindowW(L"CrOSBoxScanout",NULL);assert(w);
    const unsigned formats[]={1,2,3,4,67,68,121,134};
    const unsigned char samples[][4]={{30,20,10,99},{30,20,10,99},{99,10,20,30},{99,10,20,30},
        {10,20,30,99},{99,30,20,10},{99,30,20,10},{10,20,30,99}};
    /* WM_PRINTCLIENT exercises the same paint path into a real GDI bitmap. */
    HDC screen=GetDC(NULL),dc=CreateCompatibleDC(screen);
    HBITMAP b=CreateCompatibleBitmap(screen,1024,768);assert(b);
    HGDIOBJ old=SelectObject(dc,b);
    for(unsigned i=0;i<8;i++) {
        unsigned char p[8];memcpy(p,samples[i],4);memset(p+4,0,4);
        assert(win_display_frame(d,p,8,1,2,formats[i]));
        memset(p,255,8); /* presenter owns a copy */
        SendMessageW(w,WM_PRINTCLIENT,(WPARAM)dc,PRF_CLIENT);
        assert(GetPixel(dc,100,100)==RGB(10,20,30));
        assert(GetPixel(dc,100,700)==RGB(0,0,0));
        assert(!win_display_frame(d,p,7,1,2,formats[i]));
        assert(!win_display_frame(d,p,8,1,2,999));
        assert(!win_display_frame(d,NULL,8,1,2,formats[i]));
        assert(!win_display_frame(d,p,0,0,2,formats[i]));
        assert(!win_display_frame(d,p,8,4097,2,formats[i]));
        SendMessageW(w,WM_PRINTCLIENT,(WPARAM)dc,PRF_CLIENT);
        assert(GetPixel(dc,100,100)==RGB(10,20,30));
    }
    win_display_clear(d);SendMessageW(w,WM_PRINTCLIENT,(WPARAM)dc,PRF_CLIENT);
    assert(GetPixel(dc,100,100)==RGB(0,0,0));
    assert((GetClassLongPtrW(w,GCL_STYLE)&(CS_HREDRAW|CS_VREDRAW))==(CS_HREDRAW|CS_VREDRAW));
    assert(SetWindowPos(w,NULL,0,0,640,480,SWP_NOMOVE|SWP_NOZORDER));
    assert(win_display_frame(d,samples[0],4,1,1,1));
    SendMessageW(w,WM_PRINTCLIENT,(WPARAM)dc,PRF_CLIENT);
    assert(GetPixel(dc,300,200)==RGB(10,20,30));
    assert(win_display_pump(d));SendMessageW(w,WM_CLOSE,0,0);assert(!win_display_pump(d));
    win_display_destroy(d);
    d=win_display_new(false);assert(d);assert(win_display_pump(d));win_display_destroy(d);
    SelectObject(dc,old);DeleteObject(b);DeleteDC(dc);ReleaseDC(NULL,screen);
    puts("Windows scanout rendering and lifecycle passed");return 0;
}
