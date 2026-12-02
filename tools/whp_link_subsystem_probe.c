/* Function-level original Link firmware execution, NOT firmware boot.
 * Caller must verify the extracted stage hash. Original code/data are copied
 * unchanged; only an external stack and return sentinel are synthetic.
 * Capture only expected PCI OUTs; any read/other hardware access fails. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdbool.h>
static uint32_t read32(const uint8_t *p){uint32_t v;memcpy(&v,p,4);return v;}
static void put32(uint8_t *p,uint32_t v){memcpy(p,&v,4);}
#define CHECK(call) do {HRESULT hr=(call);if(FAILED(hr)){fprintf(stderr,"%s: %08lx\n",#call,(unsigned long)hr);goto done;}}while(0)
int main(int argc,char **argv){
    setvbuf(stdout,NULL,_IONBF,0);
    if(argc!=2){fputs("Usage: whp-link-subsystem-probe HASH_VERIFIED_STAGE\n",stderr);return 2;}
    FILE *file=fopen(argv[1],"rb");if(!file)return 1;
    uint8_t *original=malloc(260232);if(!original){fclose(file);return 1;}
    size_t n=fread(original,1,260232,file);int extra=fgetc(file);fclose(file);
    if(n!=260232 || extra!=EOF){free(original);return 1;}
    int result=1;bool vp=false;WHV_PARTITION_HANDLE partition=NULL;
    uint8_t *ram=VirtualAlloc(NULL,0x200000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!ram){free(original);return 1;}
    memcpy(ram+0x100000,original,n);
    if(read32(ram+0x13efec+12)!=2 || read32(ram+0x13efec+16)!=0xfa ||
       read32(ram+0x13efec+36)!=0xc0001ae0)goto done;
    ram[0x8000]=0xf4;
    put32(ram+0x9000,0x8000);put32(ram+0x9004,0x13efec);
    put32(ram+0x9008,read32(ram+0x13efec+36)&65535);
    put32(ram+0x900c,read32(ram+0x13efec+36)>>16);
    CHECK(WHvCreatePartition(&partition));UINT32 count=1;
    CHECK(WHvSetPartitionProperty(partition,WHvPartitionPropertyCodeProcessorCount,&count,sizeof count));
    CHECK(WHvSetupPartition(partition));
    CHECK(WHvMapGpaRange(partition,ram,0,0x200000,WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagWrite|WHvMapGpaRangeFlagExecute));
    CHECK(WHvCreateVirtualProcessor(partition,0,0));vp=true;
    WHV_REGISTER_NAME names[]={WHvX64RegisterCs,WHvX64RegisterDs,WHvX64RegisterEs,WHvX64RegisterSs,
        WHvX64RegisterCr0,WHvX64RegisterRip,WHvX64RegisterRflags,WHvX64RegisterRsp,WHvX64RegisterRbx};
    WHV_REGISTER_VALUE values[9]={0};
    for(unsigned i=0;i<4;i++){values[i].Segment.Limit=0xffffffff;values[i].Segment.Selector=i?16:8;values[i].Segment.Attributes=i?0xc093:0xc09b;}
    values[4].Reg64=0x11;values[5].Reg64=0x105239;values[6].Reg64=2;values[7].Reg64=0x9000;values[8].Reg64=0x12345678;
    CHECK(WHvSetVirtualProcessorRegisters(partition,0,names,9,values));
    unsigned writes=0;
    for(unsigned exits=0;exits<16;exits++){
        WHV_RUN_VP_EXIT_CONTEXT out={0};CHECK(WHvRunVirtualProcessor(partition,0,&out,sizeof out));
        printf("exit=%x rip=%llx\n",out.ExitReason,(unsigned long long)out.VpContext.Rip);
        if(out.ExitReason==WHvRunVpExitReasonX64Halt){
            WHV_REGISTER_NAME regs[]={WHvX64RegisterRsp,WHvX64RegisterRbx};WHV_REGISTER_VALUE v[2]={0};
            CHECK(WHvGetVirtualProcessorRegisters(partition,0,regs,2,v));
            if(out.VpContext.Rip!=0x8001 || writes!=2 || v[0].Reg64!=0x9004 || v[1].Reg64!=0x12345678 ||
               memcmp(ram+0x100000,original,n))goto done;
            puts("Original callback returned; CF8=8000fa2c CFC=c0001ae0; original stage bytes unchanged");result=0;break;
        }
        if(out.ExitReason!=WHvRunVpExitReasonX64IoPortAccess)goto done;
        const WHV_X64_IO_PORT_ACCESS_CONTEXT *io=&out.IoPortAccess;
        printf("port=%04x write=%u width=%u value=%08x\n",io->PortNumber,
            io->AccessInfo.IsWrite,io->AccessInfo.AccessSize,(unsigned)io->Rax);
        if(!io->AccessInfo.IsWrite || io->AccessInfo.AccessSize!=4 || writes>=2 ||
           io->AccessInfo.StringOp || io->AccessInfo.RepPrefix || !out.VpContext.InstructionLength ||
           io->PortNumber!=(writes?0xcfc:0xcf8) || (uint32_t)io->Rax!=(writes?0xc0001ae0:0x8000fa2c))goto done;
        writes++;
        WHV_REGISTER_NAME rip=WHvX64RegisterRip;WHV_REGISTER_VALUE next={0};
        next.Reg64=out.VpContext.Rip+out.VpContext.InstructionLength;
        CHECK(WHvSetVirtualProcessorRegisters(partition,0,&rip,1,&next));
    }
done:
    if(vp && FAILED(WHvDeleteVirtualProcessor(partition,0)))result=1;
    if(partition && FAILED(WHvDeletePartition(partition)))result=1;
    VirtualFree(ram,0,MEM_RELEASE);free(original);return result;
}

