#ifndef CROS_BOX_INTEL_MISC_DECODE_H
#define CROS_BOX_INTEL_MISC_DECODE_H
#include <stdbool.h>
#include <stdint.h>

struct intel_misc_fault {
    bool profile_enabled,long_mode,error_valid,software;
    uint8_t vector,cpl;
    uint32_t error_code;
    uint64_t rip,rcx;
};
struct intel_misc_instruction { uint64_t next_rip; uint8_t length; };
enum intel_misc_decode_result {
    INTEL_MISC_DECODE_UNRELATED, INTEL_MISC_DECODE_READ, INTEL_MISC_DECODE_WRITE,
    INTEL_MISC_DECODE_UNSUPPORTED, INTEL_MISC_DECODE_FETCH_FAILED, INTEL_MISC_DECODE_INVALID
};
/* Fetch callback must validate instruction-execute access to a linear address.
 * Supported mode is 64-bit long mode (linear RIP, CS.base ignored). Callback,
 * context and output must not alias fault state. Caller keeps VP/code stable.
 * Only unprefixed 0F32/0F30 are emulated; prefixed candidates stop explicitly.
 * UNRELATED means preserve the original fault. Every other non-read/write
 * result means stop; it must not be turned into guest instruction success.
 * No guest/MSR mutation; output changes only for READ or WRITE. */
enum intel_misc_decode_result intel_misc_decode(const struct intel_misc_fault *fault,
    bool (*fetch)(void *context,uint64_t linear,uint8_t *byte),void *context,
    struct intel_misc_instruction *instruction);
#endif
