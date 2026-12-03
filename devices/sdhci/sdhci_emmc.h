#ifndef CROS_SDHCI_EMMC_H
#define CROS_SDHCI_EMMC_H

#include "../storage/disk_backend.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SDHCI_EMMC_REGS_SIZE 0x100u
#define SDHCI_EMMC_SECTOR_SIZE 512u
#define SDHCI_EMMC_MAX_BLOCKS 128u

/* Standard SDHCI register offsets (SD Host Controller Spec 3.00). */
enum {
    SDHCI_REG_BLOCK_SIZE = 0x04,
    SDHCI_REG_BLOCK_COUNT = 0x06,
    SDHCI_REG_ARGUMENT = 0x08,
    SDHCI_REG_TRANSFER_MODE = 0x0c,
    SDHCI_REG_COMMAND = 0x0e,
    SDHCI_REG_RESPONSE0 = 0x10,
    SDHCI_REG_BUFFER = 0x20,
    SDHCI_REG_PRESENT_STATE = 0x24,
    SDHCI_REG_HOST_CONTROL = 0x28,
    SDHCI_REG_POWER_CONTROL = 0x29,
    SDHCI_REG_CLOCK_CONTROL = 0x2c,
    SDHCI_REG_TIMEOUT_CONTROL = 0x2e,
    SDHCI_REG_SOFTWARE_RESET = 0x2f,
    SDHCI_REG_INT_STATUS = 0x30,
    SDHCI_REG_INT_ENABLE = 0x34,
    SDHCI_REG_SIGNAL_ENABLE = 0x38,
    SDHCI_REG_CAPABILITIES = 0x40,
    SDHCI_REG_CAPABILITIES_1 = 0x44,
    SDHCI_REG_HOST_VERSION = 0xfe
};

enum {
    SDHCI_TRNS_DMA = 1u << 0,
    SDHCI_TRNS_BLOCK_COUNT = 1u << 1,
    SDHCI_TRNS_AUTO_CMD12 = 1u << 2,
    SDHCI_TRNS_AUTO_CMD23 = 1u << 3,
    SDHCI_TRNS_READ = 1u << 4,
    SDHCI_TRNS_MULTI = 1u << 5,
    SDHCI_CMD_RESP_NONE = 0,
    SDHCI_CMD_RESP_LONG = 1,
    SDHCI_CMD_RESP_SHORT = 2,
    SDHCI_CMD_RESP_SHORT_BUSY = 3,
    SDHCI_CMD_CRC = 1u << 3,
    SDHCI_CMD_INDEX_CHECK = 1u << 4,
    SDHCI_CMD_DATA = 1u << 5,
    SDHCI_PRESENT_CMD_INHIBIT = 1u << 0,
    SDHCI_PRESENT_DATA_INHIBIT = 1u << 1,
    SDHCI_PRESENT_SPACE_AVAILABLE = 1u << 10,
    SDHCI_PRESENT_DATA_AVAILABLE = 1u << 11,
    SDHCI_PRESENT_CARD_PRESENT = 1u << 16,
    SDHCI_PRESENT_CARD_STABLE = 1u << 17,
    SDHCI_PRESENT_CARD_LEVEL = 1u << 18,
    SDHCI_PRESENT_WRITE_PROTECT = 1u << 19,
    SDHCI_HOST_CTRL_4BIT = 1u << 1,
    SDHCI_HOST_CTRL_HIGHSPEED = 1u << 2,
    SDHCI_HOST_CTRL_DMA_MASK = 3u << 3,
    SDHCI_POWER_ON = 1u << 0,
    SDHCI_POWER_330 = 0x0eu,
    SDHCI_CLOCK_INT_ENABLE = 1u << 0,
    SDHCI_CLOCK_INT_STABLE = 1u << 1,
    SDHCI_CLOCK_CARD_ENABLE = 1u << 2,
    SDHCI_RESET_ALL = 1u << 0,
    SDHCI_RESET_CMD = 1u << 1,
    SDHCI_RESET_DATA = 1u << 2,
    SDHCI_INT_RESPONSE = 1u << 0,
    SDHCI_INT_DATA_END = 1u << 1,
    SDHCI_INT_SPACE_AVAIL = 1u << 4,
    SDHCI_INT_DATA_AVAIL = 1u << 5,
    SDHCI_INT_ERROR = 1u << 15,
    SDHCI_INT_TIMEOUT = 1u << 16,
    SDHCI_INT_CRC = 1u << 17,
    SDHCI_INT_END_BIT = 1u << 18,
    SDHCI_INT_INDEX = 1u << 19,
    SDHCI_INT_CMD_MASK = SDHCI_INT_RESPONSE | SDHCI_INT_TIMEOUT |
                         SDHCI_INT_CRC | SDHCI_INT_END_BIT | SDHCI_INT_INDEX,
    SDHCI_INT_DATA_MASK = SDHCI_INT_DATA_END | SDHCI_INT_SPACE_AVAIL |
                          SDHCI_INT_DATA_AVAIL | SDHCI_INT_TIMEOUT |
                          SDHCI_INT_CRC | SDHCI_INT_END_BIT
};

enum sdhci_emmc_error {
    SDHCI_EMMC_OK = 0,
    SDHCI_EMMC_INVALID_ARGUMENT,
    SDHCI_EMMC_UNSUPPORTED_ACCESS,
    SDHCI_EMMC_UNSUPPORTED_COMMAND,
    SDHCI_EMMC_CARD_ABSENT,
    SDHCI_EMMC_POWER_OR_CLOCK_OFF,
    SDHCI_EMMC_BAD_CARD_STATE,
    SDHCI_EMMC_BAD_COMMAND_FLAGS,
    SDHCI_EMMC_BAD_TRANSFER_MODE,
    SDHCI_EMMC_RANGE_ERROR,
    SDHCI_EMMC_BACKEND_ERROR,
    SDHCI_EMMC_READ_ONLY,
    SDHCI_EMMC_DATA_PHASE_ERROR
};

enum sdhci_emmc_card_state {
    SDHCI_EMMC_IDLE = 0,
    SDHCI_EMMC_READY = 1,
    SDHCI_EMMC_IDENT = 2,
    SDHCI_EMMC_STANDBY = 3,
    SDHCI_EMMC_TRANSFER = 4
};

struct sdhci_emmc_config {
    const struct disk_backend *disk;
    bool media_present;
    /* Card identity/profile bytes are caller-supplied; no board ID is guessed. */
    uint8_t cid[16];
    uint8_t csd[16];
    uint8_t ext_csd[512];
    uint32_t ocr;
    uint8_t base_clock_mhz;
    /* Number of CMD1 attempts before the configured card reports ready; >= 1. */
    uint8_t ready_after_op_cond;
};

struct sdhci_emmc_host {
    const struct disk_backend *disk;
    bool media_present;
    bool card_read_only;
    uint8_t cid[16], csd[16], ext_csd[512];
    uint32_t ocr;
    uint16_t rca;
    uint8_t base_clock_mhz, ready_after_op_cond, op_cond_attempts;
    enum sdhci_emmc_card_state card_state;
    uint16_t block_size, block_count, transfer_mode, command;
    uint32_t argument, response[4], interrupt_status, interrupt_enable,
             signal_enable, present_state, capabilities, clock_control;
    uint8_t host_control, power_control, timeout_control;
    bool clock_stable, data_active, data_read, data_multiblock, irq_asserted;
    uint16_t data_blocks_remaining;
    uint32_t data_lba;
    uint16_t data_block_offset;
    uint8_t data_block[SDHCI_EMMC_SECTOR_SIZE];
    enum sdhci_emmc_error last_error;
    void (*irq)(void *, bool);
    void *irq_context;
};

bool sdhci_emmc_init(struct sdhci_emmc_host *,
                     const struct sdhci_emmc_config *,
                     void (*irq)(void *, bool), void *irq_context);
bool sdhci_emmc_mmio_read(struct sdhci_emmc_host *, uint32_t offset,
                          unsigned width, uint32_t *value);
bool sdhci_emmc_mmio_write(struct sdhci_emmc_host *, uint32_t offset,
                           unsigned width, uint32_t value);
const char *sdhci_emmc_error_string(enum sdhci_emmc_error);

#endif
