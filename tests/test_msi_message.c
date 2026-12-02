#include "msi_message.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void reject(uint64_t address,uint32_t data){
    struct msi_message before={0x55,0xaa},out=before;
    assert(msi_message_decode(address,data,&out)==MSI_MESSAGE_UNSUPPORTED);
    assert(!memcmp(&before,&out,sizeof out));
}
int main(void){
    unsigned cases=0;
    for(unsigned dest=0;dest<255;dest++)for(unsigned vector=16;vector<255;vector++)
        for(unsigned level=0;level<2;level++){
            struct msi_message out={0};
            assert(msi_message_decode(0xfee00000u|(dest<<12),vector|(level<<14),&out)==MSI_MESSAGE_OK);
            assert(out.destination==dest && out.vector==vector);cases++;
        }
    for(unsigned bit=0;bit<12;bit++)reject(0xfee00000u|(1u<<bit),0x40);
    for(unsigned bit=32;bit<64;bit++)reject(UINT64_C(0xfee00000)|(UINT64_C(1)<<bit),0x40);
    for(unsigned bit=8;bit<32;bit++)if(bit!=14)reject(0xfee00000,0x40u|(1u<<bit));
    for(unsigned vector=0;vector<16;vector++)reject(0xfee00000,vector);
    reject(0xfee00000,255);reject(0xfeeff000,0x40);reject(0xfed00000,0x40);reject(0,0x40);
    assert(msi_message_decode(0xfee00000,0x40,NULL)==MSI_MESSAGE_INVALID);
    printf("MSI fixed physical edge decode: %u cases and untouched unsupported forms passed\n",cases);
    return 0;
}
