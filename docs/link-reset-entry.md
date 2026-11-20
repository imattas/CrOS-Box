# Original Link reset-entry checkpoint

The standalone `vmm/tools/whp_link_reset_probe.c` starts the original 8 MiB AP
image at CS=f000, hidden CS base=ffff0000, IP=fff0. It maps only the top 8 MiB
as read/execute ROM, uses the native WHP CPU, captures byte POST writes and
stops at other hardware accesses without supplying responses or advancing RIP.
This is a diagnostic mapping/register fixture, not a complete Intel reset-state
model. It supplies neither DRAM nor a low ROM alias. CPUID and supported MSR
behavior remain the backend's, not an emulated Ivy Bridge profile.

The hash-checked original image reached POST 01, loaded protected-mode CS=0008
with base zero, then reached POST 10. It stopped at RIP fffffa6e on OUT DWORD
CF8=800000dc, before servicing that instruction. Exit code 3 deliberately means
unsupported access, not successful firmware boot. Source, executable, image
and output hashes and the ten-second external timeout are recorded in
`logs/whp-link-reset-probe.json`; raw output is in the adjacent `.log`.

Original instructions show the following CFC write would use the low TSC value
saved in XMM2, followed by CF8=8000fad0 and a CFC write of the high value from
XMM1. The pinned published `store_initial_timestamp` source names these
host-bridge SKPAD and SATA SP. Intel 326776-003 section 14.1.45 independently
defines SATA D0h as a 32-bit software scratch register. The published source
and limits are pinned in `link-reset-entry-inventory.json`. No register model
was inferred from an arbitrary nearby definition or added to bypass this stop.

Build with:

```powershell
clang -std=c17 -O2 -Wall -Wextra -Werror vmm/tools/whp_link_reset_probe.c -lwinhvplatform -o vmm/build/whp-link-reset-probe.exe
```

Before running, require AP SHA-256
`3867f2efe74abf5b252885955cc8f62e877085bc07d65f7545e4872cf3c05c90`.
Run `vmm/build/whp-link-reset-probe.exe images/link-stock-ap.bin` with an external
ten-second subprocess timeout; WHP execution can otherwise retain control.
The focused build succeeded and the probe returned the expected explicit stop.
No production device code changed, and no full suite was rerun for this probe.

The next required model is PCI configuration routing and the evidenced
scratchpad registers, followed by the bootblock's chipset configuration.
This checkpoint does not establish original firmware stage transition,
Verified Boot, kernel selection, or original Link storage discovery.

## Published host-bridge scratchpad contract

Intel [326769-004, section 2.5.37, printed page 79](https://www.intel.com.tw/content/dam/www/public/us/en/documents/datasheets/3rd-gen-core-family-mobile-vol-2-datasheet.pdf)
identifies PCI 00:00.0 DC-DFh as SKPD: all 32 bits are read/write software
storage, reset to zero, with no hardware functionality. The table labels its
reset/power domain Uncore. The configuration summary on page 45 independently
lists the same address, reset value and access type. The PDF hash and exact
source location are now pinned in `link-reset-entry-inventory.json`.

This resolves the earlier missing host-bridge definition. The published
bootblock calls it SKPAD; the datasheet calls it SKPD. Both identify D0:F0 DC.
The previous SATA SP source independently covers D31:F2 D0. These are distinct
registers with distinct owners; neither is LPC BIOS_CNTL at D31:F0 DC, nor the
MCHBAR sticky scratchpad.

The next implementation can retain arbitrary firmware-written timestamp data
in these documented storage registers instead of accepting and discarding
writes. Initialize host-bridge SKPD to its documented reset value when creating
the reset fixture. Do not infer warm-reset or AHCI-reset behavior from that
initial value: the applicable reset domains must be modeled separately. PCI
configuration routing and unsupported-access stops must remain explicit.

No device code changed or firmware execution advanced for this evidence update.
The observed stop remains OUT CF8 at fffffa6e until the documented interfaces
are implemented and tested.
