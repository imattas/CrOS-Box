#include "ahci_issue.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static void put32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}
static uint32_t get32(const uint8_t *p){return p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static void prepare(struct guest_memory *m,struct ahci_receive *r,struct ahci_issue *q,
    uint8_t op,unsigned count,bool write_data){
    memset(m->data,0,m->size);
    put32(m->data+0x400,5|(write_data?0x40:0)|(1u<<16));
    put32(m->data+0x404,0xdeadbeef);put32(m->data+0x408,0x1000);
    uint8_t *f=m->data+0x1000;
    f[0]=0x27;f[1]=0x80;f[2]=op;f[7]=0x40;f[12]=(uint8_t)count;
    put32(f+128,0x4000);put32(f+140,((count?count:256)*512-1)|UINT32_C(0x80000000));
    *r=(struct ahci_receive){.generation=9,.command_list=0x400,.fis_base=0x800,
        .address64=true,.slot=32,.tfd=0x40};
    *q=(struct ahci_issue){0};assert(ahci_issue_init(q,r,1));r->ci=1;
}
int main(void){
    enum { BYTES=256*512 };
    FILE *file=tmpfile();assert(file);
    uint8_t *media=malloc(BYTES),*actual=malloc(BYTES);assert(media && actual);
    for(unsigned i=0;i<BYTES;i++)media[i]=(uint8_t)(i*13+i/512);
    assert(fwrite(media,1,BYTES,file)==BYTES && !fflush(file));
    struct disk_backend disk={fileno(file),BYTES,true};struct ata_device d;
    assert(ata_device_init(&d,&disk));
    assert(ata_device_control(&d,false,4)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_control(&d,false,0)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_run_diagnostics(&d,d.generation) && ata_device_accept_reset(&d,d.generation));
    assert(ata_device_set_multiple(&d,d.generation,2)==ATA_DISK_OK);
    struct guest_memory m={calloc(1,0x30000),0x30000};assert(m.data);
    struct ahci_receive r;struct ahci_issue q;
    struct ahci_issue_gates gates={true,true,true,true,true};
    const uint8_t ops[]={0x20,0x30,0xc4,0xc5};const unsigned counts[]={1,3,0};
    for(unsigned o=0;o<4;o++)for(unsigned n=0;n<3;n++){
        bool write_data=(o&1)!=0;unsigned count=counts[n],sectors=count?count:256,bytes=sectors*512;
        prepare(&m,&r,&q,ops[o],count,write_data);
        if(write_data){for(unsigned i=0;i<bytes;i++)m.data[0x4000+i]=(uint8_t)(o*17+n+i/512);
            memcpy(media,m.data+0x4000,bytes);}
        struct ahci_issue_result result=ahci_issue_step(&q,&gates,&d,&m);
        assert(result.status==AHCI_ISSUE_COMPLETE);
        assert(!r.ci && r.slot==32 && r.tfd==0x40 && r.transferred==bytes);
        assert(get32(m.data+0x404)==bytes && !r.pio_active);
        if(write_data){assert(disk_backend_read(&disk,0,actual,BYTES));assert(!memcmp(actual,media,BYTES));}
        else assert(!memcmp(m.data+0x4000,media,bytes));
        unsigned last=(o>=2 && !(sectors&1))?1024:512;
        assert((m.data[0x830]|((unsigned)m.data[0x831]<<8))==last);
        assert(m.data[0x82f]==(write_data?0xc0:0x40));
        unsigned blocks=(sectors+(o>=2?1u:0u))/(o>=2?2u:1u);
        assert(r.interrupt_status==(write_data?(blocks>1?0x23u:0x21u):0x22u));
    }
    /* Crossing the legacy address limit is IDNF, just like disk capacity.
     * Check all opcodes, including zero-count expansion, before any backend I/O. */
    uint8_t *before=malloc(m.size);assert(before);
    for(unsigned o=0;o<4;o++)for(unsigned zero=0;zero<2;zero++){
        prepare(&m,&r,&q,ops[o],zero?0:3,(o&1)!=0);
        m.data[0x1004]=0xfe;m.data[0x1005]=m.data[0x1006]=0xff;
        m.data[0x1007]=0x4f;
        d.disk.size=UINT64_C(1)<<40; /* Isolate address width from capacity. */
        memcpy(before,m.data,m.size);struct ata_device saved_d=d;
        assert(ahci_issue_step(&q,&gates,&d,&m).status==AHCI_ISSUE_DEVICE_ERROR);
        const uint8_t idnf_fis[20]={0x34,0x40,0x41,0x10};
        assert(!memcmp(m.data+0x840,idnf_fis,sizeof idnf_fis));
        assert(!memcmp(before,m.data,0x840));
        assert(!memcmp(before+0x854,m.data+0x854,m.size-0x854));
        assert(r.ci==1 && r.slot==0 && r.fatal_taskfile && r.tfd==0x1041);
        assert(r.interrupt_status==(UINT32_C(1)<<30) && !r.transferred && !r.pio_active);
        assert(!memcmp(&saved_d,&d,sizeof d));d.disk.size=BYTES;
        assert(disk_backend_read(&disk,0,actual,BYTES) && !memcmp(actual,media,BYTES));
    }
    /* Invalid DMA/completion storage must still stop before publishing IDNF. */
    for(unsigned fault=0;fault<3;fault++){
        prepare(&m,&r,&q,0x30,3,true);
        m.data[0x1004]=0xfe;m.data[0x1005]=m.data[0x1006]=0xff;
        m.data[0x1007]=0x4f;d.disk.size=UINT64_C(1)<<40;
        if(fault==0)put32(m.data+0x108c,511); /* Short PRDT. */
        if(fault==1)r.fis_base=r.command_list; /* Completion aliases headers. */
        if(fault==2)put32(m.data+0x1080,0x800); /* Payload aliases received FIS. */
        memcpy(before,m.data,m.size);struct ahci_receive saved=r;struct ata_device saved_d=d;
        struct ahci_issue_result result=ahci_issue_step(&q,&gates,&d,&m);
        assert(result.status==AHCI_ISSUE_STOP && result.dispatch==AHCI_DMA_READ_REJECTED);
        assert(!memcmp(before,m.data,m.size) && !memcmp(&saved,&r,sizeof r));
        assert(!memcmp(&saved_d,&d,sizeof d));d.disk.size=BYTES;
        assert(disk_backend_read(&disk,0,actual,BYTES) && !memcmp(actual,media,BYTES));
    }
    /* Malformed legacy fields stop; valid out-of-range requests return IDNF. */
    for(unsigned fault=0;fault<9;fault++){
        bool read_case=fault==4 || fault==5;
        uint8_t opcode=read_case?0x20:fault==7?0xc5:fault==8?0x34:0x30;
        prepare(&m,&r,&q,opcode,fault==5?0:3,!read_case);
        if(fault==0)m.data[0x100d]=1;
        if(fault==1)m.data[0x1008]=1;
        if(fault==2)m.data[0x400]&=~0x40;
        if(fault==3){m.data[0x1004]=0xfe;m.data[0x1005]=m.data[0x1006]=0xff;
            m.data[0x1007]=0x4f;d.disk.size=UINT64_C(1)<<40;}
        if(fault==4)m.data[0x1007]=0x41; /* Must not truncate the DEVICE LBA nibble. */
        if(fault==5)put32(m.data+0x108c,511); /* Zero count still needs 128 KiB. */
        if(fault>=6)m.data[0x1004]=254; /* Past actual capacity: ATA IDNF response. */
        memcpy(before,m.data,m.size);struct ahci_receive saved=r;struct ata_device saved_d=d;
        enum ahci_issue_status status=ahci_issue_step(&q,&gates,&d,&m).status;
        if(fault==3 || fault==4 || fault>=6){
            const uint8_t idnf_fis[20]={0x34,0x40,0x41,0x10};
            assert(status==AHCI_ISSUE_DEVICE_ERROR);
            assert(!memcmp(before,m.data,0x840));
            assert(!memcmp(before+0x854,m.data+0x854,m.size-0x854));
            assert(!memcmp(m.data+0x840,idnf_fis,sizeof idnf_fis));
            assert(r.ci==saved.ci && r.fatal_taskfile && r.tfd==0x1041);
            assert(r.interrupt_status==(UINT32_C(1)<<30));
        }else{
            assert(status==AHCI_ISSUE_STOP);
            assert(!memcmp(before,m.data,m.size) && !memcmp(&saved,&r,sizeof r));
        }
        assert(!memcmp(&saved_d,&d,sizeof d));d.disk.size=BYTES;
        assert(disk_backend_read(&disk,0,actual,BYTES) && !memcmp(actual,media,BYTES));
    }
    assert(ata_device_set_multiple(&d,d.generation,0)==ATA_DISK_OK);
    prepare(&m,&r,&q,0xc4,1,false);
    assert(ahci_issue_step(&q,&gates,&d,&m).status==AHCI_ISSUE_DEVICE_ERROR);
    assert(r.ci==1 && r.fatal_taskfile && r.tfd==0x441 && get32(m.data+0x404)==0xdeadbeef);
    free(before);free(m.data);free(media);free(actual);fclose(file);
    puts("AHCI legacy PIO: sectors/multiple, zero=256, real I/O and rejection passed");return 0;
}
