# Windows virtual-GPU options for unmodified ChromeOS

## Decision

CrOS-Box already has a native Windows VirtIO-GPU 2D device. It is the only
existing option in this repository that is both host-independent and compatible
with the current WHP architecture. It can publish DRM/KMS scanout and cursor
buffers, but the preserved Eve ROOT-A does not contain `virtio_gpu_dri.so`,
`kms_swrast_dri.so`, or SwiftShader, so this does not provide Chrome's 3D
renderer or graphical login.

## Existing external emulators

QEMU's official VirtIO-GPU implementation provides a 2D backend and accelerated
`virglrenderer`/`rutabaga_gfx` backends. The 2D backend explicitly requires a
software renderer for 3D, matching the failure observed in the unchanged Eve
userspace. The accelerated host requirements documented by QEMU are Linux
kernel/DRM based; they do not provide a Windows WHP drop-in backend for this
project:

<https://www.qemu.org/docs/master/system/devices/virtio/virtio-gpu.html>

QEMU's Intel IGD documentation covers VFIO passthrough, not software emulation
of a Kaby Lake register device. Passthrough would require a matching physical
Intel GPU and a compatible host stack, neither of which is available on this
AMD Windows host:

<https://gitlab.com/qemu-project/qemu/-/blob/master/docs/igd-assign.txt>

Intel's current virtualization table lists Kaby Lake GVT-g support, but the
same article specifies the host technology and hardware family; it is not a
generic Windows software emulator:

<https://www.intel.com/content/www/us/en/support/articles/000093216/graphics/processor-graphics.html>

## Engineering consequence

Do not add a fake Intel PCI ID to the VirtIO device or claim that QEMU's 2D
backend is an i915 GPU. The next viable route is an explicit CrOS-Box Kaby Lake
device profile: PCI identity, BAR/GGTT, documented flush ordering, topology
registers, interrupts, and display engines implemented incrementally from the
original Eve i915 source. The current Gen9 GGTT and flush components are the
first reusable pieces, but no guest i915 initialization or graphical login is
claimed until that profile is attached and exercised by the unchanged kernel.
