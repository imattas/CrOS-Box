#include "amd_spi.h"
#include <string.h>

#define FIFO 0x80u
#define FIFO_SIZE 71u
#define CMD 0x45u
#define TRIGGER 0x47u
#define TX_COUNT 0x48u
#define RX_COUNT 0x4bu

void amd_spi_init(struct amd_spi *s,amd_spi_transfer transfer,void *context) {
    memset(s,0,sizeof *s);s->transfer=transfer;s->context=context;
    s->regs[2]=0xc0; /* SPI_ACCESS_MAC_ROM_EN and SPI_HOST_ACCESS_ROM_EN. */
    s->regs[0x20]=1; /* SPI100 enabled. */
    s->regs[0x22]=0x33;s->regs[0x23]=0x33;
}
static bool valid(unsigned offset,unsigned size) {
    return (size==1||size==2||size==4||size==8) && offset<=256-size;
}
bool amd_spi_read(struct amd_spi *s,unsigned offset,unsigned size,uint64_t *value) {
    if(!s||!value||!valid(offset,size))return false;
    *value=0;
    for(unsigned i=0;i<size;i++)*value|=(uint64_t)s->regs[offset+i]<<(8*i);
    return true;
}
static void execute(struct amd_spi *s) {
    unsigned tx=s->regs[TX_COUNT],rx=s->regs[RX_COUNT];
    uint8_t response[FIFO_SIZE]={0};
    s->commands++;
    s->regs[3]|=0x80; /* Busy until the backend finishes. */
    s->regs[0x4f]|=0x80; /* SPI_STATUS mirror polled by board coreboot. */
    s->regs[2]&=(uint8_t)~0x20;
    bool ok=tx<=FIFO_SIZE && rx<=FIFO_SIZE-tx && s->transfer;
    if(ok)ok=s->transfer(s->context,s->regs[CMD],s->regs+FIFO,tx,response,rx);
    if(ok)memcpy(s->regs+FIFO+tx,response,rx);
    else {s->errors++;s->regs[2]|=0x20;} /* IllegalAccess; no fabricated response. */
    s->regs[3]&=0x7f;s->regs[0x4f]&=0x7f;s->regs[TRIGGER]&=0x7f;
}
bool amd_spi_write(struct amd_spi *s,unsigned offset,unsigned size,uint64_t value) {
    if(!s||!valid(offset,size))return false;
    bool trigger=false;
    for(unsigned i=0;i<size;i++) {
        unsigned reg=offset+i;uint8_t byte=(uint8_t)(value>>(8*i));
        if(reg>=0x4c && reg<=0x4f)continue; /* Read-only transfer status. */
        if(reg==3)byte=(byte&0x7f)|(s->regs[3]&0x80); /* Busy is read-only. */
        s->regs[reg]=byte;
        if(reg==TRIGGER && (byte&0x80))trigger=true;
    }
    if(trigger)execute(s);
    return true;
}
