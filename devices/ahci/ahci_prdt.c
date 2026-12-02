#include "ahci_prdt.h"
#include <stdlib.h>
#include <string.h>

static uint32_t le32(const uint8_t *p) {
    return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
void ahci_prdt_release(struct ahci_prdt *p) {
    if(p){free(p->entries);memset(p,0,sizeof(*p));}
}
bool ahci_prdt_build(struct ahci_prdt *out,struct guest_memory *m,
                     uint64_t table,uint16_t count,bool address64) {
    if(!out || out->entries || out->count || out->bytes)return false;
    if(!address64)table=(uint32_t)table;
    if(table&127)return false;
    size_t table_bytes=128+(size_t)count*16;
    const uint8_t *raw=guest_ptr(m,table,table_bytes);
    if(!raw)return false;
    struct ahci_prdt next={0};
    if(count) {
        next.entries=calloc(count,sizeof(*next.entries));
        if(!next.entries)return false;
    }
    next.count=count;
    for(unsigned i=0;i<count;i++) {
        const uint8_t *r=raw+128+(size_t)i*16;
        uint64_t address=le32(r);
        if(address64)address|=(uint64_t)le32(r+4)<<32;
        uint32_t info=le32(r+12),length=(info&0x3fffff)+1;
        /* AHCI 1.3.1 section 4.2.3.3: word-aligned, even-byte regions. */
        if((address&1) || !(info&1) || le32(r+8) || (info&0x7fc00000))goto reject;
        uint8_t *memory=guest_ptr(m,address,length);
        if(!memory)goto reject;
        next.entries[i]=(struct ahci_prd){address,length,(info>>31)!=0,memory};
        next.bytes+=length; /* At most 65535 * 4 MiB, fits uint64_t. */
    }
    *out=next;return true;
reject:
    ahci_prdt_release(&next);return false;
}

static bool copy(const struct ahci_prdt *p,uint64_t offset,void *buffer,size_t size,
                 bool to_guest) {
    if(!p || (p->count&&!p->entries) || offset>p->bytes || size>p->bytes-offset ||
       (size&&!buffer))return false;
    if(!size)return true;
    uint8_t *bytes=buffer;
    for(unsigned i=0;i<p->count && size;i++) {
        const struct ahci_prd *d=&p->entries[i];
        if(offset>=d->length){offset-=d->length;continue;}
        size_t chunk=d->length-(size_t)offset;if(chunk>size)chunk=size;
        if(to_guest)memcpy(d->memory+(size_t)offset,bytes,chunk);
        else memcpy(bytes,d->memory+(size_t)offset,chunk);
        bytes+=chunk;size-=chunk;offset=0;
    }
    return size==0;
}
bool ahci_prdt_read(const struct ahci_prdt *p,uint64_t o,void *b,size_t n) {
    return copy(p,o,b,n,false);
}
bool ahci_prdt_write(const struct ahci_prdt *p,uint64_t o,const void *b,size_t n) {
    return copy(p,o,(void *)b,n,true);
}
