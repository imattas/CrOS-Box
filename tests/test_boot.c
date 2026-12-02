#include "crosvm.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void put16(uint8_t *b, unsigned o, uint16_t v) { memcpy(b+o,&v,2); }
static void put32(uint8_t *b, unsigned o, uint32_t v) { memcpy(b+o,&v,4); }
int main(void) {
    struct guest_memory m={calloc(1,16*1024*1024),16*1024*1024};
    assert(m.data);
    assert(guest_ptr(&m,0,4)==m.data);
    assert(guest_ptr(&m,m.size-1,1)==m.data+m.size-1);
    assert(!guest_ptr(&m,m.size-1,2));
    assert(!guest_ptr(&m,UINT64_MAX-2,8));
    uint8_t b[4096]={0}; char error[256];
    b[0x1f1]=1;
    put32(b,0x1f4,192); /* 3072-byte protected-mode payload */
    put16(b,0x1fe,0xaa55); memcpy(b+0x202,"HdrS",4);
    put16(b,0x206,0x20f); b[0x211]=1;
    put32(b,0x238,128); put32(b,0x260,0x400000);
    memset(b+1024,0xa5,3072);
    assert(boot_prepare(&m,b,sizeof b,"console=ttyS0",error,sizeof error)==0);
    assert(m.data[0x100000]==0xa5 && m.data[0x100bff]==0xa5);
    assert(!strcmp((char*)m.data+0x20000,"console=ttyS0"));
    uint32_t pointer; memcpy(&pointer,m.data+0x10000+0x228,4);
    assert(pointer==0x20000);
    uint64_t code,data;memcpy(&code,m.data+0x30010,8);memcpy(&data,m.data+0x30018,8);
    assert(code==UINT64_C(0x00cf9b000000ffff));
    assert(data==UINT64_C(0x00cf93000000ffff));
    assert(boot_prepare_reserved(&m,b,sizeof b,"console=ttyS0",0x400000,error,sizeof error)==0);
    uint8_t *bp=m.data+0x10000;
    assert(bp[0x1e8]==4);
    uint64_t start,len;uint32_t type;
    memcpy(&start,bp+0x2f8,8);memcpy(&len,bp+0x300,8);memcpy(&type,bp+0x308,4);
    assert(start==0x100000 && len==0xb00000 && type==1);
    memcpy(&start,bp+0x30c,8);memcpy(&len,bp+0x314,8);memcpy(&type,bp+0x31c,4);
    assert(start==0xc00000 && len==0x400000 && type==2);
    uint8_t saved[4096];memcpy(saved,bp,sizeof saved);
    const uint64_t invalid[]={1,0x400001,0xc00000,0x1000000,UINT64_MAX};
    for(unsigned i=0;i<sizeof invalid/sizeof invalid[0];i++) {
        assert(boot_prepare_reserved(&m,b,sizeof b,"",invalid[i],error,sizeof error)<0);
        assert(!memcmp(saved,bp,sizeof saved));
    }
    assert(boot_prepare_reserved(&m,b,sizeof b,"",0xb00000,error,sizeof error)==0);
    assert(boot_prepare(&m,b,sizeof b,"console=ttyS0",error,sizeof error)==0);
    assert(bp[0x1e8]==3);
    assert(boot_prepare(&m,b,100,"",error,sizeof error)<0);
    b[0x202]='X'; assert(boot_prepare(&m,b,sizeof b,"",error,sizeof error)<0); b[0x202]='H';
    assert(boot_prepare(&m,b,sizeof b-1,"",error,sizeof error)<0);
    char long_command[130]; memset(long_command,'x',129);long_command[129]=0;
    assert(boot_prepare(&m,b,sizeof b,long_command,error,sizeof error)<0);
    put32(b,0x260,0x2000000);
    assert(boot_prepare(&m,b,sizeof b,"",error,sizeof error)<0);
    free(m.data); puts("boot and DMA boundary tests passed");
}
