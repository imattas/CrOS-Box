#ifndef CROS_PS2_KEYBOARD_H
#define CROS_PS2_KEYBOARD_H
#include <stdbool.h>
#include <stdint.h>
struct ps2_keyboard {
    uint8_t ctr,pending,leds,rate,last,queue[16],head,count;
    bool command,scanning,reset_ack,bat_pending,keyboard_byte[16],last_keyboard_valid,held[512];
    uint8_t last_keyboard;
    unsigned repeat;
    uint64_t due,clock,bat_due;
    void (*irq)(void *,bool);void *context;
};
void ps2_keyboard_init(struct ps2_keyboard *,void (*)(void *,bool),void *);
bool ps2_keyboard_read(struct ps2_keyboard *,uint16_t,uint8_t *);
bool ps2_keyboard_write(struct ps2_keyboard *,uint16_t,uint8_t);
bool ps2_keyboard_key(struct ps2_keyboard *,uint8_t,bool,bool,bool,uint64_t);
bool ps2_keyboard_tick(struct ps2_keyboard *,uint64_t);
#endif
