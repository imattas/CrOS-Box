# Eve installation finalizer: matching AP firmware reaches missing EC

The previously failed Eve installation used a Gumboz AP ROM. Its original
updater's platform-mismatch rejection therefore did not establish what would
happen with matching Eve firmware. New isolated updater diagnostics narrow the
remaining dependency to the EC update path. Installation remains incomplete.

## Original-binary observations

1. The original Eve installed kernel and verified recovery ROOT-A run the
   original `/usr/sbin/chromeos-firmwareupdate --mode=recovery` against the
   read-only, matching Eve AP ROM. This uses the existing virtual Eve userspace
   profile. Platform compatibility passes, but AP erase/write fails against
   protected flash. Source image, kernel and ROM hashes remain unchanged.
   The shell pipeline's status is not an updater success code.
2. A separate VM-owned flash state is created exclusively from that same ROM
   using `create_flash.py`. The current Eve userspace profile intentionally
   accepts only read-only ROMs, so this isolated updater probe uses the existing
   generic diagnostic platform instead. The original updater explicitly sees
   the generic development boot identity and AMD SPI controller. This is not
   a physical Eve chipset claim or a completed Eve-profile installation.
   It reads matching Eve AP firmware, proceeds through the AP write, then emits
   the EC-programmer warning and fails the EC write. Its captured return code
   is **1**.
3. Original `flashrom -p ec -V --flash-name` probes `/dev/cros_ec` and reports
   programmer initialization failure, returning **1**. The device is absent.
   This independently identifies a missing EC transport rather than proving
   that the EC firmware image itself is invalid.

All three VMM runs exited 0 at their host deadlines. Those host exit codes do
not override the guest failures. The original source hashes were checked before
and after both updater runs. No installation target was attached or rewritten,
no GPT attributes were forced, no updater compatibility checks were disabled,
and no successful EC command was fabricated.

The mutable AP payload differs from the preserved ROM at nine byte offsets:
`0x81–0x83`, `0x85–0x87`, and `0x89–0x8b`. The updater reports unlocking flash
master values. The persisted payload hash is
`4e252e58f9b56b6bdc2ea416a2fcf045d6853118c2d093d24b9f012a7d74d2f1`.
This demonstrates real AP state mutation in the isolated probe, not complete
firmware-update success. The preserved original ROM remains unchanged.

## Published source and original package

Pinned public R126 vboot revision
`016f6149f56e4662819394f6c2e3cab79249cd7e` provides supporting source:

- [`update_whole_firmware` and `update_ec_firmware`](https://chromium.googlesource.com/chromiumos/platform/vboot_reference/+/016f6149f56e4662819394f6c2e3cab79249cd7e/futility/updater.c)
  sequence AP writing followed by EC updating and propagate failure.
- [`write_system_firmware`](https://chromium.googlesource.com/chromiumos/platform/vboot_reference/+/016f6149f56e4662819394f6c2e3cab79249cd7e/futility/updater_utils.c)
  emits the observed EC warning when using the EC programmer; the generic
  “Writing SPI Flash” message alone does not identify an AP write.

This is a pinned release reference, not independently established exact build
provenance for the installed futility binary. The guest return codes and EC
probe are direct evidence. A missing source-file lookup is retained in the
manifest rather than silently treated as a successful source audit.

The original firmware-update archive contains the 512 KiB EC image
`images/ec-eve.ro-1-1-6585.rw-1-1-6659.bin`, SHA-256
`253fadd84c48be3e20cc2c8f2fddc9b70c1cbec4dcd596777f3ae0a3fd35a4eb`.
The original Eve kernel enables CROS_EC LPC, protocol and character-device
support. This establishes available original software, not an implemented EC.

## Next actionable work and validation scope

Derive the actual Eve EC discovery/transport contract from its matching board
and kernel sources. Then implement independently verified EC commands and real
persistent flash/reset transitions required by the original updater. A kernel
driver exposing `/dev/cros_ec` is only the discovery gate; update completion
requires correct flash geometry, protection, read/write/erase, version and
lifecycle behavior. Preserve explicit unsupported results until those contracts
are implemented. Do not skip the EC update to claim installation success.

The exact commands, hashes, package inventory and failure results are in
[the evidence manifest](eve-finalizer-evidence.json). This investigation changes
documentation only; the current full native Windows suite is recorded in the
EC evidence manifest and passes its standard success marker. The
working console, Gumboz baseline, STRAP0 and ASF01 behavior are unchanged.
Rendering and authentic firmware execution remain independent unfinished work.

The [subsequent EC contract work](eve-ec-contract.md) resolves source revisions
from the original image and implements independently checked protocol-3 framing.
It does not yet expose an EC or remove this updater failure.

The independently tested [FLASH_PROTECT state model](eve-ec-flash-protect.md)
now records Eve's documented valid flags, GPIO gating, at-boot persistence and
all-now reset behavior. It remains separate from the LPC/UMA controller because
the matching GPIO level and two-status-register transaction have not been
established. No updater or installation success is claimed.

Later [EC power/discovery integration](eve-ec-pd-startup.md) advances the
original kernel through EC registration to verified ROOT-A and original init.
This supersedes the earlier absence of a kernel-visible EC, but does not
establish successful flash programming, EC reset or installer finalization.

The [resident EC context/version implementation](eve-ec-version-native.md)
subsequently lets original ectool complete HELLO and original flashrom detect
the EC through `/dev/cros_ec`. That read-only diagnostic now stops at the
unimplemented FLASH_INFO version query. It does not rerun the full updater or
establish successful finalization.

Later [flash geometry discovery](eve-ec-flash-info.md) lets that original flashrom
probe obtain the bank count and descriptor. GET_CHIP_INFO is its next stop;
erase/program/protection/lifecycle and updater completion remain unimplemented.
