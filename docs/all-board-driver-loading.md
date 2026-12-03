# All-board graphics driver-loading audit

This is a read-only extension of the 144-board recovery-image scan. It joins
the recorded KERN-A embedded-initramfs inventory to targeted ROOT-A records:
graphics module lists, module aliases/dependencies, and ChromeOS udev trigger
jobs. The detailed per-image records are in
[`all-board-driver-loading-index.json`](all-board-driver-loading-index.json);
regenerate them with `python tools/inventory_gpu_loading_paths.py`.

All 144 catalog images in the index were located locally and scanned. Four
images lived outside the standard board directory; the tool accepted each
fallback only after its SHA-256 matched the existing recovery manifest. The
embedded-initramfs inventory found no GPU `.ko` modules in any archive it
could parse. It did not prove the archive for 41 older kernels, so those remain
“not proven,” not negative results.

## Findings

| Evidence in paired image | Boards |
| --- | ---: |
| i915 listed in ROOT-A `modules.builtin` | 103 |
| AMDGPU listed in ROOT-A `modules.builtin` | 4 |
| VirtIO GPU listed in ROOT-A `modules.builtin` | 1 (Reven) |
| VirtIO GPU module packaged in ROOT-A | 55 |
| `virtio_gpu_dri.so` in ROOT-A | 1 (Reven) |

`modules.builtin` is paired-kernel build metadata, while a `.ko` under ROOT-A
needs a later module-loading path. The module alias and udev rules show how a
device could be matched; they do not prove that a particular guest event
caused the module to load. Renderer filenames likewise do not establish GPU
generation compatibility or Chrome renderer selection.

In the sampled ChromeOS `udev-trigger-early.conf` files, the early PCI replay
uses `--attr-match=class=0x030000`. CrOS-Box's VirtIO GPU presents class
`0x038000`. That specific early replay therefore does not select this virtual
display device. This is a source-level ordering clue, not proof that no later
udev path can load its module, and not a complete explanation of `frecon`
startup.

## Board implications

* **Nautilus** has `virtio-gpu.ko` in ROOT-A and the alias
  `virtio:d00000010v* virtio_gpu`; its early initramfs has no separate GPU
  module. Its ROOT-A renderer list has `iris_dri.so`, but not
  `virtio_gpu_dri.so`. This makes Nautilus useful for testing the original
  modular-driver timing path, but the inventory does not establish a matching
  VirtIO Mesa renderer.
* **Reven** has the only paired image with both built-in VirtIO GPU metadata
  and `virtio_gpu_dri.so`. Original guest boots have already initialized
  VirtIO DRM and produced scanout, but Reven is ChromeOS Flex and those direct
  kernel boots did not demonstrate normal-mode sign-in.
* **Eve** also packages `virtio-gpu.ko` under ROOT-A, but the early embedded
  initramfs contains no separate GPU module. Its i915 profile remains a
  different path and is not evidence of VirtIO graphics support before the
  root filesystem is available.
* **Hatch** has i915 build metadata and no VirtIO GPU module or VirtIO DRI
  renderer in the paired ROOT-A scan. Its independent board-specific DFSM
  boundary remains unchanged.
* The AMDGPU candidates remain separate board profiles. Their kernel driver,
  firmware, PCI identity, and renderer must be correlated per board; the
  aggregate package counts do not establish a matching AMD virtual GPU.

No new board is promoted by this inventory. It does not modify ChromeOS,
implement a device, or demonstrate login. The original VirtIO scanout evidence
and all normal-mode/security boundaries remain documented separately.

## Next engineering step

For Nautilus, trace the unchanged boot sequence from PCI enumeration through
udev and module loading to `frecon`, recording the exact time/order and driver
binding. This determines whether the early PCI-class filter matters to its
observed startup without changing the guest or guessing at an alternate
trigger. Keep Reven as the known VirtIO scanout diagnostic, not a Chromebook
normal-mode result.
