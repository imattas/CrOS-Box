#include "amd_sdma.h"
#include <stdlib.h>
#include <string.h>
/* Packet layouts: pinned sdma_v4_0.c and vega10_sdma_pkt_open.h.
 * See docs/graphics-discovery.md. This is not a ring/MMIO frontend. */
static uint32_t word(const uint8_t *p) {
    return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
static uint64_t address(const uint8_t *p) { return word(p)|((uint64_t)word(p+4)<<32); }
static bool valid_range(uint64_t a,size_t n) { return n && n-1<=UINT64_MAX-a; }
/* AMD's published SDMA model, pollRegMemFunc (pinned in graphics-discovery).
 * Unsigned 32-bit comparisons; unconditional and reserved functions reject. */
static bool poll_matches(unsigned function,uint32_t value,uint32_t reference) {
    switch(function) {
    case 1:return value<reference;
    case 2:return value<=reference;
    case 3:return value==reference;
    case 4:return value!=reference;
    case 5:return value>=reference;
    case 6:return value>reference;
    default:return false;
    }
}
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
static enum amd_sdma_status stream(struct amd_sdma *,const uint8_t *,size_t,
                                  uint64_t,bool,bool,size_t *);
struct ib_memory { struct amd_sdma *parent; uint64_t base; size_t bytes; };
static bool ib_read(void *ctx,uint64_t a,void *out,size_t n) {
    struct ib_memory *m=ctx;
    return m->parent->read(m->parent->context,a,out,n);
}
static bool ib_write(void *ctx,uint64_t a,const void *in,size_t n) {
    struct ib_memory *m=ctx;
    if(a<=m->base?m->base-a<n:a-m->base<m->bytes)return false;
    return m->parent->write(m->parent->context,a,in,n);
}
static enum amd_sdma_status packet(struct amd_sdma *d,const uint8_t *p,size_t n,
                                  uint64_t position,bool allow_ib,bool allow_poll,size_t *used) {
    if(d->poll.active) {
        if(n<24 || position!=d->poll.position)return AMD_SDMA_CONFIG;
        for(unsigned i=0;i<6;i++)if(word(p+4*i)!=d->poll.packet[i])return AMD_SDMA_CONFIG;
    }
    if(n<4)return AMD_SDMA_TRUNCATED;
    uint32_t header=word(p);
    if(header==6) {
        if(n<8)return AMD_SDMA_TRUNCATED;
        if(word(p+4)>0x0fffffffu || !d->trap)return AMD_SDMA_UNSUPPORTED;
        if(!d->trap(d->trap_context,word(p+4)))return AMD_SDMA_INTERRUPT;
        *used=8;return AMD_SDMA_OK;
    }
    if((header&0x0fffffffu)==8) {
        unsigned function=(header>>28)&7;
        if(function<1 || function>6)return AMD_SDMA_UNSUPPORTED;
        if(!allow_poll)return AMD_SDMA_UNSUPPORTED;
        if(n<24)return AMD_SDMA_TRUNCATED;
        uint32_t ref=word(p+12),mask=word(p+16),timing=word(p+20);
        unsigned interval=timing&0xffff;
        if((timing&0xffff0000u)!=0x0fff0000u || !interval || (ref&~mask))return AMD_SDMA_UNSUPPORTED;
        bool memory=(header&0x80000000u)!=0;
        uint64_t a=address(p+4);
        if(a&3)return AMD_SDMA_RANGE;
        if(!memory && (word(p+8) || (!d->read_register && !d->read_register_masked)))return AMD_SDMA_UNSUPPORTED;
        if(d->poll.active) {
            if(d->poll_ticks<d->poll.last_tick)return AMD_SDMA_CONFIG;
            if(d->poll_ticks-d->poll.last_tick<interval)return AMD_SDMA_WAIT;
        }
        uint32_t value;
        if(memory) {
            uint8_t raw[4];
            if(!transfer(d,a,raw,4,false))return AMD_SDMA_MEMORY;
            value=word(raw);
        } else {
            bool ok=d->read_register_masked?
                d->read_register_masked(d->register_context,(uint32_t)a,mask,&value):
                d->read_register(d->register_context,(uint32_t)a,&value);
            if(!ok)return AMD_SDMA_REGISTER;
        }
        if(poll_matches(function,value&mask,ref)) {
            memset(&d->poll,0,sizeof d->poll);*used=24;return AMD_SDMA_OK;
        }
        d->poll.active=true;d->poll.position=position;d->poll.last_tick=d->poll_ticks;
        for(unsigned i=0;i<6;i++)d->poll.packet[i]=word(p+4*i);
        return AMD_SDMA_WAIT;
    }
    if(!(header&0xc000ffffu)) { /* NOP with 14-bit extra-dword count. */
        size_t bytes=((size_t)(header>>16)+1)*4;
        if(n<bytes)return AMD_SDMA_TRUNCATED;
        *used=bytes;return AMD_SDMA_OK;
    }
    if(header==4) { /* INDIRECT, VMID 0, no context-save area. */
        if(!allow_ib)return AMD_SDMA_UNSUPPORTED;
        if(n<24)return AMD_SDMA_TRUNCATED;
        uint32_t count=word(p+12);
        if(!count || count>0xfffff || word(p+16) || word(p+20))return AMD_SDMA_UNSUPPORTED;
        uint64_t base=address(p+4);
        size_t bytes=(size_t)count*4;
        if((base&31) || ((position+24)&31) || !valid_range(base,bytes))return AMD_SDMA_RANGE;
        uint8_t *snapshot=malloc(bytes);
        if(!snapshot)return AMD_SDMA_RESOURCE;
        if(!transfer(d,base,snapshot,bytes,false)) { free(snapshot);return AMD_SDMA_MEMORY; }
        struct ib_memory memory={d,base,bytes};
        struct amd_sdma child={.context=&memory,.read=ib_read,.write=ib_write};
        size_t completed=0;
        enum amd_sdma_status status=stream(&child,snapshot,bytes,0,false,false,&completed);
        free(snapshot);
        if(status!=AMD_SDMA_OK)return status;
        *used=24;return AMD_SDMA_OK;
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
    if(header==0xf000000eu) { /* SRBM_WRITE, full four-byte enable. */
        if(n<12)return AMD_SDMA_TRUNCATED;
        uint32_t reg=word(p+4);
        if(reg>0x3ffff || !d->write_register)return AMD_SDMA_UNSUPPORTED;
        if(!d->write_register(d->register_context,reg*4,word(p+8)))return AMD_SDMA_REGISTER;
        *used=12;return AMD_SDMA_OK;
    }
    /* PTEPDE_GEN layout: original kernel; 19-bit count and generation rule:
     * AMD-authored gem5 model pinned in docs/graphics-discovery.md. */
    if(header==12) {
        if(n<40)return AMD_SDMA_TRUNCATED;
        if(word(p+36)>0x7ffff)return AMD_SDMA_UNSUPPORTED;
        size_t count=(size_t)word(p+36)+1,bytes=count*8;
        uint64_t dst=address(p+4),mask=address(p+12);
        uint64_t value=address(p+20),increment=address(p+28);
        if((dst&7) || !valid_range(dst,bytes))return AMD_SDMA_RANGE;
        uint8_t *data=malloc(bytes);
        if(!data)return AMD_SDMA_RESOURCE;
        for(size_t entry=0;entry<count;entry++) {
            uint64_t pte=value|mask;
            for(unsigned byte=0;byte<8;byte++)data[entry*8+byte]=(uint8_t)(pte>>(byte*8));
            value+=increment;
        }
        bool ok=transfer(d,dst,data,bytes,true);
        free(data);
        if(!ok)return AMD_SDMA_MEMORY;
        *used=40;return AMD_SDMA_OK;
    }
    if(header==11 || header==0x8000000bu) { /* CONST_FILL: byte / dword, no swap. */
        if(n<20)return AMD_SDMA_TRUNCATED;
        uint32_t encoded=word(p+16);
        if(encoded>0x3fffff)return AMD_SDMA_UNSUPPORTED;
        size_t width=header==11?1:4;
        /* OSS4 counts bytes minus one; dword mode ignores low two bits. */
        size_t count=((size_t)encoded/width+1)*width;
        uint64_t dst=address(p+4);
        if(dst%width || !valid_range(dst,count))return AMD_SDMA_RANGE;
        uint8_t *data=malloc(count);
        if(!data)return AMD_SDMA_RESOURCE;
        for(size_t i=0;i<count;i++)data[i]=p[12+i%width];
        bool ok=transfer(d,dst,data,count,true);
        free(data);
        if(!ok)return AMD_SDMA_MEMORY;
        *used=20;return AMD_SDMA_OK;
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
static enum amd_sdma_status stream(struct amd_sdma *d,const uint8_t *p,size_t n,
                                  uint64_t position,bool allow_ib,bool allow_poll,size_t *done) {
    size_t offset=0;
    while(offset<n) {
        size_t used=0;
        enum amd_sdma_status status=packet(d,p+offset,n-offset,position+offset,allow_ib,allow_poll,&used);
        if(status!=AMD_SDMA_OK) { if(status!=AMD_SDMA_WAIT)d->stopped=true;return status; }
        offset+=used;*done=offset;
    }
    return AMD_SDMA_OK;
}
enum amd_sdma_status amd_sdma_execute_policy(struct amd_sdma *d,const void *p,size_t n,
                                           uint64_t position,bool indirect_enabled,size_t *done) {
    if(done)*done=0;
    if(!d)return AMD_SDMA_CONFIG;
    if(d->stopped)return AMD_SDMA_STOPPED;
    if(!done || (!p && n) || !d->read || !d->write || (position&3)) {
        d->stopped=true;return AMD_SDMA_CONFIG;
    }
    if(d->poll.active && !n) { d->stopped=true;return AMD_SDMA_CONFIG; }
    return stream(d,p,n,position,indirect_enabled,true,done);
}
bool amd_sdma_advance_poll_ticks(struct amd_sdma *d,uint64_t ticks) {
    if(!d || ticks>UINT64_MAX-d->poll_ticks)return false;
    d->poll_ticks+=ticks;return true;
}
enum amd_sdma_status amd_sdma_execute_at(struct amd_sdma *d,const void *p,size_t n,
                                       uint64_t position,size_t *done) {
    return amd_sdma_execute_policy(d,p,n,position,true,done);
}
enum amd_sdma_status amd_sdma_execute(struct amd_sdma *d,const void *p,size_t n,size_t *done) {
    return amd_sdma_execute_at(d,p,n,0,done);
}
