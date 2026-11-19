#include "ahci_pio.h"
#include <string.h>

static bool active(const struct ahci_receive *p) {
    return p->slot<32 && (p->ci&(UINT32_C(1)<<p->slot));
}
static bool overlap(uint64_t a,uint64_t n,uint64_t b,uint64_t k) {
    return a<b+k && b<a+n; /* callers first bound both ranges in guest RAM */
}
enum ahci_receive_result ahci_pio_setup(struct ahci_receive *p,struct guest_memory *m,
    uint64_t generation,bool enabled,const uint8_t *f,size_t length) {
    if(!p || !f || length!=20 || generation!=p->generation)return AHCI_RECEIVE_REJECTED;
    if(p->pending || p->pio_active)return AHCI_RECEIVE_BUSY;
    if(!enabled || p->fatal_taskfile || !active(p))return AHCI_RECEIVE_UNSUPPORTED;
    if(!(p->tfd&0x88))return AHCI_RECEIVE_IGNORED;
    unsigned count=(unsigned)f[16]|((unsigned)f[17]<<8);
    bool input=(f[1]&0x20)!=0;
    if(f[0]!=0x5f || (f[1]&~0x60) || f[11] || f[14] || f[18] || f[19] ||
       (f[2]&0x89)!=8 || (f[15]&1) || !count || count>8192 || (count&1))
        return AHCI_RECEIVE_UNSUPPORTED;
    if(!input && (f[15]&0x89)!=0x80)return AHCI_RECEIVE_UNSUPPORTED;
    uint64_t fb=p->address64?p->fis_base:(uint32_t)p->fis_base;
    uint64_t clb=p->address64?p->command_list:(uint32_t)p->command_list;
    uint8_t *receive=(fb&255)?NULL:guest_ptr(m,fb,256);
    if(!receive || (clb&1023) || !guest_ptr(m,clb,1024))return AHCI_RECEIVE_DMA_FAULT;
    if(overlap(fb,256,clb,1024))return AHCI_RECEIVE_UNSUPPORTED;
    memcpy(receive+0x20,f,20);
    p->tfd=((uint32_t)f[3]<<8)|f[2];
    p->pio_count=(uint16_t)count;p->pio_status=f[15];p->pio_error=f[3];
    p->pio_interrupt=(f[1]&0x40)!=0;p->pio_active=true;p->pio_input=input;
    return AHCI_RECEIVE_PUBLISHED;
}
static enum ahci_receive_result data_block(struct ahci_receive *p,struct guest_memory *m,
    uint64_t generation,const struct ahci_prdt *plan,const uint8_t *data,size_t length,
    struct ahci_pio_stream *stream,bool output) {
    if(!p || !p->pio_active || generation!=p->generation || !active(p) || !data)
        return AHCI_RECEIVE_REJECTED;
    if(p->fatal_taskfile || length!=p->pio_count)return AHCI_RECEIVE_UNSUPPORTED;
    if(p->pio_input==output)return AHCI_RECEIVE_UNSUPPORTED;
    if(!plan || !plan->entries || !plan->count || p->transferred>plan->bytes ||
       length>plan->bytes-p->transferred || length>UINT32_MAX-p->transferred)
        return AHCI_RECEIVE_REJECTED;
    uint64_t fb=p->address64?p->fis_base:(uint32_t)p->fis_base;
    uint64_t clb=p->address64?p->command_list:(uint32_t)p->command_list;
    uint8_t *receive=(fb&255)?NULL:guest_ptr(m,fb,256);
    uint8_t *headers=(clb&1023)?NULL:guest_ptr(m,clb,1024);
    if(!receive || !headers)return AHCI_RECEIVE_DMA_FAULT;
    if(overlap(fb,256,clb,1024))return AHCI_RECEIVE_UNSUPPORTED;
    uint64_t total=0;bool ioc=false;
    uint32_t end=p->transferred+(uint32_t)length;
    if(!stream)for(unsigned i=0;i<plan->count;i++) {
        const struct ahci_prd *d=&plan->entries[i];
        if(!d->length || (d->length&1) || (d->address&1) ||
           !d->memory || guest_ptr(m,d->address,d->length)!=d->memory)
            return AHCI_RECEIVE_DMA_FAULT;
        if(overlap(d->address,d->length,fb,256) || overlap(d->address,d->length,clb,1024))
            return AHCI_RECEIVE_UNSUPPORTED;
        total+=d->length;
        if(d->interrupt && total>p->transferred && total<=end)ioc=true;
    }
    if(!stream && total!=plan->bytes)return AHCI_RECEIVE_REJECTED;
    /* The complete snapshot and completion destinations are checked before DMA. */
    if(stream){
        if(stream->receiver!=p || stream->memory!=m || stream->plan!=plan ||
           stream->transferred!=p->transferred || stream->clb!=clb || stream->fb!=fb ||
           stream->index>=plan->count || stream->offset>=plan->entries[stream->index].length)
            return AHCI_RECEIVE_REJECTED;
        size_t remaining=length;
        while(remaining){
            const struct ahci_prd *entry=&plan->entries[stream->index];
            size_t take=entry->length-stream->offset;if(take>remaining)take=remaining;
            if(output)memcpy((uint8_t *)data,entry->memory+stream->offset,take);
            else memcpy(entry->memory+stream->offset,data,take);
            stream->offset+=(uint32_t)take;data+=take;remaining-=take;
            if(stream->offset==entry->length){
                if(entry->interrupt)ioc=true;
                stream->index++;stream->offset=0;
            }
        }
        stream->transferred=end;
    }else if(!ahci_prdt_write(plan,p->transferred,data,length))return AHCI_RECEIVE_REJECTED;
    p->transferred=end;p->tfd=((uint32_t)p->pio_error<<8)|p->pio_status;
    if(!(p->pio_status&0x88)) {
        uint8_t *prdbc=headers+p->slot*32+4;
        for(unsigned i=0;i<4;i++)prdbc[i]=(uint8_t)(end>>(i*8));
        p->ci&=~(UINT32_C(1)<<p->slot);p->slot=32;
    }
    if(ioc)p->interrupt_status|=0x20;
    if(p->pio_interrupt)p->interrupt_status|=2;
    p->pio_active=false;p->pio_count=0;p->pio_interrupt=false;p->pio_input=false;
    p->pio_status=p->pio_error=0;
    return AHCI_RECEIVE_PUBLISHED;
}
enum ahci_receive_result ahci_pio_data(struct ahci_receive *p,struct guest_memory *m,
    uint64_t generation,const struct ahci_prdt *plan,const uint8_t *data,size_t length){
    return data_block(p,m,generation,plan,data,length,NULL,false);
}
bool ahci_pio_stream_init(struct ahci_pio_stream *s,struct ahci_receive *p,struct guest_memory *m,
    uint64_t generation,const struct ahci_prdt *plan){
    if(!s || s->receiver || !p || generation!=p->generation || p->transferred || !active(p) ||
       !plan || !plan->entries || !plan->count)return false;
    uint64_t fb=p->address64?p->fis_base:(uint32_t)p->fis_base;
    uint64_t clb=p->address64?p->command_list:(uint32_t)p->command_list;
    if((fb&255) || (clb&1023) || !guest_ptr(m,fb,256) || !guest_ptr(m,clb,1024) ||
       overlap(fb,256,clb,1024))return false;
    uint64_t total=0;
    for(unsigned i=0;i<plan->count;i++){
        const struct ahci_prd *d=&plan->entries[i];
        if(!d->length || (d->length&1) || (d->address&1) || !d->memory ||
           guest_ptr(m,d->address,d->length)!=d->memory || overlap(d->address,d->length,fb,256) ||
           overlap(d->address,d->length,clb,1024))return false;
        total+=d->length;
    }
    if(total!=plan->bytes)return false;
    *s=(struct ahci_pio_stream){.receiver=p,.memory=m,.plan=plan,.generation=generation,.clb=clb,.fb=fb};
    return true;
}
enum ahci_receive_result ahci_pio_stream_data(struct ahci_pio_stream *s,const uint8_t *data,size_t length){
    if(!s)return AHCI_RECEIVE_REJECTED;
    return data_block(s->receiver,s->memory,s->generation,s->plan,data,length,s,false);
}
enum ahci_receive_result ahci_pio_stream_read(struct ahci_pio_stream *s,uint8_t *data,size_t length){
    if(!s)return AHCI_RECEIVE_REJECTED;
    return data_block(s->receiver,s->memory,s->generation,s->plan,data,length,s,true);
}
