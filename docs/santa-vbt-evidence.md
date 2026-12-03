# Coral/Santa VBT evidence

This read-only audit extracts the `vbt-santa.bin` CBFS entry from the Santa AP
image bundled in the original Coral Stable recovery updater. It checks the AP,
compressed payload, decoded VBT and pinned source hashes. It does not execute
firmware or modify any ChromeOS image.

Reproduce on Windows from the repository root:

```powershell
.venv-tools/Scripts/python.exe tools/audit_santa_vbt.py
.venv-tools/Scripts/python.exe tests/test_santa_vbt.py
```

The AP SHA-256 is
`be7a21f9ad0e788726662abffb79436024f4bb9f0c5c0d1409eb0ce3ed3c6af5`. Each of
the `COREBOOT`, `FW_MAIN_A` and `FW_MAIN_B` CBFS regions has one
`vbt-santa.bin` record. The three compressed payloads are identical (1,313
bytes; SHA-256
`85025738814734467cbfbe3736f1ddc2181b7bff33d878b041da0581ded68872`). The
CBFS attributes identify algorithm 1 as LZMA using the SHA-pinned CBFS format
header; decompression produces 6,656 bytes with SHA-256
`3262341e658bdda3a84fcab05616444e7cae23e99d5d1c75b0e919c57689b211`.

The decoded VBT header declares version 100, 48 header bytes, and 6,154 VBT
bytes. The BDB begins at offset 48 and declares version 207, a 22-byte header,
and 6,105 bytes. The checksum over the declared VBT extent is zero modulo 256.
The unchanged `intel_bios_is_valid_vbt()` function and its VBT structures from
the exact kernel commit `f16c23f03eb6` accept the decoded VBT and reject six
malformed inputs in a host-compiled harness. The test shim only supplies host
types, logging and the kernel range-check macro.

Source references:

- [Pinned i915 VBT parser](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f16c23f03eb6/drivers/gpu/drm/i915/display/intel_bios.c)
- [Pinned i915 VBT layouts](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f16c23f03eb6/drivers/gpu/drm/i915/display/intel_vbt_defs.h)
- [ChromiumOS coreboot CBFS compression definitions](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e96fa1256f1cecd38cf9d9bf68b876a8abbd227f/src/include/cbfs.h)

This is configuration evidence for the selected Santa recovery firmware
profile. The same 1,313-byte compressed payload hash is also used by the
`astronaut` and `epaulette` named VBT entries in this AP, so the hash alone is
not unique to Santa. The VBT does not establish the PCI device ID, fuse values,
all chipset topology, or a functioning emulated GPU. No Santa guest boot,
AMDGPU/i915 device probe, DRM device, scanout, or login is demonstrated.
