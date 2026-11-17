#include "nvme.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef _WIN32
#include <io.h>
/* The device runs on one vCPU thread; no other thread uses this descriptor. */
static ssize_t disk_read_at(int fd,void *buffer,size_t size,uint64_t offset) {
    if(offset>INT64_MAX || _lseeki64(fd,(__int64)offset,SEEK_SET)<0)return -1;
    return _read(fd,buffer,(unsigned)size);
}
static ssize_t disk_write_at(int fd,const void *buffer,size_t size,uint64_t offset) {
    if(offset>INT64_MAX || _lseeki64(fd,(__int64)offset,SEEK_SET)<0)return -1;
    return _write(fd,buffer,(unsigned)size);
}
static int disk_flush(int fd){return _commit(fd);}
#else
static ssize_t disk_read_at(int fd,void *buffer,size_t size,uint64_t offset) {
    return pread(fd,buffer,size,(off_t)offset);
}
static ssize_t disk_write_at(int fd,const void *buffer,size_t size,uint64_t offset) {
    return pwrite(fd,buffer,size,(off_t)offset);
}
static int disk_flush(int fd){return fsync(fd);}
#endif

static uint16_t g16(const void *p){uint16_t v;memcpy(&v,p,2);return v;}
static uint32_t g32(const void *p){uint32_t v;memcpy(&v,p,4);return v;}
static uint64_t g64(const void *p){uint64_t v;memcpy(&v,p,8);return v;}
static void p16(void *p,uint16_t v){memcpy(p,&v,2);}
static void p32(void *p,uint32_t v){memcpy(p,&v,4);}
static void p64(void *p,uint64_t v){memcpy(p,&v,8);}

static void update_irq(struct nvme_device *d) {
    bool asserted=false;
    for(unsigned q=0;q<NVME_QUEUES;q++)
        asserted|=d->queues[q].interrupt && d->queues[q].pending;
    asserted &= !(d->mask&1) && !(g16(d->config+4)&0x400);
    if(asserted!=d->irq_asserted) {
        d->irq_asserted=asserted;
        if(d->irq)d->irq(d->irq_context,asserted);
    }
}
void nvme_init(struct nvme_device *d,struct guest_memory *m,int f,uint64_t n,
               void (*cb)(void*,bool),void *ctx) {
    memset(d,0,sizeof(*d));d->memory=m;d->disk_fd=f;d->disk_size=n;
    d->irq=cb;d->irq_context=ctx;d->bar=0xe0000000;
    /* Experimental emulated NVMe identity; not a physical Chromebook SSD. */
    p16(d->config,0x1b36);p16(d->config+2,0x0010);
    p16(d->config+4,6);p32(d->config+8,0x01080201);
    p32(d->config+0x10,d->bar);d->config[0x3c]=11;d->config[0x3d]=1;
    p64(d->registers,63ULL|(1ULL<<16)|(1ULL<<24)|(1ULL<<37));
    p32(d->registers+8,0x00010200);
}
uint32_t nvme_config_read(struct nvme_device *d,unsigned o,unsigned s) {
    if((s!=1&&s!=2&&s!=4)||o>256-s)return UINT32_MAX;
    if(o>=0x10 && o+s<=0x14) {
        uint32_t bar=d->bar_probe?0xffffc000:d->bar;
        return bar>>((o-0x10)*8);
    }
    uint32_t v=0;memcpy(&v,d->config+o,s);return v;
}
void nvme_config_write(struct nvme_device *d,unsigned o,unsigned s,uint32_t v) {
    if((s!=1&&s!=2&&s!=4)||o>256-s)return;
    if(o==0x10 && s==4) {
        d->bar_probe=v==UINT32_MAX;
        if(!d->bar_probe){d->bar=v&0xffffc000;p32(d->config+0x10,d->bar);}
    } else if(o==4 && (s==2||s==4)) {p16(d->config+4,v&0x407);update_irq(d);}
    else if(o==0x3c)d->config[o]=v;
}
static int transfer(struct nvme_device *d,uint64_t prp1,uint64_t prp2,
                    void *data,size_t length,bool to_guest) {
    if(!length || length>131072 || (prp1&3))return -1;
    void *dest[34];size_t sizes[34],count=0,left=length;
    size_t first=4096-(prp1&4095);if(first>left)first=left;
    dest[count]=guest_ptr(d->memory,prp1,first);sizes[count++]=first;
    if(!dest[0])return -1;
    left-=first;
    size_t pages=(left+4095)/4096;
    /* PRP2 is a page-aligned data page for a two-page transfer, but only
       QWORD-aligned when it points to a list. Lists can begin within a page. */
    if(left && (prp2&(pages>1?7:4095)))return -1;
    uint64_t list_address=prp2;unsigned links=0;
    for(size_t i=0;i<pages;i++) {
        uint64_t address=prp2;
        if(pages>1) {
            uint8_t *entry=guest_ptr(d->memory,list_address,8);
            if(!entry)return -1;
            /* The final slot links to another list if data entries remain. */
            while((list_address&4095)==4088 && pages-i>1) {
                if(++links>34)return -1;
                list_address=g64(entry);
                if(list_address&4095)return -1;
                entry=guest_ptr(d->memory,list_address,8);
                if(!entry)return -1;
            }
            address=g64(entry);
            if(list_address>UINT64_MAX-8)return -1;
            list_address+=8;
        }
        size_t chunk=left>4096?4096:left;
        if(address&4095)return -1;
        dest[count]=guest_ptr(d->memory,address,chunk);sizes[count++]=chunk;
        if(!dest[count-1])return -1;
        left-=chunk;
    }
    uint8_t *buffer=data;
    for(size_t i=0;i<count;i++) {
        if(to_guest)memcpy(dest[i],buffer,sizes[i]);else memcpy(buffer,dest[i],sizes[i]);
        buffer+=sizes[i];
    }
    return 0;
}
int nvme_copy_to_guest(struct nvme_device *d,uint64_t prp1,uint64_t prp2,const void *data,size_t length) {
    return transfer(d,prp1,prp2,(void *)data,length,true);
}
static unsigned identify(struct nvme_device *d,const uint8_t *c) {
    uint8_t data[4096]={0};unsigned cns=g32(c+40)&255;
    if(cns==1) {
        p16(data,0x1b36);p16(data+2,0x1b36);
        memset(data+4,' ',20);memcpy(data+4,"CROSBOX00000001",14);
        const char *model=d->writable?"CrOS-Box writable NVMe":"CrOS-Box read-only NVMe";
        memset(data+24,' ',40);memcpy(data+24,model,strlen(model));
        memcpy(data+64,"0.1     ",8);data[77]=5;p16(data+78,1);
        p32(data+80,0x00010200);data[512]=0x66;data[513]=0x44;
        p32(data+516,1);p16(data+2048,1000);
    } else if(cns==0) {
        if(g32(c+4)!=1)return 0xb;
        uint64_t blocks=d->disk_size/512;
        p64(data,blocks);p64(data+8,blocks);p64(data+16,blocks);
        data[130]=9;
    } else if(cns==2) {if(g32(c+4)<1)p32(data,1);}
    else if(cns!=3)return 2;
    return nvme_copy_to_guest(d,g64(c+24),g64(c+32),data,sizeof data)<0?2:0;
}
static unsigned admin(struct nvme_device *d,const uint8_t *c,uint32_t *result) {
    unsigned qid=g32(c+40)&0xffff,depth=(g32(c+40)>>16)+1;
    unsigned flags=g32(c+44);
    switch(c[0]) {
    case 6:return identify(d,c);
    case 5:
        if(!qid||qid>=NVME_QUEUES||depth<2||depth>64||!(flags&1)||flags>>16 ||
           d->queues[qid].cq_size || (g64(c+24)&4095) ||
           !guest_ptr(d->memory,g64(c+24),depth*16))return 2;
        d->queues[qid].cq=g64(c+24);d->queues[qid].cq_size=depth;
        d->queues[qid].phase=1;d->queues[qid].interrupt=flags&2;return 0;
    case 1:
        if(!qid||qid>=NVME_QUEUES||depth<2||depth>64||!(flags&1)||flags>>16!=qid ||
           !d->queues[qid].cq_size||d->queues[qid].sq_size||(g64(c+24)&4095)||
           !guest_ptr(d->memory,g64(c+24),depth*64))return 2;
        d->queues[qid].sq=g64(c+24);d->queues[qid].sq_size=depth;
        d->queues[qid].head=d->queues[qid].tail=0;return 0;
    case 0:if(!qid||qid>=NVME_QUEUES)return 2;
        d->queues[qid].sq_size=0;d->queues[qid].head=d->queues[qid].tail=0;return 0;
    case 4:if(!qid||qid>=NVME_QUEUES||d->queues[qid].sq_size)return 2;
        memset(&d->queues[qid],0,sizeof d->queues[qid]);update_irq(d);return 0;
    case 9:case 10:
        if((g32(c+40)&255)==7)*result=0;
        return 0;
    case 2: {
        uint64_t words=((g32(c+44)&0xffffULL)<<16)|(g32(c+40)>>16);
        size_t bytes=(size_t)(words+1)*4;
        if(bytes>131072)return 2;
        uint8_t *data=calloc(1,bytes);if(!data)return 6;
        int rc=nvme_copy_to_guest(d,g64(c+24),g64(c+32),data,bytes);free(data);return rc<0?2:0;
    }
    case 0xc:return 0xffff;
    case 8:*result=1;return 0;
    default:return 1;
    }
}
static unsigned io_command(struct nvme_device *d,const uint8_t *c) {
    if(g32(c+4)!=1)return 0xb;
    if(c[0]==0)return !d->writable || disk_flush(d->disk_fd)==0?0:4;
    if(c[0]==1 && !d->writable)return 0x20;
    if(c[0]!=1 && c[0]!=2)return 1;
    uint64_t lba=g64(c+40),blocks=(g32(c+48)&0xffff)+1ULL;
    if(lba>d->disk_size/512 || blocks>d->disk_size/512-lba)return 0x80;
    if(blocks>256)return 2;
    size_t bytes=blocks*512;uint8_t data[131072];ssize_t n;
    if(c[0]==1) {
        if(transfer(d,g64(c+24),g64(c+32),data,bytes,false)<0)return 2;
        do {n=disk_write_at(d->disk_fd,data,bytes,lba*512);}while(n<0&&errno==EINTR);
        /* No volatile write cache is advertised: persist before completion. */
        if(n<0 || (size_t)n!=bytes || disk_flush(d->disk_fd)<0)return 4;
        d->writes++;return 0;
    }
    do { n=disk_read_at(d->disk_fd,data,bytes,lba*512); } while(n<0&&errno==EINTR);
    if(n<0||(size_t)n!=bytes)return 4;
    if(nvme_copy_to_guest(d,g64(c+24),g64(c+32),data,bytes)<0)return 2;
    d->reads++;return 0;
}
static void fatal(struct nvme_device *d){p32(d->registers+0x1c,g32(d->registers+0x1c)|2);}
static void process(struct nvme_device *d,unsigned qid) {
    struct nvme_queue *q=&d->queues[qid];
    while(q->head!=q->tail && q->pending<q->cq_size-1) {
        uint8_t *source=guest_ptr(d->memory,q->sq+(uint64_t)q->head*64,64);
        uint8_t *dest=guest_ptr(d->memory,q->cq+(uint64_t)q->cq_tail*16,16);
        if(!source||!dest){fatal(d);return;}
        uint8_t command[64];memcpy(command,source,64);
        q->head=(q->head+1)%q->sq_size;
        uint32_t result=0;unsigned status;
        if(command[1]&0xc0)status=2;
        else status=qid?io_command(d,command):admin(d,command,&result);
        d->commands++;
        if(status==0xffff)continue;
        memset(dest,0,16);p32(dest,result);p16(dest+8,q->head);p16(dest+10,qid);
        p16(dest+12,g16(command+2));p16(dest+14,(status<<1)|q->phase);
        q->pending++;q->cq_tail++;
        if(q->cq_tail==q->cq_size){q->cq_tail=0;q->phase^=1;}
    }
    update_irq(d);
}
uint64_t nvme_mmio_read(struct nvme_device *d,uint64_t o,unsigned s) {
    if((s!=4&&s!=8)||o>4096-s)return 0;
    uint64_t v=0;memcpy(&v,d->registers+o,s);return v;
}
void nvme_mmio_write(struct nvme_device *d,uint64_t o,unsigned s,uint64_t v) {
    if(s!=4&&s!=8)return;
    if(o>=0x1000) {
        if(s!=4||o>=0x1000+NVME_QUEUES*8||o%4||!(g32(d->registers+0x1c)&1))return;
        unsigned qid=(o-0x1000)/8;struct nvme_queue *q=&d->queues[qid];
        if(!q->cq_size||(!(o&4)&&!q->sq_size)){fatal(d);return;}
        if(o&4) {
            if(v>=q->cq_size){fatal(d);return;}
            unsigned consumed=(v+q->cq_size-q->cq_head)%q->cq_size;
            if(consumed>q->pending){fatal(d);return;}
            q->pending-=consumed;q->cq_head=v;update_irq(d);
        } else {if(v>=q->sq_size){fatal(d);return;}q->tail=v;}
        if(q->sq_size)process(d,qid);
        return;
    }
    if(o==0xc){d->mask|=(uint32_t)v;update_irq(d);return;}
    if(o==0x10){d->mask&=~(uint32_t)v;update_irq(d);return;}
    if((o==0x24&&s==4)||(o>=0x28&&o+s<=0x38&&o%4==0)) {
        if(!(g32(d->registers+0x14)&1))memcpy(d->registers+o,&v,s);
        return;
    }
    if(o!=0x14||s!=4)return;
    uint32_t previous=g32(d->registers+0x14);p32(d->registers+0x14,v);
    if(!(v&1)) {
        memset(d->queues,0,sizeof d->queues);p32(d->registers+0x1c,0);update_irq(d);return;
    }
    if(!(previous&1)) {
        unsigned sq=(g32(d->registers+0x24)&0xfff)+1,cq=((g32(d->registers+0x24)>>16)&0xfff)+1;
        uint64_t asq=g64(d->registers+0x28),acq=g64(d->registers+0x30);
        if(sq<2||sq>64||cq<2||cq>64||(asq&4095)||(acq&4095)||
           !guest_ptr(d->memory,asq,sq*64)||!guest_ptr(d->memory,acq,cq*16)||
           ((v>>7)&15)||((v>>16)&15)!=6||((v>>20)&15)!=4) {fatal(d);return;}
        d->queues[0]=(struct nvme_queue){.sq=asq,.cq=acq,.sq_size=sq,.cq_size=cq,.phase=1,.interrupt=true};
        p32(d->registers+0x1c,1);
    }
    if(v&(3<<14))p32(d->registers+0x1c,g32(d->registers+0x1c)|8);
}
