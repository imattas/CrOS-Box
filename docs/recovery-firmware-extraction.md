# Recovery-image firmware extraction inventory

On 2026-12-02, the existing read-only firmware extractor processed the ten
Google ChromeOS recovery images preserved in `images/`. It unwrapped recovery
ZIPs, parsed each image's ROOT-A updater package, and extracted AP/EC firmware
payloads into the ignored `images/recovery-firmware/` directory. It did not run
the firmware updater or change any recovery image or guest partition.

The local manifest at
`images/recovery-firmware/manifest.json` records each recovery SHA-256, updater
SHA-256, board, archive member, extracted size, and payload SHA-256. The
extraction produced 545 AP/EC records across the ten recovery images. Some
images contain many board variants, so the record count is not the number of
recovery images or unique boards.

`tools/extract_recovery_amd_roms.py` then validated every manifested AP image
and searched it for bounded, checksum-valid AMD PCI option ROMs. It examined
544 distinct AP dumps and found 45 board/hash copies with PCI IDs `1002:15d8`,
`1002:15dd`, or `1002:98e0`. The full per-ROM provenance and offsets are in the
ignored `logs/recovery-amd-rom-inventory.json`.

Notable results:

* The preserved Zork/Gumboz AP SHA-256 is
  `84af3e24d8220155ff398c5227f5fea9f934060f314df8c8210b5574fa5186ec`.
  It contains checked `1002:15d8` and `1002:15dd` ROMs, matching the existing
  Gumboz option-ROM artifacts.
* The unpacked Grunt recovery image SHA-256 is
  `c2d4b2792488300cec8ebcc7f9ab19bed26103fb11c7d59dc61cac190f9940af`.
  Its extracted Grunt AP image contains three identical 65,024-byte `1002:98e0`
  ROM copies with SHA-256
  `4653b8bda2ba66be226043d392c99ce598303fe612d112254f118fd65e5a5dcc`.
* The Stoney ROM identity remains distinct from the Gumboz Picasso IDs. It does
  not establish Grunt's `1002:98e4` runtime fuse value, matching VFCT contents,
  or successful AMDGPU initialization. Gumboz ROM data likewise does not
  establish the unknown NBIO STRAP0 value or the complete VRAM contract.

The images were downloaded from Google-hosted URLs listed by the
[cros.download recovery catalog](https://cros.download/recovery), an unofficial
catalog. The recovery archives and extracted firmware remain local, ignored
research inputs; no proprietary firmware payload is committed. The MrChromebox
[`download-fullrom.sh`](https://github.com/MrChromebox/scripts/blob/main/download-fullrom.sh)
is a separate source for MrChromebox replacement firmware, not for these
Google recovery payloads.

Reproduce the extraction and scan with:

```powershell
.venv-tools/Scripts/python.exe tools/extract_recovery_firmware.py
.venv-tools/Scripts/python.exe tools/extract_recovery_amd_roms.py
```

These results provide original firmware/ROM inputs for inspection. They are not
dynamic GPU register dumps and do not demonstrate guest graphics or a desktop.

## Recovery KERN-A signature checks

The read-only `tools/verify_recovery_kernel.py` tool validates both GPT copies,
locates a bounded FMAP/GBB recovery key, and checks the complete KERN-A
keyblock, preamble, and body with the pinned native vboot implementation. Its
FMAP parser accepts the documented legacy 1.0 and current 1.1 layouts; Link's
8 MiB AP uses 1.0, while the other listed APs use 1.1. The [ChromiumOS FMAP
guide](https://chromium.googlesource.com/experimental/website/+/15147f1fa514493d565ecbc160e339218fe5b95e/site/chromium-os/firmware-porting-guide/fmap.md)
documents the 1.0 image layout, and the [coreboot FMAP reference](https://doc.coreboot.org/lib/flashmap.html)
defines the header, area offsets, and area table.

All eight pairs below passed the recovery-key check. AP images for Link, Eve,
Gumboz, Brask, Brya, Hatch, and Grunt came from the respective recovery image's
own firmware updater bundle; Rammus used the separately extracted Leona stock
AP. The Rammus AP profile may not match every device covered by the Rammus
recovery image.

| Profile | AP SHA-256 | Recovery image SHA-256 | KERN-A SHA-256 | GBB recovery key SHA-256 |
| --- | --- | --- | --- | --- |
| Link | `3867f2efe74abf5b252885955cc8f62e877085bc07d65f7545e4872cf3c05c90` | `577740062673923b63e03558171863ef8c17ea4194dd69f835a54126c8f48571` | `b6aabf0f2e38ccf77ba79e443f9e546c9306f561279dda5b0ebceedef418456b` | `b66d952469e34f7856e57a8e0398c421c048e95456147c59996de46a5f07fc82` |
| Eve | `c0b59a24a80ea6c2b7eb387632fd80f959ffe9bbbbc8a50e48375d648fda2e32` | `3931aa759548795818b08498946c16e5467be21ca98b83d4c3104beb15c8bb78` | `3f04ed151097bdb7adf85272b25d49e78fa8a9f0437f96a9520f22d03ad1c1a2` | `d2f5563718f90687d4241c2ad7b433fc7255c871cb607775536186ce8b7d5eac` |
| Gumboz / Zork | `84af3e24d8220155ff398c5227f5fea9f934060f314df8c8210b5574fa5186ec` | `08fd74a0f6a096f1aea8d488efd023b51335afd59b22bf3931aeaeef17878968` | `b1638176636305fa8738b08ca5eb0760eef9f0c10c479f4394e0b95f291977fc` | `75d736644ec623bc59268028923a2d3497d64b55b156d43ebfe29a0e8d0c4db6` |
| Brask | `d497bec0cab4f676d810b1f983400bd6a1df0d8af600857b099b0d7178c413be` | `0646e7126bb27e615f449783b21f0dd01ccc1194c9911aaeab470fd9e0d8958d` | `c6d7f4c42112dfa01c955ad4606678c9db01bc21eb97bbda99e41d7dda01f77e` | `215b7aef6d52d441fe08ba595ae480082f846af5be1e5be439fbc2ac528a3a0d` |
| Brya | `29d04eab257c5cc3435549b5409cd9298d2705faa3dbc115ae77a745c1eb263a` | `45268d820dfdb023ef8c68665c80ecdc4e09a200ed6e376f7344a6f74143f143` | `1dba47614ba74bbdb8992a2ed81b7d821de2e6453f1126788339ec297f585a1f` | `2244bc22cf78f1032538fa4820fc6217e80a103e784327140c70e7518e0e118e` |
| Hatch | `f256edae02e71454d4a976c18c8f75a353453ad8ef1de0d37eb1fc56c5b501fd` | `c7e35c901f70eee78ac5b05e8c2ab5238ad39d41d70a8524577dc21f285f3952` | `fcc83580d1d4e1e4ca31aee4d939aa6be2403af48406bfcf9f323f280a3c9147` | `408efadfb416ad9d88e20db883ba59749627617e1a257648307a47cf7ddc3a1a` |
| Grunt | `12bb51df969ac05853ec70e5793ca1cb7b67a1b4a9228c845fb55f37d8738ec4` | `c2d4b2792488300cec8ebcc7f9ab19bed26103fb11c7d59dc61cac190f9940af` | `05d29b12196a737bf2a6d30b40f7de20b32fe98dd846f17e7e0583bee200c8f6` | `6b59bfafda69c02187d48d36450079ed0923d936de75ac2650d3e55ce68c204f` |
| Rammus / Leona | `6e8d551811667a15eddddcf5a5eacb4b8e8f983e015ea42e944e224462eb152f` | `8fce4ca402aa5e1732526fcc83ce5d67c169777f00eac23c38678c87dce8ab28` | `db912d76ae9d477ff62cff7e2d0972759cad994dd3bbad856370503e9bd2d9ff` | `a6f137aea280c26fdbcc3156bb3d8091b4028bf912c71a7cf2c32252d729d15a` |

These checks prove recovery-signature validity under the supplied AP recovery
keys only. They do not authenticate the AP images, verify normal-mode firmware
selection, test rollback handling, boot firmware, establish dm-verity, or
demonstrate guest login. Link, Eve, Zork, Brya, Hatch, and Grunt also use
multiple firmware profiles; the board-level result must not be generalized to
every device variant in each family.
