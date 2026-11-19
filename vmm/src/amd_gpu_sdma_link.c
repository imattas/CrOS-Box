#include "amd_gpu_sdma_link.h"
/* Queue and NBIO register sets are disjoint. Both preserve state/output on
 * rejected accesses; unsupported queue requests remain rejected by NBIO too. */
static bool read_register(void *ctx,uint32_t a,uint32_t *v) {
    struct amd_gpu_sdma_link *l=ctx;
    return amd_sdma_queue_read(l->queue,a,v) || amd_gpu_nbio_read(&l->apertures->nbio,a,v);
}
static bool write_register(void *ctx,uint32_t a,uint32_t v) {
    struct amd_gpu_sdma_link *l=ctx;
    return amd_sdma_queue_write(l->queue,a,v) || amd_gpu_nbio_write(&l->apertures->nbio,a,v);
}
static bool doorbell(void *ctx,uint64_t offset,const void *data,size_t size) {
    struct amd_gpu_sdma_link *l=ctx;
    return amd_sdma_queue_doorbell(l->queue,
        amd_gpu_nbio_routes_sdma0(&l->apertures->nbio,offset,size),offset,data,size);
}
bool amd_gpu_sdma_link_bind(struct amd_gpu_sdma_link *l,struct amd_gpu_apertures *a,
                            struct amd_sdma_queue *q) {
    if(!l || l->apertures || l->queue || !a || !q || !a->nbio.memory ||
       !q->executor.read || !q->executor.write || q->executor.stopped ||
       a->regs.context!=&a->nbio || a->regs.read!=amd_gpu_nbio_read ||
       a->regs.write!=amd_gpu_nbio_write || a->bars[2].size<0x4c30 ||
       a->doorbell_write || a->doorbell_context)return false;
    l->apertures=a;l->queue=q;
    a->regs.context=l;a->regs.read=read_register;a->regs.write=write_register;
    a->doorbell_context=l;a->doorbell_write=doorbell;
    return true;
}
enum amd_sdma_status amd_gpu_sdma_link_service(struct amd_gpu_sdma_link *l,bool master) {
    if(!l || !l->apertures || !l->queue || l->apertures->regs.context!=l ||
       l->apertures->doorbell_context!=l)return AMD_SDMA_CONFIG;
    if(l->queue->executor.stopped)return AMD_SDMA_STOPPED;
    if(!master)return AMD_SDMA_OK;
    return amd_sdma_queue_service(l->queue);
}
