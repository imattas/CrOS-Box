#include "amd_gpio.h"
#include <assert.h>
#include <stdio.h>
static void irq(void *ctx,bool level){*(bool*)ctx=level;}
static uint32_t rd(struct amd_gpio *g,unsigned off){uint64_t v=0;assert(amd_gpio_read(g,off,4,&v));return (uint32_t)v;}
static void wr(struct amd_gpio *g,unsigned off,uint32_t v){assert(amd_gpio_write(g,off,4,v));}
int main(void) {
    struct amd_gpio g;bool line=false;amd_gpio_init(&g,irq,&line);
    const uint32_t enabled=(1u<<11)|(1u<<12),pending=1u<<28;
    assert(amd_gpio_input(&g,3,true));wr(&g,12,enabled|0x200);
    assert(!line && (rd(&g,12)&0x10000));
    assert(amd_gpio_input(&g,3,false));assert(line && (rd(&g,12)&pending));
    assert(rd(&g,0x2f8)==1 && rd(&g,0x2fc)==0);
    wr(&g,12,enabled|0x200|pending);assert(!line && rd(&g,0x2f8)==0);
    wr(&g,0xfc,rd(&g,0xfc)|(1u<<29));assert(!(rd(&g,0xfc)&(1u<<29)));
    /* Masked edges latch but do not reach the parent interrupt. */
    wr(&g,12,(1u<<11)|0x200);amd_gpio_input(&g,3,true);amd_gpio_input(&g,3,false);
    assert(!line && (rd(&g,12)&pending));wr(&g,12,enabled|0x200);assert(line);
    /* Master gate preserves pending pin state. */
    wr(&g,0xfc,0);assert(!line);wr(&g,0xfc,1u<<30);assert(line);
    wr(&g,12,pending);assert(!line);
    /* Level-low status reasserts while the signal remains active. */
    wr(&g,12,enabled|0x300);assert(line);
    wr(&g,12,enabled|0x300|pending);assert(line);
    amd_gpio_input(&g,3,true);wr(&g,12,enabled|0x300|pending);assert(!line);
    /* Upper summary covers groups of four pins. Guest cannot forge input. */
    wr(&g,140*4,enabled);amd_gpio_input(&g,140,true);
    assert(rd(&g,0x2fc)==8);assert(line);
    wr(&g,140*4,enabled|pending);assert(rd(&g,140*4)&0x10000);
    assert(!amd_gpio_input(&g,63,true));assert(!amd_gpio_input(&g,AMD_GPIO_PINS,true));
    uint64_t v=99;assert(!amd_gpio_read(&g,1,4,&v)&&v==99);
    assert(!amd_gpio_write(&g,0x400,4,0));assert(!amd_gpio_read(&g,0,8,&v));
    puts("AMD GPIO input, edge/level IRQ, masking, W1C and summary tests passed");
}
