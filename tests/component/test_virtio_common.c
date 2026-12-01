#include "virtio_common.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned char ram[65536],snapshot[65536];
static uint64_t denied=UINT64_MAX;
static bool allow(void *p,uint64_t a,size_t n,bool w) {
    (void)p;(void)w;return !(a<=denied && denied-a<n);
}
static void put(unsigned a,uint64_t v,unsigned n) {for(unsigned i=0;i<n;i++)ram[a+i]=(unsigned char)(v>>(8*i));}
static uint64_t rd(struct virtio_common *d,unsigned o,unsigned n) {
    uint64_t v=UINT64_MAX;assert(virtio_common_read(d,o,n,&v));return v;
}
static void wr(struct virtio_common *d,unsigned o,unsigned n,uint64_t v) {assert(virtio_common_write(d,o,n,v));}
static void negotiate(struct virtio_common *d) {
    wr(d,20,1,1);wr(d,20,1,3);wr(d,8,4,1);wr(d,12,4,1);wr(d,20,1,11);
    assert(rd(d,20,1)==11);
}
static void queue(struct virtio_common *d,unsigned i,unsigned base) {
    wr(d,22,2,i);wr(d,24,2,8);
    wr(d,32,4,base);wr(d,36,4,0);wr(d,40,4,base+512);wr(d,44,4,0);
    wr(d,48,4,base+1024);wr(d,52,4,0);wr(d,28,2,1);
}
static void offer(unsigned base,unsigned seq,unsigned buffer) {
    put(base,buffer,8);put(base+8,4,4);put(base+12,1,2);put(base+14,1,2);
    put(base+16,buffer+16,8);put(base+24,4,4);put(base+28,2,2);
    memcpy(ram+buffer,"TEST",4);put(base+516+2*((seq-1)%8),0,2);put(base+514,seq,2);
}
int main(void) {
    struct virtio_common *d=virtio_common_create((struct guest_memory){ram,sizeof(ram)},allow,NULL);
    assert(d && rd(d,20,1)==0 && rd(d,18,2)==2 && rd(d,24,2)==256);
    assert(rd(d,16,2)==65535 && rd(d,26,2)==65535);
    assert(rd(d,4,4)==0);wr(d,0,4,1);assert(rd(d,4,4)==1);
    wr(d,0,4,99);assert(rd(d,4,4)==0);
    uint64_t out=123;
    assert(!virtio_common_read(d,20,2,&out) && out==123);
    assert(!virtio_common_read(d,56,4,&out));
    assert(!virtio_common_read(d,0,4,(uint64_t *)(ram+100)));
    assert(!virtio_common_write(d,4,4,1));assert(!virtio_common_write(d,20,1,256));
    assert(!virtio_common_write(d,20,1,4));assert(!virtio_common_notify(d,0,2,0));
    wr(d,20,1,1);wr(d,20,1,3);wr(d,20,1,11);assert(rd(d,20,1)==3); /* VERSION_1 missing */
    wr(d,8,4,0);wr(d,12,4,1);wr(d,8,4,1);wr(d,12,4,1);
    wr(d,20,1,11);assert(rd(d,20,1)==3); /* unoffered feature */
    wr(d,20,1,0);negotiate(d);
    assert(!virtio_common_write(d,12,4,0)); /* feature acceptance frozen */
    assert(!virtio_common_write(d,20,1,3)); /* cannot clear status bits */
    wr(d,22,2,2);assert(rd(d,24,2)==0);assert(!virtio_common_write(d,24,2,8));
    wr(d,22,2,0);assert(!virtio_common_write(d,24,2,3));
    assert(!virtio_common_write(d,28,2,0));
    assert(!virtio_common_write(d,28,2,1)); /* zero/overlapping ring addresses */
    wr(d,32,4,0);wr(d,36,4,1);wr(d,40,8,512);wr(d,48,8,1024);
    assert(rd(d,32,8)==UINT64_C(0x100000000) && rd(d,36,4)==1);
    assert(!virtio_common_write(d,28,2,1)); /* address exceeds actual RAM */
    queue(d,0,0);queue(d,1,2048);assert(rd(d,30,2)==1);
    assert(!virtio_common_write(d,32,4,4096)); /* active queue immutable */
    assert(!virtio_common_notify(d,2,2,1)); /* not DRIVER_OK */
    wr(d,20,1,15);
    assert(virtio_common_notify(d,2,2,1));
    assert(!virtio_common_notify(d,2,2,0));assert(!virtio_common_notify(d,0,4,0));
    char request[4];size_t nr=0,nw=0;uint8_t isr=0;
    offer(0,1,8192);offer(2048,1,9000);
    assert(virtio_common_take(d,0,false,request,4,&nr,&nw)==-1);
    assert(virtio_common_take(d,0,true,request,4,&nr,&nw)==1 && nr==4 && nw==4);
    assert(!memcmp(request,"TEST",4) && !virtio_common_irq(d,false));
    memcpy(snapshot,ram,sizeof(ram));denied=8208;
    assert(!virtio_common_finish(d,0,true,"DONE",4));
    assert(!memcmp(snapshot,ram,sizeof(ram)) && !virtio_common_irq(d,false));denied=UINT64_MAX;
    assert(!virtio_common_finish(d,0,false,"DONE",4));
    assert(virtio_common_finish(d,0,true,"DONE",4));
    assert(!memcmp(ram+8208,"DONE",4));assert(virtio_common_irq(d,false));
    assert(!virtio_common_irq(d,true));assert(virtio_common_irq(d,false));
    assert(!virtio_common_isr_read(d,2,&isr));assert(virtio_common_irq(d,false));
    assert(virtio_common_isr_read(d,1,&isr) && isr==1 && !virtio_common_irq(d,false));
    assert(virtio_common_isr_read(d,1,&isr) && isr==0);
    put(2560,1,2); /* suppress cursor queue interrupt */
    assert(virtio_common_take(d,1,true,request,4,&nr,&nw)==1);
    assert(virtio_common_finish(d,1,true,"CURS",4));assert(!virtio_common_irq(d,false));
    /* Both queue causes coalesce into ISR bit0; acknowledgement permits rearm. */
    put(2560,0,2);offer(2048,2,9000);
    assert(virtio_common_take(d,1,true,request,4,&nr,&nw)==1);
    assert(virtio_common_finish(d,1,true,"CUR2",4));assert(virtio_common_irq(d,false));
    offer(0,2,8192);assert(virtio_common_take(d,0,true,request,4,&nr,&nw)==1);
    assert(virtio_common_finish(d,0,true,"NEXT",4) && virtio_common_irq(d,false));
    assert(!virtio_common_isr_read(d,1,ram+100) && virtio_common_irq(d,false));
    assert(virtio_common_isr_read(d,1,&isr) && isr==1 && !virtio_common_irq(d,false));
    offer(2048,3,9000);assert(virtio_common_take(d,1,true,request,4,&nr,&nw)==1);
    assert(virtio_common_finish(d,1,true,"CUR3",4) && virtio_common_irq(d,false));
    /* Pending reset cancels transport work; no fabricated completion. */
    offer(0,3,8192);assert(virtio_common_take(d,0,true,request,4,&nr,&nw)==1);
    memcpy(snapshot,ram,sizeof(ram));wr(d,20,1,0);
    assert(!memcmp(snapshot,ram,sizeof(ram)) && !virtio_common_irq(d,false));
    assert(rd(d,28,2)==0 && rd(d,24,2)==256 && rd(d,20,1)==0);
    assert(!virtio_common_finish(d,0,true,"FAIL",4));
    negotiate(d);memset(ram,0,sizeof(ram));queue(d,0,0);
    /* Other queue's metadata must not overlap or be used as payload. */
    wr(d,22,2,1);wr(d,24,2,8);wr(d,32,8,0);wr(d,40,8,4096);wr(d,48,8,4608);
    assert(!virtio_common_write(d,28,2,1));queue(d,1,2048);wr(d,20,1,15);
    offer(0,1,8192);put(16,3072,8); /* response would overwrite queue1 used ring */
    assert(virtio_common_take(d,0,true,request,4,&nr,&nw)==-1);
    wr(d,20,1,143);assert(virtio_common_take(d,0,true,request,4,&nr,&nw)==-1);
    assert(!virtio_common_notify(d,0,2,0));wr(d,20,1,0);
    assert(rd(d,20,1)==0);virtio_common_destroy(d);
    puts("VirtIO common negotiation, two queues, DMA gates, ISR acknowledgement and reset passed");
}
