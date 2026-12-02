#include "ec_motion.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    struct ec_motion m; ec_motion_init(&m);
    struct ec_packet_reply r, saved;
    uint8_t p[13]={0};
    assert(m.status==0);
    assert(ec_motion_command(&m,0x2b,1,p,sizeof p,&r));
    assert(!r.result&&r.size==2&&r.data[0]==0&&r.data[1]==6);
    ec_motion_start(&m); assert(m.status==0x80);
    ec_motion_start(&m); assert(m.status==0x80);
    for(unsigned v=0;v<256;v++) {
        assert(ec_motion_command(&m,0x2b,(uint8_t)v,p,sizeof p,&r));
        if(v>=1&&v<=3)assert(!r.result&&r.size==2&&r.data[0]==1&&r.data[1]==6);
        else assert(r.result==6&&!r.size);
    }
    memset(&r,0x5a,sizeof r); saved=r;
    for(unsigned n=1;n<256;n++) {
        p[1]=(uint8_t)n;assert(!ec_motion_command(&m,0x2b,1,p,sizeof p,&r));
        assert(!memcmp(&r,&saved,sizeof r)&&m.status==0x80);
    }
    p[1]=0;
    for(unsigned c=1;c<256;c++) {
        p[0]=(uint8_t)c;assert(!ec_motion_command(&m,0x2b,1,p,sizeof p,&r));
        assert(!memcmp(&r,&saved,sizeof r));
    }
    p[0]=0;
    assert(!ec_motion_command(&m,0x2b,1,p,1,&r));
    assert(!ec_motion_command(&m,0x2b,1,NULL,2,&r));
    assert(!ec_motion_command(&m,0x2b,1,p,249,&r));
    assert(!ec_motion_command(NULL,0x2b,1,p,2,&r));
    assert(!ec_motion_command(&m,0x2b,1,p,2,NULL));
    assert(!ec_motion_command(&m,0,1,p,2,&r));
    assert(!memcmp(&r,&saved,sizeof r));
    ec_motion_init(&m); assert(m.status==0);
    puts("Eve motion count discovery, start/cold reset, versions and unsupported sample boundaries passed");
    return 0;
}
