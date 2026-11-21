#ifndef CROS_VIRTIO_GPU_2D_H
#define CROS_VIRTIO_GPU_2D_H
#include "virtio_split.h"
struct virtio_gpu_2d;
struct virtio_gpu_rect {uint32_t x,y,width,height;};
struct virtio_gpu_backing {uint64_t address;uint32_t length;};
struct virtio_gpu_frame_info {uint32_t width,height,format,resource_id;};
struct virtio_gpu_cursor_info {uint32_t resource_id,format,x,y,hot_x,hot_y;};
/* Resource/scanout core, not a packet parser or command completion engine.
 * 32 resources, 4096x4096 maximum, eight standard 32-bit UNORM formats.
 * Resource pixel allocations share budget; one scanout snapshot has a separate
 * budget of the same size. Backing lists have at most 4096 entries.
 * Caller serializes all calls with guest RAM and a mandatory pure DMA policy.
 * Policy must exclude protected areas (including transport metadata); no IOMMU
 * translation is inferred. RAM and policy context outlive this object.
 * False means no effects. No callbacks may reenter or mutate policy/RAM.
 * Outputs and input backing arrays must be host-owned, disjoint from RAM/core.
 * Protocol owner must preflight completion memory before committing effects. */
struct virtio_gpu_2d *virtio_gpu_2d_new(struct guest_memory, size_t budget,
    virtio_dma_allow,void *);
void virtio_gpu_2d_reset(struct virtio_gpu_2d *);
void virtio_gpu_2d_destroy(struct virtio_gpu_2d *);
bool virtio_gpu_2d_create(struct virtio_gpu_2d *,uint32_t id,uint32_t format,uint32_t w,uint32_t h);
bool virtio_gpu_2d_unref(struct virtio_gpu_2d *,uint32_t id);
bool virtio_gpu_2d_attach(struct virtio_gpu_2d *,uint32_t id,const struct virtio_gpu_backing *,size_t count);
bool virtio_gpu_2d_detach(struct virtio_gpu_2d *,uint32_t id);
/* Source offset is into the concatenated backing list. Source rows advance by
 * resource width*4; destination is rectangle (x,y). Snapshot/preflight the
 * entire rectangle before modifying resource pixels. */
bool virtio_gpu_2d_transfer(struct virtio_gpu_2d *,uint32_t id,struct virtio_gpu_rect,uint64_t offset);
/* One scanout (index 0); id=0 disables it. No monitor/EDID is fabricated.
 * Selection snapshots current resource pixels; flush copies intersecting pixels
 * from the selected resource. This is not a Windows window/presentation API. */
bool virtio_gpu_2d_scanout(struct virtio_gpu_2d *,unsigned index,uint32_t id,struct virtio_gpu_rect);
bool virtio_gpu_2d_flush(struct virtio_gpu_2d *,uint32_t id,struct virtio_gpu_rect);
/* Inspection for the eventual presenter/tests; raw format bytes, no conversion.
 * Exact complete output length required; unavailable/disabled returns false. */
bool virtio_gpu_2d_pixels(struct virtio_gpu_2d *,uint32_t id,void *,size_t);
bool virtio_gpu_2d_frame(struct virtio_gpu_2d *,void *,size_t);
bool virtio_gpu_2d_frame_info(struct virtio_gpu_2d *,struct virtio_gpu_frame_info *);
/* One cursor snapshot for scanout 0, 64x64 resource, raw format bytes.
 * Update copies completed resource contents; move changes only position.
 * id=0 hides; hotspot must be within 64x64 for a visible cursor.
 * Coordinates are preserved as protocol words, not clipped/converted here.
 * Reset clears cursor state. Live cursor resource unref is explicitly
 * unsupported until hide/replacement, rather than assuming destruction rules.
 * No packet completion, compositing or window cursor is provided. */
bool virtio_gpu_2d_cursor_update(struct virtio_gpu_2d *,unsigned,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t);
bool virtio_gpu_2d_cursor_move(struct virtio_gpu_2d *,unsigned,uint32_t,uint32_t);
bool virtio_gpu_2d_cursor_info(struct virtio_gpu_2d *,struct virtio_gpu_cursor_info *);
bool virtio_gpu_2d_cursor_pixels(struct virtio_gpu_2d *,void *,size_t);
#endif
