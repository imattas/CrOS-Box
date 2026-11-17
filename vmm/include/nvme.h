#ifndef CROS_BOX_NVME_H
#define CROS_BOX_NVME_H
#include "crosvm.h"
#include <stdbool.h>
#define NVME_QUEUES 2
#define NVME_BAR_SIZE 16384
struct nvme_queue {
    uint64_t sq,cq;
    uint16_t sq_size,cq_size,head,tail,cq_head,cq_tail,pending;
    uint8_t phase;
    bool interrupt;
};
struct nvme_device {
    struct guest_memory *memory;
    int disk_fd;
    uint64_t disk_size;
    uint8_t config[256], registers[4096];
    uint32_t bar,mask;
    bool bar_probe,irq_asserted,writable;
    struct nvme_queue queues[NVME_QUEUES];
    void (*irq)(void *,bool);
    void *irq_context;
    uint64_t commands,reads,writes;
};
void nvme_init(struct nvme_device *,struct guest_memory *,int,uint64_t,void (*)(void *,bool),void *);
uint32_t nvme_config_read(struct nvme_device *,unsigned,unsigned);
void nvme_config_write(struct nvme_device *,unsigned,unsigned,uint32_t);
uint64_t nvme_mmio_read(struct nvme_device *,uint64_t,unsigned);
void nvme_mmio_write(struct nvme_device *,uint64_t,unsigned,uint64_t);
int nvme_copy_to_guest(struct nvme_device *,uint64_t,uint64_t,const void *,size_t);
#endif
