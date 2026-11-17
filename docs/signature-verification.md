# Firmware-to-kernel signature verification

Two independent execution paths now check signatures on the preserved Gumboz AP
firmware and installed KERN-A: Google's original `futility` in the recovery guest,
and pinned upstream verification routines compiled as a native Windows executable.
Neither path is wired into the VM's boot decision yet.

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

## Claims that remain unproven

This proves cryptographic signature checking against the supplied image's root
key. That key is not independently provisioned or protected against the host.
It does not establish firmware execution, GPT-selected boot, rollback protection,
boot-mode/keyblock policy, PCR measurements, TPM-backed version storage, recovery
transitions, or a trusted boot-time handoff. The diagnostic kernel loader can still
boot without invoking these checks. **Verified Boot enforcement remains absent.**
