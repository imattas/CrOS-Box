#include "amd_gpu_sdma_link.h"
/* Queue and NBIO register sets are disjoint. Both preserve state/output on
 * rejected accesses; unsupported queue requests remain rejected by NBIO too. */
static bool read_register(void *ctx,uint32_t a,uint32_t *v) {
    struct amd_gpu_sdma_link *l=ctx;
    return amd_sdma_queue_read(l->queue,a,v) || amd_gpu_nbio_read(&l->apertures->nbio,a,v) ||
           (l->mmhub && amd_gpu_mmhub_read(l->mmhub,a,v));
}
static bool write_register(void *ctx,uint32_t a,uint32_t v) {
    struct amd_gpu_sdma_link *l=ctx;
    return amd_sdma_queue_write(l->queue,a,v) || amd_gpu_nbio_write(&l->apertures->nbio,a,v) ||
           (l->mmhub && amd_gpu_mmhub_write(l->mmhub,a,v));
}
static bool doorbell(void *ctx,uint64_t offset,const void *data,size_t size) {
    struct amd_gpu_sdma_link *l=ctx;
    return amd_sdma_queue_doorbell(l->queue,
        amd_gpu_nbio_routes_sdma0(&l->apertures->nbio,offset,size),offset,data,size);
}
static bool write_mmhub(void *ctx,uint32_t a,uint32_t v) {
    struct amd_gpu_sdma_link *l=ctx;
    /* Never allow a running packet to reconfigure its queue or bypass NBIO
     * gates. This binding grants only the modeled MMHUB register subset. */
    return l->mmhub && amd_gpu_mmhub_write(l->mmhub,a,v);
}
static bool read_mmhub(void *ctx,uint32_t a,uint32_t *v) {
    struct amd_gpu_sdma_link *l=ctx;
    return l->mmhub && amd_gpu_mmhub_read(l->mmhub,a,v);
}
static bool poll_mmhub(void *ctx,uint32_t a,uint32_t mask,uint32_t *v) {
    struct amd_gpu_sdma_link *l=ctx;
    return l->mmhub && amd_gpu_mmhub_poll(l->mmhub,a,mask,v);
}
bool amd_gpu_sdma_link_bind(struct amd_gpu_sdma_link *l,struct amd_gpu_apertures *a,
                            struct amd_sdma_queue *q) {
    if(!l || l->apertures || l->queue || l->mmhub || !a || !q || !a->nbio.memory ||
       !q->executor.read || !q->executor.write || q->executor.stopped ||
       a->regs.context!=&a->nbio || a->regs.read!=amd_gpu_nbio_read ||
       a->regs.write!=amd_gpu_nbio_write || a->bars[2].size<0x4c30 ||
       a->doorbell_write || a->doorbell_context)return false;
    l->apertures=a;l->queue=q;
    a->regs.context=l;a->regs.read=read_register;a->regs.write=write_register;
    a->doorbell_context=l;a->doorbell_write=doorbell;
    return true;
}
bool amd_gpu_sdma_link_bind_mmhub(struct amd_gpu_sdma_link *l,struct amd_gpu_mmhub *h) {
    if(!l || !h || !h->read_table || l->mmhub || !l->apertures || !l->queue ||
       l->queue->executor.write_register || l->queue->executor.read_register ||
       l->queue->executor.read_register_masked || l->queue->executor.register_context ||
       l->apertures->regs.context!=l || l->apertures->regs.aperture_bytes<0x69db4)return false;
    l->mmhub=h;l->queue->executor.register_context=l;
    l->queue->executor.write_register=write_mmhub;
    l->queue->executor.read_register=read_mmhub;
    l->queue->executor.read_register_masked=poll_mmhub;return true;
}
enum amd_sdma_status amd_gpu_sdma_link_service(struct amd_gpu_sdma_link *l,bool master) {
    if(!l || !l->apertures || !l->queue || l->apertures->regs.context!=l ||
       l->apertures->doorbell_context!=l)return AMD_SDMA_CONFIG;
    if(l->queue->executor.stopped)return AMD_SDMA_STOPPED;
    if(!master)return AMD_SDMA_OK;
    return amd_sdma_queue_service(l->queue);
}
