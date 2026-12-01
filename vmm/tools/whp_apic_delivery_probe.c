/* Standalone decoded fixed/physical/edge MSI delivery experiment. No PCI
 * capability, device event source, disk or original guest. External timeout. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <assert.h>
#include "msi_message.h"
#ifdef TEST_IH_TRANSPORT
#include "amd_ih_transport.h"
#include "amd_sdma.h"
#ifdef TEST_IH_CONTROLLER
#include "amd_ih_controller.h"
#include "amd_sdma_ih_bridge.h"
#include "amd_sdma_queue.h"
#endif
struct ih_fixture {
    uint8_t *ram;WHV_PARTITION_HANDLE partition;WHV_INTERRUPT_CONTROL request;
    struct amd_ih_transport transport;uint8_t event[32];unsigned delivered;
#ifdef TEST_IH_CONTROLLER
    struct amd_ih_controller controller;
    struct amd_sdma_ih_bridge bridge;
    bool fail_fence;
#endif
};
static bool ih_write(void *ctx,uint64_t a,const void *p,size_t n) {
    struct ih_fixture *f=ctx;if(a>=0x10000 || n>0x10000-a)return false;
#ifdef TEST_IH_CONTROLLER
    if(f->fail_fence && a==0x7500)return false;
#endif
    memcpy(f->ram+a,p,n);return true;
}
static bool ih_read(void *ctx,uint64_t a,void *p,size_t n) {
    struct ih_fixture *f=ctx;if(a>=0x10000 || n>0x10000-a)return false;
    memcpy(p,f->ram+a,n);return true;
}
static bool ih_deliver(void *ctx) {
    struct ih_fixture *f=ctx;uint32_t published;memcpy(&published,f->ram+0x7400,4);
    if(published!=(f->delivered+1)*32 ||
       memcmp(f->ram+0x7200+f->delivered*32,f->event,32))return false;
#ifdef TEST_IH_CONTROLLER
    uint32_t fence;memcpy(&fence,f->ram+0x7500,4);
    if(fence!=f->delivered+1)return false;
#endif
    if(FAILED(WHvRequestInterrupt(f->partition,&f->request,sizeof f->request)))return false;
    f->delivered++;return true;
}
static bool ih_trap(void *ctx,uint32_t context) {
    struct ih_fixture *f=ctx;
#ifdef TEST_IH_CONTROLLER
    return !context && amd_sdma_ih_bridge_trap(&f->bridge,context);
#else
    return !context && amd_ih_transport_publish(&f->transport,f->event,true)==AMD_IH_OK;
#endif
}
#endif

struct code { uint8_t *p;unsigned n; };
static void byte(struct code *c,uint8_t x){assert(c->n<0x800);c->p[c->n++]=x;}
static void dword(struct code *c,uint32_t x){for(unsigned i=0;i<4;i++)byte(c,(uint8_t)(x>>(8*i)));}
static void store(struct code *c,uint32_t a,uint32_t x){byte(c,0xc7);byte(c,5);dword(c,a);dword(c,x);}
static void copy(struct code *c,uint32_t a,uint32_t b){byte(c,0xa1);dword(c,a);byte(c,0xa3);dword(c,b);}
static unsigned marker(struct code *c,uint8_t x){byte(c,0xb0);byte(c,x);unsigned rip=0x1000+c->n;byte(c,0xe6);byte(c,0x80);return rip;}
static void wait_count(struct code *c,uint8_t x){
    /* CMP DWORD [7000h],imm8; JNE to CMP. Host timeout bounds a failed delivery. */
    byte(c,0x83);byte(c,0x3d);dword(c,0x7000);byte(c,x);byte(c,0x75);byte(c,0xf7);
}
static uint32_t read32(const uint8_t *p){uint32_t x;memcpy(&x,p,4);return x;}
#define CHECK(call) do{HRESULT hr=(call);if(FAILED(hr)){fprintf(stderr,"%s: %08lx\n",#call,(unsigned long)hr);goto done;}}while(0)
int main(int argc,char **argv){
    setvbuf(stdout,NULL,_IONBF,0);
    bool no_eoi=argc==2 && !strcmp(argv[1],"--no-eoi");
#ifdef TEST_IH_CONTROLLER
    bool no_ih_ack=argc==2 && !strcmp(argv[1],"--no-ih-ack");
    bool fail_fence=argc==2 && !strcmp(argv[1],"--fail-fence");
    if(argc!=1 && !no_eoi && !no_ih_ack && !fail_fence)return 2;
#else
    if(argc!=1 && !no_eoi){fputs("Usage: whp-apic-delivery-probe [--no-eoi]\n",stderr);return 2;}
#endif
    int result=1;WHV_PARTITION_HANDLE partition=NULL;bool vp=false;
    uint8_t *ram=VirtualAlloc(NULL,0x10000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!ram)return 1;
    struct code c={ram+0x1000,0};
    store(&c,0xfee000f0,0x1ff); /* Software-enable APIC, spurious vector FFh. */
    store(&c,0xfee00080,0); /* TPR: accept vector 40h. */
    copy(&c,0xfee00020,0x7008); /* Observe destination ID, do not invent it. */
    unsigned markers[3];markers[0]=marker(&c,1);
    copy(&c,0x7000,0x7004); /* IF still clear despite queued request. */
    byte(&c,0xfb);byte(&c,0x90);wait_count(&c,1);
    markers[1]=marker(&c,2);wait_count(&c,2);
    byte(&c,0xfa);markers[2]=marker(&c,3);byte(&c,0xf4);
    struct code handler={ram+0x1800,0};byte(&handler,0x60);
#ifdef TEST_IH_TRANSPORT
    copy(&handler,0x7400,0x7010); /* ISR observes published IH WPTR. */
#ifdef TEST_IH_CONTROLLER
    byte(&handler,0xe7);byte(&handler,0x84); /* OUT imm8,EAX: guest RPTR acknowledgement. */
    copy(&handler,0x7500,0x7014); /* Observe the real preceding SDMA fence. */
#endif
#endif
    byte(&handler,0xff);byte(&handler,5);dword(&handler,0x7000);
    if(!no_eoi)store(&handler,0xfee000b0,0); /* Negative control leaves ISR active. */
    byte(&handler,0x61);byte(&handler,0xcf);
    const uint64_t gdt[]={0,UINT64_C(0x00cf9b000000ffff),UINT64_C(0x00cf93000000ffff)};
    const uint64_t gate=UINT64_C(0x00008e0000081800);
    memcpy(ram+0x2000,gdt,sizeof gdt);memcpy(ram+0x3000+0x40*8,&gate,8);
    CHECK(WHvCreatePartition(&partition));UINT32 count=1;
    CHECK(WHvSetPartitionProperty(partition,WHvPartitionPropertyCodeProcessorCount,&count,sizeof count));
    WHV_X64_LOCAL_APIC_EMULATION_MODE mode=WHvX64LocalApicEmulationModeXApic;
    CHECK(WHvSetPartitionProperty(partition,WHvPartitionPropertyCodeLocalApicEmulationMode,&mode,sizeof mode));
    CHECK(WHvSetupPartition(partition));
    CHECK(WHvMapGpaRange(partition,ram,0,0x10000,WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagWrite|WHvMapGpaRangeFlagExecute));
    CHECK(WHvCreateVirtualProcessor(partition,0,0));vp=true;
    WHV_REGISTER_NAME names[]={WHvX64RegisterCs,WHvX64RegisterDs,WHvX64RegisterEs,
        WHvX64RegisterSs,WHvX64RegisterCr0,WHvX64RegisterRip,WHvX64RegisterRflags,
        WHvX64RegisterGdtr,WHvX64RegisterIdtr,WHvX64RegisterRsp,WHvX64RegisterApicBase};
    WHV_REGISTER_VALUE v[11]={0};
    v[0].Segment.Selector=8;v[0].Segment.Limit=0xffffffff;v[0].Segment.Attributes=0xc09b;
    v[1].Segment.Selector=16;v[1].Segment.Limit=0xffffffff;v[1].Segment.Attributes=0xc093;
    v[2]=v[3]=v[1];v[4].Reg64=0x11;v[5].Reg64=0x1000;v[6].Reg64=2;
    v[7].Table.Base=0x2000;v[7].Table.Limit=sizeof gdt-1;
    v[8].Table.Base=0x3000;v[8].Table.Limit=0x7ff;v[9].Reg64=0xf000;v[10].Reg64=0xfee00900;
    CHECK(WHvSetVirtualProcessorRegisters(partition,0,names,11,v));
#ifdef TEST_IH_TRANSPORT
    struct ih_fixture ih={.ram=ram,.partition=partition};
    /* Explicit synthetic metadata, NOT measured Gumboz defaults. The encoder
     * is checked separately against the unmodified original IH decoder. */
    struct amd_ih_event event={
        .timestamp=UINT64_C(0x123456789abc),.pasid=42,.source_data={0,1,2,3}};
    struct amd_ih_event encoded_event=event;
    if(!amd_ih_sdma41_gfx_route(&encoded_event,0) ||
       !amd_ih_event_encode(&encoded_event,ih.event))goto done;
    if(!amd_ih_transport_init(&ih.transport,0x7200,256,0x7400,0,0,&ih,ih_write,ih_deliver))goto done;
#ifdef TEST_IH_CONTROLLER
    if(!amd_ih_controller_init(&ih.controller,&ih.transport) ||
       amd_ih_controller_configure(&ih.controller,true,true,true,true)!=AMD_IH_CONTROL_OK ||
       !amd_sdma_ih_bridge_init(&ih.bridge,&ih.controller,&event))goto done;
#endif
    struct amd_sdma sdma={.context=&ih,.read=ih_read,.write=ih_write,.trap_context=&ih,.trap=ih_trap};
#ifdef TEST_IH_CONTROLLER
    ih.fail_fence=fail_fence;
    struct amd_sdma_queue queue;
    if(!amd_sdma_queue_init(&queue,&sdma) ||
       !amd_sdma_queue_write(&queue,0x4b84,0x78) ||
       !amd_sdma_queue_write(&queue,0x4ba4,0x7600) ||
       !amd_sdma_queue_write(&queue,0x4b80,0x100d) ||
       !amd_sdma_queue_write(&queue,0x4a28,0))goto done;
#endif
#endif
    for(unsigned stage=0;stage<3;stage++){
        WHV_RUN_VP_EXIT_CONTEXT out={0};
        for(;;) {
            CHECK(WHvRunVirtualProcessor(partition,0,&out,sizeof out));
#ifdef TEST_IH_CONTROLLER
            if(out.ExitReason==WHvRunVpExitReasonX64IoPortAccess && out.IoPortAccess.PortNumber==0x84) {
                if(!out.IoPortAccess.AccessInfo.IsWrite || out.IoPortAccess.AccessInfo.AccessSize!=4 ||
                   out.VpContext.InstructionLength!=2)goto done;
                if(!no_ih_ack && amd_ih_controller_ack(&ih.controller,(uint32_t)out.IoPortAccess.Rax)!=AMD_IH_CONTROL_OK)goto done;
                WHV_REGISTER_NAME nr=WHvX64RegisterRip;WHV_REGISTER_VALUE nv={0};nv.Reg64=out.VpContext.Rip+2;
                CHECK(WHvSetVirtualProcessorRegisters(partition,0,&nr,1,&nv));continue;
            }
#endif
            break;
        }
        printf("stage=%u exit=%x rip=%llx count=%u if_clear_count=%u apic_id=%08x\n",
            stage+1,out.ExitReason,(unsigned long long)out.VpContext.Rip,
            read32(ram+0x7000),read32(ram+0x7004),read32(ram+0x7008));
        if(out.ExitReason!=WHvRunVpExitReasonX64IoPortAccess || out.VpContext.Rip!=markers[stage] ||
           !out.IoPortAccess.AccessInfo.IsWrite || out.IoPortAccess.AccessInfo.AccessSize!=1 ||
           out.IoPortAccess.PortNumber!=0x80 || (out.IoPortAccess.Rax&255)!=stage+1 ||
           out.VpContext.InstructionLength!=2 || read32(ram+0x7000)!=stage || read32(ram+0x7004)!=0)
            goto done;
#ifdef TEST_IH_TRANSPORT
        if(read32(ram+0x7010)!=32*stage)goto done;
#ifdef TEST_IH_CONTROLLER
        if(read32(ram+0x7014)!=stage)goto done;
#endif
#ifndef TEST_IH_CONTROLLER
        if(!amd_ih_transport_consume(&ih.transport,32*stage))goto done;
#endif
#endif
        if(stage==2){
            WHV_REGISTER_NAME sp=WHvX64RegisterRsp;WHV_REGISTER_VALUE value={0};
            CHECK(WHvGetVirtualProcessorRegisters(partition,0,&sp,1,&value));
            if(value.Reg64!=0xf000)goto done;
            result=0;break;
        }
        WHV_REGISTER_NAME rip=WHvX64RegisterRip;WHV_REGISTER_VALUE next={0};
        next.Reg64=out.VpContext.Rip+2;CHECK(WHvSetVirtualProcessorRegisters(partition,0,&rip,1,&next));
        WHV_INTERRUPT_CONTROL request={0};request.Type=WHvX64InterruptTypeFixed;
        request.DestinationMode=WHvX64InterruptDestinationModePhysical;
        request.TriggerMode=WHvX64InterruptTriggerModeEdge;
        struct msi_message message;
        uint64_t address=UINT64_C(0xfee00000)|((uint64_t)(read32(ram+0x7008)>>24)<<12);
        /* Synthetic device message fixture; level bit is ignored for edge.
         * Decode before submitting. No success is claimed for unsupported forms. */
        if(msi_message_decode(address,0x4040,&message)!=MSI_MESSAGE_OK)goto done;
        request.Destination=message.destination;request.Vector=message.vector;
#ifdef TEST_IH_TRANSPORT
        ih.request=request;
#ifdef TEST_IH_CONTROLLER
        /* Fetch commands from DMA memory; queue RPTR/WB cover executed bytes. */
        struct code commands={ram+0x7800+stage*24,0};
        dword(&commands,5);dword(&commands,0x7500);dword(&commands,0);dword(&commands,stage+1);
        dword(&commands,6);dword(&commands,0);
        if(!amd_sdma_queue_write(&queue,0x4b94,(stage+1)*24))goto done;
        if(amd_sdma_queue_service(&queue)!=AMD_SDMA_OK) {
            fputs("IH event not accepted; no successful completion\n",stderr);goto done;
        }
        if(queue.ring.rptr!=(stage+1)*24 || read32(ram+0x7600)!=(stage+1)*24)goto done;
        printf("SDMA queue completed=%llu fence=%u\n",(unsigned long long)queue.ring.rptr,read32(ram+0x7500));
#else
        const uint8_t trap[8]={6,0,0,0,0,0,0,0};size_t completed=0;
        if(amd_sdma_execute(&sdma,trap,sizeof trap,&completed)!=AMD_SDMA_OK || completed!=8) {
            fputs("IH event not accepted; no successful completion\n",stderr);goto done;
        }
#endif
#ifdef TEST_IH_CONTROLLER
        printf("IH published=%u delivered=%u\n",ih.controller.transport.wptr,ih.delivered);
#else
        printf("IH published=%u delivered=%u\n",ih.transport.wptr,ih.delivered);
#endif
#else
        CHECK(WHvRequestInterrupt(partition,&request,sizeof request));
#endif
    }
done:
    if(vp && FAILED(WHvDeleteVirtualProcessor(partition,0)))result=1;
    if(partition && FAILED(WHvDeletePartition(partition)))result=1;
    VirtualFree(ram,0,MEM_RELEASE);return result;
}
