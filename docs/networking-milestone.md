# Original ChromeOS networking track

Graphics and original firmware remain separate evidence-blocked work. Networking
is implementation-incomplete, not known to be evidence-blocked. The selected
research target is a virtual Intel 82540EM adapter (`8086:100E`) on the existing
WHP machine. This is an explicitly added virtual peripheral, not a claim that
physical Gumboz contains this NIC. It requires no Intel CPU identity change.

## Original software evidence

Run `.venv-tools/Scripts/python.exe tools/inspect_platform_drivers.py`.
The tool hashes the complete preserved recovery image before reading its
filesystem, validates the module ELF class/endianness/machine and embedded
kernel-release string, and records module hashes, dependencies and PCI aliases.
Output: `logs/stock-platform-driver-inventory.json`. It never mounts or writes
the guest image. The fixed root range is applicable only to the asserted image.

Observed on 2026-11-20:

* Recovery SHA-256: `08fd74a0f6a096f1aea8d488efd023b51335afd59b22bf3931aeaeef17878968`.
* Kernel: `6.6.143-09594-gf1167629f209`.
* `e1000.ko.gz` SHA-256: `0f668dace12a478d1f234d87729b44ebebff286548f2a4eed253a263d2b2d496`.
* Decompressed ELF: 233280 bytes, SHA-256
  `940150232ae273bc1ee3aefa05362d351dedc8e8c3a6dbec02c7eef53f0d5bb8`.
* Matching `8086:100E` wildcard subsystem alias; no dependencies in modules.dep.
* e1000e/r8169 alternatives also packaged; i8042, atkbd and evdev built in.

Presence and matching metadata do not prove module loading, successful driver
initialization or traffic. The tool does not verify module signatures.

## Primary implementation sources

Intel's [PCI/PCI-X Gigabit Ethernet controller manual, revision 4.0](https://www.intel.com/content/dam/doc/manual/pci-pci-x-family-gbe-controllers-software-dev-manual.pdf)
covers 82540EM among other parts. Register and feature applicability must be
checked for 82540EM specifically rather than copied from newer Intel adapters.

Original driver files under
`https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/net/ethernet/intel/e1000/`:

| File | SHA-256 |
| --- | --- |
| e1000_main.c | `e677297aa44d53737a31bbcb3fba61abb9a1dbad416812c86c9b7df8b9876b26` |
| e1000_hw.c | `ef8b207d22cac4560e71196077a9e1f50f697ad86e4f79bf1e68caf57d96a298` |
| e1000_hw.h | `e3c8b99f42b640c98560341017474978ca0c23452dc0754eb63fc67009380ea3` |

Local source copies use `downloads/zork-kernel-` prefixes and are not committed.

## Implementation sequence and acceptance

1. Trace the pinned probe/reset path and establish PCI/BAR, EEPROM/checksum,
   MAC-address, PHY/MDIC and interrupt contracts against the manual. Implement
   coherent explicit configuration; unknown operations stop. A device ID alone
   must never imply a working controller.
2. Run the original guest driver against that model. Require binding, valid
   address readout and an actual network interface before claiming discovery.
3. Implement TX/RX descriptor DMA, ownership, bounds, completion and interrupts.
   Verify exact packets and failure paths; never complete rejected DMA as success.
4. Connect a Windows network backend, test packet exchange, then original guest
   address acquisition, routing and DNS. Local packet tests are not Internet
   connectivity or ChromeOS sign-in evidence.

The next concrete task is the probe/reset contract and controller implementation,
not another STRAP0 search. All device changes must run the full Windows suite
and preserve both original serial-login paths. This inventory changes no runtime
device behavior, so the full suite was not rerun; its last passing result remains
`logs/native-suite-ih-queue.log` (exit 0). No networking is demonstrated yet.

## Interrupt-condition component

`e1000_interrupt.c` implements a serialized cause/mask block using manual
sections 13.4.17-21: ICR read-clear and W1C, ICS setting, IMS enabling, IMC
disabling. Pending causes survive masking; the output condition follows enabled
causes. IMC accepts all-ones writes, as explicitly described by the manual.
ITR=0 is supported; nonzero throttling rejects. This output precedes PCI routing.

Initialization takes an explicit mask and binds an initially inactive line;
it is not whole-device reset. Invalid widths, write-only reads and unsupported
bits reject without effects. No EEPROM, PHY, packet engine, PCI binding or
original-driver integration is implemented yet. Event callers must establish
real completion themselves; software ICS does not imply a transmitted packet.

One discrepancy remains explicit: the original driver's shared interrupt mask
includes RXSEQ, while the manual marks that ICR bit reserved for 82540EM. This
component rejects bit 3 rather than deciding a full-register compatibility
policy without evidence. Resolve that policy before guest attachment. Reset,
throttling and PCI interrupt-disable need separate integration.

The focused test covers masked pending work, unmasking, repeated events,
selective/all-cause acknowledgement, line transitions and invalid accesses.
It is included in the native Windows build/test script.

Validation on 2026-11-20: full `scripts/test-windows.ps1` exited 0 and printed its
final success message (`logs/native-suite-e1000-interrupt.log` and `.exit`).
Both original ChromeOS serial-login paths passed, along with STRAP0/ASF01,
GPU/SDMA/IH and TPM regressions. No original-guest network interface or packet
traffic was demonstrated. Next: EEPROM ownership and Microwire transactions
used by `e1000_init_eeprom_params`, `e1000_acquire_eeprom` and checksum/MAC reads.

## Microwire EEPROM read device

`microwire93.c` adds a separate 64-word x16 read device using
[Microchip DS21749G](https://ww1.microchip.com/downloads/en/DeviceDoc/21749G.pdf),
READ description and timing diagram. It samples commands on rising clocks,
emits the dummy zero after the address, shifts data MSB-first, and wraps
sequential reads. Dropping CS abandons the transaction and releases DO to
high impedance. Unsupported opcodes latch an explicit host stop; they never
modify EEPROM storage or pretend to complete programming.

The caller supplies all 64 words. No MAC, signature, checksum or EEPROM
identity is synthesized. Initialization copies bytes; it is not NIC reset.
The model has no analog timing, voltage or programming-cycle behavior. Its
`driven` flag separates a released DO pin from a fabricated logic value.

`test_microwire93.c` covers every address, sequential wrap, dummy-bit timing,
partial-command/data abort, repeated clock levels, invalid size and unsupported
write rejection. `test_e1000_original_microwire.py` hash-checks the pinned
`e1000_hw.c`, extracts its unchanged four clock/shift functions, and executes
them against the device. All 64 supplied words must match. Inverting DO must
fail. The harness uses explicit synthetic pin wiring and a pull-down; it stubs
delays and flushes. It is not the NIC's EECD implementation, guest execution,
or a module-loading test. Generated harness/binaries remain uncommitted.

Next: EECD request/grant arbitration, pin wiring and EEPROM configuration
loading. The original driver selects six address bits for a 64-word device,
requests access before bit-banging, and releases it afterward. That controller
must use this device's actual data and preserve hardware-owner exclusion.
Full reset, PHY and packet DMA remain outstanding.

Validation on 2026-11-20: `scripts/test-windows.ps1` completed with exit 0 and its
final success message (`logs/native-suite-microwire.log` and `.exit`). Both
original serial-login paths, STRAP0/ASF01 stops and existing device tests passed.
This adds host component/source-consumer evidence, not guest NIC initialization.

## EECD direct-access controller

`e1000_eecd.c` binds the attached 64-word device to aligned 32-bit EECD
accesses. Intel manual sections 5.3.1 and 13.4.3 establish request/grant,
SK/CS/DI control, read-only DO/size, and flash-write control. A request waits
while the explicit hardware owner is active; release makes the pending
software request eligible. Owners use the same real pin model. Hardware cannot
seize a granted software transaction. Reads return actual driven data or an
explicit caller-supplied electrical pull level. Read-only fields cannot be
forged by writes.

The supported configuration is an attached 64-word EEPROM, flash disabled,
and settled synchronous accesses. Presence reflects that explicit attachment;
no startup scan or autoload is claimed. Non-default flash control, unsupported
registers/widths, unauthorized pin changes and release with CS asserted reject.
Unsupported EEPROM opcodes retain the device's stop. No physical access-time,
EERD, flash programming or full reset model is supplied.

The source-consumer oracle now has a `--controller` mode. Alongside the original
shift functions, it compiles unchanged `e1000_acquire_eeprom`,
`e1000_standby_eeprom` and `e1000_release_eeprom`. It verifies timeout while
hardware owns the device, cancellation of the failed request, subsequent grant,
all-word data reads and request release. Inverted DO must still fail. Unit tests
also check deferred grants, ownership exclusion and invalid accesses. Both
oracle variants run in the Windows suite. Delay and flush calls remain harness
stubs; this is host-side original-function execution, not a running guest NIC.

Next: actual startup scan and loading of documented configuration fields,
followed by PCI exposure/reset and the original driver's first probe. EEPROM
content must consistently define the virtual adapter identity; the controller
must not accept a bad checksum by returning a manufactured success value.

Validation on 2026-11-20: full `scripts/test-windows.ps1` exited 0 with the final
compatibility-success message (`logs/native-suite-eecd.log` and `.exit`).
Both original ChromeOS serial-login paths and the STRAP0/ASF01 stop regressions
passed. No original-guest NIC discovery or network traffic is claimed.

## VirtIO-net Npcap backend component (2026-12-04)

`devices/net/virtio_npcap_backend.c` now adapts the existing VirtIO-net model to
an injected Windows packet provider and interface-link query. Focused tests
cover live/down/error link state, TX validation and provider failure, RX
destination filtering, one-frame backpressure, real guest DMA/used-ring/IRQ
effects, and explicit rejection when FCS provenance is unknown. The focused
test is registered in `scripts/build-windows.ps1`; the complete
`scripts/test-windows.ps1` suite passed on 2026-12-04.

This component is not wired into the VM runtime, Npcap was not available in the
test environment, and no packet reached a physical or virtual network. Before
runtime opt-in, add a capture filter and validate actual adapter link/FCS
behavior. It is not evidence of ChromeOS networking, Google sign-in, or account
services. See `docs/virtio-npcap-backend.md`.

## Serial identity scan and checksum consumer

`e1000_identity.c` acquires hardware ownership and clocks real EEPROM reads.
It first checks word 0Ah's two-bit signature, stopping further reads if invalid.
For valid signatures it reads the control/compatibility words and MAC bytes,
then selects EEPROM or caller-supplied default PCI IDs using table 5-5's
independent vendor/device and subsystem selectors. Output is published only
after the scan and ownership release succeed. Source: Intel manual sections
5.4, 5.6.1-2 and table 5-5. Sections 5.6.10/11 repeat subsystem wording; this
implementation follows the explicit bit-0 vendor/device definition in table 5-5.

This is the identity-loading portion, not full autoload. Raw control words are
retained; their remaining register effects, BAR layout, PHY, management and
power behavior must be implemented before exposing a coherent NIC. Missing
signature leaves output untouched; the owner must retain its explicit defaults.
No checksum repair or guessed MAC/PCI identity occurs in the runtime model.

Tests cover all signature states and selector combinations, MAC byte order,
serial read counts, unchanged EEPROM contents and refusal to steal software
ownership. The source oracle additionally executes unchanged
`e1000_validate_eeprom_checksum` from the pinned kernel. A host read shim uses
the already-tested original acquire/shift/release functions against EECD.
The valid 64-word fixture passes; changing a data word fails. The fixture's
checksum construction is test setup only, not device behavior. Hardware
signature recognition and software additive checksum verification remain
distinct; neither is cryptographic firmware verification.

Validation on 2026-11-20: the complete Windows suite exited 0 and printed its
final success message (`logs/native-suite-e1000-identity.log` and `.exit`).
Both original serial-login paths and STRAP0/ASF01 regressions passed. Guest
NIC initialization and networking remain undemonstrated.

## PCI address decoding and shared register access

`e1000_bus.c` connects the EEPROM identity scan, EECD and interrupt blocks.
It supports the 82540 32-bit 128 KiB non-prefetchable register BAR, the
eight-byte I/O BAR, and IOADDR/IODATA. IOADDR retains its low 20 bits. PCI
memory/I/O enables gate decoding independently; bus-master enable is exposed
for a future DMA engine. Both paths operate on the same device state.

Evidence: Intel manual section 4.1 BAR layouts and section 13.2.2 indexed I/O.
The latter calls the window 32 bytes, while the BAR section specifies eight
bytes and only offsets 0/4 are defined. This adapter implements the BAR-sized
range; it does not invent additional aliases. Command bit 10's Interrupt
Disable description is footnoted for 82541/82547; it is not copied into 82540.

The adapter accepts only a scanned `8086:100E` identity with BAR32 selected.
It implements ID/subsystem reads, BAR byte/word/dword programming and command
bits 0-2. Other PCI fields, flash/ROM, MSI, power and reset remain unsupported.
It is deliberately not yet an enumeratable guest function. Unknown accesses
return explicit unsupported results, distinct from disabled/out-of-range
no-decode. Partial internal-register accesses reject before side effects.
The bus owner must stop on unsupported results and manage address collisions.

Tests cover sizing masks, relocation, zero I/O base, independent decode gates,
shared EECD request state, cross-path cause setting/acknowledgement, read-clear
protection on rejected accesses, range crossings and unsupported registers.
No DMA engine, original-driver bind, network interface or packet traffic is
established by these tests. Next: complete PCI header/capabilities and coherent
reset/register loading, then attach the device for original-driver probing.

Validation on 2026-11-20: full native Windows suite exited 0 and printed its
final success message (`logs/native-suite-e1000-bus.log` and `.exit`). Both
original serial-login paths, GPU/firmware explicit stops and existing regressions
passed. The new bus adapter remains unattached to the production WHP machine.

## PCI discovery metadata

The bus adapter now implements class-code byte/word reads, cache-line and
latency programming, read-only header/BIST fields, unused 32-bit-layout BARs,
82540EM CIS, and interrupt-line metadata. Interrupt Line does not deliver or
reroute an interrupt. Metadata starts at a software-selected zero configuration;
this is not a hardware-reset implementation.

Evidence: Intel 317453006EN section 4.1, tables 4-1/4-2 and the field descriptions
on printed pages 73 and 77. Source:
https://www.intel.com/content/dam/doc/manual/pci-pci-x-family-gbe-controllers-software-dev-manual.pdf
Cache-size units are DWORDs; supported nonzero sizes are 4, 8, 16 and 32.
The manual describes unsupported sizes' transaction effects without clearly
specifying their register readback. Those writes explicitly reject atomically.
Latency's low two bits read zero. Fixed header/BIST and interrupt metadata fields
retain their values across writes. Tests exhaust all 256 byte values for cache
size and latency, plus combined-write rejection and partial-access boundaries.

Revision ID, status, flash, capabilities and device reset remain unimplemented.
A DWORD read including revision still rejects; the adapter is not yet attached
to WHP or sufficient for original-driver enumeration. No original-guest network
evidence or GPU progress is claimed. Next: establish the revision-specific PCI
profile and power/reset contracts before attaching the device for probing.

Validation on 2026-11-20: the full native Windows suite exited 0 with its final
success message (`logs/native-suite-e1000-header.log` and `.exit`). Both
`cros-box-installed-tpm.log` and `fresh-20261117-regression-boot.log` contain
`localhost login:` from this run. Existing GPU/firmware stop regressions passed.
These are baseline compatibility results, not original-driver NIC integration.

## Retained receive-filter state

`e1000_filter` implements the 16 RAL/RAH pairs and 128-word MTA/VFTA arrays,
with shared MMIO/indexed-I/O access through the bus adapter. Exact-address
comparison supports destination and source selection and the address-valid gate.
This predicate is not complete packet acceptance: RCTL policy, multicast/VLAN
lookup, PHY, receive DMA, counters and packet delivery remain outstanding.

Evidence: Intel 317453006EN sections 13.5.1-4 and 14.7. RAR address fields and
filter arrays have unspecified power-on values; software programs them. Powered
PCI/global reset preserves their contents but clears RAH.AV. The model tracks
unknown words and rejects their reads instead of returning invented zeros.
Enabling a partially programmed exact filter makes comparison explicitly fail.
Reserved RAH bits/selectors and unsupported widths reject without state changes.
Power-on invalidates knowledge; the separate filter-reset operation retains it.
Neither operation implements the NIC's whole-device CTRL.RST contract.

Tests exercise all array slots, each address byte, source/destination selection,
invalid accesses, unknown state, powered reset, and reprogramming. The pinned
`f1167629f209` source's unchanged `e1000_rar_set` and `e1000_init_rx_addrs`
also execute against the model in a host oracle. Source/header SHA-256 checks
guard extraction; an incorrect-byte-order negative control must fail. The
original initializer programs entries 0-14 and leaves entry 15 untouched.
Its write-flush shim represents synchronous host completion, not PCI timing.

This advances initialization storage and reset semantics, not network traffic.
The next integration dependencies remain PCI identity/capabilities and a complete
MAC/PHY reset path. No original guest driver exercises this model yet.

Validation on 2026-11-20: `logs/native-suite-e1000-filter.log` ended with the
native Windows suite's success message and `.exit` records 0. The new component,
bus and original-source oracle tests passed, including the negative control.
Both original installed ChromeOS serial-login tests passed with fresh login
prompts. STRAP0 and ASF01 explicit-stop regressions remained passing.

## Multicast and VLAN table predicates

The filter model now evaluates the MTA for each of the four RCTL.MO hash modes
and the VFTA for a supplied 12-bit VLAN identifier. Unknown selected words and
invalid inputs fail without modifying output or device state. Unselected unknown
words do not prevent a lookup. These predicates consume the same retained tables
that software programs through MMIO/indexed I/O; they do not produce interrupts.

Evidence: Intel 317453006EN sections 13.4.22, 13.5.1 and 9.3 specify address bit
selection and the table's word/bit indexing. The API deliberately takes a parsed
VID rather than silently masking a VLAN tag's priority/CFI bits. The receive
engine must separately apply EtherType, VFE, CFI, multicast eligibility,
broadcast/promiscuous policy and receive-enable behavior. Full packet acceptance,
DMA and network traffic remain unimplemented.

The host oracle now executes the pinned original `e1000_hash_mc_addr` against
all 65,536 address-tail values in each mode: 262,144 combinations. Each lookup
is checked with its selected bit set and cleared. Original `e1000_clear_vfta`
and the 82540 branch of `e1000_write_vfta` also program all 4,096 VID indices.
The driver comment's mode-2 example says `0x5D8`, but its actual expression
returns `0x58D` for `01:AA:00:12:34:56`; the executable expression agrees with
the documented bit slice and the model. The original source remains untouched.
Component tests additionally cover unknown state, boundaries, invalid modes/VIDs,
neighbor-bit isolation and powered-reset retention.

This is host-side filter correctness, not original-guest NIC integration.

Validation on 2026-11-20: full Windows suite exit 0 and final success message
in `logs/native-suite-e1000-lookups.log`/`.exit`. Both original ChromeOS
serial-login paths passed with fresh prompts; existing STRAP0/ASF01 stops passed.

## EEPROM-controlled flash apertures

The identity scan now reads word `0x24` through the hardware-owned Microwire
interface and retains its high byte as Initialization Control 3. A successful
scan reads seven base words plus any selected ID words; this remains a partial
configuration scan, not full autoload. Invalid signatures still terminate it.

The bus adapter exposes the flash BAR and expansion-ROM BAR sizing and address
fields. Size follows word `0x0F` bits 10:9 (64/128/256/512 KiB). Word `0x24`
bit 11 disables both BARs; disabled fields read zero and ignore writes. The ROM
enable bit, PCI memory enable and nonzero bases gate memory decoding. Reserved
ROM address bits do not acquire state. The source is Intel 317453006EN sections
4.1, 5.6.12, 5.6.26 and 13.2.1; the former flash-disable location in word `0x0F`
must not be substituted for Initialization Control 3.

No flash backing or command engine is supplied. Decoded accesses explicitly
return unsupported instead of invented data or successful writes. The owner
still manages address collisions. Indexed flash access also remains unsupported.
Revision ID and PCI power/capability behavior remain unresolved implementation
dependencies; this change does not make the NIC guest-enumerable.

Tests cover all size/disable combinations, actual serial control-word reading,
BAR sizing masks, partial relocation, ROM enable, zero bases, memory gating,
boundaries, invalid accesses and unsupported backing operations.

Validation on 2026-11-20: `logs/native-suite-e1000-flash-bars.log` ends with
the complete native Windows suite success message and `.exit` records 0.
Both original ChromeOS serial-login tests passed with fresh prompts. Existing
STRAP0/ASF01 stops remained passing. No original-driver NIC probe was performed.

## Revision and capability evidence review

`e1000-profile-evidence.json` records three newly archived primary sources and
their hashes. Hamilton Institute's physical experiment reports an 82540EM
revision `02`; an independent 2003 kernel hardware report corroborates it.
This establishes a candidate revision without borrowing another emulator's ID.

The kernel report also lists a 64-byte I/O BAR and capabilities at DC/E4/F0
(PM, PCI-X, MSI). The model currently follows the manual's eight-byte I/O BAR;
the manual's indexed-I/O prose separately says 32 bytes. No raw sizing
transaction accompanies the report, so the discrepancy remains unresolved.
Do not equate absence of PCI-X bus operation with absence of its capability.
Intel's EP specification update is for a different part and must not supply the
EM revision; its device-ID entry also differs from the family table/driver.

No executable profile is admitted by these observations. Revision reads remain
unsupported. Next: reconcile I/O aperture evidence and establish the applicable
PCI-X capability fields alongside EEPROM-selected PM/MSI behavior, then expose
the coherent profile for an original-driver probe. This research changes no
device code; no Windows/guest regressions were rerun. It is new source evidence,
not a new guest-integration or functionality milestone.

## Corroborated revision-02 I/O aperture

Two additional archived physical reports strengthen the profile evidence: a
Tyan system reports EM revision `02` and a 64-byte I/O BAR; a Dell PowerEdge
600SC reports the NIC reservation `ecc0-ecff` in `/proc/ioports`. URLs, hashes
and limitations are in `e1000-profile-evidence.json`. These are independent
physical-system reports, not emulator output or raw register traces.

The partial bus model now reads revision `02` and advertises a 64-byte I/O BAR
(sizing value `0xFFFFFFC1`). This supersedes the earlier eight-byte sizing
choice. The manual discrepancy remains documented. Only IOADDR/IODATA at 0/4
operate; offsets 8-63 explicitly reject. The aperture decision does not invent
aliases, reserved reads or writes. Bases require 64-byte alignment and boundary
crossings do not decode. PCI status/capabilities, full reset and guest attachment
remain incomplete; no complete executable NIC profile is admitted.

Tests cover revision byte/word/DWORD reads, sizing, low-bit masking, invalid
initial alignment, every aligned unsupported offset, boundary crossings and
preservation of IOADDR following rejected writes.

Validation on 2026-11-20: all five archived evidence artifacts match their
recorded SHA-256 hashes. The full Windows suite exited 0 with its final success
message (`logs/native-suite-e1000-rev02-io.log` and `.exit`). Both original
ChromeOS serial-login tests passed; STRAP0/ASF01 explicit-stop tests passed.
No original-driver NIC probe or traffic test was performed.

## Capability links and conventional-PCI command state

The partial adapter exposes Cap_Ptr at `0x34`, PM identification at `0xDC`,
and PCI-X identification/command at `0xE4`. PM links to PCI-X; PCI-X links to
MSI at `0xF0` unless EEPROM word `0x0F` disables MSI, in which case it ends
the list. No PCI-X operational mode is introduced. Its command field stores
the documented seven bits, starts with ERO set, and rejects reserved-bit writes
atomically. Capability ID/next fields remain read-only.

Evidence: Intel 317453006EN sections 4.1.1.1-3 and 6.3.3.1-3, plus the physical
reports recorded above. Section 4.1.1 explicitly distinguishes visible registers
in conventional PCI from behavior that only applies during PCI-X transactions.
The PM-disabled EEPROM configuration exposes its documented PMC fields,
including the EEPROM-selected PME clock bit. PM-enabled PMC reads remain
unsupported pending explicit auxiliary-power state. PMCSR, PCI-X status and MSI
registers remain unsupported; capability links are not proof these engines work.

Tests cover all 128 implemented command combinations, partial writes, read-only
metadata, both EEPROM MSI settings, PM capability gating, invalid operations and
isolation from PCI bus mastering/interrupt state. The adapter is still not a
complete enumeratable PCI function and remains unattached to the guest.

Validation on 2026-11-20: the focused bus test passed, then the complete native
Windows suite exited 0 with its final success message
(`logs/native-suite-e1000-cap-links.log` and `.exit`). Both original ChromeOS
serial-login paths reached `localhost login:`. Existing STRAP0 and ASF01
explicit-stop regressions remain passing. No original guest exercised this NIC;
these changes establish component behavior only. The next dependency is the
remaining PCI status/power-management contract before MAC/PHY reset and guest
driver discovery can be supported coherently.

## Conventional PCI status and error acknowledgement

Status at offset 6 now exposes the 82540EM baseline `0x0230`, with latched
bus-error observations. Byte/word accesses and combined command/status DWORD
accesses share state. Status writes selectively clear errors; they cannot set
errors or alter read-only fields. Invalid command bits reject a combined write
before either register changes. PCI status does not mirror the NIC interrupt
line: the status-bit-3 feature is absent on EM.

`e1000_bus_record_pci_errors` records observed signaled target abort, received
target/master abort, and detected parity error. It does not execute transactions
or generate bus signals. The owner must provide actual observations, excluding
Special Cycle master aborts. Unsupported emulator accesses are never converted
to bus errors. PERR/SERR generation remains unsupported. Completion reporting
does not require current BME: disabling initiation need not erase an earlier
transaction's outcome. This is component infrastructure, not a DMA engine.

Evidence: Intel 317453006EN Table 4-4 supplies device-specific fields;
[PCI Local Bus 2.3](https://fricas.org/~p-wyk4/so/pci23.pdf), section 6.2.3,
supplies error-event and acknowledgement semantics. This is a mirrored primary
specification, identified by the [PCI-SIG catalog](https://pcisig.com/PCIConventional/Specs/Base/LocalBus_2.3).
Archived locally as `downloads/pci-local-bus-2.3.pdf`, SHA-256
`db2e7dc54effb89aeb452c24064355827a7e93bd7438d35bde4efdaa252ab5ee`.

Tests exercise latching, repeated events, selective acknowledgement, byte lanes,
read-only fields, invalid accesses, atomic rejection, initialization and
independence from ICR/interrupt state. Full reset, remaining capabilities,
MAC/PHY initialization, DMA and original-driver attachment remain incomplete.

Validation on 2026-11-20: the focused bus test passed, and the complete native
Windows suite exited 0 with its final success message
(`logs/native-suite-e1000-pci-status.log` and `.exit`). Both original ChromeOS
serial-login paths reached `localhost login:`. STRAP0/ASF01 stop regressions
remain passing. No guest exercised the NIC, and no networking or graphics
functionality is claimed. Next: resolve remaining PCI power/capability state,
then integrate documented MAC/PHY initialization and DMA before driver probing.

## EEPROM-gated disabled power management

The serial identity scan now reads raw management control word `0x23` through
the existing hardware-owned Microwire interface. Its diagnostic count increases
by one; this is still not a complete autoload implementation.

PMCSR/BSE/Data (`0xE0..0xE3`) are supported for a deliberately bounded EEPROM
configuration: PM disabled, APME and APMPME clear, and management control word
zero. Reads report D0 with zero enable/status/select/scale/data fields; writes
are discarded as specified for disabled PM and read-only fields. This is not a
successful D3 transition. PM-enabled, APM or management configurations still
reject these accesses without changing state. Runtime WUC/MANC writes remain
unsupported, preventing hidden changes to those dependencies.

Evidence: Intel 317453006EN sections 5.6.24, 5.6.26 and 6.3.3.4-6; section
6.4.1 explains why APM must be considered separately from PCI PM enable.
Nonzero management words are conservatively unsupported rather than assigning
an unproven meaning to the manual's broader “Manageability enabled” condition.

Tests cover the serial word value, ownership and unchanged EEPROM, all aligned
byte/word/DWORD accesses, all requested power states, discarded enable/select
writes, each excluded dependency, invalid accesses and unchanged interrupt/PCI
state. No guest attachment, suspend/resume or wakeup support is established.

### Original probe ordering audit

The pinned `e1000_probe()` calls `pci_save_state()` before `e1000_init_hw_struct()`.
At the same kernel commit, `drivers/pci/pci.c:1747` reads all 16 DWORDs in the
standard header, then saves capability state. The adapter currently rejects
DWORD `0x34` (only the capability-pointer byte is implemented) and `0x38`.
Resolving their documented reserved-field behavior is therefore an earlier
integration dependency than the MAC reset sequence. Do not simply fill the
remaining header with zeros to make the snapshot succeed.

After that snapshot, `e1000_init_hw_struct()` calls `e1000_get_bus_info()`, which
reads MAC `STATUS` at MMIO offset 8 before EEPROM initialization and reset.
That register needs coherent bus-width/speed and link state, not a constant
chosen to pass the driver. These are source-derived dependencies, not observed
guest transactions or proof that earlier enumeration succeeds.

Source: [pinned PCI core](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/pci/pci.c),
archived as `downloads/zork-kernel-pci.c`, SHA-256
`9f01e08cf5ac3c3471ff71c5fc1ec7b7caab5df4f58322490a5606c0cce6c23a`.

Validation on 2026-11-20: focused bus and identity tests passed; the full native
Windows suite exited 0 with its final success message
(`logs/native-suite-e1000-pm-disabled.log` and `.exit`). Both original installed
ChromeOS serial-login tests reached `localhost login:`. Existing STRAP0/ASF01
stops remain passing. No original guest exercised this NIC configuration.

## Complete standard-header reads

PCI Local Bus 2.3 section 6.1 requires reads of reserved configuration registers
to return zero and writes to discard data. Intel Table 4-1 identifies header
bytes `0x35..0x3B` as reserved. The virtual peripheral now applies that standard
contract to these seven bytes, allowing DWORD reads at `0x34` and `0x38`.
The capability pointer at `0x34` remains read-only with value `0xDC`.

This is a standards-based virtual-peripheral policy, not a measured physical
82540EM readout. Intel section 4.1.2 warns that reserved/undefined addresses may
produce indeterminate behavior; this limitation remains relevant to physical
equivalence. No zero fallback is added for device-specific configuration space,
unknown MMIO, or other unsupported operations.

The focused regression checks every DWORD and byte of the 64-byte header
against fixed expected values, all aligned write widths in the newly covered
range, preserved capability metadata and PCI/interrupt state, misalignment,
and continued rejection beyond the standard header. This removes the two
header-snapshot gaps identified by the pinned `pci_save_state()` source audit.
It does not establish execution of that original function or successful PCI
enumeration in the guest. The next driver dependency remains coherent MAC
STATUS and reset/PHY initialization; capability-specific paths also remain
partially implemented.

Validation on 2026-11-20: focused bus tests passed; the complete native Windows
suite exited 0 with its final success message
(`logs/native-suite-e1000-header-snapshot.log` and `.exit`). Both original
ChromeOS serial-login paths reached `localhost login:`. STRAP0/ASF01 explicit
stops remain passing. This NIC is still unattached to the original guest.

## MAC STATUS inputs and link-change publication

The copper-mode adapter now projects explicit modeled inputs into MAC `STATUS`
at offset `0x08`: M66EN, duplex, internal link indication, transmit pause, speed
code and auto-speed-detection code. Fresh initialization leaves these inputs
unknown, and STATUS reads reject without changing the caller's output. There
is no invented reset value or automatic link-up. The first supplied snapshot is
a baseline; subsequent link changes latch LSC through the existing interrupt
controller, after publishing the new status. Masking, delayed unmask delivery
and ICR acknowledgement use the existing state machine.

M66EN is fixed for that initialized adapter. Invalid speed/ASD codes, pause in
half duplex, null inputs and non-copper configurations reject without state
changes. MMIO and indexed I/O share the view; STATUS writes have no effect.
This is a conventional 32-bit PCI view, not PCI-X operation. The input API is
for future MAC/PHY engines to report actual state, not a guest-boot override.
It implements no PHY negotiation, speed detection, pause timer or reset engine.

Evidence: Intel 317453006EN Table 13-5 and section 13.4.17. The pinned
`e1000_get_bus_info()` is extracted unchanged and compiled against the host bus
model by `test_e1000_original_status.py`. Source/header hashes are checked.
It correctly interprets both PCI bus speeds across all 16 speed/ASD combinations;
an inverted-PCI66 negative control fails. This executes original source in a
host harness, not Google's kernel or module in a guest.

Bus tests cover unknown inputs, fixed expected encodings, shared access paths,
read-only behavior, up/down events, repeated observations, masked pending work,
acknowledgement, invalid inputs and fresh-init invalidation. The oracle is part
of the mandatory native build. Next: implement actual PHY/CTRL/reset producers
for these signals; do not seed them with plausible values to bypass that work.

Validation on 2026-11-20: focused bus tests and the original-source oracle with
its negative control passed. The full native Windows suite exited 0 with its
final success message (`logs/native-suite-e1000-status-signals.log` and `.exit`).
Both original ChromeOS serial-login paths reached `localhost login:`;
STRAP0/ASF01 explicit-stop regressions remain passing. No original guest used
the NIC, and no network link, packet traffic or desktop is demonstrated.

## MDI transaction transport

`e1000_mdic` implements queued PHY read/write transactions at MAC offset `0x20`.
Submission clears READY by requiring the documented command form; reads merely
observe state and never execute the backend. Owner-scheduled service can remain
pending, finish a real backend operation, or latch an unsupported-operation
stop. Completed reads use backend data, completed writes require the backend
to have applied their effects. READY is published before an optional MDAC event
enters the existing interrupt mask/acknowledgement path. Read-error completion
requires actual sampled backend data and sets ERROR; unsupported writes cannot
masquerade as a successful transaction or a documented read error.

Evidence: Intel 317453006EN section 13.4.7/Table 13-14 and section 13.4.17.
The pinned driver reads READY in bounded polling loops (50-us read polling,
5-us write polling); the transport does not equate a poll with completion.
Fresh DATA is unspecified, so pre-command reads reject. Busy overwrites,
reserved opcodes, nonzero submission READY/ERROR/reserved bits, and invalid
widths reject. Unsupported backend results stop without completion or a new IRQ.

The bus adapter optionally binds a stationary transport sharing its interrupt
controller, in copper mode only. MMIO and indexed I/O share the transaction.
Absent bindings remain explicit stops. The backend interface is deliberately
separate from PHY semantics; tests use synthetic register cells, not guessed
PHY identity or negotiation results. No MDC frequency, physical transfer
latency, transaction cancellation, hardware reset, or actual PHY is implemented.

Focused tests cover deferred service, real cell writes/reads, pending polling,
address decoding, completion payloads, interrupt enable and masking, delayed
unmask delivery, acknowledgement, sampled read errors, invalid commands,
unsupported-operation latching, fresh initialization and shared bus paths.
Next: implement an evidence-backed PHY register/reset model and a scheduler
before attempting original-driver integration. This transport alone cannot
establish a link or produce the MAC STATUS inputs.

Validation on 2026-11-20: focused transport and bus tests passed, as did the
existing original-source STATUS oracle and negative control. The complete
Windows suite exited 0 with its final success message
(`logs/native-suite-e1000-mdic.log` and `.exit`). Both original ChromeOS
serial-login paths reached `localhost login:`. STRAP0/ASF01 stop tests remain
passing. No original guest exercised this NIC or its MDI transport.

## Copper PHY status latch backend

`e1000_phy_status` provides the documented 82540 copper PHY status register
(MDI address 1, register 1), using Intel 317453006EN Tables 13-15 and 13-17.
The fixed capability fields are `0x7949`; link, negotiation completion, jabber
and remote fault are separate state. Link loss is latched low across recovery
until read. Jabber and remote-fault events are latched high until read, while
ongoing conditions remain visible. Initialization/reset of this status slice
clears dynamic state and retains the documented capabilities.

Reads execute through the MDIC backend interface. Polling the MAC MDIC register
does not consume PHY latches; servicing the PHY transfer does. Unsupported
addresses/registers/writes reject before changing latches or output. This does
not implement the PHY control/reset command, identity, auto-negotiator or link
signal producer. Its observe API must receive actual future modeled conditions;
tests supply synthetic conditions explicitly. No complete PHY is advertised.

The pinned driver reads PHY status twice in link detection paths, including
`e1000_setup_copper_link()` and link checking. The regression
reproduces the two-read distinction through MDIC, plus an intervening link loss,
short-lived and sustained faults, pending polling, unsupported operations and
status-slice reset. Capability advertisement is not evidence that the absent
negotiation/packet engines operate.

Identity dependency: Tables 13-18/19 establish the 82540 PHY OUI/model fields,
but describe its revision nibble as static without supplying a numeric value.
The pinned `e1000_detect_gig_phy()` extracts this nibble separately, and
`e1000_copper_link_mgp_setup()` branches on revision below 4. Do not substitute
the PCI revision for the PHY revision. Matching PHY-revision evidence remains
necessary before admitting a complete identity and its corresponding setup path.

Validation on 2026-11-20: focused PHY/MDIC tests passed. The full native Windows
suite exited 0 with its final success message
(`logs/native-suite-e1000-phy-status.log` and `.exit`). Both original ChromeOS
serial-login paths reached `localhost login:`. STRAP0/ASF01 stop regressions
remain passing. No original guest exercised this PHY backend.

## PHY evidence review: rejected leads, 2026-11-20

Two new leads were inspected and archived with hashes in
`e1000-profile-evidence.json`. Neither supplies the missing PHY revision:

* The OpenBSDLab ot48 report identifies QEMU/KVM in its own boot log. Its
  decoded NIC identity and PCI dump cannot establish physical EM behavior.
* U-Boot commit `f2302d4430e7f3f48308d6a585320fe96af8afbd` mentions a working
  82540EM prototype card in `e1000_setup_link`. The accompanying `0xb220` is
  an EEPROM word 0x0F substitute in the CONFIG_AP1000 branch, not a PHY-ID
  readout. It supplies neither the revision nibble nor a complete EEPROM.

The pinned ChromeOS driver separates the low nibble from its masked
`M88E1011_I_PHY_ID` and selects additional setup for revisions below 4.
Consequently, copying the driver's `0x01410c20` constant as the complete
physical ID would silently choose revision zero without evidence.

Next identity evidence must pair raw PHY registers 2 and 3 with PCI vendor,
device, revision and subsystem IDs, board identification, source/procedure,
boot phase and an unedited artifact hash. A documented revision-specific
manufacturer mapping is an alternative. Until then, leave identity reads
unsupported and avoid implementing a reset that reports completion without
resetting the complete modeled PHY. Independent state-machine work may
continue with explicit synthetic inputs, but cannot establish guest probe.

This review changes documentation only. Manifest parsing, archived hashes,
source locators and diff whitespace were checked; the Windows suite and guest
boots were not rerun. No device behavior, guest integration, GPU evidence or
graphics milestone changed. The Gumboz intake requirements remain in
`gumboz-evidence-intake.md`; neither NIC lead addresses STRAP0 or ASF01.

## Receive address-stage decision

`e1000_filter_address()` combines existing RAR/MTA state with explicitly
supplied, decoded UPE, MPE, BAM and MO controls. It consumes an Ethernet header
starting at the destination address. Exact destination/source selection,
unicast/multicast promiscuity, broadcast acceptance and multicast fallback now
produce a known address-stage decision. With BAM clear, broadcast can still
match the perfect or imperfect filter. Unicast does not consult MTA.

Evidence: Intel 317453006EN sections 3.2.1, 13.4.22 (UPE/MPE/BAM/MO) and
13.5.1-3. The implementation reuses the original-source-checked table helpers.
Short headers, invalid controls, null arguments and required unknown table
state reject without changing output or filter storage. A sufficient
promiscuous/BAM decision does not require reading unused tables. Powered reset
continues to clear RAR validity while retaining MTA contents.

This is an address predicate, not whole-frame acceptance: receive enable,
VLAN, errors, MAC control frames, manageability, FIFO capacity, descriptor DMA
and completion interrupts remain separate work. No whole RCTL register is
accepted or silently masked by this API. Its controls must eventually come
from a modeled controller, not invented guest configuration. No PHY identity,
link negotiation, guest memory or guest software is changed.

The mandatory `test_e1000_address_filter.c` checks all enable combinations,
exact/source matches, all multicast modes, unknown state, broadcast fallback,
reset and invalid inputs. The pinned-source host harness now checks the new
predicate after original RAR programming/reset and all 262144 original-driver
multicast hash cases, retaining the incorrect-byte-order negative control.
These are component tests; no original guest has exercised this NIC.

Next: implement the remaining receive pipeline and descriptor ownership/DMA
contract independently, while keeping probe/reset and PHY identity admission
as explicit prerequisites for attaching the NIC to WHP. Completing an address
decision does not establish networking or advance the GPU evidence boundary.

Validation on 2026-11-20: focused tests and the extended pinned-source host
harness passed. The complete native Windows suite exited 0 and printed its
final success message (`logs/native-suite-e1000-address-stage.log` and `.exit`).
Both preserved original ChromeOS serial-login paths reached `localhost login:`;
the second test boots the separate preserved installation, not a new install.
STRAP0/ASF01 explicit-stop regressions remain passing. No original guest
exercised the new address-stage API, and no network traffic, DRM device or
graphical login was demonstrated.

## Receive VLAN filtering and byte preparation

`e1000_receive_prepare()` composes the address predicate with VET recognition,
12-bit VID lookup and CFI comparison, then optionally removes the four tag
bytes in place. It returns the shortened length and full TCI only for accepted,
stripped frames. Filter rejection leaves bytes intact. Unsupported/invalid
input leaves both packet and output unchanged. VFE and VME are independent:
filtering can retain the tag, and stripping can operate with filtering off.
CFIEN controls the CFI comparison. Only the outer VET match is processed.

Evidence: Intel 317453006EN sections 9.1-9.3, Table 9-3 and section 13.4.22
CFIEN/CFI definitions. The pinned original driver consumes `E1000_RXD_STAT_VP`
and the descriptor's VLAN field in receive paths and separately configures
VME/VFE/CFIEN. This helper prepares data for a future descriptor writer; it
does not publish VP, DD or an interrupt to a guest.

Inputs are owner-provided packet bytes without preamble/FCS and decoded,
explicit controls. No register defaults are invented. The caller must still
handle receive enable, frame length/CRC/errors, MAC-control/manageability
rules, FIFO and descriptor capacity, DMA and completion. Bytes beyond the
returned length are not output and must not be DMAed. Short structural
headers and lengths exceeding capacity reject before access or mutation.
This does not claim hardware disposition of malformed frames.

Mandatory tests cover the Table 9-3 control matrix, all 65536 TCI values,
CFI combinations, configured EtherType, single-tag processing, address
rejection, reset-retained VFTA, unknown state, buffer boundaries and failure
atomicity. The pinned-source host harness additionally prepares packets for
all 4096 VIDs selected by original `e1000_write_vfta()` calls. These are host
component results, not an original guest receiving packets.

Next engineering dependency: descriptor ownership and bounded receive DMA,
with all preceding acceptance gates resolved before publishing completion.
The NIC remains unattached to WHP pending a coherent probe/reset/PHY contract;
GPU STRAP0 and firmware ASF01 remain independently unsupported.

Validation on 2026-11-20: focused tests, the extended pinned-source host
harness and the complete native Windows suite passed. The suite process and
`logs/native-suite-e1000-vlan-prepare.exit` returned 0; its log ends with the
full compatibility-suite success message. Both preserved original ChromeOS
installations reached `localhost login:`. STRAP0/ASF01 stop checks remain
passing. No original guest exercised the NIC, and no new networking or
graphics integration is demonstrated.

## Serialized receive descriptor DMA

`e1000_rx_dma()` writes a supplied, already-accepted packet into actual guest
RAM through an owned legacy descriptor ring. Tail is exclusive; head advances
only after descriptor write-back. Ring wrapping and packets spanning buffers
are supported. Buffer addresses need not be aligned. All descriptor/data ranges
are preflighted before mutation, including the last buffer, and data is copied
before any DD status is written. Length is per buffer, checksum is supplied in
the first descriptor, and final status/errors/VLAN information accompany EOP.
The buffer-address fields are preserved. Non-final invalid metadata fields
are retained rather than assigned a hardware meaning.

Evidence: Intel 317453006EN sections 3.2.2-3.2.6, Tables 3-1 through 3-4,
sections 13.4.25-29, and section 14.4 (exclusive tail). The pinned original
`e1000_rx_desc` declaration and status constants decode DMA output in a host
harness, including a wrong-length-endian negative control. The original driver
tests DD then uses `dma_rmb()` before consuming the fields; no original receive
routine or guest NIC driver has been executed by this harness.

Execution requires serialized ownership with vCPUs stopped and stable RAM and
configuration. This is not an asynchronous DMA engine or a claim about PCI
transaction atomicity. Controller enable and PCI bus-master gates must be true.
Actual checksum, filter, VLAN and error outcomes must come from the owner;
synthetic test metadata is explicitly fixture input, not a working ingress
engine. The existing address/VLAN helpers do not yet supply all those outcomes.
No timer, IRQ, counters, register decoder, descriptor packing or global reset
is implemented here.

Supported host scope is 1..65535 packet bytes and all seven documented decoded
buffer sizes. Oversize packets, invalid geometry, unavailable descriptors,
null buffers, RAM faults, aliasing, reserved metadata and already-done owned
descriptors stop without changes. These conservative stops do not emulate
physical overflow, bus errors, null-descriptor processing or recovery. The
preflight checks bytes actually transferred; unused buffer capacity need not
be mapped. Software must not mistake failure for successful reception/drop.

Mandatory component tests cover scatter writes, wrap, exclusive tail, final
metadata, checksum placement, all buffer sizes, unaligned buffers, RAM's final
byte, stale DD, gates, malformed geometry and failure atomicity. Empty-ring and
reposting tests exercise ownership without claiming a whole-device reset.

Next: supply evidence-backed ingress checksum/error/filter metadata and connect
the controller lifecycle and interrupt conditions. A coherent PHY/probe/reset
contract remains necessary before WHP attachment. STRAP0/ASF01 are unchanged.

Validation on 2026-11-20: focused DMA tests, pinned original descriptor layout
and negative control passed. The complete native Windows regression process
exited 0, as recorded in `logs/native-suite-e1000-rx-dma.exit`; the matching log
ends with the full-suite success message. Both preserved original ChromeOS
installations reached `localhost login:`. STRAP0 and ASF01 explicit-stop
regressions remain passing. No original guest has exercised the NIC or this
DMA operation; networking, DRM availability and graphical login remain
undemonstrated.

## Packet checksum from prepared bytes

`e1000_packet_checksum()` computes the one's-complement packet checksum from
the decoded 8-bit PCSS offset. Input must already reflect configured stripping:
removed VLAN/FCS bytes are excluded, retained bytes are included. It uses
explicit network-octet pairing, an odd trailing byte padded with zero, and
bounded end-around carry. It does not zero any existing checksum field.

Evidence: Intel 317453006EN sections 3.2.9 and 13.4.47 define the post-stripping
PCSS byte stream; [RFC 1071 sections 1-3](https://www.rfc-editor.org/rfc/rfc1071.txt)
define one's-complement checksum arithmetic and the published sum DDF2 vector
(complemented result 220D). PCSS outside its 8-bit range or at/beyond the packet
end is explicitly unsupported, with unchanged output. No undocumented empty
range result is supplied.

The mandatory host test covers the published vector, odd data/offsets, every
PCSS value, zero and carry-heavy buffers, invalid inputs, and retained suffix
bytes. A composition test strips a VLAN header, computes the resulting packet
checksum and verifies it in the first descriptor after real guest-RAM DMA.
Other ingress metadata in that test remains synthetic fixture input.

This calculation does not determine IP/TCP/UDP validity, set IPCS/TCPCS or
IPE/TCPE, verify the Ethernet CRC, or implement the RXCSUM register. The pinned
original `e1000_rx_checksum()` relies on status/error flags and does not use its
packet-checksum argument; passing this component test cannot prove successful
original-driver offload behavior. Next: actual IP/transport parsing and
checksum flags, followed by lifecycle/interrupt integration. PHY admission,
STRAP0 and ASF01 remain unresolved; the NIC is still unattached to WHP.

Validation on 2026-11-20: focused checksum/composition tests and the complete
native Windows suite passed. The process and
`logs/native-suite-e1000-packet-checksum.exit` returned 0, and the matching log
contains the final compatibility success message. Both preserved original
ChromeOS installations reached `localhost login:`. STRAP0/ASF01 stop tests
remain passing. No original guest exercised this checksum path; networking
and graphical ChromeOS are not newly demonstrated.

## IPv4 receive checksum flags

`e1000_ipv4_checksums()` analyzes a decoded IPv4 datagram with IPOFL enabled
and an explicit TUOFL selection. It calculates the header checksum over IHL,
including options, and reports IPCS/IPE. For complete TCP/UDP datagrams it
checks the transport checksum including the IPv4 pseudo-header and reports
TCPCS/TCPE. Total Length bounds the datagram, excluding trailing link padding.
Fragments receive IP-only checking; transport flags are not fabricated from
partial data. Non-TCP/UDP protocols receive IP-only checking.

Evidence: Intel 317453006EN section 3.2.9, Table 3-5, sections 3.2.9.3/5 and
descriptor status/error definitions; [RFC 791](https://www.rfc-editor.org/rfc/rfc791.txt)
for IPv4 layout, [RFC 768](https://www.rfc-editor.org/rfc/rfc768.txt) for UDP,
and [RFC 9293](https://www.rfc-editor.org/rfc/rfc9293.txt) for TCP pseudo-header
and checksum rules. Checksum arithmetic reuses the tested packet helper.

Malformed/truncated headers, IP-in-IP protocols 4/41, transport checking with
source-routing options or a corrupt IP header, and UDP checksum omission or
length disagreement remain explicit unsupported results with unchanged output.
These are conservative emulator stops, not claims about physical packet-drop
or status behavior. IPOFL-disabled combinations, IPv6, Ethernet/SNAP framing
and full ingress acceptance are not supplied by this datagram API. It emits
only checksum flags; the owner still supplies other status/error conditions.

Mandatory tests use independently generated fixed TCP/UDP vectors (odd payloads
and options), corruption, every truncated prefix, fragments, padding, controls
and malformed/unsupported cases. A hash-pinned host harness executes the
unchanged original `e1000_rx_checksum()` consumer using generated flags. It
checks checksum trust for valid UDP, software fallback on corruption and on absent
transport checking, plus a negative control that suppresses TCPE. This is
original-source host integration, not original-guest NIC integration.

Next: extend supported framing/IPv6 and controller lifecycle/interrupt routing;
keep unresolved ingress cases explicit. PHY identity/probe/reset admission is
still required before exposing the NIC to WHP. GPU and firmware blockers are
unchanged.

Validation of the IPv4 checksum change on 2026-11-20: focused vectors and the
pinned original-consumer harness passed, including the suppressed-error
negative control. The complete native Windows suite exited 0 with its final
success message (`logs/native-suite-e1000-ipv4-checksum.log` and `.exit`). Both
preserved original ChromeOS installations reached `localhost login:`.
STRAP0/ASF01 explicit-stop checks remain passing. No original guest exercised
the NIC; no networking, DRM or graphical-login milestone is promoted.

## IPv6 and Ethernet checksum dispatch

`e1000_ipv6_checksums()` validates direct TCP/UDP using the IPv6 pseudo-header
and reports TCPCS/TCPE without inventing an IPv6 header checksum. Payload
Length bounds reads and excludes trailing link padding. Padded Hop-by-Hop and
Destination headers can be traversed, excluding their bytes from the transport
pseudo-header length. Each header and the aggregate supported extension span
are limited to 64 bytes. The aggregate limit is a conservative implementation
scope, not a claim about the physical controller's chain limit.

Evidence: Intel 317453006EN sections 3.2.9.2/4/5 and Table 3-5;
[RFC 8200 sections 3, 4 and 8.1](https://www.rfc-editor.org/rfc/rfc8200.txt).
Routing headers remain unsupported: [RFC 6275 section 11.3.3](https://datatracker.ietf.org/doc/html/rfc6275#section-11.3.3)
distinguishes type-2 wire state from post-processing state. Do not infer the
controller's pseudo-header destination handling from an already-processed
header. Fragments, tunnels, jumbo payloads, non-padding options and omitted
UDP checksums also remain explicit stops. No physical error/drop status is
assigned to those cases.

`e1000_frame_checksums()` dispatches Ethernet II, one outer configured VET tag,
or standard AA-AA-03/000000 SNAP to the existing IPv4 or new IPv6 validator.
SNAP's declared length bounds the payload independently of the supplied buffer;
padding cannot repair a truncated datagram. Required offload controls are
explicit inputs. Unsupported control combinations, stacked tags, non-IP frames
and other encapsulations reject without changing output. This is not a general
receive-acceptance decision; address, CRC, errors and lifecycle gates still
belong to the owner.

Focused tests cover fixed IPv6 TCP/UDP vectors, corruption, every truncated
prefix, supported extension sizes/chains, padding, malformed options and
unsupported headers. Framing tests cover both IP versions, VLAN, SNAP,
configured VET, length isolation and controls. The pinned original-consumer
harness now includes Ethernet dispatch, computed packet checksum, actual RAM
DMA and consumption of the published descriptor checksum flags. It verifies
valid IPv6 UDP checksum trust and corruption fallback. Acceptance/gates remain
synthetic fixture inputs; this is not guest NIC integration.

Next: controller lifecycle/interrupt integration and unresolved ingress modes,
with PHY/probe/reset evidence still required before WHP attachment. STRAP0 and
ASF01 remain explicit unsupported interfaces.

Validation on 2026-11-20: focused IPv6/framing tests and the extended original
consumer harness passed. The complete native Windows suite process and
`logs/native-suite-e1000-ipv6-framing.exit` returned 0; the matching log ends
with the full-suite success message. Both preserved original ChromeOS
installations reached `localhost login:`. STRAP0/ASF01 explicit-stop checks
remain passing. No new original-guest NIC, DRM or graphical-login result is
claimed.

## Receive DMA completion to interrupt causes (2026-11-20)

`e1000_rx_complete()` connects the bounded receive DMA engine to the existing
82540 interrupt cause/mask block. Its inputs are an already accepted, prepared
packet, actual metadata, decoded receive controls, and a stable interrupt
binding. It does not attach the NIC to WHP or complete receive admission.

Evidence: [Intel 317453006EN revision 4.0](https://www.intel.com/content/dam/doc/manual/pci-pci-x-family-gbe-controllers-software-dev-manual.pdf),
sections 3.2.7.1-3, 13.4.17, 13.4.22 and 13.4.32. With RDTR zero,
completed packet storage produces RXT0; RADV is disabled regardless of its
value. A nonzero RSRPD size produces SRPD for retained packet lengths at or
below the threshold. RDMTS selects half, quarter or eighth of the descriptor
ring; RXDMT0 records free-descriptor equality during consumption. Cause masks
match `E1000_ICR_RXT0`, `E1000_ICR_SRPD` and `E1000_ICR_RXDMT0` in the previously
pinned `f1167629f209` e1000 header.

The wrapper preflights configuration/binding, performs real DMA, then publishes
causes. It preserves a threshold event reached inside a multi-descriptor batch,
even when the final available count is below the threshold. No event is
fabricated merely because the ring starts below it. Descriptor exhaustion,
invalid RAM, missing bindings, reserved threshold selections and unsupported
delay/FPD modes stop without RAM, ring or interrupt mutations.

This is serialized component behavior: all vCPUs remain stopped through the
batch and cause publication, with synchronous non-reentrant callbacks. It does
not model intermediate interrupt timing, descriptor packing, nonzero delay
timers, FIFO overrun recovery, controller reset or PCI/platform delivery. There
is no additional persistent state or new reset default. Existing cause
masking/acknowledgement handles repeated completions. Full device lifecycle
remains separate work.

`test_e1000_rx_completion.c` checks all eight-entry head/tail pairs, three
threshold selections and one-to-seven descriptor consumption counts; all 4096
small-packet settings; memory visibility at assertion; wraparound; masking,
unmasking, ICR read/W1C acknowledgement and subsequent completion; invalid
configuration, gates and later-buffer DMA failure. The mandatory Windows build
runs this test. These are host component tests, not original-guest NIC traffic.

Next dependencies remain controller lifecycle/ingress integration and the
unresolved PHY/probe evidence required before WHP attachment. This change
provides no new AMDGPU, DRM or graphical-login evidence. STRAP0 and ASF01
remain explicit stops.

Validation: the focused C test passed with `-Wall -Wextra -Werror`. The full
`scripts/test-windows.ps1` process returned 0; local
`logs/native-suite-e1000-rx-completion.exit` records 0 and its matching log ends
with the full-suite success message. This includes the new mandatory test and
the GPU/firmware explicit-stop regressions. Both original preserved-installation
logs (`cros-box-installed-tpm.log`, `fresh-20261117-regression-boot.log`) reached
`localhost login:` during this run. No fresh installation was performed.

## Ethernet FCS integrity stage (2026-11-20)

`e1000_receive_fcs()` checks the received Ethernet CRC before VLAN stripping.
Input includes DA through the four wire FCS bytes; it excludes preamble/SFD.
It reports CRC validity, whether this stage passes the frame under SBP, the
CE descriptor error for an admitted corrupt frame, and the retained length
under SECRC. Input bytes are never changed. Callers must distinguish known
CRC rejection from an unsupported call and must not DMA a rejected frame.

Evidence: Intel 317453006EN Table 3-3 defines CE; Table 13-67 defines SBP
and SECRC. CRC stripping precedes checksum calculation and excludes those
bytes from DMA and descriptor length. The [Microchip Ethernet reference,
section 35.4.1.7](https://ww1.microchip.com/downloads/en/DeviceDoc/DS-61155A.pdf)
specifies the Ethernet FCS coverage and polynomial. The reflected polynomial
is `0xEDB88320` (normal form `0x04C11DB7`), with all-ones initialization and
final complement. [RFC 1662 appendix C.3](https://www.rfc-editor.org/rfc/rfc1662#appendix-C.3)
provides an independent reference for the same CRC-32 computation and byte
encoding; its PPP framing and acceptance rules are not used for this NIC.

Supported input length is explicitly bounded to 64..1522 bytes for this host
stage. That is not a claim that every such packet passes the physical length
filter. The owner still establishes frame-size policy, address/VLAN acceptance,
MAC-control handling, octet alignment, PHY errors and lifecycle gates. Short,
jumbo or absent-FCS input remains unsupported. Backends that omit FCS must
declare that fact; no CRC is fabricated. No counters or reset state are added.

`test_e1000_fcs.c` uses independent Python zlib vectors at both supported size
boundaries, all SECRC/SBP combinations, and single-bit corruption at every
data/FCS bit. It checks immutable inputs, invalid calls and output preservation.
The connected component fixture verifies actual RAM bytes, descriptor length,
CE publication and completion interrupts for accepted frames, and no completion
for CRC rejection. Other ingress gates and checksum metadata remain fixture
inputs. These tests do not execute an original guest network driver.

Next: integrate the remaining receive admission/lifecycle contracts with the
controller. PHY identity/probe evidence is still required before WHP attachment.
The Gumboz GPU and firmware evidence blockers remain unchanged.

Validation: the focused C test passed with warnings treated as errors. The
complete native Windows suite returned process exit 0 and recorded 0 in
`logs/native-suite-e1000-fcs.exit`; the matching log ends with the full-suite
success message. Both preserved ChromeOS installations reached serial login
in this run. GPU and firmware explicit-stop regressions remain passing. No
new original-guest NIC traffic, DRM availability or graphical login is claimed.

## Receive ring connected to the bus adapter (2026-11-20)

The optional `e1000_bus_bind_rx_ring()` binding exposes RDBAL, RDBAH, RDLEN,
RDH and RDT through both register BAR MMIO and IOADDR/IODATA. These registers
reference the same stationary `e1000_rx_ring` used by DMA; there is no shadow
head or fake completion state. Existing unbound adapters still reject these
accesses.

Evidence: [Intel 317453006EN revision 4.0](https://www.intel.com/content/dam/doc/manual/pci-pci-x-family-gbe-controllers-software-dev-manual.pdf),
sections 13.4.25-29. RDBAL ignores low four write bits; RDLEN ignores low seven.
Reserved high length/head/tail bits are rejected rather than assigned behavior.
Both base halves have unspecified initial values, so reads remain unsupported
until the corresponding half is programmed. RDH writes require a safe
post-reset setup window before receiver enable. Live tail posting is supported;
live base/length/head reconfiguration remains an explicit stop.

The owner supplies known initial length/head/tail values and stationary,
serialized lifecycle inputs: receiver enabled and safe post-reset programming
window. These inputs are not a substitute for implementing RCTL or reset.
`e1000_bus_rx_ready()` requires both base halves, valid ring geometry and
buffer size, receiver enable, closed setup window and PCI BME. It is a necessary
DMA gate, not full packet admission or RAM validation. MSE/IOSE gate register
access independently of BME. Full reset must also invalidate/reestablish the
binding's base-known state; no reset operation is exposed by this slice.

`test_e1000_rx_bus.c` programs the ring through both transports, runs real
receive DMA, reads the advanced head, acknowledges through ICR, replenishes the
tail and receives another packet. It also checks unknown/unbound reads,
alignment masks, unsupported/reserved writes, lifecycle restrictions, BME,
MSE, invalid geometry, invalid buffer size and preserved values on rejection.
The fixture supplies lifecycle and admitted-packet inputs. This is host-side
bus/device integration, not a synthetic WHP guest or original ChromeOS driver
probe. The Windows build runs it as a mandatory regression.

Next dependencies: actual RCTL/reset lifecycle and remaining receive admission,
followed by PCI/PHY probe completion and WHP attachment. No guest binary or
GPU profile is changed; STRAP0/ASF01 evidence stops remain required.

The pinned original [`e1000_configure_rx()`](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/net/ethernet/intel/e1000/e1000_main.c)
programs RDLEN, RDBAH, RDBAL, RDT and RDH in that order. Its surrounding RCTL
and delay-timer setup remains unsupported by this bus slice. Source inspection
establishes a driver dependency, not successful execution of that function.

Validation: focused compilation/tests passed with warnings treated as errors.
The complete Windows suite returned process exit 0, recorded 0 in
`logs/native-suite-e1000-rx-bus.exit`, and emitted the final full-suite success
message. Both preserved original ChromeOS installations reached serial login
during this run. The mandatory test includes the new controller binding;
existing firmware/GPU explicit-stop tests remain passing. No fresh installation
or original-guest NIC/graphics integration is claimed.

## Transmit descriptor DMA component

`e1000_tx_dma.c` adds the complementary legacy transmit-descriptor path. It
walks guest-owned descriptors from head through an EOP descriptor, validates
all buffer ranges and aliases against the descriptor ring, assembles the packet
from actual guest RAM, and calls an explicit host sink. Only an accepted sink
result retires descriptors with DD and advances head; rejected or malformed
DMA leaves guest memory and ring pointers unchanged. The implementation does
not claim a network backend, link state, interrupt routing, or original-driver
integration. `test_e1000_tx_dma.c` covers multi-descriptor assembly, sink
rejection, missing EOP and out-of-range buffers. The remaining dependency is a
real Windows packet backend plus the controller's TX register/lifecycle
integration.

## WHP attachment audit

An opt-in, uncommitted WHP attachment experiment exposed the documented
`8086:100e` function at a separate PCI slot and ran the original kernel's PCI
enumerator. The guest reached configuration offset `0xe8`, where the current
82540EM evidence package intentionally stops because the post-PCI-X capability
layout and reserved-field semantics are unresolved. The experiment was rolled
back; no synthetic capability chain or zero-read fallback was retained. This
is useful integration evidence, not a networking milestone: the next required
input is revision-matched capability documentation before exposing the NIC to
the guest.

`e1000_tx_completion.c` now publishes TXDW only after an accepted packet
sink operation and adds TXQE when the post-operation ring is empty. The focused
test verifies interrupt masking/acknowledgement and that sink rejection emits
neither completion nor descriptor retirement. This is still component evidence;
the WHP owner must provide a real sink and invoke it from the guest-visible
controller lifecycle before original ChromeOS networking can be claimed.

## Bounded loopback backend

`e1000_loopback.c` connects the accepted TX sink to the existing RX completion
path through a four-packet bounded queue. It copies only accepted packet bytes,
delivers them through real RX descriptor DMA and interrupt publication, and
retains the queued packet if RX validation or completion fails. Queue-full
admission is rejected without claiming delivery. This proves a complete
host-side packet handoff, but it is intentionally not Internet connectivity or
an original-guest NIC attachment; the next dependency is a Windows packet
backend and WHP controller wiring.

The same bus adapter now exposes documented TDBAL/TDBAH/TDLEN/TDH/TDT state
through a bound transmit ring. Setup-window writes establish the real base and
length; live tail posting is allowed, while `e1000_bus_tx_ready()` requires PCI
bus mastering, a closed setup window, aligned geometry and both base halves.
`test_e1000_bus.c` covers this binding and readiness gate. It is still not a
guest-visible NIC attachment or a host network backend.

The pinned [8254x Software Developer's Manual](https://pdos.csail.mit.edu/6.1810/2023/readings/8254x_GBe_SDM.pdf), sections 4.1.1 and 4.1.3, now supplies
component evidence for the former WHP stop: E8h is the PCI-X status DWORD with
initial requester identity bus `FFh`, device `1Fh`, function `0`; 82540EM does
not support PCI-X operating mode, and F0h is the optional MSI capability. The
bus model exposes the read-only E8h snapshot (`0x0000fff8`) and keeps status
writes side-effect-free. PCI-X transaction behavior and MSI enablement remain
explicit stops, so guest NIC initialization is still not claimed.

The same evidence-backed slice now exposes MSI capability ID/control and the
message address/data registers only when EEPROM word `0x0F` leaves MSI visible.
Address/data writes persist with the documented alignment and width; setting
MSI Enable remains rejected because no WHP MSI delivery path is attached.
Disabled-MSI profiles continue to reject the absent capability range.

`e1000_rx_control.c` adds the pinned driver’s documented RCTL/RSRPD register
contract: supported filtering and buffer-size fields, RDMTS decoding, EN state,
RSRPD bounds, and software-reset self-clear that resets receive control state.
Unsupported bits and widths reject without mutation. The e1000 bus now routes
MMIO offsets `0x100` (RCTL) and `0x2c00` (RSRPD) to that same state, so PCI-visible
accesses exercise the tested lifecycle rather than a disconnected helper model.
This remains component evidence only; no WHP networking attachment or guest
packet transport is claimed.

`e1000_bus_receive_packet()` now provides the corresponding bus-owned ingress
boundary: an owner-supplied frame is accepted only when the bound ring passes
PCI bus-master, RCTL.EN and lifecycle gates, then it is delivered through the existing
guest-memory-bounded RX DMA/completion and interrupt path. Invalid guest-memory
access leaves the ring and interrupt state unchanged. This is a deterministic
device-model injection API, not a host-network backend or evidence of guest
network connectivity.

The bus also exposes `e1000_bus_service()` as the owner-scheduled MDIC progress
boundary. It advances only a bound transaction through the real MDIC backend;
an absent or failed PHY binding remains an explicit failure rather than a
fabricated probe result.

`e1000_bus_transmit()` provides the symmetric bus-owned TX boundary. It invokes
the validated descriptor DMA path only after PCI bus-master and ring lifecycle
gates pass; DD retirement and TXDW/TXQE causes occur only after the supplied
sink accepts the complete packet. Sink rejection leaves guest memory and ring
pointers unchanged. This is still not WHP packet transport.

The PCI command model now accepts the documented `INTX_DISABLE` bit (`0x400`)
and gates legacy line delivery without dropping latched causes. Re-enabling the
bit re-evaluates pending causes; MSI enablement remains unsupported.

An opt-in `--e1000-probe` WHP adapter now exposes the modeled function at PCI
00:04.0 (`8086:100e`) with separate config, I/O, and MMIO traps. The original
ChromeOS kernel enumerated the function, accepted the PCI-X capability snapshot,
disabled/re-enabled legacy interrupts, and assigned BAR0/BAR1/BAR2 and the ROM
window. The run did not bind an e1000 driver or create `/dev` networking, so this
is guest-enumeration evidence only; the adapter remains disabled by default and
has no host packet backend.

The same opt-in adapter was also attached to the installed Gumboz KERN-A/root
boot. The normal init path repeatedly enumerated `00:04.0 [8086:100e]`, assigned
the modeled BARs and PCI-X snapshot, and continued into ChromeOS userspace
without a kernel panic. No e1000 probe, module load, network interface, or
packet path appeared; `frecon` independently continued to report no suitable
DRM driver. This strengthens PCI/configuration integration evidence only and
does not promote the NIC or graphics milestones.

## Original module-load probe

The recovery guest can mount the original ROOT-A filesystem and confirms the
driver inventory contains
`/lib/modules/6.6.143-09594-gf1167629f209/kernel/drivers/net/ethernet/intel/e1000/e1000.ko.gz`
plus matching `modules.dep` files. The diagnostic
`tests/test_e1000_module_probe.py` decompresses the preserved module inside
the unmodified guest, verifies the decompressed ELF hash
`940150232ae273bc1ee3aefa05362d351dedc8e8c3a6dbec02c7eef53f0d5bb8`, and
attempts `insmod`, followed by `modprobe`.

The load is rejected by the guest's existing kernel policy before the e1000
probe runs: BTF validation reports `Invalid name` / `failed to validate module
[e1000] BTF: -22`, and LoadPin denies the module (`Operation not permitted`).
The same probe records a correct guest-visible PCI modalias and uevent
(`pci:v00008086d0000100E...bc02sc00i00`, `PCI_ID=8086:100E`), so the missing
bind is not a malformed PCI identity. This is an observed guest-security/module
format boundary, not evidence that the virtual NIC initialized. The test records
the exact failure and preserves the distinction between PCI enumeration, module
loading, and actual networking.

## First original-driver probe

An isolated copy of the installed image was booted with the original KERN-A and
verity root, then the guest's own `/sbin/modprobe e1000` was invoked. LoadPin
accepted the module from the read-only dm-0 root, and the unmodified driver
attached to `0000:00:04.0`. This is the first original-driver integration result
for the virtual NIC.

The driver read STATUS at MMIO `0x008` several times and then advanced to a
write at MMIO `0x0400` (value `0x8`), where the model still stops explicitly.
The legacy interrupt message also reports `PCI INT A: no GSI`; no network
interface or packet exchange is claimed. The reset STATUS read now returns the
documented conventional-PCI/link-down baseline (`0`), while negotiated fields
remain producer-controlled through `e1000_bus_status_inputs()`.

The bus model now implements the documented TCTL register at `0x0400`, including
the PSP bit and self-clearing software reset. Host tests cover readback, reset,
and rejection of undefined bits. The next guest probe is expected to reach the
documented CTRL register at `0x0000`; this remains an integration checkpoint,
not a claim of a working network interface.

## Original e1000 initialization slice (continued)

The Windows owner now binds the tested MDIC service to a separate, explicitly
scoped PHY-status provider. Supported status reads complete through the real
MDIC transaction path and publish the documented completion interrupt. PHY-ID
and other unestablished registers return an MDIC read error; no identifier or
link state is fabricated. The installed guest progressed through MDIC polling
and then exercised the standard flow-control registers: FCT (`0x0030`), FCAH
(`0x002c`), FCAL (`0x0028`), FCTTV (`0x0170`), FCRTL (`0x2160`), and FCRTH
(`0x2168`). Each has persistent state, width/reserved-bit checks where
documented, and host regression coverage.

The model now exposes TXDCTL (`0x3828`), the documented read/clear statistics
from CRCERRS through TSCTFC (`0x4000`–`0x40fc`), and AIT (`0x0458`). The latest
original-driver run progressed beyond the prior explicit stops: the stock
module initialized `eth0` and logged `Intel(R) PRO/1000 Network Connection`.
This is guest driver/device initialization evidence only. Host packet
transport, link negotiation, DHCP, and end-to-end connectivity remain
unverified. The read-only guest state probe reports `eth0` operational state
`down`, carrier `0`, and the deterministic virtual MAC `02:00:00:10:00:00`.
The run also logged a hardware-error message that requires a separate
investigation; no automatic link-up value is injected.

The PHY slice additionally supports the standard MII BMCR register (MDI
register 0), including persistent control readback and the documented
self-clearing reset bit. This is component evidence only; the Windows owner
does not publish link-up state unless a future, real link producer is attached.

The WHP owner now binds real TX/RX ring objects to the bus and derives their
setup-window lifecycle from the guest's TCTL/RCTL writes. A bring-up diagnostic
using `ip link set eth0 up` consequently progresses through guest TDLEN/TIPG,
TIDV/TADV, RDTR/RADV, RXCSUM, ring-head programming, and ITR. The interrupt
model now retains the documented throttle value and accepts the maskable RXSEQ
bit without creating an RXSEQ event producer. The latest original-guest run
still reports `PCI INT A: no GSI`, keeps `eth0` down/carrier 0, and logs the
driver's hardware-error message; no packet delivery or connectivity is claimed.
Packet delivery remains unclaimed until a real host sink/ingress scheduler and
guest interrupt route are attached.

The generated ACPI `_PRT` now also maps virtual PCI function `00:04.0` (the
e1000) INTA to synthetic GSI/PIC input 10, matching the device's published PCI
interrupt-line field. The same original-guest bring-up probe no longer emits
`PCI INT A: no GSI` or `Unable to allocate interrupt`; it still leaves `eth0`
down with carrier `0`, without the earlier driver's `Hardware Error`. This is
interrupt-routing and stock-driver initialization evidence, not link or
connectivity evidence.

The PHY model now includes the pinned 82540/M88 source-defined management
contract: Marvell `M88E1011_I_PHY_ID` (`0x01410c20`), IEEE advertisement and
partner registers (4/5), 1000BASE-T control (9), and the M88 specific control,
status, and extended-control registers (16/17/20). Reads and writes retain real
state and unsupported registers still fail explicitly. With the 82540's
source-defined `M88E1011_I_PHY_ID` selected, the original guest now initializes
`eth0` without `Hardware Error`; carrier remains down because no external link
producer is attached, so connectivity is still unverified.

## Explicit loopback link profile

The owner now exposes an opt-in `--e1000-loopback` profile for integration
testing. It uses the existing bounded loopback queue and publishes a real
1000-Mbps/full-duplex link state through the e1000 bus and PHY state machines;
the default profile remains link-down and does not claim host connectivity.
During the first loopback bring-up, the pinned Linux e1000 source showed one
additional post-link read: M88 PHY register 21, the 1000BASE-T idle-error
status register. The model now completes that documented read with a persistent
zero idle-error value while retaining explicit rejection for writes and unknown
registers. Host tests cover the new read contract, and the unmodified installed
ChromeOS guest reaches `NIC Link is Up 1000 Mbps Full Duplex` without an MDIC
service failure. This is link-state and driver-initialization evidence only;
packet transport, DHCP, and end-to-end connectivity remain unverified.

The optional `--packet` guest probe now assigns `192.0.2.2/24` and sends one
stock-kernel ping request in the loopback profile. The original guest reaches
the ping command and the VM completes the TX/RX descriptor path without an
emulator stop; the request receives no reply because no peer or ARP responder
is modeled. This is original-driver packet-path evidence, not successful
network connectivity.

The loopback owner now also dispatches actual legacy TX descriptors when the
guest writes TDT: descriptor DMA assembles an EOP-terminated frame, publishes
TX completion causes, queues the accepted bytes, and delivers them through the
existing RX DMA/completion path once a valid receive ring is enabled. The
descriptor validator accepts the source-defined 82540 command bits used by the
stock driver, including `0x8b` (EOP/IFCS/RS/IDE), while still rejecting
unsupported extended/VLAN/segmentation forms. Host loopback tests and the full
Windows suite pass. The current original-guest probe does not generate a test
frame, so guest packet exchange and DHCP remain unclaimed.

## Deterministic loopback Ethernet peer

The opt-in `--e1000-loopback-peer` profile adds a standards-defined synthetic
peer at `192.0.2.1`/`02:00:00:00:00:01`. It answers Ethernet ARP requests and
IPv4 ICMP echo requests using real queued frames, RX descriptor DMA, and the
existing interrupt path. Host tests cover ARP response construction and queue
admission. This profile is a deterministic integration fixture, not a host
network adapter or Internet path. The original guest currently emits the ARP
and ICMP requests without an emulator stop, but the ping reply is not yet
accepted by the guest stack; RX/interrupt tracing is the next dependency.
The latest trace narrows this further: peer responses are accepted by the
queue, written through RX DMA, and advance the guest-visible receive head.
The stock guest still reports no ping reply, so the remaining contract is the
driver's interrupt acknowledgement/filter path rather than frame construction
or DMA bounds.

## Hardware-shaped loopback FCS and guest ping

The deterministic peer now appends the four-byte Ethernet FCS space to every
RX frame. This follows the pinned e1000 driver's `e1000_clean_rx_irq()` path,
which subtracts four bytes from the descriptor length before handing a packet
to the network stack. The previous peer omitted that hardware-visible suffix;
the stock driver consequently truncated ICMP replies and discarded them after
checksum validation.

The ARP response is now 64 bytes (60-byte minimum Ethernet frame plus FCS), and
an ICMP response is padded to the minimum frame size before the same four-byte
suffix is added. The peer does not claim a real physical link or external
network access.

Guest evidence: the unchanged installed ChromeOS e1000 module brought up `eth0`
and completed `ping -c 1 192.0.2.1` with `1 received, 0% packet loss` under the
explicit loopback-peer profile. This proves the guest TX/RX descriptor, DMA,
interrupt, ARP, and ICMP path only; default networking remains disconnected.

## Deterministic DHCP configuration

The same opt-in synthetic peer now answers standards-shaped DHCPDISCOVER and
DHCPREQUEST packets. It validates the IPv4/UDP ports, BOOTP cookie, client
hardware type/length, message type, requested address and server identifier
before publishing a reply. A DISCOVER receives an OFFER and a matching REQUEST
receives an ACK for `192.0.2.2`, with a one-hour lease, `/24` subnet, router and
DNS server `192.0.2.1`. Replies use real Ethernet/IP/UDP/DHCP bytes and are
queued through the existing RX DMA and interrupt path; malformed or mismatched
requests are ignored without a fabricated response.

Host regression coverage checks OFFER and matching REQUEST/ACK transitions, the
assigned address, checksums, and rejection of a request for a different lease.
This establishes deterministic guest-side address configuration for the
explicit loopback-peer profile only. It does not provide a Windows packet
bridge, DHCP service on the host network, or Internet connectivity.

An unchanged installed-guest probe attempted the native `udhcpc` path after
bringing `eth0` up. This ROOT-A does not package `udhcpc` (`/bin/sh: udhcpc:
not found`), so no guest DHCP exchange or assigned address is claimed. The
probe did confirm the stock e1000 link reached `LOWER_UP`; DHCP remains a
component-level capability until a guest-provided DHCP client or another
original userspace path exercises it.

## Native Windows backend inventory

The host-side backend boundary was checked on the development machine after the
loopback work. No Npcap/WinPcap service, `dumpcap`, `windump`, or equivalent
packet-capture/injection provider is installed. The physical Ethernet and Wi-Fi
adapters are disconnected; the only active virtual adapter is the unrelated WSL
Hyper-V interface. Windows raw IP sockets cannot carry the guest's original
Ethernet frames, ARP, FCS, and e1000 ingress metadata, so they are not a valid
substitute for this device model.

This leaves the real-link milestone dependent on an explicitly installed and
authorized Windows packet provider (or a Hyper-V switch/extension with the same
frame-level contract). The deterministic loopback peer remains the complete
no-driver test path; no external connectivity is claimed from this inventory.

## Optional dynamically loaded Npcap frame provider

`devices/e1000/e1000_host_packet.{h,c}` adds an opt-in provider interface for a
separately installed WinPcap-compatible Npcap `wpcap.dll`. CrOS-Box does not
bundle Npcap binaries or install its driver. The caller must select one exact
Npcap adapter name; there is no automatic/default adapter. The provider checks
that the requested name appears in `pcap_findalldevs`, opens that device with a
65,535-byte snapshot length, promiscuous capture and a 1 ms timeout, enables
nonblocking reads, and accepts only `DLT_EN10MB` Ethernet. The API and return
codes are documented by Npcap's [`pcap_open_live`](https://npcap.com/guide/wpcap/pcap_open_live.html),
[`pcap_setnonblock`](https://npcap.com/guide/wpcap/pcap_setnonblock.html),
[`pcap_datalink`](https://npcap.com/guide/wpcap/pcap_datalink.html), and
[`pcap_next_ex`](https://npcap.com/guide/wpcap/pcap_next_ex.html) references.
With no explicit DLL path, the loader tries Npcap's documented
`System32\Npcap` location before the normal `wpcap.dll` search, preferring
Npcap when it coexists with WinPcap.

Transmit bytes are passed unchanged to `pcap_sendpacket`; Npcap documents that
the physical adapter normally appends the Ethernet FCS during injection
([Npcap internals](https://npcap.com/guide/npcap-internals.html)). Receive data
is copied only when `caplen == len`, so a truncated packet is reported without
delivering a prefix. The pcap header does not identify whether a captured
Ethernet frame includes FCS, therefore this provider marks FCS provenance
`UNKNOWN` and never inserts or removes CRC bytes. The existing e1000 CRC stage
requires the actual FCS; runtime integration must stop before that stage unless
FCS provenance is established for the chosen adapter.

The injectable provider API lets host tests cover exact adapter selection,
send/receive bytes, nonblocking no-data, timeouts, bounds, unsupported link
types, missing DLL, and error cleanup without Npcap installed. Run the focused
test with:

```powershell
clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude -Idevices/e1000 `
  tests/test_e1000_host_packet.c devices/e1000/e1000_host_packet.c `
  devices/e1000/e1000_host_link.c -o build/test-e1000-host-packet.exe
./build/test-e1000-host-packet.exe
```

### WHP owner integration and explicit RX stop

The native runtime accepts `--e1000-npcap ADAPTER` for an exact adapter name
reported by `pcap_findalldevs`. It loads the separately installed provider and
opens the adapter before guest execution; missing DLLs, missing adapters, and
open failures stop startup. Adapters flagged by pcap as loopback are rejected.
The flag cannot be combined with the deterministic loopback profile. The host
link owner uses the existing `e1000_bus_transmit` descriptor path as its TX
sink, so descriptor DD/head and TX interrupts still depend on actual provider
send acceptance. No guest link-up state is fabricated.

RX is deliberately not connected to `e1000_bus_receive_packet`. That API
expects a packet already accepted by the MAC and caller-supplied checksum
metadata; it calls `e1000_rx_complete` directly and does not run the address
filter, FCS, receive-size/error, or checksum pipeline. Npcap's pcap header
cannot establish FCS presence, and this implementation does not synthesize FCS
or checksum results. Once the guest has an enabled receive ring, the first
captured frame ends the run with an explicit unsupported MAC-contract message,
before RX DMA, descriptor DD, or RX interrupt publication. Provider errors also
stop without completing a descriptor. This is a safe TX/provider boundary, not
a usable network interface: it establishes no DHCP, IP connectivity, ChromeOS
sign-in, or external connectivity until evidence-backed RX processing exists.

The focused fake-provider test also validates this runtime boundary: no-data
polling continues, accepted TX bytes pass unchanged, send errors propagate,
and an inbound frame with unknown FCS stops before any guest-RX API is exposed.
The development host does not have Npcap installed, so no native adapter or
original-guest network/sign-in integration has been run.
