# Firmware-to-kernel signature verification

Two independent execution paths now check signatures on the preserved Gumboz AP
firmware and installed KERN-A: Google's original `futility` in the recovery guest,
and pinned upstream verification routines compiled as a native Windows executable.
The native checker can now gate the optional host-side `--verified-gpt` diagnostic
boot wrapper described below. Neither path executes the original firmware boot
decision, and the VM's raw kernel loader remains independently usable.

## Original Google verifier

The guest reads the AP image through the virtual SPI controller using original
`flashrom`, then runs `futility verify` (strict verification). It extracts VBLOCK_A
using the original `dump_fmap` command and verifies a temporary copy of installed
KERN-A using the kernel subkey embedded in that firmware preamble.

The original firmware root key has identifier
`06c58b6882530531933427d89b2596ad4d52ffc7`; the firmware kernel subkey has identifier
`ad046cc1d90bed8ab44d8a30fe1f15a05f9b1430`. These are the verifier's SHA-1 key
identifiers, not the algorithms used to check the chain. The observed chain uses
RSA4096/SHA512 for the keyblock signatures, RSA4096/SHA256 for firmware data, and
RSA2048/SHA256 for kernel data. Firmware version is 1 and kernel version is 8.

The guest regression requires:

- Original AP and installed kernel verification both return zero.
- A different signing key returns one.
- A single changed byte within FW_MAIN_A's signed body returns one.
- A single changed byte within the kernel's signed body returns one.
- The target NVMe controller reports zero writes.

Only copies in guest tmpfs are altered. Firmware, recovery image, installed kernel,
and root filesystem are not patched. The exact commands and results are recorded
in `logs/signature-verification-commands.sh` and `logs/nvram-signature-verification.log`.

## Native Windows verifier harness

`tests/vboot_chain_verify.c` calls unmodified upstream routines from
[vboot reference revision 1c0548d4](https://chromium.googlesource.com/chromiumos/platform/vboot_reference/+/1c0548d4dbd7dd00c01d38e01dee7dd8840554b6/firmware/2lib/).
It checks, in order:

1. Supplied root public-key structure.
2. Firmware keyblock signature and firmware data key.
3. Firmware preamble signature and firmware body signature.
4. Kernel signing subkey from that authenticated preamble.
5. Kernel keyblock signature and kernel data key.
6. Kernel preamble signature and kernel body signature.

Input files are opened read-only and bounded to 64 MiB each. Signature routines
modify their private in-memory buffers. The upstream software RSA/SHA routines do
the work; hardware-crypto hooks report unsupported, never synthetic success.
No OpenSSL, Linux runtime, guest execution, or external verifier is needed by this
Windows executable. Exit status `0` means the chain verified, `1` means a loaded
input failed verification, and `2` means invocation or input loading failed.
The host selector treats only status `1` as a bad signed candidate; an
operational error stops selection without changing trial-slot metadata.

Run `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/test-vboot-native.ps1`.
The script requires a clean `firmware` tree from the pinned vboot checkout at
`downloads/vboot-r154`, then builds with LLVM-MinGW clang. The test reads FMAP areas
from the preserved AP image and reads KERN-A from the installed disk. It verifies
both firmware slots and checks twelve negative cases: a wrong root key, modified
firmware body/preamble/keyblock, modified kernel body/preamble/keyblock, truncated kernel
and firmware blocks, and three short root-key inputs. Case results are recorded
in `logs/native-signature-cases.json`.

Both native and original-guest checks are part of `scripts/test-windows.ps1`.

## Optional host-side GPT/signature selection

The host selector now has only two explicit AP trust profiles:

| Profile | Pinned AP input | SHA-256 |
| --- | --- | --- |
| `gumboz` | `images/gumboz-stock-ap.bin` | `84af3e24d8220155ff398c5227f5fea9f934060f314df8c8210b5574fa5186ec` |
| `atlas` | `images/all-board-recovery-firmware/atlas-beta-16883.23/atlas/ap.bin` | `0e6630195345cfa0221d5e2b7da89b844de42d619f38b5eaa2faa1902aad3804` |

The selector refuses unknown profiles and a file whose bytes do not match that
profile's pinned SHA-256. It parses one unique full-flash FMAP, validates the
descriptor-table and area bounds, rejects duplicate names, and requires the
profile's GBB, VBLOCK, and FW_MAIN areas for the candidate's same slot. The
three required FMAP areas must be nonempty and non-overlapping. A KERN-A or
KERN-B partition name must agree with standard GPT index 2 or 4 when that index
is available; otherwise the standard index selects the slot. A KERN-A
candidate is checked with VBLOCK_A/FW_MAIN_A; KERN-B uses VBLOCK_B/FW_MAIN_B.
The root key and both firmware areas therefore come from the same exact AP
image. Missing inputs, inconsistent names, or an unlisted board stop selection
rather than falling back to another profile.

The Gumboz profile remains the default for compatibility with the established
Zork direct-boot check. Atlas can be selected explicitly with
`--verified-gpt-profile atlas`; this only changes the pinned host-side trust
bundle. This argument selects verifier inputs; it is not an independent check
of the target recovery image's board identity. The candidate kernel must
cryptographically verify against the selected AP bundle, and cross-board
Gumboz/Atlas kernel tests fail as expected. The profile's AP hash is a
reproducibility pin, not an independent trust anchor; the AP's embedded GBB
key is still the verifier root for this offline check.

`boot_installed_tpm.py --verified-gpt` uses `select_boot_kernel.py` to validate
both GPT copies, counterpart pointers, shared header fields, metadata placement,
partition usable ranges, overlaps, and unique partition GUIDs. ChromeOS-kernel
type GUID entries are eligible only with positive priority and either successful
status or remaining tries. Ordering follows the ChromeOS-kernel subset of pinned
vboot `GptNextKernelEntry`: descending priority, then ascending partition index.
This reader rejects disagreement; it does not repair mismatched GPT copies or
support Android slots.

Each candidate is read into private host buffers. The native verifier checks the
firmware-to-kernel signature chain before kernel extraction or VM launch. The
AP image must match the hash for the selected board profile, and the candidate's
same-slot firmware areas supply the authenticated kernel signing key. Without a state copy, a failed signature
check advances to the next candidate without modifying disk metadata; with a
state copy, the R154 BAD update below is persisted only there. Verified keyblock flags must
permit developer-off and recovery-off modes. This is a limited permission check,
not a complete firmware boot-mode or miniOS policy implementation.

Successful slots remain read-only by default. To model R154 trial attempts, pass
`--verified-gpt-state-copy PATH`. The selector creates a separate disk copy and a
small JSON sidecar binding that copy to the source image's resolved path and
SHA-256. It refuses to use the source itself, overwrite an untracked existing
copy, or reuse a copy after the source image changes. The VM receives the private
copy as its disk target; the preserved source image remains read-only.

When a non-successful, signed slot passes the supported kernel checks, the
selector applies pinned vboot R154 `GPT_UPDATE_ENTRY_TRY` behavior before the
diagnostic VM handoff: tries greater than one are decremented; a last try clears
tries and priority while the selected kernel is still allowed to boot. R154's
`GptUpdateKernelWithEntry` makes TRY a no-op for a slot already marked successful,
and does not mark a successful slot as such during loading. The selector does not
invent a later successful-boot transition. A signature, mode-policy, or supported
kernel-format rejection applies R154 BAD behavior to an unsuccessful slot
(clearing tries and priority), then tries the next candidate. Existing successful
slots are left unchanged by BAD, as in the pinned source.

The source basis is checkout `downloads/vboot-r154` at
`1c0548d4dbd7dd00c01d38e01dee7dd8840554b6`: `firmware/lib/cgptlib/cgptlib.c`
(`GptNextKernelEntry`, `GptUpdateKernelWithEntry`),
`firmware/2lib/2load_kernel.c` (candidate failure and TRY update timing),
`firmware/lib/cgptlib/cgptlib_internal.c` (`GptModified` CRC mirroring), and
`firmware/lib/gpt_misc.c` (`WriteAndFreeGptData` write order).

Mirrored entry attributes and both GPT CRCs are updated in the private copy. Write
order matches R154 `WriteAndFreeGptData`: primary header, primary entries,
secondary header, secondary entries. A write or verification failure aborts boot
and is reported; already completed writes are not rolled back, matching the
upstream sequence's non-atomic behavior. Re-running with the same private copy
continues its attempt state. Without `--verified-gpt-state-copy`, trial slots are
still refused and invalid-slot fallback does not persist state.

This remains a diagnostic host-side state model. It does not execute original
firmware, establish firmware key trust, add rollback counters, TPM measurements,
firmware-slot selection, recovery policy, or hardware-backed protection. The
wrapper still launches a private temporary file containing exactly the selected,
verified kernel bytes and removes it after the synchronous VM run. `--kernel-file`
is an optional equality assertion only, never the launch input. The mechanism
does not protect against a malicious host.

Example using the independently installed fresh target:

```powershell
python tools/boot_installed_tpm.py --disk images/cros-box-fresh-20261117.img --verified-gpt --seconds 20 --log-prefix logs/fresh-verified-gpt-boot
```

Atlas-profile invocation (requires the exact pinned Atlas AP image listed
above and a disk whose selected kernel verifies against that trust bundle):

```powershell
python tools/boot_installed_tpm.py --disk <atlas-installed-disk.img> --verified-gpt --verified-gpt-profile atlas --seconds 20 --log-prefix logs/atlas-verified-gpt-boot
```

Trial-slot diagnostic example (attempt state is written only to this copy):

```powershell
python tools/boot_installed_tpm.py --disk images/cros-box-fresh-20261117.img --verified-gpt --verified-gpt-state-copy images/fresh-verified-gpt-state.img --seconds 20 --log-prefix logs/fresh-verified-gpt-trial
```

This selected KERN-A after real chain verification and reached original userspace,
TPM readiness, and serial login. The adjacent `-selection.json` records the
candidate, partition/kernel hashes, flags, and verifier output. Regression tests
cover ordering, malformed GPT relationships, mirrored CRC/write behavior,
private-copy source binding and immutability, persistent try decrement, last-try
invalidation, bad-signature fallback, successful-slot no-op behavior, fallback
under synthetic metadata, trial refusal without a private copy, and supplied-
kernel mismatch.
The permanent fresh-image boot test exercises the optional gate without an
external kernel file and checks temporary-file cleanup. Logged native arguments
contain a temporary path that no longer exists after exit; reproduce the run
through the wrapper command above, which reselects and re-verifies the disk data.

## Claims that remain unproven

This proves cryptographic signature checking against the supplied image's root
key. That key is not independently provisioned or protected against the host.
It does not establish firmware execution, firmware-selected boot, rollback protection,
boot-mode/keyblock policy, PCR measurements, TPM-backed version storage, recovery
transitions, or a trusted boot-time handoff. The diagnostic kernel loader can still
boot without invoking these checks. **Verified Boot enforcement remains absent.**
