# Correct firmware CPUID capability reporting

AMD55570-B1 page81 defines Fn80000008 EBX bits0..2 as CLZERO, IRPerfCount,
and FP error-pointer save/restore support. The runner copied the physical
value7 although none of those contracts is implemented. This is a correctness
bug; do not advertise a feature merely to mimic a physical register value.

Move represented CPUID leaves into the firmware platform bus, retain explicit
unknown-leaf rejection and output preservation, clear these unsupported bits,
and make the runner an observer/delegator. Add platform tests including null
output and paused access; require original cold/resume traces to show the new
capability mask. Keep the full physical-target objective: the missing features
must eventually be implemented before restoring their bits. No stock-equivalence
claim, no WHP backend changes. Review and full Windows suite before completion.

Completed correction and platform ownership change. Focused test first failed
on missing platform CPUID callback, then passed with the implementation.
Static review found no actionable issues; full Windows suite passed in
logs/native-suite-firmware-cpuid.log. Original firmware remains at ASF01.
