#include "kbl_dpll_route.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void write_ok(struct kbl_dpll_route *r,uint32_t v) {
    assert(kbl_dpll_route_access(r,true,0x6c05c,4,true,&v));
    uint32_t got=~v;
    assert(kbl_dpll_route_access(r,false,0x6c05c,4,false,&got));
    assert(got==v);
}
int main(void) {
    struct kbl_dpll_route r={0xdeadbeef};
    assert(kbl_dpll_route_reset(&r,KBL_ROUTE_GLOBAL));assert(r.ctrl2==0);
    unsigned pll=99;bool off=true;
    assert(!kbl_dpll_route_port(&r,0,&pll,&off));assert(pll==99 && off);
    for(unsigned p=0;p<5;p++)for(unsigned s=0;s<4;s++)for(unsigned g=0;g<2;g++) {
        uint32_t v=(1u<<(3*p))|(s<<(3*p+1))|(g<<(15+p));
        assert(kbl_dpll_route_reset(&r,KBL_ROUTE_GLOBAL));
        write_ok(&r,v);
        assert(kbl_dpll_route_port(&r,p,&pll,&off));assert(pll==s && off==!!g);
        assert(kbl_dpll_route_reset(&r,KBL_ROUTE_DEVICE2_FLR));assert(r.ctrl2==v);
        for(unsigned q=0;q<5;q++)if(q!=p)assert(!kbl_dpll_route_port(&r,q,&pll,&off));
    }
    assert(kbl_dpll_route_reset(&r,KBL_ROUTE_GLOBAL));
    /* All ports independently selected; gating one leaves every selection intact. */
    uint32_t all=0;
    for(unsigned p=0;p<5;p++)all|=(1u<<(3*p))|((p%4)<<(3*p+1));
    write_ok(&r,all);
    for(unsigned p=0;p<5;p++) {
        write_ok(&r,all|(1u<<(15+p)));
        for(unsigned q=0;q<5;q++) {
            assert(kbl_dpll_route_port(&r,q,&pll,&off));
            assert(pll==q%4 && off==(q==p));
        }
    }
    struct kbl_dpll_route before=r;
    uint32_t data=0;
    assert(!kbl_dpll_route_access(&r,false,0x6c05c,4,true,&data));
    assert(!memcmp(&r,&before,sizeof r));
    data=r.ctrl2^(1u<<15);
    assert(!kbl_dpll_route_access(&r,false,0x6c05c,4,true,&data));
    assert(!memcmp(&r,&before,sizeof r));
    data=r.ctrl2;assert(kbl_dpll_route_access(&r,false,0x6c05c,4,true,&data));
    for(unsigned n=0;n<=8;n++)if(n!=4) {
        data=0x13579;
        assert(!kbl_dpll_route_access(&r,true,0x6c05c,n,false,&data));assert(data==0x13579);
    }
    for(unsigned b=20;b<32;b++) {
        data=before.ctrl2|(1u<<b);
        assert(!kbl_dpll_route_access(&r,true,0x6c05c,4,true,&data));
    }
    for(unsigned n=0;n<4;n++) {
        data=123;
        assert(!kbl_dpll_route_access(&r,true,0x6c05d+n,4,false,&data));assert(data==123);
    }
    assert(!kbl_dpll_route_access(&r,true,0x6c05c,4,false,&r.ctrl2));
    assert(!kbl_dpll_route_access(NULL,true,0x6c05c,4,false,&data));
    assert(!kbl_dpll_route_access(&r,true,0x6c05c,4,false,NULL));
    assert(!kbl_dpll_route_port(&r,5,&pll,&off));
    assert(!kbl_dpll_route_port(&r,0,NULL,&off));
    assert(!kbl_dpll_route_port(&r,0,&pll,NULL));
    assert(!kbl_dpll_route_port(&r,0,&r.ctrl2,&off));
    assert(!kbl_dpll_route_port(&r,0,&pll,(bool *)&pll));
    assert(!kbl_dpll_route_reset(&r,(enum kbl_route_reset)2));
    assert(!memcmp(&r,&before,sizeof r));
    /* Do not silently accept automatic selection changes or override removal. */
    data=before.ctrl2&~1u;
    assert(!kbl_dpll_route_access(&r,true,0x6c05c,4,true,&data));
    assert(kbl_dpll_route_reset(&r,KBL_ROUTE_GLOBAL));
    data=2;assert(!kbl_dpll_route_access(&r,true,0x6c05c,4,true,&data));assert(r.ctrl2==0);
    data=1u<<15;assert(!kbl_dpll_route_access(&r,true,0x6c05c,4,true,&data));assert(r.ctrl2==0);
    r.ctrl2=1u<<31;data=123;
    assert(!kbl_dpll_route_access(&r,true,0x6c05c,4,false,&data));assert(data==123);
    assert(!kbl_dpll_route_port(&r,0,&pll,&off));
    assert(!kbl_dpll_route_reset(&r,KBL_ROUTE_DEVICE2_FLR));
    assert(kbl_dpll_route_reset(&r,KBL_ROUTE_GLOBAL));assert(r.ctrl2==0);
    puts("KBL DPLL routing, gates, reset and invalid-access tests passed");
}
