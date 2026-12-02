#include "e1000_checksum.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned decode(uint8_t *p,const char *hex) {
    unsigned n=0,v;while(*hex){assert(sscanf(hex,"%2x",&v)==1);p[n++]=(uint8_t)v;hex+=2;}return n;
}
int main(void) {
    const char *vectors[]={
        "4500001f1234400040113c63c0000201c633640230390035000bdf30010203",
        "60000000000b114020010db800000000000000000000000120010db800000000000000000000000230390035000b6ff3010203"};
    struct e1000_checksum_control c={0x8100,true,true,true};
    uint8_t frame[256]={0},ip[128];struct e1000_checksum_flags out;
    for(unsigned v=0;v<2;v++)for(unsigned tagged=0;tagged<2;tagged++)
    for(unsigned snap=0;snap<2;snap++) {
        unsigned n=decode(ip,vectors[v]),type=v?0x86dd:0x0800,off=14;
        memset(frame,0,sizeof frame);frame[0]=2;
        if(tagged){frame[12]=0x81;off=18;}
        unsigned field=off-2,outer=snap?n+8:type;
        frame[field]=(uint8_t)(outer>>8);frame[field+1]=(uint8_t)outer;
        if(snap) {
            const uint8_t llc[6]={0xaa,0xaa,3,0,0,0};memcpy(frame+off,llc,6);
            frame[off+6]=(uint8_t)(type>>8);frame[off+7]=(uint8_t)type;off+=8;
        }
        memcpy(frame+off,ip,n);
        assert(e1000_frame_checksums(frame,off+n,&c,&out));
        assert(out.status==(v?0x20:0x60) && !out.errors);
        frame[off+n]=0xff;assert(e1000_frame_checksums(frame,off+n+1,&c,&out) && !out.errors);
        for(unsigned length=0;length<off+n;length++) {
            out=(struct e1000_checksum_flags){0xa5,0x5a};
            assert(!e1000_frame_checksums(frame,length,&c,&out));
            assert(out.status==0xa5 && out.errors==0x5a);
        }
        if(snap){frame[off-5]=1;assert(!e1000_frame_checksums(frame,off+n,&c,&out));}
        else {
            c.ipv4=c.ipv6=false;assert(!e1000_frame_checksums(frame,off+n,&c,&out));
            c.ipv4=c.ipv6=true;c.transport=false;
            bool supported=e1000_frame_checksums(frame,off+n,&c,&out);
            assert(v?!supported:(supported && out.status==0x40));c.transport=true;
        }
    }
    memset(frame,0,sizeof frame);frame[12]=0x81;frame[16]=0x81;
    assert(!e1000_frame_checksums(frame,sizeof frame,&c,&out));
    frame[12]=5;frame[13]=0xff;assert(!e1000_frame_checksums(frame,sizeof frame,&c,&out));
    unsigned n=decode(ip,vectors[0]);memset(frame,0,sizeof frame);
    c.vlan_ethertype=0x88a8;frame[12]=0x88;frame[13]=0xa8;frame[16]=8;
    memcpy(frame+18,ip,n);
    assert(e1000_frame_checksums(frame,18+n,&c,&out) && !out.errors);
    /* A short declared SNAP payload must not borrow bytes from padding. */
    memset(frame,0,sizeof frame);frame[13]=8;
    frame[14]=frame[15]=0xaa;frame[16]=3;frame[20]=8;
    memcpy(frame+22,ip,n);
    assert(!e1000_frame_checksums(frame,22+n,&c,&out));
    assert(!e1000_frame_checksums(NULL,20,&c,&out));
    assert(!e1000_frame_checksums(frame,20,NULL,&out));
    assert(!e1000_frame_checksums(frame,20,&c,NULL));
    puts("E1000 Ethernet II, single VLAN and bounded SNAP checksum dispatch tests passed");
}
