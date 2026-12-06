# Atlas normal-slot signature-chain check

## Result

The native host regression now checks the complete Atlas Beta 16883.23 KERN-B
partition against the matching AP firmware's GBB root key, `VBLOCK_B`, and
`FW_MAIN_B`. The slot-B firmware preamble supplies the signing key used to
verify the B kernel partition, using the pinned ChromiumOS vboot R154
verification implementation in
`downloads/vboot-r154/firmware/2lib`.

The host selector's explicit `atlas` profile is pinned to this exact AP
SHA-256. It uses the same-slot FMAP areas for a candidate and refuses AP hash,
FMAP area, or KERN name/index mismatches. The Gumboz profile remains separate;
cross-board kernel checks are required to fail. Selecting a profile chooses
verifier inputs; it does not independently establish the recovery image's
board identity or authenticate the AP hash against an external trust anchor.

The source checkout is pinned to vboot commit
`1c0548d4dbd7dd00c01d38e01dee7dd8840554b6`, which the focused PowerShell test
checks before compiling the host harness. The harness calls upstream
`vb2_verify_keyblock`, `vb2_verify_fw_preamble`, `vb2_verify_kernel_preamble`,
and `vb2_verify_data` routines; see
[`tests/vboot_chain_verify.c`](../tests/vboot_chain_verify.c). The documented
boundary is offline signature verification against an explicitly supplied
key, not execution of the complete firmware boot state machine.

The checked recovery image is
`chromeos_16883.23.0_atlas_recovery_beta-channel_AtlasMPKeys-v10.bin`
(SHA-256
`e0e75d570f89858894c173022643968465974533c64363a01f2b2d8a6f759e19`). The
paired AP image is `images/all-board-recovery-firmware/atlas-beta-16883.23/atlas/ap.bin`
(SHA-256
`0e6630195345cfa0221d5e2b7da89b844de42d619f38b5eaa2faa1902aad3804`). The
test validates the unique full-flash FMAP, bounds-checks its areas and GBB root
key, reads GPT copy 1, confirms KERN-B is entry 4 and 16 MiB long, and checks
its full-partition SHA-256
(`47ef4234b6ed5c206918dbd1c72b980ce94a971efb559a69f1866fce2014846e`). It
then verifies the correctly paired B chain and confirms that a changed KERN-B
is rejected. The FMAP parser also checks that the entire area-descriptor table
fits inside the AP image before reading any entries.

The installed-kernel selector also supports KERN partitions larger than its
64 MiB verifier input bound. It supplies the first `min(GPT partition size,
64 MiB)` bytes to the pinned verifier. This is supported by the pinned vboot
R154 implementation: `vb2_verify_data()` rejects the buffer if the signed
body length (`sig->data_size`) exceeds the supplied size, then hashes exactly
the signed body length. Therefore a successful check proves the signed body
fit and verified; it does not verify padding or the rest of a larger KERN
partition. Selection evidence reports the GPT partition byte length, supplied
prefix length, and prefix SHA-256 separately. `kernel_partition_sha256` is
reported only when the complete partition was supplied, so a prefix digest is
never presented as a whole-partition digest. The source disk remains read-only;
GPT attempt-state writes still require the separately requested state copy.

Atlas recovery evidence records a 512 MiB KERN-A whose signature was checked
from a 64 MiB prefix (`logs/atlas-16883.23-kernel-signature.json`). That
recovery-image check is distinct from installed normal-slot selection and does
not prove the Atlas guest boots or reaches userspace.

Run the focused native test with:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/test-vboot-native.ps1
```

The full Windows suite now requires the two Atlas artifacts, so a missing input
fails the run instead of silently skipping this check.

## Evidence limits

This establishes offline cryptographic consistency of the supplied files with
the root key embedded in the same AP package. It does **not** authenticate that
root key against an independent trust anchor. It does not execute Atlas
firmware, establish non-developer-mode policy, validate rollback/NVRAM state,
select a kernel from live GPT attributes, launch ChromeOS, or prove account
sign-in readiness. In particular, the software verifier is not a replacement
for firmware Verified Boot or hardware-backed security.

The next useful boot-security step is to connect this signature check to a
source-backed Atlas firmware boot decision, including kernel-slot priority,
GPT try/success state, and rollback policy. Keep any board-specific operation
explicit until its semantics are established.
