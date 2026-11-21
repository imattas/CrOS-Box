# Original-image renderer pathname and export audit

This closes a specific gap in the earlier selected-directory inventory: all
reachable ROOT-A directory entries in the four preserved recovery images were
enumerated, including symlinks and libraries outside `/usr/lib64/dri`.
It does not establish a new working renderer or graphical login.

## Reproduction and safeguards

Run from the repository root:

```powershell
.venv-tools/Scripts/python.exe vmm/tools/audit_renderer_tree.py
```

The tool opens each source image read-only, verifies its previously recorded
SHA-256, checks both GPT copies and selects the unique ROOT-A. It walks real
directories without following symlinks, recording every symlink and its target.
Thus ordinary targets within ROOT-A are visited through their real path, without
symlink cycles or accidentally consulting the Windows host filesystem. Repeated
directory inodes, parser errors and missing tools fail the run rather than being
reported as an empty directory. Mounted filesystems outside ROOT-A are not scanned.

It hashes files matching the recorded pathname filter and inspects selected DRI,
Vulkan and virglrenderer libraries with `llvm-nm --dynamic --defined-only
--format=posix`. These libraries are copied unchanged to a temporary directory
and never loaded or executed. The temporary copies are removed after inspection.
The full JSON output remains in `logs/renderer-tree-audit.json`; the compact
[evidence manifest](renderer-tree-audit-evidence.json) records image hashes,
partition locations, entry counts, library hashes, selected exports and tool
version. No Google binary is committed.

## Results

| Image | Entries visited, including root | DRI driver entry points in inspected libraries |
| --- | ---: | --- |
| Eve 15886.44.0 | 12,049 | `__driDriverGetExtensions_iris` |
| Hatch 16836.33.0 | 12,888 | `__driDriverGetExtensions_iris` |
| Link 10895.78.0 | 12,836 | `__driDriverGetExtensions_i965`, legacy `__driDriverExtensions` |
| Zork/Gumboz 16805.36.0 | 12,955 | `__driDriverGetExtensions_radeonsi` |

No visited pathname contains `swiftshader`, `swrast`, `llvmpipe` or `lavapipe`.
Hatch's driver is `/usr/lib64/libgallium_dri.so`; the absent `dri` directory is
not evidence that Hatch has no Mesa renderer. Its Iris export agrees with the
earlier [Hatch ELF inspection](hatch-candidate.md).

Eve, Hatch and Zork contain `libvirglrenderer`, with `virgl_renderer_*` exports
and no `__dri*` exports in those libraries. That is not the guest Mesa driver
Chrome tried to load. Mesa's [VirGL architecture documentation](https://docs.mesa3d.org/drivers/virgl.html)
distinguishes the host rendering implementation from the guest kernel and Mesa
drivers. The presence of a renderer-server library is insufficient justification
to advertise VirtIO 3D or treat the original guest rendering dependency as met.

This is a pathname and selected dynamic-export audit. It does not inspect every
ELF for statically linked rendering code, unpack nested archives, inspect external
stateful mounts, or prove that another Google recovery image lacks a suitable
renderer. No inference of universal impossibility follows from these four images.

## Validation and engineering consequence

The audit exited 0 for all four images, with no suppressed traversal failures.
No VM device model or guest software changed, and no new guest boot or complete
Windows-suite result is claimed. The preceding full suite at `db7077b` remains
the compatibility baseline; this audit does not promote it into rendering evidence.

Keep the proven Eve VirtIO 2D/console path. Adding VirGL host commands alone still
has no demonstrated guest-side consumer in these images. The next renderer step
needs positive evidence of a compatible original guest renderer, or implementation
of the Intel GPU interface consumed by the packaged Iris driver. The latter is
substantial missing emulation, not a reason to fabricate GPU identity or command
completion. Do not repeat directory searches on these unchanged artifacts as a
substitute for either step.
