#include "amd_stoney_firmware.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct memory { uint8_t *p; size_t n, writes; };
static bool write_fw(void *ctx,uint64_t a,const void *p,size_t n)
{ struct memory *m=ctx; if(a>m->n || n>m->n-a)return false; memcpy(m->p+a,p,n);m->writes++;return true; }
static bool reject_fw(void *ctx,uint64_t a,const void *p,size_t n)
{ (void)ctx; (void)a; (void)p; (void)n; return false; }
static uint8_t *load_file(const char *path,size_t *size)
{
    FILE *f=fopen(path,"rb"); long n; uint8_t *p;
    if(!f || fseek(f,0,SEEK_END) || (n=ftell(f))<0 || fseek(f,0,SEEK_SET)){if(f)fclose(f);return NULL;}
    p=(uint8_t *)malloc((size_t)n);
    if(!p || fread(p,1,(size_t)n,f)!=(size_t)n){free(p);p=NULL;}
    fclose(f); if(size)*size=p?(size_t)n:0; return p;
}
static uint32_t le32(const uint8_t *p)
{ return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24); }
int main(void)
{
    size_t n=0; const struct amd_stoney_firmware_record *r=amd_stoney_firmware_records(&n);
    assert(r && n==8);
    for(size_t i=0;i<n;++i){
        assert(amd_stoney_firmware_find(r[i].name)==&r[i]);
        assert(r[i].embedded_in_kern_a);
        assert(amd_stoney_firmware_size_allowed(r[i].name,r[i].size));
        assert(amd_stoney_firmware_sha256_allowed(r[i].name,r[i].sha256));
        assert(!amd_stoney_firmware_size_allowed(r[i].name,r[i].size+1));
        assert(!amd_stoney_firmware_sha256_allowed(r[i].name,"0"));
    }
    assert(!amd_stoney_firmware_find(NULL));
    assert(!amd_stoney_firmware_find("amdgpu/stoney_unknown.bin"));
    assert(amd_stoney_firmware_load_type()==AMD_STONEY_FIRMWARE_LOAD_SMU);
    for(size_t i=0;i<n;++i){
        char path[128]; const char *leaf=strrchr(r[i].name,'/'); size_t bytes=0;
        assert(leaf && snprintf(path,sizeof path,"logs/grunt-builtin-firmware/amdgpu_%s",leaf+1)>0);
        uint8_t *blob=load_file(path,&bytes), *dst=calloc(1,r[i].size+1);
        assert(blob && dst && bytes==r[i].size);
        assert(amd_stoney_firmware_payload_allowed(r[i].name,blob,bytes));
        struct memory fm={dst,r[i].size+1,0};
        uint32_t off=le32(blob+24), ucode=le32(blob+20);
        struct amd_stoney_firmware_metadata meta;
        assert(amd_stoney_firmware_metadata_read(r[i].name,blob,bytes,&meta));
        assert(meta.image_size==bytes && meta.header_size==le32(blob+4));
        assert(meta.ucode_version==le32(blob+8) && meta.ucode_size==ucode && meta.ucode_offset==off);
        assert(amd_stoney_firmware_stage_ucode(r[i].name,blob,bytes,0,&fm,write_fw));
        assert(fm.writes==1 && ucode>0 && dst[0]==blob[off]);
        free(blob); free(dst);
    }
    size_t official_size=0; uint8_t *payload=load_file("logs/grunt-builtin-firmware/amdgpu_stoney_sdma.bin",&official_size);
    uint8_t *backing=calloc(1,r[0].size+32);
    assert(payload && official_size==r[0].size && backing);
    assert(amd_stoney_firmware_payload_allowed(r[0].name,payload,official_size));
    assert(!amd_stoney_firmware_metadata_read(r[0].name,payload,official_size,NULL));
    payload[0]^=1;
    assert(!amd_stoney_firmware_payload_allowed(r[0].name,payload,official_size));
    payload[0]^=1;
    payload[4]=0xff;
    assert(!amd_stoney_firmware_payload_allowed(r[0].name,payload,official_size));
    payload[4]=0x34;
    struct memory m={backing,r[0].size+32,0};
    assert(amd_stoney_firmware_stage(r[0].name,payload,r[0].size,16,&m,write_fw));
    assert(m.writes==1 && backing[16]==payload[0]);
    memset(backing,0,r[0].size+32); m.writes=0;
    assert(amd_stoney_firmware_stage_ucode(r[0].name,payload,r[0].size,0,&m,write_fw));
    assert(m.writes==1 && backing[0]==payload[0x100] && backing[1]==payload[0x101]);
    assert(backing[0]!=payload[0]);
    memset(backing,0,r[0].size+32); m.writes=0;
    assert(amd_stoney_firmware_stage_for_load_type(r[0].name,payload,r[0].size,0,&m,write_fw));
    assert(m.writes==1 && backing[0]==payload[0x100] && backing[1]==payload[0x101]);
    assert(!amd_stoney_firmware_stage(r[0].name,payload,r[0].size-1,16,&m,write_fw));
    assert(!amd_stoney_firmware_stage("amdgpu/missing.bin",payload,r[0].size,16,&m,write_fw));
    assert(!amd_stoney_firmware_stage(r[0].name,payload,r[0].size,33,&m,write_fw));
    assert(!amd_stoney_firmware_stage(r[0].name,payload,r[0].size,UINT64_MAX,&m,write_fw));
    assert(!amd_stoney_firmware_stage(r[0].name,payload,r[0].size,16,&m,reject_fw));
    assert(!amd_stoney_firmware_stage_ucode(r[0].name,payload,r[0].size,UINT64_MAX,&m,write_fw));
    assert(m.writes==1);
    free(payload); free(backing);
    puts("Stoney embedded firmware manifest identity and rejection tests passed");
    return 0;
}
