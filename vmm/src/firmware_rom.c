#include "firmware_rom.h"
#include <string.h>
bool firmware_rom_init(struct firmware_rom *r,const uint8_t *bytes,size_t size) {
    if(!r || !bytes || !size || (size&63))return false;
    memset(r,0,sizeof *r);r->bytes=bytes;r->size=size;return true;
}
bool firmware_rom_configure(struct firmware_rom *r,unsigned enabled) {
    if(!r || !r->bytes || enabled>3)return false;
    if(r->enabled!=enabled) {
        r->enabled=enabled;r->buffer[0].valid=false;r->buffer[1].valid=false;
    }
    return true;
}
bool firmware_rom_read(struct firmware_rom *r,enum firmware_rom_master master,size_t offset,void *bytes,size_t size) {
    if(!r || !r->bytes || !bytes || !size || (unsigned)master>=2 || offset>r->size || size>r->size-offset)return false;
    if(!(r->enabled&(1u<<master))) {
        memcpy(bytes,r->bytes+offset,size);r->backing_reads[master]++;return true;
    }
    uint8_t *out=bytes;
    while(size) {
        size_t base=offset&~(size_t)63,inside=offset&63,count=64-inside;if(count>size)count=size;
        if(!r->buffer[master].valid || r->buffer[master].offset!=base) {
            memcpy(r->buffer[master].bytes,r->bytes+base,64);
            r->buffer[master].offset=base;r->buffer[master].valid=true;r->backing_reads[master]++;
        } else r->buffer_hits[master]++;
        memcpy(out,r->buffer[master].bytes+inside,count);
        out+=count;offset+=count;size-=count;
    }
    return true;
}
