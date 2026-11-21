#ifndef CROS_BOX_W25X40_H
#define CROS_BOX_W25X40_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define W25X40_SIZE 0x80000u
/* Flash-array core only; no NPCX UMA controller, JEDEC identity or SPI timing.
 * Callbacks must persist their complete transaction before returning true.
 * Failed backing commits latch a fatal fault: reload storage before re-init.
 * Caller-supplied I/O buffers and backing storage must not alias the model
 * structure. Read output buffers must not overlap backing storage.
 */
typedef bool (*w25x40_commit)(void *,size_t,const uint8_t *,size_t);
typedef bool (*w25x40_status_commit)(void *,uint8_t);
struct w25x40 {
 uint8_t *bytes;
 uint8_t status_nv,pending_status,page[256];
 bool wp_asserted,wel,busy,fault;
 unsigned pending;
 size_t offset,count;
 w25x40_commit commit;
 w25x40_status_commit commit_status;
 void *context;
};
/* Explicit persisted status input; this does not invent a physical power-on value. */
bool w25x40_init(struct w25x40 *,uint8_t *,uint8_t,bool,w25x40_commit,w25x40_status_commit,void *);
bool w25x40_status(const struct w25x40 *,uint8_t *);
bool w25x40_write_enable(struct w25x40 *,bool);
bool w25x40_set_wp(struct w25x40 *,bool);
bool w25x40_unprotected(const struct w25x40 *,size_t,size_t);
bool w25x40_read(const struct w25x40 *,size_t,uint8_t *,size_t);
bool w25x40_begin_status(struct w25x40 *,uint8_t);
/* Only addressed bytes that are erased (FF) are supported; page wrap is modeled. */
bool w25x40_begin_program(struct w25x40 *,size_t,const uint8_t *,size_t);
bool w25x40_begin_erase(struct w25x40 *,size_t,size_t);
/* The caller schedules completion; no hardware cycle duration is claimed. */
bool w25x40_complete(struct w25x40 *);
/* Idle power-cycle only: interrupted-write outcomes are explicitly unsupported. */
bool w25x40_power_cycle(struct w25x40 *);
#endif
