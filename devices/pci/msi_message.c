#include "msi_message.h"
/* Intel SDM Vol.3A 10.11.1-2, Figures10-24/25: xAPIC MSI address/data.
 * Unsupported reserved, remapped, logical, broadcast and non-fixed/edge
 * messages are deliberately not coerced into the implemented form. */
enum msi_message_result msi_message_decode(uint64_t address,uint32_t data,struct msi_message *out){
    if(!out)return MSI_MESSAGE_INVALID;
    if((address&~UINT64_C(0xff000))!=UINT64_C(0xfee00000) ||
       (data&~UINT32_C(0x40ff)))return MSI_MESSAGE_UNSUPPORTED;
    unsigned dest=(unsigned)((address>>12)&255),vector=data&255;
    if(dest==255 || vector<16 || vector==255)return MSI_MESSAGE_UNSUPPORTED;
    *out=(struct msi_message){(uint8_t)dest,(uint8_t)vector};return MSI_MESSAGE_OK;
}
