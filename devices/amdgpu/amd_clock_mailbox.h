#ifndef AMD_CLOCK_MAILBOX_H
#define AMD_CLOCK_MAILBOX_H
#include <stdbool.h>
#include <stdint.h>
/* MP1 VBIOS clock mailbox subset: serialized clear/parameter/request sequence.
 * Initial contents are unknown. Only synchronous requests 4 and 5 are modeled.
 * Not a clock generator, SMU firmware implementation or board reset profile. */
struct amd_clock_mailbox {
    uint32_t parameter,response;
    bool parameter_known,response_known,parameter_written;
    void *context;
    /* Apply the display (4) or reference (5) clock change, in MHz. Return the
     * actual applied rate. True means the change is complete and observable
     * by the clock's consumers. False must preserve backend state. Serialized,
     * non-reentrant calls only; no callback means requests are unsupported. */
    bool (*apply)(void *,uint32_t message,uint32_t requested_mhz,uint32_t *actual_mhz);
};
bool amd_clock_mailbox_init(struct amd_clock_mailbox *,void *,
    bool (*)(void *,uint32_t,uint32_t,uint32_t *));
bool amd_clock_mailbox_read(void *,uint32_t byte_address,uint32_t *);
bool amd_clock_mailbox_write(void *,uint32_t byte_address,uint32_t);
#endif
