# GPU register access implementation plan

Goal: implement the NBIO 7.0 register access mechanism used by the original driver.
Scope: direct 32-bit BAR accesses and PCIE_INDEX2/PCIE_DATA2 transactions backed
by one register implementation. This is not a GPU profile or complete GPU.
Published sources: kernel f1167629f209 amdgpu_device.c, nbio_v7_0.c,
nbio_7_0_offset.h, vega10_ip_offset.h and soc15_common.h.

- [x] Test direct/indirect coherence, index readback, byte-address units, rejected
  widths/alignment/unknown targets, no state corruption and reset invalidation.
- [x] Add amd_gpu_regs.h/.c with an explicit unsupported return and callbacks
  for actual register semantics. No invented strap value, transfer completion,
  reset default or general register storage. Uninitialized index access rejects.
- [x] Add to Windows build regression tests, run full suite and review.

Integration with WHP PCI enumeration waits for the coherent hardware profile and
register implementations. The component is not advertised to the original guest.

Validation: native component test passed with strict compiler warnings; source
review found no actionable issues. Full Windows suite exited 0 and printed its
all-regressions-passed marker in logs/native-suite-gpu-register-access.log.
