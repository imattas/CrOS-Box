#ifndef CROS_BOX_EVE_OPREGION_H
#define CROS_BOX_EVE_OPREGION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct guest_memory;

#define EVE_OPREGION_SIZE UINT32_C(0x2000)
#define EVE_OPREGION_VBT_OFFSET UINT32_C(0x400)
#define EVE_OPREGION_ASLE_EXT_OFFSET UINT32_C(0x1c00)

/* Intel's OpRegion envelope from the pinned Eve intel_opregion.c source.
 * This builder creates bytes only; it does not choose a guest physical ASLS
 * address or implement the mailbox protocols. */
struct eve_opregion {
    uint8_t bytes[EVE_OPREGION_SIZE];
    size_t vbt_size;
};

bool eve_opregion_build(struct eve_opregion *, const uint8_t *vbt,
                        size_t vbt_size, uint8_t major, uint8_t minor,
                        uint8_t revision, uint32_t mailboxes);
bool eve_opregion_read(const struct eve_opregion *, size_t, void *, size_t);
/* Materialize the already-built OpRegion at an explicit guest physical ASLS
 * address. The caller owns address selection and PCI ASLS programming. */
bool eve_opregion_map(const struct eve_opregion *, struct guest_memory *,
                      uint64_t asls);

#endif
