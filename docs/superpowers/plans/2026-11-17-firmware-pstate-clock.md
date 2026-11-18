# Firmware P-state timing implementation plan

> Execute inline with test-driven-development; review before committing.

**Goal:** Let original firmware calculate a correct frequency for the virtual TSC and continue boot initialization.

**Architecture:** An immutable diagnostic timing profile exposes the current-limit MSR and enabled P0 definition. FID=40, DID=8 produces 1 GHz, matching the existing runner. The runner derives its counter conversion and advertised TSC rate from that same profile. This is not a measured physical Gumboz CPU, voltage/current model, or dynamic P-state implementation; other state/control registers and writes remain unsupported.

**Sources:** AMD OSRR 56255 rev3.03 pp129–131; pinned coreboot e6103af7ae `cpu/tsc/tsc_freq.c`. Native C17, Windows QPC, Python integration tests.

- [x] Add failing tests for register selection, P0 enable/valid fields, firmware frequency formula, precise clock scaling, invalid counters, and unsupported register preservation.
- [x] Implement independent `amd_pstate` timing profile; connect platform reads and runner TSC conversion. Writes must still reject and paused CPU reads remain blocked.
- [x] The original execution exposed immediate IMUL at 0x020344ab, then CDQ/IDIV. Add IMUL 69/6b, DIV/IDIV F6/F7 /6,/7 and CWD/CDQ with native x86 result/defined-flag comparisons, width/memory coverage, and failure atomicity so the original timing calculation can execute.
- [x] Execute original cold/resume firmware and pin the next observed stop; document timing-profile limits.
- [x] Run full native Windows suite, review, record evidence, and commit.
