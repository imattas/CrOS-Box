#include "amd_stoney_sdma.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct fixture { unsigned traps; };
static bool mem_read(void *ctx, uint64_t a, void *out, size_t n)
{ (void)ctx; (void)a; memset(out, 0, n); return true; }
static bool mem_write(void *ctx, uint64_t a, const void *in, size_t n)
{ (void)ctx; (void)a; (void)in; (void)n; return true; }
static bool trap(void *ctx, uint32_t value)
{ struct fixture *f = ctx; f->traps++; return value == 0x42; }

int main(void)
{
    struct fixture f = {0};
    struct amd_sdma base = {.context=&f, .read=mem_read, .write=mem_write,
                            .trap_context=&f, .trap=trap};
    struct amd_stoney_sdma s;
    uint32_t control;
    size_t done = 0;
    uint32_t packet[2] = {6, 0x42};
    assert(amd_stoney_sdma_init(&s, &base));
    assert(amd_stoney_sdma_control_read(&s, &control) && control == 0);
    assert(!amd_stoney_sdma_control_write(&s, 4));
    assert(amd_stoney_sdma_execute(&s, packet, sizeof packet, &done) == AMD_SDMA_UNSUPPORTED);
    assert(f.traps == 0 && done == 0);
    assert(amd_stoney_sdma_control_write(&s, 3));
    assert(amd_stoney_sdma_execute(&s, packet, sizeof packet, &done) == AMD_SDMA_OK);
    assert(f.traps == 1 && done == sizeof packet);
    assert(amd_stoney_sdma_control_write(&s, 2));
    done = 0;
    assert(amd_stoney_sdma_execute(&s, packet, sizeof packet, &done) == AMD_SDMA_UNSUPPORTED);
    assert(f.traps == 1 && done == 0);
    puts("Stoney SDMA-v3 TRAP_ENABLE gate and explicit packet semantics passed");
    return 0;
}
