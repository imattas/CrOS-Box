#ifndef CROS_BOX_UART_H
#define CROS_BOX_UART_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
struct uart_device {
    uint8_t ier,lcr,mcr,fcr,scr,dll,dlm,rx[256];
    unsigned head,count;
    bool tx_pending,irq_asserted;
    void (*irq)(void *,bool);
    void (*output)(void *,uint8_t);
    void *context;
};
void uart_init(struct uart_device *,void (*)(void*,bool),void (*)(void*,uint8_t),void *);
uint8_t uart_read(struct uart_device *,unsigned);
void uart_write(struct uart_device *,unsigned,uint8_t);
size_t uart_receive(struct uart_device *,const uint8_t *,size_t);
#endif
