#ifndef CROS_BOX_FIRMWARE_ROM_H
#define CROS_BOX_FIRMWARE_ROM_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
enum firmware_rom_master { FIRMWARE_ROM_HOST, FIRMWARE_ROM_USB };
/* Functional immutable-ROM read-ahead policy. Buffers are internal software
 * choices, not a claim about physical FCH buffer geometry or bus timing. */
struct firmware_rom {
    const uint8_t *bytes;size_t size;
    unsigned enabled;
    struct { bool valid;size_t offset;uint8_t bytes[64]; } buffer[2];
    uint64_t backing_reads[2],buffer_hits[2];
};
bool firmware_rom_init(struct firmware_rom *,const uint8_t *,size_t);
bool firmware_rom_configure(struct firmware_rom *,unsigned);
bool firmware_rom_read(struct firmware_rom *,enum firmware_rom_master,size_t,void *,size_t);
#endif
