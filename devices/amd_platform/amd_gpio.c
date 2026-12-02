#include "amd_gpio.h"
#include <string.h>

/* Picasso input/interrupt register subset. Definitions follow coreboot
 * e6103af7ae gpio_defs.h and kernel f1167629f209 pinctrl-amd.{c,h}.
 * This is independent of I2C and TPM. No debounce timing or wake engine. */
#define ENABLE (1u<<11)
#define DELIVER (1u<<12)
#define INPUT (1u<<16)
#define PENDING (1u<<28)
#define WAKE (1u<<29)
#define MASTER_ENABLE (1u<<30)
static bool pin_valid(unsigned pin){return pin<AMD_GPIO_PINS && pin!=63;}
static bool active(uint32_t config,bool value) {
    unsigned polarity=(config>>9)&3;
    return polarity==0?value:polarity==1?!value:false;
}
static void sample_level(struct amd_gpio *g,unsigned pin) {
    uint32_t c=g->pins[pin];
    if((c&ENABLE) && (c&0x100) && active(c,g->inputs[pin]))g->pins[pin]|=PENDING;
}
static void update(struct amd_gpio *g) {
    bool level=false;
    for(unsigned p=0;p<AMD_GPIO_PINS;p++)if(pin_valid(p)) {
        uint32_t c=g->pins[p];
        if((c&(ENABLE|DELIVER|PENDING))==(ENABLE|DELIVER|PENDING))level=true;
    }
    level=level && (g->master&MASTER_ENABLE);
    if(level!=g->irq_level){g->irq_level=level;if(g->irq)g->irq(g->context,level);}
}
void amd_gpio_init(struct amd_gpio *g,void (*irq)(void *,bool),void *ctx) {
    memset(g,0,sizeof *g);g->irq=irq;g->context=ctx;
    /* Direct-loader handoff: firmware normally enables the master gate. */
    g->master=MASTER_ENABLE;
}
bool amd_gpio_input(struct amd_gpio *g,unsigned pin,bool value) {
    if(!pin_valid(pin))return false;
    bool old=g->inputs[pin];g->inputs[pin]=value;
    uint32_t c=g->pins[pin];
    if(value)g->pins[pin]|=INPUT;else g->pins[pin]&=~INPUT;
    if((c&ENABLE) && !(c&0x100) && value!=old) {
        unsigned polarity=(c>>9)&3;
        if(polarity==2 || active(c,value))g->pins[pin]|=PENDING;
    }
    sample_level(g,pin);update(g);return true;
}
bool amd_gpio_read(struct amd_gpio *g,unsigned off,unsigned width,uint64_t *value) {
    if(!value || width!=4 || (off&3) || off>=0x400)return false;
    uint64_t result=0;
    if(off==0xfc)result=g->master;
    else if(off==0x2f8 || off==0x2fc) {
        uint64_t summary=0;
        for(unsigned p=0;p<AMD_GPIO_PINS;p++)if(pin_valid(p) && (g->pins[p]&(PENDING|WAKE)))summary|=1ull<<(p/4);
        result=(uint32_t)(summary>>(off==0x2fc?32:0));
    } else if(pin_valid(off/4))result=g->pins[off/4];
    *value=result;return true;
}
bool amd_gpio_write(struct amd_gpio *g,unsigned off,unsigned width,uint64_t value) {
    if(width!=4 || (off&3) || off>=0x400)return false;
    uint32_t v=(uint32_t)value;
    if(off==0xfc) {
        g->master=v&~(1u<<29); /* EOI is a command, not retained state. */
        if(v&(1u<<29))for(unsigned p=0;p<AMD_GPIO_PINS;p++)if(pin_valid(p))sample_level(g,p);
    } else if(pin_valid(off/4)) {
        unsigned p=off/4;uint32_t prior=g->pins[p];
        uint32_t status=(prior&(PENDING|WAKE))&~v;
        g->pins[p]=(v&~(PENDING|WAKE|INPUT))|status|(prior&INPUT);
        sample_level(g,p);
    }
    update(g);return true;
}
