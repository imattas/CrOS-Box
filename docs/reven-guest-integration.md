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
and again produced Windows-presented scanout. On the following boot, ChromeOS'
own storage service reported that STATE needed more filesystem cleanup and
`fsck` found uncorrected errors. The VM uses a hard runtime limit, so this does
not establish a clean guest shutdown or repaired persistent-state lifecycle.

It does **not** establish Chrome renderer selection, an interactive login screen,
or a complete board-matched Reven platform. The read-only-source run logged
failed STATE writes. The writable-copy run allowed STATE writes but later
reported filesystem cleanup errors. The VMM's current SMBIOS/ACPI identity is
still the Gumboz development profile, so this was a GPU integration probe with
mismatched platform identity, not a complete Reven board profile.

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
| Writable clone after both boots | `0A0FFD71502B91E1B8E08DA2F717C6265FD588A7917AD5384AAEFD4EB116D8B6` |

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

## Next boundary

Repair or recreate the clone's STATE filesystem using original guest tools,
then trace why ChromeOS' normal storage setup calls `fsck` on this recovery
image. Resolve the Gumboz-versus-Reven identity mismatch separately. Do not
claim ChromeOS desktop support until the original login UI appears and accepts
input.
