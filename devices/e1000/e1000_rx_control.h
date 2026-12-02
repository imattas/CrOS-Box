#ifndef CROS_E1000_RX_CONTROL_H
#define CROS_E1000_RX_CONTROL_H
#include <stdbool.h>
#include <stdint.h>
struct e1000_rx_control { uint32_t rctl; uint16_t rsrpd; };
bool e1000_rx_control_init(struct e1000_rx_control *);
bool e1000_rx_control_read(const struct e1000_rx_control *,uint32_t,unsigned,uint32_t *);
bool e1000_rx_control_write(struct e1000_rx_control *,uint32_t,unsigned,uint32_t);
bool e1000_rx_control_enabled(const struct e1000_rx_control *);
unsigned e1000_rx_control_buffer_size(const struct e1000_rx_control *);
unsigned e1000_rx_control_threshold(const struct e1000_rx_control *);
#endif
