# Intel i915 profiles

Current implementation: `devices/i915/*.c` and `devices/i915/*.h`.
The old `src` and `include` paths are compatibility wrappers while
the native Windows build is migrated family by family. Eve and Hatch topology,
reset, and display gaps remain explicit.

Babymega has a separate identity-only candidate in `babymega_i915_identity.c`.
It models only documented PCI function matching, `8086:5A85`, and the VGA base
class byte. It does not model BARs, revision/subclass/prog-if, MMIO, OpRegion,
or GPU behavior. No original guest i915 initialization is claimed.
