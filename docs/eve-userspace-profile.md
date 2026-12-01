# Eve userspace configuration from an attached original ROM

`--eve-userspace-profile` selects an explicit CrOS-Box virtual platform for the
original Eve software image. It requires `--kernel`, `--amd-conservative-cpu`,
`--virtio-gpu-2d` and a read-only Eve AP ROM attachment. It does not represent
physical Eve hardware or execute Google's firmware. The AMD CPU identity and
implemented virtual devices remain explicit; no Intel CPUID identity is invented.

## Read-only firmware identity contract

The original recovery image contains `/usr/sbin/chromeos-firmwareupdate`, a
ZIP-based package. Its original AP member is
`images/bios-eve.ro-9584-107-0.rw-9584-230-0.bin`, exactly 16 MiB, SHA-256
`c0b59a24a80ea6c2b7eb387632fd80f959ffe9bbbbc8a50e48375d648fda2e32`.
The package's RO version and the ROM's `RO_FRID` bytes both contain
`Google_Eve.9584.107.0`. The RW image version is `Google_Eve.9584.230.0`.

The host parser accepts FMAP 1.0/1.1, requires the image-size field to match the
attached buffer, checks all area bounds and the complete entry array, and
requires a unique map and `RO_FRID` area. That area must contain a nonempty,
printable ASCII string terminated within at most 64 bytes. Invalid, ambiguous,
unterminated and out-of-bounds data fail without changing the output. The CLI
also rejects non-Eve RO identities and mutable flash attachments for this mode.
It does not substitute an expected version when parsing fails.

The generated ACPI FRID method returns a string made from those actual attached
ROM bytes. Its Buffer/ToString/package contract follows coreboot's
`chromeos.asl`; the table checksum is recalculated after initialization.
**FWID remains `CrOS-Box-development`**, identifying the running development
loader rather than pretending the Google RW firmware executed. SMBIOS and HWID
identify CrOS-Box; the Gumboz SKU is removed from this profile. ROM identity
publication is not firmware signature verification, firmware execution, rollback
enforcement, or proof of physical-board equivalence.

The FMAP structure and supported revisions are published in
[ChromiumOS flashmap](https://chromium.googlesource.com/chromiumos/third_party/flashmap/+/3d03867e05029989f277f0408f4080e20f88bb3f/fmap.py).
The original guest binaries themselves exercise the ACPI identity contract in
the regression; acceptance is not inferred from a host parser alone.

## Configuration and RAM

The original `crosid` now selects `CONFIG_INDEX='1'`; original
`cros_config_setup` mounts the packaged configuration, and original
`cros_config / name` succeeds. No configuration file, guest binary, module,
kernel, root filesystem or firmware byte was patched.

An initial VPD-only experiment was rejected by original crosid: both Eve
configuration entries also require the Eve FRID. That prototype is not shipped;
there is no fabricated customization ID in this profile. The actual AP image's
factory VPD regions are unprovisioned, consistent with selection of entry 1.

A 512 MiB normal-init run advanced to automatic VirtIO driver loading and
starting Chrome, but repeatedly killed Chrome for lack of memory. This profile
therefore allocates 2 GiB of real WHP guest RAM. Its E820 map ends usable RAM at
`0x7fffffff`; its ACPI PCI memory producer window starts at `0x80000000` and
ends at `0xfebfffff`. The default Gumboz and polling DSDT byte arrays are
unchanged. Existing MMIO regions remain above guest RAM.

One 2 GiB run encountered a TPM send timeout during a TSC clock-source
instability event and requested reboot. A controlled run using the original
kernel parameter `clocksource=acpi_pm` got through TPM initialization, original
init and automatic VirtIO driver loading without the earlier OOM kills. This
parameter selects the implemented ACPI PM timer; it does not bypass TPM commands
or manufacture readiness. It is recorded in the normal-startup regression, not
silently appended by the VMM. This observation does not establish the root cause
of every earlier TPM timing failure.

## Reproduction and evidence limits

Extract the unchanged AP ROM using the existing host inspection environment:

```powershell
.venv-tools/Scripts/python.exe vmm/tools/extract_eve_firmware.py images/chromeos_15886.44.0_eve_recovery_stable-channel_mp-v5.bin images/eve-stock-ap.bin
```

The tool verifies pinned recovery-image, updater and AP hashes, reads only the
selected ZIP member, never executes the updater, and refuses to overwrite a
different output. The host inspection libraries are `dissect.extfs` and
`dissect.util`; they are not required by the native VM runtime. The ROM stays
under ignored `images/` and is not committed.

`test_firmware_identity.c` covers FMAP bounds, versions, ambiguity, missing and
invalid strings, output alias rejection, table publication/checksums, the 2 GiB
PCI window, invalid-call preservation and restoration of the default profile.
`test_eve_identity.py` exercises original identity/configuration tools, checks
source hashes before and after, verifies the guest RAM map, and rejects a Gumboz
ROM before Linux executes. `test_eve_normal_startup.py` uses original
`/sbin/init`, the existing Eve target/TPM pair and the original verified ROOT-A;
it does not inject a shell or module-loading command. It checks automatic
VirtIO initialization and hashes ROOT-A, the kernel and ROM before and after.

Two compiling negative-control mutations (corrupting the extracted identity and
accepting duplicate `RO_FRID` entries) failed the host regression as intended.
Clang's static analysis of the firmware builder reported no diagnostics. These
are component checks, separate from the original-binary configuration and
normal-startup integration tests.

The target still originates from the previously failed installation: the
firmware finalizer failed and GPT kernel boot attributes were rolled back.
These are direct-kernel startup tests, not a completed installation or
firmware/GPT-selected boot. The normal 2 GiB run creates the native presenter
and keeps it alive until the configured VM deadline, but emits no
`Windows scanout presented` event before the UI service exits with status 2.
The window is destroyed by ordinary VM cleanup after that deadline; this is
not a presenter close or paint failure. The black capture therefore reflects
the absence of a guest scanout frame, not loss of the Win32 window. Original
`mount-encrypted` successfully mounted
the saved logs for inspection; the latest UI/Chrome log files were empty, so
older 512 MiB logs must not be treated as an explanation of the newer UI failure.

A separate diagnostic boot ran the unchanged `/opt/google/chrome/chrome
--version`: it printed `Google Chrome 126.0.6478.132` and returned 0. This
establishes basic browser executable startup on this CPU profile, not successful
browser rendering or a diagnosis of the normal UI service's exit.

The complete native Windows suite passed with exit 0, including the new identity
and normal-startup tests, original modetest/frecon window tests, and both Gumboz
installed serial-login regressions. Both Gumboz logs retained dm-verity, original
`/sbin/init`, TPM readiness and `localhost login:`. STRAP0 and ASF01 explicit-stop
regressions remain enabled and passing. Exact commands, hashes and the limits of
each observation are recorded in [the evidence manifest](eve-userspace-evidence.json).

The earlier original modetest and frecon diagnostic pixel tests remain separate
passing display evidence. Normal graphical login, input forwarding, complete
installation and authentic firmware boot remain unachieved. The next useful
diagnostic was capturing the live UI/browser failure and early DRM availability.
The [subsequent live capture](eve-ui-rendering.md) now establishes Chrome DRM
authentication followed by missing Mesa modules and failed EGL initialization;
an explicit SwANGLE diagnostic also failed Vulkan initialization. A compatible
original userspace rendering path is now the next dependency.

The [matching-ROM finalizer investigation](eve-finalizer-investigation.md)
subsequently passed the updater's old platform-mismatch boundary in an isolated
probe and reached the missing EC programmer. This does not complete installation
or change the read-only-ROM scope of this userspace profile.
