# Original firmware LPC initialization

Execute inline with original guest bytes. Pinned coreboot e6103af7ae identifies
PM index/data CD6/CD7, PMxEC controller enable, D14F3 decode registers and port80.
Do not infer Picasso reset values from older-family manuals.

Implement a reusable partial LPC/FCH interface with explicit diagnostic entry
state: LPC disabled, all represented decodes disabled, ACPI-MMIO alias enabled
(consistent with the existing post-DRAM PM1 diagnostic entry). This is not a
physical power-on reset claim. Connect controller/decode bits to downstream
port80 transactions. Unknown register or unsupported activation rejects.

- [x] Add IN instruction bus contract and all immediate/DX widths with tests.
- [x] Model PM index/data, EC MMIO alias and D14F3 decode registers, with shared
  state, atomic rejection, enable gating, and downstream endpoint tests.
- [x] Integrate the firmware platform and execute original LPC initialization.
  Preserve the existing S3 contract by rejecting suspension after unmodeled
  chipset state changes rather than inventing device retention.
- [x] Inspect the next stop, update evidence, full Windows regressions and review.

SPI base changes require connection to the existing SPI controller and flash,
not a writable register detached from routing. No such writes will be accepted
before that connection is implemented. The same module can later replace the
WHP adapter's special-purpose PM/PCI handling; migration is not yet claimed.

Observed: original firmware enables PMxEC and clears PCI offsets 44,48,4C,60,90,
then stops reading SPI base at f80a30a0 (IP0203512f), cold869/resume1375 steps.
Independent static review found no actionable defects; optional missing/rejected
port80 endpoint tests were added and passed after the suite had built the initial
LPC test. No implementation changed during the full-suite run.

Full Windows suite passed: `logs/native-suite-firmware-lpc.log`. All original-image integration tests remained enabled.
