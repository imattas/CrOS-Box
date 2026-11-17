#include "uart.h"
#include <string.h>
void uart_init(struct uart_device *u,void (*irq)(void*,bool),void (*out)(void*,uint8_t),void *c)
{memset(u,0,sizeof(*u));u->irq=irq;u->output=out;u->context=c;}
static void update_irq(struct uart_device *u) {
    bool level=((u->ier&1)&&u->count)||((u->ier&2)&&u->tx_pending);
    if(level!=u->irq_asserted){u->irq_asserted=level;if(u->irq)u->irq(u->context,level);}
}
uint8_t uart_read(struct uart_device *u,unsigned r) {
    if((u->lcr&0x80)&&r<2)return r?u->dlm:u->dll;
    switch(r) {
    case 0: {
        if(!u->count)return 0;
        uint8_t value=u->rx[u->head];u->head=(u->head+1)%256;u->count--;update_irq(u);return value;
    }
    case 1:return u->ier;
    case 2: {
        uint8_t fifo=(u->fcr&1)?0xc0:0;
        if((u->ier&1)&&u->count)return fifo|4;
        if((u->ier&2)&&u->tx_pending){u->tx_pending=false;update_irq(u);return fifo|2;}
        return fifo|1;
    }
    case 3:return u->lcr;case 4:return u->mcr;
    case 5:return 0x60|(u->count?1:0);
    case 6:return u->mcr&0x10 ?
        ((u->mcr&2)?0x10:0)|((u->mcr&1)?0x20:0)|
        ((u->mcr&4)?0x40:0)|((u->mcr&8)?0x80:0):0xb0;
    case 7:return u->scr;default:return 0xff;
    }
}
void uart_write(struct uart_device *u,unsigned r,uint8_t v) {
    if((u->lcr&0x80)&&r<2){if(r)u->dlm=v;else u->dll=v;return;}
    switch(r) {
    case 0:
        if(u->mcr&0x10)uart_receive(u,&v,1);
        else if(u->output)u->output(u->context,v);
        u->tx_pending=true;break;
    case 1:
        if((v&2)&&!(u->ier&2))u->tx_pending=true;
        u->ier=v&15;break;
    case 2:
        u->fcr=v&0xc9;
        if(v&2){u->head=0;u->count=0;}
        if(v&4)u->tx_pending=true;
        break;
    case 3:u->lcr=v;break;case 4:u->mcr=v;break;case 7:u->scr=v;break;
    default:break;
    }
    update_irq(u);
}
size_t uart_receive(struct uart_device *u,const uint8_t *p,size_t n) {
    size_t accepted=0;
    while(accepted<n&&u->count<256){u->rx[(u->head+u->count)%256]=p[accepted++];u->count++;}
    update_irq(u);return accepted;
}
