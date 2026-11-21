#include "firmware.h"
#include "dsdt.h"
#include <string.h>
static void p16(uint8_t *p,uint16_t n){memcpy(p,&n,2);}
static void p32(uint8_t *p,uint32_t n){memcpy(p,&n,4);}
static void sum(uint8_t *p,unsigned size,unsigned index) {
    unsigned value=0;p[index]=0;for(unsigned i=0;i<size;i++)value+=p[i];p[index]=(uint8_t)-value;
}
static void header(uint8_t *p,const char *signature,uint32_t size,uint8_t revision) {
    memcpy(p,signature,4);p32(p+4,size);p[8]=revision;
    memcpy(p+10,"CROSBX",6);memcpy(p+16,"CROSBOX ",8);p32(p+24,1);memcpy(p+28,"CBVM",4);p32(p+32,1);
}
static size_t smbios_strings(uint8_t *p,const char *const *strings,size_t count) {
    size_t size=0;
    for(size_t i=0;i<count;i++){size_t n=strlen(strings[i])+1;memcpy(p+size,strings[i],n);size+=n;}
    p[size++]=0;return size;
}
int firmware_prepare(struct guest_memory *m) {return firmware_prepare_profile(m,false);}
int firmware_prepare_profile(struct guest_memory *m,bool tpm_polling) {
    const uint8_t *dsdt=tpm_polling?cros_box_dsdt_polling:cros_box_dsdt;
    size_t dsdt_size=tpm_polling?sizeof cros_box_dsdt_polling:sizeof cros_box_dsdt;
    uint8_t *area=guest_ptr(m,0xf0000,0x4000),*params=guest_ptr(m,0x10070,8);
    if(!area || !params || dsdt_size>0x2000)return -1;
    memset(area,0,0x4000);
    uint8_t *table=area+0x100;
    table[0]=0;table[1]=0x18;table[4]=1;table[5]=2;table[8]=3;
    const char *bios[]={"CrOS-Box","CrOS-Box 0.2 development","11/17/2026"};
    size_t used=0x18+smbios_strings(table+0x18,bios,3),largest=used;
    uint8_t *sys=table+used;sys[0]=1;sys[1]=0x1b;p16(sys+2,1);
    sys[4]=1;sys[5]=2;sys[6]=3;sys[7]=4;sys[24]=6;sys[25]=5;sys[26]=6;
    const char *system[]={"CrOS-Box","CrOS-Box Gumboz profile","development","CROSBOX-VIRTUAL",
        "sku1518796801","CrOS-Box"};
    size_t system_size=0x1b+smbios_strings(sys+0x1b,system,6);used+=system_size;
    if(system_size>largest)largest=system_size;
    table[used]=127;table[used+1]=4;p16(table+used+2,0xffff);used+=6;
    memcpy(area,"_SM_",4);area[5]=31;area[6]=2;area[7]=8;p16(area+8,(uint16_t)largest);
    memcpy(area+16,"_DMI_",5);p16(area+22,(uint16_t)used);p32(area+24,0xf0100);p16(area+28,3);area[30]=0x28;
    sum(area+16,15,5);sum(area,31,4);
    uint8_t *rsdp=area+0x1000;memcpy(rsdp,"RSD PTR ",8);memcpy(rsdp+9,"CROSBX",6);
    p32(rsdp+16,0xf1100);sum(rsdp,20,8);p32(params,0xf1000);p32(params+4,0);
    uint8_t *rsdt=area+0x1100;header(rsdt,"RSDT",40,1);p32(rsdt+36,0xf1200);sum(rsdt,40,9);
    uint8_t *fadt=area+0x1200;header(fadt,"FACP",116,1);p32(fadt+36,0xf1400);p32(fadt+40,0xf2000);
    p16(fadt+46,9);p32(fadt+56,0x400);p32(fadt+64,0x404);p32(fadt+76,0x408);
    fadt[88]=4;fadt[89]=2;fadt[91]=4;p16(fadt+96,0xffff);p16(fadt+98,0xffff);
    /* No sleep buttons or RTC wake; use the always-running 24-bit PM timer. */
    p32(fadt+112,(1u<<4)|(1u<<5));sum(fadt,116,9);
    uint8_t *facs=area+0x1400;memcpy(facs,"FACS",4);p32(facs+4,64);
    memcpy(area+0x2000,dsdt,dsdt_size);
    return 0;
}
