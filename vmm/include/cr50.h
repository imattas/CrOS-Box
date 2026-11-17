#ifndef CROS_BOX_CR50_H
#define CROS_BOX_CR50_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define CR50_FIFO_SIZE 2048
/* An engine must produce the complete response, including the TPM header.
 * False is an engine failure, not a TPM success/error response. */
typedef bool (*cr50_execute)(void *,const uint8_t *,size_t,uint8_t *,size_t *);
enum cr50_state { CR50_IDLE, CR50_READY, CR50_RECEIVING, CR50_RESPONSE };
struct cr50 {
    uint8_t command[CR50_FIFO_SIZE],response[CR50_FIFO_SIZE];
    size_t command_size,response_size,response_pos;
    bool locality,ready_bit,fault;
    enum cr50_state state;
    cr50_execute execute;
    void *engine_context;
};
void cr50_init(struct cr50 *,cr50_execute,void *);
bool cr50_read(struct cr50 *,uint8_t,void *,size_t);
bool cr50_write(struct cr50 *,uint8_t,const void *,size_t);
/* Byte-oriented slave transport. Independent of any host bus controller. */
struct cr50_i2c {
    struct cr50 *device;
    uint8_t selected,frame[63],snapshot[4];
    size_t used,read_pos;
    bool active,reading,selected_valid;
    unsigned rejected;
    void (*ready_pin)(void *,bool);
    void *pin_context;
};
void cr50_i2c_init(struct cr50_i2c *,struct cr50 *,void (*)(void *,bool),void *);
bool cr50_i2c_begin(struct cr50_i2c *,bool);
bool cr50_i2c_put(struct cr50_i2c *,uint8_t);
bool cr50_i2c_get(struct cr50_i2c *,uint8_t *);
bool cr50_i2c_end(struct cr50_i2c *);
void cr50_i2c_abort(struct cr50_i2c *);
#endif
