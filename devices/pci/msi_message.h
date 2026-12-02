#ifndef CROS_BOX_MSI_MESSAGE_H
#define CROS_BOX_MSI_MESSAGE_H
#include <stdint.h>
/* Partial xAPIC compatibility-format decoder, not a PCI capability or router.
 * Fixed, physical unicast, edge only; RH/DM and reserved bits must be zero.
 * Level bit is ignored for edge messages. Other forms return UNSUPPORTED,
 * not an architectural fault or successful delivery. No output on failure.
 * Owner must validate destination existence and deliver via its interrupt
 * controller; decoding alone neither acknowledges nor consumes an MSI. */
struct msi_message { uint8_t destination,vector; };
enum msi_message_result { MSI_MESSAGE_OK,MSI_MESSAGE_INVALID,MSI_MESSAGE_UNSUPPORTED };
enum msi_message_result msi_message_decode(uint64_t address,uint32_t data,struct msi_message *);
#endif
