#include "ec_flash_protect.h"
#include <string.h>
static const uint32_t valid_flags = EC_FP_RO_AT_BOOT|EC_FP_RO_NOW|EC_FP_ALL_NOW|
    EC_FP_GPIO|EC_FP_ERR_STUCK|EC_FP_ERR_INCONS;
static uint32_t current(const struct ec_flash_protect *p) {
    uint32_t f=p->at_boot & (EC_FP_RO_AT_BOOT|EC_FP_ALL_AT_BOOT|EC_FP_RW_AT_BOOT|EC_FP_ROLLBACK_AT_BOOT);
    if(p->ro_now)f|=EC_FP_RO_NOW;
    if(p->all_now)f|=EC_FP_ALL_NOW;
    if(p->gpio_asserted)f|=EC_FP_GPIO;
    if(p->stuck)f|=EC_FP_ERR_STUCK;
    if(p->inconsistent)f|=EC_FP_ERR_INCONS;
    return f;
}
void ec_flash_protect_init(struct ec_flash_protect *p,bool gpio,uint32_t persisted) {
    if(!p)return;memset(p,0,sizeof *p);p->gpio_asserted=gpio;
    p->at_boot=persisted&(EC_FP_RO_AT_BOOT|EC_FP_ALL_AT_BOOT|EC_FP_RW_AT_BOOT|EC_FP_ROLLBACK_AT_BOOT);
}
void ec_flash_protect_reset(struct ec_flash_protect *p) {
    if(!p)return;p->all_now=false;p->ro_now=false;p->stuck=false;p->inconsistent=false;
}
bool ec_flash_protect_command(struct ec_flash_protect *p,uint32_t mask,uint32_t requested,
                              uint32_t *flags,uint32_t *valid,uint32_t *writable) {
    if(!p||!flags||!valid||!writable||((mask|requested)&~(EC_FP_RO_AT_BOOT|EC_FP_ALL_NOW)))return false;
    uint32_t f=current(p),w=0;
    if(!(f&EC_FP_RO_NOW))w|=EC_FP_RO_AT_BOOT;
    if(!(f&EC_FP_ALL_NOW)&&p->gpio_asserted)w|=EC_FP_ALL_NOW;
    if(mask) {
        uint32_t changed=mask& (EC_FP_RO_AT_BOOT|EC_FP_ALL_NOW);
        if(changed&~w)return false;
        if(changed&EC_FP_RO_AT_BOOT) {
            if(requested&EC_FP_RO_AT_BOOT)p->at_boot|=EC_FP_RO_AT_BOOT;
            else p->at_boot&=~EC_FP_RO_AT_BOOT;
        }
        if(changed&EC_FP_ALL_NOW) {
            if(requested&EC_FP_ALL_NOW)p->all_now=true;
            else if(p->gpio_asserted)return false;
        }
        f=current(p);w=0;if(!(f&EC_FP_RO_NOW))w|=EC_FP_RO_AT_BOOT;
        if(!(f&EC_FP_ALL_NOW)&&p->gpio_asserted)w|=EC_FP_ALL_NOW;
    }
    *flags=f;*valid=valid_flags;*writable=w;return true;
}
