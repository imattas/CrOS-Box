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

`vmm/tests/vboot_chain_verify.c` calls unmodified upstream routines from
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
Windows executable.

Run `powershell -NoProfile -ExecutionPolicy Bypass -File vmm/test-vboot-native.ps1`.
The script requires a clean `firmware` tree from the pinned vboot checkout at
`downloads/vboot-r154`, then builds with LLVM-MinGW clang. The test reads FMAP areas
from the preserved AP image and reads KERN-A from the installed disk. It verifies
both firmware slots and checks twelve negative cases: a wrong root key, modified
firmware body/preamble/keyblock, modified kernel body/preamble/keyblock, truncated kernel
and firmware blocks, and three short root-key inputs. Case results are recorded
in `logs/native-signature-cases.json`.

Both native and original-guest checks are part of `vmm/test-windows.ps1`.

## Optional host-side GPT/signature selection

`boot_installed_tpm.py --verified-gpt` uses `select_boot_kernel.py` to validate
both GPT copies, counterpart pointers, shared header fields, metadata placement,
partition usable ranges, overlaps, and unique partition GUIDs. ChromeOS-kernel
type GUID entries are eligible only with positive priority and either successful
status or remaining tries. Ordering follows the ChromeOS-kernel subset of pinned
vboot `GptNextKernelEntry`: descending priority, then ascending partition index.
This reader rejects disagreement; it does not repair GPT or support Android slots.

Each candidate is read into private host buffers. The native verifier checks the
firmware-to-kernel signature chain before kernel extraction or VM launch. The
AP image must match the preserved Gumboz SHA-256, and its firmware-A slot supplies
the authenticated kernel signing key. A failed signature check advances to the
next candidate without modifying disk metadata. Verified keyblock flags must
permit developer-off and recovery-off modes. This is a limited permission check,
not a complete firmware boot-mode or miniOS policy implementation.

Only successful slots are currently accepted. A valid trial slot stops with an
explicit retry-update error, because persistent decrement and recovery lifecycle
handling are not implemented. Bad-slot state is not persisted. No rollback
counter, TPM measurement, firmware-slot selection, or protected root key is added.
The wrapper launches a private temporary file containing exactly the selected,
verified kernel bytes. It keeps that file alive through the synchronous VM run
and removes it afterward, including on launch failure. `--kernel-file` is optional
in this mode and acts only as an equality assertion; it is not the launch input.
A selected slot no longer depends on a previously extracted KERN-A file. This
does not protect against a malicious host; it removes the external launch-file
dependency from the diagnostic data flow.

Example using the independently installed fresh target:

```powershell
python vmm/tools/boot_installed_tpm.py --disk images/cros-box-fresh-20261117.img --verified-gpt --seconds 20 --log-prefix logs/fresh-verified-gpt-boot
```

This selected KERN-A after real chain verification and reached original userspace,
TPM readiness, and serial login. The adjacent `-selection.json` records the
candidate, partition/kernel hashes, flags, and verifier output. Regression tests
cover ordering, malformed GPT relationships, a corrupted private kernel copy,
fallback under synthetic metadata, trial refusal, and supplied-kernel mismatch.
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
