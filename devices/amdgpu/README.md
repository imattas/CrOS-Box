# AMDGPU profiles

Current implementation: `devices/amdgpu/*.c` and `devices/amdgpu/*.h`.
The old `vmm/src` and `vmm/include` paths are compatibility wrappers while
the Windows build is migrated family by family. Gumboz STRAP0, VRAM mode,
and ASF01 remain evidence-blocked; no fabricated values are allowed.
