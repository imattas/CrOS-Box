#ifndef CROS_VIRTIO_NET_PCI_H
#define CROS_VIRTIO_NET_PCI_H
#include "virtio_net.h"
#include "virtio_common.h"
struct virtio_net_pci;
typedef bool (*virtio_net_pci_place)(void *,uint64_t,size_t);
typedef void (*virtio_net_pci_irq)(void *,bool);
struct virtio_net_pci *virtio_net_pci_create(struct guest_memory,uint32_t,uint8_t,
    virtio_dma_allow,virtio_net_pci_place,virtio_net_pci_irq,
    const uint8_t mac[6],const struct virtio_net_backend *,void *);
void virtio_net_pci_destroy(struct virtio_net_pci *);
bool virtio_net_pci_read(struct virtio_net_pci *,unsigned,unsigned,uint32_t *);
bool virtio_net_pci_write(struct virtio_net_pci *,unsigned,unsigned,uint32_t);
bool virtio_net_pci_mmio(struct virtio_net_pci *,uint64_t,unsigned,bool,uint64_t *);
/* Poll one available TX chain; empty is VIRTIO_NET_EMPTY. */
enum virtio_net_result virtio_net_pci_poll_tx(struct virtio_net_pci *);
enum virtio_net_result virtio_net_pci_receive(struct virtio_net_pci *,const uint8_t *,size_t);
bool virtio_net_pci_system_reset(struct virtio_net_pci *);
#endif
