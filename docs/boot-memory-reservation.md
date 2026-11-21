# Direct-loader memory reservation

The Windows diagnostic kernel loader now accepts `--reserve-top-mib N`.
`boot_installed_tpm.py` forwards the same option, including with verified GPT
selection. The default remains the existing full-RAM map.

The loader writes a real fourth E820 entry into guest boot parameters at
0x10000: the top interval becomes type 2 (reserved), and the preceding type 1
RAM entry is shortened. Backing memory remains present. This prevents ordinary
Linux RAM allocation in the interval; it is not a CPU/DMA access restriction.

The packed 20-byte entry format, count offset 0x1e8, table offset 0x2d0 and
RAM/reserved types are established by the original Hatch kernel headers pinned
at `a4b7ca125cbd`. Source URLs and hashes are in
`boot-reservation-evidence.json`. The Linux boot protocol also describes the
kernel's `init_size` workspace:
<https://www.kernel.org/doc/html/latest/arch/x86/boot.html>.

Reservations must be page aligned, fit backed RAM and not overlap the loaded
kernel or its initialization workspace. The loader uses the larger of
`init_size` and the loaded payload extent for that check. Validation precedes
guest-memory writes. The CLI rejects malformed values and non-kernel modes.
Calling ordinary `boot_prepare` still produces the original three-entry map.

## Intel integration boundary

One supported configured Intel layout needs 64 MiB DSM plus 8 MiB GSM. The
72 MiB test reservation excludes that aggregate size from the current 512 MiB
guest RAM pool: `[0x1b800000, 0x20000000)`. This is a diagnostic virtual layout,
not an assertion of the physical Helios memory map.

No Intel PCI function or GGC/BDSM/BGSM registers are attached by this option.
It does not configure TSEG, chipset routing, DMA protections, GGTT, or display.
Those platform views must agree with actual memory reservations before the
Intel GPU is exposed. No graphics initialization or desktop is claimed.

## Validation

Host tests inspect the actual boot-parameter bytes, usable/reserved boundaries,
exact kernel-workspace boundary, overflow/misalignment rejection, unchanged
boot parameters after failure and restoration of the default map.

`test_reserved_boot.py` boots the original installed Gumboz kernel/root with
the reservation, verifies its E820 log and requires dm-verity, original init,
TPM readiness and serial login. It also exercises CLI rejection. This is a
loader integration test, not an Intel GPU integration test.

An additional original Hatch diagnostic used its unchanged installed kernel
and root with `--reserve-top-mib 72`. The kernel reported the exact reserved
interval, mounted its original blake2b-256 dm-verity root and ran `/sbin/init`.
The existing unavailable-TPM failure still triggered diagnostic direct-loader
reboots. Each reboot republished the reservation. This was an explicit boot
from the disabled KERN-A slot, not firmware/GPT-selected installation success.
The evidence JSON records the command, kernel and log hashes.

The complete native Windows suite passed on 2026-11-20 with process exit 0
(`logs/native-suite-reserved-top.log`). Both standard Gumboz installed-system
serial-login regressions passed. The additional 72 MiB reservation run also
reached serial login with TPM ready and the expected E820 interval. Existing
STRAP0/ASF01 explicit-stop tests remain passing. Log hashes are recorded in the
evidence JSON. No guest software or firmware was modified.

Next: bind a single validated Intel memory layout to both these reservations
and PCI configuration, then establish routing/access protections before GPU
attachment. Hatch's TPM/SPI and incomplete post-install path remain separate
integration blockers.
