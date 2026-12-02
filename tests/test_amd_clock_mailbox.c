#include "amd_clock_mailbox.h"
#include "amd_gpu_regs.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Synthetic clock backend; these rates are not a Gumboz clock profile. */
struct clocks { uint32_t disp,ref;unsigned calls;bool reject; };
static bool apply(void *ctx,uint32_t message,uint32_t requested,uint32_t *actual) {
    struct clocks *c=ctx;
    if(c->reject){*actual=123;return false;}
    *actual=requested/10*10;
    if(message==4)c->disp=*actual;else if(message==5)c->ref=*actual;else return false;
    c->calls++;return true;
}
int main(void) {
    struct clocks c={0};struct amd_clock_mailbox m;
    assert(amd_clock_mailbox_init(&m,&c,apply));
    uint32_t v=99;
    assert(!amd_clock_mailbox_read(&m,0x58a6c,&v) && v==99);
    assert(!amd_clock_mailbox_write(&m,0x58a0c,4));
    assert(amd_clock_mailbox_write(&m,0x58a6c,0));
    assert(amd_clock_mailbox_read(&m,0x58a6c,&v) && v==0);
    assert(!amd_clock_mailbox_write(&m,0x58a0c,4));
    assert(amd_clock_mailbox_write(&m,0x58a4c,657));
    assert(amd_clock_mailbox_write(&m,0x58a0c,4));
    assert(c.disp==650 && c.calls==1);
    assert(amd_clock_mailbox_read(&m,0x58a6c,&v) && v==1);
    assert(amd_clock_mailbox_read(&m,0x58a4c,&v) && v==650);
    assert(!amd_clock_mailbox_write(&m,0x58a0c,4) && c.calls==1);
    assert(amd_clock_mailbox_write(&m,0x58a6c,0));
    assert(!amd_clock_mailbox_write(&m,0x58a0c,5)); /* Fresh transaction parameter required. */
    assert(amd_clock_mailbox_write(&m,0x58a4c,601));
    struct amd_clock_mailbox before=m;struct clocks old=c;
    assert(!amd_clock_mailbox_write(&m,0x58a0c,6));
    assert(!amd_clock_mailbox_write(&m,0x58a6c,1)); /* Guest cannot manufacture success. */
    assert(!amd_clock_mailbox_write(&m,0x58a4d,1));
    v=99;assert(!amd_clock_mailbox_read(&m,0x58a0c,&v) && v==99);
    assert(!memcmp(&m,&before,sizeof m) && !memcmp(&c,&old,sizeof c));
    c.reject=true;
    assert(!amd_clock_mailbox_write(&m,0x58a0c,5));
    assert(!memcmp(&m,&before,sizeof m));
    assert(c.ref==0 && c.calls==1);
    c.reject=false;
    /* The original INDEX/DATA path reaches the exact same mailbox. */
    struct amd_gpu_regs regs;
    assert(amd_gpu_regs_init(&regs,0x80000,&m,amd_clock_mailbox_read,amd_clock_mailbox_write));
    assert(amd_gpu_regs_write(&regs,0,4,0x58a0c));
    assert(amd_gpu_regs_write(&regs,4,4,5));
    assert(c.ref==600 && c.calls==2);
    assert(amd_gpu_regs_write(&regs,0,4,0x58a6c));
    assert(amd_gpu_regs_read(&regs,4,4,&v) && v==1);
    assert(amd_gpu_regs_write(&regs,0,4,0x58a4c));
    assert(amd_gpu_regs_read(&regs,4,4,&v) && v==600);
    assert(amd_clock_mailbox_init(&m,NULL,NULL));
    v=99;assert(!amd_clock_mailbox_read(&m,0x58a4c,&v) && v==99);
    assert(amd_clock_mailbox_write(&m,0x58a6c,0));
    assert(amd_clock_mailbox_write(&m,0x58a4c,600));
    assert(!amd_clock_mailbox_write(&m,0x58a0c,5));
    assert(amd_clock_mailbox_read(&m,0x58a6c,&v) && v==0);
    puts("AMD clock mailbox tests passed");return 0;
}
