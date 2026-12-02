# Original-board graphics inventory

This read-only graphics inventory covers the four profiles in the table. It
does not copy libraries, modify ROOT-A, or promote a board profile. The
renderer-tree audit and i915 packaging audit were rerun on 2026-12-01. On
2026-12-02, six additional recovery images became available locally and their
AP/EC firmware was extracted separately; their recovery hashes and firmware
extraction results are recorded in
[the firmware extraction inventory](recovery-firmware-extraction.md). The new
images have not yet been added to this kernel/ROOT-A graphics table.

## Locally available images

| Board/profile | Recovery image SHA-256 | KERN-A extracted kernel SHA-256 | GPU configuration evidence | ROOT-A renderer | Early frecon DRM | Status |
| --- | --- | --- | --- | --- | --- | --- |
| Eve / KBL | `3931aa759548795818b08498946c16e5467be21ca98b83d4c3104beb15c8bb78` | `fe891b3686ddfdafdf883a67a6337ac979a239f3682681f5a8abca2c16f54b0d` | `i915.modeset=1`; virtual KBL profile `8086:591e` | `iris_dri.so`; Chrome's VirtIO EGL/Mesa dependency is missing | No: frecon starts before the modular VirtIO GPU driver | Working VirtIO scanout/console only |
| Hatch / CML | `c7e35c901f70eee78ac5b05e8c2ab5238ad39d41d70a8524577dc21f285f3952` | `443325cd49985b0eb7bff3b40f3b551dbdab923e19a6168b13247b5c48efeb66` | `i915.modeset=1`; CML profile `8086:9b41` | `libgallium_dri.so` with Iris export | Not established by the local initramfs audit | i915 path stops at documented `SKL_DFSM` boundary |
| Link / Ivy Bridge | `577740062673923b63e03558171863ef8c17ea4194dd69f835a54126c8f48571` | `73b536f5c0ef2ea51876d7b3df3321726e3ae7b0915886de5fe062e0c4940ab3` | `i915.modeset=1`; Link profile `8086:0106` | `i965_dri.so` | Not established by the local initramfs audit | Software-CPU/MSR path blocked before storage/DRM |
| Zork / Gumboz | `08fd74a0f6a096f1aea8d488efd023b51335afd59b22bf3931aeaeef17878968` | `401573a00be76317723ad5135b29d2fece6292dffc71b0e96a934f81504164d3` | AMDGPU parameters; board IDs `1002:15d8`/`1002:15dd` remain evidence-dependent | `radeonsi_dri.so`; VirtIO renderer not established | Not established; AMDGPU STRAP0 remains blocked | Serial login only |

The Link kernel release is `3.8.11`; the other three are from the 6.6.143
family. The ROOT-A audit found no `swiftshader`, `swrast`, `llvmpipe`, or
`lavapipe` payloads. Eve, Hatch, and Zork contain `libvirglrenderer`, but that
host-side renderer library is not the guest Mesa DRI stack required by Chrome.

## Additional images awaiting full graphics inventory

Recovery images for `dedede`, `octopus`, `grunt`, `volteer`, `brya`, and
`nissa` are now present locally. AP/EC extraction alone does not establish
their kernel hash, initramfs module inventory, ROOT-A module inventory,
renderer dependency set, PCI identity, or early-frecon result. Those graphics
properties remain unverified here rather than inferred from board names or
public profile defaults.

## Evidence boundary

Among the four tabled profiles, none proves an early DRM-capable initramfs and
a complete, matching VirtIO Mesa renderer stack. Eve remains the only profile
with demonstrated original VirtIO scanout and input integration, but its
Chrome renderer dependency is still missing. The additional images must be
audited as internally consistent board profiles before ranking them; no files
from one board may be copied into another.
