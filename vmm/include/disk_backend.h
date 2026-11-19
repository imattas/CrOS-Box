#ifndef CROS_BOX_DISK_BACKEND_H
#define CROS_BOX_DISK_BACKEND_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Borrowed binary-mode descriptor. All operations on the descriptor, including
 * seek/close, must be serialized by its owner. This object never closes it. */
struct disk_backend { int fd; uint64_t size; bool writable; };
/* Nonzero transfers only. False may leave a partial host buffer/disk update
 * after an I/O error; callers must not report success or publish a read buffer
 * to the guest unless true. Invalid ranges are rejected before any I/O. */
bool disk_backend_read(const struct disk_backend *,uint64_t,void *,size_t);
bool disk_backend_write(const struct disk_backend *,uint64_t,const void *,size_t);
/* Flush reports the host result; readonly flush policy belongs to the device. */
bool disk_backend_flush(const struct disk_backend *);
#endif
