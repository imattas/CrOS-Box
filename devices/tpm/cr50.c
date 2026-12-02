#include "cr50.h"
#include <string.h>

/* Register layer only: no DesignWare registers, PIC knowledge, or TPM engine
 * implementation. Cr50 common/tpm_registers.c supplies the single-locality,
 * 2048-byte FIFO and command-ready transition reference. */
static uint32_t be32(const uint8_t *b){return ((uint32_t)b[0]<<24)|((uint32_t)b[1]<<16)|((uint32_t)b[2]<<8)|b[3];}
static void le32(uint8_t *b,uint32_t n){for(unsigned i=0;i<4;i++)b[i]=(uint8_t)(n>>(8*i));}
static bool tag_valid(const uint8_t *b){return b[0]==0x80 && (b[1]==1 || b[1]==2);}
static void idle(struct cr50 *d) {
    d->state=CR50_IDLE;d->ready_bit=false;
    d->command_size=d->response_size=d->response_pos=0;
}
void cr50_init(struct cr50 *d,cr50_execute execute,void *ctx) {
    memset(d,0,sizeof *d);d->execute=execute;d->engine_context=ctx;
}
static uint32_t status(const struct cr50 *d) {
    size_t remaining=d->state==CR50_RESPONSE?d->response_size-d->response_pos:0;
    size_t burst=remaining && remaining<63?remaining:63;
    uint32_t value=0x04000080|((uint32_t)burst<<8);
    if(d->ready_bit)value|=0x40;
    if(remaining)value|=0x10;
    if(d->state==CR50_RECEIVING &&
       (d->command_size<6 || d->command_size<be32(d->command+2)))value|=8;
    return value;
}
bool cr50_read(struct cr50 *d,uint8_t reg,void *buffer,size_t size) {
    if(d->fault || !buffer)return false;
    uint8_t *b=buffer;
    if(reg==0 && size==1){b[0]=0x80|(d->locality?0x20:0);return true;}
    if(reg==6 && size==4){le32(b,0x00281ae0);return true;}
    if(reg==1 && size==4){le32(b,status(d));return true;}
    if(!d->locality)return false;
    if(reg==5 && d->state==CR50_RESPONSE && size && size<=63 && size<=d->response_size-d->response_pos) {
        memcpy(b,d->response+d->response_pos,size);d->response_pos+=size;
        if(d->response_pos==d->response_size)d->ready_bit=false;
        return true;
    }
    return false;
}
bool cr50_write(struct cr50 *d,uint8_t reg,const void *buffer,size_t size) {
    if(d->fault || !buffer)return false;
    const uint8_t *b=buffer;
    if(reg==0 && size==1) {
        if(b[0]==2){d->locality=true;return true;}
        if(b[0]==0x20){d->locality=false;idle(d);return true;}
        return false;
    }
    if(!d->locality)return false;
    if(reg==1 && size==4 && !b[1] && !b[2] && !b[3]) {
        if(b[0]==0x40) {
            if(d->state==CR50_IDLE || d->state==CR50_READY){d->state=CR50_READY;d->ready_bit=true;}
            else idle(d);
            return true;
        }
        if(b[0]==2 && d->state==CR50_RESPONSE){d->response_pos=0;return true;}
        if(b[0]!=0x20 || d->state!=CR50_RECEIVING || d->command_size<10 ||
           d->command_size!=be32(d->command+2) || !d->execute)return false;
        size_t response_size=sizeof d->response;
        if(!d->execute(d->engine_context,d->command,d->command_size,d->response,&response_size) ||
           response_size<10 || response_size>sizeof d->response ||
           !tag_valid(d->response) || be32(d->response+2)!=response_size) {
            d->fault=true;d->response_size=0;return false;
        }
        d->response_size=response_size;d->response_pos=0;d->state=CR50_RESPONSE;
        return true;
    }
    /* SPI framing supports 64-byte writes. I2C's selector + payload frame
     * limit belongs to cr50_i2c_put(), not the common register state machine. */
    if(reg==5 && size && size<=64 && (d->state==CR50_READY || d->state==CR50_RECEIVING)) {
        if(size>sizeof d->command-d->command_size)return false;
        size_t count=d->command_size+size;
        memcpy(d->command+d->command_size,b,size);
        if(count>=2 && !tag_valid(d->command))return false;
        if(count>=6) {
            uint32_t expected=be32(d->command+2);
            if(expected<10 || expected>sizeof d->command || count>expected)return false;
        }
        d->command_size=count;d->state=CR50_RECEIVING;return true;
    }
    return false;
}
