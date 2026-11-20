#include "pch_sata_ports.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    struct pch_sata_ports p={0};uint16_t value=0xbeef;
    assert(!pch_sata_ports_read(&p,&value) && value==0xbeef);
    assert(pch_sata_ports_init(&p,0x3f));
    assert(pch_sata_ports_read(&p,&value) && value==0);
    assert(!pch_sata_ports_enabled(&p,0,0));
    assert(!pch_sata_ports_observe(&p,0,0,true));
    assert(pch_sata_ports_write(&p,0x0101)==PCH_SATA_PORTS_OK);
    assert(pch_sata_ports_read(&p,&value) && value==1); /* cannot write presence */
    assert(p.generation[0]==1 && pch_sata_ports_enabled(&p,0,1));
    assert(pch_sata_ports_observe(&p,0,1,true));
    assert(pch_sata_ports_read(&p,&value) && value==0x101 && p.observed==1);
    assert(pch_sata_ports_observe(&p,0,1,false));
    assert(pch_sata_ports_read(&p,&value) && value==0x101 && !p.observed);
    assert(pch_sata_ports_write(&p,1)==PCH_SATA_PORTS_OK && p.generation[0]==1);
    assert(pch_sata_ports_read(&p,&value) && value==0x101);
    assert(pch_sata_ports_write(&p,0)==PCH_SATA_PORTS_OK);
    assert(pch_sata_ports_read(&p,&value) && value==0 && p.generation[0]==2);
    assert(!pch_sata_ports_enabled(&p,0,1) && !pch_sata_ports_observe(&p,0,1,true));
    assert(pch_sata_ports_write(&p,1)==PCH_SATA_PORTS_OK && p.generation[0]==3);
    assert(!pch_sata_ports_observe(&p,0,1,true));
    assert(pch_sata_ports_read(&p,&value) && value==1);

    /* Two ports remain independent; reserved bits have no modeled effect. */
    assert(pch_sata_ports_write(&p,0x40e3)==PCH_SATA_PORTS_OK);
    assert(pch_sata_ports_read(&p,&value) && value==0x23);
    assert(pch_sata_ports_observe(&p,5,p.generation[5],true));
    assert(pch_sata_ports_write(&p,0x22)==PCH_SATA_PORTS_OK);
    assert(pch_sata_ports_read(&p,&value) && value==0x2022);
    assert(p.observed==0x20 && !pch_sata_ports_enabled(&p,6,0));
    struct pch_sata_ports before=p;
    assert(!pch_sata_ports_observe(&p,6,0,true));
    assert(pch_sata_ports_write(&p,0x8000)==PCH_SATA_PORTS_UNSUPPORTED);
    assert(!memcmp(&p,&before,sizeof(p)));

    /* Configuration excludes ports; never infer this mask from a disk file. */
    struct pch_sata_ports limited={0};assert(pch_sata_ports_init(&limited,1));
    assert(pch_sata_ports_write(&limited,0x3f)==PCH_SATA_PORTS_OK);
    assert(pch_sata_ports_read(&limited,&value) && value==1);
    assert(!pch_sata_ports_observe(&limited,1,0,true));
    before=limited;assert(!pch_sata_ports_init(&limited,1));
    assert(!memcmp(&limited,&before,sizeof(limited)));
    struct pch_sata_ports invalid={0};before=invalid;
    assert(!pch_sata_ports_init(&invalid,0x40));
    assert(!memcmp(&invalid,&before,sizeof(invalid)));

    /* No partial transition if a later port cannot advance its token. */
    p.generation[5]=UINT64_MAX;before=p;
    assert(pch_sata_ports_write(&p,0)==PCH_SATA_PORTS_REJECTED);
    assert(!memcmp(&p,&before,sizeof(p)));
    assert(!pch_sata_ports_power_reset(&p));assert(!memcmp(&p,&before,sizeof(p)));
    p.generation[5]=9;uint64_t old=p.generation[1];
    assert(pch_sata_ports_power_reset(&p));
    assert(pch_sata_ports_read(&p,&value) && value==0 && p.allowed==0x3f);
    assert(!p.observed && p.generation[1]==old+1 && p.generation[5]==10);
    assert(!pch_sata_ports_observe(&p,1,old,true));
    struct pch_sata_ports retry={0};assert(!pch_sata_ports_bind_retry(&retry));
    assert(pch_sata_ports_init(&retry,1) && pch_sata_ports_bind_retry(&retry));
    assert(!pch_sata_ports_bind_retry(&retry) && !pch_sata_ports_bind_retry(NULL));
    assert(pch_sata_ports_write(&retry,0x8001)==PCH_SATA_PORTS_OK);
    assert(pch_sata_ports_read(&retry,&value) && value==0x8001);
    old=retry.generation[0];
    assert(pch_sata_ports_write(&retry,1)==PCH_SATA_PORTS_OK && retry.generation[0]==old);
    assert(pch_sata_ports_write(&retry,0x8001)==PCH_SATA_PORTS_OK);
    assert(pch_sata_ports_power_reset(&retry));
    assert(pch_sata_ports_read(&retry,&value) && value==0 && retry.retry_supported);
    puts("PCH SATA port enable, presence latch and stale-event tests passed");return 0;
}
