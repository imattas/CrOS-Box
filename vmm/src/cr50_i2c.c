#include "cr50.h"
#include <string.h>

static void ready(struct cr50_i2c *t,bool high) {
    if(t->ready_pin)t->ready_pin(t->pin_context,high);
}
void cr50_i2c_init(struct cr50_i2c *t,struct cr50 *device,void (*pin)(void *,bool),void *ctx) {
    memset(t,0,sizeof *t);t->device=device;t->ready_pin=pin;t->pin_context=ctx;ready(t,true);
}
bool cr50_i2c_begin(struct cr50_i2c *t,bool reading) {
    if(t->active || t->device->fault || (reading&&!t->selected_valid))return false;
    t->active=true;t->reading=reading;t->used=t->read_pos=0;ready(t,true);return true;
}
bool cr50_i2c_put(struct cr50_i2c *t,uint8_t byte) {
    if(!t->active || t->reading || t->used==sizeof t->frame)return false;
    if(!t->used) {
        if(byte!=0 && byte!=1 && byte!=5 && byte!=6)return false;
    } else {
        uint8_t reg=t->frame[0];
        if(reg==6 || (reg==0 && t->used>1) || (reg==1 && t->used>4))return false;
        /* No engine: reject GO on the bus rather than inventing a response. */
        if(reg==1 && t->used==4 && t->frame[1]==0x20 && !t->device->execute)return false;
    }
    t->frame[t->used++]=byte;return true;
}
bool cr50_i2c_get(struct cr50_i2c *t,uint8_t *byte) {
    if(!byte || !t->active || !t->reading)return false;
    if(t->selected==5) {
        if(t->read_pos>=63 || !cr50_read(t->device,5,byte,1))return false;
    } else {
        size_t size=t->selected==0?1:4;
        if(t->read_pos>=size)return false;
        if(!t->read_pos && !cr50_read(t->device,t->selected,t->snapshot,size))return false;
        *byte=t->snapshot[t->read_pos];
    }
    t->read_pos++;return true;
}
bool cr50_i2c_end(struct cr50_i2c *t) {
    if(!t->active)return false;
    t->active=false;
    if(t->reading)return true;
    bool valid=t->used && (t->used==1 || cr50_write(t->device,t->frame[0],t->frame+1,t->used-1));
    if(!valid){t->rejected++;t->selected_valid=false;return false;}
    t->selected=t->frame[0];t->selected_valid=true;
    /* Falling edge signals completion of the register-select/write phase.
     * A subsequent START deasserts the pin before the next transaction. */
    ready(t,false);return true;
}
void cr50_i2c_abort(struct cr50_i2c *t) {
    t->active=false;t->used=t->read_pos=0;ready(t,true);
}
