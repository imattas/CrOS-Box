# PCI power gating and PCS OOB retry control

An optional `ahci_pci_bind_retry` connects PCS ORM (bit 15) to the modeled timed
failed-OOB reset owner. Intel 326776-003 section 14.1.35 defines ORM=0 as no
retry after OOB failure and ORM=1 as continuing to retry. No register write is
accepted as support until the PCI owner is explicitly bound. Existing unbound
models still reject ORM=1.

Binding follows PCS handoff binding and precedes PCI command programming. It
requires quiescent reset/command state and a caller-selected interval meeting
the SATA optional-recovery lower bound of 10 ms. This is a virtual scheduling
parameter, not a physical HM75 timer observation. Changing ORM while reset or
command work is active stops atomically; behavior for live policy changes has
not been derived. Enable-bit changes remain unsupported.

The scheduler routes actual PHY spans, explicit host HP2/HP5 entry events and
known quiet intervals through the new PCI wrappers. ORM=0 advances idle clocks
without restarting. ORM=1 invokes the coordinated HBA retry after the selected
interval. D3hot freezes PHY and reset work. MSI delivery failure stops later
scheduling; if delivery fails after a PHY event, the event and its derived PCS
presence latch remain committed. The wrapper does not retry failed delivery.
PHY signaling is autonomous from PCI MSE/BME; DMA and interrupt delivery retain
their separate gates.

PCS byte/word writes share one state. A low-byte write does not lose ORM in the
high byte; presence remains read-only. The helper's power reset clears ORM while
preserving the owner's capability binding. AHCI HR continues to preserve PCS.
This is not a complete cold-reset or FLR implementation.

`test_ahci_pci_retry.c` exercises ORM disabled/enabled, byte writes, D3 suspension
and D0 continuation, rejection of a live policy change, actual renegotiation and
FIS publication, and a failing MSI sink. The failing delivery test checks that
real COMINIT presence survives and no subsequent scheduling advances state.
The HBA tests separately cover all four failed phases, repeated retries and
reset-epoch overflow atomicity. These are permanent Windows regressions.

Limits: the runtime still needs attachment and scheduling. Host wait events are
explicit and cannot be inferred from config reads. Asynchronous signal reception,
low-power resume recovery, active-link loss and ALIGN-timeout retry remain
explicit stops. ORM support here covers the modeled failed OOB trains; it is
not a claim of complete chipset recovery, original firmware execution, stock
Link storage-driver discovery, or a working graphical VM.
