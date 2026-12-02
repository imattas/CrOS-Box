#ifndef CROS_BOX_EC_PD_HASH_H
#define CROS_BOX_EC_PD_HASH_H
#include "ec_host_packet.h"
/* Four host-provided accessory hash records, not EC firmware flash contents. */
struct ec_pd_hash { uint8_t entry[4][27]; unsigned next; };
void ec_pd_hash_init(struct ec_pd_hash *);
bool ec_pd_hash_command(void *,uint16_t,uint8_t,const uint8_t *,size_t,struct ec_packet_reply *);
#endif
