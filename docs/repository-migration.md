# Repository migration notes

This is the first staged architecture commit. It adds board, device, firmware,
profile, and test ownership indexes while preserving the existing `vmm/`
compatibility build root. That choice is deliberate: the build scripts contain
hundreds of explicit source paths, so a physical move is performed one device
family at a time with a focused compile gate instead of a blind bulk rename.

The next source migration candidate is a self-contained GPU family after its
manifest and focused tests are wired to the new path. Until then, `vmm/src`,
`vmm/include`, and `vmm/tests` remain authoritative.

UDL is the first completed physical migration: its implementation now lives in
`devices/udl/`, its focused test in `tests/component/`, and the Windows build
uses those paths directly.

VirtIO GPU is the second migrated family. Its sources and headers are now in
`devices/virtio_gpu/`, its focused tests are under `tests/component/`, and the
build entry point resolves those paths explicitly.

AMDGPU is the next incremental migration. The implementation sources and
headers now live in `devices/amdgpu/`; thin compatibility wrappers remain under
`vmm/src` and `vmm/include` so every existing Windows test command remains
reproducible while its explicit paths are retired. This avoids a risky global
rename and gives each family a build-and-regression checkpoint.

i915 is migrated with the same bounded method. Kaby Lake, Cannon Lake,
Gen8/Gen9, and Ivy Bridge GTT/display sources now live under `devices/i915/`;
compatibility wrappers preserve the existing explicit Clang commands.

The remaining device and runtime families were then moved in one batch:
AHCI/storage, EC, TPM, networking, I2C, input, PCI, serial, SPI, AMD platform,
firmware runtime, and host runtime. Every old C/header path is now a wrapper;
the ownership manifest is the source-of-truth map. This is the fast migration
path: move implementations once, preserve command compatibility with generated
one-line wrappers, then run the existing build and regression gates.
