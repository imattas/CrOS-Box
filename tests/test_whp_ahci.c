/* Synthetic WHP guest exercising the shared AHCI model through real I/O/MMIO
 * exits. Not a Link profile: no PCI identity or PHY discovery. The optional
 * IRQ6/PIC and MSI routes are synthetic wiring fixtures, not Link routing claims.
 * MSI programming, APIC destination discovery and EOI execute in the guest.
 * The only host readiness fixture runs real device diagnostics and accepts its
 * reset result. Guest code constructs every command/PRDT and programs the HBA. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <winhvemulation.h>
#include "ahci_pci.h"
#include "link_ahci_profile.h"
#include "legacy.h"
#include "msi_message.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <io.h>

#define ABAR UINT32_C(0xd1000000)
#define RAM_SIZE 0x10000
struct fixture {
    WHV_PARTITION_HANDLE partition;
    struct ahci_pci pci;
    struct legacy legacy;
    uint32_t address;
    unsigned io_calls,mmio_calls,completions,injections,if_blocked;
    struct ahci_issue_result failure;
    bool stopped,irq_seen,route_irq,route_msi;
    uint8_t *ram;
};
static uint32_t read32(const uint8_t *p);
static bool msi(void *context,uint32_t address,uint16_t data){
    struct fixture *f=context;struct msi_message message;
    if(msi_message_decode(address,data,&message)!=MSI_MESSAGE_OK ||
       message.destination!=(read32(f->ram+0x7040)>>24) || message.vector!=0x40)return false;
    WHV_INTERRUPT_CONTROL request={0};request.Type=WHvX64InterruptTypeFixed;
    request.DestinationMode=WHvX64InterruptDestinationModePhysical;
    request.TriggerMode=WHvX64InterruptTriggerModeEdge;
    request.Destination=message.destination;request.Vector=message.vector;
    if(FAILED(WHvRequestInterrupt(f->partition,&request,sizeof request)))return false;
    f->injections++;
    printf("MSI submitted=%u handler_count=%u address=%08x data=%04x\n",
        f->injections,read32(f->ram+0x7100),address,(unsigned)data);
    return true;
}
static HRESULT step(struct fixture *f) {
    struct ahci_issue_result r=ahci_pci_step(&f->pci,1,0);
    if(r.status==AHCI_ISSUE_COMPLETE)f->completions++;
    else if(r.status!=AHCI_ISSUE_IDLE && r.status!=AHCI_ISSUE_WAIT){f->failure=r;f->stopped=true;return E_FAIL;}
    bool level=ahci_pci_interrupt(&f->pci);f->irq_seen|=level;
    if(f->route_irq)legacy_irq(&f->legacy,6,level);
    return S_OK;
}
static HRESULT CALLBACK io(void *context,WHV_EMULATOR_IO_ACCESS_INFO *a) {
    struct fixture *f=context;f->io_calls++;
    if(f->route_irq && (a->Port==0x20 || a->Port==0x21 || a->Port==0xa0 || a->Port==0xa1 || a->Port==0x4d0) && a->AccessSize==1) {
        if(a->Direction)legacy_write(&f->legacy,a->Port,(uint8_t)a->Data,0);
        else a->Data=legacy_read(&f->legacy,a->Port,0);
        return S_OK;
    }
    if(a->Port==0xcf8 && a->AccessSize==4 && a->Direction){f->address=a->Data;return S_OK;}
    if(a->Port<0xcfc || a->Port>0xcff || !link_ahci_bdf_selected(f->address))return E_NOTIMPL;
    unsigned offset=(f->address&0xfc)+a->Port-0xcfc;
    if(a->Direction) {
        if(link_ahci_config_write(&f->pci,offset,a->AccessSize,a->Data)!=AHCI_PCI_OK)return E_NOTIMPL;
        return step(f);
    }
    struct ahci_pci_read r=link_ahci_config_read(&f->pci,offset,a->AccessSize);
    if(r.status!=AHCI_PCI_OK)return E_NOTIMPL;
    a->Data=r.value;return S_OK;
}
static HRESULT CALLBACK memory(void *context,WHV_EMULATOR_MEMORY_ACCESS_INFO *a) {
    struct fixture *f=context;f->mmio_calls++;
    if(a->AccessSize!=4)return E_NOTIMPL;
    uint32_t value;
    if(a->Direction) {
        memcpy(&value,a->Data,4);
        if(ahci_pci_mmio_write(&f->pci,1,a->GpaAddress,4,value)!=AHCI_PCI_OK)return E_NOTIMPL;
        return step(f);
    }
    struct ahci_pci_read r=ahci_pci_mmio_read(&f->pci,a->GpaAddress,4);
    if(r.status!=AHCI_PCI_OK)return E_NOTIMPL;
    memcpy(a->Data,&r.value,4);return S_OK;
}
static HRESULT CALLBACK get(void *c,const WHV_REGISTER_NAME *n,UINT32 count,WHV_REGISTER_VALUE *v) {
    return WHvGetVirtualProcessorRegisters(((struct fixture*)c)->partition,0,n,count,v);
}
static HRESULT CALLBACK set(void *c,const WHV_REGISTER_NAME *n,UINT32 count,const WHV_REGISTER_VALUE *v) {
    return WHvSetVirtualProcessorRegisters(((struct fixture*)c)->partition,0,n,count,v);
}
static HRESULT CALLBACK translate(void *c,WHV_GUEST_VIRTUAL_ADDRESS va,WHV_TRANSLATE_GVA_FLAGS flags,
    WHV_TRANSLATE_GVA_RESULT_CODE *code,WHV_GUEST_PHYSICAL_ADDRESS *pa) {
    WHV_TRANSLATE_GVA_RESULT r={0};
    HRESULT hr=WHvTranslateGva(((struct fixture*)c)->partition,0,va,flags,&r,pa);
    *code=r.ResultCode;return hr;
}
struct code { uint8_t *p;size_t n; };
static void byte(struct code *c,uint8_t v){assert(c->n<0x1000);c->p[c->n++]=v;}
static void word32(struct code *c,uint32_t v){for(unsigned i=0;i<4;i++)byte(c,(uint8_t)(v>>(i*8)));}
static void store(struct code *c,uint32_t addr,uint32_t value){byte(c,0xc7);byte(c,5);word32(c,addr);word32(c,value);}
static void observe(struct code *c,uint32_t addr,uint32_t output){byte(c,0xa1);word32(c,addr);byte(c,0xa3);word32(c,output);}
static void out(struct code *c,uint16_t port,uint32_t value,bool narrow){
    byte(c,0xba);word32(c,port);byte(c,0xb8);word32(c,value);
    if(narrow)byte(c,0x66);
    byte(c,0xef);
}
static void config(struct code *c,uint32_t offset,uint32_t value,bool narrow){
    out(c,0xcf8,0x8000fa00|(offset&~3u),false);out(c,(uint16_t)(0xcfc+(offset&3)),value,narrow);
}
static void observe_config(struct code *c,uint32_t offset,uint32_t output){
    out(c,0xcf8,LINK_AHCI_PCI_BDF|(offset&~3u),false);
    byte(c,0xba);word32(c,(uint16_t)(0xcfc+(offset&3)));byte(c,0xed);
    byte(c,0xa3);word32(c,output);
}
static void out8(struct code *c,uint16_t port,uint8_t value){
    byte(c,0xba);word32(c,port);byte(c,0xb0);byte(c,value);byte(c,0xee);
}
static void wait_count(struct code *c,uint8_t count){
    byte(c,0x83);byte(c,0x3d);word32(c,0x7100);byte(c,count);byte(c,0x75);byte(c,0xf7);
}
/* Same pending-event primitive used by windows.c. Do not acknowledge the PIC
 * until the VP can accept an external interrupt, or overwrite queued events.
 * These bounded programs exit after STI; no interrupt-window wait is needed. */
static HRESULT inject(struct fixture *f) {
    if(!f->route_irq || legacy_pending(&f->legacy)<0)return S_OK;
    WHV_REGISTER_NAME names[]={WHvX64RegisterRflags,WHvRegisterInterruptState,
        WHvRegisterPendingEvent,WHvRegisterPendingInterruption};
    WHV_REGISTER_VALUE state[4]={0};
    HRESULT hr=WHvGetVirtualProcessorRegisters(f->partition,0,names,4,state);
    if(FAILED(hr))return hr;
    if(!(state[0].Reg64&0x200)){f->if_blocked++;return S_OK;}
    if(state[1].InterruptState.InterruptShadow ||
       state[2].ExtIntEvent.EventPending || state[3].PendingInterruption.InterruptionPending)return S_OK;
    int vector=legacy_ack(&f->legacy);assert(vector==0x26);
    WHV_REGISTER_NAME name=WHvRegisterPendingEvent;WHV_REGISTER_VALUE event={0};
    event.ExtIntEvent.EventPending=1;event.ExtIntEvent.EventType=WHvX64PendingEventExtInt;
    event.ExtIntEvent.Vector=(UINT8)vector;
    hr=WHvSetVirtualProcessorRegisters(f->partition,0,&name,1,&event);
    if(SUCCEEDED(hr))f->injections++;
    return hr;
}
static uint32_t read32(const uint8_t *p){uint32_t v;memcpy(&v,p,4);return v;}
#define CHECK(call) do {HRESULT hr=(call);if(FAILED(hr)){fprintf(stderr,"%s: %08lx\n",#call,(unsigned long)hr);goto done;}}while(0)
static int run(bool invalid_prd,bool route_irq,bool route_msi,bool no_eoi) {
    bool routed=route_irq || route_msi;assert(!(route_irq && route_msi));
    int result=1;bool vp=false;WHV_EMULATOR_HANDLE emulator=NULL;struct fixture f={0};
    f.route_irq=route_irq;f.route_msi=route_msi;legacy_init(&f.legacy);
    FILE *file=tmpfile();assert(file);uint8_t media[1024];
    memset(media,0x19,512);for(unsigned i=512;i<1024;i++)media[i]=(uint8_t)(i*7+3);
    assert(fwrite(media,1,sizeof media,file)==sizeof media && !fflush(file));
    struct guest_memory ram={VirtualAlloc(NULL,RAM_SIZE,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE),RAM_SIZE};
    f.ram=ram.data;assert(ram.data);memset(ram.data+0x6000,0x91,512);
    struct disk_backend disk={_fileno(file),sizeof media,false};struct ata_device device;
    assert(ata_device_init(&device,&disk));
    assert(ata_device_control(&device,false,4)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_control(&device,false,0)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_run_diagnostics(&device,device.generation));
    assert(ata_device_accept_reset(&device,device.generation) && device.available);
    struct ahci_receive rx={.slot=32,.tfd=0x40};struct ahci_engine engine={0};
    assert(ahci_engine_init(&engine,&rx,&ram,&device,1));
    struct ahci_interrupt irq={0};uint32_t *sources[32]={&rx.interrupt_status},masks[32]={0x7dc0007f};
    assert(ahci_interrupt_init(&irq,1,sources,masks));
    struct ahci_port port={&engine,&irq,0};struct ahci_port *bindings[32]={&port};struct ahci_hba hba={0};
    assert(ahci_hba_init(&hba,&irq,bindings));assert(ahci_pci_init(&f.pci,&hba,0x1000,0));
    if(route_msi)assert(ahci_pci_bind_msi(&f.pci,msi,&f));
    struct code c={ram.data+0x1000,0};
    /* Guest discovers the board-observed SATA function at 00:1f.2. */
    observe_config(&c,0,0x7038);
    if(route_irq) {
        /* Guest programs cascaded PICs and level-triggered IRQ6; IF is clear. */
        out8(&c,0x20,0x11);out8(&c,0xa0,0x11);out8(&c,0x21,0x20);out8(&c,0xa1,0x28);
        out8(&c,0x21,4);out8(&c,0xa1,2);out8(&c,0x21,1);out8(&c,0xa1,1);
        out8(&c,0x21,0xbf);out8(&c,0xa1,0xff);out8(&c,0x4d0,0x40);
    }
    config(&c,0x24,ABAR,false);config(&c,4,2,true); /* MSE only. */
    if(route_msi){
        store(&c,0xfee000f0,0x1ff);store(&c,0xfee00080,0);
        observe(&c,0xfee00020,0x7040);
        config(&c,0x82,0,true); /* MSI disabled during message setup. */
        out(&c,0xcf8,0x8000fa84,false);
        byte(&c,0xa1);word32(&c,0x7040); /* Load observed APIC ID. */
        byte(&c,0xc1);byte(&c,0xe8);byte(&c,24); /* SHR EAX,24 */
        byte(&c,0xc1);byte(&c,0xe0);byte(&c,12); /* SHL EAX,12 */
        byte(&c,0x0d);word32(&c,0xfee00000); /* OR address prefix */
        byte(&c,0xa3);word32(&c,0x7044);
        byte(&c,0xba);word32(&c,0xcfc);byte(&c,0xef); /* OUT DX,EAX */
        config(&c,0x88,0x4040,true);config(&c,4,0x402,true);config(&c,0x82,1,true);
    }
    store(&c,0x4000,5|(1u<<16));store(&c,0x4004,0xdeadbeef);store(&c,0x4008,0x5000);
    store(&c,0x5000,0x00258027);store(&c,0x5004,0x40000001);store(&c,0x500c,1);
    store(&c,0x5080,invalid_prd?RAM_SIZE:0x6000);store(&c,0x508c,0x800001ff);
    store(&c,ABAR+0x100,0x4000);store(&c,ABAR+0x108,0x4800);
    store(&c,ABAR+0x114,0x21);store(&c,ABAR+4,2);
    store(&c,ABAR+0x118,0x10);store(&c,ABAR+0x118,0x11);
    store(&c,ABAR+0x138,1);observe(&c,ABAR+0x138,0x7000);
    observe(&c,0x6000,0x701c);observe(&c,0x4004,0x7020);
    config(&c,4,route_msi?0x406:6,true); /* Actual OUT enables DMA; scheduler now consumes PRDT. */
    if(route_irq) {
        observe(&c,0x7100,0x7024); /* IF clear: no handler. */
        out8(&c,0x21,0xff); /* Mask the pending PIC input before enabling IF. */
        byte(&c,0xfb);byte(&c,0x90); /* STI + NOP clears interrupt shadow. */
        observe(&c,ABAR+4,0x7034);observe(&c,0x7100,0x7028); /* PIC still masked. */
        out8(&c,0x21,0xbf); /* Late unmask delivers already-pending completion. */
        observe(&c,0x7100,0x702c);
    }
    if(route_msi){
        observe(&c,0x7100,0x7024); /* First request queued with IF clear. */
        byte(&c,0xfb);byte(&c,0x90);wait_count(&c,1);
        observe(&c,0x7100,0x702c);
    }
    observe(&c,ABAR+0x138,0x7004);observe(&c,ABAR+0x110,0x7008);
    observe(&c,ABAR+8,0x700c);observe(&c,0x6000,0x7010);observe(&c,0x61fc,0x7014);
    store(&c,ABAR+0x110,0x21);store(&c,ABAR+8,1);observe(&c,ABAR+8,0x7018);
    if(routed) {
        store(&c,ABAR+0x138,1); /* Prove guest EOI allows a second completion. */
        if(route_msi)wait_count(&c,2);
        observe(&c,0x7100,0x7030);byte(&c,0xfa);
        out8(&c,0x80,0xa5); /* APIC-enabled WHP may retain HLT internally. */
    }
    uint64_t terminal_rip=0x1000+c.n-1;
    byte(&c,0xf4);
    assert(c.n<0x800);
    if(routed) {
        const uint64_t gdt[]={0,UINT64_C(0x00cf9b000000ffff),UINT64_C(0x00cf93000000ffff)};
        const uint64_t gate=UINT64_C(0x00008e0000081800);
        memcpy(ram.data+0x2000,gdt,sizeof gdt);memcpy(ram.data+0x3000+(route_msi?0x40:0x26)*8,&gate,8);
        struct code handler={ram.data+0x1800,0};byte(&handler,0x60); /* PUSHAD */
        byte(&handler,0xff);byte(&handler,5);word32(&handler,0x7100); /* INC count */
        observe(&handler,ABAR+0x110,0x7104);observe(&handler,ABAR+8,0x7108);
        store(&handler,ABAR+0x110,0x21);store(&handler,ABAR+8,1);
        if(route_msi){if(!no_eoi)store(&handler,0xfee000b0,0);}
        else out8(&handler,0x20,0x20);
        byte(&handler,0x61);byte(&handler,0xcf); /* EOI, POPAD, IRETD */
        assert(handler.n<0x800);
    }
    CHECK(WHvCreatePartition(&f.partition));UINT32 count=1;
    CHECK(WHvSetPartitionProperty(f.partition,WHvPartitionPropertyCodeProcessorCount,&count,sizeof count));
    if(routed) {
        /* Match windows.c's external-interrupt delivery environment. */
        WHV_X64_LOCAL_APIC_EMULATION_MODE apic=WHvX64LocalApicEmulationModeXApic;
        CHECK(WHvSetPartitionProperty(f.partition,WHvPartitionPropertyCodeLocalApicEmulationMode,&apic,sizeof apic));
    }
    CHECK(WHvSetupPartition(f.partition));
    CHECK(WHvMapGpaRange(f.partition,ram.data,0,RAM_SIZE,WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagWrite|WHvMapGpaRangeFlagExecute));
    CHECK(WHvCreateVirtualProcessor(f.partition,0,0));vp=true;
    WHV_EMULATOR_CALLBACKS cb={.Size=sizeof cb,.WHvEmulatorIoPortCallback=io,.WHvEmulatorMemoryCallback=memory,
        .WHvEmulatorGetVirtualProcessorRegisters=get,.WHvEmulatorSetVirtualProcessorRegisters=set,.WHvEmulatorTranslateGvaPage=translate};
    CHECK(WHvEmulatorCreateEmulator(&cb,&emulator));
    WHV_REGISTER_NAME names[]={WHvX64RegisterCs,WHvX64RegisterDs,WHvX64RegisterEs,WHvX64RegisterSs,
        WHvX64RegisterCr0,WHvX64RegisterRip,WHvX64RegisterRflags};WHV_REGISTER_VALUE values[7]={0};
    for(unsigned i=0;i<4;i++){values[i].Segment.Limit=0xffffffff;values[i].Segment.Selector=i?16:8;values[i].Segment.Attributes=i?0xc093:0xc09b;}
    values[4].Reg64=0x11;values[5].Reg64=0x1000;values[6].Reg64=2;
    CHECK(WHvSetVirtualProcessorRegisters(f.partition,0,names,7,values));
    if(routed) {
        WHV_REGISTER_NAME extra[]={WHvX64RegisterGdtr,WHvX64RegisterIdtr,WHvX64RegisterRsp,WHvX64RegisterApicBase};
        WHV_REGISTER_VALUE data[4]={0};data[0].Table.Base=0x2000;data[0].Table.Limit=23;
        data[1].Table.Base=0x3000;data[1].Table.Limit=(route_msi?0x41:0x27)*8-1;data[2].Reg64=0xf000;data[3].Reg64=0xfee00900;
        CHECK(WHvSetVirtualProcessorRegisters(f.partition,0,extra,route_msi?4:3,data));
    }
    bool halted=false;
    for(unsigned exits=0;exits<160;exits++) {
        WHV_RUN_VP_EXIT_CONTEXT e={0};WHV_EMULATOR_STATUS status={0};
        CHECK(inject(&f));
        CHECK(WHvRunVirtualProcessor(f.partition,0,&e,sizeof e));
        if(routed && e.ExitReason==WHvRunVpExitReasonX64IoPortAccess && e.IoPortAccess.PortNumber==0x80) {
            assert(e.VpContext.Rip==terminal_rip && e.IoPortAccess.AccessInfo.IsWrite &&
                e.IoPortAccess.AccessInfo.AccessSize==1 && (e.IoPortAccess.Rax&255)==0xa5);
            halted=true;break;
        }
        if(e.ExitReason==WHvRunVpExitReasonX64Halt){halted=true;break;}
        HRESULT hr;
        if(e.ExitReason==WHvRunVpExitReasonMemoryAccess)
            hr=WHvEmulatorTryMmioEmulation(emulator,&f,&e.VpContext,&e.MemoryAccess,&status);
        else if(e.ExitReason==WHvRunVpExitReasonX64IoPortAccess)
            hr=WHvEmulatorTryIoEmulation(emulator,&f,&e.VpContext,&e.IoPortAccess,&status);
        else {fprintf(stderr,"Unexpected WHP exit %x rip=%llx injected=%u io=%u mmio=%u\n",e.ExitReason,
            (unsigned long long)e.VpContext.Rip,f.injections,f.io_calls,f.mmio_calls);goto done;}
        if(f.stopped){assert(invalid_prd && !status.EmulationSuccessful);break;}
        if(FAILED(hr) || !status.EmulationSuccessful){fprintf(stderr,"Emulation failed %08lx/%x\n",(unsigned long)hr,status.AsUINT32);goto done;}
    }
    assert(read32(ram.data+0x7038)==((uint32_t)LINK_AHCI_VENDOR_ID|((uint32_t)LINK_AHCI_DEVICE_ID<<16)));
    assert(read32(ram.data+0x7000)==1 && read32(ram.data+0x701c)==0x91919191);
    assert(read32(ram.data+0x7020)==0xdeadbeef); /* No DMA/retirement before BME. */
    if(invalid_prd) {
        assert(!halted && f.stopped && !f.completions && !f.irq_seen && rx.ci==1);
        assert(f.failure.status==AHCI_ISSUE_STOP && f.failure.slot==0 && f.failure.dispatch==AHCI_DMA_READ_REJECTED);
        assert(read32(ram.data+0x4004)==0xdeadbeef && read32(ram.data+0x4840)==0);
        for(unsigned i=0;i<512;i++)assert(ram.data[0x6000+i]==0x91);
    } else {
        assert(halted && !f.stopped && f.completions==(routed?2u:1u) && (route_msi?!f.irq_seen:f.irq_seen) && !ahci_pci_interrupt(&f.pci));
        assert(read32(ram.data+0x7004)==0 && read32(ram.data+0x7008)==(routed?0u:0x21u));
        assert(read32(ram.data+0x700c)==(routed?0u:1u) && read32(ram.data+0x7018)==0);
        assert(read32(ram.data+0x7010)==read32(media+512) && read32(ram.data+0x7014)==read32(media+1020));
        assert(!memcmp(ram.data+0x6000,media+512,512) && read32(ram.data+0x4004)==512);
        assert(ram.data[0x4840]==0x34 && ram.data[0x4842]==0x40);
    }
    if(routed && !invalid_prd) {
        assert(f.injections==2 && (route_msi || f.if_blocked>0) && read32(ram.data+0x7100)==2);
        assert(read32(ram.data+0x7024)==0 && read32(ram.data+0x7028)==0);
        assert(read32(ram.data+0x702c)==1 && read32(ram.data+0x7030)==2);
        assert(read32(ram.data+0x7104)==0x21 && read32(ram.data+0x7108)==1);
        if(route_msi){
            assert(!ahci_pci_msi_failed(&f.pci) && f.pci.msi_enable && f.pci.command==0x406);
            assert(f.pci.msi_address==read32(ram.data+0x7044) && f.pci.msi_data==0x4040);
        }
        assert(legacy_pending(&f.legacy)==-1 && f.legacy.pic[0].isr==0 && !(f.legacy.levels&0x40));
        WHV_REGISTER_NAME sp=WHvX64RegisterRsp;WHV_REGISTER_VALUE value={0};
        CHECK(WHvGetVirtualProcessorRegisters(f.partition,0,&sp,1,&value));assert(value.Reg64==0xf000);
    } else assert(!f.injections);
    printf("WHP AHCI invalid-prd=%u irq-route=%u msi-route=%u io=%u mmio=%u completed=%u injected=%u explicit-stop=%u\n",
        (unsigned)invalid_prd,(unsigned)route_irq,(unsigned)route_msi,f.io_calls,f.mmio_calls,f.completions,f.injections,(unsigned)f.stopped);result=0;
done:
    if(emulator && FAILED(WHvEmulatorDestroyEmulator(emulator)))result=1;
    if(vp && FAILED(WHvDeleteVirtualProcessor(f.partition,0)))result=1;
    if(f.partition && FAILED(WHvDeletePartition(f.partition)))result=1;
    VirtualFree(ram.data,0,MEM_RELEASE);fclose(file);return result;
}
int main(int argc,char **argv){
    setvbuf(stdout,NULL,_IONBF,0);
    if(argc==2 && !strcmp(argv[1],"--msi-no-eoi"))return run(false,false,true,true);
    if(argc!=1)return 2;
    return run(false,false,false,false) || run(true,false,false,false) || run(false,true,false,false) ||
        run(false,false,true,false) || run(true,false,true,false);
}
