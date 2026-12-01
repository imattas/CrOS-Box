#include "win_display.h"
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
struct win_display {HWND window;uint8_t *pixels,*composed;uint32_t w,h;bool closed,failed;
 uint8_t cursor[64*64*4];bool cursor_visible;int64_t cursor_x,cursor_y;
 bool held[512];bool (*key)(void *,unsigned,bool,bool);void *key_context;
 bool pointer_position;int pointer_x,pointer_y;
 bool (*pointer)(void *,int,int,uint8_t);void *pointer_context;};
static void paint(struct win_display *d,HDC dc) {
    RECT r;if(!GetClientRect(d->window,&r)){d->failed=true;return;}
    if(!d->pixels){if(!FillRect(dc,&r,(HBRUSH)GetStockObject(BLACK_BRUSH)))d->failed=true;return;}
    memcpy(d->composed,d->pixels,(size_t)d->w*d->h*4);
    if(d->cursor_visible)for(unsigned cy=0;cy<64;cy++)for(unsigned cx=0;cx<64;cx++) {
        int64_t x=d->cursor_x+cx,y=d->cursor_y+cy;
        if(x<0||y<0||x>=d->w||y>=d->h)continue;
        const uint8_t *s=d->cursor+4*(cy*64+cx);
        uint8_t *p=d->composed+4*((size_t)y*d->w+(size_t)x);
        for(unsigned c=0;c<3;c++) {
            unsigned value=s[c]+((255-s[3])*p[c]+127)/255;
            p[c]=(uint8_t)(value>255?255:value);
        }
    }
    BITMAPINFO info={0};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=(LONG)d->w;info.bmiHeader.biHeight=-(LONG)d->h;
    info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
    if(r.right<=0||r.bottom<=0)return;
    SetStretchBltMode(dc,COLORONCOLOR);
    int lines=StretchDIBits(dc,0,0,r.right,r.bottom,0,0,(int)d->w,(int)d->h,
                          d->composed,&info,DIB_RGB_COLORS,SRCCOPY);
    if(!lines||lines==(int)GDI_ERROR)d->failed=true;
}
static LRESULT CALLBACK procedure(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
    struct win_display *d=(void *)GetWindowLongPtrW(w,GWLP_USERDATA);
    if(msg==WM_NCCREATE){d=((CREATESTRUCTW *)lp)->lpCreateParams;d->window=w;SetWindowLongPtrW(w,GWLP_USERDATA,(LONG_PTR)d);}
    if(d) {
        if(d->pointer&&(msg==WM_MOUSEMOVE||msg==WM_LBUTTONDOWN||msg==WM_LBUTTONUP||
           msg==WM_RBUTTONDOWN||msg==WM_RBUTTONUP||msg==WM_MBUTTONDOWN||msg==WM_MBUTTONUP)) {
            int x=(int16_t)LOWORD(lp),y=(int16_t)HIWORD(lp);
            uint8_t buttons=(uint8_t)((wp&MK_LBUTTON?1:0)|(wp&MK_RBUTTON?2:0)|(wp&MK_MBUTTON?4:0));
            if(!d->pointer(d->pointer_context,d->pointer_position?x-d->pointer_x:0,
                d->pointer_position?y-d->pointer_y:0,buttons))d->failed=true;
            d->pointer_position=true;d->pointer_x=x;d->pointer_y=y;return 0;
        }
        if(d->pointer&&msg==WM_KILLFOCUS){
            d->pointer_position=false;if(!d->pointer(d->pointer_context,0,0,0))d->failed=true;
        }
        if(d->key&&(msg==WM_KEYDOWN||msg==WM_KEYUP||msg==WM_SYSKEYDOWN||msg==WM_SYSKEYUP)) {
            if(wp==VK_PAUSE||wp==VK_SNAPSHOT){fprintf(stderr,"PS/2 Pause/PrintScreen sequences unsupported\n");d->failed=true;return 0;}
            unsigned scan=((uintptr_t)lp>>16)&255;bool ext=((uintptr_t)lp&(1u<<24))!=0;
            bool down=msg==WM_KEYDOWN||msg==WM_SYSKEYDOWN;unsigned index=scan+(ext?256:0);
            if(d->held[index]!=down){if(!d->key(d->key_context,scan,ext,down))d->failed=true;else d->held[index]=down;}
            return 0;
        }
        if(d->key&&msg==WM_KILLFOCUS){for(unsigned i=0;i<512;i++)if(d->held[i]){
            if(!d->key(d->key_context,i&255,i>=256,false))d->failed=true;d->held[i]=false;}}
        if(msg==WM_CLOSE){d->closed=true;DestroyWindow(w);return 0;}
        if(msg==WM_NCDESTROY){d->window=NULL;SetWindowLongPtrW(w,GWLP_USERDATA,0);}
        if(msg==WM_PAINT){PAINTSTRUCT ps;HDC dc=BeginPaint(w,&ps);if(dc)paint(d,dc);else d->failed=true;EndPaint(w,&ps);return 0;}
        if(msg==WM_PRINTCLIENT){paint(d,(HDC)wp);return 0;}
        if(msg==WM_ERASEBKGND)return 1;
    }
    return DefWindowProcW(w,msg,wp,lp);
}
void win_display_keyboard(struct win_display *d,bool (*key)(void *,unsigned,bool,bool),void *ctx){if(d){d->key=key;d->key_context=ctx;}}
void win_display_pointer(struct win_display *d,bool (*pointer)(void *,int,int,uint8_t),void *ctx){if(d){d->pointer=pointer;d->pointer_context=ctx;d->pointer_position=false;}}
struct win_display *win_display_new(bool visible) {
    WNDCLASSW c={0};c.style=CS_HREDRAW|CS_VREDRAW;c.lpfnWndProc=procedure;c.hInstance=GetModuleHandleW(NULL);
    c.lpszClassName=L"CrOSBoxScanout";c.hCursor=LoadCursorW(NULL,MAKEINTRESOURCEW(32512));
    if(!RegisterClassW(&c)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return NULL;
    struct win_display *d=calloc(1,sizeof *d);if(!d)return NULL;
    RECT r={0,0,1024,768};DWORD style=WS_OVERLAPPEDWINDOW;
    if(!AdjustWindowRect(&r,style,FALSE)){free(d);return NULL;}
    HWND w=CreateWindowExW(0,c.lpszClassName,L"CrOS-Box — guest scanout",style,
        CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,NULL,NULL,c.hInstance,d);
    if(!w){free(d);return NULL;}if(visible){ShowWindow(w,SW_SHOW);UpdateWindow(w);}return d;
}
bool win_display_frame(struct win_display *d,const void *raw,size_t n,uint32_t w,uint32_t h,uint32_t format) {
    if(!d||d->closed||d->failed||!raw||!w||!h||w>4096||h>4096||n!=(size_t)w*h*4)return false;
    unsigned b,g,r;
    switch(format) {
    case 1:case 2:b=0;g=1;r=2;break;
    case 3:case 4:b=3;g=2;r=1;break;
    case 67:case 134:b=2;g=1;r=0;break;
    case 68:case 121:b=1;g=2;r=3;break;
    default:return false;
    }
    uint8_t *copy=malloc(n),*composed=malloc(n);
    if(!copy||!composed){free(copy);free(composed);return false;}
    const uint8_t *src=raw;
    for(size_t i=0;i<n;i+=4){copy[i]=src[i+b];copy[i+1]=src[i+g];copy[i+2]=src[i+r];copy[i+3]=0;}
    free(d->pixels);free(d->composed);d->pixels=copy;d->composed=composed;d->w=w;d->h=h;
    InvalidateRect(d->window,NULL,FALSE);UpdateWindow(d->window);return !d->failed;
}
bool win_display_cursor(struct win_display *d,const void *raw,size_t n,uint32_t format,
                        uint32_t x,uint32_t y,uint32_t hot_x,uint32_t hot_y) {
    if(!d||d->closed||d->failed)return false;
    if(!raw&&!n){d->cursor_visible=false;memset(d->cursor,0,sizeof d->cursor);}
    else {
        /* Eve dumb buffers are created as B8G8R8X8, even when the cursor
         * plane uses ARGB8888. Cursor upload retains all four raw bytes. */
        if(!raw||n!=sizeof d->cursor||(format!=1&&format!=2)||hot_x>=64||hot_y>=64)return false;
        memcpy(d->cursor,raw,n);
        d->cursor_x=(x<=INT32_MAX?(int64_t)x:(int64_t)x-INT64_C(4294967296))-hot_x;
        d->cursor_y=(y<=INT32_MAX?(int64_t)y:(int64_t)y-INT64_C(4294967296))-hot_y;
        d->cursor_visible=true;
    }
    InvalidateRect(d->window,NULL,FALSE);UpdateWindow(d->window);return !d->failed;
}
void win_display_clear(struct win_display *d) {
    if(!d)return;free(d->pixels);free(d->composed);d->pixels=d->composed=NULL;d->w=d->h=0;
    d->cursor_visible=false;memset(d->cursor,0,sizeof d->cursor);
    if(d->window){InvalidateRect(d->window,NULL,FALSE);UpdateWindow(d->window);}
}
bool win_display_pump(struct win_display *d) {
    if(!d)return false;MSG msg;
    while(d->window&&PeekMessageW(&msg,d->window,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}
    if(d->closed||d->failed)
        fprintf(stderr,"Windows display presenter stopped: closed=%u failed=%u window=%p pixels=%p size=%ux%u\n",
            d->closed?1u:0u,d->failed?1u:0u,(void *)d->window,(void *)d->pixels,d->w,d->h);
    return !d->closed&&!d->failed;
}
void win_display_destroy(struct win_display *d) {
    if(!d)return;if(d->window)DestroyWindow(d->window);free(d->pixels);free(d->composed);free(d);
}
