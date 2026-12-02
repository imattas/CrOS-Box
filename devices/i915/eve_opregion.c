#include "eve_opregion.h"
#include "crosvm.h"
#include <string.h>

#define OPREGION_SIGNATURE "IntelGraphicsMem"
#define OPREGION_SIZE_KB 8u
#define OPREGION_MAILBOXES_OFFSET 0x58u

static bool range_ok(size_t offset, size_t length) {
    return offset <= EVE_OPREGION_SIZE && length <= EVE_OPREGION_SIZE - offset;
}

bool eve_opregion_build(struct eve_opregion *o, const uint8_t *vbt,
                        size_t vbt_size, uint8_t major, uint8_t minor,
                        uint8_t revision, uint32_t mailboxes) {
    if (!o || (vbt_size && !vbt) ||
        vbt_size > EVE_OPREGION_ASLE_EXT_OFFSET - EVE_OPREGION_VBT_OFFSET)
        return false;
    memset(o, 0, sizeof *o);
    memcpy(o->bytes, OPREGION_SIGNATURE, 16);
    o->bytes[0x10] = OPREGION_SIZE_KB;
    o->bytes[0x15] = revision;
    o->bytes[0x16] = minor;
    o->bytes[0x17] = major;
    memcpy(o->bytes + OPREGION_MAILBOXES_OFFSET, &mailboxes, sizeof mailboxes);
    if (vbt_size)
        memcpy(o->bytes + EVE_OPREGION_VBT_OFFSET, vbt, vbt_size);
    o->vbt_size = vbt_size;
    return true;
}

bool eve_opregion_read(const struct eve_opregion *o, size_t offset,
                       void *out, size_t length) {
    if (!o || !out || !range_ok(offset, length))
        return false;
    memcpy(out, o->bytes + offset, length);
    return true;
}

bool eve_opregion_map(const struct eve_opregion *o, struct guest_memory *m,
                      uint64_t asls) {
    if (!o || !m || !m->data || asls > (uint64_t)m->size ||
        EVE_OPREGION_SIZE > m->size - (size_t)asls)
        return false;
    memcpy(m->data + (size_t)asls, o->bytes, EVE_OPREGION_SIZE);
    return true;
}
