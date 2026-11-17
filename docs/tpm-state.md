# Persistent Windows TPM and original ChromeOS execution

The Cr50 device now accepts an optional real TPM2 command engine. The Windows
VMM routes generic I2C events to the separate Cr50 slave, which calls the engine.
Neither DesignWare nor GPIO implements TPM commands or persistent security state.

## Creation, reopening, and reset

- `--tpm-create NEW_FILE` explicitly manufactures a fresh software TPM and refuses
  an existing path. `--tpm-state FILE` only opens an existing valid state file.
- The file remains exclusively open, including over diagnostic platform resets.
  Missing, locked, malformed, truncated, wrong-size, or unfinished state is rejected.
  Existing files are never silently manufactured, repaired, or overwritten on open.
- `tpm_store.c` uses Windows CNG system entropy, with no deterministic/rand fallback.
  Engine entropy or storage failure is sticky and stops successful command handling.
- Each successful NV commit writes and flushes the payload, then writes and flushes
  its checksum-bearing header. Interrupted writes can make the file unusable;
  atomic recovery of the previous generation is not implemented.
- Reset preserves NV and resets volatile engine state. With `--tpm-os-handoff`, a
  separate diagnostic policy sends real Startup, SelfTest, and platform-hierarchy
  disable commands before guest execution. Otherwise the original kernel sends Startup.
  Neither mode executes Chromebook firmware. See [handoff evidence](tpm-os-handoff.md).
- Cr50 registers, engine lifecycle, and storage remain separate layers. The engine
  has process-global state and requires serialized access to one active instance.

The 64-byte file header has 16-byte `CrOSBoxTPMNVv2` magic (zero padded), little-endian
payload length at 16, completed-manufacture flag at 20, reserved zeros at 24..31,
and SHA-256 at 32..63 over the first 32 header bytes followed by the NV payload.
Only flag 1 is accepted when reopening. The payload is the pinned engine's 16384-byte
NV layout. Format v2 is bound to the documented reference/profile/ABI; changing that
layout requires a new format or an explicit migration. Experimental v1 files are
rejected. The checksum detects accidental corruption; it is not keyed authentication,
rollback protection, encryption, or resistance to a malicious Windows host.

## Engine profile and regression

The upstream reference defaults allowed 3968-byte responses and RSA4096. An ordinary
ContextSave exceeded the Cr50 FIFO and faulted the VM. The preserved first installed
failure is `logs/cros-box-installed-tpm-profile1-failure.log`.

Google's [Cr50 TPM Implementation.h](https://chromium.googlesource.com/chromiumos/third_party/tpm2/+/f5b68423ff4aef330b0ae4cd7ac2dc0081c69882/Implementation.h)
specifies RSA1024/2048 and 2048-byte command/response limits. The pinned Microsoft
profile now uses those limits, disables RSA3072/4096, and bounds context storage to
2048. This is a compatibility profile, not an exact match of all Cr50 algorithms or
firmware. Other reference-engine capabilities and vendor identity remain visible.
The local Google source checkout has a Windows case-name collision (`TPM_Types.h` /
`tpm_types.h`); it is research material only and is not used to build this engine.

`prepare_tpm_profile.py` checks the reference revision and exact original/expected
file contents before applying changes. Rebuild the libraries after preparation;
header static assertions alone cannot validate precompiled archives.

The permanent Windows suite includes:

- Storage exclusivity, explicit creation, interrupted manufacture, corrupt/wrong-size
  state rejection, persisted writes, and an invalid-handle commit failure.
- Real CreatePrimary → ContextSave → FlushContext → ContextLoad through the Cr50
  register/FIFO callback, plus advertised command/response capacity checks.
- Owner authorization persistence across engine reset and process exit; rejection
  of an unauthorized owner-auth change; real TPM2_Clear, with cleared ownership
  surviving reset and a third process. Same-process reopen/new-store creation also runs.
- Original recovery kernel initialization and original `tpmc` getversion, selftestfull,
  and getrandom. No guest binaries or root filesystem contents are patched.
- Installed original kernel, original dm-verity root, original `/sbin/init`, `TPM ready`,
  and arrival at the serial login prompt with the preserved target TPM state.

The corruption tests do not exhaustively inject every WriteFile/FlushFileBuffers/CNG
failure. The cryptographic primitive suite is not an independent security certification.

## Installed-system attempt and remaining work

Run `python vmm/tools/boot_installed_tpm.py --seconds 20` to reopen the preserved
`images/cros-box-installed.img.tpm-v2`. Use `--create-tpm` only for explicit first
creation; it refuses existing files. The script records exact arguments and output
in `logs/installed-tpm-command.json` and `logs/cros-box-installed-tpm.log`.

The original startup now proceeds through encrypted-stateful mounting and service
startup. It reaches `localhost login:`.
The installed runner's explicit TPM handoff also fixes the previously observed NV
authorization mismatch, allowing reuse of the populated encrypted-state system key.
The observed `ui` process exits with status 2; the graphical desktop is not working.
Cr50 metrics also exits, and vendor commands
are not yet implemented. The reference engine reports its own vendor/firmware values;
the Cr50 transport DID/VID does not prove authentic Cr50 firmware execution.

Firmware NVRAM TPM-clear requests still remain pending: tested TPM2_Clear commands
are not firmware request processing. The original [post-install retry](postinstall-retry.md)
now succeeds, but GPT-selected firmware
boot, actual Verified Boot signatures, rollback handling, graphics, networking,
input, and complete ChromeOS security services remain separate unfinished work.
