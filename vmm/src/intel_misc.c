#include "intel_misc.h"

/* Intel 335592-072US, section 2.12 -> table 2-20, 1A0h; table 2-2
 * supplies referenced field meanings. Bit 17 is reserved in table 2-2.
 * This mask identifies fields, not writable bits or a hardware reset value. */
#define FIELD(bit) (UINT64_C(1)<<(bit))
static const uint64_t fields=FIELD(0)|FIELD(7)|FIELD(11)|FIELD(12)|FIELD(16)|
    FIELD(18)|FIELD(22)|FIELD(23)|FIELD(34)|FIELD(38);
static bool valid(const struct intel_misc *state) {
    return state && state->initialized && !(state->preserved_mask&~INTEL_MISC_PRESERVE_BIT3) &&
        !(state->value&~(fields|state->preserved_mask)) &&
        state->basic_max>2 && state->basic_max<=255;
}
enum intel_misc_result intel_misc_init(struct intel_misc *state,uint64_t snapshot,uint32_t basic_max) {
    return intel_misc_init_preserved(state,snapshot,basic_max,0);
}
enum intel_misc_result intel_misc_init_preserved(struct intel_misc *state,uint64_t snapshot,
    uint32_t basic_max,uint64_t preserved_mask) {
    /* See docs/link-cpu-reference.json for the observed bit-3 readback. It is
     * opaque retained data, not a writable thermal-control implementation. */
    if(!state || (preserved_mask&~INTEL_MISC_PRESERVE_BIT3) ||
       (snapshot&~(fields|preserved_mask)) || basic_max<=2 || basic_max>255)return INTEL_MISC_INVALID;
    struct intel_misc next={0};next.value=snapshot;next.preserved_mask=preserved_mask;
    next.basic_max=basic_max;next.initialized=true;
    *state=next;return INTEL_MISC_OK;
}
enum intel_misc_result intel_misc_read(const struct intel_misc *state,uint64_t *value) {
    if(!valid(state) || !value || value==&state->preserved_mask)return INTEL_MISC_INVALID;
    *value=state->value;return INTEL_MISC_OK;
}
enum intel_misc_result intel_misc_write(struct intel_misc *state,uint64_t value) {
    if(!valid(state))return INTEL_MISC_INVALID;
    /* Until the owner implements the other coupled hardware behaviors, it
     * cannot acknowledge their transitions. Do not convert this to guest #GP. */
    if((state->value^value)&~INTEL_MISC_CPUID_LIMIT)return INTEL_MISC_UNSUPPORTED;
    state->value=value;return INTEL_MISC_OK;
}
enum intel_misc_result intel_misc_leaf0(const struct intel_misc *state,uint32_t *eax) {
    if(!valid(state) || !eax || eax==&state->basic_max || *eax!=state->basic_max)return INTEL_MISC_INVALID;
    if(state->value&INTEL_MISC_CPUID_LIMIT)*eax=2;
    return INTEL_MISC_OK;
}
