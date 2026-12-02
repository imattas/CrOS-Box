#include "amd_stoney_ih.h"
#include <assert.h>
#include <stdio.h>
int main(void){
 struct amd_stoney_ih ih; uint32_t v=0;
 assert(amd_stoney_ih_init(&ih));
 assert(amd_stoney_ih_write(&ih,0xe30*4,4,1|(6<<1)|0x20000|0x200000));
 assert(amd_stoney_ih_read(&ih,0xe30*4,4,&v)&&v==(1U|(6U<<1)|0x20000U|0x200000U));
 assert(amd_stoney_ih_write(&ih,0xe31*4,4,0x12345000));
 assert(amd_stoney_ih_write(&ih,0xe32*4,4,0x40));
 assert(!amd_stoney_ih_write(&ih,0xe32*4,4,0x41));
 assert(amd_stoney_ih_write(&ih,0xe33*4,4,0x41|1));
 assert(amd_stoney_ih_write(&ih,0xe34*4,4,0xaa));
 assert(amd_stoney_ih_write(&ih,0xe35*4,4,0x1000));
 assert(amd_stoney_ih_write(&ih,0xe30*4,4,v|0x80000000U));
 assert(amd_stoney_ih_read(&ih,0xe33*4,4,&v)&&!(v&1));
 assert(amd_stoney_ih_write(&ih,0xe00*4,4,0xbeef));
 assert(amd_stoney_ih_read(&ih,0xe00*4,4,&v)&&v==0xbeef);
 assert(!amd_stoney_ih_write(&ih,0xe00*4,4,0x10000));
 assert(!amd_stoney_ih_read(&ih,0xe30*4,2,&v));
 puts("Stoney cz_ih ring, pointer, VMID and overflow-clear semantics passed");return 0;
}
