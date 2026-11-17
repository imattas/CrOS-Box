# Separate Cr50 register and slave layers

`vmm/src/cr50.c` implements the device register state and FIFO framing.
`vmm/src/cr50_i2c.c` implements byte-oriented slave transactions and a readiness
pin callback. Neither file includes DesignWare, GPIO, PIC, or Windows headers.
The TPM command engine is injected separately and is not implemented here.

The register reference is Google's published
[Cr50 register implementation](https://chromium.googlesource.com/chromiumos/platform/ec/+/4ee55542857246a4d6d7898e86deafe978369510/common/tpm_registers.c),
SHA-256 `42e5c6898577a5d0f4b7c073fd11ab1cbda5e26619dc5b8c39258d5bbb2f2d03`.
This is a pinned public Cr50 reference, not an established exact match to the
Gumboz security chip's installed firmware. The host-facing sequence follows the
[original guest kernel driver](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/char/tpm/tpm_tis_i2c_cr50.c).

Implemented register subset:

- Locality 0 ACCESS at I2C selector 0; request and release, with release clearing
  volatile transfer state. Other locality selectors are rejected.
- Four-byte little-endian STS at selector 1, TPM2 family indication, command
  readiness, expected-data and available-data bits, and bounded burst count.
- Selector 5 FIFO: 2048-byte capacity, up to 62 payload bytes per write and 63
  per read. Command header length and tags are checked before execution.
- Selector 6 DID/VID `0x00281ae0`, matching the driver's Cr50 identity check.
- Command-ready transitions through idle when cancelling a receiving/response
  state, and response retry rewinding the response cursor.

The engine receives a complete command and a bounded response buffer. A missing
engine rejects GO. A failed engine or malformed response latches a fault; later
register accesses fail. There is no production response template or synthetic
TPM success result. The unit-test callback returns a clearly identified
`TPM_RC_COMMAND_CODE` fixture solely to exercise FIFO transport.

The I2C layer stages writes until STOP, so aborted writes do not alter register
state. A valid register selection/write drives the readiness pin low; the next
START releases it high. Fixed registers are snapshotted at the first read byte;
FIFO reads advance as bytes are delivered. The current slave supports the
driver's separate write/STOP/wait/read transactions. Combined repeated-START
transactions are rejected. Malformed completed writes increment a rejection
counter and do not assert readiness. The Windows board adapter propagates these
rejections and sticky engine faults as fatal VM errors.

These are synchronous host-side models, not execution of Cr50 firmware. Vendor
extensions and physical security guarantees remain incomplete. The separate
reference TPM engine now provides real commands, Windows entropy, persistent
NV state, and tested ownership-clear transitions; see [engine state](tpm-state.md).
The board adapter attaches address 0x50 to I2C3 and the readiness callback to
GPIO 3. ACPI exposes GOOG0005 with the pinned board's I2C and GPIO resources.
The original guest driver reads the Cr50 identity and receives readiness
interrupts. With an explicit `--tpm-state` or `--tpm-create` attachment, the
original kernel initializes TPM 2.0 and original `tpmc` executes commands.
Without an engine attachment, GO still fails and the TPM class remains empty.

`vmm/tests/test_cr50.c` runs in the permanent Windows suite. It covers locality,
partial/full-capacity frames, burst accounting, retry, cancelled writes,
readiness transitions, invalid sizes, missing engines and malformed responses.
