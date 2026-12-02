#include "intel_gcs.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
struct sink {unsigned writes;bool pci,refuse;uint16_t port;uint8_t value;};
static bool forward(void *ctx,bool pci,uint16_t port,uint8_t value){
    struct sink *s=ctx;if(s->refuse)return false;
    s->writes++;s->pci=pci;s->port=port;s->value=value;return true;
}
int main(void){
    struct intel_gcs g,before;struct sink s={0};uint32_t v=99;
    assert(intel_gcs_init(&g,3,false));
    assert(intel_gcs_access(&g,0x3410,4,false,&v) && v==0xc00);
    v=99;assert(!intel_gcs_post(&g,0x80,1,false,&v,forward,&s) && v==99);
    const uint16_t ports[]={0x80,0x84,0x85,0x86,0x88,0x8c,0x8d,0x8e};
    for(unsigned i=0;i<8;i++){
        v=0x10+i;assert(intel_gcs_post(&g,ports[i],1,true,&v,forward,&s));
        assert(!s.pci && s.port==ports[i]);
    }
    v=0xc04;assert(intel_gcs_access(&g,0x3410,4,true,&v));
    v=99;assert(!intel_gcs_post(&g,0x80,1,false,&v,forward,&s) && v==99);
    for(unsigned i=0;i<8;i++){
        v=0x20+i;assert(intel_gcs_post(&g,ports[i],1,true,&v,forward,&s));
        assert(s.pci && s.port==ports[i]);
        v=0;assert(intel_gcs_post(&g,ports[i]+0x10,1,false,&v,forward,&s) && v==0x10+i);
        v=0x30+i;assert(intel_gcs_post(&g,ports[i]+0x10,1,true,&v,forward,&s));
        assert(!s.pci && s.port==ports[i]+0x10);
        v=0;assert(intel_gcs_post(&g,ports[i],1,false,&v,forward,&s) && v==0x20+i);
    }
    v=0xc00;assert(intel_gcs_access(&g,0x3410,4,true,&v));
    for(unsigned i=0;i<8;i++){
        v=0;assert(intel_gcs_post(&g,ports[i],1,false,&v,forward,&s) && v==0x30+i);
    }
    before=g;s.refuse=true;v=55;unsigned writes=s.writes;
    assert(!intel_gcs_post(&g,0x80,1,true,&v,forward,&s));
    assert(!memcmp(&g,&before,sizeof g) && s.writes==writes);
    assert(!intel_gcs_post(&g,0x80,1,true,&v,NULL,NULL));
    assert(!intel_gcs_post(&g,0x80,2,true,&v,forward,&s));
    assert(!intel_gcs_post(&g,0x81,1,true,&v,forward,&s));
    assert(!memcmp(&g,&before,sizeof g));
    const uint32_t changes[]={0xc01,0xc02,0xc08,0xc10,0xc20,0xe00,0x800,0x1c00,0x80000c00};
    for(unsigned i=0;i<sizeof changes/sizeof changes[0];i++){
        v=changes[i];assert(!intel_gcs_access(&g,0x3410,4,true,&v));
        assert(!memcmp(&g,&before,sizeof g));
    }
    v=99;assert(!intel_gcs_access(&g,0x3410,2,false,&v) && v==99);
    assert(!intel_gcs_access(&g,0x3411,4,false,&v));
    assert(!intel_gcs_init(&g,1,false) && !memcmp(&g,&before,sizeof g));
    assert(intel_gcs_init(&g,3,true));
    assert(intel_gcs_access(&g,0x3410,4,false,&v) && v==0xc20);
    puts("GCS explicit straps, routed POST shadows, aliases and rejection passed");
}
