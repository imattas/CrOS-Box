# VirtIO 2D control commands and original Eve DRM initialization

This records the initial control milestone. The subsequent opt-in
[Windows presenter](windows-scanout.md) displays original modetest pixels;
the historical headless observations below retain their original scope.

`--virtio-gpu-2d` connects the 2D resource core to the native Windows WHP PCI
transport. It is an experimental opt-in mode. `--virtio-gpu-probe` retains the
previous first-command stop and is mutually exclusive with the 2D mode.
The default Gumboz path and AMD GPU/firmware stops remain unchanged.

## Completion ordering

The new `virtio_split_finish_apply()` operation validates the response capacity,
host buffer, avail flags, every response DMA destination, used slot and used
index before invoking a device callback. The callback must fail without effects
or finish its operation synchronously. After success, response bytes and used
metadata are copied without further fallible operations; used.idx is published
last. Common/PCI layers then latch ISR and update INTx.

The owner holds guest execution, RAM, transport and DMA-policy serialization
through the entire operation. The callback cannot mutate guest RAM, response
storage or transport state, or reenter queue operations. Pure backing-DMA policy
queries are allowed. This contract is necessary for the preflight guarantee;
it is not a claim about arbitrary concurrent callers or multiple running VPs.

Failure before or inside the callback preserves the pending command, guest
completion memory and interrupt state. A successful operation cannot later fail
publication and accidentally be applied again on retry. Existing ordinary
finish functions delegate to the same path with no callback.

Backing DMA now has an explicit PCI entry point that requires bus mastering,
DRIVER_OK, valid RAM bounds and the owner policy, and excludes metadata of both
enabled queues. The resource core uses this policy on attachment and again on
each transfer. Queue configuration changes cannot silently turn backing DMA
into access to another queue's metadata.

## Control packet scope

The decoder accepts only control queue zero, zero context/padding, and the
basic fence flag. It requires exact packet sizes and validates attachment
entry counts and padding before reaching the core.

| Command | Request bytes | Actual operation |
| --- | ---: | --- |
| GET_DISPLAY_INFO `0x100` | 24 | Return configured software-output geometry |
| GET_EDID `0x10a` | 32 | Return the negotiated virtual-output EDID block |
| RESOURCE_CREATE_2D `0x101` | 40 | Allocate bounded resource storage |
| RESOURCE_UNREF `0x102` | 32 | Release storage/backing and disable its scanout |
| SET_SCANOUT `0x103` | 48 | Select and snapshot a resource rectangle, or disable |
| RESOURCE_FLUSH `0x104` | 48 | Copy intersecting resource pixels into scanout storage |
| TRANSFER_TO_HOST_2D `0x105` | 56 | Gather backing RAM into resource pixels atomically |
| RESOURCE_ATTACH_BACKING `0x106` | 32 + 16 per entry | Validate and retain the scatter/gather list |
| RESOURCE_DETACH_BACKING `0x107` | 32 | Release backing while retaining resource pixels |

Display-info responses are 408 bytes and EDID responses are 1056 bytes; other
implemented successes return the 24-byte NODATA header. A requested fence flag/token is echoed only after the
corresponding operation succeeds. No completion is fabricated for a failed
allocation, invalid resource, blocked DMA, malformed request or unsupported
command. These currently stop explicitly rather than producing protocol error
responses; error-response conformance remains incomplete.

The WHP owner drains all available commands for each queue notification, rather
than assuming one notification means one command. Reset quiesces execution,
releases resource state and resets the transport together. Whole-platform
reboot with VirtIO attached remains an explicit unsupported operation.

The configured endpoint is a **virtual software output** with a preferred
1024x768 mode and one scanout. Its mode comes from the owner configuration,
not guessed physical Chromebook or Windows-monitor data. It has real host
resource/scanout storage but **no Windows presenter yet**. This does not claim
visible pixels, a physical connector, hotplug, VirGL,
blob resources, context handling, or full GPU protocol conformance.

## Virtual-output EDID and original-driver integration

`virtio_gpu_edid.c` builds a deterministic 128-byte EDID for this explicitly
virtual 1024x768 output. The block uses the standard EDID header, a digital
display descriptor, a 1024x768@60 standard timing, a 65 MHz detailed timing,
the `CrOS-Box Vir` monitor-name descriptor, and a valid checksum. In the
18-byte EDID descriptor, the 13-byte text field holds 12 ASCII name bytes plus
the required LF terminator; the following descriptor slot is marked unused.
The component test checks the bounded text and terminator, following-slot tag,
identity, timing fields, checksum and byte-for-byte repeatability.

The GPU now advertises only the documented `VIRTIO_GPU_F_EDID` optional feature
in addition to VERSION_1. After the original guest negotiates it, command
`0x010a` (`GET_EDID`) requires the 32-byte request with scanout 0 and publishes
the 1056-byte `virtio_gpu_resp_edid` response through the existing DMA and used
ring transaction. The 128-byte block is copied at the response's `edid` field;
the response `size` is 128. Invalid scanouts, padding, missing negotiation or
blocked response DMA still reject without completion.

The unchanged original Eve VirtIO module now exercises this path in the opt-in
2D diagnostic. The trace records `VirtIO GPU completed queue=0 opcode=0x10a`
and no longer reports an invalid EDID. This proves guest integration of EDID
transport and parsing, not browser rendering or graphical login.

## Original guest result

The original Eve installed kernel, read-only original ROOT-A and packaged GPU
module were run through the existing diagnostic shell/module-loader path. No
Google binary, kernel, module, root content, or firmware was modified. The
regression verifies original image and kernel hashes before and after execution.
It observed:

* A completed GET_DISPLAY_INFO command and ISR read with value 1.
* Original `/proc/interrupts`: IRQ 10, count greater than zero, handler `virtio0`.
* `[drm] Initialized virtio_gpu 0.1.0 0 for virtio0 on minor 0`.
* Original `modprobe` exit 0.
* `/dev/dri/card0`, `/dev/dri/renderD128`, and `card0-Virtual-1` in sysfs.

The initial module-only probe reported connector status `unknown`. A subsequent
query using original `/usr/bin/modetest -M virtio_gpu -c` reported `Virtual-1`
connected, a preferred 1024x768 mode, and exit 0. The regression now selects the
connected connector ID from that original utility's output and runs its
1024x768 modeset. A newline supplied to modetest's normal stdin wait allows it
to finish and release its resources. The original utility reports
`setting mode 1024x768-59.95Hz`, returns 0, and the trace records all eight
implemented commands, including create, attach, transfer, scanout, flush,
detach and unref. The guest IRQ-10 counter reaches 13 in the retained run.

This establishes original VirtIO driver initialization, DRM node creation and
an original-userspace modeset/resource lifecycle in a diagnostic boot. It
replaces the previous unsupported-command boundary for the opt-in 2D mode only.
It does **not** establish visible pixels: the host scanout storage has no Windows
presenter, and modetest releases its buffers on exit. No ChromeOS UI or browser
rendering is inferred from this utility test.

It does not establish normal `/sbin/init` startup, completed installation,
graphical login, authentication or genuine firmware boot. Eve's firmware
finalization and board-identity/startup issues remain as previously recorded.

The first expanded diagnostic attempted to write the entire `/proc/interrupts`
file to `/dev/kmsg`; the guest returned a write error and the required IRQ
assertion failed. Filtering the original file with original `grep virtio`
keeps the output bounded. The revised test requires the real IRQ count and
rejects write errors. The diagnostic also uses `printk.devkmsg=on` so userspace
evidence is not silently lost to the kernel-message rate limit.

## Source evidence and validation

Packet layouts, opcodes and fence fields follow the original Eve kernel
`ca5ac6161115` `include/uapi/linux/virtio_gpu.h` and `virtgpu_vq.c` already pinned
in [the 2D core evidence](virtio-2d-core-evidence.json).
[VirtIO 1.2 section 5.7](https://docs.oasis-open.org/virtio/virtio/v1.2/virtio-v1.2.html)
defines the control responses and requires fenced work to finish before its
command is returned. The pinned driver establishes actual usage; host tests
do not substitute for the original guest observations above.

`test_virtio_gpu_control.c` exercises real descriptor/response/used-ring memory,
resource lifecycle, fragmented backing, actual pixel copies, display-info
encoding, fencing and INTx. Its interrupt callback checks that a fenced
transfer's pixels and token are already visible. It tests response/used-index
DMA failures, bus-master gating, both queues' protected metadata, short response
buffers, bad contexts/flags/lengths and unsupported commands. Split-queue tests
separately check that a denied preflight never invokes apply and a failed apply
never publishes completion.

Four compiling mutations were rejected: apply-before-preflight, bypassing bus
master, skipping the second queue's metadata, and returning the wrong fence
token. Clang static analysis produced no diagnostics for the four changed
transport/control source files. `test_eve_virtio_2d.py` checks CLI scope and
the original-driver and modetest observations; the earlier stop-only test remains enabled.
Exact commands, hashes and validation results are retained in the
[integration manifest](virtio-control-evidence.json).

The complete native Windows regression suite passed after the device changes
(`logs/native-suite-virtio-control.log`, exit 0 and the final success marker).
Both original Gumboz serial-login paths retained dm-verity, original init and
TPM readiness. The later test expansion covering original modetest was then
run independently: both tests passed in 30.121 seconds. No device code changed
between those runs. The explicit STRAP0 and ASF01 stops remain preserved.

## Next engineering milestone

Add a Windows presenter consuming the frame pixels while original userspace
keeps its scanout active, then exercise original frecon/ChromeOS UI and observe
its further modeset, rendering and cursor requests. Keep missing operations
explicit. Resolve normal Eve board identity/startup in parallel with that
device work; the diagnostic shell must not become the production boot path.
