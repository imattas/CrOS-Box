#include "ec_read_commands.h"
#include <string.h>
static uint32_t read32(const uint8_t *p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static void write32(uint8_t *p, uint32_t value) {
    for (unsigned i = 0; i < 4; i++) p[i] = (uint8_t)(value >> (8 * i));
}
bool ec_read_commands(void *context, uint16_t command, uint8_t version,
                      const uint8_t *params, size_t size, struct ec_packet_reply *reply) {
    const struct ec_read_backend *backend = context;
    if (!backend || !backend->read || !reply || (!params && size) || size > EC_PACKET_DATA_MAX)
        return false;
    if (command != 1 && command != 8 && command != 11 && command != 13 && command != 16 && command != 17 && command != 0x15 && command != 0x102 && command != 0x105 && command != 0x117 && command != 0x134 && command != 0xa9 && command != 0x121 && command != 0x400b)
        return false;
    struct ec_packet_reply next = {0};
    if(command==16){next=*reply;next.result=0;next.size=0;}
    if(command==0x117) {
        /* The pinned handler validates the request, then policy may decline
         * mode entry while the host command still returns success. No VDM,
         * HPD, or display state is fabricated here. */
        if(version||size<8)return false;
        uint32_t mode=read32(params);uint16_t svid=(uint16_t)(params[4]|((uint16_t)params[5]<<8));
        uint8_t opos=params[6],port=params[7];
        if(port>=2||!svid||!opos||(mode!=0&&mode!=1))next.result=3;
        else if(mode==1){next.result=0;next.size=0;}
        else next.result=2;
    } else if(command==0x15) {
        if(!backend->protect||version>1||size<8)return false;
        uint32_t mask=read32(params),requested=read32(params+4),flags,valid,writable;
        if(!ec_flash_protect_command(backend->protect,mask,requested,&flags,&valid,&writable))return false;
        write32(next.data,flags);write32(next.data+4,valid);write32(next.data+8,writable);next.size=12;
    } else if (command == 0x400b || command == 0x105 || command == 0x134 || command == 0xa9 || command == 0x121) {
        /* Both pinned original RO/RW dispatch tables lack this command;
         * original machine-code lookup returns EC_RES_INVALID_COMMAND. */
        next.result = 1;
    } else if (version > (command == 16 ? 2 : command == 8 ? 1 : 0)) {
        next.result = 6; /* EC_RES_INVALID_VERSION: reject before entering the handler. */
    } else if (command == 8) {
        if (size < (version ? 2u : 1u)) return false;
        uint16_t target = params[0] | (version ? (uint16_t)params[1] << 8 : 0);
        /* Deliberately bounded discovery subset, common to original RO and RW.
         * Other queries remain unsupported, NOT blanket invalid-command replies. */
        switch (target) {
        case 16: write32(next.data, 7); next.size = 4; break;
        case 1: case 11: case 13: case 17: case 0x67: case 0x102: write32(next.data, 1); next.size = 4; break;
        case 8: case 0x98: write32(next.data, 3); next.size = 4; break;
        case 0xa9: next.result = 3; break; /* Original lookup: INVALID_PARAM. */
        default: return false;
        }
    } else if (command == 16) {
        /* Pinned Eve single-bank geometry, not successful erase/program support.
         * Original LPC response_max is 248: (248 - 8) falls below the 256-byte
         * ideal page size, so the minimum-write-aligned fallback is 240 bytes. */
        if(version==2&&size<2)return false;
        write32(next.data,EVE_EC_FLASH_SIZE);
        if(version<2){
            write32(next.data+4,1);write32(next.data+8,4096);write32(next.data+12,4096);
            write32(next.data+20,0); /* Original v0 writes flags beyond its declared reply too. */
            if(version)write32(next.data+16,EC_PACKET_DATA_MAX-8);
            next.size=version?24:16;
        }else{
            bool describe=params[0]||params[1];
            write32(next.data+4,0);write32(next.data+8,EC_PACKET_DATA_MAX-8);
            next.data[12]=1;next.data[13]=0;next.data[14]=(uint8_t)describe;next.data[15]=0;
            if(describe){
                const uint8_t bank[]={128,0,12,0,12,12,0,0};
                memcpy(next.data+16,bank,sizeof bank);
            }
            next.size=describe?24:16;
        }
    } else if (command == 1) {
        if (size < 4) return false; /* Original handler assumes a full parameter block. */
        write32(next.data, read32(params) + UINT32_C(0x01020304));
        next.size = 4;
    } else if (command == 0x102) {
        /* Original Eve RO/RW hc_pd_ports: configured port count only, not
         * connection, power negotiation, charger or battery state. */
        next.data[0] = 2;
        next.size = 1;
    } else if (command == 13) {
        /* Identical original RO/RW feature metadata. Native caller binds the
         * EC image before exposing this profile. Unimplemented feature commands
         * still stop explicitly; this is not proof that all features work. */
        write32(next.data, UINT32_C(0x8347feea));
        next.size = 8;
    } else if (command == 11) {
        write32(next.data, 1u << 3);
        next.data[5] = 1; /* 256-byte request packet, little endian. */
        next.data[7] = 1; /* 256-byte response packet. Flags remain zero. */
        next.size = 12;
    } else {
        if (size < 8) return false;
        uint32_t offset = read32(params), length = read32(params + 4);
        if (length > EC_PACKET_DATA_MAX) {
            next.result = 11; /* EC_RES_OVERFLOW, checked before backing range. */
        } else if (offset > EVE_EC_FLASH_SIZE || length > EVE_EC_FLASH_SIZE - offset ||
                   !backend->read(backend->context, offset, next.data, length)) {
            next.result = 2; /* EC_RES_ERROR from a failed flash read. */
        } else {
            next.size = length;
        }
    }
    *reply = next;
    return true;
}
