# Reven 16868.29 display/startup boundary

## Guest evidence

The latest available Reven recovery image in the local all-board catalog is
16868.29.0 (ChromeOS Flex). Its unchanged KERN-A was directly loaded under WHP
for 45 seconds with the original read-only image, original command line plus
serial diagnostics, VirtIO GPU 2D, and the Windows presenter. The captured run
is `logs/reven-16868.29-virtio-scanout.log`; its machine-readable summary is
`logs/reven-16868.29-virtio-scanout.json`. The log SHA-256 is
`df4b6bccf581c59e7f9998c0c3e97de0219dc34a64d1b416b061ccb0691e9a5a`.

Observed during that run:

- The original `virtio_gpu` driver initialized and registered `fb0`.
- Original frecon selected `card0` and logged `Frecon using drm driver
  virtio_gpu`.
- The Windows presenter received repeated 1024x768 frames.
- `chromeos_startup` could not create `/var/cache/dlc` because this recovery
  ROOT-A is mounted read-only.
- The guest entered its Developer Mode startup path (`chromeos-boot-alert:
  enter_dev`). This was a direct-kernel boot; neither CrdyShim nor CrdyBoot
  ran.
- Frecon retried `drmSetMaster`, then logged that it could not open
  `drm_master_relax` because kernel lockdown restricts debugfs.
- The run ended at the time limit without a Chrome login screen or an account
  sign-in attempt.

Therefore the VirtIO display path is functioning far enough for frecon scanout.
The `drm_master_relax` warning is a real guest-visible restriction, but this
trace does not show it preventing card selection or scanout. It is not evidence
that the VirtIO device model is missing a display register or interrupt.

## Source-backed interpretation

The public ChromiumOS frecon `drm_scan()` source calls `drmSetMaster()` when
opening a DRM card and retries after failure. The ChromiumOS kernel patch that
adds `drm_master_relax` documents it as a debugfs switch allowing non-
`CAP_SYS_ADMIN` clients to use SET/DROP_MASTER. The guest log itself explicitly
reports kernel lockdown and a failed attempt to open `drm_master_relax`, so this
is a guest kernel security/debugfs behavior, not a GPU MMIO contract. The cited
frecon `main` branch and 5.15 kernel patch are public behavior references, not
the exact source revision for Reven's 6.12.100 kernel. Exact package/source
provenance remains to be matched before attributing every detail to this build.
No VMM-side compatibility response can correctly change the guest kernel's
debugfs lockdown policy. Do not fake `drmSetMaster` success or weaken the guest
kernel policy.

Sources:

- [ChromiumOS frecon `drm.c` (`drm_scan`)](https://chromium.googlesource.com/chromiumos/platform/frecon/+/refs/heads/main/drm.c)
- [ChromiumOS kernel patch adding `drm_master_relax`](https://chromium.googlesource.com/chromiumos/third_party/kernel-rebase-patches/+/fb0dee73f1446f055928fca7f23201fbe6a072e4/bf1a753bbf40b7d5cf39b94f9ab6bf5235b7b2a18bdf37da251cd738.patch)
- [Reven 16868.29 UEFI/vboot image audit](reven-uefi-chain-audit.md)

## Next actionable milestone

Do not spend more VirtIO device-model work on the lockdown message until a
guest trace shows it blocks the Chrome UI. If that failure becomes causal,
first bind the Reven package build IDs to their exact frecon and kernel source
revisions. The current login boundary is that
the guest is launched by CrOS-Box's direct kernel loader and enters Developer
Mode, while Reven 16868.29's original UEFI path (CrdyShim -> signed CrdyBoot ->
vboot kernel selection) has only been inspected offline. The next meaningful
Reven step is to execute the unmodified signed UEFI chain with an explicit,
accurately modeled Secure Boot variable store and original writable STATE on a
private same-image target. Keep signature checks and rollback/STATE behavior
observable; do not assert normal mode from command-line flags.

Separately, repeat the startup/UI trace only on a private target after STATE is
attached and writable. That will distinguish the observed recovery ROOT-A
`/var/cache/dlc` write failure from installed-system behavior. Neither the
latest run nor this report demonstrates Chrome renderer startup, login UI,
Google account sign-in, or normal-mode Verified Boot.
