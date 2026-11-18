# PCI memory BAR implementation plan

Goal: support the stock kernel's BAR sizing and relocation sequence before GPU
PCI integration. Source: kernel f1167629f209 drivers/pci/probe.c and pci_regs.h.

- [x] Test 32/64-bit BAR sizing, immutable type bits, independent high/low writes,
  byte/word access, relocation above 4 GiB, decode gating and overflow rejection.
- [x] Implement a reusable memory BAR with explicit size/base/type inputs and
  address translation. No GPU identity, profile, ROM BAR, I/O BAR or PCI header.
- [x] Add native build regression, review and run full Windows suite.

No guest integration or successful AMDGPU probing is claimed by this component.

Review found that a 4-GiB 32-bit BAR would produce a zero address mask and be
treated as absent by the stock probe. Added a failing regression, then rejected
that size while retaining 2-GiB support. The corrected full Windows suite exited
0 with its passing marker in logs/native-suite-pci-memory-bar-reviewed.log.
