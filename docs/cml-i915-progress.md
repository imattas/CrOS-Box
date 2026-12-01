# CML i915 integration progress

This document records the opt-in Comet Lake (`8086:9b41`) graphics path and
the boundaries established by original Hatch guest execution.

## Validated contracts

* The CML ACPI PCI resource window is `0x40000000-0xfebfffff`, avoiding the
  1-GiB guest RAM range.
* PCI enumeration now exposes the CML host bridge at `00:00.0` (`8086:9b44`,
  class `060000`), the GPU at `00:02.0` (`8086:9b41`, class `030000`), and a
  CNP-compatible LPC/PCH identity at `00:1f.0` (`8086:a305`, class `060100`).
* The host bridge exposes bounded command and MCHBAR state. It is not a full
  chipset model.
* The GPU exposes the documented firmware-assigned BARs, CML stolen-memory
  profile, GGTT/GMADR translation, and opt-in GVT/PVINFO ABI.
* `FPGA_DBG` (`BAR0+0x42300`) follows the pinned GVT/i915 behavior: reads
  return modeled state and writes clear `FPGA_DBG_RM_NOCLAIM` (bit 31).

## Original guest result

The installed, unmodified Hatch kernel reaches i915's GVT/PVINFO detection and
passes the host-bridge lookup. It then reads `FPGA_DBG` successfully. The next
guest access is `SKL_DFSM` at `BAR0+0x51000` and remains an explicit unsupported
MMIO stop. The register's bit definitions are public, but a matching Hatch
reset/fuse value has not been established; no value is fabricated.

This is component and guest-integration evidence only. It does not demonstrate
AMDGPU initialization, DRM availability, or a graphical login.

## Tests

* `test-cml-gpu-pci.exe`: CML PCI identity, BARs, host bridge, stolen memory,
  GGTT, GMADR, PVINFO, and FPGA_DBG behavior.
* `vmm/build-windows.ps1`: complete native Windows regression suite passed.
* Original installed Hatch guest: reached the documented `SKL_DFSM` stop after
  successful PCI/PVINFO/FPGA_DBG progress.

## Next dependency

Obtain a board/build-matched CML `SKL_DFSM` reset value, or select a target
profile whose fuse state is documented. Then implement only the established
read/write semantics and rerun the original guest.
