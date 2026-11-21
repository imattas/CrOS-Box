# Renderer candidate audit after the Eve EGL failure

The live Eve failure required checking userspace rendering support before
downloading another recovery image. This bounded audit inspected 112 public
board/baseboard `profiles/base/make.defaults` paths at the R126 board-overlays
commit recorded in [the manifest](renderer-profile-audit-evidence.json). 108
paths were readable; four failures are retained rather than counted as empty
profiles. No replacement image was identified, acquired or booted.

## Findings and limits

The public `overlay-reven` profile explicitly includes VirGL and LLVMpipe.
Reven is the Flex target and is excluded by the user's requirements. Its
renderer configuration is not permission to substitute Flex for ChromeOS.
The `overlay-amd64-generic` development profile includes LLVMpipe, but that
does not identify a Google Chromebook recovery image with those packages.

Eve's parent file selects the common amd64 ChromeOS profile and chipset-kbl.
The inspected common profile starts with Intel/fbdev video defaults; Eve's
board defaults enable VM-related features including `virtio_gpu`. That setting
does not establish a VirtIO-capable Mesa installation. The original image's
actual module inventory and live missing-library errors remain stronger
evidence than a profile keyword.

This is a public source filter, not an evaluation of every effective Portage
USE flag. It does not resolve every parent, package override, private overlay
or historical release. Therefore it cannot prove that no suitable original
Google image exists. The pinned R126 branch is also not independently proven
to be the exact source snapshot used to build the retained recovery image.
The manifest records exact source URLs, hashes, read errors and relevant
assignments so this work need not be repeated without new evidence.

Do not advertise VirGL support merely to get past discovery: Eve is missing
the required renderer on its default path, and advertising an unimplemented
3D command stream would violate the hardware contract as well.

## Next independently useful implementation

Input is still required for the intended interactive desktop. The original Eve
config enables `INPUT_EVDEV`, `KEYBOARD_ATKBD` and `SERIO_I8042`; it disables
`VIRTIO_INPUT`. The preserved normal-startup log reports direct i8042 probing
and no controller found. The Windows presenter currently forwards no keys.

A documented i8042/PS/2 implementation can therefore advance an actual missing
requirement without inventing GPU responses or replacing guest software. Its
acceptance criteria must include original-driver discovery, controller command
and status behavior, reset/acknowledgement semantics, buffered make/break bytes,
IRQ delivery and real evdev key events. Window focus loss must release held
keys. Unknown commands must remain explicit rather than receiving success
bytes. Host tests alone will not establish original-driver integration.

Follow-up: the [opt-in keyboard implementation](ps2-keyboard.md) now passes
original atkbd/evdev key-event testing. Its incomplete controller/special-key
scope and separate frecon input limitation remain explicit.

This input work does not solve the renderer dependency. A working original
renderer, completed installation, functional graphical login and authentic
firmware boot remain separate unfinished requirements. Preserve the VirtIO
display work and Gumboz baseline while resolving them.

## Validation

Only documentation and source evidence changed. The scan and original kernel
config/log checks ran successfully; no VM code, guest file or hardware state
was changed. No new guest boot or full Windows suite is claimed in this audit.
