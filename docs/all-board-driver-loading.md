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
| General udev trigger starts on `starting failsafe` | 144 |
| Failsafe source says it is delayed until after Chrome login | 144 |

`modules.builtin` is paired-kernel build metadata, while a `.ko` under ROOT-A
needs a later module-loading path. The module alias and udev rules show how a
device could be matched; they do not prove that a particular guest event
caused the module to load. Renderer filenames likewise do not establish GPU
generation compatibility or Chrome renderer selection.

In the sampled ChromeOS `udev-trigger-early.conf` files, the early PCI replay
uses `--attr-match=class=0x030000`. CrOS-Box's VirtIO GPU presents class
`0x038000`. That specific early replay therefore does not select this virtual
display device. This is a source-level ordering clue, not proof that no later
udev path can load its module. The paired general `udev-trigger.conf` command
excludes several early-handled subsystems but does not exclude PCI or VirtIO,
so it can replay those device events later. In Nautilus ROOT-A, the general
job starts on `starting failsafe`; its paired `failsafe.conf` comments say
that failsafe is deliberately delayed until after the Chrome login screen.
`failsafe-delay.conf` also records a 30-second delay path. This establishes
that the general replay is not an early pre-frecon module-loading mechanism.
The exact run did not capture the job firing or a modalias load attempt, so it
does not prove whether that later event loads the module or explain every
reason Nautilus produced no display.

The same trigger/failsafe ordering is present in all 144 ROOT-A images in this
catalog scan. That is a shared ChromeOS userspace startup policy, while the
driver and initramfs packaging remain board-specific.

## Nautilus guest trace result

The same-board direct KERN-B/ROOT-B run confirmed PCI enumeration and `udevd`
startup but contained no `virtio_gpu`, DRM, frecon, or modalias/kmod event
lines. A follow-up 90-second diagnostic run placed `udev.log_level=debug` at
the front of the command line; the captured kernel command line confirms the
option was present. Its serial trace still showed only udevd startup, not
debug event output. ROOT-A's `/etc/init/udev.conf` sets
`SYSTEMD_LOG_TARGET=syslog-or-kmsg`, so the serial trace cannot establish
whether the udev triggers or kmod rule ran. The log is ignored local data at
`logs/nautilus-rootb-udev-debug-prefix.log`, SHA-256
`ac865462cc81f2aaa7fc33071033fb7e591217376d0d3001a54ee3712da6fa2f`.

This is a logging-path limitation, not evidence that udev failed or that the
VirtIO module is incompatible. A follow-up needs guest syslog/kmsg capture or
read-only recovery of persisted STATE logs, with the original image and module
files left unchanged. I attached STATE through a read-only WSL loop device and
queried it with `debugfs`: the filesystem was clean, the root contained only
`lost+found`, `/var/log` was absent, and the ext4 journal reported no pending
transactions. The loop device was detached afterward. This diagnostic target
therefore has no persistent udev log to recover; another boot needs a live log
capture path. The `udev.log_level=` option is documented for the guest's
systemd-udevd 249 in the [upstream manual](https://www.freedesktop.org/software/systemd/man/249/systemd-udevd.html).

## Board implications

* **Nautilus** has `virtio-gpu.ko` in ROOT-A and the alias
  `virtio:d00000010v* virtio_gpu`; its early initramfs has no separate GPU
  module. Its ROOT-A renderer list has `iris_dri.so`, but not
  `virtio_gpu_dri.so`. This makes Nautilus useful for testing the original
  modular-driver timing path, but the inventory does not establish a matching
  VirtIO Mesa renderer. In the existing same-board KERN-B/ROOT-B direct-loader
  diagnostic, the original kernel enumerated `1af4:1050`, class `0x038000`,
  and started `udevd`; no `virtio_gpu` probe, DRM device, or frecon output was
  recorded. The ignored local log is
  `logs/nautilus-rootb-virtio-init.log` (SHA-256
  `b9281fe425eca73b24a66fd7c077fbacfb525f2fb5afb2a79f077d9b3f61859f`). This
  is guest integration evidence for enumeration and missing driver binding,
  not a successful VirtIO display result.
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

For Nautilus, the next useful integration check is whether the early trigger's
PCI class filter is the reason no module binds before `frecon`; the source
ordering already shows the general replay is too late to provide that early
module. Capture an earlier userspace/kmsg trace or test a known built-in
profile. Do not change the guest's PCI class to make it match the filter.
Keep Reven as the known VirtIO scanout diagnostic, not a Chromebook normal-mode
result.

A next trace should capture the guest's syslog/kmsg output or recover
persisted logs from STATE without modifying the guest image.
