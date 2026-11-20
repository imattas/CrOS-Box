#ifndef AMD_IH_CONTROLLER_H
#define AMD_IH_CONTROLLER_H
#include "amd_ih_transport.h"
/* Restricted serialized MSI controller: exactly one published event until a
 * full consumer acknowledgement. Not full IH MMIO or physical reset emulation.
 * All calls/callbacks are serialized and non-reentrant. Never mutate transport
 * state directly. Source metadata and actual PCI MSI delivery remain external. */
struct amd_ih_controller {
    struct amd_ih_transport transport;
    bool initialized,source_enabled,ring_enabled,interrupt_enabled,rearm;
    bool pending,armed;
};
enum amd_ih_control_result { AMD_IH_CONTROL_OK,AMD_IH_CONTROL_INVALID,
    AMD_IH_CONTROL_MASKED_UNSUPPORTED,AMD_IH_CONTROL_PENDING_UNSUPPORTED,
    AMD_IH_CONTROL_REARM_UNSUPPORTED,AMD_IH_CONTROL_IO_FAILED };
/* Bind an explicit empty transport configuration; initial controls are disabled
 * diagnostic state, not claimed silicon defaults. Failure preserves output. */
bool amd_ih_controller_init(struct amd_ih_controller *,const struct amd_ih_transport *);
/* Decoded TRAP_ENABLE, RB_ENABLE, ENABLE_INTR and RPTR_REARM fields. Not a
 * whole-register write: caller must reject unimplemented fields separately.
 * Reconfiguration with unread work rejects instead of dropping pending state. */
enum amd_ih_control_result amd_ih_controller_configure(struct amd_ih_controller *,
    bool source,bool ring,bool interrupt,bool rearm);
enum amd_ih_control_result amd_ih_controller_event(struct amd_ih_controller *,const uint8_t[32]);
/* Only full consumption of the one outstanding vector is supported. This is
 * the RPTR-rearm cycle, NOT local APIC EOI or a claim that GPU work completed. */
enum amd_ih_control_result amd_ih_controller_ack(struct amd_ih_controller *,uint32_t);
#endif
