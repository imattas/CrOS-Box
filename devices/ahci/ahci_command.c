#include "ahci_command.h"
#include <string.h>

static uint32_t le32(const uint8_t *p){
    return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
void ahci_command_release(struct ahci_command *c){
    if(!c)return;
    ahci_prdt_release(&c->dma);memset(c,0,sizeof(*c));
}
enum ahci_command_status ahci_command_prepare(struct ahci_command *out,
    struct guest_memory *m,uint64_t list,unsigned slot,bool address64){
    if(!out || !m || !m->data || out->prepared || out->dma.entries ||
       out->dma.count || out->dma.bytes || slot>=32)return AHCI_COMMAND_REJECTED;
    if(!address64)list=(uint32_t)list;
    if(list&1023)return AHCI_COMMAND_REJECTED;
    const uint8_t *raw=guest_ptr(m,list,1024);
    if(!raw)return AHCI_COMMAND_REJECTED;
    uint8_t h[32];memcpy(h,raw+slot*32,sizeof(h));
    uint32_t opts=le32(h);
    if((opts&31)!=5 || (opts&0xfa20))return AHCI_COMMAND_UNSUPPORTED;
    for(unsigned i=16;i<32;i++)if(h[i])return AHCI_COMMAND_UNSUPPORTED;
    uint64_t table=le32(h+8);
    if(address64)table|=(uint64_t)le32(h+12)<<32;
    if(table&127)return AHCI_COMMAND_REJECTED;
    const uint8_t *f=guest_ptr(m,table,128);
    if(!f)return AHCI_COMMAND_REJECTED;
    struct ahci_command next={0};memcpy(next.fis,f,20);f=next.fis;
    /* Match the original driver's basic Register H2D layout. Extended fields
     * are rejected as unsupported, not incorrectly treated as reserved ATA. */
    if(f[0]!=0x27 || (f[1]&0x7f) || f[14] || f[16] || f[17] || f[18] || f[19])
        return AHCI_COMMAND_UNSUPPORTED;
    next.kind=(f[1]&0x80)?AHCI_FIS_COMMAND:AHCI_FIS_CONTROL;
    next.header_address=list+slot*32;next.table_address=table;
    next.flags=(uint16_t)(opts&0x5c0);
    next.command=f[2];next.control=f[15];next.device=f[7];
    next.features=(uint16_t)(f[3]|((uint16_t)f[11]<<8));
    next.sector_count=(uint16_t)(f[12]|((uint16_t)f[13]<<8));
    next.lba=(uint64_t)f[4]|((uint64_t)f[5]<<8)|((uint64_t)f[6]<<16)|
        ((uint64_t)f[8]<<24)|((uint64_t)f[9]<<32)|((uint64_t)f[10]<<40);
    if(!ahci_prdt_build(&next.dma,m,table,(uint16_t)(opts>>16),address64))
        return AHCI_COMMAND_REJECTED;
    next.prepared=true;*out=next;return AHCI_COMMAND_OK;
}
