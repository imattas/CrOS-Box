# All-board ChromeOS identity config inventory

The read-only scan in [inventory_board_identity.py](../tools/inventory_board_identity.py)
reads `config.yaml`, `model.yaml`, and `identity.bin` metadata from ROOT-A in
each of the 144 downloaded official recovery images. The detailed, per-image
file hashes and all distinct identity maps from the compiled `config.yaml` are
in [all-board-identity-index.json](all-board-identity-index.json).

## Findings

| Check | Result |
| --- | ---: |
| Recovery images scanned | 144 |
| ROOT-A `config.yaml` present and parseable | 61 |
| Images with at least one FRID identity | 59 |
| Images with at least one SKU identity | 45 |
| Images whose identity maps omit SKU | 16 |
| Images whose identity maps omit FRID | 2 |
| Read errors | 0 |

`config.yaml` was absent in 83 images, mostly older recovery builds that predate
this packaged configuration format. The two images with identity maps but no
FRID are Hana and Reven. The index preserves every distinct FRID/platform/SKU
combination, including sentinel and fallback entries; it does not reinterpret
SKU values or select one model for a multi-product board.

Nautilus illustrates why the complete set matters: the standard model config
uses `Google_Nautilus`, platform `Poppy`, and SKU 0, while a separate config
matches older firmware that exposes no SKU. Its AP image's `RO_FRID` contains
`Google_Nautilus.10431.107.0`. Those are original image/config facts; they do
not establish CrOS-Box's runtime ACPI FRID, SMBIOS SKU, board devices, or
verified-boot state. The current VMM still publishes a Gumboz identity on its
generic path.

## Reproduce

Run from the repository root with the pinned `.venv-tools` environment:

```powershell
.venv-tools\Scripts\python.exe tools/inventory_board_identity.py
.venv-tools\Scripts\python.exe -m unittest tests.test_inventory_board_identity
```

The image SHA-256 values are read from the existing download manifest; hashes
for the three extracted ROOT-A metadata files are computed from their contents.
This inventory does not boot a guest or infer runtime hardware identity.
