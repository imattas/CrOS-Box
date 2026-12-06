# Zork latest-image signed kernel selection

## Demonstrated

The newest locally available Zork recovery image is Google Zork Beta
`16883.23.0` (raw recovery SHA-256
`711a5ab6d7aa936294b8f24a4e4d0072c2d2f654bc3510cef036e6e8b0ad9aec`). Its
installed `KERN-A` partition is SHA-256
`8486974cac61c3d6a4b12b097a36bc964b973a42a88e7d8caca5046d4fd0817e`.

Version selection was refreshed on 2026-12-06. Google announced Dev
`16905.5.0` on Dec 3, but the matching recovery URLs for the tested Chromebook
boards (Zork, Atlas, Nautilus, Hatch, Nami, and Volteer) returned HTTP 404.
The refreshed Google recovery catalog lists Zork Stable `16868.37.0`, which is
older than the available Beta `16883.23.0`; the Beta image remains the newest
downloadable non-Flex Zork guest used here. The newer `16893.0.0` recovery
artifact found by the board inventory is Reven/ChromeOS Flex and is not treated
as a Chromebook board profile. Sources: [Google Dev release](https://chromereleases.googleblog.com/2026/12/dev-channel-update-for-chromeos.html),
[Google recovery catalog](https://dl.google.com/dl/edgedl/chromeos/recovery/recovery2.json).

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

## Host-selected guest run (2026-12-04)

The host-side selector was then used to choose `KERN-A`, verify its signature
chain, and launch the selected bytes in a private temporary kernel file. The VM
used a separately copied writable disk target plus cloned TPM and NVRAM state;
the preserved installed image and its original state sidecars were not used as
writable state. The selector report is
`logs/zork-16883.23-verified-gpt-selection.json`; the guest trace is
`logs/zork-16883.23-verified-gpt-normal.log` (SHA-256
`7ba8ee908f1e3b850296518de1478f0acd0b59f0cb0f653624d79cd888942d3c`).

Observed results:

* GPT selection chose `KERN-A` (partition index 2); the pinned native vboot
  verifier returned 0 and signed keyblock flags were 7.
* The original kernel mounted its original ROOT-A read-only with dm-verity,
  started `/sbin/init`, reported `TPM ready`, and reached the serial
  `localhost login:` prompt. No guest kernel, root filesystem, firmware, or
  userspace files were changed.
* The VM exited normally at the 45-second diagnostic limit. The original
  `ui` process repeatedly exited with status 2. No graphical login or Google
  account sign-in was reached.
* `frecon` reported no suitable DRM driver and no monitor, then ran headless.
  The captured trace does not identify the exact cause of `ui`'s status 2;
  ROOT-A's RadeonSI/Mesa libraries alone do not prove that a GPU bound or that
  Chrome's renderer started.

This is guest integration for the host-side selector and original normal-init
path. It is still not an original firmware boot or firmware-enforced Verified
Boot: the host supplied the trust anchor and performed signature checking
before launching the kernel. The trace's serial `Developer Console` text is
not proof of the firmware boot mode. The UI failure remains a separate
userspace/display blocker.

## Default launcher validation (2026-12-06)

`powershell -NoProfile -ExecutionPolicy Bypass -File
scripts/Start-CrOS-Box.ps1 -RunSeconds 35` now launches the installed Zork Beta
16883.23 image by default. Before launch, the host-side pinned vboot selector
checks the GPT slot and KERN-A signature against the Gumboz AP profile, then
passes the verified kernel bytes with the original KERN-A command line
(including `/sbin/init` and the dm-verity root table) and serial-console
arguments. The supplied extracted kernel is an equality assertion for the
selected KERN-A bytes. It uses the installed target and its persistent TPM/NVRAM
sidecars; the guest can write that separate target during startup. The older
16805.36 read-only recovery path remains available with `-RecoveryDiagnostic`.

The run mounted the original ROOT-A read-only through dm-verity, reported
`TPM ready`, reached `localhost login:`, and stopped at the configured time
limit. `frecon` reported no suitable DRM driver and ran headless. Log
`logs/cros-box-installed-tpm.log` SHA-256:
`efdc9cfd10e2d9eb61fb131fef9a254ab850b68f61ea8c4d2cf24ea6f0493efe`.
This validates the latest-image launcher, host-side signature gate, and
serial-init path. It is not original firmware execution: the host supplies the
AP trust bundle, starts the checked kernel directly, and does not prove an
independent hardware trust anchor, firmware non-developer-mode state, graphical
login, or Google account sign-in.

## Live UI diagnostics from the installed Zork Beta

The stock `chronos` serial shell captured the original Zork Beta UI failure
during normal `/sbin/init` startup with dm-verity. The collector ran a fixed
set of read-only guest commands. The normal boot's disk, TPM, and NVRAM writes
went to private temporary copies of the recorded installation and its sidecars.

```powershell
python tools/probe_installed_services.py --boot-command logs/zork-16883.23-beta-regression-boot-command.json --log-prefix logs/zork-16883.23-beta-ui-probe
```

Use the original-kernel command JSON emitted by `tools/boot_installed_tpm.py`
or by the latest Zork installed-boot regression. The kernel file in that
record must still exist. Each capture needs a fresh output prefix.

* At the snapshot, `/sbin/initctl status ui` returned
  `ui start/running, process 568`. PID 568 exited with status 2 at guest uptime
  11.69 seconds. `initctl status frecon` returned `Unknown job: frecon`; the
  kernel log independently recorded frecon running headless.
* `/dev/dri` was absent and `/sys/class/drm` contained only `version`.
  No connector status files were present.
* `/var/log/upstart/ui.log` was absent. The collector read
  `/var/log/ui/ui.LATEST`, `/var/log/chrome/chrome`, and
  `/var/log/chrome/chrome.PREVIOUS`. Chrome 159.0.8154.54 repeatedly logged
  `Failed to open primary graphics device.` from
  `drm_display_host_manager.cc:284`.

The live failure is recorded in `logs/zork-16883.23-beta-ui-probe.log`
(SHA-256 `ab9aa876ed2e90ff2039c185895b1727839b43003022fe179a8cd3bdd140629d`).
The capture confirms that Chrome could not open a primary DRM device in this
configuration. It leaves open whether Chrome can render once a device binds.

## Limits and next dependency

This is not a firmware boot. The host selector supplies the AP root key and
executes the pinned verification routines; it does not run Gumboz reset-vector
firmware, Depthcharge, firmware GPT policy, rollback protection, recovery
transitions, or a protected trust-anchor path. It therefore does not prove a
normal non-developer firmware boot occurred. The device-model ASF01 stop at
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
