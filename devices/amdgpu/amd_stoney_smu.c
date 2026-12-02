#include "amd_stoney_smu.h"
#include <string.h>

bool amd_stoney_smu_init(struct amd_stoney_smu *s, void *context,
                         amd_stoney_smu_notify notify)
{
    if (!s) return false;
    memset(s, 0, sizeof *s);
    s->context=context; s->notify=notify;
    return true;
}

bool amd_stoney_smu_set_index_backend(struct amd_stoney_smu *s, void *context,
                                      amd_stoney_smu_index_read read,
                                      amd_stoney_smu_index_write write)
{
    if (!s || (!!read != !!write)) return false;
    s->index_context = context;
    s->index_read = read;
    s->index_write = write;
    return true;
}

bool amd_stoney_smu_read(const struct amd_stoney_smu *s, uint32_t offset,
                         unsigned size, uint32_t *value)
{
    if (!s || !value || size!=4) return false;
    switch (offset) {
    case AMD_STONEY_SMC_IND_INDEX: *value=s->index; return true;
    case AMD_STONEY_SMC_IND_ACCESS: *value=s->access; return true;
    case AMD_STONEY_SMC_MESSAGE: *value=s->message; return true;
    case AMD_STONEY_SMC_MSG_ARG0: *value=s->argument; return true;
    case AMD_STONEY_SMC_RESPONSE:
        if (!s->response_known) return false;
        *value=s->response; return true;
    case AMD_STONEY_SMC_IND_DATA:
        if (!s->index_read) return false;
        return s->index_read(s->index_context, s->index, value);
    default: return false;
    }
}

bool amd_stoney_smu_write(struct amd_stoney_smu *s, uint32_t offset,
                          unsigned size, uint32_t value)
{
    uint32_t response;
    if (!s || size!=4) return false;
    switch (offset) {
    case AMD_STONEY_SMC_IND_INDEX:
        s->index=value; return true;
    case AMD_STONEY_SMC_IND_ACCESS:
        s->access=value & 0xffU; return true;
    case AMD_STONEY_SMC_MSG_ARG0:
        s->argument=value; return true;
    case AMD_STONEY_SMC_MESSAGE:
        if (value & ~0xffffU || !s->notify) return false;
        response=0;
        if (!s->notify(s->context,value,s->argument,&response)) return false;
        s->message=value; s->response=response; s->response_known=true;
        return true;
    case AMD_STONEY_SMC_RESPONSE:
    case AMD_STONEY_SMC_IND_DATA:
        if (!s->index_write) return false;
        return s->index_write(s->index_context, s->index, value);
    default: return false;
    }
}
