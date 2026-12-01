#include "kbl_gpu_pci.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint64_t bar=UINT64_C(0xd0000000);
static void wr64(struct guest_memory *m,uint64_t a,uint64_t v){assert(a+8<=m->size);memcpy(m->data+a,&v,8);}
static uint32_t rd(struct kbl_gpu_pci *g,unsigned o,unsigned n){return kbl_gpu_pci_config_read(g,o,n);}
static void wr(struct kbl_gpu_pci *g,unsigned o,unsigned n,uint32_t v){assert(kbl_gpu_pci_config_write(g,o,n,v));}
static bool mm(struct kbl_gpu_pci *g,uint64_t o,unsigned n,bool w,uint64_t *v){return kbl_gpu_pci_mmio(g,true,bar+o,n,w,v);}
int main(void) {
    struct gen9_gtt_window *window=gen9_gtt_window_create(8388608);assert(window);
    struct kbl_gpu_pci g={0};assert(kbl_gpu_pci_init(&g,window));
    uint8_t ram[0x10000]={0};struct guest_memory guest={ram,sizeof ram};
    assert(kbl_gpu_pci_bind_guest_memory(&g,&guest));
    assert(rd(&g,0,2)==0x8086 && rd(&g,2,2)==0x591e);
    assert((rd(&g,8,4)&255)==2 && ((rd(&g,8,4)>>24)&255)==3);
    assert(rd(&g,0x10,4)==((uint32_t)bar|4));
    assert(rd(&g,0x18,4)==0xc000000c); /* documented 256 MiB GMADR default */
    wr(&g,0x18,4,UINT32_MAX);assert(rd(&g,0x18,4)==0xf000000c);
    wr(&g,0x18,4,0xc0000000);assert(rd(&g,0x18,4)==0xc000000c);
    assert(rd(&g,0x20,4)==0);wr(&g,0x20,4,UINT32_MAX);assert(rd(&g,0x20,4)==0);
    assert(rd(&g,0x24,4)==0);wr(&g,0x24,4,UINT32_MAX);assert(rd(&g,0x24,4)==0);
    assert(rd(&g,0x30,4)==0);wr(&g,0x30,4,UINT32_MAX);assert(rd(&g,0x30,4)==0);
    assert(rd(&g,0xfc,4)==0);
    wr(&g,0xfc,4,0x01f00000);
    assert(rd(&g,0xfc,4)==0x01f00000);
    struct eve_opregion op;
    uint8_t vbt[4]={0x24,0x56,0x42,0x54};
    assert(eve_opregion_build(&op,vbt,sizeof vbt,2,1,0,1));
    assert(kbl_gpu_pci_map_opregion(&g,&op,0x2000));
    assert(rd(&g,0xfc,4)==0x2000 && !memcmp(ram+0x2000,op.bytes,EVE_OPREGION_SIZE));
    assert(kbl_gpu_pci_map_opregion(&g,&op,0xf000)==false);
    assert(rd(&g,0xfc,4)==0x2000);
    uint64_t gmadr=UINT64_C(0xc0000000),value=0;
    assert(!kbl_gpu_pci_gmadr_access(&g,true,gmadr,4,false,&value));
    wr(&g,4,2,0x7);
    uint64_t wake=0xffff0001;assert(mm(&g,0xa278,4,true,&wake));
    wake=UINT64_MAX;assert(mm(&g,0xd84,4,false,&wake)&&wake==0);
    wake=0x00010001;assert(mm(&g,0xa278,4,true,&wake));
    wake=UINT64_MAX;assert(mm(&g,0xd84,4,false,&wake)&&wake==0);
    wake=0x55;assert(!mm(&g,0xa278,2,true,&wake)&&wake==0x55);
    assert(kbl_gpu_pci_gmadr_access(&g,true,gmadr+0x1234,4,false,&value)&&value==0);
    value=UINT64_C(0x11223344);
    assert(kbl_gpu_pci_gmadr_access(&g,true,gmadr+0x1234,4,true,&value));
    value=0;assert(kbl_gpu_pci_gmadr_access(&g,true,gmadr+0x1234,4,false,&value)&&value==UINT64_C(0x11223344));
    value=UINT64_C(0xaabbccdd);
    assert(kbl_gpu_pci_gmadr_access(&g,true,gmadr+0xffe,4,true,&value));
    value=0;assert(kbl_gpu_pci_gmadr_access(&g,true,gmadr+0xffe,4,false,&value)&&value==UINT64_C(0xaabbccdd));
    value=0x55;assert(!kbl_gpu_pci_gmadr_access(&g,true,gmadr+0x10000000,4,false,&value)&&value==0x55);
    assert(!kbl_gpu_pci_gmadr_access(&g,true,gmadr+1,3,false,&value));
    wr(&g,4,2,0);assert(!kbl_gpu_pci_gmadr_access(&g,true,gmadr,4,false,&value));
    wr(&g,4,2,0x7);uint64_t pte=0x2001;assert(mm(&g,0x800000,8,true,&pte));
    uint64_t fence_lo=UINT64_C(0x00002001),fence_hi=UINT64_C(0x00003003);
    assert(mm(&g,0x100004,4,true,&fence_hi));assert(mm(&g,0x100000,4,true,&fence_lo));
    uint64_t tiled=UINT64_C(0x5a);assert(kbl_gpu_pci_gmadr_access(&g,true,gmadr+0x2000+128,1,true,&tiled));
    tiled=0;assert(kbl_gpu_pci_gmadr_access(&g,true,gmadr+0x2000+128,1,false,&tiled)&&tiled==0x5a);
    uint64_t bad_fence=UINT64_MAX;assert(!mm(&g,0x100000,4,true,&bad_fence));
    uint64_t got=0;assert(mm(&g,0x800000,8,false,&got)&&got==pte);
    assert(g.flush_requests==0);uint64_t one=1;assert(mm(&g,0x101008,4,true,&one));assert(g.flush_requests==1);
    uint64_t bad=2;assert(!mm(&g,0x101008,4,true,&bad)&&g.flush_requests==1);
    uint64_t out=0x55;assert(!mm(&g,0x40000,4,false,&out)&&out==0x55);
    uint64_t fpga=UINT64_C(0xffffffff);assert(mm(&g,0x42300,4,false,&fpga)&&fpga==0);
    fpga=UINT64_C(0x80000001);assert(mm(&g,0x42300,4,true,&fpga));
    fpga=UINT64_MAX;assert(mm(&g,0x42300,4,false,&fpga)&&fpga==1);
    uint64_t magic=0;assert(mm(&g,0x78000,8,false,&magic)&&magic==UINT64_C(0x4776544776544776));
    uint64_t version=0;assert(mm(&g,0x78008,4,false,&version)&&version==1);
    uint64_t caps=0;assert(mm(&g,0x78010,4,false,&caps)&&caps==0x1c);
    uint64_t aperture=0;assert(mm(&g,0x78044,4,false,&aperture)&&aperture==0x10000000);
    out=0x55;assert(!mm(&g,0x78020,4,false,&out)&&out==0x55);
    out=0x55;assert(!mm(&g,0x78000,4,true,&out)&&out==0x55);
    kbl_gpu_pci_set_pvinfo(&g,false);out=0x55;assert(mm(&g,0x78000,8,false,&out)&&out==0);
    out=0x55;assert(mm(&g,0x78ffc,4,false,&out)&&out==0);
    out=0x55;assert(mm(&g,0x78000,4,true,&out));
    kbl_gpu_pci_set_pvinfo(&g,true);
    uint64_t power=UINT64_C(0xdeadbeef);
    assert(mm(&g,0x45400,4,false,&power)&&power==0);
    power=UINT64_C(0xdeadbeef);assert(!mm(&g,0x45400,2,false,&power)&&power==UINT64_C(0xdeadbeef));
    uint64_t plane=UINT64_C(0xdeadbeef);
    assert(mm(&g,0x701ac,4,false,&plane)&&plane==0);
    plane=UINT64_C(0xdeadbeef);assert(!mm(&g,0x70184,4,false,&plane)&&plane==UINT64_C(0xdeadbeef));
    uint64_t route=UINT64_C(0x00008005);
    assert(mm(&g,0x6c05c,4,true,&route));route=0;
    assert(mm(&g,0x6c05c,4,false,&route)&&route==UINT64_C(0x00008005));
    uint64_t ready=1;assert(mm(&g,0x787e4,4,true,&ready));
    assert(g.display_ready==1);
    ready=0;assert(mm(&g,0x787e4,4,true,&ready));
    assert(g.display_ready==0);
    ready=0xdeadbeef;assert(mm(&g,0x787e4,4,true,&ready));
    assert(g.display_ready==1);
    ready=1;assert(!mm(&g,0x787e4,2,true,&ready));
    uint64_t pdp_lo=0x12345000;assert(mm(&g,0x78818,4,true,&pdp_lo));
    assert(g.pdp[0]==pdp_lo);
    uint64_t pdp_hi=0x00000001;assert(mm(&g,0x7881c,4,true,&pdp_hi));
    assert(g.pdp[0]==UINT64_C(0x0000000112345000));
    uint64_t desc_lo=0xabcdef00;assert(mm(&g,0x78838,4,true,&desc_lo));
    assert(g.execlist_context_descriptor_lo==0xabcdef00);
    uint64_t desc_hi=0x12345678;assert(mm(&g,0x7883c,4,true,&desc_hi));
    assert(g.execlist_context_descriptor_hi==0x12345678);
    assert(!mm(&g,0x78818,8,true,&pdp_lo));
    uint64_t notify=2;assert(!mm(&g,0x787f8,4,true,&notify));
    pdp_lo=0x4000;assert(mm(&g,0x78818,4,true,&pdp_lo));
    pdp_hi=0;assert(mm(&g,0x7881c,4,true,&pdp_hi));
    const uint64_t va=0x2000,physical=0x8000;
    wr64(&guest,0x4000+((va>>39)&0x1ff)*8,0x5000|1);
    wr64(&guest,0x5000+((va>>30)&0x1ff)*8,0x6000|1);
    wr64(&guest,0x6000+((va>>21)&0x1ff)*8,0x7000|1);
    wr64(&guest,0x7000+((va>>12)&0x1ff)*8,physical|1);
    notify=4;assert(mm(&g,0x787f8,4,true,&notify)&&g.ppgtt_active);
    assert(g.last_g2v_notify==4&&g.g2v_notifications==1);
    uint64_t translated=0;assert(kbl_gpu_pci_ppgtt_translate(&g,va,&translated)&&translated==physical);
    translated=UINT64_C(0xdeadbeef);assert(!kbl_gpu_pci_ppgtt_translate(&g,va+0x1000,&translated)&&translated==UINT64_C(0xdeadbeef));
    notify=6;assert(mm(&g,0x787f8,4,true,&notify)&&g.execlist_context_active);
    notify=7;assert(mm(&g,0x787f8,4,true,&notify)&&!g.execlist_context_active);
    notify=5;assert(mm(&g,0x787f8,4,true,&notify)&&!g.ppgtt_active);
    translated=UINT64_C(0xdeadbeef);assert(!kbl_gpu_pci_ppgtt_translate(&g,va,&translated)&&translated==UINT64_C(0xdeadbeef));
    wr(&g,0x10,4,UINT32_MAX);assert(rd(&g,0x10,4)==0xff000004);
    assert(!mm(&g,0x800000,8,false,&out));
    puts("Kaby Lake PCI identity, BAR, GGTT, flush and explicit-stop tests passed");
    kbl_gpu_pci_destroy(&g);gen9_gtt_window_destroy(window);return 0;
}
