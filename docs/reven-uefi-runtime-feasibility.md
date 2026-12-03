# Reven UEFI execution feasibility

## Result

CrOS-Box cannot currently execute Reven 16868.29.0's original CrdyShim →
CrdyBoot path. The runtime has a direct Linux bzImage loader and a separate,
experimental 32-bit Picasso bootblock interpreter; it has no UEFI execution
environment. The public CrdyBoot source and the image audit give enough detail
to identify the missing contract, but not to justify adding a small “SecureBoot
variable” shim and calling that UEFI boot.

The inspected image is the same official Reven Stable 16868.29.0 recovery image
recorded in [the chain audit](reven-uefi-chain-audit.md): raw-image SHA-256
`0bc99ccb10a94f4ce877228d2aa7088b5770ab356ca405285284dff3470db89d`.
The source is the local ChromiumOS CrdyBoot checkout at commit
`0484fa5b0c994a0077ef89703a833df9be52f8ad`.

## Existing boot APIs

- `runtime/windows.c` accepts `--kernel` and passes the file to
  `boot_prepare_reserved`; that loader builds the Linux x86 boot-protocol
  parameter block and starts the kernel directly at its payload entry.
- `runtime/windows.c` also has `--picasso-bootblock`, which starts a separate
  original Gumboz reset-vector experiment.
- `firmware/runtime/x86_firmware.h` defines a partial interpreter with 32-bit
  general registers, instruction pointer and control registers. Its API stops
  on unsupported modes/instructions and has no exception delivery.
- `firmware/runtime/firmware.c` builds selected ACPI/platform tables. There are
  no `EFI_SYSTEM_TABLE`, Boot Services, Runtime Services, UEFI variable-store,
  PE/COFF application-loading, or EFI protocol implementations in the current
  runtime.

These paths are not interchangeable with an EFI application launch. The
CrdyShim and CrdyBoot binaries are x64 EFI applications, whereas the current
Picasso interpreter is a limited 32-bit firmware interpreter.

## Required contracts from the pinned CrdyBoot source

CrdyShim first obtains the global UEFI `SecureBoot` variable with
`RuntimeServices.GetVariable`. The pinned source accepts exactly one byte with
value 0 or 1; absent, malformed, or other values are treated as Secure Boot
off. If enabled, it requires its P-256 signature check of CrdyBoot to succeed.
It also performs SBAT self/next-stage revocation checks, measures the stage
into the TPM log/PCR, reads the image and `.sig` from the ESP, relocates it,
and launches it as the next stage.

CrdyBoot then needs UEFI disk/filesystem services to discover the ESP and
access the disk. It performs vboot kernel selection and verification, handles
the board's boot policy, and hands the selected kernel to the Linux EFI stub
with the expected command line and memory state. These later actions need real
UEFI memory-map and allocation behavior, not just the SecureBoot variable.

At minimum, an original-app execution path would need to establish:

1. An x64 UEFI execution context and valid system table.
2. Boot Services for page allocation, image loading/relocation, protocol
   lookup, and `StartImage`; Runtime Services with persistent authenticated
   variable semantics suitable for the selected boot policy.
3. ESP Block I/O, GPT discovery, device paths, and Simple File System services
   that expose the original `EFI/BOOT` files.
4. CrdyShim's signature/SBAT policy and TPM measurement, followed by
   CrdyBoot's vboot A/B, priority, retry/rollback, recovery, and Linux EFI-stub
   handoff semantics.
5. A truthful Secure Boot trust-variable state and signature policy. Setting
   only `SecureBoot=1` would not implement authenticated variable writes,
   firmware image authentication, key databases, revocation updates, or a
   protected trust boundary.

The current runtime supplies none of the UEFI execution contracts above. Its
host-side vboot signature verifier and kernel selector are useful unit-tested
components, but they do not execute either EFI application or enforce this
firmware lifecycle.

## Feasibility decision and next milestone

There is no safe device-model patch to make CrdyShim executable within the
current direct-kernel/32-bit-interpreter architecture. Implementing only
`GetVariable(SecureBoot)` would be independently unit-testable but would not
make the original chain executable or establish Secure Boot. The practical
next step is an architecture decision: add a real x64 UEFI execution backend
with the required protocols, or keep this image on the existing direct-kernel
path and treat signature selection as host-side verification only.

If a UEFI backend is pursued, start with a separately testable minimal EFI
application environment that loads the unchanged CrdyShim from the original
ESP and records every UEFI service request. Advance only when the signed
CrdyBoot handoff, variable state, TPM measurement, and vboot decisions are
actually executed. Do not synthesize success for missing protocols or claim
normal mode from kernel arguments.

This does not demonstrate firmware boot, normal-mode ChromeOS, a login screen,
or Google account sign-in. The existing Gumboz `ASF01` stop is unaffected, and
Reven remains a ChromeOS Flex profile rather than a Chromebook profile.

## OVMF reset-vector execution on WHP

An isolated Windows probe now executes the original OVMF X64 CODE image
distributed in QEMU v9.2.0. The probe itself uses the Windows Hypervisor
Platform API. It maps the 3,653,632 firmware bytes read/execute immediately
below 4 GiB, maps 64 MiB of zeroed RAM at address zero, and starts a virtual
processor at the reset vector. The selected build has SHA-256
`33090cc07675baa5190d9f1e84bf5176b33bcbfa9bacac522961150cdb6dbb2a`.
[Distribution artifact](https://github.com/qemu/qemu/blob/v9.2.0/pc-bios/edk2-x86_64-code.fd.bz2)

Run `python tests/test_ovmf_reset_probe.py --fetch` from the repository root.
The test checks the firmware hash, builds the WHP probe, and requires the
following first exit within ten seconds on the tested AMD Windows host.

```text
reset=fffffff0 exit=2 csbase=0 rip=fffcf754 port=0cf8 write=0 width=4
```

The firmware reached a four-byte PCI configuration address read with CS base
zero. The probe stops at that request. Routing this access and subsequent
PCI configuration cycles to an OVMF-compatible machine profile is the next
integration step. Boot Services, the variable store and EFI application
entry are beyond this observed boundary. The ROM and generated executable
stay under the ignored build directory.
