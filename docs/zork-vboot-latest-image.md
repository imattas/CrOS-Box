# Zork latest-image signed kernel selection

## Demonstrated

The newest locally available Zork recovery image is Google Zork Beta
`16883.23.0` (raw recovery SHA-256
`711a5ab6d7aa936294b8f24a4e4d0072c2d2f654bc3510cef036e6e8b0ad9aec`). Its
installed `KERN-A` partition is SHA-256
`8486974cac61c3d6a4b12b097a36bc964b973a42a88e7d8caca5046d4fd0817e`.

The vboot selector verifies that installed partition through the full offline
signature chain using the Zork/Gumboz AP firmware package extracted from the
official Zork Stable `16868.29.0` updater. That AP image is SHA-256
`84af3e24d8220155ff398c5227f5fea9f934060f314df8c8210b5574fa5186ec` and is
byte-identical to `images/gumboz-stock-ap.bin`, the pinned input used by the
selector. The Beta kernel's signature chain succeeds, its signed keyblock flags
pass the selector's non-developer/non-recovery mode check (`flags & 5 == 5`),
and the unmodified original kernel configuration includes the dm-verity root
and `/sbin/init` settings. The verifier is built from public Google vboot
reference source at commit
[`1c0548d4dbd7dd00c01d38e01dee7dd8840554b6`](https://chromium.googlesource.com/chromiumos/platform/vboot_reference/+/1c0548d4dbd7dd00c01d38e01dee7dd8840554b6/).

This extends the existing host-side verification regression to the latest
available Zork installation. It confirms the signed firmware-to-kernel key
relationship and selection inputs for this pair of source artifacts.

## Limits and next dependency

This is not a firmware boot. The host selector supplies the AP root key and
executes the pinned verification routines; it does not run Gumboz reset-vector
firmware, Depthcharge, firmware GPT policy, rollback protection, recovery
transitions, or a protected trust-anchor path. It therefore does not prove a
normal non-developer boot occurred. The device-model ASF01 stop at
`0xFED80901` remains explicit and unchanged.

The next firmware milestone requires a coherent, matching Gumboz platform path
that can execute original firmware through verified kernel selection without
bypassing the unresolved hardware contract. In particular, the ASF01 behavior
must be established from applicable published documentation or matching
hardware evidence before the bootblock can continue. Until then, keep direct
kernel boot and this host-side signature-selection result separate from
firmware-executed Verified Boot.

Focused regression command:

```powershell
python -m unittest tests.test_kernel_selection.KernelSelection.test_latest_zork_beta_installed_kernel_passes_signed_normal_mode_selection
```
