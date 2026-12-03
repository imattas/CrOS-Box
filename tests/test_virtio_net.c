#include "virtio_net_pci.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define RAM 65536u
#define BAR 0xd3000000u
enum { RXD=0x1000,RXA=0x1100,RXU=0x1200,TXD=0x2000,TXA=0x2100,TXU=0x2200,BUF=0x3000 };
struct fixture {uint8_t ram[RAM];struct guest_memory mem;struct virtio_net_pci*d;bool up,irq,send_ok,deny_dma;unsigned sent;uint8_t packet[1600];size_t packet_n;};
static void put(uint8_t*p,uint64_t v,unsigned n){for(unsigned i=0;i<n;i++)p[i]=(uint8_t)(v>>(8*i));}
static uint64_t get(const uint8_t*p,unsigned n){uint64_t v=0;for(unsigned i=0;i<n;i++)v|=(uint64_t)p[i]<<(8*i);return v;}
static bool dma(void*c,uint64_t a,size_t n,bool w){struct fixture*f=c;(void)w;return !f->deny_dma&&a<=RAM&&n<=RAM-a;}
static bool place(void*c,uint64_t a,size_t n){(void)c;return a>=0xd0000000&&n==4096;}
static void irq(void*c,bool level){((struct fixture*)c)->irq=level;}
static bool link(void*c){return ((struct fixture*)c)->up;}
static bool send(void*c,const uint8_t*p,size_t n){struct fixture*f=c;f->sent++;if(!f->send_ok||n>sizeof f->packet)return false;memcpy(f->packet,p,n);f->packet_n=n;return true;}
static void desc(struct fixture*f,uint32_t table,unsigned i,uint64_t a,uint32_t n,uint16_t flags,uint16_t next){uint8_t*p=f->ram+table+16*i;put(p,a,8);put(p+8,n,4);put(p+12,flags,2);put(p+14,next,2);}
static void mmw(struct fixture*f,unsigned off,unsigned n,uint64_t v){if(!virtio_net_pci_mmio(f->d,BAR+off,n,true,&v)){fprintf(stderr,"MMIO write failed off=%x width=%u value=%llx\n",off,n,(unsigned long long)v);assert(0);}}
static uint64_t mmr(struct fixture*f,unsigned off,unsigned n){uint64_t v=0;assert(virtio_net_pci_mmio(f->d,BAR+off,n,false,&v));return v;}
static void queue(struct fixture*f,unsigned i,uint64_t base){mmw(f,22,2,i);mmw(f,24,2,2);mmw(f,32,8,base);mmw(f,40,8,base+0x100);mmw(f,48,8,base+0x200);mmw(f,28,2,1);}
static void init(struct fixture*f){memset(f,0,sizeof(*f));f->mem=(struct guest_memory){f->ram,sizeof f->ram};f->send_ok=true;f->up=true;const uint8_t mac[6]={2,0x43,0x52,0x4f,0x53,1};struct virtio_net_backend b={f,link,send};f->d=virtio_net_pci_create(f->mem,BAR,11,dma,place,irq,mac,&b,f);assert(f->d);assert(virtio_net_pci_write(f->d,4,2,6));
 mmw(f,20,1,1);mmw(f,20,1,3);mmw(f,0,4,0);mmw(f,8,4,0);mmw(f,12,4,(1u<<5)|(1u<<16));mmw(f,0,4,1);mmw(f,8,4,1);mmw(f,12,4,1);mmw(f,20,1,11);mmw(f,20,1,15);
 queue(f,0,RXD);queue(f,1,TXD);
}
static void test_backend_attach_failure_returns_null(void){uint8_t ram[RAM]={0};struct guest_memory mem={ram,sizeof ram};struct fixture f={0};f.mem=mem;const uint8_t mac[6]={2,0x43,0x52,0x4f,0x53,1};struct virtio_net_backend invalid={.context=&f,.link_up=link,.send=NULL};assert(virtio_net_pci_create(mem,BAR,11,dma,place,irq,mac,&invalid,&f)==NULL);}
static void destroy(struct fixture*f){virtio_net_pci_destroy(f->d);}
static void test_identity_and_valid_tx_rx_irq_ack(void){struct fixture f;init(&f);uint32_t id=0;assert(virtio_net_pci_read(f.d,0,4,&id)&&id==0x10411af4);assert(virtio_net_pci_read(f.d,8,4,&id)&&id==0x02000001);
 const uint8_t frame[14]={2,0,0,0,0,1,2,0,0,0,0,2,8,0};put(f.ram+BUF,0,12);memcpy(f.ram+BUF+12,frame,14);desc(&f,TXD,0,BUF,12,1,1);desc(&f,TXD,1,BUF+12,14,0,0);put(f.ram+TXA+4,0,2);put(f.ram+TXA+2,1,2);mmw(&f,0x102,2,1);assert(virtio_net_pci_poll_tx(f.d)==VIRTIO_NET_OK);assert(f.sent==1&&f.packet_n==14&&!memcmp(f.packet,frame,14));assert(get(f.ram+TXU+2,2)==1&&get(f.ram+TXU+8,4)==0);assert(f.irq);assert((mmr(&f,0x200,1)&1)&&!f.irq);
 desc(&f,RXD,0,BUF,128,2,0);put(f.ram+RXA+4,0,2);put(f.ram+RXA+2,1,2);assert(virtio_net_pci_receive(f.d,frame,sizeof frame)==VIRTIO_NET_OK);assert(get(f.ram+RXU+2,2)==1&&get(f.ram+RXU+8,4)==26);assert(get(f.ram+BUF+10,2)==1&&!memcmp(f.ram+BUF+12,frame,14));assert(f.irq);destroy(&f);}
static void test_mask_ack_rearm_and_boundaries(void){struct fixture f;init(&f);assert(virtio_net_pci_write(f.d,4,2,0x406));uint32_t command=0;assert(!virtio_net_pci_write(f.d,4,4,6));assert(!virtio_net_pci_write(f.d,5,2,6));assert(virtio_net_pci_read(f.d,4,2,&command)&&command==0x406);const uint8_t frame[14]={0};put(f.ram+BUF,0,12);memcpy(f.ram+BUF+12,frame,14);desc(&f,TXD,0,BUF,12,1,1);desc(&f,TXD,1,BUF+12,14,0,0);put(f.ram+TXA+4,0,2);put(f.ram+TXA+2,1,2);mmw(&f,0x102,2,1);assert(virtio_net_pci_poll_tx(f.d)==VIRTIO_NET_OK);assert(!f.irq&&get(f.ram+TXU+2,2)==1);assert(virtio_net_pci_write(f.d,4,2,6)&&f.irq);assert((mmr(&f,0x200,1)&1)&&!f.irq);assert(!virtio_net_pci_mmio(f.d,BAR+0x308,4,false,(uint64_t[1]){0}));assert(!virtio_net_pci_mmio(f.d,BAR+0x100,4,true,(uint64_t[1]){0}));
 /* Bad queue geometry is rejected by common transport before enable. */
 assert(virtio_net_pci_system_reset(f.d));assert(virtio_net_pci_write(f.d,4,2,6));mmw(&f,20,1,1);mmw(&f,20,1,3);mmw(&f,0,4,0);mmw(&f,8,4,0);mmw(&f,12,4,1u<<5);mmw(&f,0,4,1);mmw(&f,8,4,1);mmw(&f,12,4,1);mmw(&f,20,1,11);mmw(&f,20,1,15);mmw(&f,22,2,0);uint64_t v=3;assert(!virtio_net_pci_mmio(f.d,BAR+24,2,true,&v));destroy(&f);}
static void test_backend_failure_does_not_complete(void){struct fixture f;init(&f);f.send_ok=false;const uint8_t frame[14]={0};put(f.ram+BUF,0,12);memcpy(f.ram+BUF+12,frame,14);desc(&f,TXD,0,BUF,12,1,1);desc(&f,TXD,1,BUF+12,14,0,0);put(f.ram+TXA+4,0,2);put(f.ram+TXA+2,1,2);mmw(&f,0x102,2,1);assert(virtio_net_pci_poll_tx(f.d)==VIRTIO_NET_ERR_BACKEND);assert(get(f.ram+TXU+2,2)==0);destroy(&f);}
static void test_dma_failure_and_ring_wrap(void){struct fixture f;init(&f);uint8_t frame[14]={0};for(unsigned i=0;i<3;i++){uint32_t b=BUF+i*64;put(f.ram+b,0,12);memcpy(f.ram+b+12,frame,14);unsigned head=i&1,slot=i&1;desc(&f,TXD,head,b,12,1,(uint16_t)(head^1));desc(&f,TXD,head^1,b+12,14,0,0);put(f.ram+TXA+4+2*slot,head,2);put(f.ram+TXA+2,(uint16_t)(i+1),2);assert(virtio_net_pci_poll_tx(f.d)==VIRTIO_NET_OK);}assert(get(f.ram+TXU+2,2)==3);f.deny_dma=true;assert(virtio_net_pci_poll_tx(f.d)==VIRTIO_NET_ERR_DMA);assert(get(f.ram+TXU+2,2)==3);destroy(&f);}
int main(void){test_backend_attach_failure_returns_null();test_identity_and_valid_tx_rx_irq_ack();test_mask_ack_rearm_and_boundaries();test_backend_failure_does_not_complete();test_dma_failure_and_ring_wrap();puts("VirtIO-net PCI transport, queue DMA, TX/RX, IRQ mask/ack and failure tests passed");return 0;}
