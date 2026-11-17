# Original ChromeOS graphics failure and available drivers

The installed Google kernel mounts its original verified root, starts `/sbin/init`,
and reaches the stock serial login. The existing `chronos` account can log in with
no password. `sudo -n` requests a password, but the UI/Chrome log files are readable
without elevation. No accounts, guest binaries, boot arguments, or root contents
were changed for this inspection.

`python vmm/tools/probe_installed_services.py` reuses the recorded installed boot
arguments and existing TPM state, adds serial input, logs in, and reads the logs.
It waits four seconds after login so Chrome has time to start. It preserves the
command in `logs/installed-service-probe-command.json` and serial output in
`logs/installed-service-probe.log`. A completed command marker is required; an
echoed command line alone does not count. The guest may restart its serial console
when the failed UI job is restarted, so collection happens before that restart.

## Observed blocking failure

The original Chrome 154.0.8037.154 log reports:

```
FATAL chrome: [ui/ozone/platform/drm/host/drm_display_host_manager.cc:246]
Failed to open primary graphics device.
```

There is no `/dev/dri` directory. Earlier, original frecon reports `No suitable drm
driver found`. The UI process subsequently exits with status 2 and restarts Chrome.
This establishes a missing primary DRM device as an immediate desktop blocker;
it does not establish that graphics is the only remaining blocker.

Other observed errors include missing CPU-frequency sysfs files in crash reporting,
unavailable pstore-pmsg support, and TPM NV authorization/locking failures during
encrypted-state initialization. The reference engine defines the observed decimal
329 as TPM_RC_NV_AUTHORIZATION and 328 as TPM_RC_NV_LOCKED. They must be diagnosed
as real security-state issues, not changed to success responses. Reaching `TPM ready`
does not establish successful key finalization or all ChromeOS security services.
The later [TPM OS handoff change](tpm-os-handoff.md) fixes this particular NV
authorization mismatch and demonstrates key reuse; the graphics failure remains.

## Exact image inventory

Run `.venv-tools/Scripts/python.exe vmm/tools/inspect_graphics.py`. It hashes the
entire recovery image against the preserved expected SHA-256, opens ROOT-A read-only,
and writes `logs/stock-graphics-inventory.json` with kernel-module inventories,
directory listings, and graphics-library hashes.

The original kernel has AMDGPU and its helper modules built in. It also has the
USB `udl` display driver, while `evdi.ko.gz` appears in the loadable module inventory.
No VirtIO GPU, Bochs, Cirrus, vmwgfx, or simpledrm device driver appears in those
inventories. The `/usr/lib64/dri` directory contains only `radeonsi_dri.so`.
The original Radeon Vulkan library and minigbm are also present.

The [release-R154 minigbm helper source](https://chromium.googlesource.com/chromiumos/platform/minigbm/+/34003c9c8b50661346e49b06389a028ce970f539/minigbm_helpers.c)
marks `udl` and `evdi` as display/USB/**blocked**, and excludes blocked devices in
primary-device selection. This is pinned release-branch source, not a demonstrated
source-to-binary match for the installed minigbm library. Together with the image
inventory, it gives no established stock primary-rendering fallback through these
USB drivers. Their presence alone is not proof of a usable desktop GPU path.

## Original AMD option ROMs

`python vmm/tools/extract_gpu_roms.py` verifies the preserved Gumboz AP SHA-256,
finds the original uncompressed CBFS option-ROM entries, and validates their PCI
headers, lengths, identities, and byte checksums. Three copies of each ROM in the
AP image agree byte-for-byte. Existing differing output files are never overwritten.

| Original CBFS entry | Bytes | SHA-256 |
| --- | ---: | --- |
| `pci1002,15d8,c1.rom` | 54272 | `7e163ca6016b404b4064d271df1a77960d19aa542d0aaed3beb7fb50595b77de` |
| `pci1002,15dd,c4.rom` | 54272 | `57e34ca58781d979ccff256240502c35ac319defb5aa6f949f516396ce74606b` |

Outputs are `images/gumboz-pci1002-15d8-c1.rom` and
`images/gumboz-pci1002-15dd-c4.rom`; CBFS/payload offsets are recorded in
`logs/gpu-roms.json`. Extraction and byte-checksum validation are not firmware
execution or cryptographic signature verification.

Both ROM variants are bundled in the same AP image. That does not identify which
GPU/revision is physically fitted to this Gumboz SKU. The compatibility manifest
therefore leaves `selected_board_gpu` unset. Before exposing an AMD PCI identity,
confirm its pairing with the chosen CPU/SoC profile, original ROM, and board
configuration. The pinned Dalboz device tree places the integrated GPU behind
the internal PCI 8.1 bridge, with display audio and other SoC functions alongside it.

Next device-model work must implement the selected AMDGPU driver's actual PCI/BAR,
ROM, MMIO, interrupt, memory-management, command-submission, and display contracts.
The recovered ROMs are inputs to that work, not substitutes for a functioning GPU.
No GPU device or graphical desktop has been implemented by this investigation.
