#include "amd_stoney_pci.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct memory { uint8_t b[0x10000]; unsigned interrupts; };
static bool dma_read(void *ctx,uint64_t a,void *out,size_t n)
{ struct memory *m=ctx;if(a>=sizeof m->b||n>sizeof m->b-a)return false;memcpy(out,m->b+a,n);return true; }
static bool dma_write(void *ctx,uint64_t a,const void *in,size_t n)
{ struct memory *m=ctx;if(a>=sizeof m->b||n>sizeof m->b-a)return false;memcpy(m->b+a,in,n);return true; }
static void put32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}
static bool deliver(void *ctx){struct memory *m=ctx;m->interrupts++;return true;}
static bool pcie_read(void *ctx,uint32_t index,uint32_t *value)
{ uint32_t *seen=ctx; *seen=index; if(index!=0xc0014044) return false; *value=0x00000a00; return true; }
static bool pcie_write(void *ctx,uint32_t index,uint32_t value)
{ (void)ctx; (void)index; (void)value; return false; }
struct smu_state { unsigned calls; uint32_t index, indexed; };
static bool smu_notify(void *ctx,uint32_t message,uint32_t argument,uint32_t *response)
{ struct smu_state *s=ctx; if(message!=0x12 || argument!=0x55)return false;
  s->calls++; *response=0x1234; return true; }
static bool smu_index_read(void *ctx,uint32_t index,uint32_t *value)
{ struct smu_state *s=ctx; if(index!=s->index)return false; *value=s->indexed; return true; }
static bool smu_index_write(void *ctx,uint32_t index,uint32_t value)
{ struct smu_state *s=ctx; if(index!=s->index)return false; s->indexed=value; return true; }
int main(void){struct amd_stoney_pci d;assert(amd_stoney_pci_init(&d));uint32_t v=0;
 assert(amd_stoney_pci_config_read(&d,0,4,&v)&&v==0x98e41002);
 assert(amd_stoney_pci_config_read(&d,0x10,4,&v)&&v==0xe000000c);
 assert(amd_stoney_pci_config_read(&d,0x18,4,&v)&&v==0xf000000c);
 assert(amd_stoney_pci_config_read(&d,0x20,4,&v)&&v==0x3001);
 assert(amd_stoney_pci_config_read(&d,0x24,4,&v)&&v==0xf0d00000);
 assert(amd_stoney_pci_config_write(&d,4,2,3));assert(d.command==3);assert(amd_stoney_pci_mmio_contains(&d,0xe0000000,4096));
 assert(!amd_stoney_pci_config_write(&d,4,2,8));
 assert(amd_stoney_pci_mmio_write(&d,0xf0d00000+AMD_STONEY_PCIE_INDEX2,4,0xc0014044));
 assert(d.pcie_index==0xc0014044);
 assert(!amd_stoney_pci_mmio_read(&d,0xf0d00000+AMD_STONEY_PCIE_DATA2,4,&v));
 assert(!amd_stoney_pci_mmio_write(&d,0xf0d00000+AMD_STONEY_PCIE_INDEX2,2,0));
 uint32_t seen=0; assert(amd_stoney_pci_bind_pcie_backend(&d,&seen,pcie_read,pcie_write));
 assert(amd_stoney_pci_mmio_read(&d,0xf0d00000+AMD_STONEY_PCIE_DATA2,4,&v)&&v==0xa00&&seen==0xc0014044);
 assert(!amd_stoney_pci_bind_pcie_backend(&d,NULL,pcie_read,NULL));
 assert(amd_stoney_pci_config_write(&d,0x20,4,0xffffffffU));
 assert(amd_stoney_pci_config_read(&d,0x20,4,&v)&&v==0xffffff01U);
 assert(amd_stoney_pci_config_write(&d,0x20,4,0x3001));
 assert(amd_stoney_pci_config_read(&d,0x20,4,&v)&&v==0x3001U);
 assert(!amd_stoney_pci_mmio_read(&d,0xf0d00000+AMD_STONEY_SMC_RESPONSE,4,&v));
 struct smu_state smu={0,0x123,0x456};
 assert(amd_stoney_pci_bind_smu(&d,&smu,smu_notify));
 assert(amd_stoney_pci_mmio_write(&d,0xf0d00000+AMD_STONEY_SMC_MSG_ARG0,4,0x55));
 assert(amd_stoney_pci_mmio_write(&d,0xf0d00000+AMD_STONEY_SMC_MESSAGE,4,0x12));
 assert(amd_stoney_pci_mmio_read(&d,0xf0d00000+AMD_STONEY_SMC_RESPONSE,4,&v)&&v==0x1234&&smu.calls==1);
 assert(amd_stoney_pci_bind_smu_index(&d,&smu,smu_index_read,smu_index_write));
 assert(amd_stoney_pci_mmio_write(&d,0xf0d00000+AMD_STONEY_SMC_IND_INDEX,4,0x123));
 assert(amd_stoney_pci_mmio_read(&d,0xf0d00000+AMD_STONEY_SMC_IND_DATA,4,&v)&&v==0x456);
 assert(amd_stoney_pci_mmio_write(&d,0xf0d00000+AMD_STONEY_SMC_IND_DATA,4,0x789)&&smu.indexed==0x789);
 assert(amd_stoney_pci_mmio_read(&d,0xf0000000+0x00c3*4,4,&v)&&v==512);
 assert(amd_stoney_pci_mmio_write(&d,0xf0000000+0x00ff*4,4,0xffffffff));
 assert(amd_stoney_pci_mmio_read(&d,0xf0000000+0x00ff*4,4,&v)&&v==3);
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x1a00*4,4,1));
 assert(amd_stoney_pci_mmio_read(&d,0xe0000000+0x1a00*4,4,&v)&&v==1);
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x1c*4,4,3));
 assert(amd_stoney_pci_mmio_read(&d,0xe0000000+0x1c*4,4,&v)&&v==3);
 assert(!amd_stoney_pci_mmio_write(&d,0xe0000000+0x1c*4,4,4));
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x80*4,4,0x00040001));
 assert(amd_stoney_pci_mmio_read(&d,0xe0000000+0x80*4,4,&v)&&v==0x00040001);
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x83*4,4,0x12345678));
 assert(amd_stoney_pci_mmio_read(&d,0xe0000000+0x83*4,4,&v)&&v==0x12345678);
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x85*4,4,0x87654321));
 assert(amd_stoney_pci_mmio_read(&d,0xe0000000+0x85*4,4,&v)&&v==0x87654321);
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x81*4,4,0x00abc000));
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x82*4,4,0x00000012));
 assert(amd_stoney_pci_mmio_read(&d,0xe0000000+0x81*4,4,&v)&&v==0x00abc000);
 assert(amd_stoney_pci_mmio_read(&d,0xe0000000+0x82*4,4,&v)&&v==0x12);
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x88*4,4,0x00000034));
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x89*4,4,0x00def000));
 assert(!amd_stoney_pci_mmio_write(&d,0xe0000000+0x89*4,4,1));
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x8a*4,4,0x00000111));
 assert(amd_stoney_pci_mmio_read(&d,0xe0000000+0x8a*4,4,&v)&&v==0x00000111);
 assert(!amd_stoney_pci_mmio_write(&d,0xe0000000+0x8a*4,4,0x80000000));
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x1a01*4,4,0x81234567));
 assert(amd_stoney_pci_mmio_read(&d,0xe0000000+0x1a01*4,4,&v)&&v==0x81234567);
 assert(!amd_stoney_pci_mmio_read(&d,0xf0000000+0x000f*4,4,&v));
 assert(!amd_stoney_pci_mmio_read(&d,0xe0000000,4,&v));
 assert(!amd_stoney_pci_mmio_contains(&d,0xe0000000,0x10000001));
 /* Once an owner supplies guest RAM, a ring-pointer write performs the real
  * source-backed SDMA operation.  TRAP remains rejected without IH routing. */
 struct memory m={0};const uint32_t copy[]={2,0x2000,0,0,0xdeadbeef};
 for(unsigned i=0;i<5;i++)put32(m.b+0x1000+4*i,copy[i]);
 assert(amd_stoney_pci_bind_dma(&d,&m,dma_read,dma_write));
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x81*4,4,0x10));
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x80*4,4,1|(6<<1)|0x1000));
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x89*4,4,0x3000));
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x85*4,4,20<<2));
 assert(m.b[0x2000]==0xef&&m.b[0x2003]==0xde&&m.b[0x3000]==20);
 memset(m.b,0,sizeof m.b);put32(m.b+0x1000,6);put32(m.b+0x1004,0x77);
 assert(!amd_stoney_pci_mmio_write(&d,0xe0000000+0x85*4,4,8<<2));
 /* Explicit IH binding turns the same ring TRAP into ordered vector DMA and
  * delivery. The event metadata and ring geometry are owner supplied. */
 memset(m.b,0,sizeof m.b);put32(m.b+0x1000,6);put32(m.b+0x1004,0x77);
 struct amd_ih_event event={0};
 assert(amd_stoney_pci_bind_dma(&d,&m,dma_read,dma_write));
 assert(amd_stoney_pci_bind_ih(&d,0x4000,256,0x5000,0,0,&event,0,
                               dma_write,deliver));
 assert(amd_stoney_pci_configure_ih(&d,true,true,true,true)==AMD_IH_CONTROL_OK);
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x1c*4,4,1));
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x81*4,4,0x10));
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x80*4,4,1|(6<<1)));
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x85*4,4,8<<2));
 assert(m.interrupts==1&&m.b[0x4001]==0xe0&&m.b[0x5000]==32);
 assert(amd_ih_controller_ack(&d.ih_controller,d.ih_controller.transport.wptr)==AMD_IH_CONTROL_OK);
 puts("Stoney PCI/NBIO identity, BAR geometry, documented MMIO and bounds passed");return 0;}
