# CrOS-Box

An independent, experimental ChromeOS-focused virtual machine monitor. The primary
target is **native Windows x64**, using Windows Hypervisor Platform (WHP).
The Windows executable needs no Linux installation or WSL. The runtime does not invoke
QEMU, VirtualBox or Brunch. This is an early hardware implementation, **not yet
a usable ChromeOS desktop**.

Hardware targets have separate evidence and acceptance gates:

Development priority: **Gumboz on Windows WHP is the installed-system baseline**.
Preserve its original serial login. Graphics development now targets the
original Eve image's VirtIO GPU driver; the opt-in 2D diagnostic creates DRM
nodes and presents original modetest color bars with `--display`; graphical login
remains incomplete. See the [Windows scanout evidence](../docs/windows-scanout.md) and the
[control integration evidence](../docs/virtio-control-integration.md).
The opt-in [Eve-userspace profile](../docs/eve-userspace-profile.md) uses the
attached original AP ROM's actual RO identity and 2 GiB RAM. Original init now
loads the GPU driver automatically; normal graphical login remains incomplete.
The opt-in [PS/2 keyboard](../docs/ps2-keyboard.md), enabled with `--ps2-keyboard`
and explicit `i8042.noaux`, forwards supported Windows keys through original
atkbd/evdev. It requires `--display`; full keyboard coverage remains incomplete.
The opt-in [generic PS/2 mouse](../docs/ps2-mouse.md) adds `--ps2-mouse` with
`psmouse.proto=bare` instead of `i8042.noaux`. Original Eve psmouse/evdev receives
Windows movement and button events through AUX/IRQ12. This diagnostic does not
demonstrate Chrome pointer handling or graphical login.
**Link is an independent software-CPU research track**;
Intel-hosted WHP is not an available dependency, and changing the AMD host's
reported vendor is not the Link execution strategy. Establish a coherent Intel
06_3Ah CPU through architectural tests before another Link guest-boot attempt.

Shared memory/DMA, PCI/interrupt, storage and lifecycle components should remain
independent of CPU execution backends. Board profiles own CPU/chipset/device
consistency. This is the architectural direction, not a claim that a complete
shared interface or selectable Link machine already exists.

| Target | Storage and platform work | Guest evidence |
| --- | --- | --- |
| Gumboz / AMD | Attached NVMe, AMD chipset and Cr50 development models | Original installed kernel, dm-verity and serial login; graphics and original firmware remain blocked |
| Eve image / VirtIO diagnostic | Experimental shared virtual platform, NVMe and opt-in VirtIO 2D; not a complete physical Eve profile | Original driver initializes, handles IRQ and creates DRM nodes; original modetest modesets and exercises 2D resources under diagnostic init; visible modetest color bars with `--display`; normal startup and graphical login incomplete |
| Link / Intel | Unattached AHCI/SATA components, including command decoding, DMA, reset control, D2H reception, interrupt tiers and PCH port state | No original Link kernel boot or disk discovery yet |

Link's eventual integration gate is its original kernel discovering the virtual SATA disk, then
mounting the original verified root and starting userspace. See the
[AHCI integration contract](../docs/link-ahci-boot-contract.md) and
[Link evidence](../docs/link-profile-feasibility.md). Shared memory and storage
helpers do not establish shared board identity: Gumboz ACPI, TPM, chipset and GPU
behavior must not be silently reused as Link hardware. No selectable, complete
Link machine profile is currently attached to WHP.
An [original Link loader probe](../docs/link-loader-probe.md) on the existing
harness now passes decompression and kernel entry; it has not shown PCI/AHCI
enumeration or a root mount.
The [live CPU identity audit](../docs/link-cpu-identity.md) confirms that this
diagnostic exposes `AuthenticAMD` to the original Link kernel, which selects
its AMD initialization path and reads HWCR. It is not an attached Intel Link
profile; implementing AMD HWCR is not the prescribed fix for Intel Link.

The permanent Windows suite includes `test_installed_boot.py` and
`test_fresh_installed.py`. Their serial-login checks require original init,
dm-verity, TPM readiness and reuse of persistent encrypted-stateful state.
GPU-probe stop checks are separate and cannot stand in for that working boot.

Active development milestone: boot the original installed ChromeOS kernel under
WHP, initialize a supported DRM/KMS device, and reach Google's original graphical
login without changing guest software. See the [desktop milestone](../docs/desktop-milestone.md)
for acceptance gates and source-backed dependencies. Original firmware remains
blocked at the unsupported ASF write to `0xFED80901`; its three regression tests
remain required. Cold/resume instruction counts are not comparable measures of
firmware completion; the next firmware milestone is a genuine stage transition.

Current verified Windows milestone: KERN-A extracted from the installation target
mounts the copied ROOT-A through its original dm-verity configuration and starts
Google's `/sbin/init`. With persistent TPM state attached, startup reports `TPM ready`,
starts services, and reaches a serial login prompt. The graphical UI exits;
there is no working desktop yet. Without TPM attachment, startup still reboots.
The observed reset request now recreates virtual hardware and repeats the
diagnostic direct boot within the same time limit; persistent VM state survives.
See [reset lifecycle](../docs/reset-lifecycle.md) for its scope and tests.
The original installer has also completed on a separate freshly created disk;
its original installed kernel/root reach serial login with newly created and then
reused software TPM state. See [fresh installation evidence](../docs/fresh-installation.md).
This does not yet demonstrate firmware-selected boot or a graphical desktop.
Both installed kernel partitions and both root partitions match their original
recovery-image source partitions byte-for-byte. This is a diagnostic direct boot;
the original post-install retry now succeeds and enables KERN-A in GPT, but normal
firmware-selected boot remains incomplete. See [post-install evidence](../docs/postinstall-retry.md).
Host-side unit and real WHP integration tests
verify these behaviors. The recovery image is opened read-only.

The permanent regression suite requires the preserved recovery/AP images and
installation target with its matching `.tpm-v2` state; missing artifacts fail the run. It checks original-kernel
boot, installed partition hashes and dm-verity, NVRAM request persistence, flash
read/write/protection persistence, and stock Cr50 identity/readiness exchanges.
The attached reference engine initializes through the stock driver; original
`tpmc` version, self-test, and random commands pass. Full Cr50 compatibility is incomplete.
See [TPM discovery evidence](../docs/tpm-discovery.md).
Original guest `futility` and a native Windows harness now verify the AP-to-kernel
signature chain and reject altered copies. These are offline regression checks;
the VM boot path does not yet enforce them. See [signature evidence](../docs/signature-verification.md).
The diagnostic `--picasso-bootblock` path now executes the original Gumboz x86
bootblock at its PSP-directed DRAM reset entry. It reads TOP_MEM from the VM's RAM
map, then faults on an AMD fixed-MTRR write. This is not PSP execution or a
complete firmware boot. See [firmware-entry evidence](../docs/picasso-firmware-entry.md).
The original Chrome log now identifies the UI failure as an inability to open a
primary graphics device; `/dev/dri` is absent. Stock driver inventory and unchanged
AMD option-ROM extraction are recorded in [graphics evidence](../docs/graphics-discovery.md).

An opt-in `--gpu-probe` now exposes an experimental partial AMD PCI function to
the original installed kernel. Its stock AMDGPU driver enters Raven initialization,
maps BAR5, and stops at the explicitly unsupported NBIO strap read `0xD10034BC`.
This diagnostic is not an exact Gumboz GPU profile; it does not reach DRM device
registration, root mounting, or graphical login. Normal boot remains unaffected.

## Windows build and test

Prepare the pinned TPM/OpenSSL libraries using [the native dependency recipe](../docs/tpm-engine-build.md).
From PowerShell in the repository root, with LLVM-MinGW `clang`, Python, and the
workspace CMake/Ninja tools installed:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/test-windows.ps1
.\build\cros-box.exe --probe
.\scripts\Start-CrOS-Box.ps1 -RunSeconds 30
```

Windows Hypervisor Platform and hardware virtualization must be available.
They are already available on the development PC. No reboot or host feature
change is performed by these scripts. The normal launcher writes to the
separate installed-system target as ChromeOS starts; `-RecoveryDiagnostic`
uses the preserved recovery image read-only. Both run for a bounded time and
show a serial console, not a graphical desktop.
`Start-CrOS-Box.ps1` now defaults to the installed Zork Beta 16883.23 image,
using its original installed kernel and dm-verity configuration. It runs the
host-side pinned vboot/GPT selector first; this is not firmware-executed
Verified Boot. Pass `-RecoveryDiagnostic` to run the older 16805.36 recovery
image read-only.
`--run-seconds` accepts 1 through 86400; the default executable runtime is 5 seconds.
Use `--tpm-create NEW_FILE` for explicit first TPM creation, or `--tpm-state FILE`
to reopen its persistent state. The diagnostic installed-system runner is
`python tools/boot_installed_tpm.py --seconds 20`. See
[TPM storage and lifecycle](../docs/tpm-state.md) before changing state files.
That runner enables `--tpm-os-handoff`, which executes real TPM startup and
platform-hierarchy disable commands required by original userspace. It is a
[diagnostic host-side handoff](../docs/tpm-os-handoff.md), not firmware execution.

The Windows backend includes WHP vCPU/RAM/local APIC, custom dual 8259 PIC,
basic PIT channels, CMOS clock, UART and the shared NVMe device. PIC priority,
cascading, IRQ windows and waking a halted processor are handled explicitly.
Legacy device models remain incomplete (for example PIT read-back and PIC
rotating priorities are not implemented, and interleaved PIT count-latch/reload
operations are not supported correctly). Kernel boot is direct bzImage loading;
this does not yet reproduce Chromebook firmware verified boot.

SMBIOS 2.8 and ACPI tables now expose a clearly labeled Gumboz development
profile: PCI resource windows/IRQ routing, a PM timer, and the ChromeOS
`GOOG0016` device. The untouched guest's `crosid` selects configuration 230 and
manifest `gumboz`. This is board-configuration compatibility, not certified
Chromebook identity. VDAT describes the development loader and VBNV implements
the board-specific CMOS layout. Signature enforcement, suspend and shutdown
firmware behavior are not implemented.

`--serial-stdin` optionally forwards console keystrokes or a pipe to the guest
UART. The integration test uses the unmodified recovery kernel's `/bin/sh`
with `rdinit=/bin/sh` to read the firmware sysfs values and run the original
`crosid` from the original image mounted read-only. No diagnostic guest files
are installed or patched.

Evidence: `logs/cros-box-windows-kernel.log`. The integration test requires root
mount and actual userspace output; kernel banners alone do not pass.
For a fresh checkout, provision the original images and create `logs/` before
running integration tests. WHP system DLLs are required at process load time;
a missing DLL is reported by Windows before the program's capability check.

## Separate writable installation target

`--disk IMAGE` remains read-only. `--target IMAGE` attaches an additional writable
NVMe controller at PCI slot 2, using a distinct MMIO BAR and IRQ 13. It opens an
existing regular file exclusively and refuses aliases of the open recovery disk.
Writes validate every PRP/LBA before reaching the host file and persist before
reporting completion. Physical host disks are not supported.

Create a new sparse disk without overwriting any existing file:

```powershell
python tools/create_disk.py images/new-target.img --gib 64
```

The experimental installer runner executes Google's original installer inside
the recovery guest. **It repartitions the specified virtual target:**

```powershell
python tools/install_guest.py --target images/new-target.img
```

The initial run created GPT/STATE and copied the OS, but rolled back GPT boot
settings after firmware probing failed. With virtual SPI attached, a later retry
of Google's original post-install stage returned zero and enabled KERN-A in GPT.
The preserved target now has completed post-install metadata; firmware-selected
boot is still unimplemented. The runner above does not yet attach flash, so a fresh
end-to-end installation is not established. See [retry details and logs](../docs/postinstall-retry.md).
Read-only partition validation and extraction are reproducible with
`python tools/inspect_installed.py`.

Additional tests: `python tests/test_create_disk.py`. The Windows integration
suite checks guest writes persist on a temporary target while a write attempt
leaves a separate read-only source byte-for-byte unchanged.

## Earlier Linux development backend

From Ubuntu/WSL in this directory:

```sh
make all test
make integration
./build/cros-vmm --self-test
./build/cros-vmm --kernel ../images/stock-vmlinuz \
  --disk ../images/chromeos_16805.36.0_zork_recovery_stable-channel_ZorkMPKeys-v15.bin \
  --run-seconds 30
```

Requires Linux x86-64, GCC or Clang, Make, KVM access and Python 3 for integration
tests. Integration tests requiring Google's recovery image explicitly skip if
it is not present. Kernel/device output goes to stdout; VMM diagnostics go to
stderr. Ctrl+C and the execution time limit stop the VM and release its RAM.

## Implemented

- Native Windows WHP backend; retained KVM development backend.
- Linux protected-mode boot protocol, E820 map and validated kernel loading.
- Serial console, minimal RTC, PCI configuration mechanism #1.
- Custom NVMe controller: admin queue, one I/O queue pair, identify, bounded PRP
  DMA, namespace reads, completion phase bits, legacy INTx, write rejection.
- Guest address/length validation and tests with malformed DMA and commands.

## Not yet implemented

Chromebook firmware boot, TPM/EC/VPD and remaining ACPI platform devices,
networking, input and graphics. The stock zork image has AMD graphics drivers,
not VirtIO graphics support. A valid stock desktop needs an actual supported
device model; spoofed PCI IDs do not implement a GPU. No production verified
boot chain, Google security-chip behavior or hardware attestation is claimed.

VDAT and the board-specific CMOS VBNV interface now support the original
crossystem utility. `--nvram STATE_FILE` persists CMOS across VM launches;
the installer uses a `.nvram` sidecar beside the target. TPM-clear requests
remain pending because firmware clear-request processing is not implemented.
Explicit TPM2_Clear is tested independently against real persistent engine state. See
[firmware-contract.md](../docs/firmware-contract.md) for exact board evidence,
tests and separate security claims. There is no passing desktop test.

## Layout

- `src/main.c`: KVM lifecycle, CPU setup and initial device bus.
- `src/windows.c`: native WHP lifecycle, Windows file access and device bus.
- `src/legacy.c`: userspace PIC/PIT devices needed by the Windows backend.
- `src/firmware.c`: SMBIOS/ACPI tables; `tools/generate_dsdt.py` produces the
  checked-in `include/dsdt.h` AML namespace.
- `src/boot.c`: bounds checking and stock kernel loader.
- `src/nvme.c`: PCI-visible NVMe device and DMA.
- `src/amd_spi.c`, `src/spi_nor.c`: SPI100/NOR cores with read-only and persistent VM-state attachments;
  see [SPI flash status](../docs/spi-flash.md).
- `src/dw_i2c.c`: DesignWare master transport at the board's I2C3 MMIO/IRQ;
  original driver binding and Cr50 transport discovery pass.
  See [TPM discovery](../docs/tpm-discovery.md).
- `src/amd_gpio.c`: separate AMD input/interrupt model used by the board's GPIO
  driver; [controller/device boundaries](../docs/device-boundaries.md).
- `src/cr50.c`, `src/cr50_i2c.c`: separate, board-attached register/slave
  layers with an injected engine interface; [transport scope](../docs/cr50-transport.md).
- `tests/`: protocol/boundary tests and real guest execution checks.
- `../logs/cros-box-stock-boot.log`: captured integration boot evidence.
- `../sources.json`: original recovery source and recorded checksums.

Protocol references: [Linux KVM API](https://docs.kernel.org/virt/kvm/api.html),
[Windows Hypervisor Platform](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/hypervisor-platform),
[Linux x86 boot protocol](https://docs.kernel.org/arch/x86/boot.html), and
[Linux NVMe definitions](https://github.com/torvalds/linux/blob/v6.6/include/linux/nvme.h).
The separate parent `scripts/` and Brunch artifacts belong to the earlier,
superseded QEMU experiment and are not used by CrOS-Box.
