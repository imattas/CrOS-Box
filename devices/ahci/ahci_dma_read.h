#ifndef CROS_BOX_AHCI_DMA_READ_H
#define CROS_BOX_AHCI_DMA_READ_H
#include "ahci_command.h"
#include "ahci_receive.h"
#include "ata_device.h"
enum ahci_dma_read_status { AHCI_DMA_READ_COMPLETE,AHCI_DMA_READ_REJECTED,
    AHCI_DMA_READ_UNSUPPORTED,AHCI_DMA_READ_NOT_READY,AHCI_DMA_READ_BACKEND_ERROR,
    AHCI_DMA_READ_DEVICE_ERROR,AHCI_DMA_READ_BACKEND_PROGRESS_ERROR };
/* Serialized READ DMA EXT dispatch for an already selected, running port.
 * Owner establishes ST/FRE, active link and PCI bus mastering before calling.
 * No scheduling, MMIO or PHY behavior is implied. Addressed LBA ranges outside
 * disk capacity publish the documented IDNF taskfile error; other failures are
 * explicit emulator stops, never fabricated device success. IRQ owner must
 * sync after completion. All buffers remain stable during this synchronous call.
 * The virtual disk zeros reserved normal-output fields and returns DRDY.
 * SATA nIEN is ignored; the ordinary nonqueued protocol is supported.
 * Generation tokens cover both device and receiver; stale work has no effects. */
enum ahci_dma_read_status ahci_dma_read(struct ahci_receive *,struct ata_device *,
    struct guest_memory *,uint64_t receiver_generation,uint64_t device_generation);
/* WRITE DMA EXT counterpart, requiring header W=1. Shared preflight prevents
 * aliased metadata/data. Writes and backend flush finish before completion.
 * Backend failures stop without guest completion; partial media changes may
 * already have happened. No rollback or hardware power-loss guarantee. */
enum ahci_dma_read_status ahci_dma_write(struct ahci_receive *,struct ata_device *,
    struct guest_memory *,uint64_t receiver_generation,uint64_t device_generation);
/* WRITE DMA FUA EXT: backend write and flush are required before completion.
 * Host filesystem/device durability is the persistence boundary of this VM. */
enum ahci_dma_read_status ahci_dma_write_fua(struct ahci_receive *,struct ata_device *,
    struct guest_memory *,uint64_t receiver_generation,uint64_t device_generation);
/* Non-EXT DMA: eight-bit count (zero=256), low 24 LBA bits plus DEVICE[3:0]. */
enum ahci_dma_read_status ahci_dma_read28(struct ahci_receive *,struct ata_device *,
    struct guest_memory *,uint64_t receiver_generation,uint64_t device_generation);
enum ahci_dma_read_status ahci_dma_write28(struct ahci_receive *,struct ata_device *,
    struct guest_memory *,uint64_t receiver_generation,uint64_t device_generation);
/* READ SECTORS EXT: prefetch complete device payload before publishing PIO
 * setup/data blocks. Same serialized gates and preflight as DMA, W=0. */
enum ahci_dma_read_status ahci_pio_read(struct ahci_receive *,struct ata_device *,
    struct guest_memory *,uint64_t receiver_generation,uint64_t device_generation);
/* WRITE SECTORS EXT: gather PIO blocks, then write/flush and emit final D2H.
 * BACKEND_PROGRESS_ERROR preserves observed PIO progress, CI and busy status;
 * it is an explicit emulator stop, not an ATA error or successful completion. */
enum ahci_dma_read_status ahci_pio_write(struct ahci_receive *,struct ata_device *,
    struct guest_memory *,uint64_t receiver_generation,uint64_t device_generation);
/* MULTIPLE EXT opcodes 29h/39h/CEh use the device's negotiated DRQ block size. */
enum ahci_dma_read_status ahci_pio_multiple(struct ahci_receive *,struct ata_device *,
    struct guest_memory *,uint64_t receiver_generation,uint64_t device_generation,uint8_t opcode);
/* 28-bit PIO SECTORS (20h/30h) and MULTIPLE (C4h/C5h), with DEVICE nibble
 * addressing and zero count=256. Same real I/O and completion semantics. */
enum ahci_dma_read_status ahci_pio_legacy(struct ahci_receive *,struct ata_device *,
    struct guest_memory *,uint64_t receiver_generation,uint64_t device_generation,uint8_t opcode);
enum ahci_dma_read_status ahci_identify(struct ahci_receive *,struct ata_device *,
    struct guest_memory *,uint64_t receiver_generation,uint64_t device_generation);
#endif
