# AHCI mode control

The HBA now has two explicitly selected construction modes. Existing
`ahci_hba_init` callers retain AHCI-only behavior (CAP.SAM=1, GHC.AE fixed at
one). `ahci_hba_init_mode(..., false)` selects a partial switchable controller:
CAP.SAM=0, GHC.AE initially zero, writable, and cleared by HBA reset.

The contract comes from Intel 326776-003 sections 14.4.1.1–14.4.1.2,
PDF pages 608–609, and AHCI 1.3.1 section 10.4.3. Extracted text is preserved
in `downloads/intel-ahci-mode-source.txt` and
`downloads/intel-ahci-1.3.1-msi-reset.txt`. Intel requires software to set AE
before accessing other AHCI registers. In this partial implementation those
other accesses explicitly stop when AE is zero; no value for their unspecified
disabled-state behavior is invented.

AHCI command scheduling, receive DMA, and reset-response publication wait while
disabled. PHY reset can progress independently. HBA reset clears AE/IE and
retains the command-list/FIS DMA bases according to the existing reset model.
The switchable model rejects AE programming while HR is pending. Quiescent
disable is supported; disabling a running engine, active receiver, pending
reset, queued transfer, or interrupt stops without changing state. These
rejections are implementation boundaries, not claims that hardware rejects
the same write. Enabling IE while leaving AE zero is also unsupported.

The original preserved Link `libahci.c` calls `ahci_enable_ahci` before reading
CAP, and again after controller reset. The new state transitions support that
sequence at component level. No original driver execution is claimed.

The PCI adapter can now be initialized with AE zero: it validates GHC instead
of requiring a PI read before AHCI has been enabled. This does not attach the
adapter to Windows or supply its missing PCI identity/capability/PM personality.
Legacy IDE commands are not implemented. The switchable option must not be
presented as a complete HM75 controller merely because CAP.SAM is zero.

`test_ahci_mode.c` checks enable, disabled access/dispatch, atomic rejection of
live disable, HR state and DMA-base preservation, asynchronous reset completion,
autonomous PHY progress, and default AHCI-only construction. It initially failed
to compile because the new constructor did not exist, then passed after the
implementation. The full Windows build includes it.

Read-only review found no actionable correctness defects and requested broader
integration coverage. The test was expanded to initialize the PCI wrapper with
AE zero, program MSI, exercise register writes through BAR MMIO, reject disable
with a pending interrupt, and complete PHY negotiation with AE zero without
publishing receive DMA or an MSI. Reset diagnostics resume after re-enabling.

The full Windows suite completed with exit 0 and its final success marker in
`logs/native-suite-ahci-mode.log`. Its C phase ran the initial mode test.
The expanded test was then rebuilt and passed separately, recorded in
`logs/ahci-mode-expanded.log` and `.exit`. Device implementation was unchanged
between those runs. `logs/ahci-mode-validation.json` pins the final source,
test executable and evidence hashes. None of these results establishes Link
driver binding, disk discovery, a root mount, or a firmware handoff.

## MSI prerequisite correction

Intel 326776-003 sections 14.1.30–14.1.31 (pages 583–584) explicitly require
software to disable MSI before legacy operation. The initial switchable test
incorrectly enabled MSI while AE was zero and allowed quiescent disable with
MSI still enabled. The PCI wrapper now rejects a new MSI enable when AE is
zero and rejects voluntary AE clearing when MSI remains enabled. Both stops
occur before mutation. These are unsupported model transitions, not a claim
that physical hardware faults on software violating its programming rules.

HR remains a distinct operation: it clears AE and IE but preserves PCI MSI
configuration. The regression verifies this and the subsequent absence of MSI
delivery during disabled reset progress. Existing AHCI-only behavior is
unchanged. Guest mode-register accesses must use the PCI wrapper; direct HBA
calls have no PCI state and cannot enforce the MSI prerequisite.

The new initial-enable assertion failed before the correction and passed
afterward. Read-only review found no actionable defects in the guards or
their reset exception. Earlier validation artifacts above describe the initial
mode implementation; the correction is validated separately.

The correction's full Windows suite completed with exit 0 and the final success
marker in `logs/native-suite-ahci-msi-mode.log`, with its exit recorded in the
adjacent `.exit`. This run includes the updated mode regression.
