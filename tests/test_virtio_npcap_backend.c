#include "../devices/net/virtio_npcap_backend.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#define RAM 65536u
#define BAR UINT64_C(0xd2200000)
enum { RXD=0x1000,RXA=0x1100,RXU=0x1200,TXD=0x2000,TXA=0x2100,TXU=0x2200,BUF=0x3000 };
static const uint8_t guest_mac[6]={2,0x43,0x52,0x4f,0x53,1};
static const char adapter_name[]="\\Device\\NPF_{1234abcd-5678-9abc-def0-123456789abc}";
static bool mock_link_up=true;

struct fixture {
    uint8_t ram[RAM];
    struct guest_memory mem;
    struct virtio_npcap_backend backend;
    struct virtio_net_backend net_backend;
    struct virtio_net_pci *device;
    struct e1000_host_packet packet;
    struct e1000_host_packet_ops packet_ops;
    struct windows_nic_link_api link_api;
    bool link_up,fail_send,irq;
    unsigned send_count,receive_count;
    uint8_t sent[ETHERNET_RX_MAX_FRAME];
    size_t sent_length;
    uint8_t received[ETHERNET_RX_MAX_FRAME];
    size_t received_length;
    enum e1000_host_fcs_state next_fcs;
    bool packet_waiting,deny_dma;
    char installed_filter[VIRTIO_NPCAP_BPF_FILTER_MAX];
    unsigned filter_calls;
    bool fail_filter_install;
    unsigned fail_filter_install_call;
};

static void put(uint8_t*p,uint64_t v,unsigned n){for(unsigned i=0;i<n;i++)p[i]=(uint8_t)(v>>(8*i));}
static uint64_t get(const uint8_t*p,unsigned n){uint64_t v=0;for(unsigned i=0;i<n;i++)v|=(uint64_t)p[i]<<(8*i);return v;}
static bool dma(void*c,uint64_t a,size_t n,bool w){(void)w;struct fixture*f=c;return !f->deny_dma&&a<=RAM&&n<=RAM-a;}
static bool place(void*c,uint64_t a,size_t n){(void)c;return a>=BAR&&n==4096;}
static void irq(void*c,bool level){((struct fixture*)c)->irq=level;}

static enum e1000_host_packet_result packet_open(void*c,const char*a,void**out){(void)c;(void)a;*out=(void*)1;return E1000_HOST_PACKET_OK;}
static enum e1000_host_packet_result packet_send(void*c,void*h,const uint8_t*p,size_t n){struct fixture*f=c;assert(h==(void*)1);f->send_count++;if(f->fail_send)return E1000_HOST_PACKET_IO_ERROR;memcpy(f->sent,p,n);f->sent_length=n;return E1000_HOST_PACKET_OK;}
static enum e1000_host_packet_result packet_receive(void*c,void*h,uint8_t*p,size_t cap,struct e1000_host_frame*out){struct fixture*f=c;assert(h==(void*)1);if(!f->packet_waiting)return E1000_HOST_PACKET_WOULD_BLOCK;f->receive_count++;if(f->received_length>cap)return E1000_HOST_PACKET_BUFFER_TOO_SMALL;memcpy(p,f->received,f->received_length);*out=(struct e1000_host_frame){f->received_length,f->next_fcs};f->packet_waiting=false;return E1000_HOST_PACKET_OK;}
static void packet_close(void*c,void*h){(void)c;(void)h;}

static const GUID wanted_guid={0x1234abcd,0x5678,0x9abc,{0xde,0xf0,0x12,0x34,0x56,0x78,0x9a,0xbc}};
static NETIO_STATUS WINAPI resolve(const GUID*g,NET_LUID*l){assert(IsEqualGUID(g,&wanted_guid));l->Value=1;return NO_ERROR;}
static NETIO_STATUS WINAPI read_row(MIB_IF_ROW2*r){assert(r->InterfaceLuid.Value==1);r->InterfaceGuid=wanted_guid;r->OperStatus=mock_link_up?IfOperStatusUp:IfOperStatusDown;r->MediaConnectState=mock_link_up?MediaConnectStateConnected:MediaConnectStateDisconnected;return NO_ERROR;}
static bool install_filter(void*c,const char*expression){struct fixture*f=c;f->filter_calls++;if(f->fail_filter_install||f->filter_calls==f->fail_filter_install_call)return false;size_t n=strlen(expression);if(n>=sizeof f->installed_filter)return false;memcpy(f->installed_filter,expression,n+1);return true;}

static void descriptor(struct fixture*f,uint32_t table,unsigned i,uint64_t a,uint32_t n,uint16_t flags,uint16_t next){uint8_t*p=f->ram+table+16*i;put(p,a,8);put(p+8,n,4);put(p+12,flags,2);put(p+14,next,2);}
static void mmw(struct fixture*f,unsigned off,unsigned n,uint64_t v){assert(virtio_net_pci_mmio(f->device,BAR+off,n,true,&v));}
static void queue(struct fixture*f,unsigned i,uint64_t base){mmw(f,22,2,i);mmw(f,24,2,2);mmw(f,32,8,base);mmw(f,40,8,base+0x100);mmw(f,48,8,base+0x200);mmw(f,28,2,1);}
static void set_dst(uint8_t*frame,const uint8_t*dst){memcpy(frame,dst,6);memset(frame+6,0x42,6);frame[12]=8;frame[13]=0;}
static void init(struct fixture*f,bool fcs_asserted){memset(f,0,sizeof(*f));f->mem=(struct guest_memory){f->ram,sizeof f->ram};mock_link_up=true;f->link_up=true;f->next_fcs=E1000_HOST_FCS_UNKNOWN;f->packet_ops=(struct e1000_host_packet_ops){packet_open,packet_send,packet_receive,packet_close};
    f->packet=(struct e1000_host_packet){&f->packet_ops,f,(void*)1,true};f->link_api=(struct windows_nic_link_api){resolve,read_row};
    assert(virtio_npcap_backend_init(&f->backend,&f->packet,adapter_name,guest_mac,fcs_asserted,&f->link_api));
    assert(virtio_npcap_backend_device_ops(&f->backend,&f->net_backend));
    f->device=virtio_net_pci_create(f->mem,(uint32_t)BAR,5,dma,place,irq,guest_mac,&f->net_backend,f);assert(f->device);
    assert(!virtio_npcap_backend_bind_pci(&f->backend,f->device));
    /* Failed attach must leave teardown with no backend/device association. */
    assert(!virtio_npcap_backend_unbind_pci(&f->backend,f->device));
    assert(virtio_npcap_backend_install_capture_filter(&f->backend,install_filter,f));
    assert(f->filter_calls==1&&f->backend.capture_filter_installed);
    assert(virtio_npcap_backend_bind_pci(&f->backend,f->device));assert(virtio_net_pci_write(f->device,4,2,6));
    mmw(f,20,1,1);mmw(f,20,1,3);mmw(f,0,4,0);mmw(f,8,4,0);mmw(f,12,4,(1u<<5)|(1u<<16));mmw(f,0,4,1);mmw(f,8,4,1);mmw(f,12,4,1);mmw(f,20,1,11);mmw(f,20,1,15);queue(f,0,RXD);queue(f,1,TXD);uint64_t isr=0;assert(virtio_net_pci_mmio(f->device,BAR+0x200,1,false,&isr));
}
static void destroy(struct fixture*f){virtio_net_pci_destroy(f->device);f->device=NULL;}
static void enqueue_host_frame(struct fixture*f,const uint8_t*frame,size_t n,enum e1000_host_fcs_state fcs){memcpy(f->received,frame,n);f->received_length=n;f->next_fcs=fcs;f->packet_waiting=true;}

static void test_initialization_and_live_link_are_explicit(void){struct fixture f;memset(&f,0,sizeof f);struct e1000_host_packet packet={0};f.link_api=(struct windows_nic_link_api){resolve,read_row};
    assert(!virtio_npcap_backend_init(NULL,&packet,adapter_name,guest_mac,false,NULL));
    assert(!virtio_npcap_backend_init(&f.backend,&packet,adapter_name,guest_mac,false,NULL));
    packet.open=true;packet.ops=&f.packet_ops;packet.handle=(void*)1;
    assert(virtio_npcap_backend_init(&f.backend,&packet,"not-an-npf-adapter",guest_mac,false,NULL));
    assert(!virtio_npcap_backend_link_up(&f.backend));
    assert(virtio_npcap_backend_init(&f.backend,&packet,adapter_name,guest_mac,false,&f.link_api));
    assert(!f.backend.capture_filter_installed);
    assert(virtio_npcap_backend_link_up(&f.backend));
}

static void test_bpf_filter_exact_destinations_and_transactional_install(void){
    struct fixture f;init(&f,true);
    assert(strcmp(f.installed_filter,
        "ether dst 02:43:52:4f:53:01 or ether dst ff:ff:ff:ff:ff:ff")==0);
    const uint8_t group1[6]={1,0,0x5e,0,0,1};
    const uint8_t group2[6]={0x33,0x33,0,0,0,1};
    assert(virtio_npcap_backend_add_multicast(&f.backend,group1));
    assert(f.filter_calls==2&&strstr(f.installed_filter,
        " or ether dst 01:00:5e:00:00:01"));
    f.fail_filter_install_call=f.filter_calls+1;
    assert(!virtio_npcap_backend_add_multicast(&f.backend,group2));
    assert(f.backend.filter.multicast_count==1);
    assert(!memcmp(f.backend.filter.multicast[0],group1,6));
    assert(f.backend.capture_filter_installed);
    assert(f.filter_calls==4);
    assert(strstr(f.installed_filter,"01:00:5e:00:00:01"));
    f.fail_filter_install=true;
    assert(!virtio_npcap_backend_add_multicast(&f.backend,group2));
    assert(f.backend.filter.multicast_count==1);
    assert(!f.backend.capture_filter_installed);
    assert(virtio_npcap_backend_poll_rx(&f.backend,f.device)==VIRTIO_NPCAP_POLL_INVALID);
    unsigned calls_before_duplicate=f.filter_calls;
    assert(virtio_npcap_backend_add_multicast(&f.backend,group1));
    assert(f.filter_calls==calls_before_duplicate);
    assert(f.backend.filter.multicast_count==1);

    struct ethernet_rx_filter invalid=f.backend.filter;
    invalid.multicast_count=ETHERNET_RX_MAX_MULTICAST+1u;
    char small[8]="keep";
    assert(!virtio_npcap_filter_expression(&invalid,small,sizeof small));
    assert(strcmp(small,"keep")==0);
    invalid=f.backend.filter;
    invalid.multicast[0][0]&=(uint8_t)~1u;
    char out[VIRTIO_NPCAP_BPF_FILTER_MAX];
    assert(!virtio_npcap_filter_expression(&invalid,out,sizeof out));
    invalid=f.backend.filter;invalid.all_multicast=true;
    assert(!virtio_npcap_filter_expression(&invalid,out,sizeof out));
    invalid=f.backend.filter;invalid.promiscuous=true;
    assert(!virtio_npcap_filter_expression(&invalid,out,sizeof out));
    assert(!virtio_npcap_filter_expression(&f.backend.filter,small,sizeof small));
    assert(strcmp(small,"keep")==0);
    destroy(&f);
}

static void test_tx_is_bounded_link_checked_and_source_mac_checked(void){struct fixture f;init(&f,true);uint8_t frame[64]={0};set_dst(frame,guest_mac);memcpy(frame+6,guest_mac,6);assert(virtio_npcap_backend_send(&f.backend,frame,sizeof frame));assert(f.send_count==1&&f.sent_length==sizeof frame&&!memcmp(f.sent,frame,sizeof frame));
    frame[6]^=1;assert(!virtio_npcap_backend_send(&f.backend,frame,sizeof frame));assert(f.send_count==1);frame[6]^=1;mock_link_up=false;assert(!virtio_npcap_backend_send(&f.backend,frame,sizeof frame));assert(f.send_count==1);mock_link_up=true;f.fail_send=true;assert(!virtio_npcap_backend_send(&f.backend,frame,sizeof frame));assert(f.send_count==2);destroy(&f);}

static void prepare_rx(struct fixture*f,unsigned index){uint8_t frame[60]={0};set_dst(frame,guest_mac);enqueue_host_frame(f,frame,sizeof frame,E1000_HOST_FCS_UNKNOWN);descriptor(f,RXD,index,BUF,128,2,0);put(f->ram+RXA+4+2*index,index,2);put(f->ram+RXA+2,(uint16_t)(index+1),2);}

static void test_unknown_fcs_stops_before_guest_completion(void){struct fixture f;init(&f,false);prepare_rx(&f,0);assert(virtio_npcap_backend_poll_rx(&f.backend,f.device)==VIRTIO_NPCAP_POLL_UNSUPPORTED_FCS);assert(f.receive_count==1&&get(f.ram+RXU+2,2)==0&&!f.irq);destroy(&f);}

static void test_explicit_fcs_assertion_and_real_rx_ring_effects(void){struct fixture f;init(&f,true);prepare_rx(&f,0);assert(virtio_npcap_backend_poll_rx(&f.backend,f.device)==VIRTIO_NPCAP_POLL_QUEUED);assert(get(f.ram+RXU+2,2)==0&&!f.irq);assert(virtio_npcap_backend_poll_rx(&f.backend,f.device)==VIRTIO_NPCAP_POLL_DELIVERED);assert(get(f.ram+RXU+2,2)==1&&get(f.ram+RXU+8,4)==72);assert(get(f.ram+BUF+10,2)==1&&!memcmp(f.ram+BUF+12,f.received,60));assert(f.irq);destroy(&f);}

static void test_no_rx_buffer_retains_frame_and_stops_provider_polling(void){struct fixture f;init(&f,true);uint8_t frame[60]={0};set_dst(frame,guest_mac);enqueue_host_frame(&f,frame,sizeof frame,E1000_HOST_FCS_ABSENT);
    assert(virtio_npcap_backend_poll_rx(&f.backend,f.device)==VIRTIO_NPCAP_POLL_QUEUED);assert(virtio_npcap_backend_poll_rx(&f.backend,f.device)==VIRTIO_NPCAP_POLL_RETAINED_NO_BUFFER);assert(f.receive_count==1&&virtio_host_rx_has_pending(&f.backend.rx));
    descriptor(&f,RXD,0,BUF,128,2,0);put(f.ram+RXA+4,0,2);put(f.ram+RXA+2,1,2);assert(virtio_npcap_backend_poll_rx(&f.backend,f.device)==VIRTIO_NPCAP_POLL_DELIVERED);assert(f.receive_count==1&&!virtio_host_rx_has_pending(&f.backend.rx));assert(get(f.ram+RXU+2,2)==1);destroy(&f);}

static void test_unbind_discards_retained_frame_and_allows_rebind(void){
    struct fixture f;init(&f,true);uint8_t frame[60]={0};
    set_dst(frame,guest_mac);enqueue_host_frame(&f,frame,sizeof frame,E1000_HOST_FCS_ABSENT);
    assert(virtio_npcap_backend_poll_rx(&f.backend,f.device)==VIRTIO_NPCAP_POLL_QUEUED);
    assert(virtio_npcap_backend_poll_rx(&f.backend,f.device)==VIRTIO_NPCAP_POLL_RETAINED_NO_BUFFER);
    assert(virtio_host_rx_has_pending(&f.backend.rx));

    struct virtio_net_pci *old=f.device;
    assert(!virtio_npcap_backend_unbind_pci(&f.backend,NULL));
    assert(virtio_npcap_backend_unbind_pci(&f.backend,old));
    assert(!virtio_npcap_backend_unbind_pci(&f.backend,old));
    assert(!f.backend.device&&!virtio_host_rx_has_pending(&f.backend.rx));
    assert(virtio_npcap_backend_poll_rx(&f.backend,old)==VIRTIO_NPCAP_POLL_INVALID);
    virtio_net_pci_destroy(old);f.device=NULL;

    f.device=virtio_net_pci_create(f.mem,(uint32_t)BAR,5,dma,place,irq,
        guest_mac,&f.net_backend,&f);
    assert(f.device);
    assert(virtio_npcap_backend_bind_pci(&f.backend,f.device));
    assert(f.backend.device==f.device&&f.backend.capture_filter_installed);
    assert(virtio_npcap_backend_poll_rx(&f.backend,f.device)==VIRTIO_NPCAP_POLL_EMPTY);
    assert(f.receive_count==1&&!virtio_host_rx_has_pending(&f.backend.rx));
    destroy(&f);
}

static void test_destination_filter_fcs_present_and_pending_backpressure(void){struct fixture f;init(&f,true);uint8_t frame[60]={0},other[6]={2,9,9,9,9,9};set_dst(frame,other);enqueue_host_frame(&f,frame,sizeof frame,E1000_HOST_FCS_ABSENT);assert(virtio_npcap_backend_poll_rx(&f.backend,f.device)==VIRTIO_NPCAP_POLL_DROPPED_DESTINATION);assert(get(f.ram+RXU+2,2)==0);
    set_dst(frame,guest_mac);enqueue_host_frame(&f,frame,sizeof frame,E1000_HOST_FCS_PRESENT);assert(virtio_npcap_backend_poll_rx(&f.backend,f.device)==VIRTIO_NPCAP_POLL_UNSUPPORTED_FCS);assert(get(f.ram+RXU+2,2)==0);
    f.next_fcs=E1000_HOST_FCS_UNKNOWN;descriptor(&f,RXD,0,BUF,128,2,0);put(f.ram+RXA+4,0,2);put(f.ram+RXA+2,1,2);enqueue_host_frame(&f,frame,sizeof frame,E1000_HOST_FCS_UNKNOWN);assert(virtio_npcap_backend_poll_rx(&f.backend,f.device)==VIRTIO_NPCAP_POLL_QUEUED);assert(virtio_npcap_backend_poll_rx(&f.backend,f.device)==VIRTIO_NPCAP_POLL_DELIVERED);assert(get(f.ram+RXU+2,2)==1);destroy(&f);}

int main(void){test_initialization_and_live_link_are_explicit();test_bpf_filter_exact_destinations_and_transactional_install();test_tx_is_bounded_link_checked_and_source_mac_checked();test_unknown_fcs_stops_before_guest_completion();test_explicit_fcs_assertion_and_real_rx_ring_effects();test_no_rx_buffer_retains_frame_and_stops_provider_polling();test_unbind_discards_retained_frame_and_allows_rebind();test_destination_filter_fcs_present_and_pending_backpressure();puts("VirtIO Npcap backend: bounded BPF, filter gating, explicit FCS, live link, source MAC, DMA-backed RX and failure behavior passed");return 0;}
