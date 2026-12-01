#include "cml_gpu_pci.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static bool allow(void *ctx,uint64_t a,size_t n,bool write) {
    struct guest_memory *m=ctx;(void)write;
    return m&&a<=m->size&&n<=m->size-a;
}
int main(void) {
    struct cml_host_bridge hb={0}; uint32_t hv=0;
    cml_host_bridge_init(&hb);
    assert(cml_host_bridge_bdf_match(0x80000000));
    assert(cml_host_bridge_config_read(&hb,0,4,&hv)&&hv==0x9b448086);
    assert(cml_host_bridge_config_read(&hb,8,4,&hv)&&hv==0x06000002);
    assert(cml_host_bridge_config_write(&hb,4,2,4));
    assert(cml_host_bridge_config_read(&hb,4,2,&hv)&&hv==4);
    assert(cml_host_bridge_config_write(&hb,0x48,4,0xd1000001));
    assert(cml_host_bridge_config_read(&hb,0x48,4,&hv)&&hv==0xd1000001);
    assert(!cml_host_bridge_config_read(&hb,0x47,2,&hv));
    assert(cml_gpu_pci_bdf_match(0x80001000));
    assert(!cml_gpu_pci_bdf_match(0x80001800));
    assert(cml_pch_bdf_match(0x8000f800));
    assert(!cml_pch_bdf_match(0x8000f900));
    assert(cml_pch_config_read(0,4)==0xa3058086);
    assert(cml_pch_config_read(8,4)==0x06010000);
    assert(cml_pch_config_read(0xa,2)==0x0601);
    assert(cml_pch_config_write(4,2,4));
    assert(cml_pch_config_write(0x10,4,UINT32_MAX));
    assert(cml_pch_config_write(0x30,4,UINT32_MAX));
    assert(!cml_pch_config_write(8,4,0));
    assert(cml_gpu_pci_bdf_match(0x80001008));
    struct gen9_gtt_window *w=gen9_gtt_window_create(8u*1024u*1024u);assert(w);
    struct cml_gpu_pci g;assert(cml_gpu_pci_init(&g,w,UINT64_C(0x40000000)));
    assert(cml_gpu_pci_config_read(&g,0,4)==0x9b418086);
    assert(cml_gpu_pci_config_read(&g,8,4)==0x03000002);
    assert(cml_gpu_pci_config_read(&g,0xa,2)==0x0300);
    assert(cml_gpu_pci_config_read(&g,0x8,1)==2);
    assert(cml_gpu_pci_config_read(&g,0x10,4)==4);
    assert(cml_gpu_pci_preassign_bars(&g));
    assert(cml_gpu_pci_config_read(&g,0x10,4)==0xd0000004);
    assert(cml_gpu_pci_config_read(&g,0x18,4)==0xc000000c);
    assert(cml_gpu_pci_config_write(&g,4,2,2));
    uint32_t v=0;assert(cml_gpu_pci_config_write(&g,0x10,4,0xd0000004));
    assert(cml_gpu_pci_config_write(&g,0x18,4,0xc0000000));
    assert(cml_gpu_pci_config_read(&g,0x10,4)==0xd0000004);
    assert(cml_gpu_pci_host_memory_read(&g,0x50,2,&v)&&v==0x2c0);
    assert(cml_gpu_pci_host_memory_read(&g,0xb0,4,&v)&&v==0x3c000000);
    assert(cml_gpu_pci_config_read(&g,0x50,2)==0x2c0);
    assert(cml_gpu_pci_config_read(&g,0x5c,4)==0x3c000000);
    uint64_t pv=0;assert(!cml_gpu_pci_mmio(&g,true,true,0xd0078000,8,false,&pv));
    cml_gpu_pci_set_pvinfo(&g,true);
    assert(cml_gpu_pci_mmio(&g,true,true,0xd0078000,8,false,&pv));
    assert(pv==UINT64_C(0x4776544776544776));
    uint64_t pv_bad=0x55;assert(!cml_gpu_pci_mmio(&g,true,true,0xd0078020,4,false,&pv_bad)&&pv_bad==0x55);
    uint64_t fpga=0;assert(cml_gpu_pci_mmio(&g,true,true,0xd0042300,4,false,&fpga)&&fpga==0);
    fpga=0x80000000u;assert(cml_gpu_pci_mmio(&g,true,true,0xd0042300,4,true,&fpga));
    assert(cml_gpu_pci_mmio(&g,true,true,0xd0042300,4,false,&fpga)&&fpga==0);
    uint64_t dfsm=0;assert(!cml_gpu_pci_mmio(&g,true,true,0xd0051000,4,false,&dfsm));
    cml_gpu_pci_set_inferred(&g,true);
    assert(cml_gpu_pci_mmio(&g,true,true,0xd0051000,4,false,&dfsm)&&dfsm==0);
    uint64_t sfuse=0;assert(cml_gpu_pci_mmio(&g,true,true,0xd00c2014,4,false,&sfuse)&&sfuse==0);
    assert(!cml_gpu_pci_mmio(&g,true,true,0xd00c2014,4,true,&sfuse));
    uint64_t rawclk=0x10000;assert(cml_gpu_pci_mmio(&g,true,true,0xd00c6204,4,true,&rawclk));
    rawclk=0;assert(cml_gpu_pci_mmio(&g,true,true,0xd00c6204,4,false,&rawclk)&&rawclk==0x10000);
    uint64_t ctc=0;assert(cml_gpu_pci_mmio(&g,true,true,0xd000a26c,4,false,&ctc)&&ctc==0);
    uint64_t fuse=0;assert(cml_gpu_pci_mmio(&g,true,true,0xd0009120,4,false,&fuse)&&fuse==0);
    assert(cml_gpu_pci_mmio(&g,true,true,0xd0009134,4,false,&fuse)&&fuse==0);
    uint64_t hwstam=0;assert(cml_gpu_pci_mmio(&g,true,true,0xd0002098,4,false,&hwstam)&&hwstam==UINT32_MAX);
    hwstam=0x1234;assert(cml_gpu_pci_mmio(&g,true,true,0xd0002098,4,true,&hwstam));
    hwstam=0;assert(cml_gpu_pci_mmio(&g,true,true,0xd0002098,4,false,&hwstam)&&hwstam==0x1234);
    assert(cml_gpu_pci_mmio(&g,true,true,0xd0012098,4,false,&hwstam)&&hwstam==0x1234);
    uint64_t fault=1;assert(cml_gpu_pci_mmio(&g,true,true,0xd0004094,4,false,&fault)&&fault==0);
    fault=0;assert(cml_gpu_pci_mmio(&g,true,true,0xd0004094,4,true,&fault));
    uint64_t pgtbl=1;assert(cml_gpu_pci_mmio(&g,true,true,0xd0002024,4,false,&pgtbl)&&pgtbl==0);
    pgtbl=0;assert(cml_gpu_pci_mmio(&g,true,true,0xd0002024,4,true,&pgtbl));
    uint64_t ipeir=0;assert(cml_gpu_pci_mmio(&g,true,true,0xd0002064,4,false,&ipeir)&&ipeir==0);
    uint64_t eir=1;assert(cml_gpu_pci_mmio(&g,true,true,0xd00020b0,4,false,&eir)&&eir==0);
    uint64_t gtmode=0;assert(cml_gpu_pci_mmio(&g,true,true,0xd00020d0,4,false,&gtmode)&&gtmode==0);
    /* GVT's F_MODE_MASK semantics: upper 16 bits select writable low bits. */
    gtmode=0x10001;assert(cml_gpu_pci_mmio(&g,true,true,0xd00020d0,4,true,&gtmode));
    gtmode=0;assert(cml_gpu_pci_mmio(&g,true,true,0xd00020d0,4,false,&gtmode)&&gtmode==1);
    gtmode=0x02000200;assert(cml_gpu_pci_mmio(&g,true,true,0xd0007008,4,true,&gtmode));
    gtmode=0;assert(cml_gpu_pci_mmio(&g,true,true,0xd0007008,4,false,&gtmode)&&gtmode==0x200);
    gtmode=0x20000;assert(cml_gpu_pci_mmio(&g,true,true,0xd00020d0,4,true,&gtmode));
    gtmode=0;assert(cml_gpu_pci_mmio(&g,true,true,0xd00020d0,4,false,&gtmode)&&gtmode==1);
    gtmode=0x200020;assert(cml_gpu_pci_mmio(&g,true,true,0xd00020d0,4,true,&gtmode));
    gtmode=0;assert(cml_gpu_pci_mmio(&g,true,true,0xd00020d0,4,false,&gtmode)&&gtmode==0x21);
    uint64_t ready=1;assert(cml_gpu_pci_mmio(&g,true,true,0xd00787e4,4,true,&ready)&&g.display_ready==1);
    uint64_t notify=4;assert(cml_gpu_pci_mmio(&g,true,true,0xd00787f8,4,true,&notify)&&g.last_g2v_notify==4&&g.g2v_notifications==1);
    uint64_t unsupported=0;assert(!cml_gpu_pci_mmio(&g,true,true,0xd0078000,4,true,&unsupported));
    uint64_t mmio=1;assert(cml_gpu_pci_mmio(&g,true,true,0xd0101008,4,true,&mmio));
    assert(!cml_gpu_pci_mmio(&g,true,true,0xd0101008,4,false,&mmio));
    uint8_t ram[4096]={0},pixel[4]={1,2,3,4};struct guest_memory m={ram,sizeof ram};
    assert(cml_gpu_pci_bind_guest_memory(&g,&m));
    /* GGTT PTE maps the first aperture page to RAM page zero. */
    uint64_t pte=0x71;assert(gen9_gtt_window_access(w,0x800000,8,true,&pte));
    assert(cml_gpu_pci_gmadr(&g,true,0xc0000000,4,true,pixel,allow,&m));
    assert(!memcmp(ram,pixel,4));
    assert(!cml_gpu_pci_mmio(&g,true,true,0xd0101008,8,true,&mmio));
    assert(!cml_gpu_pci_config_write(&g,0x0c,4,0));
    cml_gpu_pci_destroy(&g);gen9_gtt_window_destroy(w);
    puts("CML GPU PCI identity, BARs, stolen memory, GGTT and GMADR passed");
    return 0;
}
