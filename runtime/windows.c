/* Native Windows CPU backend. No Linux or external VM process is used. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <winhvemulation.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "uart.h"
#include "crosvm.h"
#include "legacy.h"
#include "nvme.h"
#include "firmware.h"
#include "../devices/acpi/acpi_pm_timer.h"
#include "amd_spi.h"
#include "spi_nor.h"
#include "dw_i2c.h"
#include "amd_gpio.h"
#include "cr50.h"
#include "tpm_engine.h"
#include "tpm_boot.h"
#include "amd_gpu_probe.h"
#include "amd_stoney_pci.h"
#include "amd_cpu_policy.h"
#include "virtio_gpu_pci.h"
#include "virtio_gpu_control.h"
#include "virtio_net_pci.h"
#include "virtio_net_runtime.h"
#include "../devices/net/virtio_npcap_backend.h"
#include "../devices/net/windows_nic_link.h"
#include "kbl_gpu_pci.h"
#include "cml_gpu_pci.h"
#include "../devices/i915/babymega_i915_identity.h"
#include "../devices/i915/atlas_i915_identity.h"
#include "kbl_host_bridge.h"
#include "win_display.h"
#include "ps2_keyboard.h"
#include "ps2_mouse.h"
#include "e1000_bus.h"
#include "e1000_mdic.h"
#include "e1000_phy_status.h"
#include "e1000_tx_dma.h"
#include "e1000_rx_dma.h"
#include "e1000_rx_control.h"
#include "e1000_loopback.h"
#include "e1000_loopback_peer.h"
#include "../devices/e1000/e1000_host_packet.h"
#include "../devices/e1000/e1000_host_link.h"
#include "ahci_pci.h"
#include "link_ahci_profile.h"
#include "ata_device.h"
#include "sata_phy.h"
/* The native Windows target is built from one translation-unit source list;
 * retain the tested PHY slice in that owner without a second build target. */
#include "../devices/e1000/e1000_phy_status.c"
#include "../devices/e1000/e1000_loopback.c"
#include "../devices/e1000/e1000_loopback_peer.c"
#include "../devices/e1000/e1000_host_packet.c"
#include "../devices/e1000/e1000_host_link.c"
#include "../devices/i915/kbl_host_bridge.c"
#include "../devices/i915/cml_gpu_pci.c"
#include "../devices/i915/cml_graphics_mmio.c"
#include "../devices/i915/cml_gmadr.c"
#include "../devices/i915/cml_gtt_bus.c"
#include "../devices/i915/cml_igd_memory.c"
#include "ec_lpc.h"
#include "ec_read_commands.h"
#include "ec_eve_profile.h"
#include "ec_pd_identity.h"
#include "ec_panic.h"
#include "ec_console.h"
#include "ec_pd_power.h"
#include "ec_pd_discovery.h"
#include "ec_pd_hash.h"
#include "ec_version.h"
_Static_assert(CR50_FIFO_SIZE == TPM_ENGINE_MAX_MESSAGE, "TPM engine/transport capacity mismatch");
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <conio.h>
#include <share.h>

struct machine {
    uint8_t *ec_flash;
    struct ec_version *ec_version;
    struct ec_lpc ec;
    struct ec_events ec_events;
    struct ec_motion ec_motion;
    struct ec_pd_identity ec_pd_identity;
    struct ec_panic ec_panic;
    struct ec_console ec_console;
    struct ec_pd_power ec_pd_power;
    struct ec_pd_discovery ec_pd_discovery;
    struct ec_pd_hash ec_pd_hash;
    struct ec_read_backend ec_backend;
    unsigned ec_logs;
    bool ps2_enabled;
    struct ps2_keyboard keyboard;
    bool mouse_enabled;
    struct ps2_mouse mouse;
    int64_t pointer_x,pointer_y;
    uint8_t pointer_buttons;
    bool debug_stack;
    bool gpu_probe;
    bool stoney_gpu_probe;
    bool stoney_fuse_override;
    uint32_t stoney_fuse_value;
    bool virtio_probe;
    bool virtio_2d;
    bool virtio_net_probe;
    bool virtio_net_npcap;
    bool virtio_net_fcs_absence_asserted;
    bool kbl_gpu_probe;
    bool kbl_eve_inferred;
    bool cml_gpu_probe;
    bool babymega_i915_identity_probe;
    bool atlas_i915_identity_probe;
    bool cml_gpu_preassigned;
    bool cml_gpu_pvinfo;
    bool cml_gpu_inferred;
    bool e1000_probe;
    bool e1000_loopback;
    bool e1000_loopback_peer;
    bool e1000_npcap;
    struct e1000_npcap_provider e1000_npcap_provider;
    struct e1000_host_packet e1000_host_packet;
    struct e1000_host_link e1000_host_link;
    struct e1000_host_packet virtio_host_packet;
    struct virtio_npcap_backend virtio_npcap;
    struct virtio_npcap_filter_context {
        struct e1000_npcap_provider *provider;
        struct e1000_host_packet *packet;
    } virtio_npcap_filter;
    bool display_requested;
    struct win_display *display;
    struct virtio_gpu_2d *virtio_core;
    uint64_t virtio_commands;
    bool tpm_polling;
    struct virtio_gpu_pci *virtio_gpu;
    struct virtio_net_pci *virtio_net;
    unsigned virtio_net_config_logs,virtio_net_mmio_logs;
    struct gen9_gtt_window *kbl_window;
    struct kbl_gpu_pci kbl_gpu;
    struct kbl_host_bridge kbl_host;
    struct gen9_gtt_window *cml_window;
    struct cml_gpu_pci cml_gpu;
    struct cml_host_bridge cml_host;
    void *gpu_memory;
    struct amd_gpu_probe gpu;
    struct amd_stoney_pci stoney_gpu;
    struct e1000_eecd e1000_eecd;
    struct e1000_interrupt e1000_interrupt;
    struct e1000_mdic e1000_mdic;
    struct e1000_phy_status e1000_phy;
    struct e1000_bus e1000;
    struct e1000_tx_ring e1000_tx_ring;
    struct e1000_rx_ring e1000_rx_ring;
    struct e1000_loopback e1000_loopback_queue;
    struct e1000_loopback_peer e1000_peer;
    bool e1000_tx_enabled,e1000_tx_programming;
    bool e1000_tx_kick;
    bool e1000_rx_enabled,e1000_rx_programming;
    unsigned gpu_config_logs,gpu_mmio_logs;
    WHV_PARTITION_HANDLE partition;
    WHV_EMULATOR_HANDLE emulator;
    HANDLE finished;
    volatile LONG stopping;
    unsigned seconds;
    ULONGLONG deadline_ms;
    bool reset_requested;
    bool picasso_bootblock;
    unsigned resets;
    struct uart_device uart;
    struct guest_memory memory;
    struct legacy legacy;
    struct dw_i2c i2c;
    struct amd_gpio gpio;
    struct cr50 cr50;
    struct cr50_i2c cr50_bus;
    bool cr50_bus_fault;
    uint8_t rtc_index;
    uint8_t cmos[128];
    HANDLE nvram;
    uint32_t pci_address;
    uint16_t pm_enable,pm_control;
    uint64_t pm_timer_origin_ns;
    struct nvme_device nvme;
    int disk_fd;
    struct nvme_device target;
    int target_fd;
    bool link_ahci;
    bool link_ahci_reset_blocked;
    struct ahci_pci link_ahci_pci;
    struct ahci_hba link_ahci_hba;
    struct ahci_interrupt link_ahci_irq;
    struct ahci_engine link_ahci_engine;
    struct ahci_port link_ahci_port;
    struct ahci_receive link_ahci_receive;
    struct ata_device link_ahci_disk;
    struct sata_phy link_ahci_phy;
    int link_ahci_fd;
    uint64_t link_ahci_size;
    uint64_t iterations,interrupts,cancellations;
    bool serial_stdin;
    uint8_t *flash;
    HANDLE flash_file;
    uint8_t lpc_config[256],smbus_config[256];
    struct amd_spi spi;
    struct spi_nor nor;
    uint8_t fch_pm_index;
};
static bool stoney_dma_read(void *context,uint64_t address,void *out,size_t length)
{
    struct machine *m=context; void *p;
    if(!m||!out||(p=guest_ptr(&m->memory,address,length))==NULL)return false;
    memcpy(out,p,length);return true;
}
static bool stoney_dma_write(void *context,uint64_t address,const void *in,size_t length)
{
    struct machine *m=context; void *p;
    if(!m||!in||(p=guest_ptr(&m->memory,address,length))==NULL)return false;
    memcpy(p,in,length);return true;
}
static bool stoney_pcie_read(void *context,uint32_t index,uint32_t *value)
{
    struct machine *m=context;
    if(!m||!value||!m->stoney_fuse_override||index!=0xc0014044U)return false;
    *value=(m->stoney_fuse_value&0xfU)<<9;
    return true;
}
static bool stoney_pcie_write(void *context,uint32_t index,uint32_t value)
{
    (void)context;(void)index;(void)value;
    return false;
}
static bool ec_flash_read(void *ctx,uint32_t offset,uint8_t *out,size_t size) {
    struct machine *m=ctx;
    if(!m->ec_flash||offset>EVE_EC_FLASH_SIZE||size>EVE_EC_FLASH_SIZE-offset)return false;
    memcpy(out,m->ec_flash+offset,size);return true;
}
static bool ec_dispatch(void *ctx,uint16_t cmd,uint8_t version,const uint8_t *p,size_t n,struct ec_packet_reply *reply) {
    struct machine *m=ctx;
    bool ok=cmd==2?ec_version_command(m->ec_version,cmd,version,p,n,reply):
        cmd==0x111?ec_pd_hash_command(&m->ec_pd_hash,cmd,version,p,n,reply):
        cmd==0x113?ec_pd_discovery_command(&m->ec_pd_discovery,cmd,version,p,n,reply):
        cmd==0x103?ec_pd_power_command(&m->ec_pd_power,cmd,version,p,n,reply):
        (cmd==0x97||cmd==0x98)?ec_console_command(&m->ec_console,cmd,version,p,n,reply):
        cmd==0xd3?ec_panic_command(&m->ec_panic,cmd,version,p,n,reply):
        cmd==0x112?ec_pd_identity_command(&m->ec_pd_identity,cmd,version,p,n,reply):
        cmd==0x2b?ec_motion_command(&m->ec_motion,cmd,version,p,n,reply):
        ec_event_command_known(cmd)?ec_event_commands(&m->ec_events,cmd,version,p,n,reply):
        ec_read_commands(&m->ec_backend,cmd,version,p,n,reply);
    fprintf(stderr,"EC LPC command=0x%04x version=%u request=%zu %s",cmd,version,n,ok?"response prepared":"unsupported");
    if(ok)fprintf(stderr," result=%u response=%zu",reply->result,reply->size);
    if(!ok&&cmd==0x2b&&n>=2)fprintf(stderr," subcommand=%u requested_sensors=%u",p[0],p[1]);
    if(!ok&&cmd==8&&n>=(version?2u:1u))fprintf(stderr," queried_command=0x%04x",p[0]|(version?(unsigned)p[1]<<8:0));
    fprintf(stderr,"\n");
    if(!ok&&cmd==0x117&&n>=8)fprintf(stderr,"EC PD mode request: command=%u svid=0x%04x opos=%u port=%u\n",
        (unsigned)p[0]|(unsigned)p[1]<<8|(unsigned)p[2]<<16|(unsigned)p[3]<<24,
        p[4]|(unsigned)p[5]<<8,p[6],p[7]);
    return ok;
}
static bool virtio_probe_dma(void *ctx,uint64_t a,size_t n,bool write) {
    struct machine *m=ctx;(void)write;return a<=m->memory.size && n<=m->memory.size-a;
}
static bool virtio_probe_place(void *ctx,uint64_t a,size_t n) {
    (void)ctx;return a>=0xd2000000 && a<0xd2010000 && n<=0xd2010000-a;
}
static bool virtio_net_probe_dma(void *ctx,uint64_t a,size_t n,bool write) {
    struct machine *m=ctx;(void)write;
    return m&&m->memory.data&&a<=m->memory.size&&n<=m->memory.size-a;
}
static bool virtio_net_probe_place(void *ctx,uint64_t a,size_t n) {
    (void)ctx;return virtio_net_runtime_place_valid(a,n);
}
static void virtio_net_probe_irq(void *ctx,bool level) {
    legacy_irq(&((struct machine *)ctx)->legacy,VIRTIO_NET_RUNTIME_IRQ,level);
}
static bool virtio_npcap_install_filter(void *ctx,const char *expression) {
    struct machine *m=ctx;
    if(!m||!expression||!m->virtio_npcap_filter.provider||
       !m->virtio_npcap_filter.packet||!m->virtio_npcap_filter.packet->open)
        return false;
    return e1000_npcap_provider_install_filter(
        m->virtio_npcap_filter.provider,m->virtio_npcap_filter.packet->handle,
        expression)==E1000_HOST_PACKET_OK;
}
static bool cml_gpu_dma_allow(void *ctx,uint64_t a,size_t n,bool write) {
    struct machine *m=ctx;(void)write;
    return m && m->memory.data && a<=m->memory.size && n<=m->memory.size-a;
}
static void virtio_probe_irq(void *ctx,bool level) {legacy_irq(&((struct machine *)ctx)->legacy,10,level);}
static bool virtio_probe_config(void *ctx,unsigned o,unsigned n,bool write,uint64_t *v) {
    (void)ctx;if(n!=4 || (o&3) || o>=16)return false;
    if(write)return o==4 && *v==0; /* no dynamic display events in discovery probe */
    *v=o==8?1:0;return true; /* one proposed scanout, no capsets/events */
}
static bool virtio_backing_dma(void *ctx,uint64_t a,size_t n,bool write) {
    return virtio_gpu_pci_payload_allowed(((struct machine *)ctx)->virtio_gpu,a,n,write);
}
static bool virtio_probe_reset(void *ctx) {
    struct machine *m=ctx;
    virtio_gpu_2d_reset(m->virtio_core);win_display_clear(m->display);return true;
}
static bool display_cursor(struct machine *m) {
    if(!m->display)return true;
    struct virtio_gpu_cursor_info info;
    if(!virtio_gpu_2d_cursor_info(m->virtio_core,&info))return false;
    if(!info.resource_id)return win_display_cursor(m->display,NULL,0,0,0,0,0,0);
    uint8_t pixels[64*64*4];
    fprintf(stderr,"Windows cursor resource=%u format=%u position=%u,%u hotspot=%u,%u\n",
        info.resource_id,info.format,info.x,info.y,info.hot_x,info.hot_y);
    return virtio_gpu_2d_cursor_pixels(m->virtio_core,pixels,sizeof pixels)&&
        win_display_cursor(m->display,pixels,sizeof pixels,info.format,info.x,info.y,info.hot_x,info.hot_y);
}
static bool display_scanout(struct machine *m,uint32_t opcode) {
    if(!m->display)return true;
    struct virtio_gpu_frame_info info;
    if(!virtio_gpu_2d_frame_info(m->virtio_core,&info)){win_display_clear(m->display);return true;}
    size_t n=(size_t)info.width*info.height*4;void *pixels=malloc(n);if(!pixels)return false;
    bool ok=virtio_gpu_2d_frame(m->virtio_core,pixels,n)&&
        win_display_frame(m->display,pixels,n,info.width,info.height,info.format);
    free(pixels);if(ok)ok=display_cursor(m);
    if(ok&&opcode==0x104)fprintf(stderr,"Windows scanout presented %ux%u format=%u resource=%u\n",info.width,info.height,info.format,info.resource_id);
    return ok;
}
static bool virtio_probe_commands(struct machine *m) {
    int queue;
    while((queue=virtio_gpu_pci_hint(m->virtio_gpu))>=0) {
      for(;;) {
        uint8_t request[65536];size_t bytes=0,capacity=0;
        int result=virtio_gpu_pci_take(m->virtio_gpu,(unsigned)queue,request,sizeof(request),&bytes,&capacity);
        if(result==0)break;
        if(result<0){fprintf(stderr,"VirtIO GPU queue %d DMA/descriptor access rejected\n",queue);return false;}
        uint32_t opcode=UINT32_MAX;if(bytes>=4)memcpy(&opcode,request,4);
        if(m->virtio_2d) {
            bool completed=queue==1 ?
                (capacity==0&&virtio_gpu_cursor_control(m->virtio_gpu,m->virtio_core,request,bytes)):
                virtio_gpu_control(m->virtio_gpu,m->virtio_core,(unsigned)queue,request,bytes,1024,768);
            if(!completed) {
                fprintf(stderr,"VirtIO GPU command rejected queue=%d opcode=0x%x request=%zu response-capacity=%zu; no completion\n",queue,opcode,bytes,capacity);return false;
            }
            if(++m->virtio_commands<=128)fprintf(stderr,"VirtIO GPU completed queue=%d opcode=0x%x after device operation and DMA preflight\n",queue,opcode);
            if(queue==1) {
                if(!display_cursor(m)){fprintf(stderr,"Windows cursor presenter failed after completed GPU operation\n");return false;}
                fprintf(stderr,"VirtIO cursor state applied opcode=0x%x\n",opcode);
            }
            if(opcode>=0x102&&opcode<=0x104&&!display_scanout(m,opcode)) {
                fprintf(stderr,"Windows presenter failed after completed GPU operation\n");return false;
            }
            continue;
        }
        fprintf(stderr,"VirtIO GPU unsupported command queue=%d opcode=0x%x request=%zu response-capacity=%zu; no completion\n",queue,opcode,bytes,capacity);
        return false;
      }
    }
    return true;
}
static bool flash_store(struct machine *m,size_t offset,const uint8_t *data,size_t size) {
    if(!m->flash_file || size>SPI_NOR_SIZE || offset>SPI_NOR_SIZE+32-size)return false;
    LARGE_INTEGER pos;pos.QuadPart=(LONGLONG)offset;DWORD written=0;
    return SetFilePointerEx(m->flash_file,pos,NULL,FILE_BEGIN) &&
        WriteFile(m->flash_file,data,(DWORD)size,&written,NULL) && written==size && FlushFileBuffers(m->flash_file);
}
static bool flash_commit(void *context,size_t offset,const uint8_t *data,size_t size) {
    if(offset>SPI_NOR_SIZE || size>SPI_NOR_SIZE-offset)return false;
    return flash_store(context,32+offset,data,size);
}
static bool flash_commit_status(void *context,uint8_t first,uint8_t second) {
    uint8_t bytes[]={first,second};return flash_store(context,16,bytes,sizeof bytes);
}
static uint8_t *flash_pci(struct machine *m) {
    if(!m->flash || !(m->pci_address&0x80000000))return NULL;
    switch(m->pci_address&0x00ffff00) {
    case 0xa000:return m->smbus_config;
    case 0xa300:return m->lpc_config;
    default:return NULL;
    }
}
static bool flash_transfer(void *context,uint8_t opcode,const uint8_t *tx,size_t nt,uint8_t *rx,size_t nr) {
    struct machine *m=context;
    if(opcode==0x9f && !nt) {
        const uint8_t id[]={0xef,0x40,0x18};
        for(size_t i=0;i<nr;i++)rx[i]=i<sizeof id?id[i]:0xff;
        return true;
    }
    return spi_nor_transfer(&m->nor,opcode,tx,nt,rx,nr);
}
static void input(struct machine *m) {
    if(!m->serial_stdin || m->uart.count==sizeof m->uart.rx)return;
    HANDLE handle=GetStdHandle(STD_INPUT_HANDLE);DWORD type=GetFileType(handle);
    uint8_t bytes[256];DWORD count=0,room=(DWORD)(sizeof m->uart.rx-m->uart.count);
    if(type==FILE_TYPE_PIPE) {
        DWORD available;
        if(!PeekNamedPipe(handle,NULL,0,NULL,&available,NULL)||!available)return;
        if(room>available)room=available;
        if(!ReadFile(handle,bytes,room,&count,NULL))return;
    } else if(type==FILE_TYPE_CHAR && _kbhit()) {
        int c=_getch();if(c==0||c==0xe0){if(_kbhit())(void)_getch();return;}
        bytes[0]=(uint8_t)c;count=1;
    }
    if(count)uart_receive(&m->uart,bytes,count);
}
static struct nvme_device *nvme_selected(struct machine *m) {
    if(!(m->pci_address&0x80000000))return NULL;
    unsigned device=m->pci_address&0x00ffff00;
    if(device==0x800 && m->disk_fd>=0)return &m->nvme;
    if(device==0x1000 && m->target_fd>=0)return &m->target;
    return NULL;
}
static bool link_ahci_init(struct machine *m) {
    if(!m || !m->link_ahci || m->link_ahci_fd<0 || !m->memory.data)return false;
    memset(&m->link_ahci_pci,0,sizeof m->link_ahci_pci);
    memset(&m->link_ahci_hba,0,sizeof m->link_ahci_hba);
    memset(&m->link_ahci_irq,0,sizeof m->link_ahci_irq);
    memset(&m->link_ahci_engine,0,sizeof m->link_ahci_engine);
    memset(&m->link_ahci_port,0,sizeof m->link_ahci_port);
    memset(&m->link_ahci_receive,0,sizeof m->link_ahci_receive);
    memset(&m->link_ahci_disk,0,sizeof m->link_ahci_disk);
    memset(&m->link_ahci_phy,0,sizeof m->link_ahci_phy);
    struct disk_backend backend={m->link_ahci_fd,m->link_ahci_size,false};
    m->link_ahci_receive.slot=32;m->link_ahci_receive.tfd=0x7f;
    uint32_t *sources[32]={&m->link_ahci_receive.interrupt_status};
    uint32_t masks[32]={0x7dc0007f};struct ahci_port *ports[32]={&m->link_ahci_port};
    struct sata_phy *phys[32]={&m->link_ahci_phy};
    if(!ata_device_init(&m->link_ahci_disk,&backend) ||
       !ata_device_set_serial(&m->link_ahci_disk,"CROSBOX-LINK-0001") ||
       !ahci_engine_init(&m->link_ahci_engine,&m->link_ahci_receive,&m->memory,&m->link_ahci_disk,1) ||
       !ahci_interrupt_init(&m->link_ahci_irq,1,sources,masks))return false;
    m->link_ahci_port=(struct ahci_port){&m->link_ahci_engine,&m->link_ahci_irq,0};
    if(!ahci_hba_init(&m->link_ahci_hba,&m->link_ahci_irq,ports) ||
       !sata_phy_init(&m->link_ahci_phy,0) ||
       !ahci_hba_bind_phys(&m->link_ahci_hba,phys) ||
       !ahci_pci_init(&m->link_ahci_pci,&m->link_ahci_hba,0x1000,UINT64_C(0xd3000000)))return false;
    return true;
}
/* Deliberately stop where the current AHCI model requires a device-reset FIS
 * interrupt policy. The Link owner's observed reset-response I-bit is not
 * available, so this runtime never picks one on behalf of the guest. */
static bool link_ahci_service(struct machine *m) {
    if(!m || !m->link_ahci)return true;
    struct ahci_engine *engine=&m->link_ahci_engine;
    if(m->link_ahci_hba.reset_requested && !ahci_hba_reset_step(&m->link_ahci_hba)) {
        fprintf(stderr,"Link AHCI HBA reset transition unsupported; no reset completion fabricated\n");
        m->link_ahci_reset_blocked=true;return false;
    }
    if(engine->reset_pending && engine->reset_hardware) {
        enum sata_phy_result phy=ahci_pci_phy_step(&m->link_ahci_pci,0,3);
        if(phy==SATA_PHY_REJECTED || phy==SATA_PHY_UNSUPPORTED) {
            fprintf(stderr,"Link AHCI PHY reset transition unsupported (%u)\n",(unsigned)phy);
            m->link_ahci_reset_blocked=true;return false;
        }
        if(phy==SATA_PHY_READY) {
            enum ahci_reset_progress progress=ahci_pci_reset_progress(&m->link_ahci_pci,1,0,AHCI_RESET_INTERRUPT_UNKNOWN);
            if(progress==AHCI_RESET_NEEDS_INTERRUPT) {
                fprintf(stderr,"Link AHCI reset response requires an evidence-backed I-bit policy; stopping before completion\n");
                m->link_ahci_reset_blocked=true;return false;
            }
            if(progress==AHCI_RESET_STOP || progress==AHCI_RESET_STALE) {
                fprintf(stderr,"Link AHCI reset progress stopped (%u)\n",(unsigned)progress);
                m->link_ahci_reset_blocked=true;return false;
            }
        }
    }
    struct ahci_issue_result issue=ahci_pci_step(&m->link_ahci_pci,1,0);
    if(issue.status==AHCI_ISSUE_STOP || issue.status==AHCI_ISSUE_INVALID) {
        fprintf(stderr,"Link AHCI command processing stopped status=%u dispatch=%u\n",
            (unsigned)issue.status,(unsigned)issue.dispatch);
        m->link_ahci_reset_blocked=true;return false;
    }
    if(ahci_pci_interrupt(&m->link_ahci_pci)) {
        fprintf(stderr,"Link AHCI INTx is pending but Link PCH/IOAPIC routing is not established; refusing guessed delivery\n");
        m->link_ahci_reset_blocked=true;return false;
    }
    return true;
}
static void storage_irq(void *context,bool level) {legacy_irq(&((struct machine*)context)->legacy,6,level);}
static void target_irq(void *context,bool level) {legacy_irq(&((struct machine*)context)->legacy,13,level);}
static void e1000_irq(void *context,bool level) {legacy_irq(&((struct machine*)context)->legacy,10,level);}
/* AMDI0010's ACCESS_INTR_MASK driver quirk toggles the mask to retrigger
 * pending completion/error conditions on this board's edge-triggered route. */
static void i2c_irq(void *context,bool level) {legacy_irq(&((struct machine*)context)->legacy,11,level);}
static void gpio_irq(void *context,bool level) {legacy_irq(&((struct machine*)context)->legacy,7,level);}
static void cr50_ready(void *context,bool high) {amd_gpio_input(&((struct machine*)context)->gpio,3,high);}
/* Board routing only; controller and slave semantics remain in separate files. */
static bool board_i2c(void *context,enum dw_i2c_event event,uint8_t address,uint8_t *byte) {
    struct machine *m=context;
    if(address!=0x50)return false;
    switch(event) {
    case DW_I2C_START_WRITE:return cr50_i2c_begin(&m->cr50_bus,false);
    case DW_I2C_START_READ:return cr50_i2c_begin(&m->cr50_bus,true);
    case DW_I2C_WRITE:return cr50_i2c_put(&m->cr50_bus,*byte);
    case DW_I2C_READ:return cr50_i2c_get(&m->cr50_bus,byte);
    case DW_I2C_STOP:
        if(!cr50_i2c_end(&m->cr50_bus))m->cr50_bus_fault=true;
        return true;
    case DW_I2C_ABORT:cr50_i2c_abort(&m->cr50_bus);return true;
    }
    return false;
}
static uint64_t now_ns(void) {
    LARGE_INTEGER counter,frequency;QueryPerformanceCounter(&counter);QueryPerformanceFrequency(&frequency);
    return (uint64_t)(counter.QuadPart/frequency.QuadPart)*1000000000+
        (uint64_t)(counter.QuadPart%frequency.QuadPart)*1000000000/frequency.QuadPart;
}
static uint8_t bcd(unsigned n){return (uint8_t)((n/10)*16+n%10);}
static uint8_t rtc(uint8_t index) {
    SYSTEMTIME t;GetSystemTime(&t);
    switch(index) {
    case 0:return bcd(t.wSecond);case 2:return bcd(t.wMinute);case 4:return bcd(t.wHour);
    case 6:return bcd(t.wDayOfWeek+1);case 7:return bcd(t.wDay);case 8:return bcd(t.wMonth);
    case 9:return bcd(t.wYear%100);case 0x32:return bcd(t.wYear/100);
    case 0xa:return 0x26;case 0xb:return 2;case 0xd:return 0x80;
    case 0x15:return 0x80;case 0x16:return 2;default:return 0;
    }
}
static bool keyboard_key(void *context,unsigned scan,bool ext,bool down) {
    static const uint8_t set2[128]={
      [1]=0x76,[2]=0x16,[3]=0x1e,[4]=0x26,[5]=0x25,[6]=0x2e,[7]=0x36,[8]=0x3d,[9]=0x3e,[10]=0x46,[11]=0x45,
      [12]=0x4e,[13]=0x55,[14]=0x66,[15]=0x0d,[16]=0x15,[17]=0x1d,[18]=0x24,[19]=0x2d,[20]=0x2c,[21]=0x35,
      [22]=0x3c,[23]=0x43,[24]=0x44,[25]=0x4d,[26]=0x54,[27]=0x5b,[28]=0x5a,[29]=0x14,[30]=0x1c,[31]=0x1b,
      [32]=0x23,[33]=0x2b,[34]=0x34,[35]=0x33,[36]=0x3b,[37]=0x42,[38]=0x4b,[39]=0x4c,[40]=0x52,[41]=0x0e,
      [42]=0x12,[43]=0x5d,[44]=0x1a,[45]=0x22,[46]=0x21,[47]=0x2a,[48]=0x32,[49]=0x31,[50]=0x3a,[51]=0x41,
      [52]=0x49,[53]=0x4a,[54]=0x59,[55]=0x7c,[56]=0x11,[57]=0x29,[58]=0x58,[59]=0x05,[60]=0x06,[61]=0x04,
      [62]=0x0c,[63]=0x03,[64]=0x0b,[65]=0x83,[66]=0x0a,[67]=0x01,[68]=0x09,[69]=0x77,[70]=0x7e,[71]=0x6c,
      [72]=0x75,[73]=0x7d,[74]=0x7b,[75]=0x6b,[76]=0x73,[77]=0x74,[78]=0x79,[79]=0x69,[80]=0x72,[81]=0x7a,
      [82]=0x70,[83]=0x71,[86]=0x61,[87]=0x78,[88]=0x07};
    struct machine *m=context;
    if(scan>=128||!set2[scan]||(ext&&scan!=28&&scan!=29&&scan!=53&&scan!=56&&scan!=71&&scan!=72&&scan!=73&&scan!=75&&scan!=77&&scan!=79&&scan!=80&&scan!=81&&scan!=82&&scan!=83)) {
        fprintf(stderr,"Unsupported host keyboard scan=0x%x extended=%u\n",scan,ext);return false;
    }
    if(ext&&(scan==53||scan>=71)&&((m->keyboard.leds&2)||m->keyboard.held[0x12]||m->keyboard.held[0x59])) {
        fprintf(stderr,"PS/2 shifted/NumLock navigation sequence unsupported\n");return false;
    }
    bool repeat=scan!=29&&scan!=42&&scan!=54&&scan!=56&&scan!=58&&scan!=69&&scan!=70;
    bool ok=ps2_keyboard_key(&m->keyboard,set2[scan],ext,down,repeat,now_ns());
    if(!ok)fprintf(stderr,"PS/2 key transfer failed (disabled clock or full queue)\n");return ok;
}
static void keyboard_irq(void *context,bool level){legacy_irq(&((struct machine *)context)->legacy,1,level);}
static void mouse_irq(void *context,bool level){legacy_irq(&((struct machine *)context)->legacy,12,level);}
static bool mouse_motion(void *context,int x,int y,uint8_t buttons) {
    struct machine *m=context;
    /* Presenter policy: no queued motion while reporting is disabled. Physical
     * button state is retained; software sampling splits large deltas into
     * representable counts instead of fabricating PS/2 overflow semantics. */
    m->pointer_buttons=buttons;
    if(!m->mouse.enabled){m->pointer_x=m->pointer_y=0;return true;}
    int64_t dx=x,dy=-(int64_t)y;
    if((dx>0&&m->pointer_x>INT64_MAX-dx)||(dx<0&&m->pointer_x<INT64_MIN-dx)||
       (dy>0&&m->pointer_y>INT64_MAX-dy)||(dy<0&&m->pointer_y<INT64_MIN-dy))return false;
    m->pointer_x+=dx;m->pointer_y+=dy;return true;
}
static bool mouse_service(struct machine *m) {
    if(!m->mouse_enabled)return true;
    uint8_t b;
    if(m->keyboard.aux_tx_pending) {
        b=m->keyboard.aux_tx;
        if(!ps2_mouse_command(&m->mouse,b)) {
            fprintf(stderr,"PS/2 mouse unsupported command/state 0x%02x\n",b);return false;
        }
        if(!ps2_keyboard_aux_take(&m->keyboard,&b))return false;
        fprintf(stderr,"PS/2 mouse command 0x%02x\n",b);
    }
    uint64_t now=now_ns();
    if(!m->mouse.enabled){m->pointer_x=m->pointer_y=0;}
    if(m->mouse.enabled&&!m->mouse.pending&&!m->mouse.count&&now>=m->mouse.next_sample) {
        int x=(int)(m->pointer_x>255?255:m->pointer_x < -255?-255:m->pointer_x);
        int y=(int)(m->pointer_y>255?255:m->pointer_y < -255?-255:m->pointer_y);
        if(!ps2_mouse_motion(&m->mouse,x,y,m->pointer_buttons))return false;
        m->pointer_x-=x;m->pointer_y-=y;
    }
    if(!ps2_mouse_tick(&m->mouse,now))return false;
    while(!(m->keyboard.ctr&0x20)&&m->keyboard.count<16&&ps2_mouse_peek(&m->mouse,&b)) {
        if(!ps2_keyboard_aux_receive(&m->keyboard,b)||!ps2_mouse_take(&m->mouse,&b))return false;
    }
    return true;
}
static void serial_irq(void *context,bool level) {legacy_irq(&((struct machine*)context)->legacy,4,level);}
static int report(HRESULT hr,const char *operation) {
    if(SUCCEEDED(hr))return 0;
    fprintf(stderr,"%s failed: HRESULT 0x%08lx\n",operation,(unsigned long)hr);
    return -1;
}
static void output(void *context,uint8_t value) {
    (void)context;putchar(value);fflush(stdout);
}
static HRESULT CALLBACK io_access(void *context,WHV_EMULATOR_IO_ACCESS_INFO *io) {
    if(io->Direction && (io->Port==0x64 || io->Port==0xcf9))
        fprintf(stderr,"Reset-port write: port=0x%x width=%u value=0x%x\n",io->Port,io->AccessSize,io->Data);
    struct machine *m=context;
    if(io->AccessSize!=1 && io->AccessSize!=2 && io->AccessSize!=4)return E_INVALIDARG;
    if(m->gpu_probe && io->Port>=0x3b0 && io->Port<=0x3df) {
        fprintf(stderr,"GPU probe legacy VGA I/O unsupported at 0x%x\n",io->Port);
        return E_INVALIDARG;
    }
    if(m->ec_flash&&((io->Port>=0x200&&io->Port<0x208)||(io->Port>=0x800&&io->Port<0xa00))) {
        uint8_t value=0;bool ok=io->AccessSize==1&&(io->Direction?
            ec_lpc_write(&m->ec,io->Port,(uint8_t)io->Data):ec_lpc_read(&m->ec,io->Port,&value));
        if(m->ec_logs++<128||!ok)fprintf(stderr,"EC LPC %s port=0x%x width=%u value=0x%x %s\n",io->Direction?"write":"read",io->Port,io->AccessSize,io->Direction?io->Data:value,ok?"":"unsupported");
        if(!io->Direction&&ok)io->Data=value;return ok?S_OK:E_INVALIDARG;
    }
    if(m->ps2_enabled&&(io->Port==0x60||io->Port==0x64)) {
        uint8_t value=0;bool ok=io->AccessSize==1&&(io->Direction?
            ps2_keyboard_write(&m->keyboard,io->Port,(uint8_t)io->Data):ps2_keyboard_read(&m->keyboard,io->Port,&value));
        if(ok)ok=mouse_service(m);
        if(!ok)fprintf(stderr,"PS/2 unsupported I/O port=0x%x write=%u value=0x%x\n",io->Port,io->Direction,io->Data);
        if(ok&&io->Direction&&io->Port==0x60&&io->Data==0xff&&m->keyboard.reset_ack)fprintf(stderr,"PS/2 keyboard reset acknowledged by device\n");
        if(!io->Direction)io->Data=value;return ok?S_OK:E_INVALIDARG;
    } else if(io->Port==0x80 && m->picasso_bootblock) {
        if(io->Direction)fprintf(stderr,"Firmware POST: 0x%02x\n",io->Data & 0xff);
        else io->Data=0xff;
    } else if(io->Port==0x64 && io->AccessSize==1 && io->Direction && (uint8_t)io->Data==0xfe) {
        m->reset_requested=true;
    } else if(io->Port>=0x408 && io->Port<0x40c) {
        uint32_t ticks=0;
        uint64_t now=now_ns();
        if(now<m->pm_timer_origin_ns ||
           !acpi_pm_timer_access(0x408,io->Port,io->AccessSize,
               io->Direction!=0,now-m->pm_timer_origin_ns,&ticks))
            return E_INVALIDARG;
        io->Data=ticks;
    } else if(io->Port>=0x400 && io->Port<0x408) {
        if(io->Direction) {
            if(io->Port==0x402)m->pm_enable=(uint16_t)io->Data;
            if(io->Port==0x404)m->pm_control=(uint16_t)io->Data;
        } else {
            if(io->Port==0x404)io->Data=m->pm_control|1; /* Already in ACPI mode. */
            else if(io->Port==0x402)io->Data=m->pm_enable;
            else io->Data=0;
        }
    } else if(m->flash && (io->Port==0xcd6 || io->Port==0xcd7)) {
        if(io->Port==0xcd6) {
            if(io->Direction)m->fch_pm_index=(uint8_t)io->Data;
            else io->Data=m->fch_pm_index;
        } else if(!io->Direction)io->Data=m->fch_pm_index==0x8f?0x0e:0;
    } else if(m->e1000_probe && io->Port>=0xc100 && io->Port<0xc108) {
        enum e1000_bus_result result=io->Direction?
            e1000_bus_io_write(&m->e1000,io->Port,io->AccessSize,io->Data):
            e1000_bus_io_read(&m->e1000,io->Port,io->AccessSize,&io->Data);
        return result==E1000_BUS_OK?S_OK:E_INVALIDARG;
    } else if(legacy_port(io->Port)) {
        if(io->Direction)legacy_write(&m->legacy,io->Port,(uint8_t)io->Data,now_ns());
        else io->Data=legacy_read(&m->legacy,io->Port,now_ns());
    } else if(io->Port==0xcf8) {
        if(io->Direction)m->pci_address=io->Data;else io->Data=m->pci_address;
    } else if(io->Port>=0xcfc && io->Port<=0xcff) {
        unsigned offset=(m->pci_address&0xfc)+io->Port-0xcfc;
        if(m->link_ahci && link_ahci_bdf_selected(m->pci_address)) {
            struct ahci_pci_read read={AHCI_PCI_INVALID,0};enum ahci_pci_status status=AHCI_PCI_INVALID;
            if(io->Direction)status=link_ahci_config_write(&m->link_ahci_pci,offset,io->AccessSize,io->Data);
            else {read=link_ahci_config_read(&m->link_ahci_pci,offset,io->AccessSize);status=read.status;io->Data=read.value;}
            if(status!=AHCI_PCI_OK) {
                fprintf(stderr,"Link AHCI PCI %s offset=0x%x size=%u status=%u; preserving unsupported access\n",
                    io->Direction?"write":"read",offset,io->AccessSize,(unsigned)status);
                return E_INVALIDARG;
            }
            return S_OK;
        }
        if(m->e1000_probe && (m->pci_address&0x80ffff00)==0x80002000) {
            bool ok=io->Direction?e1000_bus_config_write(&m->e1000,offset,io->AccessSize,io->Data):
                e1000_bus_config_read(&m->e1000,offset,io->AccessSize,&io->Data);
            if(m->gpu_config_logs++<128 || !ok)fprintf(stderr,"e1000 probe PCI %s offset=0x%x size=%u value=0x%x %s\n",
                io->Direction?"write":"read",offset,io->AccessSize,io->Data,ok?"":"unsupported");
            return ok?S_OK:E_INVALIDARG;
        }
        if(m->kbl_gpu_probe && (m->pci_address&0x80ffff00)==0x80001000) {
            bool ok;
            if(io->Direction)ok=kbl_gpu_pci_config_write(&m->kbl_gpu,offset,io->AccessSize,io->Data);
            else {uint32_t value=io->Data;ok=kbl_gpu_pci_config_read(&m->kbl_gpu,offset,io->AccessSize,&value);if(ok)io->Data=value;}
            if(m->gpu_config_logs++<128 || !ok)fprintf(stderr,"KBL GPU PCI %s offset=0x%x size=%u value=0x%x %s\n",
                io->Direction?"write":"read",offset,io->AccessSize,io->Data,ok?"":"unsupported");
            if(offset==4 || offset==0x10 || offset==0x14 || offset==0x3c || offset==0x50)
                fprintf(stderr,"KBL GPU PCI resource audit %s offset=0x%x size=%u value=0x%x command=0x%x BAR0=0x%llx len=0x%llx prefetch=%s memory_enabled=%s\n",
                    io->Direction?"write":"read",offset,io->AccessSize,io->Data,
                    (unsigned)m->kbl_gpu.command,(unsigned long long)m->kbl_gpu.bar.base,
                    (unsigned long long)m->kbl_gpu.bar.size,m->kbl_gpu.bar.prefetch?"yes":"no",
                    (m->kbl_gpu.command&2)?"yes":"no");
            return ok?S_OK:E_INVALIDARG;
        }
        if(m->cml_gpu_probe && cml_gpu_pci_bdf_match(m->pci_address)) {
            bool ok=io->Direction?
                cml_gpu_pci_config_write(&m->cml_gpu,offset,io->AccessSize,io->Data):
                ((io->Data=cml_gpu_pci_config_read(&m->cml_gpu,offset,io->AccessSize)),true);
            if(m->gpu_config_logs++<128 || !ok)fprintf(stderr,"CML GPU PCI %s offset=0x%x size=%u value=0x%x %s\n",
                io->Direction?"write":"read",offset,io->AccessSize,io->Data,ok?"":"unsupported");
            return ok?S_OK:E_INVALIDARG;
        }
        if(m->babymega_i915_identity_probe && babymega_i915_bdf_matches(m->pci_address)) {
            uint32_t value=io->Data;
            bool ok=io->Direction?
                babymega_i915_config_write(offset,io->AccessSize,value):
                babymega_i915_config_read(offset,io->AccessSize,&value);
            if(!io->Direction && ok)io->Data=value;
            if(m->gpu_config_logs++<128 || !ok)
                fprintf(stderr,"Babymega i915 identity PCI %s offset=0x%x size=%u value=0x%x %s\n",
                    io->Direction?"write":"read",offset,io->AccessSize,io->Data,
                    ok?"":"unsupported; preserving explicit stop");
            return ok?S_OK:E_INVALIDARG;
        }
        if(m->atlas_i915_identity_probe && atlas_i915_bdf_matches(m->pci_address)) {
            uint32_t value=io->Data;
            bool ok=io->Direction?
                atlas_i915_config_write(offset,io->AccessSize,value):
                atlas_i915_config_read(offset,io->AccessSize,&value);
            if(!io->Direction && ok)io->Data=value;
            if(m->gpu_config_logs++<128 || !ok)
                fprintf(stderr,"Atlas i915 identity PCI %s offset=0x%x size=%u value=0x%x %s\n",
                    io->Direction?"write":"read",offset,io->AccessSize,io->Data,
                    ok?"":"unsupported; preserving explicit stop");
            return ok?S_OK:E_INVALIDARG;
        }
        if(m->cml_gpu_probe && cml_host_bridge_bdf_match(m->pci_address)) {
            bool ok=io->Direction?
                cml_host_bridge_config_write(&m->cml_host,offset,io->AccessSize,io->Data):
                cml_host_bridge_config_read(&m->cml_host,offset,io->AccessSize,&io->Data);
            if(m->gpu_config_logs++<128 || !ok)fprintf(stderr,"CML host bridge PCI %s offset=0x%x size=%u value=0x%x %s\n",
                io->Direction?"write":"read",offset,io->AccessSize,io->Data,ok?"":"unsupported");
            return ok?S_OK:E_INVALIDARG;
        }
        if(m->cml_gpu_probe && cml_pch_bdf_match(m->pci_address)) {
            bool ok=io->Direction?
                cml_pch_config_write(offset,io->AccessSize,io->Data):true;
            if(!io->Direction)io->Data=cml_pch_config_read(offset,io->AccessSize);
            if(m->gpu_config_logs++<128 || !ok)fprintf(stderr,"CML PCH PCI %s offset=0x%x size=%u value=0x%x %s\n",
                io->Direction?"write":"read",offset,io->AccessSize,io->Data,ok?"":"unsupported");
            return ok?S_OK:E_INVALIDARG;
        }
        if(m->kbl_gpu_probe && (m->pci_address&0x80ffff00)==0x80000000) {
            bool ok=io->Direction?
                kbl_host_bridge_config_write(&m->kbl_host,offset,io->AccessSize,io->Data):
                kbl_host_bridge_config_read(&m->kbl_host,offset,io->AccessSize,&io->Data);
            if(m->gpu_config_logs++<128 || !ok)
                fprintf(stderr,"KBL host bridge PCI %s offset=0x%x size=%u value=0x%x %s\n",
                    io->Direction?"write":"read",offset,io->AccessSize,io->Data,ok?"":"unsupported");
            return ok?S_OK:E_INVALIDARG;
        }
        if(m->virtio_net&&virtio_net_runtime_bdf_matches(m->pci_address)) {
            uint32_t value=io->Data;
            bool ok=io->Direction?
                virtio_net_pci_write(m->virtio_net,offset,io->AccessSize,value):
                virtio_net_pci_read(m->virtio_net,offset,io->AccessSize,&value);
            if(!io->Direction&&ok)io->Data=value;
            if(m->virtio_net_config_logs++<128||!ok)
                fprintf(stderr,"VirtIO-net guest-bind PCI %s BDF=00:05.0 offset=0x%x size=%u value=0x%x %s\n",
                    io->Direction?"write":"read",offset,io->AccessSize,io->Data,
                    ok?"":"unsupported");
            return ok?S_OK:E_INVALIDARG;
        }
        if(m->virtio_gpu && (m->pci_address&0x80ffff00)==0x80001800) {
            bool ok=io->Direction?virtio_gpu_pci_write(m->virtio_gpu,offset,io->AccessSize,io->Data):
                virtio_gpu_pci_read(m->virtio_gpu,offset,io->AccessSize,&io->Data);
            if(m->gpu_config_logs++<128 || !ok)fprintf(stderr,"VirtIO GPU PCI %s offset=0x%x size=%u value=0x%x %s\n",io->Direction?"write":"read",offset,io->AccessSize,io->Data,ok?"":"unsupported");
            return ok && virtio_probe_commands(m)?S_OK:E_INVALIDARG;
        }
        if(m->gpu_probe && (m->pci_address&0x80ffff00)==0x80001800) {
            bool ok=io->Direction?amd_gpu_probe_config_write(&m->gpu,offset,io->AccessSize,io->Data):
                amd_gpu_probe_config_read(&m->gpu,offset,io->AccessSize,&io->Data);
            if(m->gpu_config_logs++<128 || !ok)
                fprintf(stderr,"GPU probe PCI %s offset=0x%x size=%u value=0x%x %s\n",
                    io->Direction?"write":"read",offset,io->AccessSize,io->Data,ok?"":"unsupported");
            return ok?S_OK:E_INVALIDARG;
        }
        if(m->stoney_gpu_probe && (m->pci_address&0x80ffff00)==0x80000800) {
            bool ok=io->Direction?
                amd_stoney_pci_config_write(&m->stoney_gpu,offset,io->AccessSize,io->Data):
                amd_stoney_pci_config_read(&m->stoney_gpu,offset,io->AccessSize,&io->Data);
            if(m->gpu_config_logs++<128 || !ok)
                fprintf(stderr,"Stoney GPU PCI %s offset=0x%x size=%u value=0x%x %s\n",
                    io->Direction?"write":"read",offset,io->AccessSize,io->Data,ok?"":"unsupported");
            return ok?S_OK:E_INVALIDARG;
        }
        uint8_t *config=flash_pci(m);
        if(config) {
            if(offset+io->AccessSize>256)return E_INVALIDARG;
            if(io->Direction) {
                /* Unimplemented BARs stay zero; SPI decode is fixed at fec10000. */
                for(unsigned i=0;i<io->AccessSize;i++)
                    if(offset+i>=0x40 && (offset+i<0xa0 || offset+i>=0xa4))
                        config[offset+i]=(uint8_t)(io->Data>>(8*i));
            } else {io->Data=0;memcpy(&io->Data,config+offset,io->AccessSize);}
            return S_OK;
        }
        struct nvme_device *device=nvme_selected(m);
        if(m->virtio_net_probe&&device&&io->Direction&&offset==0x10&&
           io->AccessSize==4&&io->Data!=UINT32_MAX) {
            uint64_t base=io->Data&0xffffc000u;
            if(virtio_net_runtime_overlaps(base,NVME_BAR_SIZE)) {
                fprintf(stderr,"NVMe BAR relocation conflicts with reserved VirtIO-net BAR window\n");
                return E_INVALIDARG;
            }
        }
        if(m->virtio_gpu && device && io->Direction && offset==0x10 && io->AccessSize==4 && io->Data!=UINT32_MAX) {
            uint64_t base=io->Data&0xffffc000u;
            if(base<0xd2010000 && base+NVME_BAR_SIZE>0xd2000000)return E_INVALIDARG;
        }
        if(m->gpu_probe && device && io->Direction && offset==0x10 &&
           io->AccessSize==4 && io->Data!=UINT32_MAX &&
           amd_gpu_probe_window_overlaps(io->Data&0xffffc000u,NVME_BAR_SIZE)) {
            fprintf(stderr,"NVMe BAR relocation conflicts with reserved GPU probe window\n");
            return E_INVALIDARG;
        }
        if(io->Direction){if(device)nvme_config_write(device,offset,io->AccessSize,io->Data);}
        else io->Data=device?nvme_config_read(device,offset,io->AccessSize):UINT32_MAX;
    } else if(io->Port==0x70 && io->Direction)m->rtc_index=io->Data&0x7f;
    else if(io->Port==0x71) {
        unsigned index=m->rtc_index;
        if(io->Direction && index>=14 && index!=0x32) {
            uint8_t value=(uint8_t)io->Data;
            if(m->nvram) {
                LARGE_INTEGER offset;offset.QuadPart=16+index;DWORD written=0;
                if(!SetFilePointerEx(m->nvram,offset,NULL,FILE_BEGIN) ||
                   !WriteFile(m->nvram,&value,1,&written,NULL) || written!=1 ||
                   !FlushFileBuffers(m->nvram))return E_FAIL;
            }
            m->cmos[index]=value;
        } else if(!io->Direction)io->Data=index>=14 && index!=0x32?m->cmos[index]:rtc((uint8_t)index);
    }
    else if(io->Port>=0x3f8 && io->Port<=0x3ff) {
        if(io->Direction)uart_write(&m->uart,io->Port-0x3f8,(uint8_t)io->Data);
        else io->Data=uart_read(&m->uart,io->Port-0x3f8);
    } else if(!io->Direction)io->Data=UINT32_MAX;
    return S_OK;
}
static HRESULT CALLBACK memory_access(void *context,WHV_EMULATOR_MEMORY_ACCESS_INFO *memory) {
    struct machine *m=context;
    if(memory->AccessSize>8)return E_INVALIDARG;
    if(m->link_ahci && memory->GpaAddress>=m->link_ahci_pci.abar.base &&
       memory->GpaAddress-m->link_ahci_pci.abar.base<m->link_ahci_pci.abar.size) {
        uint32_t value=0;enum ahci_pci_status status;
        if(memory->AccessSize!=4)return E_INVALIDARG;
        if(memory->Direction) {
            memcpy(&value,memory->Data,4);
            status=ahci_pci_mmio_write(&m->link_ahci_pci,1,memory->GpaAddress,4,value);
        } else {
            struct ahci_pci_read read=ahci_pci_mmio_read(&m->link_ahci_pci,memory->GpaAddress,4);
            status=read.status;value=read.value;
            if(status==AHCI_PCI_OK)memcpy(memory->Data,&value,4);
        }
        if(status!=AHCI_PCI_OK) {
            fprintf(stderr,"Link AHCI MMIO %s GPA=0x%llx status=%u; preserving unsupported access\n",
                memory->Direction?"write":"read",(unsigned long long)memory->GpaAddress,(unsigned)status);
            return E_INVALIDARG;
        }
        return S_OK;
    }
    if(m->e1000_probe && memory->GpaAddress>=0xd2100000 && memory->GpaAddress<0xd2120000) {
        uint32_t value=0;bool ok;
        if(memory->Direction){
            memcpy(&value,memory->Data,memory->AccessSize);
            ok=e1000_bus_mmio_write(&m->e1000,memory->GpaAddress,memory->AccessSize,value)==E1000_BUS_OK;
            if(ok && memory->AccessSize==4) {
                uint32_t offset=(uint32_t)(memory->GpaAddress-0xd2100000);
                if(offset==0x400) {
                    m->e1000_tx_enabled=(m->e1000.tx_control&2u)!=0;
                    m->e1000_tx_programming=!m->e1000_tx_enabled;
                } else if(offset==0x3818) {
                    m->e1000_tx_kick=true;
                } else if(offset==0x100) {
                    m->e1000_rx_enabled=e1000_rx_control_enabled(&m->e1000.rx_control);
                    m->e1000_rx_programming=!m->e1000_rx_enabled;
                    m->e1000_rx_ring.buffer_size=e1000_rx_control_buffer_size(&m->e1000.rx_control);
                }
            }
        }
        else {ok=e1000_bus_mmio_read(&m->e1000,memory->GpaAddress,memory->AccessSize,&value)==E1000_BUS_OK;memcpy(memory->Data,&value,memory->AccessSize);}
        if(m->gpu_mmio_logs++<128 || !ok)fprintf(stderr,"e1000 probe MMIO %s GPA=0x%llx size=%u value=0x%x %s\n",
            memory->Direction?"write":"read",(unsigned long long)memory->GpaAddress,memory->AccessSize,value,ok?"":"unsupported");
        return ok?S_OK:E_INVALIDARG;
    }
    if(m->stoney_gpu_probe &&
       ((memory->GpaAddress>=UINT64_C(0xe0000000) && memory->GpaAddress<UINT64_C(0xf0000000)) ||
        (memory->GpaAddress>=UINT64_C(0xf0000000) && memory->GpaAddress<UINT64_C(0xf0800000)) ||
        (memory->GpaAddress>=UINT64_C(0xf0d00000) && memory->GpaAddress<UINT64_C(0xf0d40000)))) {
        uint32_t value=0; if(memory->AccessSize>4)return E_INVALIDARG;
        memcpy(&value,memory->Data,memory->AccessSize);
        bool ok=memory->Direction?
            amd_stoney_pci_mmio_write(&m->stoney_gpu,memory->GpaAddress,memory->AccessSize,value):
            amd_stoney_pci_mmio_read(&m->stoney_gpu,memory->GpaAddress,memory->AccessSize,&value);
        if(ok&&!memory->Direction)memcpy(memory->Data,&value,memory->AccessSize);
        if(m->gpu_mmio_logs++<128||!ok)fprintf(stderr,"Stoney GPU MMIO %s GPA=0x%llx size=%u value=0x%x %s\n",
            memory->Direction?"write":"read",(unsigned long long)memory->GpaAddress,
            memory->AccessSize,value,ok?"":"unsupported");
        return ok?S_OK:E_INVALIDARG;
    }
    if(m->kbl_gpu_probe && memory->GpaAddress>=0xd0000000 && memory->GpaAddress<0xd1000000) {
        uint64_t upper=UINT64_C(0xd0800000);
        if(memory->GpaAddress>=upper)
            fprintf(stderr,"KBL GGTT GPA request %s GPA=0x%llx offset=0x%llx size=%u aligned=%s window=%s perms=rw contract=%s\n",
                memory->Direction?"write":"read",(unsigned long long)memory->GpaAddress,
                (unsigned long long)(memory->GpaAddress-upper),memory->AccessSize,
                ((memory->GpaAddress&0xfff)==0)?"yes":"no",
                (memory->GpaAddress+memory->AccessSize<=UINT64_C(0xd1000000))?"in-range":"out-of-range",
                kbl_gpu_pci_validate_ggtt_mapping(UINT64_C(0xd0000000),UINT64_C(0x1000000),
                    UINT64_C(0x800000),upper,UINT64_C(0x800000),true,true)?"valid":"invalid");
        uint64_t value=0;memcpy(&value,memory->Data,memory->AccessSize);
        bool ok=kbl_gpu_pci_mmio(&m->kbl_gpu,true,memory->GpaAddress,memory->AccessSize,memory->Direction!=0,&value);
        if(ok&&!memory->Direction)memcpy(memory->Data,&value,memory->AccessSize);
        if(m->gpu_mmio_logs++<128||!ok)fprintf(stderr,"KBL GPU MMIO %s GPA=0x%llx size=%u value=0x%llx %s\n",
            memory->Direction?"write":"read",(unsigned long long)memory->GpaAddress,memory->AccessSize,
            (unsigned long long)value,ok?"":"unsupported");
        return ok?S_OK:E_INVALIDARG;
    }
    if(m->cml_gpu_probe && memory->GpaAddress>=0xd0000000 && memory->GpaAddress<0xd1000000) {
        uint64_t value=0;memcpy(&value,memory->Data,memory->AccessSize);
        bool ok=cml_gpu_pci_mmio(&m->cml_gpu,true,true,memory->GpaAddress,
            memory->AccessSize,memory->Direction!=0,&value);
        if(ok&&!memory->Direction)memcpy(memory->Data,&value,memory->AccessSize);
        if(m->gpu_mmio_logs++<128||!ok)fprintf(stderr,"CML GPU MMIO %s GPA=0x%llx size=%u value=0x%llx %s\n",
            memory->Direction?"write":"read",(unsigned long long)memory->GpaAddress,
            memory->AccessSize,(unsigned long long)value,ok?"":"unsupported");
        return ok?S_OK:E_INVALIDARG;
    }
    if(m->kbl_gpu_probe && memory->GpaAddress>=0xc0000000 && memory->GpaAddress<0xd0000000) {
        uint64_t value=0;memcpy(&value,memory->Data,memory->AccessSize);
        bool ok=kbl_gpu_pci_gmadr_access(&m->kbl_gpu,true,memory->GpaAddress,
            memory->AccessSize,memory->Direction!=0,&value);
        if(ok&&!memory->Direction)memcpy(memory->Data,&value,memory->AccessSize);
        if(m->gpu_mmio_logs++<128||!ok)fprintf(stderr,"KBL GPU GMADR %s GPA=0x%llx size=%u value=0x%llx %s\n",
            memory->Direction?"write":"read",(unsigned long long)memory->GpaAddress,
            memory->AccessSize,(unsigned long long)value,ok?"":"unsupported");
        return ok?S_OK:E_INVALIDARG;
    }
    if(m->cml_gpu_probe && memory->GpaAddress>=0xc0000000 && memory->GpaAddress<0xd0000000) {
        uint8_t bytes[8]={0};
        if(memory->AccessSize>sizeof bytes)return E_INVALIDARG;
        memcpy(bytes,memory->Data,memory->AccessSize);
        bool ok=cml_gpu_pci_gmadr(&m->cml_gpu,true,memory->GpaAddress,
            memory->AccessSize,memory->Direction!=0,bytes,cml_gpu_dma_allow,m);
        if(ok&&!memory->Direction)memcpy(memory->Data,bytes,memory->AccessSize);
        if(m->gpu_mmio_logs++<128||!ok)fprintf(stderr,"CML GPU GMADR %s GPA=0x%llx size=%u %s\n",
            memory->Direction?"write":"read",(unsigned long long)memory->GpaAddress,
            memory->AccessSize,ok?"":"unsupported");
        return ok?S_OK:E_INVALIDARG;
    }
    if(m->virtio_net && memory->GpaAddress>=VIRTIO_NET_RUNTIME_BAR &&
       memory->GpaAddress<VIRTIO_NET_RUNTIME_BAR+VIRTIO_NET_RUNTIME_BAR_SIZE) {
        if(memory->AccessSize>sizeof(uint64_t))return E_INVALIDARG;
        uint64_t offset=memory->GpaAddress-VIRTIO_NET_RUNTIME_BAR;
        uint64_t value=0;memcpy(&value,memory->Data,memory->AccessSize);
        bool ok=virtio_net_pci_mmio(m->virtio_net,memory->GpaAddress,
            memory->AccessSize,memory->Direction!=0,&value);
        if(ok&&!memory->Direction)memcpy(memory->Data,&value,memory->AccessSize);
        if(m->virtio_net_mmio_logs++<128||!ok)
            fprintf(stderr,"VirtIO-net guest-bind MMIO %s GPA=0x%llx size=%u value=0x%llx %s\n",
                memory->Direction?"write":"read",
                (unsigned long long)memory->GpaAddress,memory->AccessSize,
                (unsigned long long)value,ok?"":"unsupported");
        if(!ok)return E_INVALIDARG;
        /* The split queue is serviceable only after its live queue-1 notify.
         * Polling before the guest has negotiated/enabled queues looks like a
         * DMA failure and is not a real guest transaction. With no backend,
         * an actual TX request remains uncompleted and stops at this boundary. */
        if(memory->Direction&&offset==0x102&&memory->AccessSize==2&&value==1) {
            enum virtio_net_result tx=virtio_net_pci_poll_tx(m->virtio_net);
            if(tx!=VIRTIO_NET_EMPTY) {
                fprintf(stderr,"VirtIO-net guest-bind probe observed TX queue work (result=%d); backend absent, carrier down, no used completion or packet transmission\n",
                    (int)tx);return E_INVALIDARG;
            }
        }
        return S_OK;
    }
    if(m->virtio_gpu && memory->GpaAddress>=0xd2000000 && memory->GpaAddress<0xd2010000) {
        uint64_t value=0;memcpy(&value,memory->Data,memory->AccessSize);
        bool ok=virtio_gpu_pci_mmio(m->virtio_gpu,memory->GpaAddress,memory->AccessSize,memory->Direction!=0,&value);
        if(ok && !memory->Direction)memcpy(memory->Data,&value,memory->AccessSize);
        if(m->gpu_mmio_logs++<128 || !ok)fprintf(stderr,"VirtIO GPU MMIO %s GPA=0x%llx size=%u value=0x%llx %s\n",memory->Direction?"write":"read",(unsigned long long)memory->GpaAddress,memory->AccessSize,(unsigned long long)value,ok?"":"unsupported");
        return ok && virtio_probe_commands(m)?S_OK:E_INVALIDARG;
    }
    if(m->gpu_probe && amd_gpu_probe_contains(&m->gpu,memory->GpaAddress)) {
        bool ok=memory->Direction?
            amd_gpu_apertures_write(&m->gpu.apertures,true,memory->GpaAddress,memory->Data,memory->AccessSize):
            amd_gpu_apertures_read(&m->gpu.apertures,true,memory->GpaAddress,memory->Data,memory->AccessSize);
        if(m->gpu_mmio_logs++<64 || !ok)
            fprintf(stderr,"GPU probe %sMMIO %s GPA=0x%llx size=%u\n",ok?"":"unsupported ",
                memory->Direction?"write":"read",(unsigned long long)memory->GpaAddress,memory->AccessSize);
        return ok?S_OK:E_INVALIDARG;
    }
    if(memory->GpaAddress>=0xfed81500 && memory->GpaAddress<0xfed81900) {
        unsigned offset=(unsigned)(memory->GpaAddress-0xfed81500);uint64_t value=0;bool ok;
        if(memory->Direction){memcpy(&value,memory->Data,memory->AccessSize);ok=amd_gpio_write(&m->gpio,offset,memory->AccessSize,value);}
        else {ok=amd_gpio_read(&m->gpio,offset,memory->AccessSize,&value);memcpy(memory->Data,&value,memory->AccessSize);}
        return ok?S_OK:E_INVALIDARG;
    }
    if(memory->GpaAddress>=0xfedc5000 && memory->GpaAddress<0xfedc6000) {
        unsigned offset=(unsigned)(memory->GpaAddress-0xfedc5000);uint64_t value=0;bool ok;
        if(memory->Direction){memcpy(&value,memory->Data,memory->AccessSize);ok=dw_i2c_write(&m->i2c,offset,memory->AccessSize,value);}
        else {ok=dw_i2c_read(&m->i2c,offset,memory->AccessSize,&value);memcpy(memory->Data,&value,memory->AccessSize);}
        if(m->cr50_bus_fault || m->cr50.fault){fprintf(stderr,"Fatal Cr50 transport/engine fault\n");return E_FAIL;}
        return ok?S_OK:E_INVALIDARG;
    }
    if(m->flash && memory->GpaAddress>=0xfed80300 && memory->GpaAddress<=0xfed80400-memory->AccessSize) {
        /* The experimental FCH profile keeps watchdog and SMBus decode disabled.
         * Readback remains disabled if a driver attempts to enable them. */
        if(!memory->Direction) {
            memset(memory->Data,0,memory->AccessSize);
            if(memory->GpaAddress<=0xfed8038f && memory->GpaAddress+memory->AccessSize>0xfed8038f)
                memory->Data[0xfed8038f-memory->GpaAddress]=0x0e;
        }
        return S_OK;
    }
    if(m->flash && memory->GpaAddress>=0xfec10000 && memory->GpaAddress<0xfec10100) {
        unsigned offset=(unsigned)(memory->GpaAddress-0xfec10000);uint64_t value=0;bool ok;
        if(memory->Direction){memcpy(&value,memory->Data,memory->AccessSize);ok=amd_spi_write(&m->spi,offset,memory->AccessSize,value);}
        else {ok=amd_spi_read(&m->spi,offset,memory->AccessSize,&value);memcpy(memory->Data,&value,memory->AccessSize);}
        if(m->nor.backing_fault){fprintf(stderr,"Fatal flash persistence failure\n");return E_FAIL;}
        return ok?S_OK:E_INVALIDARG;
    }
    struct nvme_device *devices[]={m->disk_fd>=0?&m->nvme:NULL,m->target_fd>=0?&m->target:NULL};
    for(unsigned i=0;i<2;i++) {
        struct nvme_device *device=devices[i];
        if(device && memory->GpaAddress>=device->bar && memory->GpaAddress-device->bar<NVME_BAR_SIZE) {
            uint64_t value=0;unsigned offset=(unsigned)(memory->GpaAddress-device->bar);
            if(memory->Direction){memcpy(&value,memory->Data,memory->AccessSize);nvme_mmio_write(device,offset,memory->AccessSize,value);}
            else {value=nvme_mmio_read(device,offset,memory->AccessSize);memcpy(memory->Data,&value,memory->AccessSize);}
            return S_OK;
        }
    }
    void *p=guest_ptr(&m->memory,memory->GpaAddress,memory->AccessSize);
    if(memory->AccessSize>8 || !p)return E_NOTIMPL;
    if(memory->Direction)memcpy(p,memory->Data,memory->AccessSize);
    else memcpy(memory->Data,p,memory->AccessSize);
    return S_OK;
}
static HRESULT CALLBACK get_registers(void *context,const WHV_REGISTER_NAME *names,UINT32 count,WHV_REGISTER_VALUE *values) {
    return WHvGetVirtualProcessorRegisters(((struct machine*)context)->partition,0,names,count,values);
}
static HRESULT CALLBACK set_registers(void *context,const WHV_REGISTER_NAME *names,UINT32 count,const WHV_REGISTER_VALUE *values) {
    return WHvSetVirtualProcessorRegisters(((struct machine*)context)->partition,0,names,count,values);
}
static HRESULT CALLBACK translate(void *context,WHV_GUEST_VIRTUAL_ADDRESS address,WHV_TRANSLATE_GVA_FLAGS flags,
                                  WHV_TRANSLATE_GVA_RESULT_CODE *code,WHV_GUEST_PHYSICAL_ADDRESS *physical) {
    WHV_TRANSLATE_GVA_RESULT result;
    HRESULT hr=WHvTranslateGva(((struct machine*)context)->partition,0,address,flags,&result,physical);
    if(SUCCEEDED(hr))*code=result.ResultCode;
    return hr;
}
static DWORD WINAPI deadline(void *context) {
    struct machine *m=context;
    while(WaitForSingleObject(m->finished,1)==WAIT_TIMEOUT) {
        if(GetTickCount64()>=m->deadline_ms)InterlockedExchange(&m->stopping,1);
        /* Wake for PIT service; repetition also covers the Run boundary race. */
        WHvCancelRunVirtualProcessor(m->partition,0,0);
    }
    return 0;
}
static bool attach_stoney_vfct(struct guest_memory *memory,const char *path) {
    FILE *file=fopen(path,"rb");if(!file)return false;
    if(fseek(file,0,SEEK_END)){fclose(file);return false;}
    long length=ftell(file);
    if(length<512||length>0xff9c||fseek(file,0,SEEK_SET)){fclose(file);return false;}
    uint8_t *rom=malloc((size_t)length);if(!rom){fclose(file);return false;}
    bool read_ok=fread(rom,1,(size_t)length,file)==(size_t)length&&fgetc(file)==EOF&&!ferror(file);
    fclose(file);
    bool result=read_ok&&firmware_add_vfct(memory,rom,(size_t)length,0,1,0,0x1002,0x98e4)==0;
    free(rom);return result;
}
int main(int argc,char **argv) {
    int result=1;BOOL present=FALSE;bool smoke=false,probe=false;
    const char *bootblock=NULL;
    uint64_t reserve_top=0;
    const char *kernel=NULL,*command="console=ttyS0,115200 earlyprintk=serial,ttyS0,115200,keep nokaslr noapic pci=conf1 root=/dev/nvme0n1p3 rootwait ro cros_recovery";
    struct machine m={.seconds=5,.disk_fd=-1,.target_fd=-1,.link_ahci_fd=-1};const char *disk_path=NULL,*target_path=NULL,*link_ahci_path=NULL,*nvram_path=NULL,*flash_path=NULL,*flash_state=NULL,*tpm_path=NULL;
    m.pm_timer_origin_ns=now_ns();
    bool tpm_create=false,tpm_active=false,tpm_os_handoff=false,trap_unhandled_msrs=false;
    bool kbl_native=false;
    bool amd_conservative=false,virtio_stop=false,eve_profile=false,nautilus_profile=false;
    const char *ec_path=NULL,*stoney_vbios_path=NULL,*e1000_npcap_adapter=NULL,
        *virtio_npcap_adapter=NULL;
    for(int i=1;i<argc;i++) {
        if(!strcmp(argv[i],"--self-test"))smoke=true;
        else if(!strcmp(argv[i],"--probe"))probe=true;
        else if(!strcmp(argv[i],"--serial-stdin"))m.serial_stdin=true;
        else if(!strcmp(argv[i],"--gpu-probe"))m.gpu_probe=true;
        else if(!strcmp(argv[i],"--stoney-gpu-probe"))m.stoney_gpu_probe=true;
        else if(!strcmp(argv[i],"--stoney-fuse") && i+1<argc) {
            char *end; unsigned long n=strtoul(argv[++i],&end,0);
            if(*end||n>0xfU){fprintf(stderr,"Stoney fuse field must be 0..0xf\n");return 2;}
            m.stoney_fuse_override=true;m.stoney_fuse_value=(uint32_t)n;
        }
        else if(!strcmp(argv[i],"--virtio-gpu-probe")){m.virtio_probe=true;virtio_stop=true;}
        else if(!strcmp(argv[i],"--virtio-gpu-2d")){m.virtio_probe=true;m.virtio_2d=true;}
        else if(!strcmp(argv[i],"--virtio-net-probe"))m.virtio_net_probe=true;
        else if(!strcmp(argv[i],"--virtio-net-npcap")&&i+1<argc){
            m.virtio_net_probe=true;m.virtio_net_npcap=true;
            virtio_npcap_adapter=argv[++i];
        }
        else if(!strcmp(argv[i],"--virtio-net-fcs-absent"))
            m.virtio_net_fcs_absence_asserted=true;
        else if(!strcmp(argv[i],"--kbl-gpu-probe"))m.kbl_gpu_probe=true;
        else if(!strcmp(argv[i],"--kbl-gpu-native")){m.kbl_gpu_probe=true;kbl_native=true;}
        else if(!strcmp(argv[i],"--kbl-gpu-eve-inferred")){m.kbl_gpu_probe=true;m.kbl_eve_inferred=true;}
        else if(!strcmp(argv[i],"--cml-gpu-probe"))m.cml_gpu_probe=true;
        else if(!strcmp(argv[i],"--cml-gpu-preassigned")){m.cml_gpu_probe=true;m.cml_gpu_preassigned=true;}
        else if(!strcmp(argv[i],"--cml-gpu-pvinfo")){m.cml_gpu_probe=true;m.cml_gpu_preassigned=true;m.cml_gpu_pvinfo=true;}
        else if(!strcmp(argv[i],"--cml-gpu-inferred")){m.cml_gpu_probe=true;m.cml_gpu_preassigned=true;m.cml_gpu_pvinfo=true;m.cml_gpu_inferred=true;}
        else if(!strcmp(argv[i],"--babymega-i915-identity-probe"))m.babymega_i915_identity_probe=true;
        else if(!strcmp(argv[i],"--atlas-i915-identity-probe"))m.atlas_i915_identity_probe=true;
        else if(!strcmp(argv[i],"--e1000-probe"))m.e1000_probe=true;
        else if(!strcmp(argv[i],"--e1000-loopback")){m.e1000_probe=true;m.e1000_loopback=true;}
        else if(!strcmp(argv[i],"--e1000-loopback-peer")){m.e1000_probe=true;m.e1000_loopback=true;m.e1000_loopback_peer=true;}
        else if(!strcmp(argv[i],"--e1000-npcap")&&i+1<argc){m.e1000_probe=true;m.e1000_npcap=true;e1000_npcap_adapter=argv[++i];}
        else if(!strcmp(argv[i],"--ps2-keyboard"))m.ps2_enabled=true;
        else if(!strcmp(argv[i],"--ps2-mouse"))m.mouse_enabled=true;
        else if(!strcmp(argv[i],"--display"))m.display_requested=true;
        else if(!strcmp(argv[i],"--ec-lpc-probe")&&i+1<argc)ec_path=argv[++i];
        else if(!strcmp(argv[i],"--stoney-vbios")&&i+1<argc)stoney_vbios_path=argv[++i];
        else if(!strcmp(argv[i],"--eve-userspace-profile"))eve_profile=true;
        else if(!strcmp(argv[i],"--nautilus-userspace-profile"))nautilus_profile=true;
        else if(!strcmp(argv[i],"--tpm-polling"))m.tpm_polling=true;
        else if(!strcmp(argv[i],"--debug-stack"))m.debug_stack=true;
        else if(!strcmp(argv[i],"--trap-unhandled-msrs"))trap_unhandled_msrs=true;
        else if(!strcmp(argv[i],"--amd-conservative-cpu"))amd_conservative=true;
        else if(!strcmp(argv[i],"--tpm-os-handoff"))tpm_os_handoff=true;
        else if(!strcmp(argv[i],"--kernel") && i+1<argc)kernel=argv[++i];
        else if(!strcmp(argv[i],"--picasso-bootblock") && i+1<argc)bootblock=argv[++i];
        else if(!strcmp(argv[i],"--disk") && i+1<argc)disk_path=argv[++i];
        else if(!strcmp(argv[i],"--link-ahci-disk") && i+1<argc){link_ahci_path=argv[++i];m.link_ahci=true;}
        else if(!strcmp(argv[i],"--target") && i+1<argc)target_path=argv[++i];
        else if(!strcmp(argv[i],"--nvram") && i+1<argc)nvram_path=argv[++i];
        else if(!strcmp(argv[i],"--flash-readonly") && i+1<argc)flash_path=argv[++i];
        else if(!strcmp(argv[i],"--flash-state") && i+1<argc)flash_state=argv[++i];
        else if((!strcmp(argv[i],"--tpm-state") || !strcmp(argv[i],"--tpm-create")) && i+1<argc) {
            if(tpm_path){fprintf(stderr,"Choose one TPM state attachment\n");return 2;}
            tpm_create=!strcmp(argv[i],"--tpm-create");tpm_path=argv[++i];
        }
        else if(!strcmp(argv[i],"--append") && i+1<argc)command=argv[++i];
        else if(!strcmp(argv[i],"--reserve-top-mib") && i+1<argc) {
            const char *value=argv[++i];char *end;
            unsigned long n=strtoul(value,&end,10);
            if(value[0]<'0' || value[0]>'9' || *end || n<1 || n>2047) {
                fprintf(stderr,"Invalid top-of-RAM reservation\n");return 2;
            }
            reserve_top=(uint64_t)n*1024*1024;
        }
        else if(!strcmp(argv[i],"--run-seconds") && i+1<argc) {
            char *end;unsigned long n=strtoul(argv[++i],&end,10);
            if(*end || n<1 || n>86400){fprintf(stderr,"Invalid runtime\n");return 2;}
            m.seconds=(unsigned)n;
        }
        else {fprintf(stderr,"Usage: %s --probe | --self-test | --kernel FILE | --picasso-bootblock FILE [--disk READONLY_IMAGE] [--link-ahci-disk READONLY_IMAGE] [--target WRITABLE_IMAGE] [--nvram STATE_FILE] [--flash-readonly AP_IMAGE | --flash-state STATE_FILE] [--tpm-state FILE | --tpm-create NEW_FILE] [--tpm-os-handoff] [--tpm-polling] [--append CMDLINE] [--serial-stdin] [--gpu-probe | --stoney-gpu-probe [--stoney-vbios ROM] [--stoney-fuse N] | --virtio-gpu-probe | --virtio-gpu-2d | --virtio-net-probe | --virtio-net-npcap ADAPTER [--virtio-net-fcs-absent] | --kbl-gpu-probe | --kbl-gpu-native | --kbl-gpu-eve-inferred | --cml-gpu-probe | --cml-gpu-preassigned | --cml-gpu-pvinfo | --babymega-i915-identity-probe | --atlas-i915-identity-probe | --e1000-probe | --e1000-npcap ADAPTER] [--display] [--ps2-keyboard] [--ps2-mouse] [--eve-userspace-profile | --nautilus-userspace-profile] [--trap-unhandled-msrs] [--amd-conservative-cpu] [--reserve-top-mib N] [--run-seconds N]\n",argv[0]);return 2;}
    }
    if(ec_path&&!eve_profile){fprintf(stderr,"EC LPC probe requires --eve-userspace-profile\n");return 2;}
    if(stoney_vbios_path&&!m.stoney_gpu_probe){fprintf(stderr,"--stoney-vbios requires --stoney-gpu-probe\n");return 2;}
    if(m.link_ahci && (!kernel || bootblock || smoke || probe || m.virtio_probe || m.virtio_net_probe || m.gpu_probe ||
       m.stoney_gpu_probe || m.kbl_gpu_probe || m.cml_gpu_probe || m.babymega_i915_identity_probe || m.atlas_i915_identity_probe || m.e1000_probe || flash_path || flash_state)) {
        fprintf(stderr,"Link AHCI requires a kernel-only run and cannot be combined with another experimental board device\n");return 2;
    }
    const char *noaux=strstr(command,"i8042.noaux");size_t noaux_len=strlen("i8042.noaux");
    bool noaux_on=noaux&&(noaux==command||noaux[-1]==' ')&&(!noaux[noaux_len]||noaux[noaux_len]==' ');
    const char *bare=strstr(command,"psmouse.proto=bare");size_t bare_len=strlen("psmouse.proto=bare");
    bool bare_on=bare&&(bare==command||bare[-1]==' ')&&(!bare[bare_len]||bare[bare_len]==' ');
    if(m.mouse_enabled&&(!m.ps2_enabled||!bare_on||noaux_on)){fprintf(stderr,"PS/2 mouse requires --ps2-keyboard, psmouse.proto=bare and enabled AUX discovery\n");return 2;}
    if(m.ps2_enabled&&(!m.display_requested||(!m.mouse_enabled&&!noaux_on))){fprintf(stderr,"PS/2 keyboard requires --display and either --ps2-mouse or explicit i8042.noaux kernel option\n");return 2;}
    if((m.kbl_gpu_probe||m.cml_gpu_probe||m.stoney_gpu_probe||m.babymega_i915_identity_probe||m.atlas_i915_identity_probe)&&(m.virtio_probe||m.gpu_probe||bootblock||smoke||probe)){
        fprintf(stderr,"GPU probe profiles are opt-in kernel-only paths and cannot be combined with another GPU or boot mode\n");return 2;
    }
    if((m.kbl_gpu_probe&&m.cml_gpu_probe)||(m.stoney_gpu_probe&&(m.kbl_gpu_probe||m.cml_gpu_probe))||
       (m.babymega_i915_identity_probe&&(m.kbl_gpu_probe||m.cml_gpu_probe||m.stoney_gpu_probe))){fprintf(stderr,"Choose one GPU profile\n");return 2;}
    if(m.atlas_i915_identity_probe&&(m.kbl_gpu_probe||m.cml_gpu_probe||m.stoney_gpu_probe||m.babymega_i915_identity_probe)) {fprintf(stderr,"Choose one GPU profile\n");return 2;}
    if(m.babymega_i915_identity_probe&&!kernel){fprintf(stderr,"Babymega identity probe requires an original kernel boot path\n");return 2;}
    if(m.atlas_i915_identity_probe&&!kernel){fprintf(stderr,"Atlas i915 identity probe requires an original kernel boot path\n");return 2;}
    if(m.kbl_eve_inferred && !m.kbl_gpu_probe){fprintf(stderr,"Eve inferred topology requires the Kaby Lake GPU path\n");return 2;}
    if(m.e1000_probe&&(!kernel||bootblock||smoke||probe)) {
        fprintf(stderr,"e1000 probe requires a kernel boot and cannot be used with firmware or self-test modes\n");return 2;
    }
    if(m.virtio_net_probe&&(!kernel||bootblock||smoke||probe||m.link_ahci||m.e1000_probe||
       m.gpu_probe||m.stoney_gpu_probe||m.kbl_gpu_probe||m.cml_gpu_probe||m.babymega_i915_identity_probe||m.atlas_i915_identity_probe)) {
        fprintf(stderr,"VirtIO-net guest-bind probe requires a kernel boot and cannot be combined with Link AHCI, e1000, or board-specific GPU profiles\n");return 2;
    }
    if(m.virtio_net_npcap&&(!virtio_npcap_adapter||!virtio_npcap_adapter[0])) {
        fprintf(stderr,"--virtio-net-npcap requires an exact non-empty \\Device\\NPF_{GUID} adapter name\n");return 2;
    }
    if(m.virtio_net_fcs_absence_asserted&&!m.virtio_net_npcap) {
        fprintf(stderr,"--virtio-net-fcs-absent is a per-run assertion and requires --virtio-net-npcap\n");return 2;
    }
    if(m.e1000_npcap && (!e1000_npcap_adapter || !e1000_npcap_adapter[0] ||
                         m.e1000_loopback)) {
        fprintf(stderr,"--e1000-npcap requires an exact non-loopback adapter name and cannot be combined with loopback\n");return 2;
    }
    if(eve_profile&&(!kernel||(!m.virtio_2d&&!m.kbl_gpu_probe)||!amd_conservative||bootblock||smoke||probe||m.gpu_probe||virtio_stop||!flash_path||flash_state)) {
        fprintf(stderr,"Eve userspace profile requires an AMD-conservative kernel boot, read-only Eve AP ROM, and either VirtIO 2D or the Kaby Lake GPU probe\n");return 2;
    }
    if(eve_profile&&nautilus_profile){fprintf(stderr,"Choose one board identity profile\n");return 2;}
    if(nautilus_profile&&(!kernel||!amd_conservative||bootblock||smoke||probe||m.gpu_probe||virtio_stop||!flash_path||flash_state)) {
        fprintf(stderr,"Nautilus userspace profile requires an AMD-conservative kernel boot and a read-only AP ROM\n");return 2;
    }
    if(m.display_requested&&(!m.virtio_2d||!kernel||bootblock||smoke||probe||m.gpu_probe||virtio_stop)) {
        fprintf(stderr,"Display requires --virtio-gpu-2d kernel boot\n");return 2;
    }
    if(amd_conservative) {
        if(!kernel || bootblock || smoke || probe) {
            fprintf(stderr,"AMD conservative CPU requires a diagnostic kernel boot\n");return 2;
        }
    }
    if(reserve_top && (!kernel || bootblock || smoke || probe)) {
        fprintf(stderr,"Memory reservation requires diagnostic kernel boot\n");return 2;
    }
    if(trap_unhandled_msrs && (!kernel || bootblock || smoke || probe)) {
        fprintf(stderr,"MSR diagnostic requires a kernel boot\n");return 2;
    }
    if(flash_path && flash_state){fprintf(stderr,"Choose one flash attachment mode\n");return 2;}
    if(m.gpu_probe && !kernel){fprintf(stderr,"GPU probe requires diagnostic kernel boot\n");return 2;}
    if(m.stoney_gpu_probe && !kernel){fprintf(stderr,"Stoney GPU probe requires diagnostic kernel boot\n");return 2;}
    if(m.stoney_fuse_override && !m.stoney_gpu_probe){fprintf(stderr,"--stoney-fuse requires --stoney-gpu-probe\n");return 2;}
    if(m.virtio_probe && (!kernel || bootblock || smoke || probe || m.gpu_probe || (m.virtio_2d && virtio_stop))) {
        fprintf(stderr,"VirtIO GPU probe requires a kernel boot and excludes the AMD GPU probe\n");return 2;
    }
    if(m.tpm_polling && (!kernel || bootblock || smoke || probe || !tpm_path)) {
        fprintf(stderr,"TPM polling profile requires a kernel and explicit TPM state\n");return 2;
    }
    if(tpm_os_handoff && (!tpm_path || !kernel || smoke)) {
        fprintf(stderr,"TPM OS handoff requires a kernel and explicit TPM state\n");return 2;
    }
    if((bootblock && (kernel || smoke || probe)) || (smoke && kernel) || (!smoke && !probe && !kernel && !bootblock)) {
        fprintf(stderr,"Choose a single kernel, Picasso bootblock, or self-test boot path\n");return 2;
    }
    m.picasso_bootblock=bootblock!=NULL;
    if(report(WHvGetCapability(WHvCapabilityCodeHypervisorPresent,&present,sizeof present,NULL),"WHvGetCapability") || !present) {
        fprintf(stderr,"Windows Hypervisor Platform is unavailable. Enable the Windows Hypervisor Platform optional feature and hardware virtualization.\n");return 1;
    }
    puts("CrOS-Box: native Windows Hypervisor Platform available");
    if(probe && !smoke && !kernel)return 0;
    m.memory.size=smoke?2*1024*1024:(eve_profile||nautilus_profile)?UINT64_C(2)*1024*1024*1024:
        m.cml_gpu_probe?UINT64_C(1)*1024*1024*1024:512*1024*1024;
    void *ram=VirtualAlloc(NULL,m.memory.size,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    m.memory.data=ram;
    if(!ram){fprintf(stderr,"VirtualAlloc failed\n");return 1;}
    if(m.e1000_npcap || m.virtio_net_npcap) {
        e1000_npcap_provider_init(&m.e1000_npcap_provider);
        if(e1000_npcap_provider_load(&m.e1000_npcap_provider,NULL)!=E1000_HOST_PACKET_OK) {
            fprintf(stderr,"Npcap provider unavailable: %s; install Npcap separately and retry\n",
                    e1000_npcap_provider_error(&m.e1000_npcap_provider));goto cleanup;
        }
    }
    if(m.e1000_npcap) {
        e1000_host_packet_init(&m.e1000_host_packet);
        enum e1000_host_packet_result opened=e1000_host_packet_open(
            &m.e1000_host_packet,e1000_npcap_host_packet_ops(),
            &m.e1000_npcap_provider,e1000_npcap_adapter);
        if(opened!=E1000_HOST_PACKET_OK) {
            fprintf(stderr,"Cannot open exact Npcap adapter '%s': %s\n",
                    e1000_npcap_adapter,e1000_npcap_provider_error(&m.e1000_npcap_provider));goto cleanup;
        }
        e1000_host_link_init(&m.e1000_host_link,&m.e1000_host_packet);
        fprintf(stderr,"Npcap adapter '%s' opened; TX uses guest e1000 descriptors. RX will stop explicitly until MAC filtering/FCS/checksum semantics are implemented.\n",
                e1000_npcap_adapter);
    }
    if(m.virtio_net_npcap) {
        static const uint8_t mac[]={0x02,0x43,0x52,0x4f,0x53,0x01};
        e1000_host_packet_init(&m.virtio_host_packet);
        enum e1000_host_packet_result opened=e1000_host_packet_open(
            &m.virtio_host_packet,e1000_npcap_host_packet_ops(),
            &m.e1000_npcap_provider,virtio_npcap_adapter);
        if(opened!=E1000_HOST_PACKET_OK) {
            fprintf(stderr,"Cannot open exact Npcap adapter '%s': %s\n",
                virtio_npcap_adapter,e1000_npcap_provider_error(&m.e1000_npcap_provider));goto cleanup;
        }
        if(!virtio_npcap_backend_init(&m.virtio_npcap,&m.virtio_host_packet,
             virtio_npcap_adapter,mac,m.virtio_net_fcs_absence_asserted,NULL)) {
            fprintf(stderr,"VirtIO Npcap backend rejected adapter identity or configuration\n");goto cleanup;
        }
        m.virtio_npcap_filter.provider=&m.e1000_npcap_provider;
        m.virtio_npcap_filter.packet=&m.virtio_host_packet;
        if(!virtio_npcap_backend_install_capture_filter(&m.virtio_npcap,
               virtio_npcap_install_filter,&m)) {
            fprintf(stderr,"Cannot install VirtIO Npcap BPF before PCI attach: %s\n",
                e1000_npcap_provider_error(&m.e1000_npcap_provider));goto cleanup;
        }
        fprintf(stderr,"VirtIO Npcap adapter '%s' capture filter installed before PCI attach; FCS absence %s\n",
            virtio_npcap_adapter,m.virtio_net_fcs_absence_asserted?"explicitly asserted":"unknown (RX stops on first frame)");
    }
    HANDLE timer=NULL;bool created=false;
    if(m.gpu_probe) {
        m.gpu_memory=VirtualAlloc(NULL,AMD_GPU_PROBE_BYTES,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
        if(!m.gpu_memory || !amd_gpu_probe_init(&m.gpu,m.gpu_memory))goto cleanup;
        fprintf(stderr,"Experimental GPU probe 00:03.0 1002:15d8 model revision 0; not a Gumboz hardware profile; NBIO strap unknown\n");
    }
    if(m.stoney_gpu_probe) {
        if(!amd_stoney_pci_init(&m.stoney_gpu) ||
           !amd_stoney_pci_bind_dma(&m.stoney_gpu,&m,stoney_dma_read,stoney_dma_write) ||
           (m.stoney_fuse_override && !amd_stoney_pci_bind_pcie_backend(&m.stoney_gpu,&m,stoney_pcie_read,stoney_pcie_write)))goto cleanup;
        fprintf(stderr,"Experimental Stoney GPU 00:01.0 1002:98e4; BAR0=0x%llx/0x%llx BAR2=0x%llx/0x%llx BAR5=0x%llx/0x%llx; guest SDMA DMA bound, IH/TRAP and strap remain explicit\n",
            (unsigned long long)m.stoney_gpu.bars[0].base,(unsigned long long)m.stoney_gpu.bars[0].size,
            (unsigned long long)m.stoney_gpu.bars[2].base,(unsigned long long)m.stoney_gpu.bars[2].size,
            (unsigned long long)m.stoney_gpu.bars[5].base,(unsigned long long)m.stoney_gpu.bars[5].size);
    }
    if(tpm_path) {
        wchar_t path[32768];
        if(!MultiByteToWideChar(CP_ACP,0,tpm_path,-1,path,32768) || !tpm_engine_open(path,tpm_create)) {
            fprintf(stderr,"Cannot open TPM state (missing, locked, invalid, or engine failure)\n");goto cleanup;
        }
        tpm_active=true;
        if(tpm_os_handoff && !tpm_boot_os_handoff(tpm_engine_execute,NULL))goto cleanup;
    }
    legacy_init(&m.legacy);uart_init(&m.uart,serial_irq,output,&m);
    if(m.e1000_probe) {
        uint16_t words[64]={0};words[10]=0x6000;words[15]=0x80;
        /* Intel 8254x EEPROM words 0..2 hold the byte-paired MAC and word
         * 3fh closes the 0xbaba checksum. This is a deterministic, locally
         * administered virtual address, not a claim about Gumboz hardware. */
        words[0]=0x0002;words[1]=0x1000;words[2]=0x0000;
        uint32_t eeprom_sum=0;for(unsigned i=0;i<0x3f;i++)eeprom_sum+=words[i];
        words[0x3f]=(uint16_t)(0xbaba-(uint16_t)eeprom_sum);
        const struct e1000_ids ids={0x8086,0x100e,0,0};
        m.e1000_tx_programming=true;m.e1000_rx_programming=true;
        if(!e1000_eecd_init(&m.e1000_eecd,words,64,true) ||
           !e1000_interrupt_init(&m.e1000_interrupt,0,e1000_irq,&m) ||
           !e1000_phy_status_init(&m.e1000_phy) ||
           !e1000_mdic_init(&m.e1000_mdic,&m.e1000_interrupt,e1000_phy_status_transfer,&m.e1000_phy) ||
           !e1000_bus_init(&m.e1000,&m.e1000_eecd,&m.e1000_interrupt,&ids,0xd2100000,0xc100) ||
           !e1000_bus_bind_mdic(&m.e1000,&m.e1000_mdic) ||
           !e1000_bus_bind_tx_ring(&m.e1000,&m.e1000_tx_ring,&m.e1000_tx_enabled,
                                  &m.e1000_tx_programming) ||
           !e1000_bus_bind_rx_ring(&m.e1000,&m.e1000_rx_ring,&m.e1000_rx_enabled,
                                  &m.e1000_rx_programming))goto cleanup;
        if(m.e1000_loopback &&
           (!e1000_loopback_init(&m.e1000_loopback_queue) ||
            (m.e1000_loopback_peer && !e1000_loopback_peer_init(&m.e1000_peer,&m.e1000_loopback_queue,
                (const uint8_t[]){2,0,0,0,0,1},(const uint8_t[]){192,0,2,1})) ||
            !e1000_phy_status_observe(&m.e1000_phy,true,true,false,false) ||
            !e1000_bus_status_inputs(&m.e1000,&(struct e1000_status_inputs){
                .full_duplex=true,.link_up=true,.speed_code=2,.asd_code=2})))goto cleanup;
        /* The owner routes the legacy e1000 line to PIC IRQ10; publish the
         * same conventional PCI interrupt-line value to the guest. */
        m.e1000.interrupt_line=10;
        fprintf(stderr,"Experimental e1000 00:04.0 8086:100e MMIO=0xd2100000; %s\n",
                m.e1000_loopback_peer?"explicit loopback peer profile":
                m.e1000_loopback?"explicit loopback link profile":
                m.e1000_npcap?"optional Npcap host packet TX profile":"host packet backend absent");
    }
    if(m.ps2_enabled)ps2_keyboard_init(&m.keyboard,keyboard_irq,&m);
    if(m.mouse_enabled){m.pointer_x=m.pointer_y=0;m.pointer_buttons=0;ps2_mouse_init(&m.mouse);if(!ps2_keyboard_attach_aux(&m.keyboard,mouse_irq,&m))goto cleanup;}
    if(m.virtio_probe) {
        m.virtio_gpu=virtio_gpu_pci_create(m.memory,0xd2000000,10,virtio_probe_dma,virtio_probe_place,virtio_probe_irq,virtio_probe_config,virtio_probe_reset,&m);
        if(!m.virtio_gpu)goto cleanup;
        if(m.virtio_2d) {
            m.virtio_core=virtio_gpu_2d_new(m.memory,64u*1024u*1024u,virtio_backing_dma,&m);
            if(!m.virtio_core)goto cleanup;
            if(m.display_requested){m.display=win_display_new(true);if(!m.display)goto cleanup;if(m.ps2_enabled)win_display_keyboard(m.display,keyboard_key,&m);if(m.mouse_enabled)win_display_pointer(m.display,mouse_motion,&m);}
            fprintf(stderr,"Experimental VirtIO GPU 2D 00:03.0 1af4:1050; software output preferred 1024x768, presenter=%s\n",m.display?"Windows":"off");
        } else fprintf(stderr,"Experimental VirtIO GPU discovery probe 00:03.0 1af4:1050; GPU commands stop without completion\n");
    }
    if(m.virtio_net_probe) {
        static const uint8_t mac[6]={0x02,0x43,0x52,0x4f,0x53,0x01};
        struct virtio_net_backend net_backend,*net_backend_ptr=NULL;
        if(m.virtio_net_npcap) {
            if(!virtio_npcap_backend_device_ops(&m.virtio_npcap,&net_backend)) {
                fprintf(stderr,"VirtIO Npcap backend device binding setup failed\n");goto cleanup;
            }
            net_backend_ptr=&net_backend;
        }
        m.virtio_net=virtio_net_pci_create(m.memory,(uint32_t)VIRTIO_NET_RUNTIME_BAR,
            VIRTIO_NET_RUNTIME_IRQ,virtio_net_probe_dma,virtio_net_probe_place,
            virtio_net_probe_irq,mac,net_backend_ptr,&m);
        if(!m.virtio_net) {
            fprintf(stderr,"VirtIO-net PCI guest-bind probe setup failed; no device published\n");goto cleanup;
        }
        if(m.virtio_net_npcap&&!virtio_npcap_backend_bind_pci(&m.virtio_npcap,m.virtio_net)) {
            fprintf(stderr,"VirtIO Npcap guest RX binding failed; no packet completion published\n");goto cleanup;
        }
        fprintf(stderr,m.virtio_net_npcap?
            "Experimental VirtIO-net PCI 00:05.0 1af4:1041 BAR0=0x%llx/0x%llx IRQ=%u; opt-in Npcap backend attached\n":
            "Experimental VirtIO-net PCI guest-bind probe 00:05.0 1af4:1041 BAR0=0x%llx/0x%llx IRQ=%u; no backend attached, carrier down, no packet TX/RX\n",
            (unsigned long long)VIRTIO_NET_RUNTIME_BAR,
            (unsigned long long)VIRTIO_NET_RUNTIME_BAR_SIZE,VIRTIO_NET_RUNTIME_IRQ);
    }
    if(m.kbl_gpu_probe) {
        kbl_host_bridge_init(&m.kbl_host);
        m.kbl_window=gen9_gtt_window_create(8u*1024u*1024u);
        if(!m.kbl_window||!kbl_gpu_pci_init(&m.kbl_gpu,m.kbl_window) ||
           !kbl_gpu_pci_bind_guest_memory(&m.kbl_gpu,&m.memory))goto cleanup;
        fprintf(stderr,"KBL BAR0 contract base=0x%llx size=0x%llx upper-GGTT=0x%llx size=0x%llx page-aligned=yes perms=rw overlap=%s mapping=%s ram-overlap=%s ram-size=0x%llx\n",
                (unsigned long long)m.kbl_gpu.bar.base,(unsigned long long)m.kbl_gpu.bar.size,
                (unsigned long long)(m.kbl_gpu.bar.base+m.kbl_gpu.bar.size/2),
                (unsigned long long)UINT64_C(0x800000),
                kbl_gpu_pci_validate_ggtt_mapping(m.kbl_gpu.bar.base,m.kbl_gpu.bar.size,
                    UINT64_C(0x800000),m.kbl_gpu.bar.base+m.kbl_gpu.bar.size/2,
                    UINT64_C(0x800000),true,true)?"none":"invalid",
                kbl_gpu_pci_validate_ggtt_mapping(m.kbl_gpu.bar.base,m.kbl_gpu.bar.size,
                    UINT64_C(0x800000),m.kbl_gpu.bar.base+m.kbl_gpu.bar.size/2,
                    UINT64_C(0x800000),true,true)?"valid":"invalid",
                (m.kbl_gpu.bar.base<m.memory.size && m.kbl_gpu.bar.base+m.kbl_gpu.bar.size>0)?"yes":"no",
                (unsigned long long)m.memory.size);
        if(m.kbl_eve_inferred)kbl_gpu_pci_set_eve_topology(&m.kbl_gpu,true);
        if(kbl_native)kbl_gpu_pci_set_pvinfo(&m.kbl_gpu,false);
        fprintf(stderr,"Experimental Kaby Lake GPU 00:02.0 8086:591e rev 02; %s; %s\n",
                kbl_native?"native PCI/display profile (PVINFO disabled)":"GVT/PVINFO profile",
                m.kbl_eve_inferred?"explicit inferred Eve GT2 topology (not raw fuse evidence)":"unsupported i915 MMIO stops explicitly");
    }
    if(m.cml_gpu_probe) {
        cml_host_bridge_init(&m.cml_host);
        m.cml_window=gen9_gtt_window_create(8u*1024u*1024u);
        if(!m.cml_window||!cml_gpu_pci_init(&m.cml_gpu,m.cml_window,m.memory.size) ||
           (m.cml_gpu_preassigned&&!cml_gpu_pci_preassign_bars(&m.cml_gpu)) ||
           !cml_gpu_pci_bind_guest_memory(&m.cml_gpu,&m.memory))goto cleanup;
        cml_gpu_pci_set_pvinfo(&m.cml_gpu,m.cml_gpu_pvinfo);
        cml_gpu_pci_set_inferred(&m.cml_gpu,m.cml_gpu_inferred);
        fprintf(stderr,"Experimental Comet Lake GPU 00:02.0 8086:9b41 rev 02; documented BAR/GGTT profile; %s; %s; ACPI/IRQ/reset remain explicit\n",
                m.cml_gpu_preassigned?"firmware-style BAR assignment enabled":"BAR assignment left to guest firmware",
                m.cml_gpu_inferred?"explicit inferred DFSM=0 profile":"DFSM remains explicit stop");
    }
    dw_i2c_init(&m.i2c,board_i2c,i2c_irq,&m);
    amd_gpio_init(&m.gpio,gpio_irq,&m);
    cr50_init(&m.cr50,tpm_active?tpm_engine_execute:NULL,NULL);cr50_i2c_init(&m.cr50_bus,&m.cr50,cr50_ready,&m);
    m.cr50_bus_fault=false;
    if(flash_path || flash_state) {
        m.flash=VirtualAlloc(NULL,SPI_NOR_SIZE,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
        if(!m.flash)goto cleanup;
        if(flash_path) {
            FILE *f=fopen(flash_path,"rb");if(!f){perror(flash_path);goto cleanup;}
            size_t got=fread(m.flash,1,SPI_NOR_SIZE,f);int extra=fgetc(f);bool bad=ferror(f)!=0;fclose(f);
            if(got!=SPI_NOR_SIZE || extra!=EOF || bad){fprintf(stderr,"Read-only AP flash must be exactly 16 MiB\n");goto cleanup;}
            spi_nor_init(&m.nor,m.flash,NULL,NULL);m.nor.status1=0x9c;m.nor.wp_asserted=true;
        } else {
            m.flash_file=CreateFileA(flash_state,GENERIC_READ|GENERIC_WRITE,0,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
            if(m.flash_file==INVALID_HANDLE_VALUE){m.flash_file=NULL;fprintf(stderr,"Cannot exclusively open flash state\n");goto cleanup;}
            uint8_t header[32];DWORD got=0;LARGE_INTEGER size;
            if(!GetFileSizeEx(m.flash_file,&size)||size.QuadPart!=SPI_NOR_SIZE+32 ||
               !ReadFile(m.flash_file,header,sizeof header,&got,NULL)||got!=sizeof header||
               memcmp(header,"CrOSBox-FLASH-1",16)|| (header[16]&3) || (header[17]&~0x42) ||
               ((header[16]&0x40)&&((header[16]>>2)&7)==6)) {
                fprintf(stderr,"Invalid flash state; refusing modification\n");goto cleanup;
            }
            if(!ReadFile(m.flash_file,m.flash,SPI_NOR_SIZE,&got,NULL)||got!=SPI_NOR_SIZE)goto cleanup;
            spi_nor_init(&m.nor,m.flash,flash_commit,&m);m.nor.commit_status=flash_commit_status;
            m.nor.status1=header[16];m.nor.status2=header[17];
        }
        amd_spi_init(&m.spi,flash_transfer,&m);
        const uint8_t lpc[]={0x22,0x10,0x0e,0x79,3,0,0,0,0x51,0,1,6,0,0,0,0};
        const uint8_t smbus[]={0x22,0x10,0x0b,0x79,3,0,0,0,0x59,0,5,0x0c,0,0,0x80,0};
        memcpy(m.lpc_config,lpc,sizeof lpc);memcpy(m.smbus_config,smbus,sizeof smbus);
        uint32_t base=0xfec10002;memcpy(m.lpc_config+0xa0,&base,4);
        m.lpc_config[0xbb]=1;
    }
    m.cmos[0x15]=0x80;m.cmos[0x16]=2; /* 640 KiB conventional memory. */
    m.cmos[0x2f]=0x82; /* PC CMOS checksum for bytes 0x10..0x2d. */
    if(nvram_path) {
        const uint8_t magic[16]="CrOSBox-NVRAM-1";
        uint8_t state[144]={0};DWORD count=0;bool fresh=true;
        m.nvram=CreateFileA(nvram_path,GENERIC_READ|GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
        if(m.nvram==INVALID_HANDLE_VALUE && GetLastError()==ERROR_FILE_EXISTS) {
            fresh=false;
            m.nvram=CreateFileA(nvram_path,GENERIC_READ|GENERIC_WRITE,0,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
        }
        if(m.nvram==INVALID_HANDLE_VALUE){m.nvram=NULL;fprintf(stderr,"Cannot exclusively open NVRAM state\n");goto cleanup;}
        if(fresh) {
            memcpy(state,magic,16);
            memcpy(state+16,m.cmos,sizeof m.cmos);
            if(!WriteFile(m.nvram,state,sizeof state,&count,NULL)||count!=sizeof state||!FlushFileBuffers(m.nvram))goto cleanup;
        } else {
            LARGE_INTEGER size;
            if(!GetFileSizeEx(m.nvram,&size)||size.QuadPart!=sizeof state||
               !ReadFile(m.nvram,state,sizeof state,&count,NULL)||count!=sizeof state||memcmp(state,magic,16)) {
                fprintf(stderr,"Invalid NVRAM state; refusing to modify file\n");goto cleanup;
            }
            memcpy(m.cmos,state+16,sizeof m.cmos);
        }
    }
    if(disk_path) {
        m.disk_fd=_open(disk_path,_O_RDONLY|_O_BINARY);
        if(m.disk_fd<0){perror(disk_path);goto cleanup;}
        struct _stat64 st;BY_HANDLE_FILE_INFORMATION info;
        if(_fstat64(m.disk_fd,&st) || (st.st_mode&_S_IFMT)!=_S_IFREG || st.st_size<512 || st.st_size%512 ||
           !GetFileInformationByHandle((HANDLE)_get_osfhandle(m.disk_fd),&info)) {
            fprintf(stderr,"Disk must be a regular sector-aligned image file\n");goto cleanup;
        }
        nvme_init(&m.nvme,&m.memory,m.disk_fd,(uint64_t)st.st_size,storage_irq,&m);m.nvme.config[0x3c]=6;
    }
    if(link_ahci_path) {
        m.link_ahci_fd=_open(link_ahci_path,_O_RDONLY|_O_BINARY);
        if(m.link_ahci_fd<0){perror(link_ahci_path);goto cleanup;}
        struct _stat64 st;BY_HANDLE_FILE_INFORMATION info;
        if(_fstat64(m.link_ahci_fd,&st) || (st.st_mode&_S_IFMT)!=_S_IFREG || st.st_size<512 || st.st_size%512 ||
           !GetFileInformationByHandle((HANDLE)_get_osfhandle(m.link_ahci_fd),&info)) {
            fprintf(stderr,"Link AHCI disk must be a regular sector-aligned image file\n");goto cleanup;
        }
        m.link_ahci_size=(uint64_t)st.st_size;
    }
    if(target_path) {
        /* Exclusive sharing prevents simultaneous use, including hard-link aliases
           of the already-open read-only recovery disk. Never create/truncate here. */
        if(_sopen_s(&m.target_fd,target_path,_O_RDWR|_O_BINARY,_SH_DENYRW,0)) {
            fprintf(stderr,"Cannot exclusively open writable target: %s\n",target_path);goto cleanup;
        }
        struct _stat64 st;BY_HANDLE_FILE_INFORMATION info;
        if(_fstat64(m.target_fd,&st) || (st.st_mode&_S_IFMT)!=_S_IFREG || st.st_size<512 || st.st_size%512 ||
           !GetFileInformationByHandle((HANDLE)_get_osfhandle(m.target_fd),&info)) {
            fprintf(stderr,"Target must be a regular sector-aligned image file\n");goto cleanup;
        }
        nvme_init(&m.target,&m.memory,m.target_fd,(uint64_t)st.st_size,target_irq,&m);
        m.target.writable=true;nvme_config_write(&m.target,0x10,4,0xe0010000);m.target.config[0x3c]=13;
    }
    if(m.link_ahci && !link_ahci_init(&m)) {
        fprintf(stderr,"Link AHCI profile initialization failed; no controller attached\n");goto cleanup;
    }
    if(m.link_ahci)fprintf(stderr,"Experimental Link SATA attachment: 00:1f.2 8086:1e03; BAR5=%016llx/0x%llx; one virtual port, DMA bounded to guest RAM; config revision/class and board IRQ wiring remain unsupported\n",
        (unsigned long long)m.link_ahci_pci.abar.base,(unsigned long long)m.link_ahci_pci.abar.size);
    if(ec_path) {
        FILE *ec_file=fopen(ec_path,"rb");
        if(!ec_file){fprintf(stderr,"EC image open failed\n");goto cleanup;}
        m.ec_flash=malloc(EVE_EC_FLASH_SIZE);
        bool valid=m.ec_flash&&fread(m.ec_flash,1,EVE_EC_FLASH_SIZE,ec_file)==EVE_EC_FLASH_SIZE&&fgetc(ec_file)==EOF&&!ferror(ec_file);
        fclose(ec_file);
        if(!valid){fprintf(stderr,"EC image must contain exactly 512 KiB\n");goto cleanup;}
        if(!ec_eve_image_supported(m.ec_flash,EVE_EC_FLASH_SIZE)){fprintf(stderr,"EC image does not match supported Eve profile\n");goto cleanup;}
        m.ec_version=calloc(1,sizeof *m.ec_version);
        if(!m.ec_version||!ec_version_load_ro(m.ec_version,m.ec_flash,EVE_EC_FLASH_SIZE)){
            fprintf(stderr,"EC RO program-memory load unsupported\n");goto cleanup;
        }
        fprintf(stderr,"EC modeled RO context loaded: %zu bytes, entry 0x%08x; no EC CPU execution\n",
            m.ec_version->loaded,m.ec_version->entry);
        m.ec_backend=(struct ec_read_backend){ec_flash_read,&m,NULL};ec_lpc_init(&m.ec,ec_dispatch,&m);
        ec_events_init(&m.ec_events);
        /* Original host-command initialization publishes INTERFACE_READY (14).
         * No other physical board events or restored masks are invented. */
        if(!ec_events_set_pending(&m.ec_events,1u<<13))goto cleanup;
        m.ec.events=&m.ec_events;
        ec_motion_init(&m.ec_motion);
        /* Original LPC-enabled motion task publishes presence before its
         * sensor loop. This models that prologue, not sensor initialization. */
        ec_motion_start(&m.ec_motion);m.ec.motion=&m.ec_motion;
        /* No accessory/VDM producer is exposed. Original cold metadata is
         * zero-initialized; do not infer negotiated power or a PD controller. */
        ec_pd_identity_init(&m.ec_pd_identity);
        ec_pd_hash_init(&m.ec_pd_hash);ec_pd_discovery_init(&m.ec_pd_discovery);ec_pd_power_init(&m.ec_pd_power);ec_panic_init(&m.ec_panic);ec_console_init(&m.ec_console); /* New virtual EC, no retained panic producer. */
        fprintf(stderr,"Opt-in virtual EC LPC probe: read-only image; no EC firmware execution or update support\n");
    }
boot_again:
    if(bootblock) {
        /* Gumboz BIOS directory type 0x62: 64 KiB at 0x02030000.
         * This reproduces only the x86 entry after PSP decompression; the PSP,
         * its verification, APOB and shared-memory handoff are not executed. */
        uint8_t *destination=guest_ptr(&m.memory,0x02030000,65536);
        FILE *f=fopen(bootblock,"rb");
        if(!f || !destination){if(f)fclose(f);fprintf(stderr,"Cannot load Picasso bootblock\n");goto cleanup;}
        size_t got=fread(destination,1,65536,f);int extra=fgetc(f);bool bad=ferror(f)!=0;fclose(f);
        if(got!=65536 || extra!=EOF || bad){fprintf(stderr,"Picasso bootblock must be exactly 64 KiB\n");goto cleanup;}
        fprintf(stderr,"Diagnostic Picasso x86 reset at 0x0203fff0 (PSP not executed)\n");
    }
    if(kernel) {
        FILE *f=fopen(kernel,"rb");
        if(!f){perror(kernel);goto cleanup;}
        if(fseek(f,0,SEEK_END)){fclose(f);goto cleanup;}
        long length=ftell(f);
        if(length<1 || length>128*1024*1024){fprintf(stderr,"Kernel size must be 1..128 MiB\n");fclose(f);goto cleanup;}
        rewind(f);uint8_t *image=malloc((size_t)length);
        if(!image){fclose(f);goto cleanup;}
        size_t got=fread(image,1,(size_t)length,f);fclose(f);char error[256];
        if(got!=(size_t)length){free(image);fprintf(stderr,"Incomplete kernel read\n");goto cleanup;}
        int rc=boot_prepare_reserved(&m.memory,image,got,command,reserve_top,error,sizeof error);free(image);
        if(rc){fprintf(stderr,"%s\n",error);goto cleanup;}
        char rom_frid[64]={0};
        if(eve_profile&&(!m.flash||!firmware_rom_frid(m.flash,SPI_NOR_SIZE,rom_frid)||strncmp(rom_frid,"Google_Eve.",11))) {
            fprintf(stderr,"Eve userspace profile rejected attached ROM: valid Eve RO_FRID required\n");goto cleanup;
        }
        if(nautilus_profile&&(!m.flash||!firmware_rom_frid(m.flash,SPI_NOR_SIZE,rom_frid)||
           strncmp(rom_frid,"Google_Nautilus.",16))) {
            fprintf(stderr,"Nautilus userspace profile rejected attached ROM: valid Nautilus RO_FRID required\n");goto cleanup;
        }
        int firmware_rc=eve_profile?firmware_prepare_eve_userspace(&m.memory,m.tpm_polling,rom_frid):
            nautilus_profile?firmware_prepare_nautilus_userspace(&m.memory,m.tpm_polling,rom_frid):
            m.cml_gpu_probe?firmware_prepare_cml_profile(&m.memory,m.tpm_polling):
            firmware_prepare_profile(&m.memory,m.tpm_polling);
        if(firmware_rc) {
            fprintf(stderr,"Firmware tables exceed guest RAM\n");goto cleanup;
        }
        if(stoney_vbios_path) {
            if(!attach_stoney_vfct(&m.memory,stoney_vbios_path)) {
                fprintf(stderr,"Stoney VFCT candidate ROM rejected: %s\n",stoney_vbios_path);goto cleanup;
            }
            fprintf(stderr,"Source-shaped VFCT published for PCI 00:01.0 1002:98e4 from supplied ROM; table bytes are generated, not a recovered physical VFCT\n");
        }
        if(ec_path&&firmware_add_ec_probe(&m.memory)){fprintf(stderr,"EC probe ACPI attachment failed\n");goto cleanup;}
        if(eve_profile)fprintf(stderr,"CrOS-Box virtual Eve userspace profile: attached ROM RO_FRID=%s; FWID remains development loader; no physical Eve or Google firmware execution claim\n",rom_frid);
        if(nautilus_profile)fprintf(stderr,"CrOS-Box Nautilus identity profile: attached ROM RO_FRID=%s, standard ROOT-A SKU=0; FWID remains development loader; no Nautilus firmware or board-device emulation claim\n",rom_frid);
    }
#define TRY(call) do {if(report((call),#call))goto cleanup;} while(0)
    TRY(WHvCreatePartition(&m.partition));
    UINT32 cpus=1;
    TRY(WHvSetPartitionProperty(m.partition,WHvPartitionPropertyCodeProcessorCount,&cpus,sizeof cpus));
    if(amd_conservative) {
        WHV_X64_CPUID_RESULT2 policy[2];amd_conservative_cpuid(policy);
        TRY(WHvSetPartitionProperty(m.partition,WHvPartitionPropertyCodeCpuidResultList2,policy,sizeof policy));
    }
    if(bootblock || trap_unhandled_msrs) {
        WHV_EXTENDED_VM_EXITS exits={0};exits.X64MsrExit=1;exits.ExceptionExit=bootblock!=NULL;
        WHV_X64_MSR_EXIT_BITMAP bitmap={0};bitmap.UnhandledMsrs=1;
        UINT64 exceptions=1ULL<<13; /* Expose #GP before an absent IDT turns it into a triple fault. */
        TRY(WHvSetPartitionProperty(m.partition,WHvPartitionPropertyCodeExtendedVmExits,&exits,sizeof exits));
        TRY(WHvSetPartitionProperty(m.partition,WHvPartitionPropertyCodeX64MsrExitBitmap,&bitmap,sizeof bitmap));
        if(bootblock)TRY(WHvSetPartitionProperty(m.partition,WHvPartitionPropertyCodeExceptionExitBitmap,&exceptions,sizeof exceptions));
    }
    if(!smoke) {
        WHV_X64_LOCAL_APIC_EMULATION_MODE apic=WHvX64LocalApicEmulationModeXApic;
        TRY(WHvSetPartitionProperty(m.partition,WHvPartitionPropertyCodeLocalApicEmulationMode,&apic,sizeof apic));
    }
    TRY(WHvSetupPartition(m.partition));
    TRY(WHvMapGpaRange(m.partition,ram,0,m.memory.size,WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagWrite|WHvMapGpaRangeFlagExecute));
    if(m.flash)TRY(WHvMapGpaRange(m.partition,m.flash,0xff000000,SPI_NOR_SIZE,WHvMapGpaRangeFlagRead));
    TRY(WHvCreateVirtualProcessor(m.partition,0,0));created=true;
    if(amd_conservative) {
        WHV_CPUID_OUTPUT identity;
        TRY(WHvGetVirtualProcessorCpuidOutput(m.partition,0,0,0,&identity));
        if(identity.Ebx!=0x68747541 || identity.Edx!=0x69746e65 || identity.Ecx!=0x444d4163) {
            fprintf(stderr,"AMD conservative CPU requires AuthenticAMD; refusing guest execution\n");goto cleanup;
        }
        fprintf(stderr,"AMD conservative CPU: OSVW and invariant TSC not advertised; MSR diagnostics %s\n",
                trap_unhandled_msrs?"enabled":"disabled (WHP architectural faults retained)");
    }
    WHV_REGISTER_NAME names[]={WHvX64RegisterCs,WHvX64RegisterRip,WHvX64RegisterRflags};
    WHV_REGISTER_VALUE regs[3]={0};
    regs[0].Segment.Limit=0xffff;regs[0].Segment.Attributes=0x9b;
    regs[1].Reg64=0x1000;regs[2].Reg64=2;
    TRY(WHvSetVirtualProcessorRegisters(m.partition,0,names,3,regs));
    if(bootblock) {
        WHV_REGISTER_NAME bn[]={WHvX64RegisterCs,WHvX64RegisterDs,WHvX64RegisterEs,WHvX64RegisterFs,
            WHvX64RegisterGs,WHvX64RegisterSs,WHvX64RegisterCr0,WHvX64RegisterCr3,WHvX64RegisterCr4,
            WHvX64RegisterEfer,WHvX64RegisterRip,WHvX64RegisterRflags};
        WHV_REGISTER_VALUE bv[12]={0};
        for(unsigned i=0;i<6;i++) {bv[i].Segment.Limit=0xffff;bv[i].Segment.Attributes=i?0x93:0x9b;}
        bv[0].Segment.Base=0x02030000;bv[0].Segment.Selector=0xf000;
        bv[6].Reg64=0x60000010;bv[10].Reg64=0xfff0;bv[11].Reg64=2;
        TRY(WHvSetVirtualProcessorRegisters(m.partition,0,bn,12,bv));
    }
    if(kernel) {
        WHV_REGISTER_NAME kn[]={WHvX64RegisterCs,WHvX64RegisterDs,WHvX64RegisterEs,WHvX64RegisterFs,
            WHvX64RegisterGs,WHvX64RegisterSs,WHvX64RegisterCr0,WHvX64RegisterCr3,WHvX64RegisterCr4,
            WHvX64RegisterEfer,WHvX64RegisterRip,WHvX64RegisterRsi,WHvX64RegisterRsp,
            WHvX64RegisterGdtr,WHvX64RegisterRbp,WHvX64RegisterRdi,WHvX64RegisterRbx,
            WHvX64RegisterRflags};
        WHV_REGISTER_VALUE kv[18]={0};
        for(unsigned i=0;i<6;i++) {
            kv[i].Segment.Limit=0xffffffff;kv[i].Segment.Selector=i?0x18:0x10;
            kv[i].Segment.Attributes=i?0xc093:0xc09b;
        }
        kv[6].Reg64=0x11;kv[10].Reg64=0x100000;kv[11].Reg64=0x10000;kv[12].Reg64=0x90000;
        kv[13].Table.Base=0x30000;kv[13].Table.Limit=31;kv[17].Reg64=2;
        TRY(WHvSetVirtualProcessorRegisters(m.partition,0,kn,18,kv));
    }
    if(smoke) {
    uint8_t *bytes=ram;size_t p=0x1000;
    bytes[p++]=0xba;bytes[p++]=0xf8;bytes[p++]=3;
    for(const char *c="CROS BOX WINDOWS CPU OK\n";*c;c++) {
        bytes[p++]=0xb0;bytes[p++]=(uint8_t)*c;bytes[p++]=0xee;
    }
    bytes[p]=0xf4;
    }
    WHV_EMULATOR_CALLBACKS callbacks={.Size=sizeof callbacks,.WHvEmulatorIoPortCallback=io_access,
        .WHvEmulatorMemoryCallback=memory_access,.WHvEmulatorGetVirtualProcessorRegisters=get_registers,
        .WHvEmulatorSetVirtualProcessorRegisters=set_registers,.WHvEmulatorTranslateGvaPage=translate};
    TRY(WHvEmulatorCreateEmulator(&callbacks,&m.emulator));
    m.finished=CreateEventW(NULL,TRUE,FALSE,NULL);
    if(!m.finished)goto cleanup;
    if(!m.deadline_ms)m.deadline_ms=GetTickCount64()+m.seconds*1000ULL;
    timer=CreateThread(NULL,0,deadline,&m,0,NULL);if(!timer)goto cleanup;
    while(!m.reset_requested && !InterlockedCompareExchange(&m.stopping,0,0)) {
        /* A fast-reset guest can replace the timer before its first tick. */
        if(GetTickCount64()>=m.deadline_ms) {InterlockedExchange(&m.stopping,1);break;}
        m.iterations++;
        if(m.display&&!win_display_pump(m.display)) {
            fprintf(stderr,"Windows display closed or failed; stopping VM\n");goto cleanup;
        }
        input(&m);
        legacy_tick(&m.legacy,now_ns());
        if(!link_ahci_service(&m))goto cleanup;
        if(m.ec_flash&&!ec_lpc_step(&m.ec)){fprintf(stderr,"EC LPC pending command unsupported; no completion published\n");goto cleanup;}
        if(m.e1000_probe && !e1000_bus_service(&m.e1000)) {
            fprintf(stderr,"e1000 MDIC service failed; no completion published\n");goto cleanup;
        }
        if(m.virtio_net_npcap) {
            enum virtio_npcap_poll_result rx=virtio_npcap_backend_poll_rx(
                &m.virtio_npcap,m.virtio_net);
            switch(rx) {
                case VIRTIO_NPCAP_POLL_EMPTY:
                case VIRTIO_NPCAP_POLL_QUEUED:
                case VIRTIO_NPCAP_POLL_DELIVERED:
                case VIRTIO_NPCAP_POLL_DROPPED_DESTINATION:
                case VIRTIO_NPCAP_POLL_RETAINED_NO_BUFFER:
                    break;
                case VIRTIO_NPCAP_POLL_UNSUPPORTED_FCS:
                    fprintf(stderr,"VirtIO Npcap RX stopped: frame FCS is unknown/present and --virtio-net-fcs-absent was not an applicable assertion; no guest completion published\n");goto cleanup;
                case VIRTIO_NPCAP_POLL_PROVIDER_ERROR:
                    fprintf(stderr,"VirtIO Npcap provider receive failed (%u): %s; no guest completion published\n",
                        (unsigned)m.virtio_npcap.last_provider_result,
                        e1000_npcap_provider_error(&m.e1000_npcap_provider));goto cleanup;
                case VIRTIO_NPCAP_POLL_DEVICE_ERROR:
                    fprintf(stderr,"VirtIO Npcap RX device/DMA operation failed; no successful receive completion assumed\n");goto cleanup;
                case VIRTIO_NPCAP_POLL_INVALID:
                default:
                    fprintf(stderr,"VirtIO Npcap RX poll rejected invalid attachment state\n");goto cleanup;
            }
        }
        if(m.e1000_loopback || m.e1000_npcap) {
            /* The opt-in profile is a real descriptor path: TX DMA must
             * accept the complete guest frame before it enters the bounded
             * loopback queue, and RX DMA is attempted only after the guest has
             * published a valid receive ring.  The normal profile never runs
             * this path and therefore remains link-down/backend-absent. */
            e1000_tx_sink host_sink=m.e1000_npcap?e1000_host_link_tx_sink:
                m.e1000_loopback_peer?e1000_loopback_peer_sink:e1000_loopback_sink;
            void *host_context=m.e1000_npcap?(void *)&m.e1000_host_link:
                m.e1000_loopback_peer?(void *)&m.e1000_peer:(void *)&m.e1000_loopback_queue;
            if(m.e1000_tx_kick && e1000_bus_tx_ready(&m.e1000) &&
               !e1000_bus_transmit(&m.e1000,&m.memory,host_sink,host_context)) {
                fprintf(stderr,m.e1000_npcap?
                    "e1000 Npcap TX failed; no descriptor completion published\n":
                    "e1000 loopback TX descriptor processing failed; no completion published\n");goto cleanup;
            }
            if(m.e1000_tx_kick && e1000_bus_tx_ready(&m.e1000))m.e1000_tx_kick=false;
            if(m.e1000_npcap && e1000_bus_rx_ready(&m.e1000)) {
                enum e1000_host_link_rx_result rx=e1000_host_link_poll_rx(&m.e1000_host_link);
                if(rx==E1000_HOST_LINK_RX_UNSUPPORTED_MAC_CONTRACT) {
                    fprintf(stderr,"Npcap received %zu bytes with FCS provenance %u; stopping before e1000 MAC filtering, FCS/checksum processing, RX DMA, DD, or IRQ (unsupported contract)\n",
                        m.e1000_host_link.rx_frame.length,(unsigned)m.e1000_host_link.rx_frame.fcs_state);goto cleanup;
                }
                if(rx==E1000_HOST_LINK_RX_PROVIDER_ERROR) {
                    fprintf(stderr,"Npcap receive failed (provider result %u); no RX completion published\n",
                        (unsigned)m.e1000_host_link.rx_provider_result);goto cleanup;
                }
            }
            if(m.e1000_loopback && m.e1000_loopback_queue.count && e1000_bus_rx_ready(&m.e1000) &&
               !e1000_loopback_receive(&m.e1000_loopback_queue,&m.memory,
                                       &m.e1000_rx_ring,true,
                                       e1000_bus_master(&m.e1000),
                                       &(struct e1000_rx_notification){0,0,0},
                                       &m.e1000_interrupt)) {
                fprintf(stderr,"e1000 loopback RX descriptor processing failed; packet retained\n");goto cleanup;
            }
        }
        if(m.ps2_enabled){bool bat=m.keyboard.bat_pending;
            if(!mouse_service(&m)){fprintf(stderr,"PS/2 mouse service failed\n");goto cleanup;}
            if(!ps2_keyboard_tick(&m.keyboard,now_ns())){fprintf(stderr,"PS/2 timer/queue transition unsupported\n");goto cleanup;}
            if(bat&&!m.keyboard.bat_pending)fprintf(stderr,"PS/2 timed BAT completed\n");
        }
        if(legacy_pending(&m.legacy)>=0) {
            WHV_REGISTER_NAME state_names[]={WHvX64RegisterRflags,WHvRegisterInterruptState,
                WHvRegisterPendingEvent,WHvRegisterPendingInterruption};
            WHV_REGISTER_VALUE state[4];
            TRY(WHvGetVirtualProcessorRegisters(m.partition,0,state_names,4,state));
            /* An intercept can interrupt delivery itself. Let WHP redeliver
             * that interruption before acknowledging another PIC request. */
            if((state[0].Reg64&0x200) && !state[1].InterruptState.InterruptShadow &&
               !state[2].ExtIntEvent.EventPending && !state[3].PendingInterruption.InterruptionPending) {
                WHV_REGISTER_VALUE irq={0};irq.ExtIntEvent.EventPending=1;
                irq.ExtIntEvent.EventType=WHvX64PendingEventExtInt;
                irq.ExtIntEvent.Vector=(UINT8)legacy_ack(&m.legacy);
                m.interrupts++;
                WHV_REGISTER_NAME pending_name=WHvRegisterPendingEvent;
                TRY(WHvSetVirtualProcessorRegisters(m.partition,0,&pending_name,1,&irq));
                WHV_REGISTER_NAME activity_name=WHvRegisterInternalActivityState;
                WHV_REGISTER_VALUE activity;
                TRY(WHvGetVirtualProcessorRegisters(m.partition,0,&activity_name,1,&activity));
                activity.InternalActivity.HaltSuspend=0;
                TRY(WHvSetVirtualProcessorRegisters(m.partition,0,&activity_name,1,&activity));
            } else {
                WHV_REGISTER_NAME notification_name=WHvX64RegisterDeliverabilityNotifications;
                WHV_REGISTER_VALUE notification={0};notification.DeliverabilityNotifications.InterruptNotification=1;
                TRY(WHvSetVirtualProcessorRegisters(m.partition,0,&notification_name,1,&notification));
            }
        }
        WHV_RUN_VP_EXIT_CONTEXT exit_context;
        TRY(WHvRunVirtualProcessor(m.partition,0,&exit_context,sizeof exit_context));
        if(exit_context.ExitReason==WHvRunVpExitReasonX64MsrAccess) {
            const WHV_X64_MSR_ACCESS_CONTEXT *msr=&exit_context.MsrAccess;
            if(trap_unhandled_msrs) {
                /* Observation only: do not change registers, advance RIP, or
                 * resume the guest. Normal kernel execution is unaffected
                 * unless this opt-in diagnostic was requested. */
                fprintf(stderr,"Diagnostic unhandled MSR %s 0x%08x at RIP 0x%llx RAX=0x%llx RDX=0x%llx\n",
                        msr->AccessInfo.IsWrite?"write":"read",msr->MsrNumber,
                        (unsigned long long)exit_context.VpContext.Rip,
                        (unsigned long long)msr->Rax,(unsigned long long)msr->Rdx);
                /* Query this stopped VP, including any explicitly selected
                 * CPU policy. Observation changes no state or MSR result. */
                const UINT32 leaves[]={0,1,0x80000000,0x80000001,0x80000007};
                for(unsigned i=0;i<sizeof leaves/sizeof leaves[0];i++) {
                    WHV_CPUID_OUTPUT value={0};
                    HRESULT identity=WHvGetVirtualProcessorCpuidOutput(m.partition,0,leaves[i],0,&value);
                    if(FAILED(identity)) {
                        fprintf(stderr,"Diagnostic CPUID query failed leaf=%08x HRESULT=%08lx\n",
                                leaves[i],(unsigned long)identity);
                        break;
                    }
                    fprintf(stderr,"Diagnostic CPUID leaf=%08x eax=%08x ebx=%08x ecx=%08x edx=%08x\n",
                            leaves[i],value.Eax,value.Ebx,value.Ecx,value.Edx);
                }
                goto cleanup;
            }
            /* Read side of the PSP-initialized low DRAM boundary. A remapping
             * WRMSR needs actual memory-routing support and remains unsupported.
             * Unknown AMD MSRs never get a synthetic successful zero response. */
            if(!bootblock || msr->AccessInfo.IsWrite || msr->MsrNumber!=0xc001001a ||
               !m.memory.size || m.memory.size%0x800000 || m.memory.size>0x100000000ULL) {
                fprintf(stderr,"Unsupported firmware MSR %s 0x%08x at RIP 0x%llx\n",
                        msr->AccessInfo.IsWrite?"write":"read",msr->MsrNumber,
                        (unsigned long long)exit_context.VpContext.Rip);goto cleanup;
            }
            unsigned length=exit_context.VpContext.InstructionLength;
            if(!length || length>15){fprintf(stderr,"Invalid MSR instruction length\n");goto cleanup;}
            uint64_t value=m.memory.size;
            WHV_REGISTER_NAME mn[]={WHvX64RegisterRax,WHvX64RegisterRdx,WHvX64RegisterRip};
            WHV_REGISTER_VALUE mv[3]={0};
            mv[0].Reg64=(uint32_t)value;mv[1].Reg64=value>>32;
            mv[2].Reg64=exit_context.VpContext.Rip+length;
            TRY(WHvSetVirtualProcessorRegisters(m.partition,0,mn,3,mv));
            fprintf(stderr,"Firmware MSR read 0x%08x = 0x%llx\n",msr->MsrNumber,(unsigned long long)value);
        } else if(exit_context.ExitReason==WHvRunVpExitReasonException) {
            fprintf(stderr,"Firmware exception vector=%u error=0x%x at RIP 0x%llx\n",
                    exit_context.VpException.ExceptionType,exit_context.VpException.ErrorCode,
                    (unsigned long long)exit_context.VpContext.Rip);
            WHV_REGISTER_NAME en[]={WHvX64RegisterRax,WHvX64RegisterRcx,WHvX64RegisterRdx};
            WHV_REGISTER_VALUE ev[3];
            TRY(WHvGetVirtualProcessorRegisters(m.partition,0,en,3,ev));
            fprintf(stderr,"Firmware exception registers: RAX=0x%llx RCX=0x%llx RDX=0x%llx\n",
                    (unsigned long long)ev[0].Reg64,(unsigned long long)ev[1].Reg64,(unsigned long long)ev[2].Reg64);
            goto cleanup;
        } else if(exit_context.ExitReason==WHvRunVpExitReasonX64IoPortAccess) {
            WHV_EMULATOR_STATUS status;
            TRY(WHvEmulatorTryIoEmulation(m.emulator,&m,&exit_context.VpContext,&exit_context.IoPortAccess,&status));
            if(!status.EmulationSuccessful){fprintf(stderr,"I/O emulation failed: 0x%x\n",status.AsUINT32);goto cleanup;}
        } else if(exit_context.ExitReason==WHvRunVpExitReasonMemoryAccess) {
            WHV_EMULATOR_STATUS status;
            TRY(WHvEmulatorTryMmioEmulation(m.emulator,&m,&exit_context.VpContext,&exit_context.MemoryAccess,&status));
            if(!status.EmulationSuccessful){fprintf(stderr,"MMIO emulation failed at GPA 0x%llx: 0x%x\n",(unsigned long long)exit_context.MemoryAccess.Gpa,status.AsUINT32);goto cleanup;}
        } else if(exit_context.ExitReason==WHvRunVpExitReasonX64Halt) {
            if(smoke){puts("Guest halted");result=0;break;}
            Sleep(1);
        } else if(exit_context.ExitReason==WHvRunVpExitReasonX64InterruptWindow) {
            /* Retry pending PIC delivery now that the guest can accept it. */
        } else if(exit_context.ExitReason==WHvRunVpExitReasonCanceled)m.cancellations++;
        else {
            fprintf(stderr,"Unhandled guest exit 0x%x at RIP 0x%llx\n",exit_context.ExitReason,(unsigned long long)exit_context.VpContext.Rip);goto cleanup;
        }
    }
    if(m.reset_requested && !InterlockedCompareExchange(&m.stopping,0,0)) {
        if(m.gpu_probe){fprintf(stderr,"GPU probe hardware reset unsupported\n");goto cleanup;}
        if(m.cml_gpu_probe){fprintf(stderr,"CML GPU probe platform reset unsupported\n");goto cleanup;}
        if(m.ec_flash){fprintf(stderr,"EC LPC warm platform reset unsupported\n");goto cleanup;}
        if(!kernel && !bootblock){fprintf(stderr,"Reset requires a configured boot path\n");goto cleanup;}
        /* Stop cancellation before deleting the partition it accesses. Keep the
         * original wall-clock deadline across resets, including setup time. */
        SetEvent(m.finished);WaitForSingleObject(timer,INFINITE);CloseHandle(timer);timer=NULL;
        CloseHandle(m.finished);m.finished=NULL;
        WHvEmulatorDestroyEmulator(m.emulator);m.emulator=NULL;
        TRY(WHvDeleteVirtualProcessor(m.partition,0));created=false;
        TRY(WHvDeletePartition(m.partition));m.partition=NULL;
        if(m.target_fd>=0 && _commit(m.target_fd)){perror("Reset disk flush");goto cleanup;}
        if(m.virtio_probe && !virtio_gpu_pci_system_reset(m.virtio_gpu)){
            fprintf(stderr,"VirtIO GPU system reset failed\n");goto cleanup;
        }
        if(m.virtio_net_probe&&!virtio_net_pci_system_reset(m.virtio_net)){
            fprintf(stderr,"VirtIO-net guest-bind probe system reset failed\n");goto cleanup;
        }
        fprintf(stderr,"Diagnostic platform reset %u: recreating hardware and %s\n",++m.resets,
                bootblock?"Picasso x86 bootblock entry (PSP not executed)":"direct kernel boot (no firmware execution)");
        memset(ram,0,m.memory.size);
        m.pm_timer_origin_ns=now_ns();
        legacy_init(&m.legacy);uart_init(&m.uart,serial_irq,output,&m);
    if(m.ps2_enabled)ps2_keyboard_init(&m.keyboard,keyboard_irq,&m);
    if(m.mouse_enabled){m.pointer_x=m.pointer_y=0;m.pointer_buttons=0;ps2_mouse_init(&m.mouse);if(!ps2_keyboard_attach_aux(&m.keyboard,mouse_irq,&m))goto cleanup;}
        dw_i2c_init(&m.i2c,board_i2c,i2c_irq,&m);
        amd_gpio_init(&m.gpio,gpio_irq,&m);
        if(tpm_active && !tpm_engine_reset()){fprintf(stderr,"TPM reset failed\n");goto cleanup;}
        if(tpm_active && tpm_os_handoff && !tpm_boot_os_handoff(tpm_engine_execute,NULL))goto cleanup;
        cr50_init(&m.cr50,tpm_active?tpm_engine_execute:NULL,NULL);cr50_i2c_init(&m.cr50_bus,&m.cr50,cr50_ready,&m);
        m.cr50_bus_fault=false;
        m.pci_address=0;m.rtc_index=0;m.pm_enable=m.pm_control=0;m.fch_pm_index=0;
        if(m.kbl_gpu_probe)kbl_host_bridge_init(&m.kbl_host);
        if(m.disk_fd>=0) {
            nvme_init(&m.nvme,&m.memory,m.disk_fd,m.nvme.disk_size,storage_irq,&m);
            m.nvme.config[0x3c]=6;
        }
        if(m.target_fd>=0) {
            nvme_init(&m.target,&m.memory,m.target_fd,m.target.disk_size,target_irq,&m);
            m.target.writable=true;nvme_config_write(&m.target,0x10,4,0xe0010000);m.target.config[0x3c]=13;
        }
        if(m.link_ahci && !link_ahci_init(&m)) {
            fprintf(stderr,"Link AHCI lifecycle reset failed; preserving stopped state\n");goto cleanup;
        }
        if(m.flash) {
            amd_spi_init(&m.spi,flash_transfer,&m);
            memset(m.lpc_config,0,sizeof m.lpc_config);memset(m.smbus_config,0,sizeof m.smbus_config);
            const uint8_t lpc[]={0x22,0x10,0x0e,0x79,3,0,0,0,0x51,0,1,6,0,0,0,0};
            const uint8_t smbus[]={0x22,0x10,0x0b,0x79,3,0,0,0,0x59,0,5,0x0c,0,0,0x80,0};
            memcpy(m.lpc_config,lpc,sizeof lpc);memcpy(m.smbus_config,smbus,sizeof smbus);
            uint32_t base=0xfec10002;memcpy(m.lpc_config+0xa0,&base,4);m.lpc_config[0xbb]=1;
        }
        m.reset_requested=false;
        goto boot_again;
    }
    if(m.stopping){fprintf(stderr,"Guest execution stopped at time limit\n");result=smoke?1:0;}
cleanup:
    /* Stop guest-facing devices before releasing their packet backends. The
     * capture handle must close while the dynamically loaded provider is live. */
    if(m.virtio_net_npcap&&m.virtio_net&&
       m.virtio_npcap.device==m.virtio_net&&
       !virtio_npcap_backend_unbind_pci(&m.virtio_npcap,m.virtio_net)) {
        fprintf(stderr,"VirtIO Npcap backend failed to unbind the exact PCI instance before teardown\n");
        result=1;
    }
    virtio_net_pci_destroy(m.virtio_net);m.virtio_net=NULL;
    e1000_host_packet_close(&m.virtio_host_packet);
    e1000_host_packet_close(&m.e1000_host_packet);
    if(m.e1000_npcap_provider.ready) {
        enum e1000_host_packet_result unloaded=e1000_npcap_provider_unload(&m.e1000_npcap_provider);
        if(unloaded!=E1000_HOST_PACKET_OK)
            fprintf(stderr,"Npcap provider unload failed (%u)\n",(unsigned)unloaded);
    }
    if(m.debug_stack && created) {
        WHV_REGISTER_NAME regs[]={WHvX64RegisterRsp,WHvX64RegisterCr2,WHvX64RegisterCr3};
        WHV_REGISTER_VALUE values[3];
        if(SUCCEEDED(WHvGetVirtualProcessorRegisters(m.partition,0,regs,3,values))) {
            fprintf(stderr,"DEBUG RSP=%llx CR2=%llx CR3=%llx\n",
                (unsigned long long)values[0].Reg64,(unsigned long long)values[1].Reg64,
                (unsigned long long)values[2].Reg64);
            for(unsigned i=0;i<32;i++) {
                if(values[0].Reg64>UINT64_MAX-(uint64_t)i*8)break;
                uint64_t va=values[0].Reg64+(uint64_t)i*8,pa=0,value;
                WHV_TRANSLATE_GVA_RESULT translated;
                if((va&0xfff)>0xff8 || FAILED(WHvTranslateGva(m.partition,0,va,
                    WHvTranslateGvaFlagValidateRead,&translated,&pa)) ||
                    translated.ResultCode!=WHvTranslateGvaResultSuccess)break;
                void *bytes=guest_ptr(&m.memory,pa,8);if(!bytes)break;
                memcpy(&value,bytes,8);
                fprintf(stderr,"DEBUG STACK +%03x %016llx\n",i*8,(unsigned long long)value);
            }
        }
    }
    if(kernel || bootblock)fprintf(stderr,"VM exits: %llu iterations, %llu interrupts, %llu cancellations\n",(unsigned long long)m.iterations,(unsigned long long)m.interrupts,(unsigned long long)m.cancellations);
    if((kernel || bootblock) && created) {
        WHV_REGISTER_NAME debug_names[]={WHvX64RegisterRip,WHvX64RegisterRflags,WHvRegisterPendingEvent,WHvRegisterInternalActivityState,WHvRegisterPendingInterruption,WHvRegisterInterruptState};
        WHV_REGISTER_VALUE debug[6];
        if(SUCCEEDED(WHvGetVirtualProcessorRegisters(m.partition,0,debug_names,6,debug)))
            fprintf(stderr,"CPU RIP=%llx flags=%llx event=%llx activity=%llx pending=%llx interrupt-state=%llx\n",
                (unsigned long long)debug[0].Reg64,(unsigned long long)debug[1].Reg64,(unsigned long long)debug[2].Reg64,
                (unsigned long long)debug[3].Reg64,(unsigned long long)debug[4].Reg64,(unsigned long long)debug[5].Reg64);
    }
    if(kernel)fprintf(stderr,"PIC master: mask=%02x irr=%02x isr=%02x; slave: mask=%02x irr=%02x isr=%02x\n",
        m.legacy.pic[0].mask,m.legacy.pic[0].irr,m.legacy.pic[0].isr,m.legacy.pic[1].mask,m.legacy.pic[1].irr,m.legacy.pic[1].isr);
    if(m.finished)SetEvent(m.finished);
    if(timer){WaitForSingleObject(timer,INFINITE);CloseHandle(timer);}
    if(m.finished)CloseHandle(m.finished);
    if(m.emulator)WHvEmulatorDestroyEmulator(m.emulator);
    if(created)WHvDeleteVirtualProcessor(m.partition,0);
    if(m.partition)WHvDeletePartition(m.partition);
    if(m.nvram)CloseHandle(m.nvram);
    if(m.flash) {
        fprintf(stderr,"SPI100: %llu commands, %llu rejected; AP flash %s\n",
            (unsigned long long)m.spi.commands,(unsigned long long)m.spi.errors,m.flash_file?"persistent":"read-only");
        VirtualFree(m.flash,0,MEM_RELEASE);
    }
    free(m.ec_flash);
    free(m.ec_version);
    if(m.flash_file)CloseHandle(m.flash_file);
    if(tpm_active)tpm_engine_close();
    if(m.disk_fd>=0){fprintf(stderr,"NVMe: %llu commands, %llu reads\n",(unsigned long long)m.nvme.commands,(unsigned long long)m.nvme.reads);_close(m.disk_fd);}
    if(m.target_fd>=0){fprintf(stderr,"Target NVMe: %llu reads, %llu writes\n",(unsigned long long)m.target.reads,(unsigned long long)m.target.writes);_close(m.target_fd);}
    if(m.link_ahci_fd>=0)_close(m.link_ahci_fd);
    win_display_destroy(m.display);
    virtio_gpu_2d_destroy(m.virtio_core);
    VirtualFree(ram,0,MEM_RELEASE);
    if(m.gpu_memory)VirtualFree(m.gpu_memory,0,MEM_RELEASE);
    virtio_gpu_pci_destroy(m.virtio_gpu);
    kbl_gpu_pci_destroy(&m.kbl_gpu);
    gen9_gtt_window_destroy(m.kbl_window);
    cml_gpu_pci_destroy(&m.cml_gpu);
    gen9_gtt_window_destroy(m.cml_window);
    return result;
}
