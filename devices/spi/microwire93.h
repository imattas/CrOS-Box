#ifndef CROS_MICROWIRE93_H
#define CROS_MICROWIRE93_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* 93LC46B-compatible x16 READ subset, separate from the NIC's EECD controller.
 * Serialized pin transitions; no analog propagation-delay or voltage model.
 * driven=false represents high impedance, not a guessed pulled-up/down value.
 * Unsupported opcodes latch a host stop, not an EEPROM busy/status response. */
struct microwire93 {
    uint16_t words[64],command;
    unsigned bits,address,position;
    bool selected,clock,driven,output,reading,stopped;
};
/* Copy exactly 64 explicit words. Fresh object initialization, not a NIC reset
 * or generated EEPROM identity. A failed initialization preserves output. */
bool microwire93_init(struct microwire93 *,const uint16_t *,size_t);
bool microwire93_pins(struct microwire93 *,bool cs,bool clock,bool data_in);
#endif
