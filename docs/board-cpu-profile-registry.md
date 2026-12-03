# Board CPU profile registry

[`board-cpu-profile-registry.json`](board-cpu-profile-registry.json) contains
one CPU assignment record for each of the 144 local recovery-image identity
records in [`all-board-identity-index.json`](all-board-identity-index.json).
Every board record currently leaves vendor, family, model, stepping, CPUID
signature, feature set, and runtime profile ID null. This is intentional:
ROOT-A `config.yaml`/FRID/SKU records identify ChromeOS products and models,
while `modules.builtin`/`modules.dep` identify packaged drivers; neither
establishes the physical processor or complete CPU behavior for that image.
The current `boards/*/board.json` CPU profile labels describe emulator
experiments and are not sufficient evidence to fill the board registry.

## Conditional Link reference

The registry records a Link CPU candidate separately from board assignments.
ChromiumOS's Chromebook Pixel (2013) page names the 2013 Link product and
lists an Intel Core i5-3427U. A published Dell XPS report in the local
[`link-cpu-reference.json`](link-cpu-reference.json) names the same CPU SKU and
reports CPUID signature `000306A9`. The signature decodes to family 6, model
`0x3A`, stepping 9. The CPUID sample is from another machine, not a physical
Link board or the exact recovery image, so these values remain a conditional
reference only and are not copied into Link's board record.

Sources and hashes are pinned in the registry:

* [ChromiumOS Chromebook Pixel (2013) device reference](https://www.chromium.org/chromium-os/developer-library/reference/development/developer-information-for-chrome-os-devices/chromebook-pixel/) — product-to-CPU SKU association.
* `docs/link-cpu-reference.json`, SHA-256 `3562080e3865e40bb668cae19f5f936b82b9fb0f98fa73f048902a9c5e60036c` — same-SKU CPUID sample from Dell XPS, not Link.
* `docs/all-board-identity-index.json`, SHA-256 `f23d26cdaa9deb190a5d0a5b713f924344f1ded75cd152995d50f737430a6320` — board/release/recovery-image coverage.
* `logs/all-board-recovery-downloads.json`, SHA-256 `a7dbac14299017033b1b8a703dfd30c72b9821c512f4010bce90b757230f4f44` — local artifact provenance.

## Reproduce

From the repository root:

```powershell
python tools/build_cpu_profile_registry.py
python tools/validate_cpu_profile_registry.py
python -m unittest tests.test_cpu_profile_registry -v
```

The validator checks exact image-record coverage, duplicate/conflicting
assignments, source hashes, CPUID signature decoding, and vendor-specific
feature consistency (`VMX`/`SVM`/`OSVW`). It prevents unresolved or conditional
fields from being used as a promoted profile. The tests include synthetic
confirmed identities only to exercise these validation rules; they are not
board evidence. This registry changes no runtime CPU behavior and claims no
guest boot milestone.

The next evidence gate is a trustworthy, board-specific CPUID identity from a
matching device or its original firmware/build provenance, followed by
validation that the selected execution backend implements the advertised
features, MSRs, microcode-signature behavior, and topology. Until then, a
vendor-string override alone is not a CPU profile.
