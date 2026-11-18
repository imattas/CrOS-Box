#include "amd_sdma.h"
#include <stdlib.h>
/* Packet layouts: pinned sdma_v4_0.c and vega10_sdma_pkt_open.h.
 * See docs/graphics-discovery.md. This is not a ring/MMIO frontend. */
static uint32_t word(const uint8_t *p) {
    return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
static uint64_t address(const uint8_t *p) { return word(p)|((uint64_t)word(p+4)<<32); }
static bool valid_range(uint64_t a,size_t n) { return n && n-1<=UINT64_MAX-a; }
static bool transfer(struct amd_sdma *d,uint64_t a,uint8_t *data,size_t n,bool write) {
    size_t offset=0;
    while(offset<n) {
        uint64_t current=a+offset;
        size_t chunk=4096-(size_t)(current&4095);
        if(chunk>n-offset)chunk=n-offset;
        bool ok=write?d->write(d->context,current,data+offset,chunk):
                      d->read(d->context,current,data+offset,chunk);
        if(!ok)return false;
        offset+=chunk;
    }
    return true;
}
static enum amd_sdma_status packet(struct amd_sdma *d,const uint8_t *p,size_t n,size_t *used) {
    if(n<4)return AMD_SDMA_TRUNCATED;
    uint32_t header=word(p);
    if(!(header&0xc000ffffu)) { /* NOP with 14-bit extra-dword count. */
        size_t bytes=((size_t)(header>>16)+1)*4;
        if(n<bytes)return AMD_SDMA_TRUNCATED;
        *used=bytes;return AMD_SDMA_OK;
    }
    if(header==1) { /* COPY_LINEAR, no encryption, broadcast or endian swap. */
        if(n<28)return AMD_SDMA_TRUNCATED;
        if(word(p+4)>0x3fffff || word(p+8))return AMD_SDMA_UNSUPPORTED;
        size_t count=(size_t)word(p+4)+1;
        uint64_t src=address(p+12),dst=address(p+20);
        if(!valid_range(src,count) || !valid_range(dst,count))return AMD_SDMA_RANGE;
        if((src<dst?dst-src:src-dst)<count)return AMD_SDMA_UNSUPPORTED;
        uint8_t *data=malloc(count);
        if(!data)return AMD_SDMA_RESOURCE;
        bool ok=transfer(d,src,data,count,false) && transfer(d,dst,data,count,true);
        free(data);
        if(!ok)return AMD_SDMA_MEMORY;
        *used=28;return AMD_SDMA_OK;
    }
    if(header==2 || header==5) { /* WRITE_LINEAR / FENCE */
        if(n<16)return AMD_SDMA_TRUNCATED;
        size_t count=4,packet_bytes=16;
        const uint8_t *data=p+12;
        if(header==2) {
            if(word(p+12)>0xfffff)return AMD_SDMA_UNSUPPORTED;
            count=((size_t)word(p+12)+1)*4;packet_bytes=16+count;data=p+16;
            if(n<packet_bytes)return AMD_SDMA_TRUNCATED;
        }
        uint64_t dst=address(p+4);
        if((dst&3) || !valid_range(dst,count))return AMD_SDMA_RANGE;
        /* transfer's write branch never modifies the immutable source bytes. */
        if(!transfer(d,dst,(uint8_t *)data,count,true))return AMD_SDMA_MEMORY;
        *used=packet_bytes;return AMD_SDMA_OK;
    }
    return AMD_SDMA_UNSUPPORTED;
}
enum amd_sdma_status amd_sdma_execute(struct amd_sdma *d,const void *p,size_t n,size_t *done) {
    if(done)*done=0;
    if(!d)return AMD_SDMA_CONFIG;
    if(d->stopped)return AMD_SDMA_STOPPED;
    if(!done || (!p && n) || !d->read || !d->write) {
        d->stopped=true;return AMD_SDMA_CONFIG;
    }
    size_t offset=0;
    while(offset<n) {
        size_t used=0;
        enum amd_sdma_status status=packet(d,(const uint8_t *)p+offset,n-offset,&used);
        if(status!=AMD_SDMA_OK) { d->stopped=true;return status; }
        offset+=used;*done=offset;
    }
    return AMD_SDMA_OK;
}
