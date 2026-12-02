#include "crosvm.h"
#include "firmware.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
static unsigned checksum(const uint8_t *p,size_t n){unsigned sum=0;while(n--)sum+=*p++;return sum&255;}
static uint32_t r32(const uint8_t *p){uint32_t n;memcpy(&n,p,4);return n;}
static bool contains(const uint8_t *p,size_t n,const char *text) {
    size_t len=strlen(text);for(size_t i=0;i+len<=n;i++)if(!memcmp(p+i,text,len))return true;return false;
}
static bool contains_bytes(const uint8_t *p,size_t n,const uint8_t *q,size_t k) {
    for(size_t i=0;i+k<=n;i++)if(!memcmp(p+i,q,k))return true;return false;
}
int main(void) {
    struct guest_memory m={calloc(1,2*1024*1024),2*1024*1024};assert(m.data);
    assert(firmware_prepare(&m)==0);
    uint8_t *s=m.data+0xf0000;assert(!memcmp(s,"_SM_",4));assert(checksum(s,s[5])==0);
    assert(!memcmp(s+16,"_DMI_",5));assert(checksum(s+16,15)==0);assert(r32(s+24)==0xf0100);
    uint8_t *r=m.data+0xf1000;assert(!memcmp(r,"RSD PTR ",8));assert(checksum(r,20)==0);
    assert(r32(r+16)==0xf1100);
    for(unsigned a=0xf1100;a<=0xf1200;a+=0x100)assert(checksum(m.data+a,r32(m.data+a+4))==0);
    uint8_t *f=m.data+0xf1200;assert(!memcmp(f,"FACP",4));assert(r32(f+40)==0xf2000);
    uint8_t *d=m.data+0xf2000;assert(!memcmp(d,"DSDT",4));assert(checksum(d,r32(d+4))==0);
    assert(r32(m.data+0x10070)==0xf1000);
    unsigned original_size=r32(d+4);uint8_t original[8192];assert(original_size<=sizeof original);
    memcpy(original,d,original_size);assert(contains(d,original_size,"\\_SB.GPIO"));
    assert(firmware_prepare_profile(&m,true)==0);
    assert(checksum(d,r32(d+4))==0 && !contains(d,r32(d+4),"\\_SB.GPIO"));
    assert(contains(d,r32(d+4),"GOOG0005") && contains(d,r32(d+4),"AMDI0010"));
    assert(firmware_prepare(&m)==0 && r32(d+4)==original_size && !memcmp(original,d,original_size));
    assert(firmware_prepare_cml_profile(&m,false)==0);
    /* The 1 GiB CML profile must not advertise a host window overlapping RAM. */
    const uint8_t cml_window_start[]={0x00,0x00,0x00,0x40};
    const uint8_t old_window_start[]={0x00,0x00,0x00,0x20};
    assert(contains_bytes(d,r32(d+4),cml_window_start,sizeof cml_window_start));
    assert(!contains_bytes(d,r32(d+4),old_window_start,sizeof old_window_start));
    struct guest_memory small={m.data,0xf2000};assert(firmware_prepare(&small)<0);
    assert(firmware_prepare_profile(&small,true)<0);
    assert(firmware_prepare_cml_profile(&small,false)<0);
    free(m.data);puts("SMBIOS and ACPI checksums, pointers and memory bounds passed");
}
