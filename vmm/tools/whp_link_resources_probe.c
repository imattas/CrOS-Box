/* Isolated original Link resource-discovery callback, not boot. Caller pins stage hash.
 * CF8/CFC accesses route to the actual AHCI model, with a synthetic external
 * stack/return sentinel. Unexpected hardware accesses fail explicitly. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdbool.h>
#include <unistd.h>
#include <assert.h>
#include "ahci_pci.h"
static bool sink(void *c,uint32_t a,uint16_t d){(void)c;(void)a;(void)d;return true;}
static uint32_t read32(const uint8_t *p){uint32_t v;memcpy(&v,p,4);return v;}
static void put32(uint8_t *p,uint32_t v){memcpy(p,&v,4);}
#define CHECK(call) do {HRESULT hr=(call);if(FAILED(hr)){fprintf(stderr,"%s: %08lx\n",#call,(unsigned long)hr);goto done;}}while(0)
static int run(const char *path){
    setvbuf(stdout,NULL,_IONBF,0);
    FILE *file=fopen(path,"rb");if(!file)return 1;
    uint8_t *original=malloc(260232);if(!original){fclose(file);return 1;}
    size_t n=fread(original,1,260232,file);int extra=fgetc(file);fclose(file);
    if(n!=260232 || extra!=EOF){free(original);return 1;}
    FILE *diskfile=tmpfile();assert(diskfile);uint8_t media[512];memset(media,0x39,512);
    assert(fwrite(media,1,512,diskfile)==512 && !fflush(diskfile));
    struct disk_backend disk={fileno(diskfile),512,true};struct ata_device d;
    assert(ata_device_init(&d,&disk) && ata_device_set_serial(&d,"CROSBOX-RESET-CHAIN"));
    struct guest_memory m={calloc(1,0x4000),0x4000};assert(m.data);
    struct ahci_receive r={.slot=32,.tfd=0x7f};struct ahci_engine engine={0};
    assert(ahci_engine_init(&engine,&r,&m,&d,1));
    uint32_t *sources[32]={&r.interrupt_status};uint32_t masks[32]={0x7dc0007f};struct ahci_interrupt irq={0};
    assert(ahci_interrupt_init(&irq,1,sources,masks));
    struct ahci_port port={&engine,&irq,0},*ports[32]={&port};struct ahci_hba h={0};
    assert(ahci_hba_init(&h,&irq,ports));struct sata_phy phy={0};assert(sata_phy_init(&phy,0));
    struct sata_phy *phys[32]={&phy};assert(ahci_hba_bind_phys(&h,phys));

    struct ahci_pci pci={0};assert(ahci_pci_init(&pci,&h,0x1000,0xd0000000));
    assert(!ahci_pci_bind_capabilities(&pci,0));
    assert(ahci_pci_bind_power(&pci) && ahci_pci_bind_wake(&pci));
    assert(ahci_pci_bind_io_window(&pci,0xc000));
    assert(!ahci_pci_bind_capabilities(&pci,0));
    assert(ahci_pci_bind_msi(&pci,sink,NULL));
    assert(ahci_pci_bind_capabilities(&pci,0xc00));
    assert(!ahci_pci_bind_capabilities(&pci,0));
    int result=1;bool vp=false;WHV_PARTITION_HANDLE partition=NULL;
    uint8_t *ram=VirtualAlloc(NULL,0x200000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!ram){free(original);free(m.data);fclose(diskfile);return 1;}
    memcpy(ram+0x100000,original,n);
    if(read32(ram+0x13efec+12)!=2 || read32(ram+0x13efec+16)!=0xfa ||
       read32(ram+0x13efec+36)!=0xc0001ae0)goto done;
    ram[0x8000]=0xf4;
    put32(ram+0x9000,0x8000);put32(ram+0x9004,0x13efec);
    CHECK(WHvCreatePartition(&partition));UINT32 count=1;
    CHECK(WHvSetPartitionProperty(partition,WHvPartitionPropertyCodeProcessorCount,&count,sizeof count));
    CHECK(WHvSetupPartition(partition));
    CHECK(WHvMapGpaRange(partition,ram,0,0x200000,WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagWrite|WHvMapGpaRangeFlagExecute));
    CHECK(WHvCreateVirtualProcessor(partition,0,0));vp=true;
    WHV_REGISTER_NAME names[]={WHvX64RegisterCs,WHvX64RegisterDs,WHvX64RegisterEs,WHvX64RegisterSs,
        WHvX64RegisterCr0,WHvX64RegisterRip,WHvX64RegisterRflags,WHvX64RegisterRsp,WHvX64RegisterRbx};
    WHV_REGISTER_VALUE values[9]={0};
    for(unsigned i=0;i<4;i++){values[i].Segment.Limit=0xffffffff;values[i].Segment.Selector=i?16:8;values[i].Segment.Attributes=i?0xc093:0xc09b;}
    values[4].Reg64=0x11;values[5].Reg64=0x10e3a6;values[6].Reg64=2;values[7].Reg64=0x9000;values[8].Reg64=0x12345678;
    CHECK(WHvSetVirtualProcessorRegisters(partition,0,names,9,values));
    uint32_t cf8=0;bool address_pending=false;
    unsigned transactions=0;
    uint32_t saved[7];for(unsigned i=0;i<7;i++){
        struct ahci_pci_read value=ahci_pci_config_read(&pci,i<6?0x10+4*i:0x30,4);
        if(value.status!=AHCI_PCI_OK)goto done;saved[i]=value.value;
    }
    for(unsigned exits=0;exits<256;exits++){
        WHV_RUN_VP_EXIT_CONTEXT out={0};CHECK(WHvRunVirtualProcessor(partition,0,&out,sizeof out));
        printf("exit=%x rip=%llx\n",out.ExitReason,(unsigned long long)out.VpContext.Rip);
        if(out.ExitReason==WHvRunVpExitReasonX64Halt){
            WHV_REGISTER_NAME regs[]={WHvX64RegisterRsp,WHvX64RegisterRbx,WHvX64RegisterRsi,WHvX64RegisterRdi,WHvX64RegisterRbp};
            WHV_REGISTER_VALUE values[5]={0};CHECK(WHvGetVirtualProcessorRegisters(partition,0,regs,5,values));
            if(out.VpContext.Rip!=0x8001 || transactions!=49 || address_pending || values[0].Reg64!=0x9004 ||
               values[1].Reg64!=0x12345678 || values[2].Reg64 || values[3].Reg64 || values[4].Reg64)goto done;
            /* Original code may update allocator cursor and this device's resource pointer. */
            for(size_t i=0;i<n;i++)if((i<0x1f80c || i>=0x1f810) && (i<0x3f020 || i>=0x3f024) && ram[0x100000+i]!=original[i])goto done;
            if(read32(ram+0x13f020)!=0x156000 || read32(ram+0x11f80c)!=0x156a00)goto done;
            const uint32_t sizes[]={8,4,8,4,32,4096},align[]={3,2,3,2,5,12};
            for(unsigned i=0;i<6;i++){
                uint32_t at=0x156000+40*i;uint8_t *res=ram+at;
                if(read32(res) || read32(res+4) || read32(res+8)!=sizes[i] || read32(res+12) ||
                   read32(res+16)!=(i<5?65535u:UINT32_MAX) || read32(res+20) ||
                   read32(res+24)!=(i<5?at+40:0) || read32(res+28)!=(i<5?0x100u:0x200u) ||
                   read32(res+32)!=0x10+4*i || res[36]!=align[i] || res[37]!=align[i])goto done;
                printf("resource index=%02x size=%u limit=%08x flags=%x align=%u gran=%u next=%08x\n",read32(res+32),sizes[i],read32(res+16),read32(res+28),res[36],res[37],read32(res+24));
            }
            for(unsigned i=0;i<7;i++){
                struct ahci_pci_read restored=ahci_pci_config_read(&pci,i<6?0x10+4*i:0x30,4);
                if(restored.status!=AHCI_PCI_OK || restored.value!=saved[i])goto done;
            }
            puts("Original resource callback returned: six linked resources, absent ROM, BARs restored, code unchanged");result=0;break;
        }
        if(out.ExitReason!=WHvRunVpExitReasonX64IoPortAccess)goto done;
        const WHV_X64_IO_PORT_ACCESS_CONTEXT *io=&out.IoPortAccess;
        printf("port=%04x write=%u width=%u value=%08x\n",io->PortNumber,
            io->AccessInfo.IsWrite,io->AccessInfo.AccessSize,(unsigned)io->Rax);
        if(io->AccessInfo.AccessSize!=4 || io->AccessInfo.StringOp || io->AccessInfo.RepPrefix || !out.VpContext.InstructionLength)goto done;
        if(io->PortNumber==0xcf8){
            if(!io->AccessInfo.IsWrite || address_pending || ((uint32_t)io->Rax&0xffffff00)!=0x8000fa00)goto done;
            cf8=(uint32_t)io->Rax;address_pending=true;
        }else if(io->PortNumber==0xcfc){
            if(!address_pending)goto done;
            if(transactions>=49)goto done;
            unsigned group=transactions/7,phase=transactions%7;
            unsigned offset=cf8&255,expected=group<6?0x10+4*group:0x30;
            if(offset!=expected || io->AccessInfo.IsWrite!=(phase==2 || phase==4 || phase==6))goto done;
            if(io->AccessInfo.IsWrite){
                uint32_t wanted=phase==2?UINT32_MAX:phase==4?0:saved[group];
                if((uint32_t)io->Rax!=wanted)goto done;
                enum ahci_pci_status status=ahci_pci_config_write(&pci,offset,4,(uint32_t)io->Rax);
                if(status!=AHCI_PCI_OK){printf("unsupported-config-write offset=%x status=%u\n",offset,status);result=3;goto done;}
            }else{
                struct ahci_pci_read value=ahci_pci_config_read(&pci,offset,4);
                if(value.status!=AHCI_PCI_OK){printf("unsupported-config-read offset=%x status=%u\n",offset,value.status);result=3;goto done;}
                WHV_REGISTER_NAME name=WHvX64RegisterRax;WHV_REGISTER_VALUE reg={0};reg.Reg64=value.value;
                CHECK(WHvSetVirtualProcessorRegisters(partition,0,&name,1,&reg));
                printf("readback=%08x\n",value.value);
            }
            transactions++;address_pending=false;
        }else goto done;
        WHV_REGISTER_NAME rip=WHvX64RegisterRip;WHV_REGISTER_VALUE next={0};
        next.Reg64=out.VpContext.Rip+out.VpContext.InstructionLength;
        CHECK(WHvSetVirtualProcessorRegisters(partition,0,&rip,1,&next));
    }
done:
    if(vp && FAILED(WHvDeleteVirtualProcessor(partition,0)))result=1;
    if(partition && FAILED(WHvDeletePartition(partition)))result=1;
    VirtualFree(ram,0,MEM_RELEASE);free(original);free(m.data);fclose(diskfile);return result;
}


int main(int argc,char **argv){
    if(argc!=2){fputs("Usage: whp-link-resources-probe HASH_VERIFIED_STAGE\n",stderr);return 2;}
    return run(argv[1]);
}
