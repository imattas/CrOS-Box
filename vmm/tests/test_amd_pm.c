#include "amd_pm.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned calls,last_type;
static bool accept;
static bool request(void *context,unsigned type) {
    assert(context==&calls);calls++;last_type=type;return accept;
}
static bool write_control(struct amd_pm *p,uint32_t value) {
    uint8_t b[4]={(uint8_t)value,(uint8_t)(value>>8),(uint8_t)(value>>16),(uint8_t)(value>>24)};
    return amd_pm_write(p,0xfed80804,b,4);
}
static unsigned read16(struct amd_pm *p,uint32_t address) {
    uint8_t b[2];assert(amd_pm_read(p,address,b,2));return b[0]|(unsigned)b[1]<<8;
}
int main(void) {
    struct amd_pm p;amd_pm_cold_reset(&p);
    assert(read16(&p,0xfed80800)==0 && read16(&p,0xfed80804)==0);
    assert(!amd_pm_wake(&p));
    uint8_t control16[2]={1,4};
    assert(amd_pm_write(&p,0xfed80804,control16,2));
    assert(read16(&p,0xfed80804)==0x401);
    assert(write_control(&p,3u<<10));
    assert(read16(&p,0xfed80804)==3u<<10);
    struct amd_pm before=p;
    assert(!write_control(&p,(3u<<10)|0x2000) && !memcmp(&p,&before,sizeof p));
    p.sleep_request=request;p.context=&calls;
    before=p;assert(!write_control(&p,(3u<<10)|0x2000));
    assert(calls==1 && last_type==3 && !memcmp(&p,&before,sizeof p));
    accept=true;
    for(unsigned type=1;type<=5;type++) {
        if(type==2)continue;
        assert(write_control(&p,(type<<10)|0x2001));
        assert(p.sleep_type==type && read16(&p,0xfed80804)==((type<<10)|1));
        before=p;assert(!write_control(&p,0) && !memcmp(&p,&before,sizeof p));
        if(type>=4) {
            assert(!amd_pm_wake(&p));
            amd_pm_cold_reset(&p);p.sleep_request=request;p.context=&calls;
            continue;
        }
        assert(amd_pm_wake(&p) && p.sleep_type==0);
        assert(read16(&p,0xfed80800)==0x8000 && !amd_pm_wake(&p));
        uint8_t b[2]={0,0};assert(amd_pm_write(&p,0xfed80800,b,2));
        assert(read16(&p,0xfed80800)==0x8000);
        b[1]=0x80;assert(amd_pm_write(&p,0xfed80800,b,2));
        assert(read16(&p,0xfed80800)==0);
    }
    unsigned count=calls;before=p;
    assert(!write_control(&p,0x2000)); /* S0 is not a sleep request. */
    assert(!write_control(&p,0x2800)); /* Reserved AMD sleep type. */
    assert(!write_control(&p,0x10000));
    assert(!write_control(&p,4)); /* GBL_RLS / SMI not implemented. */
    assert(calls==count && !memcmp(&p,&before,sizeof p));
    uint8_t b[4]={0xa5,0xa5,0xa5,0xa5};
    assert(!amd_pm_read(&p,0xfed80802,b,2) && b[0]==0xa5);
    assert(!amd_pm_read(&p,0xfed80803,b,2) && b[0]==0xa5);
    assert(!amd_pm_read(&p,0xfed80804,b,1) && b[0]==0xa5);
    assert(!amd_pm_read(&p,UINT32_MAX,b,4) && b[0]==0xa5);
    assert(!amd_pm_write(&p,0xfed80803,b,2) && !memcmp(&p,&before,sizeof p));
    assert(!amd_pm_write(&p,0xfed80804,b,1) && !memcmp(&p,&before,sizeof p));
    assert(!amd_pm_write(&p,0xfed80800,b,2) && !memcmp(&p,&before,sizeof p));
    assert(amd_pm_read(&p,0xfed80804,b,4) && b[2]==0 && b[3]==0);
    amd_pm_cold_reset(&p);
    assert(!p.sleep_request && !p.context && read16(&p,0xfed80804)==0);
    puts("AMD PM1 cold entry, sleep handler, wake and rejection tests passed");
}
