#include "amd_smbus.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
int main(void) {
    struct amd_smbus d;amd_smbus_init(&d);uint32_t v=99;
    assert(amd_smbus_read(&d,false,0,1,&v) && v==0);
    d.host_status=0x1f;d.asf_status=0x9f;d.slave_status=0x3d;
    assert(amd_smbus_write(&d,false,0,1,0x0a) && d.host_status==0x15 && d.asf_status==0x9f);
    assert(amd_smbus_write(&d,false,0,1,0xff) && d.host_status==1);
    assert(amd_smbus_write(&d,true,0,1,0xff) && d.asf_status==1);
    assert(amd_smbus_write(&d,false,1,1,0x08) && d.slave_status==0x35);
    assert(amd_smbus_write(&d,false,1,1,0x1f) && d.slave_status==0x20);
    assert(amd_smbus_write(&d,false,0xe,1,41));
    assert(amd_smbus_read(&d,false,0xe,1,&v) && v==41);
    struct amd_smbus before=d;
    assert(!amd_smbus_write(&d,false,0xe,1,0));
    assert(!amd_smbus_write(&d,false,0,2,0xff));
    assert(!amd_smbus_write(&d,false,2,1,0x40));
    assert(!amd_smbus_write(&d,true,1,1,0x1f));
    assert(!amd_smbus_write(&d,true,0xe,1,41));
    assert(!amd_smbus_write(&d,false,0,1,256));
    v=99;assert(!amd_smbus_read(&d,true,1,1,&v) && v==99);
    assert(!amd_smbus_read(&d,false,0,1,NULL));
    assert(!memcmp(&d,&before,sizeof d));
    puts("SMBus/ASF initialization status and rejection passed");
}
