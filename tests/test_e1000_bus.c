#include "e1000_bus.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void irq(void *ctx,bool level) {*(bool *)ctx=level;}
/* Synthetic register cell tests transport effects, not a physical PHY. */
static enum e1000_mdi_result mdi_cell(void *ctx,const struct e1000_mdi_request *r,uint16_t *out) {
    if(r->phy!=1 || r->reg!=5)return E1000_MDI_UNSUPPORTED;
    if(r->write)*(uint16_t *)ctx=r->data;else *out=*(uint16_t *)ctx;
    return E1000_MDI_DONE;
}
static bool tx_sink(void *ctx,const uint8_t *packet,size_t length) {
    if(length!=4)return false;memcpy(ctx,packet,4);return true;
}
int main(void) {
    uint16_t words[64]={0};words[10]=0x6000;words[15]=0x80;
    struct e1000_eecd e;assert(e1000_eecd_init(&e,words,64,true));
    bool level=false;struct e1000_interrupt intr;assert(e1000_interrupt_init(&intr,0,irq,&level));
    struct e1000_bus b;const struct e1000_ids ids={0x8086,0x100e,0,0};
    assert(e1000_bus_init(&b,&e,&intr,&ids,0xd2000000,0xc000));
    uint32_t v=99;
    assert(e1000_bus_config_read(&b,0,4,&v) && v==0x100e8086);
    assert(e1000_bus_config_read(&b,0x34,4,&v) && v==0xdc);
    assert(e1000_bus_config_read(&b,0x38,4,&v) && v==0);
    const uint32_t header[16]={0x100e8086,0x02300000,0x02000002,0,
        0xd2000000,0,0xc001,0,0,0,0,0,0,0xdc,0,0x00ff0100};
    /* Same full header range read by pinned pci_save_state(), with fixed expected values. */
    for(unsigned i=0;i<16;i++) {
        assert(e1000_bus_config_read(&b,i*4,4,&v) && v==header[i]);
        for(unsigned lane=0;lane<4;lane++)
            assert(e1000_bus_config_read(&b,i*4+lane,1,&v) && v==((header[i]>>(8*lane))&255));
    }
    assert(e1000_bus_config_write(&b,4,2,2));
    assert(e1000_bus_mmio_read(&b,0xd2000100,4,&v)==E1000_BUS_OK&&v==0);
    assert(e1000_bus_mmio_write(&b,0xd2000100,4,0x00008202)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd2000100,4,&v)==E1000_BUS_OK&&v==0x00008202);
    assert(e1000_bus_mmio_write(&b,0xd2002c00,4,4095)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd2002c00,4,&v)==E1000_BUS_OK&&v==4095);
    for(unsigned width=1;width<=4;width*=2)for(unsigned a=0x34;a<0x3c;a+=width) {
        assert(e1000_bus_config_write(&b,a,width,width==4?UINT32_MAX:(1u<<(width*8))-1));
        assert(e1000_bus_config_read(&b,0x34,4,&v) && v==0xdc);
        assert(e1000_bus_config_read(&b,0x38,4,&v) && v==0);
    }
    v=99;assert(!e1000_bus_config_read(&b,0x35,2,&v) && v==99);
    assert(!e1000_bus_config_write(&b,0x37,2,0));
    assert(!e1000_bus_config_read(&b,0x40,4,&v) && v==99);
    assert(!e1000_bus_config_write(&b,0x40,4,0)); /* No blanket reserved fallback. */
    assert(e1000_bus_config_write(&b,4,2,0));
    assert(b.command==0 && !level);
    assert(e1000_bus_config_read(&b,6,2,&v) && v==0x230);
    assert(e1000_bus_config_read(&b,4,4,&v) && v==0x02300000);
    /* Bus observations latch independently; config writes can only clear them. */
    assert(!e1000_bus_record_pci_errors(&b,0x100)); /* PERR response unsupported. */
    assert(!e1000_bus_record_pci_errors(&b,0x4000)); /* SERR generation unsupported. */
    assert(!e1000_bus_record_pci_errors(&b,0x8001));
    assert(e1000_bus_config_read(&b,6,2,&v) && v==0x230);
    assert(e1000_bus_record_pci_errors(&b,0xb800));
    assert(e1000_bus_config_read(&b,6,2,&v) && v==0xba30);
    assert(e1000_bus_config_read(&b,6,1,&v) && v==0x30);
    assert(e1000_bus_config_read(&b,7,1,&v) && v==0xba);
    assert(e1000_bus_config_write(&b,6,2,0));
    assert(e1000_bus_config_write(&b,6,1,0xff)); /* Read-only lower fields. */
    assert(e1000_bus_config_read(&b,6,2,&v) && v==0xba30);
    assert(!e1000_bus_config_write(&b,4,4,0xffff0800));
    assert(e1000_bus_config_read(&b,4,4,&v) && v==0xba300000); /* Atomic rejection. */
    assert(e1000_bus_config_write(&b,7,1,0x20));
    assert(e1000_bus_config_read(&b,6,2,&v) && v==0x9a30);
    assert(e1000_bus_config_write(&b,4,4,0x10000004));
    assert(e1000_bus_master(&b));
    assert(e1000_bus_config_read(&b,4,4,&v) && v==0x8a300004);
    assert(e1000_bus_config_write(&b,4,2,0)); /* Disabling mastering does not ack. */
    assert(e1000_bus_record_pci_errors(&b,0x2000)); /* Completed earlier transaction. */
    assert(e1000_bus_config_write(&b,6,2,0xffff));
    assert(e1000_bus_config_read(&b,6,2,&v) && v==0x230);
    for(unsigned bit=0;bit<16;bit++) {
        if(!(0xb800u&(1u<<bit)))continue;
        assert(e1000_bus_record_pci_errors(&b,(uint16_t)(1u<<bit)));
        assert(e1000_bus_config_read(&b,6,2,&v) && v==(0x230u|(1u<<bit)));
        assert(e1000_bus_config_write(&b,6,2,1u<<bit));
        assert(e1000_bus_config_read(&b,6,2,&v) && v==0x230);
    }
    v=99;assert(!e1000_bus_config_read(&b,5,2,&v) && v==99);
    assert(!e1000_bus_config_write(&b,5,2,0xffff));
    assert(!e1000_bus_config_write(&b,7,1,0x100));
    assert(!level);
    assert(e1000_bus_config_read(&b,0,4,&v) && v==0x100e8086);
    assert(e1000_bus_mmio_read(&b,0xd2000010,4,&v)==E1000_BUS_NO_DECODE && v==0x100e8086);
    assert(e1000_bus_config_read(&b,9,1,&v) && v==0);
    assert(e1000_bus_config_read(&b,10,2,&v) && v==0x0200);
    assert(e1000_bus_config_read(&b,8,4,&v) && v==0x02000002);
    assert(e1000_bus_config_read(&b,8,1,&v) && v==2);
    assert(e1000_bus_config_read(&b,8,2,&v) && v==2);
    assert(e1000_bus_config_read(&b,0x34,1,&v) && v==0xdc);
    assert(e1000_bus_config_read(&b,0xdc,4,&v) && v==0x0022e401);
    assert(e1000_bus_config_read(&b,0xe4,4,&v) && v==0x00020007);
    for(unsigned command=0;command<128;command++) {
        assert(e1000_bus_config_write(&b,0xe4,4,(command<<16)|0xffff));
        assert(e1000_bus_config_read(&b,0xe4,4,&v) && v==((command<<16)|7));
    }
    assert(!e1000_bus_config_write(&b,0xe6,2,0x80));
    assert(e1000_bus_config_read(&b,0xe6,2,&v) && v==127);
    assert(e1000_bus_config_write(&b,0xe7,1,0));
    assert(e1000_bus_config_write(&b,0xe6,1,2));
    assert(e1000_bus_config_write(&b,0xdc,4,0xffffffff));
    assert(e1000_bus_config_read(&b,0xdc,4,&v) && v==0x0022e401);
    assert(e1000_bus_config_read(&b,0xe8,4,&v) && v==0x0000fff8);
    assert(e1000_bus_config_write(&b,0xe8,4,0xffffffff));
    assert(e1000_bus_config_read(&b,0xe8,4,&v) && v==0x0000fff8);
    assert(e1000_bus_config_read(&b,0xe0,4,&v) && v==0);
    assert(e1000_bus_config_write(&b,0xe0,2,3));
    assert(e1000_bus_config_read(&b,0xe0,4,&v) && v==0);
    assert(b.command==0 && !level && !e1000_bus_master(&b));
    assert(e1000_bus_config_read(&b,12,4,&v) && v==0);
    assert(e1000_bus_config_write(&b,12,4,0xfffffd10));
    assert(e1000_bus_config_read(&b,12,4,&v) && v==0xfc10);
    /* Invalid cache-size readback is not assumed; latency low bits are absent. */
    for(unsigned i=0;i<256;i++) {
        assert(e1000_bus_config_read(&b,12,4,&v));uint32_t previous=v;
        bool supported=i==0 || i==4 || i==8 || i==16 || i==32;
        assert(e1000_bus_config_write(&b,12,1,i)==supported);
        assert(e1000_bus_config_read(&b,12,4,&v));
        assert(v==(supported?((previous&~255u)|i):previous));
        assert(e1000_bus_config_write(&b,13,1,i));
        assert(e1000_bus_config_read(&b,13,1,&v) && v==(i&0xfc));
    }
    assert(e1000_bus_config_read(&b,12,4,&v));uint32_t previous=v;
    assert(!e1000_bus_config_write(&b,12,4,0xffff0003));
    assert(e1000_bus_config_read(&b,12,4,&v) && v==previous);
    assert(e1000_bus_config_write(&b,14,2,0xffff));
    assert(e1000_bus_config_read(&b,14,2,&v) && v==0); /* RO, not a BIST launch. */
    assert(e1000_bus_config_read(&b,0x3c,4,&v) && v==0x00ff0100);
    assert(e1000_bus_config_write(&b,0x3c,4,0xaabbcc0b));
    assert(e1000_bus_config_read(&b,0x3c,4,&v) && v==0x00ff010b);
    assert(!level); /* Interrupt Line is metadata, not an interrupt request. */
    for(unsigned a=0x1c;a<=0x28;a+=4) {
        assert(e1000_bus_config_write(&b,a,4,0xffffffff));
        assert(e1000_bus_config_read(&b,a,4,&v) && v==0);
    }
    v=99;assert(!e1000_bus_config_read(&b,13,2,&v) && v==99);
    assert(!e1000_bus_config_write(&b,13,2,0));
    assert(!e1000_bus_config_write(&b,12,1,256));
    assert(e1000_bus_config_read(&b,0x14,4,&v) && v==0);
    assert(e1000_bus_config_write(&b,0x10,4,0xffffffff));
    assert(e1000_bus_config_read(&b,0x10,4,&v) && v==0xfffe0000);
    assert(e1000_bus_config_write(&b,0x10,4,0xd2000000));
    assert(e1000_bus_config_write(&b,0x18,4,0xffffffff));
    assert(e1000_bus_config_read(&b,0x18,4,&v) && v==0xffffffc1);
    assert(e1000_bus_config_write(&b,0x18,4,0xc03f));
    assert(e1000_bus_config_read(&b,0x18,4,&v) && v==0xc001);
    assert(e1000_bus_config_write(&b,0x18,4,0xc001));
    assert(e1000_bus_config_write(&b,4,2,2));
    assert(e1000_bus_mmio_read(&b,0xd2000010,4,&v)==E1000_BUS_OK && v==0x118);
    assert(e1000_bus_io_read(&b,0xc004,4,&v)==E1000_BUS_NO_DECODE);
    assert(e1000_bus_config_write(&b,4,2,7) && e1000_bus_master(&b));
    assert(e1000_bus_mmio_write(&b,0xd2005400,4,0x12345678)==E1000_BUS_OK);
    assert(e1000_bus_io_write(&b,0xc000,4,0x5400)==E1000_BUS_OK);
    assert(e1000_bus_io_read(&b,0xc004,4,&v)==E1000_BUS_OK && v==0x12345678);
    assert(e1000_bus_io_write(&b,0xc000,4,0x5404)==E1000_BUS_OK);
    assert(e1000_bus_io_write(&b,0xc004,4,0x8000abcd)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd2005404,4,&v)==E1000_BUS_OK && v==0x8000abcd);
    v=99;assert(e1000_bus_mmio_read(&b,0xd2005200,4,&v)==E1000_BUS_UNSUPPORTED && v==99);
    assert(e1000_bus_io_write(&b,0xc000,4,0xfff00010)==E1000_BUS_OK);
    assert(e1000_bus_io_read(&b,0xc000,4,&v)==E1000_BUS_OK && v==0x10);
    assert(e1000_bus_io_read(&b,0xc004,4,&v)==E1000_BUS_OK && v==0x118);
    assert(e1000_bus_io_write(&b,0xc004,4,0x150)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd2000010,4,&v)==E1000_BUS_OK && (v&192)==192);
    assert(e1000_bus_mmio_write(&b,0xd20000d0,4,1)==E1000_BUS_OK);
    assert(e1000_bus_io_write(&b,0xc000,4,0xc8)==E1000_BUS_OK);
    assert(e1000_bus_io_write(&b,0xc004,4,1)==E1000_BUS_OK && level);
    assert(e1000_bus_config_read(&b,6,2,&v) && v==0x230 && level); /* EM has no status bit 3. */
    assert(e1000_bus_record_pci_errors(&b,0x2000) && level);
    assert(e1000_bus_config_write(&b,6,2,0x2000) && level); /* PCI ack is not ICR ack. */
    assert(e1000_bus_mmio_read(&b,0xd20000c0,4,&v)==E1000_BUS_OK && v==1 && !level);
    assert(e1000_bus_config_write(&b,4,1,1) && !e1000_bus_master(&b));
    assert(e1000_bus_mmio_read(&b,0xd2000010,4,&v)==E1000_BUS_NO_DECODE);
    assert(e1000_bus_io_write(&b,0xc000,4,0xc0)==E1000_BUS_OK);
    assert(e1000_interrupt_event(&intr,1) && level);
    v=99;assert(e1000_bus_io_read(&b,0xc004,2,&v)==E1000_BUS_UNSUPPORTED && v==99 && level);
    assert(e1000_bus_io_read(&b,0xc004,4,&v)==E1000_BUS_OK && v==1 && !level);
    for(unsigned offset=8;offset<64;offset+=4) {
        v=99;assert(e1000_bus_io_read(&b,0xc000+offset,4,&v)==E1000_BUS_UNSUPPORTED && v==99);
        assert(e1000_bus_io_write(&b,0xc000+offset,4,0xffffffff)==E1000_BUS_UNSUPPORTED);
    }
    assert(e1000_bus_io_read(&b,0xc040,4,&v)==E1000_BUS_NO_DECODE);
    assert(e1000_bus_io_read(&b,0xc03e,4,&v)==E1000_BUS_NO_DECODE);
    assert(e1000_bus_io_read(&b,0xc000,4,&v)==E1000_BUS_OK && v==0xc0);
    assert(e1000_bus_config_write(&b,4,2,0x400));
    assert(e1000_bus_config_read(&b,4,4,&v) && v==0x02300400);
    assert(e1000_bus_config_write(&b,4,2,2));
    assert(e1000_bus_mmio_read(&b,0xd201fffc,8,&v)==E1000_BUS_NO_DECODE);
    assert(e1000_bus_mmio_read(&b,0xd2000000,4,&v)==E1000_BUS_OK && v==0);
    assert(e1000_bus_config_write(&b,0x12,2,0xd300));
    assert(e1000_bus_mmio_read(&b,0xd2000010,4,&v)==E1000_BUS_NO_DECODE);
    assert(e1000_bus_mmio_read(&b,0xd3000010,4,&v)==E1000_BUS_OK && (v&192)==192);
    assert(e1000_bus_config_write(&b,4,2,1));
    assert(e1000_bus_config_write(&b,0x18,2,0xd001));
    assert(e1000_bus_io_read(&b,0xc000,4,&v)==E1000_BUS_NO_DECODE);
    assert(e1000_bus_io_read(&b,0xd000,4,&v)==E1000_BUS_OK && v==0xc0);
    assert(e1000_bus_config_write(&b,0x18,4,1));
    assert(e1000_bus_io_read(&b,0,4,&v)==E1000_BUS_NO_DECODE);
    assert(e1000_eecd_init(&e,words,64,true));
    assert(e1000_interrupt_init(&intr,0,irq,&level));
    struct e1000_bus before=b;
    assert(!e1000_bus_init(&b,&e,&intr,&ids,0xd2000000,0xc008));
    assert(b.io_base==before.io_base && b.io_address==before.io_address);
    for(unsigned disabled=0;disabled<2;disabled++)for(unsigned size=0;size<4;size++) {
        words[15]=(uint16_t)(0x80|(size<<9));words[0x24]=(uint16_t)(disabled<<11);
        assert(e1000_eecd_init(&e,words,64,true));
        assert(e1000_interrupt_init(&intr,0,irq,&level));
        assert(e1000_bus_init(&b,&e,&intr,&ids,0xd2000000,0xc000));
        assert(e1000_bus_config_read(&b,6,2,&v) && v==0x230);
        uint32_t bytes=0x10000u<<size,mask=~(bytes-1);
        assert(e1000_bus_config_write(&b,0x14,4,0xffffffff));
        assert(e1000_bus_config_read(&b,0x14,4,&v) && v==(disabled?0:mask));
        assert(e1000_bus_config_write(&b,0x30,4,0xffffffff));
        assert(e1000_bus_config_read(&b,0x30,4,&v) && v==(disabled?0:(mask|1)));
        assert(e1000_bus_config_write(&b,0x14,4,0xd4000000));
        assert(e1000_bus_config_write(&b,0x30,4,0xd5000000));
        v=99;assert(e1000_bus_mmio_read(&b,0xd4000000,4,&v)==E1000_BUS_NO_DECODE && v==99);
        assert(e1000_bus_config_write(&b,4,2,2));
        assert(e1000_bus_mmio_read(&b,0xd4000000,4,&v)==(disabled?E1000_BUS_NO_DECODE:E1000_BUS_UNSUPPORTED));
        assert(e1000_bus_mmio_read(&b,0xd5000000,4,&v)==E1000_BUS_NO_DECODE);
        assert(e1000_bus_config_write(&b,0x30,1,1));
        assert(e1000_bus_config_write(&b,0x32,2,0xd600));
        assert(e1000_bus_config_read(&b,0x30,4,&v) && v==(disabled?0:0xd6000001));
        assert(e1000_bus_mmio_read(&b,0xd5000000,4,&v)==E1000_BUS_NO_DECODE);
        assert(e1000_bus_config_write(&b,0x32,2,0xd500));
        assert(e1000_bus_mmio_read(&b,0xd5000000+bytes-4,4,&v)==(disabled?E1000_BUS_NO_DECODE:E1000_BUS_UNSUPPORTED));
        assert(e1000_bus_mmio_write(&b,0xd5000000,4,0)==(disabled?E1000_BUS_NO_DECODE:E1000_BUS_UNSUPPORTED));
        assert(e1000_bus_mmio_read(&b,0xd5000000+bytes,4,&v)==E1000_BUS_NO_DECODE);
        v=99;assert(e1000_bus_mmio_read(&b,0xd5000000+bytes-2,4,&v)==E1000_BUS_NO_DECODE && v==99);
        assert(!e1000_bus_config_write(&b,0x31,2,0));
        assert(!e1000_bus_config_write(&b,0x30,1,256));
        assert(e1000_bus_config_write(&b,0x14,4,0));
        assert(e1000_bus_config_write(&b,0x30,4,1));
        assert(e1000_bus_mmio_read(&b,0,4,&v)==E1000_BUS_NO_DECODE);
    }
    for(unsigned pm=0;pm<2;pm++)for(unsigned msi=0;msi<2;msi++) {
        words[10]=(uint16_t)(0x6004|(pm<<3));words[15]=(uint16_t)(msi?0:0x80);
        assert(e1000_eecd_init(&e,words,64,true));
        assert(e1000_interrupt_init(&intr,0,irq,&level));
        assert(e1000_bus_init(&b,&e,&intr,&ids,0xd2000000,0xc000));
        assert(e1000_bus_config_read(&b,0xdc,2,&v) && v==0xe401);
        assert(e1000_bus_config_read(&b,0xe4,2,&v) && v==(msi?0xf007:7));
        v=99;
        if(pm)assert(!e1000_bus_config_read(&b,0xdc,4,&v) && v==99);
        else assert(e1000_bus_config_read(&b,0xdc,4,&v) && v==0x002ae401);
        if(!msi)assert(!e1000_bus_config_read(&b,0xf0,4,&v));
        else {
            assert(e1000_bus_config_read(&b,0xf0,4,&v) && v==0x00800005);
            assert(e1000_bus_config_write(&b,0xf4,4,0xfee00003));
            assert(e1000_bus_config_read(&b,0xf4,4,&v) && v==0xfee00000);
            assert(e1000_bus_config_write(&b,0xf8,4,0x12345678));
            assert(e1000_bus_config_write(&b,0xfc,4,0x12345678));
            assert(e1000_bus_config_read(&b,0xfc,4,&v) && v==0x5678);
            assert(!e1000_bus_config_write(&b,0xf0,4,1));
        }
    }
    /* PM-disabled is a decoded EEPROM configuration, not a universal zero stub. */
    for(unsigned dependency=0;dependency<5;dependency++) {
        words[10]=(uint16_t)(0x6000|(dependency==1?8:0));
        words[15]=(uint16_t)(0x80|(dependency==2?0x8000:0));
        words[0x24]=(uint16_t)(dependency==3?0x0400:0);
        words[0x23]=(uint16_t)(dependency==4?1:0);
        assert(e1000_eecd_init(&e,words,64,true));
        assert(e1000_interrupt_init(&intr,0,irq,&level));
        assert(e1000_bus_init(&b,&e,&intr,&ids,0xd2000000,0xc000));
        for(unsigned width=1;width<=4;width*=2)for(unsigned offset=0;offset<4;offset+=width) {
            v=99;
            if(dependency) {
                assert(!e1000_bus_config_read(&b,0xe0+offset,width,&v) && v==99);
                assert(!e1000_bus_config_write(&b,0xe0+offset,width,0));
            } else {
                assert(e1000_bus_config_read(&b,0xe0+offset,width,&v) && v==0);
                assert(e1000_bus_config_write(&b,0xe0+offset,width,width==4?UINT32_MAX:(1u<<(8*width))-1));
                assert(e1000_bus_config_read(&b,0xe0,4,&v) && v==0);
            }
        }
        if(!dependency)for(unsigned power=0;power<4;power++) {
            assert(e1000_bus_config_write(&b,0xe0,2,0x9f00|power));
            assert(e1000_bus_config_read(&b,0xe0,4,&v) && v==0);
        }
        assert(!e1000_bus_config_write(&b,0xe1,2,0));
        assert(!e1000_bus_config_write(&b,0xe0,1,256));
        assert(b.command==0 && b.pci_errors==0 && !level);
    }
    words[10]=0x6000;words[15]=0x80;words[0x23]=0;words[0x24]=0;
    assert(e1000_eecd_init(&e,words,64,true));
    assert(e1000_interrupt_init(&intr,0,irq,&level));
    assert(e1000_bus_init(&b,&e,&intr,&ids,0xd2000000,0xc000));
    assert(e1000_bus_config_write(&b,4,2,3));
    v=99;assert(e1000_bus_mmio_read(&b,0xd2000000,4,&v)==E1000_BUS_OK && v==0);
    assert(e1000_bus_mmio_write(&b,0xd2000000,4,0x40)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd2000000,4,&v)==E1000_BUS_OK && v==0x40);
    assert(e1000_bus_mmio_write(&b,0xd2000000,4,0x04000000)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd2000000,4,&v)==E1000_BUS_OK && v==0);
    assert(e1000_bus_mmio_read(&b,0xd2005820,4,&v)==E1000_BUS_OK && v==0);
    assert(e1000_bus_mmio_write(&b,0xd2005820,4,0x2000)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd2005820,4,&v)==E1000_BUS_OK && v==0x2000);
    assert(e1000_bus_mmio_write(&b,0xd2005820,4,0x80000000)==E1000_BUS_UNSUPPORTED);
    assert(e1000_bus_mmio_read(&b,0xd2001000,4,&v)==E1000_BUS_OK && v==0);
    assert(e1000_bus_mmio_write(&b,0xd2001000,4,0x30)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd2001000,4,&v)==E1000_BUS_OK && v==0x30);
    assert(e1000_bus_mmio_write(&b,0xd2001000,4,0x31)==E1000_BUS_UNSUPPORTED);
    assert(e1000_bus_mmio_read(&b,0xd2005800,4,&v)==E1000_BUS_OK && v==0);
    assert(e1000_bus_mmio_write(&b,0xd2005800,4,0)==E1000_BUS_OK);
    assert(e1000_bus_mmio_write(&b,0xd2005808,4,0x80)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd2005808,4,&v)==E1000_BUS_OK && v==0x80);
    assert(e1000_bus_mmio_write(&b,0xd2005800,4,0x40000000)==E1000_BUS_UNSUPPORTED);
    assert(e1000_bus_mmio_read(&b,0xd2000e00,4,&v)==E1000_BUS_OK && v==0);
    assert(e1000_bus_mmio_write(&b,0xd2000e00,4,0x80000000)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd2000e00,4,&v)==E1000_BUS_OK && v==0x80000000);
    assert(e1000_bus_mmio_read(&b,0xd2000038,4,&v)==E1000_BUS_OK && v==0);
    assert(e1000_bus_mmio_write(&b,0xd2000038,4,0x8100)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd2000038,4,&v)==E1000_BUS_OK && v==0x8100);
    assert(e1000_bus_mmio_write(&b,0xd2000038,4,0x10000)==E1000_BUS_UNSUPPORTED);
    assert(e1000_bus_mmio_read(&b,0xd2000030,4,&v)==E1000_BUS_OK && v==0);
    assert(e1000_bus_mmio_write(&b,0xd2000030,4,0x8808)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd2000030,4,&v)==E1000_BUS_OK && v==0x8808);
    assert(e1000_bus_mmio_write(&b,0xd2000030,4,0x10000)==E1000_BUS_UNSUPPORTED);
    assert(e1000_bus_mmio_read(&b,0xd200002c,4,&v)==E1000_BUS_OK && v==0);
    assert(e1000_bus_mmio_write(&b,0xd200002c,4,0x100)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd200002c,4,&v)==E1000_BUS_OK && v==0x100);
    assert(e1000_bus_mmio_write(&b,0xd200002c,4,0x10000)==E1000_BUS_UNSUPPORTED);
    assert(e1000_bus_mmio_read(&b,0xd2000028,4,&v)==E1000_BUS_OK && v==0);
    assert(e1000_bus_mmio_write(&b,0xd2000028,4,0xc28001)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd2000028,4,&v)==E1000_BUS_OK && v==0xc28001);
    assert(e1000_bus_mmio_read(&b,0xd2000170,4,&v)==E1000_BUS_OK && v==0);
    assert(e1000_bus_mmio_write(&b,0xd2000170,4,0xffff)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd2000170,4,&v)==E1000_BUS_OK && v==0xffff);
    assert(e1000_bus_mmio_write(&b,0xd2000170,4,0x10000)==E1000_BUS_UNSUPPORTED);
    assert(e1000_bus_mmio_read(&b,0xd2002160,4,&v)==E1000_BUS_OK && v==0);
    assert(e1000_bus_mmio_write(&b,0xd2002160,4,0x1234)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd2002160,4,&v)==E1000_BUS_OK && v==0x1234);
    assert(e1000_bus_mmio_read(&b,0xd2002168,4,&v)==E1000_BUS_OK && v==0);
    assert(e1000_bus_mmio_write(&b,0xd2002168,4,0x5678)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd2002168,4,&v)==E1000_BUS_OK && v==0x5678);
    assert(e1000_bus_mmio_read(&b,0xd2003828,4,&v)==E1000_BUS_OK && v==0);
    assert(e1000_bus_mmio_write(&b,0xd2003828,4,0x01020304)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd2003828,4,&v)==E1000_BUS_OK && v==0x01020304);
    assert(e1000_bus_mmio_read(&b,0xd2004000,4,&v)==E1000_BUS_OK && v==0);
    assert(e1000_bus_mmio_write(&b,0xd2004000,4,0)==E1000_BUS_OK);
    b.crc_error_count=1;b.alignment_error_count=2;b.symbol_error_count=3;b.receive_error_count=4;
    assert(e1000_bus_mmio_read(&b,0xd2004000,4,&v)==E1000_BUS_OK && v==1);
    assert(e1000_bus_mmio_read(&b,0xd2004004,4,&v)==E1000_BUS_OK && v==2);
    assert(e1000_bus_mmio_read(&b,0xd2004008,4,&v)==E1000_BUS_OK && v==3);
    assert(e1000_bus_mmio_read(&b,0xd200400c,4,&v)==E1000_BUS_OK && v==4);
    assert(e1000_bus_mmio_write(&b,0xd2004000,4,1)==E1000_BUS_UNSUPPORTED);
    assert(e1000_bus_mmio_write(&b,0xd2004010,4,0)==E1000_BUS_OK);
    b.missed_packet_count=7;
    assert(e1000_bus_mmio_read(&b,0xd2004010,4,&v)==E1000_BUS_OK && v==7 && b.missed_packet_count==0);
    assert(e1000_bus_mmio_write(&b,0xd2004010,4,1)==E1000_BUS_UNSUPPORTED);
    b.single_collision_count=2;b.excessive_collision_count=3;b.multiple_collision_count=4;
    assert(e1000_bus_mmio_read(&b,0xd2004014,4,&v)==E1000_BUS_OK && v==2);
    assert(e1000_bus_mmio_read(&b,0xd2004018,4,&v)==E1000_BUS_OK && v==3);
    assert(e1000_bus_mmio_read(&b,0xd200401c,4,&v)==E1000_BUS_OK && v==4);
    b.late_collision_count=5;b.collision_count=6;
    assert(e1000_bus_mmio_read(&b,0xd2004020,4,&v)==E1000_BUS_OK && v==5);
    assert(e1000_bus_mmio_read(&b,0xd2004028,4,&v)==E1000_BUS_OK && v==6);
    b.statistics[0]=9;
    assert(e1000_bus_mmio_read(&b,0xd2004048,4,&v)==E1000_BUS_OK && v==9 && b.statistics[0]==0);
    assert(e1000_bus_mmio_write(&b,0xd2004048,4,0)==E1000_BUS_OK);
    assert(e1000_bus_mmio_write(&b,0xd2004048,4,1)==E1000_BUS_UNSUPPORTED);
    assert(e1000_bus_mmio_read(&b,0xd2000458,4,&v)==E1000_BUS_OK && v==0);
    assert(e1000_bus_mmio_write(&b,0xd2000458,4,0x123)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd2000458,4,&v)==E1000_BUS_OK && v==0x123);
    assert(e1000_bus_mmio_read(&b,0xd2000410,4,&v)==E1000_BUS_OK && v==0);
    assert(e1000_bus_mmio_write(&b,0xd2000410,4,0x602008)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd2000410,4,&v)==E1000_BUS_OK && v==0x602008);
    assert(e1000_bus_mmio_write(&b,0xd2000410,4,0x40000000)==E1000_BUS_UNSUPPORTED);
    assert(e1000_bus_mmio_read(&b,0xd2003820,4,&v)==E1000_BUS_OK && v==0);
    assert(e1000_bus_mmio_write(&b,0xd2003820,4,8)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd2003820,4,&v)==E1000_BUS_OK && v==8);
    assert(e1000_bus_mmio_read(&b,0xd200382c,4,&v)==E1000_BUS_OK && v==0);
    assert(e1000_bus_mmio_write(&b,0xd200382c,4,0x20)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd200382c,4,&v)==E1000_BUS_OK && v==0x20);
    assert(e1000_bus_mmio_read(&b,0xd2002820,4,&v)==E1000_BUS_OK && v==0);
    assert(e1000_bus_mmio_write(&b,0xd2002820,4,0)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd200282c,4,&v)==E1000_BUS_OK && v==0);
    assert(e1000_bus_mmio_write(&b,0xd200282c,4,8)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd2005000,4,&v)==E1000_BUS_OK && v==0);
    assert(e1000_bus_mmio_write(&b,0xd2005000,4,0x1200)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd2005000,4,&v)==E1000_BUS_OK && v==0x1200);
    assert(e1000_bus_mmio_write(&b,0xd2005000,4,0x4000)==E1000_BUS_UNSUPPORTED);
    v=99;assert(e1000_bus_mmio_read(&b,0xd2000400,4,&v)==E1000_BUS_OK && v==0);
    assert(e1000_bus_mmio_write(&b,0xd2000400,4,8)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd2000400,4,&v)==E1000_BUS_OK && v==8);
    assert(e1000_bus_mmio_write(&b,0xd2000400,4,1)==E1000_BUS_OK);
    assert(e1000_bus_mmio_read(&b,0xd2000400,4,&v)==E1000_BUS_OK && v==0);
    assert(e1000_bus_mmio_write(&b,0xd2000400,4,0x80000000)==E1000_BUS_UNSUPPORTED);
    v=99;assert(e1000_bus_mmio_read(&b,0xd2000008,4,&v)==E1000_BUS_OK && v==0);
    struct e1000_status_inputs signals={.pci66=true,.speed_code=2,.asd_code=2};
    assert(e1000_bus_status_inputs(&b,&signals));
    assert(e1000_bus_mmio_read(&b,0xd2000008,4,&v)==E1000_BUS_OK && v==0xa80);
    assert(intr.causes==0); /* Initial supplied baseline is not an observed transition. */
    signals.link_up=true;signals.full_duplex=true;
    assert(e1000_bus_status_inputs(&b,&signals) && intr.causes==4 && !level);
    assert(e1000_bus_mmio_write(&b,0xd20000d0,4,4)==E1000_BUS_OK && level);
    assert(e1000_bus_io_write(&b,0xc000,4,8)==E1000_BUS_OK);
    assert(e1000_bus_io_read(&b,0xc004,4,&v)==E1000_BUS_OK && v==0xa83);
    assert(e1000_bus_mmio_read(&b,0xd20000c0,4,&v)==E1000_BUS_OK && v==4 && !level);
    assert(e1000_bus_status_inputs(&b,&signals) && !level && intr.causes==0);
    signals.tx_paused=true;
    assert(e1000_bus_status_inputs(&b,&signals) && intr.causes==0);
    assert(e1000_bus_io_read(&b,0xc004,4,&v)==E1000_BUS_OK && v==0xa93);
    signals.speed_code=4;
    assert(!e1000_bus_status_inputs(&b,&signals));
    signals.speed_code=2;signals.asd_code=4;
    assert(!e1000_bus_status_inputs(&b,&signals));
    signals.asd_code=2;
    signals.speed_code=2;signals.full_duplex=false;
    assert(!e1000_bus_status_inputs(&b,&signals));
    signals.full_duplex=true;signals.pci66=false;
    assert(!e1000_bus_status_inputs(&b,&signals)); /* Strap fixed for this lifecycle. */
    assert(e1000_bus_io_read(&b,0xc004,4,&v)==E1000_BUS_OK && v==0xa93);
    signals.pci66=true;signals.link_up=false;signals.tx_paused=false;
    assert(e1000_bus_status_inputs(&b,&signals) && level && intr.causes==4);
    assert(e1000_bus_io_write(&b,0xc004,4,UINT32_MAX)==E1000_BUS_OK);
    assert(e1000_bus_io_read(&b,0xc004,4,&v)==E1000_BUS_OK && v==0xa81 && level);
    v=99;assert(e1000_bus_mmio_read(&b,0xd2000008,2,&v)==E1000_BUS_UNSUPPORTED && v==99);
    assert(e1000_bus_mmio_read(&b,0xd20000c0,4,&v)==E1000_BUS_OK && !level);
    assert(e1000_bus_init(&b,&e,&intr,&ids,0xd2000000,0xc000)==false); /* Active mask forbids fresh init. */
    assert(e1000_interrupt_init(&intr,0,irq,&level));
    assert(e1000_bus_init(&b,&e,&intr,&ids,0xd2000000,0xc000));
    assert(e1000_bus_config_write(&b,4,2,2));
    v=99;assert(e1000_bus_mmio_read(&b,0xd2000008,4,&v)==E1000_BUS_OK && v==0);
    signals=(struct e1000_status_inputs){0};
    for(unsigned speed=0;speed<4;speed++)for(unsigned asd=0;asd<4;asd++) {
        signals.speed_code=speed;signals.asd_code=asd;
        assert(e1000_bus_status_inputs(&b,&signals));
        assert(e1000_bus_mmio_read(&b,0xd2000008,4,&v)==E1000_BUS_OK && v==((speed<<6)|(asd<<8)));
    }
    assert(!e1000_bus_status_inputs(&b,NULL));
    words[0x24]=0x0100;
    assert(e1000_eecd_init(&e,words,64,true));
    assert(e1000_bus_init(&b,&e,&intr,&ids,0xd2000000,0xc000));
    assert(!e1000_bus_status_inputs(&b,&signals)); /* External link mode has no modeled contract. */
    words[0x24]=0;
    assert(e1000_eecd_init(&e,words,64,true));
    assert(e1000_bus_init(&b,&e,&intr,&ids,0xd2000000,0xc000));
    assert(e1000_bus_config_write(&b,4,2,3));
    assert(e1000_bus_mmio_write(&b,0xd2000020,4,0x08250000)==E1000_BUS_UNSUPPORTED);
    assert(!e1000_bus_service(&b));
    uint16_t cell=0;
    struct e1000_mdic mdi;assert(e1000_mdic_init(&mdi,&intr,mdi_cell,&cell));
    assert(e1000_bus_bind_mdic(&b,&mdi));
    assert(!e1000_bus_bind_mdic(&b,&mdi));
    assert(e1000_bus_mmio_write(&b,0xd2000020,4,0x24251234)==E1000_BUS_OK);
    assert(e1000_bus_io_write(&b,0xc000,4,0x20)==E1000_BUS_OK);
    assert(e1000_bus_io_read(&b,0xc004,4,&v)==E1000_BUS_OK && v==0x24251234 && cell==0);
    assert(e1000_bus_service(&b) && cell==0x1234 && intr.causes==0x200);
    assert(e1000_bus_io_read(&b,0xc004,4,&v)==E1000_BUS_OK && v==0x34251234);
    assert(e1000_bus_io_write(&b,0xc004,4,0x08250000)==E1000_BUS_OK);
    assert(e1000_bus_service(&b));
    assert(e1000_bus_mmio_read(&b,0xd2000020,4,&v)==E1000_BUS_OK && v==0x18251234);
    assert(e1000_bus_io_write(&b,0xc004,4,0x08260000)==E1000_BUS_OK);
    assert(!e1000_bus_service(&b));
    v=99;assert(e1000_bus_io_read(&b,0xc004,4,&v)==E1000_BUS_UNSUPPORTED && v==99);
    struct e1000_tx_ring tx={0}; bool tx_enabled=false,tx_programming=true;
    assert(e1000_bus_bind_tx_ring(&b,&tx,&tx_enabled,&tx_programming));
    assert(e1000_bus_mmio_write(&b,0xd2003800,4,0x1000)==E1000_BUS_OK);
    assert(e1000_bus_mmio_write(&b,0xd2003804,4,0)==E1000_BUS_OK);
    assert(e1000_bus_mmio_write(&b,0xd2003808,4,0x100)==E1000_BUS_OK);
    tx_enabled=true;tx_programming=false;
    assert(e1000_bus_config_write(&b,4,2,7));
    assert(e1000_bus_tx_ready(&b));
    assert(e1000_bus_mmio_write(&b,0xd2003818,4,4)==E1000_BUS_OK && tx.tail==4);
    uint8_t txram[0x4000]={0},received[4]={0};struct guest_memory txmem={txram,sizeof txram};
    uint64_t packet_address=0x2000;uint16_t packet_length=4;
    memcpy(txram+0x1000,&packet_address,8);memcpy(txram+0x1008,&packet_length,2);
    txram[0x100b]=1;memcpy(txram+0x2000,"TXOK",4);tx.head=0;tx.tail=1;
    assert(e1000_bus_transmit(&b,&txmem,tx_sink,received));
    assert(tx.head==1 && (txram[0x100c]&1) && !memcmp(received,"TXOK",4));
    puts("E1000 BAR sizing, MMIO/indexed I/O shared state and PCI decode gates passed");
}
