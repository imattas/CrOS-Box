#include "uart.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct capture {bool irq;char output[16];unsigned count,edges;};
static void irq(void *c,bool level){struct capture *s=c;s->irq=level;s->edges++;}
static void out(void *c,uint8_t v){struct capture *s=c;assert(s->count<16);s->output[s->count++]=v;}
int main(void) {
    struct capture c={0};struct uart_device u;uart_init(&u,irq,out,&c);
    assert(uart_read(&u,5)==0x60);
    uart_write(&u,3,0x80);uart_write(&u,0,12);uart_write(&u,1,3);
    assert(uart_read(&u,0)==12&&uart_read(&u,1)==3&&c.count==0);
    uart_write(&u,3,3);uart_write(&u,1,2);assert(c.irq);
    assert((uart_read(&u,2)&15)==2);assert(!c.irq);
    uart_write(&u,0,'A');assert(c.count==1&&c.output[0]=='A'&&c.irq);
    uart_read(&u,2);assert(!c.irq);
    uart_write(&u,1,1);assert(uart_receive(&u,(const uint8_t*)"xy",2)==2&&c.irq);
    assert((uart_read(&u,2)&15)==4&&c.irq);
    assert(uart_read(&u,0)=='x'&&c.irq);assert(uart_read(&u,0)=='y'&&!c.irq);
    uint8_t input[300];memset(input,'z',sizeof input);
    assert(uart_receive(&u,input,sizeof input)==256);
    assert(uart_receive(&u,input,1)==0);
    uart_write(&u,2,3);assert(!(uart_read(&u,5)&1)&&!c.irq);
    uart_write(&u,4,0x1b);assert((uart_read(&u,6)&0xf0)==0xb0);
    puts("UART divisor, interrupt, receive and FIFO tests passed");
}
