# Diagnostic platform reset

With no TPM engine attached, the original installed kernel requests reboot after
startup reports that no TPM is available. Instrumentation showed repeated byte writes of `0xfe` to port
`0x64`. Previously these writes were ignored. Depending on timing, the test
deadline stopped the VM before the fallback, or WHP returned unrecoverable exit
`0x4`. The first failure remains in
`logs/cros-box-installed-reboot-failure.log`.

The Windows backend now recognizes that reset request and exits its vCPU loop.
It stops and joins the cancellation thread before deleting the emulator, vCPU,
and partition. It flushes the writable disk, clears guest RAM, reinitializes
PIC/PIT/UART, NVMe queues and PCI configuration, and the SPI controller. It then
creates a fresh partition and CPU and re-enters the selected diagnostic boot path:
the direct kernel loader or the [Picasso x86 bootblock entry](picasso-firmware-entry.md).
Failure in teardown, disk flush, or boot preparation remains an error.

The opt-in VirtIO GPU profile now participates in this reset path. Once guest
execution is quiesced, its reset callback releases 2D resources and clears the
presented scanout; transport queues, feature negotiation, ISR/config events,
PCI command state and guest-programmed BAR state return to their reset values.
The device remains attached at its configured initial BAR for the restarted
direct-kernel boot. A guest reset callback failure stops the VM before reboot.

Disk files remain exclusively open, and disk contents, CMOS/NVRAM, flash bytes,
and flash protection status are preserved. The external NOR chip is not erased
or reinitialized by the controller reset. No TPM-clear completion is synthesized.
When a TPM engine is attached, reset reinitializes its volatile state while its
exclusive NV handle stays open. The Cr50 register/slave state is reset separately.
The guest performs TPM Startup by default. The explicit `--tpm-os-handoff` mode
instead performs real Startup/SelfTest/platform-disable commands before guest
execution; it does not execute firmware or handle NVRAM clear requests. Engine or
handoff failure terminates the VM.
The original wall-clock deadline covers all boots and reset setup time, so a
guest reboot loop cannot extend a bounded VM run indefinitely. Transfer counters
inside reset devices start over; VMM loop/interrupt counters remain cumulative.
Both the cancellation thread and main execution loop check that deadline. An
immediate-reset fixture showed that relying only on the thread could starve its
first tick by repeatedly replacing it; the main-loop check closes that case.

The direct-kernel mode does not execute firmware. The Picasso option executes an
original x86 bootblock but does not execute the PSP or provide its complete handoff.
Neither mode implements GPT kernel selection, Verified Boot, or a TPM clearing procedure.
Only the observed keyboard-controller `0xfe` reset command is supported. A full
keyboard controller, other chipset reset modes, shutdown and suspend remain
separate device-model work. Future firmware boot must replace the direct-loader
restart while retaining the persistent-state guarantees.

## Regression evidence

- `test_installed_boot.py` now requires at least two executions of original
  `/sbin/init` in the same bounded run, as well as the existing original
  dm-verity/root checks and absence of an unhandled WHP exit.
- `test_flash_guest.py` programs and protects a separate VM flash file using
  original flashrom, sets the TPM-clear request through original crossystem,
  and invokes the original reboot utility. After the next recovery boot in the
  same VM process, it verifies flash protection, request `1`, and completion `0`.
  A subsequent process verifies the expected entire flash image and unchanged
  preserved AP source.
- Run the full native suite with
  `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/test-windows.ps1`.
