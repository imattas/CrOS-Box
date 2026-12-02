#include "ahci_command.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void p32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(i*8));}
static void setup(struct guest_memory *m,unsigned slot,uint32_t flags,unsigned count){
    memset(m->data,0,m->size);
    uint8_t *h=m->data+0x400+slot*32,*f=m->data+0x1000;
    p32(h,5|flags|(count<<16));p32(h+8,0x1000);
    f[0]=0x27;f[1]=0x80;f[2]=0x25;f[7]=0x40;f[12]=1;
    p32(f+128,0x3000);p32(f+140,511);
}
int main(void){
    struct guest_memory m={calloc(1,65536),65536};assert(m.data);
    struct ahci_command c={0};setup(&m,31,0,1);
    uint8_t *f=m.data+0x1000;
    f[3]=0x12;f[11]=0x34;f[4]=1;f[5]=2;f[6]=3;f[8]=4;f[9]=5;f[10]=6;f[13]=2;
    assert(ahci_command_prepare(&c,&m,0x400,31,true)==AHCI_COMMAND_OK);
    assert(c.prepared && c.kind==AHCI_FIS_COMMAND && c.header_address==0x7e0);
    assert(c.table_address==0x1000 && c.command==0x25 && c.device==0x40);
    assert(c.features==0x3412 && c.lba==UINT64_C(0x060504030201) && c.sector_count==0x201);
    assert(c.dma.bytes==512 && c.dma.count==1);
    assert(ahci_command_prepare(&c,&m,0x400,31,true)==AHCI_COMMAND_REJECTED);
    memset(f,0,144);assert(c.command==0x25 && c.fis[2]==0x25 && c.dma.entries[0].address==0x3000);
    ahci_command_release(&c);assert(!c.prepared&&!c.dma.entries);ahci_command_release(&c);
    setup(&m,0,0xc0,1);f[2]=0x35;f[15]=4;p32(m.data+0x404,0xdeadbeef);
    assert(ahci_command_prepare(&c,&m,0x400,0,true)==AHCI_COMMAND_OK);
    assert(c.kind==AHCI_FIS_COMMAND && c.flags==0xc0 && c.control==4);
    assert(m.data[0x404]==0xef); /* Preparation must not clear PRDBC. */
    ahci_command_release(&c);
    /* Original driver's first SRST: control FIS, R and C header flags. */
    setup(&m,0,0x500,0);f[1]=0;f[15]=4;
    assert(ahci_command_prepare(&c,&m,0x400,0,true)==AHCI_COMMAND_OK);
    assert(c.kind==AHCI_FIS_CONTROL && c.control==4 && c.flags==0x500 && !c.dma.bytes);
    ahci_command_release(&c);
    /* Deassertion must remain a control FIS even with a nonzero command byte. */
    p32(m.data+0x400,5);f[15]=0;f[2]=0xea;
    assert(ahci_command_prepare(&c,&m,0x400,0,true)==AHCI_COMMAND_OK);
    assert(c.kind==AHCI_FIS_CONTROL && c.control==0 && c.command==0xea);
    ahci_command_release(&c);
    /* Upper address halves are ignored only in the 32-bit addressing mode. */
    p32(m.data+0x40c,1);
    assert(ahci_command_prepare(&c,&m,UINT64_C(0x100000400),0,false)==AHCI_COMMAND_OK);
    assert(c.header_address==0x400 && c.table_address==0x1000);ahci_command_release(&c);
    assert(ahci_command_prepare(&c,&m,0x400,0,true)==AHCI_COMMAND_REJECTED);
    setup(&m,0,0,1);
    assert(ahci_command_prepare(&c,&m,0x401,0,true)==AHCI_COMMAND_REJECTED);
    assert(ahci_command_prepare(&c,&m,0x400,32,true)==AHCI_COMMAND_REJECTED);
    assert(ahci_command_prepare(&c,&m,UINT64_MAX-1023,0,true)==AHCI_COMMAND_REJECTED);
    struct guest_memory shortmem={m.data,0x500};
    assert(ahci_command_prepare(&c,&shortmem,0x400,0,true)==AHCI_COMMAND_REJECTED);
    p32(m.data+0x408,0x1001);
    assert(ahci_command_prepare(&c,&m,0x400,0,true)==AHCI_COMMAND_REJECTED);
    p32(m.data+0x408,0xff80);p32(m.data+0x400,5|(1u<<16));
    memcpy(m.data+0xff80,f,20);
    assert(ahci_command_prepare(&c,&m,0x400,0,true)==AHCI_COMMAND_REJECTED);
    setup(&m,0,0,1);p32(f+128,65534);memset(m.data+0x3000,0xab,512);
    struct ahci_command before=c;
    assert(ahci_command_prepare(&c,&m,0x400,0,true)==AHCI_COMMAND_REJECTED);
    assert(!memcmp(&c,&before,sizeof(c)) && m.data[0x3000]==0xab);
    /* Unsupported formats fail explicitly without changing output or guest RAM. */
    const uint32_t unsupported[]={4,5|0x20,5|0x200,5|0x800,5|0x1000};
    for(unsigned i=0;i<sizeof(unsupported)/sizeof(*unsupported);i++){
        setup(&m,0,0,0);p32(m.data+0x400,unsupported[i]);
        assert(ahci_command_prepare(&c,&m,0x400,0,true)==AHCI_COMMAND_UNSUPPORTED);
        assert(!memcmp(&c,&before,sizeof(c)));
    }
    setup(&m,0,0,0);p32(m.data+0x410,1);
    assert(ahci_command_prepare(&c,&m,0x400,0,true)==AHCI_COMMAND_UNSUPPORTED);
    setup(&m,0,0,0);f[0]=0x34;
    assert(ahci_command_prepare(&c,&m,0x400,0,true)==AHCI_COMMAND_UNSUPPORTED);
    setup(&m,0,0,0);f[1]|=1;
    assert(ahci_command_prepare(&c,&m,0x400,0,true)==AHCI_COMMAND_UNSUPPORTED);
    setup(&m,0,0,0);f[14]=1;
    assert(ahci_command_prepare(&c,&m,0x400,0,true)==AHCI_COMMAND_UNSUPPORTED);
    setup(&m,0,0,0);f[19]=1;
    assert(ahci_command_prepare(&c,&m,0x400,0,true)==AHCI_COMMAND_UNSUPPORTED);
    assert(ahci_command_prepare(NULL,&m,0x400,0,true)==AHCI_COMMAND_REJECTED);
    assert(ahci_command_prepare(&c,NULL,0x400,0,true)==AHCI_COMMAND_REJECTED);
    free(m.data);puts("AHCI command/control FIS snapshots and DMA validation passed");return 0;
}
