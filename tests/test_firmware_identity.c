#include "firmware.h"
#include <assert.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
static void p32(unsigned char *p,unsigned v){memcpy(p,&v,4);}
static bool has(const unsigned char *p,size_t n,const char *s){for(size_t i=0;i+strlen(s)<=n;i++)if(!memcmp(p+i,s,strlen(s)))return true;return false;}
int main(void) {
    unsigned char rom[256]={0};char id[64],save[64];memset(id,0x5a,64);memcpy(save,id,64);
    assert(!firmware_rom_frid(rom,sizeof rom,id)&&!memcmp(id,save,64));
    memcpy(rom,"__FMAP__",8);rom[8]=1;p32(rom+18,sizeof rom);rom[54]=1;
    p32(rom+56,160);p32(rom+60,64);memcpy(rom+64,"RO_FRID",8);
    memcpy(rom+160,"Google_Eve.test-ROM",20);
    assert(firmware_rom_frid(rom,sizeof rom,id));assert(!strcmp(id,"Google_Eve.test-ROM"));
    memcpy(save,id,64);
    p32(rom+56,250);assert(!firmware_rom_frid(rom,sizeof rom,id)&&!memcmp(id,save,64));p32(rom+56,160);
    rom[54]=2;memcpy(rom+98,rom+56,42);assert(!firmware_rom_frid(rom,sizeof rom,id));rom[54]=1;
    memset(rom+160,'a',64);assert(!firmware_rom_frid(rom,sizeof rom,id));
    memset(rom+160,0,64);assert(!firmware_rom_frid(rom,sizeof rom,id));
    rom[160]=1;assert(!firmware_rom_frid(rom,sizeof rom,id));
    memcpy(rom+160,"Google_Eve.test-ROM",20);assert(!firmware_rom_frid(rom,255,id));
    rom[8]=2;assert(!firmware_rom_frid(rom,sizeof rom,id));rom[8]=1;
    rom[9]=2;assert(!firmware_rom_frid(rom,sizeof rom,id));rom[9]=0;
    assert(!firmware_rom_frid(rom,sizeof rom,(char *)rom));
    assert(firmware_rom_frid(rom,sizeof rom,id));
    unsigned char doubled[512]={0};memcpy(doubled,rom,256);p32(doubled+18,512);
    memcpy(doubled+256,doubled,98);assert(!firmware_rom_frid(doubled,sizeof doubled,id));
    rom[54]=255;assert(!firmware_rom_frid(rom,sizeof rom,id));rom[54]=1;
    rom[64]='X';assert(!firmware_rom_frid(rom,sizeof rom,id));rom[64]='R';
    assert(!firmware_rom_frid(NULL,256,id)&&!firmware_rom_frid(rom,256,NULL));
    struct guest_memory m={calloc(1,2*1024*1024),2*1024*1024};assert(m.data);
    assert(!firmware_prepare(&m));unsigned char original[0x4000];memcpy(original,m.data+0xf0000,sizeof original);
    for(unsigned polling=0;polling<2;polling++) {
        assert(!firmware_prepare_eve_userspace(&m,polling!=0,id));
        assert(has(m.data+0xf2000,0x2000,id));assert(has(m.data+0xf2000,0x2000,"CrOS-Box-development"));
        assert(!has(m.data+0xf0000,0x4000,"Google_Gumboz"));assert(!has(m.data+0xf0000,0x1000,"sku1518796801"));
        const unsigned char pci_range[]={0x87,0x17,0,0,12,1,0,0,0,0,0,0,0,0x80,0xff,0xff,0xbf,0xfe,0,0,0,0,0,0,0xc0,0x7e};
        bool range_found=false;for(unsigned i=0;i+sizeof pci_range<=0x2000;i++)if(!memcmp(m.data+0xf2000+i,pci_range,sizeof pci_range))range_found=true;
        assert(range_found);
        unsigned n;memcpy(&n,m.data+0xf2004,4);unsigned sum=0;for(unsigned i=0;i<n;i++)sum+=m.data[0xf2000+i];assert(!(sum&255));
        sum=0;for(unsigned i=0;i<31;i++)sum+=m.data[0xf0000+i];assert(!(sum&255));
    }
    char nautilus_id[64]={0};memcpy(nautilus_id,"Google_Nautilus.10431.107.0",28);
    assert(!firmware_prepare_nautilus_userspace(&m,false,nautilus_id));
    assert(has(m.data+0xf2000,0x2000,nautilus_id));
    assert(has(m.data+0xf0000,0x1000,"sku0"));
    assert(has(m.data+0xf0000,0x1000,"CrOS-Box Nautilus profile"));
    assert(!has(m.data+0xf0000,0x1000,"sku1518796801"));
    const unsigned char generic_pci_window[]={0x87,0x17,0,0,12,1,0,0,0,0,0,0,0,0x80,0xff,0xff,0xbf,0xfe,0,0,0,0,0,0,0xc0,0x7e};
    bool generic_window_found=false;for(unsigned i=0;i+sizeof generic_pci_window<=0x2000;i++)
        if(!memcmp(m.data+0xf2000+i,generic_pci_window,sizeof generic_pci_window))generic_window_found=true;
    assert(generic_window_found);
    assert(!has(m.data+0xf2000,0x2000,"AMDI0010"));
    assert(!has(m.data+0xf2000,0x2000,"AMD0030"));
    assert(!has(m.data+0xf2000,0x2000,"CROS-BOX VIRTIO DEVELOPMENT"));
    assert(!has(m.data+0xf2000,0x2000,"Eve"));
    unsigned dsdt_size;memcpy(&dsdt_size,m.data+0xf2004,4);
    unsigned dsdt_sum=0;for(unsigned i=0;i<dsdt_size;i++)dsdt_sum+=m.data[0xf2000+i];assert(!(dsdt_sum&255));
    unsigned smbios_sum=0;for(unsigned i=0;i<31;i++)smbios_sum+=m.data[0xf0000+i];assert(!(smbios_sum&255));
    unsigned char nautilus_saved[0x4000];memcpy(nautilus_saved,m.data+0xf0000,sizeof nautilus_saved);
    char wrong_id[64]={0};strcpy(wrong_id,"Google_Eve.unknown");
    assert(firmware_prepare_nautilus_userspace(&m,false,wrong_id)<0);
    assert(!memcmp(nautilus_saved,m.data+0xf0000,sizeof nautilus_saved));
    assert(!firmware_prepare(&m));assert(!memcmp(original,m.data+0xf0000,sizeof original));
    unsigned char saved[0x4000];memcpy(saved,m.data+0xf0000,sizeof saved);
    char bad[64];memset(bad,'a',64);assert(firmware_prepare_eve_userspace(&m,true,bad)<0);
    assert(!memcmp(saved,m.data+0xf0000,sizeof saved));
    struct guest_memory small={m.data,0xf2000};assert(firmware_prepare_eve_userspace(&small,true,id)<0);
    assert(!firmware_prepare(&m));assert(!memcmp(original,m.data+0xf0000,sizeof original));
    assert(firmware_add_ec_probe(&small)<0);
    assert(!firmware_add_ec_probe(&m));
    assert(has(m.data+0xf1500,256,"GOOG0004"));
    unsigned rn;memcpy(&rn,m.data+0xf1104,4);assert(rn==44);
    unsigned addr;memcpy(&addr,m.data+0xf1128,4);assert(addr==0xf1500);
    for(unsigned t=0;t<2;t++) {unsigned off=t?0xf1500:0xf1100,n,cs=0;memcpy(&n,m.data+off+4,4);assert(n<256);for(unsigned i=0;i<n;i++)cs+=m.data[off+i];assert(!(cs&255));}
    memcpy(saved,m.data+0xf0000,sizeof saved);
    assert(firmware_add_ec_probe(&m)<0&&!memcmp(saved,m.data+0xf0000,sizeof saved));
    assert(!firmware_prepare(&m));assert(!memcmp(original,m.data+0xf0000,sizeof original));
    free(m.data);puts("ROM identity bounds, ambiguity, invalid input, ACPI publication and default restoration passed");
}
