#include "amd_stoney_firmware.h"
#include <string.h>

struct sha256_ctx { uint32_t h[8]; uint64_t bits; uint8_t block[64]; size_t used; };
static uint32_t rotr32(uint32_t x,unsigned n){return (x>>n)|(x<<(32u-n));}
static uint32_t be32(const uint8_t *p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
static void putbe32(uint8_t *p,uint32_t x){p[0]=(uint8_t)(x>>24);p[1]=(uint8_t)(x>>16);p[2]=(uint8_t)(x>>8);p[3]=(uint8_t)x;}
static void sha256_block(struct sha256_ctx *c,const uint8_t *p)
{
    static const uint32_t k[64]={
      0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,
      0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,
      0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,
      0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
      0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,
      0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,
      0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,
      0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
      0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,
      0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,
      0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    uint32_t w[64],a,b,cc,d,e,f,g,h,t1,t2;
    for(unsigned i=0;i<16;i++)w[i]=be32(p+4*i);
    for(unsigned i=16;i<64;i++){uint32_t s0=rotr32(w[i-15],7)^rotr32(w[i-15],18)^(w[i-15]>>3);uint32_t s1=rotr32(w[i-2],17)^rotr32(w[i-2],19)^(w[i-2]>>10);w[i]=w[i-16]+s0+w[i-7]+s1;}
    a=c->h[0];b=c->h[1];cc=c->h[2];d=c->h[3];e=c->h[4];f=c->h[5];g=c->h[6];h=c->h[7];
    for(unsigned i=0;i<64;i++){uint32_t s1=rotr32(e,6)^rotr32(e,11)^rotr32(e,25),ch=(e&f)^((~e)&g);t1=h+s1+ch+k[i]+w[i];uint32_t s0=rotr32(a,2)^rotr32(a,13)^rotr32(a,22),maj=(a&b)^(a&cc)^(b&cc);t2=s0+maj;h=g;g=f;f=e;e=d+t1;d=cc;cc=b;b=a;a=t1+t2;}
    c->h[0]+=a;c->h[1]+=b;c->h[2]+=cc;c->h[3]+=d;c->h[4]+=e;c->h[5]+=f;c->h[6]+=g;c->h[7]+=h;
}
static void sha256_init(struct sha256_ctx *c){static const uint32_t iv[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};memcpy(c->h,iv,sizeof iv);c->bits=0;c->used=0;}
static void sha256_update(struct sha256_ctx *c,const uint8_t *p,size_t n){c->bits+=(uint64_t)n*8;while(n){size_t take=64-c->used;if(take>n)take=n;memcpy(c->block+c->used,p,take);c->used+=take;p+=take;n-=take;if(c->used==64){sha256_block(c,c->block);c->used=0;}}}
static void sha256_final(struct sha256_ctx *c,uint8_t out[32]){uint64_t bits=c->bits;c->block[c->used++]=0x80;if(c->used>56){memset(c->block+c->used,0,64-c->used);sha256_block(c,c->block);c->used=0;}memset(c->block+c->used,0,56-c->used);for(unsigned i=0;i<8;i++)c->block[56+i]=(uint8_t)(bits>>(56-8*i));sha256_block(c,c->block);for(unsigned i=0;i<8;i++)putbe32(out+4*i,c->h[i]);}
static unsigned hexval(char c){if(c>='0'&&c<='9')return (unsigned)(c-'0');if(c>='a'&&c<='f')return (unsigned)(c-'a'+10);return 16;}
static uint32_t le32(const uint8_t *p){return ((uint32_t)p[0])|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static uint16_t le16(const uint8_t *p){return (uint16_t)p[0]|((uint16_t)p[1]<<8);}
static bool common_header_allowed(const uint8_t *p,size_t size)
{
    const size_t common=32;
    uint32_t image,header,ucode_offset,ucode_size;
    if(!p || size<common)return false;
    image=le32(p); header=le32(p+4); ucode_size=le32(p+20); ucode_offset=le32(p+24);
    if(image!=size || header<common || header>size || ucode_offset<header || ucode_offset>size)return false;
    return ucode_size<=size-ucode_offset;
}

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

enum amd_stoney_firmware_load_type amd_stoney_firmware_load_type(void)
{ return AMD_STONEY_FIRMWARE_LOAD_SMU; }

bool amd_stoney_firmware_size_allowed(const char *name, size_t size)
{ const struct amd_stoney_firmware_record *r=amd_stoney_firmware_find(name); return r && r->size==size; }

bool amd_stoney_firmware_sha256_allowed(const char *name, const char *sha256)
{ const struct amd_stoney_firmware_record *r=amd_stoney_firmware_find(name); return r && sha256 && strcmp(r->sha256,sha256)==0; }

bool amd_stoney_firmware_payload_allowed(const char *name,const uint8_t *payload,size_t size)
{
    const struct amd_stoney_firmware_record *r=amd_stoney_firmware_find(name);
    struct sha256_ctx c; uint8_t digest[32];
    if(!r || !payload || size!=r->size || !common_header_allowed(payload,size) || strlen(r->sha256)!=64) return false;
    sha256_init(&c); sha256_update(&c,payload,size); sha256_final(&c,digest);
    for(unsigned i=0;i<32;i++){unsigned hi=hexval(r->sha256[2*i]),lo=hexval(r->sha256[2*i+1]);if(hi>15||lo>15||digest[i]!=(uint8_t)((hi<<4)|lo))return false;}
    return true;
}

bool amd_stoney_firmware_metadata_read(const char *name, const uint8_t *payload,
    size_t size, struct amd_stoney_firmware_metadata *out)
{
    if (!out || !amd_stoney_firmware_payload_allowed(name, payload, size))
        return false;
    out->image_size = le32(payload);
    out->header_size = le32(payload + 4);
    out->ucode_version = le32(payload + 8);
    out->header_version_major = le16(payload + 12);
    out->header_version_minor = le16(payload + 14);
    out->ucode_size = le32(payload + 20);
    out->ucode_offset = le32(payload + 24);
    return true;
}

bool amd_stoney_firmware_stage(const char *name,const uint8_t *payload,size_t size,
    uint64_t destination,void *context,amd_stoney_firmware_write write)
{
    const struct amd_stoney_firmware_record *r=amd_stoney_firmware_find(name);
    if(!r || !payload || !write || size!=r->size || !amd_stoney_firmware_payload_allowed(name,payload,size) || destination>UINT64_MAX-size)
        return false;
    return write(context,destination,payload,size);
}

bool amd_stoney_firmware_stage_ucode(const char *name,const uint8_t *payload,size_t size,
    uint64_t destination,void *context,amd_stoney_firmware_write write)
{
    const struct amd_stoney_firmware_record *r=amd_stoney_firmware_find(name);
    uint32_t offset,ucode_size;
    if(!r || !payload || !write || size!=r->size ||
       !amd_stoney_firmware_payload_allowed(name,payload,size)) return false;
    offset=le32(payload+24); ucode_size=le32(payload+20);
    if(offset>size || ucode_size>size-offset || destination>UINT64_MAX-ucode_size)
        return false;
    return write(context,destination,payload+offset,ucode_size);
}

bool amd_stoney_firmware_stage_for_load_type(const char *name,
    const uint8_t *payload, size_t size, uint64_t destination,
    void *context, amd_stoney_firmware_write write)
{
    if (amd_stoney_firmware_load_type() != AMD_STONEY_FIRMWARE_LOAD_SMU)
        return false;
    return amd_stoney_firmware_stage_ucode(name, payload, size, destination,
                                           context, write);
}
