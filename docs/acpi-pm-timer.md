# ACPI PM timer contract

The generic ACPI PM timer now has a small standalone model in
`devices/acpi/acpi_pm_timer.c`. This is shared firmware infrastructure, not a
board-specific chipset model.

## Evidence and modeled behavior

`firmware/runtime/firmware.c` emits FADT `PM_TMR_BLK = 0x408`,
`PM_TMR_LEN = 4`, and leaves `TMR_VAL_EXT` clear. The resulting contract is
the ACPI 6.5 24-bit timer: a read-only 32-bit I/O register whose low 24 bits
count at 3.579545 MHz while the platform is in S0. The ACPI specification
requires accesses to this register to be 32-bit. See
[ACPI 6.5, section 4.8.3.3](https://uefi.org/specs/ACPI/6.5/04_ACPI_Hardware_Specification.html#power-management-timer-pm-tmr)
and the FADT construction in `firmware/runtime/firmware.c`.

The Windows runtime now accepts only a 32-bit read at port `0x408`; writes,
byte/word reads, and accesses to other addresses in the four-byte window stop
as unsupported. It derives the free-running count from monotonic host time
relative to virtual-machine creation. A machine reset starts a fresh virtual
timer epoch. No timer interrupt, `TMR_STS`, or event-delivery behavior is
claimed. Guest S3 suspend/resume is not part of this timer component.

The count uses integer arithmetic and wraps modulo `2^24`. The focused test
checks the zero point, one-second frequency, a two-second reading, the 24-bit
wrap boundary, unsupported widths/addresses/writes, and failure atomicity.
This is component evidence; it does not claim that a ChromeOS guest used this
timer path successfully.

Run the focused test with:

```powershell
clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude -Idevices/acpi `
  tests/test_acpi_pm_timer.c devices/acpi/acpi_pm_timer.c `
  -o build/test-acpi-pm-timer.exe
./build/test-acpi-pm-timer.exe
```
