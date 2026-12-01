#ifndef AMD_SDMA_H
#define AMD_SDMA_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum amd_sdma_status { AMD_SDMA_OK, AMD_SDMA_CONFIG, AMD_SDMA_TRUNCATED,
    AMD_SDMA_UNSUPPORTED, AMD_SDMA_RANGE, AMD_SDMA_MEMORY, AMD_SDMA_RESOURCE,
    AMD_SDMA_STOPPED, AMD_SDMA_REGISTER, AMD_SDMA_WAIT, AMD_SDMA_INTERRUPT };
struct amd_sdma_poll {
    bool active;
    uint64_t position,last_tick;
    uint32_t packet[6];
};
struct amd_sdma {
    void *context;
    /* Synchronous GPU address-space operations. Each request stays within a
     * 4 KiB page. Backend must enforce translation, permissions and attributes.
     * Successful writes must be visible before returning. No MMIO side effects
     * or overlapping physical aliases are supported by this executor. */
    bool (*read)(void *,uint64_t,void *,size_t);
    bool (*write)(void *,uint64_t,const void *,size_t);
    bool stopped;
    /* Optional privileged root-stream register backend. Byte addresses; false
     * must preserve register state. Never inherited by an indirect buffer. */
    void *register_context;
    bool (*write_register)(void *,uint32_t,uint32_t);
    bool (*read_register)(void *,uint32_t,uint32_t *);
    /* Optional masked observation for polls. Takes precedence over full reads;
     * false means a requested bit is unknown/unsupported. Preserve output on false. */
    bool (*read_register_masked)(void *,uint32_t,uint32_t mask,uint32_t *);
    uint64_t poll_ticks;
    struct amd_sdma_poll poll;
    /* Optional root-stream TRAP event backend. Must perform real publication
     * and delivery, or reject. Owner supplies proven metadata/controller gates.
     * Never inherited by an IB; no default success or implicit IRQ routing. */
    void *trap_context;
    bool (*trap)(void *,uint32_t);
};
/* COPY_LINEAR, WRITE_LINEAR, PTEPDE_GEN and FENCE with zero option fields; counted NOP;
 * CONST_FILL byte/dword modes without swapping;
 * full-width SRBM_WRITE when explicitly granted a root-stream backend;
 * root-stream unsigned comparison POLL_REGMEM (functions 1-6), infinite retry
 * and explicit timing; unconditional/reserved functions remain unsupported;
 * non-nested INDIRECT with VMID 0 and no context-save address.
 * TRAP only with an explicit event backend; no implicit interrupt controller,
 * microcode or cache model; full scope and pinned
 * source evidence: docs/graphics-discovery.md, SDMA execution section.
 * Execute immutable little-endian packet bytes in order. completed receives
 * bytes of fully executed packets. WAIT is pending, not an error. Errors latch stopped: subsequent calls
 * cannot run later fences. This is a host stop, not a modeled GPU fault/reset.
 * Earlier successful writes, including a partial failing packet, remain visible.
 * Caller must not alias packet/output/state storage with DMA target memory. */
enum amd_sdma_status amd_sdma_execute(struct amd_sdma *,const void *,size_t,size_t *completed);
/* Same operation with the starting logical byte pointer, needed to enforce
 * INDIRECT's end-on-eight-dwords rule. execute() assumes starting pointer zero. */
enum amd_sdma_status amd_sdma_execute_at(struct amd_sdma *,const void *,size_t,
                                       uint64_t position,size_t *completed);
/* Queue IB-enable policy; false rejects INDIRECT before fetching its buffer. */
enum amd_sdma_status amd_sdma_execute_policy(struct amd_sdma *,const void *,size_t,
                                           uint64_t,bool indirect_enabled,size_t *);
/* Advance encoded poll-interval units, monotonically without wrapping. No
 * host-time/clock-frequency mapping is implied. WAIT does not latch stopped;
 * resume at the unconsumed packet and its original logical position. */
bool amd_sdma_advance_poll_ticks(struct amd_sdma *,uint64_t);
#endif
