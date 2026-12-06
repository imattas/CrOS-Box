# Nautilus unchanged-kernel Kaby Lake probe

## Result

The original Nautilus 15886.44.0 KERN-B kernel reaches CrOS-Box's experimental
Kaby Lake i915 profile under WHP. The guest recognizes PCI `8086:591e` as a
virtual Intel GVT-g device, then reads `GEN8_FUSE2` at BAR0+`0x9120` (GPA
`0xd0009120`). The access remains an explicit stop because a Nautilus/Poppy
matched value has not been established. No fabricated value is returned.

The probe issued zero NVMe commands and did not mount ROOT-B. This is a narrow
guest-integration result, not a complete Nautilus profile: CrOS-Box still
advertises Gumboz SMBIOS identity, and the experimental GVT-g device is not
established as the physical Nautilus GPU. No DRM device, frecon scanout, or
login was demonstrated. The current evidence ledger is
[boards/nautilus/board.json](../boards/nautilus/board.json); it records the
known AP `RO_FRID` and the model config's `Poppy` platform name, standard SKU
0, and no-SKU fallback. The runtime DMI-name match and whether this profile
should expose a SKU remain unresolved, so the VMM continues to use its current
identity rather than guessing a replacement.

## Image and signature evidence

The recovery image is the official Google 15886.44.0 stable Nautilus image.
Hashes identify the exact input artifacts:

| Artifact | SHA-256 |
| --- | --- |
| Recovery image | `f23bbe10beda6f3de3d35adef15e7e24ae7d13fdabad8e324873091baa9facd1` |
| Extracted AP firmware updater | `ab6ca856dd2ad53cd7681c7d52f3860b0cbf0e1c9389f7e464b40c42c4cdc549` |
| KERN-A partition | `2db70a7d3ff33e68710c76bffbde07c353e0b8685b8329face18236d276404ee` |
| KERN-B partition | `e3547ddc4e4e9170494785c956f6c24d57d93f392ff42d08be8e9a07767d4110` |
| Extracted KERN-B kernel | `fe46aaf8168d338738fb6e6f3e02429aa4b9586db25f669ae0bd1de15bb180e6` |
| Explicit-stop serial log | `ed63c6628f9e2f34d06580947361b8ff2674c3f2e65130de2070bc41c0c3ee69` |

The KERN-A recovery signature passed against the AP updater's GBB recovery
key. Offline verification also validated the AP root key → `VBLOCK_A` →
`FW_MAIN_A` → KERN-B chain, and KERN-A's signed `kern_b_hash` matched the
KERN-B partition hash. These are host-side cryptographic checks only: firmware
was not executed, and this does not demonstrate firmware authenticity,
verified-boot state transitions, rollback handling, or a mounted root.

## Guest run

The run used the original KERN-B command line with `%U` replaced by KERN-B's
own GPT GUID. Serial capture options were added; the recovery image was
read-only, and no writable installation target was attached. The guest
reported Linux `5.4.275-22664-gca5ac6161115` and logged:

```text
i915 0000:00:02.0: [drm] Virtual GPU for Intel GVT-g detected.
KBL GPU MMIO read GPA=0xd0009120 size=4 value=0x0 unsupported
NVMe: 0 commands, 0 reads
```

The `0x0` in the diagnostic is the host logger's placeholder in an
unsupported-access message; it is not a value returned to the guest. No
Eve-inferred fuse override was used for this Nautilus result.

## Separate VirtIO-GPU boot attempt

A second read-only run detached the KBL profile and attached CrOS-Box's
VirtIO-GPU 2D device at `00:03.0` (`1af4:1050`). The guest enumerated it and
initialized `virtio-pci`, but the run did not reach a usable root filesystem.
The recovery image's KERN-B command line selects ROOT-B, while the recovery
image contains only a 4096-sector (2 MiB) ROOT-B placeholder. The kernel
reported:

```text
virtio-pci 0000:00:03.0: enabling device (0000 -> 0002)
device-mapper: table: 254:0: verity: Hash device is too small
Waiting for root device /dev/dm-0...
NVMe: 74 commands, 66 reads
```

No `virtio_gpu` driver initialization, DRM device, frecon monitor detection,
scanout, or login was observed. The unchanged ROOT-A package inventory lists
`virtio-gpu.ko`, `i915.ko`, and an Iris DRI renderer, but those files cannot be
used by a boot that never mounts its selected root. This run therefore
identifies a guest-image/install-state prerequisite; it does not validate the
VirtIO 2D path with the Nautilus driver.

The original KERN-B parameters and ROOT-B selection were preserved. We did not
redirect the guest to ROOT-A or enlarge/change the recovery image. The recovery
image remained read-only, with no writable target attached. Serial log
SHA-256: `f71cfbad5fb476ecbc94823e4db7987626d81d94835323f41388846f0d752bd5`.

## Recovery-bound ROOT-A diagnostic

The recovery binding report confirms that recovery KERN-B's signed verity
table can resolve from the KERN-A GUID to ROOT-A. A separate direct-loader run
used that documented pairing, left the Google kernel and root bytes unchanged,
and attached VirtIO-GPU 2D. The kernel mounted verified ROOT-A and ran original
`/sbin/init`. This is a recovery-bound diagnostic invocation, not firmware
selection or a normal installed-slot boot.

ChromeOS attempted STATE writes against the read-only recovery source, logged
filesystem I/O errors and `chromeos-boot-alert: self_repair`, then stopped
making visible progress at the captured time limit. The 50-second trace had no
`virtio_gpu` probe, DRM device, frecon connector, scanout, or login messages.
It therefore confirms init and verified ROOT-A mounting only. Log SHA-256:
`dc03722fdc5477b23dee2ab8897689881b7426dd61711fee2e2bf8c8d01694ee`.

An attempt to run Google's installer against a new sparse 64 GiB target did
not reach the installer. Nautilus KERN-A's direct shell boot did not provide a
usable shell; a follow-up diagnostic with KERN-B and `init=/bin/sh` mounted
ROOT-A but the shell exited as PID 1 and the kernel panicked. The installer
script was not executed, and the target remained byte-for-byte sparse/zero
content. The current local installer helper is Zork-specific, so this result
does not establish a Nautilus installation. Diagnostic log SHA-256:
`17991575d8c36c99b51ae6ef50e7d0173f972515795e6977f63d6c4d3dea1bdc`.

## Packaging opportunity and next boundary

The same ROOT-A package inventory lists `i915.ko` and `virtio-gpu.ko` as
modules, and the ROOT-A filesystem includes an Iris DRI renderer. Public
ChromiumOS board-overlay metadata also enables `crosvm-gpu` and `virtio_gpu`
for Nautilus. This makes a separate VirtIO-GPU boot experiment worth
investigating, but it does not prove that the module loads before `frecon`,
that the renderer stack is complete for this kernel, or that the VMM's VirtIO
profile is compatible. The first prerequisite is an installed Nautilus disk
with a complete, signature/root-hash-consistent selected slot. Do not mix that
path with the Kaby Lake explicit-stop result.

Sources: [Nautilus ChromiumOS board overlay](https://chromium.googlesource.com/chromiumos/overlays/board-overlays/+/a4c5fef0c0d98f02ce343f2b43cdbaac9684b2c3/overlay-nautilus/profiles/base/make.defaults)
and [official ChromeOS device list](https://www.chromium.org/chromium-os/developer-information-for-chrome-os-devices/).

## Expanded same-board ROOT-B diagnostic

To test beyond the recovery image's 2 MiB ROOT-B placeholder without changing
guest software, a separate 64 GiB sparse diagnostic disk was created. Its
KERN-A, KERN-B, and ROOT-A partitions were copied from the preserved Nautilus
recovery image. ROOT-B was filled with a byte-for-byte copy of that same-board
ROOT-A. KERN-B and both root partitions hash-verified against their source
partitions. The disk has a newly formatted writable ext4 STATE partition.
The recovery image was attached read-only as the source device; the diagnostic
disk was the separate writable target. The ChromeOS installer was not run,
firmware was not executed, and there was no firmware slot selection.

The direct loader used the original extracted KERN-B and its original signed
command line, with `%U` substituted by the target disk's KERN-B GUID. It kept
`init=/sbin/init`, added serial logging and the VMM's required PS/2 setting,
and enabled the experimental VirtIO GPU 2D device. Observed results:

* Original dm-verity initialized and mounted the copied ROOT-B successfully.
* The original `/sbin/init` started.
* ChromeOS mounted target STATE as `nvme1n1p1`; the VMM recorded 7,334 target
  writes during the 90-second run, confirming the writable state path was
  exercised.
* The guest enumerated VirtIO PCI `1af4:1050` and enabled `virtio-pci`.
* No `virtio_gpu` initialization, DRM device, frecon connector/scanout, or
  graphical login appeared. ChromeOS logged that `.developer_mode` was absent
  on the fresh STATE volume and emitted `chromeos-boot-alert: enter_dev`.
* The run stopped at its configured time limit without a kernel panic. This
  does not establish normal Verified Boot or production-mode login.

The packaged module is not missing: ROOT-A contains
`/lib/modules/5.4.275-22664-gca5ac6161115/kernel/drivers/gpu/drm/virtio/virtio-gpu.ko`.
Its ELF metadata reports matching `vermagic` `5.4.275-22664-gca5ac6161115 SMP
preempt mod_unload`, alias `virtio:d00000010v*`, and dependencies
`virtio_dma_buf,ttm`. The original `/lib/udev/rules.d/80-drivers.rules` includes
a generic modalias-to-kmod rule. The separate ChromiumOS
`/etc/init/udev-trigger-early.conf`
explicitly replays PCI devices only with class `0x030000`; the guest identified
CrOS-Box's VirtIO display as class `0x038000`. That makes it ineligible for
this particular early PCI replay. It does not by itself prove why the later
generic udev trigger did not load the module during the captured run. ROOT-A's
renderer inventory also contains `iris_dri.so` but no `virtio_gpu_dri.so`, so
the existence of the kernel DRM module alone would not establish Chrome's
hardware renderer compatibility.

This moved the earlier Nautilus boundary past the undersized recovery ROOT-B:
a same-board ROOT-B and writable STATE brought the original kernel through
verity into PID 1. That earlier run did not demonstrate that frecon starts.
The later unchanged `/sbin/init` run below reached frecon, but remained
headless; there is still no graphical progress to claim.

Diagnostic log SHA-256:
`b9281fe425eca73b24a66fd7c077fbacfb525f2fb5afb2a79f077d9b3f61859f`.
Partition hashes: KERN-A
`2db70a7d3ff33e68710c76bffbde07c353e0b8685b8329face18236d276404ee`, KERN-B
`e3547ddc4e4e9170494785c956f6c24d57d93f392ff42d08be8e9a07767d4110`, ROOT-A
and ROOT-B `9fac7b645bdcd769e0124e7ab929a5dde24aae19e288ceb391b3ed0706824d88`.
The target KERN-B GUID was
`e0fbb103-c8c4-438d-9b83-c6fcd6da235a`; its following ROOT-B GUID was
`ec2a2cf0-44e3-4535-8b60-f9f7a2082433`.

Next, investigate why the original Nautilus userspace does not request its
packaged `virtio-gpu.ko` after VirtIO PCI enumeration. Keep the Poppy `GEN8_FUSE2`
stop intact until evidence supports a state transition.

## Opt-in board identity publication

CrOS-Box now has a separate `--nautilus-userspace-profile` identity-only mode.
It accepts the profile only with a read-only AP ROM whose FMAP `RO_FRID` starts
with `Google_Nautilus.`. It publishes the ROM's full FRID through the
ChromeOS-compatible ACPI `GOOG0016` interface, uses SMBIOS product SKU `sku0`,
and creates a minimal 2 GiB PCI root window. This DSDT deliberately omits the
unverified Nautilus EC, TPM, and GPU devices. The profile retains development
FWID and does not execute the supplied AP firmware or perform Verified Boot.

The unchanged Nautilus 5.4.275 KERN-B guest reached ROOT-B under dm-verity and
ran Google's original `crosid -v`. The guest read `SKU=0` from SMBIOS and
`FRID="Google_Nautilus"` from ACPI; its verbose trace printed a match for the
Nautilus FRID and then reached the SKU-0 identity predicate. The test's 60
second shell sleep does not indicate a completed `crosid` call: the standard
regression caps the host run at 30 seconds and `crosid` has not returned by
that point. In an exploratory run with a 90-second host cap, the matching
predicates were followed by the shell's `sleep 60`, so `crosid` returned. The
diagnostic shell then exited as PID 1 and caused the expected `Attempted to
kill init` kernel panic; the emulator honored the resulting reset-port write
and restarted the direct-kernel path. This is a diagnostic-shell lifecycle
artifact, not a Nautilus platform reset contract. The run still did not print
or establish a final crosid config index, nor did it execute
`cros_config_setup`. This remains identity-interface evidence only; it does
not advance the GPU, firmware, or graphical-login milestones. The exploratory
output SHA-256 is
`ca71bbeb409a8b5ae9111d832dd6399af24341621067d88b9dab218e8e59410` (local
artifact `logs/nautilus-identity-extended.log`).

The regression copies the prepared sparse diagnostic target before boot so it
does not write to or require an exclusive handle on the preserved image. It
also checks that a non-Nautilus AP ROM is rejected before guest execution.
Evidence is recorded in `logs/nautilus-identity.json` and
`logs/nautilus-identity.log`.

## Original PID 1 with a synthetic VirtIO display

I also booted the unchanged Nautilus KERN-B with its matching dm-verity ROOT-B
and original `/sbin/init`, using an isolated copy of the prepared STATE target.
The run used the identity-only Nautilus DSDT and the separate experimental
`--virtio-gpu-2d` device at PCI `00:03.0` (`1af4:1050`). ChromeOS enumerated
the PCI device and attached `virtio-pci`, but `frecon` reported that no monitor
was available and continued headless. This does not establish that the
`virtio_gpu` DRM driver bound, that `/dev/dri` exists, or that a renderer works.

The unchanged startup also reported that the isolated stateful partition had
no `.developer_mode` marker and entered developer mode. The target copy
received stateful writes; the preserved source image was not used as the
write target. The 90-second run did not reach graphical login or normal-mode
account sign-in. The GPU remains a synthetic alternative display device, not
a claim about physical Nautilus hardware.

The captured serial/VMM log SHA-256 is
`53d692445250d7e001fe07b297177e3eea425ee782f2dbb2af838f5eeb6cff3d` (local
artifact `logs/nautilus-normal-init-identity.log`).

The paired official recovery ROOT-A provides a stronger component boundary:
`CONFIG_DRM_VIRTIO_GPU=m`, the `virtio_gpu` modalias, `virtio-gpu.ko`, and its
`ttm.ko` and `virtio_dma_buf.ko` dependencies are all present. The module is
not in the embedded initramfs. The early ChromeOS PCI replay selects class
`0x030000`, while this standards-based VirtIO GPU uses class `0x038000`; the
general udev replay is ordered at `starting failsafe`, after the login screen
by the paired ROOT-A job comments. These facts explain why the driver is not
available to early `frecon` without changing guest files or misreporting the
PCI class.

Using an init-shell diagnostic only, `/sbin/modprobe -v virtio_gpu` returned
0 against the original ROOT-B module. The unmodified driver initialized DRM
with one scanout, and original `frecon` selected `virtio_gpu`, created VT1,
and accepted a text write. CrOS-Box presented the resulting 1024x768 frame;
the captured frame contains the diagnostic text on the frecon console. This
proves guest-driver and frecon scanout integration after an explicit manual
load. It does not prove normal startup loads the driver, Chrome uses a
compatible Mesa renderer, or the login UI works.

The focused Windows regression repeats that diagnostic against an isolated
copy of the prepared stateful target, verifies the original guest hashes and
ROOT-B partition remain unchanged, checks the frecon pixels, and keeps the
result separate from normal-boot and graphical-login claims. The captured log
SHA-256 is
`b10e1c1d8d8724f49beb85121990458048f67583e434c60d4a98149d612c2f1d`; the
captured 1024x768 pixels SHA-256 is
`f703349ef531e62346b67187c1e0d902ada81e158c98f35f2ea75ed7b56f5de6`.
The Poppy `GEN8_FUSE2` stop remains unchanged.

## Beta 16883.23 e1000 discovery probe

As a separate current-image NIC check, the official Nautilus Beta 16883.23.0
recovery image was booted read-only with its extracted KERN-B, original signed
dm-verity table bound to ROOT-A, normal `/sbin/init`, and the opt-in CrOS-Box
e1000 function at PCI `00:04.0` (`8086:100e`). ROOT-A mounted successfully
through dm-verity. The kernel enumerated the device, read PCI-X capability
space, enabled and disabled PCI memory decoding during BAR sizing, and reported
BAR0 at `0xd2100000-0xd211ffff`. It made no e1000 MMIO access and no e1000
driver bind/netdev messages appeared during the 30-second run. Startup later
reported `Failed to setup LoadPin verity digests`; it also attempted writes to
the read-only recovery STATE partition. The input image hash was unchanged.

This establishes PCI enumeration and resource discovery only. It does not
establish that this image packages a loadable e1000 module, that the driver
binds, or that the device transmits packets. The exact captured log SHA-256 is
`9b11266e399a034bde3bcc75fa0fe5cfa93393e9bac29182c93de31858ea83c9`; the
recovery image SHA-256 is
`6a0d3913dae9f80aa560741882a12d415a9521d4d33300843167d9662b876495`. This is
a different image/kernel path from Nautilus 15886.44.0 and the Kaby Lake
`GEN8_FUSE2` stop above; do not combine their evidence into one profile claim.

### Manually loading the packaged e1000 driver

The follow-up regression
[`test_nautilus_e1000_guest.py`](../tests/test_nautilus_e1000_guest.py) starts
the same official image read-only with the extracted original KERN-B, substitutes
the verified KERN-A GUID into the signed ROOT-A dm-verity table, and uses a
diagnostic `init=/bin/sh` to run `/sbin/modprobe -v e1000`. The guest and module
are unchanged. The test is registered in `scripts/test-windows.ps1` and makes
the Beta image a required artifact.

The original module load succeeded: LoadPin recorded the exact
`/lib/modules/6.6.147-09792-gc3031f3e2ec6/kernel/drivers/net/ethernet/intel/e1000/e1000.ko.gz`
path with command line `/sbin/modprobe -v e1000`; Linux attached `e1000` to
`00:04.0`, announced `Intel(R) PRO/1000 Network Connection`, and created `eth0`
with MAC `02:00:00:10:00:00`. CrOS-Box captured 128 e1000 MMIO accesses, all
handled by the model; there was no unsupported e1000 MMIO stop. The separate
`cros_ec_lpcs: unsupported system` message remains a missing Nautilus EC
profile boundary. The run ended at its configured time limit. It does not
prove packet TX/RX, carrier, internet access, normal-startup autoload, sign-in,
or desktop operation.

The host packet plumbing exists separately from this guest probe. The opt-in
`--e1000-npcap ADAPTER` path can send completed guest TX frames through the
selected Npcap adapter and capture host frames. It does not yet deliver
captured frames into guest RX DMA: the current provider does not establish
Ethernet FCS provenance or hardware checksum status, and the e1000 RX path
stops before guest completion when those inputs are unknown. The guest probe
above used `--e1000-probe`, not `--e1000-npcap`, so it validates neither host
packet transmission nor packet reception. Interface-up, carrier, DHCP, and
internet access remain unproven.

Focused test result: passed in 17.7 seconds. Captured regression log
`logs/nautilus-16883.23-e1000-modprobe-regression.log` SHA-256:
`d08dde04cf7404cb07111a4fa9f32d137c60d6a7c637022c0d71e8d713ff8d36`. The
source recovery image remained unchanged at SHA-256
`6a0d3913dae9f80aa560741882a12d415a9521d4d33300843167d9662b876495`.

### Diagnostic interface-up probe (not a regression test)

A separate, manually launched read-only probe extended the same image/kernel
path through an `ifconfig eth0 up` request. The recovery image was
`chromeos_16883.23.0_nautilus_recovery_beta-channel_NautilusMPKeys-v10.bin`
(SHA-256
`6a0d3913dae9f80aa560741882a12d415a9521d4d33300843167d9662b876495`). The
extracted original KERN-B kernel was Linux
`6.6.147-09792-gc3031f3e2ec6` (SHA-256
`394683e3b06951310092f45071a28ec0c7a0d2e9def4884b7d8af9979c64819d`). Its
original signed `dm=` verity table was retained, with `%U` replaced by the
verified KERN-A GUID `6a362e0c-5004-c941-800f-cf93992ad880`. The source image
was attached read-only and no guest files were changed.

The logged kernel arguments were:

```text
console=ttyS0,115200 earlyprintk=serial,ttyS0,115200,keep loglevel=7 init=/bin/sh root=/dev/dm-0 rootwait ro dm_verity.error_behavior=3 dm_verity.max_bios=-1 dm_verity.dev_wait=1 dm="1 vroot none ro 1,0 5324800 verity payload=PARTUUID=6a362e0c-5004-c941-800f-cf93992ad880/PARTNROFF=1 hashtree=PARTUUID=6a362e0c-5004-c941-800f-cf93992ad880/PARTNROFF=1 hashstart=5324800 alg=blake2b-256 root_hexdigest=ab92778399f249ca8ea860d244f5a8c7fb6311bf5aa652a0a63ff7451a9ed97f salt=529caa9fcd5f4e27fb5963d683fdd6d6c842bc57a23fae5b682d2cef09c33445" noinitrd kern_guid=6a362e0c-5004-c941-800f-cf93992ad880 noapic pci=conf1 -- -c "mount -t proc proc /proc;mount -t sysfs sysfs /sys;mount -t devtmpfs devtmpfs /dev;/sbin/modprobe -v e1000;/sbin/ifconfig eth0 up;/sbin/ifconfig eth0 >/dev/kmsg;cat /sys/class/net/eth0/operstate >/dev/kmsg;exec /bin/sleep 60"
```

The diagnostic init command was:

```sh
mount -t proc proc /proc; mount -t sysfs sysfs /sys; \
mount -t devtmpfs devtmpfs /dev; /sbin/modprobe -v e1000; \
/sbin/ifconfig eth0 up; /sbin/ifconfig eth0 >/dev/kmsg; \
cat /sys/class/net/eth0/operstate >/dev/kmsg; exec /bin/sleep 60
```

The serial/VMM trace shows the original module loading, binding `eth0`, and
then the `ifconfig eth0 up` command was issued while the guest stayed alive to
the 15-second VMM time limit. The model recorded repeated accesses to BAR0
MDIC (`0xd2100010`) and status (`0xd2100008`) during that period. The trace
does not attribute its aggregate interrupt count to e1000, so it is not
evidence of a NIC interrupt; the output from `ifconfig` and the requested
`operstate` read was not captured on serial. Thus this run does not establish
that the interface reached `UP`, acquired carrier, exchanged packets, obtained
DHCP, reached the internet, or enabled sign-in. The opt-in Npcap packet path is
not connected to guest RX completion, and the separate
`cros_ec_lpcs: unsupported system` warning remains. Log
`logs/nautilus-16883.23-e1000-link-state.log` SHA-256:
`78c4655f7d495f9cfb0e09e786ef5e6f4548b5cd1096c06b2de717fdaa3d7b71`.

The shorter control run used the same guest setup and command ending in
`/sbin/ifconfig eth0 up; exec /bin/sleep 8`. It later panicked because the
sleep process exited as PID 1 (`Attempted to kill init! exitcode=0x00000000`)
and triggered the guest's port-`0x64` reset request. This is a diagnostic
artifact, not evidence of an e1000 failure or a passing test. Its log
`logs/nautilus-16883.23-e1000-up-isolation.log` SHA-256 is
`9bd391a4862d87806a9db1275ba810d34fe5bbd016ab418c471d51b81274c4f7`.
