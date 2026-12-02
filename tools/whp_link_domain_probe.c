/* Original domain constraint callback, not boot or address allocation.
 * Caller pins stage hash. Guest creates records; host supplies no hardware
 * responses. Within the initialized stage, only allocator cursor/resource-
 * pointer mutations are permitted; original code also uses BSS, heap and stack. */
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
    if(argc!=2){fputs("Usage: whp-link-domain-probe HASH_VERIFIED_STAGE\n",stderr);return 2;}
    FILE *file=fopen(argv[1],"rb");if(!file)return 1;
    uint8_t *original=malloc(260232);if(!original){fclose(file);return 1;}
    size_t n=fread(original,1,260232,file);int extra=fgetc(file);fclose(file);
    if(n!=260232 || extra!=EOF){free(original);return 1;}
    int result=1;bool vp=false;WHV_PARTITION_HANDLE partition=NULL;
    uint8_t *ram=VirtualAlloc(NULL,0x200000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!ram){free(original);return 1;}
    memcpy(ram+0x100000,original,n);
    if(read32(ram+0x13ef14+12)!=6 || read32(ram+0x13ef14+16)!=0 ||
       read32(ram+0x13ef14+48)!=5 || read32(ram+0x11f3d0)!=0x10e3cc ||
       read32(ram+0x11f3d4)!=0x101635)goto done;
    ram[0x8000]=0xf4;
    put32(ram+0x9000,0x8000);put32(ram+0x9004,0x13ef14);
    CHECK(WHvCreatePartition(&partition));UINT32 count=1;
    CHECK(WHvSetPartitionProperty(partition,WHvPartitionPropertyCodeProcessorCount,&count,sizeof count));
    CHECK(WHvSetupPartition(partition));
    CHECK(WHvMapGpaRange(partition,ram,0,0x200000,WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagWrite|WHvMapGpaRangeFlagExecute));
    CHECK(WHvCreateVirtualProcessor(partition,0,0));vp=true;
    WHV_REGISTER_NAME names[]={WHvX64RegisterCs,WHvX64RegisterDs,WHvX64RegisterEs,WHvX64RegisterSs,
        WHvX64RegisterCr0,WHvX64RegisterRip,WHvX64RegisterRflags,WHvX64RegisterRsp,WHvX64RegisterRbx};
    WHV_REGISTER_VALUE values[9]={0};
    for(unsigned i=0;i<4;i++){values[i].Segment.Limit=0xffffffff;values[i].Segment.Selector=i?16:8;values[i].Segment.Attributes=i?0xc093:0xc09b;}
    values[4].Reg64=0x11;values[5].Reg64=0x10e3cc;values[6].Reg64=2;values[7].Reg64=0x9000;values[8].Reg64=0x12345678;
    CHECK(WHvSetVirtualProcessorRegisters(partition,0,names,9,values));
    for(unsigned exits=0;exits<2;exits++){
        WHV_RUN_VP_EXIT_CONTEXT out={0};CHECK(WHvRunVirtualProcessor(partition,0,&out,sizeof out));
        printf("exit=%x rip=%llx\n",out.ExitReason,(unsigned long long)out.VpContext.Rip);
        if(out.ExitReason==WHvRunVpExitReasonX64Halt){
            WHV_REGISTER_NAME regs[]={WHvX64RegisterRsp,WHvX64RegisterRbx,WHvX64RegisterRsi,WHvX64RegisterRdi,WHvX64RegisterRbp};WHV_REGISTER_VALUE v[5]={0};
            CHECK(WHvGetVirtualProcessorRegisters(partition,0,regs,5,v));
            if(out.VpContext.Rip!=0x8001 || v[0].Reg64!=0x9004 || v[1].Reg64!=0x12345678 ||
               v[2].Reg64 || v[3].Reg64 || v[4].Reg64)goto done;
            for(size_t i=0;i<n;i++)if((i<0x1f80c || i>=0x1f810) && (i<0x3ef48 || i>=0x3ef4c) && ram[0x100000+i]!=original[i])goto done;
            if(read32(ram+0x13ef48)!=0x156000 || read32(ram+0x11f80c)!=0x156a00)goto done;
            for(unsigned i=0;i<2;i++){
                uint8_t *r=ram+0x156000+i*40;
                if(read32(r) || read32(r+4) || read32(r+8) || read32(r+12) ||
                   read32(r+16)!=(i?UINT32_MAX:65535) || read32(r+20) || read32(r+24)!=(i?0:0x156028) ||
                   read32(r+28)!=(i?0x40040200:0x40040100) || read32(r+32)!=(i?0x10000100:0x10000000) ||
                   r[36] || r[37])goto done;
                printf("domain index=%08x limit=%08x flags=%08x base=0 size=0\n",read32(r+32),read32(r+16),read32(r+28));
            }
            puts("Original domain discovery returned: two guest-created constraints, code unchanged, no hardware accesses");result=0;break;
        }
        /* No responses are supplied for any unexpected hardware exit. */
        goto done;

    }
done:
    if(vp && FAILED(WHvDeleteVirtualProcessor(partition,0)))result=1;
    if(partition && FAILED(WHvDeletePartition(partition)))result=1;
    VirtualFree(ram,0,MEM_RELEASE);free(original);return result;
}

