#include "amd_gpu_memory.h"
#include <string.h>
void amd_gpu_memory_translation_cache(struct amd_gpu_memory *m,bool enabled) {
    if(m) { m->cache_enabled=enabled;m->cache_valid=false; }
}
static bool invalidate(void *ctx) {
    struct amd_gpu_memory *m=ctx;if(!m)return false;
    m->cache_valid=false;return true;
}
static bool valid_space(struct amd_gpu_memory_space s) {
    if(!s.bytes)return !s.data && !s.base;
    return s.data && s.base<(UINT64_C(1)<<48) && s.bytes<=(UINT64_C(1)<<48)-s.base;
}
static uint8_t *physical(struct amd_gpu_memory *m,bool system,uint64_t a,size_t n) {
    struct amd_gpu_memory_space *s=system?&m->system:&m->vram;
    if(!s->data || !n || a<s->base || a-s->base>=s->bytes || n>s->bytes-(a-s->base))return NULL;
    return s->data+(size_t)(a-s->base);
}
static bool table_read(void *ctx,uint64_t a,bool system,bool snooped,uint8_t out[8]) {
    struct amd_gpu_memory *m=ctx;uint8_t *p=physical(m,system,a,8);
    /* This backend has no private cache: CPU and GPU use the same host bytes.
     * Thus snooped and unsnooped reads both observe the coherent backing. */
    (void)snooped;
    if(!p)return false;
    memcpy(out,p,8);return true;
}
bool amd_gpu_memory_init(struct amd_gpu_memory *m,struct amd_gpu_memory_space v,
                         struct amd_gpu_memory_space s) {
    if(!m || !valid_space(v) || !valid_space(s) || (!v.bytes && !s.bytes))return false;
    struct amd_gpu_memory next={0};next.vram=v;next.system=s;
    if(!amd_gpu_mmhub_init(&next.hub,m,table_read))return false;
    next.hub.invalidate_context=m;next.hub.invalidate=invalidate;
    *m=next;return true;
}
static uint8_t *translated(struct amd_gpu_memory *m,uint64_t a,size_t n,unsigned access) {
    struct amd_gpu_gart_translation t;
    if(!m || !n || n>4096-(a&4095))return NULL;
    uint64_t page=a&~UINT64_C(4095);
    if(m->cache_enabled && m->cache_valid && m->cache_page==page &&
       m->cache_access==access && m->hub.known==0x7f &&
       !memcmp(m->cache_registers,m->hub.registers,sizeof m->cache_registers)) {
        t=m->cache_translation;t.physical|=a&4095;
        return physical(m,t.system,t.physical,n);
    }
    /* Matching vega10_enum.h: MTYPE_UC=3, not zero (which is MTYPE_NC). */
    if(amd_gpu_mmhub_translate(&m->hub,a,n,access,&t)!=AMD_GART_OK || t.memory_type!=3)return NULL;
    /* UC leaves introduce no device cache. Snoop requests observe shared bytes. */
    uint8_t *p=physical(m,t.system,t.physical,n);
    if(p && m->cache_enabled) {
        m->cache_page=page;m->cache_access=access;m->cache_translation=t;
        m->cache_translation.physical&=~UINT64_C(4095);
        memcpy(m->cache_registers,m->hub.registers,sizeof m->cache_registers);
        m->cache_valid=true;
    }
    return p;
}
bool amd_gpu_memory_read(void *ctx,uint64_t a,void *out,size_t n) {
    if(!out)return false;
    uint8_t *p=translated(ctx,a,n,AMD_GART_READ);if(!p)return false;
    memmove(out,p,n);return true;
}
bool amd_gpu_memory_write(void *ctx,uint64_t a,const void *in,size_t n) {
    if(!in)return false;
    uint8_t *p=translated(ctx,a,n,AMD_GART_WRITE);if(!p)return false;
    memmove(p,in,n);return true;
}
