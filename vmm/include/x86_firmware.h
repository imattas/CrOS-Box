#ifndef CROS_BOX_X86_FIRMWARE_H
#define CROS_BOX_X86_FIRMWARE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum x86_fw_result { X86_FW_OK, X86_FW_UNSUPPORTED, X86_FW_MEMORY, X86_FW_INVALID };
enum { X86_ES, X86_CS, X86_SS, X86_DS, X86_FS, X86_GS };
struct x86_fw_segment { uint32_t base,limit; uint16_t selector; bool db; };
struct x86_fw_cpu {
    uint32_t r[8],ip,flags,cr0,cr3;
    struct x86_fw_segment seg[6];
    uint32_t gdt_base,idt_base;
    uint16_t gdt_limit,idt_limit;
};
struct x86_fw_bus {
    void *context;
    bool (*read)(void *,uint32_t,void *,size_t);
    bool (*out)(void *,uint16_t,unsigned,uint32_t);
};
void x86_fw_reset(struct x86_fw_cpu *,uint32_t cs_base);
/* Partial instruction interpreter. Failure leaves CPU state unchanged.
 * Unsupported modes/instructions stop; no guest exception delivery yet. */
enum x86_fw_result x86_fw_step(struct x86_fw_cpu *,const struct x86_fw_bus *);
#endif
