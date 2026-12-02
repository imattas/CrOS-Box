#ifndef CROS_LAB_VMM_H
#define CROS_LAB_VMM_H
#include <stddef.h>
#include <stdint.h>

struct guest_memory { uint8_t *data; size_t size; };
void *guest_ptr(struct guest_memory *mem, uint64_t address, size_t length);
int boot_prepare(struct guest_memory *mem, const uint8_t *image, size_t length,
                 const char *cmdline, char *error, size_t error_size);
/* Diagnostic direct-loader reservation, not chipset configuration or DMA protection.
 * Reserve a page-aligned interval at the top of backed RAM, excluding kernel workspace. */
int boot_prepare_reserved(struct guest_memory *mem, const uint8_t *image, size_t length,
                 const char *cmdline, uint64_t reserve_top, char *error, size_t error_size);
#endif
