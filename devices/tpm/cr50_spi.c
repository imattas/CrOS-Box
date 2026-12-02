#include "cr50_spi.h"
#include <string.h>

void cr50_spi_init(struct cr50_spi *s,cr50_spi_read_fn read,
                   cr50_spi_write_fn write,void *context) {
    memset(s,0,sizeof *s);s->read=read;s->write=write;s->context=context;
}
bool cr50_spi_select(struct cr50_spi *s) {
    if(s->active)return false;
    s->active=true;s->failed=false;s->reading=false;s->ready_clocked=false;
    s->header_used=s->count=s->position=0;s->address=0;
    return true;
}
static bool fail(struct cr50_spi *s){s->failed=true;return false;}
bool cr50_spi_clock(struct cr50_spi *s,uint8_t in,uint8_t *out) {
    if(!s->active || s->failed)return false;
    if(!out)return fail(s);
    if(s->header_used<4) {
        s->header[s->header_used++]=in;
        if(s->header_used==4) {
            uint32_t address=((uint32_t)s->header[1]<<16)|
                             ((uint32_t)s->header[2]<<8)|s->header[3];
            /* Only locality zero is implemented. Do not alias other localities. */
            if(address<0xd40000 || address>=0xd41000)return fail(s);
            s->address=address-0xd40000;
            s->count=(s->header[0]&0x3f)+1;
            s->reading=(s->header[0]&0x80)!=0;
            if(s->reading) {
                if(!s->read || !s->read(s->context,s->address,s->payload,s->count))
                    return fail(s);
            } else if(!s->write)return fail(s);
        }
        /* Stall through the header; the ready marker occupies its own clock. */
        *out=0;return true;
    }
    if(!s->ready_clocked){s->ready_clocked=true;*out=1;return true;}
    if(s->position==s->count)return fail(s);
    if(s->reading)*out=s->payload[s->position];
    else {s->payload[s->position]=in;*out=0;}
    s->position++;return true;
}
bool cr50_spi_release(struct cr50_spi *s) {
    if(!s->active)return false;
    s->active=false;
    if(s->failed)return false;
    /* An empty CS cycle is allowed while awake; this does not model sleep/wake. */
    if(!s->header_used)return true;
    if(s->header_used!=4 || !s->ready_clocked || s->position!=s->count)
        return fail(s);
    if(!s->reading && !s->write(s->context,s->address,s->payload,s->count))
        return fail(s);
    return true;
}
