#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#include <string.h>
#include "ec_eve_profile.h"
bool ec_eve_image_supported(const void *image,size_t size) {
    static const unsigned char expected[32]={0x25,0x3f,0xad,0xd8,0x4c,0x48,0xbe,0x3e,0x20,0xcc,0x2c,0x8f,0x2f,0xdd,0xc9,0xb7,0x0c,0x1c,0xbe,0xc4,0xdc,0xd5,0x96,0x77,0x7f,0x3a,0xe0,0xa3,0xfd,0x35,0xa4,0xeb};
    if(!image||size!=0x80000)return false;
    BCRYPT_ALG_HANDLE algorithm=NULL;BCRYPT_HASH_HANDLE state=NULL;unsigned char hash[32];
    if(BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,NULL,0)<0)return false;
    bool valid=BCryptCreateHash(algorithm,&state,NULL,0,NULL,0,0)>=0;
    if(valid)valid=BCryptHashData(state,(PUCHAR)image,(ULONG)size,0)>=0;
    if(valid)valid=BCryptFinishHash(state,hash,sizeof hash,0)>=0 && !memcmp(hash,expected,sizeof hash);
    if(state&&BCryptDestroyHash(state)<0)valid=false;
    if(BCryptCloseAlgorithmProvider(algorithm,0)<0)return false;
    return valid;
}
