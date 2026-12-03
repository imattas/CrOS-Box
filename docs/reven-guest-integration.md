# Reven unchanged-guest VirtIO integration

## Result

CrOS-Box booted the original, unmodified Reven KERN-A against the original
read-only Reven recovery image under Windows WHP with its existing VirtIO GPU
2D device enabled. The guest kernel reported:

```text
[drm] pci: virtio-gpu-pci detected at 0000:00:03.0
[drm] Initialized virtio_gpu 0.1.0 for 0000:00:03.0 on minor 0
virtio-pci 0000:00:03.0: [drm] fb0: virtio_gpudrmfb frame buffer device
frecon: Setting card0 as the best drm.
frecon: Frecon using drm driver virtio_gpu, version 0.1
```

The original dm-verity ROOT-A mounted read-only and `/sbin/init` started. The
original `frecon` process selected VirtIO DRM. The VMM log also records repeated
guest GET_DISPLAY_INFO and GET_EDID requests, backed by device queue operations.
This establishes guest-driver and `frecon` integration for the VirtIO profile.

With `--display`, the Windows presenter accepted repeated `1024x768` scanout
frames from the original guest. That confirms the host display path receives
guest frames; no screenshot or interactive login was captured.

A second run used a separate full copy of the recovery image, attached only as
the writable `--target` NVMe device. The copy's initial SHA-256 matched the
original image. The guest mounted its STATE partition (`nvme0n1p1`) read/write,
and again produced Windows-presented scanout. The following boot reported
uncorrected filesystem errors, so the original guest's `e2fsck -p` was run from
a temporary diagnostic shell against that clone. It reported STATE clean with
exit code 0. A subsequent normal `/sbin/init` boot mounted STATE read/write and
kept producing VirtIO scanout without repeating the `fsck` error. The VM uses a
hard runtime limit, so this does not establish a clean guest shutdown.

It does **not** establish Chrome renderer selection, an interactive login screen,
or a complete board-matched Reven platform. The read-only-source run logged
failed STATE writes. The writable-copy run allowed STATE writes; the original
guest `e2fsck` repaired the clone's filesystem state. Normal startup still logs
`/var/cache/dlc` creation failures because the verified ROOT-A mount is
read-only, and `frecon` reports that `drmSetMaster` retry cannot open
`drm_master_relax` under kernel lockdown. The VMM's current SMBIOS/ACPI identity
is still the Gumboz development profile, so this was a GPU integration probe
with mismatched platform identity, not a complete Reven board profile.

## Developer-mode lifecycle probe

A later run attached the separate writable recovery clone as `--target` (not
`--disk`) and allowed the original `/sbin/init` to run for 332 seconds. STATE
mounted read/write, and the original screen advanced from the developer-mode
warning to “Preparing system for Developer Mode.” The guest then shut down its
services, unmounted STATE, and issued a normal restart through port `0x64`,
value `0xfe`. The first run stopped because `--virtio-gpu-2d` had a profile
guard that rejected platform restart. That guard has now been removed: after
the focused VirtIO PCI reset regression and full native Windows suite passed,
CrOS-Box reset the VirtIO GPU transport/resources and followed its existing
platform-reset path. In the 430-second integration run, the log records
`Diagnostic platform reset 1`, then boots the same original Reven kernel
again. The second boot remounted STATE read/write and presented VirtIO frames.
The overall deadline ended while the original developer-mode preparation
screen was still shown; there was no login UI. No reset was suppressed or
reported as a GPU completion.

Starting a fresh VM with the same clone showed the original transition screen
reporting “Local data has been cleared” and a seven-second automatic start.
The next boot displayed ChromeOS' original self-repair screen; the serial log
reported an ext4 filesystem error on STATE. This is consistent with the VMM
stopping at the reset boundary while the transition was still changing
stateful data. It does not demonstrate a login screen. These later boots
continue to select VirtIO DRM and present scanout before the reset/repair
screens. The first long-run screenshot before reset showed the developer-mode
preparation progress screen, not ChromeOS UI.

The same-process reset is now demonstrated twice in one bounded run, producing
three original KERN-A boots. STATE mounted read/write on each boot. On the
third boot, the original display said “Local data has been cleared” and
“Starting in 8 second(s).” The run ended before the next visible startup
stage; no login UI appeared. The recovery source remains unchanged.

This direct-kernel path explicitly enters Developer Mode. It therefore does
not meet the user's separate goal of normal, non-developer boot or Google
account sign-in. That requires a board-matched firmware and Verified Boot path;
continuing this developer-mode transition is not a substitute. The next
Reven work should separate the firmware/vboot boundary from the demonstrated
VirtIO display and reset path.

Additional local evidence (ignored under `logs/`):

| Observation | SHA-256 |
| --- | --- |
| 332-second writable-target transition and guest reset | `B627501C3C6D7F85E8F265BE572E009DFB3981D2E5E73D47DC80E43B4B2AEFB4` |
| Post-reset developer-mode screen capture | `E4FAE5BBABC2FA14C477D86E9322476954C4502BDB50DDCBBD16D6A3AD020C67` |
| Following self-repair boot log | `69A47D727E51B0C302C676F73ECBB72A7DE837F0697AFEACF42EC7EC5F89A5B4` |
| Reset-enabled 430-second same-process integration log | `904ED5D3F2D9B706E98CDC08FCD86AE9A70578EA788487ACD645987B4ACCE9F6` |
| Screen captured after the reset and second kernel boot | `B8D0B7237EF2C3E7BA50C6CB68B3A70D1FA65A219E9AD59E31FBF28CA219A81E` |
| 760-second run with two same-process resets and three kernel boots | `B18E3D864B6944F82522755D59F63B06B8842FF65FFCFD7C993D54F9691B2352` |
| Third-boot screen capture | `973B3D2FC77744097231CE0BF121EF7614A6B65F96313F3AAEB33DD1C58186BF` |
| Writable clone after the multi-reset run | `FA9D3EB8DE31D43A3AADC9111505821293703E89E71463C10E56EA5961B4CC17` |

The writable target is a local copy, not the original recovery image. The
recovery image SHA-256 remains unchanged.

## Reproducibility

| Input | SHA-256 |
| --- | --- |
| Original recovery image | `b31810e98679bb2b3e08bad2fa79477d6e29167f12e9a29823189f7734110673` |
| Extracted KERN-A | `259073f1014f223966ca9f830e58f2d2adeae0caab4fdeed4e62ca4c40908108` |
| CrOS-Box executable | `9BD4AE42D88D3F21C05316489DE30361FDB2B1107014D0E434F18AE13CA17905` |
| Read-only source boot log | `C19EF8E7773E3142D69EE02CEDB7569789D9712C8B67850F2D3CB1EC97300529` |
| Windows presenter boot log | `ADDEFC0CC0676D6EEE1053421964468768E4904C91566C6919907D3DB8BF9465` |
| Writable clone first boot log | `86548F5541EF857710F543B95972FBE5D4B5AAAA03CEE4C8104785935E7EFDC4` |
| Writable clone second boot log | `D6042D21E9501F4A3F07301B9A0A6EC191C0639B109014B7CCFEABE31819DEF5` |
| Guest `e2fsck -p` repair log | `65A0FCEFEAD0C85FF031E37EC33A1AFB985DD6334BF7025C620D28E0F3ACDCF1` |
| Clean STATE normal-startup log | `FE05BB2BB1D39063129E67625A09D99C5462CD43F31ACF77E1374DF23EAD8CAA` |
| Writable clone after normal startup | `42B62EB6A36EEFFEFDB57131283198D3939BEA141D22FE80D94628004C582444` |

The original kernel command line was extracted from KERN-A; `%U` was replaced
with the KERN-A GPT GUID. The only added options were serial-console output,
`nokaslr`, `noapic`, and `pci=conf1`. Invocation:

```powershell
build/cros-box.exe --kernel images/reven-16868.24.0/reven-kern-a-vmlinuz `
  --disk images/reven-16868.24.0/chromeos_16868.24.0_reven_recovery_stable-channel_RevenMPKeys-v11.bin `
  --append '<original KERN-A command line with %U replaced by its KERN-A GUID>' `
  --virtio-gpu-2d --run-seconds 40
```

The run ended at its configured time limit with exit code 0. The log is retained
locally at `logs/reven-unchanged-boot.log`; it is ignored with the recovery
images and is not committed. The executable hash above identifies the binary
used for this observation.

## Newer 16868.29.0 recovery-image run

The later 16868.29.0 image was booted through the same direct KERN-A loader
path with its original command line (`%U` replaced by KERN-A's GUID), a
read-only recovery disk, the existing VirtIO GPU 2D model, and the Windows
presenter. Only serial console output, `nokaslr`, `noapic`, `pci=conf1`, and a
45-second limit were added. The original init ran. The guest log recorded:

```text
[drm] pci: virtio-gpu-pci detected at 0000:00:03.0
[drm] Initialized virtio_gpu 0.1.0 for 0000:00:03.0 on minor 0
virtio-pci 0000:00:03.0: [drm] fb0: virtio_gpudrmfb frame buffer device
frecon: Setting card0 as the best drm.
frecon: Frecon using drm driver virtio_gpu, version 0.1
Windows scanout presented 1024x768 format=2 resource=3
```

The VMM logged 795 host-presented frames at 1024x768. No kernel panic or
headless frecon message appeared. The direct loader did not execute firmware;
the source recovery image remained read-only, no writable STATE target was
attached, and this run did not demonstrate the login interface, interaction,
normal-mode Verified Boot, or account sign-in. The image is ChromeOS Flex, so
this result does not promote it to a Chromebook board profile.

| Input/result | SHA-256 |
| --- | --- |
| Recovery image | `0bc99ccb10a94f4ce877228d2aa7088b5770ab356ca405285284dff3470db89d` |
| KERN-A partition | `dde121ba09e6e9316b13213aa7b8d9665b7d3c676f51a9f77f557aaf5c383f74` |
| ROOT-A partition | `bf01d7ad8cc65f51de0b16bf706af75f4899e93f26cb876a6dfd9ff3a076c0a5` |
| Extracted kernel | `4c27278198ad5b27cd21f086a0faf82345fba68f9fef9faf9c5f9a043c4680af` |
| CrOS-Box executable | `E867DFFBD5176E2A4A889D8B6F6DF88C105EE696E2298063E072F6329ADBCF40` |
| Guest log | `df4b6bccf581c59e7f9998c0c3e97de0219dc34a64d1b416b061ccb0691e9a5a` |

This confirms the newer image preserves the earlier Reven VirtIO/DRM/frecon
integration. It adds a guest-validated built-in GPU path for the later kernel
version, but it does not advance past the previously documented userspace and
Developer Mode boundaries.

## Next boundary

Implement the guest-requested system restart as a real VM lifecycle transition,
without converting it into a fake successful GPU completion. Reboot the same
platform state and writable disk, then diagnose the original STATE recovery
path. Continue tracing ChromeOS' `/var/cache/dlc` overlay setup and frecon's
`drmSetMaster` lockdown path, and represent Reven's board identity consistently.
Do not claim ChromeOS desktop support until the original login UI appears and
accepts input.
