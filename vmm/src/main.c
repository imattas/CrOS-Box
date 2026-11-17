#include "crosvm.h"
#include "nvme.h"
#include "uart.h"
#include <errno.h>
#include <fcntl.h>
#include <linux/kvm.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t stopping;
static struct kvm_run *volatile active_run;
static void stop_signal(int signal_number) {
    (void)signal_number;stopping=1;
    if(active_run)*(volatile uint8_t *)&active_run->immediate_exit=1;
}
static void die(const char *what) { perror(what);exit(1); }
static void checked(int rc,const char *what) { if(rc<0)die(what); }
static uint8_t rtc_index, port61;
static struct uart_device serial;
static uint32_t pci_address;
static struct nvme_device *storage;
static bool nvme_selected(void) {return (pci_address&0x80000000) && (pci_address&0x00ffff00)==0x800 && storage;}
static void storage_irq(void *context,bool level) {
    struct kvm_irq_level irq={.irq=11,.level=level};
    checked(ioctl(*(int*)context,KVM_IRQ_LINE,&irq),"KVM_IRQ_LINE NVMe");
}
static void serial_irq(void *context,bool level) {
    struct kvm_irq_level irq={.irq=4,.level=level};
    checked(ioctl(*(int*)context,KVM_IRQ_LINE,&irq),"KVM_IRQ_LINE serial");
}
static void serial_output(void *context,uint8_t value) {
    (void)context;fputc(value,stdout);fflush(stdout);
}

static uint8_t bcd(int n) { return (uint8_t)((n/10)*16+n%10); }
static uint8_t rtc_read(void) {
    time_t now=time(NULL);struct tm t;gmtime_r(&now,&t);
    switch(rtc_index) {
    case 0:return bcd(t.tm_sec);case 2:return bcd(t.tm_min);case 4:return bcd(t.tm_hour);
    case 6:return bcd(t.tm_wday+1);case 7:return bcd(t.tm_mday);
    case 8:return bcd(t.tm_mon+1);case 9:return bcd(t.tm_year%100);
    case 0x32:return bcd((t.tm_year+1900)/100);
    case 0xa:return 0x26;case 0xb:return 2;case 0xd:return 0x80;
    case 0x15:return 0x80;case 0x16:return 2;
    default:return 0;
    }
}
static uint32_t io_read(uint16_t port,unsigned size) {
    (void)size;
    if(port>=0x3f8 && port<=0x3ff)return uart_read(&serial,port-0x3f8);
    if(port==0x71)return rtc_read();
    if(port==0x61){port61^=0x20;return port61;}
    if(port==0xcf8)return pci_address;
    if(port>=0xcfc && port<=0xcff)return nvme_selected()?
        nvme_config_read(storage,(pci_address&0xfc)+port-0xcfc,size):UINT32_MAX;
    if(port==0x92)return 2;
    return UINT32_MAX;
}
static void io_write(uint16_t port,unsigned size,uint32_t value) {
    (void)size;
    if(port>=0x3f8 && port<=0x3ff)uart_write(&serial,port-0x3f8,value);
    else if(port==0xe9) { fputc(value&255,stdout);fflush(stdout); }
    else if(port==0x70)rtc_index=value&0x7f;
    else if(port==0x61)port61=value;
    else if(port==0xcf8)pci_address=value;
    else if(port>=0xcfc && port<=0xcff && nvme_selected())
        nvme_config_write(storage,(pci_address&0xfc)+port-0xcfc,size,value);
}
static uint8_t *read_kernel(const char *path,size_t *length) {
    int fd=open(path,O_RDONLY|O_CLOEXEC);if(fd<0)die(path);
    struct stat st;checked(fstat(fd,&st),"fstat kernel");
    if(!S_ISREG(st.st_mode)||st.st_size<1||st.st_size>128*1024*1024) {
        fprintf(stderr,"Kernel must be a regular file of at most 128 MiB\n");exit(1);
    }
    *length=(size_t)st.st_size;uint8_t *b=malloc(*length);if(!b)die("malloc kernel");
    size_t done=0;
    while(done<*length) {
        ssize_t n=read(fd,b+done,*length-done);
        if(n<0 && errno==EINTR)continue;
        if(n<=0){fprintf(stderr,"Unable to read complete kernel\n");exit(1);}
        done+=(size_t)n;
    }
    close(fd);return b;
}
static void set_cpu(int kvm,int vcpu,bool smoke) {
    unsigned count=256;
    struct kvm_cpuid2 *cpuid=calloc(1,sizeof(*cpuid)+count*sizeof(struct kvm_cpuid_entry2));
    if(!cpuid)die("calloc cpuid");
    cpuid->nent=count;
    checked(ioctl(kvm,KVM_GET_SUPPORTED_CPUID,cpuid),"KVM_GET_SUPPORTED_CPUID");
    for(unsigned i=0;i<cpuid->nent;i++) {
        struct kvm_cpuid_entry2 *e=&cpuid->entries[i];
        if(e->function==1) {e->ecx|=1u<<31;e->ecx&=~(1u<<21);e->ebx=(e->ebx&0xffff)|1u<<16;}
    }
    checked(ioctl(vcpu,KVM_SET_CPUID2,cpuid),"KVM_SET_CPUID2");free(cpuid);
    struct kvm_sregs s;checked(ioctl(vcpu,KVM_GET_SREGS,&s),"KVM_GET_SREGS");
    struct kvm_regs r={.rflags=2};
    if(smoke) {s.cs.base=0;s.cs.selector=0;r.rip=0x1000;}
    else {
        struct kvm_segment code={.base=0,.limit=0xffffffff,.selector=8,.type=11,
            .present=1,.s=1,.db=1,.g=1};
        struct kvm_segment data=code;data.selector=16;data.type=3;
        s.cs=code;s.ds=s.es=s.fs=s.gs=s.ss=data;
        s.cr0=0x11;s.cr3=0;s.cr4=0;s.efer=0;
        r.rip=0x100000;r.rsi=0x10000;r.rsp=0x90000;
    }
    checked(ioctl(vcpu,KVM_SET_SREGS,&s),"KVM_SET_SREGS");
    checked(ioctl(vcpu,KVM_SET_REGS,&r),"KVM_SET_REGS");
}
int main(int argc,char **argv) {
    const char *kernel=NULL,*command="console=ttyS0,115200 earlyprintk=serial,ttyS0,115200,keep nokaslr acpi=off noapic pci=conf1 root=/dev/nvme0n1p3 rootwait ro init=/sbin/init";
    bool smoke=false;unsigned seconds=45;const char *disk_path=NULL;
    for(int i=1;i<argc;i++) {
        if(!strcmp(argv[i],"--self-test"))smoke=true;
        else if(!strcmp(argv[i],"--kernel") && i+1<argc)kernel=argv[++i];
        else if(!strcmp(argv[i],"--disk") && i+1<argc)disk_path=argv[++i];
        else if(!strcmp(argv[i],"--append") && i+1<argc)command=argv[++i];
        else if(!strcmp(argv[i],"--run-seconds") && i+1<argc) {
            char *end;unsigned long n=strtoul(argv[++i],&end,10);
            if(*end || n<1 || n>86400){fprintf(stderr,"Invalid runtime\n");return 2;}seconds=(unsigned)n;
        } else {fprintf(stderr,"Usage: %s --self-test | --kernel FILE [--disk IMAGE] [--append CMDLINE] [--run-seconds N]\n",argv[0]);return 2;}
    }
    if(!smoke && !kernel){fprintf(stderr,"A kernel or --self-test is required\n");return 2;}
    struct guest_memory mem={.size=512*1024*1024};
    mem.data=mmap(NULL,mem.size,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE,-1,0);
    if(mem.data==MAP_FAILED)die("mmap RAM");
    if(smoke) {
        const char *message="CROS VMM CPU OK\n";size_t p=0x1000;
        mem.data[p++]=0xba;mem.data[p++]=0xf8;mem.data[p++]=3;
        for(const char *c=message;*c;c++){mem.data[p++]=0xb0;mem.data[p++]=*c;mem.data[p++]=0xee;}
        mem.data[p]=0xf4;
    } else {
        size_t n;uint8_t *image=read_kernel(kernel,&n);char error[256];
        if(boot_prepare(&mem,image,n,command,error,sizeof(error))<0){fprintf(stderr,"%s\n",error);free(image);munmap(mem.data,mem.size);return 2;}
        free(image);
    }
    int kvm=open("/dev/kvm",O_RDWR|O_CLOEXEC);if(kvm<0)die("/dev/kvm");
    if(ioctl(kvm,KVM_GET_API_VERSION,0)!=12){fprintf(stderr,"Unsupported KVM API\n");return 1;}
    if(ioctl(kvm,KVM_CHECK_EXTENSION,KVM_CAP_IMMEDIATE_EXIT)<1){fprintf(stderr,"KVM immediate-exit support is required\n");return 1;}
    int vm=ioctl(kvm,KVM_CREATE_VM,0);checked(vm,"KVM_CREATE_VM");
    checked(ioctl(vm,KVM_SET_TSS_ADDR,0xfffbd000UL),"KVM_SET_TSS_ADDR");
    if(!smoke) {
        checked(ioctl(vm,KVM_CREATE_IRQCHIP,0),"KVM_CREATE_IRQCHIP");
        struct kvm_pit_config pit={.flags=KVM_PIT_SPEAKER_DUMMY};
        checked(ioctl(vm,KVM_CREATE_PIT2,&pit),"KVM_CREATE_PIT2");
    }
    uart_init(&serial,smoke?NULL:serial_irq,serial_output,&vm);
    struct nvme_device nvme;int disk_fd=-1;
    if(disk_path) {
        disk_fd=open(disk_path,O_RDONLY|O_CLOEXEC);if(disk_fd<0)die(disk_path);
        struct stat st;checked(fstat(disk_fd,&st),"fstat image");
        if(!S_ISREG(st.st_mode)||st.st_size<512||st.st_size%512) {
            fprintf(stderr,"Disk must be a regular, sector-aligned image file\n");return 2;
        }
        nvme_init(&nvme,&mem,disk_fd,st.st_size,storage_irq,&vm);storage=&nvme;
    }
    struct kvm_userspace_memory_region region={.slot=0,.guest_phys_addr=0,.memory_size=mem.size,.userspace_addr=(uintptr_t)mem.data};
    checked(ioctl(vm,KVM_SET_USER_MEMORY_REGION,&region),"KVM_SET_USER_MEMORY_REGION");
    int vcpu=ioctl(vm,KVM_CREATE_VCPU,0);checked(vcpu,"KVM_CREATE_VCPU");set_cpu(kvm,vcpu,smoke);
    int run_size=ioctl(kvm,KVM_GET_VCPU_MMAP_SIZE,0);checked(run_size,"KVM_GET_VCPU_MMAP_SIZE");
    struct kvm_run *run=mmap(NULL,run_size,PROT_READ|PROT_WRITE,MAP_SHARED,vcpu,0);
    if(run==MAP_FAILED)die("mmap kvm_run");
    active_run=run;
    struct sigaction action={.sa_handler=stop_signal};sigemptyset(&action.sa_mask);
    sigaction(SIGINT,&action,NULL);sigaction(SIGTERM,&action,NULL);sigaction(SIGALRM,&action,NULL);alarm(seconds);
    fprintf(stderr,"CrOS-Box: KVM CPU, 512 MiB RAM, custom boot loader and device bus\n");
    int result=0;unsigned unknown_mmio=0;
    while(!stopping) {
        int rc=ioctl(vcpu,KVM_RUN,0);
        if(rc<0){if(errno==EINTR)continue;perror("KVM_RUN");result=1;break;}
        if(run->exit_reason==KVM_EXIT_IO) {
            uint64_t offset=run->io.data_offset;unsigned size=run->io.size;
            uint64_t bytes=(uint64_t)size*run->io.count;
            if((size!=1 && size!=2 && size!=4)||offset>(unsigned)run_size||bytes>(unsigned)run_size-offset){fprintf(stderr,"Invalid KVM I/O buffer\n");result=1;break;}
            uint8_t *data=(uint8_t*)run+offset;
            for(unsigned i=0;i<run->io.count;i++,data+=size) {
                uint32_t value=0;
                if(run->io.direction==KVM_EXIT_IO_OUT){memcpy(&value,data,size);io_write(run->io.port,size,value);}
                else {value=io_read(run->io.port,size);memcpy(data,&value,size);}
            }
        } else if(run->exit_reason==KVM_EXIT_MMIO) {
            uint64_t address=run->mmio.phys_addr;unsigned len=run->mmio.len;
            if(len>8){fprintf(stderr,"Invalid MMIO size\n");result=1;break;}
            if(storage && address>=storage->bar && address-storage->bar<NVME_BAR_SIZE) {
                uint64_t value=0;
                if(run->mmio.is_write){memcpy(&value,run->mmio.data,len);nvme_mmio_write(storage,address-storage->bar,len,value);}
                else {value=nvme_mmio_read(storage,address-storage->bar,len);memcpy(run->mmio.data,&value,len);}
            } else {
                if(unknown_mmio++<16)fprintf(stderr,"Unimplemented MMIO %s at 0x%llx (%u bytes)\n",run->mmio.is_write?"write":"read",(unsigned long long)address,len);
                if(!run->mmio.is_write)memset(run->mmio.data,0xff,sizeof(run->mmio.data));
            }
        } else if(run->exit_reason==KVM_EXIT_HLT) {fprintf(stderr,"Guest halted\n");break;}
        else if(run->exit_reason==KVM_EXIT_INTR)continue;
        else {fprintf(stderr,"Guest exit reason %u",run->exit_reason);
            if(run->exit_reason==KVM_EXIT_FAIL_ENTRY)fprintf(stderr," hardware=0x%llx",(unsigned long long)run->fail_entry.hardware_entry_failure_reason);
            if(run->exit_reason==KVM_EXIT_INTERNAL_ERROR)fprintf(stderr," suberror=%u",run->internal.suberror);
            fputc('\n',stderr);result=1;break;
        }
    }
    if(stopping)fprintf(stderr,"CrOS-Box: execution stopped by signal/time limit\n");
    if(storage)fprintf(stderr,"NVMe: %llu commands, %llu reads\n",(unsigned long long)storage->commands,(unsigned long long)storage->reads);
    if(disk_fd>=0)close(disk_fd);
    alarm(0);active_run=NULL;munmap(run,run_size);close(vcpu);close(vm);close(kvm);munmap(mem.data,mem.size);return result;
}
