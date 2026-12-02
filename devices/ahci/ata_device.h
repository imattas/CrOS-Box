#ifndef CROS_BOX_ATA_DEVICE_H
#define CROS_BOX_ATA_DEVICE_H
#include "ata_disk.h"

enum ata_device_phase {
    ATA_DEVICE_UNINITIALIZED,ATA_DEVICE_RESET_ASSERTED,ATA_DEVICE_DIAGNOSTICS,
    ATA_DEVICE_STATUS_PENDING,ATA_DEVICE_IDLE,ATA_DEVICE_HARD_RESET_ASSERTED
};
enum ata_device_control_result {
    ATA_DEVICE_CONTROL_ACCEPTED,ATA_DEVICE_COMMAND_HELD,ATA_DEVICE_NOT_CONTROL,
    ATA_DEVICE_CONTROL_UNSUPPORTED,ATA_DEVICE_CONTROL_REJECTED
};
/* Logical non-PACKET reset output, not a received FIS or host interrupt.
 * This virtual disk chooses DRDY (40h) for passing diagnostics, 00h on failure.
 * These are model choices, not observed physical Link disk values. */
struct ata_device_reset_result {
    uint64_t generation;
    bool passed;
    uint8_t status,error,count;
    uint32_t lba;
};
/* Virtual SATA mode-selection state, not physical Link SSD observations.
 * PIO and DMA selections are tracked separately; selecting one DMA family
 * excludes the other. No PHY rate or PATA electrical timing is modeled here. */
struct ata_transfer_state {
    uint8_t pio_mode,dma_kind,dma_mode,last_request;
    bool iordy;
};
struct ata_device {
    char serial[21]; /* Owner-assigned once before initialization; survives resets. */
    struct disk_backend disk;
    enum ata_device_phase phase;
    uint64_t generation;
    uint8_t control; /* Last accepted control-FIS byte; phase owns reset state. */
    bool available;
    struct ata_transfer_state transfer;
    bool revert_defaults;
    uint8_t multiple_count; /* Zero disables MULTIPLE commands; virtual maximum 16. */
    struct ata_device_reset_result reset_result;
};
enum { ATA_DEVICE_MULTIPLE_MAX=16 };
enum ata_disk_status ata_device_set_multiple(struct ata_device *,uint64_t generation,uint8_t count);
/* Internal, serialized device layer. The backend is borrowed; its fd and size
 * must remain stable. Initialize once per object lifetime, never to reset an
 * active instance. Starts unavailable: power-on and PHY are not implemented.
 * Supported backend: 512-byte sectors, no volatile cache. Mode-selection state
 * is partial discovery infrastructure, not a complete advertised ATA profile.
 * The owner must release old command/PRDT snapshots on reset. */
bool ata_device_init(struct ata_device *,const struct disk_backend *);
/* Explicit virtual identity, never inferred from a host fd or a physical SSD.
 * Owner must persist/reuse the serial when recreating this device instance. */
bool ata_device_set_serial(struct ata_device *,const char *serial);
/* 512-byte state-derived IDENTIFY payload. No ATA version compliance claimed.
 * Invalid/stale/unready requests leave the output untouched. */
enum ata_disk_status ata_device_identify(const struct ata_device *,uint64_t generation,uint8_t output[512]);
/* command_fis corresponds to the H2D FIS C bit (not the AHCI header C flag).
 * nIEN and obsolete bit 3 are retained; the future transport owns IRQ behavior.
 * A successful return only accepts the control write, never completes reset. */
enum ata_device_control_result ata_device_control(struct ata_device *,bool command_fis,uint8_t control);
/* Partial device-side COMRESET, driven by a future transport/PHY owner, not
 * by register polling. Expected generation rejects stale transport events.
 * Repeated assertion of the same held level is idempotent; each new reset
 * invalidates old work. Deassertion permits diagnostics, never invents ready.
 * Current non-SSP profile restores transfer/revert defaults. The last control
 * byte is retained; nIEN does not gate hardware reset, which supersedes SRST.
 * Unknown control bits are rejected atomically. No OOB timing, link
 * negotiation or reset I policy is implemented.
 * The owner separately cancels controller work before reusing the device. */
bool ata_device_comreset(struct ata_device *,uint64_t generation,bool asserted);
/* Real virtual-disk diagnostics: validate geometry and read first/last sectors.
 * Not a full media scan, write-permission probe or physical-drive self-test.
 * true means diagnostic processing finished; peek the result to learn pass/fail.
 * Stale requests and wrong phases fail without changing state. */
bool ata_device_run_diagnostics(struct ata_device *,uint64_t generation);
bool ata_device_peek_reset(const struct ata_device *,struct ata_device_reset_result *);
struct ata_device_reset_frame { bool valid;uint8_t bytes[20]; };
/* Non-PACKET reset response derived from completed diagnostics, not a default
 * ready value. Reserved/unused fields are zero. The application-layer interrupt
 * state is explicit and independent of nIEN; this API does not select a policy. */
struct ata_device_reset_frame ata_device_reset_frame(const struct ata_device *,uint64_t generation,bool interrupt_asserted);
/* Call only after successful transport acceptance of the reset response (e.g.
 * ownership transferred to the controller receive FIFO). Guest-memory DMA is
 * a separate host operation. Never call to make a poll succeed. A stale or
 * duplicate acceptance has no effect. */
bool ata_device_accept_reset(struct ata_device *,uint64_t generation);
/* The caller captures generation when preparing a command. This gate precedes
 * all backend/DMA effects. Errors here are internal, not ATA status/FIS errors.
 * Input semantic validation remains the transport dispatcher's responsibility. */
struct ata_disk_result ata_device_execute(struct ata_device *,uint64_t generation,
    const struct ata_disk_request *,const struct ahci_prdt *);
/* READ SECTORS EXT device payload, before any PIO transport/DMA publication.
 * Caller supplies host-owned storage disjoint from guest RAM for the complete
 * decoded count (zero means 65536). Failure may partially fill that host buffer;
 * never publish it unless the result is OK. No reset or readiness fabrication. */
struct ata_disk_result ata_device_pio_read(struct ata_device *,uint64_t generation,
    uint64_t lba,uint16_t count,void *buffer,size_t bytes);
/* Commit a fully received WRITE SECTORS EXT payload and flush before success.
 * Backend failure can leave partial media changes; no rollback is promised. */
struct ata_disk_result ata_device_pio_write(struct ata_device *,uint64_t generation,
    uint64_t lba,uint16_t count,const void *buffer,size_t bytes);
/* Decoded SET FEATURES subset: 03h transfer selection, 66h/CCh SRST policy.
 * Owner validates FIS fields and no-data protocol before dispatch. OK means the
 * setting changed; it does not generate a completion FIS or make a device ready.
 * Modes: PIO 0..4, MWDMA 0..2, UDMA 0..5; unsupported requests leave state intact.
 * Model defaults: PIO0, IORDY enabled, no DMA selected, SRST preservation.
 * With reverting enabled, SRST restores transfer defaults (permitted policy).
 * Full COMRESET transport, power lifecycle and IDENTIFY remain unimplemented. */
enum ata_disk_status ata_device_set_features(struct ata_device *,uint64_t generation,
    uint8_t feature,uint8_t count);
#endif
