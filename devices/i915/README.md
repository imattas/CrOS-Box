# Intel i915 profiles

Current implementation: `devices/i915/*.c` and `devices/i915/*.h`.
The old `vmm/src` and `vmm/include` paths are compatibility wrappers while
the native Windows build is migrated family by family. Eve and Hatch topology,
reset, and display gaps remain explicit.
