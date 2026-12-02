#include "ec_motion.h"
void ec_motion_init(struct ec_motion *m) { m->status=0; }
void ec_motion_start(struct ec_motion *m) { m->status|=0x80; }
bool ec_motion_command(void *context,uint16_t command,uint8_t version,
                       const uint8_t *params,size_t size,struct ec_packet_reply *reply) {
    struct ec_motion *m=context;
    if(!m||!reply||command!=0x2b||(!params&&size)||size>EC_PACKET_DATA_MAX)return false;
    struct ec_packet_reply next={0};
    if(version<1||version>3)next.result=6; /* Original dispatch mask 0x0e. */
    else {
        /* DUMP with no samples. Never substitute invented data for sensor/FIFO
         * operations, and never turn unsupported work into a success reply. */
        if(size<2||params[0]!=0||params[1]!=0)return false;
        next.data[0]=(m->status>>7)&1;
        next.data[1]=6;
        next.size=2;
    }
    *reply=next;
    return true;
}
