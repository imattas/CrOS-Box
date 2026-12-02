#define WIN32_LEAN_AND_MEAN
#include "whp_fetch.h"
#include <string.h>

enum whp_fetch_result whp_fetch_instruction(WHV_PARTITION_HANDLE partition,UINT32 vp,
    uint64_t linear,const uint8_t *ram,size_t ram_size,uint8_t *out,size_t count) {
    if(!partition || !ram || !out || !ram_size || count<1 || count>15 ||
       linear>UINT64_MAX-(count-1))return WHP_FETCH_INVALID;
    uintptr_t backing=(uintptr_t)ram,destination=(uintptr_t)out;
    if(ram_size>UINTPTR_MAX-backing || count>UINTPTR_MAX-destination ||
       (destination<backing+ram_size && backing<destination+count))return WHP_FETCH_INVALID;
    uint8_t bytes[15];
    for(size_t i=0;i<count;i++) {
        WHV_TRANSLATE_GVA_RESULT result={0};WHV_GUEST_PHYSICAL_ADDRESS physical=0;
        HRESULT hr=WHvTranslateGva(partition,vp,linear+i,WHvTranslateGvaFlagValidateExecute,&result,&physical);
        if(FAILED(hr))return WHP_FETCH_API_ERROR;
        if(result.ResultCode!=WHvTranslateGvaResultSuccess)return WHP_FETCH_TRANSLATION_FAILED;
        if(physical>=ram_size)return WHP_FETCH_OUTSIDE_RAM;
        bytes[i]=ram[(size_t)physical];
    }
    memcpy(out,bytes,count);return WHP_FETCH_OK;
}
