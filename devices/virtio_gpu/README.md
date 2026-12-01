# VirtIO GPU

Current implementation: `vmm/src/virtio_gpu_*.c`, `vmm/src/virtio_common.c`,
and `vmm/src/virtio_split.c`. The profile supports documented VirtIO 2D,
resource backing, transfer, scanout, cursor, EDID, and config-change behavior.
VirGL/3D and guest renderer libraries remain unsupported.
