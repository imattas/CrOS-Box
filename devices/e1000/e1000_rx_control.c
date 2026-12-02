#include "e1000_rx_control.h"
#include <string.h>
#define RST 0x00000001u
#define EN 0x00000002u
#define LBM 0x000000c0u
#define DTYP 0x00000c00u
#define RDMTS 0x00000300u
#define MO 0x00003000u
#define MDR 0x00004000u
#define BAM 0x00008000u
#define SZ 0x00030000u
#define VFE 0x00040000u
#define CFIEN 0x00080000u
#define CFI 0x00100000u
#define DPF 0x00400000u
#define PMCF 0x00800000u
#define BSEX 0x02000000u
#define SECRC 0x04000000u
#define RCTL_MASK (RST|EN|LBM|DTYP|RDMTS|MO|MDR|BAM|SZ|VFE|CFIEN|CFI|DPF|PMCF|BSEX|SECRC)
bool e1000_rx_control_init(struct e1000_rx_control *c) {if(!c)return false;*c=(struct e1000_rx_control){0};return true;}
bool e1000_rx_control_read(const struct e1000_rx_control *c,uint32_t a,unsigned n,uint32_t *v) {
    if(!c||!v||n!=4||(a!=0x100&&a!=0x2c00))return false;*v=a==0x100?c->rctl:c->rsrpd;return true;
}
bool e1000_rx_control_write(struct e1000_rx_control *c,uint32_t a,unsigned n,uint32_t v) {
    if(!c||n!=4||(a!=0x100&&a!=0x2c00))return false;
    if(a==0x2c00){if(v&~0xfffu)return false;c->rsrpd=(uint16_t)v;return true;}
    if(v&~RCTL_MASK)return false;
    if(v&RST){c->rctl=0;c->rsrpd=0;return true;}
    c->rctl=v;return true;
}
bool e1000_rx_control_enabled(const struct e1000_rx_control *c){return c&&(c->rctl&EN)!=0;}
unsigned e1000_rx_control_buffer_size(const struct e1000_rx_control *c){
    if(!c)return 0;unsigned s=(c->rctl&SZ)>>16;
    if(!(c->rctl&BSEX))return (unsigned[]){2048,1024,512,256}[s];
    return (unsigned[]){2048,16384,8192,4096}[s];
}
unsigned e1000_rx_control_threshold(const struct e1000_rx_control *c){return c?((c->rctl&RDMTS)>>8):0;}
