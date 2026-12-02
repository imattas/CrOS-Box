#ifndef CROS_BOX_AMD_SMBUS_H
#define CROS_BOX_AMD_SMBUS_H
#include <stdbool.h>
#include <stdint.h>
/* Partial initialization interface. No transfer engine or interrupt delivery. */
struct amd_smbus {
    uint8_t host_status,slave_status,asf_status,timing;
    bool touched;
};
void amd_smbus_init(struct amd_smbus *);
bool amd_smbus_read(struct amd_smbus *,bool,unsigned,unsigned,uint32_t *);
bool amd_smbus_write(struct amd_smbus *,bool,unsigned,unsigned,uint32_t);
#endif
