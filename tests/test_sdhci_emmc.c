#define _CRT_SECURE_NO_WARNINGS
#include "../devices/sdhci/sdhci_emmc.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

struct fixture {
    FILE *file;
    struct disk_backend disk;
    struct sdhci_emmc_host host;
    uint8_t cid[16], csd[16], ext_csd[512];
    bool irq;
    unsigned irq_edges;
};

static int file_descriptor(FILE *f) {
#ifdef _WIN32
    return _fileno(f);
#else
    return fileno(f);
#endif
}

static void irq_cb(void *context, bool level) {
    struct fixture *f = context;
    if (f->irq != level) f->irq_edges++;
    f->irq = level;
}

static void wr(struct sdhci_emmc_host *h, uint32_t off,
               unsigned width, uint32_t value) {
    assert(sdhci_emmc_mmio_write(h, off, width, value));
}

static uint32_t rd(struct sdhci_emmc_host *h, uint32_t off, unsigned width) {
    uint32_t v = 0;
    assert(sdhci_emmc_mmio_read(h, off, width, &v));
    return v;
}

static bool try_command(struct sdhci_emmc_host *h, unsigned index,
                        uint8_t response, bool data, uint32_t argument,
                        uint16_t transfer_mode, uint16_t blocks) {
    wr(h, SDHCI_REG_ARGUMENT, 4, argument);
    wr(h, SDHCI_REG_BLOCK_COUNT, 2, blocks);
    wr(h, SDHCI_REG_TRANSFER_MODE, 2, transfer_mode);
    uint16_t command = (uint16_t)((index << 8) | response |
        (data ? SDHCI_CMD_DATA : 0));
    if (response != SDHCI_CMD_RESP_NONE && index != 1)
        command |= SDHCI_CMD_CRC;
    if (response != SDHCI_CMD_RESP_NONE && index != 1 &&
        response != SDHCI_CMD_RESP_LONG)
        command |= SDHCI_CMD_INDEX_CHECK;
    return sdhci_emmc_mmio_write(h, SDHCI_REG_COMMAND, 2, command);
}

static void command(struct sdhci_emmc_host *h, unsigned index,
                    uint8_t response, bool data, uint32_t argument,
                    uint16_t transfer_mode, uint16_t blocks) {
    assert(try_command(h, index, response, data, argument, transfer_mode, blocks));
}

static void setup_card(struct fixture *f, bool present, bool writable) {
    memset(f, 0, sizeof *f);
    f->file = tmpfile();
    assert(f->file);
    for (unsigned i = 0; i < 4 * SDHCI_EMMC_SECTOR_SIZE; i++)
        assert(fputc((int)(i & 0xffu), f->file) != EOF);
    assert(fflush(f->file) == 0);
    f->disk = (struct disk_backend){file_descriptor(f->file),
                                    4 * SDHCI_EMMC_SECTOR_SIZE, writable};
    for (unsigned i = 0; i < sizeof f->cid; i++) f->cid[i] = (uint8_t)(0xa0 + i);
    for (unsigned i = 0; i < sizeof f->csd; i++) f->csd[i] = (uint8_t)(0x30 + i);
    for (unsigned i = 0; i < sizeof f->ext_csd; i++) f->ext_csd[i] = (uint8_t)(i ^ 0x5a);

    struct sdhci_emmc_config cfg = {0};
    cfg.disk = &f->disk;
    cfg.media_present = present;
    memcpy(cfg.cid, f->cid, sizeof f->cid);
    memcpy(cfg.csd, f->csd, sizeof f->csd);
    memcpy(cfg.ext_csd, f->ext_csd, sizeof f->ext_csd);
    cfg.ocr = (1u << 30) | 0x00ff8000u;
    cfg.base_clock_mhz = 50;
    cfg.ready_after_op_cond = 2;
    assert(sdhci_emmc_init(&f->host, &cfg, irq_cb, f));
    wr(&f->host, SDHCI_REG_POWER_CONTROL, 1, SDHCI_POWER_ON | SDHCI_POWER_330);
    wr(&f->host, SDHCI_REG_CLOCK_CONTROL, 2,
       SDHCI_CLOCK_INT_ENABLE | SDHCI_CLOCK_CARD_ENABLE);
    wr(&f->host, SDHCI_REG_INT_ENABLE, 4,
       SDHCI_INT_RESPONSE | SDHCI_INT_DATA_END | SDHCI_INT_DATA_AVAIL |
       SDHCI_INT_SPACE_AVAIL | SDHCI_INT_ERROR | SDHCI_INT_TIMEOUT);
    wr(&f->host, SDHCI_REG_SIGNAL_ENABLE, 4,
       SDHCI_INT_RESPONSE | SDHCI_INT_DATA_END | SDHCI_INT_DATA_AVAIL |
       SDHCI_INT_SPACE_AVAIL | SDHCI_INT_ERROR | SDHCI_INT_TIMEOUT);
}

static void teardown(struct fixture *f) {
    fclose(f->file);
}

static void init_card(struct sdhci_emmc_host *h) {
    command(h, 0, SDHCI_CMD_RESP_NONE, false, 0, 0, 0);
    command(h, 1, SDHCI_CMD_RESP_SHORT, false, 0x00ff8000u,
            0, 0);
    assert((rd(h, SDHCI_REG_RESPONSE0, 4) & (1u << 31)) == 0);
    command(h, 1, SDHCI_CMD_RESP_SHORT, false, 0x00ff8000u,
            0, 0);
    assert(rd(h, SDHCI_REG_RESPONSE0, 4) & (1u << 31));
    command(h, 2, SDHCI_CMD_RESP_LONG, false, 0, 0, 0);
    for (unsigned i = 0; i < 4; i++) {
        uint32_t expected = ((uint32_t)0xa0 + i * 4) << 24 |
                            ((uint32_t)0xa1 + i * 4) << 16 |
                            ((uint32_t)0xa2 + i * 4) << 8 |
                            ((uint32_t)0xa3 + i * 4);
        assert(rd(h, SDHCI_REG_RESPONSE0 + i * 4, 4) == expected);
    }
    command(h, 3, SDHCI_CMD_RESP_SHORT, false, 1u << 16, 0, 0);
    command(h, 9, SDHCI_CMD_RESP_LONG, false, 1u << 16, 0, 0);
    assert(rd(h, SDHCI_REG_RESPONSE0, 4) == 0x30313233u);
    command(h, 7, SDHCI_CMD_RESP_SHORT_BUSY, false, 1u << 16, 0, 0);
    assert(((rd(h, SDHCI_REG_RESPONSE0, 4) >> 9) & 0xfu) == SDHCI_EMMC_TRANSFER);
    command(h, 13, SDHCI_CMD_RESP_SHORT, false, 1u << 16, 0, 0);
    command(h, 16, SDHCI_CMD_RESP_SHORT, false, 512, 0, 0);
    wr(h, SDHCI_REG_BLOCK_SIZE, 2, 512);
}

static void test_init_and_ext_csd(void) {
    struct fixture f;
    setup_card(&f, true, true);
    assert(rd(&f.host, SDHCI_REG_HOST_VERSION, 2) == 2);
    assert((rd(&f.host, SDHCI_REG_CAPABILITIES, 4) & (1u << 24)) != 0);
    assert(rd(&f.host, SDHCI_REG_CAPABILITIES_1, 4) == 0);
    assert((rd(&f.host, SDHCI_REG_PRESENT_STATE, 4) &
            (SDHCI_PRESENT_CARD_PRESENT | SDHCI_PRESENT_CARD_STABLE |
             SDHCI_PRESENT_CARD_LEVEL)) ==
           (SDHCI_PRESENT_CARD_PRESENT | SDHCI_PRESENT_CARD_STABLE |
            SDHCI_PRESENT_CARD_LEVEL));
    init_card(&f.host);
    command(&f.host, 8, SDHCI_CMD_RESP_SHORT, true, 0,
            SDHCI_TRNS_READ, 1);
    for (unsigned i = 0; i < 512; i += 4)
        assert(rd(&f.host, SDHCI_REG_BUFFER, 4) ==
               ((uint32_t)f.ext_csd[i] | ((uint32_t)f.ext_csd[i + 1] << 8) |
                ((uint32_t)f.ext_csd[i + 2] << 16) |
                ((uint32_t)f.ext_csd[i + 3] << 24)));
    assert(rd(&f.host, SDHCI_REG_INT_STATUS, 4) & SDHCI_INT_DATA_END);
    assert(!(rd(&f.host, SDHCI_REG_PRESENT_STATE, 4) & SDHCI_PRESENT_DATA_INHIBIT));
    teardown(&f);
}

static void test_single_and_multiblock_reads(void) {
    struct fixture f;
    uint8_t result[2 * SDHCI_EMMC_SECTOR_SIZE];
    setup_card(&f, true, true);
    init_card(&f.host);
    command(&f.host, 17, SDHCI_CMD_RESP_SHORT, true, 1, SDHCI_TRNS_READ, 1);
    assert((rd(&f.host, SDHCI_REG_INT_STATUS, 4) & SDHCI_INT_DATA_AVAIL) != 0);
    assert(f.irq);
    for (unsigned i = 0; i < 512; i += 4) {
        uint32_t word = rd(&f.host, SDHCI_REG_BUFFER, 4);
        memcpy(result + i, &word, sizeof word);
    }
    for (unsigned i = 0; i < 512; i++) assert(result[i] == (uint8_t)((512 + i) & 0xffu));
    assert(rd(&f.host, SDHCI_REG_INT_STATUS, 4) & SDHCI_INT_DATA_END);
    wr(&f.host, SDHCI_REG_INT_STATUS, 4, 0xffffffffu);
    assert(!f.irq);

    command(&f.host, 23, SDHCI_CMD_RESP_SHORT, false, 2, 0, 2);
    command(&f.host, 18, SDHCI_CMD_RESP_SHORT, true, 2,
            SDHCI_TRNS_READ | SDHCI_TRNS_MULTI | SDHCI_TRNS_BLOCK_COUNT, 2);
    for (unsigned i = 0; i < sizeof result; i += 4) {
        uint32_t word = rd(&f.host, SDHCI_REG_BUFFER, 4);
        memcpy(result + i, &word, sizeof word);
    }
    for (unsigned i = 0; i < sizeof result; i++)
        assert(result[i] == (uint8_t)((1024 + i) & 0xffu));
    teardown(&f);
}

static void test_single_and_multiblock_writes(void) {
    struct fixture f;
    uint8_t expected[2 * SDHCI_EMMC_SECTOR_SIZE];
    setup_card(&f, true, true);
    init_card(&f.host);
    command(&f.host, 24, SDHCI_CMD_RESP_SHORT, true, 0, 0, 1);
    for (unsigned i = 0; i < 512; i += 4) wr(&f.host, SDHCI_REG_BUFFER, 4, 0x44332211u);
    assert(rd(&f.host, SDHCI_REG_INT_STATUS, 4) & SDHCI_INT_DATA_END);

    command(&f.host, 23, SDHCI_CMD_RESP_SHORT, false, 2, 0, 2);
    command(&f.host, 25, SDHCI_CMD_RESP_SHORT, true, 1,
            SDHCI_TRNS_MULTI | SDHCI_TRNS_BLOCK_COUNT, 2);
    for (unsigned i = 0; i < sizeof expected; i += 4) {
        uint32_t word = (uint32_t)(i / 4);
        memcpy(expected + i, &word, sizeof word);
        wr(&f.host, SDHCI_REG_BUFFER, 4, word);
    }
    assert(rd(&f.host, SDHCI_REG_INT_STATUS, 4) & SDHCI_INT_DATA_END);
    assert(fflush(f.file) == 0);
    assert(fseek(f.file, 0, SEEK_SET) == 0);
    uint8_t actual[3 * SDHCI_EMMC_SECTOR_SIZE];
    assert(fread(actual, 1, sizeof actual, f.file) == sizeof actual);
    static const uint8_t single_pattern[4] = {0x11, 0x22, 0x33, 0x44};
    for (unsigned i = 0; i < 512; i++)
        assert(actual[i] == single_pattern[i % sizeof single_pattern]);
    assert(memcmp(actual + 512, expected, sizeof expected) == 0);
    teardown(&f);
}

static void test_failures_reset_and_irq_masking(void) {
    struct fixture f;
    setup_card(&f, false, true);
    assert((rd(&f.host, SDHCI_REG_PRESENT_STATE, 4) & SDHCI_PRESENT_CARD_PRESENT) == 0);
    command(&f.host, 1, SDHCI_CMD_RESP_SHORT, false, 0x00ff8000u, 0, 0);
    assert(f.host.last_error == SDHCI_EMMC_CARD_ABSENT);
    assert((rd(&f.host, SDHCI_REG_INT_STATUS, 4) &
            (SDHCI_INT_ERROR | SDHCI_INT_TIMEOUT)) ==
           (SDHCI_INT_ERROR | SDHCI_INT_TIMEOUT));
    assert(rd(&f.host, SDHCI_REG_RESPONSE0, 4) == 0);
    assert(f.irq); /* Error summary is enabled; no response-complete IRQ is set. */
    wr(&f.host, SDHCI_REG_INT_STATUS, 4, 0xffffffffu);
    assert(rd(&f.host, SDHCI_REG_INT_STATUS, 4) == 0);
    assert(!f.irq);

    struct sdhci_emmc_config invalid = {0};
    assert(!sdhci_emmc_init(&f.host, &invalid, NULL, NULL));

    setup_card(&f, true, false);
    init_card(&f.host);
    assert(try_command(&f.host, 24, SDHCI_CMD_RESP_SHORT, true, 0, 0, 1));
    assert(f.host.last_error == SDHCI_EMMC_READ_ONLY);
    assert(rd(&f.host, SDHCI_REG_RESPONSE0, 4) & (1u << 26));
    assert(rd(&f.host, SDHCI_REG_INT_STATUS, 4) & SDHCI_INT_ERROR);
    assert(!(rd(&f.host, SDHCI_REG_PRESENT_STATE, 4) & SDHCI_PRESENT_SPACE_AVAILABLE));
    assert(!try_command(&f.host, 63, SDHCI_CMD_RESP_SHORT, false, 0, 0, 0));
    assert(f.host.last_error == SDHCI_EMMC_UNSUPPORTED_COMMAND);
    assert(!sdhci_emmc_mmio_read(&f.host, 0xf0, 4, &(uint32_t){0}));
    assert(f.host.last_error == SDHCI_EMMC_UNSUPPORTED_ACCESS);
    assert(!sdhci_emmc_mmio_write(&f.host, SDHCI_REG_HOST_CONTROL, 1, 0x10));
    assert(f.host.last_error == SDHCI_EMMC_BAD_TRANSFER_MODE);

    wr(&f.host, SDHCI_REG_SOFTWARE_RESET, 1, SDHCI_RESET_ALL);
    assert(rd(&f.host, SDHCI_REG_SOFTWARE_RESET, 1) == 0);
    assert(rd(&f.host, SDHCI_REG_INT_STATUS, 4) == 0);
    assert(rd(&f.host, SDHCI_REG_PRESENT_STATE, 4) & SDHCI_PRESENT_CARD_PRESENT);
    assert(f.host.card_state == SDHCI_EMMC_TRANSFER); /* host reset does not reset card */
    teardown(&f);
}

static void test_irq_enable_and_acknowledgement(void) {
    struct fixture f;
    setup_card(&f, true, true);
    wr(&f.host, SDHCI_REG_SIGNAL_ENABLE, 4, 0);
    command(&f.host, 0, SDHCI_CMD_RESP_NONE, false, 0, 0, 0);
    assert(rd(&f.host, SDHCI_REG_INT_STATUS, 4) & SDHCI_INT_RESPONSE);
    assert(!f.irq);
    wr(&f.host, SDHCI_REG_SIGNAL_ENABLE, 4, SDHCI_INT_RESPONSE);
    assert(f.irq);
    wr(&f.host, SDHCI_REG_INT_STATUS, 4, SDHCI_INT_RESPONSE);
    assert(!f.irq);
    teardown(&f);
}

static void test_partial_resets_recompute_error_summary(void) {
    struct fixture f;
    const uint32_t unhandled_error_detail = 1u << 25; /* SDHCI ADMA error. */
    setup_card(&f, true, true);
    f.host.interrupt_status = SDHCI_INT_ERROR | SDHCI_INT_TIMEOUT |
                              unhandled_error_detail;
    wr(&f.host, SDHCI_REG_SOFTWARE_RESET, 1, SDHCI_RESET_CMD);
    uint32_t status = rd(&f.host, SDHCI_REG_INT_STATUS, 4);
    assert((status & SDHCI_INT_TIMEOUT) == 0);
    assert((status & (SDHCI_INT_ERROR | unhandled_error_detail)) ==
           (SDHCI_INT_ERROR | unhandled_error_detail));
    assert(f.irq);

    wr(&f.host, SDHCI_REG_SOFTWARE_RESET, 1, SDHCI_RESET_DATA);
    status = rd(&f.host, SDHCI_REG_INT_STATUS, 4);
    assert((status & (SDHCI_INT_ERROR | unhandled_error_detail)) ==
           (SDHCI_INT_ERROR | unhandled_error_detail));
    assert(f.irq);
    wr(&f.host, SDHCI_REG_INT_STATUS, 4, UINT32_MAX);
    assert(rd(&f.host, SDHCI_REG_INT_STATUS, 4) == 0);
    assert(!f.irq);
    teardown(&f);
}

static void test_range_dma_and_data_phase_errors(void) {
    struct fixture f;
    uint32_t value = 0;
    setup_card(&f, true, true);
    assert(!sdhci_emmc_mmio_write(&f.host, SDHCI_REG_TRANSFER_MODE, 2,
                                  SDHCI_TRNS_AUTO_CMD12));
    assert(f.host.last_error == SDHCI_EMMC_BAD_TRANSFER_MODE);
    assert(!sdhci_emmc_mmio_write(&f.host, SDHCI_REG_TRANSFER_MODE, 2,
                                  SDHCI_TRNS_AUTO_CMD23));
    assert(f.host.last_error == SDHCI_EMMC_BAD_TRANSFER_MODE);
    assert(f.host.transfer_mode == 0);
    init_card(&f.host);

    /* Four sectors exist; the first sector beyond the backend must fail. */
    assert(try_command(&f.host, 17, SDHCI_CMD_RESP_SHORT, true, 4,
                       SDHCI_TRNS_READ, 1));
    assert(f.host.last_error == SDHCI_EMMC_RANGE_ERROR);
    assert(rd(&f.host, SDHCI_REG_RESPONSE0, 4) & (1u << 30));
    assert(rd(&f.host, SDHCI_REG_INT_STATUS, 4) & SDHCI_INT_ERROR);
    wr(&f.host, SDHCI_REG_INT_STATUS, 4, 0xffffffffu);

    /* DMA is not advertised or serviced by this PIO-only controller. */
    assert(!sdhci_emmc_mmio_write(&f.host, SDHCI_REG_TRANSFER_MODE, 2,
                                  SDHCI_TRNS_DMA | SDHCI_TRNS_READ));
    assert(f.host.last_error == SDHCI_EMMC_BAD_TRANSFER_MODE);
    assert(!sdhci_emmc_mmio_read(&f.host, SDHCI_REG_BUFFER, 4, &value));
    assert(f.host.last_error == SDHCI_EMMC_DATA_PHASE_ERROR);
    teardown(&f);
}

int main(void) {
    test_init_and_ext_csd();
    test_single_and_multiblock_reads();
    test_single_and_multiblock_writes();
    test_failures_reset_and_irq_masking();
    test_irq_enable_and_acknowledgement();
    test_partial_resets_recompute_error_summary();
    test_range_dma_and_data_phase_errors();
    puts("SDHCI v3 PIO eMMC init, EXT_CSD, sector I/O, bounds, reset and IRQ tests passed");
    return 0;
}
