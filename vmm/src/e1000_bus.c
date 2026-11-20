#include "e1000_bus.h"
static bool valid(const struct e1000_bus *b) {return b && b->eeprom && b->interrupt;}
static uint32_t mask(unsigned n) {return n==4?UINT32_MAX:(1u<<(8*n))-1;}
static bool field(unsigned offset,unsigned width,unsigned base,unsigned bytes) {
    return (width==1 || width==2 || width==4) && !(offset&(width-1)) &&
        offset>=base && width<=bytes && offset-base<=bytes-width;
}
bool e1000_bus_init(struct e1000_bus *b,struct e1000_eecd *e,struct e1000_interrupt *irq,
    const struct e1000_ids *defaults,uint64_t base,uint32_t io) {
    if(!b || !e || !irq || !irq->line || irq->causes || irq->mask || irq->asserted || (io&7))return false;
    struct e1000_bus next={0};
    if(!pci_memory_bar_init(&next.registers,0x20000,base,false,false) ||
       e1000_identity_scan(e,defaults,&next.identity)!=E1000_IDENTITY_OK ||
       !(next.identity.init1&0x2000) || next.identity.ids.vendor!=0x8086 ||
       next.identity.ids.device!=0x100e)return false;
    next.eeprom=e;next.interrupt=irq;next.io_base=io;*b=next;return true;
}
bool e1000_bus_config_read(struct e1000_bus *b,unsigned a,unsigned n,uint32_t *v) {
    if(!valid(b) || !v)return false;
    uint32_t value;unsigned base;
    if(field(a,n,0,4)) {base=0;value=b->identity.ids.vendor|((uint32_t)b->identity.ids.device<<16);}
    else if(field(a,n,4,2)) {base=4;value=b->command;}
    else if(field(a,n,0x10,4))return pci_memory_bar_read(&b->registers,a-0x10,n,v);
    else if(field(a,n,0x18,4)) {base=0x18;value=b->io_base|1;}
    else if(field(a,n,0x2c,4)) {base=0x2c;value=b->identity.ids.subvendor|((uint32_t)b->identity.ids.subsystem<<16);}
    else return false;
    *v=(value>>(8*(a-base)))&mask(n);return true;
}
bool e1000_bus_config_write(struct e1000_bus *b,unsigned a,unsigned n,uint32_t v) {
    if(!valid(b) || (n!=1 && n!=2 && n!=4) || (v&~mask(n)))return false;
    if(field(a,n,4,2)) {
        unsigned shift=8*(a-4);uint32_t next=(b->command&~(mask(n)<<shift))|(v<<shift);
        if(next&~7u)return false; /* Extra command/error policies unimplemented. */
        b->command=(uint16_t)next;return true;
    }
    if(field(a,n,0x10,4))return pci_memory_bar_write(&b->registers,a-0x10,n,v);
    if(field(a,n,0x18,4)) {
        unsigned shift=8*(a-0x18);
        b->io_base=((b->io_base&~(mask(n)<<shift))|(v<<shift))&~7u;return true;
    }
    return false;
}
bool e1000_bus_master(const struct e1000_bus *b) {return valid(b) && (b->command&4)!=0;}
static enum e1000_bus_result read_reg(struct e1000_bus *b,uint32_t a,unsigned n,uint32_t *v) {
    if(n!=4 || (a&3) || !v)return E1000_BUS_UNSUPPORTED;
    bool ok=a==0x10?e1000_eecd_read(b->eeprom,a,n,v):e1000_interrupt_read(b->interrupt,a,n,v);
    return ok?E1000_BUS_OK:E1000_BUS_UNSUPPORTED;
}
static enum e1000_bus_result write_reg(struct e1000_bus *b,uint32_t a,unsigned n,uint32_t v) {
    if(n!=4 || (a&3))return E1000_BUS_UNSUPPORTED;
    bool ok=a==0x10?e1000_eecd_write(b->eeprom,a,n,v):e1000_interrupt_write(b->interrupt,a,n,v);
    return ok?E1000_BUS_OK:E1000_BUS_UNSUPPORTED;
}
enum e1000_bus_result e1000_bus_mmio_read(struct e1000_bus *b,uint64_t a,unsigned n,uint32_t *v) {
    uint64_t offset;
    if(!valid(b))return E1000_BUS_UNSUPPORTED;
    if(!pci_memory_bar_translate(&b->registers,(b->command&2)!=0,a,n,&offset))return E1000_BUS_NO_DECODE;
    return read_reg(b,(uint32_t)offset,n,v);
}
enum e1000_bus_result e1000_bus_mmio_write(struct e1000_bus *b,uint64_t a,unsigned n,uint32_t v) {
    uint64_t offset;
    if(!valid(b))return E1000_BUS_UNSUPPORTED;
    if(!pci_memory_bar_translate(&b->registers,(b->command&2)!=0,a,n,&offset))return E1000_BUS_NO_DECODE;
    return write_reg(b,(uint32_t)offset,n,v);
}
static bool io_decode(struct e1000_bus *b,uint32_t a,unsigned n) {
    return (b->command&1) && b->io_base && n && a>=b->io_base &&
        (uint64_t)a-b->io_base<8 && n<=8-((uint64_t)a-b->io_base);
}
enum e1000_bus_result e1000_bus_io_read(struct e1000_bus *b,uint32_t a,unsigned n,uint32_t *v) {
    if(!valid(b))return E1000_BUS_UNSUPPORTED;
    if(!io_decode(b,a,n))return E1000_BUS_NO_DECODE;
    if(n!=4 || !v)return E1000_BUS_UNSUPPORTED;
    if(a==b->io_base) {*v=b->io_address;return E1000_BUS_OK;}
    return a==b->io_base+4?read_reg(b,b->io_address,n,v):E1000_BUS_UNSUPPORTED;
}
enum e1000_bus_result e1000_bus_io_write(struct e1000_bus *b,uint32_t a,unsigned n,uint32_t v) {
    if(!valid(b))return E1000_BUS_UNSUPPORTED;
    if(!io_decode(b,a,n))return E1000_BUS_NO_DECODE;
    if(n!=4)return E1000_BUS_UNSUPPORTED;
    if(a==b->io_base) {b->io_address=v&0xfffff;return E1000_BUS_OK;}
    return a==b->io_base+4?write_reg(b,b->io_address,n,v):E1000_BUS_UNSUPPORTED;
}
