#include "e1000_bus.h"
/* Published physical EM rev-02 observations: docs/e1000-profile-evidence.json.
 * The 64-byte advertised I/O aperture is distinct from the two known registers.
 * Other offsets remain unsupported; no undocumented aliases are inferred. */
#define IO_BYTES 64u
#define TCTL_DEFINED (UINT32_C(0x13ffffff))
#define MANC_DEFINED (UINT32_C(0x3fffffff))
#define WUC_DEFINED (UINT32_C(0x8000000f))
#define WUFC_DEFINED (UINT32_C(0x000f80ff))
static bool pba_value(uint32_t v) {
    switch(v) {case 8:case 12:case 16:case 20:case 22:case 24:case 30:
        case 32:case 34:case 38:case 40:case 48:return true;default:return false;}
}
static bool valid(const struct e1000_bus *b) {return b && b->eeprom && b->interrupt;}
/* Intel 317453 6.3.3: no PM transitions or power data in this configuration.
 * APM can assert PME independently of PM enable: exclude its controls too.
 * Runtime WUC/MANC changes remain unsupported, so these gates cannot go stale. */
static bool pm_disabled(const struct e1000_bus *b) {
    return !(b->identity.init1&8) && !(b->identity.init2&0x8000) &&
        !(b->identity.init3&4) && b->identity.management==0;
}
static uint32_t mask(unsigned n) {return n==4?UINT32_MAX:(1u<<(8*n))-1;}
static bool field(unsigned offset,unsigned width,unsigned base,unsigned bytes) {
    return (width==1 || width==2 || width==4) && !(offset&(width-1)) &&
        offset>=base && width<=bytes && offset-base<=bytes-width;
}
bool e1000_bus_init(struct e1000_bus *b,struct e1000_eecd *e,struct e1000_interrupt *irq,
    const struct e1000_ids *defaults,uint64_t base,uint32_t io) {
    if(!b || !e || !irq || !irq->line || irq->causes || irq->mask || irq->asserted || (io&(IO_BYTES-1)))return false;
    struct e1000_bus next={0};
    if(!pci_memory_bar_init(&next.registers,0x20000,base,false,false) ||
       e1000_identity_scan(e,defaults,&next.identity)!=E1000_IDENTITY_OK ||
       !(next.identity.init1&0x2000) || next.identity.ids.vendor!=0x8086 ||
       next.identity.ids.device!=0x100e)return false;
    if(!pci_memory_bar_init(&next.flash,0x10000ULL<<((next.identity.init2>>9)&3),0,false,false))return false;
    e1000_filter_power_on(&next.filters);
    if(!e1000_rx_control_init(&next.rx_control))return false;
    next.pcix_command=2; /* Intel 317453 4.1.1.3: ERO initially set. */
    /* Intel 317453006EN 4.1.1.4: initial bus/device/function requester ID;
     * the 82540EM has no PCI-X operating mode, so no live transaction fields. */
    next.pcix_status=UINT32_C(0x0000fff8);
    next.eeprom=e;next.interrupt=irq;next.io_base=io;*b=next;return true;
}
bool e1000_bus_config_read(struct e1000_bus *b,unsigned a,unsigned n,uint32_t *v) {
    if(!valid(b) || !v)return false;
    uint32_t value;unsigned base;
    if(field(a,n,0,4)) {base=0;value=b->identity.ids.vendor|((uint32_t)b->identity.ids.device<<16);}
    else if(field(a,n,4,4)) {base=4;value=b->command|((uint32_t)(0x230|b->pci_errors)<<16);}
    else if(field(a,n,8,4)) {base=8;value=0x02000002;}
    else if(field(a,n,12,4)) {base=12;value=b->cache_line|((uint32_t)b->latency<<8);}
    else if(field(a,n,0x10,4))return pci_memory_bar_read(&b->registers,a-0x10,n,v);
    else if(field(a,n,0x14,4)) {
        if(!(b->identity.init3&8))return pci_memory_bar_read(&b->flash,a-0x14,n,v);
        base=a;value=0;
    }
    else if(field(a,n,0x18,4)) {base=0x18;value=b->io_base|1;}
    else if(field(a,n,0x1c,16)) {base=a;value=0;} /* Unused BARs and 82540EM CIS. */
    else if(field(a,n,0x2c,4)) {base=0x2c;value=b->identity.ids.subvendor|((uint32_t)b->identity.ids.subsystem<<16);}
    else if(field(a,n,0x30,4)) {base=0x30;value=(b->identity.init3&8)?0:(b->rom_base|b->rom_enabled);}
    /* Type-0 header reserved bytes: PCI 2.3 section 6.1 requires read-zero.
     * Scope is 35h..3Bh only, not Intel's undefined device-specific space. */
    else if(field(a,n,0x34,4)) {base=0x34;value=0xdc;}
    else if(field(a,n,0x38,4)) {base=0x38;value=0;}
    else if(field(a,n,0x3c,4)) {base=0x3c;value=0x00ff0100|b->interrupt_line;}
    else if(field(a,n,0xdc,2)) {base=0xdc;value=0xe401;}
    else if(field(a,n,0xdc,4)) {
        /* PM enabled requires an explicit AUX_POWER/PME model. Do not infer it. */
        if(b->identity.init1&8)return false;
        base=0xdc;value=0xe401|((0x22u|((b->identity.init1&4u)<<1))<<16);
    }
    else if(field(a,n,0xe4,4)) {
        base=0xe4;value=7|((b->identity.init2&0x80)?0:0xf000)|((uint32_t)b->pcix_command<<16);
    }
    else if(field(a,n,0xe8,4)) {base=0xe8;value=b->pcix_status;}
    else if(field(a,n,0xf0,4)) {if(b->identity.init2&0x80)return false;base=0xf0;value=0x00800005u;}
    else if(field(a,n,0xf4,4)) {if(b->identity.init2&0x80)return false;base=0xf4;value=b->msi_address;}
    else if(field(a,n,0xf8,4)) {if(b->identity.init2&0x80)return false;base=0xf8;value=b->msi_upper_address;}
    else if(field(a,n,0xfc,4)) {if(b->identity.init2&0x80)return false;base=0xfc;value=b->msi_data;}
    else if(field(a,n,0xe0,4)) {
        if(!pm_disabled(b))return false;
        base=0xe0;value=0; /* D0, no PME, data select/scale/data/BSE zero. */
    }
    else return false;
    *v=(value>>(8*(a-base)))&mask(n);return true;
}
bool e1000_bus_config_write(struct e1000_bus *b,unsigned a,unsigned n,uint32_t v) {
    if(!valid(b) || (n!=1 && n!=2 && n!=4) || (v&~mask(n)))return false;
    if(field(a,n,4,4)) {
        unsigned shift=8*(a-4);
        uint32_t written=v<<shift, lanes=mask(n)<<shift;
        uint16_t next=(uint16_t)((b->command&~lanes)|(written&0xffffu));
        if(next&~0x407u)return false; /* MSE/BME/INTX_DISABLE are the modeled command bits. */
        if(!e1000_interrupt_set_delivery_enabled(b->interrupt,(next&0x400u)==0))return false;
        b->command=next;
        b->pci_errors&=(uint16_t)~(written>>16); /* PCI 2.3 section 6.2.3: W1C. */
        return true;
    }
    if(field(a,n,0x10,4))return pci_memory_bar_write(&b->registers,a-0x10,n,v);
    if(field(a,n,0x14,4))return (b->identity.init3&8)?true:pci_memory_bar_write(&b->flash,a-0x14,n,v);
    if(field(a,n,0x30,4)) {
        if(b->identity.init3&8)return true;
        unsigned shift=8*(a-0x30);
        uint32_t old=b->rom_base|b->rom_enabled;
        uint32_t next=(old&~(mask(n)<<shift))|(v<<shift);
        b->rom_base=next&~((uint32_t)b->flash.size-1);
        b->rom_enabled=(next&1)!=0;return true;
    }
    if(field(a,n,0x18,4)) {
        unsigned shift=8*(a-0x18);
        b->io_base=((b->io_base&~(mask(n)<<shift))|(v<<shift))&~(IO_BYTES-1);return true;
    }
    if(field(a,n,12,4)) {
        unsigned shift=8*(a-12);
        uint32_t old=b->cache_line|((uint32_t)b->latency<<8);
        uint32_t next=(old&~(mask(n)<<shift))|(v<<shift);
        uint8_t cache=(uint8_t)next;
        /* Manual specifies transaction treatment of unsupported sizes, not
         * their register readback. Reject before changing either field. */
        if(cache!=0 && cache!=4 && cache!=8 && cache!=16 && cache!=32)return false;
        b->cache_line=cache;
        b->latency=(uint8_t)(next>>8)&0xfc;
        return true; /* Header type and unsupported PCI BIST remain read-only zero. */
    }
    if(field(a,n,0x1c,16))return true; /* Documented unimplemented BARs/CIS. */
    if(field(a,n,0x3c,4)) {
        if(a==0x3c)b->interrupt_line=(uint8_t)v;
        return true; /* Pin, minimum grant and maximum latency are read-only. */
    }
    if(field(a,n,0x34,8) || field(a,n,0xdc,4))return true; /* RO metadata and reserved header bytes. */
    if(field(a,n,0xe8,4))return true; /* PCI-X status is read-only in this slice. */
    if(field(a,n,0xf0,4)) {
        /* MSI enable would require WHP message-signalled routing. The
         * capability is visible, but enabling it is an explicit stop. */
        return !(b->identity.init2&0x80) && !(v&1u);
    }
    if(field(a,n,0xf4,4)) {if(b->identity.init2&0x80)return false;b->msi_address=v&~3u;return true;}
    if(field(a,n,0xf8,4)) {if(b->identity.init2&0x80)return false;b->msi_upper_address=v;return true;}
    if(field(a,n,0xfc,4)) {if(b->identity.init2&0x80)return false;b->msi_data=(uint16_t)v;return true;}
    if(field(a,n,0xe0,4))return pm_disabled(b); /* Documented discarded writes. */
    if(field(a,n,0xe4,4)) {
        unsigned shift=8*(a-0xe4);
        uint32_t old=(uint32_t)b->pcix_command<<16;
        uint32_t next=(old&~(mask(n)<<shift))|(v<<shift);
        uint32_t command=next>>16;
        if(command&~0x7fu)return false;
        b->pcix_command=(uint16_t)command;return true;
    }
    return false;
}
bool e1000_bus_master(const struct e1000_bus *b) {return valid(b) && (b->command&4)!=0;}
bool e1000_bus_bind_rx_ring(struct e1000_bus *b,struct e1000_rx_ring *r,
                           const bool *enabled,const bool *programming) {
    if(!valid(b) || b->rx_ring || !r || !enabled || !programming ||
       *enabled || !*programming || (r->bytes&~0xfff80u))return false;
    b->rx_ring=r;b->rx_enabled=enabled;b->rx_programming=programming;
    b->rx_base_known=0;return true;
}
bool e1000_bus_rx_ready(const struct e1000_bus *b) {
    if(!e1000_bus_master(b) || !b->rx_ring || !b->rx_enabled || !b->rx_programming ||
       !e1000_rx_control_enabled(&b->rx_control) || !*b->rx_enabled ||
       *b->rx_programming || b->rx_base_known!=3)return false;
    const struct e1000_rx_ring *r=b->rx_ring;
    unsigned size=r->buffer_size;
    return !(r->base&15) && r->bytes && !(r->bytes&~0xfff80u) &&
        r->head<r->bytes/16 && r->tail<r->bytes/16 &&
        (size==256 || size==512 || size==1024 || size==2048 ||
         size==4096 || size==8192 || size==16384);
}
bool e1000_bus_receive_packet(struct e1000_bus *b,struct guest_memory *m,
                              const uint8_t *packet,size_t length,
                              const struct e1000_rx_metadata *meta,
                              const struct e1000_rx_notification *config) {
    if(!valid(b) || !m || !packet || !meta || !config || !b->rx_ring || !b->interrupt ||
       !e1000_bus_rx_ready(b))return false;
    return e1000_rx_complete(m,b->rx_ring,true,e1000_bus_master(b),packet,length,
                             meta,config,b->interrupt);
}
bool e1000_bus_bind_tx_ring(struct e1000_bus *b,struct e1000_tx_ring *r,
                           const bool *enabled,const bool *programming) {
    if(!valid(b) || b->tx_ring || !r || !enabled || !programming ||
       *enabled || !*programming)return false;
    b->tx_ring=r;b->tx_enabled=enabled;b->tx_programming=programming;
    b->tx_base_known=0;return true;
}
bool e1000_bus_tx_ready(const struct e1000_bus *b) {
    if(!e1000_bus_master(b) || !b->tx_ring || !b->tx_enabled || !b->tx_programming ||
       !*b->tx_enabled || *b->tx_programming || b->tx_base_known!=3)return false;
    const struct e1000_tx_ring *r=b->tx_ring;
    return !(r->base&15) && r->bytes && !(r->bytes&15) && r->bytes<=0xfff80u &&
        r->head<r->bytes/16 && r->tail<r->bytes/16;
}
bool e1000_bus_transmit(struct e1000_bus *b,struct guest_memory *m,
                        e1000_tx_sink sink,void *context) {
    if(!valid(b) || !m || !sink || !b->tx_ring || !b->interrupt ||
       !e1000_bus_tx_ready(b))return false;
    return e1000_tx_complete(m,b->tx_ring,true,e1000_bus_master(b),sink,context,
                             b->interrupt);
}
/* Intel 317453006EN 13.4.25-29. This slice shares the actual DMA ring;
 * undefined initial base halves are never exposed as invented zeroes. */
static bool rx_reg(unsigned a) {
    return a==0x2800 || a==0x2804 || a==0x2808 || a==0x2810 || a==0x2818;
}
static bool tx_reg(unsigned a) {
    return a==0x3800 || a==0x3804 || a==0x3808 || a==0x3810 || a==0x3818;
}
static bool tx_read(struct e1000_bus *b,unsigned a,uint32_t *v) {
    if(!b->tx_ring)return false; const struct e1000_tx_ring *r=b->tx_ring;
    switch(a) {
    case 0x3800:if(!(b->tx_base_known&1))return false;*v=(uint32_t)r->base;break;
    case 0x3804:if(!(b->tx_base_known&2))return false;*v=(uint32_t)(r->base>>32);break;
    case 0x3808:*v=r->bytes;break; case 0x3810:*v=r->head;break;
    case 0x3818:*v=r->tail;break; default:return false; }
    return true;
}
static bool tx_write(struct e1000_bus *b,unsigned a,uint32_t v) {
    if(!b->tx_ring || !b->tx_enabled || !b->tx_programming)return false;
    struct e1000_tx_ring *r=b->tx_ring;
    if(a!=0x3818 && (*b->tx_enabled || !*b->tx_programming))return false;
    switch(a) {
    case 0x3800:r->base=(r->base&UINT64_C(0xffffffff00000000))|(v&~15u);b->tx_base_known|=1;break;
    case 0x3804:r->base=(r->base&UINT64_C(0xffffffff))|((uint64_t)v<<32);b->tx_base_known|=2;break;
    case 0x3808:if(v&0xfff0000fu || !v)return false;r->bytes=v;break;
    case 0x3810:if(v&0xffff0000u)return false;r->head=(uint16_t)v;break;
    case 0x3818:if(v&0xffff0000u)return false;r->tail=(uint16_t)v;break;
    default:return false; }
    return true;
}
static bool rx_read(struct e1000_bus *b,unsigned a,uint32_t *v) {
    if(!b->rx_ring)return false;
    const struct e1000_rx_ring *r=b->rx_ring;
    switch(a) {
    case 0x2800:if(!(b->rx_base_known&1))return false;*v=(uint32_t)r->base;break;
    case 0x2804:if(!(b->rx_base_known&2))return false;*v=(uint32_t)(r->base>>32);break;
    case 0x2808:*v=r->bytes;break;
    case 0x2810:*v=r->head;break;
    case 0x2818:*v=r->tail;break;
    default:return false;
    }
    return true;
}
static bool rx_write(struct e1000_bus *b,unsigned a,uint32_t v) {
    if(!b->rx_ring || !b->rx_enabled || !b->rx_programming)return false;
    struct e1000_rx_ring *r=b->rx_ring;
    /* Live tail posting is supported; other live reconfiguration is an
     * explicit stop. Disable alone does not recreate a valid setup window. */
    if(a==0x2810 && !*b->rx_programming && v!=r->head)return false;
    if(a!=0x2810 && a!=0x2818 && (*b->rx_enabled || !*b->rx_programming))return false;
    switch(a) {
    case 0x2800:r->base=(r->base&0xffffffff00000000ULL)|(v&~15u);b->rx_base_known|=1;break;
    case 0x2804:r->base=(r->base&0xffffffffu)|((uint64_t)v<<32);b->rx_base_known|=2;break;
    case 0x2808:if(v&0xfff00000u)return false;r->bytes=v&0xfff80;break;
    case 0x2810:if(v&0xffff0000u)return false;r->head=(uint16_t)v;break;
    case 0x2818:if(v&0xffff0000u)return false;r->tail=(uint16_t)v;break;
    default:return false;
    }
    return true;
}
bool e1000_bus_bind_mdic(struct e1000_bus *b,struct e1000_mdic *m) {
    if(!valid(b) || b->mdic || (b->identity.init3&3) || !m ||
       m->interrupt!=b->interrupt || !m->transfer || m->pending || m->stopped)return false;
    b->mdic=m;return true;
}
bool e1000_bus_service(struct e1000_bus *b) {
    if(!valid(b) || !b->mdic)return false;
    return e1000_mdic_service(b->mdic);
}
bool e1000_bus_status_inputs(struct e1000_bus *b,const struct e1000_status_inputs *s) {
    if(!valid(b) || !b->interrupt->line || !s || (b->identity.init3&3) ||
       s->speed_code>3 || s->asd_code>3 || (s->tx_paused && !s->full_duplex))return false;
    uint32_t next=(s->pci66?0x800u:0)|(s->full_duplex?1u:0)|(s->link_up?2u:0)|
        (s->tx_paused?0x10u:0)|(s->speed_code<<6)|(s->asd_code<<8);
    if(b->status_known && ((next^b->mac_status)&0x800))return false;
    bool changed=b->status_known && ((next^b->mac_status)&2);
    b->mac_status=next;b->status_known=true; /* Publish before interrupt callback. */
    return !changed || e1000_interrupt_event(b->interrupt,4);
}
bool e1000_bus_record_pci_errors(struct e1000_bus *b,uint16_t observed) {
    if(!valid(b) || (observed&~0xb800u))return false;
    b->pci_errors|=observed;
    return true;
}
static enum e1000_bus_result read_reg(struct e1000_bus *b,uint32_t a,unsigned n,uint32_t *v) {
    if(n!=4 || (a&3) || !v)return E1000_BUS_UNSUPPORTED;
    if(rx_reg(a))return rx_read(b,a,v)?E1000_BUS_OK:E1000_BUS_UNSUPPORTED;
    if(tx_reg(a))return tx_read(b,a,v)?E1000_BUS_OK:E1000_BUS_UNSUPPORTED;
    if(a==0x20)return b->mdic && e1000_mdic_read(b->mdic,n,v)?E1000_BUS_OK:E1000_BUS_UNSUPPORTED;
    if(a==0x100 || a==0x2c00)return e1000_rx_control_read(&b->rx_control,a,n,v)?E1000_BUS_OK:E1000_BUS_UNSUPPORTED;
    if(a==8) {
        /* Intel 317453006EN Table 13-5: reset STATUS is readable and clears
         * to the conventional-PCI/link-down baseline. An external producer
         * may later publish negotiated fields through status_inputs(). */
        *v=b->status_known?b->mac_status:0;return E1000_BUS_OK;
    }
    if(a==0x400) {*v=b->tx_control;return E1000_BUS_OK;}
    if(a==0x0) {*v=b->device_control;return E1000_BUS_OK;}
    if(a==0x5820) {*v=b->management_control;return E1000_BUS_OK;}
    if(a==0x1000) {*v=b->packet_buffer_allocation;return E1000_BUS_OK;}
    if(a==0x5800) {*v=b->wake_control;return E1000_BUS_OK;}
    if(a==0x5808) {*v=b->wakeup_filter;return E1000_BUS_OK;}
    if(a==0x5810) {*v=b->wakeup_status;return E1000_BUS_OK;}
    if(a==0x0e00) {*v=b->led_control;return E1000_BUS_OK;}
    if(a==0x38) {*v=b->vlan_ether_type;return E1000_BUS_OK;}
    if(a==0x30) {*v=b->flow_control_type;return E1000_BUS_OK;}
    if(a==0x2c) {*v=b->flow_control_address_high;return E1000_BUS_OK;}
    if(a==0x28) {*v=b->flow_control_address_low;return E1000_BUS_OK;}
    if(a==0x170) {*v=b->flow_control_transmit_timer;return E1000_BUS_OK;}
    if(a==0x2160) {*v=b->flow_control_receive_threshold_low;return E1000_BUS_OK;}
    if(a==0x2168) {*v=b->flow_control_receive_threshold_high;return E1000_BUS_OK;}
    if(a==0x3828) {*v=b->tx_descriptor_control;return E1000_BUS_OK;}
    if(a==0x4000) {*v=b->crc_error_count;b->crc_error_count=0;return E1000_BUS_OK;}
    if(a==0x4004) {*v=b->alignment_error_count;b->alignment_error_count=0;return E1000_BUS_OK;}
    if(a==0x4008) {*v=b->symbol_error_count;b->symbol_error_count=0;return E1000_BUS_OK;}
    if(a==0x400c) {*v=b->receive_error_count;b->receive_error_count=0;return E1000_BUS_OK;}
    if(a==0x4010) {*v=b->missed_packet_count;b->missed_packet_count=0;return E1000_BUS_OK;}
    if(a==0x4014) {*v=b->single_collision_count;b->single_collision_count=0;return E1000_BUS_OK;}
    if(a==0x4018) {*v=b->excessive_collision_count;b->excessive_collision_count=0;return E1000_BUS_OK;}
    if(a==0x401c) {*v=b->multiple_collision_count;b->multiple_collision_count=0;return E1000_BUS_OK;}
    if(a==0x4020) {*v=b->late_collision_count;b->late_collision_count=0;return E1000_BUS_OK;}
    if(a==0x4028) {*v=b->collision_count;b->collision_count=0;return E1000_BUS_OK;}
    if(a==0x4030) {*v=b->defer_count;b->defer_count=0;return E1000_BUS_OK;}
    if(a==0x4034) {*v=b->tx_no_crs_count;b->tx_no_crs_count=0;return E1000_BUS_OK;}
    if(a==0x4038) {*v=b->sequence_error_count;b->sequence_error_count=0;return E1000_BUS_OK;}
    if(a==0x403c) {*v=b->carrier_extension_error_count;b->carrier_extension_error_count=0;return E1000_BUS_OK;}
    if(a==0x4040) {*v=b->receive_length_error_count;b->receive_length_error_count=0;return E1000_BUS_OK;}
    if(a>=0x4048 && a<=0x40fc && !(a&3)) {
        unsigned i=(a-0x4048)/4;*v=b->statistics[i];b->statistics[i]=0;return E1000_BUS_OK;
    }
    if(a==0x458) {*v=b->adaptive_interframe_throttle;return E1000_BUS_OK;}
    if(a==0x410) {*v=b->transmit_interpacket_gap;return E1000_BUS_OK;}
    if(a==0x3820) {*v=b->tx_interrupt_delay;return E1000_BUS_OK;}
    if(a==0x382c) {*v=b->tx_absolute_delay;return E1000_BUS_OK;}
    if(a==0x2820) {*v=b->rx_interrupt_delay;return E1000_BUS_OK;}
    if(a==0x282c) {*v=b->rx_absolute_delay;return E1000_BUS_OK;}
    if(a==0x5000) {*v=b->rx_checksum_control;return E1000_BUS_OK;}
    if(a>=0x5200 && a<0x5800)return e1000_filter_read(&b->filters,a,n,v)?E1000_BUS_OK:E1000_BUS_UNSUPPORTED;
    bool ok=a==0x10?e1000_eecd_read(b->eeprom,a,n,v):e1000_interrupt_read(b->interrupt,a,n,v);
    return ok?E1000_BUS_OK:E1000_BUS_UNSUPPORTED;
}
static enum e1000_bus_result write_reg(struct e1000_bus *b,uint32_t a,unsigned n,uint32_t v) {
    if(n!=4 || (a&3))return E1000_BUS_UNSUPPORTED;
    if(rx_reg(a))return rx_write(b,a,v)?E1000_BUS_OK:E1000_BUS_UNSUPPORTED;
    if(tx_reg(a))return tx_write(b,a,v)?E1000_BUS_OK:E1000_BUS_UNSUPPORTED;
    if(a==0x20)return b->mdic && e1000_mdic_write(b->mdic,n,v)?E1000_BUS_OK:E1000_BUS_UNSUPPORTED;
    if(a==0x100 || a==0x2c00)return e1000_rx_control_write(&b->rx_control,a,n,v)?E1000_BUS_OK:E1000_BUS_UNSUPPORTED;
    if(a==8)return b->status_known?E1000_BUS_OK:E1000_BUS_UNSUPPORTED; /* Read-only STATUS. */
    if(a==0x0) {
        /* All 32 bits have defined CTRL meanings in the pinned 8254x header;
         * RST is a self-clearing global reset and is not retained. */
        if(v&UINT32_C(0x04000000)) {
            b->device_control=0;
            b->tx_control=0;
            return E1000_BUS_OK;
        }
        b->device_control=v;
        return E1000_BUS_OK;
    }
    if(a==0x5820) {
        if(v&~MANC_DEFINED)return E1000_BUS_UNSUPPORTED;
        b->management_control=v;return E1000_BUS_OK;
    }
    if(a==0x1000) {
        if(!pba_value(v))return E1000_BUS_UNSUPPORTED;
        b->packet_buffer_allocation=v;return E1000_BUS_OK;
    }
    if(a==0x5800) {
        if(v&~WUC_DEFINED)return E1000_BUS_UNSUPPORTED;
        b->wake_control=v;return E1000_BUS_OK;
    }
    if(a==0x5808) {
        if(v&~WUFC_DEFINED)return E1000_BUS_UNSUPPORTED;
        b->wakeup_filter=v;return E1000_BUS_OK;
    }
    if(a==0x5810) {b->wakeup_status&=~v;return E1000_BUS_OK;}
    if(a==0x0e00) {b->led_control=v;return E1000_BUS_OK;}
    if(a==0x38) {if(v&0xffff0000u)return E1000_BUS_UNSUPPORTED;b->vlan_ether_type=v;return E1000_BUS_OK;}
    if(a==0x30) {if(v&0xffff0000u)return E1000_BUS_UNSUPPORTED;b->flow_control_type=v;return E1000_BUS_OK;}
    if(a==0x2c) {if(v&0xffff0000u)return E1000_BUS_UNSUPPORTED;b->flow_control_address_high=v;return E1000_BUS_OK;}
    if(a==0x28) {b->flow_control_address_low=v;return E1000_BUS_OK;}
    if(a==0x170) {if(v&0xffff0000u)return E1000_BUS_UNSUPPORTED;b->flow_control_transmit_timer=v;return E1000_BUS_OK;}
    if(a==0x2160) {b->flow_control_receive_threshold_low=v;return E1000_BUS_OK;}
    if(a==0x2168) {b->flow_control_receive_threshold_high=v;return E1000_BUS_OK;}
    if(a==0x3828) {b->tx_descriptor_control=v;return E1000_BUS_OK;}
    if(a==0x4000) {if(v)return E1000_BUS_UNSUPPORTED;b->crc_error_count=0;return E1000_BUS_OK;}
    if(a==0x4004) {if(v)return E1000_BUS_UNSUPPORTED;b->alignment_error_count=0;return E1000_BUS_OK;}
    if(a==0x4008) {if(v)return E1000_BUS_UNSUPPORTED;b->symbol_error_count=0;return E1000_BUS_OK;}
    if(a==0x400c) {if(v)return E1000_BUS_UNSUPPORTED;b->receive_error_count=0;return E1000_BUS_OK;}
    if(a==0x4010) {if(v)return E1000_BUS_UNSUPPORTED;b->missed_packet_count=0;return E1000_BUS_OK;}
    if(a==0x4014) {if(v)return E1000_BUS_UNSUPPORTED;b->single_collision_count=0;return E1000_BUS_OK;}
    if(a==0x4018) {if(v)return E1000_BUS_UNSUPPORTED;b->excessive_collision_count=0;return E1000_BUS_OK;}
    if(a==0x401c) {if(v)return E1000_BUS_UNSUPPORTED;b->multiple_collision_count=0;return E1000_BUS_OK;}
    if(a==0x4020) {if(v)return E1000_BUS_UNSUPPORTED;b->late_collision_count=0;return E1000_BUS_OK;}
    if(a==0x4028) {if(v)return E1000_BUS_UNSUPPORTED;b->collision_count=0;return E1000_BUS_OK;}
    if(a==0x4030) {if(v)return E1000_BUS_UNSUPPORTED;b->defer_count=0;return E1000_BUS_OK;}
    if(a==0x4034) {if(v)return E1000_BUS_UNSUPPORTED;b->tx_no_crs_count=0;return E1000_BUS_OK;}
    if(a==0x4038) {if(v)return E1000_BUS_UNSUPPORTED;b->sequence_error_count=0;return E1000_BUS_OK;}
    if(a==0x403c) {if(v)return E1000_BUS_UNSUPPORTED;b->carrier_extension_error_count=0;return E1000_BUS_OK;}
    if(a==0x4040) {if(v)return E1000_BUS_UNSUPPORTED;b->receive_length_error_count=0;return E1000_BUS_OK;}
    if(a>=0x4048 && a<=0x40fc && !(a&3)) {
        if(v)return E1000_BUS_UNSUPPORTED;b->statistics[(a-0x4048)/4]=0;return E1000_BUS_OK;
    }
    if(a==0x458) {b->adaptive_interframe_throttle=v;return E1000_BUS_OK;}
    if(a==0x410) {if(v&~UINT32_C(0x3fffffff))return E1000_BUS_UNSUPPORTED;b->transmit_interpacket_gap=v;return E1000_BUS_OK;}
    if(a==0x3820) {b->tx_interrupt_delay=v;return E1000_BUS_OK;}
    if(a==0x382c) {b->tx_absolute_delay=v;return E1000_BUS_OK;}
    if(a==0x2820) {b->rx_interrupt_delay=v;return E1000_BUS_OK;}
    if(a==0x282c) {b->rx_absolute_delay=v;return E1000_BUS_OK;}
    if(a==0x5000) {if(v&~UINT32_C(0x37ff))return E1000_BUS_UNSUPPORTED;b->rx_checksum_control=v;return E1000_BUS_OK;}
    if(a==0x400) {
        if(v&~TCTL_DEFINED)return E1000_BUS_UNSUPPORTED;
        if(v&1u) b->tx_control=0; /* TCTL.RST self-clears after TX reset. */
        else b->tx_control=v;
        return E1000_BUS_OK;
    }
    if(a>=0x5200 && a<0x5800)return e1000_filter_write(&b->filters,a,n,v)?E1000_BUS_OK:E1000_BUS_UNSUPPORTED;
    bool ok=a==0x10?e1000_eecd_write(b->eeprom,a,n,v):e1000_interrupt_write(b->interrupt,a,n,v);
    return ok?E1000_BUS_OK:E1000_BUS_UNSUPPORTED;
}
static bool flash_decode(const struct e1000_bus *b,uint64_t a,unsigned n) {
    if(!(b->command&2) || (b->identity.init3&8))return false;
    uint64_t offset;
    if(b->flash.base && pci_memory_bar_translate(&b->flash,true,a,n,&offset))return true;
    struct pci_memory_bar rom=b->flash;rom.base=b->rom_base;
    return b->rom_enabled && b->rom_base && pci_memory_bar_translate(&rom,true,a,n,&offset);
}
enum e1000_bus_result e1000_bus_mmio_read(struct e1000_bus *b,uint64_t a,unsigned n,uint32_t *v) {
    uint64_t offset;
    if(!valid(b))return E1000_BUS_UNSUPPORTED;
    if(flash_decode(b,a,n))return E1000_BUS_UNSUPPORTED;
    if(!pci_memory_bar_translate(&b->registers,(b->command&2)!=0,a,n,&offset))return E1000_BUS_NO_DECODE;
    return read_reg(b,(uint32_t)offset,n,v);
}
enum e1000_bus_result e1000_bus_mmio_write(struct e1000_bus *b,uint64_t a,unsigned n,uint32_t v) {
    uint64_t offset;
    if(!valid(b))return E1000_BUS_UNSUPPORTED;
    if(flash_decode(b,a,n))return E1000_BUS_UNSUPPORTED;
    if(!pci_memory_bar_translate(&b->registers,(b->command&2)!=0,a,n,&offset))return E1000_BUS_NO_DECODE;
    return write_reg(b,(uint32_t)offset,n,v);
}
static bool io_decode(struct e1000_bus *b,uint32_t a,unsigned n) {
    return (b->command&1) && b->io_base && n && a>=b->io_base &&
        (uint64_t)a-b->io_base<IO_BYTES && n<=IO_BYTES-((uint64_t)a-b->io_base);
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
