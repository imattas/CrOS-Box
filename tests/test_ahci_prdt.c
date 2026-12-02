#include "ahci_prdt.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void p32(unsigned char *p,uint32_t v){memcpy(p,&v,4);}
static void entry(struct guest_memory *m,unsigned index,uint64_t address,uint32_t info){
    unsigned char *p=m->data+0x1080+index*16;
    p32(p,(uint32_t)address);p32(p+4,(uint32_t)(address>>32));p32(p+8,0);p32(p+12,info);
}
int main(void){
    struct guest_memory mem={calloc(1,8*1024*1024),8*1024*1024};assert(mem.data);
    struct ahci_prdt plan={0};unsigned char input[8]={1,2,3,4,5,6,7,8},output[8]={0};
    entry(&mem,0,0x2002,3);entry(&mem,1,0x4000,0x80000003);
    assert(ahci_prdt_build(&plan,&mem,0x1000,2,true));
    assert(plan.count==2 && plan.bytes==8 && !plan.entries[0].interrupt && plan.entries[1].interrupt);
    assert(ahci_prdt_write(&plan,0,input,8));
    assert(!memcmp(mem.data+0x2002,input,4));assert(!memcmp(mem.data+0x4000,input+4,4));
    assert(ahci_prdt_read(&plan,2,output,4));assert(!memcmp(output,input+2,4));
    assert(!ahci_prdt_write(&plan,4,input,5));
    assert(!ahci_prdt_read(&plan,UINT64_MAX,output,1));
    assert(!ahci_prdt_build(&plan,&mem,0x1000,2,true)); /* no leaked replacement */
    ahci_prdt_release(&plan);assert(!plan.entries && !plan.count && !plan.bytes);
    ahci_prdt_release(&plan);
    entry(&mem,1,mem.size-2,3);
    assert(!ahci_prdt_build(&plan,&mem,0x1000,2,true));
    assert(!plan.entries && !memcmp(mem.data+0x2002,input,4));
    entry(&mem,1,0x4001,3);assert(!ahci_prdt_build(&plan,&mem,0x1000,2,true));
    entry(&mem,1,0x4000,2);assert(!ahci_prdt_build(&plan,&mem,0x1000,2,true));
    entry(&mem,1,0x4000,0x40000003);assert(!ahci_prdt_build(&plan,&mem,0x1000,2,true));
    entry(&mem,1,0x4000,3);p32(mem.data+0x1098,1);
    assert(!ahci_prdt_build(&plan,&mem,0x1000,2,true));
    entry(&mem,1,UINT64_MAX-1,3);assert(!ahci_prdt_build(&plan,&mem,0x1000,2,true));
    entry(&mem,1,UINT64_C(0x123400004000),3);
    assert(!ahci_prdt_build(&plan,&mem,0x1000,2,true));
    /* AHCI explicitly ignores address high dwords when S64A is clear. */
    assert(ahci_prdt_build(&plan,&mem,UINT64_C(0x567800001000),2,false));
    assert(plan.entries[1].address==0x4000);ahci_prdt_release(&plan);
    assert(!ahci_prdt_build(&plan,&mem,0x1001,2,true));
    assert(!ahci_prdt_build(&plan,&mem,UINT64_MAX-127,2,true));
    assert(!ahci_prdt_build(&plan,&mem,mem.size-128,1,true));
    /* Maximum DBC transfers 4 MiB; do not mistake encoded count for byte length. */
    entry(&mem,0,0x200000,0x3fffff);
    assert(ahci_prdt_build(&plan,&mem,0x1000,1,true));assert(plan.bytes==4194304);
    assert(ahci_prdt_write(&plan,4194302,input,2));assert(mem.data[0x5fffff]==2);
    ahci_prdt_release(&plan);
    /* DMA may overwrite the guest's descriptor table. Keep a descriptor snapshot. */
    entry(&mem,0,0x1090,15);entry(&mem,1,0x4000,3);
    assert(ahci_prdt_build(&plan,&mem,0x1000,2,true));
    unsigned char overwrite[20];memset(overwrite,0xff,sizeof overwrite);
    assert(ahci_prdt_write(&plan,0,overwrite,sizeof overwrite));
    assert(mem.data[0x4000]==0xff && mem.data[0x4003]==0xff);ahci_prdt_release(&plan);
    assert(ahci_prdt_build(&plan,&mem,0x1000,0,true));
    assert(ahci_prdt_write(&plan,0,NULL,0));
    assert(!ahci_prdt_write(&plan,0,input,1));ahci_prdt_release(&plan);
    for(unsigned i=0;i<65535;i++)entry(&mem,i,0x700000,1);
    assert(ahci_prdt_build(&plan,&mem,0x1000,65535,true));
    assert(plan.count==65535 && plan.bytes==131070);
    assert(ahci_prdt_write(&plan,131068,input,2));
    assert(mem.data[0x700000]==1 && mem.data[0x700001]==2);
    ahci_prdt_release(&plan);
    free(mem.data);puts("AHCI PRDT bounds, snapshot and real scatter/gather tests passed");return 0;
}
