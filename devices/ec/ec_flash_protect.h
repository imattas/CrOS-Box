#ifndef CROS_BOX_EC_FLASH_PROTECT_H
#define CROS_BOX_EC_FLASH_PROTECT_H
#include <stdbool.h>
#include <stdint.h>

#define EC_FP_RO_AT_BOOT  (1u << 0)
#define EC_FP_RO_NOW      (1u << 1)
#define EC_FP_ALL_NOW     (1u << 2)
#define EC_FP_GPIO        (1u << 3)
#define EC_FP_ERR_STUCK   (1u << 4)
#define EC_FP_ERR_INCONS  (1u << 5)
#define EC_FP_ALL_AT_BOOT (1u << 6)
#define EC_FP_RW_AT_BOOT  (1u << 7)
#define EC_FP_RW_NOW      (1u << 8)
#define EC_FP_ROLLBACK_AT_BOOT (1u << 9)
#define EC_FP_ROLLBACK_NOW (1u << 10)

struct ec_flash_protect {
    uint32_t at_boot;
    bool gpio_asserted, all_now, ro_now, stuck, inconsistent;
};

/* Eve's pinned NPCX implementation exposes RO_AT_BOOT, RO_NOW and ALL_NOW as
 * physical valid flags, plus GPIO/error reporting. Unsupported RW/rollback
 * flags remain unavailable rather than being acknowledged. */
void ec_flash_protect_init(struct ec_flash_protect *, bool gpio_asserted,
                           uint32_t persisted_at_boot);
void ec_flash_protect_reset(struct ec_flash_protect *);
bool ec_flash_protect_command(struct ec_flash_protect *, uint32_t mask,
                              uint32_t requested, uint32_t *flags,
                              uint32_t *valid, uint32_t *writable);
#endif
