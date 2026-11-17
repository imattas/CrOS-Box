# Diagnostic TPM handoff to installed ChromeOS

The direct kernel loader previously left the TPM platform hierarchy enabled.
This caused a specific incompatibility with original ChromeOS userspace:

- The encrypted-state NV index uses AUTHREAD/AUTHWRITE, not PPREAD.
- Google's TPM2-lite marshaler chooses `TPM_RH_PLATFORM` for NV reads while the
  platform hierarchy is enabled. Once it is disabled, it uses the NV index handle
  and its empty-password authorization instead.
- The real engine correctly returned TPM_RC_NV_AUTHORIZATION (329) to the former
  request. Retrying initialization then encountered the existing write-once lock,
  TPM_RC_NV_LOCKED (328). Returning success for those requests would be wrong.

The pinned R154 sources establishing this behavior are
[marshaling.c](https://chromium.googlesource.com/chromiumos/platform/vboot_reference/+/1c0548d4dbd7dd00c01d38e01dee7dd8840554b6/firmware/lib/tpm2_lite/marshaling.c),
[tlcl.c](https://chromium.googlesource.com/chromiumos/platform/vboot_reference/+/1c0548d4dbd7dd00c01d38e01dee7dd8840554b6/firmware/lib/tpm2_lite/tlcl.c),
and [encrypted-state TPM2 code](https://chromium.googlesource.com/chromiumos/platform2/+/3ad32fdd11f5ffc46740ac8b3c6d62690a05102b/init/tpm_encryption/tpm2.cc).
`TlclLockPhysicalPresence()` disables the platform hierarchy through a real
HierarchyControl command. These are pinned release-branch sources corroborated
by original-binary behavior, not proof of an exact source-to-binary rebuild.

## Explicit direct-loader option

`--tpm-os-handoff` requires a kernel and an explicit TPM state attachment. It invokes
the separate `tpm_boot.c` policy layer after engine reset and before guest execution:

1. TPM2_Startup(CLEAR).
2. TPM2_SelfTest(full).
3. TPM2_HierarchyControl, authorized by the reset platform hierarchy, disabling
   only that hierarchy.

Each command must return a correctly framed success response from the real engine;
failure stops boot. There is no TPM2_Clear, NV rewrite, ownership reset, or synthetic
success. Recovery behavior remains unchanged unless this option is explicitly used.
`boot_installed_tpm.py` now requests it. Every diagnostic platform reset repeats
the sequence on freshly reset volatile TPM state while retaining persistent NV.

This is a **host-side diagnostic handoff**, not execution of coreboot/depthcharge,
full firmware TPM initialization, PCR measurement, rollback-index provisioning,
firmware-requested ownership clearing, or Verified Boot enforcement. Those remain
unfinished. I2C and Cr50 transport contain no handoff policy.

## Evidence

- Real-engine regressions confirm platform disablement while owner and endorsement
  hierarchies remain enabled. Existing owner authorization survives repeated reset
  and handoff cycles. An injected TPM-error fixture stops the command sequence.
- Google's original `tpmc` defines, writes, and reads an AUTHREAD/AUTHWRITE index
  in an isolated test VM with handoff enabled. No guest utility is patched.
- On the preserved installed system, startup now reports `Found encstateful NVRAM
  area` and `Using NVRAM as system key; already populated`. The previous authorization
  and write-lock failure sequence is absent.
- The second consecutive handoff boot reused its key without generating a new
  encryption key or formatting encrypted state. The installed regression now
  requires those properties in addition to original verity/root/init and serial login.

Preserved logs include `logs/cros-box-installed-tpm-before-handoff.log`,
`logs/cros-box-installed-tpm-handoff-first.log`, `logs/cros-box-installed-tpm.log`,
and `logs/nvram-tpm-os-handoff.log`. The first corrected handoff boot generated a
disk key while reusing the existing TPM index; the second is the reuse evidence.
No claim is made that all security services or crash-consistent guest storage work.

The graphical UI still lacks a primary DRM device. TPM readiness and this corrected
handoff do not demonstrate a complete ChromeOS desktop or Chromebook security model.
