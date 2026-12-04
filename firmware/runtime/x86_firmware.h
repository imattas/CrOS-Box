#ifndef CROS_BOX_X86_FIRMWARE_H
#define CROS_BOX_X86_FIRMWARE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum x86_fw_result { X86_FW_OK, X86_FW_UNSUPPORTED, X86_FW_MEMORY, X86_FW_INVALID };
enum { X86_ES, X86_CS, X86_SS, X86_DS, X86_FS, X86_GS };
struct x86_fw_segment { uint32_t base,limit; uint16_t selector; bool db; };
struct x86_fw_cpu {
    uint32_t r[8],ip,flags,cr0,cr3,cr4;
    uint32_t xmm[8][4]; /* Legacy 128-bit SSE state, independent of x87/MMX. */
    struct x86_fw_segment seg[6];
    uint32_t gdt_base,idt_base;
    uint16_t gdt_limit,idt_limit;
    struct { uint64_t significand; uint16_t sign_exponent; } fp[8];
    uint16_t fp_control,fp_status,fp_tag;
};
struct x86_fw_bus {
    void *context;
    bool (*read)(void *,uint32_t,void *,size_t);
    bool (*out)(void *,uint16_t,unsigned,uint32_t);
    bool (*tsc)(void *,uint64_t *);
    /* A rejected write must have no side effects. */
    bool (*write)(void *,uint32_t,const void *,size_t);
    /* Results in EAX, EBX, ECX, EDX order. False stops an unmodeled leaf. */
    bool (*cpuid)(void *,uint32_t,uint32_t,uint32_t[4]);
    bool (*rdmsr)(void *,uint32_t,uint64_t *);
    /* Rejected writes must leave backend state unchanged. */
    bool (*wrmsr)(void *,uint32_t,uint64_t);
    /* WBINVD(true) or INVD(false); false must leave backend state unchanged. */
    bool (*cache)(void *,bool);
    /* Complete prior loads before subsequent execution; no cache flush.
     * False must leave backend state unchanged. */
    bool (*load_fence)(void *);
    /* Complete prior stores before subsequent stores; not a cache flush.
     * False must leave backend state unchanged. */
    bool (*store_fence)(void *);
    /* Complete prior loads/stores to modeled global visibility before later
     * memory accesses. Not a cache flush or instruction-stream serializer.
     * False must leave backend state unchanged. */
    bool (*memory_fence)(void *);
    /* Input value is committed only when the backend accepts the access. */
    bool (*in)(void *,uint16_t,unsigned,uint32_t *);
};
void x86_fw_reset(struct x86_fw_cpu *,uint32_t cs_base);
/* Partial instruction interpreter. Failure leaves CPU state unchanged.
 * Unsupported modes/instructions stop; no guest exception delivery yet. */
enum x86_fw_result x86_fw_step(struct x86_fw_cpu *,const struct x86_fw_bus *);
#endif
