#ifndef CROS_BOX_DW_I2C_H
#define CROS_BOX_DW_I2C_H
#include <stdbool.h>
#include <stdint.h>

#define DW_I2C_FIFO_SIZE 64
enum dw_i2c_event { DW_I2C_START_WRITE, DW_I2C_START_READ,
    DW_I2C_WRITE, DW_I2C_READ, DW_I2C_STOP, DW_I2C_ABORT };
/* START selects a 7-bit slave. False means address/data NACK; STOP/ABORT
 * notifications cannot fail. Byte operations complete synchronously. */
typedef bool (*dw_i2c_bus)(void *, enum dw_i2c_event, uint8_t, uint8_t *);
typedef void (*dw_i2c_irq)(void *, bool);
struct dw_i2c {
    uint32_t regs[64], latched, abort_source;
    uint8_t rx[DW_I2C_FIFO_SIZE];
    unsigned head, count;
    bool active, reading, irq_level, aborted;
    dw_i2c_bus bus;
    dw_i2c_irq irq;
    void *context;
};
void dw_i2c_init(struct dw_i2c *, dw_i2c_bus, dw_i2c_irq, void *);
bool dw_i2c_read(struct dw_i2c *, unsigned, unsigned, uint64_t *);
bool dw_i2c_write(struct dw_i2c *, unsigned, unsigned, uint64_t);
#endif
