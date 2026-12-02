#include "e1000_bus.h"
#include "e1000_rx_completion.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned rises;
static void line(void *ctx,bool high){(void)ctx;if(high)rises++;}
static struct e1000_bus bus;
static bool write_reg(unsigned a,uint32_t v) {
    return e1000_bus_mmio_write(&bus,0xd2000000u+a,4,v)==E1000_BUS_OK;
}
static uint32_t read_reg(unsigned a) {
    uint32_t v=0xdeadbeef;assert(e1000_bus_mmio_read(&bus,0xd2000000u+a,4,&v)==E1000_BUS_OK);return v;
}
int main(void) {
    uint16_t words[64]={0};words[10]=0x6000;words[15]=0x80;
    struct e1000_eecd ee;assert(e1000_eecd_init(&ee,words,64,true));
    struct e1000_interrupt irq;assert(e1000_interrupt_init(&irq,0,line,NULL));
    const struct e1000_ids ids={0x8086,0x100e,0,0};
    assert(e1000_bus_init(&bus,&ee,&irq,&ids,0xd2000000,0xc000));
    assert(e1000_bus_config_write(&bus,4,2,7));
    assert(!write_reg(0x2800,128)); /* Unbound registers still stop. */
    struct e1000_rx_ring ring={0,0,256,0,0};bool enabled=false,programming=true;
    assert(!e1000_bus_bind_rx_ring(&bus,NULL,&enabled,&programming));
    assert(!e1000_bus_bind_rx_ring(&bus,&ring,NULL,&programming));
    programming=false;assert(!e1000_bus_bind_rx_ring(&bus,&ring,&enabled,&programming));programming=true;
    assert(e1000_bus_bind_rx_ring(&bus,&ring,&enabled,&programming));
    assert(!e1000_bus_bind_rx_ring(&bus,&ring,&enabled,&programming));
    uint32_t untouched=0xa5;
    assert(e1000_bus_mmio_read(&bus,0xd2002800,4,&untouched)==E1000_BUS_UNSUPPORTED && untouched==0xa5);
    assert(read_reg(0x2808)==0 && read_reg(0x2810)==0 && read_reg(0x2818)==0);
    assert(write_reg(0x2800,0x18f));assert(read_reg(0x2800)==0x180);
    assert(e1000_bus_mmio_read(&bus,0xd2002804,4,&untouched)==E1000_BUS_UNSUPPORTED && untouched==0xa5);
    assert(write_reg(0x2804,1));assert(read_reg(0x2804)==1 && ring.base==0x100000180ULL);
    assert(write_reg(0x2804,0));assert(write_reg(0x2808,255));assert(read_reg(0x2808)==128);
    assert(!write_reg(0x2808,0x100080) && read_reg(0x2808)==128);
    assert(!write_reg(0x2810,0x10000));assert(!write_reg(0x2818,0x10000));
    assert(read_reg(0x2810)==0 && read_reg(0x2818)==0);
    assert(write_reg(0x100,0x8002)); /* RCTL.EN+BAM controls receive readiness. */
    assert(read_reg(0x100)==0x8002);
    /* Indirect I/O updates the very same ring seen through MMIO. */
    assert(e1000_bus_io_write(&bus,0xc000,4,0x2818)==E1000_BUS_OK);
    assert(e1000_bus_io_write(&bus,0xc004,4,2)==E1000_BUS_OK);
    assert(read_reg(0x2818)==2);
    assert(!e1000_bus_rx_ready(&bus));enabled=true;assert(!e1000_bus_rx_ready(&bus));
    programming=false;assert(e1000_bus_rx_ready(&bus));
    assert(!write_reg(0x2800,0x200) && !write_reg(0x2804,1));
    assert(!write_reg(0x2808,256) && !write_reg(0x2810,1));
    assert(ring.base==0x180 && ring.bytes==128 && ring.head==0);
    assert(!write_reg(0x2828,0)); /* No blanket receive-register success. */
    assert(e1000_bus_mmio_write(&bus,0xd2002818,2,1)==E1000_BUS_UNSUPPORTED);
    assert(e1000_bus_config_write(&bus,4,2,3));assert(!e1000_bus_rx_ready(&bus));
    assert(e1000_bus_config_write(&bus,4,2,7));
    uint8_t ram[4096]={0},packet[64];memset(packet,0x5a,sizeof packet);
    ram[0x181]=4;ram[0x191]=5; /* Buffers 1024 and 1280. */
    struct guest_memory mem={ram,sizeof ram};
    struct e1000_rx_metadata meta={0};struct e1000_rx_notification notify={0};
    assert(write_reg(0xd0,0x80));
    struct guest_memory too_small={ram,1024};
    assert(!e1000_bus_receive_packet(&bus,&too_small,packet,sizeof packet,&meta,&notify));
    assert(read_reg(0x2810)==0 && rises==0);
    assert(e1000_bus_receive_packet(&bus,&mem,packet,sizeof packet,&meta,&notify));
    assert(read_reg(0x2810)==1 && rises==1 && !memcmp(ram+1024,packet,sizeof packet));
    assert(read_reg(0xc0)==0x80); /* Guest-visible acknowledgement. */
    assert(write_reg(0x2818,3)); /* Live tail replenishment. */
    assert(e1000_bus_receive_packet(&bus,&mem,packet,sizeof packet,&meta,&notify));
    assert(read_reg(0x2810)==2 && rises==2 && !memcmp(ram+1280,packet,sizeof packet));
    enabled=false;assert(!e1000_bus_rx_ready(&bus));
    assert(!write_reg(0x2810,0)); /* Disable alone is not a post-reset window. */
    assert(write_reg(0x2818,0xffff)); /* Store valid field, refuse incoherent DMA. */
    enabled=true;assert(!e1000_bus_rx_ready(&bus));assert(write_reg(0x2818,3));
    ring.buffer_size=123;assert(!e1000_bus_rx_ready(&bus));ring.buffer_size=256;
    assert(write_reg(0x100,1)); /* RST clears RCTL and the readiness gate. */
    assert(read_reg(0x100)==0 && !e1000_bus_rx_ready(&bus));
    assert(write_reg(0x100,0x8002));
    assert(e1000_bus_config_write(&bus,4,2,4));
    assert(e1000_bus_mmio_read(&bus,0xd2002810,4,&untouched)==E1000_BUS_NO_DECODE);
    assert(e1000_bus_rx_ready(&bus)); /* MSE controls register access, not DMA. */
    puts("E1000 MMIO/I/O receive-ring programming, DMA and acknowledgement passed");
}
