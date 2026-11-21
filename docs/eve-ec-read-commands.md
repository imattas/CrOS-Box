# EC protocol negotiation and real backing reads

`vmm/src/ec_read_commands.c` adds a separate, bounded command backend to the
existing protocol-3 framing component. It implements three version-0 commands
derived from the original Eve EC source. It is **not connected to LPC or exposed
to the guest**. No new `/dev/cros_ec`, updater or installation success follows.

| Command | Implemented behavior |
|---|---|
| `HELLO` (`0x0001`) | Reads the input little-endian word, adds `0x01020304` modulo 2^32 and returns the actual result. |
| `GET_PROTOCOL_INFO` (`0x000b`) | Returns protocol-3 support, 256-byte request/response packet limits and zero protocol flags, matching the NPCX LPC handler. |
| `FLASH_READ` (`0x0011`) | Validates the 248-byte response bound and 512 KiB flash range, then reads the requested bytes from a supplied backing callback. |

The backend targets the 256-byte LPC packet contract, with 248 bytes after the
response header. It must be used with that packet capacity; it is not a generic
negotiator for arbitrary transport sizes. Protocol flags do not claim support
for other EC commands or board features.

## Failure semantics and scope

The [original flash handler](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/common/flash.c)
checks response overflow before calling flash read. The backend preserves that
precedence: oversized reads return EC overflow (11); invalid ranges or backing
read failures return EC error (2), with no response payload. An empty read at
the end of flash is valid. Subtraction-based bounds avoid arithmetic overflow.

The original [HELLO handler](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/common/host_command.c)
and [LPC protocol handler](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/chip/npcx/lpc.c)
register only version 0; other versions of these known commands return invalid
version (6). Additional parameters are ignored where the original handlers
ignore them. Short HELLO/FLASH_READ blocks are an explicit unsupported boundary:
the original C handlers assume complete parameter structs, and the model does
not imitate an out-of-bounds firmware read or invent an EC error response.

Every other command, including PD passthrough, write, erase, protection,
feature queries and reboot, returns an unsupported indication without changing
the reply or invoking the backing read. It does not return fake success or
claim the physical firmware lacks those commands. The packet layer publishes
no response for that indication; a future bus caller must preserve the explicit
stop. Missing backing configuration likewise does not yield a fabricated device.

The backend borrows its read callback/context. It owns no flash image, persisted
state, current-image selection, reset state or firmware task. A later backend
must implement those lifecycle contracts before write/update operations are
enabled. The original image's version bytes can be read from flash, but are
not returned as a claim that its firmware has executed.

## Validation

`python vmm/tests/test_ec_read_commands.py` compiles the native component tests
against a temporary copy of the hash-pinned original EC image. The tests read
the entire 512 KiB backing in bounded chunks, compare returned bytes, exercise
HELLO wraparound, check the protocol response, test empty/end/out-of-range reads,
backing failures, command versions, malformed parameters and unsupported-command
preservation. A complete packet-to-backing-to-checksummed-response case checks
composition with `ec_host_packet`. Temporary binaries and extracted images are
not committed.

The same test compiles the three unmodified original handler functions from
both RO and RW source revisions with host-only type and flash-read shims.
Each revision passes 6,144 comparisons (12,288 total). The test verifies source
hashes before extraction and compares response bytes, lengths and result codes.
It does not execute the EC machine-code image, LPC registers or a guest driver.
The flash shim validates bounded reads; this comparison is not a verification
of NPCX SPI electrical behavior or every undefined C arithmetic case.

Three compiling mutations (wrong HELLO arithmetic, fake read success and
rejecting a valid empty end-of-flash read) are caught by the component test.
Clang static analysis reports no diagnostics for this module. Exact artifacts
and the complete-suite result are recorded in
[the evidence manifest](eve-ec-read-evidence.json).

The complete native Windows suite passed with exit 0 and its final success
marker. Both original Gumboz installed paths retained dm-verity, original init,
TPM readiness and serial login. Eve's original console-input regression also
passed. STRAP0 and ASF01 stop tests remain passing. These preserve existing
guest compatibility; they do not establish original EC-driver integration.

## Next milestone

Connect the packet window and command/result state to an NPCX-compatible LPC
transport, preserving the original kernel's MEC-probe fallback behavior. Complete
the actual discovery command sequence, including feature/event handling, before
advertising an EC. Then require original-driver discovery and original flashrom
reads as guest-integration evidence. Flash update, complete installation,
original firmware execution and graphical login remain separate unfinished work.

The subsequent [discovery extension](eve-ec-discovery.md) adds original-machine-code
validated PD-query rejection and a bounded command-version query subset.
