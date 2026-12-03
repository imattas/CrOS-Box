#include "sdhci_emmc.h"

#include <string.h>

/* SDHCI v3.00 / MMC command indices, as named in Linux v6.6 mmc.h. */
enum {
    MMC_GO_IDLE = 0,
    MMC_SEND_OP_COND = 1,
    MMC_ALL_SEND_CID = 2,
    MMC_SET_RELATIVE_ADDR = 3,
    MMC_SELECT_CARD = 7,
    MMC_SEND_EXT_CSD = 8,
    MMC_SEND_CSD = 9,
    MMC_STOP_TRANSMISSION = 12,
    MMC_SEND_STATUS = 13,
    MMC_SET_BLOCKLEN = 16,
    MMC_READ_SINGLE_BLOCK = 17,
    MMC_READ_MULTIPLE_BLOCK = 18,
    MMC_SET_BLOCK_COUNT = 23,
    MMC_WRITE_BLOCK = 24,
    MMC_WRITE_MULTIPLE_BLOCK = 25
};

enum {
    OCR_BUSY = 1u << 31,
    OCR_SECTOR_MODE = 1u << 30,
    OCR_VOLTAGE_MASK = 0x00ffffffu,
    R1_READY_FOR_DATA = 1u << 8,
    R1_STATE_SHIFT = 9,
    R1_ILLEGAL_COMMAND = 1u << 22,
    R1_ADDRESS_ERROR = 1u << 30,
    R1_BLOCK_LEN_ERROR = 1u << 29,
    R1_WP_VIOLATION = 1u << 26
};

static void set_error(struct sdhci_emmc_host *h, enum sdhci_emmc_error e) {
    h->last_error = e;
}

const char *sdhci_emmc_error_string(enum sdhci_emmc_error e) {
    switch (e) {
    case SDHCI_EMMC_OK: return "ok";
    case SDHCI_EMMC_INVALID_ARGUMENT: return "invalid argument";
    case SDHCI_EMMC_UNSUPPORTED_ACCESS: return "unsupported MMIO access";
    case SDHCI_EMMC_UNSUPPORTED_COMMAND: return "unsupported MMC command";
    case SDHCI_EMMC_CARD_ABSENT: return "card absent";
    case SDHCI_EMMC_POWER_OR_CLOCK_OFF: return "host power or clock disabled";
    case SDHCI_EMMC_BAD_CARD_STATE: return "invalid card state for command";
    case SDHCI_EMMC_BAD_COMMAND_FLAGS: return "invalid command flags";
    case SDHCI_EMMC_BAD_TRANSFER_MODE: return "unsupported transfer mode";
    case SDHCI_EMMC_RANGE_ERROR: return "block range outside media";
    case SDHCI_EMMC_BACKEND_ERROR: return "block backend I/O failed";
    case SDHCI_EMMC_READ_ONLY: return "media is read-only";
    case SDHCI_EMMC_DATA_PHASE_ERROR: return "invalid PIO data phase";
    }
    return "unknown error";
}

static bool block_range(const struct sdhci_emmc_host *h, uint32_t lba,
                        uint16_t blocks) {
    uint64_t off;
    if (!h->disk || !blocks || lba > UINT32_MAX - (uint32_t)blocks + 1u)
        return false;
    off = (uint64_t)lba * SDHCI_EMMC_SECTOR_SIZE;
    return off <= h->disk->size &&
           (uint64_t)blocks * SDHCI_EMMC_SECTOR_SIZE <= h->disk->size - off;
}

static uint32_t r1_status(const struct sdhci_emmc_host *h) {
    uint32_t status = (uint32_t)h->card_state << R1_STATE_SHIFT;
    if (h->card_state == SDHCI_EMMC_TRANSFER) status |= R1_READY_FOR_DATA;
    return status;
}

static uint32_t present_state(const struct sdhci_emmc_host *h) {
    uint32_t v = h->present_state &
        (SDHCI_PRESENT_CMD_INHIBIT | SDHCI_PRESENT_DATA_INHIBIT);
    if (h->media_present)
        v |= SDHCI_PRESENT_CARD_PRESENT | SDHCI_PRESENT_CARD_STABLE |
             SDHCI_PRESENT_CARD_LEVEL;
    if (h->data_active) {
        v |= SDHCI_PRESENT_DATA_INHIBIT;
        v |= h->data_read ? SDHCI_PRESENT_DATA_AVAILABLE :
                           SDHCI_PRESENT_SPACE_AVAILABLE;
    }
    return v;
}

static void update_irq(struct sdhci_emmc_host *h) {
    bool level = (h->interrupt_status & h->interrupt_enable &
                  h->signal_enable) != 0;
    if (level != h->irq_asserted) {
        h->irq_asserted = level;
        if (h->irq) h->irq(h->irq_context, level);
    }
}

static void raise_irq(struct sdhci_emmc_host *h, uint32_t bits) {
    h->interrupt_status |= bits;
    update_irq(h);
}

static void update_error_summary(struct sdhci_emmc_host *h) {
    uint32_t detail = h->interrupt_status & 0xffff0000u & ~SDHCI_INT_ERROR;
    if (detail) h->interrupt_status |= SDHCI_INT_ERROR;
    else h->interrupt_status &= ~SDHCI_INT_ERROR;
    update_irq(h);
}

static void raise_transfer_error(struct sdhci_emmc_host *h,
                                 enum sdhci_emmc_error e) {
    set_error(h, e);
    h->interrupt_status |= SDHCI_INT_ERROR | SDHCI_INT_TIMEOUT;
    update_irq(h);
}

static void reset_command(struct sdhci_emmc_host *h) {
    h->command = 0;
    h->argument = 0;
    memset(h->response, 0, sizeof h->response);
    h->present_state &= ~SDHCI_PRESENT_CMD_INHIBIT;
    h->interrupt_status &= ~SDHCI_INT_CMD_MASK;
    update_error_summary(h);
}

static void reset_data(struct sdhci_emmc_host *h) {
    h->data_active = false;
    h->data_read = false;
    h->data_multiblock = false;
    h->data_blocks_remaining = 0;
    h->data_lba = 0;
    h->data_block_offset = 0;
    memset(h->data_block, 0, sizeof h->data_block);
    h->present_state &= ~SDHCI_PRESENT_DATA_INHIBIT;
    h->interrupt_status &= ~SDHCI_INT_DATA_MASK;
    update_error_summary(h);
}

static void reset_host(struct sdhci_emmc_host *h) {
    reset_command(h);
    reset_data(h);
    h->block_size = 0;
    h->block_count = 0;
    h->transfer_mode = 0;
    h->interrupt_status = 0;
    h->interrupt_enable = 0;
    h->signal_enable = 0;
    h->host_control = 0;
    h->power_control = 0;
    h->timeout_control = 0;
    h->clock_control = 0;
    h->clock_stable = false;
    update_irq(h);
}

static bool card_command_ready(struct sdhci_emmc_host *h) {
    if (!h->media_present || !h->disk) {
        set_error(h, SDHCI_EMMC_CARD_ABSENT);
        h->interrupt_status |= SDHCI_INT_ERROR | SDHCI_INT_TIMEOUT;
        update_irq(h);
        return false;
    }
    if ((h->power_control & 0x0fu) != (SDHCI_POWER_ON | SDHCI_POWER_330) ||
        (h->clock_control & (SDHCI_CLOCK_INT_ENABLE |
                             SDHCI_CLOCK_CARD_ENABLE)) !=
                            (SDHCI_CLOCK_INT_ENABLE |
                             SDHCI_CLOCK_CARD_ENABLE) || !h->clock_stable) {
        set_error(h, SDHCI_EMMC_POWER_OR_CLOCK_OFF);
        h->interrupt_status |= SDHCI_INT_ERROR | SDHCI_INT_TIMEOUT;
        update_irq(h);
        return false;
    }
    return true;
}

static void response_short(struct sdhci_emmc_host *h, uint32_t v) {
    memset(h->response, 0, sizeof h->response);
    h->response[0] = v;
}

static void response_long(struct sdhci_emmc_host *h, const uint8_t bytes[16]) {
    for (unsigned i = 0; i < 4; i++)
        h->response[i] = ((uint32_t)bytes[i * 4] << 24) |
                         ((uint32_t)bytes[i * 4 + 1] << 16) |
                         ((uint32_t)bytes[i * 4 + 2] << 8) |
                         (uint32_t)bytes[i * 4 + 3];
}

static bool begin_data(struct sdhci_emmc_host *h, bool read, uint32_t lba,
                       uint16_t blocks, bool multiblock,
                       const uint8_t *fixed_data) {
    if (h->transfer_mode & SDHCI_TRNS_DMA) {
        set_error(h, SDHCI_EMMC_BAD_TRANSFER_MODE);
        return false;
    }
    if (!h->block_size || h->block_size != SDHCI_EMMC_SECTOR_SIZE ||
        !blocks || blocks > SDHCI_EMMC_MAX_BLOCKS ||
        (multiblock && !(h->transfer_mode & SDHCI_TRNS_BLOCK_COUNT)) ||
        ((h->transfer_mode & SDHCI_TRNS_MULTI) != 0) != multiblock ||
        ((h->transfer_mode & SDHCI_TRNS_READ) != 0) != read) {
        set_error(h, SDHCI_EMMC_BAD_TRANSFER_MODE);
        return false;
    }
    if (!fixed_data && !block_range(h, lba, blocks)) {
        set_error(h, SDHCI_EMMC_RANGE_ERROR);
        return false;
    }
    if (!read && (!h->disk || !h->disk->writable)) {
        set_error(h, SDHCI_EMMC_READ_ONLY);
        return false;
    }
    h->data_active = true;
    h->data_read = read;
    h->data_multiblock = multiblock;
    h->data_blocks_remaining = blocks;
    h->data_lba = lba;
    h->data_block_offset = 0;
    if (read) {
        if (fixed_data) memcpy(h->data_block, fixed_data, SDHCI_EMMC_SECTOR_SIZE);
        else if (!disk_backend_read(h->disk,
                    (uint64_t)lba * SDHCI_EMMC_SECTOR_SIZE,
                    h->data_block, SDHCI_EMMC_SECTOR_SIZE)) {
            h->data_active = false;
            set_error(h, SDHCI_EMMC_BACKEND_ERROR);
            return false;
        }
        raise_irq(h, SDHCI_INT_DATA_AVAIL);
    } else {
        memset(h->data_block, 0, sizeof h->data_block);
        raise_irq(h, SDHCI_INT_SPACE_AVAIL);
    }
    return true;
}

static bool next_data_block(struct sdhci_emmc_host *h) {
    if (h->data_blocks_remaining) h->data_blocks_remaining--;
    if (!h->data_blocks_remaining) {
        h->data_active = false;
        h->interrupt_status |= SDHCI_INT_DATA_END;
        update_irq(h);
        return true;
    }
    h->data_lba++;
    h->data_block_offset = 0;
    if (h->data_read) {
        if (!disk_backend_read(h->disk,
                (uint64_t)h->data_lba * SDHCI_EMMC_SECTOR_SIZE,
                h->data_block, SDHCI_EMMC_SECTOR_SIZE)) {
            raise_transfer_error(h, SDHCI_EMMC_BACKEND_ERROR);
            h->data_active = false;
            return false;
        }
        raise_irq(h, SDHCI_INT_DATA_AVAIL);
    } else {
        memset(h->data_block, 0, sizeof h->data_block);
        raise_irq(h, SDHCI_INT_SPACE_AVAIL);
    }
    return true;
}

static uint32_t card_state_response(struct sdhci_emmc_host *h) {
    return r1_status(h);
}

static bool command_is_data(uint8_t index) {
    return index == MMC_SEND_EXT_CSD || index == MMC_READ_SINGLE_BLOCK ||
           index == MMC_READ_MULTIPLE_BLOCK || index == MMC_WRITE_BLOCK ||
           index == MMC_WRITE_MULTIPLE_BLOCK;
}

static bool issue_command(struct sdhci_emmc_host *h) {
    uint8_t index = (uint8_t)((h->command >> 8) & 0x3fu);
    uint8_t resp = (uint8_t)(h->command & 3u);
    uint8_t flags = (uint8_t)h->command;
    bool data = (h->command & SDHCI_CMD_DATA) != 0;
    bool expects_data = command_is_data(index);
    bool has_response = index != MMC_GO_IDLE;
    bool expects_crc = has_response && index != MMC_SEND_OP_COND;
    bool expects_index = expects_crc && resp != SDHCI_CMD_RESP_LONG;
    h->last_error = SDHCI_EMMC_OK;

    if ((h->host_control & SDHCI_HOST_CTRL_DMA_MASK) != 0) {
        set_error(h, SDHCI_EMMC_BAD_TRANSFER_MODE);
        return false;
    }
    if (data != expects_data || (has_response && resp == SDHCI_CMD_RESP_NONE) ||
        (!has_response && resp != SDHCI_CMD_RESP_NONE) ||
        (expects_data && resp != SDHCI_CMD_RESP_SHORT) ||
        ((flags & SDHCI_CMD_CRC) != 0) != expects_crc ||
        ((flags & SDHCI_CMD_INDEX_CHECK) != 0) != expects_index ||
        (flags & 0xc0u) != 0) {
        set_error(h, SDHCI_EMMC_BAD_COMMAND_FLAGS);
        return false;
    }
    if (index != MMC_GO_IDLE && !card_command_ready(h)) return true;

    switch (index) {
    case MMC_GO_IDLE:
        h->card_state = SDHCI_EMMC_IDLE;
        h->op_cond_attempts = 0;
        h->rca = 0;
        reset_data(h);
        memset(h->response, 0, sizeof h->response);
        break;
    case MMC_SEND_OP_COND: {
        if (h->card_state != SDHCI_EMMC_IDLE &&
            h->card_state != SDHCI_EMMC_READY) {
            set_error(h, SDHCI_EMMC_BAD_CARD_STATE);
            return false;
        }
        if (!(h->argument & h->ocr & OCR_VOLTAGE_MASK)) {
            response_short(h, h->ocr & OCR_VOLTAGE_MASK);
            break;
        }
        if (h->op_cond_attempts < UINT8_MAX) h->op_cond_attempts++;
        uint32_t ocr = h->ocr & ~OCR_BUSY;
        if (h->op_cond_attempts >= h->ready_after_op_cond) {
            ocr |= OCR_BUSY;
            h->card_state = SDHCI_EMMC_READY;
        }
        response_short(h, ocr);
        break;
    }
    case MMC_ALL_SEND_CID:
        if (h->card_state != SDHCI_EMMC_READY) {
            set_error(h, SDHCI_EMMC_BAD_CARD_STATE);
            return false;
        }
        h->card_state = SDHCI_EMMC_IDENT;
        response_long(h, h->cid);
        break;
    case MMC_SET_RELATIVE_ADDR: {
        uint16_t rca = (uint16_t)(h->argument >> 16);
        if (h->card_state != SDHCI_EMMC_IDENT || !rca) {
            set_error(h, SDHCI_EMMC_BAD_CARD_STATE);
            return false;
        }
        h->rca = rca;
        h->card_state = SDHCI_EMMC_STANDBY;
        response_short(h, card_state_response(h));
        break;
    }
    case MMC_SEND_CSD:
        if (h->card_state != SDHCI_EMMC_STANDBY ||
            (uint16_t)(h->argument >> 16) != h->rca) {
            set_error(h, SDHCI_EMMC_BAD_CARD_STATE);
            return false;
        }
        response_long(h, h->csd);
        break;
    case MMC_SELECT_CARD:
        if (h->card_state == SDHCI_EMMC_STANDBY &&
            (uint16_t)(h->argument >> 16) == h->rca)
            h->card_state = SDHCI_EMMC_TRANSFER;
        else if (h->card_state == SDHCI_EMMC_TRANSFER &&
                 (uint16_t)(h->argument >> 16) == 0)
            h->card_state = SDHCI_EMMC_STANDBY;
        else {
            set_error(h, SDHCI_EMMC_BAD_CARD_STATE);
            return false;
        }
        response_short(h, card_state_response(h));
        break;
    case MMC_SEND_EXT_CSD:
        if (h->card_state != SDHCI_EMMC_TRANSFER || h->block_count != 1 ||
            h->block_size != SDHCI_EMMC_SECTOR_SIZE ||
            !(h->transfer_mode & SDHCI_TRNS_READ) ||
            (h->transfer_mode & SDHCI_TRNS_MULTI)) {
            set_error(h, SDHCI_EMMC_BAD_TRANSFER_MODE);
            return false;
        }
        response_short(h, card_state_response(h));
        if (!begin_data(h, true, 0, 1, false, h->ext_csd)) {
            memset(h->response, 0, sizeof h->response);
            return false;
        }
        break;
    case MMC_SEND_STATUS:
        if ((h->card_state != SDHCI_EMMC_STANDBY &&
             h->card_state != SDHCI_EMMC_TRANSFER) ||
            (uint16_t)(h->argument >> 16) != h->rca) {
            set_error(h, SDHCI_EMMC_BAD_CARD_STATE);
            return false;
        }
        response_short(h, card_state_response(h));
        break;
    case MMC_SET_BLOCKLEN:
        if (h->card_state != SDHCI_EMMC_TRANSFER) {
            set_error(h, SDHCI_EMMC_BAD_CARD_STATE);
            return false;
        }
        if (h->argument != SDHCI_EMMC_SECTOR_SIZE) {
            response_short(h, card_state_response(h) | R1_BLOCK_LEN_ERROR);
            break;
        }
        response_short(h, card_state_response(h));
        break;
    case MMC_SET_BLOCK_COUNT:
        if (h->card_state != SDHCI_EMMC_TRANSFER || !h->argument ||
            h->argument > SDHCI_EMMC_MAX_BLOCKS) {
            set_error(h, SDHCI_EMMC_BAD_CARD_STATE);
            return false;
        }
        h->block_count = (uint16_t)h->argument;
        response_short(h, card_state_response(h));
        break;
    case MMC_READ_SINGLE_BLOCK:
    case MMC_READ_MULTIPLE_BLOCK:
    case MMC_WRITE_BLOCK:
    case MMC_WRITE_MULTIPLE_BLOCK: {
        bool read = index == MMC_READ_SINGLE_BLOCK ||
                    index == MMC_READ_MULTIPLE_BLOCK;
        bool multi = index == MMC_READ_MULTIPLE_BLOCK ||
                     index == MMC_WRITE_MULTIPLE_BLOCK;
        uint16_t blocks = multi ? h->block_count : 1;
        if (h->card_state != SDHCI_EMMC_TRANSFER || h->block_size != 512 ||
            ((h->transfer_mode & SDHCI_TRNS_MULTI) != 0) != multi ||
            ((h->transfer_mode & SDHCI_TRNS_READ) != 0) != read ||
            (multi && (!(h->transfer_mode & SDHCI_TRNS_BLOCK_COUNT) ||
                       blocks < 2))) {
            set_error(h, SDHCI_EMMC_BAD_TRANSFER_MODE);
            return false;
        }
        if ((h->ocr & OCR_SECTOR_MODE) == 0) {
            set_error(h, SDHCI_EMMC_BAD_TRANSFER_MODE);
            return false;
        }
        if (!read && (!h->disk->writable)) {
            response_short(h, card_state_response(h) | R1_WP_VIOLATION);
            set_error(h, SDHCI_EMMC_READ_ONLY);
            raise_transfer_error(h, SDHCI_EMMC_READ_ONLY);
            return true;
        }
        if (!block_range(h, h->argument, blocks)) {
            response_short(h, card_state_response(h) | R1_ADDRESS_ERROR);
            set_error(h, SDHCI_EMMC_RANGE_ERROR);
            raise_transfer_error(h, SDHCI_EMMC_RANGE_ERROR);
            return true;
        }
        response_short(h, card_state_response(h));
        if (!begin_data(h, read, h->argument, blocks, multi, NULL)) {
            memset(h->response, 0, sizeof h->response);
            return false;
        }
        break;
    }
    case MMC_STOP_TRANSMISSION:
        if (!h->data_active && h->card_state != SDHCI_EMMC_TRANSFER) {
            set_error(h, SDHCI_EMMC_BAD_CARD_STATE);
            return false;
        }
        if (h->data_active) reset_data(h);
        response_short(h, card_state_response(h));
        break;
    default:
        set_error(h, SDHCI_EMMC_UNSUPPORTED_COMMAND);
        return false;
    }
    raise_irq(h, SDHCI_INT_RESPONSE);
    return true;
}

bool sdhci_emmc_init(struct sdhci_emmc_host *h,
                     const struct sdhci_emmc_config *cfg,
                     void (*irq)(void *, bool), void *irq_context) {
    if (!h || !cfg || !cfg->base_clock_mhz || !cfg->ready_after_op_cond ||
        (cfg->media_present && (!cfg->disk || cfg->disk->fd < 0 ||
        !cfg->disk->size ||
        (cfg->disk->size % SDHCI_EMMC_SECTOR_SIZE) != 0 ||
        !(cfg->ocr & OCR_SECTOR_MODE))))
        return false;
    memset(h, 0, sizeof *h);
    h->disk = cfg->disk;
    h->media_present = cfg->media_present;
    h->card_read_only = cfg->disk ? !cfg->disk->writable : false;
    memcpy(h->cid, cfg->cid, sizeof h->cid);
    memcpy(h->csd, cfg->csd, sizeof h->csd);
    memcpy(h->ext_csd, cfg->ext_csd, sizeof h->ext_csd);
    h->ocr = cfg->ocr & ~OCR_BUSY;
    h->rca = 0;
    h->base_clock_mhz = cfg->base_clock_mhz;
    h->ready_after_op_cond = cfg->ready_after_op_cond;
    h->card_state = SDHCI_EMMC_IDLE;
    h->irq = irq;
    h->irq_context = irq_context;
    h->capabilities = ((uint32_t)cfg->base_clock_mhz << 8) |
                      (1u << 24); /* 3.3 V only, PIO only, 512-byte block */
    h->block_size = 0;
    h->last_error = SDHCI_EMMC_OK;
    return true;
}

static bool valid_width(unsigned width) {
    return width == 1 || width == 2 || width == 4;
}

static bool reg_read_value(struct sdhci_emmc_host *h, uint32_t off,
                           unsigned width, uint32_t *v) {
    if (off == SDHCI_REG_BUFFER) {
        if (width != 1 && width != 2 && width != 4) {
            set_error(h, SDHCI_EMMC_UNSUPPORTED_ACCESS);
            return false;
        }
        if (!h->data_active || !h->data_read ||
            h->data_block_offset + width > SDHCI_EMMC_SECTOR_SIZE) {
            set_error(h, SDHCI_EMMC_DATA_PHASE_ERROR);
            return false;
        }
        uint32_t x = 0;
        for (unsigned i = 0; i < width; i++)
            x |= (uint32_t)h->data_block[h->data_block_offset + i] << (i * 8);
        h->data_block_offset = (uint16_t)(h->data_block_offset + width);
        if (h->data_block_offset == SDHCI_EMMC_SECTOR_SIZE)
            (void)next_data_block(h);
        *v = x;
        return h->last_error != SDHCI_EMMC_BACKEND_ERROR;
    }
    if (off >= SDHCI_REG_RESPONSE0 && off <= SDHCI_REG_RESPONSE0 + 12 &&
        width == 4 && ((off - SDHCI_REG_RESPONSE0) % 4) == 0) {
        *v = h->response[(off - SDHCI_REG_RESPONSE0) / 4];
        return true;
    }
    if (off == SDHCI_REG_BLOCK_SIZE && width == 2) { *v = h->block_size; return true; }
    if (off == SDHCI_REG_BLOCK_COUNT && width == 2) { *v = h->block_count; return true; }
    if (off == SDHCI_REG_ARGUMENT && width == 4) { *v = h->argument; return true; }
    if (off == SDHCI_REG_TRANSFER_MODE && width == 2) { *v = h->transfer_mode; return true; }
    if (off == SDHCI_REG_COMMAND && width == 2) { *v = h->command; return true; }
    if (off == SDHCI_REG_PRESENT_STATE && width == 4) { *v = present_state(h); return true; }
    if (off == SDHCI_REG_HOST_CONTROL && width == 1) { *v = h->host_control; return true; }
    if (off == SDHCI_REG_POWER_CONTROL && width == 1) { *v = h->power_control; return true; }
    if (off == SDHCI_REG_CLOCK_CONTROL && width == 2) { *v = h->clock_control; return true; }
    if (off == SDHCI_REG_TIMEOUT_CONTROL && width == 1) { *v = h->timeout_control; return true; }
    if (off == SDHCI_REG_SOFTWARE_RESET && width == 1) { *v = 0; return true; }
    if (off == SDHCI_REG_INT_STATUS && width == 4) { *v = h->interrupt_status; return true; }
    if (off == SDHCI_REG_INT_ENABLE && width == 4) { *v = h->interrupt_enable; return true; }
    if (off == SDHCI_REG_SIGNAL_ENABLE && width == 4) { *v = h->signal_enable; return true; }
    if (off == SDHCI_REG_CAPABILITIES && width == 4) { *v = h->capabilities; return true; }
    if (off == SDHCI_REG_CAPABILITIES_1 && width == 4) { *v = 0; return true; }
    if (off == SDHCI_REG_HOST_VERSION && width == 2) { *v = 0x0002; return true; }
    set_error(h, SDHCI_EMMC_UNSUPPORTED_ACCESS);
    return false;
}

bool sdhci_emmc_mmio_read(struct sdhci_emmc_host *h, uint32_t off,
                          unsigned width, uint32_t *value) {
    if (!h || !value || !valid_width(width) || off > SDHCI_EMMC_REGS_SIZE ||
        width > SDHCI_EMMC_REGS_SIZE - off) {
        if (h) set_error(h, SDHCI_EMMC_INVALID_ARGUMENT);
        return false;
    }
    h->last_error = SDHCI_EMMC_OK;
    return reg_read_value(h, off, width, value);
}

static bool reg_write_value(struct sdhci_emmc_host *h, uint32_t off,
                            unsigned width, uint32_t v) {
    if (off == SDHCI_REG_BUFFER) {
        if (width != 1 && width != 2 && width != 4) {
            set_error(h, SDHCI_EMMC_UNSUPPORTED_ACCESS);
            return false;
        }
        if (!h->data_active || h->data_read ||
            h->data_block_offset + width > SDHCI_EMMC_SECTOR_SIZE) {
            set_error(h, SDHCI_EMMC_DATA_PHASE_ERROR);
            return false;
        }
        for (unsigned i = 0; i < width; i++)
            h->data_block[h->data_block_offset + i] = (uint8_t)(v >> (i * 8));
        h->data_block_offset = (uint16_t)(h->data_block_offset + width);
        if (h->data_block_offset == SDHCI_EMMC_SECTOR_SIZE) {
            if (!disk_backend_write(h->disk,
                    (uint64_t)h->data_lba * SDHCI_EMMC_SECTOR_SIZE,
                    h->data_block, SDHCI_EMMC_SECTOR_SIZE)) {
                raise_transfer_error(h, SDHCI_EMMC_BACKEND_ERROR);
                h->data_active = false;
                return false;
            }
            if (!next_data_block(h)) return false;
        }
        return true;
    }
    if (off == SDHCI_REG_BLOCK_SIZE && width == 2) {
        uint16_t size = (uint16_t)(v & 0x0fffu);
        if (size != 0 && size != SDHCI_EMMC_SECTOR_SIZE) {
            set_error(h, SDHCI_EMMC_BAD_TRANSFER_MODE);
            return false;
        }
        h->block_size = size;
        return true;
    }
    if (off == SDHCI_REG_BLOCK_COUNT && width == 2) {
        h->block_count = (uint16_t)v;
        return true;
    }
    if (off == SDHCI_REG_ARGUMENT && width == 4) { h->argument = v; return true; }
    if (off == SDHCI_REG_TRANSFER_MODE && width == 2) {
        const uint32_t unsupported = SDHCI_TRNS_DMA | SDHCI_TRNS_AUTO_CMD12 |
                                     SDHCI_TRNS_AUTO_CMD23 | 0xffc0u;
        if (v & unsupported) { set_error(h, SDHCI_EMMC_BAD_TRANSFER_MODE); return false; }
        h->transfer_mode = (uint16_t)v;
        return true;
    }
    if (off == SDHCI_REG_COMMAND && width == 2) {
        h->command = (uint16_t)v;
        h->present_state |= SDHCI_PRESENT_CMD_INHIBIT;
        bool ok = issue_command(h);
        h->present_state &= ~SDHCI_PRESENT_CMD_INHIBIT;
        return ok;
    }
    if (off == SDHCI_REG_HOST_CONTROL && width == 1) {
        if (v & SDHCI_HOST_CTRL_DMA_MASK) {
            set_error(h, SDHCI_EMMC_BAD_TRANSFER_MODE);
            return false;
        }
        h->host_control = (uint8_t)v;
        return true;
    }
    if (off == SDHCI_REG_POWER_CONTROL && width == 1) {
        h->power_control = (uint8_t)(v & 0x0fu);
        return true;
    }
    if (off == SDHCI_REG_CLOCK_CONTROL && width == 2) {
        h->clock_control = (uint16_t)(v & 0x3fffu);
        h->clock_stable = (h->clock_control & SDHCI_CLOCK_INT_ENABLE) != 0;
        if (h->clock_stable) h->clock_control |= SDHCI_CLOCK_INT_STABLE;
        else h->clock_control &= (uint16_t)~SDHCI_CLOCK_INT_STABLE;
        return true;
    }
    if (off == SDHCI_REG_TIMEOUT_CONTROL && width == 1) {
        h->timeout_control = (uint8_t)v;
        return true;
    }
    if (off == SDHCI_REG_SOFTWARE_RESET && width == 1) {
        if (v & ~(SDHCI_RESET_ALL | SDHCI_RESET_CMD | SDHCI_RESET_DATA)) {
            set_error(h, SDHCI_EMMC_UNSUPPORTED_ACCESS);
            return false;
        }
        if (v & SDHCI_RESET_ALL) reset_host(h);
        else {
            if (v & SDHCI_RESET_CMD) reset_command(h);
            if (v & SDHCI_RESET_DATA) reset_data(h);
        }
        return true;
    }
    if (off == SDHCI_REG_INT_STATUS && width == 4) {
        h->interrupt_status &= ~v;
        update_error_summary(h);
        return true;
    }
    if (off == SDHCI_REG_INT_ENABLE && width == 4) {
        h->interrupt_enable = v;
        update_irq(h);
        return true;
    }
    if (off == SDHCI_REG_SIGNAL_ENABLE && width == 4) {
        h->signal_enable = v;
        update_irq(h);
        return true;
    }
    set_error(h, SDHCI_EMMC_UNSUPPORTED_ACCESS);
    return false;
}

bool sdhci_emmc_mmio_write(struct sdhci_emmc_host *h, uint32_t off,
                           unsigned width, uint32_t value) {
    if (!h || !valid_width(width) || off > SDHCI_EMMC_REGS_SIZE ||
        width > SDHCI_EMMC_REGS_SIZE - off) {
        if (h) set_error(h, SDHCI_EMMC_INVALID_ARGUMENT);
        return false;
    }
    h->last_error = SDHCI_EMMC_OK;
    return reg_write_value(h, off, width, value);
}
