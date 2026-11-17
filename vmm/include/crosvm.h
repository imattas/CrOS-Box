#ifndef CROS_LAB_VMM_H
#define CROS_LAB_VMM_H
#include <stddef.h>
#include <stdint.h>

struct guest_memory { uint8_t *data; size_t size; };
void *guest_ptr(struct guest_memory *mem, uint64_t address, size_t length);
int boot_prepare(struct guest_memory *mem, const uint8_t *image, size_t length,
                 const char *cmdline, char *error, size_t error_size);
#endif
