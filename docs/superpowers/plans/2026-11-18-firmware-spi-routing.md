# Firmware SPI routing and original flash attachment

Executed inline. Pinned `amdblocks/lpc.h` and `lpc_util.c` define D14F3xA0,
chip-select controls, range2 decode bit and 64KiB range bounds. Unsupported
controls remain rejected; original guest bytes are preserved.

- [x] Connect base-only configuration to existing `amd_spi`/`spi_nor` models,
  using an explicit immutable 16MiB AP flash and initially disabled mapping.
- [x] Implement CS0 plus range2 ROM decoding after the original firmware requests
  it. Support UC/WP immutable reads/fetches with bounds and routing validation;
  do not claim ROM cache occupancy, prefetch timing or mutable-flash coherence.
- [x] Validate relocation, collisions in both mapping directions, actual SPI
  reads, protected erase failure, ROM range bounds and S3 state restrictions.
- [x] Require explicit AP-flash input in the runner; verify hashes/immutability,
  invalid lengths, and cold/resume traces. Stop at B8 prefetch control after
  894/1400 steps, with zero original-firmware SPI commands at that checkpoint.
- [x] Complete full Windows regressions, commit and refresh reproducibility.

Independent static review found no blocking issue for the current profile. Its
large-RAM ROM collision observation was fixed and tested before the full suite;
the attachment comment was corrected to describe all ROM decode gates.

Full Windows regressions passed in `logs/native-suite-firmware-spi-routing.log`.
