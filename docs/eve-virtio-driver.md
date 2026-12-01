# Original Eve VirtIO GPU module reaches its first command

Follow-up: [opt-in 2D mode](virtio-control-integration.md) completes display-info
and demonstrates original driver initialization and DRM nodes. This document
retains the `--virtio-gpu-probe` stop-control evidence, which still passes.

The original installed-system Eve kernel and original ROOT-A now execute the
packaged VirtIO GPU module in a deliberately isolated diagnostic boot. The
driver negotiates VERSION_1 plus EDID support, configures and enables both
queues, writes DRIVER_OK and submits GET_EDID. The stop-only profile rejects
that command without a completion. This is original-driver integration evidence,
not completed GPU initialization, normal ChromeOS startup or a working display.

## Exact boundary

The subsequent [2D resource/scanout core](virtio-2d-core.md) implements host-side
memory effects with component tests. It is not yet connected to this guest
command path; the explicit first-command stop below remains current.

The retained [evidence manifest](eve-virtio-driver-evidence.json) records original
image/kernel hashes, exact boot commands, executable hashes, log hashes and the
failed predecessor experiment. The successful diagnostic observes:

* Original dm-verity root mounting and `Run /bin/sh as init process`.
* LoadPin engaging on the original read-only root while the packaged module
  dependencies are loaded by original `/sbin/modprobe -v virtio_gpu`.
* `[drm] pci: virtio-gpu-pci detected at 0000:00:03.0`.
* No VirGL acceleration advertised; one scanout and zero capsets.
* Both 256-entry queues programmed and enabled through common configuration.
* Device status `0xf`, followed by queue-0 notification.
* An actual readable descriptor request: opcode `0x10a`, 32 bytes, with 1056
  bytes of writable response capacity. No response is written in stop-only mode.

The host exits 1 at the explicit unsupported-command stop. This exit is the
expected diagnostic boundary, not GPU success. No used-ring completion,
original GPU interrupt-handler execution, `/dev/dri`, framebuffer output or
graphical login is established. DRIVER_OK is a transport lifecycle status and
must not be promoted to completed DRM/KMS initialization.

## Why the earlier diagnostic failed

The earlier `init=/sbin/modprobe` and first shell attempt retained unknown bare
boot tokens after the `init=` argument. The shell attempt exited 2 and caused
a PID 1 panic without executing its diagnostic command.

The pinned original kernel's
[`init_setup()`](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/init/main.c)
clears preceding init arguments; later unknown tokens can still be passed to
the chosen init process. Moving the diagnostic `init=/bin/sh` after all other
kernel parameters gives the original shell its intended `-c` argument. Decoded
source SHA-256:
`8af7b1048e6344da13da762eda05d23d01bb34ed64d098e34b35a483621fff11`.

The shell redirects output to original `/dev/kmsg`, mounts proc and sysfs, then
runs the original module loader. No custom initramfs, guest script file, kernel,
module, root content or firmware is supplied or modified. The disk remains a
read-only attachment. The kernel uses its original verity parameters with the
already documented diagnostic ROOT-A partition anchor. Boot arguments are
changed, so this **does not meet the normal installed-system boot gate**.

## Packet provenance

At original kernel revision `ca5ac6161115`,
[`virtgpu_kms.c`](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/drivers/gpu/drm/virtio/virtgpu_kms.c)
calls `virtio_device_ready()` before requesting display information.
[`virtgpu_vq.c`](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/drivers/gpu/drm/virtio/virtgpu_vq.c)
allocates a `virtio_gpu_ctrl_hdr` request and a
`virtio_gpu_resp_display_info` response. The original
[`virtio_gpu.h`](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/include/uapi/linux/virtio_gpu.h)
defines GET_DISPLAY_INFO as `0x0100`, the control header as 24 bytes, and the
display response as that header plus 16 entries of 24 bytes: 408 total. The
original guest's request/response sizes agree with these definitions. All
decoded source hashes are retained in the manifest.

These sizes do not define a connected monitor or justify a fabricated display
response. The next device implementation must derive responses from actual
scanout state and implement 2D resource backing, transfer, flush and presentation
with real memory effects. Unsupported commands must continue to stop explicitly.

## Normal startup remains a separate issue

A read-only invocation of original `/usr/bin/crosid -v` sees SMBIOS SKU
1518796801 and FRID `Google_Gumboz`. Its first packaged identity requires
`google_eve` and reports a mismatch. It also checks a customization ID. This
is direct evidence of an incompatible identity entry, not proof that changing
one string would make a coherent Eve platform or repair all startup failures.
The output captured in that run is incomplete; no crosid exit status was
observed. Do not invent a matching SKU, VPD or firmware version.

The failed Eve installation and original startup failures documented in
[the TPM investigation](eve-tpm-polling.md) remain unresolved. The diagnostic
module path lets GPU command development proceed independently while a proper
Eve-compatible identity/firmware contract is investigated.

## Reproduction and regression

```powershell
python vmm/tests/test_eve_virtio_driver.py
```

This test requires the preserved original image and installed kernel, verifies
their hashes before and after, and runs the diagnostic above. It requires the
specific driver, queue and first-command observations and rejects a panic,
deadline-only result, missing PCI interrupt route or normal-init claim. It is
included in `vmm/test-windows.ps1`. When GPU commands become supported, replace
the expected stop with stronger actual response/driver evidence rather than
silently dropping the integration assertion.

Validation: the focused regression passed, then the full native Windows suite
passed with process exit 0, companion `.exit` 0 and the final success marker in
`logs/native-suite-eve-driver.log`. Both freshly generated Gumboz installed-boot
logs retain original init, dm-verity, TPM readiness and serial login. The suite
also retains the explicit STRAP0 and ASF01 stops. Suite/baseline log hashes are
recorded in the manifest. No emulator device implementation changed in this
checkpoint, and no guest artifact was modified.
