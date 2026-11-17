#include "crosvm.h"
#include <asm/bootparam.h>
#include <stdio.h>
#include <string.h>

void *guest_ptr(struct guest_memory *m, uint64_t a, size_t n) {
    if (!m || !m->data || a > m->size || n > m->size-a) return NULL;
    return m->data+(size_t)a;
}
static uint16_t rd16(const uint8_t *p) { uint16_t v; memcpy(&v,p,2);return v; }
static uint32_t rd32(const uint8_t *p) { uint32_t v; memcpy(&v,p,4);return v; }
int boot_prepare(struct guest_memory *m, const uint8_t *b, size_t n,
                 const char *c, char *e, size_t z) {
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
    uint32_t limit=rd32(b+0x238);
    size_t command_size=strlen(c)+1;
    if (!limit || command_size>limit || command_size>65536)
        REJECT("kernel command line is too long");
    struct boot_params *bp=guest_ptr(m,0x10000,sizeof(*bp));
    void *command=guest_ptr(m,0x20000,command_size);
    if (!bp || !command || m->size<=0x100000) REJECT("insufficient guest memory");
    memset(bp,0,sizeof(*bp));
    memcpy(&bp->hdr,b+0x1f1,sizeof(bp->hdr));
    bp->hdr.type_of_loader=0xff;
    bp->hdr.loadflags|=0x80;
    bp->hdr.heap_end_ptr=0xfe00;
    bp->hdr.code32_start=0x100000;
    bp->hdr.cmd_line_ptr=0x20000;
    bp->hdr.ramdisk_image=0; bp->hdr.ramdisk_size=0;
    bp->hdr.setup_data=0;
    bp->e820_entries=3;
    bp->e820_table[0]=(struct boot_e820_entry){0,0x9fc00,1};
    bp->e820_table[1]=(struct boot_e820_entry){0x9fc00,0x60400,2};
    bp->e820_table[2]=(struct boot_e820_entry){0x100000,m->size-0x100000,1};
    memcpy(command,c,command_size);
    memcpy(m->data+0x100000,b+offset,n-offset);
    return 0;
#undef REJECT
}
