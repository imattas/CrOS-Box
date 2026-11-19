#ifndef CROS_BOX_WHP_FETCH_H
#define CROS_BOX_WHP_FETCH_H
#include <windows.h>
#include <winhvplatform.h>
#include <stddef.h>
#include <stdint.h>

enum whp_fetch_result {
    WHP_FETCH_OK, WHP_FETCH_INVALID, WHP_FETCH_API_ERROR,
    WHP_FETCH_TRANSLATION_FAILED, WHP_FETCH_OUTSIDE_RAM
};
/* Fetch 1..15 instruction bytes from a guest LINEAR address while its VP and
 * memory-map owners are stopped. Each byte is execute-validated by WHP. RAM
 * represents the owner's GPA-zero contiguous backing; never supply MMIO or
 * memory belonging to another mapping. Output must not overlap that backing.
 * Failure preserves output; no VP register writes or guest memory writes.
 * Caller owns CS:RIP calculation, opcode decoding and exception disposition. */
enum whp_fetch_result whp_fetch_instruction(WHV_PARTITION_HANDLE partition,UINT32 vp,
    uint64_t linear,const uint8_t *ram,size_t ram_size,uint8_t *out,size_t count);
#endif
