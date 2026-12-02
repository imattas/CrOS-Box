#include "amd_smbus.h"
#include <string.h>
void amd_smbus_init(struct amd_smbus *d) {
    memset(d,0,sizeof *d);d->timing=0xb0; /* Explicit idle diagnostic entry. */
}
bool amd_smbus_read(struct amd_smbus *d,bool asf,unsigned offset,unsigned width,uint32_t *value) {
    if(width!=1 || !value)return false;
    if(offset==0){*value=asf?(d->asf_status&0x9f):(d->host_status&0x1f);return true;}
    if(!asf && offset==1){*value=d->slave_status&0x3d;return true;}
    if(!asf && offset==0xe){*value=d->timing;return true;}
    return false;
}
bool amd_smbus_write(struct amd_smbus *d,bool asf,unsigned offset,unsigned width,uint32_t value) {
    if(width!=1 || value>255)return false;
    if(offset==0) {
        if(asf)d->asf_status&=(uint8_t)~(value&0x9e);
        else d->host_status&=(uint8_t)~(value&0x1e);
    } else if(!asf && offset==1) {
        d->slave_status&=(uint8_t)~(value&0x1c);
        /* SlaveInit is a command, not a stored status bit. Only idle receive
         * state is represented; initialization releases its busy state. */
        if(value&2)d->slave_status&=(uint8_t)~1u;
    } else if(!asf && offset==0xe && value) {
        d->timing=(uint8_t)value; /* 66MHz/(4*timing); zero is unsupported. */
    } else return false;
    d->touched=true;return true;
}
