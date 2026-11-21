#include "crosvm.h"
#include <stdio.h>
#include <string.h>

void *guest_ptr(struct guest_memory *m, uint64_t a, size_t n) {
    if (!m || !m->data || a > m->size || n > m->size-a) return NULL;
    return m->data+(size_t)a;
}
static uint16_t rd16(const uint8_t *p) { uint16_t v; memcpy(&v,p,2);return v; }
static uint32_t rd32(const uint8_t *p) { uint32_t v; memcpy(&v,p,4);return v; }
static void wr16(uint8_t *p,uint16_t v) {memcpy(p,&v,2);}
static void wr32(uint8_t *p,uint32_t v) {memcpy(p,&v,4);}
static void wr64(uint8_t *p,uint64_t v) {memcpy(p,&v,8);}
static void e820(uint8_t *p,uint64_t start,uint64_t length,uint32_t type) {
    wr64(p,start);wr64(p+8,length);wr32(p+16,type);
}
int boot_prepare_reserved(struct guest_memory *m, const uint8_t *b, size_t n,
                 const char *c, uint64_t reserve_top, char *e, size_t z) {
#define REJECT(message) do { snprintf(e,z,"%s",message);return -1; } while(0)
    if (n<0x290 || rd16(b+0x1fe)!=0xaa55 || memcmp(b+0x202,"HdrS",4))
        REJECT("not a valid Linux bzImage");
    if (rd16(b+0x206)<0x20a || !(b[0x211]&1))
        REJECT("requires a high-loaded Linux boot protocol >= 2.10");
    size_t offset=((size_t)(b[0x1f1] ? b[0x1f1] : 4)+1)*512;
    uint64_t payload=(uint64_t)rd32(b+0x1f4)*16;
    if (offset>=n || !payload || payload>n-offset) REJECT("truncated kernel payload");
    size_t reserve=rd32(b+0x260);
    if (reserve<n-offset) reserve=n-offset;
    if (!guest_ptr(m,0x100000,reserve)) REJECT("kernel initialization exceeds guest RAM");
    if (reserve_top && ((reserve_top&4095) || (m->size&4095) ||
        reserve_top>m->size-0x100000 || reserve>m->size-0x100000-reserve_top))
        REJECT("top reservation overlaps kernel workspace or is not page aligned");
    uint32_t limit=rd32(b+0x238);
    size_t command_size=strlen(c)+1;
    if (!limit || command_size>limit || command_size>65536)
        REJECT("kernel command line is too long");
    /* Linux x86 boot protocol wire offsets, independent of host OS headers. */
    uint8_t *bp=guest_ptr(m,0x10000,4096);
    void *command=guest_ptr(m,0x20000,command_size);
    if (!bp || !command || m->size<=0x100000) REJECT("insufficient guest memory");
    memset(bp,0,4096);
    memcpy(bp+0x1f1,b+0x1f1,0x7b);
    bp[0x210]=0xff;bp[0x211]|=0x80;
    wr16(bp+0x224,0xfe00);wr32(bp+0x214,0x100000);
    wr32(bp+0x228,0x20000);
    wr32(bp+0x218,0);wr32(bp+0x21c,0);wr64(bp+0x250,0);
    bp[0x1e8]=reserve_top?4:3;
    e820(bp+0x2d0,0,0x9fc00,1);
    e820(bp+0x2e4,0x9fc00,0x60400,2);
    e820(bp+0x2f8,0x100000,m->size-0x100000-reserve_top,1);
    if(reserve_top)e820(bp+0x30c,m->size-reserve_top,reserve_top,2);
    memcpy(command,c,command_size);
    /* Linux 32-bit entry requires a real GDT: BOOT_CS=10h, BOOT_DS=18h.
     * Older kernels reload segments before installing their own table. */
    memset(m->data+0x30000,0,32);
    wr64(m->data+0x30010,UINT64_C(0x00cf9b000000ffff));
    wr64(m->data+0x30018,UINT64_C(0x00cf93000000ffff));
    memcpy(m->data+0x100000,b+offset,n-offset);
    return 0;
#undef REJECT
}
int boot_prepare(struct guest_memory *m,const uint8_t *b,size_t n,
                 const char *c,char *e,size_t z) {
    return boot_prepare_reserved(m,b,n,c,0,e,z);
}
