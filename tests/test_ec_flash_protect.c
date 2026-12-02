#include "ec_flash_protect.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
 struct ec_flash_protect p;uint32_t f,v,w;
 ec_flash_protect_init(&p,true,0);assert(ec_flash_protect_command(&p,0,0,&f,&v,&w));
 assert((f&EC_FP_GPIO)&&!(f&EC_FP_RO_NOW)&&v);
 assert(w==(EC_FP_RO_AT_BOOT|EC_FP_ALL_NOW));
 assert(ec_flash_protect_command(&p,EC_FP_RO_AT_BOOT,EC_FP_RO_AT_BOOT,&f,&v,&w));
 assert((f&EC_FP_RO_AT_BOOT)&&w==(EC_FP_RO_AT_BOOT|EC_FP_ALL_NOW));
 assert(ec_flash_protect_command(&p,EC_FP_ALL_NOW,EC_FP_ALL_NOW,&f,&v,&w));
 assert((f&(EC_FP_ALL_NOW|EC_FP_GPIO))==(EC_FP_ALL_NOW|EC_FP_GPIO)&&w==EC_FP_RO_AT_BOOT);
 assert(!ec_flash_protect_command(&p,EC_FP_ALL_NOW,0,&f,&v,&w));
 ec_flash_protect_reset(&p);assert(ec_flash_protect_command(&p,0,0,&f,&v,&w));
 assert((f&EC_FP_ALL_NOW)==0&&(f&EC_FP_RO_AT_BOOT));
 ec_flash_protect_init(&p,false,0);assert(ec_flash_protect_command(&p,0,0,&f,&v,&w));
 assert(!(f&EC_FP_GPIO)&&w==EC_FP_RO_AT_BOOT);
 assert(!ec_flash_protect_command(&p,EC_FP_ALL_NOW,EC_FP_ALL_NOW,&f,&v,&w));
 assert(!ec_flash_protect_command(&p,EC_FP_RW_NOW,0,&f,&v,&w));
 puts("EC FLASH_PROTECT flags, GPIO gating, all-now reset and rejection passed");
}
