#ifndef CROS_BOX_INTEL_SPI_CLOCK_H
#define CROS_BOX_INTEL_SPI_CLOCK_H
#include <stdbool.h>
#include <stdint.h>
/* Intel 326776-003 22.1.19: SSFC[23:16] reset F8; SCF=0/1/4.
 * Nominal clock policy and duration calculation only, not a cycle engine.
 * Ordinary READ always uses 20MHz; hardware-sequenced and ROM fetch clocks
 * are separate. Config-lock input belongs to the shared controller, not here. */
struct intel_spi_clock {uint8_t selector;};
static inline uint32_t intel_spi_clock_hz(const struct intel_spi_clock *c,bool ordinary_read){
    if(ordinary_read)return 20000000;
    switch(c->selector){case 0:return 20000000;case 1:return 33000000;case 4:return 50000000;default:return 0;}
}
static inline bool intel_spi_clock_access(struct intel_spi_clock *c,uint32_t offset,unsigned width,
                                           bool write,bool config_locked,uint32_t *value){
    if(offset!=0x93 || width!=1)return false;
    if(!write){*value=0xf8|c->selector;return true;}
    if(config_locked)return true; /* Locked configuration writes have no effect. */
    uint8_t byte=(uint8_t)*value,selector=byte&7;
    if((byte&0xf8)!=0xf8 || (selector!=0 && selector!=1 && selector!=4))return false;
    c->selector=selector;return true;
}
/* Ceiling to whole nanoseconds, using nominal rates. No completion indication,
 * deadline scheduling, data transfer or wall-clock advancement is implied. */
static inline bool intel_spi_clock_duration(const struct intel_spi_clock *c,bool ordinary_read,
                                             uint64_t cycles,uint64_t *ns){
    uint32_t hz=intel_spi_clock_hz(c,ordinary_read);if(!hz)return false;
    uint64_t seconds=cycles/hz;
    if(seconds>UINT64_MAX/1000000000)return false;
    uint64_t remainder=cycles%hz;
    uint64_t fraction=(remainder*1000000000+hz-1)/hz;
    uint64_t whole=seconds*1000000000;
    if(whole>UINT64_MAX-fraction)return false;
    *ns=whole+fraction;return true;
}
#endif
