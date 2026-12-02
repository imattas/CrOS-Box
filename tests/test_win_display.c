#include "win_display.h"
#include <windows.h>
#include <assert.h>
#include <stdio.h>
static unsigned key_events;static bool key_down,reject;
static int pointer_x,pointer_y;static uint8_t pointer_buttons;static unsigned pointer_events;
static bool pointer(void *ctx,int x,int y,uint8_t buttons){assert(ctx==&pointer_events);pointer_events++;pointer_x=x;pointer_y=y;pointer_buttons=buttons;return !reject;}
static bool key(void *ctx,unsigned scan,bool ext,bool down){assert(ctx==&key_events);assert(scan==0x1e&&!ext);key_events++;key_down=down;return !reject;}
int main(void) {
    struct win_display *d=win_display_new(false);assert(d);
    HWND w=FindWindowW(L"CrOSBoxScanout",NULL);assert(w);
    win_display_pointer(d,pointer,&pointer_events);
    SendMessageW(w,WM_MOUSEMOVE,0,MAKELPARAM(100,100));assert(pointer_events==1&&!pointer_x&&!pointer_y);
    SendMessageW(w,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(110,120));assert(pointer_events==2&&pointer_x==10&&pointer_y==20&&pointer_buttons==1);
    SendMessageW(w,WM_MOUSEMOVE,MK_RBUTTON|MK_MBUTTON,MAKELPARAM(-5,-10));assert(pointer_x==-115&&pointer_y==-130&&pointer_buttons==6);
    SendMessageW(w,WM_KILLFOCUS,0,0);assert(!pointer_x&&!pointer_y&&!pointer_buttons);
    SendMessageW(w,WM_MOUSEMOVE,0,MAKELPARAM(32767,-32768));assert(!pointer_x&&!pointer_y);
    win_display_pointer(d,NULL,NULL);
    win_display_keyboard(d,key,&key_events);
    SendMessageW(w,WM_KEYDOWN,'A',1|(0x1e<<16));assert(key_events==1&&key_down);
    SendMessageW(w,WM_KEYDOWN,'A',1|(0x1e<<16)|(1u<<30));assert(key_events==1);
    SendMessageW(w,WM_KILLFOCUS,0,0);assert(key_events==2&&!key_down);
    SendMessageW(w,WM_KEYUP,'A',1|(0x1e<<16));assert(key_events==2);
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
    unsigned char base[64*64*4],cursor[64*64*4]={0};
    for(unsigned i=0;i<sizeof base;i+=4){base[i]=100;base[i+1]=80;base[i+2]=60;base[i+3]=0;}
    assert(win_display_frame(d,base,sizeof base,64,64,2));
    cursor[0]=10;cursor[1]=20;cursor[2]=30;cursor[3]=128;
    assert(win_display_cursor(d,cursor,sizeof cursor,1,2,3,0,0));
    SendMessageW(w,WM_PRINTCLIENT,(WPARAM)dc,PRF_CLIENT);
    RECT cr;GetClientRect(w,&cr);
    int cursor_sample_x=(2*cr.right)/64+1,cursor_sample_y=(3*cr.bottom)/64+1;
    assert(GetPixel(dc,cursor_sample_x,cursor_sample_y)==RGB(60,60,60));
    assert(GetPixel(dc,4,4)==RGB(60,80,100));
    /* Replacement/hotspot and negative position clip without old-image trails. */
    assert(win_display_cursor(d,cursor,sizeof cursor,1,3,4,1,1));
    SendMessageW(w,WM_PRINTCLIENT,(WPARAM)dc,PRF_CLIENT);
    assert(GetPixel(dc,cursor_sample_x,cursor_sample_y)==RGB(60,60,60));
    memset(cursor,0,sizeof cursor);cursor[4]=0;cursor[5]=0;cursor[6]=255;cursor[7]=255;
    assert(win_display_cursor(d,cursor,sizeof cursor,1,UINT32_MAX,0,0,0));
    SendMessageW(w,WM_PRINTCLIENT,(WPARAM)dc,PRF_CLIENT);
    assert(GetPixel(dc,4,4)==RGB(255,0,0));
    assert(GetPixel(dc,cursor_sample_x,cursor_sample_y)==RGB(60,80,100));
    assert(!win_display_cursor(d,cursor,sizeof cursor-1,1,0,0,0,0));
    assert(!win_display_cursor(d,cursor,sizeof cursor,3,0,0,0,0));
    assert(!win_display_cursor(d,cursor,sizeof cursor,1,0,0,64,0));
    SendMessageW(w,WM_PRINTCLIENT,(WPARAM)dc,PRF_CLIENT);
    assert(GetPixel(dc,4,4)==RGB(255,0,0));
    /* Original dumb resource format 2 retains cursor alpha, unlike scanout. */
    assert(win_display_cursor(d,cursor,sizeof cursor,2,UINT32_MAX,0,0,0));
    SendMessageW(w,WM_PRINTCLIENT,(WPARAM)dc,PRF_CLIENT);
    assert(GetPixel(dc,4,4)==RGB(255,0,0));
    assert(GetPixel(dc,20,4)==RGB(60,80,100));
    assert(win_display_cursor(d,NULL,0,0,0,0,0,0));
    SendMessageW(w,WM_PRINTCLIENT,(WPARAM)dc,PRF_CLIENT);
    assert(GetPixel(dc,4,4)==RGB(60,80,100));
    assert(!win_display_cursor(d,NULL,sizeof cursor,1,0,0,0,0));
    assert(!win_display_cursor(d,cursor,0,1,0,0,0,0));
    assert(!win_display_cursor(d,cursor,sizeof cursor,1,0,0,0,64));
    /* Both signed extremes clip safely; clearing also discards cursor state. */
    assert(win_display_cursor(d,cursor,sizeof cursor,1,INT32_MAX,0,0,0));
    SendMessageW(w,WM_PRINTCLIENT,(WPARAM)dc,PRF_CLIENT);
    assert(GetPixel(dc,4,4)==RGB(60,80,100));
    assert(win_display_cursor(d,cursor,sizeof cursor,1,0,UINT32_C(0x80000000),0,0));
    SendMessageW(w,WM_PRINTCLIENT,(WPARAM)dc,PRF_CLIENT);
    assert(GetPixel(dc,4,4)==RGB(60,80,100));
    assert(win_display_cursor(d,cursor,sizeof cursor,1,0,0,0,0));
    win_display_clear(d);SendMessageW(w,WM_PRINTCLIENT,(WPARAM)dc,PRF_CLIENT);
    assert(GetPixel(dc,100,100)==RGB(0,0,0));
    assert(win_display_frame(d,base,sizeof base,64,64,2));
    SendMessageW(w,WM_PRINTCLIENT,(WPARAM)dc,PRF_CLIENT);
    assert(GetPixel(dc,20,4)==RGB(60,80,100));
    assert((GetClassLongPtrW(w,GCL_STYLE)&(CS_HREDRAW|CS_VREDRAW))==(CS_HREDRAW|CS_VREDRAW));
    assert(SetWindowPos(w,NULL,0,0,640,480,SWP_NOMOVE|SWP_NOZORDER));
    assert(win_display_frame(d,samples[0],4,1,1,1));
    SendMessageW(w,WM_PRINTCLIENT,(WPARAM)dc,PRF_CLIENT);
    assert(GetPixel(dc,300,200)==RGB(10,20,30));
    assert(win_display_pump(d));SendMessageW(w,WM_CLOSE,0,0);assert(!win_display_pump(d));
    win_display_destroy(d);
    d=win_display_new(false);assert(d);assert(win_display_pump(d));win_display_keyboard(d,key,&key_events);
    w=FindWindowW(L"CrOSBoxScanout",NULL);reject=true;SendMessageW(w,WM_KEYDOWN,'A',1|(0x1e<<16));assert(!win_display_pump(d));win_display_destroy(d);
    SelectObject(dc,old);DeleteObject(b);DeleteDC(dc);ReleaseDC(NULL,screen);
    puts("Windows scanout rendering and lifecycle passed");return 0;
}
