# Native Windows writable installation storage

Continue the full CrOS-Box objective. Preserve original Google recovery media
and install using the guest's original tools onto a separate virtual target.

- [x] Add opt-in NVMe writes with full PRP validation before host writes, bounded
  LBAs, persisted completions, and read-only rejection retained by default.
- [x] Expose a second NVMe PCI controller through `--target IMAGE`, exclusive
  host access, distinct MMIO BAR/IRQ and ACPI routing. Reject aliases of recovery.
- [x] Prove a stock guest can write data that persists in the host target while
  the source image remains unchanged; check invalid DMA and out-of-range writes.
- [ ] Inspect original installer options, prepare a new blank virtual disk, run
  the original installer, and verify the installed GPT/filesystems before booting.

No host physical disks are attached. Only regular image files are supported.
The original image stays read-only. Native Windows is the runtime host. Device
write tests must verify persisted bytes, not just successful completions.

## Current installation evidence

The original installer ran in the unmodified recovery guest on Windows, created
primary/backup GPT with verified CRCs, and formatted journaled STATE. It exited 1
at clear_tpm_owner_request because VDAT is absent. ROOT-A/B have not been installed.
The 64 GiB images/cros-box-installed.img is a partial target, not a bootable OS.
Original recovery SHA256 rechecked unchanged against sources.json.
Next dependency: implement development-mode verified-boot shared-data/NVRAM
interfaces accurately, then rerun the original installer on this virtual target.

Verification: five native C test groups, two sparse-disk creation tests, and
seven real Windows integration tests pass. Independent review found no blocking
correctness or host-file-safety issue; reviewer separately reran NVMe and creation
tests. The installer failure remains an incomplete goal dependency, not a pass.
