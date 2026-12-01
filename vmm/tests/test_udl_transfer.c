#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "udl_transfer.h"

int main(void) {
    uint8_t pixels[8]={0x00,0xf8,0x00,0xf8,0x1f,0x00,0x1f,0x00};
    uint8_t out[64]={0}; size_t n=0; uint32_t next=0;
    assert(udl_encode_hline16(pixels,4,1,0x1234,out,sizeof out,&n,&next));
    assert(n==14 && next==0x123c);
    assert(out[0]==0xaf && out[1]==0x6b && out[2]==0 && out[3]==0x12 && out[4]==0x34);
    const uint8_t expected[]={0xaf,0x6b,0x00,0x12,0x34,0x04,0x01,0xf8,0x00,
                              0x01,0x01,0x00,0x1f,0x01};
    assert(!memcmp(out,expected,sizeof expected));
    assert(!udl_encode_hline16(pixels,4,0,0,out,sizeof out,&n,&next));
    assert(!udl_encode_hline16(pixels,4,1,0,out,6,&n,&next));
    assert(!udl_encode_hline16(pixels,256,1,0,out,sizeof out,&n,&next));
    uint8_t rgb[4]={0x00,0x00,0xff,0x00};
    assert(udl_encode_hline16(rgb,1,2,0,out,sizeof out,&n,&next));
    assert(out[0]==0xaf && out[1]==0x6b && out[5]==1 && out[6]==1);
    assert(out[7]==0xf8 && out[8]==0x00);
    assert(udl_encode_hline16(rgb,1,2,0x20,out,sizeof out,&n,&next));
    assert(out[2]==0x00 && out[3]==0x00 && out[4]==0x10 && next==0x24);
    assert(!udl_encode_hline16(pixels,1,1,UINT32_MAX-1,out,sizeof out,&n,&next));
    puts("UDL 16-bit extended-RLE encoding and bounds passed");
    return 0;
}
