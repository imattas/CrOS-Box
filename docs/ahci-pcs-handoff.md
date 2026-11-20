# PCS firmware handoff through the PCI adapter

The optional `ahci_pci_bind_pcs_handoff` connects the existing PCH PCS state
model to configuration bytes 92h–93h. Intel 326776-003 section 14.1.35
(PDF pages 587–588) requires firmware to enable supported SATA ports before
handing control to an AHCI OS. This binding represents that explicit handoff;
it is not the documented cold-reset value of zero.

Binding requires quiescent engines, all PHYs bound, no PCI command programming,
no enabled MSI/global interrupts, no pending global reset, and an eligible-port
mask equal to the HBA's implemented mask, with at most six ports. The current
subset cannot represent additional enabled but unmodeled physical ports.
Binding enables those ports but does not set presence, run diagnostics, change
ATA readiness, or claim to reproduce Link's complete firmware handoff state.

Byte and aligned word accesses share the existing PCS state. Presence and
reserved fields are not writable. Writes preserving eligible enable bits are
accepted. Enable changes stop without changing PCS, PHY or ATA state;
they need a future owner for transport cancellation and detection. ORM=1 now
requires the separate timed-retry binding described in `ahci-pci-retry.md`.
The adapter does not silently disable a register bit while leaving its link
running. No capability chain or PCI identity is advertised by this change.

After a PHY event, the serialized owner calls `ahci_pci_pcs_observe` with that
PHY's generation. It validates the generation against the HBA and derives
presence from the actual PHY status: DET=1 (observed COMINIT) or DET=3
(negotiated communication). The existing PCS helper latches detection and
retains it when later observing absence. No config read advances detection.
D3hot and delivery-fault states reject observation. AHCI HR retains PCS while
invalidating old PHY event generations. Production runtime attachment must
route PHY events through this API; this patch does not add that attachment.

Validation: `vmm/tests/test_ahci_pcs.c` exercises the PCI path, actual digital
PHY negotiation, stale event rejection, read purity, RO/byte semantics,
unsupported changes without partial mutation, and HR retention. It is included
in the native Windows suite. This is component evidence, not execution of
Google's AHCI driver or demonstration of Link gates L1–L3.

Published driver context is pinned in `docs/link-ahci-probe-reset-audit.json`.
The original driver reads PCS and ORs its port map when required. The
already-enabled handoff supports its read/no-change branch. The branch that
needs an enable transition remains unsupported. Original firmware also sets
ORM in the pinned SATA initialization source. The optional retry binding now
connects that bit to modeled failed-OOB retries, but does not claim to execute
that firmware path or establish the physical controller's exact retry interval.
