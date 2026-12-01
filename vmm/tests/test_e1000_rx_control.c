#include "e1000_rx_control.h"
#include <assert.h>
#include <stdio.h>
int main(void){
 struct e1000_rx_control c;assert(e1000_rx_control_init(&c));uint32_t v=99;
 assert(e1000_rx_control_read(&c,0x100,4,&v)&&v==0&&!e1000_rx_control_enabled(&c));
 assert(e1000_rx_control_write(&c,0x100,4,0x00008202));
 assert(e1000_rx_control_enabled(&c)&&e1000_rx_control_buffer_size(&c)==2048&&e1000_rx_control_threshold(&c)==2);
 assert(e1000_rx_control_write(&c,0x100,4,0x02018202)&&e1000_rx_control_buffer_size(&c)==16384);
 assert(e1000_rx_control_write(&c,0x2c00,4,4095));assert(e1000_rx_control_read(&c,0x2c00,4,&v)&&v==4095);
 assert(!e1000_rx_control_write(&c,0x100,4,0x80000000));assert(!e1000_rx_control_write(&c,0x2c00,4,0x1000));
 assert(e1000_rx_control_write(&c,0x100,4,1));assert(!e1000_rx_control_enabled(&c)&&e1000_rx_control_buffer_size(&c)==2048);
 puts("e1000 RCTL enable, buffer-size, threshold, RSRPD and reset tests passed");return 0;
}
