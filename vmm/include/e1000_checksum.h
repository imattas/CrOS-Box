#ifndef CROS_E1000_CHECKSUM_H
#define CROS_E1000_CHECKSUM_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* Packet checksum only: bytes after configured stripping, including FCS iff
 * retained by the owner. PCSS is the decoded 8-bit offset in that byte stream.
 * Does not clear any packet field or validate IP/TCP/UDP/CRC. Caller supplies
 * a valid buffer; output must be disjoint. Invalid inputs leave output intact.
 * PCSS at/beyond packet end is explicitly unsupported (no guessed result). */
bool e1000_packet_checksum(const uint8_t *,size_t,unsigned pcss,uint16_t *);
#endif
