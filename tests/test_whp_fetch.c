#define WIN32_LEAN_AND_MEAN
#include "whp_fetch.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define CHECK(c) do {HRESULT hr=(c);if(FAILED(hr)){fprintf(stderr,"%s: %08lx\n",#c,(unsigned long)hr);return 1;}}while(0)
int main(void) {
    uint8_t *ram=VirtualAlloc(NULL,0x9000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);assert(ram);
    const uint64_t table[]={0x2003,0x3003,0x4003};
    for(unsigned i=0;i<3;i++)memcpy(ram+0x1000*(i+1),&table[i],8);
    const uint64_t pte[]={0x5003,0x7003,0,0x8000000000008003ULL};
    memcpy(ram+0x4000,pte,sizeof pte);
    memset(ram+0x6000,0xcc,0x1000); /* Wrong contiguous-physical fetch sentinel. */
    ram[0x5200]=0x0f;ram[0x5201]=0x30;
    for(unsigned i=0;i<8;i++)ram[0x5ff8+i]=(uint8_t)(0x10+i);
    for(unsigned i=0;i<7;i++)ram[0x7000+i]=(uint8_t)(0x20+i);
    ram[0x5fff]=0x0f;ram[0x7000]=0x32;ram[0x7fff]=0x0f;
    WHV_PARTITION_HANDLE p;CHECK(WHvCreatePartition(&p));
    UINT32 count=1;CHECK(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeProcessorCount,&count,sizeof count));
    CHECK(WHvSetupPartition(p));CHECK(WHvCreateVirtualProcessor(p,0,0));
    CHECK(WHvMapGpaRange(p,ram,0,0x9000,WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagWrite|WHvMapGpaRangeFlagExecute));
    WHV_REGISTER_NAME names[]={WHvX64RegisterCr0,WHvX64RegisterCr3,WHvX64RegisterCr4,WHvX64RegisterEfer,WHvX64RegisterCs,WHvX64RegisterRip};
    WHV_REGISTER_VALUE values[6]={0};values[0].Reg64=0x80000011;values[1].Reg64=0x1000;values[2].Reg64=0x20;values[3].Reg64=0xd00;
    values[4].Segment.Selector=8;values[4].Segment.Limit=0xffffffff;values[4].Segment.Attributes=0xa09b;values[5].Reg64=0x200;
    CHECK(WHvSetVirtualProcessorRegisters(p,0,names,6,values));
    uint8_t ram_before[0x9000];memcpy(ram_before,ram,sizeof ram_before);
    uint8_t out[16];memset(out,0xaa,sizeof out);
    assert(whp_fetch_instruction(p,0,0x200,ram,0x9000,out,2)==WHP_FETCH_OK && out[0]==0x0f && out[1]==0x30 && out[2]==0xaa);
    assert(whp_fetch_instruction(p,0,0xfff,ram,0x9000,out,2)==WHP_FETCH_OK && out[0]==0x0f && out[1]==0x32);
    assert(whp_fetch_instruction(p,0,0xff8,ram,0x9000,out,15)==WHP_FETCH_OK);
    assert(!memcmp(out,ram+0x5ff8,8) && !memcmp(out+8,ram+0x7000,7) && out[15]==0xaa);
    memset(out,0xaa,sizeof out);uint8_t saved[16];memcpy(saved,out,sizeof saved);
    assert(whp_fetch_instruction(p,0,0x1fff,ram,0x9000,out,2)==WHP_FETCH_TRANSLATION_FAILED);
    assert(!memcmp(out,saved,sizeof out));
    assert(whp_fetch_instruction(p,0,0x3000,ram,0x9000,out,2)==WHP_FETCH_TRANSLATION_FAILED);
    assert(!memcmp(out,saved,sizeof out));
    assert(whp_fetch_instruction(p,0,0xfff,ram,0x7000,out,2)==WHP_FETCH_OUTSIDE_RAM);
    assert(!memcmp(out,saved,sizeof out));
    assert(whp_fetch_instruction(p,0,UINT64_MAX,ram,0x9000,out,2)==WHP_FETCH_INVALID);
    assert(whp_fetch_instruction(p,0,0,ram,0x9000,out,0)==WHP_FETCH_INVALID);
    assert(whp_fetch_instruction(p,0,0,ram,0x9000,out,16)==WHP_FETCH_INVALID);
    assert(whp_fetch_instruction(p,0,0,ram,0x9000,ram+0x200,2)==WHP_FETCH_INVALID);
    assert(whp_fetch_instruction(NULL,0,0,ram,0x9000,out,2)==WHP_FETCH_INVALID);
    assert(whp_fetch_instruction(p,0,0,NULL,0x9000,out,2)==WHP_FETCH_INVALID);
    assert(whp_fetch_instruction(p,0,0,ram,0x9000,NULL,2)==WHP_FETCH_INVALID);
    assert(!memcmp(out,saved,sizeof out));
    assert(whp_fetch_instruction(p,0,0x1fff,ram,0x9000,out,1)==WHP_FETCH_OK && out[0]==0x0f);
    WHV_REGISTER_VALUE after[6];CHECK(WHvGetVirtualProcessorRegisters(p,0,names,6,after));
    for(unsigned i=0;i<4;i++)assert(after[i].Reg64==values[i].Reg64);
    assert(after[5].Reg64==values[5].Reg64);
    assert(!memcmp(ram_before,ram,sizeof ram_before));
    CHECK(WHvDeleteVirtualProcessor(p,0));CHECK(WHvDeletePartition(p));VirtualFree(ram,0,MEM_RELEASE);
    puts("WHP execute fetch: noncontiguous pages, missing/NX pages, bounds and atomic output passed");return 0;
}
