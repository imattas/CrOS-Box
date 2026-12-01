#include "kbl_host_bridge.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    struct kbl_host_bridge b={0};kbl_host_bridge_init(&b);uint32_t v=0;
    assert(kbl_host_bridge_config_read(&b,0,2,&v)&&v==0x8086);
    assert(kbl_host_bridge_config_read(&b,2,2,&v)&&v==0x590c);
    assert(kbl_host_bridge_config_read(&b,8,4,&v)&&v==0x06000002);
    assert(kbl_host_bridge_config_read(&b,0xe,1,&v)&&v==0);
    assert(kbl_host_bridge_config_write(&b,4,2,0x7));
    assert(kbl_host_bridge_config_read(&b,4,2,&v)&&v==0x7);
    assert(kbl_host_bridge_config_read(&b,0x10,4,&v)&&v==0);
    assert(kbl_host_bridge_config_read(&b,0x14,4,&v)&&v==0);
    assert(!kbl_host_bridge_config_write(&b,8,4,0));
    assert(kbl_host_bridge_config_write(&b,0x10,4,UINT32_MAX));
    puts("Kaby Lake host-bridge identity, class, command and explicit-stop tests passed");
    return 0;
}
