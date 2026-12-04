# Firmware interpreter

Current implementation: `src/x86_firmware.c`, `src/firmware*.c`, and
the native firmware tools. Unsupported accesses stop explicitly.

The interpreter supports the no-wait x87 `FNINIT` encoding (`DB E3`) for the
state it currently tracks: it restores the default control word (`037Fh`),
clears the status word, and marks all x87 registers empty in the tag word
(`FFFFh`). The model does not track the x87 instruction/data pointers, and the
register payload is left unchanged. With `CR0.EM` or `CR0.TS` set, execution
stops without changing CPU state because `#NM` delivery is not implemented.
Other `DB` encodings remain unsupported. This follows the Intel SDM Volume 2
`FNINIT` entry and is a firmware-interpreter capability, not proof of full x87
emulation or a board-specific CPU profile.

Reference: [Intel 64 and IA-32 Architectures Software Developer's Manual,
Volume 2](https://cdrdv2-public.intel.com/671110/325383-sdm-vol-2abcd.pdf),
`FNINIT` instruction entry.
