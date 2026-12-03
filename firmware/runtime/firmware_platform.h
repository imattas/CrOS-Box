#ifndef CROS_BOX_FIRMWARE_PLATFORM_H
#define CROS_BOX_FIRMWARE_PLATFORM_H
#include "firmware_resume.h"
#include "amd_pm.h"
#include "amd_mmconf.h"
#include "amd_lapic.h"
#include "amd_fch_lpc.h"
#include "amd_spi.h"
#include "amd_smbus.h"
#include "spi_nor.h"
#include "firmware_rom.h"
#include "../../devices/pci/pci_config_mech1.h"
/* Single CPU diagnostic platform. Internal S3 save storage models the state
 * represented by this interpreter, not AMD's physical CC6 save-area layout.
 * Objects must not move after initialization (callbacks/bindings point here).
 * No warm reset, PSP coordination, other-device suspend, or S4/S5 transition. */
struct firmware_platform {
    struct x86_fw_cpu cpu;
    struct firmware_memory memory;
    struct amd_pm pm;
    struct firmware_resume resume;
    struct amd_mmconf mmconf;
    struct amd_lapic lapic;
    struct amd_fch_lpc lpc;
    struct amd_spi spi;
    struct amd_smbus smbus;
    struct pci_config_mech1 pci_config;
    struct spi_nor nor;
    struct firmware_rom rom;
    bool spi_touched;
    uint8_t saved_pm_index;
    uint64_t saved_mmconf;
    uint64_t saved_apic_bar;
    bool paused;
};
/* Constructor for a fresh diagnostic instance, not a platform reset API. */
bool firmware_platform_init(struct firmware_platform *,uint8_t *,size_t,uint32_t);
/* Attach once before CPU capture. Caller retains immutable 16MiB backing.
 * No persistent writes; ROM requires SPI CS0, LPC range2 decode and its bounds. */
bool firmware_platform_attach_flash(struct firmware_platform *,uint8_t *,size_t);
struct x86_fw_bus firmware_platform_bus(struct firmware_platform *);
bool firmware_platform_rdmsr(void *,uint32_t,uint64_t *);
bool firmware_platform_wrmsr(void *,uint32_t,uint64_t);
/* All CPU execution must use this gate so accepted S3 requests park the CPU.
 * The sleep-triggering instruction commits before the next step is blocked. */
enum x86_fw_result firmware_platform_step(struct firmware_platform *,const struct x86_fw_bus *);
/* Explicit external S3 wake event; retains the capture's write-once latch. */
bool firmware_platform_wake(struct firmware_platform *);
#endif
