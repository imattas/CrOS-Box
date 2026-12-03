#include "virtio_net.h"
#include <stdlib.h>
#include <string.h>
#define FEATURES (VIRTIO_NET_F_VERSION_1|VIRTIO_NET_F_MAC|VIRTIO_NET_F_STATUS)
#define MAX_PACKET 1514u
struct virtio_net {
    struct virtio_net_backend backend;
    virtio_net_config_irq irq;
    void *irq_context;
    uint64_t negotiated;
    uint8_t mac[6];
    bool negotiated_ok,backend_attached,link_up;
};
static bool valid_mac(const uint8_t m[6]) {
    static const uint8_t zero[6]={0},broadcast[6]={255,255,255,255,255,255};
    return m && !(m[0]&1) && memcmp(m,zero,6) && memcmp(m,broadcast,6);
}
static uint64_t load_le(const uint8_t *p,unsigned n) {
    uint64_t v=0;for(unsigned i=0;i<n;i++)v|=(uint64_t)p[i]<<(8*i);return v;
}
static void store_le(uint8_t *p,uint64_t v,unsigned n) {
    for(unsigned i=0;i<n;i++)p[i]=(uint8_t)(v>>(8*i));
}
struct virtio_net *virtio_net_create(const uint8_t mac[6],virtio_net_config_irq irq,void *ctx) {
    if(!valid_mac(mac)||!irq)return NULL;
    struct virtio_net *d=calloc(1,sizeof(*d));if(!d)return NULL;
    memcpy(d->mac,mac,6);d->irq=irq;d->irq_context=ctx;return d;
}
void virtio_net_destroy(struct virtio_net *d){free(d);}
bool virtio_net_reset(struct virtio_net *d) {
    if(!d)return false;d->negotiated_ok=false;d->negotiated=0;return true;
}
uint64_t virtio_net_device_features(const struct virtio_net *d){return d?FEATURES:0;}
bool virtio_net_negotiate_features(struct virtio_net *d,uint64_t f) {
    if(!d||d->negotiated_ok||!(f&VIRTIO_NET_F_VERSION_1)||(f&~FEATURES))return false;
    d->negotiated=f;d->negotiated_ok=true;return true;
}
bool virtio_net_features_negotiated(const struct virtio_net *d){return d&&d->negotiated_ok;}
uint64_t virtio_net_negotiated_features(const struct virtio_net *d){return d&&d->negotiated_ok?d->negotiated:0;}
bool virtio_net_attach_backend(struct virtio_net *d,const struct virtio_net_backend *b) {
    if(!d||!b||!b->link_up||!b->send||d->backend_attached)return false;
    d->backend=*b;d->backend_attached=true;return true;
}
bool virtio_net_detach_backend(struct virtio_net *d) {
    if(!d||!d->backend_attached)return false;d->backend=(struct virtio_net_backend){0};d->backend_attached=false;
    if(d->link_up){d->link_up=false;d->irq(d->irq_context);}return true;
}
enum virtio_net_result virtio_net_refresh_link(struct virtio_net *d) {
    if(!d)return VIRTIO_NET_ERR_INVALID;
    bool up=d->backend_attached&&d->backend.link_up(d->backend.context);
    if(up!=d->link_up){d->link_up=up;d->irq(d->irq_context);}return VIRTIO_NET_OK;
}
bool virtio_net_link_is_up(const struct virtio_net *d){return d&&d->backend_attached&&d->link_up;}
bool virtio_net_config_read(const struct virtio_net *d,unsigned o,unsigned n,uint64_t *v) {
    if(!d||!v||(n!=1&&n!=2&&n!=4)||(o&(n-1))||o>8-n)return false;
    if(o>=6&&(!d->negotiated_ok||!(d->negotiated&VIRTIO_NET_F_STATUS)))return false;
    uint8_t b[8]={0};memcpy(b,d->mac,6);
    store_le(b+6,virtio_net_link_is_up(d)?VIRTIO_NET_S_LINK_UP:0,2);*v=load_le(b+o,n);return true;
}
enum virtio_net_result virtio_net_transmit(struct virtio_net *d,const uint8_t *p,size_t n) {
    if(!d||!p)return VIRTIO_NET_ERR_INVALID;
    if(n<VIRTIO_NET_HDR_SIZE+14||n>VIRTIO_NET_HDR_SIZE+MAX_PACKET)return VIRTIO_NET_ERR_UNSUPPORTED;
    for(unsigned i=0;i<VIRTIO_NET_HDR_SIZE;i++)if(p[i])return VIRTIO_NET_ERR_UNSUPPORTED;
    if(!d->negotiated_ok)return VIRTIO_NET_ERR_STATE;
    if(!d->backend_attached)return VIRTIO_NET_NO_BACKEND;
    if(!virtio_net_link_is_up(d))return VIRTIO_NET_LINK_DOWN;
    return d->backend.send(d->backend.context,p+VIRTIO_NET_HDR_SIZE,n-VIRTIO_NET_HDR_SIZE)?VIRTIO_NET_OK:VIRTIO_NET_ERR_BACKEND;
}
enum virtio_net_result virtio_net_build_receive(struct virtio_net *d,const uint8_t *frame,size_t n,uint8_t *out,size_t cap,size_t *outn) {
    if(!d||!frame||!out||!outn||n<14||n>MAX_PACKET||cap<VIRTIO_NET_HDR_SIZE+n)return VIRTIO_NET_ERR_INVALID;
    if(!d->negotiated_ok)return VIRTIO_NET_ERR_STATE;
    if(!d->backend_attached)return VIRTIO_NET_NO_BACKEND;
    if(!virtio_net_link_is_up(d))return VIRTIO_NET_LINK_DOWN;
    memset(out,0,VIRTIO_NET_HDR_SIZE);store_le(out+10,1,2);memcpy(out+VIRTIO_NET_HDR_SIZE,frame,n);
    *outn=VIRTIO_NET_HDR_SIZE+n;return VIRTIO_NET_OK;
}
