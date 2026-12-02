#include "amd_stoney_firmware.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    size_t n=0; const struct amd_stoney_firmware_record *r=amd_stoney_firmware_records(&n);
    assert(r && n==8);
    for(size_t i=0;i<n;++i){
        assert(amd_stoney_firmware_find(r[i].name)==&r[i]);
        assert(amd_stoney_firmware_size_allowed(r[i].name,r[i].size));
        assert(amd_stoney_firmware_sha256_allowed(r[i].name,r[i].sha256));
        assert(!amd_stoney_firmware_size_allowed(r[i].name,r[i].size+1));
        assert(!amd_stoney_firmware_sha256_allowed(r[i].name,"0"));
    }
    assert(!amd_stoney_firmware_find(NULL));
    assert(!amd_stoney_firmware_find("amdgpu/stoney_unknown.bin"));
    puts("Stoney embedded firmware manifest identity and rejection tests passed");
    return 0;
}
