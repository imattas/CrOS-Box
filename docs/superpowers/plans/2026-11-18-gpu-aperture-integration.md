# GPU aperture integration plan

Goal: connect the memory BARs, NBIO backend and register access mechanism in one
handler for later WHP memory callbacks. Caller supplies validated hardware-profile
inputs; this step does not invent a PCI identity or attach a GPU to the guest.

- [x] Test decoded framebuffer and register transactions across distinct BARs,
  memory-enable gating, relocation, boundary failures and overlapping apertures.
- [x] Add amd_gpu_apertures.h/.c owning the three BAR descriptors, NBIO state and
  register transport. Doorbell accesses reject because no GPU engine exists yet.
- [x] Include native tests in the Windows build, review and run the full suite.

No PCI header, interrupt delivery, doorbell completion, driver probe, rendering
or graphical login is claimed. Synthetic test addresses/straps are not board data.

Validation: focused native test passed; static review found no defects, and its
suggested disabled-write and backend-init failure cases were added and passed.
Full Windows suite exited 0 with its passing marker in
logs/native-suite-gpu-apertures.log.
