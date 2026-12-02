#include "e1000_phy_status.h"
#include <assert.h>
#include <stdio.h>
static void irq(void *p,bool level) {*(bool *)p=level;}
static uint16_t read_status(struct e1000_mdic *m) {
    uint32_t value;
    assert(e1000_mdic_write(m,4,0x08210000));
    assert(e1000_mdic_service(m));
    assert(e1000_mdic_read(m,4,&value) && (value&0xffff0000)==0x18210000);
    return (uint16_t)value;
}
int main(void) {
    struct e1000_phy_status p={0};uint16_t out=0xbeef;
    struct e1000_mdi_request r={.phy=1,.reg=1};
    assert(e1000_phy_status_transfer(&p,&r,&out)==E1000_MDI_UNSUPPORTED && out==0xbeef);
    assert(e1000_phy_status_init(&p));
    r=(struct e1000_mdi_request){.phy=1,.reg=0};
    assert(e1000_phy_status_transfer(&p,&r,&out)==E1000_MDI_DONE && out==0x1140);
    r.reg=2;assert(e1000_phy_status_transfer(&p,&r,&out)==E1000_MDI_DONE && out==0x0141);
    r.reg=3;assert(e1000_phy_status_transfer(&p,&r,&out)==E1000_MDI_DONE && out==0x0c20);
    r.reg=4;assert(e1000_phy_status_transfer(&p,&r,&out)==E1000_MDI_DONE && out==0x01e1);
    r.write=true;r.data=0x1200;assert(e1000_phy_status_transfer(&p,&r,&out)==E1000_MDI_DONE);
    r.write=false;assert(e1000_phy_status_transfer(&p,&r,&out)==E1000_MDI_DONE && out==0x1200);
    r.reg=9;assert(e1000_phy_status_transfer(&p,&r,&out)==E1000_MDI_DONE && out==0x0300);
    r.reg=10;assert(e1000_phy_status_transfer(&p,&r,&out)==E1000_MDI_DONE && out==0);
    r.reg=21;assert(e1000_phy_status_transfer(&p,&r,&out)==E1000_MDI_DONE && out==0);
    r.reg=16;assert(e1000_phy_status_transfer(&p,&r,&out)==E1000_MDI_DONE && out==0);
    r.reg=17;assert(e1000_phy_status_transfer(&p,&r,&out)==E1000_MDI_DONE && out==0);
    r.reg=0;
    r.write=true;r.data=0x9100;
    assert(e1000_phy_status_transfer(&p,&r,&out)==E1000_MDI_DONE && p.control==0x1100);
    bool level=false;struct e1000_interrupt i;assert(e1000_interrupt_init(&i,0,irq,&level));
    struct e1000_mdic m;assert(e1000_mdic_init(&m,&i,e1000_phy_status_transfer,&p));
    assert(read_status(&m)==0x7949);
    assert(e1000_phy_status_observe(&p,true,true,false,false));
    assert(read_status(&m)==0x7969); /* Remembered reset/down indication. */
    assert(read_status(&m)==0x796d); /* Current link up. */
    assert(e1000_phy_status_observe(&p,false,false,true,true));
    assert(e1000_phy_status_observe(&p,true,true,false,false));
    assert(e1000_mdic_write(&m,4,0x08210000));
    uint32_t value;
    for(unsigned poll=0;poll<10;poll++)assert(e1000_mdic_read(&m,4,&value) && !(value&0x10000000));
    assert(p.link_loss && p.jabber_latch && p.fault_latch); /* Polling is not a PHY read. */
    assert(e1000_mdic_service(&m));
    assert(e1000_mdic_read(&m,4,&value) && (uint16_t)value==0x797b);
    assert(read_status(&m)==0x796d);
    assert(e1000_phy_status_observe(&p,true,true,true,true));
    assert(read_status(&m)==0x797f && read_status(&m)==0x797f); /* Ongoing conditions remain visible. */
    assert(e1000_phy_status_observe(&p,true,true,false,false));
    assert(read_status(&m)==0x796d);
    assert(e1000_phy_status_observe(&p,false,false,true,true));
    for(unsigned invalid=0;invalid<4;invalid++) {
        r=(struct e1000_mdi_request){.phy=1,.reg=1};out=0xbeef;
        if(invalid==0)r.phy=0;
        if(invalid==1)r.reg=30; /* Unknown register must not be fabricated. */
        if(invalid==2)r.write=true;
        if(invalid==3)r.reg=32;
        if(invalid==0)
            assert(e1000_phy_status_transfer(&p,&r,&out)==E1000_MDI_READ_ERROR && out==0xffff);
        else
            assert(e1000_phy_status_transfer(&p,&r,&out)==E1000_MDI_UNSUPPORTED && out==0xbeef);
        assert(p.link_loss && p.jabber_latch && p.fault_latch);
    }
    assert(e1000_phy_status_reset(&p));
    assert(read_status(&m)==0x7949 && read_status(&m)==0x7949);
    assert(!level && i.causes==0);
    assert(!e1000_phy_status_init(NULL) && !e1000_phy_status_reset(NULL));
    puts("PHY status capabilities, link-loss/fault latches, service-time consumption and reset passed");
}
