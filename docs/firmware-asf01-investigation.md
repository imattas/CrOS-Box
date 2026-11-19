# Gumboz ASF01 investigation

Board-identity qualification (2026-11-18): Chromium's device reference identifies
Gumboz as **Pollock**, not specifically Picasso B1. See the
[published hardware reference](gumboz-hardware-profile.json). References below to
Picasso source describe the shared coreboot implementation, not a verified exact
silicon match. AMD55570-B1 remains comparative evidence; it is not established as
the target's exact register manual. Resolving ASF01 still requires the relevant
Gumboz/Pollock contract. The original unsupported access remains unchanged.

The unmodified bootblock is stopped on an unresolved device contract, not an
unsupported CPU instruction. No ASF01 success response or guest patch was added.

## Reproduced instruction

At firmware commit eff3b01, cold execution completes 1326 steps and test S3
execution completes 1832. IP020351E9 contains C6 40 01 1F: a byte write of 1F
through EAX+1. EAX=FED80900, so the target is FED80901. The original bootblock
SHA-256 is 39ec8f63fb484c7fa8e14269670ec9d81a187cd68d01bbe869e58289235d6369.
`python vmm/tests/test_firmware_cpu.py` freshly passed all 3 tests during this
investigation; neither firmware path advanced beyond that access.

## Source ancestry

The pinned e6103af7ae [initializer](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/soc/amd/common/block/smbus/smbus_early_fch.c)
writes SMBSLV_STAT_CLEAR to ASF+SMBSLVSTAT. The matching header defines those
as 1F and 01. The source calls this status clearing, but does not define ASF01's
readback or per-bit behavior independently of the SMBus slave register.

[Coreboot 43a5f88b](https://github.com/coreboot/coreboot/commit/43a5f88bb428080ab6e361ef6bc5e92169ee8452)
moved identical initializers from Picasso and Stoney Ridge to the shared file.
[Coreboot 240f99c1](https://github.com/coreboot/coreboot/commit/240f99c1c3ecbf1af7ebb2c81545ca46317ba419)
subsequently separated PM00 decode setup without changing those status writes.
[Picasso's initial source](https://github.com/coreboot/coreboot/commit/5c354b9979c7e7ad9af668bad0e1b6a5c3003d26)
was copied from Stoney Ridge. This establishes inherited firmware intent; it
is not a measurement proving that ASF01 equals SMBus01 on Picasso.

## Better-matched public reference acquired

Downloaded [AMD55570-B1 public package](https://www.amd.com/content/dam/amd/en/documents/processor-tech-docs/programmer-references/55570-B1-PUB.zip).
It contains the 592-page Family 17h Model 18h B1 PPR, revision 3.16, dated 2021-04-14.
This is closer to the Picasso CPU family/model than AMD55072; it is not proof
of every Gumboz variant's silicon revision or firmware-entry reset state.

Package SHA-256:
`da9dedf7758052936d4a5bc68e78ed002ff5984d1cbcadc49694f195a703c481`

PDF 55570-B1-3.16_PUB_NRV.pdf SHA-256:
`97728802129e39b26940bdbc7cbabb72ad42a1141875d0e17c899790992f2d0d`

The public contents include FCH SPI register descriptions but omit the ASF
register block. Searches for ASFx01, FCH::ASF, FCH::SMBUS and SMBusSlaveStatus
found no definitions in the extracted text. Section 1.4.4.9 distinguishes
reserved fields from read-only fields whose writes are ignored; it therefore
does not justify inventing an ignored-write contract for an undocumented address.

AMD55072 likewise lists ASF00 then ASF02; its SMBus01 definition cannot simply
be transplanted into ASF01. These are absences of public evidence, not proof
that a physical register is absent.

## Implementation boundary and next evidence

Keep ASF01 unsupported until a Picasso register definition, specific vendor
initialization implementation with semantics, or a trustworthy hardware trace
establishes the contract. A reset-state read alone would not prove W1C behavior;
nonzero event-state observations and before/after writes would be needed for that.
Do not redirect the write to ASF0A/0D, alter the original instruction, or reuse
SMBus01 state to make the initializer return.

The newly acquired PPR can independently ground subsequent CPU/FCH work.
Its SPI status definition on page 453 includes FIFO pointers and a completed-byte
count beyond the existing busy-only behavior. Those need a separate semantics
review before implementation; the SPI model is not newly certified by acquiring
the document. Original bootblock completion remains unproven.


## Additional vendor-source check and blocked milestone

The follow-up checked AMD's public [openSIL Phoenix tree](https://github.com/openSIL/openSIL/tree/32e07e5e478c0cb48c32edd5b090bfc447651a79)
at 32e07e5e478c0cb48c32edd5b090bfc447651a79, specifically FchReg.h,
FchPMRegs.h, FchHwAcpiReg.h and FchSMBUSPCIRegs.h under xUSL/FCH/Common.
It also checked [edk2-platforms FchRegistersCommon.h](https://github.com/tianocore/edk2-platforms/blob/4db2845d14425599238be86b8a73d288f7c0b4a6/Platform/AMD/AgesaModulePkg/Include/FchRegistersCommon.h).
These checked files did not supply an ASF01 contract. Phoenix is a different
platform, so even a matching definition would need Picasso-specific validation.
This is a bounded source-search result, not a claim that no documentation exists.

At c123bbc, a fresh run of all three test_firmware_cpu.py tests passed and again
recorded FED80901 byte-write rejection at IP020351E9: 1326 cold steps and 1832
host-triggered S3 steps. The regression passing means the known stop is
reproduced; it does not mean firmware boot succeeds.

The authentic firmware-boot milestone is blocked on external evidence for this
access. The same condition has persisted through multiple consecutive goal
turns despite source-history research, stage inventory and a CPUID correctness
fix. Further ancillary changes do not resolve that milestone. Required evidence
is a trustworthy Picasso/Gumboz register definition or a hardware investigation
that establishes how the original write is handled. No guessed-success path is
authorized. The full CrOS-Box objective remains incomplete, including original
firmware handoff, integrated verification and graphical operation.


## Resumed investigation using published evidence only

The user requested resuming with already-published evidence. A physical board
capture is not a prerequisite for this research; it remains only one possible
source of evidence, not a required user action.

A newly checked primary source is AMD's Linux ASF platform driver, pinned at
[4dd10fbbeb9c33709edc89916e19c03c780a0751](https://github.com/torvalds/linux/blob/4dd10fbbeb9c33709edc89916e19c03c780a0751/drivers/i2c/busses/i2c-amd-asf-plat.c).
The file attributes authorship and copyright to AMD. It assigns ASFSTA to
base+0A and ASFSLVSTA to base+0D. It does not define or access ASF01 as a
slave-status register. This corroborates the separation from SMBus01 but does
not prove that the newer driver's platform is register-identical to Gumboz.
It therefore cannot justify redirecting the original write or borrowing the
SMBus01 W1C/SlaveInit implementation.

Saved driver SHA-256:
`b0bf5a0dcfcf31c1b9c3ba2f86bf29f9fb3e1650c7cd0160e6597755f27650ee`

Another potential explanation was checked against AMD55570-B1 section 2.1.6.3.
That section specifies dropped writes for unimplemented processor configuration
registers. Its scope is PCI configuration space, not the ASF ACPI-MMIO bank.
Applying it to FED80901 would be an unsupported extrapolation. The separate
SB-TSI rule for unimplemented temperature-interface registers is also unrelated.

Decision: preserve explicit ASF01 rejection. These published sources narrow the
candidate semantics, but none yet defines the original write's observable
hardware effect. No device or guest execution behavior changed in this audit.


### Auxiliary-controller mode hypothesis

The next published-source check examined whether using ASF as a generic SMBus1
master switches offset 01 to the SMBus slave-status layout. AMD's
[SP5100 programming requirements 44414](https://www.amd.com/content/dam/amd/en/documents/archived-tech-docs/programmer-references/44414.pdf),
section 2.27, describe generic SMBus1-master use through ASF registers. The
[companion register guide 44413](https://www.amd.com/content/dam/amd/en/documents/archived-tech-docs/programmer-references/44413.pdf),
section 2.3.5, still enumerates HostStatus 00 then HostControl 02, with separate
ASF slave controls. This older device is not a substitute for Picasso evidence;
it does not establish a mode-dependent SMBus01 alias.

Remaining openSIL branches were checked at pinned snapshots:
- genoa_poc 9648171d730771cc3574d7d4d13581d22d163319: no ASF/SMBus-named
  paths in its returned recursive source tree.
- [turin_poc 9de7d456](https://github.com/openSIL/openSIL/blob/9de7d45669af452c8563acb82ced47ba15a7f61a/xUSL/FCH/Common/Include/FchASFRegs.h):
  FchASFRegs.h contains only a definition with value 15h and no ASF01 semantics.

These bounded checks neither prove a register absent nor establish ignored-write
behavior. The mode-remapping hypothesis has no support in the checked published
sources. Device behavior is unchanged. Do not repeat these same searches as if
they were new evidence; further progress requires a different substantive source.

### Family 17h Model 20h A1 public PPR

AMD's [55772-A1 revision 3.08](https://docs.amd.com/v/u/en-US/55772-A1-PUB_3.08)
provides another primary source. Table 78 on page 491 assigns ACPI-MMIO offsets
`0900h–09FFh` to ASF and `0A00h–0AFFh` to SMBus. This supports keeping the two
banks distinct. It does not define the behavior of the ASF byte at offset 01.
No ignored-write or SMBus slave-status alias is inferred. The firmware blocker
and all three regressions remain unchanged.

The PDF and archive hashes are recorded in
[gumboz-hardware-profile.json](gumboz-hardware-profile.json). This is a family
reference, not proof that every register detail matches the selected SKU.
