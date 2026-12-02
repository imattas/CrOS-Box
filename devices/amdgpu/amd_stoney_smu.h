#ifndef CROS_BOX_AMD_STONEY_SMU_H
#define CROS_BOX_AMD_STONEY_SMU_H

#include <stdbool.h>
#include <stdint.h>

#define AMD_STONEY_SMC_IND_INDEX  (0x80U * 4U)
#define AMD_STONEY_SMC_IND_DATA   (0x81U * 4U)
#define AMD_STONEY_SMC_IND_ACCESS (0x90U * 4U)
#define AMD_STONEY_SMC_MESSAGE    (0x94U * 4U)
#define AMD_STONEY_SMC_RESPONSE   (0x95U * 4U)
#define AMD_STONEY_SMC_MSG_ARG0   (0xa4U * 4U)

typedef bool (*amd_stoney_smu_notify)(void *, uint32_t message,
                                      uint32_t argument, uint32_t *response);
typedef bool (*amd_stoney_smu_index_read)(void *, uint32_t index,
                                          uint32_t *value);
typedef bool (*amd_stoney_smu_index_write)(void *, uint32_t index,
                                           uint32_t value);

struct amd_stoney_smu {
    uint32_t index, access, message, response, argument;
    bool response_known;
    void *context;
    amd_stoney_smu_notify notify;
    void *index_context;
    amd_stoney_smu_index_read index_read;
    amd_stoney_smu_index_write index_write;
};

bool amd_stoney_smu_init(struct amd_stoney_smu *, void *, amd_stoney_smu_notify);
bool amd_stoney_smu_set_index_backend(struct amd_stoney_smu *, void *,
                                      amd_stoney_smu_index_read,
                                      amd_stoney_smu_index_write);
bool amd_stoney_smu_read(const struct amd_stoney_smu *, uint32_t, unsigned, uint32_t *);
bool amd_stoney_smu_write(struct amd_stoney_smu *, uint32_t, unsigned, uint32_t);

#endif
