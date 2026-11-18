# Original firmware carry arithmetic

Execute inline. Preserve original firmware bytes and the separate Windows WHP path.

The current bootblock reaches ADC EDI, EDX at 0x0203441d after LFENCE/RDTSC.
Implement ADC/SBB carry/borrow semantics in the shared ALU for byte, word and
dword register, immediate and supported 32-bit memory operands. Verify all six
arithmetic flags against native x86, preserving other flags and upper register
bits. Keep unsupported addressing and fault-delivery limits explicit.

- [x] Add native-oracle tests, including carry/overflow edges and memory rejection.
- [x] Implement arithmetic and decoding, run tests and original cold/resume traces.
- [x] Investigate the next stop using original code and document evidence.
- [x] Run full Windows regressions, review, commit and refresh reproducibility.

Execution also exposed reverse SUB byte/word/dword forms and OUT via DX. Added
1,176 native-oracle SUB cases plus all OUT immediate/DX widths with backend
rejection tests. Cold/resume traces now reach port CD6, index EC, at 0x02034251
(837/1343 steps). The pinned source identifies LPC-controller enabling followed
by PCI decode resets and SPI base configuration; no PMIO register success is
invented. Independent static review found no actionable defects.

Full Windows suite passed: `logs/native-suite-firmware-carry.log`. Original input hashes remain checked by both firmware integration tests.
