# NBIO memory backend implementation plan

Goal: supply functional NBIO memory-control registers to the shared GPU register
access component. Sources: kernel f1167629f209 nbio_v7_0.c, gmc_v9_0.c,
nbio_7_0_offset.h, nbio_7_0_sh_mask.h and vega10_ip_offset.h.

- [x] Test explicit strap input, actual backing size in MiB, independent FB read
  and write gates, direct/indirect coherence, bounds and rejected register writes.
- [x] Implement amd_gpu_nbio.h/.c with caller-owned backing memory and explicit
  initial FB_EN/strap inputs. Unknown registers and unsupported writes reject.
- [x] Add native build tests, source review, and run full Windows regression suite.

No fitted GPU profile, hardware reset defaults, memory translation, GPU execution,
PCI integration or desktop compatibility is claimed. The model does not implement
all NBIO registers, and supplies no ready/completion bits for absent engines.

Validation: strict native compilation and component tests passed; source review
found no actionable findings. Full Windows suite exited 0 and printed its final
passing marker in logs/native-suite-gpu-nbio-memory.log.
