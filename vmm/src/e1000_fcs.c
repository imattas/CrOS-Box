#include "e1000_fcs.h"
/* Ethernet CRC-32, reflected 0x04c11db7, all-ones seed/final complement.
 * Intel 317453006EN: CE in Table 3-3, RCTL.SBP/SECRC in Table 13-67. */
bool e1000_receive_fcs(const uint8_t *frame,size_t length,bool strip,bool store_bad,
                        struct e1000_fcs_result *out) {
    if(!frame || !out || length<64 || length>1522)return false;
    uint32_t crc=UINT32_MAX;
    for(size_t i=0;i<length-4;i++) {
        crc^=frame[i];
        for(unsigned bit=0;bit<8;bit++)crc=(crc>>1)^((crc&1)?0xedb88320u:0);
    }
    uint32_t wire=0;
    for(unsigned i=0;i<4;i++)wire|=(uint32_t)frame[length-4+i]<<(8*i);
    bool valid=wire==~crc;
    *out=(struct e1000_fcs_result){valid,valid||store_bad,
                                (uint8_t)(!valid && store_bad?1:0),
                                strip?length-4:length};
    return true;
}
