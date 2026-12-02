#include "amd_stoney_firmware.h"
#include <string.h>

static const struct amd_stoney_firmware_record records[] = {
    {"amdgpu/stoney_sdma.bin", 10624, "c23d03726ffdfb1fe253cfbfe36ab82ce5e69bede0d6c4157de71edb967a5fbb", true},
    {"amdgpu/stoney_rlc.bin", 17236, "e5a5fabfa744d7883bb35bf13ecaedb44ebc2744b36025afdb19633c622a9e8d", true},
    {"amdgpu/stoney_ce.bin", 8832, "12851271a6f2b9849713094c5e9a460c04f51dca7379ad3fc6249e200d04cf82", true},
    {"amdgpu/stoney_me.bin", 17024, "9e62d450cb95720774633460d2d6d36fc0f65fb6e419d37760667b06d7e28e37", true},
    {"amdgpu/stoney_mec.bin", 262784, "326a75ac7c5ec6b0ae6a0b838646c5abc89a705709017bd64d6ed85f26836bf7", true},
    {"amdgpu/stoney_pfp.bin", 17024, "eb961e27baad2b245342a4104c2e23be85a1f8120c67fe57b4efa9ca83806fd4", true},
    {"amdgpu/stoney_uvd.bin", 271168, "949922472553519df1fe3d4bc84281e95d4acf76c0bb5a4c875247626b43d1cf", true},
    {"amdgpu/stoney_vce.bin", 166816, "e763aa4f281bc7b2f8b435bb95601e691cc1a7737c10aaa27e59a9b15e94cfdb", true},
};

const struct amd_stoney_firmware_record *amd_stoney_firmware_records(size_t *count)
{ if (count) *count = sizeof records / sizeof records[0]; return records; }

const struct amd_stoney_firmware_record *amd_stoney_firmware_find(const char *name)
{
    if (!name) return NULL;
    for (size_t i = 0; i < sizeof records / sizeof records[0]; ++i)
        if (strcmp(records[i].name, name) == 0) return &records[i];
    return NULL;
}

bool amd_stoney_firmware_size_allowed(const char *name, size_t size)
{ const struct amd_stoney_firmware_record *r=amd_stoney_firmware_find(name); return r && r->size==size; }

bool amd_stoney_firmware_sha256_allowed(const char *name, const char *sha256)
{ const struct amd_stoney_firmware_record *r=amd_stoney_firmware_find(name); return r && sha256 && strcmp(r->sha256,sha256)==0; }

bool amd_stoney_firmware_stage(const char *name,const uint8_t *payload,size_t size,
    uint64_t destination,void *context,amd_stoney_firmware_write write)
{
    const struct amd_stoney_firmware_record *r=amd_stoney_firmware_find(name);
    if(!r || !payload || !write || size!=r->size || destination>UINT64_MAX-size)
        return false;
    return write(context,destination,payload,size);
}
