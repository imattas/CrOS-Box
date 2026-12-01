#include "kbl_host_bridge.h"

static uint32_t mask(unsigned n) { return n==4?UINT32_MAX:(1u<<(n*8))-1u; }
static bool width(unsigned o,unsigned n) {
    return (n==1||n==2||n==4) && o<=256-n;
}
void kbl_host_bridge_init(struct kbl_host_bridge *b) { if(b){b->command=0;b->mchbar=0;} }
static const uint64_t mchbar_mask = UINT64_C(0x0000007fffff8001);
static uint8_t mchbar_byte(const struct kbl_host_bridge *b, unsigned at) {
    return (uint8_t)(b->mchbar >> (8 * (at - 0x48)));
}
static void mchbar_write_bytes(struct kbl_host_bridge *b, unsigned o,
                               unsigned n, uint32_t v) {
    uint64_t value = b->mchbar;
    for (unsigned i = 0; i < n; i++) {
        uint64_t shift = 8 * (o + i - 0x48);
        value = (value & ~(UINT64_C(0xff) << shift)) |
                ((uint64_t)((v >> (8 * i)) & 0xff) << shift);
    }
    b->mchbar = value & mchbar_mask;
}
bool kbl_host_bridge_config_read(const struct kbl_host_bridge *b,unsigned o,
                                 unsigned n,uint32_t *out) {
    if(!b||!out||!width(o,n))return false;
    uint32_t value=0;
    for(unsigned i=0;i<n;i++) {
        unsigned at=o+i;uint8_t byte;
        if(at<4)byte=(uint8_t)(UINT32_C(0x590c8086)>>(8*at));
        else if(at<6)byte=(uint8_t)(b->command>>(8*(at-4)));
        else if(at<8)byte=0; /* status */
        else if(at<12)byte=(uint8_t)(UINT32_C(0x06000002)>>(8*(at-8)));
        else if(at<16)byte=0; /* cacheline, latency, header and BIST */
        else if(at>=0x10 && at<0x3c)byte=0; /* no modeled BAR/window fields */
        else if(at>=0x3c && at<0x40)byte=0; /* interrupt line/pin and legacy */
        else if(at>=0x48 && at<0x50)byte=mchbar_byte(b, at);
        else return false;
        value|=(uint32_t)byte<<(8*i);
    }
    *out=value&mask(n);return true;
}
bool kbl_host_bridge_config_write(struct kbl_host_bridge *b,unsigned o,unsigned n,uint32_t v) {
    if(!b||!width(o,n)||v&~mask(n))return false;
    if(o==4&&(n==2||n==4)){b->command=(uint16_t)(v&0x0407u);return true;}
    if(o>=0x10 && o<0x3c)return true; /* no host-bridge BAR/window writes */
    if(o>=0x48 && o+n<=0x50){mchbar_write_bytes(b,o,n,v);return true;}
    return false;
}
