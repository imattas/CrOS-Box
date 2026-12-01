#include "eve_opregion.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    struct eve_opregion o;
    uint8_t vbt[16];
    uint8_t out[16];
    uint32_t mboxes;
    memset(vbt, 0xa5, sizeof vbt);
    assert(eve_opregion_build(&o, vbt, sizeof vbt, 2, 1, 0, 0x15));
    assert(eve_opregion_read(&o, 0, out, 16));
    assert(!memcmp(out, "IntelGraphicsMem", 16));
    assert(eve_opregion_read(&o, 0x10, out, 8));
    assert(out[0] == 8 && out[5] == 0 && out[6] == 1 && out[7] == 2);
    assert(eve_opregion_read(&o, 0x58, &mboxes, 4) && mboxes == 0x15);
    assert(eve_opregion_read(&o, EVE_OPREGION_VBT_OFFSET, out, sizeof out));
    assert(!memcmp(out, vbt, sizeof vbt));
    assert(!eve_opregion_build(&o, vbt,
        EVE_OPREGION_ASLE_EXT_OFFSET - EVE_OPREGION_VBT_OFFSET + 1,
        2, 1, 0, 0));
    assert(!eve_opregion_read(&o, EVE_OPREGION_SIZE - 1, out, 2));
    puts("Eve OpRegion header, mailbox, VBT placement and bounds passed");
    return 0;
}
