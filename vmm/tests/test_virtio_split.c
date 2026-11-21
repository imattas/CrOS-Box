#include "virtio_split.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned char ram[131072], saved[131072];
static uint64_t denied = UINT64_MAX;
static unsigned applied;
static bool apply_ok;
static bool apply(void *ctx) {
    (void)ctx;assert(ram[1026]==0 && ram[6000]==0);applied++;return apply_ok;
}
static bool allow(void *ctx,uint64_t a,size_t n,bool write) {
    (void)ctx; (void)write;
    return !(a<=denied && denied-a<n);
}
static void put(unsigned a,uint64_t v,unsigned n) {
    for(unsigned i=0;i<n;i++) ram[a+i]=(unsigned char)(v>>(i*8));
}
static unsigned get(unsigned a,unsigned n) {
    unsigned v=0; for(unsigned i=0;i<n;i++) v|=(unsigned)ram[a+i]<<(i*8); return v;
}
static void desc(unsigned i,uint64_t a,unsigned n,unsigned f,unsigned next) {
    put(i*16,a,8);put(i*16+8,n,4);put(i*16+12,f,2);put(i*16+14,next,2);
}
static struct virtio_split *fresh(void) {
    memset(ram,0,sizeof(ram));denied=UINT64_MAX;
    struct virtio_split *q=virtio_split_create((struct guest_memory){ram,sizeof(ram)},8,0,512,1024,allow,NULL);
    assert(q);return q;
}
static void offer(unsigned seq) {put(516+((seq-1)%8)*2,0,2);put(514,(uint16_t)seq,2);}
int main(void) {
    struct virtio_split *q=fresh();char request[16];size_t nr=99,nw=99;bool irq=false;
    assert(virtio_split_take(q,request,sizeof(request),&nr,&nw)==0 && nr==99);
    desc(0,4096,2,1,1);desc(1,5000,2,1,2);
    desc(2,6000,1,3,3);desc(3,7000,4,2,0);
    memcpy(ram+4096,"AB",2);memcpy(ram+5000,"CD",2);offer(1);
    assert(virtio_split_take(q,request,sizeof(request),&nr,&nw)==1);
    assert(nr==4 && nw==5 && !memcmp(request,"ABCD",4));
    assert(virtio_split_take(q,request,sizeof(request),&nr,&nw)==-1);
    memcpy(saved,ram,sizeof(ram));denied=7000;
    assert(!virtio_split_finish_apply(q,"xyz",3,&irq,apply,NULL) && !applied);
    assert(!virtio_split_finish(q,"xyz",3,&irq));assert(!memcmp(saved,ram,sizeof(ram)));
    denied=UINT64_MAX;
    assert(!virtio_split_finish_apply(q,"xyz",3,&irq,apply,NULL) && applied==1);
    assert(!memcmp(saved,ram,sizeof(ram)));apply_ok=true;
    assert(!virtio_split_finish(q,"toolong",6,&irq));
    assert(virtio_split_finish_apply(q,"xyz",3,&irq,apply,NULL) && irq && applied==2);
    assert(ram[6000]=='x' && !memcmp(ram+7000,"yz",2) && ram[7002]==0);
    assert(get(1026,2)==1 && get(1028,4)==0 && get(1032,4)==3);
    assert(!virtio_split_finish(q,NULL,0,&irq));
    /* Real index rollover and repeated completions, including NO_INTERRUPT. */
    desc(0,4096,0,0,0);
    for(unsigned seq=2;seq<=65538;seq++) {
        offer(seq);put(512,seq&1,2);
        assert(virtio_split_take(q,request,sizeof(request),&nr,&nw)==1 && nr==0 && nw==0);
        assert(virtio_split_finish(q,NULL,0,&irq));assert(irq==!(seq&1));
        assert(get(1026,2)==(uint16_t)seq);
    }
    virtio_split_destroy(q);
    /* Recreate after quiescence starts device indices afresh, no RAM reset. */
    q=fresh();desc(0,4096,1,1,0);offer(1);memcpy(saved,ram,sizeof(ram));
    assert(virtio_split_take(q,request,sizeof(request),&nr,&nw)==-1); /* cycle */
    assert(!memcmp(saved,ram,sizeof(ram)));
    desc(0,4096,1,1,8);assert(virtio_split_take(q,request,16,&nr,&nw)==-1);
    desc(0,4096,1,4,0);assert(virtio_split_take(q,request,16,&nr,&nw)==-1); /* indirect */
    desc(0,sizeof(ram),1,0,0);assert(virtio_split_take(q,request,16,&nr,&nw)==-1);
    desc(0,UINT64_MAX,4,0,0);assert(virtio_split_take(q,request,16,&nr,&nw)==-1);
    desc(0,512,1,0,0);assert(virtio_split_take(q,request,16,&nr,&nw)==-1); /* metadata overlap */
    desc(0,4096,1,3,1);desc(1,5000,1,0,0);
    assert(virtio_split_take(q,request,16,&nr,&nw)==-1); /* read after write */
    desc(0,4096,1,0,0);denied=4096;
    assert(virtio_split_take(q,request,16,&nr,&nw)==-1);denied=UINT64_MAX;
    assert(virtio_split_take(q,ram+8000,16,&nr,&nw)==-1);
    assert(virtio_split_take(q,request,16,&nr,&nr)==-1);
    put(514,9,2);assert(virtio_split_take(q,request,16,&nr,&nw)==-1); /* overrun */
    put(514,1,2);assert(virtio_split_take(q,request,0,&nr,&nw)==-1);
    assert(virtio_split_take(q,request,16,&nr,&nw)==1);
    assert(!virtio_split_finish(q,NULL,0,(bool *)(ram+8000)));
    assert(virtio_split_finish(q,NULL,0,&irq));virtio_split_destroy(q);
    q=fresh();desc(5,sizeof(ram)-1,1,3,6);desc(6,6000,2,2,0);
    put(516,5,2);put(514,1,2);
    assert(virtio_split_take(q,NULL,0,&nr,&nw)==1 && nr==0 && nw==3);
    memcpy(saved,ram,sizeof(ram));denied=1026;irq=false;
    assert(!virtio_split_finish(q,"123",3,&irq));
    assert(!memcmp(saved,ram,sizeof(ram)) && !irq);
    denied=UINT64_MAX;
    assert(virtio_split_finish(q,"123",3,&irq));
    assert(get(1028,4)==5 && ram[sizeof(ram)-1]=='1' && !memcmp(ram+6000,"23",2));
    memcpy(saved,ram,sizeof(ram));virtio_split_destroy(q);
    assert(!memcmp(saved,ram,sizeof(ram))); /* destroy has no guest memory effects */
    q=fresh();desc(0,4096,65537,0,0);offer(1);
    assert(virtio_split_take(q,request,16,&nr,&nw)==-1); /* bounded message */
    desc(0,4096,1,8,0);assert(virtio_split_take(q,request,16,&nr,&nw)==-1);
    desc(0,4096,1,0,0);put(512,2,2);
    assert(virtio_split_take(q,request,16,&nr,&nw)==-1);put(512,0,2);
    memset(request,0x5a,sizeof(request));nr=91;nw=92;denied=514;
    assert(virtio_split_take(q,request,16,&nr,&nw)==-1);
    assert(nr==91 && nw==92 && request[0]==0x5a);denied=UINT64_MAX;
    virtio_split_destroy(q);
    struct guest_memory m={ram,sizeof(ram)};
    assert(!virtio_split_create(m,3,0,512,1024,allow,NULL));
    assert(!virtio_split_create(m,8,1,512,1024,allow,NULL));
    assert(!virtio_split_create(m,8,0,513,1024,allow,NULL));
    assert(!virtio_split_create(m,8,0,512,1026,allow,NULL));
    assert(!virtio_split_create(m,8,0,64,1024,allow,NULL));
    assert(!virtio_split_create(m,8,0,512,sizeof(ram),allow,NULL));
    assert(!virtio_split_create(m,8,0,512,1024,NULL,NULL));
    puts("VirtIO split queue DMA, publication, masking, wrap and rejection tests passed");
}
