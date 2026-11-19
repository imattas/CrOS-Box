#include "intel_misc_decode.h"

static bool prefix(uint8_t byte) {
    if(byte>=0x40 && byte<=0x4f)return true; /* REX, in supported long mode. */
    switch(byte) {
    case 0x26:case 0x2e:case 0x36:case 0x3e:case 0x64:case 0x65:
    case 0x66:case 0x67:case 0xf0:case 0xf2:case 0xf3:return true;
    default:return false;
    }
}
enum intel_misc_decode_result intel_misc_decode(const struct intel_misc_fault *fault,
    bool (*fetch)(void *context,uint64_t linear,uint8_t *byte),void *context,
    struct intel_misc_instruction *instruction) {
    if(!fault || !fetch || !instruction)return INTEL_MISC_DECODE_INVALID;
    if(!fault->profile_enabled || fault->vector!=13 || fault->software ||
       fault->cpl!=0 || (uint32_t)fault->rcx!=0x1a0)return INTEL_MISC_DECODE_UNRELATED;
    if(!fault->error_valid)return INTEL_MISC_DECODE_INVALID;
    if(fault->error_code)return INTEL_MISC_DECODE_UNRELATED;
    if(!fault->long_mode)return INTEL_MISC_DECODE_UNSUPPORTED;
    unsigned used=0;uint8_t byte=0;
    do {
        if(used==15 || fault->rip>UINT64_MAX-used)return INTEL_MISC_DECODE_UNSUPPORTED;
        if(!fetch(context,fault->rip+used,&byte))return INTEL_MISC_DECODE_FETCH_FAILED;
        used++;
    } while(prefix(byte));
    if(byte!=0x0f)return INTEL_MISC_DECODE_UNRELATED;
    if(used==15 || fault->rip>UINT64_MAX-used)return INTEL_MISC_DECODE_UNSUPPORTED;
    if(!fetch(context,fault->rip+used,&byte))return INTEL_MISC_DECODE_FETCH_FAILED;
    used++;
    if(byte!=0x32 && byte!=0x30)return INTEL_MISC_DECODE_UNRELATED;
    /* Recognizing a prefix is not implementing its semantics. Do not claim
     * success for it, or turn a supported hardware encoding into guest #GP. */
    if(used!=2 || fault->rip>UINT64_MAX-used)return INTEL_MISC_DECODE_UNSUPPORTED;
    struct intel_misc_instruction decoded={.next_rip=fault->rip+used,.length=(uint8_t)used};
    *instruction=decoded;
    return byte==0x32?INTEL_MISC_DECODE_READ:INTEL_MISC_DECODE_WRITE;
}
