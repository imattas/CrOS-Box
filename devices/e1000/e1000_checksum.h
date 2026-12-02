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
struct e1000_checksum_flags {uint8_t status,errors;};
/* Decoded IPv4 datagram, with RXCSUM.IPOFL enabled. transport is TUOFL.
 * Returns only IPCS/TCPCS and IPE/TCPE, not DD/EOP/VP/PIF or packet checksum.
 * Owner has already established MAC/framing acceptance; IP total length bounds
 * the datagram (trailing Ethernet padding is ignored). No packet mutation.
 * Unsupported/malformed input leaves output unchanged. Explicit stops include
 * tunnels, source routing for transport checks, UDP checksum zero/length
 * mismatch, and transport checks with a corrupt IPv4 header. No inference
 * about physical disposition/status for those cases. No IPv6/offload-disabled
 * status model here. Output must be disjoint from input. */
bool e1000_ipv4_checksums(const uint8_t *,size_t,bool transport,struct e1000_checksum_flags *);
/* IPV6OFL and TUOFL enabled. Direct TCP/UDP and <=64 aggregate extension
 * bytes: Hop-by-Hop/Destination padding. Routing headers, other options,
 * fragments, tunnels, jumbo payloads and omitted
 * UDP checksum explicitly stop. No claim of physical failure disposition. */
bool e1000_ipv6_checksums(const uint8_t *,size_t,struct e1000_checksum_flags *);
struct e1000_checksum_control {
    uint16_t vlan_ethertype;
    bool ipv4,ipv6,transport;
};
/* IP checksum dispatch only, after address acceptance. Handles Ethernet II,
 * one outer VET tag, and standard AA-AA-03/000000 SNAP. Caller supplies bytes
 * before or after tag stripping consistently; framing lengths bound reads.
 * Does not classify non-IP frames or provide whole-packet acceptance. */
bool e1000_frame_checksums(const uint8_t *,size_t,const struct e1000_checksum_control *,
                            struct e1000_checksum_flags *);
#endif
