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
static uint32_t r32(const uint8_t *p){uint32_t v;memcpy(&v,p,4);return v;}
static bool valid_id(const char id[64]) {
    if(!id||!id[0])return false;
    for(unsigned i=0;i<64;i++){if(!id[i])return true;if((uint8_t)id[i]<32||(uint8_t)id[i]>126)return false;}
    return false;
}
bool firmware_rom_frid(const void *rom,size_t n,char out[64]) {
    uintptr_t start=(uintptr_t)rom,dest=(uintptr_t)out;
    if(!rom||!out||n<56||n>UINT32_MAX||start>UINTPTR_MAX-n||dest>UINTPTR_MAX-64||
       (start<dest+64&&dest<start+n))return false;
    const uint8_t *p=rom;bool found=false;char id[64]={0};
    for(size_t i=0;i<=n-56;i++) {
        if(memcmp(p+i,"__FMAP__",8)||p[i+8]!=1||p[i+9]>1||r32(p+i+18)!=n)continue;
        if(found)return false;
        unsigned count=p[i+54]|((unsigned)p[i+55]<<8);bool have_id=false;
        if(!count||count>(n-i-56)/42)return false;
        for(unsigned j=0;j<count;j++) {
            const uint8_t *a=p+i+56+(size_t)j*42;uint32_t off=r32(a),len=r32(a+4);
            if(off>n||len>n-off)return false;
            if(memcmp(a+8,"RO_FRID",8))continue;
            if(have_id||!len||len>64)return false;
            const uint8_t *end=memchr(p+off,0,len);if(!end)return false;
            memcpy(id,p+off,(size_t)(end-(p+off)));if(!valid_id(id))return false;have_id=true;
        }
        if(!have_id)return false;found=true;
    }
    if(!found)return false;memcpy(out,id,64);return true;
}
static int prepare(struct guest_memory *m,bool tpm_polling,const char *frid,bool cml) {
    const uint8_t *dsdt=cml ? (tpm_polling?cros_box_dsdt_cml_polling:cros_box_dsdt_cml) :
        (tpm_polling?cros_box_dsdt_polling:cros_box_dsdt);
    size_t dsdt_size=cml ? (tpm_polling?sizeof cros_box_dsdt_cml_polling:sizeof cros_box_dsdt_cml) :
        (tpm_polling?sizeof cros_box_dsdt_polling:sizeof cros_box_dsdt);
    char id[64]={0};size_t id_offset=0;
    if(frid) {
        if(!valid_id(frid))return -1;memcpy(id,frid,strlen(frid));
        dsdt=tpm_polling?cros_box_dsdt_virtual_polling:cros_box_dsdt_virtual;
        dsdt_size=tpm_polling?sizeof cros_box_dsdt_virtual_polling:sizeof cros_box_dsdt_virtual;
        id_offset=tpm_polling?CROS_BOX_DSDT_VIRTUAL_POLLING_FRID_OFFSET:CROS_BOX_DSDT_VIRTUAL_FRID_OFFSET;
        if(id_offset>dsdt_size||64>dsdt_size-id_offset)return -1;
    }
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
    if(frid){system[1]="CrOS-Box VirtIO userspace profile";system[4]="not-provisioned";sys[25]=0;}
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
    if(frid){memcpy(area+0x2000+id_offset,id,64);sum(area+0x2000,(unsigned)dsdt_size,9);}
    return 0;
}
int firmware_prepare(struct guest_memory *m) {return prepare(m,false,NULL,false);}
int firmware_prepare_profile(struct guest_memory *m,bool tpm_polling) {return prepare(m,tpm_polling,NULL,false);}
int firmware_prepare_cml_profile(struct guest_memory *m,bool tpm_polling) {return prepare(m,tpm_polling,NULL,true);}
int firmware_prepare_eve_userspace(struct guest_memory *m,bool tpm_polling,const char frid[64]) {
    if(!frid)return -1;return prepare(m,tpm_polling,frid,false);
}

/* Opt-in virtual LPC probe. No EC IRQ or physical board identity is claimed.
 * AML: Scope(\_SB) Device(ECPR), HID GOOG0004, UID 0, STA 15,
 * CRS byte I/O: 200..207, 800..87f, 880..8ff, 900..9fe. */
int firmware_add_ec_probe(struct guest_memory *m) {
    static const uint8_t aml[]={0x10,0x46,0x05,0x5c,0x5f,0x53,0x42,0x5f,0x5b,0x82,0x4d,0x04,0x45,0x43,0x50,0x52,0x08,0x5f,0x48,0x49,0x44,0x0d,0x47,0x4f,0x4f,0x47,0x30,0x30,0x30,0x34,0x00,0x08,0x5f,0x55,0x49,0x44,0x00,0x08,0x5f,0x53,0x54,0x41,0x0a,0x0f,0x08,0x5f,0x43,0x52,0x53,0x11,0x25,0x0a,0x22,0x47,0x01,0x00,0x02,0x00,0x02,0x01,0x08,0x47,0x01,0x00,0x08,0x00,0x08,0x01,0x80,0x47,0x01,0x80,0x08,0x80,0x08,0x01,0x80,0x47,0x01,0x00,0x09,0x00,0x09,0x01,0xff,0x79,0x00};
    uint8_t *area=guest_ptr(m,0xf0000,0x4000);
    if(!area)return -1;
    uint8_t *rsdt=area+0x1100,*ssdt=area+0x1500;
    if(memcmp(rsdt,"RSDT",4)||r32(rsdt+4)!=40||r32(rsdt+36)!=0xf1200)return -1;
    unsigned checksum=0;for(unsigned i=0;i<40;i++)checksum+=rsdt[i];if(checksum&255)return -1;
    memset(ssdt,0,36+sizeof aml);header(ssdt,"SSDT",36+sizeof aml,2);
    memcpy(ssdt+36,aml,sizeof aml);sum(ssdt,36+sizeof aml,9);
    p32(rsdt+40,0xf1500);p32(rsdt+4,44);sum(rsdt,44,9);return 0;
}
