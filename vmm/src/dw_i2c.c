#include "dw_i2c.h"
#include <string.h>

/* Register contract: ChromiumOS kernel f1167629f209,
 * drivers/i2c/busses/i2c-designware-{core.h,master.c}.
 * Synchronous master-only model. Clock timing, DMA and slave mode are absent.
 * No TPM responses are synthesized by this transport. */
static uint32_t raw(const struct dw_i2c *d) {
    uint32_t bits=d->latched;
    if(d->regs[0x6c/4]&1) {
        if(!d->aborted)bits|=1u<<4; /* synchronous TX FIFO is empty */
        if(d->count>d->regs[0x38/4])bits|=1u<<2;
    }
    return bits;
}
static void update(struct dw_i2c *d) {
    bool level=(d->regs[0x6c/4]&1) && (raw(d)&d->regs[0x30/4]);
    if(level!=d->irq_level){d->irq_level=level;if(d->irq)d->irq(d->context,level);}
}
static bool event(struct dw_i2c *d,enum dw_i2c_event e,uint8_t *value) {
    return d->bus && d->bus(d->context,e,(uint8_t)(d->regs[1]&0x7f),value);
}
static void end(struct dw_i2c *d,enum dw_i2c_event e) {
    uint8_t unused=0;
    if(d->active)event(d,e,&unused);
    d->active=false;
}
static void abort_transfer(struct dw_i2c *d,uint32_t reason) {
    end(d,DW_I2C_ABORT);d->head=d->count=0;
    d->abort_source=reason;d->aborted=true;d->latched|=1u<<6;
}
void dw_i2c_init(struct dw_i2c *d,dw_i2c_bus bus,dw_i2c_irq irq,void *ctx) {
    memset(d,0,sizeof *d);d->bus=bus;d->irq=irq;d->context=ctx;
    d->regs[0]=0x65;
}
bool dw_i2c_read(struct dw_i2c *d,unsigned off,unsigned width,uint64_t *value) {
    if(!value || width!=4 || (off&3) || off>=256)return false;
    uint32_t result=d->regs[off/4];
    switch(off) {
    case 0x10:
        result=0;
        if(d->count){result=d->rx[d->head];d->head=(d->head+1)%DW_I2C_FIFO_SIZE;d->count--;}
        else d->latched|=1;
        break;
    case 0x2c:result=raw(d)&d->regs[0x30/4];break;
    case 0x34:result=raw(d);break;
    case 0x40:d->latched=0;d->abort_source=0;d->aborted=false;result=0;break;
    case 0x44:case 0x48:case 0x4c:case 0x50:case 0x54:case 0x58:
    case 0x5c:case 0x60:case 0x64:case 0x68: {
        static const unsigned bits[]={0,1,3,5,6,7,8,9,10,11};
        d->latched&=~(1u<<bits[(off-0x44)/4]);
        if(off==0x54){d->abort_source=0;d->aborted=false;}
        result=0;break;
    }
    case 0x70:result=6|(d->count?8:0)|(d->count==DW_I2C_FIFO_SIZE?16:0)|(d->active?0x21:0);break;
    case 0x74:result=0;break;
    case 0x78:result=d->count;break;
    case 0x80:result=d->abort_source;break;
    case 0x9c:result=d->regs[0x6c/4]&1;break;
    case 0xa8:d->latched&=~(1u<<12);result=0;break;
    case 0xf4:result=((DW_I2C_FIFO_SIZE-1)<<16)|((DW_I2C_FIFO_SIZE-1)<<8)|0x8a;break;
    case 0xf8:result=0x3131312a;break;
    case 0xfc:result=0x44570140;break;
    default:break;
    }
    *value=result;update(d);return true;
}
bool dw_i2c_write(struct dw_i2c *d,unsigned off,unsigned width,uint64_t value) {
    if(width!=4 || (off&3) || off>=256)return false;
    uint32_t v=(uint32_t)value;
    switch(off) {
    case 0x00:case 0x04:case 0x08:
        if(!(d->regs[0x6c/4]&1))d->regs[off/4]=v;
        break;
    case 0x14:case 0x18:case 0x1c:case 0x20:case 0x24:case 0x28:
    case 0x7c:case 0xa0:case 0xa4:d->regs[off/4]=v;break;
    case 0x30:d->regs[off/4]=v&0x3fff;break;
    case 0x38:case 0x3c:d->regs[off/4]=v<DW_I2C_FIFO_SIZE?v:DW_I2C_FIFO_SIZE-1;break;
    case 0x6c:
        if(!(v&1)) {
            end(d,DW_I2C_ABORT);d->head=d->count=0;
            d->latched=d->abort_source=0;d->aborted=false;
        } else if(v&2)abort_transfer(d,1u<<16);
        d->regs[off/4]=v&1;break;
    case 0x10: {
        if(!(d->regs[0x6c/4]&1)||d->aborted)break;
        if(!(d->regs[0]&1)){abort_transfer(d,1u<<11);break;}
        /* Only 7-bit addressing is implemented; never alias a 10-bit target. */
        if((d->regs[0]&0x10)||(d->regs[1]&~0x7fu)){abort_transfer(d,1u<<1);break;}
        bool read=(v&0x100)!=0;uint8_t byte=(uint8_t)v;
        if(!d->active || (v&0x400) || read!=d->reading) {
            if(d->active && !(d->regs[0]&0x20)){abort_transfer(d,1u<<10);break;}
            d->latched|=1u<<(d->active?12:10);
            d->active=true;d->reading=read;
            if(!event(d,read?DW_I2C_START_READ:DW_I2C_START_WRITE,&byte)){
                abort_transfer(d,1);break;
            }
        }
        if(!event(d,read?DW_I2C_READ:DW_I2C_WRITE,&byte)){abort_transfer(d,8);break;}
        if(read) {
            if(d->count==DW_I2C_FIFO_SIZE)d->latched|=2;
            else {d->rx[(d->head+d->count)%DW_I2C_FIFO_SIZE]=byte;d->count++;}
        }
        if(v&0x200){end(d,DW_I2C_STOP);d->latched|=1u<<9;}
        break;
    }
    default:break; /* read-only/reserved register */
    }
    update(d);return true;
}
