# Clocking a failed SATA OOB exchange

`sata_handshake_idle` and `sata_phy_idle` let the scheduler advance a known
quiet interval after an unqualified finite OOB train. Previously the handshake
returned WAIT without any operation capable of advancing both the receiver and
PHY clocks while retaining the failed exchange. A future retry timer needs
elapsed modeled time; register reads must not supply it.

The caller supplies absolute time in the existing one-third-nanosecond units.
The operation accepts only a completed failed train (`span == 12`) whose
receiver is inactive and unqualified. It rejects active or held transmission,
completed negotiation, stale generations, backwards time and offline PHYs.
Validation and receiver sampling happen on private copies before committing.
The receiver's existing OOB timing logic processes the idle level. No peer
response, phase transition, ATA operation or retry is synthesized. Calling at
the current time is idempotent. Absolute `UINT64_MAX` is representable; later
transmission still obeys its existing overflow checks.

This is a clock mechanism, not Intel PCS ORM support. SATA 3.0 section 8.4.1
(Table 51, PDF pages 321–322 in the preserved specification) distinguishes
waiting for COMINIT/COMWAKE, optional asynchronous recovery, RetryInterval and
ResumePending. The optional recovery interval is at least 10 ms; resume has
different COMRESET rules. The tests use a 10 ms idle duration to exercise
elapsed time, not to claim Intel's actual timer or enable asynchronous recovery.
Intel 326776-003 section 14.1.35 defines ORM but does not by itself supply this
complete lifecycle. ORM remains explicitly unsupported in the PCI adapter.

The scheduler must know the wire stayed idle for the supplied interval. This
API cannot consume asynchronous incoming bursts, skip unfinished transmitter
spans, or stand in for a host/device PHY state-machine implementation. The
existing paired handshake still represents two powered endpoints and a
serialized exchange. Its RESET/INIT/WAKE phases must not be confused with a
complete independent host state machine when implementing the retry owner.

Permanent tests cover all four failed OOB phases, monotonic and duplicate
timestamps, stale generations, rejection during transmission and after ALIGN,
PHY/handshake/receiver clock agreement, offline rejection, the maximum timestamp,
and successful negotiation following an explicit restart after waiting. They
run through the existing native Windows regression suite. No original Link
kernel or firmware advancement is claimed.

Subsequent optional PCI ORM integration is documented in `ahci-pci-retry.md`.
Its modeled failed-train support does not remove the broader recovery limits
described above.
