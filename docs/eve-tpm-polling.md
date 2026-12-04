# Eve VirtIO investigation: optional Cr50 ready interrupt

VirtIO GPU remains the selected virtual graphics target. The original Eve
ROOT-A contains `virtio-gpu.ko` and its dependencies, whereas the original
Gumboz kernel does not support this driver. This change addresses a prerequisite
for Eve userspace startup, not GPU command execution or graphical login.

## Implemented virtual-platform contract

`--tpm-polling` selects an alternate generated DSDT that omits the optional
TPM-ready GpioInt resource from `GOOG0005`. Its I2cSerialBus resource remains
controller-initiated, 7-bit address `0x50`, 400 kHz, on `AMDI0010`. The driver
uses its existing no-IRQ readiness delay. The option requires a kernel boot
and explicit persistent TPM state. It is not available for firmware execution.

The default DSDT is byte-for-byte unchanged, SHA-256
`51ff708176e075fcad73101776f7ee3f7d8a0635815a893fae6bcbd3fdcc4f7e`.
This is an optional CrOS-Box transport configuration, not a reconstruction of
physical Eve ACPI or a complete Eve board profile. Other platform identity and
device descriptions remain the existing experimental platform.

No changes were made to DesignWare transactions, Cr50 register behavior, TPM
command execution, TPM persistence, or readiness callbacks. The alternate ACPI
resource describes an unconnected optional ready interrupt. The driver still
performs locality, register, command and response transactions; no operation
is converted into synthetic success. Reset regenerates the selected tables.

## Pinned evidence

Original Eve kernel revision: `ca5ac6161115`, version
`5.4.275-22664-gca5ac6161115`.

* [Original Cr50 I2C driver](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/drivers/char/tpm/cr50_i2c.c):
  `cr50_i2c_init()` accepts an absent IRQ and retains locality, DID_VID and
  `tpm_chip_register()` operations. `cr50_i2c_wait_tpm_ready()` uses the fixed
  20 ms delay when `irq <= 0`. Decoded source SHA-256:
  `38745e302726c0873ba20f668cf840f7eb10088c672fdf7ba05b01696f0d636e`.
* [Original DesignWare platform driver](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/drivers/i2c/busses/i2c-designware-platdrv.c)
  contains the existing `AMDI0010` ID. Decoded source SHA-256:
  `e807d53336e4e19e9e009805fb1a2576fbc007a2d2fa742d5edf4fffc68c0e94`.
* The configuration extracted from original `configs.ko` enables Cr50 I2C and
  DesignWare platform support but disables `CONFIG_PINCTRL_AMD`. The default
  TPM GpioInt depends on that missing driver. Configuration SHA-256:
  `f99c154919b68d4e69186ff633be412464eeb0b2c5373367d9738b825a2fee9f`.

## Original guest observations and failures

The separate 64 GiB `images/cros-box-eve.img` target was populated by Google's
original Eve installer, invoked from the existing Gumboz recovery execution
environment. The installer rejected firmware/platform compatibility, returned
1 and rolled KERN-A attributes back to zero. This is a **failed installation**;
we did not bypass the updater or rewrite GPT boot attributes.

[Partition evidence](eve-target-integrity.json) verifies both GPT copies and
the immutable partitions again after runtime diagnostics: both target kernels
equal original Eve KERN-B and both target roots equal original Eve ROOT-A.
STATE is writable and was legitimately changed by original startup.

The direct installed-kernel diagnostic retained original dm-verity, hash and
salt, bound the root anchor to the copied target KERN-A GUID, and ran original
`/sbin/init`. With the optional no-IRQ profile, Cr50 locality/identity discovery
succeeded without a later probe-failure message; original userspace mounted
encrypted `dm-1`. The 120-second run ended at the host deadline. Startup still
reported cros_configfs failure and missing `/var/empty` and `/home/.shadow`.
No GPU command or DRIVER_OK was observed. This is not firmware/GPT-selected
boot, complete startup, a serial login, DRM availability or desktop evidence.

Two negative experiments are retained:

* The recovery kernel with a fresh TPM read DID_VID but subsequently timed out
  in `tpm_try_transmit` and failed Cr50 probe with `-110`. A clocksource watchdog
  transition occurred nearby. In a controlled comparison, adding the already
  documented `clocksource=acpi_pm` argument to the same recovery KERN-B/ROOT-A,
  fresh/reopened TPM-state path removed the watchdog transition and the timeout
  in both runs. This supports a timing interaction; it does not prove the TSC
  watchdog caused the original failure. The identity message alone does not
  prove a completed probe, and this recovery configuration is not covered by a
  broad TPM compatibility claim.
* A diagnostic `init=/sbin/modprobe -- virtio_gpu` invocation used the original
  loader and original verified ROOT-A. The loader exited 1, causing a PID 1
  panic and explicit unsupported platform-reset stop. It supplied no module
  initialization evidence. No guest files were changed to make it work.

[Diagnostic records](eve-polling-diagnostics.json) retain exact commands,
artifact hashes, log hashes and exit codes. A host deadline exit 0 alone is
never interpreted as a successful guest operation.

## Regression scope

`test_firmware.c` verifies both DSDT checksums, presence/absence of the ready
interrupt resource, retained device IDs, switching back to identical default
tables, and rejection of undersized RAM for both profiles.
`generate_dsdt.py --check` verifies the generated header.

`test_eve_tpm_polling.py` runs the original Eve kernel
against the read-only original recovery ROOT-A, preserving its original verity
table with an explicit diagnostic partition anchor. It tests newly created and
reopened TPM state, no-IRQ selection, DID_VID discovery, absence of probe errors,
verity and original init, source hashes before/after, and invalid CLI modes. It
selects `clocksource=acpi_pm` because the default TSC path showed a nearby
watchdog transition during the observed Cr50 timeout. This is a repeatable
diagnostic setup, not proof of why the unmodified-TSC run failed.
Read-only STATE cannot complete startup; this regression asserts only the
kernel/TPM integration boundary. Reopening a state file is not proof of every
TPM lifecycle operation or hardware-backed security.

The prior full native Windows suite and its companion exit file are recorded
in `logs/native-suite-eve-polling.log`; that log predates this validation. On
2026-12-04, the focused two-test regression passed with the ACPI PM timer, and
the full command
`powershell -NoProfile -ExecutionPolicy Bypass -File scripts/test-windows.ps1`
completed with exit code 0 and printed its final compatibility-suite success
message. The suite includes the preserved original-kernel/init, NVRAM,
source/target isolation, flash, installed dm-verity, and serial-login checks.
Its result does not certify desktop login, authentic firmware Verified Boot,
or hardware-backed TPM security. The generated-header and whitespace checks
passed. No graphical milestone is inferred from these results.

## Next dependency

Follow-up: the [Eve-userspace profile](eve-userspace-profile.md) resolves the
configuration-selection failure using the actual attached ROM's RO identity.
The original driver now loads during normal init. Its 2 GiB startup regression
selects `clocksource=acpi_pm` after a recorded TSC-instability/TPM-timeout run;
normal UI rendering and installation finalization remain incomplete.

Follow-up: the [original module diagnostic](eve-virtio-driver.md) executes the
packaged GPU driver and reaches its first command using the original shell and
loader. This separates GPU command development from the still-unresolved normal
startup path described below.

Investigate the original startup/cros_configfs failures and module-loading
path using guest evidence. Read-only inspection of original ROOT-A establishes
that `cros_configfs.conf` invokes `cros_config_setup` before udev. The early
udev trigger explicitly selects PCI graphics class `0x030000`; the present
VirtIO function is class `0x038000`, so that particular early trigger does not
select it. The later general PCI trigger runs when failsafe starts. This is a
source-level observation, not proof that a particular job ran or why startup
stalled. Do not change PCI identity simply to satisfy the filter. The
[original script hashes](eve-startup-script-evidence.json) make this inspection
reproducible against the pinned image.

Once the original VirtIO GPU driver executes, the
existing transport intentionally stops at its first unsupported GPU command.
Implement documented 2D resource, transfer and scanout behavior with real
memory effects before claiming display output. Rendering and ChromeOS userspace
compatibility remain separate requirements. Preserve Gumboz STRAP0 and ASF01
explicit stops and its working serial-login baseline.
